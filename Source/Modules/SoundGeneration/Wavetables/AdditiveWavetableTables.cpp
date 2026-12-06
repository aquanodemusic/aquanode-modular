// Aquanode Modular - Additive Wavetable (7.5.0): the tables - the kinds of sound to roll, the
// built-in wavetables measured partial by partial, the tools, and the state in a patch
#include "AdditiveWavetableTables.h"

int aqBuiltinTableCount (int group);
std::string aqBuiltinTableName (int group, int i);
std::vector<float> aqBuiltinTable (int group, int i, uint32_t seed, std::string& name);
std::vector<float> aqGrowlTableFrames (int type);

namespace aquanode::addwt
{
namespace
{
    constexpr double kPi = 3.14159265358979323846;
    constexpr int kH = kMaxPartials;

    // J_n(x), the Bessel function of the first kind (the trapezoid rule over a whole period
    // of its integral, exact to float for the orders and indices used here)
    double besselJ (int n, double x)
    {
        constexpr int m = 256;
        double s = 0.0;
        for (int k = 0; k < m; ++k)
        {
            const double t = 2.0 * kPi * (double) k / m;
            s += std::cos ((double) n * t - x * std::sin (t));
        }
        return s / m;
    }

    struct Rng
    {
        explicit Rng (juce::uint32 seed) : r ((juce::int64) seed * 2654435761u + 12345) {}
        float u() { return r.nextFloat(); }
        float range (float a, float b) { return a + (b - a) * r.nextFloat(); }
        int pick (int n) { return r.nextInt (juce::jmax (1, n)); }
        juce::Random r;
    };

    inline double gauss (double x) { return std::exp (-0.5 * x * x); }

    // the vowels' formants in Hz: A E I O U (and an "ee" for the talking set)
    const double kF1[6] = { 730, 530, 270, 570, 300, 730 }, kF2[6] = { 1090, 1840, 2290, 840, 870, 1090 }, kF3[6] = { 2440, 2480, 3010, 2410, 2240, 2440 };

    // a vowel position 0 .. 4 (A .. U) as a level over the harmonics of a note at refHz
    double vowelGain (double h, double pos, double refHz, double sharp)
    {
        const int i0 = juce::jlimit (0, 4, (int) pos);
        const double fr = juce::jlimit (0.0, 1.0, pos - i0);
        const double f1 = kF1[i0] + fr * (kF1[i0 + 1] - kF1[i0]), f2 = kF2[i0] + fr * (kF2[i0 + 1] - kF2[i0]),
                     f3 = kF3[i0] + fr * (kF3[i0 + 1] - kF3[i0]);
        const double f = h * refHz, bw = 0.06 + 0.2 * (1.0 - sharp);
        auto peak = [f, bw] (double fc) { return gauss (std::log (f / fc) / bw); };
        return 0.04 + peak (f1) + 0.7 * peak (f2) + 0.35 * peak (f3);
    }

    // the level of harmonic h (1 ..) at time t (0 .. 1) in a table of a kind; a, b, c 0 .. 1
    using AmpFn = std::function<double (int h, double t)>;

    void fill (Table& out, int frames, const AmpFn& fn)
    {
        out.setFrames (frames);
        for (int f = 0; f < out.frames; ++f)
        {
            const double t = out.frames > 1 ? (double) f / (out.frames - 1) : 0.0;
            float* a = out.frame (f);
            for (int h = 1; h <= kH; ++h)
                a[h - 1] = (float) juce::jmax (0.0, fn (h, t));
            normalizeFrame (a);
        }
    }

    // keyframes of random levels, morphed between (the "dice" kinds)
    struct Keyframes
    {
        std::vector<std::vector<float>> k;
        double level (int h, double t) const
        {
            const double x = t * (double) (k.size() - 1);
            const int i0 = juce::jlimit (0, (int) k.size() - 1, (int) x), i1 = juce::jmin ((int) k.size() - 1, i0 + 1);
            const double fr = x - i0;
            return k[(size_t) i0][(size_t) (h - 1)] * (1.0 - fr) + k[(size_t) i1][(size_t) (h - 1)] * fr;
        }
    };

    //=== the sounds ==========================================================================
    enum Style
    {
        sHarmonicSeries = 0, sSineWalk, sSineStack, sBasicShapes, sPulseWidth, sLowPassSweep, sSyncSweep,
        sVowels, sOrgan, sFm, sCombSweep, sCloud, sDice, sOddEven, sFormant, sChord, sBell, sShimmer, sNumStyles
    };
    const char* const kStyleNames[sNumStyles] = {
        "Harmonic Series", "Sine Walk", "Sine Stack", "Basic Shapes", "Pulse Width", "Low-Pass Sweep", "Sync Sweep",
        "Vowels", "Organ Stops", "FM Spectrum", "Comb Sweep", "Spectral Cloud", "Additive Dice", "Odd to Even",
        "Formant Sweep", "Chord Partials", "Bell", "Shimmer" };

    enum Bass
    {
        bGrowl = 0, bYoi, bReese, bWobble, bScreech, bTalking, bMetalFm, bFold, bSubGrowl, bHoover, bLaser, bRiddim, bNumBass
    };
    const char* const kBassNames[bNumBass] = {
        "Growl", "Yoi", "Reese", "Wobble", "Screech", "Talking Bass", "Metal FM", "Fold Bass", "Sub Growl", "Hoover",
        "Laser", "Riddim Square" };

    double saw (int h) { return 1.0 / h; }
    double square (int h) { return h % 2 ? 1.0 / h : 0.0; }
    double triangle (int h) { return h % 2 ? 1.0 / ((double) h * h) : 0.0; }

