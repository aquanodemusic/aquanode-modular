//==============================================================================
// Spectral Volume Imprint (7.6.1) - Audio In keeps its sound, Imprint In gives
// it its volume, band by band.
//
//   Copy     each band of Audio In is brought to the level the same band has in
//            Imprint In
//   Follow   each band keeps its own level and only moves with Imprint In's:
//            full where that band is at its loudest, down as it falls
//   Duck     the opposite: a band goes down by as much as Imprint In's stands
//            over Threshold
//
// Both sounds are measured in the same bands (even in pitch, 4 to 1024 of them
// between Low and High) over one FFT, a quarter of it apart; the bands' gains,
// joined up smoothly, go onto Audio In's spectrum. FFT on Auto: 2048 samples up
// to 64 bands, 4096 for 128 and 256, 8192 for 512 and 1024 - a longer one tells
// deep tones further apart and is slower with drums. It comes out one FFT late
// (from 4096 on a quarter more), which the module reports.
//==============================================================================
#include "../../Core/ModuleCore.h"
#include "../../Shared/LookPalette.h"

using namespace aquanode;

namespace
{
    // Two stereo sounds in, one out: each stereo sound goes through one complex transform, left as its real and
    // right as its imaginary part, so a frame is three of them. The gains are real and the same for both sides,
    // so they go onto that spectrum as it is. A large frame is done in four parts, a quarter of a hop apart, so
    // that no single sample has to carry all of it.
    class ImprintStft
    {
    public:
        static constexpr int kMostLog = 13, kMost = 1 << kMostLog, kRing = 2 * kMost, kMostBins = kMost / 2 + 1;

        void prepare()
        {
            for (auto* v : { &cosT, &sinT, &re, &im }) v->assign ((size_t) kMost, 0.0f);
            for (int half = 1; half < kMost; half *= 2)
                for (int k = 0; k < half; ++k)
                {
                    const double a = juce::MathConstants<double>::pi * (double) k / (double) half;
                    cosT[(size_t) (half + k)] = (float) std::cos (a);
                    sinT[(size_t) (half + k)] = (float) -std::sin (a);
                }
            turned.resize ((size_t) kMost);
            for (int i = 0; i < kMost; ++i)
            {
                int r = 0;
                for (int b = 0; b < kMostLog; ++b) r |= ((i >> b) & 1) << (kMostLog - 1 - b);
                turned[(size_t) i] = r;
            }
            for (auto& r : in) r.assign ((size_t) kRing, 0.0f);
            for (auto& r : out) r.assign ((size_t) kRing, 0.0f);
            for (auto& p : power) p.assign ((size_t) kMostBins, 0.0f);
            gains.assign ((size_t) kMostBins, 1.0f);
            window.assign ((size_t) kMost, 0.0f);
            const int was = log;
            log = 0;
            setSize (was);
        }
        void reset()
        {
            for (auto& r : in) std::fill (r.begin(), r.end(), 0.0f);
            for (auto& r : out) std::fill (r.begin(), r.end(), 0.0f);
            t = count = 0;
            part = kNoPart;
        }

        // (while it plays: what is still ringing out of the old size fades under the first frames of the new one)
        void setSize (int newLog)
        {
            newLog = juce::jlimit (10, kMostLog, newLog);
            if (newLog == log) return;
            log = newLog; n = 1 << log; hop = n / 4;
            for (int i = 0; i < n; ++i)
                window[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) n);
            count = 0;
            part = kNoPart;
        }
        int size() const { return n; }
        int bins() const { return n / 2 + 1; }
        int hopSize() const { return hop; }
        static bool inParts (int sizeLog) { return sizeLog > 11; }
        static int latencyOf (int sizeLog) { const int size = 1 << sizeLog; return inParts (sizeLog) ? size + size / 4 : size; }

