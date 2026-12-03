#pragma once
// Aquanode Modular - Aqua Vibrio

#include "ModuleCore.h"

class GranulationModule : public aquanode::SynthModule
{
public:

    enum ParamIndex { pGrains = 0, pSize, pPosition, pSpray, pWindow,
                      pPitch, pPitchDisp, pStereo, pDryWet, pFreeze };
    static constexpr int maxGrains = 24;
    static constexpr double maxWindowSeconds = 5.0;

    void prepare (double sr) override;
    void reset() override;
    void processSample (const aquanode::StereoFrame* inputs, aquanode::StereoFrame* outputs) override;

private:
    struct Grain
    {
        bool active { false };
        double pos { 0.0 };
        double inc { 1.0 };
        int age { 0 };
        int length { 1 };
        float gainL { 1.0f }, gainR { 1.0f };
    };

    std::vector<float> bufL, bufR;
    juce::int64 writePos { 0 };
    double spawnCounter { 0.0 };
    Grain grains [maxGrains];
    juce::Random random;
};