    void makeStyle (Table& out, int style, Rng& r)
    {
        const double a = r.u(), b = r.u(), c = r.u();
        switch (style)
        {
            case sHarmonicSeries:
            {
                // a bump of harmonics (one to three of them, on its multiples) climbing the series, over a
                // quiet saw: the moving harmonic sweep of the classic tables
                const double top = 24.0 + 160.0 * a * a, wd = 0.45 + 4.0 * b * b, body = 0.15 * c;
                const int peaks = 1 + r.pick (3);
                fill (out, 32, [=] (int h, double t)
                {
                    const double fc = 1.0 + (top - 1.0) * t * t;
                    double v = body / h;
                    for (int q = 1; q <= peaks; ++q) v += gauss ((h - fc * q) / (wd * q)) / q;
                    return v;
                });
                break;
            }
            case sSineWalk:
            {
                // one sine walking up the harmonics, a frame for each step (between frames it fades
                // from one harmonic to the next)
                const int top = 8 + r.pick (40);
                const double curve = 0.6 + 1.4 * a;
                fill (out, juce::jmin (kMaxFrames, top), [=] (int h, double t)
                {
                    const double fc = 1.0 + (top - 1.0) * std::pow (t, curve);
                    return gauss ((h - fc) / 0.3);
                });
                break;
            }
            case sSineStack:
            {
                // the harmonics added one by one: a sine, then the octave, then the fifth above ...
                const int top = 8 + r.pick (56);
                const double tilt = 0.3 + 1.2 * a;
                const bool odd = c > 0.75;
                fill (out, juce::jmin (kMaxFrames, top), [=] (int h, double t)
                {
                    const double m = 1.0 + (top - 1.0) * t;
                    if (odd && h % 2 == 0) return 0.0;
                    const double edge = juce::jlimit (0.0, 1.0, m - h + 1.0);
                    return edge / std::pow ((double) h, tilt);
                });
                break;
            }
            case sBasicShapes:
            {
                // sine, triangle, saw, square, the levels morphing from one to the next
                fill (out, 16, [] (int h, double t)
                {
                    const double x = t * 3.0;
                    const int i = juce::jlimit (0, 2, (int) x);
                    const double fr = x - i;
                    auto shape = [h] (int s) { return s == 0 ? (h == 1 ? 1.0 : 0.0) : s == 1 ? triangle (h) * 0.81 : s == 2 ? saw (h) * 0.64 : square (h) * 0.9; };
                    return shape (i) * (1.0 - fr) + shape (i + 1) * fr;
                });
                break;
            }
            case sPulseWidth:
            {
                const double narrow = 0.02 + 0.12 * a;
                fill (out, 32, [=] (int h, double t)
                {
                    const double w = 0.5 + (narrow - 0.5) * t;
                    return std::abs (std::sin (kPi * h * w)) / h;
                });
                break;
            }
            case sLowPassSweep:
            {
                const bool sq = c > 0.6;
                const double reso = 1.0 + 7.0 * a, top = 24.0 + 220.0 * b;
                fill (out, 32, [=] (int h, double t)
                {
                    if (sq && h % 2 == 0) return 0.0;
                    const double fc = 1.2 * std::pow (top / 1.2, t), x = h / fc;
                    const double lp = 1.0 / std::sqrt (1.0 + std::pow (x, 8.0));
                    const double pk = 1.0 + (reso - 1.0) * gauss (std::log (x) * 4.0);
                    return lp * pk / h;
                });
                break;
            }
            case sSyncSweep:
            {
                // a hard-synced saw: the slave's harmonics as a sinc around its ratio, climbing
                const double top = 4.0 + 28.0 * a;
                fill (out, 32, [=] (int h, double t)
                {
                    const double rr = 1.0 + (top - 1.0) * t;
                    const double d = h - rr;
                    const double sinc = std::abs (d) < 1e-6 ? 1.0 : std::sin (kPi * d) / (kPi * d);
                    return std::abs (sinc) * (0.5 + 0.5 * rr / (rr + h)) + 0.05 / h;
                });
                break;
            }
            case sVowels:
            {
                const double ref = 90.0 + 90.0 * a, sharp = b;
                const bool buzz = c > 0.5;
                fill (out, 32, [=] (int h, double t)
                {
                    return vowelGain (h, t * 4.0, ref, sharp) * (buzz ? 1.0 / std::sqrt ((double) h) : 1.0 / h);
                });
                break;
            }
            case sOrgan:
            {
                // drawbars: 8' 4' 2 2/3' 2' 1 3/5' 1 1/3' 1' and a few higher, from one setting to another
                const int bars[] = { 1, 2, 3, 4, 5, 6, 8, 10, 12, 16 };
                Keyframes k;
                for (int s = 0; s < 4; ++s)
                {
                    std::vector<float> v (kH, 0.0f);
                    for (int bh : bars) v[(size_t) (bh - 1)] = r.u() < 0.65f ? r.range (0.15f, 1.0f) : 0.0f;
                    v[0] = r.range (0.5f, 1.0f);
                    k.k.push_back (v);
                }
                fill (out, 16, [k] (int h, double t) { return k.level (h, t); });
                break;
            }
            case sFm:
            {
                // two operators: a carrier at the note and a modulator at Ratio times it, the index
                // growing over the table (the partials at |1 + n Ratio|, J_n(index) loud)
                const int ratio = 1 + r.pick (4);
                const double topIndex = 2.0 + 14.0 * a;
                out.setFrames (32);
                for (int f = 0; f < out.frames; ++f)
                {
                    const double index = topIndex * f / (out.frames - 1.0);
                    float* amp = out.frame (f);
                    std::fill (amp, amp + kH, 0.0f);
                    const int maxN = (int) index + 24;
                    for (int n = -maxN; n <= maxN; ++n)
                    {
                        const int h = std::abs (1 + n * ratio);
                        if (h < 1 || h > kH) continue;
                        amp[h - 1] += (float) std::abs (besselJ (std::abs (n), index));
                    }
                    normalizeFrame (amp);
                }
                break;
            }
            case sCombSweep:
            {
                const double p = 1.0 + 6.0 * a;
                fill (out, 32, [=] (int h, double t)
                {
                    const double spacing = 2.0 + 30.0 * t * t;
                    return std::pow (std::abs (std::cos (kPi * h / spacing)), p) / std::pow ((double) h, 0.6 + 0.6 * b);
                });
                break;
            }
            case sCloud:
            {
                // smooth random spectral shapes (bumps on a log scale), morphed between
                Keyframes k;
                const int keys = 3 + r.pick (4);
                for (int s = 0; s < keys; ++s)
                {
                    std::vector<float> v (kH, 0.0f);
                    const int bumps = 2 + r.pick (5);
                    double pos[8], wid[8], lvl[8];
                    for (int q = 0; q < bumps; ++q) { pos[q] = r.range (0.0f, 6.5f); wid[q] = r.range (0.15f, 1.0f); lvl[q] = r.range (0.2f, 1.0f); }
                    for (int h = 1; h <= kH; ++h)
                    {
                        double g = 0.0;
                        const double lh = std::log2 ((double) h);
                        for (int q = 0; q < bumps; ++q) g += lvl[q] * gauss ((lh - pos[q]) / wid[q]);
                        v[(size_t) (h - 1)] = (float) (g / std::sqrt ((double) h));
                    }
                    k.k.push_back (v);
                }
                fill (out, 32, [k] (int h, double t) { return k.level (h, t); });
                break;
            }
            case sDice:
            {
                Keyframes k;
                const int keys = 4 + r.pick (4);
                const double density = 0.1 + 0.4 * a, tilt = 0.4 + 1.0 * b;
                for (int s = 0; s < keys; ++s)
                {
                    std::vector<float> v (kH, 0.0f);
                    for (int h = 1; h <= 256; ++h)
                        if (h == 1 || r.u() < density)
                            v[(size_t) (h - 1)] = (float) (r.range (0.1f, 1.0f) / std::pow ((double) h, tilt));
                    k.k.push_back (v);
                }
                fill (out, 32, [k] (int h, double t) { return k.level (h, t); });
                break;
            }
            case sOddEven:
            {
                const double tilt = 0.7 + 0.6 * a;
                fill (out, 16, [=] (int h, double t)
                {
                    const double g = h == 1 ? 1.0 : (h % 2 ? 1.0 - t : t);
                    return g / std::pow ((double) h, tilt);
                });
                break;
            }
            case sFormant:
            {
                const double q = 0.12 + 0.4 * a, top = 40.0 + 160.0 * b;
                fill (out, 32, [=] (int h, double t)
                {
                    const double centre = 2.0 * std::pow (top / 2.0, t);
                    return (0.15 + 2.0 * gauss (std::log (h / centre) / q)) / std::sqrt ((double) h);
                });
                break;
            }
            case sChord:
            {
                // the harmonics nearest a chord's notes (any octave) stay, the rest fall back; brighter
                // over the table
                static const int chords[][5] = { { 0, 4, 7, -1, -1 }, { 0, 3, 7, -1, -1 }, { 0, 4, 7, 11, -1 }, { 0, 3, 7, 10, -1 },
                                                 { 0, 2, 7, -1, -1 }, { 0, 5, 7, -1, -1 }, { 0, 4, 7, 10, 14 }, { 0, 7, -1, -1, -1 } };
                const int* ch = chords[r.pick (8)];
                const double cents = 20.0 + 40.0 * a;
                fill (out, 16, [=] (int h, double t)
                {
                    const double st = 12.0 * std::log2 ((double) h);
                    const double pc = std::fmod (st, 12.0);
                    double best = 12.0;
                    for (int k = 0; k < 5 && ch[k] >= 0; ++k)
                    {
                        const double d = std::abs (pc - std::fmod ((double) ch[k], 12.0));
                        best = std::min (best, std::min (d, 12.0 - d));
                    }
                    const double keep = gauss (best * 100.0 / cents);
                    const double bright = std::pow ((double) h, -(1.6 - 1.2 * t));
                    return (0.02 + keep) * bright;
                });
                break;
            }
            case sBell:
            {
                // a few partials far up, each fading at its own pace over the table (time)
                std::vector<float> lvl (kH, 0.0f), decay (kH, 0.0f);
                lvl[0] = 1.0f;
                for (int h = 2; h <= 400; ++h)
                    if (r.u() < 0.06f + 0.1f * (float) a)
                    {
                        lvl[(size_t) (h - 1)] = r.range (0.2f, 1.0f) / std::sqrt ((float) h) * 3.0f;
                        decay[(size_t) (h - 1)] = r.range (1.0f, 8.0f) * std::sqrt ((float) h) / 4.0f;
                    }
                fill (out, 32, [lvl, decay] (int h, double t) { return lvl[(size_t) (h - 1)] * std::exp (-decay[(size_t) (h - 1)] * t * 3.0); });
                break;
            }
            case sShimmer:
            default:
            {
                Keyframes k;
                const double tilt = 0.3 + 0.7 * a;
                for (int s = 0; s < 8; ++s)
                {
                    std::vector<float> v (kH, 0.0f);
                    for (int h = 1; h <= kH; ++h)
                        v[(size_t) (h - 1)] = (float) (r.range (0.0f, 1.0f) * r.range (0.0f, 1.0f) / std::pow ((double) h, tilt));
                    v[0] = 1.0f;
                    k.k.push_back (v);
                }
                fill (out, 32, [k] (int h, double t) { return k.level (h, t); });
                break;
            }
        }
    }

