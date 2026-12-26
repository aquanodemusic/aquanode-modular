#pragma once
// Aquanode Modular - Aqua Vibrio

#include <JuceHeader.h>
#include "../EmbeddedModules/ModuleCore.h"

namespace aquavibrio
{

class VibrioDistortionModule : public aquanode::SynthModule
{
public:
    enum ParamIndex { pCurve = 0, pDrive, pTone, pHighCut, pDryWet, pLevel };

    aquanode::VoiceMode voiceMode() const override { return aquanode::VoiceMode::Flexible; }

    void prepare (double sr) override
    {
        aquanode::SynthModule::prepare (sr);
        reset();
    }

    void reset() override
    {
        for (auto& lane : state)
            lane = {};
    }

    void voiceReset (int voice) override
    {
        if (voice >= 0 && voice < aquanode::kMaxVoices)
            state[(size_t) voice] = {};
    }

    void processVoiceSample (int voice, const aquanode::StereoFrame* inputs,
                             aquanode::StereoFrame* outputs) override
    {
        render (voice, inputs, outputs);
    }

    void processSample (const aquanode::StereoFrame* inputs,
                        aquanode::StereoFrame* outputs) override
    {
        render (aquanode::kMaxVoices, inputs, outputs);
    }

private:
    struct LaneState
    {
        float lowpass [2] { 0.0f, 0.0f };
        float highpass[2] { 0.0f, 0.0f };
        float hold    [2] { 0.0f, 0.0f };
        int   holdCount[2] { 0, 0 };
    };

    void render (int lane, const aquanode::StereoFrame* inputs, aquanode::StereoFrame* outputs);

    float shape (int curve, float x, int channel, LaneState& s, float tone);

    std::array<LaneState, aquanode::kMaxVoices + 1> state {};
};

}