        // one sample of each; `fill (powerA, powerB, gains)` sets every bin's gain when a frame is due (power: both
        // sides' squared magnitudes)
        template <typename Fill>
        StereoFrame process (const StereoFrame& a, const StereoFrame& b, Fill&& fill)
        {
            const auto w = (size_t) (t & (kRing - 1));
            in[0][w] = a[0]; in[1][w] = a[1]; in[2][w] = b[0]; in[3][w] = b[1];
            const StereoFrame y { out[0][w], out[1][w] };
            out[0][w] = out[1][w] = 0.0f;
            ++t;
            ++count;
            if (part != kNoPart && count == part * hop / 4) { run (part, fill); part = part == 3 ? kNoPart : part + 1; }
            if (count >= hop)
            {
                count = 0;
                from = t - n;
                run (0, fill);
                part = 1;
                if (! inParts (log)) { for (int p = 1; p < 4; ++p) run (p, fill); part = kNoPart; }
            }
            t &= 0x3fffffff;
            return y;
        }

    private:
        static constexpr int kNoPart = -1;

        template <typename Fill>
        void run (int which, Fill& fill)
        {
            if (which == 0) { load (2); transform (re.data(), im.data()); measure (power[1]); }
            else if (which == 1) { load (0); transform (re.data(), im.data()); measure (power[0]); }
            else if (which == 2) fill (power[0].data(), power[1].data(), gains.data());
            else
            {
                re[0] *= gains[0]; im[0] *= gains[0];
                re[(size_t) n / 2] *= gains[(size_t) n / 2]; im[(size_t) n / 2] *= gains[(size_t) n / 2];
                for (int k = 1; k < n / 2; ++k)
                {
                    const float g = gains[(size_t) k];
                    re[(size_t) k] *= g; im[(size_t) k] *= g;
                    re[(size_t) (n - k)] *= g; im[(size_t) (n - k)] *= g;
                }
                transform (im.data(), re.data());   // (its two parts swapped: the way back)
                const float scale = 1.0f / (1.5f * (float) n);   // (the squares of the windows, 75 % over one another: 1.5)
                const int to = from + latencyOf (log);
                for (int i = 0; i < n; ++i)
                {
                    const auto o = (size_t) ((to + i) & (kRing - 1));
                    out[0][o] += re[(size_t) i] * window[(size_t) i] * scale;
                    out[1][o] += im[(size_t) i] * window[(size_t) i] * scale;
                }
            }
        }
        void load (int first)
        {
            const auto &l = in[(size_t) first], &r = in[(size_t) first + 1];
            for (int i = 0; i < n; ++i)
            {
                const auto s = (size_t) ((from + i) & (kRing - 1));
                re[(size_t) i] = l[s] * window[(size_t) i];
                im[(size_t) i] = r[s] * window[(size_t) i];
            }
        }
        void measure (std::vector<float>& p)
        {
            for (int k = 0; k <= n / 2; ++k)
            {
                const auto a = (size_t) k, b = (size_t) ((n - k) & (n - 1));
                p[a] = 0.5f * (re[a] * re[a] + im[a] * im[a] + re[b] * re[b] + im[b] * im[b]);
            }
        }
        void transform (float* x, float* y)
        {
            const int down = kMostLog - log;
            for (int i = 0; i < n; ++i)
                if (const int j = turned[(size_t) i] >> down; j > i) { std::swap (x[i], x[j]); std::swap (y[i], y[j]); }
            for (int half = 1; half < n; half *= 2)
            {
                const float *c = cosT.data() + half, *s = sinT.data() + half;
                for (int at = 0; at < n; at += 2 * half)
                {
                    float *x0 = x + at, *y0 = y + at, *x1 = x0 + half, *y1 = y0 + half;
                    for (int k = 0; k < half; ++k)
                    {
                        const float a = x1[k] * c[k] - y1[k] * s[k], b = x1[k] * s[k] + y1[k] * c[k];
                        x1[k] = x0[k] - a; y1[k] = y0[k] - b;
                        x0[k] += a; y0[k] += b;
                    }
                }
            }
        }

        std::vector<float> cosT, sinT, re, im, window, gains;
        std::vector<int> turned;
        std::array<std::vector<float>, 4> in;
        std::array<std::vector<float>, 2> out, power;
        int log { 11 }, n { 2048 }, hop { 512 }, t { 0 }, count { 0 }, part { kNoPart }, from { 0 };
    };
}

