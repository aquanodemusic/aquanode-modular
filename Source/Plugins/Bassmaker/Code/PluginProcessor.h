#pragma once
// Aquanode Modular - Bassmaker

#include <JuceHeader.h>
#include "Engine.h"
#include "Factory.h"
#include "Arp.h"

class BassmakerProcessor : public juce::AudioProcessor,
                           public aquanode::MpeReceiver,
                           public aquanode::plugins::SongPlayer
{
public:
    BassmakerProcessor();
    ~BassmakerProcessor() override = default;

    void enableMpe (bool on) override { engine.mpe.store (on); }

    // a Piano Roll's Play All / Stop All, and Render to File: the arpeggiator, where it is on
    double songBeats() const override { return arpOn() ? 4.0 * arpBars() * patchTempo.load() / juce::jmax (10.0, arpTempo()) : 0.0; }     // (in the patch's beats)
    void playSongFromStart (bool play) override { if (arpOn()) { arpRunning.store (play); arpRestart.store (true); } }

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void reset() override { resetWanted.store (true); }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Bassmaker"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; }

    int getNumPrograms() override { return (int) bassmaker::factory().size(); }
    int getCurrentProgram() override { return program; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    //=== presets (message thread) =============================================
    bassmaker::Values values() const;
    void apply (const bassmaker::Values&, const juce::String& name, int factoryIndex = -1);
    // the sound's own file (.bassmaker, XML)
    juce::MemoryBlock presetData (const juce::String& name) const;
    bool loadPresetData (const juce::MemoryBlock&, const juce::String& fallbackName, juce::String& error);
    // makes a new sound; kind: 0 anything, then the groups of Factory.h
    juce::String roll (int kind, juce::uint32 seed);
    static juce::StringArray rollKinds();

    juce::String presetName { "First Light" };
    juce::File lastFile;
    // what the preset was, to show that a knob has moved since
    bool isEdited() const;
    void markSaved() { saved = values(); }

    //=== the arpeggiator (message thread) =====================================
    const Acid303Pattern& arpPattern() const { return patternShown; }
    void setArpPattern (const Acid303Pattern&);
    int arpEdits() const { return patternVersion.load(); }
    bool arpOn() const { return arpRaw[0]->load() > 0.5f; }
    int arpBars() const { return juce::jlimit (1, (int) Acid303Pattern::kMaxBars, juce::roundToInt (arpRaw[1]->load())); }
    double arpTempo() const { return tempoShown.load(); }       // what it plays at now
    static const char* arpId (int i) { static const char* ids[] = { "arp_on", "arp_bars", "arp_tempo", "arp_host", "arp_key", "arp_swing", "arp_style" }; return ids[i]; }
    std::atomic<bool> arpRunning { true };      // while it is on: RUN / STOP
    bassmaker::Arp arp;

    juce::AudioProcessorValueTreeState apvts;
    bassmaker::Engine engine;
    float uiScale = 1.0f;

    static juce::String display (int param, float value);

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    std::unique_ptr<juce::XmlElement> toXml (const juce::String& name) const;
    bool fromXml (const juce::XmlElement&, const juce::String& fallbackName);
    void handle (const juce::MidiMessage&);

    std::array<std::atomic<float>*, (size_t) bassmaker::numParams> raw {};
    bassmaker::Values saved {};

    std::array<std::atomic<float>*, 7> arpRaw {};
    Acid303Pattern patternShown { Acid303Pattern::classic() }, patternPending { Acid303Pattern::classic() };
    juce::SpinLock patternLock;
    std::atomic<int> patternVersion { 1 };
    int patternSeen { 0 };
    std::atomic<bool> arpRestart { false };
    std::atomic<double> tempoShown { 126.0 }, patchTempo { 120.0 };
    std::atomic<bool> resetWanted { false };
    int program = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BassmakerProcessor)
};
