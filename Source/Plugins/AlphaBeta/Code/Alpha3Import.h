#pragma once
// Aquanode Modular - AlphaBeta
#include <JuceHeader.h>

namespace Alpha3Import {

    struct Result {
        bool ok = false;
        juce::String patchName;
        juce::String summary;
        juce::String report;
    };

    Result importFile(const juce::File& file, juce::AudioProcessorValueTreeState& apvts);
}
