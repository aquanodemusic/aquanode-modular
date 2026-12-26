#pragma once
//==============================================================================
// A sound, as the settings of a patch: what the original called a variation (eight of
// them share one patch), and what its genetics work on. Nordic - Variations, Morph Pad,
// Mutator and Preset Generator are made of this.
//==============================================================================
#include <JuceHeader.h>
#include "NordicSpecs.h"
#include "../../Modules/Core/ModuleCore.h"

#include <map>
#include <set>
#include <vector>

class AquanodeModularAudioProcessor;

namespace nordic
{
struct Sound
{
    // one module's settings, in the order of keptParams (its type)
    struct Part { juce::String type; std::vector<float> v; };
    std::map<int, Part> parts;                      // by the module's number in the patch
    std::map<juce::String, float> depths;           // the cables onto knobs: "3.out0>7.p1" -> how far

    bool empty() const { return parts.empty(); }
    void write (juce::XmlElement&) const;           // compact: a line of numbers per module
    static Sound read (const juce::XmlElement&);
};

// a saved state of Variations or the Mutator, its modules under other numbers
juce::String renumbered (const juce::String& state, const std::map<int, int>& now);

enum class Keeps { Nordic, All };                   // the Nordic modules (and the level of Audio Out), or every module

// which parameters of a module a sound keeps (all but buttons; for the others what a State Morph would)
const std::vector<int>& keptParams (const juce::String& typeId);

Sound capture (const AquanodeModularAudioProcessor&, Keeps);
// puts a sound into the patch; false: nothing had to move. lists: a choice changed (the cards' layouts may)
bool apply (AquanodeModularAudioProcessor&, const Sound&, bool* lists = nullptr);
// somewhere between several, by weight: knobs glide, choices are those of the heaviest
Sound between (const std::vector<std::pair<const Sound*, float>>&);
// every knob in which they differ, by module
std::map<int, std::set<juce::String>> differing (const std::vector<const Sound*>&);

//==============================================================================
// Genetics
//==============================================================================
// what can be kept as it is
enum Trait { Osc, Filter, Envelope, Modulation, Shape, Mix, Space, Steps, kTraits };
const char* traitName (int);
juce::Colour traitColour (int);
Trait traitOf (const Spec&);

enum class Pitches { Keep, Musical, Free };         // tuning knobs: untouched; by octaves, fifths and fourths; anywhere

struct Breeding
{
    float chance { 0.35f };         // how many of the knobs
    float range { 0.25f };          // how far
    Pitches pitches { Pitches::Musical };
    bool locked[kTraits] {};
};

Sound mutated (const Sound& mother, const Breeding&, juce::Random&);        // the mother, a little different
Sound randomised (const Sound& mother, const Breeding&, juce::Random&);     // new values, wherever they fall
Sound crossed (const Sound& mother, const Sound& father, const Breeding&, juce::Random&);       // long stretches of the one and the other

// a sound's face: what its knobs are at, as bars in the colours of the modules
struct Bar { float height; juce::Colour colour; };
std::vector<Bar> faceOf (const Sound&, int bars);
void paintFace (juce::Graphics&, juce::Rectangle<float>, const std::vector<Bar>&, float alpha);
} // namespace nordic
