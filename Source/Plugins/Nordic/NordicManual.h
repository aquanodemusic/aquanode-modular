#pragma once
//==============================================================================
// What the original's demo keeps switched off, so nobody could listen to it: the DX
// operator with its router, the vocoder, the ways in from outside. They are made after
// the manual (what each knob and socket does), the DX7's own published laws (the ones
// VirtualDX7's native engine uses, one copy for all) and patches made for it
// (which socket is which).
//==============================================================================
#include "NordicDsp.h"
#include "../../Modules/Shared/DXNativeFM.h"

#include <array>

namespace nordic
{
namespace dx = dxnative;

// [keys, sync, ratio / fixed, coarse, fine, detune, velocity, rate scale, R1, L1 .. R4, L4, amp mod, break point,
//  left curve, left depth, right curve, right depth, level, on, envelope by the keys]
// in: pitch modulation (a factor: half way up is none), FM, gate, note, amp mod, velocity, pitch
struct Operator final : Core
{
    static constexpr int kLook = 32;
    struct Voice { dx::OperatorEnv env; double phase { 0.0 }; float gain { 0 }, step { 0 }, key { 64.0f }; int strength { 100 }, left { 0 }; bool down { false }, open { false }, fresh { false }; } s[kVoices];
    void reset (int v) override { s[v] = {}; }
    bool byKeys() const { return p[24] >= 0.5f; }
    void noteOn (int v, float note, float, bool legato) override { auto& q = s[v]; q.key = note; q.down = true; if (byKeys() && ! legato) q.fresh = true; }
    void noteOff (int v) override { s[v].down = false; }
    float tailSeconds() const override
    {
        if (! byKeys()) return 0.0f;
        return std::min (30.0f, dx::kEgRangeDb / std::max (0.1f, dx::rateToDbPerSecond (p[14])) + 0.05f);
    }
    float level (int v) const override { return s[v].gain; }
    static int whole (float x, int most) { return std::min (most, std::max (0, (int) std::lround (x))); }

