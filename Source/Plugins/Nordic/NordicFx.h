#pragma once
//==============================================================================
// Nordic, the second round: delays and effects. Read off recordings like the rest
// (Tools/NordicRemakes). They run once for the whole patch, so one voice's memory does.
//==============================================================================
#include "NordicMore.h"

#include <array>

namespace nordic
{
// Two samples joined by a straight line: how the original's effects read a moving delay
// (it takes the top off a little while it moves; kept). Its delay modules read a cubic
inline float readLinear (const Line& l, float samples) noexcept
{
    const float d = std::max (0.0f, samples);
    const int i = (int) d;
    const float m = d - (float) i;
    return l.tap (i) + m * (l.tap (i + 1) - l.tap (i));
}
inline float unitTriangle (float ph) noexcept { return 1.0f - 2.0f * std::abs (ph - 0.5f); }     // 0 .. 1 .. 0


//==============================================================================
// Delays. Time: whole samples, so many a knob step; or a note value of the patch's tempo
//==============================================================================
struct DelayTimes
{
    static constexpr int seven[7] = { 4, 19, 76, 378, 756, 1512, 2041 };   // 5, 25, 100, 500 ms, 1, 2, 2.7 s over the knob
    static constexpr int four[4] = { 378, 756, 1512, 2041 }, three[3] = { 378, 756, 1021 };
    static double beats (float knob) noexcept
    {
        static constexpr double t[22] = { 1.0 / 24, 1.0 / 16, 1.0 / 12, 3.0 / 32, 1.0 / 8, 1.0 / 6, 3.0 / 16, 1.0 / 4, 1.0 / 3, 3.0 / 8, 1.0 / 2, 2.0 / 3, 3.0 / 4, 1.0, 4.0 / 3, 1.5, 2.0, 8.0 / 3, 3.0, 4.0, 6.0, 8.0 };
        const int k = std::min (127, std::max (0, (int) (knob + 0.5f)));
        return t[k < 28 ? k / 4 : k < 108 ? 7 + (k - 28) / 8 : 17 + (k - 108) / 4];
    }
    // what does not fit into the range is halved until it does, as the original has it
    static double synced (float knob, double longest, double bpm, double fs) noexcept
    {
        double d = beats (knob) * 60.0 / std::max (1.0, bpm) * fs;
        while (d > longest) d *= 0.5;
        return std::floor (d);
    }
};

struct Delays final : Core
{
    enum Kind { SingleA, SingleB, Dual, Quad, Eight, A, B, Stereo } const kind;
    explicit Delays (Kind k) : kind (k) { std::fill (std::begin (glide), std::end (glide), -1.0f); }
    Line line, right;
    OnePole lp[2];
    struct Cut { float x { 0 }, w { 0 }, y { 0 }; } cut[2];
    float last[2] { 0, 0 }, glide[4], target[4] {};
    float g { 1 }, hpK[4] { 1, 1, 0, 0 };
    void prepare (double rate) override
    {
        const auto most = (std::size_t) (2041.0 * 127.0 * rate / 96000.0) + 16;
        line.size (kind == Stereo ? most / 2 + 16 : most);
        if (kind == Stereo) right.size (most / 2 + 16);
        Core::prepare (rate);
    }
    void reset (int v) override
    {
        if (v != 0) return;
        line.clear(); right.clear();
        for (int i = 0; i < 2; ++i) { lp[i] = {}; cut[i] = {}; last[i] = 0.0f; }
        std::fill (std::begin (glide), std::end (glide), -1.0f);
    }
    float tailSeconds() const override { return 3.0f; }

