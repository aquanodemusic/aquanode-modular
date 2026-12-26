#pragma once
// Aquanode Modular - Aqua Vibrio

#include "ModuleCore.h"

class FormantFilterModule : public aquanode::SynthModule
{
public:
    static constexpr int kFormants = 3;
    static constexpr int kVowels = 5;

    enum ParamIndex { pVowel = 0, pSize, pResonance, pVowelMod, pDryWet, pLevel,
                      pPoles, pSlope, pShapeL, pShapeR };

    static constexpr int kMaxPoles = 4;

    aquanode::VoiceMode voiceMode() const override { return aquanode::VoiceMode::Flexible; }

    void prepare (double sr) override
    {
        SynthModule::prepare (sr);
        reset();
    }

    void reset() override
    {
        for (int i = 0; i < kNumLanes; ++i)
            clearLane (i);
    }

    void voiceReset (int voice) override { clearLane (voice); }

    void processVoiceSample (int voice, const aquanode::StereoFrame* inputs,
                             aquanode::StereoFrame* outputs) override
    {
        renderLane (voice, inputs, outputs);
    }

    void processSample (const aquanode::StereoFrame* inputs,
                        aquanode::StereoFrame* outputs) override
    {
        renderLane (aquanode::kMaxVoices, inputs, outputs);
    }

private:
    static constexpr int kNumLanes = aquanode::kMaxVoices + 1;

    void renderLane (int lane, const aquanode::StereoFrame* inputs,
                     aquanode::StereoFrame* outputs);

    void clearLane (int lane)
    {
        if (lane < 0 || lane >= kNumLanes)
            return;
        for (int ch = 0; ch < 2; ++ch)
            for (int f = 0; f < kFormants; ++f)
                for (int p = 0; p < kMaxPoles; ++p)
                    low[lane][ch][f][p] = band[lane][ch][f][p] = 0.0f;
    }

    float low  [kNumLanes][2][kFormants][kMaxPoles] {};
    float band [kNumLanes][2][kFormants][kMaxPoles] {};
};