    void look (int v, const float* in)
    {
        auto& q = s[v];
        const int note = whole (has (3) ? 64.0f + 64.0f * in[3] : 64.0f, 127);
        std::uint8_t rates[4], levels[4];
        for (int i = 0; i < 4; ++i) { rates[i] = (std::uint8_t) whole (p[8 + 2 * i], 99); levels[i] = (std::uint8_t) whole (p[9 + 2 * i], 99); }
        q.env.configure (rates, levels, dx::rateScaleOffset (whole (p[7], 7), note));
        const float eg = q.env.tick ((float) kLook / (float) fs);
        const int units = std::min (127, dx::scaleOutLevel (whole (p[22], 99)) + dx::keyScaleUnits (note, whole (p[17], 99), whole (p[19], 99), whole (p[21], 99), whole (p[18], 3), whole (p[20], 3)));
        float db = dx::unitsToDb (units) + dx::velocityDb (q.strength, whole (p[6], 7)) + eg;
        if (has (4) && p[16] >= 0.5f)       // (its rest is at the top; the DX7 has three steps of it, this one seven)
        {
            const float a = std::min (3.0f, p[16] * 3.0f / 7.0f);
            const int i = std::min (2, (int) a);
            const float most = dx::amsDb (i) + (dx::amsDb (i + 1) - dx::amsDb (i)) * (a - (float) i);
            db -= std::min (1.0f, std::max (0.0f, 1.0f - in[4])) * most;
        }
        const float want = db <= dx::silenceDb() || q.env.finished() ? 0.0f : dx::dbToGain (std::min (db, 6.0f));
        q.step = (want - q.gain) / (float) kLook;
    }
    void tick (int v, const float* in, float* out) override
    {
        auto& q = s[v];
        const bool open = (has (2) && in[2] > 0.0f) || (byKeys() && q.down);
        if (q.fresh || (open && ! q.open))
        {
            q.strength = has (5) ? whole (127.0f * in[5], 127) : 100;
            q.env.reset (-dx::kEgRangeDb);
            q.env.keyOn();
            if (p[1] >= 0.5f) q.phase = 0.0;
            q.left = 0;
        }
        else if (! open && q.open) q.env.keyOff();
        q.fresh = false;
        q.open = open;
        if (--q.left < 0) { look (v, in); q.left = kLook - 1; }
        q.gain = std::max (0.0f, q.gain + q.step);
        if (p[23] < 0.5f || q.gain <= 0.0f) { out[0] = 0.0f; return; }

        const float note = (p[0] >= 0.5f ? q.key + bend : 64.0f) + (has (6) ? 64.0f * in[6] : 0.0f);
        const float detune = dx::detuneCents (whole (p[5], 14)) * 0.01f;
        const int coarse = whole (p[3], 31), fine = whole (p[4], 99);
        double hz = hzOf (note + detune);
        if (p[2] >= 0.5f) hz = fixed (coarse, fine) * hz / hzOf (64.0f);
        else hz *= dx::ratioFromCoarseFine (coarse, fine);
        if (has (0)) hz *= std::max (0.0f, 2.0f * in[0]);
        q.phase += hz / fs;
        q.phase -= std::floor (q.phase);
        out[0] = dx::sineTable() ((float) q.phase + dx::kModCycles * in[1]) * q.gain;
    }
    static float fixed (int coarse, int fine) noexcept      // (10^x, looked up)
    {
        static const auto t = [] { std::array<float, 400> a {}; for (int i = 0; i < 400; ++i) a[(size_t) i] = std::pow (10.0f, (float) i * 0.01f); return a; }();
        return t[(size_t) ((coarse & 3) * 100 + fine)];
    }
};

// [algorithm, feedback]; in: six operators; out: what modulates each of them, and the sound
struct DxRouter final : Core
{
    struct Voice { float last[4] {}; int at { 0 }; } s[kVoices];
    void reset (int v) override { s[v] = {}; }
    void tick (int v, const float* in, float* out) override
    {
        const auto& a = dx::kAlgorithms[std::min (31, std::max (0, (int) std::lround (p[0])))];
        const float share = 1.0f / (float) a.numCarriers;            // (the DX7 divides its carriers by their number)
        float sum = 0.0f;
        for (int i = 0; i < 6; ++i)
        {
            float m = 0.0f;
            for (int j = 0; j < 6; ++j) if ((a.modMask[i] >> j) & 1) m += in[j];
            out[i] = m;
            if ((a.carrierMask >> i) & 1) sum += in[i];
        }
        out[6] = sum * share;
        // around one operator (or three, or two): the mean of its last samples, a power of two for each step
        auto& q = s[v];
        q.last[q.at] = in[a.feedbackSrc] * (((a.carrierMask >> a.feedbackSrc) & 1) ? share : 1.0f);
        q.at = (q.at + 1) & 3;
        const int fb = std::min (7, std::max (0, (int) std::lround (p[1])));
        if (fb > 0) out[a.feedbackDst] += 0.25f * (q.last[0] + q.last[1] + q.last[2] + q.last[3]) * (float) (1 << fb) * (1.0f / 128.0f);
    }
};

// [the analysis band behind each of the sixteen (0: none), emphasis, monitor]; in: the voice, the synthesizer
struct Vocoder final : Core
{
    static constexpr int kBands = 16;
    struct Pair { float a1[kBands] {}, a2[kBands] {}, b1[kBands] {}, b2[kBands] {}; };
    struct Voice { Pair voice, synth; float loud[kBands] {}, soft[kBands] {}, low { 0 }; } s[kVoices];
    float g[kBands] {}, a[kBands] {}, k { 0.3f }, up { 0 }, down { 0 }, shelf { 0 };
    void prepare (double rate) override
    {
        for (int i = 0; i < kBands; ++i)
        {
            const double f = std::min (0.4 * rate, 110.0 * std::exp2 (0.42 * i));       // 110 Hz .. 8.7 kHz
            g[i] = (float) std::tan (3.14159265358979 * f / rate);
            a[i] = 1.0f / (1.0f + g[i] * (g[i] + k));
        }
        up = (float) (1.0 - std::exp (-1.0 / (0.004 * rate)));
        down = (float) (1.0 - std::exp (-1.0 / (0.022 * rate)));
        shelf = (float) (1.0 - std::exp (-2.0 * 3.14159265358979 * 1500.0 / rate));
        Core::prepare (rate);
    }
    void reset (int v) override { s[v] = {}; }
    void band (Pair& q, const float* x, float* y) const noexcept
    {
        for (int i = 0; i < kBands; ++i)
        {
            const float v3 = x[i] - q.a2[i], v1 = a[i] * (q.a1[i] + g[i] * v3), v2 = q.a2[i] + g[i] * v1;
            q.a1[i] = 2.0f * v1 - q.a1[i]; q.a2[i] = 2.0f * v2 - q.a2[i];
            const float z = k * v1, w3 = z - q.b2[i], w1 = a[i] * (q.b1[i] + g[i] * w3), w2 = q.b2[i] + g[i] * w1;
            q.b1[i] = 2.0f * w1 - q.b1[i]; q.b2[i] = 2.0f * w2 - q.b2[i];
            y[i] = k * w1;
        }
    }
    void tick (int v, const float* in, float* out) override
    {
        auto& q = s[v];
        if (p[17] >= 0.5f) { out[0] = in[0]; return; }
        float voice = in[0];
        q.low += shelf * (voice - q.low);
        if (p[16] >= 0.5f) voice += 2.0f * (voice - q.low);
        float x[kBands], y[kBands], z[kBands];
        for (float& i : x) i = voice;
        band (q.voice, x, y);
        for (float& i : x) i = in[1];
        band (q.synth, x, z);
        for (int i = 0; i < kBands; ++i)
        {
            const float now = std::abs (y[i]);
            q.loud[i] += (now > q.loud[i] ? up : down) * (now - q.loud[i]);
            q.soft[i] += up * (q.loud[i] - q.soft[i]);
        }
        float sum = 0.0f;
        for (int i = 0; i < kBands; ++i)
            if (const int from = (int) (p[i] + 0.5f); from > 0) sum += z[i] * q.soft[std::min (kBands, from) - 1];
        out[0] = clip4 (14.0f * sum);
    }
};

inline float padOf (float v) noexcept { return v < 0.5f ? 2.0f : v < 1.5f ? 1.0f : v < 2.5f ? 0.5f : 0.25f; }
// [from, on, pad]: two (or four) from a Bus' Stereo Out, or a stereo cable from outside (its left, its right)
struct FromOutside final : Core
{
    explicit FromOutside (int n) : count (n) {}
    const int count;
    void tick (int, const float* in, float* out) override
    {
        const float level = p[1] < 0.5f ? 0.0f : padOf (p[2]);
        for (int i = 0; i < count; ++i) out[i] = clip4 (level * (in[i] + (i < 2 ? in[count + i] : 0.0f)));
    }
};
// [to, on, pad]: the four one by one for other Nordic modules, and all of them in one stereo cable (1 and 3 left, 2 and 4 right)
struct FourOut final : Core
{
    void tick (int, const float* in, float* out) override
    {
        const float g = p[1] < 0.5f ? 0.0f : p[2] >= 0.5f ? 2.0f : 1.0f;
        for (int i = 0; i < 4; ++i) out[1 + i] = clip4 (g * in[i]);
        out[0] = clip4 (out[1] + out[3]);
        out[5] = clip4 (out[2] + out[4]);
    }
};
} // namespace nordic
