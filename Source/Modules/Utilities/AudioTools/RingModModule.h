#pragma once

#include "../../Core/ModuleCore.h"

// Ring Mod - multiplies input A by input B. Depth blends from clean A
// (0%) to full ring modulation (100%), i.e. classic AM in between.
// Flexible: per-voice when fed per-voice, so two per-voice oscillators
// ring-modulate per note. B reads as silence when unpatched.
// Inputs: 0 = In A (Audio), 1 = In B (Audio). Output: 0 = Audio Out.
class RingModModule : public aquanode::SynthModule
{
public:
    // (7.5.0) Carrier: In B as before, or a sine of its own at Carrier Hz that Key Track can
    // move with the keys (100 % with Carrier Hz at 261.6: the note played), in place of In B
    enum ParamIndex { pDepth = 0, pLevel, pCarrier, pCarrierHz, pKeyTrack, pKeySource };

    aquanode::VoiceMode voiceMode() const override { return aquanode::VoiceMode::Flexible; }

    void reset() override { for (auto& p : carrierPhase) p = 0.0; }
    void voiceReset (int v) override { if (v >= 0 && v < aquanode::kMaxVoices) carrierPhase[(size_t) v] = 0.0; }

    void processVoiceSample (int v, const aquanode::StereoFrame* inputs, aquanode::StereoFrame* outputs) override
    {
        const float d = param (pDepth) * 0.01f;
        const float level = param (pLevel);
        if (param (pCarrier) > 0.5f)
        {
            auto& ph = carrierPhase[(size_t) juce::jlimit (0, aquanode::kMaxVoices, globalLane ? aquanode::kMaxVoices : v)];
            const float b = (float) std::sin (ph * juce::MathConstants<double>::twoPi);
            ph += (double) (param (pCarrierHz) * keyTrackRatio (keyVoiceOf (v), param (pKeyTrack), (int) param (pKeySource))) / sampleRate;
            ph -= std::floor (ph);
            for (int c = 0; c < 2; ++c)
                outputs[0][(size_t) c] = inputs[0][(size_t) c] * ((1.0f - d) + d * b) * level;
            return;
        }
        const bool bConnected = isInputConnected (1);   // unpatched B = unity (pass-through)
        for (int c = 0; c < 2; ++c)
        {
            const float a = inputs[0][(size_t) c];
            const float b = bConnected ? inputs[1][(size_t) c] : 1.0f;
            outputs[0][(size_t) c] = a * ((1.0f - d) + d * b) * level;
        }
    }

    void processSample (const aquanode::StereoFrame* inputs, aquanode::StereoFrame* outputs) override
    {
        globalLane = true;
        processVoiceSample (0, inputs, outputs);
        globalLane = false;
    }

private:
    std::array<double, aquanode::kMaxVoices + 1> carrierPhase {};
};
