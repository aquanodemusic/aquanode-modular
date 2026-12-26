#pragma once
//==============================================================================
// Nordic, the second round: equalisers, the phase, comb, voice and wah filters,
// Overdrive. Like NordicDsp.h: read off recordings, no code of the original seen
// (Tools/NordicRemakes has the measurements).
//==============================================================================
#include "NordicDsp.h"

namespace nordic
{
//==============================================================================
// Equalisers: 18 dB up or down, a cut being the exact opposite of a boost
//==============================================================================
struct Biquad
{
    float b0 { 1 }, b1 { 0 }, b2 { 0 }, a1 { 0 }, a2 { 0 };
    // (direct form 1's memory, kept per voice)
    struct State { float x1 { 0 }, x2 { 0 }, y1 { 0 }, y2 { 0 }; };
    float run (State& s, float x) const noexcept
    {
        const float y = b0 * x + b1 * s.x1 + b2 * s.x2 - a1 * s.y1 - a2 * s.y2;
        s.x2 = s.x1; s.x1 = x; s.y2 = s.y1; s.y1 = std::abs (y) < 1.0e-20f ? 0.0f : y;
        return y;
    }
    // numerator and denominator change places
    void turnOver() noexcept
    {
        const float g = 1.0f / b0;
        const Biquad o { g, a1 * g, a2 * g, b1 * g, b2 * g };
        *this = o;
    }
    static double gainOf (float knob) noexcept { return std::pow (10.0, 18.0 * std::abs ((double) bipolar (knob)) / 20.0); }
    // width: 1 is an octave or so (its damping is 0.7071 of it)
    static Biquad peak (double hz, double width, float knob, double fs) noexcept
    {
        const double w = 2.0 * 3.14159265358979 * std::min (hz, 0.49 * fs) / fs, d = std::sin (w) * width * 0.70710678, g = gainOf (knob), n = 1.0 / (1.0 + d);
        Biquad q { (float) ((1.0 + d * g) * n), (float) (-2.0 * std::cos (w) * n), (float) ((1.0 - d * g) * n), (float) (-2.0 * std::cos (w) * n), (float) ((1.0 - d) * n) };
        if (knob < 64.0f) q.turnOver();
        return q;
    }
    static Biquad low (double hz, float knob, double fs) noexcept
    {
        const double p = std::exp (-2.0 * 3.14159265358979 * hz / fs), g = gainOf (knob);
        Biquad q { (float) (1.0 + (g - 1.0) * (1.0 - p)), (float) -p, 0.0f, (float) -p, 0.0f };
        if (knob < 64.0f) q.turnOver();
        return q;
    }
    static Biquad high (double hz, float knob, double fs) noexcept
    {
        const double t = std::tan (3.14159265358979 * hz / fs), p = (1.0 - t) / (1.0 + t), g = (gainOf (knob) - 1.0) * 0.5 * (1.0 + p);
        Biquad q { (float) (1.0 + g), (float) (-p - g), 0.0f, (float) -p, 0.0f };
        if (knob < 64.0f) q.turnOver();
        return q;
    }
};

struct Eq final : Core
{
    enum Kind { Peak, Two, Three } const kind;   // [freq, gain, width, on, level] / [lo, hi, level, on, lo freq, hi freq] / [lo, mid, mid freq, hi, level, on, lo freq, hi freq]
    explicit Eq (Kind k) : kind (k) {}
    struct Voice { Biquad q[3]; Biquad::State s[3]; float last[8] { -1, -1, -1, -1, -1, -1, -1, -1 }; float level { 1 }; } a[kVoices];
    void reset (int v) override { for (auto& s : a[v].s) s = {}; a[v].last[0] = -1.0f; }
    void control (int v) override
    {
        auto& x = a[v];
        const int n = kind == Peak ? 5 : kind == Two ? 6 : 8;
        if (std::equal (p, p + n, x.last)) return;
        std::copy (p, p + n, x.last);
        static constexpr double lows[3] = { 80.0, 110.0, 160.0 }, highs[3] = { 8000.0, 6000.0, 12000.0 };   // (as they sound, in the list's order)
        auto pick = [] (const double (&t)[3], float k) { return t[std::min (2, std::max (0, (int) (k + 0.5f)))]; };
        if (kind == Peak)
        {
            x.q[0] = Biquad::peak (20.0 * std::pow (800.0, p[0] / 127.0), 2.0 * (1.0 - p[2] / 128.0), p[1], fs);
            x.level = expLevel (p[4]);
            return;
        }
        const int o = kind == Two ? 0 : 2;
        x.q[0] = Biquad::low (pick (lows, p[4 + o]), p[0], fs);
        x.q[1] = Biquad::high (pick (highs, p[5 + o]), p[1 + o], fs);
        if (kind == Three) x.q[2] = Biquad::peak (100.0 * std::pow (80.0, p[2] / 127.0), 1.0, p[1], fs);
        x.level = expLevel (p[2 + o]);
    }
    void tick (int v, const float* in, float* out) override
    {
        auto& x = a[v];
        if (p[kind == Three ? 5 : 3] < 0.5f) { out[0] = in[0]; return; }
        float y = in[0] * x.level;
        y = x.q[0].run (x.s[0], y);
        if (kind != Peak) y = x.q[1].run (x.s[1], y);
        if (kind == Three) y = x.q[2].run (x.s[2], y);
        out[0] = clip4 (y);
    }
};

struct WahWah final : Core       // [mod amount, sweep, on]; in, mod: 290 Hz to 2.2 kHz, wider and louder on the way
{
    float low[kVoices], band[kVoices];
    void reset (int v) override { low[v] = band[v] = 0.0f; }
    void tick (int v, const float* in, float* out) override
    {
        if (p[2] < 0.5f) { out[0] = in[0]; return; }
        const float x = std::min (1.0f, std::max (0.0f, knob01 (p[1]) + (has (1) ? in[1] * knob01 (p[0]) : 0.0f))), x2 = x * x;
        const float f = (float) (96000.0 / fs) * (0.019f + 0.12207f * x2), q = 0.1f + 0.34f * x2, g = 0.56f + 1.6f * x2;
        low[v] += f * band[v];
        band[v] = clip4 (band[v] + f * (in[0] - low[v] - q * band[v]));
        out[0] = clip4 (g * band[v]);
    }
};

//==============================================================================
// FltPhase and FltComb: something that turns the phase, in a loop one sample late.
// Notch: the input beside it. Peak and Deep: fed back, and 0.4 / 0.6 of the input
// taken from or added to it
//==============================================================================
struct PhaseLoop
{
    static float mix (int type, float fb, float wet, float x) noexcept { return type == 0 ? wet + fb * x : type == 1 ? wet - 0.4f * fb * x : wet + 0.6f * fb * x; }
    static float back (int type, float fb, float loss) noexcept { return type == 0 ? 0.0f : fb * loss; }
};

struct FltPhase final : Core     // [pitch mod, freq, spread mod, fb, notches, spread, on, level, fb mod, type, kbt]; in, pitch by amount, spread, fb, pitch
{
    struct Voice { float s[6][2] {}, last { 0 }, key { 64 }; } a[kVoices];
    float base[kVoices] {}, level[kVoices] {};
    void reset (int v) override { const float k = a[v].key; a[v] = {}; a[v].key = k; }
    void noteOn (int v, float note, float, bool) override { a[v].key = note; }
    void control (int v) override
    {
        base[v] = p[1] * (12.0f * 7.3219281f / 127.0f) + (a[v].key + bend - 64.0f) * 0.25f * std::floor (p[10] + 0.5f);
        level[v] = expLevel (p[7]);
    }
    void tick (int v, const float* in, float* out) override
    {
        if (p[6] < 0.5f) { out[0] = in[0]; return; }
        auto& q = a[v];
        // (100 Hz to 16 kHz over the knob, as notes above 100 Hz)
        float f = PitchTables::look (pitch->f, 43.3496f + base[v]), semis = 0.0f;
        if (has (4)) semis += 64.0f * in[4];
        if (has (1)) semis += 64.0f * in[1] * knob01 (p[0]);
        if (semis != 0.0f) f = std::min (1.2748f, f * std::exp2 (semis / 12.0f));    // (what comes in bends the coefficient, not the knob)
        const float d = std::min (1.0f, std::max (0.0234f, p[5] * (1.0f / 128.0f) + (p[5] >= 127.0f ? 0.0078125f : 0.0f) + (has (2) ? in[2] * knob01 (p[2]) : 0.0f)));
        const float fb = std::min (1.0f, std::max (-1.0f, bipolar (p[3]) + (has (3) ? 2.0f * in[3] * knob01 (p[8]) : 0.0f)));
        const int type = std::min (2, (int) (p[9] + 0.5f)), n = std::min (6, 1 + (int) (p[4] + 0.5f));
        const float x = in[0] * level[v], a2 = 1.0f - 2.0f * d * f * (1.0f - 0.5f * f), a1 = f * f - 1.0f - a2;
        float y = clip4 (x + PhaseLoop::back (type, fb, 0.99951f) * q.last);
        for (int i = 0; i < n; ++i)      // an all-pass of the second order each
        {
            const float w = y - a1 * q.s[i][0] - a2 * q.s[i][1];
            y = a2 * w + a1 * q.s[i][0] + q.s[i][1];
            q.s[i][1] = q.s[i][0]; q.s[i][0] = std::abs (w) < 1.0e-20f ? 0.0f : w;
        }
        q.last = y = clip4 (y);
        out[0] = clip4 (PhaseLoop::mix (type, fb, y, x));
    }
};

// A delay line; reads between the samples through a cubic over four of them, as the original's
struct Line
{
    std::vector<float> z;
    std::uint32_t mask { 0 }, at { 0 };
    void size (std::size_t least) { std::size_t n = 16; while (n < least + 8) n *= 2; z.assign (n, 0.0f); mask = (std::uint32_t) n - 1; at = 0; }
    void clear() { std::fill (z.begin(), z.end(), 0.0f); }
    void write (float x) noexcept { at = (at + 1) & mask; z[at] = x; }
    float tap (int samples) const noexcept { return z[(at - (std::uint32_t) samples) & mask]; }     // 0: what was written last
    float read (float samples) const noexcept
    {
        const float d = std::min ((float) mask - 4.0f, std::max (1.0f, samples));
        const int i = (int) d;
        const float m = d - (float) i, m1 = 1.0f - m, m2 = 2.0f - m, mp = 1.0f + m;
        return -m * m1 * m2 * (1.0f / 6.0f) * tap (i - 1) + mp * m1 * m2 * 0.5f * tap (i) + m * mp * m2 * 0.5f * tap (i + 1) - m * mp * m1 * (1.0f / 6.0f) * tap (i + 2);
    }
};

struct OnePole
{
    float y { 0 };
    float low (float x, float g) noexcept { y += g * (x - y); if (std::abs (y) < 1.0e-20f) y = 0.0f; return y; }
};

struct FltComb final : Core      // [freq, pitch mod, kbt, fb, fb mod, type, level, on]
{
    Line line[kVoices];
    float key[kVoices], last[kVoices] {}, base[kVoices] {}, level[kVoices] {};
    FltComb() { std::fill (key, key + kVoices, 64.0f); }
    void prepare (double rate) override { for (auto& l : line) l.size ((std::size_t) (rate / 8.0) + 16); Core::prepare (rate); }
    void reset (int v) override { line[v].clear(); last[v] = 0.0f; }
    void noteOn (int v, float note, float, bool) override { key[v] = note; }
    void control (int v) override { base[v] = p[0] + (key[v] + bend - 64.0f) * 0.25f * std::floor (p[2] + 0.5f); level[v] = expLevel (p[6]); }
    void tick (int v, const float* in, float* out) override
    {
        if (p[7] < 0.5f) { out[0] = in[0]; return; }
        float note = base[v];
        if (has (1)) note += 64.0f * in[1];
        if (has (2)) note += 64.0f * in[2] * expLevel (p[1]);
        const float fb = std::min (1.0f, std::max (-1.0f, bipolar (p[3]) + (has (3) ? 2.0f * in[3] * knob01 (p[4]) : 0.0f)));
        const int type = std::min (2, (int) (p[5] + 0.5f));
        const float x = in[0] * level[v];
        line[v].write (clip4 (x + PhaseLoop::back (type, fb, 0.9f) * last[v]));
        // (the loop's own sample is part of the period)
        // and the pitch is the oscillators': steps of 0.18 Hz, rounded down
        const double hz = std::max (8.0, std::floor ((double) hzOf (note) / kGridHz + 1.0e-4) * kGridHz);
        const float y = last[v] = line[v].read ((float) (fs / hz) - 1.0f);
        out[0] = clip4 (PhaseLoop::mix (type, fb, y, x));
    }
};

//==============================================================================
struct FltVoice final : Core     // [vowel 1, 2, 3, level, position, position mod, freq, freq mod, res, on]; in, position, freq
{
    // the four formants as notes (a quarter tone apart at least), and the level of the third and fourth
    struct Vowel { float n[4], g3, g4; };
    static const Vowel& vowel (int i) noexcept
    {
        static const Vowel t[9] = {
            { { 75.0f, 81.5f, 98.5f, 102.0f }, 0.2582f, 0.1983f },     // A
            { { 65.0f, 97.0f, 101.0f, 105.0f }, 0.2582f, 0.1983f },    // E
            { { 61.0f, 98.5f, 105.0f, 106.5f }, 0.2582f, 0.1983f },    // I
            { { 63.5f, 76.0f, 98.5f, 104.0f }, 0.02236f, 0.011f },     // O
            { { 63.5f, 92.0f, 97.5f, 103.5f }, 0.2582f, 0.1983f },     // U
            { { 60.0f, 95.5f, 100.0f, 104.0f }, 0.2582f, 0.1983f },    // Y
            { { 67.5f, 77.0f, 98.5f, 104.0f }, 0.0559f, 0.0043f },     // AA
            { { 79.0f, 92.5f, 99.0f, 105.0f }, 0.2582f, 0.1983f },     // AE
            { { 70.0f, 91.5f, 98.0f, 105.0f }, 0.2582f, 0.1983f } };   // OE
        return t[std::min (8, std::max (0, i))];
    }
    struct Voice { float low[3] {}, band[3] {}, top { 0 }; } a[kVoices];
    float f[kVoices][4] {}, g3[kVoices] {}, g4[kVoices] {}, q[kVoices] {}, level[kVoices] {};
    struct Set { float f[3][4], g3[3], g4[3]; } set[kVoices];
    void reset (int v) override { a[v] = {}; }
    void control (int v) override
    {
        for (int i = 0; i < 3; ++i)
        {
            const auto& w = vowel ((int) (p[i] + 0.5f));
            for (int k = 0; k < 4; ++k) set[v].f[i][k] = (float) (2.0 * 3.14159265358979 * 440.0 / fs) * std::exp2 ((w.n[k] - 69.0f) / 12.0f);
            set[v].g3[i] = w.g3; set[v].g4[i] = w.g4;
        }
        const float r = 0.363f - 0.343f * knob01 (p[8]);
        q[v] = r * r;
        level[v] = expLevel (p[3]);
    }
    void tick (int v, const float* in, float* out) override
    {
        if (p[9] < 0.5f) { out[0] = in[0]; return; }
        auto& s = a[v];
        const auto& t = set[v];
        const float x = in[0] * level[v];
        const float at = 2.0f * std::min (1.0f, std::max (0.0f, knob01 (p[4]) + (has (1) ? in[1] * knob01 (p[5]) : 0.0f)));
        const int i = std::min (1, (int) at);
        const float m = at - (float) i;
        float semis = 0.5f * (p[6] - 64.0f);
        if (has (2)) semis += 64.0f * in[2] * knob01 (p[7]);
        const float shift = semis == 0.0f ? 1.0f : std::exp2 (semis / 12.0f);
        float c[4];
        for (int k = 0; k < 4; ++k) c[k] = std::min (k == 3 ? 0.98f : 1.4f, shift * (t.f[i][k] + m * (t.f[i + 1][k] - t.f[i][k])));
        for (int k = 0; k < 3; ++k)
        {
            s.low[k] += c[k] * s.band[k];
            s.band[k] = clip4 (s.band[k] + c[k] * (x - s.low[k] - q[v] * s.band[k]));
        }
        // the lowest is a low pass, two bands, and on top a one-pole whose sign is the wrong way round (kept)
        s.top = c[3] * x - c[3] * s.top;
        out[0] = clip4 (0.5f * s.low[0] + 0.31785f * s.band[1] + (t.g3[i] + m * (t.g3[i + 1] - t.g3[i])) * s.band[2] + (t.g4[i] + m * (t.g4[i + 1] - t.g4[i])) * s.top);
    }
};

//==============================================================================
struct Overdrive final : Core    // [mod amount, amount, on, type, symmetric]; in, mod
{
    // the four curves, a hundred points and more each, as they came out
    static float curve (int type, float u) noexcept
    {
        static const float t0[129] = { 0.0000f, 0.0267f, 0.0531f, 0.0793f, 0.1054f, 0.1314f, 0.1570f, 0.1825f, 0.2077f, 0.2326f, 0.2571f, 0.2812f, 0.3049f, 0.3281f, 0.3509f, 0.3732f, 0.3949f, 0.4160f, 0.4366f, 0.4567f, 0.4762f, 0.4949f, 0.5131f, 0.5306f, 0.5476f, 0.5638f, 0.5795f, 0.5945f, 0.6089f, 0.6227f, 0.6359f, 0.6484f, 0.6604f, 0.6717f, 0.6825f, 0.6929f, 0.7025f, 0.7117f, 0.7205f, 0.7287f, 0.7365f, 0.7438f, 0.7506f, 0.7570f, 0.7631f, 0.7689f, 0.7742f, 0.7792f, 0.7839f, 0.7883f, 0.7924f, 0.7963f, 0.7998f, 0.8032f, 0.8063f, 0.8092f, 0.8120f, 0.8145f, 0.8168f, 0.8190f, 0.8211f, 0.8230f, 0.8248f, 0.8265f, 0.8281f, 0.8296f, 0.8309f, 0.8321f, 0.8334f, 0.8345f, 0.8355f, 0.8364f, 0.8373f, 0.8382f, 0.8390f, 0.8397f, 0.8404f, 0.8411f, 0.8416f, 0.8422f, 0.8428f, 0.8433f, 0.8438f, 0.8442f, 0.8447f, 0.8452f, 0.8456f, 0.8460f, 0.8465f, 0.8469f, 0.8473f, 0.8478f, 0.8482f, 0.8485f, 0.8485f, 0.8485f, 0.8485f, 0.8485f, 0.8485f, 0.8485f, 0.8485f, 0.8485f, 0.8486f, 0.8486f, 0.8485f, 0.8485f, 0.8486f, 0.8485f, 0.8485f, 0.8486f, 0.8486f, 0.8485f, 0.8485f, 0.8486f, 0.8486f, 0.8485f, 0.8485f, 0.8486f, 0.8485f, 0.8486f, 0.8485f, 0.8485f, 0.8486f, 0.8485f, 0.8486f, 0.8485f, 0.8486f, 0.8485f, 0.8486f };
        static const float t1[129] = { 0.0000f, 0.0468f, 0.0925f, 0.1381f, 0.1830f, 0.2276f, 0.2711f, 0.3136f, 0.3551f, 0.3951f, 0.4339f, 0.4710f, 0.5067f, 0.5406f, 0.5728f, 0.6035f, 0.6320f, 0.6591f, 0.6838f, 0.7068f, 0.7278f, 0.7469f, 0.7644f, 0.7799f, 0.7940f, 0.8061f, 0.8168f, 0.8260f, 0.8338f, 0.8401f, 0.8452f, 0.8493f, 0.8522f, 0.8542f, 0.8554f, 0.8558f, 0.8555f, 0.8547f, 0.8534f, 0.8517f, 0.8496f, 0.8473f, 0.8448f, 0.8422f, 0.8394f, 0.8367f, 0.8339f, 0.8313f, 0.8286f, 0.8260f, 0.8236f, 0.8213f, 0.8192f, 0.8172f, 0.8153f, 0.8137f, 0.8120f, 0.8107f, 0.8095f, 0.8084f, 0.8074f, 0.8066f, 0.8060f, 0.8054f, 0.8049f, 0.8046f, 0.8044f, 0.8043f, 0.8043f, 0.8043f, 0.8045f, 0.8048f, 0.8051f, 0.8055f, 0.8060f, 0.8066f, 0.8073f, 0.8079f, 0.8087f, 0.8096f, 0.8105f, 0.8114f, 0.8125f, 0.8135f, 0.8145f, 0.8155f, 0.8166f, 0.8177f, 0.8187f, 0.8197f, 0.8206f, 0.8216f, 0.8224f, 0.8232f, 0.8239f, 0.8245f, 0.8250f, 0.8254f, 0.8256f, 0.8257f, 0.8256f, 0.8254f, 0.8250f, 0.8243f, 0.8235f, 0.8224f, 0.8218f, 0.8218f, 0.8218f, 0.8219f, 0.8218f, 0.8218f, 0.8218f, 0.8218f, 0.8219f, 0.8218f, 0.8218f, 0.8219f, 0.8218f, 0.8218f, 0.8218f, 0.8219f, 0.8218f, 0.8218f, 0.8219f, 0.8219f, 0.8218f, 0.8219f, 0.8218f };
        static const float t2[129] = { 0.0000f, 0.1517f, 0.2956f, 0.4327f, 0.5582f, 0.6699f, 0.7660f, 0.8440f, 0.9042f, 0.9463f, 0.9711f, 0.9803f, 0.9758f, 0.9601f, 0.9357f, 0.9058f, 0.8726f, 0.8390f, 0.8071f, 0.7783f, 0.7544f, 0.7356f, 0.7224f, 0.7146f, 0.7115f, 0.7123f, 0.7159f, 0.7210f, 0.7266f, 0.7316f, 0.7354f, 0.7374f, 0.7373f, 0.7354f, 0.7318f, 0.7271f, 0.7220f, 0.7172f, 0.7135f, 0.7116f, 0.7120f, 0.7152f, 0.7212f, 0.7302f, 0.7416f, 0.7552f, 0.7704f, 0.7865f, 0.8027f, 0.8186f, 0.8333f, 0.8464f, 0.8573f, 0.8657f, 0.8711f, 0.8734f, 0.8719f, 0.8663f, 0.8559f, 0.8399f, 0.8234f, 0.8227f, 0.8226f, 0.8227f, 0.8226f, 0.8227f, 0.8226f, 0.8226f, 0.8226f, 0.8227f, 0.8227f, 0.8226f, 0.8226f, 0.8227f, 0.8227f, 0.8226f, 0.8227f, 0.8226f, 0.8227f, 0.8227f, 0.8226f, 0.8226f, 0.8226f, 0.8226f, 0.8226f, 0.8226f, 0.8226f, 0.8227f, 0.8226f, 0.8227f, 0.8226f, 0.8227f, 0.8226f, 0.8226f, 0.8227f, 0.8226f, 0.8226f, 0.8227f, 0.8227f, 0.8227f, 0.8227f, 0.8226f, 0.8227f, 0.8226f, 0.8227f, 0.8226f, 0.8226f, 0.8226f, 0.8227f, 0.8226f, 0.8227f, 0.8227f, 0.8226f, 0.8227f, 0.8226f, 0.8227f, 0.8227f, 0.8226f, 0.8226f, 0.8227f, 0.8227f, 0.8227f, 0.8226f, 0.8226f, 0.8226f, 0.8227f, 0.8227f, 0.8226f, 0.8227f };
        static const float t3[145] = { 0.0000f, 0.0252f, 0.0499f, 0.0746f, 0.0994f, 0.1240f, 0.1484f, 0.1727f, 0.1967f, 0.2207f, 0.2443f, 0.2676f, 0.2906f, 0.3133f, 0.3357f, 0.3577f, 0.3792f, 0.4004f, 0.4212f, 0.4414f, 0.4611f, 0.4805f, 0.4993f, 0.5176f, 0.5355f, 0.5527f, 0.5695f, 0.5856f, 0.6012f, 0.6163f, 0.6308f, 0.6447f, 0.6581f, 0.6708f, 0.6832f, 0.6948f, 0.7059f, 0.7165f, 0.7266f, 0.7362f, 0.7451f, 0.7535f, 0.7614f, 0.7690f, 0.7759f, 0.7825f, 0.7887f, 0.7942f, 0.7995f, 0.8042f, 0.8084f, 0.8126f, 0.8164f, 0.8195f, 0.8224f, 0.8251f, 0.8276f, 0.8295f, 0.8312f, 0.8329f, 0.8342f, 0.8354f, 0.8362f, 0.8372f, 0.8374f, 0.8381f, 0.8383f, 0.8386f, 0.8383f, 0.8383f, 0.8382f, 0.8379f, 0.8375f, 0.8370f, 0.8366f, 0.8362f, 0.8355f, 0.8348f, 0.8345f, 0.8339f, 0.8331f, 0.8324f, 0.8321f, 0.8309f, 0.8306f, 0.8298f, 0.8291f, 0.8284f, 0.8281f, 0.8273f, 0.8266f, 0.8262f, 0.8258f, 0.8253f, 0.8250f, 0.8243f, 0.8236f, 0.8232f, 0.8229f, 0.8226f, 0.8223f, 0.8222f, 0.8220f, 0.8216f, 0.8213f, 0.8213f, 0.8208f, 0.8205f, 0.8210f, 0.8206f, 0.8206f, 0.8203f, 0.8205f, 0.8203f, 0.8201f, 0.8205f, 0.8200f, 0.8206f, 0.8203f, 0.8206f, 0.8208f, 0.8204f, 0.8209f, 0.8209f, 0.8210f, 0.8215f, 0.8213f, 0.8217f, 0.8217f, 0.8222f, 0.8220f, 0.8224f, 0.8228f, 0.8225f, 0.8230f, 0.8231f, 0.8236f, 0.8234f, 0.8237f, 0.8243f, 0.8242f, 0.8243f, 0.8247f, 0.8249f, 0.8250f };
        static const struct { const float* t; int n; float perU; } all[4] = { { t0, 129, 128.0f / 0.98f }, { t1, 129, 128.0f / 0.55f }, { t2, 129, 128.0f / 0.52f }, { t3, 145, 144.0f / 3.6f } };
        const auto& c = all[type];
        const float x = std::abs (u) * c.perU;
        const int i = (int) std::min (x, 1.0e6f);
        const float y = i >= c.n - 1 ? c.t[c.n - 1] : c.t[i] + (c.t[i + 1] - c.t[i]) * (x - (float) i);
        return u < 0.0f ? -y : y;
    }
    struct Voice { float lp1 { 0 }, lp2 { 0 }, last { 0 }; } a[kVoices];
    float k { 0 };
    void reset (int v) override { a[v] = {}; k = (float) (1.0 - std::exp (-2.0 * 3.14159265358979 * 7.292 / fs)); }
    void tick (int v, const float* in, float* out) override
    {
        const float x = in[0];
        if (p[2] < 0.5f) { out[0] = x; return; }
        const float amt = std::min (1.0f, std::max (0.0f, knob01 (p[1]) + (has (1) ? in[1] * knob01 (p[0]) : 0.0f)));
        const int type = std::min (3, (int) (p[3] + 0.5f));
        const float dry = (1.0f - amt) * (1.0f - amt);
        const float off = p[4] >= 0.5f ? 0.0f : 0.028f * x * x - 0.4462f, u = x + off;     // Asym: off centre, and a trace of the square
        auto& s = a[v];
        float w;
        if (type == 3) w = s.last = curve (3, (0.99544f + (-0.38875f + 0.01684f * amt) * amt) * x + 0.5f * off + (0.01016f + (1.49158f + -0.00202f * amt) * amt) * s.last);    // Fat hears itself: past 60 % or so it latches
        else
        {
            static constexpr float g0[3] = { 1.0f / 3.445f, 1.0f / 10.77f, 1.0f / 37.17f }, g1[3] = { 2.445f / 3.445f, 9.77f / 10.77f, 36.17f / 37.17f };
            w = curve (type, u * (g0[type] + g1[type] * amt));
        }
        w *= 1.0f - dry;
        // two high-passes at 7.3 Hz take the offset off again
        s.lp1 += k * (w - s.lp1);  w -= s.lp1;
        s.lp2 += k * (w - s.lp2);  w -= s.lp2;
        out[0] = clip4 (dry * x + w);
    }
};
} // namespace nordic
