#pragma once

#include "../../Core/ModuleCore.h"
#include "../../Shared/SafetyLimiter.h"

// Comb Filter - an actual delay-line comb filter: a delay one
// wavelength long, fed back on itself, so the peaks land on the harmonic
// series of Freq and the thing rings at a pitch. (The older "Center Comb"
// module is a bank of peaking EQs around a centre - useful, but no delay
// line, no ringing, no pitch.)
//
//   * Feedback is signed, which is the whole character of a comb: positive
//     reinforces every harmonic, negative cancels the even ones and leaves
//     the hollow, clarinet-like odd-harmonic sound. At the extremes it
//     self-oscillates.
//   * Damping is a one-pole lowpass INSIDE the feedback loop, so each pass
//     round the delay loses more top end - the difference between a metallic
//     buzz and a plucked string.
//   * Blend crossfades feedback comb (resonant, ringing) against feedforward
//     comb (the classic phasey notches, no ring).
//   * Pitch In takes the same semitones/60 CV as KeyTrack, so patching
//     KeyTrack straight in makes the comb track the keyboard and turn any
//     noise source into a Karplus-Strong string.
//
// Flexible lane: inside a per-voice chain every voice gets its own delay
// line and rings at its own pitch; in a global chain it runs once.
// Inputs: 0 = Audio In, 1 = Pitch In. Output: 0 = Audio Out.
class CombFilterModule : public aquanode::SynthModule
{
public:
    enum ParamIndex { pFreq = 0, pFeedback, pDamping, pBlend, pPitchDepth, pDryWet, pLimiter,   // (6.9.19: Limiter)
                      pKeyTrack, pKeySource, pVelTrack,                                            // (7.5.0)
                      pTune, pNote, pFine };   // (7.5.0) tuned by Freq (Hz) or by a Note and Fine

    // the frequency the knobs set: Freq, or the Note (in the patch's tuning) and Fine in cents
    template <typename Get> static float tunedFreq (Get get)
    {
        if (get (pTune) > 0.5f)
            return (float) aquanode::midiNoteToHz ((double) std::lround (get (pNote)) + (double) get (pFine) * 0.01);
        return get (pFreq);
    }

    // (7.5.0) Feedback, -100 .. 100 %: up to 99 % as before (0.99); the last percent goes on to 0.9993,
    // a ring about seven times as long
    static float feedbackGain (float percent)
    {
        const float a = std::abs (percent) * 0.01f;
        const float g = a <= 0.99f ? a : 0.99f + (juce::jmin (1.0f, a) - 0.99f) * (0.0093f / 0.01f);
        return std::copysign (juce::jmin (0.9993f, g), percent);
    }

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
        renderLane (aquanode::kMaxVoices, inputs, outputs);   // the global lane
    }

    int graphInputs() const override { return 1; }
    bool magnitudeResponseDb (const float* hz, float* db, int n) const override;   // the static curve (at Freq)

private:
    // one comb per voice, plus one for the global lane
    static constexpr int kNumLanes = aquanode::kMaxVoices + 1;

    struct Lane
    {
        aquanode::SafetyLimiter limiter;   // (6.9.19)
        int writePos { 0 };
        float loopLp [2] {};    // damping state, per channel
    };

    void renderLane (int lane, const aquanode::StereoFrame* inputs,
                     aquanode::StereoFrame* outputs);
    void clearLane (int lane);

    float readLine (const std::vector<float>& line, int lane, int ch, float delaySamples) const;

    // [lane][channel] interleaved into one flat block each
    std::vector<float> fbLine, ffLine;   // feedback line stores y, feedforward line stores x
    Lane lanes [kNumLanes];
    int lineLength { 2 };

    int lineIndex (int lane, int ch, int pos) const
    {
        return (lane * 2 + ch) * lineLength + pos;
    }
};
