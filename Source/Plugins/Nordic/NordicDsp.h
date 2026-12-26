#pragma once
//==============================================================================
// Nordic - the sound of a Swedish virtual analogue modular from 2003, rebuilt by
// listening only: test patches played in its freely available demo, recorded
// bit for bit at its own 96 kHz, and every law below read off those recordings
// (Tools/NordicRemakes has the rig and the numbers). No code of it was looked at.
//
// Plain C++, no JUCE: Tools/NordicRemakes/nulltest.cpp runs these very classes
// against the recordings.
//
//   * One tick is one sample at (about) 96 kHz: at 44.1 / 48 kHz the module calls
//     tick twice a sample (NordicModules.cpp), at 88.2 / 96 kHz once.
//   * Signals: 1.0 is the original's 64 units, an oscillator's peak. Everything
//     that sums or amplifies stops hard at 4.0 (its 256 units of headroom).
//   * Knobs are the original's own 0..127 (p[i], in its order, so its patches map
//     one to one). 127 means exactly 1, every other value v / 128.
//   * Pitch signals: 1.0 is 64 semitones.
//==============================================================================
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

namespace nordic
{
constexpr int kVoices = 24;          // Aquanode's kMaxVoices
constexpr float kHeadroom = 4.0f;
constexpr double kGridHz = 96000.0 / 524288.0;   // the oscillators' pitch steps: 0.18311 Hz
constexpr float kPi = 3.14159265358979f;

inline float clip4 (float x) noexcept { return std::min (kHeadroom, std::max (-kHeadroom, x)); }
inline float knob01 (float v) noexcept { return v >= 127.0f ? 1.0f : v * (1.0f / 128.0f); }
inline float bipolar (float v) noexcept { return v >= 127.0f ? 1.0f : (v - 64.0f) * (1.0f / 64.0f); }

// The level knobs' "Exp" law (mixers, pitch and FM amounts): measured at every fourth step.
inline float expLevel (float v) noexcept
{
    static const float t[33] = {
        0.0f, 0.00024f, 0.00073f, 0.00171f, 0.00317f, 0.00537f, 0.00855f, 0.0127f, 0.01832f, 0.02515f, 0.03394f,
        0.04440f, 0.05714f, 0.07190f, 0.08913f, 0.10910f, 0.13162f, 0.15740f, 0.18608f, 0.21800f, 0.25372f, 0.29310f,
        0.33626f, 0.38350f, 0.43516f, 0.49130f, 0.55189f, 0.61700f, 0.68791f, 0.76340f, 0.84469f, 0.93150f, 1.0f };
    if (v >= 127.0f) return 1.0f;
    const float x = std::max (0.0f, v) * 0.25f;
    const int i = std::min (31, (int) x);
    // (the last step ends at 127, not 128)
    const float f = i == 31 ? (x - 31.0f) / 0.75f : x - (float) i;
    return t[i] + (t[i + 1] - t[i]) * f;
}

// a stage's time in ms, every knob position measured (A, H, D and R share it)
inline float envMillis (float v) noexcept
{
    static const float t[128] = {
        0.5f, 0.638f, 0.742f, 0.898f, 1.107f, 1.263f, 1.523f, 1.836f, 2.148f, 2.513f, 2.93f, 3.451f, 4.076f, 4.701f, 5.482f, 6.315f,
        7.305f, 8.398f, 9.648f, 11.107f, 12.669f, 14.492f, 16.471f, 18.763f, 21.263f, 24.023f, 27.096f, 30.586f, 34.44f, 38.711f, 43.346f, 48.607f,
        54.284f, 60.638f, 67.565f, 75.221f, 83.659f, 92.826f, 102.878f, 113.919f, 125.951f, 139.023f, 153.398f, 168.971f, 185.951f, 204.336f, 224.388f, 246.055f,
        269.544f, 295.013f, 322.513f, 352.409f, 384.596f, 419.18f, 456.367f, 496.576f, 540.326f, 586.523f, 636.732f, 690.846f, 748.503f, 811.055f, 876.107f, 947.357f,
        1023.5f, 1105.9f, 1192.8f, 1286.4f, 1386.7f, 1492.6f, 1604.f, 1723.f, 1850.f, 1986.f, 2131.f, 2286.f, 2451.f, 2627.f, 2814.f, 3013.f,
        3225.f, 3450.f, 3689.f, 3943.f, 4212.f, 4498.f, 4801.f, 5121.f, 5460.f, 5818.f, 6197.f, 6597.f, 7019.f, 7464.f, 7934.f, 8430.f,
        8952.f, 9502.f, 10081.f, 10690.f, 11330.f, 12004.f, 12712.f, 13456.f, 14237.f, 15057.f, 15917.f, 16820.f, 17766.f, 18757.f, 19795.f, 20883.f,
        22022.f, 23214.f, 24461.f, 25765.f, 27129.f, 28555.f, 30045.f, 31601.f, 33227.f, 34924.f, 36696.f, 38545.f, 40475.f, 42488.f, 44588.f, 46778.f };
    v = std::min (127.0f, std::max (0.0f, v));
    const int i = std::min (126, (int) v);
    return t[i] + (t[i + 1] - t[i]) * (v - (float) i);
}

//==============================================================================
// Pitch (in MIDI notes) to Hz and to the filters' two coefficients, by table: a
// filter swept at 96 kHz per voice asks for them all the time.
struct PitchTables
{
    static constexpr int kLow = -96, kHigh = 224, kPer = 16, kSize = (kHigh - kLow) * kPer + 2;
    std::vector<float> hz, f, decay;
    explicit PitchTables (double fs) : hz (kSize), f (kSize), decay (kSize)
    {
        for (int i = 0; i < kSize; ++i)
        {
            const double h = 440.0 * std::exp2 (((double) i / kPer + kLow - 69.0) / 12.0);
            const double c = std::min (h, std::min (21118.0, fs * 0.24));     // (no cutoff goes past knob 127's)
            hz[(size_t) i] = (float) h;
            f[(size_t) i] = (float) (2.0 * std::sin (3.14159265358979323846 * c / fs));
            // FltClassic's poles: 1 - e^-w by the first three terms of its series, as measured
            const double w = 2.0 * 3.14159265358979323846 * c / fs;
            decay[(size_t) i] = (float) (w - w * w / 2.0 + w * w * w / 6.0);
        }
    }
    static float look (const std::vector<float>& t, float note) noexcept
    {
        const float x = std::min ((float) (kSize - 2), std::max (0.0f, (note - (float) kLow) * (float) kPer));
        const int i = (int) x;
        return t[(size_t) i] + (t[(size_t) i + 1] - t[(size_t) i]) * (x - (float) i);
    }
    static std::shared_ptr<const PitchTables> forRate (double fs);
};

//==============================================================================
struct Core
{
    virtual ~Core() = default;
    double fs { 96000.0 };
    float own[40] {};
    const float* p { own };          // the knobs of the voice at hand (cables onto a knob move it per voice)
    float bend { 0.0f };             // pitch bend, semitones: goes where the keys go
    float bpm { 120.0f };            // the patch's tempo (synced delays, clocks)
    std::uint32_t seed { 1 };        // each module its own (free-running phases, noise)
    int mode { 0 };                  // the choice behind a waveform list ("mode" of the original's file)
    std::uint32_t wired { 0 };       // bit i: input i has a cable
    std::shared_ptr<const PitchTables> pitch;

    virtual void prepare (double rate) { fs = rate; pitch = PitchTables::forRate (rate); for (int v = 0; v < kVoices; ++v) reset (v); }
    bool has (int input) const noexcept { return ((wired >> input) & 1u) != 0; }
    float hzOf (float note) const noexcept { return PitchTables::look (pitch->hz, note); }

