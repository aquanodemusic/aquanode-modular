//==============================================================================
// (7.5.0) Piano Periodogram and Piano Spectrogram - the sound over the 88 keys.
//
// Along the bottom the keys (A0 .. C8), above them only the tones heard, each where its pitch lies:
// on a key, or between two when it is between them (Shared/PianoSpectrum.h: every spectral peak whose
// neighbouring bins agree on its reassigned frequency is one tone; noise is left out). The keys that
// sound light up.
//
//   Piano Periodogram: each tone a spike as tall as it is loud; bright what sounds now, dim what has
//     been, falling back. Smoothing gives the spikes some inertia.
//   Piano Spectrogram: each tone a trace rising from its key, as bright as it is loud; Speed rows a
//     second, counted in the sound's own time (it never runs faster or slower with the screen).
//
// Low / High: the keys shown (any range, fractional). Quality: how long the longest window is (the
// lowest octaves get it, each octave up a shorter one): Finest separates the lowest notes, Fast follows
// quick ones. Floor: how quiet a tone may be and still show. The FFTs run on the analysis thread.
// Global. Input: In. Output: Thru (In, unchanged).
//==============================================================================
#include "SpectralAnalysis.h"
#include "../../Shared/PianoSpectrum.h"
#include <deque>

using namespace aquanode;
using namespace aquanode::spectral;

namespace
{
    constexpr int kPoints = 88 * 12;     // a point every 8 1/3 cents
    constexpr int kHistory = 1 << 16;    // (the longest window at 96 kHz)
    const juce::Colour kAccent (0xff3fe6f2);

    const juce::StringArray& qualityChoices() { static const juce::StringArray c { "Fast", "Balanced", "Finest" }; return c; }

    ParamSpec keyKnob (const char* id, const char* label, float def)
    {
        auto p = makeRotary (id, label, 0.0f, 87.0f, def, 0).noMod();   // (smooth: any fraction of a key)
        p.textFromValue = [] (double v) { return piano::noteName (juce::jlimit (0, 87, (int) std::lround (v))); };
        return p;
    }

    // the newest samples, kept in order for the analysis (analysis thread only)
    struct History
    {
        std::vector<float> data = std::vector<float> ((size_t) kHistory, 0.0f);
        int pos { 0 };
        void add (const float* x, int n) { for (int i = 0; i < n; ++i) { data[(size_t) pos] = x[i]; pos = (pos + 1) & (kHistory - 1); } }
        void latest (float* out, int n) const { for (int i = 0; i < n; ++i) out[i] = data[(size_t) ((pos - n + i) & (kHistory - 1))]; }
    };

    juce::Colour rampAt (float t)
    {
        static const juce::Colour stops[5] = { juce::Colour (0xff0b0d10), juce::Colour (0xff0b2a5c), juce::Colour (0xff1e7bd8),
                                               juce::Colour (0xff3cc4ff), juce::Colour (0xffe8fbff) };
        t = juce::jlimit (0.0f, 1.0f, t) * 4.0f;
        const int k = juce::jmin (3, (int) t);
        return stops[k].interpolatedWith (stops[k + 1], t - (float) k);
    }
}

//==============================================================================
// the two modules: one analysis, two views
class PianoViewModule : public SynthModule, private juce::TimeSliceClient
{
public:
    enum P { pLow, pHigh, pQuality, pSmoothing, pFloor, pSpeed };

    explicit PianoViewModule (bool spectrogramView) : spectrogram (spectrogramView) {}
    ~PianoViewModule() override { thread->removeTimeSliceClient (this); }

