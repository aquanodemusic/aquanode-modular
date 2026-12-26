#pragma once
//==============================================================================
// What the original did with a whole patch, a card each: Variations (eight sounds out of
// one patch), Mutator (its genetics) and Morph Pad (between four variations). They turn the
// other modules' knobs, on the message thread; the sounds themselves are in NordicSound.h.
//==============================================================================
#include "NordicModules.h"
#include "NordicControl.h"
#include "NordicSound.h"
#include "../../Modules/Core/PatchTool.h"

class NordicPatchCard : public NordicModule, public aquanode::PatchTool, protected juce::Timer
{
public:
    explicit NordicPatchCard (int type) : NordicModule (type), counter (static_cast<nordic::Counter&> (sound())) {}
    ~NordicPatchCard() override { stopTimer(); }

    void attachTo (AquanodeModularAudioProcessor* p) override { patch = p; if (patch != nullptr && ! isTimerRunning()) startTimerHz (30); }
    const std::map<int, std::set<juce::String>>* knobsItPlays() const override { return played && ! moves.empty() ? &moves : nullptr; }
    bool isSettled() const override { return length <= 0.0; }

    // bumped when other modules' knobs were moved (its card has theirs follow); lists: a choice changed
    std::atomic<juce::uint32> moved { 0 };
    std::atomic<bool> lists { false };
    std::atomic<juce::uint32> changed { 0 };        // something on its own card is different

protected:
    virtual void look() = 0;                        // thirty times a second
    void timerCallback() override;

    void go (const nordic::Sound&, double seconds = 0.0);       // to that sound, at once or on the way for a while
    bool travelling() const { return length > 0.0; }
    void stopTravelling() { length = 0.0; }
    bool rose (int input);                          // since last asked
    float knobNow (int i) const;                    // with what is cabled into it, while the sound runs
    bool wiredIn (int i) const { return ((cables >> i) & 1u) != 0; }
    void said() { changed.fetch_add (1); }
    void pulse (float number) { counter.give[0].store (number); counter.pulses.fetch_add (1); }

    AquanodeModularAudioProcessor* patch { nullptr };
    nordic::Counter& counter;
    std::map<int, std::set<juce::String>> moves;    // the knobs it can move
    bool played { false };                          // ... and a cable does

private:
    void put (const nordic::Sound&);
    nordic::Sound from, to;
    double length { 0.0 }, since { 0.0 };
    juce::uint32 cables { 0 }, ran { 0 }, risen[nordic::Counter::kIns] {};
    bool running { false }, heardRises { false };
    int tick { 0 };
    std::atomic<juce::uint32> wiredNow { 0 };
    void setConnectedSockets (juce::uint32 in, juce::uint32 out) override { NordicModule::setConnectedSockets (in, out); wiredNow.store (in); }
};

class NordicVariationsModule final : public NordicPatchCard
{
public:
    NordicVariationsModule() : NordicPatchCard (1001) {}

    int current() const { return adrift ? -1 : now; }
    bool filled (int n) const { return ! sounds[(size_t) n].empty() || n == now; }
    nordic::Sound at (int n) const;                 // (the lit one as it is this moment)
    void choose (int n);
    void copyTo (int n);                            // what is heard, onto that pad
    void keep (int n, nordic::Sound s);
    void varyRest();                                // the other seven: this one, a little different each
    void letGo();                                   // something else moves the knobs from here (Morph Pad, Mutator)

    juce::String saveCustomState() const override;
    void loadCustomState (const juce::String&) override;
    std::unique_ptr<juce::Component> createExtraContentComponent() override;
    int preferredModuleWidth() const override { return 340; }
    int extraContentHeight() const override { return 146; }

private:
    void look() override;
    nordic::Keeps keeps() const { return getParameterBase (2) >= 0.5f ? nordic::Keeps::All : nordic::Keeps::Nordic; }
    std::array<nordic::Sound, 8> sounds;
    int now { 0 }, asked { 0 }, selected { -1 };
    bool adrift { false };
};

class NordicMutatorModule final : public NordicPatchCard
{
public:
    enum Kind { Mutate, Randomise, Cross, Between, kKinds };
    enum Who { Mother = 8, Father = 9 };            // (0 .. 7: the children)

    NordicMutatorModule() : NordicPatchCard (1002) {}

    const nordic::Sound& who (int i) const { return i == Mother ? mother : i == Father ? father : children[(size_t) i]; }
    int playing() const { return heard; }
    void play (int i);
    void breed (Kind);
    void make (int parent);                         // what is heard becomes the Mother or the Father
    bool toVariation (int n);
    bool hasVariations() const;
    bool locked (int trait) const { return ((locks >> trait) & 1) != 0; }
    void lock (int trait, bool on) { locks = on ? locks | (1 << trait) : locks & ~(1 << trait); said(); }

    juce::String saveCustomState() const override;
    void loadCustomState (const juce::String&) override;
    std::unique_ptr<juce::Component> createExtraContentComponent() override;
    int preferredModuleWidth() const override { return 360; }
    int extraContentHeight() const override { return 300; }

private:
    void look() override;
    nordic::Sound mother, father;
    std::array<nordic::Sound, 8> children;
    int heard { -1 }, locks { 0 };
    Kind last { Mutate };
    juce::Random dice;
};

class NordicMorphPadModule final : public NordicPatchCard
{
public:
    NordicMorphPadModule() : NordicPatchCard (1003) {}

    juce::Point<float> position() const { return shown; }
    int corner (int i) const { return juce::jlimit (0, 7, (int) getParameterBase (2 + i)); }
    NordicVariationsModule* variations() const;

    std::unique_ptr<juce::Component> createExtraContentComponent() override;
    int preferredModuleWidth() const override { return 300; }
    int extraContentHeight() const override { return 236; }
    bool isSettled() const override;

private:
    void look() override;
    juce::Point<float> shown, done { -1.0f, -1.0f };
    int corners { -1 };
};
