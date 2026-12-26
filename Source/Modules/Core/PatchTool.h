#pragma once
//==============================================================================
// (7.6.0, Nordic) A module that turns the knobs of other modules in its patch
// (Nordic - Variations, Mutator, Morph Pad): it is told which patch it is in, and tells the
// undo history which knobs it moves while a cable plays it.
//==============================================================================
#include <JuceHeader.h>
#include <map>
#include <set>

class AquanodeModularAudioProcessor;

namespace aquanode
{
struct PatchTool
{
    virtual ~PatchTool() = default;
    // set when it joins a patch (attachModuleHooks); message thread
    virtual void attachTo (AquanodeModularAudioProcessor*) = 0;
    // the knobs it moves while it plays by itself: playing, not edits (nullptr: it only moves them when asked)
    virtual const std::map<int, std::set<juce::String>>* knobsItPlays() const { return nullptr; }
    // false while the knobs it moves have still to follow its own: the undo history waits, so the two are one step
    virtual bool isSettled() const { return true; }
};
} // namespace aquanode
