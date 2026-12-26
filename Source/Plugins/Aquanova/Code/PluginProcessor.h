#pragma once
// Aquanode Modular - Aquanova
#include <atomic>
#include <JuceHeader.h>
#include "Parameters.h"
#include "SynthEngine.h"

namespace aquanova {

class AquaNovaProcessor : public juce::AudioProcessor,
                          public aquanode::MpeReceiver
{
public:
    void enableMpe (bool on) override { engine.mpe = on; }
    AquaNovaProcessor();
    ~AquaNovaProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                     { return true; }

    const juce::String getName() const override         { return "AquaNova"; }
    bool acceptsMidi() const override                   { return true; }
    bool producesMidi() const override                  { return false; }
    bool isMidiEffect() const override                  { return false; }
    double getTailLengthSeconds() const override        { return 4.0; }

    int getNumPrograms() override                       { return 1; }
    int getCurrentProgram() override                    { return 0; }
    void setCurrentProgram (int) override               {}
    const juce::String getProgramName (int) override    { return patchName; }
    void changeProgramName (int, const juce::String& newName) override;

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;

    juce::MidiKeyboardState keyboardState;

    bool savePatch (const juce::File& file);
    bool loadPatch (const juce::File& file);

    juce::String getPatchName() const                   { return patchName; }
    void setPatchName (const juce::String& n);

    void setModWheelFromUI (float value01) noexcept    { uiModWheel = juce::jlimit (0.0f, 1.0f, value01); }

    std::function<void()> onPatchChanged;

private:
    SynthEngine engine;
    juce::String patchName { "Init" };
    bool wasPlaying = false;

    std::atomic<float> uiModWheel { 0.0f };
    float lastSentModWheel = -1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AquaNovaProcessor)
};

}
