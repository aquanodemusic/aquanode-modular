#pragma once
// Aquanode Modular - Dual VCO

#include "../../Core/ModuleCore.h"
#include "../../Shared/VintageDSP.h"

class DualVcoModule : public aquanode::SynthModule
{
public:
    enum ParamIndex { pWave1 = 0, pPw1, pScale1, pWave2, pPitch2, pScale2, pFine,
                      pLevel1, pLevel2, pAnalog, pPitchMod, pVoices, pGlide };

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
        pool.resetVoice (v);
        glide.resetVoice (v);
        vco[v].reset ((uint32_t) v + 1u);
    }

    void voiceNoteOn (int v, int note, bool retrigger) override
    {
        pool.noteOn (v, voiceLimit());
        glide.noteOn (v, (float) note, isMonoVoice());

        if (! retrigger)
            vco[v].reset (++noteCounter * 2654435761u + (uint32_t) v);
    }

    void voiceNoteOff (int v) override { pool.noteOff (v, voiceLimit()); }

    static constexpr int kEnvIn = 2;

    void processVoiceSample (int v, const aquanode::StereoFrame* inputs,
                             aquanode::StereoFrame* outputs) override
    {
        const float gain = pool.nextGain (v, sampleRate);
        if (pool.isSilent (v))
        {
            outputs[0] = { 0.0f, 0.0f };
            return;
        }

        const double note = glide.next (v, glideMillis(), isMonoVoice(), ! pool.isMuted (v), sampleRate)
                          + pitchBendSemitones();
        const double pitchMod = isInputConnected (0) ? inputs[0][0] * param (pPitchMod) : 0.0;

        const float y = vco[v].process (sampleRate, note, pitchMod,
                                        (int) param (pWave1), param (pPw1) * 0.1f, (int) param (pScale1),
                                        (int) param (pWave2), param (pPitch2), (int) param (pScale2),
                                        param (pFine), param (pLevel1) * 0.1f, param (pLevel2) * 0.1f,
                                        param (pAnalog) * 0.01f);

        const float env = isInputConnected (kEnvIn) ? inputs[kEnvIn][0] : 1.0f;
        outputs[0] = { y * gain * env, y * gain * env };
    }

private:
    aquanode::ModuleVoicePool pool;
    aquanode::ModuleGlide glide;
    vintagedsp::DualVco vco[aquanode::kMaxVoices];
    uint32_t noteCounter { 0 };
};
