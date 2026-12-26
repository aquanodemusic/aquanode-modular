#pragma once
//==============================================================================
// Nordic's modules in Aquanode: one class for all of them, around the sound in
// NordicDsp.h.
//
// How they run at 96 kHz inside a 48 kHz patch: a Nordic signal is mono, a cable
// of Aquanode carries two channels. So a cable between two Nordic modules carries
// two samples one after the other - the first in the left channel, the second in
// the right - and nothing is ever converted between them. At the border:
//   * audio from another module (stereo, -12 dB) is summed to mono, brought up to
//     the original's level and doubled in rate; audio to another module is halved in
//     rate, freed of DC (as at the original's analogue outputs) and brought back down
//   * modulation goes across as it is (a held value one way, the mean the other)
// The engine wires that (ProcessorGraph.cpp): sockets [0, n) are the doubled ones,
// [n, 2n) those of the border. At 88.2 / 96 kHz both samples are the same one.
//==============================================================================
#include "../../Modules/Core/ModuleCore.h"
#include "../../Modules/Core/KeylessModule.h"
#include "NordicDsp.h"
#include "NordicSpecs.h"

#include <array>

namespace nordic
{
constexpr float kBorderLevel = 0.25f;    // the original's full oscillator against Aquanode's -12 dBFS

// Twice the rate and back: two chains of all-passes (an elliptic half-band split in
// two), flat to 20 kHz, 90 dB down from 28 kHz, a few samples late.
struct HalfBand
{
    static constexpr int kStages = 4;
    static const std::array<float, 2 * kStages>& coefs();
    float x[2][kStages + 1] {};
    void reset() { *this = {}; }
    float chain (int c, float v) noexcept
    {
        const auto& k = coefs();
        for (int i = 0; i < kStages; ++i)
        {
            const float y = k[(size_t) (2 * i + c)] * (v - x[c][i + 1]) + x[c][i];
            x[c][i] = v;
            v = y;
        }
        x[c][kStages] = v;
        return v;
    }
    void up (float in, float& a, float& b) noexcept { a = chain (0, in); b = chain (1, in); }
    float down (float a, float b) noexcept { return 0.5f * (chain (0, b) + chain (1, a)); }
};
} // namespace nordic

class NordicModule : public aquanode::SynthModule, public aquanode::KeylessModule
{
public:
    explicit NordicModule (int type);

    static aquanode::ModuleDescriptor describe (int type);
    const nordic::Spec& specification() const { return spec; }

    aquanode::VoiceMode voiceMode() const override;
    bool freeRunsWhenGlobal() const override { return spec.group == nordic::Group::Lfo || spec.type == 200 || spec.type == 202; }
    bool needsKeys (juce::uint32 connectedInputs) const override;
    bool meetsLanes() const override { return stereoOut > 0 || voiceMode() == aquanode::VoiceMode::Global; }
    bool keysReachGlobalLane() const override { return hearsAllKeys() || oneVoice(); }
    bool acceptsGlobalMidiNotes() const override { return keysReachGlobalLane(); }
    bool isVoiceCard() const override { return spec.type == 1000; }
    bool runsByHalves() const override { return spec.type < 1000 && stereoOut == 0 && stereoIn < 0; }
    bool alwaysSounds() const override { using G = nordic::Group; return spec.group == G::Osc || spec.group == G::Filter || spec.group == G::Shaper || spec.group == G::Effect || (spec.group == G::Delay && spec.type != 178 && spec.type != 179); }
    void runHalf (int voice, int half, const aquanode::StereoFrame* in, aquanode::StereoFrame* out) override;
    bool runsInChunks() const override { return true; }
    int runUntilLook (int voice, int at, int most, const float* const* in, float* const* out) override;
    bool mayRest() const override
    {
        using G = nordic::Group;        // (what has no clock of its own and waits for no trigger)
        return (spec.group == G::Osc && spec.type != 196 && spec.type != 58 && spec.type != 13 && spec.type != 180 && spec.type != 165)
            || spec.group == G::Filter || spec.group == G::Shaper || spec.group == G::Mixer || spec.group == G::Level;
    }
    juce::uint32 mayIgnore() const override { return core->shuts(); }
    int ignoresNow (int voice) const override { return core->shutTo (voice); }
    bool hearsAgain (int voice, const float* const* in, int num) const override { return core->opens (voice, in, num); }
    void blockStart() override { if (halved != aquanode::halfRateEnabled().load (std::memory_order_relaxed)) settle(); }
    bool readsKnobsNow (int voice) const override { return until[(size_t) voice] <= 0; }
    void setKnobsDriven (bool driven) override { knobsDriven.store (driven, std::memory_order_relaxed); }
    int soundingOutputs (int numOutputs) const override { return stereoOut > 0 ? numOutputs : juce::jmin (numOutputs, numOuts); }    // (those of the border come from them)
    void followOne (const aquanode::KeylessModule* card) override { boss.store (dynamic_cast<const NordicModule*> (card), std::memory_order_release); }
    bool appliesOwnVelocity() const override { return true; }
    bool runsDoubled() const override { return true; }
    void setDoubledBorders (juce::uint32 in, juce::uint32 out) override { borderIn.store (in); borderOut.store (out); untidy.store (~0u); }
    int hearingInputs (int numInputs) const override { return borderIn.load() == 0 ? juce::jmin (numInputs, insHere) : numInputs; }
    void setConnectedSockets (juce::uint32 in, juce::uint32) override { wired.store (in); }

