#pragma once
// Aquanode Modular - Aqua Vibrio

#include "ModuleCore.h"

class TapeWobbleModule : public aquanode::SynthModule
{
public:
    enum ParamIndex { pWow = 0, pFlutter, pDrive, pDropouts, pHiss, pDryWet };

    void prepare (double sr) override;
    void reset() override;

    void processSample (const aquanode::StereoFrame* inputs,
                        aquanode::StereoFrame* outputs) override;

private:
    static constexpr double kMaxDelaySeconds = 0.020;

    float readDelay (int ch, float delaySamples) const;
    void advanceWalk (float& value, float& target, double& countdown, double rateHz);

    std::vector<float> delayLine;
    int lineLength { 2 };
    int writePos { 0 };

    double wowPhase { 0.0 }, flutterPhase { 0.0 };

    float wowWalk { 0.0f }, wowTarget { 0.0f };
    double wowCount { 0.0 };
    float flutWalk { 0.0f }, flutTarget { 0.0f };
    double flutCount { 0.0 };
    float walkSmooth { 0.001f };

    double dropoutTimer { 0.0 };
    float dropoutDepth { 0.0f };
    float dropoutEnv { 0.0f };
    float dropoutLp [2] {};

    float hissEnv { 0.0f };
    juce::Random rng;
};
