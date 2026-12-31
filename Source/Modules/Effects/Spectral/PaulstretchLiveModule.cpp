//==============================================================================
// Paulstretch Live (7.6.1) - the extreme stretch on whatever comes in (PaulCore.h).
//
// What comes in goes round a store of some twenty seconds. A window of it is
// taken, blurred into the next one, and the place it is taken from moves on:
//
//   Stretch   Stretch times slower than the sound itself. It cannot wait for
//             ever: once it is Reach behind, it takes hold of what is playing
//             now and goes on from there - as every window overlaps the next,
//             that is a soft change of picture, not a cut
//   Flow      always at what is playing now: no stretch, only the blur, longer
//             with Window and Smooth
//   Freeze    stays where it is
//
// Hits: a new sound coming in is taken hold of at once. Grab In does the same
// on a trigger. The work for a window is spread evenly over the time the one
// before it plays, so the longest is no heavier than the shortest.
//==============================================================================
#include "../../Core/ModuleCore.h"
#include "../../Shared/LookPalette.h"
#include "../../Shared/PaulCore.h"

using namespace aquanode;

class PaulstretchLiveModule final : public SynthModule
{
public:
    enum Mode { mStretch, mFlow, mFreeze };
    enum P { pMode, pStretch, pWindow, pReach, pHits, pSmooth, pPitch, pDown, pUp, pSpread, pTonal, pLow, pHigh, pWidth, pMix, pGain };
    static constexpr int kSmallest = 10, kLargest = 16;     // windows of 2^10 to 2^16 samples
    static constexpr double kMostReach = 18.0;

    static ModuleDescriptor descriptor()
    {
        ModuleDescriptor d;
        d.typeId = "fx.paulstretch";
        d.displayName = "Paulstretch Live";
        d.description = "Stretches what comes in to many times its length, live: a slow, blurred cloud of it. Flow blurs without falling behind, Freeze "
                        "holds the moment. Grab In takes hold of the sound now.";
        d.section = ModuleSection::Effect;
        d.sidebarOrder = 41;
        d.searchKeywords = "paulstretch paul stretch time extreme ambient drone freeze smear blur slow spectral pad texture";
        d.sockets = { audioIn ("audioIn", "Audio In"), modIn ("grabIn", "Grab In"), audioOut ("audioOut", "Audio Out") };
        d.params = {
            makeCombo  ("mode", "Mode", { "Stretch", "Flow", "Freeze" }, 0, 0, 2),
            makeRotary ("stretch", "Stretch", 1.0f, 500.0f, 8.0f, 0, "x", true).visibleWhen ("mode", 0.0f),
            makeCombo  ("window", "Window", { "20 ms", "40 ms", "85 ms", "170 ms", "340 ms", "680 ms", "1.4 s" }, 4, 0, 2).noMod(),
            makeRotary ("reach", "Reach", 0.2f, (float) kMostReach, 6.0f, 0, "s").visibleWhen ("mode", 0.0f),
            makeRotary ("hits", "Hits", 0.0f, 100.0f, 0.0f, 0, "%").visibleWhen ("mode", 0.0f),
            makeRotary ("smooth", "Smooth", 0.0f, 100.0f, 0.0f, 0, "%"),

            makeRotary ("pitch", "Pitch", -24.0f, 24.0f, 0.0f, 1, "st"),
            makeRotary ("down", "Octave Down", 0.0f, 100.0f, 0.0f, 1, "%"),
            makeRotary ("up", "Octave Up", 0.0f, 100.0f, 0.0f, 1, "%"),
            makeRotary ("spread", "Spread", 0.0f, 100.0f, 0.0f, 1, "%"),
            makeRotary ("tonal", "Noise / Tone", -100.0f, 100.0f, 0.0f, 1, "%"),

            makeRotary ("low", "Low Cut", 20.0f, 4000.0f, 20.0f, 2, "Hz", true),
            makeRotary ("high", "High Cut", 200.0f, 20000.0f, 20000.0f, 2, "Hz", true),
            makeRotary ("width", "Width", 0.0f, 100.0f, 100.0f, 2, "%"),
            makeRotary ("mix", "Mix", 0.0f, 100.0f, 100.0f, 2, "%"),
            makeRotary ("gain", "Gain", -24.0f, 24.0f, 0.0f, 2, "dB")
        };
        return d;
    }

    VoiceMode voiceMode() const override { return VoiceMode::Global; }
    double silenceMemorySeconds() const override { return kMostReach + 3.0; }

