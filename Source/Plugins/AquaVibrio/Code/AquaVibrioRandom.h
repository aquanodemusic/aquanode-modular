#pragma once
// Aquanode Modular - Aqua Vibrio

#include <JuceHeader.h>
#include "AquaVibrioParameters.h"

namespace aquavibrio
{

class RandomPreset
{
public:
    enum Character
    {

        Bass = 0,
        SubBass,
        AcidBass,
        ReeseBass,
        FmBass,
        WobbleBass,

        Lead,
        SyncLead,
        PsyLead,
        HooverLead,
        Brass,
        Strings,
        Organ,
        Clav,
        ElectricPiano,

        Pad,
        WarmPad,
        GlassPad,
        Choir,
        Drone,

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
        Granular,

        Anything,
        NumCharacters
    };

    static juce::StringArray characterNames();

    static void generate (juce::AudioProcessorValueTreeState& state,
                          Character character, juce::Random& rng);

    static void superRandomise (juce::AudioProcessorValueTreeState& state, juce::Random& rng);

    static juce::String nameFor (Character character, juce::Random& rng);

    static juce::String wildName (juce::Random& rng);
};

}
