#include "DelayModule.h"
#include "../../Shared/NoteValues.h"

using namespace aquanode;

// (7.5.3) the times: every 32nd and 32nd triplet from 1/48 to 4/1 (Shared/NoteValues.h) - straight,
// dotted (3/16, 3/8 ...) and triplets (1/12, 1/6, 2/3 ...); a patch keeps its 1/16 .. 1/1 by name
static constexpr double kLineSeconds = 20.0;   // 4/1 down to 48 BPM (longer values halve to fit)

void DelayModule::prepare (double sr)
{
    SynthModule::prepare (sr);
    const int size = juce::jmax (1, (int) (sr * kLineSeconds));
    for (int c = 0; c < 2; ++c)
    {
        line[c].assign ((size_t) size, 0.0f);
        smoothedDelay[c] = sr * 0.5;
        hpState[c] = 0.0f;
    }
    writePos = 0;
}

void DelayModule::processSample (const StereoFrame* inputs, StereoFrame* outputs)
{
    const int size = (int) line[0].size();
    if (size < 2)
    {
        outputs[0] = inputs[0];
        return;
    }

    const double bpm = tempoBpm > 1.0 ? tempoBpm : 120.0;   // 120 BPM fallback
    const float feedback = param (pFeedback);
    const float wet = param (pDryWet) * 0.01f;

    const float hpCut = param (pHighPass);
    const float hpCoeff = std::exp (-juce::MathConstants<float>::twoPi * hpCut / (float) sampleRate);

    for (int c = 0; c < 2; ++c)
    {
        const int choice = (int) std::lround (param (c == 0 ? pTimeL : pTimeR));
        const double target = notevalues::delaySamples (choice, bpm, sampleRate, (double) size - 2.0);
        smoothedDelay[c] += 0.0005 * (target - smoothedDelay[c]);

        double readPos = (double) writePos - smoothedDelay[c];
        while (readPos < 0.0) readPos += size;
        const int i0 = (int) readPos;
        const int i1 = (i0 + 1) % size;
        const float frac = (float) (readPos - i0);
        const float delayed = line[c][(size_t) i0] + (line[c][(size_t) i1] - line[c][(size_t) i0]) * frac;

        // one-pole high-pass in the feedback loop
        hpState[c] = hpCoeff * hpState[c] + (1.0f - hpCoeff) * delayed;
        const float hpOut = delayed - hpState[c];

        const float in = inputs[0][(size_t) c];
        // Send (6.7.11): how much of the input goes into the echoes (the tails ring on without it)
        line[c][(size_t) writePos] = juce::jlimit (-4.0f, 4.0f, in * param (pSend) + hpOut * feedback);

        outputs[0][(size_t) c] = in * (1.0f - wet) + delayed * wet;
    }

    writePos = (writePos + 1) % size;
}

static ModuleDescriptor delayDescriptor()
{
    ModuleDescriptor d;
    d.typeId = "fx.delay";
    d.displayName = "Delay";
    d.description =
        "Stereo delay with tempo-synced times per channel and a high-pass filter in the feedback "
        "loop. The times run from 1/48 to 4/1 in 32nds and 32nd triplets: straight, dotted (3/16 is a "
        "dotted eighth, 3/8 a dotted quarter) and triplets (1/12, 1/6, 2/3); type one in as a fraction, "
        "or as 1/8. (dotted) or 1/8t (triplet).";
    d.section = ModuleSection::Effect;
    d.sidebarOrder = 0;
    d.sockets = {
        audioIn ("audioIn", "Audio In"),
        audioOut ("audioOut", "Audio Out"),
        tempoIn()   // (6.9.10: tempo per lane)
    };
    d.params = {
        notevalues::makeNoteValueKnob ("timeL", "Time L", "1/4", 0),
        notevalues::makeNoteValueKnob ("timeR", "Time R", "1/4", 0),
        makeRotary ("feedback", "Feedback", 0.0f, 1.2f, 0.3f, 0),
        makeRotary ("highPass", "High-Pass", 20.0f, 2000.0f, 100.0f, 0, "Hz", true),
        makeRotary ("dryWet", "Dry/Wet", 0.0f, 100.0f, 50.0f, 0, "%"),
        makeRotary ("send", "Send", 0.0f, 1.0f, 1.0f, 1).whenMissing (1.0f)   // (6.7.11)
    };
    return d;
}

AQUANODE_REGISTER_MODULE (DelayModule, delayDescriptor)
