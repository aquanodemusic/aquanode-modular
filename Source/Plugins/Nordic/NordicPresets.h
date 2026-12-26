#pragma once
//==============================================================================
// Sounds for the Nordic modules, made here: fifteen ways to build an instrument out of them
// (NordicPresets.cpp), each with its own room for chance, and a shelf of finished ones. A
// sound is a whole Aquanode patch of Nordic modules, with eight variations and the morph
// dials wired: 1 wheel, 2 velocity, 5 Bright, 6 Length, 7 Motion, 8 Space.
//==============================================================================
#include <JuceHeader.h>

namespace nordic
{
struct MadeSound
{
    std::unique_ptr<juce::XmlElement> patch;
    juce::String name;
    int kind { 0 };                     // presetKinds
    int build { -1 };                   // which instrument: two sounds of the same one differ in their knobs only
};

const juce::StringArray& presetKinds();                         // "Anything", "Bass" ...
MadeSound makeSound (int kind, juce::uint32 seed);              // a new one; the same seed, the same sound (played once to find its level: a tenth of a second or more)
MadeSound sketchSound (int kind, juce::uint32 seed);            // ... as it is before anyone has listened to it: at once

// Making one in steps, for whoever does not want to wait: listen() on a thread of its own, the rest on the message thread.
//     auto a = std::make_shared<Audition> (kind, seed);  loop: a->listen(); if (a->done()) take (a->sound);
class Audition
{
public:
    Audition (int kind, juce::uint32 seed);
    explicit Audition (MadeSound);                              // (only its level)
    ~Audition();
    void listen (const std::atomic<bool>* stop = nullptr);
    bool done();                                                // false: it said nothing, and the next one is waiting to be heard
    void forget();                                              // (message thread: nobody waits for it any more)
    bool first() const { return go == 0; }                      // it is the one sketchSound gives
    MadeSound sound;
    juce::String level;                                         // (for NordicShelfLevels.inc)
    float gain { 0.0f };

private:
    static constexpr double kRate = 24000.0;                    // (half as much work; the sound is made at twice that)
    static constexpr int kBlock = 128;
    struct Player;
    void next();
    std::unique_ptr<Player> player;
    int kindWanted { 0 };
    juce::uint32 seedWanted { 0 };
    int go { 0 };
};

// One quiet thread for all of them (a juce::SharedResourcePointer). ready() comes on the message thread, once the sound
// has its level; alive: who waits for it still exists.
class Kitchen
{
public:
    ~Kitchen() { stop.store (true); pool.removeAllJobs (true, 20000); }
    void cook (std::shared_ptr<Audition>, std::weak_ptr<int> alive, std::function<void (Audition&)> ready);

private:
    std::atomic<bool> stop { false };
    juce::ThreadPool pool { juce::ThreadPoolOptions{}.withThreadName ("Nordic sounds").withNumberOfThreads (1).withDesiredThreadPriority (juce::Thread::Priority::low) };
};

struct ShelfEntry { juce::String name; int kind; };
const std::vector<ShelfEntry>& presetShelf();                   // the finished ones, by kind
MadeSound shelfSound (int index, bool levelled = true);     // (its level: NordicShelfLevels.inc, written by the test "levels")

// What Nordic Canvas' Presets offers: the shelf above first, then whatever a build brings along
struct Bank
{
    struct Sound { juce::String group, name; std::function<juce::MemoryBlock()> file; };       // (a .pch2; no file: the shelf's)
    juce::String name;
    std::vector<Sound> sounds;                                  // (one group after the other)
};
bool registerBanks (std::function<std::vector<Bank>()>);
const std::vector<Bank>& presetBanks();

juce::StringArray presetProblems();                             // (tests: names of knobs or sockets that do not exist)
} // namespace nordic
