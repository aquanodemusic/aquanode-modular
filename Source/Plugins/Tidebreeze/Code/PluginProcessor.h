#pragma once
// Aquanode Modular - Tidebreeze

#include "TbParams.h"
#include "TbReader.h"
#include "TbArp.h"
#include "TbPrograms.h"
#include "TbWaveBank.h"

class TidebreezeAudioProcessor : public juce::AudioProcessor,
                                 public aquanode::MpeReceiver,
                                 private juce::AudioProcessorValueTreeState::Listener,
                                 private juce::AsyncUpdater
{
public:
    void enableMpe (bool on) override { mpeOn = on; }
    TidebreezeAudioProcessor();
    ~TidebreezeAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Tidebreeze"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

    juce::String programName { "Init Preset" }, programCategory { "Pads" };
    int currentProgram = 0;
    void loadFactoryProgram (int index);
    void rollProgram (int category, juce::uint32 seed = 0);
    void initProgram();

    tb::WaveBank bank;
    juce::String waveName (int choice) const { return bank.waveName (choice); }

    int rollWave (int archetype, juce::uint32 seed = 0, int slot = -1) { return bank.rollWave (archetype, seed, slot); }

    int loadUserWave (const juce::File& file, int slot, juce::String& error) { return bank.loadFile (file, slot, error); }
    void setUserWaveSettings (int slot, const tb::SampleSettings& s) { bank.setSampleSettings (slot, s); }
    void clearUserWave (int slot) { bank.clearSlot (slot); ensureProgramWaves(); }

    void requestWave (int choice) { bank.requestWave (choice); }
    tb::WavePtr peekWave (int choice) const { return bank.peekWave (choice); }
    void ensureProgramWaves();
    bool wavesPending() const { return bank.pending(); }
    bool waitForWaves (int timeoutMs) { return bank.waitFor (timeoutMs); }

    float meterLevel() const { return meter.load(); }
    double currentTempo() const { return tempo.load(); }
    juce::MidiKeyboardState keyboardState;

    std::function<void()> onProgramChanged;

private:
    void parameterChanged (const juce::String& id, float value) override;
    void handleAsyncUpdate() override;
    void syncEffects();
    void resetToDefaults();
    tb::ProgramTarget makeTarget();
    bool arpWasOn = false;
    int buildingProgram = 0;

    struct OscVoice
    {
        tb::WaveReader reader;
        tb::VoiceFilter filter;
        tb::Envelope feg, aeg;
        tb::Lfo lfo[2];
        float level = 1.0f, panL = 0.707f, panR = 0.707f;
        float gain = 0.0f, gainTarget = 0.0f;
        double inc = 1.0;
        int delaySamples = 0;
        bool active = false;
    };
    struct Voice
    {
        int note = -1; float velocity = 0.0f;
        int channel = 0;
        float slide0 = -1.0f;            // (7.5.3) MPE: the Slide (CC 74) the note began with - Slide moves it from there
        bool active = false, held = false, sustained = false;
        juce::uint64 age = 0;
        float glideNote = 60.0f, glideTarget = 60.0f;
        tb::Envelope peg;
        OscVoice osc[2];
    };

    void startVoice (Voice& v, int note, float velocity, bool legatoRetrigger);
    void releaseVoice (Voice& v);
    void renderVoices (float* L, float* R, int n);
    void handleNoteOn (int note, float velocity);
    void handleNoteOff (int note);

    struct OscParams
    {
        int hiWave, loWave, velSw, hiLvl, loLvl, octave, transpose, tune, delayMs, velLo, velHi, pSlope;
        bool hiRev, hiOfs, loRev, loOfs;
        int pegInt, l1Pitch, l2Pitch;
        int fType, fA, fRes, fB, fTrim, fKt, fEgA, fEgB, fVelA, fL1A, fL2A;
        int feg[9], aeg[8];
        int aLvl, aPan, aVel, aL1, aL2;
        struct L { int wave, freq, div, fade, delay, ofs; bool sync, key; } lfo[2];
    };
    struct FxParams { int type, p[5], mix, send, ret; bool on; };
    struct Params
    {
        int mode, voiceMode, porta, bend, volume;
        bool legato, hold;
        int peg[6];
        int rtCutoff, rtReso, rtEgInt, rtRelease;
        OscParams osc[2];
        bool arpOn, arpLatch;
        int arpPat, arpRes, arpOct, arpGate, arpVel, arpSwing, arpTempo;
        FxParams fx[5];
        int eqLo, eqMid, eqMidHz, eqHi, eqLoHz, eqHiHz, eqMidQ;
    } P {};

    struct Binding { std::atomic<float>* raw; int* i; bool* b; };
    std::vector<Binding> bindings;
    template <typename F> void visitParams (Params& p, F&& f);
    void readParams();

    std::array<Voice, 32> voices;
    juce::uint64 noteCounter = 0;
    std::vector<int> heldNotes;
    float bendSemis = 0.0f;
    bool sustainPedal = false;

    bool mpeOn = false;
    int noteChannel = 0;
    std::array<float, 17> chanBend {};
    std::array<float, 17> chanPress = [] { std::array<float, 17> a {}; a.fill (-1.0f); return a; }();
    std::array<float, 17> chanSlide = [] { std::array<float, 17> a {}; a.fill (-1.0f); return a; }();   // (7.5.3)
    float freePhase[2][2] {};

    tb::Arp arp;
    juce::MidiBuffer arpOut;

    struct FxSlot
    {
        int type = 0;
        std::unique_ptr<tb::Effect> fx;
        juce::String id;
    };
    std::array<FxSlot, 5> fxSlots;
    juce::SpinLock fxLock;
    juce::AudioBuffer<float> sendBuf, mfxBuf;
    tb::Svf eqLo[2], eqMid[2], eqHi[2];

    double sr = 44100.0;
    std::atomic<double> tempo { 120.0 };
    std::atomic<float> meter { 0.0f };
    std::atomic<bool> wavesWanted { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TidebreezeAudioProcessor)
};