    virtual void reset (int) {}
    virtual void control (int) {}    // the knobs may have moved (every few samples, before tick)
    virtual void tick (int v, const float* in, float* out) = 0;
    virtual void noteOn (int, float /*note*/, float /*velocity*/, bool /*legato*/) {}
    virtual void noteOff (int) {}
    virtual void velocity (int, float) {}          // 0 .. 1, right after noteOn
    virtual float tailSeconds() const { return 0.0f; }
    virtual float level (int) const { return 0.0f; }     // (an envelope: how far it is open)
    // A door: what comes in at one of its sockets makes no difference while it is shut. shuts: the sockets that can
    // be so (bits), shutTo: the one that is (-1: none), opens: whether it opens within n samples (two numbers a sample)
    virtual std::uint32_t shuts() const { return 0; }
    virtual int shutTo (int) const { return -1; }
    virtual bool opens (int, const float* const*, int) const { return true; }
    static bool anyAbove (const float* f, int n, float than) noexcept { for (int i = 0; i < 2 * n; ++i) if (f[i] > than) return true; return false; }
    static bool allNear (const float* f, int n) noexcept { for (int i = 0; i < 2 * n; ++i) if (! (std::abs (f[i]) < 1.0e-6f)) return false; return true; }
    virtual void controls (const float* /*seven*/) {}     // (Device: wheel, aftertouch, pedal, sustain, pitch stick, two more)
    virtual int position() const { return -1; }           // (a sequencer: the step it is at)
};

//==============================================================================
// Oscillators
//==============================================================================
// A unit step spread over four samples (a triangular kernel, two each side), as
// the correction to add to the hard one: t = samples since the step (< 0: until it)
inline float stepFix (float t) noexcept
{
    const float a = std::abs (t) * 0.5f;
    if (a >= 1.0f) return 0.0f;
    const float r = (1.0f - a) * (1.0f - a) * 0.5f;
    return t < 0.0f ? r : -r;
}
// ... and the same for a corner (a unit change of slope per sample)
inline float cornerFix (float t) noexcept
{
    const float a = std::abs (t) * 0.5f;
    return a >= 1.0f ? 0.0f : (1.0f - a) * (1.0f - a) * (1.0f - a) * (1.0f / 3.0f);
}
// (OscC, OscD and the shape oscillators' pulse take a cheaper way, plain ramps over two
// samples, and are a shade brighter and rougher than OscA and OscB for it: "cheap" below)
inline float wrap01 (float x) noexcept { return x - std::floor (x); }

enum class Wave { Sine, Triangle, Saw, Square, Pulse25, Pulse10, Pulse, DualSaw,
                  Sine1, Sine2, Sine3, Sine4, TriSaw, DoubleSaw, ShapePulse, SymPulse };

struct OscShape
{
    // samples from phase `at` to `ph`, the short way round
    static float dist (float ph, float at, float perSample) noexcept
    {
        float d = ph - at;
        d -= std::floor (d + 0.5f);
        return d / perSample;
    }
    // the cheap pulse: two ramps, the falling one having the last word (so a pulse
    // narrower than two samples jumps up and slides down)
    static float ramps (float ph, float inc, float w) noexcept
    {
        const float down = dist (ph, 0.5f, inc);
        if (std::abs (down) < 1.0f) return 0.5f * (1.0f - down);
        const float up = dist (ph, 0.5f - w, inc);
        if (std::abs (up) < 1.0f) return 0.5f * (1.0f + up);
        return ph >= 0.5f - w && ph < 0.5f ? 1.0f : 0.0f;
    }
    static float saw (float ph, float inc, bool cheap = false) noexcept      // -1 .. 1 rising, 0 at phase 0
    {
        const float y = 2.0f * wrap01 (ph + 0.5f) - 1.0f, t = dist (ph, 0.5f, inc);
        if (cheap)     // it falls by exactly 1 a sample, from where the rise meets that line to where it starts again
            return std::abs (t) >= 1.0f ? y : t < 0.0f ? std::min (y, -t) : std::max (y, -t);
        return y - 2.0f * stepFix (t);
    }
    static float pulse (float ph, float inc, float w, bool cheap = false) noexcept   // high for the last w before the half
    {
        if (cheap) return 2.0f * (ramps (ph, inc, w) - w);
        if (w <= 0.0f) return 0.0f;
        const float up = 0.5f - w;
        const float hi = ph >= up && ph < 0.5f ? 1.0f : 0.0f;
        return 2.0f * (hi - w + stepFix (dist (ph, up, inc)) - stepFix (dist (ph, 0.5f, inc)));   // (no DC, whatever the width)
    }
    static float sinTurn (float x) noexcept { return std::sin (2.0f * kPi * x); }

    // r: the shape, 0..1; hp: Sine2's own 21.87 Hz high-pass (its state)
    static float value (Wave w, float ph, float inc, float r, float& hp, float hpK, bool cheap = false) noexcept
    {
        inc = std::max (inc, 1.0e-9f);
        switch (w)
        {
            case Wave::Sine:     return sinTurn (ph);
            case Wave::Triangle:
            {
                const float t = ph < 0.25f ? 4.0f * ph : ph < 0.75f ? 2.0f - 4.0f * ph : 4.0f * ph - 4.0f;
                return t + 8.0f * inc * (cornerFix (dist (ph, 0.75f, inc)) - cornerFix (dist (ph, 0.25f, inc)));
            }
            case Wave::Saw:      return saw (ph, inc, cheap);
            case Wave::Square:   return pulse (ph, inc, 0.5f, cheap);
            case Wave::Pulse25:  return pulse (ph, inc, 0.25f, cheap);
            case Wave::Pulse10:  return pulse (ph, inc, 0.0625f, cheap);    // ("10%" is a sixteenth)
            case Wave::Pulse:    return pulse (ph, inc, 0.5f * (1.0f - r));
            case Wave::ShapePulse: return pulse (ph, inc, 0.5f * (1.0f - r), true);
            case Wave::DualSaw:  return saw (ph, inc) + saw (wrap01 (ph + 0.5f * r), inc);
            case Wave::DoubleSaw: return saw (wrap01 (ph + 0.5f), inc) + saw (wrap01 (ph + 0.5f + 0.5f * r), inc);
            case Wave::Sine1:    // a sine whose rise is squeezed
            {
                const float rise = std::max (0.5f * (1.0f - r), std::min (0.5f, 2.0f * inc)), fall = 1.0f - rise;   // (two samples at least)
                return ph < fall ? std::cos (kPi * ph / fall) : -std::cos (kPi * (ph - fall) / std::max (rise, 1.0e-6f));
            }
            case Wave::Sine2:    // the first half turn stretched, the second squeezed; louder with the shape
            {
                const float fast = std::max (0.5f * (1.0f - r), std::min (0.5f, 4.0f * inc)), slow = 1.0f - fast, a = 1.0f + r;   // (four at least)
                const float x = ph < slow ? -a * std::sin (kPi * ph / slow) : a * std::sin (kPi * (ph - slow) / std::max (fast, 1.0e-6f));
                hp += hpK * (x - hp);
                return x - hp;
            }
            case Wave::Sine3:    // even harmonics: a geometric series of sines, summed
            {
                const float q = std::min (r, 0.9987f) * std::max (0.0f, 0.9873f - 8.0f * inc), x = 2.0f * kPi * ph;   // (tamed as the note goes up)
                return clip4 (0.25f * std::sin (x) / (1.0f + q * q - 2.0f * q * std::cos (x)));
            }
            case Wave::Sine4:    // odd harmonics
            {
                const float q = std::min (r, 0.9987f) * std::max (0.0f, 0.9873f - 8.0f * inc), x = 2.0f * kPi * ph;   // (tamed as the note goes up)
                return clip4 (0.25f * std::sin (x) / (1.0f + q * q - 2.0f * q * std::cos (2.0f * x)));
            }
            case Wave::TriSaw:   // sits at 2 with its swing of 1 (yes: 1 .. 3)
            {
                const float fall = std::max (0.5f * (1.0f - r), std::min (0.5f, 2.0f * inc)), rise = 1.0f - fall;
                const float y = ph < fall ? 2.0f - 2.0f * ph / fall : 2.0f * (ph - fall) / rise;
                const float bend = 2.0f * inc / fall + 2.0f * inc / rise;
                // the upper corner is rounded as it should be; the lower one the wrong way
                // round, and what falls through the floor is folded back up. So it is sharper
                // than a plain triangle's: a slip of the original's, kept
                return 1.0f + std::abs (y - bend * (cornerFix (dist (ph, fall, inc)) + cornerFix (dist (ph, 0.0f, inc))));
            }
            case Wave::SymPulse: // low, nothing, high
            {
                const float width = 0.5f * (1.0f - r);
                if (width <= 0.0f) return 0.0f;
                const float y = ph < width ? -1.0f : ph < 1.0f - width ? 0.0f : 1.0f;
                return y + stepFix (dist (ph, width, inc)) + stepFix (dist (ph, 1.0f - width, inc)) - 2.0f * stepFix (dist (ph, 0.0f, inc));
            }
        }
        return 0.0f;
    }
    // a Shape modulated below nothing mirrors the wave: backwards, and all but Sine 1 and Tri Saw upside down too
    static float mirrored (Wave w, float ph, float inc, float r, float& hp, float hpK) noexcept
    {
        if (r >= 0.0f) return value (w, ph, inc, r, hp, hpK);
        const float y = value (w, wrap01 (1.0f - ph), inc, -r, hp, hpK);
        return w == Wave::Sine1 || w == Wave::TriSaw ? y : -y;
    }
};

// What every oscillator shares: tuning, key tracking, the pitch grid, FM and hard sync
struct OscBase : Core
{
    struct Voice { std::uint32_t phase { 0 }; float base { 64.0f }, note { 64.0f }, inc { 0.0f }, hp { 0.0f }, lastSync { 0.0f }, track { 1.0f }; bool partial { false }; float part { 0.0f }, pitchBy { 0.0f }, fmBy { 0.0f }, lastNote { -1.0e9f }; bool follows { false }; double lastHz { 0.0 }; };
    Voice s[kVoices];
    // which knobs and sockets (-1: none)
    int pCoarse { 0 }, pFine { 1 }, pKbt { 2 }, pTune { -1 }, pPitchAmt { -1 }, pFmAmt { -1 }, pFmMode { -1 };
    int jPitch { 0 }, jPitchAmt { -1 }, jSync { -1 }, jFm { -1 };
    double grid { kGridHz };

