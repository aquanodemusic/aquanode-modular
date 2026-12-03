#pragma once
// Aquanode Modular - Aqua Vibrio

#include "ModuleCore.h"

class WaveshaperModule : public aquanode::SynthModule
{
public:
    enum ParamIndex { pDrive = 0, pOut, pDryWet, pShape };

    aquanode::VoiceMode voiceMode() const override { return aquanode::VoiceMode::Flexible; }

    void processVoiceSample (int, const aquanode::StereoFrame* inputs, aquanode::StereoFrame* outputs) override
    {
        const float drive = param (pDrive);
        const float outLevel = param (pOut);
        const float wet = param (pDryWet) * 0.01f;
        const int shape = (int) param (pShape);

        for (int c = 0; c < 2; ++c)
        {
            const float in = inputs[0][(size_t) c];
            const float x = in * drive;
            float y;
            switch (shape)
            {
                case 1:  y = std::sin (x * juce::MathConstants<float>::halfPi); break;
                case 2:  y = juce::jlimit (-1.0f, 1.0f, x); break;
                case 3:  y = std::abs (std::tanh (x)) * 2.0f - 1.0f; break;
                default: y = std::tanh (x); break;
            }
            outputs[0][(size_t) c] = (in * (1.0f - wet) + y * wet) * outLevel;
        }
    }

    void processSample (const aquanode::StereoFrame* inputs, aquanode::StereoFrame* outputs) override
    {
        processVoiceSample (0, inputs, outputs);
    }
};
