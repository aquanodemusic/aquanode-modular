// Aquanode Modular - Aqua Vibrio
#include "VibrioDistortionModule.h"

namespace aquavibrio
{

using namespace aquanode;

float VibrioDistortionModule::shape (int curve, float x, int ch, LaneState& s, float tone)
{
    const auto softClip = [] (float v, float amount)
    {
        return std::tanh (v * amount) / std::tanh (amount);
    };

    const auto fold = [] (float v, float limit)
    {

        while (v > limit || v < -limit)
            v = v > limit ? 2.0f * limit - v : -2.0f * limit - v;
        return v;
    };

    switch (curve)
    {
        case 0:  return x;
        case 1:  return softClip (x, 1.5f);
        case 2:  return softClip (x, 3.0f);
        case 3:  return softClip (x, 6.0f);
        case 4:  return softClip (x, 14.0f);

        case 5:  return juce::jlimit (-1.0f, 1.0f, x * 2.0f);

        case 6:
            return juce::jlimit (-1.0f, 1.0f, 1.5f * x - 0.5f * x * x * x);

        case 7:  return std::abs (x) * 2.0f - 1.0f;

        case 8:
        {
            const float steps = 8.0f;
            return std::floor (x * steps) / steps;
        }

        case 9:
        {
            if (++s.holdCount[ch] >= 8)
            {
                s.holdCount[ch] = 0;
                s.hold[ch] = x;
            }
            return s.hold[ch];
        }

        case 10:
        {
            const float a = 0.05f + tone * 0.9f;
            s.lowpass[ch] += (x - s.lowpass[ch]) * a;
            return s.lowpass[ch];
        }

        case 11:
        {
            const float a = 0.05f + tone * 0.9f;
            s.highpass[ch] += (x - s.highpass[ch]) * a;
            return x - s.highpass[ch];
        }

        case 12:
            return softClip (x + 0.25f, 5.0f) - softClip (0.25f, 5.0f);

        case 13: return fold (x, 1.0f) * 0.8f;
        case 14: return fold (x * 1.8f, 1.0f);

        case 15:
            return std::sin (x * juce::MathConstants<float>::pi * 1.5f);

        case 16:
            return fold (x * 2.0f, 1.0f);

        case 17:
            return std::fmod (x * 2.0f + 1.0f, 2.0f) - 1.0f;

        case 18:
        {
            const int period = 2 + (int) ((1.0f - tone) * 30.0f);

            if (++s.holdCount[ch] >= period)
            {
                s.holdCount[ch] = 0;
                s.hold[ch] = x;
            }
            return s.hold[ch];
        }

        case 19:
        {
            const float bits = 1.0f + tone * 11.0f;
            const float steps = std::pow (2.0f, bits);
            return std::round (x * steps) / steps;
        }

        default:
        {
            const int spice = juce::jlimit (0, 5, curve - 20);

            const float bias = 0.05f + 0.09f * (float) spice;
            const float amount = 2.0f + 3.2f * (float) spice;

            const float pre = x + bias;
            const float driven = softClip (pre, amount) - softClip (bias, amount);

            const float a = 0.02f + 0.02f * (float) spice;
            s.highpass[ch] += (driven - s.highpass[ch]) * a;

            return driven - s.highpass[ch] * (float) spice * 0.15f;
        }
    }
}

void VibrioDistortionModule::render (int lane, const StereoFrame* inputs, StereoFrame* outputs)
{
    if (lane < 0 || lane >= (int) state.size())
    {
        outputs[0] = inputs[0];
        return;
    }

    auto& s = state[(size_t) lane];

    const int curve = juce::jlimit (0, 25, (int) param (pCurve));
    const float drive = juce::jmax (0.01f, param (pDrive));
    const float tone = juce::jlimit (0.0f, 1.0f, param (pTone));
    const float highCut = juce::jlimit (0.0f, 1.0f, param (pHighCut));
    const float wet = juce::jlimit (0.0f, 1.0f, param (pDryWet) * 0.01f);
    const float level = param (pLevel);

    for (int ch = 0; ch < 2; ++ch)
    {
        const float dry = inputs[0][ch];
        float v = shape (curve, dry * drive, ch, s, tone);

        if (highCut < 1.0f)
        {
            const float a = 0.01f + highCut * 0.95f;
            s.lowpass[ch] += (v - s.lowpass[ch]) * a;
            v = s.lowpass[ch];
        }

        outputs[0][ch] = dry * (1.0f - wet) + v * level * wet;
    }
}

static ModuleDescriptor vibrioDistortionDescriptor()
{
    ModuleDescriptor d;
    d.typeId = "fx.vibriodistortion";
    d.displayName = "Vibrio Distortion";
    d.description =
        "Twenty-six distortion curves in the hardware's own order: the saturation family, "
        "rectifier and bit and rate reducers, three wavefolders, and the five spice-named "
        "overdrives whose asymmetry climbs through the list. Tone drives whichever part of a "
        "curve is sweepable - the reducers' depth, the filters' corner - and High Cut tames the "
        "fizz afterwards.";
    d.section = ModuleSection::Effect;
    d.sidebarOrder = 3;
    d.sockets = {
        audioIn  ("audioIn",  "Audio In"),
        audioOut ("audioOut", "Audio Out")
    };
    d.params = {
        makeCombo ("curve", "Curve",
            { "Off", "Light", "Soft", "Medium", "Hard", "Digital", "Wave Shaper", "Rectifier",
              "Bit Reducer Old", "Rate Reducer Old", "Low Pass", "High Pass", "Wide",
              "Soft Bounce", "Hard Bounce", "Sine Fold", "Triangle Fold", "Sawtooth Fold",
              "Rate Reducer", "Bit Reducer", "Mint", "Curry", "Saffron", "Onion", "Pepper",
              "Chili" }, 0, 0, 3),
        makeRotary ("drive",   "Drive",    0.01f, 40.0f, 1.0f, 0, {}, true),
        makeRotary ("tone",    "Tone",     0.0f, 1.0f, 0.5f, 1),
        makeRotary ("highCut", "High Cut", 0.0f, 1.0f, 1.0f, 1),
        makeRotary ("dryWet",  "Dry/Wet",  0.0f, 100.0f, 100.0f, 1, "%"),
        makeRotary ("level",   "Level",    0.0f, 2.0f, 0.9f, 1)
    };
    return d;
}

}

using VibrioDistortionModule = aquavibrio::VibrioDistortionModule;
AQUANODE_REGISTER_MODULE (VibrioDistortionModule, aquavibrio::vibrioDistortionDescriptor)
