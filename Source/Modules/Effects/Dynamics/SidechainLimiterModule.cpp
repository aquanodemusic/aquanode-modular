//==============================================================================
// Sidechain Limiter (7.6.1) - Audio In held down by how loud Side In is.
//
//   Limit      the gain that would keep Side In under Threshold is put on Audio
//              In instead: a brick wall set by the other sound, down in time
//              (it looks Lookahead ms ahead), let go over Release
//   Compress   the same, by Ratio, with a Knee and an Attack
//   Make Room  Audio In gets what Side In leaves free under Threshold: the two
//              together stay below it
//
// With nothing in Side In it listens to Audio In itself and is an ordinary
// limiter / compressor. Ceiling holds what comes out, whatever the mode. Gain
// Out is the gain applied (1 = none), for more things to duck by the same key.
//
// The card's picture runs from right to left: the key, Audio In before and
// after, and from the top the gain taken away. The dashed line is Threshold:
// drag it.
//==============================================================================
#include "../../Core/ModuleCore.h"
#include "../../Shared/LookPalette.h"

using namespace aquanode;

class SidechainLimiterModule final : public SynthModule
{
public:
    enum Mode { mLimit, mCompress, mRoom };
    enum P { pMode, pThreshold, pRatio, pKnee, pAttack, pRelease, pLookahead, pRange, pKeyGain, pKeyLow, pKeyHigh, pMakeup, pCeiling, pMix, pListen };

    static ModuleDescriptor descriptor()
    {
        ModuleDescriptor d;
        d.typeId = "fx.sidechainlimiter";
        d.displayName = "Sidechain Limiter";
        d.description = "Limits or compresses Audio In by how loud Side In is; Make Room keeps the two together under the threshold. Drag the dashed "
                        "line in the picture. Gain Out ducks other things along.";
        d.section = ModuleSection::Effect;
        d.sidebarOrder = 18;
        d.listedAfter = "fx.sidechaincomp";
        d.searchKeywords = "sidechain side chain limiter compressor duck pump ducking key brickwall dynamics sum";
        d.sockets = { audioIn ("audioIn", "Audio In"), audioIn ("sideIn", "Side In"), audioOut ("audioOut", "Audio Out"), unipolarOut ("gainOut", "Gain Out") };
        d.params = {
            makeCombo  ("mode", "Mode", { "Limit", "Compress", "Make Room" }, 0, 0, 2),
            makeRotary ("threshold", "Threshold", -60.0f, 6.0f, -18.0f, 0, "dB"),
            makeRotary ("ratio", "Ratio", 1.0f, 30.0f, 4.0f, 0, ":1", true).visibleWhen ("mode", 1.0f),
            makeRotary ("knee", "Knee", 0.0f, 24.0f, 0.0f, 0, "dB"),
            makeRotary ("attack", "Attack", 0.05f, 200.0f, 3.0f, 0, "ms", true).visibleWhen ("mode", 1.0f),
            makeRotary ("release", "Release", 1.0f, 3000.0f, 120.0f, 0, "ms", true),

            makeRotary ("lookahead", "Lookahead", 0.0f, 20.0f, 3.0f, 1, "ms", false, 0.1f).noMod(),
            makeRotary ("range", "Range", 0.0f, 60.0f, 60.0f, 1, "dB"),
            makeRotary ("keyGain", "Key Gain", -24.0f, 36.0f, 0.0f, 1, "dB"),
            makeRotary ("keyLow", "Key HP", 10.0f, 2000.0f, 10.0f, 1, "Hz", true),
            makeRotary ("keyHigh", "Key LP", 200.0f, 20000.0f, 20000.0f, 1, "Hz", true),

            makeRotary ("makeup", "Makeup", -12.0f, 24.0f, 0.0f, 2, "dB"),
            makeRotary ("ceiling", "Ceiling", -24.0f, 12.0f, 0.0f, 2, "dB"),
            makeRotary ("mix", "Mix", 0.0f, 100.0f, 100.0f, 2, "%"),
            makeCombo  ("listen", "Listen", { "Audio", "Key" }, 0, 2, 2)
        };
        return d;
    }

