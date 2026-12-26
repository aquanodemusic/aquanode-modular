#pragma once
//==============================================================================
// Nordic Canvas: a patch of nothing but Nordic modules on one card, that opens and saves
// the original's .pch2 files. It is an Aquanode inside the patch (as Aquanode Modular's own
// card is), with a toolbar and a look of its own. What the original did without a cable is
// done here without one too: Stereo Out goes out, or finds the Effects In of its bus.
//==============================================================================
#include "NordicPatch.h"
#include "NordicPresets.h"
#include "../../Engine/PluginProcessor.h"

namespace nordic
{
// Aquanode Background Mode: the background Aquanode Modular itself had when the button was pressed, kept
struct Backcloth
{
    bool on { false }, glass { false }, grid { true }, leaves { false };
    juce::Colour plain;                                      // (the plain looks)
    std::array<juce::Colour, aquanode::ThemeColours::NumSlots> palette;     // (Glass)
    static Backcloth now();
    juce::String toString() const;
    static Backcloth from (const juce::String&);
};

class CanvasProcessor final : public AquanodeModularAudioProcessor, private juce::Timer
{
public:
    CanvasProcessor();
    ~CanvasProcessor() override { stopTimer(); }

    const juce::String getName() const override { return "Nordic Canvas"; }
    juce::AudioProcessorEditor* createEditor() override;
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    int width { 760 }, height { 560 };                       // the card
    bool green { false };                                    // red as the original was, or (three seconds on the empty bar) green
    juce::Colour band() const { return juce::Colour (green ? 0xff2c8f6b : 0xffb8232f); }
    Backcloth cloth;

    // its programs: the generator's shelf (for whoever asks a plugin for its presets, like the Random Preset Cloud)
    int getNumPrograms() override;
    int getCurrentProgram() override { return program; }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;

    void startPatch();                                       // a small sound to begin with
    bool open (const juce::MemoryBlock& file, const juce::String& name, juce::String& problem);     // a .pch2 (or an Aquanode patch: its Nordic modules)
    bool take (MadeSound sound);                             // one of the generator's
    juce::String roll (int kind, juce::uint32 seed);         // a new one: here at once, its level a moment later (heard in the background, or when somebody wants the state)
    bool save (juce::MemoryBlock& file, juce::StringArray& left, juce::String& problem) { settle(); return toPatchFile (*this, file, left, problem); }
    juce::String kindShown;                                  // (what the generator called it)
    bool preset (int bank, int sound);                       // one of presetBanks()
    int shownBank { 0 }, shownSound { -1 };                  // the one taken last (-1: none), for the arrows beside Presets

    // the ways out, wired as the original has them; true: something had to be done
    bool tidy();
    int hiddenOut() const;                                   // the Audio Out that is not shown
    int hiddenIn() const;                                    // ... and the Audio In, where a Stereo In asks for one (-1: none)

    // the sound as eight knobs (cutoff, resonance, attack, release and the four big dials), 0 .. 1
    static constexpr int kKnobs = 8;
    float knob (int which) const;
    void turn (int which, float value);

private:
    int program { 0 };
    bool put (const juce::XmlElement&, const juce::String& name);
    void settle();                                           // the level of the sound rolled last, now
    void levelFrom (Audition&);
    void timerCallback() override;
    juce::SharedResourcePointer<Kitchen> kitchen;
    std::shared_ptr<int> here { std::make_shared<int> (0) };        // (another one for every sound: what is late finds nobody)
    int rolledKind { 0 };
    juce::uint32 rolledSeed { 0 }, rolledAt { 0 };           // 0: nothing waits for its level
    bool cooking { false };
};
} // namespace nordic
