#pragma once

#include "../../Core/ModuleCore.h"

// KeyTrack - outputs each voice's note pitch as a modulation signal, scaled
// so that patching it into a filter's Cutoff Mod at 100% Mod Depth gives
// exact 1-octave-per-octave keyboard tracking (out = (note - center) / 60,
// and the filters' exponential curve is 2^(mod * 5) octaves).
// No inputs. Output: 0 = Modulation Out (bipolar).
class KeyTrackModule : public aquanode::SynthModule
{
public:
    enum ParamIndex { pCenter = 0, pSource, pGlide, pMode };   // (7.5.2: Mode)

    aquanode::VoiceMode voiceMode() const override { return aquanode::VoiceMode::PerVoice; }

    // (7.5.0) Fed only into modules that run once for all the voices (an effect after the synths are
    // mixed), KeyTrack runs once too and gives the key Source says - the last played, the lowest or the
    // highest held - instead of every sounding voice's note added up (which was a wrong pitch, and stayed
    // wrong while released voices rang out). Into anything per voice it is each voice's own note, as before.
    bool freeRunsWhenGlobal() const override { return true; }

    void reset() override
    {
        for (auto& n : noteOfVoice) n = 60.0f;
        globalNote = -1.0f;
    }

    void prepare (double sr) override
    {
        SynthModule::prepare (sr);
        reset();
    }

    void voiceReset (int v) override { noteOfVoice[v] = 60.0f; }
    // (6.9.14) the note's pitch as tuned: a Microtuning (Global) or an MTS-ESP master moves it
    // too, so a filter keeps tracking what sounds (in 12-TET at A4 = 440 it is the key itself)
    void voiceNoteOn (int v, int note, bool) override
    {
        const double hz = aquanode::tuning::noteToHz ((double) note);
        noteOfVoice[v] = hz > 0.0 ? (float) (69.0 + 12.0 * std::log2 (hz / 440.0)) : (float) note;
    }

    void processVoiceSample (int v, const aquanode::StereoFrame*, aquanode::StereoFrame* outputs) override
    {
        // (7.5.1) with its Midi In patched: the notes that come in there
        // (7.5.2) Mode Mono: every voice the one key, sliding over Glide (SynthModule::tickKeyGlide)
        const float key = keyMonoActive() ? keyMonoKey()
                        : keyIn.patched ? laneKey (v, juce::jlimit (0, 2, (int) std::lround (param (pSource)))) : noteOfVoice[v];
        const float out = (key - param (pCenter)) / 60.0f;
        outputs[0][0] = out;
        outputs[0][1] = out;
    }

    // (7.5.0) the global lane: the held keys, by Source, gliding (Glide ms) from one to the next
    void processSample (const aquanode::StereoFrame*, aquanode::StereoFrame* outputs) override
    {
        const float target = laneKey (-1, juce::jlimit (0, 2, (int) std::lround (param (pSource))));
        const float glideMs = param (pGlide);
        if (keyMonoActive()) globalNote = keyMonoKey();   // (7.5.2: Mono - the same key, the same glide)
        else if (globalNote < 0.0f || glideMs <= 0.5f) globalNote = target;
        else globalNote += (target - globalNote) * (1.0f - std::exp (-1.0f / (glideMs * 0.001f * (float) sampleRate)));
        const float out = (globalNote - param (pCenter)) / 60.0f;
        outputs[0][0] = out;
        outputs[0][1] = out;
    }

private:
    float noteOfVoice [aquanode::kMaxVoices] { };
    float globalNote { -1.0f };
};