    VoiceMode voiceMode() const override { return VoiceMode::Global; }
    int latencySamples() const override { return 2 * look; }

    void prepare (double sr) override
    {
        SynthModule::prepare (sr);
        most = (int) std::ceil (sr * 0.0205) + 2;
        for (auto& c : ch) { c.in.assign ((size_t) (2 * most), 0.0f); }
        for (auto& x : key) x.assign ((size_t) (2 * most), 0.0f);
        keyWall.prepare (most);
        ceilingWall.prepare (most);
        for (auto& c : outLine) c.assign ((size_t) most, 0.0f);
        reset();
    }

    void reset() override
    {
        for (auto& c : ch) { std::fill (c.in.begin(), c.in.end(), 0.0f); }
        for (auto& x : key) std::fill (x.begin(), x.end(), 0.0f);
        for (auto& c : outLine) std::fill (c.begin(), c.end(), 0.0f);
        for (auto& f : hp) f = {}; for (auto& f : lp) f = {};
        at = outAt = 0;
        compDb = 0.0f; keyWall.clear(); ceilingWall.clear();
        lookSeen = -1; until = 0;
        frame = {}; frameLeft = 0;
    }

    void blockStart() override
    {
        look = juce::jlimit (0, most - 1, (int) std::lround (param (pLookahead) * 0.001f * (float) sampleRate));
        if (look != lookSeen) { lookSeen = look; keyWall.setLength (look + 1); ceilingWall.setLength (look + 1); }
    }

    void processSample (const StereoFrame* in, StereoFrame* out) override
    {
        if (--until <= 0) control();
        const bool keyed = isInputConnected (1);
        const StereoFrame& source = keyed ? in[1] : in[0];

        // the key, filtered
        StereoFrame k;
        for (size_t c = 0; c < 2; ++c)
        {
            float x = source[c] * keyGain;
            if (hpOn) { auto& f = hp[c]; f.a = hpK * (f.a + x - f.b); f.b = x; x = f.a; f.c = hpK * (f.c + x - f.d); f.d = x; x = f.c; }
            if (lpOn) { auto& f = lp[c]; f.a += lpK * (x - f.a); f.b += lpK * (f.a - f.b); x = f.b; }
            k[c] = std::isfinite (x) ? x : 0.0f;
        }
        const float keyPeak = juce::jmax (std::abs (k[0]), std::abs (k[1]));
        const float inPeak = juce::jmax (std::abs (in[0][0]), std::abs (in[0][1]));

        // how much to take away
        float gain;
        if (mode == mCompress)
        {
            const float over = db (keyPeak) - threshold;
            float want = 0.0f;
            if (knee > 0.0f && std::abs (over) <= 0.5f * knee) want = slope * (over + 0.5f * knee) * (over + 0.5f * knee) / (2.0f * knee);
            else if (over > 0.0f) want = slope * over;
            want = juce::jmax (-range, want);
            compDb = want + (want < compDb ? attackK : releaseK) * (compDb - want);
            gain = keyWall.push (level (compDb));       // (seen ahead: it begins to go down before the key is there)
        }
        else
        {
            float want = 1.0f;
            if (mode == mLimit)
            {
                const float over = db (keyPeak) - threshold;
                if (knee > 0.0f && std::abs (over) <= 0.5f * knee) want = level (-(over + 0.5f * knee) * (over + 0.5f * knee) / (2.0f * knee));
                else if (over > 0.0f) want = level (-over);
            }
            else if (inPeak > 1.0e-6f)
                want = juce::jlimit (0.0f, 1.0f, (level (threshold) - (keyed ? keyPeak : 0.0f)) / inPeak);
            gain = keyWall.pushLimit (juce::jmax (lowest, want), releaseK);
        }

        // the audio, as late as the gain
        const int size = 2 * most;
        StereoFrame dry, keyLate;
        int r = at - look; if (r < 0) r += size;
        for (size_t c = 0; c < 2; ++c)
        {
            ch[c].in[(size_t) at] = in[0][c];
            key[c][(size_t) at] = k[c];
            dry[c] = ch[c].in[(size_t) r];
            keyLate[c] = key[c][(size_t) r];
        }
        if (++at >= size) at = 0;

        StereoFrame wet;
        const float g = 1.0f + (gain - 1.0f) * mix;
        for (size_t c = 0; c < 2; ++c) wet[c] = dry[c] * g * makeup;

        // the ceiling: a limiter of its own behind it, as far ahead
        const float peak = juce::jmax (std::abs (wet[0]), std::abs (wet[1]));
        const float hold = ceilingWall.pushLimit (peak > ceiling ? ceiling / peak : 1.0f, ceilingK);
        int o = outAt - look; if (o < 0) o += most;
        for (size_t c = 0; c < 2; ++c)
        {
            outLine[c][(size_t) outAt] = listen ? keyLate[c] : wet[c];
            const float y = outLine[c][(size_t) o];
            out[0][c] = listen ? y : juce::jlimit (-ceiling, ceiling, y * hold);
        }
        if (++outAt >= most) outAt = 0;
        out[1] = { g, g };

        // the picture
        frame.key = juce::jmax (frame.key, keyed ? juce::jmax (std::abs (keyLate[0]), std::abs (keyLate[1])) : 0.0f);
        frame.in = juce::jmax (frame.in, std::abs (dry[0]), std::abs (dry[1]));
        frame.out = juce::jmax (frame.out, std::abs (out[0][0]), std::abs (out[0][1]));
        frame.gain = juce::jmin (frame.gain, g * hold);
        if (--frameLeft <= 0)
        {
            frameLeft = juce::jmax (1, (int) (sampleRate / kFramesPerSecond));
            const auto w = written.load (std::memory_order_relaxed);
            auto& f = history[(size_t) (w % kHistory)];
            f.key.store (frame.key, std::memory_order_relaxed); f.in.store (frame.in, std::memory_order_relaxed);
            f.out.store (frame.out, std::memory_order_relaxed); f.gain.store (frame.gain, std::memory_order_relaxed);
            written.store (w + 1, std::memory_order_release);
            frame = {};
        }
    }