class SpecVolumeImprintModule final : public SynthModule
{
public:
    enum Mode { mCopy, mFollow, mDuck };
    enum P { pMode, pAmount, pBands, pThreshold, pAttack, pRelease, pBlur, pLow, pHigh, pBoost, pCut, pGain, pMix, pFft };
    static constexpr int kMostBands = 1024;
    static constexpr int kChoices[] = { 4, 6, 8, 12, 16, 24, 32, 48, 64, 128, 256, 512, 1024 };
    static constexpr int kNumChoices = (int) std::size (kChoices);

    static ModuleDescriptor descriptor()
    {
        ModuleDescriptor d;
        d.typeId = "fx.specvolumeimprint";
        d.displayName = "Spectral Volume Imprint";
        d.description = "Puts the volume of Imprint In onto Audio In, band by band: a sidechain for every frequency. Audio In keeps its own sound.";
        d.section = ModuleSection::Effect;
        d.sidebarOrder = 40;
        d.searchKeywords = "spectral volume imprint sidechain band multiband envelope copy transfer match vocoder duck level shape fft bins";
        d.sockets = { audioIn ("audioIn", "Audio In"), audioIn ("imprintIn", "Imprint In"), audioOut ("audioOut", "Audio Out") };
        juce::StringArray bands;
        for (int n : kChoices) bands.add (juce::String (n));
        d.params = {
            makeCombo  ("mode", "Mode", { "Copy", "Follow", "Duck" }, 0, 0, 2),
            makeRotary ("amount", "Amount", 0.0f, 200.0f, 100.0f, 0, "%"),
            makeCombo  ("bands", "Bands", bands, 5, 0, 2),
            makeRotary ("threshold", "Threshold", -80.0f, 0.0f, -40.0f, 0, "dB").visibleWhen ("mode", 2.0f),
            makeRotary ("attack", "Attack", 0.0f, 500.0f, 5.0f, 0, "ms"),
            makeRotary ("release", "Release", 0.0f, 2000.0f, 60.0f, 0, "ms"),
            makeRotary ("blur", "Blur", 0.0f, 100.0f, 10.0f, 1, "%"),
            makeRotary ("low", "Low", 20.0f, 2000.0f, 40.0f, 1, "Hz", true),
            makeRotary ("high", "High", 1000.0f, 20000.0f, 18000.0f, 1, "Hz", true),
            makeRotary ("boost", "Most Boost", 0.0f, 60.0f, 24.0f, 1, "dB"),
            makeRotary ("cut", "Most Cut", 0.0f, 96.0f, 72.0f, 1, "dB"),
            makeRotary ("gain", "Gain", -24.0f, 24.0f, 0.0f, 2, "dB"),
            makeRotary ("mix", "Mix", 0.0f, 100.0f, 100.0f, 2, "%"),
            makeCombo  ("fft", "FFT", { "Auto", "1024", "2048", "4096", "8192" }, 0, 1, 2)
        };
        return d;
    }

    VoiceMode voiceMode() const override { return VoiceMode::Global; }
    int latencySamples() const override
    {
        return ImprintStft::latencyOf (sizeLogFor (bandsFor (getParameterBase (pBands)), getParameterBase (pFft)));
    }
    double silenceMemorySeconds() const override { return 1.0; }

    void prepare (double sr) override { SynthModule::prepare (sr); stft.prepare(); lastBands = -1; reset(); }
    void reset() override
    {
        stft.reset();
        for (auto& r : dry) std::fill (std::begin (r), std::end (r), 0.0f);
        dryAt = 0;
        std::fill (std::begin (levelA), std::end (levelA), kFloor);
        std::fill (std::begin (levelB), std::end (levelB), kFloor);
        std::fill (std::begin (loudest), std::end (loudest), kFloor);
        std::fill (std::begin (bandGain), std::end (bandGain), 0.0f);
    }

    void blockStart() override
    {
        // (as latencySamples says: by the menus themselves, not by a cable onto them)
        const int size = sizeLogFor (bandsFor (getParameterBase (pBands)), getParameterBase (pFft));
        late = ImprintStft::latencyOf (size);
        if (stft.size() != 1 << size) { stft.setSize (size); lastBands = lastBands > 0 ? -lastBands : lastBands; }
    }