    // (its phase runs on freely, wherever it was: several of them never start in step)
    void reset (int v) override
    {
        if (s[v].phase == 0) s[v].phase = seed == 0 ? 0 : (seed + (std::uint32_t) v * 7919u) * 2654435769u;
        s[v].hp = s[v].lastSync = 0.0f;
    }
    void noteOn (int v, float note, float, bool) override { s[v].note = note; }

    void control (int v) override
    {
        auto& q = s[v];
        const float key = p[pKbt] >= 0.5f ? q.note + bend - 64.0f : 0.0f;
        const float fine = (p[pFine] - 64.0f) * (1.0f / 128.0f);
        const int tune = pTune < 0 ? 0 : (int) (p[pTune] + 0.5f);     // Semi, Freq, Fac, Part
        q.track = std::exp2 ((q.note + bend - 64.0f) / 12.0f);
        if (tune == 3)
        {
            // Part: 64 is 1:1, above it 2:1, 3:1 ..., below 1:2, 1:3 ... 1:32; from 32 down a few Hz to a stop
            const int k = (int) (p[pCoarse] + 0.5f);
            if (k > 32)
            {
                q.partial = false;
                q.base = 64.0f + key + fine + 12.0f * std::log2 (k >= 64 ? (float) (k - 63) : 1.0f / (float) (65 - k));
            }
            else { q.partial = true; q.part = 5.15f * (float) k / 32.0f; q.base = 64.0f + key; }
        }
        else { q.partial = false; q.base = p[pCoarse] + fine + key; }
        if (pPitchAmt >= 0) q.pitchBy = expLevel (p[pPitchAmt]);
        if (pFmAmt >= 0) q.fmBy = expLevel (p[pFmAmt]);
        q.follows = pFmMode >= 0 && p[pFmMode] >= 0.5f;           // Trk: the FM follows the key played
    }