    std::unique_ptr<juce::Component> createExtraContentComponent() override;
    int extraContentHeight() const override { return 176; }
    int preferredModuleWidth() const override { return 520; }

    // what the card draws
    static constexpr int kHistory = 1024;
    static constexpr double kFramesPerSecond = 90.0;
    struct Shown { std::atomic<float> key { 0.0f }, in { 0.0f }, out { 0.0f }, gain { 1.0f }; };
    std::array<Shown, (size_t) kHistory> history;
    std::atomic<juce::uint32> written { 0 };

private:
    static float db (float x) { return x > 1.0e-6f ? 20.0f * std::log10 (x) : -120.0f; }
    static float level (float d) { return std::pow (10.0f, d * 0.05f); }

    // The lowest gain wanted within the length, reached in a straight line by the time it is due, let go exponentially
    struct Wall
    {
        void prepare (int most) { gains.assign ((size_t) most + 2, 1.0f); order.assign ((size_t) most + 2, 0); steps.assign ((size_t) most + 2, 1.0f); setLength (1); }
        void setLength (int n) { length = juce::jlimit (1, (int) gains.size() - 1, n); clear(); }
        void clear()
        {
            std::fill (gains.begin(), gains.end(), 1.0f); std::fill (steps.begin(), steps.end(), 1.0f);
            first = count = 0; now = 0; sum = (double) length; stepAt = 0; env = 1.0f;
        }
        // what falls slowly by itself: only the line towards it
        float push (float g) { return average (lowestOf (g)); }
        float pushLimit (float g, float releaseK)
        {
            const float low = lowestOf (g);
            env = low < env ? low : low + releaseK * (env - low);
            return average (env);
        }
    private:
        float lowestOf (float g)
        {
            const int size = (int) order.size();
            gains[(size_t) (now % size)] = g;
            while (count > 0 && gains[(size_t) (order[(size_t) ((first + count - 1) % size)] % size)] >= g) --count;
            order[(size_t) ((first + count) % size)] = now;
            ++count;
            while (order[(size_t) first] <= now - length) { first = (first + 1) % size; --count; }
            const float low = gains[(size_t) (order[(size_t) first] % size)];
            if (++now > 1 << 28)        // (long before it would run over)
            {
                const int back = (now / size - 2) * size;
                now -= back;
                for (int i = 0; i < count; ++i) order[(size_t) ((first + i) % size)] -= back;
            }
            return low;
        }
        float average (float g)
        {
            sum += (double) g - (double) steps[(size_t) stepAt];
            steps[(size_t) stepAt] = g;
            if (++stepAt >= length)
            {
                stepAt = 0;
                sum = 0.0;          // (added up afresh once around: nothing drifts)
                for (int i = 0; i < length; ++i) sum += steps[(size_t) i];
            }
            return (float) (sum / length);
        }
        std::vector<float> gains, steps;
        std::vector<int> order;
        int length { 1 }, first { 0 }, count { 0 }, now { 0 }, stepAt { 0 };
        double sum { 1.0 };
        float env { 1.0f };
    };