    void prepare (double sr) override;
    void reset() override;
    void voiceReset (int v) override;
    void voiceNoteOn (int v, int note, bool retrigger) override;
    void voiceVelocity (int v, float velocity) override;
    void voiceNoteOff (int v) override;
    double voiceTailSeconds() const override;
    // an envelope whose times a cable makes longer than its knobs say: until it is shut
    bool canHoldVoicesOpen() const override { return spec.group == nordic::Group::Env; }
    bool voiceHeldOpen (int v) const override { return stillOpen[(size_t) v] != 0; }
    void processSample (const aquanode::StereoFrame* in, aquanode::StereoFrame* out) override { run (0, in, out); }
    void processVoiceSample (int v, const aquanode::StereoFrame* in, aquanode::StereoFrame* out) override { run (v, in, out); }

    std::unique_ptr<juce::Component> createExtraContentComponent() override;
    int extraContentHeight() const override;

    // the knobs as they stand (message thread, for the screen)
    void readKnobs (float* into, int& mode) const;
    // the step a sequencer is at (-1: none), for its screen
    int position() const { return at.load (std::memory_order_relaxed); }

protected:
    nordic::Core& sound() { return *core; }

private:
    bool hearsAllKeys() const { return spec.type == 199 || spec.type == 156; }     // (Mono Keyboard, Note Detector)
    void run (int v, const aquanode::StereoFrame* in, aquanode::StereoFrame* out);
    void runSample (int v, const aquanode::StereoFrame* in, aquanode::StereoFrame* out);
    void lookAtKnobs (int v);
    void settle();                  // its rate, and everything from the start
    bool halved { false };
    std::array<char, aquanode::kMaxVoices> stillOpen {};
    std::vector<float> later;       // [voice * inputs + input]: the second half of what crossed the border (runHalf)
    void press (int v, int note, bool legato);
    void slide() noexcept;

    // one voice (Voice Mode): the keys held, the newest last, and how far the glide still has to go
    std::atomic<const NordicModule*> boss { nullptr };
    const std::atomic<float>* vibrato { nullptr };      // (Voice Mode's, for those who follow it)
    bool oneVoice() const
    {
        const auto* card = boss.load (std::memory_order_acquire);
        return card != nullptr && ! hearsAllKeys() && card->getParameterBase (0) >= 0.5f;
    }
    struct Held { int slot, note; float velocity; };
    std::array<Held, aquanode::kMaxVoices> held {};
    int numHeld { 0 };
    float glideFrom { 0.0f }, lastKey { -1.0f };

    const nordic::Spec& spec;
    std::unique_ptr<nordic::Core> core;
    const int numKnobs, numIns, numOuts, insHere, outsHere;    // (insHere: with the notes' socket)
    int twice { 2 };
    const int stereoOut;            // 2-Out, 4-Out: the first socket carries left and right across the border; this is where the sound has its right (0: not one of them)
    const int stereoIn;             // 2-In, 4-In: the socket a stereo cable from outside goes in by (-1: not one of them); its right comes after all the others
    std::array<std::array<float, 40>, aquanode::kMaxVoices> knobs {};
    std::array<int, aquanode::kMaxVoices> until {};             // samples to the next look at the knobs
    std::vector<nordic::HalfBand> ups, downs;                   // [voice * sockets + socket]
    std::vector<float> dc;
    float dcK { 0.0004f };
    std::atomic<juce::uint32> wired { 0 }, borderIn { 0 }, borderOut { 0 };
    std::atomic<int> at { -1 };
    const int every;                // samples between two looks at the knobs
    const bool patient;             // it can wait longer where nothing moves them
    std::atomic<bool> knobsDriven { true };
    std::array<float, aquanode::kMaxVoices> bentLast {};
    std::atomic<juce::uint32> untidy { ~0u };   // bit v: something may still stand at this voice's sockets of the border
};