    double step() const noexcept
    {
        const double s = fs / 96000.0;
        if (kind == A || kind == B) return s * DelayTimes::four[std::min (3, std::max (0, mode))];
        if (kind == Stereo) return s * DelayTimes::three[std::min (2, std::max (0, mode))];
        return s * DelayTimes::seven[std::min (6, std::max (0, mode))];
    }
    // the damping knob: a cubic in the knob, all the way open at 127
    static float dampOf (float k) noexcept { const float x = k * (1.0f / 128.0f); return k >= 127.0f ? 1.0f : std::min (1.0f, 0.003205f + x * (0.055914f + x * (0.326526f + x * 0.634628f))); }
    // the low cut: its first tap, two poles and a zero as they were found, every eight knob steps
    static void lowCutOf (float k, float (&c)[4]) noexcept
    {
        static constexpr float b[17] = { 1.0f, 0.99993f, 0.99977f, 0.99917f, 0.99804f, 0.99618f, 0.99337f, 0.98945f, 0.98419f, 0.97738f, 0.96854f, 0.95772f, 0.94447f, 0.92844f, 0.90922f, 0.88636f, 0.8595f };
        static constexpr float p[17] = { 1.0f, 0.9999f, 0.99925f, 0.99753f, 0.99415f, 0.98855f, 0.98022f, 0.9686f, 0.95314f, 0.93331f, 0.9083f, 0.8778f, 0.841f, 0.79718f, 0.74517f, 0.68332f, 0.609f };
        static constexpr float q[17] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0.0f, 0.08f, 0.0802f, 0.0692f, 0.078f, 0.0967f, 0.1226f, 0.157f };       // second pole
        static constexpr float z[17] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0.0f, 0.079f, 0.0783f, 0.0657f, 0.0718f, 0.086f, 0.1043f, 0.1255f };      // and the zero beside it
        const float x = std::min (15.999f, std::max (0.0f, k * 0.125f));
        const int i = (int) x;
        const float m = x - (float) i;
        const float* const t[4] = { b, p, q, z };
        for (int j = 0; j < 4; ++j) c[j] = t[j][i] + m * (t[j][i + 1] - t[j][i]);
    }
    float lowCut (int c, float x) noexcept
    {
        if (hpK[1] >= 1.0f) return x;
        auto& h = cut[c];
        const float w = hpK[0] * (x - h.x) + hpK[1] * h.w, y = w - hpK[3] * h.w + hpK[2] * h.y;
        h.x = x; h.w = std::abs (w) < 1.0e-20f ? 0.0f : w; h.y = std::abs (y) < 1.0e-20f ? 0.0f : y;
        return y;
    }

    void control (int) override
    {
        const double s = step(), longest = s * 127.0;
        auto time = [&] (float knob, bool clocked) { return (float) (clocked ? DelayTimes::synced (knob, longest, bpm, fs) : std::floor ((double) knob * s + 1.0e-6)); };
        switch (kind)
        {
            case SingleA: case SingleB: target[0] = time (p[0], false); break;
            case Dual: target[0] = time (p[0], false); target[1] = time (p[2], false); break;
            case Quad: for (int i = 0; i < 4; ++i) target[i] = time (p[2 * i], p[8] >= 0.5f); break;
            case Eight: target[0] = (float) std::floor ((double) p[0] * s / (p[1] >= 0.5f ? 16.0 : 8.0) + 1.0e-6); break;        // (the demo: half of what its display and its manual promise)
            case A: target[0] = time (p[0], p[5] >= 0.5f); g = dampOf (p[2]); hpK[1] = 1.0f; break;
            case B: target[0] = time (p[0], p[4] >= 0.5f); g = dampOf (p[2]); lowCutOf (p[8], hpK); break;
            case Stereo: target[0] = time (p[0], p[6] >= 0.5f); target[1] = time (p[1], p[6] >= 0.5f); g = dampOf (p[7]); lowCutOf (p[10], hpK); break;
        }
        for (int i = 0; i < 4; ++i) if (glide[i] < 0.0f) glide[i] = target[i];
    }
    // a turned knob slides there in a few hundredths of a second instead of jumping (the one liberty taken here)
    float at (int i) noexcept
    {
        const float d = target[i] - glide[i];
        glide[i] = std::abs (d) < 0.02f ? target[i] : glide[i] + 0.0006f * d;
        return glide[i];
    }
    float moved (int i, float amount, int jack, const float* in) noexcept
    {
        float d = at (i);
        if (has (jack)) d = std::min ((float) (step() * 127.0), std::max (0.0f, d + (float) step() * amount * in[jack]));
        return line.read (d);
    }
    static void mixOf (float knob, bool patched, float mod, float& dry, float& wet) noexcept
    {
        float m = bipolar (knob);
        if (patched)      // (with a cable in the mix goes in straight lines, without one in squares)
        {
            m = std::min (1.0f, std::max (-1.0f, m + 2.0f * mod));
            dry = 1.0f - std::max (0.0f, m); wet = 1.0f + std::min (0.0f, m);
            return;
        }
        dry = m > 0.0f ? (1.0f - m) * (1.0f - m) : 1.0f; wet = m < 0.0f ? (1.0f + m) * (1.0f + m) : 1.0f;
    }

    void tick (int, const float* in, float* out) override
    {
        const float x = in[0];
        switch (kind)
        {
            case SingleA: line.write (x); out[0] = line.read (at (0)); return;
            case SingleB: line.write (x); out[0] = moved (0, p[1], 1, in); return;
            case Dual:    line.write (x); out[0] = moved (0, p[1], 1, in); out[1] = moved (1, p[3], 2, in); return;
            case Quad:
                line.write (x);
                out[0] = line.tap ((int) (step() * 127.0));
                for (int i = 0; i < 4; ++i) out[i + 1] = moved (i, p[2 * i + 1], i + 1, in);
                return;
            case Eight:
            {
                line.write (x);
                const float d = at (0);
                for (int i = 0; i < 8; ++i) out[i] = line.read (d * (float) (i + 1));
                return;
            }
            case A: case B:
            {
                if (p[kind == A ? 4 : 7] < 0.5f) { out[0] = x; return; }
                float fb = knob01 (p[1]);
                if (kind == B && has (1)) fb = std::min (1.0f, std::max (0.0f, fb + in[1] * knob01 (p[5])));
                line.write (clip4 (x + fb * last[0]));
                last[0] = lowCut (0, lp[0].low (line.read (at (0)), g));
                float dry, wet;
                mixOf (p[3], kind == B && has (2), kind == B ? in[2] * knob01 (p[6]) : 0.0f, dry, wet);
                out[0] = clip4 (dry * x + wet * last[0]);
                return;
            }
            case Stereo:
            {
                if (p[9] < 0.5f) { out[0] = out[1] = x; return; }
                const float l = last[0], r = last[1];
                line.write (clip4 (x + knob01 (p[2]) * l + knob01 (p[4]) * r));
                right.write (clip4 (x + knob01 (p[3]) * r + knob01 (p[5]) * l));
                last[0] = lowCut (0, lp[0].low (line.read (at (0)), g));
                last[1] = lowCut (1, lp[1].low (right.read (at (1)), g));
                float dry, wet;
                mixOf (p[8], false, 0.0f, dry, wet);
                out[0] = clip4 (dry * x + wet * last[0]);
                out[1] = clip4 (dry * x + wet * last[1]);
                return;
            }
        }
    }
};

