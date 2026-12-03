#pragma once
// Aquanode Modular - Aqua Vibrio

#include "ModuleCore.h"

class CombFilterModule : public aquanode::SynthModule
{
public:
    enum ParamIndex { pFreq = 0, pFeedback, pDamping, pBlend, pPitchDepth, pDryWet };

    static constexpr float kMinFreq = 20.0f;
    static constexpr float kMaxFreq = 8000.0f;

    aquanode::VoiceMode voiceMode() const override { return aquanode::VoiceMode::Flexible; }

    void prepare (double sr) override;
    void reset() override;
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

    struct Lane
    {
        int writePos { 0 };
        float loopLp [2] {};
    };

    void renderLane (int lane, const aquanode::StereoFrame* inputs,
                     aquanode::StereoFrame* outputs);
    void clearLane (int lane);

    float readLine (const std::vector<float>& line, int lane, int ch, float delaySamples) const;

    std::vector<float> fbLine, ffLine;
    Lane lanes [kNumLanes];
    int lineLength { 2 };

    int lineIndex (int lane, int ch, int pos) const
    {
        return (lane * 2 + ch) * lineLength + pos;
    }
};