    void prepare (double sr) override
    {
        SynthModule::prepare (sr);
        frame.prepare (sr, kLargest);
        int size = 1 << (kLargest + 1);
        while ((double) size < (kMostReach + 1.0) * sr + 2.0 * (1 << kLargest)) size <<= 1;
        mask = size - 1;
        for (auto& r : ring) r.assign ((size_t) size, 0.0f);
        for (auto& b : now) b.assign ((size_t) 1 << (kLargest - 1), 0.0f);
        for (auto& b : coming) b.assign ((size_t) 1 << (kLargest - 1), 0.0f);
        reset();
    }

    void reset() override
    {
        for (auto& r : ring) std::fill (r.begin(), r.end(), 0.0f);
        for (auto& b : now) std::fill (b.begin(), b.end(), 0.0f);
        for (auto& b : coming) std::fill (b.begin(), b.end(), 0.0f);
        written = 0;
        place = 0.0;
        sizeNow = -1; at = 0; till = 0; fade = 1.0f; until = 0;
        fast = slow = 0.0f; rest = 0; grab = false; grabHigh = false;
        peak = 0.0f; peakLeft = 0;
        for (auto& p : shownPeak) p.store (0.0f, std::memory_order_relaxed);
    }

    void processSample (const StereoFrame* in, StereoFrame* out) override
    {
        const size_t w = (size_t) (written & mask);
        ring[0][w] = in[0][0]; ring[1][w] = in[0][1];
        ++written;
        listen (in);
        if (--until <= 0) control();

        // the window's work, a little at a time
        if (--till <= 0)
        {
            till = kEvery;
            if (frame.busy()) work (share);
        }
        const int hop = frame.hop();
        if (at >= hop) turn();

        const float l = now[0][(size_t) at], r = now[1][(size_t) at];
        ++at;
        // a new window size: out, over to it, in again
        fade = sizeNow == sizeWanted ? juce::jmin (1.0f, fade + fadeStep) : juce::jmax (0.0f, fade - fadeStep);
        if (sizeNow != sizeWanted && fade <= 0.0f) start();
        mix += (mixTo - mix) * 0.002f;
        gain += (gainTo - gain) * 0.002f;
        const float g = gain * fade * mix;
        out[0] = { in[0][0] * (1.0f - mix) + l * g, in[0][1] * (1.0f - mix) + r * g };
    }

    std::unique_ptr<juce::Component> createExtraContentComponent() override;
    int extraContentHeight() const override { return 96; }
    int preferredModuleWidth() const override { return 520; }

    // for the picture: the store's peaks, and where in it the window stands
    static constexpr int kPeaks = 4096, kPerPeak = 512;
    std::array<std::atomic<float>, (size_t) kPeaks> shownPeak {};
    std::atomic<double> shownPlace { 0.0 }, shownNow { 0.0 }, shownLength { 0.0 }, shownReach { 6.0 };
    std::atomic<int> shownGrabs { 0 };

private:
    static constexpr int kEvery = 32;

    void listen (const StereoFrame* in)
    {
        const float x = juce::jmax (std::abs (in[0][0]), std::abs (in[0][1]));
        peak = juce::jmax (peak, x);
        if (++peakLeft >= kPerPeak)
        {
            peakLeft = 0;
            shownPeak[(size_t) ((written / kPerPeak - 1) % kPeaks)].store (peak, std::memory_order_relaxed);
            peak = 0.0f;
        }
        // a hit: the level of the last few milliseconds well over that of the last tenth of a second
        fast += (x - fast) * (x > fast ? fastUp : fastDown);
        slow += (x - slow) * slowK;
        if (rest > 0) --rest;
        else if (hits > 0.001f && fast > 0.004f && fast > slow * (1.3f + 6.0f * (1.0f - hits))) { grab = true; rest = (int) (0.12 * sampleRate); }
        const bool high = in[1][0] > 0.5f;
        if (high && ! grabHigh) grab = true;
        grabHigh = high;
    }