    void control()
    {
        until = 16;
        mode = juce::jlimit (0, 2, (int) (param (pMode) + 0.5f));
        threshold = param (pThreshold);
        slope = 1.0f / juce::jmax (1.0f, param (pRatio)) - 1.0f;
        knee = param (pKnee);
        range = param (pRange);
        lowest = level (-range);
        const auto k = [this] (float ms) { return std::exp (-1.0f / (0.001f * juce::jmax (0.01f, ms) * (float) sampleRate)); };
        attackK = k (param (pAttack)); releaseK = k (param (pRelease)); ceilingK = k (60.0f);
        keyGain = level (param (pKeyGain));
        const float lo = param (pKeyLow), hi = param (pKeyHigh);
        hpOn = lo > 10.5f; lpOn = hi < 19900.0f;
        hpK = std::exp (-juce::MathConstants<float>::twoPi * lo / (float) sampleRate);
        lpK = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * juce::jmin (hi, 0.45f * (float) sampleRate) / (float) sampleRate);
        makeup = level (param (pMakeup));
        ceiling = level (param (pCeiling));
        mix = param (pMix) * 0.01f;
        listen = param (pListen) > 0.5f;
    }

    struct Channel { std::vector<float> in; };
    struct Poles { float a { 0.0f }, b { 0.0f }, c { 0.0f }, d { 0.0f }; };
    std::array<Channel, 2> ch;
    std::array<std::vector<float>, 2> key, outLine;
    std::array<Poles, 2> hp {}, lp {};
    Wall keyWall, ceilingWall;
    int most { 2 }, at { 0 }, outAt { 0 }, look { 0 }, lookSeen { -1 }, until { 0 }, mode { 0 }, frameLeft { 0 };
    float threshold { -18.0f }, slope { 0.0f }, knee { 0.0f }, range { 60.0f }, lowest { 0.001f }, attackK { 0.0f }, releaseK { 0.0f }, ceilingK { 0.0f };
    float keyGain { 1.0f }, hpK { 1.0f }, lpK { 1.0f }, makeup { 1.0f }, ceiling { 1.0f }, mix { 1.0f }, compDb { 0.0f };
    bool hpOn { false }, lpOn { false }, listen { false };
    struct Frame { float key { 0.0f }, in { 0.0f }, out { 0.0f }, gain { 1.0f }; } frame;
};

namespace
{
    class SidechainPicture final : public juce::Component, public ExtraContentParamListener, private juce::Timer
    {
    public:
        explicit SidechainPicture (SidechainLimiterModule& m) : module (&m) { startTimerHz (30); }