//==============================================================================
struct Chorus final : Core       // [detune, amount, on]: two taps swinging against each other, the right side a quarter turn on
{
    Line line;
    double phase { 0 };
    float drift { -1.0f };
    void prepare (double rate) override { line.size ((std::size_t) (520.0 * rate / 96000.0) + 8); Core::prepare (rate); }
    void reset (int v) override { if (v == 0) line.clear(); }
    void tick (int, const float* in, float* out) override
    {
        if (p[2] < 0.5f) { out[0] = out[1] = in[0]; return; }
        // its speed is a little different every time a patch is loaded: a quarter up or down (kept)
        if (drift < 0.0f) drift = 0.75f + 0.5f * (float) ((seed * 2654435769u) >> 8) * (1.0f / 16777216.0f);
        phase += 1.5 * (double) (p[0] * (1.0f / 128.0f) * drift) / fs;
        phase -= std::floor (phase);
        line.write (in[0]);
        const float a = 0.5f * knob01 (p[1]), s = (float) (fs / 96000.0);
        for (int c = 0; c < 2; ++c)
        {
            const float t = 2.0f * unitTriangle (wrap01 ((float) phase + 0.25f * (float) c)) - 1.0f;
            out[c] = clip4 ((1.0f - a) * in[0] + a * (readLinear (line, s * (253.0f + 252.0f * t)) + readLinear (line, s * (254.0f - 189.0f * t))));
        }
    }
};

struct Flanger final : Core      // [rate, range, feedback, on]
{
    Line line;
    double phase { 0 };
    float last { 0 };
    void prepare (double rate) override { line.size ((std::size_t) (520.0 * rate / 96000.0) + 8); Core::prepare (rate); }
    void reset (int v) override { if (v == 0) { line.clear(); last = 0.0f; } }
    void tick (int, const float* in, float* out) override
    {
        if (p[3] < 0.5f) { out[0] = in[0]; return; }
        phase += std::max (0.0112, 2.9297 * (double) p[0] / 128.0) / fs;
        phase -= std::floor (phase);
        const float fb = p[2] * (1.0f / 127.0f);
        line.write (clip4 (in[0] + 0.5f * fb * last));
        const float d = readLinear (line, (float) (fs / 96000.0) * (75.0f + 3.4375f * p[1] * unitTriangle ((float) phase)));
        out[0] = clip4 (0.6f * in[0] + 0.64f * d + 0.8f * fb * last);
        last = d;
    }
};