    void control()
    {
        until = 32;
        mode = juce::jlimit (0, 2, (int) (param (pMode) + 0.5f));
        stretch = juce::jmax (1.0f, param (pStretch));
        reach = param (pReach);
        hits = mode == mStretch ? param (pHits) * 0.01f : 0.0f;
        sizeWanted = kSmallest + juce::jlimit (0, kLargest - kSmallest, (int) (param (pWindow) + 0.5f));
        if (sizeNow < 0) start();
        mixTo = param (pMix) * 0.01f;
        gainTo = juce::Decibels::decibelsToGain (param (pGain));
        fastUp = 1.0f - std::exp (-1.0f / (0.002f * (float) sampleRate));
        fastDown = 1.0f - std::exp (-1.0f / (0.030f * (float) sampleRate));
        slowK = 1.0f - std::exp (-1.0f / (0.120f * (float) sampleRate));
        fadeStep = 1.0f / (0.012f * (float) sampleRate);
    }

    paul::Shape shape() const
    {
        paul::Shape s;
        s.pitch = param (pPitch);
        s.octaveDown = param (pDown) * 0.01f; s.octaveUp = param (pUp) * 0.01f;
        s.spread = param (pSpread) * 0.01f; s.tonal = param (pTonal) * 0.01f;
        s.lowHz = param (pLow); s.highHz = param (pHigh);
        s.width = param (pWidth) * 0.01f;
        // Smooth: how long the picture lingers, the same for every window size (up to some four seconds)
        const float seconds = 4.0f * std::pow (param (pSmooth) * 0.01f, 2.0f);
        s.smooth = seconds > 0.001f ? std::exp (-(float) (frame.hop() / sampleRate) / seconds) : 0.0f;
        return s;
    }

    void work (int units)
    {
        const auto from = (juce::int64) std::floor (place);
        const auto read = [this, from] (int i, float& l, float& r)
        {
            const auto p = from + i;
            if (p < 0) { l = r = 0.0f; return; }
            l = ring[0][(size_t) (p & mask)]; r = ring[1][(size_t) (p & mask)];
        };
        frame.work (units, read, coming[0].data(), coming[1].data());
    }

    // a size of its own to begin with
    void start()
    {
        sizeNow = sizeWanted;
        frame.setSize (sizeNow);
        for (auto& b : now) std::fill (b.begin(), b.begin() + frame.hop(), 0.0f);
        for (auto& b : coming) std::fill (b.begin(), b.begin() + frame.hop(), 0.0f);
        at = 0;
        if (mode != mFreeze || place <= 0.0) place = latest();
        begin();
    }

    double latest() const { return (double) (written - frame.size()); }

    // the window worked out is heard now, the next one is begun
    void turn()
    {
        if (frame.busy()) work (1 << 30);
        now[0].swap (coming[0]); now[1].swap (coming[1]);
        at = 0;
        const double newest = latest();
        if (mode == mFlow) place = newest;
        else if (mode == mStretch)
        {
            place += frame.hop() / (double) stretch;
            if (grab || place > newest || newest - place > juce::jmin ((double) reach * sampleRate, (double) (mask - 2 * frame.size())))
            {
                place = newest;
                shownGrabs.fetch_add (1, std::memory_order_relaxed);
            }
        }
        else
        {
            if (grab) { place = newest; shownGrabs.fetch_add (1, std::memory_order_relaxed); }
            // held for longer than the store lasts, it is taken along
            if (written - (juce::int64) place > mask - frame.size()) hold();
        }
        grab = false;
        begin();
    }

    // Freeze: the window's sound copied on to the newest place before what is coming in runs over it
    void hold()
    {
        const auto from = (juce::int64) std::floor (place);
        const auto to = written - frame.size() - 1;
        if (to <= from) return;
        for (int i = 0; i < frame.size(); ++i)
            for (auto& r : ring) r[(size_t) ((to + i) & mask)] = r[(size_t) ((from + i) & mask)];
        place = (double) to;
    }

    void begin()
    {
        frame.begin (shape());
        share = juce::jmax (kEvery, (int) std::ceil (1.35 * frame.totalWork() / juce::jmax (1.0, (double) frame.hop() / kEvery - 1.0)));
        shownPlace.store (place, std::memory_order_relaxed);
        shownNow.store ((double) written, std::memory_order_relaxed);
        shownLength.store ((double) frame.size(), std::memory_order_relaxed);
        shownReach.store (reach * sampleRate, std::memory_order_relaxed);
    }