    void processSample (const StereoFrame* in, StereoFrame* out) override
    {
        const auto wet = stft.process (in[0], in[1], [this] (const float* a, const float* b, float* gains) { frame (a, b, gains); });
        for (int c = 0; c < 2; ++c) dry[c][dryAt] = in[0][(size_t) c];
        const int then = (dryAt - late) & (kDry - 1);
        dryAt = (dryAt + 1) & (kDry - 1);
        const float mix = param (pMix) * 0.01f;
        for (int c = 0; c < 2; ++c) out[0][(size_t) c] = dry[c][then] + (wet[(size_t) c] - dry[c][then]) * mix;
    }

    std::unique_ptr<juce::Component> createExtraContentComponent() override;
    int extraContentHeight() const override { return 170; }
    int preferredModuleWidth() const override { return 520; }

    // for the picture: per band, dB
    std::atomic<float> shownA[kMostBands] {}, shownB[kMostBands] {}, shownGain[kMostBands] {};
    std::atomic<int> shownBands { 24 };
    std::atomic<float> shownLow { 40.0f }, shownHigh { 18000.0f };
    std::atomic<juce::uint32> shownTick { 0 };

private:
    static constexpr float kFloor = -120.0f;

    static constexpr int kDry = 16384;

    static int bandsFor (float choice) { return kChoices[juce::jlimit (0, kNumChoices - 1, (int) (choice + 0.5f))]; }
    static int sizeLogFor (int bands, float choice)
    {
        const int c = juce::jlimit (0, 4, (int) (choice + 0.5f));
        return c > 0 ? 9 + c : bands <= 64 ? 11 : bands <= 256 ? 12 : 13;
    }

    void frame (const float* powerA, const float* powerB, float* gains)
    {
        const int n = bandsFor (param (pBands)), bins = stft.bins();
        const float top = 0.48f * (float) sampleRate;
        const float low = juce::jmin (param (pLow), 0.25f * top), high = juce::jlimit (low * 2.0f, top, param (pHigh));
        if (n != lastBands || low != lastLow || high != lastHigh) layout (n, low, high);

        // both sounds' power in each band (left and right together)
        for (int s = 0; s < 2; ++s)
        {
            const float* sum = s == 0 ? powerA : powerB;
            auto* p2 = power[s];
            std::fill (p2, p2 + n, 0.0f);
            for (int b = 1; b < bins; ++b)
            {
                const float p = place[b];
                if (p <= -1.0f || p >= (float) n) continue;
                const int i = (int) std::floor (p);
                const float f = p - (float) i;
                if (i >= 0) p2[i] += sum[b] * (1.0f - f);
                if (i + 1 < n) p2[i + 1] += sum[b] * f;
            }
            // bands narrower than a bin (the lowest of many): what the bins either side of their middle have
            for (int i = 0; i < n && narrow[i]; ++i)
            {
                const int b0 = juce::jlimit (0, bins - 2, (int) middle[i]);
                const float f = middle[i] - (float) b0;
                p2[i] = juce::jmax (p2[i], (sum[b0] * (1.0f - f) + sum[b0 + 1] * f) * width[i]);
            }
        }

        const float dt = 1000.0f * (float) (stft.hopSize() / sampleRate);
        const auto k = [dt] (float ms) { return ms <= 0.5f * dt ? 1.0f : 1.0f - std::exp (-dt / ms); };
        const float up = k (param (pAttack)), down = k (param (pRelease)), slow = k (6000.0f);
        const int mode = juce::jlimit (0, 2, (int) (param (pMode) + 0.5f));
        const float amount = param (pAmount) * 0.01f, boost = param (pBoost), cut = param (pCut), threshold = param (pThreshold), gain = param (pGain);
        // the level of a full sine, 0 dB: its window's sum, a half of it, squared, and the bins it spreads over (1.5)
        const float size = (float) stft.size(), unit = 1.0f / (0.375f * size * size * 0.25f * 2.0f);
        auto& g = wanted;
        for (int i = 0; i < n; ++i)
        {
            const float a = juce::jmax (kFloor, 10.0f * std::log10 (power[0][i] * unit + 1.0e-13f));
            const float b = juce::jmax (kFloor, 10.0f * std::log10 (power[1][i] * unit + 1.0e-13f));
            levelA[i] += (a - levelA[i]) * (a > levelA[i] ? up : down);
            levelB[i] += (b - levelB[i]) * (b > levelB[i] ? up : down);
            loudest[i] = levelB[i] > loudest[i] ? levelB[i] : juce::jmax (-72.0f, loudest[i] + (levelB[i] - loudest[i]) * slow);
            float d = mode == mCopy ? (levelA[i] < -110.0f ? 0.0f : levelB[i] - levelA[i])
                    : mode == mFollow ? levelB[i] - loudest[i]
                    : -juce::jmax (0.0f, levelB[i] - threshold);
            // (a band with nothing left in Imprint In closes for good)
            if (mode == mCopy && levelB[i] <= -96.0f) d = juce::jmin (d, -cut);
            g[i] = juce::jlimit (-cut, boost, d) * amount;
        }
        // the neighbours' gains into one another
        if (const float blur = param (pBlur) * 0.01f; blur > 0.001f && n > 64)
            soften (g, n, 0.5f * blur * blur * blur * (float) n);   // (a little is little: single harmonics stay apart)
        else if (blur > 0.001f)
        {
            const int passes = 1 + (int) (blur * (float) n * 0.25f);
            const float side = juce::jmin (0.25f, blur * (float) n * 0.25f / (float) passes);
            for (int p = 0; p < passes; ++p)
            {
                float before = g[0];
                for (int i = 0; i < n; ++i)
                {
                    const float here = g[i], next = g[juce::jmin (n - 1, i + 1)];
                    g[i] = here + side * (before + next - 2.0f * here);
                    before = here;
                }
            }
        }
        for (int i = 0; i < n; ++i)
        {
            bandGain[i] = g[i];
            shownA[i].store (levelA[i], std::memory_order_relaxed);
            shownB[i].store (levelB[i], std::memory_order_relaxed);
            shownGain[i].store (g[i], std::memory_order_relaxed);
        }
        shownTick.fetch_add (1, std::memory_order_relaxed);

        for (int b = 0; b < bins; ++b)
        {
            const float p = juce::jlimit (0.0f, (float) (n - 1), place[b]);
            const int i = juce::jmin (n - 2, (int) p);
            const float f = p - (float) i, d = bandGain[i] + (bandGain[i + 1] - bandGain[i]) * f;
            gains[b] = std::pow (10.0f, (d + gain) * 0.05f);
        }
    }

