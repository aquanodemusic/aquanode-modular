// Aquanode Modular - Additive Wavetable (7.5.0): the presets. Each one builds its tables from a
// recipe (the same every time - no dice), sets the assignment and turns the knobs; the growls and
// the bells have recipes of their own here, shaped by hand.
#include "AdditiveWavetableModule.h"
#include <cstring>
#include <functional>

namespace
{
    using namespace aquanode::addwt;
    constexpr double kPi = 3.14159265358979323846;
    constexpr int kH = kMaxPartials;

    inline double gauss (double x) { return std::exp (-0.5 * x * x); }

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

    void fillT (Table& out, int frames, const std::function<double (int, double)>& fn)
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

    //=== vowels ===============================================================================
    // the formants of A E I O U (Hz), and a path through them ("UAOAU"): smooth from letter to letter
    const double kF1[5] = { 730, 530, 270, 570, 300 }, kF2[5] = { 1090, 1840, 2290, 840, 870 }, kF3[5] = { 2440, 2480, 3010, 2410, 2240 };

    int vowelIndex (char c)
    {
        switch (c) { case 'A': return 0; case 'E': return 1; case 'I': return 2; case 'O': return 3; default: return 4; }
    }

    struct Formants { double f1, f2, f3; };

    Formants formantsAt (const char* path, double t)
    {
        const int n = (int) std::strlen (path);
        if (n <= 1) { const int v = vowelIndex (path[0]); return { kF1[v], kF2[v], kF3[v] }; }
        const double x = juce::jlimit (0.0, 1.0, t) * (n - 1);
        const int i = juce::jlimit (0, n - 2, (int) x);
        double fr = x - i;
        fr = fr * fr * (3.0 - 2.0 * fr);
        const int a = vowelIndex (path[i]), b = vowelIndex (path[i + 1]);
        auto lerpLog = [fr] (double p, double q) { return p * std::pow (q / p, fr); };
        return { lerpLog (kF1[a], kF1[b]), lerpLog (kF2[a], kF2[b]), lerpLog (kF3[a], kF3[b]) };
    }

    double formantGain (double hz, const Formants& fm, double sharp)
    {
        const double bw = 0.06 + 0.2 * (1.0 - sharp);
        auto peak = [hz, bw] (double fc) { return gauss (std::log (hz / fc) / bw); };
        return 0.04 + peak (fm.f1) + 0.7 * peak (fm.f2) + 0.35 * peak (fm.f3);
    }

    //=== the growls ===========================================================================
    // a buzzing saw (tilt; the even partials at `even`) through the formants of a vowel path, the
    // path laid along the table; optionally a comb (notches every `spacing` partials, the spacing
    // moving from combFrom to combTo) cut into it
    void vowelGrowl (Table& out, const char* path, double ref, double sharp, double tilt, double even,
                     double comb = 0.0, double combFrom = 4.0, double combTo = 4.0, int frames = 48)
    {
        const std::string p (path);
        fillT (out, frames, [=] (int h, double t)
        {
            const auto fm = formantsAt (p.c_str(), t);
            const double src = (h % 2 ? 1.0 : even) / std::pow ((double) h, tilt);
            double c = 1.0;
            if (comb > 0.0)
            {
                const double sp = combFrom * std::pow (combTo / combFrom, t);
                c = 1.0 - comb * (1.0 - std::abs (std::cos (kPi * h / sp)));
            }
            return formantGain (h * ref, fm, sharp) * src * c;
        });
    }

    // FM (the modulator at `ratio` times the note; its index from idxFrom to idxTo along the table)
    // with a vowel path's formants mixed over it
    void fmGrowl (Table& out, int ratio, double idxFrom, double idxTo, const char* path, double ref, double mix, int frames = 48)
    {
        out.setFrames (frames);
        const std::string p (path);
        for (int f = 0; f < out.frames; ++f)
        {
            const double t = f / (out.frames - 1.0);
            const double index = idxFrom + (idxTo - idxFrom) * (0.5 - 0.5 * std::cos (kPi * t));
            const auto fm = formantsAt (p.c_str(), t);
            float* amp = out.frame (f);
            std::fill (amp, amp + kH, 0.0f);
            const int maxN = (int) index + 30;
            for (int n = -maxN; n <= maxN; ++n)
            {
                const int h = std::abs (1 + n * ratio);
                if (h < 1 || h > kH) continue;
                amp[h - 1] += (float) std::abs (besselJ (std::abs (n), index));
            }
            for (int h = 1; h <= kH; ++h)
                amp[h - 1] *= (float) ((1.0 - mix) + mix * formantGain (h * ref, fm, 0.75));
            normalizeFrame (amp);
        }
    }

    // a sine folded harder along the table (the odd harmonics at 2|J_h(g)|, a little even), formants over it
    void foldGrowl (Table& out, double gFrom, double gTo, const char* path, double ref, double mix, double even, int frames = 48)
    {
        out.setFrames (frames);
        const std::string p (path);
        for (int f = 0; f < out.frames; ++f)
        {
            const double t = f / (out.frames - 1.0);
            const double g = gFrom + (gTo - gFrom) * t;
            const auto fm = formantsAt (p.c_str(), t);
            float* amp = out.frame (f);
            std::fill (amp, amp + kH, 0.0f);
            const int maxH = juce::jmin (kH, (int) g + 60);
            for (int h = 1; h <= maxH; ++h)
            {
                const double v = h % 2 ? 2.0 * std::abs (besselJ (h, g)) : even * std::abs (besselJ (h, g * 0.7));
                amp[h - 1] = (float) (v * ((1.0 - mix) + mix * formantGain (h * ref, fm, 0.7)));
            }
            normalizeFrame (amp);
        }
    }

    // a saw with notches (a phaser's): `notches` of them, the lowest from `from` to `to` partials
    // along the table, the others `step` times above each other
    void phaserGrowl (Table& out, int notches, double from, double to, double step, double depth, double tilt, int frames = 48)
    {
        fillT (out, frames, [=] (int h, double t)
        {
            double g = 1.0 / std::pow ((double) h, tilt);
            double c = from * std::pow (to / from, t);
            for (int k = 0; k < notches; ++k, c *= step)
                g *= 1.0 - depth * gauss (std::log (h / c) / 0.11);
            return g;
        });
    }

