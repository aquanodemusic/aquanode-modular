#pragma once
// Aquanode Modular - Rotary

#include "../../Core/ModuleCore.h"
#include "../../Shared/RotaryCabinet.h"

class RotaryModule : public aquanode::SynthModule
{
public:
    enum ParamIndex { pSpeed = 0, pRate, pInertia, pXover, pHornDepth, pHornThrob, pHornWidth,
                      pDrumThrob, pDrumWidth, pDrive, pLevel, pMix };

    void prepare (double sr) override;
    void reset() override;
    void processSample (const aquanode::StereoFrame* inputs, aquanode::StereoFrame* outputs) override;

private:
    aquanode::RotaryCabinet::Settings settings() const;
    aquanode::RotaryCabinet cabinet;
};
