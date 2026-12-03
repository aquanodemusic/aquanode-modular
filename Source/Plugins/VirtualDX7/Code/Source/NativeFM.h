#pragma once
// Aquanode Modular - VirtualDX7

#include "../../../../Engine/Tuning.h"
#include <cstdint>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <array>
#include <algorithm>
#include <functional>

namespace vdx7native {

static constexpr int kNumOps      = 6;

static constexpr int kMaxNotes    = 64;
static constexpr int kVcedSize    = 155;

static constexpr float kEgRangeDb = 96.0f;

static constexpr float kModCycles = 2.07f;

static constexpr float kOpFullScale = 0.175f;

static constexpr float kTwoPi = 6.283185307179586f;

inline int scaleOutLevel (int level)
{
    static const uint8_t lut[20] =
        { 0, 5, 9, 13, 17, 20, 23, 25, 27, 29, 31, 33, 35, 37, 39, 41, 42, 43, 45, 46 };

    level = std::clamp (level, 0, 99);
    return (level >= 20) ? (28 + level) : (int) lut[level];
}

inline float unitsToDb (int units) { return ((float) units - 127.0f) * 0.75f; }

inline float levelToDb (int level) { return unitsToDb (scaleOutLevel (level)); }

inline float dbToGain (float db) { return std::pow (10.0f, db * 0.05f); }

inline float silenceDb() { return levelToDb (0); }

inline float rateToDbPerSecond (float rate)
{
    static constexpr float kDbPerSecAt99     = 16600.0f;
    static constexpr float kUnitsPerDoubling = 6.25f;
    rate = std::clamp (rate, 0.0f, 99.0f);
    return kDbPerSecAt99 * std::exp2 ((rate - 99.0f) / kUnitsPerDoubling);
}

inline int scaleCurveUnits (int group, int depth, int curve)
{

    static const uint8_t expScale[33] =
    {
        0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 11, 14, 16, 19, 23, 27, 33, 39, 47, 56,
        66, 80, 94, 110, 126, 142, 158, 174, 190, 206, 222, 238, 250
    };

    const bool linear = (curve == 0 || curve == 3);

    int scale;
    if (linear)
        scale = (group * depth * 329) >> 12;
    else
        scale = ((int) expScale[std::min (group, 32)] * depth * 329) >> 15;

    return (curve < 2) ? -scale : scale;
}

inline int keyScaleUnits (int midiNote, int breakPoint,
                          int leftDepth, int rightDepth,
                          int leftCurve, int rightCurve)
{
    const int offset = midiNote - breakPoint - 17;

    return (offset >= 0) ? scaleCurveUnits ((offset + 1) / 3, rightDepth, rightCurve)
                         : scaleCurveUnits ((-(offset - 1)) / 3, leftDepth, leftCurve);
}

inline float rateScaleOffset (int rs, int midiNote)
{
    if (rs <= 0) return 0.0f;

    const int x = std::clamp (midiNote / 3 - 7, 0, 31);
    const int qrateDelta = (rs * x) >> 3;

    return (float) qrateDelta * 1.88f;
}

inline float velocityDb (int velocity, int kvs)
{
    if (kvs <= 0) return 0.0f;

    static const float vel  [9] = {   4.0f, 16.0f, 32.0f, 48.0f, 64.0f, 80.0f, 100.0f, 110.0f, 127.0f };
    static const float units[9] = {  51.9f, 46.2f, 37.1f, 29.1f, 21.1f, 16.0f,   7.5f,   3.5f,   0.0f };

    const float v = std::clamp ((float) velocity, vel[0], vel[8]);
    int i = 0;
    while (i < 7 && v > vel[i + 1]) ++i;

    const float t = (v - vel[i]) / (vel[i + 1] - vel[i]);
    const float u = units[i] + (units[i + 1] - units[i]) * t;

    return -0.75f * u * (float) kvs / 7.0f;
}

inline float lfoSpeedToHz (int speed)
{
    static const float tab[100] =
    {
         0.062541f,  0.125031f,  0.312393f,  0.437120f,  0.624610f,
         0.750694f,  0.936330f,  1.125302f,  1.249609f,  1.436782f,
         1.560915f,  1.752081f,  1.875117f,  2.062494f,  2.247191f,
         2.374451f,  2.560492f,  2.686728f,  2.873976f,  2.998950f,
         3.188013f,  3.369840f,  3.500175f,  3.682224f,  3.812065f,
         4.000800f,  4.186202f,  4.310716f,  4.501260f,  4.623209f,
         4.814636f,  4.930480f,  5.121901f,  5.315191f,  5.434783f,
         5.617346f,  5.750431f,  5.946717f,  6.062811f,  6.248438f,
         6.431695f,  6.564264f,  6.749460f,  6.868132f,  7.052186f,
         7.250580f,  7.375719f,  7.556294f,  7.687577f,  7.877738f,
         7.993605f,  8.181967f,  8.372405f,  8.504848f,  8.685079f,
         8.810573f,  8.986341f,  9.122423f,  9.300595f,  9.500285f,
         9.607994f,  9.798158f,  9.950249f, 10.117361f, 11.251125f,
        11.384335f, 12.562814f, 13.676149f, 13.904338f, 15.092062f,
        16.366612f, 16.638935f, 17.869907f, 19.193858f, 19.425019f,
        20.833333f, 21.034918f, 22.502250f, 24.003841f, 24.260068f,
        25.746653f, 27.173913f, 27.578599f, 29.052876f, 30.693677f,
        31.191516f, 32.658393f, 34.317090f, 34.674064f, 36.416606f,
        38.197097f, 38.550501f, 40.387722f, 40.749796f, 42.625746f,
        44.326241f, 44.883303f, 46.772685f, 48.590865f, 49.261084f
    };
    return tab[std::clamp (speed, 0, 99)];
}

inline void lfoDelayTimes (int delay, float& holdSecs, float& fadeSecs)
{
    delay = std::clamp (delay, 0, 99);
    if (delay == 0) { holdSecs = 0.0f; fadeSecs = 0.0f; return; }
    const float t = (float) delay / 99.0f;
    holdSecs = 6.0f * t * t;
    fadeSecs = 3.0f * t * t + 0.02f;
}

inline float pmsSemitones (int pms)
{
    static const float tab[8] = { 0.0f, 0.27f, 0.55f, 0.90f, 1.5f, 2.5f, 4.2f, 7.0f };
    return tab[std::clamp (pms, 0, 7)];
}

inline float amsDb (int ams)
{

    static const float tab[4] = { 0.0f, 11.0f, 22.0f, 44.0f };
    return tab[std::clamp (ams, 0, 3)];
}

inline float pitchEgSemitones (int level)
{
    static const int8_t tab[100] =
    {
        -128, -116, -104,  -95,  -85,  -76,  -68,  -61,  -56,  -52,
         -49,  -46,  -43,  -41,  -39,  -37,  -35,  -33,  -32,  -31,
         -30,  -29,  -28,  -27,  -26,  -25,  -24,  -23,  -22,  -21,
         -20,  -19,  -18,  -17,  -16,  -15,  -14,  -13,  -12,  -11,
         -10,   -9,   -8,   -7,   -6,   -5,   -4,   -3,   -2,   -1,
           0,    1,    2,    3,    4,    5,    6,    7,    8,    9,
          10,   11,   12,   13,   14,   15,   16,   17,   18,   19,
          20,   21,   22,   23,   24,   25,   26,   27,   28,   29,
          30,   31,   32,   33,   34,   35,   38,   40,   43,   46,
          49,   53,   58,   65,   73,   82,   92,  103,  115,  127
    };

    return (float) tab[std::clamp (level, 0, 99)] * 0.375f;
}

inline float pitchEgRate (int rate)
{
    static const uint8_t tab[100] =
    {
          1,   2,   3,   3,   4,   4,   5,   5,   6,   6,   7,   7,   8,
          8,   9,   9,  10,  10,  11,  11,  12,  12,  13,  13,  14,  14,
         15,  16,  16,  17,  18,  18,  19,  20,  21,  22,  23,  24,  25,
         26,  27,  28,  30,  31,  33,  34,  36,  37,  38,  39,  41,  42,
         44,  46,  47,  49,  51,  53,  54,  56,  58,  60,  62,  64,  66,
         68,  70,  72,  74,  76,  79,  82,  85,  88,  91,  94,  98, 102,
        106, 110, 115, 120, 125, 130, 135, 141, 147, 153, 159, 165, 171,
        178, 185, 193, 202, 211, 232, 243, 254, 255
    };
    return (float) tab[std::clamp (rate, 0, 99)] * 0.5634f;
}

inline float ratioFromCoarseFine (int coarse, int fine)
{
    coarse = std::clamp (coarse, 0, 31);
    fine   = std::clamp (fine,   0, 99);
    const float base = (coarse == 0) ? 0.5f : (float) coarse;
    return base * (1.0f + (float) fine / 100.0f);
}

inline float fixedHzFromCoarseFine (int coarse, int fine)
{
    const int decade = std::clamp (coarse, 0, 31) & 3;
    return std::pow (10.0f, (float) decade + (float) std::clamp (fine, 0, 99) / 100.0f);
}

inline float detuneCents (int detune)
{
    return ((float) std::clamp (detune, 0, 14) - 7.0f) * 1.7f;
}

class Tuning
{
public:
    Tuning() { reset(); }

