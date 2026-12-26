#pragma once
// Aquanode Modular - Phizmo

#include <JuceHeader.h>
#include <vector>

namespace twtables
{
    enum Style
    {
        Pad = 1, Bass = 2, Lead = 4, Pluck = 8, Keys = 16, Bell = 32, Texture = 64, Arp = 128
    };

    constexpr int kFrameSize = 2048;

    int          count();
    juce::String name (int index);
    int          styles (int index);
    int          indexOf (const juce::String& name);
    int          pick (int styleBits, juce::Random& r);

    bool render (int index, std::vector<std::vector<float>>& frames);
}