        void paint (juce::Graphics& g) override
        {
            auto* m = mod();
            const auto look = LookPalette::current (juce::Colour (0xff6fd6ff), ThemeColours::Effect);
            const auto full = getLocalBounds().toFloat().reduced (2.0f);
            look.fillBackground (g, full);
            if (m == nullptr) return;
            auto r = area();
            const juce::Colour keyColour (0xffffb35c), cutColour (0xffff6b5e);

            g.setFont (juce::Font (juce::FontOptions (9.5f)));
            for (float d : { 0.0f, -12.0f, -24.0f, -36.0f, -48.0f })
            {
                const float y = yOf (d);
                g.setColour (look.grid.withAlpha (d == 0.0f ? 0.16f : 0.07f));
                g.fillRect (r.getX(), y - 0.5f, r.getWidth(), 1.0f);
                g.setColour (look.text.withAlpha (0.42f));
                g.drawText (juce::String ((int) d), juce::Rectangle<float> (full.getX() + 2.0f, y - 6.0f, 22.0f, 12.0f), juce::Justification::centredRight);
            }

            // the history: newest at the right
            const auto now = m->written.load (std::memory_order_acquire);
            const int n = juce::jmin (SidechainLimiterModule::kHistory - 4, (int) r.getWidth());
            juce::Path in, key, out, cut;
            const auto open = [&r] (juce::Path& p, float y) { p.startNewSubPath (r.getX(), y); };
            open (in, r.getBottom()); open (key, r.getBottom()); open (cut, r.getY());
            for (int i = 0; i < n; ++i)
            {
                const auto& f = m->history[(size_t) ((now - (juce::uint32) (n - i)) % SidechainLimiterModule::kHistory)];
                const float x = r.getX() + (float) i;
                in.lineTo (x, yOf (dbOf (f.in.load (std::memory_order_relaxed))));
                key.lineTo (x, yOf (dbOf (f.key.load (std::memory_order_relaxed))));
                const float y = yOf (dbOf (f.out.load (std::memory_order_relaxed)));
                if (i == 0) out.startNewSubPath (x, y); else out.lineTo (x, y);
                cut.lineTo (x, r.getY() + juce::jmin (1.0f, -dbOf (f.gain.load (std::memory_order_relaxed)) / 48.0f) * r.getHeight() * 0.72f);
            }
            in.lineTo (r.getRight(), r.getBottom()); in.closeSubPath();
            key.lineTo (r.getRight(), r.getBottom()); key.closeSubPath();
            cut.lineTo (r.getRight(), r.getY()); cut.closeSubPath();
            g.saveState();
            g.reduceClipRegion (r.toNearestInt());
            g.setColour (look.accent.withAlpha (0.20f)); g.fillPath (in);
            g.setColour (keyColour.withAlpha (0.30f)); g.fillPath (key);
            g.setColour (keyColour.withAlpha (0.75f)); g.strokePath (key, juce::PathStrokeType (1.0f));
            look.strokeGlowing (g, out, 1.5f);
            g.setColour (cutColour.withAlpha (0.28f)); g.fillPath (cut);
            g.setColour (cutColour.withAlpha (0.95f)); g.strokePath (cut, juce::PathStrokeType (1.3f));
            g.restoreState();

            // the threshold
            const float t = m->playedParameter ("threshold"), ty = yOf (t);
            const float dashes[] = { 5.0f, 4.0f };
            g.setColour (look.text.withAlpha (dragging ? 1.0f : 0.75f));
            g.drawDashedLine ({ r.getX(), ty, r.getRight(), ty }, dashes, 2, dragging ? 1.8f : 1.2f);

            // the gain now, in numbers and as a bar
            auto side = full.withLeft (r.getRight() + 5.0f).reduced (3.0f, 8.0f);
            g.setColour (look.text.withAlpha (0.85f));
            g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
            g.drawText (juce::String (shownCut, 1), side.removeFromTop (15.0f), juce::Justification::centred);
            g.setFont (juce::Font (juce::FontOptions (9.0f)));
            g.setColour (look.text.withAlpha (0.5f));
            g.drawText ("dB", side.removeFromTop (11.0f), juce::Justification::centred);
            side.removeFromTop (3.0f);
            const auto bar = side.withSizeKeepingCentre (12.0f, side.getHeight());
            g.setColour (look.grid.withAlpha (0.10f)); g.fillRoundedRectangle (bar, 3.0f);
            g.setColour (cutColour); g.fillRoundedRectangle (bar.withHeight (bar.getHeight() * juce::jlimit (0.0f, 1.0f, -shownCut / 30.0f)), 3.0f);

            // what is what
            g.setFont (juce::Font (juce::FontOptions (9.5f)));
            float x = r.getX() + 4.0f;
            const auto label = [&] (const juce::String& s, juce::Colour c) { g.setColour (c); g.drawText (s, juce::Rectangle<float> (x, r.getBottom() - 13.0f, 70.0f, 12.0f), juce::Justification::centredLeft); x += 14.0f + (float) s.length() * 5.2f; };
            label ("Side In", keyColour); label ("Audio Out", look.accent); label ("Gain", cutColour);
            g.setColour (look.text.withAlpha (0.8f));
            g.drawText (juce::String (t, 1) + " dB", juce::Rectangle<float> (r.getRight() - 62.0f, ty - 13.0f, 58.0f, 12.0f), juce::Justification::centredRight);
        }

