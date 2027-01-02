#pragma once

#include "../../Core/ModuleCore.h"

// Midi Trigger (7.6.3) - a modulation curve you draw, started by every key.
//
// The curve runs once over its Length (or round and round while the key is
// held) and then rests where it ends, which is also where it waits for the
// first key. Curves: one for all keys - the newest key starts it again, and
// everything patched to it moves together - or one per note, like an envelope.
// Trig In starts it without a key. The output runs 0..1 like an envelope's;
// the cable's Bipolar switch centres it.
// Inputs: 0 = Trig In, 1 = MIDI In. Output: 0 = Curve Out.
class MidiTriggerModule : public aquanode::SynthModule
{
public:
    static constexpr int kPoints = 512;

    enum ParamIndex { pTime = 0, pLength, pBeats, pPlay, pKeyUp, pCurves, pAmount, pVelocity, pSmooth, pDraw };
    enum Play { once = 0, loop, pingPong };

    MidiTriggerModule();

    // one curve for all keys: the global lane. Curves rebuilds the patch's routing
    bool perNote() const { return getParameterBase (pCurves) > 0.5f; }
    aquanode::VoiceMode voiceMode() const override { return perNote() ? aquanode::VoiceMode::PerVoice : aquanode::VoiceMode::Global; }
    bool acceptsGlobalMidiNotes() const override { return true; }

    void prepare (double sr) override { SynthModule::prepare (sr); reset(); }
    void reset() override;
    void voiceReset (int v) override;
    void voiceNoteOn (int v, int note, bool retrigger) override;
    void voiceNoteOff (int v) override;
    void voiceVelocity (int v, float velocity01) override;
    double voiceTailSeconds() const override;
    void blockStart() override;

    void processSample (const aquanode::StereoFrame* in, aquanode::StereoFrame* out) override { run (lanes[0], in, out); }
    void processVoiceSample (int v, const aquanode::StereoFrame* in, aquanode::StereoFrame* out) override { run (lanes[(size_t) v], in, out); }

    static const juce::StringArray& beatNames();
    static double beatsOf (int choice);
    double lengthSeconds() const;

    //=== the curve (message thread writes, audio thread reads; 0..1) ==========
    float pointAt (int i) const { return table[(size_t) juce::jlimit (0, kPoints - 1, i)].load (std::memory_order_relaxed); }
    void setPointAt (int i, float v) { table[(size_t) juce::jlimit (0, kPoints - 1, i)].store (juce::jlimit (0.0f, 1.0f, v), std::memory_order_relaxed); }
    static const juce::StringArray& shapeNames();
    void setShape (int shape);

    std::unique_ptr<juce::Component> createExtraContentComponent() override;
    int extraContentHeight() const override { return 176; }
    int preferredModuleWidth() const override { return 380; }

    bool touched { false };                   // (message thread) nobody has drawn yet: the picture says how

    juce::String saveCustomState() const override;
    void loadCustomState (const juce::String& state) override;

    // the newest curve's place (below 0: at rest) and what comes out, for the picture
    float shownPhase() const { return uiPhase.load (std::memory_order_relaxed); }
    float shownLevel() const { return uiLevel.load (std::memory_order_relaxed); }

private:
    struct Lane
    {
        double phase { 1.0 };
        int direction { 1 };
        bool running { false }, held { false }, fresh { true };
        float level { 0.0f }, velocity { 1.0f }, gate { 0.0f };
    };
    void start (Lane&);
    void letGo (Lane&);
    void run (Lane&, const aquanode::StereoFrame*, aquanode::StereoFrame*);
    float readAt (double phase) const;

    std::array<std::atomic<float>, kPoints> table;
    std::array<Lane, aquanode::kMaxVoices> lanes;
    std::array<bool, aquanode::kMaxVoices> keysDown {};       // (one curve for all: which keys hold it)
    aquanode::Memo smoothMemo;
    Lane* newest { nullptr };
    std::atomic<float> uiPhase { -1.0f }, uiLevel { 0.0f };
};
