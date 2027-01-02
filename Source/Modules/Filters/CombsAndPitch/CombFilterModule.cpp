#include "CombFilterModule.h"
#include "../../Core/FilterResponse.h"

using namespace aquanode;

// the two combs at Freq (Pitch In left out): the linearly interpolated delay
// D, the damping one-pole L in the loop - feedback 1 / (1 - fb L D),
// feedforward 1 + fb D - blended, through the soft clip (0.84 at ordinary
// levels), mixed with the dry input
bool CombFilterModule::magnitudeResponseDb (const float* hz, float* db, int n) const
{
    const double sr = sampleRate;
    // (7.5.0) as tuned (Hz or a note), where Key Track has it now
    const double freq = juce::jlimit ((double) kMinFreq, juce::jmin ((double) kMaxFreq, sr * 0.45),
                                      (double) tunedFreq ([this] (int i) { return playedParam (i); })
                                        * keyTrackRatio (-1, playedParam (pKeyTrack), (int) std::lround (playedParam (pKeySource)))
                                        * std::exp2 (playedIn (1) * 0.05 * playedParam (pPitchDepth)));
    const double d = juce::jlimit (1.0, juce::jmax (1.0, (double) (lineLength - 2)), sr / freq);
    const int di = (int) d;
    const double frac = d - (double) di;
    const double feedback = (double) feedbackGain (playedParam (pFeedback));
    const double blend = juce::jlimit (0.0, 1.0, playedParam (pBlend) * 0.01);
    const double wet = juce::jlimit (0.0, 1.0, playedParam (pDryWet) * 0.01);
    const double dampHz = juce::jlimit (200.0, sr * 0.45, playedParam (pDamping) * 200.0);
    const double c = 1.0 - std::exp (-juce::MathConstants<double>::twoPi * dampHz / sr);
    for (int i = 0; i < n; ++i)
    {
        const auto z1 = response::zInv (hz[i], sr);
        const auto delay = response::zPow (hz[i], sr, (double) di) * ((1.0 - frac) + frac * z1);
        const auto fb = 1.0 / (1.0 - feedback * response::onePole (c, z1) * delay);
        const auto ff = 1.0 + feedback * delay;
        db[i] = response::db ((1.0 - wet) + wet * 0.84 * ((1.0 - blend) * ff + blend * fb));
    }
    return true;
}

//==============================================================================
void CombFilterModule::prepare (double sr)
{
    SynthModule::prepare (sr);

    // the longest delay we can ever need is one cycle of the lowest frequency
    lineLength = (int) std::ceil (sr / kMinFreq) + 4;

    const size_t total = (size_t) kNumLanes * 2 * (size_t) lineLength;
    fbLine.assign (total, 0.0f);
    for (auto& l : lanes) l.limiter.prepare (sr);
    ffLine.assign (total, 0.0f);

    reset();
}

void CombFilterModule::reset()
{
    std::fill (fbLine.begin(), fbLine.end(), 0.0f);
    std::fill (ffLine.begin(), ffLine.end(), 0.0f);
    for (int i = 0; i < kNumLanes; ++i)
    {
        lanes[i].writePos = 0;
        lanes[i].loopLp[0] = lanes[i].loopLp[1] = 0.0f;
    }
}

void CombFilterModule::clearLane (int lane)
{
    if (lane < 0 || lane >= kNumLanes || fbLine.empty())
        return;
    lanes[lane].limiter.reset();

    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < lineLength; ++i)
        {
            fbLine[(size_t) lineIndex (lane, ch, i)] = 0.0f;
            ffLine[(size_t) lineIndex (lane, ch, i)] = 0.0f;
        }

    lanes[lane].writePos = 0;
    lanes[lane].loopLp[0] = lanes[lane].loopLp[1] = 0.0f;
}

float CombFilterModule::readLine (const std::vector<float>& line, int lane, int ch,
                                float delaySamples) const
{
    // fractional read: without it the comb would only be able to tune to
    // frequencies that divide the sample rate exactly, which is audible as
    // stepping when the pitch is swept
    const float d = juce::jlimit (1.0f, (float) (lineLength - 2), delaySamples);
    const int di = (int) d;
    const float frac = d - (float) di;

    const int i0 = (lanes[lane].writePos - di + lineLength) % lineLength;
    const int i1 = (i0 - 1 + lineLength) % lineLength;

    const float s0 = line[(size_t) lineIndex (lane, ch, i0)];
    const float s1 = line[(size_t) lineIndex (lane, ch, i1)];
    return s0 + frac * (s1 - s0);
}

