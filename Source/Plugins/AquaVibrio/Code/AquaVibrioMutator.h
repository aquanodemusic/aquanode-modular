#pragma once
// Aquanode Modular - Aqua Vibrio

#include <JuceHeader.h>
#include <vector>

namespace aquavibrio
{

struct Mutator
{
    enum Strength { Gentle = 0, Medium, Wild };

    static juce::StringArray strengthNames() { return { "Gentle", "Medium", "Wild" }; }

    static int mutate (std::vector<float>& values, Strength strength, juce::Random& rng);

    static bool isMutable (int parameterIndex);
};

}
