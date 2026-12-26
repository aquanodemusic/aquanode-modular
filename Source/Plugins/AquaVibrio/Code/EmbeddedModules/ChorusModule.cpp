// Aquanode Modular - Aqua Vibrio
#include "ChorusModule.h"

using namespace aquanode;

void ChorusModule::prepare (double sr)
{
    SynthModule::prepare (sr);
    const int size = juce::jmax (1, (int) (sr * 0.06));
    for (int c = 0; c < 2; ++c)
        line[c].assign ((size_t) size, 0.0f);
    writePos = 0;
    lfoPhase = 0.0;
}

void ChorusModule::processSample (const StereoFrame* inputs, StereoFrame* outputs)
{
    const int size = (int) line[0].size();
    if (size < 4)
    {
        outputs[0] = inputs[0];
        return;
    }

    const float rate = param (pRate);
    const float depth = param (pDepth) * 0.01f;
    const float baseMs = param (pBaseDelay);
    const float spread = param (pSpread) * 0.01f;
    const float wet = param (pDryWet) * 0.01f;

    lfoPhase += rate / sampleRate;
    lfoPhase -= std::floor (lfoPhase);

    const int voices = juce::jlimit (1, 4, (int) param (pVoices));
    const int shape = juce::jlimit (0, 3, (int) param (pLfoShape));

    const auto lfoValue = [shape] (double ph)
    {
        switch (shape)
        {
            case 1:  return (float) (ph < 0.5 ? 4.0 * ph - 1.0 : 3.0 - 4.0 * ph);
            case 2:  return (float) (2.0 * ph - 1.0);
            case 3:  return ph < 0.5 ? 1.0f : -1.0f;
            default: return (float) std::sin (ph * juce::MathConstants<double>::twoPi);
        }
    };

    for (int c = 0; c < 2; ++c)
    {
        const float in = inputs[0][(size_t) c];
        float wetSum = 0.0f;

        for (int v = 0; v < voices; ++v)
        {

            double ph = lfoPhase + (double) v / (double) voices
                          + (c == 1 ? spread * 0.5 : 0.0);
            ph -= std::floor (ph);

            const float lfo = lfoValue (ph);

            const float delayMs = juce::jmax (0.5f, baseMs * (1.0f + 0.9f * depth * lfo));
            const double delaySamples = juce::jlimit (1.0, (double) size - 2.0, delayMs * 0.001 * sampleRate);

            double readPos = (double) writePos - delaySamples;
            while (readPos < 0.0) readPos += size;
            const int i0 = (int) readPos;
            const int i1 = (i0 + 1) % size;
            const float frac = (float) (readPos - i0);

            wetSum += line[c][(size_t) i0] + (line[c][(size_t) i1] - line[c][(size_t) i0]) * frac;
        }

        wetSum /= std::sqrt ((float) voices);

        line[c][(size_t) writePos] = in;
        outputs[0][(size_t) c] = in * (1.0f - wet) + wetSum * wet;
    }

    writePos = (writePos + 1) % size;
}

static ModuleDescriptor chorusDescriptor()
{
    ModuleDescriptor d;
    d.typeId = "fx.chorus";
    d.displayName = "Chorus";
    d.description =
        "A modulated delay line per channel, with an LFO phase offset between them for stereo "
        "spread.";
    d.section = ModuleSection::Effect;
    d.sidebarOrder = 2;
    d.sockets = {
        audioIn ("audioIn", "Audio In"),
        audioOut ("audioOut", "Audio Out")
    };
    d.params = {

        makeRotary ("rate",      "Rate",       0.1f, 10.0f, 0.5f, 0, "Hz", true),
        makeRotary ("depth",     "Depth",      0.0f, 100.0f, 50.0f, 0, "%"),
        makeRotary ("baseDelay", "Base Delay", 1.0f, 20.0f, 7.0f, 0, "ms"),
        makeRotary ("spread",    "Spread",     0.0f, 100.0f, 50.0f, 0, "%"),
        makeRotary ("dryWet",    "Dry/Wet",    0.0f, 100.0f, 50.0f, 0, "%"),
        makeRotary ("voices", "Voices", 1.0f, 4.0f, 2.0f, 1, {}, false, 1.0f),
        makeCombo  ("lfoShape", "LFO Shape", { "Sine", "Triangle", "Saw", "Square" }, 0, 1, 2)
    };
    return d;
}

AQUANODE_REGISTER_MODULE (ChorusModule, chorusDescriptor)