    // a hard-synced saw (the slave at rFrom .. rTo times the note) with a vowel path over it
    void syncGrowl (Table& out, double rFrom, double rTo, const char* path, double ref, double mix, int frames = 48)
    {
        const std::string p (path);
        fillT (out, frames, [=] (int h, double t)
        {
            const double rr = rFrom * std::pow (rTo / rFrom, t);
            const double d = h - rr;
            const double sinc = std::abs (d) < 1e-6 ? 1.0 : std::sin (kPi * d) / (kPi * d);
            const double v = std::abs (sinc) * (0.5 + 0.5 * rr / (rr + h)) + 0.05 / h;
            return v * ((1.0 - mix) + mix * formantGain (h * ref, formantsAt (p.c_str(), t), 0.8));
        });
    }

    //=== the bells =============================================================================
    // partials (their number, level and how fast they fade): the table is the strike at its start
    // and the ring as it fades, the high ones first - a Sweep across it plays the bell's decay
    struct BellPartial { int h; double level, decay; };

    void bellTable (Table& out, std::initializer_list<BellPartial> parts, int frames = 32)
    {
        std::vector<BellPartial> v (parts);
        fillT (out, frames, [v] (int h, double t)
        {
            double a = 0.0;
            for (const auto& p : v)
                if (p.h == h) a += p.level * std::exp (-p.decay * t * 3.0);
            return a;
        });
    }

    // a bell of many partials: the given low ones and a scatter above them (fixed by `seed`)
    void bellScatter (Table& out, std::initializer_list<BellPartial> low, int from, int to, double density, double level, juce::uint32 seed)
    {
        std::vector<BellPartial> v (low);
        juce::Random r ((juce::int64) seed * 7919 + 17);
        for (int h = from; h <= to; ++h)
            if (r.nextFloat() < density)
                v.push_back ({ h, level * (0.3 + 0.7 * r.nextFloat()) / std::sqrt ((double) h / from), 1.0 + 4.0 * r.nextFloat() * std::sqrt ((double) h / from) });
        fillT (out, 32, [v] (int h, double t)
        {
            double a = 0.0;
            for (const auto& p : v)
                if (p.h == h) a += p.level * std::exp (-p.decay * t * 3.0);
            return a;
        });
    }

    //=== plain tables ===========================================================================
    void sawTable (Table& out, double tilt = 1.0) { fillT (out, 1, [tilt] (int h, double) { return 1.0 / std::pow ((double) h, tilt); }); }
    void squareTable (Table& out) { fillT (out, 1, [] (int h, double) { return h % 2 ? 1.0 / h : 0.0; }); }
    void subTable (Table& out, double second = 0.15) { fillT (out, 1, [second] (int h, double) { return h == 1 ? 1.0 : h == 2 ? second : 0.0; }); }

    // a saw (or square) through a resonant low-pass opening from `from` to `to` partials along the table
    void lowPass (Table& out, double from, double to, double reso, bool square, int frames = 32)
    {
        fillT (out, frames, [=] (int h, double t)
        {
            if (square && h % 2 == 0) return 0.0;
            const double fc = from * std::pow (to / from, t), x = h / fc;
            const double lp = 1.0 / std::sqrt (1.0 + std::pow (x, 8.0));
            const double pk = 1.0 + (reso - 1.0) * gauss (std::log (x) * 4.0);
            return lp * pk / h;
        });
    }

    // drawbars: harmonic -> level, one frame (or two settings morphing)
    void organ (Table& out, std::initializer_list<std::pair<int, double>> from, std::initializer_list<std::pair<int, double>> to = {})
    {
        std::vector<std::pair<int, double>> a (from), b (to);
        if (b.empty()) b = a;
        fillT (out, b == a ? 1 : 16, [a, b] (int h, double t)
        {
            double x = 0.0, y = 0.0;
            for (auto& p : a) if (p.first == h) x += p.second;
            for (auto& p : b) if (p.first == h) y += p.second;
            return x + (y - x) * t;
        });
    }

    //=== from the shared generators ============================================================
    void style (Table& out, const char* name, juce::uint32 seed)
    {
        const int i = styleNames (false).indexOf (name);
        generate (out, false, juce::jmax (0, i), seed);
    }
    void bassStyle (Table& out, const char* name, juce::uint32 seed)
    {
        const int i = styleNames (true).indexOf (name);
        generate (out, true, juce::jmax (0, i), seed);
    }
    void builtIn (Table& out, int group, const char* name, juce::uint32 seed = 1042)
    {
        for (int i = 0; i < aqBuiltinTableCount (group); ++i)
            if (juce::String (aqBuiltinTableName (group, i)) == name)
            {
                importBuiltIn (out, group, i, seed);
                return;
            }
        sawTable (out);
    }
    void growlModule (Table& out, int type) { tableFromSynthMenu (3001 + type, 1, out, 0); }

    //=== a preset =============================================================================
    struct Build
    {
        TableSet set;
        bool made[kNumTables] {};
        std::vector<std::pair<juce::String, float>> params;
        Table& A() { made[0] = true; return set.t[0]; }
        Table& B() { made[1] = true; return set.t[1]; }
        Table& C() { made[2] = true; return set.t[2]; }
        Table& D() { made[3] = true; return set.t[3]; }
        Build& p (const char* id, float v) { params.emplace_back (id, v); return *this; }
        // the partials lo .. hi (from 1) on a table
        void assign (int lo, int hi, int table) { for (int h = lo; h <= juce::jmin (hi, kH); ++h) set.assign[(size_t) h - 1] = (uint8_t) table; }
        void oddEven (int oddTable, int evenTable) { for (int h = 1; h <= kH; ++h) set.assign[(size_t) h - 1] = (uint8_t) (h % 2 ? oddTable : evenTable); }
    };

    // knob values used below
    enum Partials { p12 = 0, p24, p48, p64, p128, p256, p512, p1024 };
    enum Shape { lfoSine = 0, lfoTri, lfoRampUp, lfoRampDown, lfoSquare, lfoSteps };
    // (LFO Sync: 0 off, then 1/1 1/2 1/4 1/4T 1/4. 1/8 1/8T 1/8. 1/16 1/16T 1/16. 1/32)
    enum Sync { syncOff = 0, s1_1, s1_2, s1_4, s1_4T, s1_4D, s1_8, s1_8T, s1_8D, s1_16, s1_16T, s1_16D, s1_32 };
    // (Lock To: scales from 1, the chords from 18; Root 12 = the note played)
    enum Lock { lockOff = 0, lockMajor = 1, lockMinor = 2, lockMajPent = 12, lockMinPent = 13,
                chMajor = 18, chMinor, ch5, chSus2, chSus4, ch6, chm6, ch69, chMaj7, ch7, chm7, chm7b5, chDim7, chAug,
                chAdd9, chm9, chMaj9, ch11, chQuartal, chOctaves };
    constexpr float rootPlayed = 12.0f;

