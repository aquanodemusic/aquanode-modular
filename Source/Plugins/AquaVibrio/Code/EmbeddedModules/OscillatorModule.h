#pragma once
// Aquanode Modular - Aqua Vibrio

#include "ModuleCore.h"

class OscillatorModule : public aquanode::SynthModule
{
public:
    enum ParamIndex { pVolume = 0, pFmRatio, pWaveform, pCycleLength, pLoadSample };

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

    void setInstantGate (bool on) { instantGate = on; }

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

    double phase   [aquanode::kMaxVoices] {};
    double freqHz  [aquanode::kMaxVoices] {};
    aquanode::Memo<float, double> noteHz[aquanode::kMaxVoices];
    float  gateLvl [aquanode::kMaxVoices] {};
    bool   gateOn  [aquanode::kMaxVoices] {};
    float  vel     [aquanode::kMaxVoices] {};

    std::shared_ptr<const juce::AudioBuffer<float>> latchedSample;
    const float* tableData { nullptr };
    int tableSourceLen { 0 };

    static constexpr double gateRampSeconds = 0.003;
    bool instantGate { false };
};
