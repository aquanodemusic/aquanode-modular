#pragma once
//==============================================================================
// Nordic, the second round: the noise oscillator, metallic noise, percussion, string
// and drum. Read off recordings like the rest (Tools/NordicRemakes).
//==============================================================================
#include "NordicMore.h"

namespace nordic
{
// a rising edge on an input
struct Edge
{
    float last { 0 };
    bool rose (float x) noexcept { const bool r = x > 0.0f && last <= 0.0f; last = x; return r; }
};

inline float whiteNoise (std::uint32_t& r) noexcept { r ^= r << 13; r ^= r >> 17; r ^= r << 5; return (float) (std::int32_t) r * (1.0f / 2147483648.0f); }

// the pitch grid the oscillators sit on
inline double onGrid (double hz) noexcept { return std::floor (hz / kGridHz + 1.0e-4) * kGridHz; }

//==============================================================================
struct OscNoise final : OscBase  // [coarse, fine, kbt, pitch amount, tuning, width mod, width, on]: noise through three resonators, one after the other
{
    OscNoise() { pTune = 4; pPitchAmt = 3; jPitchAmt = 1; }
    struct Ring { float x1 { 0 }, x2 { 0 }, y1 { 0 }, y2 { 0 }; } r[kVoices][3];
    std::uint32_t rnd[kVoices] {};
    float b0[kVoices] {}, a1[kVoices] {}, a2[kVoices] {}, gain[kVoices] {}, was[kVoices][2] {};
    void reset (int v) override { OscBase::reset (v); for (auto& q : r[v]) q = {}; if (rnd[v] == 0) rnd[v] = seed * 2654435769u + (std::uint32_t) v * 40503u + 1u; was[v][0] = -1.0f; }
    void tick (int v, const float* in, float* out) override
    {
        if (p[7] < 0.5f) { out[0] = 0.0f; return; }
        float note = s[v].base + 64.0f * in[0];
        if (has (1)) note += 64.0f * in[1] * expLevel (p[3]);
        const float width = std::min (1.0f, std::max (0.0f, knob01 (p[6]) + (has (2) ? in[2] * knob01 (p[5]) : 0.0f)));
        if (note != was[v][0] || width != was[v][1])
        {
            was[v][0] = note; was[v][1] = width;
            const double hz = std::min (20000.0, std::max (4.0, s[v].partial ? (double) s[v].part : (double) hzOf (note))), w = 2.0 * 3.14159265358979 * hz / fs;
            const double perQ = 0.0072 + 0.392 * (double) (width * width * width), al = 0.5 * std::sin (w) * perQ, n = 1.0 / (1.0 + al);
            b0[v] = (float) (al * n); a1[v] = (float) (-2.0 * std::cos (w) * n); a2[v] = (float) ((1.0 - al) * n);
            // as loud whatever the width (what three of them let through of a white noise), but not whatever the pitch: loudest in the middle
            static constexpr float loud[10] = { 0.13f, 0.194f, 0.295f, 0.433f, 0.588f, 0.617f, 0.51f, 0.327f, 0.2f, 0.12f };      // every 15 notes
            const double at = std::min (8.999, std::max (0.0, (69.0 + 12.0 * std::log2 (hz / 440.0)) / 15.0));
            const int i = (int) at;
            gain[v] = (float) ((loud[i] + (loud[i + 1] - loud[i]) * (at - i)) / (0.577 * std::sqrt (0.589 * hz * perQ / (0.5 * fs))));
        }
        float x = whiteNoise (rnd[v]) * gain[v];
        for (auto& q : r[v])
        {
            const float y = b0[v] * (x - q.x2) - a1[v] * q.y1 - a2[v] * q.y2;
            q.x2 = q.x1; q.x1 = x; q.y2 = q.y1; q.y1 = y;
            x = y;
        }
        out[0] = clip4 (x);
    }
};

struct MetNoise final : Core     // [colour, freq, on, freq mod, colour mod]: the edges of six square waves, as clicks, through a steep high-pass
{
    struct Voice { double ph[6] {}; bool up[6] {}; float x[6] {}, y[4] {}, b[6] {}, a[4] {}; float colour { -1 }; } s[kVoices];
    void reset (int v) override
    {
        auto& q = s[v];
        std::uint32_t r = seed * 2654435769u + (std::uint32_t) v * 7919u + 1u;
        q = {};
        for (int i = 0; i < 6; ++i) { q.ph[i] = 0.5 + 0.5 * (double) whiteNoise (r); q.up[i] = q.ph[i] < 0.5; }
    }
    void shape (Voice& q, float colour) noexcept
    {
        static constexpr float at[9] = { 0, 16, 32, 48, 64, 80, 96, 112, 127 };
        static constexpr float num[9][6] = {
            { 0.3302f, -1.0066f, 1.0220f, -0.3420f, -0.0063f, 0.0027f }, { 0.3578f, -1.1121f, 1.1539f, -0.3966f, -0.0078f, 0.0048f }, { 0.3834f, -1.2179f, 1.2975f, -0.4638f, -0.0073f, 0.0080f },
            { 0.4074f, -1.3302f, 1.4690f, -0.5570f, -0.0037f, 0.0141f }, { 0.4291f, -1.4551f, 1.6943f, -0.7051f, 0.0107f, 0.0256f }, { 0.4480f, -1.6077f, 2.0264f, -0.9649f, 0.0500f, 0.0475f },
            { 0.4640f, -1.7842f, 2.4645f, -1.3496f, 0.1280f, 0.0768f }, { 0.4765f, -1.9261f, 2.8327f, -1.7005f, 0.2257f, 0.0914f }, { 0.4854f, -2.0212f, 3.0856f, -1.9595f, 0.3183f, 0.0915f } };
        static constexpr float pole[9][4] = {      // radius and Hz of its two pairs
            { 0.97500f, 700.8f, 0.91459f, 863.6f }, { 0.95013f, 1443.7f, 0.83300f, 1979.3f }, { 0.92651f, 2216.4f, 0.76215f, 3323.3f }, { 0.90503f, 2992.0f, 0.70906f, 4913.6f }, { 0.88779f, 3773.6f, 0.68096f, 6644.2f },
            { 0.87805f, 4487.2f, 0.68412f, 8052.4f }, { 0.87635f, 4943.9f, 0.69160f, 8624.1f }, { 0.86325f, 5192.4f, 0.66738f, 9011.8f }, { 0.83346f, 5594.1f, 0.62540f, 9585.6f } };
        int i = 0;
        while (i < 7 && colour > at[i + 1]) ++i;
        const float m = std::min (1.0f, std::max (0.0f, (colour - at[i]) / (at[i + 1] - at[i])));
        for (int k = 0; k < 6; ++k) q.b[k] = num[i][k] + m * (num[i + 1][k] - num[i][k]);
        float c[2][2];
        for (int k = 0; k < 2; ++k)
        {
            const float rad = pole[i][2 * k] + m * (pole[i + 1][2 * k] - pole[i][2 * k]), hz = pole[i][2 * k + 1] + m * (pole[i + 1][2 * k + 1] - pole[i][2 * k + 1]);
            c[k][0] = -2.0f * rad * std::cos (2.0f * kPi * hz / 96000.0f); c[k][1] = rad * rad;
        }
        q.a[0] = c[0][0] + c[1][0]; q.a[1] = c[0][1] + c[1][1] + c[0][0] * c[1][0]; q.a[2] = c[0][0] * c[1][1] + c[0][1] * c[1][0]; q.a[3] = c[0][1] * c[1][1];
    }
    void tick (int v, const float* in, float* out) override
    {
        auto& q = s[v];
        if (p[2] < 0.5f) { out[0] = 0.0f; return; }
        const float colour = std::min (127.0f, std::max (0.0f, p[0] + (has (1) ? 128.0f * in[1] * knob01 (p[4]) : 0.0f)));
        if (std::abs (colour - q.colour) > 0.01f) { q.colour = colour; shape (q, colour); }
        const float k = std::min (128.0f, std::max (0.0f, (p[1] >= 127.0f ? 128.0f : p[1]) + (has (0) ? 128.0f * in[0] * knob01 (p[3]) : 0.0f)));
        const float root = 1.0f + 0.41421356f * (k - 64.0f) * (1.0f / 64.0f), f = root * root;      // an octave from the middle to the top, more below
        static constexpr double hz[6] = { 354.0, 477.0, 533.0, 635.0, 825.0, 878.0 };
        float click = 0.0f;
        for (int i = 0; i < 6; ++i)
        {
            q.ph[i] += hz[i] * (double) f / fs;
            if (q.ph[i] >= 1.0) q.ph[i] -= 1.0;
            const bool up = q.ph[i] < 0.5;
            if (up != q.up[i]) { click += up ? 1.0f : -1.0f; q.up[i] = up; }
        }
        for (int i = 5; i > 0; --i) q.x[i] = q.x[i - 1];
        q.x[0] = click;
        float y = 0.0f;
        for (int i = 0; i < 6; ++i) y += q.b[i] * q.x[i];
        for (int i = 0; i < 4; ++i) y -= q.a[i] * q.y[i];
        for (int i = 3; i > 0; --i) q.y[i] = q.y[i - 1];
        q.y[0] = std::abs (y) < 1.0e-20f ? 0.0f : y;
        out[0] = clip4 (y);
    }
};

// A resonator that is struck: rings at its frequency, dies away in its own time whatever that is
// (a very short one therefore sounds lower, as a very damped thing does). A stroke gives it its
// speed and leaves it where it is, so a drum that still rings answers a little differently every time
struct Struck
{
    float lp { 0 }, bp { 0 }, soft { 0 };
    void run (float f, float lost) noexcept      // f: 2 pi Hz / rate; lost: 1 - e^(-2 / tau)
    {
        lp += f * bp;
        bp = bp * (1.0f - lost) - f * lp;
        const float size = std::abs (bp) + std::abs (lp);
        if (size < 1.0e-7f) lp = bp = 0.0f;
        else if (size > 16.0f) { lp *= 16.0f / size; bp *= 16.0f / size; }        // (a pitch thrown about by a cable must not run away)
    }
    // rounded off by a low-pass at eight times its pitch
    float heard (float x, float f) noexcept { soft += std::min (1.0f, 8.0f * f) * (x - soft); if (std::abs (soft) < 1.0e-20f) soft = 0.0f; return soft; }
};

struct OscPerc final : OscBase   // [coarse, fine, kbt, pitch amount, tuning, decay, click, punch, on]; pitch, pitch by amount, trig
{
    OscPerc() { pTune = 4; pPitchAmt = 3; jPitchAmt = 1; }
    struct Extra { double ph { 1 }; Struck ring; Edge trig; } e[kVoices];
    float lost[kVoices] {}, was[kVoices] {};
    void reset (int v) override { OscBase::reset (v); e[v] = {}; was[v] = -1.0f; }
    void noteOn (int v, float note, float vel, bool legato) override { OscBase::noteOn (v, note, vel, legato); if (! has (2)) strike (v); }     // (with nothing at Trig the keys play it)
    void strike (int v) noexcept { e[v].ph = 0.0; e[v].ring.bp = 2.0f; }
    // the decay's time constant, in ms
    static double tau (float knob) noexcept
    {
        static constexpr float t[17] = { 0.09f, 0.2805f, 0.5589f, 0.9433f, 1.5272f, 2.5f, 4.2627f, 7.6f, 14.013f, 26.4f, 51.08f, 99.5f, 195.28f, 384.0f, 756.45f, 1493.5f, 2965.0f };
        const float x = std::min (15.999f, std::max (0.0f, knob * 0.125f));
        const int i = (int) x;
        return (double) t[i] * std::pow ((double) t[i + 1] / (double) t[i], (double) x - i);
    }
    void control (int v) override { OscBase::control (v); if (p[5] != was[v]) { was[v] = p[5]; lost[v] = (float) -std::expm1 (-2000.0 / (tau (p[5]) * fs)); } }
    void tick (int v, const float* in, float* out) override
    {
        auto& q = e[v];
        if (has (2) && q.trig.rose (in[2])) strike (v);
        if (p[8] < 0.5f) { out[0] = 0.0f; return; }
        float note = s[v].base + 64.0f * in[0];
        if (has (1)) note += 64.0f * in[1] * expLevel (p[3]);
        const double hz = onGrid (s[v].partial ? (double) s[v].part : (double) hzOf (note));
        const float w = std::min (1.0f, 2.0f * kPi * (float) (hz / fs));        // (15 kHz at most)
        // Click fades from the sine to the cosine, which starts with a jump
        const float c = knob01 (p[6]) * knob01 (p[6]);
        out[0] = clip4 (q.ring.heard ((1.0f - c) * q.ring.lp + c * q.ring.bp, w));
        const bool first = p[7] >= 0.5f && q.ph < 1.0;                      // Punch: the first turn at twice the speed
        if (q.ph < 1.0) q.ph += (first ? 2.0 : 1.0) * hz / fs;
        q.ring.run (first ? 2.0f * w : w, lost[v]);
    }
    float tailSeconds() const override { return (float) (0.0065 * tau (p[5])); }
};

struct OscString final : OscBase // [coarse, fine, kbt, pitch amount, tuning, decay, damp, on]; in, pitch, pitch by amount
{
    OscString() { pTune = 4; pPitchAmt = 3; jPitch = 1; jPitchAmt = 2; }
    Line line[kVoices];
    OnePole damp[kVoices];
    void prepare (double rate) override { for (auto& l : line) l.size ((std::size_t) (rate / 4.0) + 16); OscBase::prepare (rate); }
    void reset (int v) override { OscBase::reset (v); line[v].clear(); damp[v] = {}; }
    // how much of it goes round again. What is lost, every eight knob steps, as its fourth root: nearly a straight line
    static float keepOf (float knob) noexcept
    {
        static constexpr float t[17] = { 1.0f, 0.9440f, 0.88548f, 0.82467f, 0.76199f, 0.69791f, 0.63299f, 0.56792f, 0.50343f, 0.44037f, 0.37944f, 0.32047f, 0.2653f, 0.2166f, 0.1727f, 0.1337f, 0.0f };
        if (knob >= 126.5f) return 1.0f;
        const float x = std::min (15.999f, std::max (0.0f, knob * 0.125f));
        const int i = (int) x;
        const float r = t[i] + (t[i + 1] - t[i]) * (x - (float) i);
        return 1.0f - r * r * r * r;
    }
    void tick (int v, const float* in, float* out) override
    {
        if (p[7] < 0.5f) { out[0] = 0.0f; return; }
        float note = s[v].base + 64.0f * in[1];
        if (has (2)) note += 64.0f * in[2] * expLevel (p[3]);
        // two periods long: it sounds an octave below what its display says (kept)
        // (with a cable at its pitch it steps through 0.73 Hz, four times as coarse as without: kept too)
        const double grain = has (1) || has (2) ? 0.25 : 1.0;
        const double hz = std::max (8.0, onGrid ((s[v].partial && grain == 1.0 ? (double) s[v].part : (double) hzOf (note)) * grain) / grain);
        const float d = std::min ((float) line[v].mask - 6.0f, (float) (2.0 * fs / hz) + 0.9988f);
        const float y = damp[v].low (line[v].read (d - 1.0f), p[6] < 0.5f ? 1.0f : 1.0f - (p[6] + 1.0f) * (1.0f / 128.0f));
        line[v].write (clip4 (in[0] + keepOf (p[5]) * y));
        out[0] = y;
    }
};

struct DrumSynth final : Core    // [tune, ratio, decay 1, decay 2, level 1, level 2, noise freq, res, sweep, decay, kind, bend, bend decay, click, noise, on]; trig, velocity, pitch
{
    struct Voice { Struck a, b; int turn { 0 }; float en { 0 }, eb { 0 }, click { 0 }; int hold { 0 }; Edge trig; Svf f1, f2; std::uint32_t r { 1 }; float fall[4] {}, last[4] { -1, -1, -1, -1 }; } s[kVoices];
    void reset (int v) override { const auto r = s[v].r; s[v] = {}; s[v].r = r > 1u ? r : seed * 2654435769u + (std::uint32_t) v * 40503u + 2u; }
    void noteOn (int v, float, float, bool) override { if (! has (0)) strike (v); }
    void strike (int v) noexcept { auto& q = s[v]; const float hard = 2.0f * (has (1) ? std::max (0.0f, input) : 1.0f); q.a.bp = hard * expLevel (p[4]); q.b.bp = hard * expLevel (p[5]); q.en = q.eb = 1.0f; q.click = 1.0f; q.hold = (int) (3.0 * fs / 96000.0 + 0.5); }
    float input { 1 };
    float hiss { 1.0f };             // (its noise as strong at another rate)
    void control (int v) override
    { hiss = fs < 95000.0 ? (float) std::sqrt (fs / 96000.0) : 1.0f;
        auto& q = s[v];
        const float k[4] = { p[2], p[3], p[9], p[12] };
        for (int i = 0; i < 4; ++i)
            if (k[i] != q.last[i]) { q.last[i] = k[i]; { const double t = 4605.17 / ((double) envMillis (k[i]) * fs); q.fall[i] = (float) (i < 2 ? -std::expm1 (-8.0 * t) : std::exp (-t)); } }
    }
    void tick (int v, const float* in, float* out) override
    {
        auto& q = s[v];
        input = in[1];
        if (has (0) && q.trig.rose (in[0])) strike (v);
        if (p[15] < 0.5f) { out[0] = 0.0f; return; }
        const float vel = has (1) ? std::max (0.0f, in[1]) : 1.0f;
        // 20 .. 784 Hz, two octaves in 48 steps; the second one 1 .. 6.26 times that; the bend 64 semitones at most
        // They are reckoned at a quarter of the rate and simply held in between - its grit; kept
        if (--q.turn < 0)
        {
            q.turn = 3;
            const float semis = 0.5f * p[0] + 64.0f * in[2] + 64.0f * expLevel (p[11]) * vel * q.eb;
            const float hz = std::min (3000.0f, 20.02f * std::exp2 (semis * (1.0f / 12.0f))), w = 8.0f * kPi / (float) fs;
            const float fa = w * hz, fb = w * std::min (3000.0f, hz * std::exp2 (p[1] * (1.0f / 48.0f)));
            q.a.run (fa, q.fall[0]); q.a.heard (q.a.lp, fa);
            q.b.run (fb, q.fall[1]); q.b.heard (q.b.lp, fb);
        }
        float y = q.a.soft + q.b.soft;
        // a click: 2 for four samples, then gone in some twenty
        if (q.click > 1.0e-5f)
        {
            y += 2.0f * vel * expLevel (p[13]) * q.click;
            if (q.hold > 0) --q.hold; else q.click *= clickFall();
        }
        if (q.en > 1.0e-4f && p[14] > 0.0f)
        {
            // noise through FltNordic's four poles, its cutoff thrown up by Sweep and falling with the noise
            const float note = 3.4868f + p[6] * (12.0f * 10.6257f / 127.0f) + 128.0f * knob01 (p[8]) * vel * q.en;
            const float f = PitchTables::look (pitch->f, note), keep = Svf::keep (knob01 (p[7])), d = keep * std::max (keep, 0.70710678f);
            const int kind = std::min (2, std::max (0, (int) (p[10] + 0.5f)));
            q.f1.run (1.05f * hiss * whiteNoise (q.r) * expLevel (p[14]) * vel, f, d);
            q.f2.run (kind == 0 ? q.f1.lp : kind == 1 ? q.f1.bp : q.f1.hp, f, d);
            y += q.en * keep * (kind == 0 ? q.f2.lp : kind == 1 ? q.f2.bp : q.f2.hp);
        }
        q.en *= q.fall[2]; q.eb *= q.fall[3];
        if (q.eb < 1.0e-6f) q.eb = 0.0f;
        out[0] = clip4 (y);
    }
    float kClick { 0 };
    float clickFall() noexcept { if (kClick == 0.0f) kClick = (float) std::pow (0.7807, 96000.0 / fs); return kClick; }
    float tailSeconds() const override { return 0.0015f * std::max (envMillis (p[2]), std::max (envMillis (p[3]), envMillis (p[9]))); }
};
} // namespace nordic