    void reset()
    {
        for (int n = 0; n < 128; ++n)
            hz_[n] = 440.0f * std::exp2 (((float) n - 69.0f) / 12.0f);
        active_ = false;
    }

    bool isActive() const { return active_ || (bool) provider_; }

    void setNoteHz (int note, float hz)
    {
        if (note < 0 || note > 127 || ! (hz > 0.0f)) return;
        hz_[note] = hz;
        active_ = true;
    }

    void setFrequencyProvider (std::function<double (int)> fn)
    {
        provider_ = std::move (fn);
    }

    void setNoteFilter (std::function<bool (int)> fn)
    {
        filter_ = std::move (fn);
    }

    bool shouldFilterNote (int note) const
    {
        if (const auto* t = ::aquanode::tuning::current())
            return note >= 0 && note < 128 && ! t->mapped[note];
        return filter_ && filter_ (note);
    }

    float noteToHz (int note) const
    {
        note = std::clamp (note, 0, 127);

        if (const auto* t = ::aquanode::tuning::current())
            return (float) t->hz[note];

        if (provider_)
        {
            const double f = provider_ (note);
            if (f > 0.0) return (float) f;
        }
        return hz_[note];
    }

    float noteToHz (float note) const
    {
        const float clamped = std::clamp (note, 0.0f, 127.0f);
        const int   lo = (int) std::floor (clamped);
        const int   hi = std::min (lo + 1, 127);
        const float t  = clamped - (float) lo;

        if (t <= 0.0f) return noteToHz (lo);

        const float a = std::log2 (noteToHz (lo));
        const float b = std::log2 (noteToHz (hi));
        return std::exp2 (a + (b - a) * t);
    }

    bool applyMtsSysex (const uint8_t* d, int len)
    {

        if (len < 6 || d[0] != 0xF0) return false;
        if (d[1] != 0x7E && d[1] != 0x7F) return false;
        if (d[3] != 0x08) return false;

        switch (d[4])
        {
            case 0x01: return applyBulkDump (d, len);
            case 0x02: return applySingleNotes (d, len);
            case 0x08: return applyOctave (d, len, false);
            case 0x09: return applyOctave (d, len, true);
            default:   return false;
        }
    }

private:

    static bool decodeNote (const uint8_t* p, float& hzOut)
    {
        if (p[0] == 0x7F && p[1] == 0x7F && p[2] == 0x7F) return false;

        const int   semitone = p[0] & 0x7F;
        const int   frac14   = ((p[1] & 0x7F) << 7) | (p[2] & 0x7F);
        const float cents    = (float) frac14 / 16384.0f;

        hzOut = 440.0f * std::exp2 (((float) semitone + cents - 69.0f) / 12.0f);
        return true;
    }

    bool applyBulkDump (const uint8_t* d, int len)
    {

        const int base = 6 + 16;
        if (len < base + 128 * 3) return false;

        for (int n = 0; n < 128; ++n)
        {
            float hz;
            if (decodeNote (d + base + n * 3, hz))
                hz_[n] = hz;
        }
        active_ = true;
        return true;
    }

    bool applySingleNotes (const uint8_t* d, int len)
    {

        if (len < 7) return false;

        const int count = d[6];
        const int base  = 7;
        if (len < base + count * 4) return false;

        for (int i = 0; i < count; ++i)
        {
            const uint8_t* e = d + base + i * 4;
            const int key = e[0] & 0x7F;
            float hz;
            if (decodeNote (e + 1, hz))
                hz_[key] = hz;
        }
        active_ = true;
        return true;
    }

    bool applyOctave (const uint8_t* d, int len, bool twoByte)
    {

        const int base = 8;
        const int need = base + (twoByte ? 24 : 12);
        if (len < need + 1) return false;

        float cents[12];
        for (int i = 0; i < 12; ++i)
        {
            if (twoByte)
            {
                const int v = ((d[base + i * 2] & 0x7F) << 7) | (d[base + i * 2 + 1] & 0x7F);
                cents[i] = ((float) v - 8192.0f) * (100.0f / 8192.0f);
            }
            else
            {
                cents[i] = (float) ((int) (d[base + i] & 0x7F) - 64);
            }
        }

        for (int n = 0; n < 128; ++n)
            hz_[n] = 440.0f * std::exp2 (((float) n - 69.0f) / 12.0f
                                          + cents[n % 12] / 1200.0f);
        active_ = true;
        return true;
    }