    static ModuleDescriptor descriptorFor (bool spectro)
    {
        ModuleDescriptor d;
        d.typeId = spectro ? "util.pianospectrogram" : "util.pianoperiodogram";
        d.displayName = spectro ? "Piano Spectrogram" : "Piano Periodogram";
        d.searchKeywords = "piano keys notes spectrum reassigned analyser tuner chord visualizer";
        d.description = spectro
            ? "The sound over the 88 keys: each tone a trace rising from its key, as bright as it is loud, placed where its "
              "pitch lies (between two keys when it is between them; noise is left out). Low / High pick the keys shown, "
              "Quality how finely the lowest notes are told apart, Speed how many rows a second (in the sound's own time), "
              "Smoothing how quickly the traces follow, Floor how quiet a tone may be. Thru passes In on."
            : "The sound over the 88 keys: each tone a spike as tall as it is loud, placed where its pitch lies (between "
              "two keys when it is between them; noise is left out), the keys that sound lit. Low / High pick the keys "
              "shown, Quality how finely the lowest notes are told apart, Smoothing gives the spikes some inertia, Floor "
              "how quiet a tone may be. Thru passes In on.";
        d.section = ModuleSection::Utility;
        d.sidebarOrder = spectro ? 42 : 41;
        d.sockets = { audioIn ("in", "In"), audioOut ("thru", "Thru") };
        d.params = {
            keyKnob ("low", "Low", 0.0f),
            keyKnob ("high", "High", 87.0f),
            makeCombo ("quality", "Quality", qualityChoices(), spectro ? 1 : 2, 0, 1).noMod(),
            makeRotary ("smoothing", "Smoothing", 0.0f, 1000.0f, spectro ? 80.0f : 120.0f, 0, "ms"),
            makeRotary ("floor", "Floor", -90.0f, -30.0f, -66.0f, 0, "dB"),
        };
        if (spectro) d.params.push_back (makeRotary ("speed", "Speed", 15.0f, 240.0f, 60.0f, 0, "rows/s", true));
        return d;
    }

    VoiceMode voiceMode() const override { return VoiceMode::Global; }
    int preferredModuleWidth() const override { return 560; }
    int extraContentHeight() const override { return 270; }
    std::unique_ptr<juce::Component> createExtraContentComponent() override;

    void prepare (double sr) override
    {
        thread->removeTimeSliceClient (this);
        SynthModule::prepare (sr);
        ring.setSize (1 << 17);
        scratch.assign (8192, 0.0f);
        window.assign ((size_t) kHistory, 0.0f);
        fresh.assign ((size_t) kPoints, -120.0f);
        pow.assign ((size_t) kPoints, 0.0f);
        smoothed.assign ((size_t) kPoints, -120.0f);
        sinceRow = 0;
        {
            const juce::ScopedLock sl (lock);
            latestRow.assign ((size_t) kPoints, -120.0f);
            rows.clear();
            settings++;
        }
        thread->addTimeSliceClient (this);
    }

    void processSample (const StereoFrame* in, StereoFrame* out) override
    {
        if (isInputConnected (0)) ring.push ((in[0][0] + in[0][1]) * 0.5f);
        out[0] = in[0];
    }

    float knob (int i) const { return getParameterBase (i); }
    float lo() const { return juce::jlimit (0.0f, 81.0f, juce::jmin (knob (pLow), knob (pHigh) - 6.0f)); }
    float hi() const { return juce::jlimit (lo() + 6.0f, 87.0f, knob (pHigh)); }