    struct Preset { const char* category; const char* name; void (*make) (Build&); };

    // a wobble / growl's LFO on Position: the depth, the shape, the note length
    void lfo (Build& b, float depth, int shape, int sync, float rateHz = 1.0f)
    {
        b.p ("posLfo", depth).p ("posLfoShape", (float) shape).p ("posLfoSync", (float) sync);
        if (sync == syncOff) b.p ("posLfoRate", rateHz);
    }
    void sweep (Build& b, float depth, float seconds) { b.p ("posEnv", depth).p ("posEnvTime", seconds); }

    const Preset kPresets[] =
    {
        //=== Growls ===========================================================================
        { "Growls", "Classic Wow", [] (Build& b) {
            vowelGrowl (b.A(), "UAOAU", 80.0, 0.8, 0.55, 0.6);
            b.p ("partials", p512).p ("position", 50.0f); lfo (b, 100.0f, lfoSine, s1_4); } },
        { "Growls", "Yoi Every Note", [] (Build& b) {
            vowelGrowl (b.A(), "OIIO", 75.0, 0.85, 0.5, 0.7);
            b.p ("partials", p512).p ("position", 0.0f); sweep (b, 100.0f, 0.35f); } },
        { "Growls", "Talking Yoi", [] (Build& b) {
            vowelGrowl (b.A(), "OIOAO", 75.0, 0.85, 0.5, 0.7);
            b.p ("partials", p512).p ("position", 50.0f); lfo (b, 100.0f, lfoTri, s1_2); } },
        { "Growls", "Comb Snarl", [] (Build& b) {
            vowelGrowl (b.A(), "AEA", 85.0, 0.7, 0.45, 0.8, 0.85, 3.0, 22.0);
            b.p ("partials", p512).p ("position", 50.0f); lfo (b, 100.0f, lfoRampUp, s1_8); } },
        { "Growls", "FM Gnarl", [] (Build& b) {
            fmGrowl (b.A(), 1, 1.0, 22.0, "OAO", 80.0, 0.6);
            b.p ("partials", p512).p ("position", 40.0f); lfo (b, 80.0f, lfoSine, s1_8); } },
        { "Growls", "FM Snarl Ratio 2", [] (Build& b) {
            fmGrowl (b.A(), 2, 1.0, 14.0, "AEIEA", 85.0, 0.6);
            b.p ("partials", p512).p ("position", 50.0f); lfo (b, 100.0f, lfoTri, s1_4); } },
        { "Growls", "Folded Roar", [] (Build& b) {
            foldGrowl (b.A(), 3.0, 30.0, "OAEAO", 80.0, 0.6, 0.2);
            b.p ("partials", p512).p ("position", 50.0f); lfo (b, 100.0f, lfoSine, s1_8T); } },
        { "Growls", "Phaser Gurgle", [] (Build& b) {
            phaserGrowl (b.A(), 4, 2.0, 30.0, 1.9, 0.95, 0.6);
            b.p ("partials", p512).p ("position", 50.0f); lfo (b, 100.0f, lfoTri, s1_4); } },
        { "Growls", "Riddim Vowel Steps", [] (Build& b) {
            vowelGrowl (b.A(), "UAIAOEU", 80.0, 0.85, 0.5, 0.4);
            b.p ("partials", p512).p ("position", 50.0f); lfo (b, 100.0f, lfoSteps, s1_16); } },
        { "Growls", "Square Wub", [] (Build& b) {
            vowelGrowl (b.A(), "UOAOU", 70.0, 0.75, 0.5, 0.0);
            b.p ("partials", p512).p ("position", 50.0f); lfo (b, 100.0f, lfoSine, s1_4); } },
        { "Growls", "Sub Under a Growl", [] (Build& b) {
            subTable (b.A(), 0.1);
            vowelGrowl (b.B(), "UAOAU", 80.0, 0.8, 0.5, 0.6);
            for (int h = 1; h <= 2; ++h) b.set.assign[(size_t) h - 1] = 0;
            b.assign (3, kH, 1);
            b.p ("partials", p512).p ("position", 50.0f); lfo (b, 100.0f, lfoSine, s1_8); } },
        { "Growls", "Sync Shout", [] (Build& b) {
            syncGrowl (b.A(), 3.0, 36.0, "AEA", 85.0, 0.6);
            b.p ("partials", p512).p ("position", 50.0f); lfo (b, 100.0f, lfoRampDown, s1_8); } },
        { "Growls", "Wide Gnash", [] (Build& b) {
            vowelGrowl (b.A(), "EAOAE", 85.0, 0.75, 0.5, 0.7);
            b.p ("partials", p512).p ("position", 50.0f).p ("width", 70.0f).p ("spread", 15.0f); lfo (b, 100.0f, lfoSine, s1_8); } },
        { "Growls", "Metal Growl", [] (Build& b) {
            vowelGrowl (b.A(), "AOA", 80.0, 0.8, 0.45, 0.7, 0.4, 6.0, 9.0);
            b.p ("partials", p512).p ("position", 50.0f).p ("stretch", 5.0f).p ("regionLo", 3.0f); lfo (b, 100.0f, lfoSine, s1_8); } },
        { "Growls", "Gargle", [] (Build& b) {
            vowelGrowl (b.A(), "OUO", 80.0, 0.7, 0.5, 0.8, 0.9, 4.0, 12.0);
            b.p ("partials", p512).p ("position", 50.0f); lfo (b, 100.0f, lfoSteps, s1_16T); } },
        { "Growls", "Slow Roar", [] (Build& b) {
            vowelGrowl (b.A(), "UOAEI", 75.0, 0.8, 0.5, 0.6);
            b.p ("partials", p512).p ("position", 0.0f); sweep (b, 100.0f, 1.5f); lfo (b, 30.0f, lfoTri, s1_2); } },
        { "Growls", "Velocity Growl", [] (Build& b) {
            vowelGrowl (b.A(), "UOAE", 80.0, 0.8, 0.5, 0.6);
            b.p ("partials", p512).p ("position", 10.0f).p ("velPos", 80.0f); lfo (b, 40.0f, lfoSine, s1_8); } },
        { "Growls", "Odd and Even Twins", [] (Build& b) {
            vowelGrowl (b.A(), "UAU", 80.0, 0.8, 0.5, 1.0);
            vowelGrowl (b.B(), "EIE", 80.0, 0.8, 0.5, 1.0);
            b.oddEven (0, 1);
            b.p ("partials", p512).p ("position", 50.0f).p ("posB", 25.0f); lfo (b, 100.0f, lfoSine, s1_8); } },
        { "Growls", "Vowel Saw Growl", [] (Build& b) {
            growlModule (b.A(), 0);
            b.p ("partials", p512).p ("position", 50.0f); lfo (b, 100.0f, lfoSine, s1_8); } },
        { "Growls", "FM Growl Table", [] (Build& b) {
            growlModule (b.A(), 1);
            b.p ("partials", p512).p ("position", 30.0f); sweep (b, 60.0f, 0.8f); lfo (b, 40.0f, lfoTri, s1_4); } },
        { "Growls", "Formant Square Growl", [] (Build& b) {
            growlModule (b.A(), 4);
            b.p ("partials", p512).p ("position", 50.0f); lfo (b, 100.0f, lfoSine, s1_8T); } },
        { "Growls", "Metal Comb Growl", [] (Build& b) {
            growlModule (b.A(), 5);
            b.p ("partials", p512).p ("position", 50.0f); lfo (b, 100.0f, lfoRampUp, s1_4); } },
        { "Growls", "Rolled Growl", [] (Build& b) {
            bassStyle (b.A(), "Growl", 2711);
            b.p ("partials", p512).p ("position", 50.0f); lfo (b, 100.0f, lfoSine, s1_8); } },
        { "Growls", "Sub Growl Roll", [] (Build& b) {
            bassStyle (b.A(), "Sub Growl", 3301);
            b.p ("partials", p512).p ("position", 50.0f); lfo (b, 100.0f, lfoTri, s1_4); } },
        { "Growls", "Formant Tear", [] (Build& b) {
            vowelGrowl (b.A(), "IAUAI", 90.0, 0.9, 0.35, 0.8, 0.5, 2.0, 16.0);
            b.p ("partials", p1024).p ("position", 50.0f); lfo (b, 100.0f, lfoRampDown, s1_16); } },
        { "Growls", "Halftime Moan", [] (Build& b) {
            vowelGrowl (b.A(), "UOOAU", 65.0, 0.85, 0.6, 0.5);
            b.p ("partials", p512).p ("position", 50.0f).p ("width", 40.0f); lfo (b, 100.0f, lfoSine, s1_2); } },

        //=== Bass ==============================================================================
        { "Bass", "Reese", [] (Build& b) {
            bassStyle (b.A(), "Reese", 1203);
            b.p ("position", 50.0f).p ("width", 50.0f).p ("drift", 10.0f).p ("driftRate", 0.2f); lfo (b, 30.0f, lfoTri, syncOff, 0.15f); } },
        { "Bass", "Hoover", [] (Build& b) {
            bassStyle (b.A(), "Hoover", 808);
            b.p ("position", 40.0f).p ("width", 60.0f).p ("spread", 25.0f); sweep (b, 30.0f, 0.4f); } },
        { "Bass", "Wobble 1/8", [] (Build& b) {
            bassStyle (b.A(), "Wobble", 4001);
            b.p ("partials", p512).p ("position", 50.0f); lfo (b, 100.0f, lfoSine, s1_8); } },
        { "Bass", "Wobble Triplets", [] (Build& b) {
            bassStyle (b.A(), "Wobble", 5150);
            b.p ("partials", p512).p ("position", 50.0f); lfo (b, 100.0f, lfoSine, s1_8T); } },
        { "Bass", "Screech", [] (Build& b) {
            bassStyle (b.A(), "Screech", 9091);
            b.p ("partials", p512).p ("position", 30.0f); lfo (b, 60.0f, lfoSine, s1_4); } },
        { "Bass", "Talking Bass", [] (Build& b) {
            bassStyle (b.A(), "Talking Bass", 4444);
            b.p ("position", 50.0f); lfo (b, 100.0f, lfoTri, s1_2); } },
        { "Bass", "Metal FM Bass", [] (Build& b) {
            bassStyle (b.A(), "Metal FM", 2112);
            b.p ("position", 80.0f); sweep (b, -60.0f, 0.4f); } },
        { "Bass", "Laser Bass", [] (Build& b) {
            bassStyle (b.A(), "Laser", 1313);
            b.p ("position", 0.0f); sweep (b, 100.0f, 0.12f); } },
        { "Bass", "Riddim Square", [] (Build& b) {
            bassStyle (b.A(), "Riddim Square", 2020);
            b.p ("position", 50.0f); lfo (b, 60.0f, lfoSquare, s1_16); } },
        { "Bass", "Fold Bass", [] (Build& b) {
            bassStyle (b.A(), "Fold Bass", 3003);
            b.p ("position", 30.0f); lfo (b, 60.0f, lfoSine, s1_4); } },
        { "Bass", "Deep Sub", [] (Build& b) {
            fillT (b.A(), 1, [] (int h, double) { return h == 1 ? 1.0 : h == 2 ? 0.2 : h == 3 ? 0.05 : 0.0; });
            b.p ("partials", p12); } },
        { "Bass", "Pluck Bass", [] (Build& b) {
            lowPass (b.A(), 1.5, 40.0, 3.0, false);
            b.p ("fade", 30.0f).p ("position", 100.0f); sweep (b, -90.0f, 0.2f); } },
        { "Bass", "Saw Bass", [] (Build& b) {
            lowPass (b.A(), 2.0, 60.0, 1.5, false);
            b.p ("position", 55.0f).p ("velPos", 40.0f); } },
        { "Bass", "Square Bass", [] (Build& b) {
            lowPass (b.A(), 2.0, 60.0, 2.0, true);
            b.p ("position", 45.0f).p ("velPos", 40.0f); } },

        //=== Bells and metal (inharmonic) =======================================================
        { "Bells and Metal", "Church Bell", [] (Build& b) {
            bellTable (b.A(), { { 1, 0.9, 0.5 }, { 2, 1.0, 0.8 }, { 3, 0.6, 1.2 }, { 4, 0.7, 1.4 }, { 5, 0.5, 1.8 }, { 6, 0.4, 2.2 },
                                { 8, 0.35, 2.8 }, { 10, 0.25, 3.4 }, { 12, 0.2, 4.0 }, { 15, 0.12, 5.0 }, { 18, 0.08, 6.0 } });
            b.p ("fade", 12.0f).p ("position", 0.0f).p ("lockScale", (float) chMinor).p ("lockRoot", rootPlayed).p ("lockAmount", 75.0f).p ("stretch", 4.0f).p ("regionLo", 2.0f);
            sweep (b, 100.0f, 4.0f); } },
        { "Bells and Metal", "Tubular Bell", [] (Build& b) {
            bellTable (b.A(), { { 1, 1.0, 0.4 }, { 2, 0.8, 0.7 }, { 3, 0.6, 1.0 }, { 4, 0.45, 1.4 }, { 5, 0.3, 1.9 }, { 6, 0.2, 2.5 } });
            b.p ("fade", 15.0f).p ("position", 0.0f).p ("stretch", 79.0f); sweep (b, 100.0f, 3.0f); } },
        { "Bells and Metal", "Glass Bell", [] (Build& b) {
            bellTable (b.A(), { { 1, 1.0, 0.6 }, { 3, 0.7, 1.0 }, { 5, 0.6, 1.5 }, { 7, 0.5, 2.0 }, { 11, 0.4, 2.6 }, { 13, 0.3, 3.0 }, { 17, 0.25, 3.6 } });
            b.p ("fade", 20.0f).p ("position", 0.0f).p ("stretch", 18.0f).p ("width", 40.0f); sweep (b, 100.0f, 2.5f); } },
        { "Bells and Metal", "Glockenspiel", [] (Build& b) {
            bellTable (b.A(), { { 1, 1.0, 0.6 }, { 2, 0.5, 1.4 }, { 3, 0.3, 2.2 }, { 4, 0.15, 3.0 } });
            b.p ("fade", 40.0f).p ("position", 0.0f).p ("stretch", 79.0f).p ("tilt", -2.0f); sweep (b, 100.0f, 1.2f); } },
        { "Bells and Metal", "Singing Bowl", [] (Build& b) {
            bellTable (b.A(), { { 1, 1.0, 0.2 }, { 2, 0.7, 0.35 }, { 3, 0.45, 0.6 }, { 4, 0.3, 0.9 }, { 5, 0.2, 1.2 } });
            b.p ("fade", 6.0f).p ("position", 0.0f).p ("stretch", 70.0f).p ("drift", 18.0f).p ("driftRate", 3.0f).p ("width", 50.0f); sweep (b, 100.0f, 8.0f); } },
        { "Bells and Metal", "Gamelan", [] (Build& b) {
            bellTable (b.A(), { { 1, 1.0, 0.5 }, { 2, 0.6, 0.9 }, { 3, 0.5, 1.2 }, { 4, 0.45, 1.5 }, { 6, 0.3, 2.0 }, { 8, 0.2, 2.6 } });
            b.p ("fade", 15.0f).p ("position", 0.0f).p ("lockScale", (float) lockMinPent).p ("lockRoot", rootPlayed).p ("lockAmount", 60.0f).p ("stretch", 10.0f).p ("regionLo", 2.0f);
            sweep (b, 100.0f, 2.5f); } },
        { "Bells and Metal", "Kalimba", [] (Build& b) {
            bellTable (b.A(), { { 1, 1.0, 0.8 }, { 2, 0.25, 2.5 }, { 3, 0.3, 3.5 } });
            b.p ("fade", 50.0f).p ("position", 0.0f).p ("stretch", 75.0f).p ("tilt", -4.0f); sweep (b, 100.0f, 0.6f); } },
        { "Bells and Metal", "Vibraphone", [] (Build& b) {
            bellTable (b.A(), { { 1, 1.0, 0.3 }, { 4, 0.45, 1.0 }, { 10, 0.15, 2.0 } });
            b.p ("fade", 18.0f).p ("position", 0.0f); sweep (b, 100.0f, 2.5f); lfo (b, 12.0f, lfoSine, syncOff, 5.0f); } },
        { "Bells and Metal", "Marimba", [] (Build& b) {
            bellTable (b.A(), { { 1, 1.0, 0.6 }, { 4, 0.5, 2.0 }, { 10, 0.15, 4.0 } });
            b.p ("fade", 45.0f).p ("position", 0.0f); sweep (b, 100.0f, 0.5f); } },
        { "Bells and Metal", "FM Bell", [] (Build& b) {
            Table& t = b.A();
            t.setFrames (32);
            for (int f = 0; f < 32; ++f)
            {
                const double index = 4.0 * std::exp (-3.0 * f / 31.0);
                float* amp = t.frame (f);
                std::fill (amp, amp + kH, 0.0f);
                for (int n = -30; n <= 30; ++n)
                {
                    const int h = std::abs (1 + n * 3);
                    if (h >= 1 && h <= kH) amp[h - 1] += (float) std::abs (besselJ (std::abs (n), index));
                }
                normalizeFrame (amp);
            }
            b.p ("fade", 20.0f).p ("position", 0.0f).p ("stretch", 12.0f).p ("regionLo", 2.0f); sweep (b, 100.0f, 2.0f); } },
        { "Bells and Metal", "Bell Cloud", [] (Build& b) {
            style (b.A(), "Bell", 5521);
            b.p ("fade", 10.0f).p ("position", 0.0f).p ("stretch", 30.0f).p ("drift", 30.0f).p ("driftRate", 0.5f).p ("width", 80.0f); sweep (b, 100.0f, 5.0f); } },
        { "Bells and Metal", "Shifted Metal", [] (Build& b) {
            bellScatter (b.A(), { { 1, 1.0, 0.5 }, { 2, 0.6, 0.8 }, { 3, 0.5, 1.0 } }, 4, 60, 0.18, 0.5, 77);
            b.p ("fade", 25.0f).p ("position", 0.0f).p ("shift", 140.0f).p ("regionLo", 2.0f); sweep (b, 100.0f, 2.0f); } },
        { "Bells and Metal", "Anvil", [] (Build& b) {
            bellScatter (b.A(), { { 1, 0.6, 1.5 }, { 2, 0.8, 2.0 } }, 3, 30, 0.35, 0.8, 909);
            b.p ("fade", 35.0f).p ("position", 0.0f).p ("stretch", 45.0f); sweep (b, 100.0f, 0.8f); } },
        { "Bells and Metal", "Wind Chimes", [] (Build& b) {
            bellScatter (b.A(), { { 1, 1.0, 0.4 }, { 2, 0.5, 0.8 } }, 3, 40, 0.3, 0.6, 31337);
            b.p ("fade", 15.0f).p ("position", 0.0f).p ("lockScale", (float) lockMajPent).p ("lockAmount", 100.0f).p ("stretch", 20.0f).p ("width", 70.0f);
            sweep (b, 100.0f, 3.0f); } },
        { "Bells and Metal", "Steel Drum", [] (Build& b) {
            bellTable (b.A(), { { 1, 1.0, 0.7 }, { 2, 0.9, 1.0 }, { 3, 0.4, 1.8 }, { 4, 0.3, 2.4 }, { 5, 0.15, 3.0 } });
            b.p ("fade", 35.0f).p ("position", 0.0f).p ("stretch", 3.0f); sweep (b, 100.0f, 0.9f); } },
        { "Bells and Metal", "Crystal Spread", [] (Build& b) {
            bellScatter (b.A(), { { 1, 1.0, 0.4 } }, 5, 90, 0.1, 0.7, 4242);
            b.p ("fade", 15.0f).p ("position", 0.0f).p ("stretch", 25.0f).p ("spread", 30.0f).p ("width", 90.0f); sweep (b, 100.0f, 3.5f); } },
        { "Bells and Metal", "Gong Wash", [] (Build& b) {
            bellScatter (b.A(), { { 1, 1.0, 0.2 }, { 2, 0.7, 0.3 } }, 3, 200, 0.25, 0.6, 1001);
            b.p ("fade", 6.0f).p ("position", 0.0f).p ("stretch", 35.0f).p ("drift", 40.0f).p ("driftRate", 1.5f).p ("width", 80.0f); sweep (b, 100.0f, 9.0f); } },

        //=== Leads ============================================================================
        { "Leads", "Saw Lead", [] (Build& b) {
            sawTable (b.A()); b.p ("spread", 12.0f).p ("width", 40.0f); } },
        { "Leads", "Sync Lead", [] (Build& b) {
            style (b.A(), "Sync Sweep", 303); b.p ("position", 0.0f).p ("velPos", 20.0f); sweep (b, 70.0f, 0.5f); } },
        { "Leads", "Formant Lead", [] (Build& b) {
            style (b.A(), "Formant Sweep", 5050); b.p ("position", 50.0f); lfo (b, 40.0f, lfoSine, syncOff, 5.5f); } },
        { "Leads", "Hollow Square Lead", [] (Build& b) {
            squareTable (b.A()); b.p ("tilt", -2.0f).p ("width", 25.0f); } },
        { "Leads", "Screamer", [] (Build& b) {
            syncGrowl (b.A(), 3.0, 14.0, "AI", 120.0, 0.5); b.p ("position", 30.0f); sweep (b, 50.0f, 0.6f); lfo (b, 10.0f, lfoSine, syncOff, 5.5f); } },
        { "Leads", "Pulse Lead", [] (Build& b) {
            style (b.A(), "Pulse Width", 2222); b.p ("position", 50.0f); lfo (b, 60.0f, lfoTri, syncOff, 0.4f); } },
        { "Leads", "FM Lead", [] (Build& b) {
            style (b.A(), "FM Spectrum", 707); b.p ("position", 70.0f); sweep (b, -60.0f, 0.7f); } },
        { "Leads", "Chip Lead", [] (Build& b) {
            squareTable (b.A()); b.p ("partials", p24).p ("nyquist", 0.0f); } },

        //=== Pads =============================================================================
        { "Pads", "Shimmer Pad", [] (Build& b) {
            style (b.A(), "Shimmer", 404); b.p ("position", 30.0f).p ("width", 80.0f).p ("drift", 40.0f).p ("driftRate", 0.2f); lfo (b, 30.0f, lfoTri, syncOff, 0.1f); } },
        { "Pads", "Spectral Cloud Pad", [] (Build& b) {
            style (b.A(), "Spectral Cloud", 909); b.p ("position", 50.0f).p ("width", 100.0f).p ("drift", 60.0f).p ("driftRate", 0.15f); lfo (b, 50.0f, lfoSine, syncOff, 0.07f); } },
        { "Pads", "Choir Pad", [] (Build& b) {
            vowelGrowl (b.A(), "AOUOA", 180.0, 0.6, 0.9, 1.0, 0.0, 4.0, 4.0, 32);
            b.p ("position", 50.0f).p ("width", 60.0f).p ("spread", 8.0f).p ("drift", 30.0f).p ("driftRate", 0.3f); lfo (b, 60.0f, lfoSine, syncOff, 0.12f); } },
        { "Pads", "Slow Sweep Pad", [] (Build& b) {
            lowPass (b.A(), 1.5, 120.0, 3.0, false); b.p ("position", 0.0f).p ("width", 60.0f).p ("spread", 10.0f); sweep (b, 100.0f, 6.0f); } },
        { "Pads", "Warm Stack", [] (Build& b) {
            style (b.A(), "Sine Stack", 606); b.p ("position", 40.0f).p ("width", 70.0f).p ("spread", 15.0f).p ("drift", 30.0f); } },
        { "Pads", "Glass Pad", [] (Build& b) {
            bellScatter (b.A(), { { 1, 1.0, 0.1 }, { 2, 0.5, 0.2 } }, 3, 48, 0.25, 0.5, 2468);
            b.p ("position", 10.0f).p ("stretch", 10.0f).p ("width", 80.0f).p ("drift", 25.0f).p ("driftRate", 0.25f); lfo (b, 20.0f, lfoSine, syncOff, 0.08f); } },
        { "Pads", "Drift Pad", [] (Build& b) {
            sawTable (b.A(), 1.3); b.p ("width", 90.0f).p ("drift", 70.0f).p ("driftRate", 0.4f).p ("tilt", -3.0f); } },
        { "Pads", "Major Pad", [] (Build& b) {
            sawTable (b.A(), 1.1); b.p ("lockScale", (float) chMajor).p ("lockRoot", rootPlayed).p ("width", 50.0f).p ("drift", 20.0f).p ("tilt", -2.0f); } },
        { "Pads", "Minor 9 Pad", [] (Build& b) {
            style (b.A(), "Spectral Cloud", 1212); b.p ("lockScale", (float) chm9).p ("lockRoot", rootPlayed).p ("width", 80.0f); lfo (b, 40.0f, lfoSine, syncOff, 0.08f); } },
        { "Pads", "Odd and Even Breath", [] (Build& b) {
            style (b.A(), "Odd to Even", 3131); b.p ("position", 50.0f).p ("width", 50.0f); lfo (b, 100.0f, lfoSine, syncOff, 0.1f); } },

        //=== Keys and organ ===================================================================
        { "Keys and Organ", "Drawbar Organ", [] (Build& b) {
            organ (b.A(), { { 1, 1.0 }, { 2, 0.8 }, { 3, 0.6 }, { 4, 0.5 }, { 6, 0.3 }, { 8, 0.4 } }); } },
        { "Keys and Organ", "Jazz Organ", [] (Build& b) {
            organ (b.A(), { { 1, 1.0 }, { 2, 0.9 }, { 3, 0.8 } }, { { 1, 1.0 }, { 2, 0.9 }, { 3, 0.8 }, { 6, 0.5 }, { 8, 0.5 } });
            b.p ("position", 0.0f).p ("velPos", 60.0f); lfo (b, 6.0f, lfoSine, syncOff, 6.5f); } },
        { "Keys and Organ", "Morphing Organ", [] (Build& b) {
            style (b.A(), "Organ Stops", 1818); b.p ("position", 0.0f); lfo (b, 100.0f, lfoTri, syncOff, 0.15f); } },
        { "Keys and Organ", "Electric Piano", [] (Build& b) {
            Table& t = b.A();
            t.setFrames (32);
            for (int f = 0; f < 32; ++f)
            {
                const double index = 2.2 * std::exp (-4.0 * f / 31.0);
                float* amp = t.frame (f);
                std::fill (amp, amp + kH, 0.0f);
                for (int n = -20; n <= 20; ++n)
                {
                    const int h = std::abs (1 + n * 1);
                    if (h >= 1 && h <= kH) amp[h - 1] += (float) std::abs (besselJ (std::abs (n), index));
                }
                amp[13] += (float) (0.15 * std::exp (-6.0 * f / 31.0));   // (the tine's ping)
                normalizeFrame (amp);
            }
            b.p ("fade", 12.0f).p ("position", 0.0f).p ("velPos", -30.0f).p ("stretch", 2.0f).p ("regionLo", 2.0f); sweep (b, 100.0f, 1.4f); } },
        { "Keys and Organ", "Clav", [] (Build& b) {
            style (b.A(), "Pulse Width", 6161); b.p ("position", 80.0f).p ("fade", 30.0f); sweep (b, -70.0f, 0.3f); } },
        { "Keys and Organ", "Harpsichord", [] (Build& b) {
            lowPass (b.A(), 6.0, 200.0, 1.5, false); b.p ("fade", 20.0f).p ("position", 100.0f).p ("stretch", 1.0f); sweep (b, -50.0f, 1.0f); } },

        //=== Plucks ===========================================================================
        { "Plucks", "Pluck Sweep", [] (Build& b) {
            lowPass (b.A(), 1.2, 80.0, 4.0, false); b.p ("fade", 40.0f).p ("position", 100.0f); sweep (b, -100.0f, 0.25f); } },
        { "Plucks", "Harp", [] (Build& b) {
            bellTable (b.A(), { { 1, 1.0, 0.3 }, { 2, 0.6, 0.6 }, { 3, 0.4, 1.0 }, { 4, 0.3, 1.4 }, { 5, 0.2, 1.8 }, { 6, 0.12, 2.2 }, { 8, 0.08, 3.0 } });
            b.p ("fade", 25.0f).p ("position", 0.0f).p ("stretch", 1.0f); sweep (b, 100.0f, 1.2f); } },
        { "Plucks", "Mouth Harp", [] (Build& b) {
            builtIn (b.A(), 0, "Mouth Harp"); b.p ("fade", 20.0f).p ("position", 0.0f); sweep (b, 100.0f, 0.4f); } },
        { "Plucks", "Comb Pluck", [] (Build& b) {
            style (b.A(), "Comb Sweep", 5353); b.p ("fade", 40.0f).p ("position", 0.0f); sweep (b, 100.0f, 0.3f); } },
        { "Plucks", "Koto", [] (Build& b) {
            bellTable (b.A(), { { 1, 1.0, 0.5 }, { 2, 0.8, 0.8 }, { 3, 0.7, 1.2 }, { 4, 0.4, 1.6 }, { 5, 0.35, 2.0 }, { 7, 0.2, 2.8 }, { 9, 0.15, 3.4 } });
            b.p ("fade", 30.0f).p ("position", 0.0f).p ("stretch", 3.0f).p ("velPos", -20.0f); sweep (b, 100.0f, 0.7f); } },
        { "Plucks", "Bell Pluck", [] (Build& b) {
            bellTable (b.A(), { { 1, 1.0, 1.0 }, { 3, 0.6, 2.0 }, { 5, 0.4, 3.0 }, { 9, 0.3, 4.0 } });
            b.p ("fade", 40.0f).p ("position", 0.0f).p ("stretch", 12.0f); sweep (b, 100.0f, 0.5f); } },

        //=== Vocal and formant =================================================================
        { "Vocal", "Vowel Morph", [] (Build& b) {
            style (b.A(), "Vowels", 1111); b.p ("position", 50.0f); lfo (b, 100.0f, lfoSine, syncOff, 0.5f); } },
        { "Vocal", "Talk Box", [] (Build& b) {
            vowelGrowl (b.A(), "UAEIOU", 140.0, 0.8, 0.6, 1.0, 0.0, 4.0, 4.0, 32);
            b.p ("position", 50.0f); lfo (b, 100.0f, lfoSteps, s1_8); } },
        { "Vocal", "Choir Ahh", [] (Build& b) {
            vowelGrowl (b.A(), "A", 200.0, 0.6, 0.9, 1.0, 0.0, 4.0, 4.0, 1);
            b.p ("spread", 12.0f).p ("drift", 35.0f).p ("driftRate", 0.5f).p ("width", 70.0f); } },
        { "Vocal", "Choir Ooh", [] (Build& b) {
            vowelGrowl (b.A(), "U", 200.0, 0.6, 1.0, 1.0, 0.0, 4.0, 4.0, 1);
            b.p ("spread", 10.0f).p ("drift", 35.0f).p ("driftRate", 0.4f).p ("width", 70.0f); } },
        { "Vocal", "Formant Sweep", [] (Build& b) {
            style (b.A(), "Formant Sweep", 2525); b.p ("position", 0.0f); sweep (b, 100.0f, 2.0f); } },
        { "Vocal", "Wah Voice", [] (Build& b) {
            vowelGrowl (b.A(), "UA", 120.0, 0.8, 0.6, 1.0, 0.0, 4.0, 4.0, 32);
            b.p ("position", 0.0f).p ("velPos", 70.0f); sweep (b, 60.0f, 0.3f); } },

        //=== Chords (partials locked to a chord built on each note) =============================
        { "Chords", "Major Chord", [] (Build& b) {
            sawTable (b.A(), 0.9); b.p ("lockScale", (float) chMajor).p ("lockRoot", rootPlayed); } },
        { "Chords", "Minor 7 Chord", [] (Build& b) {
            sawTable (b.A(), 0.9); b.p ("lockScale", (float) chm7).p ("lockRoot", rootPlayed); } },
        { "Chords", "Sus4 Stab", [] (Build& b) {
            lowPass (b.A(), 3.0, 80.0, 2.0, false); b.p ("fade", 30.0f).p ("lockScale", (float) chSus4).p ("lockRoot", rootPlayed).p ("position", 90.0f); sweep (b, -70.0f, 0.4f); } },
        { "Chords", "Major 9 Shimmer", [] (Build& b) {
            style (b.A(), "Shimmer", 999); b.p ("lockScale", (float) chMaj9).p ("lockRoot", rootPlayed).p ("width", 70.0f).p ("drift", 20.0f); lfo (b, 30.0f, lfoSine, syncOff, 0.1f); } },
        { "Chords", "Quartal Bell", [] (Build& b) {
            bellScatter (b.A(), { { 1, 1.0, 0.5 }, { 2, 0.6, 0.8 } }, 3, 32, 0.4, 0.6, 515);
            b.p ("fade", 15.0f).p ("lockScale", (float) chQuartal).p ("lockRoot", rootPlayed).p ("position", 0.0f); sweep (b, 100.0f, 2.5f); } },
        { "Chords", "Power Fifths", [] (Build& b) {
            sawTable (b.A(), 0.8); b.p ("lockScale", (float) ch5).p ("lockRoot", rootPlayed).p ("width", 40.0f).p ("spread", 10.0f); } },
        { "Chords", "Octaves", [] (Build& b) {
            style (b.A(), "Organ Stops", 3737); b.p ("lockScale", (float) chOctaves).p ("lockRoot", rootPlayed).p ("position", 50.0f); } },

        //=== Evolving and FX ===================================================================
        { "Evolving and FX", "Sine Walk", [] (Build& b) {
            style (b.A(), "Sine Walk", 1717); b.p ("position", 50.0f); lfo (b, 100.0f, lfoTri, syncOff, 0.05f); } },
        { "Evolving and FX", "Additive Dice", [] (Build& b) {
            style (b.A(), "Additive Dice", 8008); b.p ("position", 50.0f).p ("drift", 40.0f); lfo (b, 100.0f, lfoSine, syncOff, 0.2f); } },
        { "Evolving and FX", "Comb Sweep", [] (Build& b) {
            style (b.A(), "Comb Sweep", 3434); b.p ("position", 50.0f); lfo (b, 100.0f, lfoTri, syncOff, 0.15f); } },
        { "Evolving and FX", "Inharmonic Drift", [] (Build& b) {
            style (b.A(), "Spectral Cloud", 4040); b.p ("position", 30.0f).p ("stretch", 35.0f).p ("drift", 70.0f).p ("driftRate", 0.3f).p ("width", 100.0f); } },
        { "Evolving and FX", "Four Tables in Bands", [] (Build& b) {
            style (b.A(), "Vowels", 2001); style (b.B(), "Bell", 2002); style (b.C(), "Shimmer", 2003); style (b.D(), "Spectral Cloud", 2004);
            for (int h = 1; h <= kH; ++h) b.set.assign[(size_t) h - 1] = (uint8_t) juce::jlimit (0, 3, (int) std::floor (std::log2 ((double) h) / 2.5));
            b.p ("position", 50.0f).p ("posB", 25.0f).p ("posC", 50.0f).p ("posD", 75.0f); lfo (b, 50.0f, lfoSine, syncOff, 0.1f); } },
        { "Evolving and FX", "Odd and Even Swap", [] (Build& b) {
            style (b.A(), "Harmonic Series", 1919); style (b.B(), "Comb Sweep", 2929); b.oddEven (0, 1);
            b.p ("position", 50.0f).p ("posB", 50.0f); lfo (b, 100.0f, lfoSine, syncOff, 0.2f); } },
        { "Evolving and FX", "Riser", [] (Build& b) {
            lowPass (b.A(), 1.2, 200.0, 5.0, false); b.p ("position", 0.0f).p ("width", 60.0f).p ("spread", 20.0f); sweep (b, 100.0f, 8.0f); } },
        { "Evolving and FX", "Noise Cloud", [] (Build& b) {
            builtIn (b.A(), 0, "Pink Noise"); b.p ("drift", 50.0f).p ("width", 100.0f).p ("spread", 40.0f); } },
        { "Evolving and FX", "Laser Zap", [] (Build& b) {
            bassStyle (b.A(), "Laser", 6006); b.p ("position", 0.0f); sweep (b, 100.0f, 0.15f); } },
        { "Evolving and FX", "Harmonic Rain", [] (Build& b) {
            style (b.A(), "Harmonic Series", 2323); b.p ("position", 50.0f).p ("width", 80.0f); lfo (b, 100.0f, lfoSteps, s1_16); } },
    };
}