    void makeBass (Table& out, int style, Rng& r)
    {
        const double a = r.u(), b = r.u(), c = r.u();
        switch (style)
        {
            case bGrowl:
            {
                // a buzzing saw through two vowels' formants that change several times over the table
                const double ref = 55.0 + 40.0 * a;
                int seq[6];
                for (auto& s : seq) s = r.pick (5);
                fill (out, 32, [=] (int h, double t)
                {
                    const double x = t * 5.0;
                    const int i = juce::jlimit (0, 4, (int) x);
                    const double fr = x - i;
                    const double pos = seq[i] + (seq[i + 1] - seq[i]) * fr;
                    const double odd = h % 2 ? 1.0 : 0.55 + 0.4 * b;
                    return vowelGain (h, pos, ref, 0.75) * odd / std::pow ((double) h, 0.55);
                });
                break;
            }
            case bYoi:
            {
                // "o" to "i" and back: the formant glide that talks
                const double ref = 55.0 + 30.0 * a;
                fill (out, 32, [=] (int h, double t)
                {
                    const double pos = 3.0 - 1.0 * std::sin (kPi * t) ;   // O (3) toward I (2) and back
                    return vowelGain (h, pos, ref, 0.85) * (1.0 + 0.6 * gauss ((h - 3.0) / 1.5)) / std::pow ((double) h, 0.5);
                });
                break;
            }
            case bReese:
            {
                // two saws drifting apart: at a phase difference p their sum is a comb (|cos (h p / 2)|),
                // and the table walks p once around - scan it and the reese beats
                const int saws = 2 + (c > 0.6 ? 1 : 0);
                fill (out, 32, [=] (int h, double t)
                {
                    const double p = 2.0 * kPi * t * (1.0 + a);
                    double re = 1.0, im = 0.0;
                    for (int s = 1; s < saws; ++s) { re += std::cos (h * p * s / (saws - 1.0)); im += std::sin (h * p * s / (saws - 1.0)); }
                    return std::sqrt (re * re + im * im) / saws / std::pow ((double) h, 0.85 + 0.3 * b);
                });
                break;
            }
            case bWobble:
            {
                // a square-ish saw through a resonant low-pass from shut to open: the wub
                const double reso = 3.0 + 6.0 * a, top = 18.0 + 60.0 * b;
                const double oddMix = 0.4 + 0.6 * c;
                fill (out, 32, [=] (int h, double t)
                {
                    const double fc = 1.0 * std::pow (top, t), x = h / fc;
                    const double lp = 1.0 / std::sqrt (1.0 + std::pow (x, 8.0));
                    const double pk = 1.0 + (reso - 1.0) * gauss (std::log (x) * 3.5);
                    return lp * pk * (h % 2 ? 1.0 : 1.0 - oddMix) / h;
                });
                break;
            }
            case bScreech:
            {
                // a narrow, loud resonance up high with its octave, over a bright odd-heavy body
                const double from = 12.0 + 20.0 * a, to = 40.0 + 90.0 * b;
                fill (out, 32, [=] (int h, double t)
                {
                    const double fc = from * std::pow (to / from, 0.5 - 0.5 * std::cos (2.0 * kPi * t * (1.0 + c)));
                    const double res = 4.0 * gauss ((h - fc) / (0.6 + 0.02 * fc)) + 1.5 * gauss ((h - 2.0 * fc) / (1.0 + 0.03 * fc));
                    return (h % 2 ? 1.0 : 0.6) / std::pow ((double) h, 0.45) + res / std::sqrt ((double) h);
                });
                break;
            }
            case bTalking:
            {
                // vowels with a nasal dip between the formants
                const double ref = 70.0 + 50.0 * a;
                fill (out, 32, [=] (int h, double t)
                {
                    const double pos = 4.0 * (0.5 - 0.5 * std::cos (2.0 * kPi * t * (1.0 + b)));
                    const double nasal = 1.0 - 0.8 * gauss (std::log (h * ref / 1000.0) / 0.12);
                    return vowelGain (h, pos, ref, 0.6) * nasal / std::pow ((double) h, 0.6);
                });
                break;
            }
            case bMetalFm:
            {
                const int ratio = 1 + r.pick (3);
                const double topIndex = 6.0 + 18.0 * a;
                out.setFrames (32);
                for (int f = 0; f < out.frames; ++f)
                {
                    const double tt = f / (out.frames - 1.0);
                    const double index = 1.0 + (topIndex - 1.0) * (0.5 - 0.5 * std::cos (kPi * tt * (1.0 + 2.0 * b)));
                    float* amp = out.frame (f);
                    std::fill (amp, amp + kH, 0.0f);
                    const int maxN = (int) index + 24;
                    for (int n = -maxN; n <= maxN; ++n)
                    {
                        const int h = std::abs (1 + n * ratio);
                        if (h < 1 || h > kH) continue;
                        amp[h - 1] += (float) std::abs (besselJ (std::abs (n), index));
                    }
                    for (int h = 1; h <= kH; ++h) amp[h - 1] *= (float) (h % 2 ? 1.0 : 0.7 + 0.3 * c);
                    normalizeFrame (amp);
                }
                break;
            }
            case bFold:
            {
                // a sine folded harder and harder: sin (g sin x) has its odd harmonics at 2 |J_h (g)|
                const double topDrive = 6.0 + 20.0 * a;
                const double even = 0.25 * b;
                out.setFrames (32);
                for (int f = 0; f < out.frames; ++f)
                {
                    const double g = 1.0 + (topDrive - 1.0) * f / (out.frames - 1.0);
                    float* amp = out.frame (f);
                    std::fill (amp, amp + kH, 0.0f);
                    const int maxH = juce::jmin (kH, (int) g + 40);
                    for (int h = 1; h <= maxH; ++h)
                        amp[h - 1] = (float) (h % 2 ? 2.0 * std::abs (besselJ (h, g)) : even * std::abs (besselJ (h, g * 0.7)));
                    normalizeFrame (amp);
                }
                break;
            }
            case bSubGrowl:
            {
                // a strong fundamental (and octave) under a growl that starts at the third harmonic
                const double ref = 50.0 + 30.0 * a;
                int seq[4];
                for (auto& s : seq) s = r.pick (5);
                fill (out, 32, [=] (int h, double t)
                {
                    if (h == 1) return 1.4;
                    if (h == 2) return 0.5 * b;
                    const double x = t * 3.0;
                    const int i = juce::jlimit (0, 2, (int) x);
                    const double pos = seq[i] + (seq[i + 1] - seq[i]) * (x - i);
                    return vowelGain (h, pos, ref, 0.8) * 0.6 / std::pow ((double) h, 0.5) * juce::jlimit (0.0, 1.0, (h - 2.0) / 2.0);
                });
                break;
            }
            case bHoover:
            {
                // detuned saws a fifth and octaves apart, a hollow body and a bump in the low mids
                fill (out, 32, [=] (int h, double t)
                {
                    const double p = 2.0 * kPi * t;
                    const double comb = std::abs (std::cos (h * p * 0.5)) * 0.6 + std::abs (std::cos (h * p * 0.25 + 1.0)) * 0.4;
                    const double oct = (h % 4 == 0 ? 1.4 : 1.0) * (h % 3 == 0 ? 1.2 : 1.0);
                    return comb * oct * (1.0 + 1.5 * gauss ((h - (5.0 + 4.0 * a)) / 2.5)) / std::pow ((double) h, 0.9 + 0.3 * b);
                });
                break;
            }
            case bLaser:
            {
                // one bright peak rushing up the series, odd harmonics behind it
                const double top = 60.0 + 200.0 * a;
                fill (out, 32, [=] (int h, double t)
                {
                    const double fc = 2.0 * std::pow (top / 2.0, t);
                    return (h % 2 ? 0.3 : 0.1) / h + 3.0 * gauss (std::log (h / fc) / (0.08 + 0.1 * b)) / std::sqrt ((double) h);
                });
                break;
            }
            case bRiddim:
            default:
            {
                // a square with a narrow notch moving through it and the odd harmonics stepping
                const double depth = 0.6 + 0.4 * a;
                fill (out, 32, [=] (int h, double t)
                {
                    if (h % 2 == 0) return h <= 8 ? 0.1 * b / h : 0.0;
                    const double notch = 1.0 - depth * gauss ((h - (3.0 + 40.0 * t)) / (1.0 + 2.0 * c));
                    const double step = 1.0 + 0.5 * std::floor (std::fmod (h * 0.25 + t * 6.0, 2.0));
                    return notch * step / h;
                });
                break;
            }
        }
    }
}

//==============================================================================
void normalizeFrame (float* a)
{
    double sum = 0.0;
    for (int i = 0; i < kH; ++i) sum += (double) a[i] * a[i];
    if (sum <= 1.0e-20) return;
    const float g = (float) (1.0 / std::sqrt (sum));
    for (int i = 0; i < kH; ++i) a[i] = juce::jmin (1.0f, a[i] * g);
}

juce::StringArray styleNames (bool bass)
{
    juce::StringArray s;
    if (bass) for (auto* n : kBassNames) s.add (n);
    else      for (auto* n : kStyleNames) s.add (n);
    return s;
}

void generate (Table& out, bool bass, int style, juce::uint32 seed)
{
    Rng r (seed);
    const int count = bass ? (int) bNumBass : (int) sNumStyles;
    if (style < 0 || style >= count) style = r.pick (count);
    if (bass) makeBass (out, style, r);
    else      makeStyle (out, style, r);
    out.name = juce::String (bass ? kBassNames[style] : kStyleNames[style]) + " " + juce::String (1000 + (int) (seed % 9000u));
}

namespace
{
    // frames of 2048 samples, each one cycle: its harmonics are the FFT's bins
    bool fromCycles (Table& out, const float* data, int n)
    {
        constexpr int kFrame = 2048;
        if (n < 1) return false;
        const int keep = juce::jmin (kMaxFrames, n);
        out.setFrames (keep);
        juce::dsp::FFT fft (11);
        std::vector<float> buf (2 * kFrame);
        for (int f = 0; f < keep; ++f)
        {
            const int src = keep > 1 ? juce::roundToInt ((double) f * (n - 1) / (keep - 1)) : 0;
            std::fill (buf.begin(), buf.end(), 0.0f);
            std::copy (data + (std::ptrdiff_t) src * kFrame, data + (std::ptrdiff_t) (src + 1) * kFrame, buf.begin());
            fft.performFrequencyOnlyForwardTransform (buf.data(), true);
            float* a = out.frame (f);
            for (int h = 1; h <= kH; ++h)
                a[h - 1] = h < kFrame / 2 ? buf[(size_t) h] : 0.0f;
            normalizeFrame (a);
        }
        return true;
    }

