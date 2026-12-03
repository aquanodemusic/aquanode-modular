#pragma once
// Aquanode Modular - Aqua Vibrio

#include <JuceHeader.h>
#include "../EmbeddedModules/ModuleCore.h"

namespace aquavibrio
{

class VibrioEnvModule : public aquanode::SynthModule
{
public:
    aquanode::VoiceMode voiceMode() const override { return aquanode::VoiceMode::PerVoice; }

    void processVoiceSample (int voice, const aquanode::StereoFrame*,
                             aquanode::StereoFrame* outputs) override
    {
        if (! resolved)
            resolve();

        auto& s = state[(size_t) voice];

        const float attackMs = juce::jmax (0.1f, param (pAttack));
        const float decayMs = juce::jmax (0.1f, param (pDecay));
        const float sustain = juce::jlimit (0.0f, 1.0f, param (pSustain));
        const float releaseMs = juce::jmax (0.1f, param (pRelease));
        const float sustainTime = param (pSustainTime);

        const auto linRate = [this] (float ms) { return (float) (1.0 / (ms * 0.001 * sampleRate)); };
        const auto expCoef = [this] (float ms)
        {
            return (float) std::exp (-4.6 / (juce::jmax (0.05, (double) ms) * 0.001 * sampleRate));
        };

        if (memoRate != sampleRate)
        {
            for (auto& st : state) { st.decayCoef.clear(); st.releaseCoef.clear(); }
            memoRate = sampleRate;
        }

        switch (s.stage)
        {
            case Stage::attack:
                s.level += linRate (attackMs);
                if (s.level >= 1.0f) { s.level = 1.0f; s.stage = Stage::decay; }
                break;

            case Stage::decay:
            {
                const float c = s.decayCoef.get (decayMs, expCoef);
                s.level = sustain + (s.level - sustain) * c;
                if (std::abs (s.level - sustain) < 1.0e-4f) { s.level = sustain; s.stage = Stage::sustain; }
                break;
            }

            case Stage::sustain:

                if (std::abs (sustainTime) > 0.01f)
                {
                    const float a = std::abs (sustainTime);
                    const float traverseSeconds = 30.0f * (1.0f - a) * (1.0f - a) * (1.0f - a) + 0.02f;
                    const float step = (float) (1.0 / (traverseSeconds * sampleRate));
                    s.level = juce::jlimit (0.0f, 1.0f, s.level + (sustainTime > 0.0f ? step : -step));
                }
                else
                {

                    s.level += (sustain - s.level) * 0.002f;
                }
                break;

            case Stage::release:
                s.level *= s.releaseCoef.get (releaseMs, expCoef);
                if (s.level < 1.0e-4f) { s.level = 0.0f; s.stage = Stage::idle; }
                break;

            case Stage::idle:
            default:
                s.level = 0.0f;
                break;
        }

        outputs[0][0] = s.level;
        outputs[0][1] = s.level;
    }

    void voiceNoteOn (int voice, int, bool retrigger) override
    {
        auto& s = state[(size_t) voice];
        s.stage = Stage::attack;

        if (! retrigger)
            s.level = 0.0f;
    }

    void voiceNoteOff (int voice) override
    {
        auto& s = state[(size_t) voice];
        s.releaseFrom = juce::jmax (0.001f, s.level);
        s.stage = Stage::release;
    }

    bool isIdle (int voice) const   { return state[(size_t) voice].stage == Stage::idle; }
    float level (int voice) const   { return state[(size_t) voice].level; }

    void voiceReset (int voice) override
    {
        state[(size_t) voice] = {};
    }

    double voiceTailSeconds() const override
    {
        return (double) juce::jmax (0.1f, param (pRelease)) * 0.001;
    }

private:
    enum class Stage { idle, attack, decay, sustain, release };

    struct VoiceState
    {
        Stage stage { Stage::idle };
        float level { 0.0f };
        float releaseFrom { 1.0f };
        aquanode::Memo<float, float> decayCoef, releaseCoef;
    };

    void resolve()
    {
        pAttack = paramIndex ("attack");
        pDecay = paramIndex ("decay");
        pSustain = paramIndex ("sustain");
        pRelease = paramIndex ("release");
        pSustainTime = paramIndex ("sustainTime");
        resolved = true;
    }

    std::array<VoiceState, aquanode::kMaxVoices> state {};
    int pAttack { -1 }, pDecay { -1 }, pSustain { -1 }, pRelease { -1 }, pSustainTime { -1 };
    bool resolved { false };
    double memoRate { 0.0 };
};

}
