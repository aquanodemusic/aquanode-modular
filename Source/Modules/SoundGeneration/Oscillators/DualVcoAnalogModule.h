#pragma once
// Aquanode Modular - Dual VCO

#include "../../Core/ModuleCore.h"
#include "../../Shared/AntiAlias.h"
#include "../../Shared/VintageDSP.h"

class DualVcoAnalogModule : public aquanode::SynthModule
{
public:
    enum ParamIndex
    {
        pWave1 = 0, pWave2, pOscMix, pTune2, pFine2, pOctave, pNoise, pMode, pDrift,
        pCutoff, pReso, pEnvAmt, pKeyTrack, pVelCut, pLfoCut,
        pFAtt, pFDec, pFSus, pFRel,
        pAtt, pDec, pSus, pRel, pVelAmp,
        pLfoRate, pVibrato, pPwm, pGlide, pGlideBend, pGlideMode,
        pVoices, pPrev, pNext, pPreset, pLevel, pOutTrim,

        pEngine, pOWave1, pOPw1, pOScale1, pOWave2, pOPitch2, pOScale2, pOFine,
        pOLevel1, pOLevel2, pOAnalog, pOPitchMod, pOGlide
    };
    bool oscEngine() const { return std::lround (param (pEngine)) == 1; }

    struct Preset;
    static const Preset* presets();
    static int numPresets();

    aquanode::VoiceMode voiceMode() const override { return aquanode::VoiceMode::PerVoice; }

    void prepare (double sr) override;
    void reset() override;
    void voiceReset (int v) override;
    void voiceNoteOn (int v, int note, bool retrigger) override;
    void voiceVelocity (int v, float velocity01) override { vel[v] = velocity01; }
    void voiceNoteOff (int v) override;
    void processVoiceSample (int v, const aquanode::StereoFrame* inputs, aquanode::StereoFrame* outputs) override;
    double voiceTailSeconds() const override;

    void uiButtonClicked (const juce::String& paramId) override;
    juce::String titleSuffix() const override;

    void applyPreset (int index);

private:
    struct Env
    {
        enum Stage { Idle, Attack, Decay, Release };
        float value { 0.0f };
        Stage stage { Idle };
        void start() noexcept { stage = Attack; }
        void release() noexcept { if (stage != Idle) stage = Release; }

        float next (float att, float dec, float sus, float rel) noexcept
        {
            switch (stage)
            {
                case Attack:  value += att * (1.6f - value); if (value >= 1.0f) { value = 1.0f; stage = Decay; } break;
                case Decay:   value += dec * (sus - value); break;
                case Release: value += rel * (0.0f - value); if (value < 1.0e-5f) { value = 0.0f; stage = Idle; } break;
                case Idle:    break;
            }
            return value;
        }
    };

    float coefFor (float ms, float scale) const noexcept
    {
        return 1.0f - std::exp (-1.0f / (juce::jmax (0.05f, ms * scale) * 0.001f * (float) sampleRate));
    }

    aquanode::ModuleVoicePool pool;

    double phase1[aquanode::kMaxVoices] {}, phase2[aquanode::kMaxVoices] {};
    float vel[aquanode::kMaxVoices] {};
    int note[aquanode::kMaxVoices] {};
    float glideCur[aquanode::kMaxVoices] {};
    bool active[aquanode::kMaxVoices] {};
    Env ampEnv[aquanode::kMaxVoices], filtEnv[aquanode::kMaxVoices];
    float lp[aquanode::kMaxVoices] {}, bp[aquanode::kMaxVoices] {};
    double lfoPhase[aquanode::kMaxVoices] {};
    uint32_t noiseSeed[aquanode::kMaxVoices] {};

    vintagedsp::DualVco vco[aquanode::kMaxVoices];
    aquanode::ModuleGlide oGlide;
    uint32_t noteCounter { 0 };

    float detune1[aquanode::kMaxVoices] {}, detune2[aquanode::kMaxVoices] {};
    float cutOffset[aquanode::kMaxVoices] {}, envScale[aquanode::kMaxVoices] {};
    float drift1[aquanode::kMaxVoices] {}, drift2[aquanode::kMaxVoices] {};
    float driftT1[aquanode::kMaxVoices] {}, driftT2[aquanode::kMaxVoices] {};
    int driftCount[aquanode::kMaxVoices] {};

    aquanode::Decimator2x aaDown [aquanode::kMaxVoices];
    bool aaWasOn [aquanode::kMaxVoices] {};
    juce::Random rng;
public:
   #if AQUANODE_TEST_HARNESS
    void seedForTest (juce::int64 seed) { rng.setSeed (seed); }
   #endif
private:
    int lastNote { -1 };
    int heldNotes { 0 };
    juce::String presetName;
};
