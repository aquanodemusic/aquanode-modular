#pragma once
// Aquanode Modular - AlphaBeta
#include <JuceHeader.h>

namespace RandomPatch {

    juce::StringArray characterNames();

    int anythingIndex();
    int superRandomIndex();

    juce::String sectionBefore(int index);

    juce::String generate(juce::AudioProcessorValueTreeState& state, int character, juce::Random& rng);
}