int AdditiveWavetableModule::numPresets() { return (int) std::size (kPresets); }
juce::String AdditiveWavetableModule::presetName (int i) { return kPresets[juce::jlimit (0, numPresets() - 1, i)].name; }
juce::String AdditiveWavetableModule::presetCategory (int i) { return kPresets[juce::jlimit (0, numPresets() - 1, i)].category; }

void AdditiveWavetableModule::applyPreset (int i)
{
    if (i < 0 || i >= numPresets()) return;
    const auto& pr = kPresets[i];
    Build b;
    pr.make (b);
    // a table the preset leaves alone: a copy of A (Assign moves partials onto it, its Pos offsets it)
    for (int t = 1; t < kNumTables; ++t)
        if (! b.made[t]) b.set.t[(size_t) t] = b.set.t[0];
    // every table named after the preset
    static const char* const letters[kNumTables] = { "A", "B", "C", "D" };
    for (int t = 0; t < kNumTables; ++t)
        b.set.t[(size_t) t].name = juce::String (pr.name) + (t == 0 ? juce::String() : juce::String (" ") + letters[t]);

    beginEdit();
    {
        const juce::ScopedLock sl (editLock);
        edit = std::move (b.set);
        editTable = 0;
        editFrame = 0;
        editFramePicked = false;
    }
    // the knobs: back to their defaults (all but Volume, Voices and the hidden trim), then the preset's
    const auto& specs = getDescriptor().params;
    for (int k = 0; k < (int) specs.size(); ++k)
    {
        const auto& id = specs[(size_t) k].id;
        if (id == "volume" || id == "voices" || id == "outTrim" || id == "roll") continue;
        setParameterByIndex (k, specs[(size_t) k].defaultValue);
    }
    for (const auto& kv : b.params)
        setParameter (kv.first, kv.second);
    currentPreset = pr.name;
    publish();
}