struct Phaser final : Core       // [type, rate, feedback, on]. I: two notches, swept upwards and back at once; II: three, up and down on a parabola
{
    double phase { 0 };
    float s[6][2] {}, last { 0 };
    void reset (int v) override { if (v == 0) { for (auto& q : s) q[0] = q[1] = 0.0f; last = 0.0f; } }
    void tick (int, const float* in, float* out) override
    {
        const float x = in[0];
        if (p[3] < 0.5f) { out[0] = x; return; }
        phase += 96000.0 / 2097152.0 * (1.0 + (double) (p[1] * p[1]) / 64.0) / fs;
        phase -= std::floor (phase);
        const float fb = 0.875f * knob01 (p[2]), up = (float) (96000.0 / fs);
        float y = clip4 (x + fb * last);
        if (p[0] < 0.5f)
        {
            const float f = up * (0.086f + 0.28915f * (float) phase), a2 = 1.0f - 1.4844f * f, a1 = f * f - 1.0f - a2;
            for (int i = 0; i < 2; ++i)
            {
                const float w = y - a1 * s[i][0] - a2 * s[i][1];
                y = a2 * w + a1 * s[i][0] + s[i][1];
                s[i][1] = s[i][0]; s[i][0] = w;
            }
            last = y;
            out[0] = clip4 (0.5625f * x + 0.5405f * y);
            return;
        }
        const float t = unitTriangle ((float) phase), c = 1.0f - up * (0.01602f + 0.0861f * t * t);
        for (int i = 0; i < 6; ++i) { const float w = y + c * s[i][0]; y = s[i][0] - c * w; s[i][0] = w; }
        last = y;
        out[0] = clip4 (0.5f * x + 0.61f * y);
    }
};

struct Digitizer final : Core    // [bits, rate, rate mod, on]
{
    double phase[kVoices] {};
    float held[kVoices] {};
    void tick (int v, const float* in, float* out) override
    {
        if (p[3] < 0.5f) { out[0] = in[0]; return; }
        const float note = p[1] + 24.0f + (has (1) ? 128.0f * in[1] * knob01 (p[2]) : 0.0f);
        phase[v] += std::min (1.0, (double) hzOf (note) / fs);
        if (phase[v] >= 1.0)
        {
            phase[v] -= 1.0;
            const int bits = (int) (p[0] + 0.5f) + 1;
            const float step = 8.0f / (float) (1 << std::min (12, bits));
            held[v] = bits > 12 ? in[0] : std::floor (in[0] / step) * step;      // (cut off, not rounded: a quiet sound leans down)
        }
        out[0] = held[v];
    }
};

struct FreqShift final : Core    // [shift, mod, range, on]; out down, up: Bode's way, two chains of all-passes a quarter turn apart
{
    struct Voice { float a[4][4] {}, b[4][4] {}, x1 { 0 }; double phase { 0.0048 }; } s[kVoices];
    void reset (int v) override { s[v] = {}; }
    static float chain (float (&st)[4][4], const float (&c)[4], float x) noexcept
    {
        for (int i = 0; i < 4; ++i)
        {
            auto& q = st[i];                       // x1 x2 y1 y2
            const float y = c[i] * (x + q[3]) - q[1];
            q[1] = q[0]; q[0] = x; q[3] = q[2]; q[2] = std::abs (y) < 1.0e-20f ? 0.0f : y;
            x = y;
        }
        return x;
    }
    void tick (int v, const float* in, float* out) override
    {
        if (p[3] < 0.5f) { out[0] = out[1] = in[0]; return; }
        static constexpr float a[4] = { 0.601587f, 0.938109f, 0.991992f, 0.999304f }, b[4] = { 0.226092f, 0.835397f, 0.977598f, 0.997301f };
        static constexpr double most[3] = { 0.7325, 97.775, 1567.75 };
        auto& q = s[v];
        const float x = std::min (1.0f, std::max (0.0f, knob01 (p[0]) + (has (1) ? in[1] * knob01 (p[1]) : 0.0f)));
        q.phase += most[std::min (2, std::max (0, (int) (p[2] + 0.5f)))] * (double) (x * x * x) / fs;
        q.phase -= std::floor (q.phase);
        const float i = chain (q.a, a, q.x1), r = chain (q.b, b, in[0]);
        q.x1 = in[0];
        const float w = 2.0f * kPi * (float) q.phase, c = std::cos (w) * i, d = std::sin (w) * r;
        out[0] = clip4 (d - c);
        out[1] = clip4 (d + c);
    }
};

