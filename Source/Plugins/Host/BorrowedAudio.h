#pragma once
#include <JuceHeader.h>
namespace aquanode
{
    // Save and conversion borrow a plugin member for a synchronous read.
    struct BorrowedAudio
    {
        void operator() (const juce::AudioBuffer<float>*) const noexcept {}
    };
    inline std::shared_ptr<const juce::AudioBuffer<float>> borrowAudio (const juce::AudioBuffer<float>& b)
    {
        return { &b, BorrowedAudio{} };
    }
}