    //=== for the views (message thread) ===
    const bool spectrogram;
    juce::CriticalSection lock;
    std::vector<float> latestRow;                 // the newest analysis (smoothed), every point in dB
    std::deque<std::vector<float>> rows;          // (the Spectrogram) rows not yet drawn, oldest first
    int settings { 0 };                           // goes up when the range or quality changes
    float rowLo { 0.0f }, rowHi { 87.0f };        // the keys the rows were measured over
    bool freshRow { false };

private:
    int useTimeSlice() override
    {
        const int n = ring.pop (scratch.data(), (int) scratch.size());
        if (n > 0) history.add (scratch.data(), n);
        const double sr = juce::jmax (8000.0, sampleRate);
        const float l = lo(), h = hi();
        const int quality = juce::jlimit (0, 2, (int) knob (pQuality));
        if (l != lastLo || h != lastHi || quality != lastQuality)
        {
            lastLo = l; lastHi = h; lastQuality = quality;
            std::fill (pow.begin(), pow.end(), 0.0f);
            const juce::ScopedLock sl (lock);
            rows.clear(); settings++;
        }
        // a new analysis every 1/30 s of sound (the Periodogram) or every row (the Spectrogram)
        const double perSecond = spectrogram ? juce::jlimit (15.0, 240.0, (double) knob (pSpeed)) : 30.0;
        const int hop = juce::jmax (32, (int) (sr / perSecond));
        sinceRow += n;
        int made = 0;
        while (sinceRow >= hop && made < 8)
        {
            sinceRow -= hop;
            ++made;
            const int maxOrder = piano::maxOrderFor (quality, sr);
            const int len = 1 << maxOrder;
            // (the window ends where this row's moment is: the samples still after it in the history are newer)
            const int ahead = juce::jmin (sinceRow, kHistory - len);
            std::vector<float>& w = window;
            for (int i = 0; i < len; ++i) w[(size_t) i] = history.data[(size_t) ((history.pos - ahead - len + i) & (kHistory - 1))];
            piano::column (w.data(), maxOrder, sr, fresh.data(), kPoints, l, h);
            piano::smooth (fresh.data(), pow.data(), smoothed.data(), kPoints, knob (pSmoothing) * 0.001f, (float) (1.0 / perSecond));
            const juce::ScopedLock sl (lock);
            latestRow = smoothed;
            rowLo = l; rowHi = h;
            freshRow = true;
            if (spectrogram)
            {
                rows.push_back (smoothed);
                while (rows.size() > 256) rows.pop_front();
            }
        }
        if (sinceRow > hop * 8) sinceRow = 0;   // (too far behind: start from now)
        return n >= (int) scratch.size() ? 0 : 10;
    }

    juce::SharedResourcePointer<AnalysisThread> thread;
    SampleRing ring;
    History history;
    std::vector<float> scratch, window, fresh, pow, smoothed;
    int sinceRow { 0 };
    float lastLo { -1.0f }, lastHi { -1.0f };
    int lastQuality { -1 };
};

//==============================================================================
namespace
{
    class PianoView final : public juce::Component, private juce::Timer
    {
    public:
        explicit PianoView (PianoViewModule& m) : module (&m)
        {
            setOpaque (true);
            held.assign ((size_t) kPoints, -120.0f);
            now.assign ((size_t) kPoints, -120.0f);
            startTimerHz (60);
        }

        void paint (juce::Graphics& g) override
        {
            // (7.5.0) dressed as the other analysers: their dark glass, faint grid and grey labels
            g.fillAll (juce::Colour (0xff0b0d10));
            auto* m = dynamic_cast<PianoViewModule*> (module.get());
            if (m == nullptr) return;
            const auto b = getLocalBounds().toFloat();
            const float kbH = juce::jmin (40.0f, b.getHeight() * 0.2f);
            const auto keys = b.withTop (b.getBottom() - kbH);
            const float top = 16.0f, area = b.getHeight() - kbH - 2.0f;
            const piano::KeyView v { lo, hi, b.getX(), b.getWidth() };
            const float floorDb = m->knob (PianoViewModule::pFloor);
            auto yOf = [&] (float db) { return top + (area - top) * (1.0f - juce::jlimit (0.0f, 1.0f, (db - floorDb) / -floorDb)); };
            g.setFont (juce::Font (juce::FontOptions (9.5f)));

            if (m->spectrogram)
            {
                if (image.isValid())
                    g.drawImage (image, juce::Rectangle<float> (b.getX(), top, b.getWidth(), area - top), juce::RectanglePlacement::stretchToFit);
            }
            else
            {
                // the level grid (every 12 dB down to the Floor), labelled at the right
                for (float db = 0.0f; db > floorDb + 1.0f; db -= 12.0f)
                {
                    const float y = yOf (db);
                    g.setColour (juce::Colours::white.withAlpha (0.10f));
                    g.drawHorizontalLine ((int) y, b.getX(), b.getRight());
                    g.setColour (juce::Colours::white.withAlpha (0.45f));
                    g.drawText (juce::String ((int) db) + " dB", (int) b.getRight() - 46, (int) y + 1, 43, 11, juce::Justification::topRight);
                }
            }
            // a line at every C, its name at the foot
            for (int k = 3; k < 88; k += 12)
            {
                const float x = v.xKey ((float) k);
                if (x < b.getX() + 2.0f || x > b.getRight() - 2.0f) continue;
                g.setColour (juce::Colours::white.withAlpha (m->spectrogram ? 0.08f : 0.10f));
                g.drawVerticalLine ((int) x, top, area);
                g.setColour (juce::Colours::white.withAlpha (0.55f));
                g.drawText (piano::noteName (k), (int) x + 3, (int) area - 12, 30, 11, juce::Justification::bottomLeft);
            }

            if (! m->spectrogram)
            {
                // the tones: what has been (a faint trace falling back), what sounds now (the accent, capped)
                const float stroke = juce::jlimit (1.5f, 4.0f, v.whiteWidth() * 0.26f);
                for (int i = 0; i < kPoints; ++i)
                {
                    if (held[(size_t) i] <= floorDb) continue;
                    const float x = v.xKey (lo + (float) i * (hi - lo) / (float) (kPoints - 1));
                    if (x < -stroke || x > b.getRight() + stroke) continue;
                    g.setColour (kAccent.withAlpha (0.22f));
                    g.fillRect (juce::Rectangle<float>::leftTopRightBottom (x - stroke * 0.5f, yOf (held[(size_t) i]), x + stroke * 0.5f, area));
                    if (now[(size_t) i] > floorDb)
                    {
                        const float y = yOf (now[(size_t) i]);
                        g.setColour (kAccent.withAlpha (0.85f));
                        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (x - stroke * 0.5f, y, x + stroke * 0.5f, area));
                        g.setColour (kAccent.interpolatedWith (juce::Colours::white, 0.6f));
                        g.fillRect (juce::Rectangle<float> (x - stroke * 0.5f, y, stroke, 2.0f));
                    }
                }
            }

