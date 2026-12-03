#pragma once
// Aquanode Modular - Aqua Vibrio

#include "ModuleCore.h"

class ChorusModule : public aquanode::SynthModule
{
public:

    enum ParamIndex { pRate = 0, pDepth, pBaseDelay, pSpread, pDryWet, pVoices, pLfoShape };

    void prepare (double sr) override;
    void reset() override
    {
        for (int c = 0; c < 2; ++c)
            std::fill (line[c].begin(), line[c].end(), 0.0f);
        writePos = 0;
        lfoPhase = 0.0;
    }
    void processSample (const aquanode::StereoFrame* inputs, aquanode::StereoFrame* outputs) override;

private:
    std::vector<float> line[2];
    int writePos { 0 };
    double lfoPhase { 0.0 };
};