    // the same for many bands: as wide (its spread, squared, in bands), to and fro twice, however many there are
    static void soften (float* g, int n, float spread)
    {
        const float s = 0.5f * spread, a = ((s + 1.0f) - std::sqrt (2.0f * s + 1.0f)) / s;
        for (int twice = 0; twice < 2; ++twice)
        {
            float y = g[0];
            for (int i = 0; i < n; ++i) g[i] = y = g[i] + (y - g[i]) * a;
            y = g[n - 1];
            for (int i = n; --i >= 0;) g[i] = y = g[i] + (y - g[i]) * a;
        }
    }

    void layout (int n, float low, float high)
    {
        // (a new number of bands: the levels start where the bands now nearest stood; below 0: a new FFT, the same bands)
        lastBands = std::abs (lastBands);
        if (lastBands > 1 && lastBands != n)
            for (float* v : { levelA, levelB, loudest })
            {
                auto& was = wanted;
                std::copy (v, v + kMostBands, was);
                for (int i = 0; i < n; ++i) v[i] = was[juce::jlimit (0, lastBands - 1, (int) std::lround ((float) i * (float) (lastBands - 1) / (float) (n - 1)))];
            }
        lastBands = n; lastLow = low; lastHigh = high;
        const float octaves = std::log2 (high / low), binHz = (float) (sampleRate / stft.size());
        for (int b = 0; b < stft.bins(); ++b)
            place[b] = b == 0 ? -1.0f : std::log2 ((float) b * binHz / low) / octaves * (float) (n - 1);
        const float ratio = std::exp2 (octaves / (float) (n - 1));
        for (int i = 0; i < n; ++i)
        {
            const float hz = low * std::pow (ratio, (float) i);
            middle[i] = hz / binHz;
            width[i] = middle[i] * (ratio - 1.0f / ratio) * 0.5f;       // (its triangle's area, in bins)
            narrow[i] = width[i] < 1.0f;
            if (n > 64) width[i] = juce::jmax (1.0f, width[i]);       // (many bands: each at least a bin's level, for Threshold and the cut)
        }
        for (int i = n; i < kMostBands; ++i) { levelA[i] = levelB[i] = loudest[i] = kFloor; narrow[i] = false; }
        shownBands.store (n, std::memory_order_relaxed);
        shownLow.store (low, std::memory_order_relaxed);
        shownHigh.store (high, std::memory_order_relaxed);
    }