    paul::Frame frame;
    std::array<std::vector<float>, 2> ring, now, coming;
    juce::int64 mask { 0 }, written { 0 };
    double place { 0.0 };
    int sizeNow { -1 }, sizeWanted { 14 }, at { 0 }, till { 0 }, share { 64 }, until { 0 }, mode { 0 }, rest { 0 }, peakLeft { 0 };
    float stretch { 8.0f }, reach { 6.0f }, hits { 0.0f }, fade { 1.0f }, fadeStep { 0.01f }, mix { 1.0f }, mixTo { 1.0f }, gain { 1.0f }, gainTo { 1.0f };
    float fast { 0.0f }, slow { 0.0f }, fastUp { 0.1f }, fastDown { 0.01f }, slowK { 0.001f }, peak { 0.0f };
    bool grab { false }, grabHigh { false };
};

namespace
{
    // the last seconds that came in, and the window being stretched out of them
    class PaulLivePicture final : public juce::Component, private juce::Timer
    {
    public:
        explicit PaulLivePicture (PaulstretchLiveModule& m) : module (&m) { setInterceptsMouseClicks (false, false); startTimerHz (30); }

        void paint (juce::Graphics& g) override
        {
            auto* m = dynamic_cast<PaulstretchLiveModule*> (module.get());
            const auto look = LookPalette::current (juce::Colour (0xffc7a2ff), ThemeColours::Effect);
            const auto r = getLocalBounds().toFloat().reduced (2.0f);
            look.fillBackground (g, r);
            if (m == nullptr) return;
            const auto area = r.reduced (6.0f);
            const double end = m->shownNow.load (std::memory_order_relaxed);
            const double length = juce::jmax (1.0, m->shownReach.load (std::memory_order_relaxed)) + m->shownLength.load (std::memory_order_relaxed) * 1.5;
            const double begin = end - length;
            const auto xOf = [&] (double p) { return area.getX() + (float) ((p - begin) / length) * area.getWidth(); };

            const double p = m->shownPlace.load (std::memory_order_relaxed), n = m->shownLength.load (std::memory_order_relaxed);
            const auto window = juce::Rectangle<float>::leftTopRightBottom (juce::jmax (area.getX(), xOf (p)), area.getY(), juce::jmin (area.getRight(), xOf (p + n)), area.getBottom());
            g.setColour (look.accent.withAlpha (0.20f));
            g.fillRoundedRectangle (window, 4.0f);

            const int columns = juce::jmax (1, (int) area.getWidth() / 2);
            for (int i = 0; i < columns; ++i)
            {
                const double a = begin + length * i / columns, b = begin + length * (i + 1) / columns;
                float peak = 0.0f;
                const auto first = (juce::int64) std::floor (a / PaulstretchLiveModule::kPerPeak), last = juce::jmax (first, (juce::int64) std::floor (b / PaulstretchLiveModule::kPerPeak));
                for (auto k = first; k <= last && k <= first + 64; ++k)
                    if (k >= 0) peak = juce::jmax (peak, m->shownPeak[(size_t) (k % PaulstretchLiveModule::kPeaks)].load (std::memory_order_relaxed));
                const float h = juce::jmax (1.0f, std::sqrt (juce::jmin (1.0f, peak)) * area.getHeight() * 0.9f), x = area.getX() + 2.0f * (float) i;
                const bool in = x >= window.getX() && x <= window.getRight();
                g.setColour (in ? look.accent : look.text.withAlpha (0.30f));
                g.fillRect (x, area.getCentreY() - 0.5f * h, 1.4f, h);
            }
            g.setColour (look.accent.withAlpha (0.8f));
            g.drawRoundedRectangle (window, 4.0f, 1.0f);
            if (flash > 0.02f) { g.setColour (juce::Colours::white.withAlpha (0.35f * flash)); g.fillRoundedRectangle (window, 4.0f); }
        }

    private:
        void timerCallback() override
        {
            auto* m = dynamic_cast<PaulstretchLiveModule*> (module.get());
            if (m == nullptr) return;
            const double now = m->shownNow.load (std::memory_order_relaxed);
            const int grabs = m->shownGrabs.load (std::memory_order_relaxed);
            if (grabs != seenGrabs) { seenGrabs = grabs; flash = 1.0f; }
            if (now == seen && flash < 0.02f) return;
            seen = now;
            flash *= 0.8f;
            repaint();
        }
        juce::WeakReference<SynthModule> module;
        double seen { -1.0 };
        int seenGrabs { 0 };
        float flash { 0.0f };
    };
}

std::unique_ptr<juce::Component> PaulstretchLiveModule::createExtraContentComponent() { return std::make_unique<PaulLivePicture> (*this); }

AQUANODE_REGISTER_MODULE (PaulstretchLiveModule, PaulstretchLiveModule::descriptor)