            // the header: the keys shown, and the loudest tone with its cents
            g.setColour (juce::Colours::white.withAlpha (0.45f));
            g.drawText (piano::noteName (juce::roundToInt (lo)) + " - " + piano::noteName (juce::roundToInt (hi)) + "   floor " + juce::String ((int) floorDb) + " dB",
                        (int) b.getX() + 5, 2, 200, 12, juce::Justification::centredLeft);
            if (loudest.isNotEmpty())
            {
                g.setColour (kAccent.withAlpha (0.9f));
                g.setFont (juce::Font (juce::FontOptions (10.0f, juce::Font::bold)));
                g.drawText (loudest, (int) b.getRight() - 125, 2, 120, 12, juce::Justification::centredRight);
            }
            g.setColour (juce::Colours::white.withAlpha (0.12f));
            g.drawHorizontalLine ((int) keys.getY() - 1, b.getX(), b.getRight());
            piano::drawKeyboard (g, keys, v, lit, kAccent);
        }

        void resized() override { image = {}; }

    private:
        static constexpr int kW = 540, kH = 220;

        void timerCallback() override
        {
            auto* m = dynamic_cast<PianoViewModule*> (module.get());
            if (m == nullptr) return;
            const double t = juce::Time::getMillisecondCounterHiRes() * 0.001;
            const float dt = last > 0.0 ? (float) juce::jlimit (0.001, 0.2, t - last) : 1.0f / 60.0f;
            last = t;
            const float floorDb = m->knob (PianoViewModule::pFloor);
            std::vector<std::vector<float>> newRows;
            bool fresh = false;
            {
                const juce::ScopedLock sl (m->lock);
                if (m->settings != settings) { settings = m->settings; image = {}; std::fill (held.begin(), held.end(), -120.0f); }
                lo = m->rowLo; hi = m->rowHi;
                if (m->freshRow) { now = m->latestRow; m->freshRow = false; fresh = true; }
                while (! m->rows.empty()) { newRows.push_back (std::move (m->rows.front())); m->rows.pop_front(); }
            }
            if (m->spectrogram)
            {
                if (! newRows.empty()) addRows (newRows, floorDb);
                if (! newRows.empty()) { piano::litKeys (newRows.back().data(), kPoints, lo, hi, floorDb, lit); findLoudest (newRows.back(), floorDb); }
                if (! newRows.empty()) repaint();
                return;
            }
            // what has been falls back at 84 dB a second
            for (int i = 0; i < kPoints; ++i) held[(size_t) i] = juce::jmax (now[(size_t) i], held[(size_t) i] - 84.0f * dt);
            if (fresh) { piano::litKeys (now.data(), kPoints, lo, hi, floorDb, lit); findLoudest (now, floorDb); }
            repaint();
        }