    ImprintStft stft;
    float dry[2][kDry] {};
    int dryAt { 0 }, lastBands { -1 }, late { 2048 };
    float lastLow { 0.0f }, lastHigh { 0.0f };
    float place[ImprintStft::kMostBins] {}, power[2][kMostBands] {}, wanted[kMostBands] {};
    float levelA[kMostBands] {}, levelB[kMostBands] {}, loudest[kMostBands] {}, bandGain[kMostBands] {}, middle[kMostBands] {}, width[kMostBands] {};
    bool narrow[kMostBands] {};
};

namespace
{
    // the bands: Imprint In's volume filled, Audio In's before as a line, and after it in the card's colour
    class ImprintPicture final : public juce::Component, private juce::Timer
    {
    public:
        explicit ImprintPicture (SpecVolumeImprintModule& m) : module (&m) { setInterceptsMouseClicks (false, false); startTimerHz (30); }

        void paint (juce::Graphics& g) override
        {
            auto* m = mod();
            const auto look = LookPalette::current (juce::Colour (0xff8ce8c8), ThemeColours::Effect);
            const auto full = getLocalBounds().toFloat().reduced (2.0f);
            look.fillBackground (g, full);
            if (m == nullptr) return;
            const auto r = full.reduced (8.0f).withTrimmedBottom (12.0f);
            const juce::Colour imprint (0xffffb35c);
            const int n = juce::jlimit (4, SpecVolumeImprintModule::kMostBands, m->shownBands.load());
            const auto yOf = [&r] (float d) { return juce::jmap (juce::jlimit (-90.0f, 6.0f, d), -90.0f, 6.0f, r.getBottom(), r.getY()); };
            for (float d : { 0.0f, -30.0f, -60.0f }) { g.setColour (look.grid.withAlpha (0.08f)); g.fillRect (r.getX(), yOf (d), r.getWidth(), 1.0f); }
            const float w = r.getWidth() / (float) n;
            juce::Path before;
            if (n <= 64)
                for (int i = 0; i < n; ++i)
                {
                    const auto x = r.getX() + w * (float) i;
                    const auto& s = shown[(size_t) i];
                    const float gap = juce::jmin (3.0f, w * 0.16f);
                    g.setColour (imprint.withAlpha (0.34f));
                    g.fillRect (juce::Rectangle<float> (x + gap * 0.5f, yOf (s.b), w - gap, r.getBottom() - yOf (s.b)));
                    g.setColour (imprint.withAlpha (0.9f));
                    g.fillRect (x + gap * 0.5f, yOf (s.b), w - gap, 1.5f);
                    const float after = yOf (s.a + s.g);
                    g.setColour (look.accent);
                    g.fillRoundedRectangle (juce::Rectangle<float> (x + w * 0.32f, after, juce::jmax (1.5f, w * 0.36f), r.getBottom() - after), 1.0f);
                    const float y = yOf (s.a);
                    if (i == 0) before.startNewSubPath (x + w * 0.5f, y); else before.lineTo (x + w * 0.5f, y);
                }
            else
            {
                // many bands: as curves, the loudest of those that share a point
                const int points = juce::jlimit (16, n, (int) (r.getWidth() / 1.5f));
                juce::Path asked, after;
                for (int k = 0; k < points; ++k)
                {
                    const int i0 = k * n / points, i1 = juce::jmax (i0 + 1, (k + 1) * n / points);
                    float a = -120.0f, b = -120.0f, y = -120.0f;
                    for (int i = i0; i < i1; ++i)
                    {
                        const auto& s = shown[(size_t) i];
                        a = juce::jmax (a, s.a); b = juce::jmax (b, s.b); y = juce::jmax (y, s.a + s.g);
                    }
                    const float x = r.getX() + r.getWidth() * ((float) k + 0.5f) / (float) points;
                    if (k == 0) { before.startNewSubPath (x, yOf (a)); asked.startNewSubPath (x, yOf (b)); after.startNewSubPath (x, yOf (y)); }
                    else { before.lineTo (x, yOf (a)); asked.lineTo (x, yOf (b)); after.lineTo (x, yOf (y)); }
                }
                const auto under = [&] (juce::Path p, juce::Colour c)
                {
                    p.lineTo (p.getCurrentPosition().x, r.getBottom());
                    p.lineTo (r.getX() + 0.5f * r.getWidth() / (float) points, r.getBottom());
                    p.closeSubPath();
                    g.setColour (c);
                    g.fillPath (p);
                };
                under (asked, imprint.withAlpha (0.34f));
                under (after, look.accent.withAlpha (0.3f));
                g.setColour (imprint.withAlpha (0.9f));
                g.strokePath (asked, juce::PathStrokeType (1.2f));
                g.setColour (look.accent);
                g.strokePath (after, juce::PathStrokeType (1.4f));
            }
            g.setColour (look.text.withAlpha (0.65f));
            g.strokePath (before, juce::PathStrokeType (1.2f, juce::PathStrokeType::curved));

            g.setFont (juce::Font (juce::FontOptions (9.5f)));
            const float low = m->shownLow.load(), high = m->shownHigh.load(), octaves = std::log2 (high / low);
            g.setColour (look.text.withAlpha (0.45f));
            for (float hz : { 100.0f, 1000.0f, 10000.0f })
                if (hz > low && hz < high)
                {
                    const float x = r.getX() + w * 0.5f + (r.getWidth() - w) * std::log2 (hz / low) / octaves;
                    g.drawText (hz < 1000.0f ? juce::String ((int) hz) : juce::String ((int) (hz / 1000.0f)) + "k", juce::Rectangle<float> (x - 16.0f, r.getBottom() + 1.0f, 32.0f, 12.0f), juce::Justification::centred);
                }
            float x = r.getX() + 2.0f;
            const auto label = [&] (const juce::String& s, juce::Colour c) { g.setColour (c); g.drawText (s, juce::Rectangle<float> (x, r.getY() - 5.0f, 90.0f, 12.0f), juce::Justification::centredLeft); x += 12.0f + 5.2f * (float) s.length(); };
            label ("Imprint In", imprint); label ("Audio In", look.text.withAlpha (0.75f)); label ("Audio Out", look.accent);
        }