    // YIN: the period of the stretch x[0 .. n) (in samples), 0 if none is clear
    double yinPeriod (const float* x, int n, double rate, double loHz, double hiHz)
    {
        const int minLag = juce::jmax (2, (int) (rate / hiHz)), maxLag = juce::jmin (n / 2, (int) (rate / loHz));
        if (maxLag <= minLag + 2) return 0.0;
        const int w = n - maxLag;
        std::vector<double> d ((size_t) maxLag + 1, 0.0);
        for (int tau = 1; tau <= maxLag; ++tau)
        {
            double sum = 0.0;
            for (int i = 0; i < w; ++i) { const double e = x[i] - x[i + tau]; sum += e * e; }
            d[(size_t) tau] = sum;
        }
        double running = 0.0;
        std::vector<double> dn ((size_t) maxLag + 1, 1.0);
        for (int tau = 1; tau <= maxLag; ++tau)
        {
            running += d[(size_t) tau];
            dn[(size_t) tau] = running > 0.0 ? d[(size_t) tau] * tau / running : 1.0;
        }
        int best = -1;
        for (int tau = minLag; tau < maxLag; ++tau)
            if (dn[(size_t) tau] < 0.15)
            {
                while (tau + 1 < maxLag && dn[(size_t) tau + 1] < dn[(size_t) tau]) ++tau;
                best = tau;
                break;
            }
        if (best < 0)   // nothing under the threshold: the deepest dip, if it is deep enough
        {
            double m = 1.0;
            for (int tau = minLag; tau < maxLag; ++tau) if (dn[(size_t) tau] < m) { m = dn[(size_t) tau]; best = tau; }
            if (m > 0.4) return 0.0;
        }
        const double a = dn[(size_t) best - 1], b = dn[(size_t) best], c = dn[(size_t) best + 1];
        const double den = a - 2.0 * b + c;
        return (double) best + (std::abs (den) > 1.0e-12 ? 0.5 * (a - c) / den : 0.0);
    }
}

bool fromWavetableAudio (Table& out, const juce::AudioBuffer<float>& audio, const juce::String& name)
{
    constexpr int kFrame = 2048;
    const int n = audio.getNumSamples() / kFrame;
    if (n < 1) return false;
    std::vector<float> mono ((size_t) n * kFrame, 0.0f);
    for (int c = 0; c < audio.getNumChannels(); ++c)
        juce::FloatVectorOperations::addWithMultiply (mono.data(), audio.getReadPointer (c), 1.0f / (float) audio.getNumChannels(), n * kFrame);
    if (! fromCycles (out, mono.data(), n)) return false;
    out.name = name;
    return true;
}

bool fromSound (Table& out, const juce::AudioBuffer<float>& audio, double rate, int frames, const juce::String& name)
{
    const int len = audio.getNumSamples();
    if (len < 2048 || rate <= 0.0) return false;
    std::vector<float> x ((size_t) len, 0.0f);
    for (int c = 0; c < audio.getNumChannels(); ++c)
        juce::FloatVectorOperations::addWithMultiply (x.data(), audio.getReadPointer (c), 1.0f / (float) audio.getNumChannels(), len);

    // where it sounds: from the first to the last moment within 50 dB of its loudest
    float peak = 0.0f;
    for (float v : x) peak = juce::jmax (peak, std::abs (v));
    if (peak < 1.0e-5f) return false;
    const float gate = peak * 0.0032f;
    int start = 0, end = len - 1;
    while (start < len && std::abs (x[(size_t) start]) < gate) ++start;
    while (end > start && std::abs (x[(size_t) end]) < gate) --end;
    if (end - start < 2048) { start = juce::jmax (0, end - 2048); end = juce::jmin (len - 1, start + 2048); }

    // its pitch: YIN over the loudest stretch
    const int win = juce::jmin (4096, end - start);
    int loud = start;
    {
        double best = -1.0;
        for (int s0 = start; s0 + win <= end; s0 += win / 2)
        {
            double e = 0.0;
            for (int i = 0; i < win; ++i) e += (double) x[(size_t) (s0 + i)] * x[(size_t) (s0 + i)];
            if (e > best) { best = e; loud = s0; }
        }
    }
    double period = yinPeriod (x.data() + loud, win, rate, 30.0, 2000.0);
    double f0 = period > 0.0 ? rate / period : 110.0;

    // every frame: a Hann-windowed FFT at its moment, long enough for several periods, each
    // harmonic's level the peak around where it lies (its own pitch refined first: the loudest
    // harmonic comb within a semitone, so a little vibrato or glide is followed)
    frames = juce::jlimit (1, kMaxFrames, frames);
    int order = 12;
    while ((1 << order) < (int) (8.0 * rate / f0) && order < 15) ++order;
    const int N = 1 << order;
    juce::dsp::FFT fft (order);
    std::vector<float> buf ((size_t) 2 * N), hann ((size_t) N);
    for (int i = 0; i < N; ++i) hann[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) i / (float) N);
    out.setFrames (frames);
    const double binHz = rate / N;
    for (int f = 0; f < frames; ++f)
    {
        const double centre = frames > 1 ? start + (double) (end - start) * f / (frames - 1) : 0.5 * (start + end);
        const int s0 = (int) centre - N / 2;
        std::fill (buf.begin(), buf.end(), 0.0f);
        for (int i = 0; i < N; ++i)
        {
            const int k = s0 + i;
            if (k >= 0 && k < len) buf[(size_t) i] = x[(size_t) k] * hann[(size_t) i];
        }
        fft.performFrequencyOnlyForwardTransform (buf.data(), true);
        auto mag = [&] (double hz)   // the peak near hz (+-1 bin)
        {
            const int b = (int) std::round (hz / binHz);
            float m = 0.0f;
            for (int k = b - 1; k <= b + 1; ++k) if (k > 0 && k < N / 2) m = juce::jmax (m, buf[(size_t) k]);
            return m;
        };
        double fLocal = f0, bestSum = -1.0;
        for (int c = -20; c <= 20; ++c)   // (5 cent steps, a semitone either way)
        {
            const double cand = f0 * std::exp2 ((double) c * 5.0 / 1200.0);
            double sum = 0.0;
            for (int h = 1; h <= 8 && h * cand < rate * 0.5; ++h) sum += mag (h * cand);
            if (sum > bestSum) { bestSum = sum; fLocal = cand; }
        }
        float* a = out.frame (f);
        for (int h = 1; h <= kH; ++h)
            a[h - 1] = h * fLocal < rate * 0.49 ? mag (h * fLocal) : 0.0f;
        normalizeFrame (a);
    }
    out.name = name + juce::String (" (") + juce::String (f0, f0 < 100.0 ? 1 : 0) + " Hz)";
    return true;
}