    float hz_[128];
    bool  active_ { false };
    std::function<double (int)> provider_;
    std::function<bool (int)>   filter_;
};

class OperatorEnv
{
public:
    void reset (float startDb)
    {
        currentDb_ = startDb;
        stage_ = 0;
        released_ = false;
        finished_ = false;
    }

    void configure (const uint8_t rates[4], const uint8_t levels[4], float rateOffset)
    {
        for (int i = 0; i < 4; ++i)
        {
            rates_[i]    = rateToDbPerSecond ((float) rates[i] + rateOffset);
            targetsDb_[i] = levelToDb ((int) levels[i]);
        }
    }

    void keyOn()
    {
        stage_ = 0;
        released_ = false;
        finished_ = false;
    }

    void keyOff()
    {
        if (released_) return;
        released_ = true;
        stage_ = 3;
    }

    bool finished() const { return finished_; }
    float levelDb()  const { return currentDb_; }

    float tick (float dt)
    {
        if (finished_)
            return -kEgRangeDb;

        const float target = targetsDb_[stage_];
        const float rate   = rates_[stage_];

        if (currentDb_ < target)
        {

            static constexpr float kAttackFloorDb = -kEgRangeDb * (1.0f - 1716.0f / 3840.0f);
            if (currentDb_ < kAttackFloorDb)
                currentDb_ = kAttackFloorDb;

            const float norm  = std::clamp ((currentDb_ + kEgRangeDb) / kEgRangeDb, 0.0f, 1.0f);
            const float boost = 2.0f + 15.0f * (1.0f - norm);
            currentDb_ += rate * boost * dt;
            if (currentDb_ >= target) { currentDb_ = target; advance(); }
        }
        else if (currentDb_ > target)
        {
            currentDb_ -= rate * dt;
            if (currentDb_ <= target) { currentDb_ = target; advance(); }
        }
        else
        {
            advance();
        }

        currentDb_ = std::clamp (currentDb_, -kEgRangeDb, 0.0f);

        if (released_ && currentDb_ <= silenceDb() + 0.25f)
            finished_ = true;

        return currentDb_;
    }

private:
    void advance()
    {
        if (released_)
        {

            if (targetsDb_[3] <= silenceDb() + 0.25f)
                finished_ = true;
            return;
        }
        if (stage_ < 2) ++stage_;
    }

    float rates_[4]     { 0, 0, 0, 0 };
    float targetsDb_[4] { 0, 0, 0, 0 };
    float currentDb_ { -kEgRangeDb };
    int   stage_ { 0 };
    bool  released_ { false };
    bool  finished_ { true };
};

class PitchEnv
{
public:
    void configure (const uint8_t rates[4], const uint8_t levels[4])
    {
        for (int i = 0; i < 4; ++i)
        {
            rates_[i]   = pitchEgRate ((int) rates[i]);
            targets_[i] = pitchEgSemitones ((int) levels[i]);
        }
        idle_ = true;
        for (int i = 0; i < 4; ++i)
            if (std::abs (targets_[i]) > 0.001f) idle_ = false;
    }

    bool isIdle() const { return idle_; }

    void keyOn()  { stage_ = 0; released_ = false; current_ = targets_[3]; }
    void keyOff() { released_ = true; stage_ = 3; }

    float tick (float dt)
    {
        if (idle_) return 0.0f;

        const float target = targets_[stage_];
        const float step   = rates_[stage_] * dt;

        if (current_ < target)      { current_ = std::min (target, current_ + step); }
        else if (current_ > target) { current_ = std::max (target, current_ - step); }

        if (std::abs (current_ - target) < 1.0e-4f && ! released_ && stage_ < 2)
            ++stage_;

        return current_;
    }

private:
    float rates_[4]   { 0, 0, 0, 0 };
    float targets_[4] { 0, 0, 0, 0 };
    float current_ { 0.0f };
    int   stage_ { 0 };
    bool  released_ { false };
    bool  idle_ { true };
};

struct AlgoDef
{
    uint8_t modMask[kNumOps];
    uint8_t carrierMask;
    uint8_t feedbackSrc;
    uint8_t feedbackDst;
    uint8_t numCarriers;
};

static const AlgoDef kAlgorithms[32] = {
     { { 0x02, 0x00, 0x08, 0x10, 0x20, 0x00 }, 0x05, 5, 5, 2 },
     { { 0x02, 0x00, 0x08, 0x10, 0x20, 0x00 }, 0x05, 1, 1, 2 },
     { { 0x02, 0x04, 0x00, 0x10, 0x20, 0x00 }, 0x09, 5, 5, 2 },
     { { 0x02, 0x04, 0x00, 0x10, 0x20, 0x00 }, 0x09, 3, 5, 2 },
     { { 0x02, 0x00, 0x08, 0x00, 0x20, 0x00 }, 0x15, 5, 5, 3 },
     { { 0x02, 0x00, 0x08, 0x00, 0x20, 0x00 }, 0x15, 4, 5, 3 },
     { { 0x02, 0x00, 0x18, 0x00, 0x20, 0x00 }, 0x05, 5, 5, 2 },
     { { 0x02, 0x00, 0x18, 0x00, 0x20, 0x00 }, 0x05, 3, 3, 2 },
     { { 0x02, 0x00, 0x18, 0x00, 0x20, 0x00 }, 0x05, 1, 1, 2 },
     { { 0x02, 0x04, 0x00, 0x30, 0x00, 0x00 }, 0x09, 2, 2, 2 },
     { { 0x02, 0x04, 0x00, 0x30, 0x00, 0x00 }, 0x09, 5, 5, 2 },
     { { 0x02, 0x00, 0x38, 0x00, 0x00, 0x00 }, 0x05, 1, 1, 2 },
     { { 0x02, 0x00, 0x38, 0x00, 0x00, 0x00 }, 0x05, 5, 5, 2 },
     { { 0x02, 0x00, 0x08, 0x30, 0x00, 0x00 }, 0x05, 5, 5, 2 },
     { { 0x02, 0x00, 0x08, 0x30, 0x00, 0x00 }, 0x05, 1, 1, 2 },
     { { 0x16, 0x00, 0x08, 0x00, 0x20, 0x00 }, 0x01, 5, 5, 1 },
     { { 0x16, 0x00, 0x08, 0x00, 0x20, 0x00 }, 0x01, 1, 1, 1 },
     { { 0x0E, 0x00, 0x00, 0x10, 0x20, 0x00 }, 0x01, 2, 2, 1 },
     { { 0x02, 0x04, 0x00, 0x20, 0x20, 0x00 }, 0x19, 5, 5, 3 },
     { { 0x04, 0x04, 0x00, 0x30, 0x00, 0x00 }, 0x0B, 2, 2, 3 },
     { { 0x04, 0x04, 0x00, 0x20, 0x20, 0x00 }, 0x1B, 2, 2, 4 },
     { { 0x02, 0x00, 0x20, 0x20, 0x20, 0x00 }, 0x1D, 5, 5, 4 },
     { { 0x00, 0x04, 0x00, 0x20, 0x20, 0x00 }, 0x1B, 5, 5, 4 },
     { { 0x00, 0x00, 0x20, 0x20, 0x20, 0x00 }, 0x1F, 5, 5, 5 },
     { { 0x00, 0x00, 0x00, 0x20, 0x20, 0x00 }, 0x1F, 5, 5, 5 },
     { { 0x00, 0x04, 0x00, 0x30, 0x00, 0x00 }, 0x0B, 5, 5, 3 },
     { { 0x00, 0x04, 0x00, 0x30, 0x00, 0x00 }, 0x0B, 2, 2, 3 },
     { { 0x02, 0x00, 0x08, 0x10, 0x00, 0x00 }, 0x25, 4, 4, 3 },
     { { 0x00, 0x00, 0x08, 0x00, 0x20, 0x00 }, 0x17, 5, 5, 4 },
     { { 0x00, 0x00, 0x08, 0x10, 0x00, 0x00 }, 0x27, 4, 4, 4 },
     { { 0x00, 0x00, 0x00, 0x00, 0x20, 0x00 }, 0x1F, 5, 5, 5 },
     { { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 }, 0x3F, 5, 5, 6 },
};

class SineTable
{
public:
    static constexpr int kBits = 11;
    static constexpr int kSize = 1 << kBits;

