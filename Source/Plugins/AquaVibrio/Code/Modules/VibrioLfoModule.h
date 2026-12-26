#pragma once
// Aquanode Modular - Aqua Vibrio

#include <JuceHeader.h>
#include "../EmbeddedModules/ModuleCore.h"
#include "VibrioOscModule.h"

namespace aquavibrio
{

class VibrioLfoModule : public aquanode::SynthModule
{
public:
    aquanode::VoiceMode voiceMode() const override { return aquanode::VoiceMode::PerVoice; }

    void processVoiceSample (int voice, const aquanode::StereoFrame*,
                             aquanode::StereoFrame* outputs) override
    {
        if (! resolved)
            resolve();

        auto& s = state[(size_t) voice];

        const float rate = juce::jmax (0.001f, param (pRate));
        const int shape = juce::jlimit (0, 67, (int) param (pShape));
        const float symmetry = juce::jlimit (-0.95f, 0.95f, param (pSymmetry));
        const bool mono = param (pMode) > 0.5f;
        const bool envMode = param (pEnvMode) > 0.5f;

        double& phase = mono ? sharedPhase : s.phase;

        const double increment = (double) rate / sampleRate * (envMode && referenceEnvMode ? 1.75 : 1.0);

        if (! mono && ! (envMode && s.finished))
        {
            phase += increment;

            if (phase >= 1.0)
            {
                if (envMode)
                {
                    phase = 1.0;
                    s.finished = true;
                }
                else
                {
                    phase -= std::floor (phase);
                }
            }
        }

        const double warped = symmetry == 0.0f ? phase : skewPhase (phase, symmetry);

        float value = 0.0f;

        switch (shape)
        {
            case 0:
                if (referenceShapes)
                {

                    const float sn = (float) -std::cos (phase * juce::MathConstants<double>::twoPi);
                    const float sy = juce::jlimit (-1.0f, 0.95f, symmetry / 0.95f);
                    if (sy < 0.0f)
                    {
                        const float tri = (float) (phase < 0.5 ? 4.0 * phase - 1.0 : 3.0 - 4.0 * phase);
                        value = sn + (tri - sn) * -sy;
                    }
                    else
                        value = juce::jlimit (-1.0f, 1.0f, sn / (1.0f - sy));
                }
                else
                    value = (float) std::sin (warped * juce::MathConstants<double>::twoPi);
                break;
            case 1:  value = (float) (warped < 0.5 ? 4.0 * warped - 1.0 : 3.0 - 4.0 * warped); break;
            case 2:  value = referenceShapes ? (float) (1.0 - 2.0 * warped) : (float) (2.0 * warped - 1.0); break;
            case 3:  value = warped < 0.5 ? 1.0f : -1.0f; break;

            case 4:
                if (warped < s.lastPhase)
                    s.held = rng.nextFloat() * 2.0f - 1.0f;
                value = s.held;
                break;

            case 5:
                if (warped < s.lastPhase)
                    s.target = rng.nextFloat() * 2.0f - 1.0f;
                s.held += (s.target - s.held) * (float) (increment * 8.0);
                value = s.held;
                break;

            default:

                {
                    double wp = referenceShapes ? phase : warped;
                    if (referenceShapes && symmetry < 0.0f)
                    {
                        const double sy = juce::jlimit (0.0, 1.0, (double) -symmetry / 0.95);
                        const double knee = juce::jmin (0.995, 0.5 + 0.5 * juce::jmin (1.0, std::pow (sy / 0.5, 1.5)));
                        wp = phase < knee ? 0.5 * phase / knee : 0.5 + 0.5 * (phase - knee) / (1.0 - knee);
                    }
                    value = waveTable != nullptr ? -waveTable->read (juce::jlimit (0, 63, shape - 4), wp, 1.0, 8192.0)
                                                 : VibrioWaveTable::instance().read (juce::jlimit (0, 63, shape - 4), wp, 1.0, 8192.0);
                }
                break;
        }

        s.lastPhase = warped;

        if (envMode && referenceEnvMode)
            value += 1.0f;

        outputs[0][0] = value;
        outputs[0][1] = value;
    }

    void voiceNoteOn (int voice, int, bool retrigger) override
    {
        auto& s = state[(size_t) voice];
        s.finished = false;

        if (! resolved)
            resolve();

        if (referenceEnvMode && param (pEnvMode) > 0.5f && ! retrigger)
            s.phase = juce::jmax (0.0, (double) param (pKeytrigger));

        const float keytrigger = param (pKeytrigger);

        if (keytrigger >= 0.0f && ! retrigger)
            s.phase = (double) keytrigger;

        const float fan = param (pPhaseSpread);

        if (fan > 0.0f)
            s.phase = std::fmod (s.phase + (double) (fan * (float) voice) / 16.0, 1.0);
    }

    void voiceReset (int voice) override { state[(size_t) voice] = {}; }

    void reset() override
    {
        rng.setSeed (0x1f0);
        sharedPhase = 0.0;
    }

    void setReferenceShapes (bool on) { referenceShapes = on; }

    void setWaveTable (const VibrioWaveTable* t) { waveTable = t; }

    void setReferenceEnvMode (bool on) { referenceEnvMode = on; }

    void advanceShared()
    {
        if (! resolved)
            resolve();

        sharedPhase += (double) juce::jmax (0.001f, param (pRate)) / sampleRate;
        if (sharedPhase >= 1.0)
            sharedPhase -= std::floor (sharedPhase);
    }

private:

    static double skewPhase (double phase, float symmetry)
    {
        const double pivot = juce::jlimit (0.02, 0.98, 0.5 + 0.5 * (double) symmetry);

        return phase < pivot ? 0.5 * phase / pivot
                             : 0.5 + 0.5 * (phase - pivot) / (1.0 - pivot);
    }

    struct VoiceState
    {
        double phase { 0.0 }, lastPhase { 0.0 };
        float held { 0.0f }, target { 0.0f };
        bool finished { false };
    };

    void resolve()
    {
        pRate = paramIndex ("rate");
        pShape = paramIndex ("shape");
        pSymmetry = paramIndex ("symmetry");
        pMode = paramIndex ("mode");
        pEnvMode = paramIndex ("envMode");
        pKeytrigger = paramIndex ("keytrigger");
        pPhaseSpread = paramIndex ("phaseSpread");
        resolved = true;
    }

    std::array<VoiceState, aquanode::kMaxVoices> state {};
    double sharedPhase { 0.0 };
    juce::Random rng;
    bool referenceShapes { false }, referenceEnvMode { false };
    const VibrioWaveTable* waveTable { nullptr };

    int pRate { -1 }, pShape { -1 }, pSymmetry { -1 }, pMode { -1 },
        pEnvMode { -1 }, pKeytrigger { -1 }, pPhaseSpread { -1 };
    bool resolved { false };
};

}
