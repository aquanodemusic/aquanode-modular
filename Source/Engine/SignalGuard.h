#pragma once
// (7.5.4) SignalGuard - keeps a feedback loop that runs away from silencing the patch.
//
// A loop with more than unity gain grows until the numbers run out: infinity,
// then NaN. One NaN in a filter, a delay line or a reverb stays there for good
// (NaN times anything is NaN), so the patch was silent even after the loop was
// unplugged. Two small guards, both on the audio thread:
//
//   contain()   what comes out of a module is always a real number, and no larger
//               than a wall far above anything a patch plays at - so nothing that
//               goes into one ever is either. A module whose own maths broke is
//               reset, alone and at once - a few times at most (Resets).
//   LoopGuard   a feedback cable whose loop runs away acts as hardware does at
//               its supply rails: it rounds off and does not pass DC
//
// Both are the Patch menu's Keep Feedback Loops Audible. Off, the outputs are only
// looked at, not touched: the engine plays bit for bit as it did before there was a
// guard, and knows whether a loop broke something by the time it is switched on.
//
// The switch acts from the next block on, both ways. Off only lifts the guard: what goes
// round the loop stays as it is and runs on without one. (It is not started anew: a loop
// may well sound long after what started it has stopped, and would fall silent.) On,
// what broke is built anew, and the keys still held are struck again.
//
// The bits are read as integers on purpose: a compiler told to relax the maths
// (-ffast-math, /fp:fast, Xcode's "Relax IEEE Compliance") may take
// std::isfinite for always true, this it cannot.
#include "../Modules/Core/ModuleCore.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace aquanode::guard
{
    constexpr std::int32_t kInfinityBits = 0x7f800000;

    // the bits of |x|: they sort as the values do, infinity and NaN above every number
    inline std::int32_t magnitudeBits (float x) noexcept
    {
        std::int32_t b;
        std::memcpy (&b, &x, sizeof (b));
        return b & 0x7fffffff;
    }

    // the walls: audio +60 dBFS, control signals a million (no knob spans more)
    constexpr float kAudioWall = 1000.0f, kModWall = 1.0e6f;

    // all of a module's outputs within the lower wall (and so real numbers)? This
    // runs for every module on every sample: one integer compare a value
    inline bool allWithinWall (const StereoFrame* out, int numOut) noexcept
    {
        constexpr std::int32_t wallBits = 0x447a0000;   // magnitudeBits (kAudioWall)
        int past = 0;
        for (int i = 0; i < numOut; ++i)
            past |= (int) (magnitudeBits (out[i][0]) > wallBits) | (int) (magnitudeBits (out[i][1]) > wallBits);
        return past == 0;
    }

    // some were not: is one past its own wall, or no number at all? (looks, touches nothing)
    inline bool isBeyond (const StereoFrame* out, int numOut, std::uint32_t audioMask) noexcept
    {
        for (int i = 0; i < numOut; ++i)
        {
            const auto wall = magnitudeBits (i < 32 && ((audioMask >> i) & 1u) != 0 ? kAudioWall : kModWall);
            if (magnitudeBits (out[i][0]) > wall || magnitudeBits (out[i][1]) > wall)
                return true;
        }
        return false;
    }

    // some were not: held to their wall (bit i of audioMask: output i carries audio).
    // False where one was NaN or infinity - all of them are silent then
    inline bool contain (StereoFrame* out, int numOut, std::uint32_t audioMask) noexcept
    {
        for (int i = 0; i < numOut; ++i)
        {
            const float wall = i < 32 && ((audioMask >> i) & 1u) != 0 ? kAudioWall : kModWall;
            for (auto& x : out[i])
            {
                if (magnitudeBits (x) >= kInfinityBits)
                {
                    std::fill (out, out + numOut, StereoFrame { 0.0f, 0.0f });
                    return false;
                }
                x = std::min (wall, std::max (-wall, x));
            }
        }
        return true;
    }

    //==========================================================================
    // How often a module that breaks may be reset: at once, and if it breaks again not
    // before a tenth of a second, a second, ten seconds later. After that no more: a
    // module that cannot be mended stays silent instead of breaking and being reset
    // round and round. An edit (a knob, a cable, undo) gives it its tries back.
    struct Resets
    {
        static constexpr int kMost = 4;
        int used { 0 };
        long long next { 0 };   // the sample clock from which the next one is allowed

        bool take (long long now, double sampleRate) noexcept
        {
            constexpr double rest[kMost] { 0.1, 1.0, 10.0, 0.0 };
            if (used >= kMost || now < next)
                return false;
            next = now + (long long) (rest[used++] * sampleRate);
            return true;
        }
    };

    // An Aquanode inside the patch (a nested one, the engines of Fruit DAW and
    // PhraseMaker) plays within the outer one's block, on its thread: where the outer
    // patch has the guard switched off, it is off in there too, and what breaks in there
    // is known out here
    struct Outside { bool off { false }, broke { false }; };
    inline Outside& outside() noexcept { static thread_local Outside o; return o; }

    //==========================================================================
    // One feedback cable (audio into audio). A loop that behaves passes bit for
    // bit as it is, so it sounds exactly as before. The guard steps in when
    //   - it passes kKnee (+18 dBFS): it is running away. The cable rounds off
    //     toward kCeiling (+24 dBFS) and takes off the DC. Rounding off alone is
    //     not enough: a short loop then sits still at the ceiling - silence too.
    //     Once the loop has calmed down the guard lets go within seconds.
    //   - it stands still at a DC level (a clipper or folder in the loop caught
    //     the runaway first, and the loop is stuck at its limit): the cable takes
    //     off the DC from then on, until the patch is wired differently.
    struct LoopGuard
    {
        static constexpr float kKnee = 8.0f, kCeiling = 16.0f;
        static constexpr float kCornerHz = 20.0f, kLetGoSeconds = 0.3f;
        // stuck: a mean above kStuckLevel with less than a tenth of it moving, for kStuckSeconds
        static constexpr float kStuckLevel = 0.5f, kStuckSeconds = 0.25f, kMeanSeconds = 0.05f;

        struct Coeffs
        {
            float dc { 0.0f }, letGo { 0.0f }, mean { 0.0f };
            int stuckSamples { 0 };
            explicit Coeffs (double sampleRate) noexcept
                : dc (1.0f - std::exp (-juce::MathConstants<float>::twoPi * kCornerHz / (float) sampleRate)),
                  letGo (std::exp (-1.0f / (kLetGoSeconds * (float) sampleRate))),
                  mean (1.0f - std::exp (-1.0f / (kMeanSeconds * (float) sampleRate))),
                  stuckSamples ((int) (kStuckSeconds * sampleRate)) {}
        };

        struct Lane
        {
            float dc[2] {}, mean[2] {}, ripple[2] {};
            float amount { 0.0f };   // 0 the cable as it is .. 1 the guard at work
            int still { 0 };
            bool stuck { false };
        };
        std::array<Lane, (size_t) kMaxVoices + 1> lanes {};   // [0] the global lane, [1 + v] each voice

        void reset() noexcept { lanes.fill ({}); }

        StereoFrame process (int lane, StereoFrame x, const Coeffs& c) noexcept
        {
            auto& s = lanes[(size_t) lane];
            bool standing = false;
            for (size_t ch = 0; ch < 2; ++ch)
            {
                const float d = x[ch] - s.mean[ch];
                s.mean[ch] += c.mean * d;
                s.ripple[ch] += c.mean * (d * d - s.ripple[ch]);
                standing = standing || (std::abs (s.mean[ch]) > kStuckLevel
                                        && s.ripple[ch] < 0.01f * s.mean[ch] * s.mean[ch]);
            }
            s.still = standing ? std::min (s.still + 1, 1 << 30) : 0;
            if (s.still > c.stuckSamples)
                s.stuck = true;

            if (s.stuck || std::max (std::abs (x[0]), std::abs (x[1])) > kKnee)
                s.amount = 1.0f;
            else if (s.amount == 0.0f)
                return x;
            else if ((s.amount *= c.letGo) < 1.0e-4f)
            {
                s.amount = s.dc[0] = s.dc[1] = 0.0f;
                return x;
            }

            for (size_t ch = 0; ch < 2; ++ch)
            {
                s.dc[ch] += c.dc * (x[ch] - s.dc[ch]);
                x[ch] = round (x[ch] - s.amount * s.dc[ch]);
            }
            return x;
        }

        static float round (float x) noexcept
        {
            const float a = std::abs (x);
            if (a <= kKnee) return x;
            return std::copysign (kKnee + (kCeiling - kKnee) * std::tanh ((a - kKnee) / (kCeiling - kKnee)), x);
        }
    };
}
