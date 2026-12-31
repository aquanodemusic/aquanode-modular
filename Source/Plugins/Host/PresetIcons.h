#pragma once
// Aquanode Modular - the small buttons of Phizmo and PhizmOsc: the arrows that step through
// the presets, and the die beside a waveform's loader.
#include <JuceHeader.h>

namespace aquanode::plugins
{
    class PresetIconButton : public juce::Button
    {
    public:
        enum Icon { Previous, Next, Dice };

        PresetIconButton (Icon i, const juce::String& tip, juce::Colour top, juce::Colour bottom, juce::Colour rim, float corner)
            : juce::Button (tip), icon (i), bodyTop (top), bodyBottom (bottom), outline (rim), round (corner)
        {
            setTooltip (tip);
        }

        void clicked() override
        {
            if (icon == Dice)
            {
                pips = 1 + juce::Random::getSystemRandom().nextInt (6);
                repaint();
            }
        }

        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            auto b = getLocalBounds().toFloat().reduced (1.5f);
            if (icon != Dice)
            {
                const float rad = juce::jmin (b.getHeight() * 0.5f, b.getHeight() * round);
                g.setGradientFill (juce::ColourGradient (bodyTop, b.getTopLeft(), bodyBottom, b.getBottomLeft(), false));
                g.fillRoundedRectangle (b, rad);
                g.setColour (outline.withAlpha (over ? 1.0f : 0.7f));
                g.drawRoundedRectangle (b, rad, 1.2f);
                if (down) { g.setColour (juce::Colours::black.withAlpha (0.3f)); g.fillRoundedRectangle (b, rad); }
                const auto c = b.getCentre();
                const float h = b.getHeight() * 0.27f, w = h * 0.95f, d = icon == Next ? 1.0f : -1.0f;
                juce::Path tri;
                tri.addTriangle (c.x - d * w * 0.8f, c.y - h, c.x - d * w * 0.8f, c.y + h, c.x + d * w, c.y);
                g.setColour (juce::Colours::white.withAlpha (0.92f));
                g.fillPath (tri);
                return;
            }

            const float s = juce::jmin (b.getWidth(), b.getHeight());
            const auto die = b.withSizeKeepingCentre (s, s);
            g.setGradientFill (juce::ColourGradient (juce::Colours::white, die.getTopLeft(), juce::Colour (0xffd9cfe6), die.getBottomRight(), false));
            g.fillRoundedRectangle (die, s * 0.22f);
            g.setColour (over ? outline.brighter (0.4f) : outline);
            g.drawRoundedRectangle (die, s * 0.22f, 1.3f);
            if (down) { g.setColour (juce::Colours::black.withAlpha (0.25f)); g.fillRoundedRectangle (die, s * 0.22f); }
            g.setColour (juce::Colour (0xff3a1a52));
            const float r = s * 0.095f, o = s * 0.25f;
            auto pip = [&] (float dx, float dy)
            {
                g.fillEllipse (die.getCentreX() + dx * o - r, die.getCentreY() + dy * o - r, 2.0f * r, 2.0f * r);
            };
            if (pips % 2 == 1) pip (0, 0);
            if (pips >= 2) { pip (-1, -1); pip (1, 1); }
            if (pips >= 4) { pip (1, -1); pip (-1, 1); }
            if (pips == 6) { pip (-1, 0); pip (1, 0); }
        }

    private:
        Icon icon;
        juce::Colour bodyTop, bodyBottom, outline;
        float round;
        int pips = 5;
        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PresetIconButton)
    };
}