    SineTable()
    {
        for (int i = 0; i <= kSize; ++i)
            t_[i] = std::sin (kTwoPi * (float) i / (float) kSize);
    }

    inline float operator() (float cycles) const
    {
        cycles -= std::floor (cycles);
        const float x = cycles * (float) kSize;
        const int   i = (int) x;
        const float f = x - (float) i;
        return t_[i] + (t_[i + 1] - t_[i]) * f;
    }

private:
    float t_[kSize + 1];
};

inline const SineTable& sineTable()
{
    static const SineTable instance;
    return instance;
}

struct PatchCache
{
    struct Op
    {
        uint8_t rates[4]  { 99, 99, 99, 99 };
        uint8_t levels[4] { 99, 99, 99, 0  };

        float   ratio      { 1.0f };
        float   fixedHz    { 0.0f };
        float   detuneMul  { 1.0f };

        int     outputUnits{ 127 };
        int     rateScale  { 0 };
        int     velSens    { 0 };
        float   amDepthDb  { 0.0f };

        int     breakPoint { 39 };
        int     leftDepth  { 0 }, rightDepth { 0 };
        int     leftCurve  { 0 }, rightCurve { 0 };
    };

    Op  ops[kNumOps];
    int algorithm { 0 };
    int feedback  { 0 };
    bool oscKeySync { true };

    uint8_t pitchRates[4]  { 99, 99, 99, 99 };
    uint8_t pitchLevels[4] { 50, 50, 50, 50 };

    float lfoHz        { 1.0f };
    float lfoHold      { 0.0f };
    float lfoFade      { 0.0f };
    int   lfoWave      { 0 };
    bool  lfoKeySync   { false };
    float lfoPitchDepth{ 0.0f };
    float lfoAmpDepth  { 0.0f };
    float pmsSemis     { 0.0f };

    int   transpose    { 24 };

    float feedbackGain { 0.0f };

    void build (const uint8_t vced[kVcedSize]);
};

inline void PatchCache::build (const uint8_t v[kVcedSize])
{

    for (int opIndex = 0; opIndex < kNumOps; ++opIndex)
    {
        const int block = 5 - opIndex;
        const uint8_t* p = v + block * 21;
        Op& o = ops[opIndex];

        for (int i = 0; i < 4; ++i) o.rates[i]  = p[0 + i];
        for (int i = 0; i < 4; ++i) o.levels[i] = p[4 + i];

        o.breakPoint = (int) p[8];
        o.leftDepth  = p[9];
        o.rightDepth = p[10];
        o.leftCurve  = p[11] & 3;
        o.rightCurve = p[12] & 3;
        o.rateScale  = p[13] & 7;
        o.amDepthDb  = amsDb (p[14] & 3);
        o.velSens    = p[15] & 7;
        o.outputUnits = scaleOutLevel ((int) p[16]);

        const bool fixedMode = (p[17] & 1) != 0;
        if (fixedMode)
        {
            o.fixedHz = fixedHzFromCoarseFine (p[18], p[19]);
            o.ratio   = 1.0f;
        }
        else
        {
            o.fixedHz = 0.0f;
            o.ratio   = ratioFromCoarseFine (p[18], p[19]);
        }

        o.detuneMul = std::exp2 (detuneCents (p[20]) / 1200.0f);
    }

    for (int i = 0; i < 4; ++i) pitchRates[i]  = v[126 + i];
    for (int i = 0; i < 4; ++i) pitchLevels[i] = v[130 + i];

    algorithm  = std::clamp ((int) v[134], 0, 31);
    feedback   = std::clamp ((int) v[135], 0, 7);
    oscKeySync = (v[136] & 1) != 0;

    lfoHz          = lfoSpeedToHz ((int) v[137]);
    lfoDelayTimes ((int) v[138], lfoHold, lfoFade);
    lfoPitchDepth  = (float) std::clamp ((int) v[139], 0, 99) / 99.0f;

    lfoAmpDepth    = std::pow ((float) std::clamp ((int) v[140], 0, 99) / 99.0f, 2.9f);
    lfoKeySync     = (v[141] & 1) != 0;
    lfoWave        = std::clamp ((int) v[142], 0, 5);
    pmsSemis       = pmsSemitones ((int) v[143]);
    transpose      = std::clamp ((int) v[144], 0, 48);

    feedbackGain = (feedback == 0) ? 0.0f
                                   : kModCycles * std::exp2 ((float) feedback - 7.0f);
}

struct Functions
{
    bool  mono           { false };

    float portamentoTau   { 0.0f };
    float portamentoDelay { 0.0f };

    bool  portaFollow    { false };

    bool  glissando      { false };

    float bendRange      { 2.0f };

    int   bendStep       { 0 };

    float masterTuneCents{ 0.0f };

    struct Assign
    {
        float range { 1.0f };
        bool  pitch { true };
        bool  amp   { false };
        bool  egBias{ false };
    };

