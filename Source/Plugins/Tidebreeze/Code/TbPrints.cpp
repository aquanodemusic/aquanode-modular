// Aquanode Modular - Tidebreeze
// (7.6.1) Waves written down as fitted recipes. Each one was fitted, by optimization, to a recording of the sound it
// remakes, and holds only what a spectral recipe needs - no audio:
//
//   curves   how the level moves from the attack to the end of the loop (up to 16 of them, in dB)
//   bands    one round each of the first 24 harmonics, then a sixth of an octave each: a level, the curve it follows, how
//            sharp its partials are, how alike left and right are, and the seed of its random swelling (of 256 the one
//            that swells most like the recording)
//   lines    the strongest partials: a frequency, a curve, a level, a phase
//
// The wave is worked out from that when it is first played, like Tidebreeze's other waves.
#include "TbWaves.h"

namespace tb
{
namespace
{
    #include "TbPrints.inl"

    constexpr double kPrintRate = 24000.0;
    constexpr int kPrintHarmonics = 24;

    // the recipe's numbers: six bits a character, the lowest first
    struct PrintReader
    {
        const char* p;
        juce::uint32 hold = 0;
        int have = 0;
        int bits (int n)
        {
            while (have < n)
            {
                const char c = *p != 0 ? *p++ : 'A';
                const int v = c >= 'a' ? c - 'a' + 26 : c >= 'A' ? c - 'A' : c >= '0' ? c - '0' + 52 : c == '+' ? 62 : 63;
                hold |= (juce::uint32) v << have;
                have += 6;
            }
            const int v = (int) (hold & ((1u << n) - 1u));
            hold >>= n;
            have -= n;
            return v;
        }
        int step (int k) { int q = 0; while (q < 64 && bits (1) != 0) ++q; return (q << k) | bits (k); }     // (Rice code)
    };

    struct PrintBand { double from = 0, to = 0, centre = 0; int level = -127, curve = 0; float offset = 0, width = 1, flat = 0, alike = 0; juce::uint32 seed = 0; };
    struct PrintLine { int bin = 0, curve = 0; float level = 0, phase = 0; };

    void readBands (PrintReader& in, std::vector<PrintBand>& bands, double f0, int curveBits)
    {
        static const float widths[16] = { 0.3f, 0.45f, 0.7f, 1.0f, 1.5f, 2.2f, 3.3f, 5.0f, 7.5f, 11.0f, 16.0f, 24.0f, 36.0f, 54.0f, 80.0f, 120.0f };
        static const float offsets[16] = { -6.0f, -4.0f, -2.5f, -1.5f, -1.0f, -0.5f, -0.25f, 0.0f, 0.25f, 0.5f, 1.0f, 1.5f, 2.5f, 4.0f, 6.0f, 9.0f };
        static const float flats[8] = { 0.0f, 0.001f, 0.004f, 0.015f, 0.05f, 0.15f, 0.4f, 1.0f };
        const double sixth = std::pow (2.0, 1.0 / 6.0), top = 11900.0;
        std::vector<double> e { std::min (24.0, f0 * 0.375 - 1.0), f0 * 0.375, f0 * 0.75 };
        for (int k = 1; k <= kPrintHarmonics; ++k) e.push_back (f0 * (k + 0.5));
        while (e.back() * sixth < 11500.0) e.push_back (e.back() * sixth);
        e.push_back (top);
        e.erase (std::remove_if (e.begin(), e.end(), [top] (double v) { return v > top; }), e.end());
        for (int b = 0; b + 1 < (int) e.size(); ++b)
        {
            PrintBand d;
            d.from = e[(size_t) b]; d.to = e[(size_t) b + 1];
            d.centre = b == 0 ? 0.0 : b == 1 ? f0 * 0.5 : b <= kPrintHarmonics + 1 ? f0 * (b - 1) : -1.0;       // (-1: every harmonic in it)
            d.level = -in.bits (7);
            if (d.level > -127)
            {
                d.curve = in.bits (curveBits);
                d.offset = offsets[in.bits (4)]; d.width = widths[in.bits (4)]; d.flat = flats[in.bits (3)];
                d.alike = (float) (in.bits (4) - 7) / 7.0f;
                d.seed = 1u + (juce::uint32) b * 7919u + (juce::uint32) in.bits (8) * 104729u;
            }
            bands.push_back (d);
        }
    }

