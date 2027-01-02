#pragma once
//==============================================================================
// SoundRefs (7.6.3) - the sounds of a state, beside the state
//
// A module's or a plugin's state is text, with its sounds encoded in it. That
// is fine for a drum hit and hopeless for an hour of music. So whoever wants a
// state written or read can say, for this thread, where sounds go meanwhile:
//
//   Kept        as they are: shared, neither copied nor encoded. For the undo
//               history, a clone, a render's own copy of the patch ...
//   others      (ProcessorState.cpp) the files of a .aqua, of a DAW's project,
//               of the app's own session: long sounds only
//
// The state holds their names. Without an Out everything is in the state, as
// it always was. Modules, Fruit DAW and the Aquanodes nested inside ask out()
// and in() when they write or read a sound.
//==============================================================================
#include <JuceHeader.h>
#include <map>
#include <memory>

namespace aquanode::sounds
{
    struct Live
    {
        std::shared_ptr<const juce::AudioBuffer<float>> audio;
        double rate { 48000.0 };
        std::shared_ptr<const void> extra;      // what else its owner keeps with it (Fruit DAW: its name, tempo, stretch ...)
    };

    class Out
    {
    public:
        virtual ~Out() = default;
        virtual bool live() const { return false; }              // takes every sound, as it is
        virtual juce::String put (const Live&) = 0;              // its name for the state; empty: not taken, it goes into the state
    };
    class In
    {
    public:
        virtual ~In() = default;
        virtual bool get (const juce::String& name, Live& sound) = 0;
    };

    // this thread's (nullptr: none)
    Out*& out();
    In*& in();
    struct Writing { explicit Writing (Out* o) : was (out()) { out() = o; } ~Writing() { out() = was; } Out* was; };
    struct Reading { explicit Reading (In* i) : was (in()) { in() = i; } ~Reading() { in() = was; } In* was; };
    inline bool live() { return out() != nullptr && out()->live(); }

    // what two sounds of the same content are both called
    juce::String nameOf (const juce::AudioBuffer<float>&, double rate);

    class Kept final : public Out, public In
    {
    public:
        // before: what was kept last time. A sound that is the same still is not kept twice
        explicit Kept (const Kept* before = nullptr) : earlier (before) {}
        bool live() const override { return true; }
        juce::String put (const Live&) override;
        bool get (const juce::String& name, Live& sound) override;
        std::map<juce::String, Live> all;
        const Kept* earlier;                    // (only while it is filled)
    };

    // a plugin's state into another one like it, its sounds as they are
    inline void copyState (juce::AudioProcessor& from, juce::AudioProcessor& to)
    {
        Kept kept;
        juce::MemoryBlock state;
        {
            const Writing w (&kept);
            from.getStateInformation (state);
        }
        const Reading r (&kept);
        if (state.getSize() > 0) to.setStateInformation (state.getData(), (int) state.getSize());
    }
}