    Assign modWheel;
    Assign foot      { 1.0f, false, false, false };
    Assign breath    { 1.0f, false, false, false };
    Assign aftertouch{ 1.0f, false, false, false };
};

inline float bendSemitones (float wheel, const Functions& fn)
{
    if (fn.bendStep <= 0)
        return wheel * fn.bendRange;

    constexpr float kDeadZone = 0.02f;
    const float a = std::abs (wheel);
    if (a < kDeadZone)
        return 0.0f;

    const int step  = std::clamp (fn.bendStep, 1, 12);
    const int steps = 12 / step;
    const int n     = std::clamp ((int) std::ceil (a * 12.0f / (float) step - 1.0e-4f), 1, steps);
    return (wheel < 0.0f ? -1.0f : 1.0f) * (float) (n * step);
}

inline void portamentoTimeToGlide (int time, float& tau, float& delay)
{
    static constexpr float kTau[34] = {
        0.0005f, 0.0130f, 0.0167f, 0.0192f, 0.0217f, 0.0241f, 0.0279f, 0.0327f,
        0.0368f, 0.0406f, 0.0476f, 0.0502f, 0.0565f, 0.0621f, 0.0675f, 0.0770f,
        0.0864f, 0.0958f, 0.1081f, 0.1221f, 0.1421f, 0.1598f, 0.1830f, 0.2049f,
        0.2319f, 0.2640f, 0.3077f, 0.3367f, 0.4120f, 0.4649f, 0.6207f, 0.7443f,
        1.2434f, 3.7914f };
    static constexpr float kDelay[34] = {
        0.0000f, 0.0011f, 0.0015f, 0.0019f, 0.0019f, 0.0019f, 0.0019f, 0.0019f,
        0.0019f, 0.0028f, 0.0028f, 0.0042f, 0.0042f, 0.0057f, 0.0057f, 0.0057f,
        0.0063f, 0.0082f, 0.0090f, 0.0102f, 0.0114f, 0.0144f, 0.0178f, 0.0204f,
        0.0207f, 0.0237f, 0.0297f, 0.0334f, 0.0401f, 0.0443f, 0.0565f, 0.0675f,
        0.1170f, 0.3235f };

    time = std::clamp (time, 0, 99);
    if (time == 0) { tau = 0.0f; delay = 0.0f; return; }
    const float x = (float) time / 3.0f;
    const int   i = std::min ((int) x, 32);
    const float t = x - (float) i;
    tau   = std::exp (std::log (kTau[i]) + (std::log (kTau[i + 1]) - std::log (kTau[i])) * t);
    delay = kDelay[i] + (kDelay[i + 1] - kDelay[i]) * t;
}

struct ModContext
{
    float sampleRate   { 48000.0f };
    float dt           { 0.0f };
    float bendSemis    { 0.0f };
    float lfoPitch     { 0.0f };
    float pitchDepthAdd{ 0.0f };
    float lfoAmp       { 0.0f };
    float ampBias      { 0.0f };
    const Tuning* tuning { nullptr };
    float egHold       { 0.0f };
};

class NoteState
{
public:
    bool  active()   const { return active_; }
    bool  released() const { return released_; }
    int   note()     const { return note_; }
    uint32_t age()   const { return age_; }

    int   channel()  const { return channel_; }
    void  setChannel (int ch) { channel_ = ch; }

    void start (const PatchCache& p, int midiNote, int velocity, uint32_t stamp,
                float glideFromNote)
    {
        note_     = midiNote;
        age_      = stamp;
        active_   = true;
        released_ = false;
        sustained_ = false;

        glideNote_ = (glideFromNote >= 0.0f) ? glideFromNote : (float) midiNote;
        glideHold_ = -1.0f;

        for (int i = 0; i < kNumOps; ++i)
        {
            const auto& o = p.ops[i];

            if (p.oscKeySync)
                phase_[i] = 0.0f;

            env_[i].configure (o.rates, o.levels,
                               rateScaleOffset (o.rateScale, midiNote));
            env_[i].reset (-kEgRangeDb);
            env_[i].keyOn();

            gain_[i] = 0.0f;
        }

        velocity_ = velocity;

        pitchEnv_.configure (p.pitchRates, p.pitchLevels);
        pitchEnv_.keyOn();

        fb1_ = fb2_ = 0.0f;
    }

    void retrigger (const PatchCache& p, int midiNote, int velocity, uint32_t stamp)
    {

        const float from = pitchNow_;
        start (p, midiNote, velocity, stamp, from);
    }

    void keyOff (bool sustainPedalDown)
    {
        if (sustainPedalDown) { sustained_ = true; return; }
        release();
    }

    void release()
    {
        if (released_) return;
        released_ = true;
        sustained_ = false;
        for (auto& e : env_) e.keyOff();
        pitchEnv_.keyOff();
    }

    void releaseIfSustained() { if (sustained_) release(); }

    bool heldBySustain() const { return active_ && ! released_ && sustained_; }
    void followTo (int midiNote) { note_ = midiNote; glideHold_ = -1.0f; }

    void kill() { active_ = false; }

    float opLevelDb (int i) const
    {
        const float g = gain_[i];
        return g > 1.0e-6f ? 20.0f * std::log10 (g) : -120.0f;
    }

