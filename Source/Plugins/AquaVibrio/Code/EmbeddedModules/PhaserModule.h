#pragma once
// Aquanode Modular - Aqua Vibrio

#include "ModuleCore.h"

class PhaserModule : public aquanode::SynthModule
{
public:

    enum ParamIndex { pRate = 0, pDepth, pCentre, pFeedback, pDryWet, pStages, pSpread };
    static constexpr int maxStages = 12;

    void prepare (double sr) override;
    void reset() override
    {
        for (int c = 0; c < 2; ++c)
        {
            lastOut[c] = 0.0f;
            for (auto& s : apState[c]) s = 0.0f;
        }
        lfoPhase = 0.0;
    }
    void processSample (const aquanode::StereoFrame* inputs, aquanode::StereoFrame* outputs) override;

private:
    float apState[2][maxStages] {};
    float lastOut[2] {};
    double lfoPhase { 0.0 };
};