struct PShift final : Core       // PShift [semi (quarters of one), fine, mod, delay, on]; Scratch [ratio, mod, delay, on]
{
    const bool scratch;
    explicit PShift (bool s) : scratch (s) {}
    Line line;
    float at { -1.0f };
    void prepare (double rate) override { line.size ((std::size_t) (9652.0 * rate / 96000.0) + 8); Core::prepare (rate); }
    void reset (int v) override { if (v == 0) { line.clear(); at = -1.0f; } }
    void tick (int, const float* in, float* out) override
    {
        const float x = in[0];
        if (p[scratch ? 3 : 4] < 0.5f) { out[0] = x; return; }
        line.write (x);
        const float window = (float) (fs / 96000.0) * (1206.5f * (float) (1 << std::min (3, std::max (0, (int) (p[scratch ? 2 : 3] + 0.5f)))));
        float ratio, level = 1.0f;
        if (scratch)
        {
            // (the demo's own Scratch is broken - one garbled sound for every setting - so this one follows its manual)
            ratio = (p[0] - 64.0f) * (1.0f / 16.0f) + (has (1) ? 4.0f * in[1] * knob01 (p[1]) : 0.0f);
            ratio = std::min (4.0f, std::max (-4.0f, ratio));
            level = std::min (1.0f, 8.0f * std::abs (ratio));
        }
        else
        {
            const float st = (p[0] - 64.0f) * 0.25f + (p[1] - 64.0f) * (1.0f / 128.0f) + (has (1) ? 32.0f * in[1] * knob01 (p[2]) : 0.0f);
            ratio = std::exp2 (st * (1.0f / 12.0f));
        }
        if (at < 0.0f) at = 0.5f * window;
        at += 1.0f - ratio;
        at -= window * std::floor (at / window);
        float other = at + 0.5f * window;
        if (other >= window) other -= window;
        auto hump = [window] (float d) { const float u = 1.0f - 2.0f * d / window; return 1.0f - u * u; };
        // (it comes out upside down: kept)
        out[0] = clip4 ((scratch ? level : -1.0f) * (hump (at) * line.read (at) + hump (other) * line.read (other)));
    }
};

