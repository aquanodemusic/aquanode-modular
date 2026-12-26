#pragma once
//==============================================================================
// Opens a .pch2 patch file as an Aquanode patch: every module as
// its Nordic counterpart with the knobs where they were, every cable, the morphs,
// the way the voices are used, both of its areas. Reads the file only.
//==============================================================================
#include <juce_core/juce_core.h>

class AquanodeModularAudioProcessor;

namespace nordic
{
struct Spec;
int cardHeightOf (const Spec&);         // about how high its card is on the canvas (without what Variations and the like draw)

// whether the bytes are a patch (or a performance) of the original
bool isPatchFile (const juce::MemoryBlock&);

// the patch as Aquanode's own patch XML (nullptr: it could not be read; problem says why).
// report: what had to be left out or done another way, a line each (empty: nothing)
std::unique_ptr<juce::XmlElement> toAquanodePatch (const juce::MemoryBlock&, juce::StringArray& report, juce::String& problem);

// the last patch opened: what its report said (message thread; the editor shows it once)
juce::StringArray& lastReport();

// ... and back: the patch's Nordic modules as such a file. left: what it has no place for, in words;
// false: it could not be written at all (problem)
bool toPatchFile (const AquanodeModularAudioProcessor& patch, juce::MemoryBlock& file, juce::StringArray& left, juce::String& problem);

// The ways the original draws no cable for: to the effects and over the Buses. lane: 0 .. 3 the effects', 4 .. 7 the Buses'
struct Lane { int lane, jack; };
std::vector<Lane> sendsTo (int type, int choice);           // (Stereo Out, Quad Out: which of its outs goes where)
std::vector<Lane> hearsFrom (int type, int choice);         // (Effects In, Stereo In, Quad In: which in takes what)
inline bool goesOut (int type, int choice) { return type == 4 ? choice < 2 : type == 3 && choice == 0; }
inline int outsideJack (int type, int choice) { return type == 170 && choice < 2 ? 2 : type == 171 && choice == 0 ? 4 : -1; }      // the in the Audio In goes to
} // namespace nordic