    // advances voice v by a sample; its phase (0..1) and the step it is taking
    float advance (int v, const float* in, float& inc) noexcept
    {
        auto& q = s[v];
        float note = q.base;
        if (jPitch >= 0) note += 64.0f * in[jPitch];
        if (jPitchAmt >= 0 && pPitchAmt >= 0 && has (jPitchAmt)) note += 64.0f * in[jPitchAmt] * q.pitchBy;
        // the original counts its phase in steps of 96000 / 2^19 Hz and rounds down
        double hz = q.lastHz;
        if (q.partial || note != q.lastNote)                      // (most hold their note: worked out once)
        {
            hz = q.partial ? (double) q.part : (double) hzOf (note);
            hz = q.lastHz = std::floor (hz / grid + 1.0e-4) * grid;
            q.lastNote = q.partial ? -1.0e9f : note;
        }
        if (jFm >= 0 && has (jFm))
        {
            double depth = 24000.0 * (double) (in[jFm] * q.fmBy);
            if (q.follows) depth *= (double) q.track;
            hz += depth;
        }
        const double step = std::min (0.5, std::max (-0.5, hz / fs));
        q.phase += (std::uint32_t) (std::int64_t) (step * 4294967296.0);
        if (jSync >= 0)
        {
            const float y = in[jSync];
            if (y > 0.0f && q.lastSync <= 0.0f)                       // hard sync, raw: no smoothing of the jump
                q.phase = (std::uint32_t) (std::int64_t) (step * 4294967296.0);
            q.lastSync = y;
        }
        inc = (float) std::abs (step);
        return (float) ((double) q.phase * (1.0 / 4294967296.0));
    }
    float dcK() const noexcept { return (float) (1.0 - std::exp (-2.0 * 3.14159265358979 * 21.875 / fs)); }
};

struct OscA final : OscBase      // [coarse, fine, kbt, pitch amount, wave, on, tuning]
{
    OscA() { pTune = 6; pPitchAmt = 3; jPitchAmt = 1; }
    void tick (int v, const float* in, float* out) override
    {
        float inc; const float ph = advance (v, in, inc);
        out[0] = p[5] < 0.5f ? 0.0f : OscShape::value ((Wave) std::min (5, (int) (p[4] + 0.5f)), ph, inc, 0.0f, s[v].hp, 0.0f);
    }
};

struct OscB final : OscBase      // [coarse, fine, kbt, pitch amount, tuning, FM amount, shape, shape amount, wave, on, FM mode]
{
    OscB() { pTune = 4; pPitchAmt = 3; pFmAmt = 5; pFmMode = 10; jPitchAmt = 1; jSync = 2; jFm = 3; }
    void tick (int v, const float* in, float* out) override
    {
        static const Wave waves[5] = { Wave::Sine, Wave::Triangle, Wave::Saw, Wave::Pulse, Wave::DualSaw };
        float inc; const float ph = advance (v, in, inc);
        float r = knob01 (p[6]);
        if (has (4)) r = std::min (1.0f, std::max (-1.0f, r + in[4] * knob01 (p[7])));
        float y = 0.0f;
        if (p[9] >= 0.5f)
        {
            const Wave w = waves[std::min (4, (int) (p[8] + 0.5f))];
            y = OscShape::mirrored (w, ph, inc, r, s[v].hp, 0.0f);
        }
        out[0] = y;
    }
};

struct OscC final : OscBase      // [coarse, fine, kbt, tuning, FM amount, on, FM mode, pitch amount], wave: mode
{
    OscC() { pTune = 3; pFmAmt = 4; pFmMode = 6; pPitchAmt = 7; jPitch = 3; jPitchAmt = 0; jSync = 1; jFm = 2; }
    void tick (int v, const float* in, float* out) override
    {
        float inc; const float ph = advance (v, in, inc);
        out[0] = p[5] < 0.5f ? 0.0f : OscShape::value ((Wave) std::min (5, mode), ph, inc, 0.0f, s[v].hp, 0.0f, true);
    }
};

struct OscD final : OscBase      // [coarse, fine, kbt, tuning, on], wave: mode
{
    OscD() { pTune = 3; }
    void tick (int v, const float* in, float* out) override
    {
        float inc; const float ph = advance (v, in, inc);
        out[0] = p[4] < 0.5f ? 0.0f : OscShape::value ((Wave) std::min (5, mode), ph, inc, 0.0f, s[v].hp, 0.0f, true);
    }
};

struct OscShp final : OscBase    // A: [coarse, fine, kbt, pitch amount, tuning, FM amount, FM mode, shape, shape amount, wave, on]; B: the wave is its mode
{
    const bool isA;
    float k { 0.0f };
    explicit OscShp (bool a) : isA (a)
    {
        pTune = 4; pPitchAmt = 3; pFmAmt = 5; jPitchAmt = 1; jSync = 2; jFm = 3;
        pFmMode = a ? 6 : 9;
    }
    void control (int v) override { OscBase::control (v); k = dcK(); }
    void tick (int v, const float* in, float* out) override
    {
        static const Wave a[6] = { Wave::Sine1, Wave::Sine2, Wave::Sine3, Wave::Sine4, Wave::TriSaw, Wave::SymPulse };
        static const Wave b[8] = { Wave::Sine1, Wave::Sine2, Wave::Sine3, Wave::Sine4, Wave::TriSaw, Wave::DoubleSaw, Wave::ShapePulse, Wave::SymPulse };
        const Wave w = isA ? a[std::min (5, (int) (p[9] + 0.5f))] : b[std::min (7, mode)];
        float inc; const float ph = advance (v, in, inc);
        float r = knob01 (p[isA ? 7 : 6]);
        if (has (4)) r += in[4] * knob01 (p[isA ? 8 : 7]);
        const bool on = p[isA ? 10 : 8] >= 0.5f;
        if (! on) { out[0] = 0.0f; return; }
        const bool limited = w == Wave::Sine3 || w == Wave::Sine4;     // (these two stop at the pure sine)
        r = std::min (1.0f, std::max (limited ? 0.0f : -1.0f, r));
        out[0] = OscShape::mirrored (w, ph, inc, r, s[v].hp, k);
    }
};

struct OscPM final : OscBase     // [coarse, fine, kbt, tuning, PM amount, on, pitch amount], sine or triangle: mode; pitch by amount, sync, PM, pitch
{
    OscPM() { pTune = 3; pPitchAmt = 6; jPitch = 3; jPitchAmt = 0; jSync = 1; }
    void tick (int v, const float* in, float* out) override
    {
        float inc; float ph = advance (v, in, inc);
        if (has (2)) ph = wrap01 (ph + 8.0f * in[2] * expLevel (p[4]));      // eight turns each way at most
        if (p[5] < 0.5f) { out[0] = 0.0f; return; }
        if (mode == 0) { out[0] = OscShape::sinTurn (ph); return; }
        out[0] = has (2) ? (ph < 0.25f ? 4.0f * ph : ph < 0.75f ? 2.0f - 4.0f * ph : 4.0f * ph - 4.0f)
                         : OscShape::value (Wave::Triangle, ph, inc, 0.0f, s[v].hp, 0.0f);
    }
};

struct OscDual final : OscBase   // [coarse, fine, kbt, pitch amount, tuning, pulse level, width amount, saw level, phase, sub level, on, width, phase amount, soft]
{                                // pitch, pitch by amount, sync, width, phase
    OscDual() { pTune = 4; pPitchAmt = 3; jPitchAmt = 1; jSync = 2; grid = 2.0 * kGridHz; }     // (its sub is what sits on the grid)
    struct Extra { float last { 0 }, sub { 1.0f }, soft { 0 }, dc { 0 }; } e[kVoices];
    void tick (int v, const float* in, float* out) override
    {
        float inc; const float ph = advance (v, in, inc);
        auto& x = e[v];
        // the sub flips where the pulse falls
        if (x.last < 0.5f && ph >= 0.5f && ph - x.last < 0.5f + 1.0e-6f) x.sub = -x.sub;
        x.last = ph;
        if (p[10] < 0.5f) { out[0] = 0.0f; return; }
        const float width = std::min (1.0f, std::max (-1.0f, knob01 (p[11]) + (has (3) ? in[3] * knob01 (p[6]) : 0.0f)));
        const float shift = p[8] * (1.0f / 128.0f) + (has (4) ? 0.5f * in[4] * knob01 (p[12]) : 0.0f);
        float y = 0.0f;
        if (p[5] > 0.0f)    // (it always falls at the half, where the saw does too; the width moves its rise)
            y += knob01 (p[5]) * (width >= 0.0f ? -OscShape::pulse (wrap01 (ph - 0.5f * (1.0f - width)), inc, 0.5f * (1.0f - width)) : OscShape::pulse (ph, inc, 0.5f * (1.0f + width)));
        if (p[7] > 0.0f) y += knob01 (p[7]) * OscShape::saw (wrap01 (ph - shift), inc);
        if (p[9] > 0.0f)
        {
            // (x.sub has flipped already once the phase is past the half)
            const float t = OscShape::dist (ph, 0.5f, inc);
            float s = x.sub;
            if (std::abs (t) < 2.0f) s = x.sub + (t < 0.0f ? -2.0f : 2.0f) * x.sub * stepFix (t);
            if (p[13] >= 0.5f)
            {
                // Soft: a one-pole that moves with the note (an eighth of its period), and twice as loud
                x.soft += (1.0f - std::exp (-8.0f * inc)) * (s - x.soft);
                s = 2.0f * x.soft;
            }
            y += knob01 (p[9]) * s;
        }
        out[0] = clip4 (y);
    }
};

struct Noise final : Core        // [colour, on]: even chances, through a pole that comes down a semitone a step
{
    struct Voice { std::uint32_t r { 1 }; float y { 0 }; } s[kVoices];
    float k[kVoices] {}, g[kVoices] {};
    void reset (int v) override { s[v].r = seed * 2654435769u + (std::uint32_t) v * 40503u + 1u; }
    static float poleAt (float c) noexcept { return at (c, { 0.7345f, 0.5616f, 0.4025f, 0.2746f, 0.182f, 0.1184f, 0.0767f, 0.0483f, 0.0306f, 0.0192f, 0.0120f, 0.00767f, 0.0048f, 0.00302f, 0.00185f, 0.0012f, 0.00078f }); }
    static float levelAt (float c) noexcept   // the loudness it was measured at
    {
        const float rms = at (c, { 0.4408f, 0.3664f, 0.3121f, 0.2845f, 0.2799f, 0.2935f, 0.3149f, 0.3428f, 0.3694f, 0.3924f, 0.4092f, 0.418f, 0.4215f, 0.417f, 0.4118f, 0.3995f, 0.384f });
        const float q = poleAt (c);
        return rms / std::sqrt (q / (2.0f - q) / 3.0f);
    }
    static float at (float c, const float (&t)[17]) noexcept
    {
        const float x = std::min (15.999f, std::max (0.0f, c * 16.0f / 127.0f));
        const int i = (int) x;
        return t[i] * std::pow (t[i + 1] / t[i], x - (float) i);
    }
    float last { -1.0f };
    void control (int v) override
    {
        if (p[0] == last && k[v] > 0.0f) return;
        last = p[0];
        k[v] = poleAt (p[0]);
        g[v] = levelAt (p[0]);
        if (fs < 95000.0)        // (the same colour and strength at another rate)
        {
            k[v] = 1.0f - std::pow (1.0f - k[v], (float) (96000.0 / fs));
            g[v] *= (float) std::sqrt (fs / 96000.0);
        }
    }
    void tick (int v, const float*, float* out) override
    {
        auto& q = s[v];
        q.r ^= q.r << 13; q.r ^= q.r >> 17; q.r ^= q.r << 5;
        q.y += k[v] * ((float) (std::int32_t) q.r * (1.0f / 2147483648.0f) - q.y);
        out[0] = p[1] < 0.5f ? 0.0f : clip4 (q.y * g[v]);
    }
};

struct OscMaster final : OscBase // [coarse, fine, kbt, tuning, pitch amount]: the pitch as a signal
{
    OscMaster() { pPitchAmt = 4; jPitchAmt = 1; }
    void tick (int v, const float* in, float* out) override
    {
        float note = s[v].base + 64.0f * in[0];
        if (has (1)) note += 64.0f * in[1] * expLevel (p[4]);
        out[0] = clip4 ((note - 64.0f) * (1.0f / 64.0f));
    }
};

//==============================================================================
// Filters
//==============================================================================
// Knob 60 is A4: 440 * 2^((knob - 60) / 12) Hz, so a knob is a note nine below its number
struct FilterBase : Core
{
    float key[kVoices], cut[kVoices], amt[kVoices];
    FilterBase() { std::fill (key, key + kVoices, 64.0f); std::fill (cut, cut + kVoices, 84.0f); std::fill (amt, amt + kVoices, 0.0f); }
    void noteOn (int v, float note, float, bool) override { key[v] = note; }
    // knobs: freq, pitch amount (127 = twice, 64 = as it comes), KBT (off, 25, 50, 75, 100 %)
    void control (int v) override
    {
        cut[v] = p[0] + 9.0f + (key[v] + bend - 64.0f) * 0.25f * std::floor (p[2] + 0.5f);
        amt[v] = 2.0f * knob01 (p[1]) * 64.0f;
    }
    // the cutoff as a note, with what comes in: jack 1 through the amount, jack 2 as it is
    float cutoff (int v, const float* in, bool second) const noexcept
    {
        return cut[v] + (has (1) ? in[1] * amt[v] : 0.0f) + (second ? 64.0f * in[2] : 0.0f);
    }
};

struct FltLP final : FilterBase   // [freq, pitch amount, kbt, on], mode: 6 .. 36 dB
{
    float z[kVoices][6];
    void reset (int v) override { std::fill (z[v], z[v] + 6, 0.0f); }
    void tick (int v, const float* in, float* out) override
    {
        if (p[3] < 0.5f) { out[0] = in[0]; return; }
        const float g = PitchTables::look (pitch->f, cutoff (v, in, false));
        float x = in[0];
        for (int i = 0; i <= std::min (5, mode); ++i) { z[v][i] += g * (x - z[v][i]); x = z[v][i]; }
        out[0] = x;
    }
};

struct FltHP final : FilterBase   // the same, turned over
{
    float x1[kVoices][6], y1[kVoices][6];
    void reset (int v) override { std::fill (x1[v], x1[v] + 6, 0.0f); std::fill (y1[v], y1[v] + 6, 0.0f); }
    void tick (int v, const float* in, float* out) override
    {
        if (p[3] < 0.5f) { out[0] = in[0]; return; }
        const float g = PitchTables::look (pitch->f, cutoff (v, in, false));
        float x = in[0];
        for (int i = 0; i <= std::min (5, mode); ++i)
        {
            const float y = (1.0f - 0.5f * g) * (x - x1[v][i]) + (1.0f - g) * y1[v][i];
            x1[v][i] = x; y1[v][i] = y; x = y;
        }
        out[0] = clip4 (x);
    }
};

// The state variable filter behind FltNordic, FltMulti and FltStatic. Its input is
// averaged over two samples; the outputs that need their top back get it through
// 1 / (1 + 0.9 z^-1). Damping d (1: none left over, 0: ringing for good).
struct Svf
{
    float x1 { 0 }, low { 0 }, low1 { 0 }, band { 0 }, band1 { 0 }, hpY { 0 }, brY { 0 };
    float lp { 0 }, bp { 0 }, hp { 0 }, br { 0 };
    void reset() { *this = {}; }
    void run (float in, float f, float damping) noexcept
    {
        const float x = 0.5f * (in + x1); x1 = in;
        const float n = 1.0f - 0.5f * f, q = 2.0f * damping * n;
        const float lowOld = low;
        low += f * band;
        const float h = x - low - q * band;
        band = clip4 (band + f * h);                 // (this is where it saturates: at the headroom)
        lp = 0.5f * (low + lowOld);
        bp = n * band;
        hpY = 2.0f * h - 0.9f * hpY;  hp = n * hpY;
        brY = 2.0f * (h + low) - 0.9f * brY;  br = brY;
    }
    static float keep (float res) noexcept { return 1.0f - 0.99f * res; }    // what the resonance knob leaves
};

struct FltNordic final : FilterBase  // [freq, pitch amount, kbt, GC, res, slope, on, FM amount, type, res amount]; in, pitch by amount, pitch, FM, res
{
    Svf a[kVoices], b[kVoices];
    void reset (int v) override { a[v].reset(); b[v].reset(); }
    static float pick (const Svf& s, int type) noexcept { return type == 0 ? s.lp : type == 1 ? s.bp : type == 2 ? s.hp : s.br; }
    void tick (int v, const float* in, float* out) override
    {
        if (p[6] < 0.5f) { out[0] = in[0]; return; }
        float f = PitchTables::look (pitch->f, cutoff (v, in, true));
        if (has (3)) f = std::min (1.2748f, std::abs (f + 2.0f * in[3] * knob01 (p[7])));   // FM Lin: straight onto the coefficient, folded at zero
        float r = knob01 (p[4]);
        if (has (4)) r = std::min (1.0f, std::max (0.0f, r + in[4] * knob01 (p[9])));
        const float s = Svf::keep (r);
        const int type = std::min (3, (int) (p[8] + 0.5f));
        const bool steep = p[5] >= 0.5f;
        const float d = type == 3 ? (1.0f - 0.5f * r) * (1.0f - 0.5f * r)
                                  : steep ? s * std::max (s, 0.70710678f) : s * s;
        a[v].run (p[3] >= 0.5f && type != 3 ? in[0] * s : in[0], f, d);       // (GC turns down what goes in, so a moving resonance does not click)
        float y = pick (a[v], type);
        if (steep && type != 3) { b[v].run (y, f, d); y = pick (b[v], type); }
        out[0] = clip4 (y);
    }
};

struct FltMulti final : FilterBase // [freq, pitch amount, kbt, GC, res, slope, on]; outs LP, BP, HP
{
    Svf a[kVoices];
    void reset (int v) override { a[v].reset(); }
    void tick (int v, const float* in, float* out) override
    {
        if (p[6] < 0.5f) { out[0] = out[1] = out[2] = in[0]; return; }
        const float s = Svf::keep (knob01 (p[4]));
        a[v].run (in[0], PitchTables::look (pitch->f, cutoff (v, in, true)), s * s);
        const float g = p[3] >= 0.5f ? s : 1.0f;
        const auto& q = a[v];
        // 6 dB: the neighbours joined - and the middle one is low minus high
        const bool six = p[5] < 0.5f;
        out[0] = clip4 (g * (six ? q.low + q.band : q.lp));
        out[1] = clip4 (g * (six ? q.lp - q.hp : q.bp));
        out[2] = clip4 (g * (six ? q.hp + q.bp : q.hp));
    }
};

struct FltStatic final : Core      // [freq, res, type, on, GC]
{
    Svf a[kVoices];
    void reset (int v) override { a[v].reset(); }
    void tick (int v, const float* in, float* out) override
    {
        if (p[3] < 0.5f) { out[0] = in[0]; return; }
        // (its damping goes all the way to nothing; FltNordic's keeps a hundredth)
        const float r = knob01 (p[1]), s = std::max (0.01f, 1.0f - r), f = PitchTables::look (pitch->f, p[0] + 9.0f);
        a[v].run (in[0], f, s * s);
        const int type = std::min (2, (int) (p[2] + 0.5f));
        const float y = type == 0 ? a[v].lp : type == 1 ? a[v].bp : a[v].hp * (1.0f - 0.5f * f - 0.25f * f * f);
        out[0] = clip4 (p[4] >= 0.5f ? y * s : y);
    }
};

struct FltClassic final : FilterBase  // [freq, pitch amount, kbt, res, slope, on]: four poles in a loop one sample late
{
    struct Voice { float x1 { 0 }, x2 { 0 }, y[4] { 0, 0, 0, 0 }; } q[kVoices];
    void reset (int v) override { q[v] = {}; }
    void tick (int v, const float* in, float* out) override
    {
        if (p[5] < 0.5f) { out[0] = in[0]; return; }
        auto& s = q[v];
        const float g = PitchTables::look (pitch->decay, cutoff (v, in, true));
        // what goes in, less the loop, rounded off by a cubic that is flat at the headroom
        const float d = clip4 (in[0] - (p[3] >= 127.0f ? 4.3237f : 4.2826f * p[3] * (1.0f / 128.0f)) * s.y[3]);
        const float x = d - d * d * d * (1.0f / 48.0f);
        // the shared smoothing in front, two zeros at -0.6 (sliding to -0.5 at the very top)
        const float z = g > 0.5f ? 0.6f - 0.26f * (g - 0.5f) : 0.6f;
        const float w = (x + 2.0f * z * s.x1 + z * z * s.x2) * (1.0f / 2.56f);
        s.x2 = s.x1; s.x1 = x;
        s.y[0] += g * (w - s.y[0]);
        for (int i = 1; i < 4; ++i) s.y[i] += g * (s.y[i - 1] - s.y[i]);
        out[0] = clip4 (s.y[1 + std::min (2, (int) (p[4] + 0.5f))]);
    }
};

//==============================================================================
// Shapers: pure curves
//==============================================================================
struct Shaper final : Core
{
    enum Kind { Clip, Saturate, Exp, Wrap, Static, Rect } const kind;
    explicit Shaper (Kind k) : kind (k) {}
    void tick (int, const float* in, float* out) override
    {
        const float x = in[0], m = std::min (std::abs (x), 1.0f), over = std::abs (x) - m, sign = x < 0.0f ? -1.0f : 1.0f;
        auto amount = [&] (int knobIx, int modIx) { float a = knob01 (p[knobIx]); if (has (1)) a += in[1] * knob01 (p[modIx]); return std::min (1.0f, std::max (0.0f, a)); };
        float y = x;
        switch (kind)
        {
            case Clip:                                               // [mod amount, level, symmetric, on]
                if (p[3] >= 0.5f)
                {
                    const float lim = std::max (0.03125f, 1.0f - amount (1, 0));
                    y = std::min (lim, p[2] >= 0.5f ? std::max (-lim, x) : x);
                }
                break;
            case Saturate:                                           // [amount, mod amount, on, curve]
                if (p[2] >= 0.5f)
                {
                    const float a = amount (0, 1), u = 1.0f - m;
                    float t = u * u * u;
                    for (int i = 0; i < (int) (p[3] + 0.5f); ++i) t *= u * u;
                    y = sign * ((1.0f - a) * m + a * (1.0f - t) + over * (1.0f - a));
                }
                break;
            case Exp:                                                // [amount, mod amount, on, curve]
                if (p[2] >= 0.5f)
                {
                    const float a = amount (0, 1), u = std::min (std::abs (x), 4.0f);
                    float t = u * u;
                    for (int i = 0; i < (int) (p[3] + 0.5f); ++i) t *= u;
                    y = sign * ((1.0f - a) * u + a * t);
                }
                break;
            case Wrap:                                               // [mod amount, amount, on]
                if (p[2] >= 0.5f)
                {
                    const float g = std::max (1.0f, 0.25f + 0.124045f * std::min (127.0f, std::max (0.0f, p[1] + (has (1) ? in[1] * knob01 (p[0]) * 129.0f : 0.0f))));
                    float u = x * g * 0.25f + 0.25f;
                    u -= std::floor (u);
                    y = 1.0f - 4.0f * std::abs (u - 0.5f);
                }
                break;
            case Static:                                             // [curve, on]
                if (p[1] >= 0.5f)
                    switch ((int) (p[0] + 0.5f))
                    {
                        case 0:  y = sign * (1.0f - (1.0f - m) * (1.0f - m) * (1.0f - m)); break;
                        case 1:  y = sign * (1.0f - (1.0f - m) * (1.0f - m)); break;
                        case 2:  y = x * std::abs (x); break;
                        default: y = x * x * x; break;
                    }
                break;
            case Rect:                                               // [kind, on]
                if (p[1] >= 0.5f)
                    switch ((int) (p[0] + 0.5f))
                    {
                        case 0:  y = std::max (0.0f, x); break;
                        case 1:  y = std::min (0.0f, x); break;
                        case 2:  y = std::abs (x); break;
                        default: y = -std::abs (x); break;
                    }
                break;
        }
        out[0] = clip4 (y);
    }
};

//==============================================================================
// Envelopes
//==============================================================================
// how an envelope or an LFO leaves: Pos, PosInv, Neg, NegInv, Bip, BipInv
inline float envPolarity (float e, int kind) noexcept
{
    switch (kind) { case 0: return e; case 1: return 1.0f - e; case 2: return e - 1.0f; case 3: return -e; case 4: return e - 0.5f; default: return 0.5f - e; }
}

struct EnvStage
{
    // attack: shape 0 log, 1 linear, 2 exp, 3 linear. The curved ones are 16^t, one way or the other
    // (rise: that curve's factor for one step, riseOf)
    static float riseOf (float step, int shape) noexcept
    {
        return shape == 0 ? (float) -std::expm1 (-2.7725887222397811 * (double) step) : shape == 2 ? (float) std::expm1 (2.7725887222397811 * (double) step) : step;
    }
    static float attack (float y, float rise, int shape) noexcept
    {
        if (shape == 0) return y + (16.0f / 15.0f - y) * rise;
        if (shape == 2) return y + (y + 1.0f / 15.0f) * rise;
        return y + rise;
    }
    // the same curve by the time that has passed, 0 .. 1
    static float part (float t, int shape) noexcept { return shape == 0 ? (16.0f / 15.0f) * (1.0f - std::exp2 (-4.0f * t)) : shape == 2 ? (std::exp2 (4.0f * t) - 1.0f) * (1.0f / 15.0f) : t; }
    // decay and release: down to a hundredth in the knob's time, or a straight line (shape 3)
    static float dropOf (float step, int shape) noexcept { return shape == 3 ? step : (float) -std::expm1 (-4.6051701859880914 * (double) step); }
    static float fall (float y, float to, float drop, int shape) noexcept
    {
        if (shape == 3) return std::max (to, y - drop);
        const float n = y - (y - to) * drop;
        return std::abs (n - to) < 1.0e-5f ? to : n;
    }
};

struct Env final : Core
{
    // ADSR [shape, A, D, S, R, polarity, KB, reset]; D [D, polarity]; H [H, polarity]; AHD [shape, A, H, reset, D, polarity, KB]
    enum Kind { ADSR, D, H, AHD } const kind;
    explicit Env (Kind k) : kind (k) {}
    enum Stage { Idle, Attack, Hold, Decay, Release };
    struct Voice { float y { 0 }, held { 0 }, from { 0 }; Stage stage { Idle }; bool key { false }, gate { false }; } s[kVoices];
    int jIn() const { return kind == ADSR ? 0 : 2; }
    int jGate() const { return kind == ADSR ? 1 : 0; }
    int jAm() const { return kind == ADSR ? 2 : 1; }
    std::uint32_t shuts() const override { return 1u << jIn(); }
    int shutTo (int v) const override { return s[v].y <= 1.0e-5f && (s[v].stage == Idle || s[v].stage == Release || (s[v].stage == Decay && kind != ADSR)) ? jIn() : -1; }
    bool opens (int, const float* const* in, int n) const override { return has (jGate()) && anyAbove (in[jGate()], n, 0.0f); }
    void reset (int v) override { s[v] = {}; }
    void noteOn (int v, float, float, bool) override { s[v].key = true; if (kbd()) start (s[v]); }
    void noteOff (int v) override { s[v].key = false; }
    bool kbd() const { return kind == ADSR ? p[6] >= 0.5f : kind == AHD ? p[6] >= 0.5f : ! has (0); }   // (D and H have no KB button: played by the key while nothing is patched)
    float level (int v) const override { return s[v].y; }
    float tailSeconds() const override { return 0.001f * (kind == ADSR ? envMillis (p[4]) : kind == D || kind == H ? envMillis (p[0]) : envMillis (p[1]) + envMillis (p[2]) + envMillis (p[4])); }
    void start (Voice& q) const
    {
        const bool fromZero = kind == ADSR ? p[7] >= 0.5f : kind == AHD ? p[3] >= 0.5f : true;
        if (fromZero) q.y = 0.0f;
        q.held = 0.0f;
        q.from = q.y;
        q.stage = kind == D ? Decay : kind == H ? Hold : Attack;
        if (kind == D || kind == H) q.y = 1.0f;
    }
    float stepFor (float knob) const noexcept { return (float) (1000.0 / (fs * (double) envMillis (knob))); }
    float stepsOf[kVoices][4] {};
    void control (int v) override
    {
        auto* steps = stepsOf[v];
        if (kind == ADSR)     { steps[0] = stepFor (p[1]); steps[1] = stepFor (p[2]); steps[2] = stepFor (p[4]); }
        else if (kind == AHD) { steps[0] = stepFor (p[1]); steps[3] = stepFor (p[2]); steps[1] = stepFor (p[4]); }
        else                  { steps[1] = steps[3] = stepFor (p[0]); }
        const int shape = kind == ADSR || kind == AHD ? (int) (p[0] + 0.5f) : 0;
        if (kind != AHD) steps[0] = EnvStage::riseOf (steps[0], shape);
        steps[1] = EnvStage::dropOf (steps[1], shape);
        steps[2] = EnvStage::dropOf (steps[2], shape);
    }
    void tick (int v, const float* in, float* out) override
    {
        auto& q = s[v];
        const auto* steps = stepsOf[v];
        const bool gate = has (jGate()) && in[jGate()] > 0.0f;
        if (gate && ! q.gate) start (q);
        q.gate = gate;
        const bool open = gate || (kbd() && q.key);
        const int shape = kind == ADSR || kind == AHD ? (int) (p[0] + 0.5f) : 0;
        if (kind == ADSR && ! open && q.stage != Idle && q.stage != Release) q.stage = Release;
        switch (q.stage)
        {
            case Idle: q.y = 0.0f; break;
            case Attack:
                if (kind == AHD)         // (this one takes its whole time from wherever it starts, the ADSR is there sooner)
                {
                    if ((q.held += steps[0]) >= 1.0f) q.y = 1.0f; else q.y = q.from + (1.0f - q.from) * EnvStage::part (q.held, shape);
                }
                else q.y = EnvStage::attack (q.y, steps[0], shape);
                if (q.y >= 1.0f) { q.y = 1.0f; q.held = 0.0f; q.stage = kind == AHD ? Hold : Decay; }
                break;
            case Hold:
                q.y = 1.0f;
                if ((q.held += steps[3]) >= 1.0f) { q.stage = kind == H ? Idle : Decay; if (kind == H) q.y = 0.0f; }
                break;
            case Decay:
            {
                const float to = kind == ADSR ? knob01 (p[3]) : 0.0f;
                q.y = q.y < to ? to : EnvStage::fall (q.y, to, steps[1], shape);
                if (kind != ADSR && q.y <= 0.0f) q.stage = Idle;
                break;
            }
            case Release:
                q.y = EnvStage::fall (q.y, 0.0f, steps[2], shape);
                if (q.y <= 0.0f) q.stage = Idle;
                break;
        }
        const float e = has (jAm()) ? q.y * in[jAm()] : q.y;
        const int polarity = (int) (p[kind == ADSR || kind == AHD ? 5 : 1] + 0.5f);
        out[0] = envPolarity (e, kind == ADSR ? polarity : std::min (3, polarity));
        out[1] = clip4 (in[jIn()] * e);
    }
};

//==============================================================================
// LFOs. Hi: a note (knob 0 is 0.26 Hz, 127 392 Hz); Lo: a sixteenth of it; Sub: steps of
// 1 / 699 Hz; BPM: 24 .. 214
//==============================================================================
struct Lfo final : Core
{
    const bool isC;     // A: [rate, poly, kbt (steps of 25 %), rate amount, wave, on, polarity, range]; C: [rate, poly, polarity, range, on], wave: mode
    explicit Lfo (bool c) : isC (c) {}
    struct Voice { double phase { 0 }; float a { 0 }, b { 0 }, note { 64.0f }; std::uint32_t seed { 1 }; } s[kVoices];
    void prepare (double rate) override
    {
        Core::prepare (rate);
        for (int v = 0; v < kVoices; ++v) { s[v].seed = seed * 40503u + 7919u * (std::uint32_t) (v + 1); s[v].a = next (s[v]); s[v].b = next (s[v]); }
    }
    void reset (int v) override { if (p[1] < 0.5f) s[v].phase = 0.0; }      // (its row of chances goes on from note to note)
    // Poly starts with its key; Mono is one LFO for all, so a new voice joins where the others are
    int lately { -1 };
    void noteOn (int v, float note, float, bool legato) override
    {
        s[v].note = note;
        if (p[1] < 0.5f) { if (! legato) s[v].phase = 0.0; }
        else if (lately >= 0 && lately != v) { const auto& l = s[lately]; s[v].phase = l.phase; s[v].a = l.a; s[v].b = l.b; s[v].seed = l.seed; }
    }
    static float next (Voice& q) noexcept { q.seed = q.seed * 1664525u + 1013904223u; return (float) (std::int32_t) q.seed * (1.0f / 2147483648.0f); }
    static double rate (float v, int range) noexcept
    {
        switch (range)
        {
            case 0:  return ((double) v + 1.0) / 699.05;
            case 1:  return 440.0 / 16.0 * std::exp2 (((double) v - 129.0) / 12.0);
            case 2:  return 440.0 * std::exp2 (((double) v - 129.0) / 12.0);
            default: return (v <= 32.0f ? 24.0 + 2.0 * v : v <= 96.0f ? 56.0 + v : 152.0 + 2.0 * (v - 96.0)) / 60.0;
        }
    }
    double base[kVoices] {};
    void control (int v) override
    {
        base[v] = rate (p[0], (int) (p[isC ? 3 : 7] + 0.5f));
        if (! isC) base[v] *= std::exp2 ((double) ((s[v].note - 64.0f) * 0.25f * std::floor (p[2] + 0.5f)) / 12.0);
    }
    void tick (int v, const float* in, float* out) override
    {
        auto& q = s[v];
        lately = v;
        float semis = has (0) ? 64.0f * in[0] : 0.0f;
        if (! isC && has (1)) semis += 64.0f * in[1] * expLevel (p[3]);
        q.phase += (semis != 0.0f ? base[v] * std::exp2 ((double) semis / 12.0) : base[v]) / fs;
        if (q.phase >= 1.0) { q.phase -= std::floor (q.phase); q.a = q.b; q.b = 0.5f * q.b + 0.5f * next (q); }   // (half the last value, half chance)
        const float ph = (float) q.phase;
        float y = 0.0f;
        switch (isC ? mode : (int) (p[4] + 0.5f))
        {
            case 0:  y = OscShape::sinTurn (ph); break;
            case 1:  y = ph < 0.25f ? 4.0f * ph : ph < 0.75f ? 2.0f - 4.0f * ph : 4.0f * ph - 4.0f; break;
            case 2:  y = 1.0f - 2.0f * ph; break;
            case 3:  y = ph < 0.5f ? 1.0f : -1.0f; break;
            case 4:  y = q.b; break;
            default: { const float t = std::max (0.0f, 1.0f - ph / 0.27f); y = q.b + (q.a - q.b) * std::pow (t, 2.2f); break; }   // (glides there in the first quarter)
        }
        if (p[isC ? 4 : 5] < 0.5f) { out[0] = 0.0f; return; }
        switch ((int) (p[isC ? 2 : 6] + 0.5f))
        {
            case 0:  y = 0.5f + 0.5f * y; break;
            case 1:  y = 0.5f - 0.5f * y; break;
            case 2:  y = 0.5f * y - 0.5f; break;
            case 3:  y = -0.5f - 0.5f * y; break;
            case 4:  break;
            default: y = -y; break;
        }
        out[0] = y;
    }
};

//==============================================================================
// Mixers and levels
//==============================================================================
inline float levelLaw (float v, float kind) noexcept { return kind >= 0.5f && kind < 1.5f ? knob01 (v) : expLevel (v); }   // Exp, Lin, dB

struct Mixer final : Core
{
    enum Kind { M1_1A, M1_1S, M2_1A, M2_1B, M4_1A, M4_1B, M4_1C, M8_1A, M8_1B, Pan, XFade } const kind;
    explicit Mixer (Kind k) : kind (k) {}
    float gainsOf[kVoices][8] {};
    void control (int v) override
    {
        auto* g = gainsOf[v];
        switch (kind)
        {
            case M1_1A: case M1_1S: g[0] = p[1] >= 0.5f ? levelLaw (p[0], p[2]) : 0.0f; break;
            case M2_1A: for (int i = 0; i < 2; ++i) g[i] = p[2 * i + 1] >= 0.5f ? levelLaw (p[2 * i], p[4]) : 0.0f; break;
            case M2_1B: for (int i = 0; i < 2; ++i) g[i] = levelLaw (p[2 * i + 1], p[4]) * (p[2 * i] >= 0.5f ? -1.0f : 1.0f); break;
            case M4_1B: for (int i = 0; i < 4; ++i) g[i] = levelLaw (p[i], p[4]); break;
            case M4_1C: for (int i = 0; i < 4; ++i) g[i] = p[4 + i] >= 0.5f ? levelLaw (p[i], p[9]) * (p[8] >= 0.5f ? 0.5f : 1.0f) : 0.0f; break;
            case M8_1B: for (int i = 0; i < 8; ++i) g[i] = levelLaw (p[i], p[8]) * (p[9] >= 0.5f ? 0.5f : 1.0f); break;
            default: break;
        }
    }
    void tick (int v, const float* in, float* out) override
    {
        const auto* g = gainsOf[v];
        auto sum = [&] (int n) { float y = 0.0f; for (int i = 0; i < n; ++i) y += in[i] * g[i]; return y; };
        switch (kind)
        {
            case M1_1A: out[0] = clip4 (in[0] * g[0] + in[1]); break;
            case M1_1S: out[0] = clip4 (in[0] * g[0] + in[2]); out[1] = clip4 (in[1] * g[0] + in[3]); break;
            case M2_1A: case M2_1B: out[0] = clip4 (sum (2) + in[2]); break;
            case M4_1A: out[0] = clip4 (in[0] + in[1] + in[2] + in[3]); break;
            case M4_1B: case M4_1C: out[0] = clip4 (sum (4) + in[4]); break;
            case M8_1A: { float y = 0.0f; for (int i = 0; i < 8; ++i) y += in[i]; out[0] = clip4 (p[0] >= 0.5f ? 0.5f * y : y); break; }
            case M8_1B: out[0] = clip4 (sum (8) + in[8]); break;
            case Pan:                                    // [mod amount, position, law]
            {
                const float r = place (in[1], 1);
                const bool lin = p[2] >= 0.5f;
                out[0] = clip4 (in[0] * (lin ? 1.0f - r : 1.0f - r * r));
                out[1] = clip4 (in[0] * (lin ? r : 1.0f - (1.0f - r) * (1.0f - r)));
                break;
            }
            case XFade:                                  // [mod amount, position, law]; in 1, in 2, mod
            {
                const float r = place (in[2], 2);
                const bool lin = p[2] >= 0.5f;
                out[0] = clip4 (in[0] * (lin ? 1.0f - r : 1.0f - r * r) + in[1] * (lin ? r : 1.0f - (1.0f - r) * (1.0f - r)));
                break;
            }
        }
    }
    float place (float mod, int jack) const noexcept { return std::min (1.0f, std::max (0.0f, knob01 (p[1]) + (has (jack) ? mod * knob01 (p[0]) : 0.0f))); }
};

struct Level final : Core
{
    enum Kind { Constant, Add, Amp, Mult, Conv, Mod, ModAmt, MinMax } const kind;
    explicit Level (Kind k) : kind (k) {}
    static float ampGain (float v) noexcept     // 0 .. 1 up to 64, 4 at 127; four straight pieces in dB (the lowest in level)
    {
        if (v <= 24.0f) return v / 96.0f;
        if (v <= 64.0f) return std::exp2 ((v - 64.0f) / 20.0f);
        if (v <= 96.0f) return std::exp2 ((v - 64.0f) / 32.0f);
        return std::exp2 (1.0f + (v - 96.0f) / 31.0f);
    }
    float gainOf[kVoices] {}, by[kVoices][2] {};
    std::uint32_t shuts() const override { return kind == Mult ? 3u : 0u; }
    int shutTo (int v) const override { return kind != Mult ? -1 : std::abs (by[v][1]) < 1.0e-6f ? 0 : std::abs (by[v][0]) < 1.0e-6f ? 1 : -1; }
    bool opens (int v, const float* const* in, int n) const override { return ! allNear (in[std::abs (by[v][1]) < 1.0e-6f ? 1 : 0], n); }
    void reset (int v) override { by[v][0] = by[v][1] = 1.0f; }
    void control (int v) override { if (kind == Amp) gainOf[v] = ampGain (p[0]); }
    void tick (int v, const float* in, float* out) override
    {
        switch (kind)
        {
            case Constant: out[0] = p[1] >= 0.5f ? knob01 (p[0]) : bipolar (p[0]); break;                       // [value, unipolar]
            case Add:      out[0] = clip4 (in[0] + (p[1] >= 0.5f ? knob01 (p[0]) : bipolar (p[0]))); break;     // [value, unipolar]
            case Amp:      out[0] = clip4 (in[0] * gainOf[v]); break;                                           // [gain, readout]
            case Mult:     out[0] = clip4 (in[0] * in[1]); by[v][0] = in[0]; by[v][1] = in[1]; break;
            case Conv:                                                                                          // [out, in]
            {
                const int from = (int) (p[1] + 0.5f), to = (int) (p[0] + 0.5f);
                const float u = from == 0 ? 0.5f * (in[0] + 1.0f) : from == 1 ? in[0] : in[0] + 1.0f;
                out[0] = clip4 (to == 0 ? u : to == 1 ? 1.0f - u : to == 2 ? u - 1.0f : to == 3 ? -u : to == 4 ? 2.0f * u - 1.0f : 1.0f - 2.0f * u);
                break;
            }
            case Mod:                                    // [depth amount, depth]: through, amplitude, ring; in, mod, depth
            {
                const float d = std::min (1.0f, std::max (0.0f, knob01 (p[1]) + (has (2) ? in[2] * knob01 (p[0]) : 0.0f)));
                out[0] = clip4 (in[0] * (1.0f - d + d * in[1]));
                break;
            }
            case ModAmt:                                 // [depth, on, law, inverted]: in 1 times in 2
            {
                const float a = p[1] >= 0.5f ? levelLaw (p[0], p[2]) : 0.0f;
                out[0] = clip4 (p[3] >= 0.5f ? in[0] * (1.0f - a + a * in[1]) : in[0] * in[1] * a);
                break;
            }
            case MinMax:   out[0] = std::min (in[0], in[1]); out[1] = std::max (in[0], in[1]); break;
        }
    }
};

struct TwoOut final : Core   // [bus, on, pad]: the patch's way out, stopped at the headroom. Its left side twice (once for the stereo cable, once for
{                            // a Nordic one), then the right
    void tick (int, const float* in, float* out) override
    {
        const float g = p[1] < 0.5f ? 0.0f : p[2] >= 0.5f ? 2.0f : 1.0f;
        out[0] = out[1] = clip4 (in[0] * g); out[2] = clip4 (in[1] * g);
    }
};

struct FxIn final : Core     // [bus, on, pad]: where the voices meet
{
    void tick (int, const float* in, float* out) override
    {
        const float g = p[1] < 0.5f ? 0.0f : p[2] < 0.5f ? 2.0f : p[2] < 1.5f ? 1.0f : p[2] < 2.5f ? 0.5f : 0.25f;
        out[0] = clip4 (in[0] * g); out[1] = clip4 (in[1] * g);
    }
};

struct Device final : Core
{
    float now[7] {};
    void controls (const float* c) override { std::copy (c, c + 7, now); }
    void tick (int, const float*, float* out) override { std::copy (now, now + 7, out); }
};

// by the original's module number (nullptr: not made yet)
std::unique_ptr<Core> create (int type);

} // namespace nordic