//==============================================================================
// Reverb [time, brightness, dry / wet, on], mode: Small, Medium, Large, Hall.
// Found by listening: four diffusers in a row (81, 113, 215, 304 samples in the small
// one), then a tank of two sides, each beginning with an all-pass whose length swings
// by 38 samples at 0.996 Hz, the right one 52 .. 85 samples shorter; the decay is
// proportional to the knob and goes 1 : 2 : 3 : 4 through the types. What happens
// further round the tank moves too much to be read off sample by sample: from there
// on it is built to the original's decay, level and tone, not copied.
//==============================================================================
struct Reverb final : Core
{
    struct Pass    // an all-pass with a delay in it; g < 0 turns the first echo over
    {
        Line l;
        float run (float x, int d, float g) noexcept
        {
            const float z = l.tap (d - 1), w = x + g * z;
            l.write (w);
            return z - g * w;
        }
        float swing (float x, float d, float g) noexcept
        {
            const float z = readLinear (l, d - 1.0f), w = x + g * z;
            l.write (w);
            return z - g * w;
        }
    };
    Pass front[4], swing[2], late[2];
    Line pre, way[2], back[2];
    OnePole tone, damp[2], air[2];
    double phase { 0 };
    float feed[2] { 0, 0 }, k { 0 }, level { 0 }, bright { 1 }, round { 1 };
    int len[8][2] {}, frontLen[4] {}, preLen { 0 };
    void prepare (double rate) override
    {
        const double s = rate / 96000.0;
        for (auto& a : front) a.l.size ((std::size_t) (520 * s) + 8);
        for (auto& a : swing) a.l.size ((std::size_t) (1000 * s) + 8);
        for (auto& a : late) a.l.size ((std::size_t) (12000 * s) + 8);
        pre.size ((std::size_t) (1300 * s) + 8);
        for (auto& a : way) a.size ((std::size_t) (22000 * s) + 8);
        for (auto& a : back) a.size ((std::size_t) (22000 * s) + 8);
        Core::prepare (rate);
    }
    void reset (int v) override
    {
        if (v != 0) return;
        for (auto& a : front) a.l.clear();
        for (auto& a : swing) a.l.clear();
        for (auto& a : late) a.l.clear();
        pre.clear();
        for (int i = 0; i < 2; ++i) { way[i].clear(); back[i].clear(); damp[i] = {}; air[i] = {}; feed[i] = 0.0f; }
        tone = {};
    }
    float tailSeconds() const override { return 0.0235f * p[0] * (float) (1 + std::min (3, std::max (0, mode))) + 0.5f; }
    static int type (int m) noexcept { return std::min (3, std::max (0, m)); }
    // the tank: (delay, late all-pass, second delay) of the two sides, at type Small; the others are longer
    static constexpr float kWay[2] = { 4453.0f, 4217.0f }, kLate[2] = { 1800.0f, 2656.0f }, kBack[2] = { 3720.0f, 3163.0f };
    void control (int) override
    {
        static constexpr int fronts[4][4] = { { 81, 113, 215, 304 }, { 103, 142, 271, 381 }, { 126, 173, 329, 462 }, { 140, 190, 361, 510 } };
        static constexpr int pres[4] = { 1237, 1256, 1275, 1285 };
        static constexpr float sizes[4] = { 1.0f, 1.55f, 2.1f, 2.5f };
        const double s = fs / 96000.0;
        const int t = type (mode);
        for (int i = 0; i < 4; ++i) frontLen[i] = std::max (1, (int) (fronts[t][i] * s + 0.5));
        preLen = (int) (pres[t] * s) - 1;
        for (int c = 0; c < 2; ++c)
        {
            len[0][c] = (int) (kWay[c] * sizes[t] * s); len[1][c] = (int) (kLate[c] * sizes[t] * s); len[2][c] = (int) (kBack[c] * sizes[t] * s);
        }
        // the time to fall by 60 dB, against the time once round half the tank
        const double rt = 0.0223 * (double) p[0] * (t + 1) + 0.005;
        const double half = 0.5 * (len[0][0] + len[0][1] + len[1][0] + len[1][1] + len[2][0] + len[2][1]) + 520.0 * s;
        k = (float) std::pow (10.0, -3.0 * half / (rt * fs));
        bright = std::max (0.008f, 0.0055f * p[1]);              // of what goes in
        round = std::max (0.012f, std::pow (knob01 (p[1]), 1.12f));                // of what goes round
        static constexpr float most[4] = { 0.25f, 0.277f, 0.287f, 0.295f }, wide[4] = { 1.0f, 1.38f, 1.5f, 1.7f }, part[9] = { 0.455f, 0.53f, 0.667f, 0.77f, 0.848f, 0.886f, 0.914f, 0.94f, 0.965f };
        const float at = std::min (127.0f, p[0] * wide[t]) * 0.125f;
        const int i = std::min (7, (int) at);
        level = most[t] * (at >= 8.0f ? std::min (1.0f, 0.965f + 0.0058f * (at - 8.0f)) : part[i] + (at - (float) i) * (part[i + 1] - part[i]));
    }
    void tick (int, const float* in, float* out) override
    {
        const float l = in[0], r = in[1];
        if (p[3] < 0.5f) { out[0] = l; out[1] = r; return; }
        static constexpr float swings[4][2] = { { 540.0f, 488.0f }, { 687.0f, 622.0f }, { 841.0f, 763.0f }, { 929.0f, 843.0f } };
        phase += 0.9961 / fs;
        phase -= std::floor (phase);
        const float t = 38.0f * (2.0f * unitTriangle ((float) phase) - 1.0f), s = (float) (fs / 96000.0);
        // both inputs into one, darkened, a little later, blurred four times
        pre.write (clip4 (l + r));
        float x = tone.low (pre.tap (preLen), bright);
        x = front[0].run (x, frontLen[0], 0.62f);
        x = front[1].run (x, frontLen[1], -0.62f);
        x = front[2].run (x, frontLen[2], 0.589f);
        x = front[3].run (x, frontLen[3], -0.41f);
        float a[2], z[2], b[2];
        for (int c = 0; c < 2; ++c)
        {
            a[c] = swing[c].swing (x + feed[1 - c], s * (swings[type (mode)][c] + t), 0.45f);
            way[c].write (a[c]);
            z[c] = air[c].low (damp[c].low (way[c].tap (len[0][c]), round), 0.93f) * k;
            b[c] = late[c].run (z[c], len[1][c], -0.5f);
            back[c].write (b[c]);
        }
        // the second half's end feeds the other side
        const float f0 = back[0].tap (len[2][0]), f1 = back[1].tap (len[2][1]);
        feed[0] = f0; feed[1] = f1;
        const float wetL = a[0] + 0.62f * (way[1].tap (len[0][1] * 3 / 7) - z[1] + back[1].tap (len[2][1] / 3) - back[0].tap (len[2][0] * 2 / 5) + way[0].tap (len[0][0] * 5 / 8));
        const float wetR = a[1] + 0.62f * (way[0].tap (len[0][0] * 3 / 8) - z[0] + back[0].tap (len[2][0] / 4) - back[1].tap (len[2][1] * 3 / 5) + way[1].tap (len[0][1] * 5 / 7));
        float dry, wet;
        Delays::mixOf (p[2], false, 0.0f, dry, wet);
        out[0] = clip4 (dry * l + wet * level * wetL);
        out[1] = clip4 (dry * r + wet * level * wetR);
    }
};

