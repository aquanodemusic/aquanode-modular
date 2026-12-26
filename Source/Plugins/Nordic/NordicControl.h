#pragma once
#include <atomic>
//==============================================================================
// Nordic, the second round: what steers - logic, switches, sequencers, random, notes,
// the keyboard, clocks, the other LFOs and envelopes, followers, the last mixers.
// Measured with constants and clocks (Tools/NordicRemakes). A logic signal is high
// above 0 going in, and 0 or 1 coming out.
//==============================================================================
#include "NordicSources.h"

namespace nordic
{
inline float logic (bool b) noexcept { return b ? 1.0f : 0.0f; }
inline int step (float v, int most) noexcept { return std::min (most, std::max (0, (int) (v + 0.5f))); }

//==============================================================================
struct Logic final : Core
{
    enum Kind { Gate, Invert, FlipFlop, ClkDiv, Pulse, Delay, Count8, CountBin, ToBits, FromBits, CompLev, CompSig } const kind;
    explicit Logic (Kind k) : kind (k) {}
    struct Voice { Edge a, b; int n { 0 }; bool q { false }, out { false }, was { false }; double left { 0 }; bool target { false }; } s[kVoices];
    void reset (int v) override { s[v] = {}; }
    static bool gate (int kind, bool a, bool b) noexcept { switch (kind) { case 0: return a && b; case 1: return ! (a && b); case 2: return a || b; case 3: return ! (a || b); case 4: return a != b; default: return a == b; } }
    // Pulse and Delay: 0.104 ms .. 1 s, ten and a hundred times that in the other ranges
    double timeOf (const float* in) const noexcept
    {
        const double k = std::min (127.0, std::max (0.0, (double) p[0] + (has (1) ? 128.0 * (double) (in[1] * knob01 (p[1])) : 0.0)));
        return 0.000104 * std::pow (10.0, step (p[2], 2) + k * (0.03013 + 1.0e-5 * k)) * fs;
    }
    void tick (int v, const float* in, float* out) override
    {
        auto& q = s[v];
        switch (kind)
        {
            case Gate:
                out[0] = logic (gate (mode, in[0] > 0.0f, in[1] > 0.0f));
                out[1] = logic (gate (step (p[0], 5), in[2] > 0.0f, in[3] > 0.0f));
                break;
            case Invert: out[0] = logic (in[0] <= 0.0f); out[1] = logic (in[1] <= 0.0f); break;
            case FlipFlop:                       // clock, D (or set), reset; out not Q, Q
            {
                const bool clock = q.a.rose (in[0]), set = q.b.rose (in[1]);
                if (in[2] > 0.0f) q.q = false;
                else if (mode == 0) { if (clock) q.q = in[1] > 0.0f; }
                else if (set || in[1] > 0.0f) q.q = true;
                else if (clock) q.q = ! q.q;
                out[0] = logic (! q.q); out[1] = logic (q.q);
                break;
            }
            case ClkDiv:                         // clock, reset (at once); mode: every n-th pulse, or a square as long as n of them
            {
                const int n = step (p[0], 127) + 1;
                if (q.b.rose (in[1])) { q.n = 0; q.out = q.q = false; }
                const bool high = in[0] > 0.0f, rose = high && ! q.was, turned = high != q.was;
                q.was = high;
                if (mode == 0)
                {
                    if (rose) { q.q = q.n == 0; q.n = (q.n + 1) % n; }
                    out[0] = logic (high && q.q);
                    break;
                }
                if (turned) { if (q.n == 0) q.out = ! q.out; q.n = (q.n + 1) % n; }      // (it counts both edges, half clocks)
                out[0] = logic (q.out);
                break;
            }
            case Pulse:                          // [time, mod, range], mode: on the rising or the falling edge
            {
                const bool high = in[0] > 0.0f, go = mode == 0 ? high && ! q.was : ! high && q.was;
                q.was = high;
                if (go) q.left = timeOf (in);
                out[0] = logic (q.left > 0.0);
                if (q.left > 0.0) q.left -= 1.0;
                break;
            }
            case Delay:                          // mode: the rising edge late, the falling one, both
            {
                const bool high = in[0] > 0.0f;
                if (high != q.was)
                {
                    q.was = high;
                    const bool late = mode == 2 || (high ? mode == 0 : mode == 1);
                    if (late) { q.left = timeOf (in); q.target = high; }
                    else { q.q = high; q.left = 0.0; }
                }
                if (q.left > 0.0 && (q.left -= 1.0) <= 0.0) q.q = q.target;
                out[0] = logic (q.q);
                break;
            }
            case Count8: case CountBin:          // clock, reset (as long as it is high)
            {
                const bool clock = q.a.rose (in[0]);
                if (in[1] > 0.0f) q.n = 0;
                else if (clock) q.n = (q.n + 1) & (kind == Count8 ? 7 : 255);
                for (int i = 0; i < 8; ++i) out[i] = logic (kind == Count8 ? q.n == i : ((q.n >> i) & 1) != 0);
                break;
            }
            case ToBits:                         // eight bits, two's complement, half a unit each
            {
                const int n = std::min (127, std::max (-128, (int) std::floor (in[0] * 128.0f + 0.01f))) & 255;
                for (int i = 0; i < 8; ++i) out[i] = logic (((n >> i) & 1) != 0);
                break;
            }
            case FromBits:
            {
                int n = 0;
                for (int i = 0; i < 8; ++i) if (in[i] > 0.0f) n += i == 7 ? -128 : 1 << i;
                out[0] = (float) n * (1.0f / 128.0f);
                break;
            }
            case CompLev: out[0] = logic (in[0] >= bipolar (p[0]) - 1.0e-6f); break;
            case CompSig: out[0] = logic (in[0] >= in[1]); break;
        }
    }
};

//==============================================================================
// Switches. Their Ctrl output counts in sixteenths, as the multiplexers' Ctrl inputs do
//==============================================================================
struct Switch final : Core
{
    enum Kind { OnOff, Two1, Four1, Eight1, One2, One4, One8, Val21, Val12, Window, Mux81, Mux18, Mux81X, SampleHold, TrackHold } const kind;
    explicit Switch (Kind k) : kind (k) {}
    float held[kVoices] {};
    Edge clock[kVoices];
    void reset (int v) override { held[v] = 0.0f; clock[v] = {}; }
    void tick (int v, const float* in, float* out) override
    {
        auto one = [&] (int n) { const int k = step (p[0], n - 1); out[0] = in[k]; out[1] = (float) k * 0.0625f; };
        auto spread = [&] (int n) { const int k = step (p[0], n - 1); for (int i = 0; i < n; ++i) out[i] = i == k ? in[0] : 0.0f; out[n] = (float) k * 0.0625f; };
        switch (kind)
        {
            case OnOff: { const bool on = p[0] >= 0.5f; out[0] = on ? (has (0) ? in[0] : 1.0f) : 0.0f; out[1] = on ? 0.0625f : 0.0f; break; }
            case Two1: one (2); break;
            case Four1: one (4); break;
            case Eight1: one (8); break;
            case One2: { const bool two = p[0] >= 0.5f; out[0] = two ? in[0] : 0.0f; out[1] = two ? 0.0f : in[0]; out[2] = two ? 0.0625f : 0.0f; break; }   // out 2, out 1, ctrl
            case One4: spread (4); break;
            case One8: spread (8); break;
            // (closed at its value only, half a unit to either side - not from there up, as its manual has it)
            case Val21: out[0] = in[std::abs (in[2] * 64.0f - valueOf()) <= 0.51f ? 1 : 0]; break;
            case Val12: { const bool on = std::abs (in[1] * 64.0f - valueOf()) <= 0.51f; out[0] = on ? in[0] : 0.0f; out[1] = on ? 0.0f : in[0]; break; }
            case Window: { const float c = in[1] * 128.0f; const bool on = c >= p[0] - 0.01f && c <= p[1] + 0.01f; out[0] = on ? in[0] : 0.0f; out[1] = logic (on); break; }
            case Mux81: out[0] = in[std::min (7, std::max (0, (int) std::floor (in[8] * 16.0f + 1.0e-4f)))]; break;
            case Mux18: { const int k = std::min (7, std::max (0, (int) std::floor (in[1] * 16.0f + 1.0e-4f))); for (int i = 0; i < 8; ++i) out[i] = i == k ? in[0] : 0.0f; break; }
            case Mux81X:
            {
                const float at = std::max (0.0f, in[8]) * 7.0f + 0.047f, slope = 1.0f + 16.0f * (1.0f - p[0] * (1.0f / 128.0f));
                float y = 0.0f;
                for (int i = 0; i < 8; ++i) y += in[i] * std::min (1.0f, std::max (0.0f, 0.5f + (0.5f - std::abs (std::min (at, 7.0f) - (float) i)) * slope));
                out[0] = clip4 (y);
                break;
            }
            case SampleHold: if (clock[v].rose (in[1])) held[v] = in[0]; out[0] = held[v]; break;
            case TrackHold: if (in[1] > 0.0f) held[v] = in[0]; out[0] = held[v]; break;
        }
    }
    float valueOf() const noexcept { return p[0] >= 62.5f ? 64.0f : p[0]; }
};

struct ShiftReg final : Core     // eight steps back: in, clock; DlyClock: [steps]
{
    const bool one;
    explicit ShiftReg (bool single) : one (single) {}
    float z[kVoices][128] {};
    int at[kVoices] {};
    Edge clock[kVoices];
    void reset (int v) override { std::fill (z[v], z[v] + 128, 0.0f); at[v] = 0; clock[v] = {}; }
    void tick (int v, const float* in, float* out) override
    {
        if (clock[v].rose (in[1])) { at[v] = (at[v] + 1) & 127; z[v][at[v]] = in[0]; }
        if (one) { out[0] = z[v][(at[v] - step (p[0], 127)) & 127]; return; }
        for (int i = 0; i < 8; ++i) out[i] = z[v][(at[v] - i) & 127];
    }
};

//==============================================================================
struct Sequencer final : Core    // 16 steps
{
    enum Kind { Event, Val, Lev, Note, Ctr } const kind;
    explicit Sequencer (Kind k) : kind (k) {}
    struct Voice { Edge clock, rst, loop, park; int at { 0 }; bool armed { false }, parked { false }, link { false }, first { true }; } s[kVoices];
    float rec[16] {}, knob[16] {};
    std::uint32_t recorded { 0 };
    void reset (int v) override { s[v] = {}; }
    int position() const override { return kind != Ctr && s[0].parked ? -1 : s[0].at; }
    void control (int) override
    {
        if (kind != Note || recorded == 0) return;
        for (int i = 0; i < 16; ++i) if (p[i] != knob[i]) recorded &= ~(1u << i);       // (a step turned by hand is the knob's again)
    }
    float value (int i) const noexcept
    {
        if (kind == Note && ((recorded >> i) & 1u) != 0) return rec[i];
        const bool uni = kind == Ctr ? p[33] >= 0.5f : kind == Note ? false : p[34] >= 0.5f;
        return uni ? knob01 (p[i]) : bipolar (p[i]);
    }
    void tick (int v, const float* in, float* out) override
    {
        if (kind == Ctr)                 // no clock: a signal says which step. ctrl, values in, triggers in
        {
            const float c = std::min (15.999f, std::max (0.0f, in[0] * 16.0f));
            const int i = (int) c, next = (i + 1) & 15;
            s[v].at = i;
            static constexpr float widths[4] = { 0.0f, 0.25f, 0.5f, 1.0f };
            const float w = widths[step (p[34], 3)], m = w <= 0.0f ? 0.0f : std::max (0.0f, (c - (float) i - (1.0f - w)) / w);
            const bool off = in[0] * 16.0f >= 17.0f || in[0] < -1.0e-3f;
            out[0] = clip4 (in[1] + (off ? 0.0f : value (i) + m * (value (next) - value (i))));
            const bool on = ! off && p[16 + i] >= 0.5f;
            out[1] = logic (in[2] > 0.0f || (on && p[32] >= 0.5f));       // (set to Trigger its row stays silent: there is no clock to copy. Kept)
            return;
        }
        auto& q = s[v];
        const int last = step (p[33], 15);
        const bool loops = p[32] >= 0.5f, clock = q.clock.rose (in[0]);
        if (q.first) { q.first = false; q.parked = ! loops; q.link = ! loops; }     // (a single run waits to be started)
        if (q.rst.rose (in[1]) || q.loop.rose (in[2])) q.armed = true;               // both wait for the next clock
        if (q.park.rose (in[3])) q.parked = true;
        if (loops) q.link = false;
        const bool waiting = q.armed;                                                // (Link says so to the next sequencer, too)
        if (clock)
        {
            if (q.armed) { q.armed = q.parked = q.link = false; q.at = 0; }
            else if (! q.parked)
            {
                if (q.at >= last) { q.link = true; if (loops) q.at = 0; else q.parked = true; }
                else ++q.at;
            }
        }
        out[0] = logic (q.link || waiting);
        const bool high = in[0] > 0.0f;
        auto row = [&] (int first, int gate) { return ! q.parked && p[first + q.at] >= 0.5f && (p[gate] >= 0.5f || high); };
        if (kind == Event)
        {
            out[1] = logic (in[4] > 0.0f || row (0, 34));
            out[2] = logic (in[5] > 0.0f || row (16, 35));
            return;
        }
        float y = q.parked ? 0.0f : value (q.at);
        if (kind == Note && in[7] > 0.0f)       // recording: what comes in is heard, and kept in semitones at each clock
        {
            if (clock) { rec[q.at] = std::round (in[6] * 64.0f) * (1.0f / 64.0f); knob[q.at] = p[q.at]; recorded |= 1u << q.at; }
            y = in[6];
        }
        out[1] = clip4 (in[4] + y);
        out[2] = logic (in[5] > 0.0f || row (16, kind == Note ? 34 : 35));
    }
};

//==============================================================================
struct Quantiser final : Core
{
    enum Kind { Notes, Keys, Partials, Scale } const kind;
    explicit Quantiser (Kind k) : kind (k) {}
    void tick (int, const float* in, float* out) override
    {
        const float x = in[0] * 64.0f * knob01 (p[0]);       // semitones
        float y = x;
        switch (kind)
        {
            case Scale: break;
            case Notes:                                      // every n semitones, the half towards zero
            {
                const float n = std::floor (p[1] + 0.5f);
                if (n >= 1.0f) y = (x < 0.0f ? -1.0f : 1.0f) * n * std::ceil (std::abs (x) / n - 0.5f - 1.0e-4f);
                break;
            }
            case Partials:                                   // 1st .. 32nd partial, up or down
            {
                const float n = std::min (31.0f, std::floor (std::abs (x) + 0.5f));
                y = (x < 0.0f ? -12.0f : 12.0f) * std::log2 (n + 1.0f);
                break;
            }
            case Keys:                                       // [range, evenly, twelve keys from E up]
            {
                int keys[12], n = 0;
                for (int i = 0; i < 12; ++i) if (p[2 + i] >= 0.5f) keys[n++] = i;
                if (n == 0) { for (int i = 0; i < 12; ++i) keys[i] = i; n = 12; }
                const float oct = std::floor (x * (1.0f / 12.0f) + 1.0e-5f), in12 = x - 12.0f * oct;
                if (p[1] >= 0.5f) { y = 12.0f * oct + (float) keys[std::min (n - 1, std::max (0, (int) (in12 * (float) n / 12.0f + 1.0e-3f)))]; break; }
                float best = 1.0e9f;
                for (int o = -1; o <= 1; ++o)
                    for (int i = 0; i < n; ++i)
                    {
                        const float k = (float) (keys[i] + 12 * o), d = std::abs (in12 - k);
                        if (d <= best + 1.0e-3f) { best = std::min (best, d); y = 12.0f * oct + k; }     // (in the middle: the upper one)
                    }
                break;
            }
        }
        out[0] = y * (1.0f / 64.0f);
    }
};

struct LevScaler final : Core    // [left, break point, right, kbt]; note, in: 8 dB an octave at most, either way
{
    float key[kVoices];
    LevScaler() { std::fill (key, key + kVoices, 64.0f); }
    void noteOn (int v, float note, float, bool) override { key[v] = note; }
    void tick (int v, const float* in, float* out) override
    {
        const float x = 64.0f * in[0] + 64.0f + (p[3] >= 0.5f ? key[v] + bend - 64.0f : 0.0f) - p[1];
        const float g = std::min (4.0f, std::pow (10.0f, std::abs (x) * bipolar (p[x < 0.0f ? 0 : 2]) * (8.016f / 240.0f)));
        out[0] = g;
        out[1] = clip4 (in[1] * g);
    }
};

struct Glide final : Core        // [time, on, linear]; in, on
{
    float y[kVoices] {};
    bool was[kVoices] {}, started[kVoices] {};       // (a voice's next note slides from its last one)
    void prepare (double rate) override { std::fill (started, started + kVoices, false); Core::prepare (rate); }
    float last { -1 }, kLog { 1 }, kLin { 1 };
    void tick (int v, const float* in, float* out) override
    {
        if (p[0] != last) { last = p[0]; const double ms = envMillis (p[0]); kLog = (float) -std::expm1 (-1000.0 / (0.027 * ms * fs)); kLin = (float) (1000.0 / (0.6257 * ms * fs)); }
        const bool on = p[1] >= 0.5f || was[v];          // (its On input counts from the sample after)
        was[v] = in[1] > 0.0f;
        if (! started[v] || ! on) { started[v] = true; y[v] = in[0]; }
        else if (p[2] >= 0.5f) y[v] += std::min (kLin, std::max (-kLin, in[0] - y[v]));      // the further, the longer
        else y[v] += kLog * (in[0] - y[v]);
        out[0] = y[v];
    }
};

struct Tracker final : Core      // ZeroCnt: pitch from one rising zero to the next; PitchTrack [threshold]: also a pulse a period and a gate
{
    const bool gated;
    explicit Tracker (bool g) : gated (g) {}
    struct Voice { float last { 0 }, note { 0 }, level { 0 }, low { 0 }; double since { 0 }; bool ready { false }; } s[kVoices];
    void reset (int v) override { s[v] = {}; }
    void tick (int v, const float* in, float* out) override
    {
        auto& q = s[v];
        float x = in[0];
        bool pulse = false;
        if (gated)
        {
            q.level = std::max (std::abs (x), q.level * (1.0f - (float) (40.0 / fs)));
            q.low += (float) std::min (1.0, 6283.0 / fs) * (x - q.low);      // (the fundamental counts)
            x = q.low;
            if (x < -0.05f * q.level) q.ready = true;
        }
        else q.ready = true;
        q.since += 1.0;
        if (x > 0.0f && q.last <= 0.0f && q.ready)
        {
            const double part = (double) (x / (x - q.last)), period = q.since - part;     // (since the last crossing, to a fraction of a sample)
            if (period > 4.0 && period < fs && (! gated || q.level > knob01 (p[0]))) { q.note = 69.0f + 12.0f * (float) std::log2 (fs / period / 440.0) - 64.0f; pulse = true; }
            q.since = part;
            q.ready = ! gated;
        }
        q.last = x;
        if (! gated) { out[0] = q.note * (1.0f / 64.0f); return; }
        out[0] = logic (pulse); out[1] = q.note * (1.0f / 64.0f); out[2] = logic (q.level > knob01 (p[0]));
    }
};

//==============================================================================
struct Keys final : Core
{
    enum Kind { Keyboard, Mono, Detect, Status } const kind;
    explicit Keys (Kind k) : kind (k) { std::fill (note, note + kVoices, 64.0f); }
    float note[kVoices], vel[kVoices] {};
    bool down[kVoices] {};
    int newest { 0 };
    std::uint32_t order[kVoices] {}, count { 0 };
    void noteOn (int v, float n, float, bool) override { note[v] = n; down[v] = true; order[v] = ++count; newest = v; }
    void velocity (int v, float x) override { vel[v] = x; }
    void noteOff (int v) override { down[v] = false; }
    void tick (int v, const float*, float* out) override
    {
        switch (kind)
        {
            case Keyboard:       // pitch, gate, velocity, release velocity, note, velocity (exponential)
                out[0] = (note[v] + bend - 64.0f) * (1.0f / 64.0f); out[1] = logic (down[v]); out[2] = vel[v]; out[3] = down[v] ? 0.0f : 1.0f;
                out[4] = (note[v] - 64.0f) * (1.0f / 64.0f); out[5] = vel[v] * vel[v];
                break;
            case Mono:           // [last, lowest, highest]: pitch, gate, velocity
            {
                int k = -1;
                for (int i = 0; i < kVoices; ++i)
                    if (down[i] && (k < 0 || (step (p[0], 2) == 0 ? order[i] > order[k] : step (p[0], 2) == 1 ? note[i] < note[k] : note[i] > note[k]))) k = i;
                if (k >= 0) newest = k;
                out[0] = (note[newest] + bend - 64.0f) * (1.0f / 64.0f); out[1] = logic (k >= 0); out[2] = vel[newest];
                break;
            }
            case Detect:         // [note]: gate, velocity, release velocity
            {
                bool on = false;
                for (int i = 0; i < kVoices; ++i) if (std::abs (note[i] - p[0]) < 0.5f) { if (down[i]) on = true; if (down[i]) newest = i; }
                out[0] = logic (on); out[1] = on ? vel[newest] : 0.0f; out[2] = 0.0f;
                break;
            }
            case Status: out[0] = out[1] = 1.0f; out[2] = (float) v * 0.0625f; break;
        }
    }
};

//==============================================================================
struct Random final : Core
{
    enum Kind { A, B, ClkA, ClkB, Trig, Pattern } const kind;
    explicit Random (Kind k) : kind (k) { std::fill (note, note + kVoices, 64.0f); }
    struct Voice { std::uint32_t r { 1 }; double ph { 0 }; float to { 0.5f }, y1 { 0.5f }, y2 { 0.5f }; Edge clock, rst; bool armed { false }, hit { false }; int at { 0 }; std::uint32_t bits { 0 }; } s[kVoices];
    float note[kVoices];
    int lately { -1 };
    void noteOn (int v, float n, float, bool) override
    {
        note[v] = n;
        if ((kind == A || kind == B) && p[1] >= 0.5f && lately >= 0 && lately != v) { const auto& l = s[lately]; auto& q = s[v]; q.r = l.r; q.ph = l.ph; q.to = l.to; q.y1 = l.y1; q.y2 = l.y2; }
    }
    void prepare (double rate) override
    {
        Core::prepare (rate);
        const int poly = kind == A || kind == B || kind == ClkA ? 1 : 3;
        for (int v = 0; v < kVoices; ++v)
        {
            s[v].r = seedOf (kind == Pattern || p[poly] < 0.5f ? (std::uint32_t) v : 0u, 0.0f);
            s[v].to = s[v].y1 = s[v].y2 = 0.5f + 0.5f * whiteNoise (s[v].r);
        }
    }
    // (chance goes on from note to note: a new voice does not begin the same row again)
    void reset (int v) override { auto& q = s[v]; q.clock = {}; q.rst = {}; q.armed = q.hit = false; q.at = 0; }
    std::uint32_t seedOf (std::uint32_t v, float extra) const noexcept { const auto e = (std::uint32_t) (std::int32_t) (extra * 1048576.0f); std::uint32_t h = (kind == Pattern ? 12345u : seed) * 2654435769u + v * 40503u + e * 2246822519u + 1u; h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; return h == 0 ? 1u : h; }
    // from where it was, at most so far, turned back at the ends
    static float wander (float from, float far, std::uint32_t& r) noexcept
    {
        float x = from + far * whiteNoise (r);
        if (x < 0.0f) x = -x;
        if (x > 1.0f) x = 2.0f - x;
        return x;
    }
    static float polar (float x, float kind) noexcept { return kind < 0.5f ? 2.0f * x - 1.0f : kind < 1.5f ? x : x - 1.0f; }     // bipolar, positive, negative
    void tick (int v, const float* in, float* out) override
    {
        auto& q = s[v];
        if (kind == A || kind == B)          // A [rate, mono, polarity, range, on, edge, step]; B [rate, mono, kbt, rate mod, step, on, polarity, range, edge]
        {
            const bool a = kind == A;
            lately = v;
            float semis = 64.0f * in[0];
            if (! a) semis += (has (1) ? 64.0f * in[1] * expLevel (p[3]) : 0.0f) + (note[v] + bend - 64.0f) * 0.25f * std::floor (p[2] + 0.5f);
            const double hz = Lfo::rate (p[0], step (p[a ? 3 : 7], 3)) * std::exp2 ((double) semis / 12.0);
            q.ph += hz / fs;
            if (q.ph >= 1.0) { q.ph -= std::floor (q.ph); q.to = wander (q.to, a ? 0.25f * (float) (step (p[6], 3) + 1) : knob01 (p[4]), q.r); }
            static constexpr double glides[5] = { 0.4, 0.17, 0.07, 0.017, 0.0 };       // (of a step's length)
            const double g = glides[step (p[a ? 5 : 8], 4)] * fs / std::max (1.0e-6, hz);
            const float k = g < 1.0 ? 1.0f : (float) (1.0 / g);
            q.y1 += k * (q.to - q.y1); q.y2 += k * (q.y1 - q.y2);
            out[0] = p[a ? 4 : 5] >= 0.5f ? polar (q.y2, p[a ? 2 : 6]) : 0.0f;
            return;
        }
        const bool clock = q.clock.rose (in[0]);
        if (kind == Pattern)                 // [A, B, step, loop, step mod, polarity, on]; clock, reset, A, B, step mod: the same two numbers, the same pattern
        {
            if (q.rst.rose (in[1])) q.armed = true;
            if (clock || q.at == 0)
            {
                if (clock) { q.at = q.armed || q.at > step (p[3], 127) ? 1 : q.at + 1; q.armed = false; } else q.at = 1;
                std::uint32_t r = seedOf (0u, std::floor (p[0] + 64.0f * in[2] + 0.5f) + 0.37f * std::floor (p[1] + 64.0f * in[3] + 0.5f));
                const float far = std::min (1.0f, std::max (0.0f, knob01 (p[2]) + (has (4) ? in[4] * knob01 (p[4]) : 0.0f)));
                float x = 0.5f;
                for (int i = 0; i < 4; ++i) (void) whiteNoise (r);
                if (mode == 0) { x = 0.5f + 0.5f * whiteNoise (r); for (int i = 1; i < q.at; ++i) x = wander (x, far, r); }
                else for (int i = 0; i < q.at; ++i) x = whiteNoise (r) * 0.5f + 0.5f < far ? 1.0f : 0.0f;
                q.to = x;
            }
            out[0] = p[6] >= 0.5f ? polar (mode == 0 || in[0] > 0.0f ? q.to : 0.0f, p[5]) : 0.0f;      // (Two Levels: the clock's own pulse, where the row has one)
            return;
        }
        // the clocked ones: clock, reset (waits for a clock), seed
        if (q.rst.rose (in[1])) q.armed = true;
        if (clock && q.armed) { q.armed = false; q.r = seedOf (0u, has (2) ? in[2] : 0.0f); q.to = 0.5f + 0.5f * whiteNoise (q.r); q.hit = whiteNoise (q.r) > 0.0f; q.bits = q.r & 127u; }
        const float amount = std::min (1.0f, std::max (0.0f, knob01 (p[0]) + (kind != ClkA && has (3) ? in[3] * knob01 (p[kind == Trig ? 1 : 4]) : 0.0f)));
        if (kind == Trig)                    // [chance, mod, on, mono]
        {
            if (clock) q.hit = whiteNoise (q.r) * 0.5f + 0.5f < amount;
            out[0] = logic (p[2] >= 0.5f && q.hit && in[0] > 0.0f);
            return;
        }
        if (clock && kind == ClkB && mode == 1)     // a shift register: every clock doubles what it holds and lets a new bit in (after the manual: the demo itself only passes the clock on)
        {
            q.bits = ((q.bits << 1) | (whiteNoise (q.r) > 0.0f ? 1u : 0u)) & 127u;
            q.to += amount * ((float) q.bits / 127.0f - q.to);
        }
        else if (clock) q.to = wander (q.to, amount, q.r);
        out[0] = p[kind == ClkA ? 4 : 2] >= 0.5f ? polar (q.to, p[kind == ClkA ? 3 : 1]) : 0.0f;
    }
};

//==============================================================================
struct LfoMore final : Core      // B [rate, rate mod, range, kbt, wave, mono, phase, on, polarity, phase mod]; rate, rate var, reset, phase
{                                // Shape A [rate, range, kbt, rate mod, on, shape, phase mod, phase, shape mod, mono, polarity, wave]; rate, rate var, reset, shape, phase, direction
    const bool isB;
    explicit LfoMore (bool b) : isB (b) { std::fill (note, note + kVoices, 64.0f); }
    double ph[kVoices] {};
    float note[kVoices];
    Edge rst[kVoices];
    double base[kVoices] {};
    int lately { -1 };
    bool mono() const noexcept { return p[isB ? 5 : 9] >= 0.5f; }
    void reset (int v) override { if (! mono()) ph[v] = 0.0; rst[v] = {}; }
    void noteOn (int v, float n, float, bool legato) override
    {
        note[v] = n;
        if (! mono()) { if (! legato) ph[v] = 0.0; }
        else if (lately >= 0 && lately != v) ph[v] = ph[lately];      // (one LFO for all: a new voice joins where the others are)
    }
    void control (int v) override { base[v] = Lfo::rate (p[0], step (p[isB ? 2 : 1], 3)) * std::exp2 ((double) ((note[v] + bend - 64.0f) * 0.25f * std::floor (p[isB ? 3 : 2] + 0.5f)) / 12.0); }
    static float turned (float y, float polarity) noexcept
    {
        switch ((int) (polarity + 0.5f)) { case 0: return 0.5f + 0.5f * y; case 1: return 0.5f - 0.5f * y; case 2: return 0.5f * y - 0.5f; case 3: return -0.5f - 0.5f * y; case 4: return y; default: return -y; }
    }
    void tick (int v, const float* in, float* out) override
    {
        lately = v;
        float semis = 64.0f * in[0];
        if (has (1)) semis += 64.0f * in[1] * expLevel (p[isB ? 1 : 3]);
        double hz = semis != 0.0f ? base[v] * std::exp2 ((double) semis / 12.0) : base[v];
        if (! isB && has (5)) hz *= (double) in[5];                       // Dir: how fast, and which way
        ph[v] += hz / fs;
        ph[v] -= std::floor (ph[v]);
        if (rst[v].rose (in[2])) ph[v] = 0.0;
        out[1] = logic (ph[v] < 0.5);      // Snc: high for the first half, whatever Phase says
        const float x = wrap01 ((float) ph[v] + p[isB ? 6 : 7] * (1.0f / 128.0f) + (has (isB ? 3 : 4) ? 0.5f * in[isB ? 3 : 4] * knob01 (p[isB ? 9 : 6]) : 0.0f));
        if (p[isB ? 7 : 4] < 0.5f) { out[0] = 0.0f; return; }
        float y = 0.0f;
        if (isB)
            switch (step (p[4], 3))
            {
                case 0:  y = OscShape::sinTurn (x); break;
                case 1:  y = x < 0.25f ? 4.0f * x : x < 0.75f ? 2.0f - 4.0f * x : 4.0f * x - 4.0f; break;
                case 2:  y = 1.0f - 2.0f * x; break;
                default: y = x < 0.5f ? 1.0f : -1.0f; break;
            }
        else
        {
            const float r = 0.015f + 0.97f * std::min (1.0f, std::max (0.0f, knob01 (p[5]) + (has (3) ? in[3] * knob01 (p[8]) : 0.0f)));
            const float rise = std::max (1.0e-4f, r), fall = std::max (1.0e-4f, 1.0f - r), t = x < r ? x / rise : 1.0f - (x - r) / fall;       // 0 .. 1 .. 0, its peak at Shape
            const float b = std::max (0.0f, 1.0f - std::abs (x - 0.5f) * 2.0f / rise);                                                      // a bell in the middle, as wide as Shape
            switch (step (p[11], 5))
            {
                case 0:  y = -std::cos (kPi * t); break;
                case 1:  y = -std::cos (kPi * b); break;
                case 2:  y = 2.0f * b - 1.0f; break;
                case 3:  y = 2.0f * t - 1.0f; break;
                case 4:  y = std::min (1.0f, std::max (-1.0f, (1.0f + 4.0f * r) * (x < 0.25f ? 4.0f * x : x < 0.75f ? 2.0f - 4.0f * x : 4.0f * x - 4.0f))); break;
                default: y = x < std::max (r, 1.0e-3f) ? 1.0f : -1.0f; break;
            }
        }
        out[0] = turned (y, p[isB ? 8 : 10]);
    }
};

struct ClkGen final : Core       // [tempo, on, source, sync every, swing]; reset; out 1/96, 1/16, active, sync
{
    double at { 0 };             // in beats
    Edge rst;
    bool was { false };
    void reset (int v) override { if (v == 0) { at = 0.0; rst = {}; was = false; } }
    static double tempoOf (float k) noexcept { return k <= 32.0f ? 24.0 + 2.0 * k : k <= 96.0f ? 56.0 + k : std::min (214.0, 152.0 + 2.0 * (k - 96.0)); }
    void tick (int, const float* in, float* out) override
    {
        const bool on = p[1] >= 0.5f;
        if (! on) { out[0] = out[1] = out[2] = out[3] = 0.0f; was = false; at = 0.0; return; }
        if (rst.rose (in[0]) || ! was) at = 0.0;
        was = true;
        const double every = (double) (1 << step (p[3], 5)), six = at * 4.0, pair = std::floor (six * 0.5) * 2.0;      // sixteenths; every second one comes late with Swing
        const double lateBy = 2.0 * (0.5 + 0.25 * (double) p[4] / 127.0), in2 = six - pair;
        const double t96 = at * 24.0 - std::floor (at * 24.0);
        out[0] = logic (t96 < 0.076);
        out[1] = logic (in2 < 0.05 || (in2 >= lateBy && in2 < lateBy + 0.05));
        out[2] = 1.0f;
        out[3] = logic (at - every * std::floor (at / every) < 0.005);
        at += (p[2] >= 0.5f ? (double) bpm : tempoOf (p[0])) / 60.0 / fs;
        if (at >= 1024.0) at -= 1024.0;
    }
};

//==============================================================================
// The other envelopes: attack, decay and so on as in NordicDsp.h, but stage by stage, each
// as long as its knob says
//==============================================================================
struct Stages final : Core
{
    enum Kind { ADR, ADDSR, Multi, ModAHD, ModADSR } const kind;
    explicit Stages (Kind k) : kind (k) {}
    struct Voice { float y { 0 }, from { 0 }, t { 0 }; int at { -1 }; bool key { false }, gate { false }, held { false }; } s[kVoices];
    void reset (int v) override { s[v] = {}; if (kind == Multi) s[v].y = knob01 (p[3]); }
    int jSound() const noexcept { return kind == ADR || kind == Multi ? 1 : kind == ADDSR ? 2 : kind == ModAHD ? 4 : 5; }
    std::uint32_t shuts() const override { return kind == Multi ? 0u : 1u << jSound(); }
    int shutTo (int v) const override { return kind != Multi && s[v].at < 0 && s[v].y <= 1.0e-5f ? jSound() : -1; }
    bool opens (int, const float* const* in, int n) const override { return has (0) && anyAbove (in[0], n, 0.0f); }
    bool keyed() const noexcept { return p[kind == ADR ? 6 : kind == ADDSR ? 0 : kind == Multi ? 11 : kind == ModAHD ? 7 : 9] >= 0.5f; }
    void noteOn (int v, float, float, bool) override { s[v].key = true; if (keyed()) start (s[v]); }
    void noteOff (int v) override { s[v].key = false; }
    void start (Voice& q) const noexcept
    {
        const int r = kind == ADR ? 2 : kind == ADDSR ? 10 : kind == Multi ? 8 : -1;
        if (r >= 0 && p[r] >= 0.5f) q.y = kind == Multi ? knob01 (p[3]) : 0.0f;       // (Multi begins, and begins again, at its last level)
        enter (q, 0);
    }
    static void enter (Voice& q, int stage) noexcept { q.at = stage; q.from = q.y; q.t = 0.0f; }
    float level (int v) const override { return s[v].y; }
    float tailSeconds() const override
    {
        switch (kind)
        {
            case ADR: return 0.001f * (envMillis (p[1]) + envMillis (p[3]));
            case ADDSR: return 0.001f * (envMillis (p[5]) + envMillis (p[7]));
            case Multi: return 0.001f * (envMillis (p[4]) + envMillis (p[5]) + envMillis (p[6]) + envMillis (p[7]));
            case ModAHD: return 0.001f * (envMillis (p[0]) + envMillis (p[1]) + envMillis (p[2]));
            default: return 0.001f * envMillis (p[3]);
        }
    }
    // moves on by a sample; true when the stage is over. A rise knows only where it is, so one that
    // starts halfway is there sooner; a fall takes its knob's time wherever it starts
    bool move (Voice& q, float to, float knob, bool attack, int shape, bool timed = false) const noexcept
    {
        const float step = (float) (1000.0 / (fs * (double) envMillis (knob)));
        q.t += step;
        if (attack && ! timed)
        {
            q.y = EnvStage::attack (q.y, EnvStage::riseOf (step, shape), shape);
            if (q.y < to) return false;
            q.y = to;
            return true;
        }
        if (q.t >= 1.0f) { q.y = to; return true; }
        float m;
        if (attack) m = EnvStage::part (q.t, shape);
        else m = shape == 3 ? q.t : 1.0f - std::exp (-4.6051702f * q.t);
        q.y = q.from + (to - q.from) * m;
        return false;
    }
    void tick (int v, const float* in, float* out) override
    {
        auto& q = s[v];
        const bool gate = has (0) && in[0] > 0.0f;
        if (gate && ! q.gate) start (q);
        q.gate = gate;
        const bool open = gate || (keyed() && q.key);
        auto mod = [&] (int knob, int amount, int jack) { return std::min (127.0f, std::max (0.0f, p[knob] + (has (jack) ? 128.0f * in[jack] * knob01 (p[amount]) : 0.0f))); };
        float polarity = 0.0f;
        bool end = false;
        int jIn = 0, jAm = 0;
        switch (kind)
        {
            case ADR:            // [shape, A, reset, D or R, gate, polarity, KB, release]; gate, in, AM; out env, out, end
            {
                const int shape = step (p[0], 3);
                const bool sustains = p[7] >= 0.5f && p[4] >= 0.5f;
                if (q.at == 0) { if (move (q, 1.0f, p[1], true, shape)) enter (q, sustains ? 1 : 2); if (p[4] >= 0.5f && ! open && q.at != 2) enter (q, 2); }
                else if (q.at == 1) { q.y = 1.0f; if (! open) enter (q, 2); }
                else if (q.at == 2 && move (q, 0.0f, p[3], false, shape)) q.at = -1;
                if (q.at < 0) q.y = 0.0f;
                end = q.at < 0; polarity = p[5]; jIn = 1; jAm = 2;
                break;
            }
            case ADDSR:          // [KB, shape, A, D1, L1, D2, L2, R, sustain at 2, polarity, reset]; gate, AM, in
            {
                const int shape = step (p[1], 3);
                const bool second = p[8] >= 0.5f;
                if (! open && q.at >= 0 && q.at < (second ? 4 : 2)) enter (q, second ? 4 : 3);
                switch (q.at)
                {
                    case 0: if (move (q, 1.0f, p[2], true, shape, true)) enter (q, 1); break;
                    case 1: { const float to = knob01 (p[4]); if (move (q, to, p[3], q.from < to, shape, true)) enter (q, second ? 3 : 2); break; }
                    case 2: q.y = knob01 (p[4]); if (! open) enter (q, 3); break;
                    case 3: { const float to = knob01 (p[6]); if (q.t < 1.0f && ! move (q, to, p[5], q.from < to, shape, true)) break; q.y = to; if (! second || ! open) enter (q, 4); break; }
                    case 4: if (move (q, 0.0f, p[7], false, shape)) q.at = -1; break;
                    default: q.y = 0.0f; break;
                }
                polarity = p[9]; jIn = 2; jAm = 1;
                break;
            }
            case Multi:          // [L1 .. L4, T1 .. T4, reset, sustain, polarity, KB, shape]; gate, in, AM
            {
                const int shape = step (p[12], 3), hold = step (p[9], 4);
                if (! open && q.at >= 0 && q.at <= hold && hold < 4) { q.held = false; if (hold < 3) enter (q, hold + 1); else if (q.t >= 1.0f) q.at = -1; }
                if (q.at >= 0 && ! q.held)
                {
                    const float to = knob01 (p[q.at]);
                    if (move (q, to, p[4 + q.at], q.from < to, shape, true))
                    {
                        if (q.at == hold && open) q.held = true;
                        else if (q.at < 3) enter (q, q.at + 1);
                        else q.at = -1;
                    }
                }
                else if (q.at < 0) q.y = knob01 (p[3]);
                polarity = p[10]; jIn = 1; jAm = 2;
                break;
            }
            case ModAHD:         // [A, H, D, their mods, polarity, KB]; trig, A, H, D, in, AM: a straight attack
                switch (q.at)
                {
                    case 0: if (move (q, 1.0f, mod (0, 3, 1), true, 1)) enter (q, 1); break;
                    case 1: if (move (q, 1.0f, mod (1, 4, 2), true, 1)) enter (q, 2); break;
                    case 2: if (move (q, 0.0f, mod (2, 5, 3), false, 1)) q.at = -1; break;
                    default: q.y = 0.0f; break;
                }
                polarity = p[6]; jIn = 4; jAm = 5;
                break;
            case ModADSR:        // [A, D, S, R, their mods, polarity, KB]; gate, A, D, S, R, in, AM
            {
                const float sustain = std::min (1.0f, std::max (0.0f, knob01 (p[2]) + (has (3) ? in[3] * knob01 (p[6]) : 0.0f)));
                if (! open && q.at >= 0 && q.at < 3) enter (q, 3);
                switch (q.at)
                {
                    case 0: if (move (q, 1.0f, mod (0, 4, 1), true, 1)) enter (q, 1); break;
                    case 1: if (move (q, sustain, mod (1, 5, 2), false, 1)) enter (q, 2); break;
                    case 2: q.y = sustain; break;
                    case 3: if (move (q, 0.0f, mod (3, 7, 4), false, 1)) q.at = -1; break;
                    default: q.y = 0.0f; break;
                }
                polarity = p[8]; jIn = 5; jAm = 6;
                break;
            }
        }
        const float e = has (jAm) ? q.y * in[jAm] : q.y;
        out[0] = envPolarity (e, step (polarity, 5));
        out[1] = clip4 (in[jIn] * e);
        out[2] = logic (end);
    }
};

//==============================================================================
struct Follower final : Core     // EnvFollow [attack, release]; NoiseGate [threshold, attack, release, on]
{
    const bool gates;
    explicit Follower (bool g) : gates (g) {}
    struct Voice { float a { 0 }, b { 0 }, c { 0 }, y { 0 }; bool open { false }; float t { 0 }, from { 0 }; } s[kVoices];
    void reset (int v) override { s[v] = {}; }
    float last[3] { -1, -1, -1 }, ka { 1 }, kr { 1 }, kHold { 0 }, stepA { 1 };
    void control (int) override
    {
        if (p[0] == last[0] && p[1] == last[1] && p[2] == last[2] && kHold > 0.0f) return;
        std::copy (p, p + 3, last);
        kHold = (float) -std::expm1 (-1.0 / (0.00867 * fs));
        if (gates)
        {
            const double ta = 0.4385 + 0.0657 * (double) p[1], tr = 0.8706 + 0.02446 * (double) p[2];       // (their square and their fifth power: ms)
            stepA = (float) (1000.0 / (ta * ta * fs));
            kr = (float) -std::expm1 (-4605.17 / (std::pow (tr, 5.0) * fs));
            return;
        }
        ka = p[0] < 0.5f ? 1.0f : (float) -std::expm1 (-96000.0 / (10.43 * std::pow (10.0, (double) p[0] / 38.35) * fs));
        kr = (float) -std::expm1 (-1000.0 / (2.157 * std::exp (0.04485 * (double) p[1]) * fs));
    }
    static float hold (float& z, float x, float k) noexcept { z = x > z ? x : z + k * (x - z); return z; }
    void tick (int v, const float* in, float* out) override
    {
        auto& q = s[v];
        const float x = std::abs (in[0]);
        if (! gates)
        {
            const float h = hold (q.a, x, kHold);
            q.y += (h > q.y ? ka : kr) * (h - q.y);
            out[0] = q.y;
            return;
        }
        const float level = hold (q.c, hold (q.b, hold (q.a, x, kHold), kHold), kHold);
        const bool open = level > knob01 (p[0]);
        if (open != q.open) { q.open = open; q.t = 0.0f; q.from = q.y; }
        if (open) { q.t = std::min (1.0f, q.t + stepA); q.y = q.t >= 1.0f ? 1.0f : q.from + (1.0f - q.from) * (16.0f / 15.0f) * (1.0f - std::exp2 (-4.0f * q.t)); }
        else { q.y += kr * (0.0f - q.y); if (q.y < 1.0e-5f) q.y = 0.0f; }
        out[0] = p[3] >= 0.5f ? in[0] * q.y : in[0];
        out[1] = q.y;
    }
};

//==============================================================================
struct MixMore final : Core
{
    enum Kind { FourS, Fader, StereoSix, Fade12, Fade21, ConstSw } const kind;
    explicit MixMore (Kind k) : kind (k) {}
    float g[kVoices][12] {};
    void control (int v) override
    {
        auto* a = g[v];
        switch (kind)
        {
            case FourS: for (int i = 0; i < 4; ++i) a[i] = p[4 + i] >= 0.5f ? levelLaw (p[i], p[8]) : 0.0f; break;                         // [4 levels, 4 on, law]
            case Fader: for (int i = 0; i < 8; ++i) a[i] = p[8 + i] >= 0.5f ? levelLaw (p[i], p[16]) * (p[17] >= 0.5f ? 0.5f : 1.0f) : 0.0f; break;   // [8, 8 on, law, pad]
            case StereoSix:                                                                                                                  // [6 levels, 6 pans, master]
                for (int i = 0; i < 6; ++i)
                {
                    const float r = p[6 + i] * (1.0f / 127.0f), l = 0.985f * expLevel (p[i]) * expLevel (p[12]);
                    a[2 * i] = l * (1.0f - r * r); a[2 * i + 1] = l * (1.0f - (1.0f - r) * (1.0f - r));
                }
                break;
            default: break;
        }
    }
    void tick (int v, const float* in, float* out) override
    {
        const auto* a = g[v];
        switch (kind)
        {
            case FourS:
                out[0] = clip4 (in[0] * a[0] + in[2] * a[1] + in[4] * a[2] + in[6] * a[3] + in[8]);
                out[1] = clip4 (in[1] * a[0] + in[3] * a[1] + in[5] * a[2] + in[7] * a[3] + in[9]);
                break;
            case Fader: { float y = in[8]; for (int i = 0; i < 8; ++i) y += in[i] * a[i]; out[0] = clip4 (y); break; }
            case StereoSix: { float l = 0.0f, r = 0.0f; for (int i = 0; i < 6; ++i) { l += in[i] * a[2 * i]; r += in[i] * a[2 * i + 1]; } out[0] = clip4 (l); out[1] = clip4 (r); break; }
            case Fade12: { const float m = place (in, 1); out[0] = in[0] * std::max (0.0f, -m); out[1] = in[0] * std::max (0.0f, m); break; }   // [position, mod]: silent in the middle
            case Fade21: { const float m = place (in, 2); out[0] = in[0] * std::max (0.0f, -m) + in[1] * std::max (0.0f, m); break; }
            case ConstSw: out[0] = p[1] < 0.5f ? 0.0f : p[2] >= 0.5f ? knob01 (p[0]) : bipolar (p[0]); break;                                  // [value, on, positive]
        }
    }
    float place (const float* in, int jack) const noexcept { return std::min (1.0f, std::max (-1.0f, bipolar (p[0]) + (has (jack) ? 2.0f * in[jack] * knob01 (p[1]) : 0.0f))); }
};

//==============================================================================
// The cards for the whole patch
//==============================================================================
// Voice Mode's own part in the sound: the vibrato (what follows the keys reads it, NordicModule::slide)
struct Patchwork final : Core    // [voices, glide, time, octave, vibrato by, cents, rate]
{
    std::atomic<float> vibrato { 0.0f };         // semitones
    float wheel { 0.0f }, touch { 0.0f };
    double phase { 0.0 };
    void controls (const float* c) override { wheel = c[0]; touch = c[1]; }
    void tick (int, const float*, float*) override
    {
        const int by = step (p[4], 2);
        if (by == 0) { vibrato.store (0.0f, std::memory_order_relaxed); return; }
        phase += Lfo::rate (p[6], 1) / fs;
        phase -= std::floor (phase);
        vibrato.store ((by == 1 ? touch : wheel) * p[5] * 0.01f * std::sin (6.2831853f * (float) phase), std::memory_order_relaxed);
    }
};

// Variations, Mutator, Morph Pad: the module's hands on the message thread read what comes in here, and
// say what goes out
struct Counter final : Core
{
    static constexpr int kIns = 4, kOuts = 4;
    std::atomic<float> seen[kIns] {}, knob[8] {}, give[kOuts] {};
    std::atomic<std::uint32_t> rises[kIns] {}, pulses { 0 }, ran { 0 };
    Edge edge[kIns];
    std::uint32_t pulsed { 0 };
    int high { 0 }, every { 0 };
    void tick (int, const float* in, float* out) override
    {
        for (int i = 0; i < kIns; ++i)
            if (has (i) && edge[i].rose (in[i])) rises[i].fetch_add (1, std::memory_order_relaxed);
        if (--every <= 0)
        {
            every = 64;
            for (int i = 0; i < kIns; ++i) seen[i].store (in[i], std::memory_order_relaxed);
            for (int i = 0; i < 8; ++i) knob[i].store (p[i], std::memory_order_relaxed);
            ran.fetch_add (1, std::memory_order_relaxed);
        }
        out[0] = give[0].load (std::memory_order_relaxed);
        // the second output: a trigger, ten milliseconds long, for each time something changed
        if (const auto n = pulses.load (std::memory_order_relaxed); n != pulsed) { pulsed = n; high = (int) (0.01 * fs); }
        out[1] = logic (high > 0);
        if (high > 0) --high;
    }
};

// The eight morph groups: a dial, or what it is handed over to. A wheel or a pedal takes its dial over
// when it is moved; until then (and again after another variation set the dial) it stands where the dial does,
// as in the original (its two global wheels have no dial to stand at: they are where they are)
struct MorphDials final : Core   // [dial 1..4, by 1..4, dial 5..8, by 5..8]
{
    float now[7] {}, note[kVoices], vel[kVoices] {}, dial[8] {}, sent[kVoices][8] {};
    bool live[8] {}, met { false };
    MorphDials() { std::fill (note, note + kVoices, 64.0f); }
    static int controllerOf (int by) noexcept { return by == 1 ? 0 : by == 4 ? 1 : by == 5 ? 3 : by == 6 ? 2 : by == 7 ? 4 : by == 8 ? 5 : by == 9 ? 6 : -1; }
    void prepare (double rate) override { Core::prepare (rate); met = false; }
    void controls (const float* c) override
    {
        for (int i = 0; i < 8; ++i)
        {
            const int at = i < 4 ? i : i + 4, from = controllerOf (step (p[at + 4], 9));
            if (p[at] != dial[i] || ! met) { dial[i] = p[at]; live[i] = met && live[i] && from < 0; }
            if (met && from >= 0 && c[from] != now[from]) live[i] = true;
        }
        std::copy (c, c + 7, now);
        met = true;
    }
    void noteOn (int v, float n, float, bool) override { note[v] = n; }
    void velocity (int v, float x) override { vel[v] = x; }
    void tick (int v, const float*, float* out) override { std::copy (sent[v], sent[v] + 8, out); }
    void control (int v) override                               // (a dial moves as often as the knobs are looked at)
    {
        for (int i = 0; i < 8; ++i)
        {
            const int at = i < 4 ? i : i + 4, by = step (p[at + 4], 9), from = controllerOf (by);
            sent[v][i] = by == 2 ? vel[v] : by == 3 ? std::min (1.0f, std::max (0.0f, note[v] * (1.0f / 127.0f)))
                   : from >= 0 && (live[i] || from >= 5) ? now[from] : p[at] * (1.0f / 127.0f);
        }
    }
};
} // namespace nordic