    bool renderBlock (float* out, int numSamples,
                      const PatchCache& p, const Functions& fn, const ModContext& mc)
    {
        if (! active_) return false;

        const AlgoDef& alg = kAlgorithms[p.algorithm];

        pitchEnv_.configure (p.pitchRates, p.pitchLevels);
        const float pitchEg = pitchEnv_.tick (mc.dt);

        if (fn.portamentoTau > 0.0f && glideNote_ != (float) note_)
        {
            if (glideHold_ < 0.0f)
                glideHold_ = fn.portamentoDelay;

            if (glideHold_ > 0.0f)
            {
                glideHold_ = std::max (0.0f, glideHold_ - mc.dt);
            }
            else
            {
                const float k = 1.0f - std::exp (-mc.dt / fn.portamentoTau);
                glideNote_ += ((float) note_ - glideNote_) * k;
                if (std::abs ((float) note_ - glideNote_) < 0.001f)
                    glideNote_ = (float) note_;
            }
        }
        else
        {
            glideNote_ = (float) note_;
        }

        const float transposeSemis = (float) (p.transpose - 24);
        const float pitchDepth     = std::clamp (p.lfoPitchDepth + mc.pitchDepthAdd, 0.0f, 1.0f);
        const float lfoPitchSemis  = mc.lfoPitch * pitchDepth * p.pmsSemis;

        pitchNow_ = glideNote_;

        const float heardNote  = fn.glissando ? std::round (glideNote_) : glideNote_;
        const float tunedNote  = heardNote + transposeSemis;
        const float continuous = pitchEg + mc.bendSemis + lfoPitchSemis;

        const float rootHz = (mc.tuning != nullptr)
                               ? mc.tuning->noteToHz (tunedNote)
                               : 440.0f * std::exp2 ((tunedNote - 69.0f) / 12.0f);

        const float baseHz = rootHz * std::exp2 (continuous / 12.0f + fn.masterTuneCents / 1200.0f);

        const float amDepth = std::clamp (p.lfoAmpDepth + mc.ampBias, 0.0f, 1.0f);
        const float amUnit  = std::max (mc.lfoAmp * amDepth, mc.egHold);

        float targetGain[kNumOps];
        float inc[kNumOps];
        bool  anyAudible = false;

        for (int i = 0; i < kNumOps; ++i)
        {
            const auto& o = p.ops[i];

            env_[i].configure (o.rates, o.levels, rateScaleOffset (o.rateScale, note_));
            const float egDb = env_[i].tick (mc.dt);

            const int scaled = std::min (127, o.outputUnits
                                   + keyScaleUnits (note_, o.breakPoint,
                                                    o.leftDepth,  o.rightDepth,
                                                    o.leftCurve,  o.rightCurve));
            const float staticDb = unitsToDb (scaled) + velocityDb (velocity_, o.velSens);

            const float db = staticDb + egDb - amUnit * o.amDepthDb;
            targetGain[i] = (db <= silenceDb()) ? 0.0f : dbToGain (std::min (db, 6.0f));

            if (targetGain[i] > 1.0e-5f) anyAudible = true;

            const float hz = (o.fixedHz > 0.0f) ? o.fixedHz * o.detuneMul
                                                : baseHz * o.ratio * o.detuneMul;
            inc[i] = hz / mc.sampleRate;
        }

        bool allFinished = true;
        for (const auto& e : env_) if (! e.finished()) allFinished = false;
        if (allFinished && ! anyAudible)
        {
            active_ = false;
            return false;
        }

        const float rcp = 1.0f / (float) numSamples;
        float gainStep[kNumOps];
        for (int i = 0; i < kNumOps; ++i)
            gainStep[i] = (targetGain[i] - gain_[i]) * rcp;

        const auto& sine = sineTable();

        const float carrierAtten = 1.0f / (float) alg.numCarriers;

        for (int n = 0; n < numSamples; ++n)
        {
            float opOut[kNumOps];
            float mix = 0.0f;

            for (int i = kNumOps - 1; i >= 0; --i)
            {
                float mod = 0.0f;

                const uint8_t mask = alg.modMask[i];
                if (mask != 0)
                    for (int s = i + 1; s < kNumOps; ++s)
                        if (mask & (1u << s))
                            mod += opOut[s];

                mod *= kModCycles;

                if (i == alg.feedbackDst && p.feedbackGain > 0.0f)
                    mod += (fb1_ + fb2_) * 0.5f * p.feedbackGain;

                phase_[i] += inc[i];
                if (phase_[i] >= 1.0f) phase_[i] -= std::floor (phase_[i]);

                gain_[i] += gainStep[i];
                float s = sine (phase_[i] + mod) * gain_[i];

                const bool isCarrier = (alg.carrierMask & (1u << i)) != 0;
                if (isCarrier) s *= carrierAtten;

                opOut[i] = s;

                if (i == alg.feedbackSrc)
                {
                    fb2_ = fb1_;
                    fb1_ = s;
                }

                if (isCarrier) mix += s;
            }

            out[n] += mix * kOpFullScale;
        }

        for (int i = 0; i < kNumOps; ++i)
            gain_[i] = targetGain[i];

        return true;
    }

private:
    int channel_ { 0 };
    float    phase_[kNumOps]     { 0, 0, 0, 0, 0, 0 };
    float    gain_[kNumOps]      { 0, 0, 0, 0, 0, 0 };
    OperatorEnv env_[kNumOps];
    PitchEnv pitchEnv_;

    float    fb1_ { 0.0f }, fb2_ { 0.0f };

    int      note_ { 60 };
    int      velocity_ { 0 };
    float    glideNote_ { 60.0f };
    float    glideHold_ { -1.0f };
    float    pitchNow_  { 60.0f };
    uint32_t age_ { 0 };
    bool     active_ { false };
    bool     released_ { false };
    bool     sustained_ { false };
};

class NativeEngine
{
public:
    NativeEngine()
    {
        uint8_t init[kVcedSize];
        defaultVced (init);
        patch_.build (init);
        std::memcpy (vced_, init, kVcedSize);
    }

    void prepare (double sampleRate)
    {
        sampleRate_ = (sampleRate > 0.0) ? (float) sampleRate : 48000.0f;
        allNotesOff (true);
    }

    void setFunctions (const Functions& f) { fn_ = f; }
    const Functions& functions() const { return fn_; }

    void setMemoryProtect (bool on) { memoryProtect_ = on; }

    void setDcBlockHz (float hz) { dcHz_ = std::clamp (hz, 0.0f, 20.0f); }

    void setMpe (bool on) { mpe_ = on; }

    Tuning&       tuning()       { return tuning_; }
    const Tuning& tuning() const { return tuning_; }

    void setVoice (const uint8_t vced[kVcedSize])
    {
        std::memcpy (vced_, vced, kVcedSize);
        patch_.build (vced_);
    }

    void setParam (int vcedOffset, int value)
    {
        if (vcedOffset < 0 || vcedOffset >= kVcedSize) return;
        vced_[vcedOffset] = (uint8_t) std::clamp (value, 0, 127);
        patch_.build (vced_);
    }

    const uint8_t* vced() const { return vced_; }

    void pushMidi (const uint8_t* d, int len)
    {
        if (d == nullptr || len < 1) return;

        const uint8_t status = d[0];

        if (status == 0xF0)  { handleSysex (d, len); return; }
        if (status <  0x80)  return;

        const uint8_t type = status & 0xF0;
        const int  ch     = mpe_ ? (int) (status & 0x0F) + 1 : 1;
        const bool member = ch >= 2 && ch <= 16;
        noteChannel_ = member ? ch : 0;

        switch (type)
        {
            case 0x90:
                if (len >= 3 && d[2] > 0) { noteOn (d[1] & 0x7F, d[2] & 0x7F); break; }
                if (len >= 2)             { noteOff (d[1] & 0x7F); }
                break;

            case 0x80:
                if (len >= 2) noteOff (d[1] & 0x7F);
                break;

            case 0xB0:
                if (len >= 3) controlChange (d[1] & 0x7F, d[2] & 0x7F);
                break;

            case 0xE0:
                if (len >= 3)
                {
                    const int raw = ((int) (d[2] & 0x7F) << 7) | (int) (d[1] & 0x7F);
                    const float b = ((float) raw - 8192.0f) / 8192.0f;
                    if (member) chanBend_[(size_t) ch] = b;
                    else        bend_ = b;
                }
                break;

            case 0xD0:
                if (len >= 2)
                {
                    const float a = (float) (d[1] & 0x7F) / 127.0f;
                    if (member) chanPress_[(size_t) ch] = a;
                    else        aftertouch_ = a;
                }
                break;

            case 0xA0:
                if (len >= 3) aftertouch_ = (float) (d[2] & 0x7F) / 127.0f;
                break;

            default: break;
        }
    }

