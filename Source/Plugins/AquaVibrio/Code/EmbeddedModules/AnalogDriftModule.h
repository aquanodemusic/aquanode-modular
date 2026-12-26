#pragma once
// Aquanode Modular - Aqua Vibrio

#include "ModuleCore.h"

class AnalogDriftModule : public aquanode::SynthModule
{
public:
    enum ParamIndex { pVolume = 0, pFmRatio, pWaveform, pCycleLength, pLoadSample,
                      pDrift, pDriftRate, pPhaseDrift, pUnison, pDetune, pSpread };

    static constexpr int kMaxUnison = 7;

    aquanode::VoiceMode voiceMode() const override { return aquanode::VoiceMode::PerVoice; }

    void prepare (double sr) override;
    void reset() override;
    void blockStart() override;

    void processVoiceSample (int voice, const aquanode::StereoFrame* inputs,
                             aquanode::StereoFrame* outputs) override;
    void renderVoice (int voice, const aquanode::StereoFrame* inputs,
                      aquanode::StereoFrame* outputs);

    void voiceNoteOn (int voice, int note, bool retrigger) override;
    void voiceVelocity (int voice, float velocity01) override { vel[voice] = velocity01; }
    void voiceNoteOff (int voice) override;
    void voiceReset (int voice) override;
    double voiceTailSeconds() const override { return 0.02; }

    bool usesLoadedSample() const override { return true; }
    void uiButtonClicked (const juce::String& paramId) override
    {
        if (paramId == "loadSample")
            openSampleChooser();
    }

private:
    aquanode::ModuleVoicePool pool;
    aquanode::ModuleGlide glide;
    float readWave (int waveform, double phase01) const;
    float readSampleTable (double phase01) const;
    void advanceDrift (float& value, float& target, double& countdown, double rateHz);

    double phase        [aquanode::kMaxVoices][kMaxUnison] {};
    float  drift        [aquanode::kMaxVoices][kMaxUnison] {};
    float  driftTarget  [aquanode::kMaxVoices][kMaxUnison] {};
    double driftCount   [aquanode::kMaxVoices][kMaxUnison] {};
    float  phWobble     [aquanode::kMaxVoices][kMaxUnison] {};
    float  phTarget     [aquanode::kMaxVoices][kMaxUnison] {};
    double phCount      [aquanode::kMaxVoices][kMaxUnison] {};

    double freqHz  [aquanode::kMaxVoices] {};
    float  gateLvl [aquanode::kMaxVoices] {};
    bool   gateOn  [aquanode::kMaxVoices] {};
    float  vel     [aquanode::kMaxVoices] {};

    float driftSmoothCoeff { 0.001f };
    juce::Random rng;

    std::shared_ptr<const juce::AudioBuffer<float>> latchedSample;
    const float* tableData { nullptr };
    int tableSourceLen { 0 };

    static constexpr double gateRampSeconds = 0.003;
};
