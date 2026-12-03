#pragma once
// Aquanode Modular - Aqua Vibrio

#include "ModuleCore.h"

class AquaFilterModule : public aquanode::SynthModule
{
public:
    enum ParamIndex { pCutoff = 0, pResonance, pDrive, pModDepth, pType, pResCurve };

    aquanode::VoiceMode voiceMode() const override { return aquanode::VoiceMode::Flexible; }

    void prepare (double sr) override
    {
        SynthModule::prepare (sr);
        reset();
    }

    void reset() override
    {
        for (int v = 0; v < aquanode::kMaxVoices; ++v)
            voiceReset (v);
    }

    void voiceReset (int v) override
    {
        for (int c = 0; c < 2; ++c)
        {
            for (auto& s : ladder[v][c].y)
                s = 0.0f;
            svf[v][c].ic1 = svf[v][c].ic2 = 0.0f;
        }
        ladderCoefs[v].clear();
        svfCut[v] = svfReso[v] = std::numeric_limits<float>::quiet_NaN();
    }

    void processVoiceSample (int voice, const aquanode::StereoFrame* inputs,
                             aquanode::StereoFrame* outputs) override;

    void processSample (const aquanode::StereoFrame* inputs, aquanode::StereoFrame* outputs) override
    {
        processVoiceSample (0, inputs, outputs);
    }

private:

    static float tanhA (float x)
    {
        const float x2 = x * x;
        return x * (27.0f + x2) / (27.0f + 9.0f * x2);
    }

    static float shapeResonance (float resonance, int curve)
    {
        if (curve == 0)
            return juce::jlimit (0.0f, 0.992f, resonance * resonance * 0.6f + resonance * 0.4f);

        const float r2 = resonance * resonance;
        return juce::jlimit (0.0f, 0.995f, r2 * resonance * 0.80f + r2 * 0.12f + resonance * 0.08f);
    }

    struct LadderState { float y[4] {}; };
    struct SvfState    { float ic1 {}, ic2 {}; };

    float ladderProcess (LadderState& s, float x, float tune, float res4) const;

    LadderState ladder [aquanode::kMaxVoices][2];
    SvfState    svf    [aquanode::kMaxVoices][2];

    struct SvfCoefs { float k {}, a1 {}, a2 {}, a3 {}; };
    aquanode::Memo<float, std::pair<float, float>> ladderCoefs [aquanode::kMaxVoices];
    float svfCut [aquanode::kMaxVoices] {}, svfReso [aquanode::kMaxVoices] {};
    SvfCoefs svfCoefs [aquanode::kMaxVoices];
};