    void allNotesOff (bool immediate = false)
    {
        for (auto& n : notes_)
        {
            if (immediate) n.kill();
            else           n.release();
        }
        if (immediate)
        {
            heldCount_ = 0;
            sustain_ = false;
            filtered_.fill (false);
        }
    }

    void render (float* out, int numSamples)
    {
        std::memset (out, 0, sizeof (float) * (size_t) numSamples);

        int done = 0;
        while (done < numSamples)
        {
            const int n = std::min (kCtrlBlock, numSamples - done);
            renderControlBlock (out + done, n);
            done += n;
        }

        applyDcBlock (out, numSamples);
    }

    void getLcd (char l1[17], char l2[17]) const
    {
        writePadded (l1, lcd1_);
        writePadded (l2, lcd2_);
    }

    void setLcd (const char* line1, const char* line2)
    {
        std::snprintf (lcd1_, sizeof (lcd1_), "%s", line1 ? line1 : "");
        std::snprintf (lcd2_, sizeof (lcd2_), "%s", line2 ? line2 : "");
    }

    bool debugOpLevels (float dbOut[kNumOps]) const
    {
        for (const auto& v : notes_)
            if (v.active())
            {
                for (int i = 0; i < kNumOps; ++i) dbOut[i] = v.opLevelDb (i);
                return true;
            }
        return false;
    }

    int activeNotes() const
    {
        int n = 0;
        for (const auto& v : notes_) if (v.active()) ++n;
        return n;
    }

    static void defaultVced (uint8_t v[kVcedSize])
    {
        std::memset (v, 0, kVcedSize);

        for (int block = 0; block < kNumOps; ++block)
        {
            uint8_t* p = v + block * 21;
            p[0] = p[1] = p[2] = p[3] = 99;
            p[4] = p[5] = p[6] = 99; p[7] = 0;
            p[8]  = 39;
            p[9]  = p[10] = 0;
            p[11] = p[12] = 0;
            p[13] = 0;
            p[14] = 0;
            p[15] = 0;
            p[16] = (block == 5) ? 99 : 0;
            p[17] = 0;
            p[18] = 1; p[19] = 0;
            p[20] = 7;
        }

        v[126] = v[127] = v[128] = v[129] = 99;
        v[130] = v[131] = v[132] = v[133] = 50;
        v[134] = 0;
        v[135] = 0;
        v[136] = 1;
        v[137] = 35;
        v[138] = 0;
        v[139] = 0;
        v[140] = 0;
        v[141] = 1;
        v[142] = 0;
        v[143] = 3;
        v[144] = 24;

        const char* name = "INIT VOICE";
        for (int i = 0; i < 10; ++i) v[145 + i] = (uint8_t) name[i];
    }

private:
    static constexpr int kCtrlBlock = 32;

    void noteOn (int note, int velocity)
    {

        if (tuning_.shouldFilterNote (note))
        {
            filtered_[(size_t) (note & 0x7F)] = true;
            return;
        }
        filtered_[(size_t) (note & 0x7F)] = false;

        ++stamp_;

        if (heldCount_ == 0)
            lfoAge_ = 0.0f;
        if (patch_.lfoKeySync)
            lfoPhase_ = 0.0f;

        ++heldCount_;

        const bool glide = fn_.portamentoTau > 0.0f;

        if (fn_.mono)
        {

            for (auto& v : notes_)
            {
                if (v.active() && ! v.released())
                {
                    v.retrigger (patch_, note, velocity, stamp_);
                    v.setChannel (noteChannel_);
                    lastNote_ = (float) note;
                    return;
                }
            }

            auto& v = notes_[0];
            v.start (patch_, note, velocity, stamp_,
                     (glide && fn_.portaFollow) ? lastNote_ : -1.0f);
            v.setChannel (noteChannel_);
            lastNote_ = (float) note;
            return;
        }

        if (glide && fn_.portaFollow)
            for (auto& v : notes_)
                if (v.heldBySustain())
                    v.followTo (note);

        NoteState* slot = allocate();
        if (slot == nullptr) return;
        slot->start (patch_, note, velocity, stamp_,
                     glide ? lastNote_ : -1.0f);
        slot->setChannel (noteChannel_);
        lastNote_ = (float) note;
    }

    void noteOff (int note)
    {

        if (filtered_[(size_t) (note & 0x7F)])
        {
            filtered_[(size_t) (note & 0x7F)] = false;
            return;
        }

        if (heldCount_ > 0) --heldCount_;
        for (auto& v : notes_)
            if (v.active() && ! v.released() && v.note() == note
                 && (noteChannel_ == 0 || v.channel() == noteChannel_))
                v.keyOff (sustain_);
    }

    void controlChange (int cc, int value)
    {
        const float x = (float) value / 127.0f;
        switch (cc)
        {
            case 1:   modWheel_ = x; break;
            case 2:   breath_   = x; break;
            case 4:   foot_     = x; break;
            case 64:
                sustain_ = (value >= 64);
                if (! sustain_)
                    for (auto& v : notes_) v.releaseIfSustained();
                break;
            case 120: allNotesOff (true);  break;
            case 121:
                if (noteChannel_ != 0)
                {
                    chanBend_[(size_t) noteChannel_] = 0.0f;
                    chanPress_[(size_t) noteChannel_] = -1.0f;
                    break;
                }
                modWheel_ = breath_ = foot_ = aftertouch_ = 0.0f;
                bend_ = 0.0f;
                sustain_ = false;
                break;
            case 123: allNotesOff (false); heldCount_ = 0; break;
            default: break;
        }
    }

    void handleSysex (const uint8_t* d, int len)
    {

        if (len >= 2 && (d[1] == 0x7E || d[1] == 0x7F))
        {
            tuning_.applyMtsSysex (d, len);
            return;
        }

        if (len < 5 || d[1] != 0x43) return;

        const uint8_t sub = d[2] & 0xF0;

        if (sub == 0x10 && len >= 7)
        {

            if (((d[3] >> 2) & 0x1F) != 0) return;
            const int param = ((int) (d[3] & 0x03) << 7) | (int) (d[4] & 0x7F);
            if (param < kVcedSize)
                setParam (param, d[5] & 0x7F);
            return;
        }

        if (sub == 0x00 && len >= 163 && d[3] == 0x00)
        {

            if (memoryProtect_) return;

            uint8_t v[kVcedSize];
            std::memcpy (v, d + 6, kVcedSize);
            setVoice (v);
        }
    }

    NoteState* allocate()
    {
        for (auto& v : notes_) if (! v.active()) return &v;

        NoteState* best = nullptr;
        for (auto& v : notes_)
            if (v.released() && (best == nullptr || v.age() < best->age()))
                best = &v;

        if (best == nullptr)
            for (auto& v : notes_)
                if (best == nullptr || v.age() < best->age())
                    best = &v;

        if (best != nullptr) best->kill();
        return best;
    }

