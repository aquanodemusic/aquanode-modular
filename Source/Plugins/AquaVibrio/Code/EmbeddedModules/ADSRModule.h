#pragma once
// Aquanode Modular - Aqua Vibrio

#include "ModuleCore.h"

class ADSRModule : public aquanode::SynthModule
{
public:
    enum ParamIndex { pAttack = 0, pDecay, pSustain, pRelease };

    aquanode::VoiceMode voiceMode() const override { return aquanode::VoiceMode::PerVoice; }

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
        stage[v] = Stage::Idle;
        level[v] = 0.0f;
        releaseStep[v] = 0.0f;
    }

    void voiceNoteOn (int voice, int note, bool retrigger) override;
    void voiceNoteOff (int voice) override;
    void processVoiceSample (int voice, const aquanode::StereoFrame*, aquanode::StereoFrame* outputs) override;

    double voiceTailSeconds() const override { return param (pRelease) * 0.001; }

private:
    enum class Stage { Idle, Attack, Decay, Sustain, Release };

    Stage stage [aquanode::kMaxVoices] {};
    float level [aquanode::kMaxVoices] {};
    float releaseStep [aquanode::kMaxVoices] {};
};
