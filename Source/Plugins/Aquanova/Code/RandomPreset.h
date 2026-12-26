#pragma once
// Aquanode Modular - Aquanova
#include <JuceHeader.h>
#include "Parameters.h"

namespace aquanova {

class RandomPreset
{
public:
    enum Character
    {

        Bass = 0,
        SubBass,
        AcidBass,
        Acid303,
        WobbleBass,

        Lead,
        SyncLead,
        Flute,
        SineFlute,
        FMClassic,
        Brass,
        Strings,
        Organ,
        Clav,
        ElectricPiano,

        Pad,
        GlassPad,
        WarmPad,
        Drone,
        Choir,

        Pluck,
        Bell,
        Metallic,
        Stab,
        Blip,

        Arp,
        ResoSweep,
        Riser,
        Formant,
        NoiseFX,
        Atmosphere,

        Anything,
        NumCharacters
    };

    static juce::StringArray characterNames();

    static void generate (juce::AudioProcessorValueTreeState& state,
                          Character character,
                          juce::Random& rng);

    static juce::String nameFor (Character character, juce::Random& rng);

    static void superRandomise (juce::AudioProcessorValueTreeState& state, juce::Random& rng);

    static juce::String wildName (juce::Random& rng);
};

}
