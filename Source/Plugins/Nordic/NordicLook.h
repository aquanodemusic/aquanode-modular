#pragma once
//==============================================================================
// The Nordic modules' own look, the same in every colourway: a pale panel with a
// coloured band per kind of module, flat knobs with a plain black line, dark
// readouts with light figures, a green trace on a teal screen, and jacks in the red,
// blue and yellow every patch cable of the original had. In its spirit, drawn anew.
//==============================================================================
#include <JuceHeader.h>
#include "NordicSpecs.h"
#include "../../Modules/Core/ModuleCore.h"

namespace nordic
{
juce::Colour groupColour (Group);

// the module's specification, or nullptr for any module that is not Nordic
const Spec* specFor (const aquanode::ModuleDescriptor&);
inline bool isStandIn (const aquanode::ModuleDescriptor& d) { return d.typeId.startsWith ("plugin.nordic.standin"); }     // (one of Aquanode's own in the place of a module that could not be listened to)
inline bool isNordic (const aquanode::ModuleDescriptor& d) { return d.typeId.startsWith ("plugin.nordic.") && ! isStandIn (d); }

juce::LookAndFeel& lookAndFeel();
// a flat button of a card's own (Variations, Mutator, Canvas ...): white with a dark line, filled when it is on
struct FlatButton : juce::Button
{
    explicit FlatButton (const juce::String& text) : juce::Button (text) { setButtonText (text); }
    juce::Colour band { 0xff2c8f6b };
    bool struck { false };         // (switched off: a line through it)
    bool list { false };           // (opens a list: a little arrow)
    void paintButton (juce::Graphics&, bool over, bool down) override;
};
juce::Colour textColour();

void paintCard (juce::Graphics&, juce::Rectangle<float> card, float headerBottom, juce::Colour band);
void paintJack (juce::Graphics&, juce::Point<float> centre, float radius, char kind, aquanode::SocketKind);
char jackKind (const Spec&, const juce::String& socketId);
// a sequencer's sixteen steps, as they stand
struct StepsView
{
    float value[16] {};
    bool on[2][16] {};
    int length { 16 }, at { -1 };
    bool values { true }, centred { false };
};
juce::Rectangle<float> stepsRow (juce::Rectangle<float> screen, bool values, int row);      // 0: the values (or the first triggers), 1: the triggers below
void paintSteps (juce::Graphics&, juce::Rectangle<float>, const StepsView&, juce::Colour band);
void paintKeys (juce::Graphics&, juce::Rectangle<float>, int lit);      // bit 0: C
int keyAt (juce::Rectangle<float>, juce::Point<float>);                 // -1: none
void paintScreen (juce::Graphics&, juce::Rectangle<float>, const std::vector<std::vector<float>>& lines, Screen, juce::Colour band);
} // namespace nordic
