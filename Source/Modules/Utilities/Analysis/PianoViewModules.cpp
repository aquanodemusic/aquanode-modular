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

    const juce::StringArray& qualityChoices() { static const juce::StringArray c { "Fast", "Balanced", "Finest" }; return c; }

    // (7.5.1) the colours the spikes and traces can take
    const juce::StringArray& colourNames()
    {
        static const juce::StringArray c { "Cyan", "Blue", "Violet", "Pink", "Red", "Orange", "Yellow", "Green", "White" };
        return c;
    }
    juce::Colour colourAt (int i)
    {
        static const juce::Colour c[] = { juce::Colour (0xff3fe6f2), juce::Colour (0xff4f8dff), juce::Colour (0xff9b7bff),
                                          juce::Colour (0xffff6fbe), juce::Colour (0xffff5a5a), juce::Colour (0xffffa24a),
                                          juce::Colour (0xffffd23f), juce::Colour (0xff7be08a), juce::Colour (0xffeef3f8) };
        return c[juce::jlimit (0, (int) std::size (c) - 1, i)];
    }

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
        // (7.5.1) the colour of the spikes / traces (a tap on the view goes to the next)
        d.params.push_back (makeCombo ("colour", "Colour", colourNames(), 0, 0, 2).noMod());
        // (7.5.1) the screen behind: the dark one the other cards' graphs have (Graphic 7 EQ's), or white
        d.params.push_back (makeCombo ("background", "Background", { "Screen", "White" }, 0, 0, 2).noMod());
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
    bool whiteBackground() const
    {
        const auto& ps = getDescriptor().params;
        for (int i = (int) ps.size(); --i >= 0;)
            if (ps[(size_t) i].id == "background") return knob (i) > 0.5f;
        return false;
    }
    int colourIndex() const
    {
        const auto& ps = getDescriptor().params;
        for (int i = (int) ps.size(); --i >= 0;)
            if (ps[(size_t) i].id == "colour") return juce::jlimit (0, colourNames().size() - 1, (int) std::lround (knob (i)));
        return 0;
    }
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
    // (7.5.1) the views on the dark screen the other cards' graphs have (the Graphic 7 EQ's), or on
    // white (Background). A tap goes to the next colour.
    class PianoView final : public juce::Component,
                            public ExtraContentParamListener,
                            private juce::Timer
    {
    public:
        explicit PianoView (PianoViewModule& m) : module (&m)
        {
            setOpaque (false);
            held.assign ((size_t) kPoints, -120.0f);
            now.assign ((size_t) kPoints, -120.0f);
            startTimerHz (60);
        }

        void paint (juce::Graphics& g) override
        {
            auto* m = dynamic_cast<PianoViewModule*> (module.get());
            if (m == nullptr) return;
            const bool dark = darkLook();
            const auto ink = dark ? juce::Colours::white : juce::Colours::black;
            const auto b = getLocalBounds().toFloat();
            g.setColour (dark ? juce::Colour (0xff141414) : juce::Colour (0xfffcfdfe));
            g.fillRoundedRectangle (b, 3.0f);

            const float kbH = juce::jmin (40.0f, b.getHeight() * 0.2f);
            const auto keys = b.withTop (b.getBottom() - kbH).reduced (1.0f, 0.0f).withTrimmedBottom (1.0f);
            const float top = 16.0f, area = b.getHeight() - kbH - 2.0f;
            const piano::KeyView v { lo, hi, b.getX() + 1.0f, b.getWidth() - 2.0f };
            const float floorDb = m->knob (PianoViewModule::pFloor);
            const auto colour = shownColour (dark);
            auto yOf = [&] (float db) { return top + (area - top) * (1.0f - juce::jlimit (0.0f, 1.0f, (db - floorDb) / -floorDb)); };
            g.setFont (juce::Font (juce::FontOptions (8.5f)));

            if (m->spectrogram)
            {
                if (image.isValid())
                    g.drawImage (image, juce::Rectangle<float> (b.getX() + 1.0f, top, b.getWidth() - 2.0f, area - top), juce::RectanglePlacement::stretchToFit);
            }
            else
            {
                // the level grid (every 12 dB down to the Floor), labelled at the right
                for (float db = 0.0f; db > floorDb + 1.0f; db -= 12.0f)
                {
                    const float y = yOf (db);
                    g.setColour (ink.withAlpha (db == 0.0f ? 0.18f : 0.08f));
                    g.drawHorizontalLine ((int) y, b.getX(), b.getRight());
                    g.setColour (ink.withAlpha (dark ? 0.3f : 0.45f));
                    g.drawText (juce::String ((int) db) + " dB", (int) b.getRight() - 46, (int) y + 1, 43, 10, juce::Justification::topRight);
                }
            }
            // a line at every C, its name at the foot
            for (int k = 3; k < 88; k += 12)
            {
                const float x = v.xKey ((float) k);
                if (x < b.getX() + 2.0f || x > b.getRight() - 22.0f) continue;
                g.setColour (ink.withAlpha (0.08f));
                g.drawVerticalLine ((int) x, top, area);
                g.setColour (ink.withAlpha (dark ? 0.3f : 0.45f));
                g.drawText (piano::noteName (k), (int) x + 3, (int) area - 11, 30, 10, juce::Justification::bottomLeft);
            }

            if (! m->spectrogram)
            {
                // the tones as square-topped bars: what has been (faint, falling back), what sounds now
                const float stroke = juce::jlimit (1.5f, 5.0f, v.whiteWidth() * 0.28f);
                for (int i = 0; i < kPoints; ++i)
                {
                    if (held[(size_t) i] <= floorDb) continue;
                    const float x = v.xKey (lo + (float) i * (hi - lo) / (float) (kPoints - 1));
                    if (x < -stroke || x > b.getRight() + stroke) continue;
                    g.setColour (colour.withAlpha (dark ? 0.22f : 0.25f));
                    g.fillRect (juce::Rectangle<float>::leftTopRightBottom (x - stroke * 0.5f, yOf (held[(size_t) i]), x + stroke * 0.5f, area));
                    if (now[(size_t) i] > floorDb)
                    {
                        const float y = yOf (now[(size_t) i]);
                        g.setColour (colour.withAlpha (0.9f));
                        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (x - stroke * 0.5f, y, x + stroke * 0.5f, area));
                        g.setColour (dark ? colour.interpolatedWith (juce::Colours::white, 0.6f) : colour.darker (0.6f));
                        g.fillRect (juce::Rectangle<float> (x - stroke * 0.5f, y, stroke, 2.0f));
                    }
                }
            }

            // the header: a swatch of the colour (tap: the next), the keys shown, the loudest tone with its cents
            g.setColour (colour);
            g.fillEllipse (b.getX() + 5.0f, 4.0f, 8.0f, 8.0f);
            g.setColour (ink.withAlpha (dark ? 0.3f : 0.5f));
            g.setFont (juce::Font (juce::FontOptions (9.0f)));
            g.drawText (piano::noteName (juce::roundToInt (lo)) + " - " + piano::noteName (juce::roundToInt (hi)) + "   floor " + juce::String ((int) floorDb) + " dB",
                        (int) b.getX() + 17, 2, 200, 12, juce::Justification::centredLeft);
            if (loudest.isNotEmpty())
            {
                g.setColour (dark ? colour : colour.darker (0.5f));
                g.setFont (juce::Font (juce::FontOptions (10.0f, juce::Font::bold)));
                g.drawText (loudest, (int) b.getRight() - 125, 2, 120, 12, juce::Justification::centredRight);
            }
            // the keys, on a backing that shows between them
            g.setColour (dark ? juce::Colour (0xff050608) : juce::Colour (0xff8c96a2));
            g.fillRect (keys);
            piano::drawKeyboard (g, keys, v, lit, colour);
            g.setColour (ink.withAlpha (0.12f));
            g.drawRoundedRectangle (b.reduced (0.5f), 3.0f, 1.0f);
        }

        void resized() override {}

        // a tap: the next colour
        void mouseDown (const juce::MouseEvent&) override
        {
            auto* m = dynamic_cast<PianoViewModule*> (module.get());
            if (m == nullptr) return;
            const int next = (m->colourIndex() + 1) % colourNames().size();
            m->setParameter ("colour", (float) next);
            if (paramValuesChangedByContent) paramValuesChangedByContent();
            repaint();
        }

    private:
        static constexpr int kW = 540, kH = 220;

        bool darkLook() const
        {
            auto* m = dynamic_cast<PianoViewModule*> (module.get());
            return m == nullptr || ! m->whiteBackground();
        }
        juce::Colour shownColour (bool dark) const
        {
            auto* m = dynamic_cast<PianoViewModule*> (module.get());
            const auto c = colourAt (m != nullptr ? m->colourIndex() : 0);
            // (on white the light colours are taken deeper, so they still show)
            return dark ? c : (c.getPerceivedBrightness() > 0.8f ? juce::Colour (0xff3a4250) : c.darker (0.35f));
        }

        void timerCallback() override
        {
            auto* m = dynamic_cast<PianoViewModule*> (module.get());
            if (m == nullptr) return;
            const double t = juce::Time::getMillisecondCounterHiRes() * 0.001;
            const float dt = last > 0.0 ? (float) juce::jlimit (0.001, 0.2, t - last) : 1.0f / 60.0f;
            last = t;
            const float floorDb = m->knob (PianoViewModule::pFloor);
            std::vector<std::vector<float>> newRows;
            bool fresh = false, cleared = false;
            {
                const juce::ScopedLock sl (m->lock);
                if (m->settings != settings) { settings = m->settings; cleared = true; std::fill (held.begin(), held.end(), -120.0f); }
                lo = m->rowLo; hi = m->rowHi;
                if (m->freshRow) { now = m->latestRow; m->freshRow = false; fresh = true; }
                while (! m->rows.empty()) { newRows.push_back (std::move (m->rows.front())); m->rows.pop_front(); }
            }
            if (m->spectrogram)
            {
                if (cleared) history.clear();
                // the look, the colour, the keys or the Floor changed: the whole picture again
                const bool dark = darkLook();
                const int col = m->colourIndex();
                const bool redraw = cleared || dark != drawnDark || col != drawnColour || floorDb != drawnFloor
                                 || lo != colLo || hi != colHi || ! image.isValid();
                drawnDark = dark; drawnColour = col; drawnFloor = floorDb;
                if (redraw) redrawAll (floorDb);
                for (auto& r : newRows) addRow (std::move (r), floorDb);
                if (! newRows.empty()) { piano::litKeys (history.back().data(), kPoints, lo, hi, floorDb, lit); findLoudest (history.back(), floorDb); }
                if (! newRows.empty() || redraw) repaint();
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

        //=== the Spectrogram: its rows kept, each tone a trace with rounded ends ==================
        // Every row's values are kept (as many as the picture has rows), so the picture can be drawn
        // again whole (another look, colour, range or Floor). A trace is as wide as a third of a key,
        // its ends rounded: a row near where a tone begins or ends is narrower, as a circle is. The
        // newest rows are drawn again as each one comes, so an end is rounded once it is known.
        juce::Colour rampAt (float t) const
        {
            const auto c = shownColour (drawnDark);
            t = juce::jlimit (0.0f, 1.0f, t);
            juce::Colour stops[4];
            if (drawnDark) { stops[0] = juce::Colour (0xff141414); stops[1] = c.darker (1.2f); stops[2] = c; stops[3] = c.interpolatedWith (juce::Colours::white, 0.75f); }
            else           { stops[0] = juce::Colour (0xfffcfdfe); stops[1] = c.interpolatedWith (juce::Colours::white, 0.7f); stops[2] = c; stops[3] = c.darker (0.8f); }
            const float u = t * 3.0f;
            const int k = juce::jmin (2, (int) u);
            return stops[k].interpolatedWith (stops[k + 1], u - (float) k);
        }

        void prepareColumns()
        {
            colLo = lo; colHi = hi;
            const piano::KeyView v { lo, hi, 0.0f, (float) kW };
            columnOf.resize ((size_t) kPoints);
            for (int i = 0; i < kPoints; ++i) columnOf[(size_t) i] = v.xKey (lo + (float) i * (hi - lo) / (float) (kPoints - 1));
            halfWidth = juce::jlimit (1.0f, 7.0f, v.whiteWidth() * 0.17f);
        }

        void redrawAll (float floorDb)
        {
            if (! image.isValid()) image = juce::Image (juce::Image::RGB, kW, kH, true);
            prepareColumns();
            for (int r = 0; r < kH; ++r) drawRow (r, floorDb);
        }

        void addRow (std::vector<float> row, float floorDb)
        {
            history.push_back (std::move (row));
            while ((int) history.size() > kH) history.pop_front();
            image.moveImageSection (0, 0, 0, 1, kW, kH - 1);
            // the newest rows again: an end just found gets its rounding
            const int redo = (int) std::ceil (halfWidth) + 2;
            for (int r = kH - redo; r < kH; ++r) drawRow (r, floorDb);
        }

        // picture row y (the newest at the bottom)
        void drawRow (int y, float floorDb)
        {
            const int n = (int) history.size();
            const int k = n - (kH - y);          // its index in the history (< 0: no row there yet)
            const juce::Colour bg = rampAt (0.0f);
            juce::Image::BitmapData bd (image, 0, y, kW, 1, juce::Image::BitmapData::writeOnly);
            if (k < 0) { for (int x = 0; x < kW; ++x) bd.setPixelColour (x, 0, bg); return; }
            const float thr = floorDb - 14.0f, span = -floorDb + 4.0f;
            const int capRows = (int) std::ceil (halfWidth);
            const float radius = halfWidth + 0.5f;
            auto active = [&] (int kk, int i)
            {
                if (kk < 0 || kk >= n) return false;
                const auto& rw = history[(size_t) kk];
                for (int j = juce::jmax (0, i - 1); j <= juce::jmin (kPoints - 1, i + 1); ++j)
                    if (rw[(size_t) j] > thr) return true;
                return false;
            };
            line.assign ((size_t) kW, 0.0f);
            const auto& row = history[(size_t) k];
            for (int i = 0; i < kPoints; ++i)
            {
                const float d = row[(size_t) i];
                if (d <= thr) continue;
                // how far into its trace this row lies, from the start and from the end (capped)
                int before = 0, after = 0;
                while (before < capRows && k - before - 1 >= 0 && active (k - before - 1, i)) ++before;
                if (k - before - 1 < 0 && before < capRows) before = capRows;          // (older than kept: open)
                while (after < capRows && k + after + 1 < n && active (k + after + 1, i)) ++after;
                if (k + after + 1 >= n && after < capRows) after = capRows;              // (still sounding: open)
                const int into = juce::jmin (before, after);
                float w = radius;
                if (into < capRows)
                {
                    const float dy = radius - ((float) into + 0.5f);
                    w = std::sqrt (juce::jmax (0.0f, radius * radius - dy * dy));
                }
                const float level = juce::jlimit (0.0f, 1.0f, (d - thr) / span);
                const float cx = columnOf[(size_t) i];
                for (int x = juce::jmax (0, (int) (cx - w - 1.0f)); x <= juce::jmin (kW - 1, (int) (cx + w + 1.0f)); ++x)
                {
                    const float cover = juce::jlimit (0.0f, 1.0f, w + 0.5f - std::abs ((float) x + 0.5f - cx));
                    line[(size_t) x] = juce::jmax (line[(size_t) x], level * cover);
                }
            }
            for (int x = 0; x < kW; ++x) bd.setPixelColour (x, 0, line[(size_t) x] > 0.0f ? rampAt (line[(size_t) x]) : bg);
        }

        juce::WeakReference<SynthModule> module;
        std::vector<float> held, now;
        float lit[88] {};
        float lo { 0.0f }, hi { 87.0f };
        int settings { -1 };
        double last { 0.0 };
        juce::Image image;
        std::deque<std::vector<float>> history;
        std::vector<float> columnOf, line;
        float colLo { -1.0f }, colHi { -1.0f };
        float halfWidth { 2.0f };
        bool drawnDark { true };
        int drawnColour { -1 };
        float drawnFloor { 1.0f };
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