void chooseAudioKind (int kind, int frames, int partials, std::function<void (Table)> done);

bool fromWavetableShape (Table& out, const juce::AudioBuffer<float>& audio, int partials, const juce::String& name)
{
    constexpr int kFrame = 2048;
    const int n = audio.getNumSamples() / kFrame;
    if (n < 1) return false;
    const int p = juce::jlimit (1, kMaxPartials, partials);
    std::vector<float> mono ((size_t) n * kFrame, 0.0f);
    for (int c = 0; c < audio.getNumChannels(); ++c)
        juce::FloatVectorOperations::addWithMultiply (mono.data(), audio.getReadPointer (c), 1.0f / (float) audio.getNumChannels(), n * kFrame);
    const int keep = juce::jmin (kMaxFrames, n);
    out.setFrames (keep);
    for (int f = 0; f < keep; ++f)
    {
        const int src = keep > 1 ? juce::roundToInt ((double) f * (n - 1) / (keep - 1)) : 0;
        const float* x = mono.data() + (size_t) src * kFrame;
        float* a = out.frame (f);
        for (int i = 0; i < p; ++i)
        {
            const int b0 = (int) ((juce::int64) i * kFrame / p), b1 = juce::jmax (b0 + 1, (int) ((juce::int64) (i + 1) * kFrame / p));
            double sum = 0.0;
            for (int k = b0; k < b1; ++k) sum += std::abs (x[k]);
            a[i] = (float) (sum / (double) (b1 - b0));
        }
        normalizeFrame (a);
    }
    out.name = name + " (shape)";
    return true;
}