        void mouseDown (const juce::MouseEvent& e) override { dragging = true; mouseDrag (e); }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (auto* m = mod())
            {
                m->setParameter ("threshold", juce::jlimit (-60.0f, 6.0f, std::round (dbAt (e.position.y) * 10.0f) * 0.1f));
                if (paramValuesChangedByContent) paramValuesChangedByContent();
                repaint();
            }
        }
        void mouseUp (const juce::MouseEvent&) override { dragging = false; repaint(); }
        void mouseMove (const juce::MouseEvent&) override { setMouseCursor (juce::MouseCursor::UpDownResizeCursor); }

    private:
        static constexpr float kTop = 6.0f, kBottom = -60.0f;
        SidechainLimiterModule* mod() const { return dynamic_cast<SidechainLimiterModule*> (module.get()); }
        juce::Rectangle<float> area() const { return getLocalBounds().toFloat().reduced (2.0f).withTrimmedLeft (28.0f).withTrimmedRight (46.0f).reduced (0.0f, 6.0f); }
        static float dbOf (float x) { return x > 1.0e-6f ? 20.0f * std::log10 (x) : -120.0f; }
        float yOf (float d) const { const auto r = area(); return juce::jmap (juce::jlimit (kBottom, kTop, d), kBottom, kTop, r.getBottom(), r.getY()); }
        float dbAt (float y) const { const auto r = area(); return juce::jmap (y, r.getBottom(), r.getY(), kBottom, kTop); }

        void timerCallback() override
        {
            auto* m = mod();
            if (m == nullptr) return;
            const auto now = m->written.load (std::memory_order_acquire);
            const float t = m->playedParameter ("threshold");
            if (now == seen && t == seenThreshold) return;
            float low = 1.0f;
            for (juce::uint32 i = 0; i < juce::jmin ((juce::uint32) 8, now - seen); ++i)
                low = juce::jmin (low, m->history[(size_t) ((now - 1 - i) % SidechainLimiterModule::kHistory)].gain.load (std::memory_order_relaxed));
            const float cut = juce::jmax (-99.0f, dbOf (low));
            shownCut = cut < shownCut ? cut : shownCut + (cut - shownCut) * 0.2f;
            if (shownCut > -0.05f) shownCut = 0.0f;
            seen = now; seenThreshold = t;
            repaint();
        }

        juce::WeakReference<SynthModule> module;
        juce::uint32 seen { 0 };
        float seenThreshold { 0.0f }, shownCut { 0.0f };
        bool dragging { false };
    };
}

std::unique_ptr<juce::Component> SidechainLimiterModule::createExtraContentComponent() { return std::make_unique<SidechainPicture> (*this); }

AQUANODE_REGISTER_MODULE (SidechainLimiterModule, SidechainLimiterModule::descriptor)
