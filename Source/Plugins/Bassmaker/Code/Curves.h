#pragma once
// Aquanode Modular - Bassmaker: what its knobs mean.
//
// The numbers are readings: a 1990s analogue bass module was played note by note with one knob moved at a
// time, and its sound measured (MEASUREMENTS.md). Nothing here comes from its firmware or its memory.

#include <algorithm>
#include <cmath>
#include <iterator>

namespace bassmaker::curve
{
    inline float clamp (float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

    struct Point { float x, y; };

    template <size_t N>
    float line (const Point (&t)[N], float x)
    {
        if (! (x > t[0].x)) return t[0].y;
        for (size_t i = 1; i < N; ++i)
            if (x <= t[i].x)
                return t[i - 1].y + (t[i].y - t[i - 1].y) * (x - t[i - 1].x) / (t[i].x - t[i - 1].x);
        return t[N - 1].y;
    }

    // the same between logarithms (times, frequencies)
    template <size_t N>
    float lineLog (const Point (&t)[N], float x)
    {
        if (! (x > t[0].x)) return t[0].y;
        for (size_t i = 1; i < N; ++i)
            if (x <= t[i].x)
                return t[i - 1].y * std::pow (t[i].y / t[i - 1].y, (x - t[i - 1].x) / (t[i].x - t[i - 1].x));
        return t[N - 1].y;
    }

    //=== the filter ===========================================================
    // Its control: the knob, plus a tenth of its turn for every octave above C3 (nothing changes below C2)
    inline float keyControl (float note) { return (std::max (note, 36.0f) - 48.0f) / 120.0f; }

    // 24 dB: the corner over that control. An octave per tenth in the middle; it runs out at both ends.
    inline float cutoff24 (float x)
    {
        static const Point t[] = { { -0.10f, 52.0f }, { -0.05f, 56.2f }, { 0.0f, 62.5f }, { 0.05f, 70.5f }, { 0.10f, 85.0f }, { 0.15f, 104.5f },
                                   { 0.20f, 136.0f }, { 0.25f, 180.0f }, { 0.30f, 252.0f }, { 0.35f, 350.0f }, { 0.40f, 505.0f },
                                   { 0.45f, 724.0f }, { 0.50f, 1050.0f }, { 0.55f, 1510.0f }, { 0.60f, 2180.0f }, { 0.65f, 3110.0f },
                                   { 0.70f, 4350.0f }, { 0.75f, 6050.0f }, { 0.80f, 8300.0f }, { 0.85f, 11000.0f }, { 0.90f, 14000.0f },
                                   { 0.95f, 16000.0f }, { 1.05f, 17500.0f } };
        return lineLog (t, x);
    }
    // 12 dB: the same control moves it half as far, and it never closes; the resonance opens it a little
    inline float cutoff12 (float x, float res)
    {
        return std::min (17000.0f, 765.0f * std::exp2 (6.0f * std::max (x, -0.35f) + 1.2f * res));
    }

    // The damping of the stage that rings. Under zero (24 dB, from about nine tenths of the knob) it sings by itself -
    // less and less towards the top of its range.
    inline float damping24 (float res)
    {
        static const Point t[] = { { 0.0f, 1.98f }, { 0.1f, 1.70f }, { 0.2f, 1.40f }, { 0.3f, 1.10f }, { 0.4f, 0.80f }, { 0.5f, 0.535f },
                                   { 0.6f, 0.30f }, { 0.65f, 0.20f }, { 0.75f, 0.085f }, { 0.82f, 0.002f }, { 0.86f, -0.025f }, { 0.9f, -0.031f }, { 1.0f, -0.034f } };
        return line (t, res);
    }
    constexpr float dampingPerHertz = 7.0e-6f;
    inline float damping12 (float res, float hertz)
    {
        static const Point t[] = { { 0.0f, 1.37f }, { 0.1f, 1.28f }, { 0.2f, 1.18f }, { 0.3f, 1.05f }, { 0.4f, 0.90f }, { 0.5f, 0.76f },
                                   { 0.6f, 0.64f }, { 0.7f, 0.53f }, { 0.8f, 0.41f }, { 0.9f, 0.31f }, { 1.0f, 0.21f } };
        static const Point byCorner[] = { { 2500.0f, 0.98f }, { 7000.0f, 1.09f }, { 11000.0f, 1.0f }, { 14000.0f, 0.86f }, { 17000.0f, 0.64f } };
        return line (t, res) * line (byCorner, hertz);
    }
    // the second stage of the 24 dB filter sits a little higher and only leans towards ringing
    inline float secondDamping (float res)
    {
        static const Point t[] = { { 0.0f, 1.86f }, { 0.3f, 1.46f }, { 0.5f, 1.21f }, { 0.65f, 0.87f }, { 0.75f, 0.66f }, { 0.82f, 0.72f }, { 1.0f, 0.68f } };
        return line (t, res);
    }
    constexpr float secondRatio = 1.08f;
    constexpr float stageLimit = 0.185f;     // what the second stage takes at most
    // how the ringing stage's swing holds itself back
    constexpr float selfLimit = 0.6f;

    // turning the resonance up turns the oscillators down
    inline float inputGain (float res, bool steep)
    {
        static const Point t24[] = { { 0.0f, 1.4f }, { 0.1f, 0.0f }, { 0.2f, -2.0f }, { 0.3f, -4.1f }, { 0.4f, -6.2f }, { 0.5f, -6.9f }, { 0.65f, -8.2f },
                                     { 0.75f, -8.3f }, { 0.82f, -7.0f }, { 0.9f, -6.6f }, { 1.0f, -7.3f } };
        static const Point t12[] = { { 0.0f, 0.0f }, { 0.1f, -0.9f }, { 0.2f, -2.4f }, { 0.3f, -4.3f }, { 0.4f, -6.7f }, { 0.5f, -7.35f },
                                     { 0.6f, -8.05f }, { 0.7f, -8.8f }, { 0.8f, -9.5f }, { 0.9f, -10.4f }, { 1.0f, -11.4f } };
        return std::pow (10.0f, (steep ? line (t24, res) : line (t12, res)) / 20.0f);
    }

    constexpr float envToFilter = 0.9f;     // envelope 2, of the knob's whole travel
    // the LFO: further still, right up (finer around the middle than the original's)
    inline float lfoToFilter (float amount) { return 1.1f * amount * (0.35f + 0.65f * std::abs (amount)); }

    //=== the oscillators ======================================================
    constexpr float sawLevel = 0.245f, pulseLevel = 0.275f;     // top to bottom
    constexpr float envToPitch = 8.0f;                           // semitones
    inline float lfoToPitch (float amount) { return 3.8f * amount * (0.35f + 0.65f * std::abs (amount)); }
    inline float detuneCents (float v) { return 400.0f * v * (0.08f + 0.92f * v * v); }   // fine around the middle
    inline float duty (float width) { return 0.58f + 0.195f * width; }

    //=== the envelopes ========================================================
    // They run in straight lines, up and down: this long from end to end
    inline float attackSeconds (float k)
    {
        static const Point t[] = { { 0.0f, 0.005f }, { 0.1f, 0.0075f }, { 0.2f, 0.014f }, { 0.3f, 0.028f }, { 0.4f, 0.0605f }, { 0.5f, 0.126f },
                                   { 0.6f, 0.262f }, { 0.7f, 0.575f }, { 0.8f, 1.245f }, { 0.9f, 2.68f }, { 1.0f, 5.85f } };
        return lineLog (t, k);
    }
    inline float decaySeconds (float k)
    {
        static const Point t[] = { { 0.0f, 0.0046f }, { 0.1f, 0.0085f }, { 0.2f, 0.0180f }, { 0.3f, 0.038f }, { 0.35f, 0.0600f }, { 0.4f, 0.0830f }, { 0.45f, 0.1155f }, { 0.5f, 0.172f },
                                   { 0.55f, 0.266f }, { 0.6f, 0.392f }, { 0.65f, 0.605f }, { 0.7f, 0.890f }, { 0.75f, 1.38f }, { 0.8f, 2.035f }, { 0.9f, 4.65f }, { 1.0f, 10.8f } };
        return lineLog (t, k);
    }
    // the amplifier turns that line into decibels: 54 of them, evenly, and the last bit down to nothing
    inline float amplifier (float level) { return std::expm1 (6.27f * level) / std::expm1 (6.27f); }
    // envelope 2 holds where its sustain knob stands, envelope 1 higher, so that the knob is even to the ear
    inline float sustain1 (float k)
    {
        static const Point t[] = { { 0.0f, 0.0f }, { 0.05f, 0.096f }, { 0.1f, 0.273f }, { 0.15f, 0.386f }, { 0.2f, 0.478f }, { 0.3f, 0.592f }, { 0.4f, 0.669f }, { 0.5f, 0.7365f },
                                   { 0.6f, 0.799f }, { 0.7f, 0.857f }, { 0.8f, 0.914f }, { 0.85f, 0.944f }, { 0.9f, 0.97f }, { 0.95f, 0.996f }, { 1.0f, 1.0f } };
        return line (t, k);
    }
    constexpr float amplifierRise = 0.0085f, amplifierFall = 0.0035f;   // seconds from nothing to full and back, at best
    constexpr float couplingHz = 25.0f;     // the capacitor behind it (two of them with the 24 dB filter)
    constexpr float velocityDb = 31.2f;     // the softest note, with the knob right up

    //=== LFO, glide ===========================================================
    inline float lfoHertz (float k)
    {
        static const Point t[] = { { 0.05f, 0.04f }, { 0.10f, 0.09f }, { 0.15f, 0.19f }, { 0.20f, 0.357f }, { 0.25f, 0.547f }, { 0.30f, 0.777f },
                                   { 0.35f, 1.048f }, { 0.40f, 1.452f }, { 0.45f, 1.95f }, { 0.50f, 2.69f }, { 0.55f, 3.72f }, { 0.60f, 5.10f },
                                   { 0.65f, 6.94f }, { 0.70f, 9.40f }, { 0.75f, 13.0f }, { 0.80f, 17.8f }, { 0.85f, 23.0f }, { 0.90f, 31.2f },
                                   { 0.95f, 41.5f }, { 1.0f, 52.0f } };
        return k < 0.025f ? 0.0f : lineLog (t, k);
    }
    // its depth is still for a quarter of this time, then comes in until the end of it
    inline float lfoDelaySeconds (float k) { return k < 0.02f ? 0.0f : 0.0377f * std::exp2 (7.63f * k); }

    inline float glideTau (float k)
    {
        static const Point t[] = { { 0.02f, 0.001f }, { 0.1f, 0.004f }, { 0.2f, 0.024f }, { 0.3f, 0.062f }, { 0.4f, 0.112f }, { 0.5f, 0.18f },
                                   { 0.6f, 0.262f }, { 0.7f, 0.362f }, { 0.8f, 0.48f }, { 0.9f, 0.61f }, { 1.0f, 0.75f } };
        return k < 0.02f ? 0.0f : lineLog (t, k);
    }
}
