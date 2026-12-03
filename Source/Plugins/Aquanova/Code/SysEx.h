#pragma once
// Aquanode Modular - Aquanova
#include <JuceHeader.h>
#include "ParameterTable.h"

namespace aquanova {

class SysEx
{
public:
    static constexpr int kBlock1Size = 296;
    static constexpr int kBlock2Size = 98;
    static constexpr int kNameOffset = 9;
    static constexpr int kNameLength = 16;
    static constexpr int kBlock1DataOffset = 25;
    static constexpr int kBlock1DataLength = 270;
    static constexpr int kBlock2DataOffset = 9;
    static constexpr int kBlock2DataLength = 88;

    struct Program
    {
        juce::String name;
        juce::uint8 voiceData  [kBlock1DataLength] { };
        juce::uint8 effectData [kBlock2DataLength] { };
        bool hasEffects = false;
    };

    static bool isHardwareMessage (const juce::uint8* d, int size);

    static juce::Array<Program> readBank (const juce::MemoryBlock& fileContents);

    static juce::MemoryBlock writeBank (const juce::Array<Program>& programs, int deviceNumber = 0);

    static void applyToState (const Program& p, juce::AudioProcessorValueTreeState& state);

    static Program captureFromState (juce::AudioProcessorValueTreeState& state,
                                     const juce::String& name,
                                     const Program* base = nullptr);
};

namespace SysExMap
{
    struct Entry
    {
        int hardwareIndex;
        int block;
        int byteOffset;
    };

    const Entry* entries();
    int numEntries();
}

}
