#pragma once
//==============================================================================
// (7.6.0, Nordic) A PerVoice module that can also do without the keys: an
// oscillator that does not follow them drones, a drum with a cable at its trigger waits
// for that. Where nothing it is connected with needs the keys either, all of it runs in
// the global lane, sounding without a key (ProcessorGraph.cpp works it out).
//==============================================================================
#include <juce_core/juce_core.h>
#include <array>

namespace aquanode
{
struct KeylessModule
{
    virtual ~KeylessModule() = default;
    // connectedInputs: the sockets with a cable in them, one bit each
    virtual bool needsKeys (juce::uint32 connectedInputs) const = 0;
    // separate parts of a patch may come together in this module without becoming one (a way out)
    virtual bool meetsLanes() const = 0;
    // played keys arrive as hits even in the global lane (a mono keyboard, a note detector)
    virtual bool keysReachGlobalLane() const = 0;

    // A card may say how a patch is played (Nordic - Voice Mode: as one voice that never stops, in the
    // global lane; an octave up or down). isVoiceCard: this is such a card. followOne: whom the
    // family's modules follow (nullptr: nobody)
    virtual bool isVoiceCard() const { return false; }
    virtual void followOne (const KeylessModule* card) { juce::ignoreUnused (card); }

    // A ring of such modules with sound going round in it (an oscillator pushing its own phase) is
    // worked out half a sample at a time, one module after the other, so that the sound comes back
    // one sample of the doubled rate later, as in the original - not a whole one of the patch.
    // runsByHalves: it can. alwaysSounds: what comes out of it is sound, whatever goes in.
    // half 0 reads and writes the frames' first number, half 1 the second; the inputs of half 0 have
    // everything from outside the ring in both.
    virtual bool runsByHalves() const { return false; }
    virtual bool alwaysSounds() const { return false; }

    // Such a module reads its knobs every few samples only. readsKnobsNow: at the next sample of this voice (0 in
    // the global lane); until then the engine need not work out the cables on them. setKnobsDriven: it has such cables.
    // soundingOutputs: that many of its outputs, from the first, tell whether all of them are within bounds.
    virtual bool readsKnobsNow (int voice) const { juce::ignoreUnused (voice); return true; }
    virtual void setKnobsDriven (bool driven) { juce::ignoreUnused (driven); }
    // hearingInputs: that many of its inputs, from the first, are read at all.
    virtual int soundingOutputs (int numOutputs) const { return numOutputs; }
    virtual int hearingInputs (int numInputs) const { return numInputs; }

    // Many samples in a row (processBlock's chunks): a stream a socket, two numbers a sample. runUntilLook works on
    // samples [at, at + most), but stops where the module wants to read its knobs again; it says how many it did.
    virtual bool runsInChunks() const { return false; }
    virtual int runUntilLook (int voice, int at, int most, const float* const* in, float* const* out) { juce::ignoreUnused (voice, at, in, out); return most; }

    // Rest: what plays into a shut envelope only need not play. mayRest: this module can stand still for a while
    // and go on as if nothing had been. mayIgnore: sockets it can be deaf to (one bit each); ignoresNow: the one
    // it is deaf to at the moment (-1: none); hearsAgain: whether that ends within these samples.
    virtual bool mayRest() const { return false; }
    virtual juce::uint32 mayIgnore() const { return 0; }
    virtual int ignoresNow (int voice) const { juce::ignoreUnused (voice); return -1; }
    virtual bool hearsAgain (int voice, const float* const* in, int num) const { juce::ignoreUnused (voice, in, num); return true; }

    virtual void runHalf (int voice, int half, const std::array<float, 2>* in, std::array<float, 2>* out) { juce::ignoreUnused (voice, half, in, out); }
};
} // namespace aquanode
