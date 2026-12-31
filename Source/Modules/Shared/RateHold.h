#pragma once

#include "../Core/ModuleCore.h"

// (7.6.1) The Sample Rate knob of the Sampler, the Multipart Sampler and the Granulator.
//   Lo-Fi   the sound is read that often a second and held in between, as an old sampler's converter does:
//           the pitch stays, the top folds back
//   Speed   the clock itself: the sound runs slower and lower with it
// Right up (48 kHz) it is out of the way.
namespace aquanode
{
    struct RateHold
    {
        static constexpr float kTop = 48000.0f;
        float phase { 1.0f }, held[2] {}, before[2] {};

        void reset() { *this = {}; }

        static ParamSpec knob (int row) { return makeRotary ("sampleRate", "Sample Rate", 200.0f, kTop, kTop, row, "Hz", true); }
        static ParamSpec mode (int row) { return makeCombo ("rateMode", "Rate Mode", { "Lo-Fi", "Speed" }, 0, row, 2); }
        static bool full (float hz) { return hz > kTop - 50.0f; }
        static double speed (float hz, float mode) { return mode > 0.5f && ! full (hz) ? (double) hz / kTop : 1.0; }

        // Lo-Fi, once per sample; the steps land between two samples, so the knob sweeps smoothly
        void process (float& l, float& r, float hz, double sampleRate) noexcept
        {
            const float x[2] { l, r };
            const float step = hz / (float) sampleRate;
            if (full (hz) || step >= 1.0f)
            {
                for (int c = 0; c < 2; ++c) held[c] = before[c] = x[c];
                phase = 1.0f;
                return;
            }
            phase += step;
            float y[2] { held[0], held[1] };
            if (phase >= 1.0f)
            {
                phase -= std::floor (phase);
                const float since = juce::jmin (1.0f, phase / step);       // how long ago, in samples, it was read
                for (int c = 0; c < 2; ++c)
                {
                    const float now = x[c] + (before[c] - x[c]) * since;
                    y[c] = held[c] + (now - held[c]) * since;               // (its part of this sample)
                    held[c] = now;
                }
            }
            before[0] = x[0]; before[1] = x[1];
            l = y[0]; r = y[1];
        }
    };
}
