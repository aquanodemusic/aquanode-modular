#pragma once
// Aquanode Modular - Aqua Vibrio

#include "ModuleCore.h"

class ReverbModule : public aquanode::SynthModule
{
public:

    enum ParamIndex { pRoomSize = 0, pDecay, pDamping, pPreDelay, pDryWet, pFeedback, pColour };

    void prepare (double sr) override;
    void reset() override
    {
        reverb.reset();
        for (int c = 0; c < 2; ++c)
            std::fill (preLine[c].begin(), preLine[c].end(), 0.0f);
        writePos = 0;
    }
    void blockStart() override;
    void processSample (const aquanode::StereoFrame* inputs, aquanode::StereoFrame* outputs) override;

private:
    juce::Reverb reverb;
    std::vector<float> preLine[2];
    int writePos { 0 };

    float tilt[2] { 0.0f, 0.0f };
};