        // the loudest tone now: its key and how far off it lies, in cents
        void findLoudest (const std::vector<float>& row, float floorDb)
        {
            int best = -1;
            for (int i = 0; i < kPoints; ++i)
                if (row[(size_t) i] > floorDb && (best < 0 || row[(size_t) i] > row[(size_t) best])) best = i;
            if (best < 0) { loudest = {}; return; }
            const float key = lo + (float) best * (hi - lo) / (float) (kPoints - 1);
            const int k = juce::jlimit (0, 87, (int) std::lround (key));
            const int cents = (int) std::lround ((key - (float) k) * 100.0f);
            loudest = piano::noteName (k) + (cents == 0 ? juce::String() : (cents > 0 ? "  +" : "  ") + juce::String (cents) + " ct");
        }

        // the Spectrogram's picture moves up a row for each new one, the newest at the bottom
        void addRows (const std::vector<std::vector<float>>& newRows, float floorDb)
        {
            if (! image.isValid()) { image = juce::Image (juce::Image::RGB, kW, kH, true); columnOf.clear(); }
            if (columnOf.empty() || colLo != lo || colHi != hi)
            {
                colLo = lo; colHi = hi;
                const piano::KeyView v { lo, hi, 0.0f, (float) kW };
                columnOf.resize ((size_t) kPoints);
                for (int i = 0; i < kPoints; ++i) columnOf[(size_t) i] = v.xKey (lo + (float) i * (hi - lo) / (float) (kPoints - 1));
                halfWidth = juce::jlimit (1, 6, (int) (v.whiteWidth() * 0.15f));
            }
            const int n = juce::jmin (kH, (int) newRows.size());
            image.moveImageSection (0, 0, 0, n, kW, kH - n);
            std::vector<float> line ((size_t) kW);
            juce::Image::BitmapData bd (image, juce::Image::BitmapData::writeOnly);
            for (int r = 0; r < n; ++r)
            {
                const auto& row = newRows[newRows.size() - (size_t) n + (size_t) r];
                std::fill (line.begin(), line.end(), -120.0f);
                for (int i = 0; i < kPoints; ++i)
                {
                    const float d = row[(size_t) i];
                    if (d <= floorDb - 14.0f) continue;
                    const int x = (int) columnOf[(size_t) i];
                    for (int xx = juce::jmax (0, x - halfWidth); xx <= juce::jmin (kW - 1, x + halfWidth); ++xx)
                        line[(size_t) xx] = juce::jmax (line[(size_t) xx], d);
                }
                const int y = kH - n + r;
                for (int x = 0; x < kW; ++x)
                    bd.setPixelColour (x, y, rampAt ((line[(size_t) x] - (floorDb - 14.0f)) / (-floorDb + 4.0f)));
            }
        }

        juce::WeakReference<SynthModule> module;
        std::vector<float> held, now;
        float lit[88] {};
        float lo { 0.0f }, hi { 87.0f };
        int settings { -1 };
        double last { 0.0 };
        juce::Image image;
        std::vector<float> columnOf;
        float colLo { -1.0f }, colHi { -1.0f };
        int halfWidth { 2 };
        juce::String loudest;
    };
}

std::unique_ptr<juce::Component> PianoViewModule::createExtraContentComponent()
{
    return std::make_unique<PianoView> (*this);
}

//==============================================================================
struct PianoPeriodogramModule final : public PianoViewModule
{
    PianoPeriodogramModule() : PianoViewModule (false) {}
    static ModuleDescriptor descriptor() { return descriptorFor (false); }
};

struct PianoSpectrogramModule final : public PianoViewModule
{
    PianoSpectrogramModule() : PianoViewModule (true) {}
    static ModuleDescriptor descriptor() { return descriptorFor (true); }
};

AQUANODE_REGISTER_MODULE (PianoPeriodogramModule, PianoPeriodogramModule::descriptor)
AQUANODE_REGISTER_MODULE (PianoSpectrogramModule, PianoSpectrogramModule::descriptor)