void chooseShape (int partials, std::function<void (Table)> done)
{
    chooseAudioKind (2, 32, partials, std::move (done));
}

void chooseAudio (bool wavetable, int frames, std::function<void (Table)> done)
{
    chooseAudioKind (wavetable ? 0 : 1, frames, 0, std::move (done));
}

// kind: 0 a wavetable (FFT), 1 a sound (resynthesized), 2 a wavetable's shape as the spectrum
void chooseAudioKind (int kind, int frames, int partials, std::function<void (Table)> done)
{
    const bool wavetable = kind != 1;
    static std::unique_ptr<juce::FileChooser> chooser;
    chooser = std::make_unique<juce::FileChooser> (wavetable ? "Load a Wavetable (frames of 2048)" : "Load a Sound to Resynthesize",
                                                   juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [kind, wavetable, frames, partials, done] (const juce::FileChooser& fc)
        {
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> reader;
            juce::String name;
           #if JUCE_ANDROID
            const auto url = fc.getURLResult();
            if (url.isEmpty()) return;
            auto doc = juce::AndroidDocument::fromDocument (url);
            if (! doc.hasValue()) return;
            name = doc.getInfo().getName().upToLastOccurrenceOf (".", false, false);
            // (a content:// stream cannot seek, and the readers need to: read it into memory first)
            auto in = doc.createInputStream();
            if (in == nullptr) return;
            juce::MemoryBlock mb;
            in->readIntoMemoryBlock (mb);
            if (mb.getSize() == 0) return;
            reader.reset (fm.createReaderFor (std::make_unique<juce::MemoryInputStream> (std::move (mb))));
           #else
            const auto file = fc.getResult();
            if (! file.existsAsFile()) return;
            name = file.getFileNameWithoutExtension();
            reader.reset (fm.createReaderFor (file));
           #endif
            if (reader == nullptr || reader->lengthInSamples <= 0) return;
            // (a wavetable: up to 256 frames; a sound: its first minute)
            const auto most = (juce::int64) (wavetable ? 2048 * 256 : (int) (reader->sampleRate * 60.0));
            const int n = (int) juce::jmin (reader->lengthInSamples, most);
            juce::AudioBuffer<float> audio ((int) juce::jlimit (1u, 2u, reader->numChannels), n);
            reader->read (&audio, 0, n, 0, true, audio.getNumChannels() > 1);
            Table t;
            const bool ok = kind == 2 ? fromWavetableShape (t, audio, partials, name)
                          : wavetable ? fromWavetableAudio (t, audio, name) : fromSound (t, audio, reader->sampleRate, frames, name);
            if (ok && done) done (std::move (t));
        });
}