void CombFilterModule::renderLane (int lane, const StereoFrame* inputs, StereoFrame* outputs)
{
    if (fbLine.empty() || lane < 0 || lane >= kNumLanes)
    {
        outputs[0] = inputs[0];
        return;
    }

    auto& L = lanes[lane];

    // Pitch In is the KeyTrack convention: semitones / 60. Patch KeyTrack
    // straight in and the comb follows the keyboard exactly.
    float freq = tunedFreq ([this] (int i) { return param (i); });   // (7.5.0: Hz or a note)
    // (7.5.0) Key Track: the voice's note here (the global lane: the key Key Source says), around C4 -
    // with Freq at C4 (261.6 Hz) and 100 % it rings exactly at the note played
    const int voice = lane < aquanode::kMaxVoices ? lane : -1;
    freq *= keyTrackRatio (voice, param (pKeyTrack), (int) std::lround (param (pKeySource)));
    if (isInputConnected (1))
    {
        const float semis = inputs[1][0] * 60.0f * param (pPitchDepth) * 0.01f;
        freq *= std::pow (2.0f, semis / 12.0f);
    }
    freq = juce::jlimit (kMinFreq, juce::jmin (kMaxFreq, (float) (sampleRate * 0.45)), freq);

    const float delaySamples = (float) sampleRate / freq;
    // (7.5.0) Vel Track: softer notes ring less (below 0 %: more)
    const float feedback = juce::jlimit (-0.9993f, 0.9993f, feedbackGain (param (pFeedback)) * (1.0f + velTrackAmount (voice, param (pVelTrack))));
    const float blend = juce::jlimit (0.0f, 1.0f, param (pBlend) * 0.01f);
    const float wet = juce::jlimit (0.0f, 1.0f, param (pDryWet) * 0.01f);

    // Damping: 100 % = wide open, 0 % = only the lowest harmonics survive a
    // trip round the loop
    const float dampHz = juce::jlimit (200.0f, (float) (sampleRate * 0.45),
                                       param (pDamping) * 200.0f);
    const float dampCoeff = 1.0f - std::exp ((float) (-juce::MathConstants<double>::twoPi
                                                      * dampHz / sampleRate));

    for (int ch = 0; ch < 2; ++ch)
    {
        const float x = inputs[0][ch];

        // ---- feedback comb: rings, and is what self-oscillates
        const float delayed = readLine (fbLine, lane, ch, delaySamples);
        L.loopLp[ch] += dampCoeff * (delayed - L.loopLp[ch]);
        const float yFb = x + feedback * L.loopLp[ch];

        // ---- feedforward comb: same delay, no loop, so notches without ring
        const float delayedX = readLine (ffLine, lane, ch, delaySamples);
        const float yFf = x + feedback * delayedX;

        fbLine[(size_t) lineIndex (lane, ch, L.writePos)] = juce::jlimit (-8.0f, 8.0f, yFb);
        ffLine[(size_t) lineIndex (lane, ch, L.writePos)] = x;

        const float combed = yFf * (1.0f - blend) + yFb * blend;

        // a feedback comb near self-oscillation gets loud fast; the soft clip
        // keeps a runaway loop musical instead of destructive
        outputs[0][ch] = x * (1.0f - wet) + std::tanh (combed * 0.7f) * 1.2f * wet;
    }
    if (param (pLimiter) > 0.5f)   // (6.9.19) never over full scale
        L.limiter.process (outputs[0][0], outputs[0][1]);

    L.writePos = (L.writePos + 1) % lineLength;
}

//==============================================================================
static ModuleDescriptor combFilterDescriptor()
{
    ModuleDescriptor d;
    d.typeId = "filter.combfilter";
    d.displayName = "Comb Filter";
    d.description =
        "An actual delay-line comb unlike Center Comb: A delay one wavelength long fed back on "
        "itself, so it rings at a pitch. Positive Feedback reinforces every harmonic, negative "
        "cancels the even ones for a hollow clarinet tone, and the extremes self-oscillate. Pitch "
        "In takes KeyTrack or a Step Seq's Pitch Out (semitones/60) - KeyTrack straight in turns "
        "a Noise module into a Karplus-Strong string. Tune it by Hz or by Note (and Fine); Key Track does it without "
        "a cable: with the Note at C4 and 100 % it rings at the note played (G4: a fifth above it, C3: an octave below) (after the voices are mixed: the key Key Source says), "
        "and Vel Track lets softer notes ring less.";
    d.section = ModuleSection::Filter;
    d.sidebarOrder = 5;
    d.sockets = {
        audioIn  ("audioIn",  "Audio In"),
        modIn    ("pitchIn",  "Pitch In"),
        audioOut ("audioOut", "Audio Out")
    };
    d.params = {
        makeRotary ("freq",       "Freq",       CombFilterModule::kMinFreq, CombFilterModule::kMaxFreq,
                                                220.0f, 0, "Hz", true).visibleWhen ("tune", 0.0f),
        makeRotary ("feedback",   "Feedback",   -100.0f, 100.0f, 80.0f, 0, "%"),   // (7.5.0: was +-99)
        makeRotary ("damping",    "Damping",    0.0f, 100.0f, 45.0f, 0, "%"),
        makeRotary ("blend",      "Blend",      0.0f, 100.0f, 100.0f, 1, "%"),
        makeRotary ("pitchDepth", "Pitch Depth", 0.0f, 100.0f, 100.0f, 1, "%"),
        makeRotary ("dryWet",     "Dry/Wet",    0.0f, 100.0f, 100.0f, 1, "%"),
        // (6.9.19) on for new cards; patches from before keep it off (as they sounded)
        makeCombo ("limiter", "Limiter", { "Off", "On" }, 1, 1, 2).noMod().whenMissing (0.0f)
    };
    addKeyTrackParams (d.params, 2);   // (7.5.0)
    // (7.5.0) Tune: by Hz (the Freq knob, as patches from before have it) or by a Note and Fine - new cards
    // start on the note C4, which Key Track at 100 % turns into exactly the note played
    d.params.push_back (makeCombo ("tune", "Tune", { "Hz", "Note" }, 1, 0, 2).noMod().whenMissing (0.0f));
    d.params.push_back (makeSteppedList ("note", "Note", midiNoteNameChoices(), 60, 0).visibleWhen ("tune", 1.0f));
    d.params.push_back (makeRotary ("fine", "Fine", -50.0f, 50.0f, 0.0f, 0, "ct").visibleWhen ("tune", 1.0f));
    return d;
}

AQUANODE_REGISTER_MODULE (CombFilterModule, combFilterDescriptor)