    private:
        struct Band { float a { -120.0f }, b { -120.0f }, g { 0.0f }; };
        SpecVolumeImprintModule* mod() const { return dynamic_cast<SpecVolumeImprintModule*> (module.get()); }
        void timerCallback() override
        {
            auto* m = mod();
            if (m == nullptr) return;
            const auto tick = m->shownTick.load (std::memory_order_relaxed);
            if (tick == seen) return;
            seen = tick;
            for (int i = 0, n = juce::jlimit (4, SpecVolumeImprintModule::kMostBands, m->shownBands.load()); i < n; ++i)
            {
                auto& s = shown[(size_t) i];
                const auto ease = [] (float& v, float to) { v += (to - v) * (to > v ? 0.7f : 0.3f); };
                ease (s.a, m->shownA[i].load (std::memory_order_relaxed));
                ease (s.b, m->shownB[i].load (std::memory_order_relaxed));
                s.g += (m->shownGain[i].load (std::memory_order_relaxed) - s.g) * 0.5f;
            }
            repaint();
        }
        juce::WeakReference<SynthModule> module;
        std::array<Band, (size_t) SpecVolumeImprintModule::kMostBands> shown {};
        juce::uint32 seen { 0 };
    };
}

std::unique_ptr<juce::Component> SpecVolumeImprintModule::createExtraContentComponent() { return std::make_unique<ImprintPicture> (*this); }

AQUANODE_REGISTER_MODULE (SpecVolumeImprintModule, SpecVolumeImprintModule::descriptor)