void addSynthTablesMenu (juce::PopupMenu& menu, int idBase)
{
    // the generators (group 2) belong to three synths: Phizmo's archetypes, Vita's own kinds and
    // (the rest) Aquatique's recipes
    static const juce::StringArray vitaOwn { "Moving Saws", "Filter Sweep", "Phase Distortion", "Mouth Harp", "Drone Pipe", "Noise" };
    juce::PopupMenu vita, vitaTables, vitaGen, aqua, aquaTables, aquaGen, phizmo, growl;
    for (int i = 0; i < aqBuiltinTableCount (0); ++i) vitaTables.addItem (idBase + i, juce::String (aqBuiltinTableName (0, i)));
    for (int i = 0; i < aqBuiltinTableCount (1); ++i) aquaTables.addItem (idBase + 1000 + i, juce::String (aqBuiltinTableName (1, i)));
    for (int i = 0; i < aqBuiltinTableCount (2); ++i)
    {
        const juce::String n (aqBuiltinTableName (2, i));
        if (n.startsWith ("Phizmo: ")) phizmo.addItem (idBase + 2000 + i, n.fromFirstOccurrenceOf ("Phizmo: ", false, false));
        else if (vitaOwn.contains (n)) vitaGen.addItem (idBase + 2000 + i, n);
        else aquaGen.addItem (idBase + 2000 + i, n);
    }
    static const char* const growlNames[6] = { "Vowel Saw", "FM Growl", "Sync Sweep", "Fold Square", "Formant Square", "Metal Comb" };
    for (int i = 0; i < 6; ++i) growl.addItem (idBase + 3000 + i, growlNames[i]);
    vita.addSubMenu ("Tables", vitaTables);
    vita.addSubMenu ("Generate (a new one each time)", vitaGen);
    aqua.addSubMenu ("Tables", aquaTables);
    aqua.addSubMenu ("Generate (a new one each time)", aquaGen);
    menu.addSubMenu ("Vita", vita);
    menu.addSubMenu ("Aquatique", aqua);
    menu.addSubMenu ("Phizmo (Transwave)", phizmo);
    menu.addSubMenu ("Growl", growl);
}

bool tableFromSynthMenu (int id, int idBase, Table& out, juce::uint32 seed)
{
    const int k = id - idBase;
    if (k < 0 || k >= 4000) return false;
    if (k >= 3000)
    {
        static const char* const growlNames[6] = { "Vowel Saw", "FM Growl", "Sync Sweep", "Fold Square", "Formant Square", "Metal Comb" };
        const int type = juce::jlimit (0, 5, k - 3000);
        const auto frames = aqGrowlTableFrames (type);
        if (! fromCycles (out, frames.data(), (int) frames.size() / 2048)) return false;
        out.name = juce::String ("Growl ") + growlNames[type];
        return true;
    }
    return importBuiltIn (out, k / 1000, k % 1000, seed);
}

bool importBuiltIn (Table& out, int group, int index, juce::uint32 seed)
{
    std::string name;
    const auto frames = aqBuiltinTable (group, index, seed, name);
    if (! fromCycles (out, frames.data(), (int) frames.size() / 2048)) return false;
    out.name = juce::String (name);
    return true;
}

//==============================================================================
juce::String toolName (int tool)
{
    switch (tool)
    {
        case toolDeleteRegion:    return "Delete the Region";
        case toolKeepRegion:      return "Keep the Region Only";
        case toolSpreadRegion:    return "Spread the Region (x2)";
        case toolSqueezeRegion:   return "Squeeze the Region (x1/2)";
        case toolShiftUp:         return "Shift the Region Up a Partial";
        case toolShiftDown:       return "Shift the Region Down a Partial";
        case toolOddOnly:         return "Odd Partials Only (Region)";
        case toolEvenOnly:        return "Even Partials Only (Region)";
        case toolRandomizeRegion: return "Randomize the Region";
        case toolSmooth:          return "Smooth the Frames";
        case toolReverse:         return "Reverse the Frames";
        case toolNormalize:       return "Normalize the Frames";
        case toolCopyFrameToAll:  return "Copy this Frame to All";
        case toolFillBetween:     return "Fill Between First and Last";
        case toolClear:           return "Clear (a Sine)";
        default:                  return {};
    }
}

void applyTool (Table& t, int tool, int lo, int hi, int editFrame, juce::uint32 seed)
{
    lo = juce::jlimit (1, kH, lo);
    hi = juce::jlimit (lo, kH, hi);
    Rng r (seed);
    auto eachFrame = [&t] (auto&& fn) { for (int f = 0; f < t.frames; ++f) fn (t.frame (f)); };
    switch (tool)
    {
        case toolDeleteRegion:
            eachFrame ([=] (float* a) { for (int h = lo; h <= hi; ++h) a[h - 1] = 0.0f; });
            break;
        case toolKeepRegion:
            eachFrame ([=] (float* a) { for (int h = 1; h <= kH; ++h) if (h < lo || h > hi) a[h - 1] = 0.0f; });
            break;
        case toolSpreadRegion:
        case toolSqueezeRegion:
        {
            // the region's levels laid out again from its first partial, twice (half) as far apart: a
            // level landing between two partials is shared between them
            const double k = tool == toolSpreadRegion ? 2.0 : 0.5;
            eachFrame ([=] (float* a)
            {
                std::vector<float> src (a + lo - 1, a + hi);
                for (int h = lo; h <= hi; ++h) a[h - 1] = 0.0f;
                for (int i = 0; i < (int) src.size(); ++i)
                {
                    const double x = lo + i * k;
                    const int h0 = (int) std::floor (x);
                    const double fr = x - h0;
                    if (h0 >= 1 && h0 <= kH) a[h0 - 1] = juce::jmin (1.0f, a[h0 - 1] + (float) ((1.0 - fr) * src[(size_t) i]));
                    if (h0 + 1 >= 1 && h0 + 1 <= kH && fr > 0.0) a[h0] = juce::jmin (1.0f, a[h0] + (float) (fr * src[(size_t) i]));
                }
            });
            break;
        }
        case toolShiftUp:
            eachFrame ([=] (float* a) { const int top = juce::jmin (hi, kH - 1); for (int h = top; h >= lo; --h) a[h] = a[h - 1]; a[lo - 1] = 0.0f; });
            break;
        case toolShiftDown:
            eachFrame ([=] (float* a) { const int from = juce::jmax (lo, 2); for (int h = from; h <= hi; ++h) a[h - 2] = a[h - 1]; a[hi - 1] = 0.0f; });
            break;
        case toolOddOnly:
            eachFrame ([=] (float* a) { for (int h = lo; h <= hi; ++h) if (h % 2 == 0) a[h - 1] = 0.0f; });
            break;
        case toolEvenOnly:
            eachFrame ([=] (float* a) { for (int h = lo; h <= hi; ++h) if (h % 2 == 1) a[h - 1] = 0.0f; });
            break;
        case toolRandomizeRegion:
            eachFrame ([&] (float* a)
            {
                for (int h = lo; h <= hi; ++h)
                {
                    const float base = a[h - 1] > 1.0e-5f ? a[h - 1] : 0.3f / std::sqrt ((float) h);
                    a[h - 1] = juce::jmin (1.0f, base * std::pow (10.0f, r.range (-12.0f, 6.0f) / 20.0f) * (r.u() < 0.25f ? 0.0f : 1.0f));
                }
            });
            break;
        case toolSmooth:
        {
            if (t.frames < 3) break;
            Table old = t;
            for (int f = 1; f < t.frames - 1; ++f)
            {
                const float *p = old.frame (f - 1), *c = old.frame (f), *n = old.frame (f + 1);
                float* a = t.frame (f);
                for (int i = 0; i < kH; ++i) a[i] = 0.25f * p[i] + 0.5f * c[i] + 0.25f * n[i];
            }
            break;
        }
        case toolReverse:
        {
            for (int f = 0; f < t.frames / 2; ++f)
                std::swap_ranges (t.frame (f), t.frame (f) + kH, t.frame (t.frames - 1 - f));
            break;
        }
        case toolNormalize:
            eachFrame ([] (float* a) { normalizeFrame (a); });
            break;
        case toolCopyFrameToAll:
        {
            std::vector<float> src (t.frame (editFrame), t.frame (editFrame) + kH);
            eachFrame ([&src] (float* a) { std::copy (src.begin(), src.end(), a); });
            break;
        }
        case toolFillBetween:
        {
            if (t.frames < 3) break;
            std::vector<float> first (t.frame (0), t.frame (0) + kH), last (t.frame (t.frames - 1), t.frame (t.frames - 1) + kH);
            for (int f = 1; f < t.frames - 1; ++f)
            {
                const float fr = (float) f / (float) (t.frames - 1);
                float* a = t.frame (f);
                for (int i = 0; i < kH; ++i) a[i] = first[(size_t) i] + (last[(size_t) i] - first[(size_t) i]) * fr;
            }
            break;
        }
        case toolClear:
        default:
            t.setFrames (t.frames);
            eachFrame ([] (float* a) { a[0] = 1.0f; });
            t.name = "Sine";
            break;
    }
}