    float lfoValue() const
    {
        const float p = lfoPhase_;
        switch (patch_.lfoWave)
        {
            case 0:  return (p < 0.5f) ? (4.0f * p - 1.0f) : (3.0f - 4.0f * p);
            case 1:  return 1.0f - 2.0f * p;
            case 2:  return 2.0f * p - 1.0f;
            case 3:  return (p < 0.5f) ? 1.0f : -1.0f;
            case 4:  return std::sin (kTwoPi * p);
            default: return sampleHold_;
        }
    }

    void advanceLfo (float dt)
    {
        const float inc = patch_.lfoHz * dt;
        lfoPhase_ += inc;
        while (lfoPhase_ >= 1.0f)
        {
            lfoPhase_ -= 1.0f;

            rng_ = rng_ * 1664525u + 1013904223u;
            sampleHold_ = (float) ((rng_ >> 9) & 0xFFFF) / 32767.5f - 1.0f;
        }

        lfoAge_ += dt;
        if (lfoAge_ < patch_.lfoHold)                 lfoFadeGain_ = 0.0f;
        else if (patch_.lfoFade <= 0.0f)              lfoFadeGain_ = 1.0f;
        else lfoFadeGain_ = std::min (1.0f, (lfoAge_ - patch_.lfoHold) / patch_.lfoFade);
    }

    void renderControlBlock (float* out, int numSamples)
    {
        const float dt = (float) numSamples / sampleRate_;
        advanceLfo (dt);

        auto contribution = [] (float value, const Functions::Assign& a, bool dest)
        {
            return dest ? value * a.range : 0.0f;
        };

        const float pitchCtl = contribution (modWheel_,   fn_.modWheel,   fn_.modWheel.pitch)
                             + contribution (foot_,       fn_.foot,       fn_.foot.pitch)
                             + contribution (breath_,     fn_.breath,     fn_.breath.pitch)
                             + contribution (aftertouch_, fn_.aftertouch, fn_.aftertouch.pitch);

        const float ampCtl   = contribution (modWheel_,   fn_.modWheel,   fn_.modWheel.amp)
                             + contribution (foot_,       fn_.foot,       fn_.foot.amp)
                             + contribution (breath_,     fn_.breath,     fn_.breath.amp)
                             + contribution (aftertouch_, fn_.aftertouch, fn_.aftertouch.amp);

        auto hold = [] (float value, const Functions::Assign& a)
        {
            return a.egBias ? a.range * (1.0f - value) : 0.0f;
        };
        const float holdCtl  = hold (modWheel_, fn_.modWheel) + hold (foot_, fn_.foot)
                             + hold (breath_, fn_.breath)     + hold (aftertouch_, fn_.aftertouch);

        ModContext mc;
        mc.sampleRate = sampleRate_;
        mc.dt         = dt;
        mc.bendSemis  = bendSemitones (bend_, fn_);
        mc.lfoAmp     = std::clamp ((lfoValue() * 0.5f + 0.5f) * lfoFadeGain_, 0.0f, 1.0f);
        mc.ampBias    = std::clamp (ampCtl,  0.0f, 1.0f);
        mc.tuning     = &tuning_;
        mc.egHold     = std::clamp (holdCtl, 0.0f, 1.0f);

        mc.lfoPitch      = lfoValue() * lfoFadeGain_;
        mc.pitchDepthAdd = std::clamp (pitchCtl, 0.0f, 1.0f);

        auto withPressure = [&] (ModContext c, float at)
        {
            const float dAt = at - aftertouch_;
            const auto& a = fn_.aftertouch;
            if (a.pitch) c.pitchDepthAdd = std::clamp (pitchCtl + dAt * a.range, 0.0f, 1.0f);
            if (a.amp)   c.ampBias       = std::clamp (ampCtl   + dAt * a.range, 0.0f, 1.0f);
            if (a.egBias) c.egHold       = std::clamp (holdCtl  - dAt * a.range, 0.0f, 1.0f);
            return c;
        };

        for (auto& v : notes_)
            if (v.active())
            {
                const int ch = v.channel();
                if (ch >= 2 && ch <= 16)
                {
                    ModContext own = chanPress_[(size_t) ch] >= 0.0f ? withPressure (mc, chanPress_[(size_t) ch]) : mc;
                    own.bendSemis += chanBend_[(size_t) ch] * 48.0f;
                    v.renderBlock (out, numSamples, patch_, fn_, own);
                }
                else
                    v.renderBlock (out, numSamples, patch_, fn_, mc);
            }
    }

    void applyDcBlock (float* out, int numSamples)
    {
        if (dcHz_ > 0.0f)
        {
            const float a = 1.0f - std::exp (-kTwoPi * dcHz_ / sampleRate_);
            for (int i = 0; i < numSamples; ++i)
            {
                dc_ += a * (out[i] - dc_);
                out[i] -= dc_;
            }
        }
        else if (dc_ != 0.0f)
        {
            const float decay = std::exp (-1.0f / (0.010f * sampleRate_));
            for (int i = 0; i < numSamples; ++i)
            {
                dc_ *= decay;
                out[i] -= dc_;
            }
            if (std::abs (dc_) < 1.0e-9f) dc_ = 0.0f;
        }
    }

    static void writePadded (char dst[17], const char* src)
    {
        int i = 0;
        for (; i < 16 && src[i] != 0; ++i)
        {
            const unsigned char c = (unsigned char) src[i];
            dst[i] = (c < 32 || c > 126) ? ' ' : (char) c;
        }
        for (; i < 16; ++i) dst[i] = ' ';
        dst[16] = 0;
    }

    PatchCache patch_;
    Functions  fn_;
    Tuning     tuning_;
    uint8_t    vced_[kVcedSize] {};

    NoteState  notes_[kMaxNotes];
    uint32_t   stamp_ { 0 };
    int        heldCount_ { 0 };

    std::array<bool, 128> filtered_ {};
    float      lastNote_ { 60.0f };

    float sampleRate_ { 48000.0f };

    float lfoPhase_    { 0.0f };
    float lfoAge_      { 1.0e6f };
    float lfoFadeGain_ { 1.0f };
    float sampleHold_  { 0.0f };
    uint32_t rng_ { 0x1234567u };

    float bend_ { 0.0f }, modWheel_ { 0.0f }, breath_ { 0.0f };
    float foot_ { 0.0f }, aftertouch_ { 0.0f };
    bool  sustain_ { false };

    bool  mpe_ { false };
    int   noteChannel_ { 0 };
    std::array<float, 17> chanBend_ {};
    std::array<float, 17> chanPress_ = [] { std::array<float, 17> a {}; a.fill (-1.0f); return a; }();

    bool  memoryProtect_ { false };
    float dcHz_ { 0.0f };
    float dc_   { 0.0f };

    char lcd1_[24] { "VDX7 NATIVE FM" };
    char lcd2_[24] { "NO ROM LOADED" };
};

}
