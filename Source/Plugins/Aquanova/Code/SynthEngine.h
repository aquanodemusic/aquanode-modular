#pragma once
// Aquanode Modular - Aquanova
#include <JuceHeader.h>
#include "Voice.h"
#include "DSP/Effects.h"
#include "DSP/Vocoder.h"

namespace aquanova {

class SynthEngine
{
public:

    static constexpr int kMaxVoices = 16;

    void prepare (double sampleRate, int maxBlockSize);
    void reset();

    void setTempo (double bpm) noexcept { hostBpm = bpm; }

    void handleMidi (const juce::MidiMessage& m);
    void handleMidiOn (const juce::MidiMessage& m, int ch, bool member);

    void panic();
    void process (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi);

    ParamAccess params;

private:
    void noteOn (int note, float velocity);
    void noteOff (int note);
    void allNotesOff();

    void startVoices (int note, float velocity);
    void stopVoices (int note);

    struct MonoNote { int note; float velocity; };
    void startVoicesMono (int note, float velocity);
    void stopVoicesMono (int note);
    void retriggerMono (int note, float velocity);

    void renderVoices (juce::AudioBuffer<float>& buffer, int startSample, int numSamples);
    void runEffects (juce::AudioBuffer<float>& buffer, int startSample, int numSamples);

    void advanceArp (int numSamples, juce::MidiBuffer& out, int sampleOffset);
    double arpStepSeconds() const;

    double sampleRate = 44100.0;
    double hostBpm = 120.0;

    std::array<Voice, kMaxVoices> voices;
    juce::uint32 voiceCounter = 0;

    float modWheel = 0.0f, aftertouch = 0.0f, pitchBend = 0.0f;

public:

    bool mpe = false;
private:
    int noteChannel = 0;
    std::array<float, 17> chanBend {};
    std::array<float, 17> chanPress = [] { std::array<float, 17> a {}; a.fill (-1.0f); return a; }();
    float bendFor (int ch) const noexcept { return pitchBend + (ch >= 2 && ch <= 16 ? chanBend[(size_t) ch] : 0.0f); }
    float pressureFor (int ch) const noexcept { return ch >= 2 && ch <= 16 && chanPress[(size_t) ch] >= 0.0f ? chanPress[(size_t) ch] : aftertouch; }

    juce::Array<int> heldNotes, latchedNotes;
    juce::Array<MonoNote> monoStack;
    bool latchActive = false;
    double arpPhase = 0.0;
    int arpStep = 0, arpOctave = 0, arpDirection = 1;
    int arpSoundingNote = -1;
    double arpGateRemaining = 0.0;

    EqSection eq;
    Distortion distortion;
    ChorusSection chorus;
    CombSection comb;
    DelaySection delay;
    ReverbSection reverb;
    PanSection panner;
    Vocoder vocoder;

    DcBlocker dcPreFx, dcOutput;

    OutputLimiter limiter;

    juce::AudioBuffer<float> scratch;
    juce::AudioBuffer<float> modBuffer;
};

}