void resampleFrames (Table& t, int frames)
{
    frames = juce::jlimit (1, kMaxFrames, frames);
    if (frames == t.frames) return;
    Table old = t;
    t.setFrames (frames);
    for (int f = 0; f < frames; ++f)
    {
        const double x = frames > 1 ? (double) f * (old.frames - 1) / (frames - 1) : 0.0;
        const int i0 = (int) x, i1 = juce::jmin (old.frames - 1, i0 + 1);
        const float fr = (float) (x - i0);
        const float *a = old.frame (i0), *b = old.frame (i1);
        float* o = t.frame (f);
        for (int i = 0; i < kH; ++i) o[i] = a[i] + (b[i] - a[i]) * fr;
    }
}

//==============================================================================
// the state: "AWT1:" and, base64, gzipped: a version byte; for each table its frames, how many
// partials are kept (the rest silent), its name and the levels as bytes (0: silent, 1 .. 255:
// -96 .. 0 dB); the assignment; the editor's table and sound set
namespace
{
    inline uint8_t toByte (float a)
    {
        if (a <= 1.6e-5f) return 0;
        const float db = 20.0f * std::log10 (juce::jmin (1.0f, a));
        return (uint8_t) juce::jlimit (1, 255, 1 + juce::roundToInt ((db + 96.0f) / 96.0f * 254.0f));
    }
    inline float fromByte (uint8_t q)
    {
        if (q == 0) return 0.0f;
        return std::pow (10.0f, (((float) (q - 1) / 254.0f) * 96.0f - 96.0f) / 20.0f);
    }
}

juce::String encode (const TableSet& s, int editTable, int styleSet)
{
    juce::MemoryOutputStream raw;
    raw.writeByte (1);
    for (const auto& t : s.t)
    {
        int kept = 0;
        for (int f = 0; f < t.frames; ++f)
            for (int i = kH - 1; i >= kept; --i)
                if (toByte (t.frame (f)[i]) != 0) { kept = i + 1; break; }
        raw.writeByte ((char) t.frames);
        raw.writeShort ((short) kept);
        raw.writeString (t.name);
        for (int f = 0; f < t.frames; ++f)
            for (int i = 0; i < kept; ++i)
                raw.writeByte ((char) toByte (t.frame (f)[i]));
    }
    raw.write (s.assign.data(), s.assign.size());
    raw.writeByte ((char) editTable);
    raw.writeByte ((char) styleSet);

    juce::MemoryOutputStream packed;
    {
        juce::GZIPCompressorOutputStream z (packed, 9);
        z.write (raw.getData(), raw.getDataSize());
        z.flush();
    }
    return "AWT1:" + packed.getMemoryBlock().toBase64Encoding();
}

bool decode (const juce::String& text, TableSet& s, int& editTable, int& styleSet)
{
    if (! text.startsWith ("AWT1:")) return false;
    juce::MemoryBlock packed;
    if (! packed.fromBase64Encoding (text.substring (5))) return false;
    juce::MemoryInputStream in (packed, false);
    juce::GZIPDecompressorInputStream z (in);
    juce::MemoryBlock rawBlock;
    z.readIntoMemoryBlock (rawBlock);
    juce::MemoryInputStream raw (rawBlock, false);
    if (raw.getTotalLength() < 2 || raw.readByte() != 1) return false;
    TableSet out;
    for (auto& t : out.t)
    {
        const int frames = (uint8_t) raw.readByte();
        const int kept = juce::jlimit (0, kH, (int) (uint16_t) raw.readShort());
        if (frames < 1 || frames > kMaxFrames) return false;
        t.setFrames (frames);
        t.name = raw.readString();
        for (int f = 0; f < frames; ++f)
        {
            float* a = t.frame (f);
            for (int i = 0; i < kept; ++i) a[i] = fromByte ((uint8_t) raw.readByte());
        }
        if (raw.isExhausted()) return false;
    }
    if (raw.read (out.assign.data(), (int) out.assign.size()) != (int) out.assign.size()) return false;
    for (auto& x : out.assign) x = (uint8_t) juce::jmin (kNumTables - 1, (int) x);
    editTable = juce::jlimit (0, kNumTables - 1, (int) (uint8_t) raw.readByte());
    styleSet = juce::jlimit (0, 1, (int) (uint8_t) raw.readByte());
    s = std::move (out);
    return true;
}
}
