#pragma once
// Aquanode Modular - Aqua Vibrio

#include "ModuleCore.h"

class ADelaySRModule : public aquanode::SynthModule
{
public:

    enum ParamIndex { pTime = 0, pTapVolume, pAttack, pRelease, pDryWet, pMode,
                      pRatio, pModRate, pModDepth };

    void prepare (double sr) override;
    void reset() override
    {
        for (int c = 0; c < 2; ++c)
            std::fill (line[c].begin(), line[c].end(), 0.0f);
        writePos = 0;
        cyclePhase = 0.0;
        hardPPTap = 0;
        smoothedDelay = 100.0;
    }
    void processSample (const aquanode::StereoFrame* inputs, aquanode::StereoFrame* outputs) override;

private:
    static float tapEnvelope (float phase, float atkFrac, float relFrac);

    std::vector<float> line[2];
    int writePos { 0 };
    double cyclePhase { 0.0 };
    double smoothedDelay { 100.0 };
    double smoothedDelayR { 100.0 };
    double modPhase { 0.0 };
    int hardPPTap { 0 };
};