    Zone renderPrint (const PrintWave& print, bool& oneShot)
    {
        using Cx = std::complex<float>;
        PrintReader in { print.recipe };
        const bool right = in.bits (1) != 0;
        oneShot = in.bits (1) != 0;
        in.bits (1);
        const int order = 13 + in.bits (3);
        const double f0 = 32.7032 * (double) (1 << in.bits (3));
        const int N = in.bits (19), loopStart = in.bits (19), fade = (int) (in.bits (7) * 0.004 * kPrintRate);
        const float level = -8.0f - 0.25f * (float) in.bits (6);
        const int even = in.bits (6), curves = in.bits (5) + 1, rise = (int) (in.bits (6) * 0.002 * kPrintRate);
        const bool steep = in.bits (1) != 0;
        int curveBits = 0;
        while ((1 << curveBits) < curves) ++curveBits;
        const float loudest = dbToGain (12.0f - (float) in.bits (7));

        // the curves' points: close together at the start, then evenly spread
        const double length = N / kPrintRate;
        std::vector<int> at;
        for (double t : { 0.0, 0.012, 0.03, 0.07, 0.15, 0.3, 0.6 }) if (t < length / even * 0.9) at.push_back ((int) std::lround (t * kPrintRate));
        for (int i = 1; i <= even; ++i) at.push_back ((int) std::lround (length * i / even * kPrintRate));
        std::vector<std::vector<float>> curve ((size_t) curves, std::vector<float> (at.size()));
        for (auto& c : curve) for (auto& v : c) v = -(float) in.bits (6);

        std::vector<PrintBand> bands;
        readBands (in, bands, f0, curveBits);
        std::vector<PrintLine> lines ((size_t) in.bits (8));
        const int rice = in.bits (4);
        int bin = 0;
        for (auto& l : lines)
        {
            l.bin = bin += in.step (rice);
            l.curve = in.bits (curveBits);
            l.level = loudest * dbToGain (-(float) in.bits (6));
            l.phase = kTwoPi * (float) in.bits (5) / 32.0f;
        }

        const int M = 1 << order;           // (after so many samples a long wave's noise comes round again)
        const double hz = kPrintRate / M;
        juce::dsp::FFT fft (order);
        std::vector<Cx> spec ((size_t) M), wave ((size_t) M);
        std::vector<double> shape;
        std::vector<float> out ((size_t) N, 0.0f);

        // two curves at a time: the one's sound in the real part, the other's in the imaginary
        for (int pair = 0; pair < curves; pair += 2)
        {
            std::fill (spec.begin(), spec.end(), Cx());
            bool any = false;
            auto put = [&] (int k, Cx s, bool second)
            {
                if (k <= 0 || k >= M / 2) return;
                const Cx mirrored = std::conj (s), i (0.0f, 1.0f);
                spec[(size_t) k] += second ? i * s : s;
                spec[(size_t) (M - k)] += second ? i * mirrored : mirrored;
                any = true;
            };
            for (const auto& b : bands)
            {
                if (b.level <= -127 || (b.curve & ~1) != pair) continue;
                const int k0 = (int) std::ceil (b.from / hz), k1 = (int) std::ceil (b.to / hz), n = k1 - k0;
                if (n < 1) continue;
                shape.assign ((size_t) n, 1.0);
                double sum = 0.0;
                for (int k = 0; k < n; ++k)
                {
                    const double f = (k0 + k) * hz;
                    double d = 0.0;
                    if (b.centre > 0.0) d = f - b.centre - b.offset;
                    else if (b.centre < 0.0) d = f - std::max (1.0, std::round (f / f0)) * f0 * (1.0 + b.offset / std::sqrt (b.from * b.to));
                    if (b.centre != 0.0) shape[(size_t) k] = std::exp (-std::abs (d) / b.width);
                    sum += shape[(size_t) k];
                }
                const double power = std::pow (10.0, b.level * 0.1) * 0.5;
                const float common = std::sqrt (std::abs (b.alike)) * (right && b.alike < 0.0f ? -1.0f : 1.0f), own = std::sqrt (1.0f - std::abs (b.alike));
                Rng rng (b.seed);
                for (int k = 0; k < n; ++k)
                {
                    float u[6];
                    for (auto& v : u) v = rng.uni();
                    auto draw = [&u] (int j) { return std::polar (std::sqrt (-std::log (1.0f - u[j])), kTwoPi * u[j + 1]); };
                    const Cx g = common * draw (0) + own * draw (right ? 4 : 2);
                    const double s = (1.0 - b.flat) * shape[(size_t) k] / std::max (1.0e-300, sum) + b.flat / n;
                    put (k0 + k, g * (float) std::sqrt (power * s), (b.curve & 1) != 0);
                }
            }
            for (const auto& l : lines)
                if ((l.curve & ~1) == pair) put (l.bin, std::polar (l.level * 0.5f, l.phase), (l.curve & 1) != 0);
            if (! any) continue;

            fft.perform (spec.data(), wave.data(), true);
            for (int part = 0; part < 2 && pair + part < curves; ++part)
            {
                const auto& c = curve[(size_t) (pair + part)];
                for (size_t s = 0; s + 1 < at.size(); ++s)
                {
                    const int a = at[s], b = std::min (N, at[s + 1]);
                    const double ratio = std::exp ((c[s + 1] - c[s]) * 0.11512925 / std::max (1, at[s + 1] - a));
                    double g = (double) dbToGain (c[s]) * M;
                    for (int n = a; n < b; ++n)
                    {
                        const auto& w = wave[(size_t) (n & (M - 1))];
                        out[(size_t) n] += (float) g * (part == 0 ? w.real() : w.imag());
                        g *= ratio;
                    }
                }
            }
        }

        for (int n = 0; n < std::min (rise, N); ++n)          // the first moments of the note
        {
            const float x = (float) n / (float) rise;
            out[(size_t) n] *= steep ? x * x : x;
        }

        // the loop's end into its start, as fromSample does
        Zone z;
        z.rootHz = midiToHz ((float) print.root);
        z.topNote = (float) print.top;
        z.loopStart = z.loopEnd = N;
        if (oneShot)
            for (int i = 0; i < 256; ++i) out[(size_t) (N - 1 - i)] *= (float) i / 256.0f;
        else
        {
            z.loopStart = loopStart;
            const int nX = juce::jlimit (0, std::min (loopStart, (N - loopStart) / 2), fade);
            double xy = 0.0, xx = 0.0, yy = 0.0;
            for (int i = 0; i < nX; ++i)
            {
                const double x = out[(size_t) (N - nX + i)], y = out[(size_t) (loopStart - nX + i)];
                xy += x * y; xx += x * x; yy += y * y;
            }
            const float power = juce::jlimit (0.0f, 1.0f, 1.0f - (xx > 0.0 && yy > 0.0 ? (float) (xy / std::sqrt (xx * yy)) : 0.0f));
            for (int i = 0; i < nX; ++i)
            {
                const float t = (float) i / (float) nX, th = t * kPi * 0.5f;
                out[(size_t) (N - nX + i)] = out[(size_t) (N - nX + i)] * ((1.0f - power) * (1.0f - t) + power * std::cos (th))
                                           + out[(size_t) (loopStart - nX + i)] * ((1.0f - power) * t + power * std::sin (th));
            }
        }
        const float g = dbToGain (level) / std::max (1.0e-9f, rmsOf (out, oneShot ? 0 : loopStart, N));
        for (auto& v : out) v *= g;
        z.levels.push_back (std::move (out));
        for (int L = 1; L <= 6; ++L)
        {
            const auto& prev = z.levels.back();
            if ((int) prev.size() < 256) break;
            z.levels.push_back (halve (prev, z.loopStart >> (L - 1), z.loopEnd >> (L - 1), ! oneShot));
        }
        return z;
    }
}

// Dolphin Vox's clacks: the trains of the recording's middle C, as far apart as they are there
static WaveSpec dolphinClacks()
{
    WaveSpec s; s.seed = 761;
    s.eventType = 4; s.eventsReplaceTone = true;
    s.trains = { {  1.10f, 10, 43.0f, 46.0f, { -20, -14, -14, -22 } },
                 {  3.08f, 14, 57.0f, 63.0f, { -15, -13, -12, -17 } },
                 {  4.22f, 14, 71.0f, 70.5f, { -14, -12, -11, -26 } },
                 {  6.33f, 41, 70.0f, 66.0f, { -13, -11,  -7,  -5 } },
                 {  9.80f, 22, 67.0f, 65.0f, {  -4,  -5,  -1,   1 } },
                 { 13.31f, 11, 64.0f, 66.0f, {   4,   0,  -1,  -1 } },
                 { 14.69f, 11, 67.0f, 68.0f, {   0,  -2,  -3,  -4 } },
                 { 16.04f, 32, 66.0f, 71.0f, {  -4,   3,  -7, -10 } } };
    s.attackSec = 4.0f; s.loopSec = 15.6f; s.xfadeSec = 0.1f; s.attackRise = 0.001f;
    return s;
}

int printWaveIndex (const juce::String& name)
{
    for (int i = 0; i < (int) std::size (kPrints); ++i) if (name == kPrints[i].name) return i;
    return name == "Dolphin Clacks" ? (int) std::size (kPrints) : -1;
}

const char* printWaveName (int index)
{
    return juce::isPositiveAndBelow (index, (int) std::size (kPrints)) ? kPrints[index].name : index == (int) std::size (kPrints) ? "Dolphin Clacks" : "";
}

WavePtr renderPrintWave (int index)
{
    auto wave = std::make_shared<Wave>();
    if (index == (int) std::size (kPrints))
    {
        // softer from the F sharp above middle C on, and gone over the next one, as in the recording (the preset plays the
        // clacks with a pitch slope of 0.2: a key is a fifth of a semitone here)
        *wave = *render (dolphinClacks(), 32000.0);
        wave->zones.push_back (wave->zones.front());
        for (auto& l : wave->zones[1].levels) for (auto& v : l) v *= 0.45f;
        Zone none;
        none.levels.assign (1, std::vector<float> (4096, 0.0f));
        none.loopEnd = 4096;
        wave->zones.push_back (std::move (none));
        wave->zones[0].topNote = 61.3f;
        wave->zones[1].topNote = 63.7f;
        return wave;
    }
    wave->renderRate = kPrintRate;
    // (the entries of one name are its zones, from low to high)
    for (int i = index; juce::isPositiveAndBelow (i, (int) std::size (kPrints)) && juce::String (kPrints[i].name) == kPrints[index].name; ++i)
        wave->zones.push_back (renderPrint (kPrints[i], wave->oneShot));
    return wave;
}
}