//==============================================================================
struct Compressor final : Core   // [threshold, ratio, attack, release, reference, side chain, on]; in R, in L, side chain; out L, out R
{
    float up { 0 }, now { 0 };     // the level in octaves: released, then both ways smoothed
    void reset (int v) override { if (v == 0) up = now = -20.0f; }
    // octaves above 1.0, straight lines between the powers of two: the original's shortcut (up to 0.5 dB out, kept)
    static float octaves (float x) noexcept
    {
        int e = 0;
        const float m = std::frexp (std::max (x, 1.0e-6f), &e);
        return (float) (e - 1) + (2.0f * m - 1.0f);
    }
    static float ratioOf (float k) noexcept
    {
        static constexpr float t[15] = { 1.0f, 1.5f, 2.0f, 3.0f, 4.0f, 5.0f, 7.5f, 10.0f, 15.0f, 20.0f, 30.0f, 40.0f, 60.0f, 80.0f, 80.0f };
        const float x = std::min (13.0f, std::max (0.0f, k * 0.2f));
        const int i = (int) x;
        return t[i] + (t[i + 1] - t[i]) * (x - (float) i);
    }
    void tick (int, const float* in, float* out) override
    {
        const float r = in[0], l = in[1];
        if (p[6] < 0.5f) { out[0] = l; out[1] = r; return; }
        const float heard = p[5] >= 0.5f ? std::abs (in[2]) : std::max (std::abs (l), std::abs (r));
        const float threshold = p[0] >= 41.5f ? 1000.0f : (p[0] - 30.0f) * (1.0f / 6.0f), reference = (p[4] - 30.0f) * (1.0f / 6.0f);
        const float want = std::max (threshold, octaves (heard));
        // up at once and down with the release, then the attack one way and the release again the other
        const float kr = releaseK();
        up = want > up ? want : up + kr * (want - up);
        now += (up > now ? (p[2] < 0.5f ? 1.0f : attackK()) : kr) * (up - now);
        const float gain = p[0] >= 41.5f ? 1.0f : std::exp2 ((reference - std::max (threshold, now)) * (1.0f - 1.0f / ratioOf (p[1])));
        out[0] = clip4 (l * gain);
        out[1] = clip4 (r * gain);
    }
    float lastA { -1 }, lastR { -1 }, ka { 1 }, kr { 1 };
    float attackK() noexcept { if (p[2] != lastA) { lastA = p[2]; ka = (float) -std::expm1 (-96000.0 / (10.6 * std::pow (10.0, (double) p[2] / 39.6) * fs)); } return ka; }
    float releaseK() noexcept { if (p[3] != lastR) { lastR = p[3]; kr = (float) -std::expm1 (-4.07 / (0.125 * std::exp2 ((double) p[3] / 20.0) * fs)); } return kr; }
};
} // namespace nordic
