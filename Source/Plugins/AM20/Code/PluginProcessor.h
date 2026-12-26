#pragma once
// Aquanode Modular - AM-20

#include <JuceHeader.h>
#include "Engine.h"
#include "PresetIO.h"

class AM20Processor : public juce::AudioProcessor,
                      public aquanode::MpeReceiver
{
public:
    void enableMpe (bool on) override { engine.mpe = on; }
    AM20Processor();
    ~AM20Processor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "AM-20"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; }

    int getNumPrograms() override { return juce::jmax (1, (int) bank.size()); }
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    am20::Preset currentPreset() const;
    void applyPreset (const am20::Preset& p);
    juce::String presetName { "Init" };

    juce::String effectsKept() const { return juce::String (am20::presetio::fxDescription (currentPreset())); }

    const std::vector<std::pair<int, int>>& getCables() const { return cables; }
    bool addCable (int a, int b, juce::String& why);
    void removeCable (int index);
    void clearCables();
    std::function<void()> onChange;

    bool loadPresetData (const juce::MemoryBlock& data, const juce::String& fileName, juce::String& error);
    juce::MemoryBlock presetAsAm20() const;
    juce::MemoryBlock bankAsAm20() const;
    juce::MemoryBlock presetAsFxp() const;
    juce::MemoryBlock bankAsFxb() const;
    juce::File lastPresetFile;

    std::vector<am20::Preset> bank;
    juce::String bankName { "AM-20" };
    void loadFactoryBank();

    std::atomic<bool> momentary { false };
    std::atomic<float> guiWheel { -1.0f };

   #if JUCE_ANDROID
    std::atomic<bool> highQuality { false };
   #else
    std::atomic<bool> highQuality { true };
   #endif

    juce::AudioProcessorValueTreeState apvts;
    float uiScale = 1.0f;

    static juce::String pid (int i) { return am20::paramId (i); }

private:
    am20::Engine engine;
    std::array<std::atomic<float>*, am20::NumParams> raw {};
    std::vector<am20::MidiEv> events;
    std::vector<std::pair<int, int>> cables;
    juce::SpinLock cableLock;
    std::vector<std::pair<int, int>> cablesForAudio;
    std::atomic<int> cableVersion { 0 };
    int cableVersionSeen = -1;
    int currentProgram = 0;
    std::vector<uint8_t> currentFx;
    float lastGuiWheel = -1.0f;

    void cablesChanged();
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    static std::unique_ptr<juce::XmlElement> presetToXml (const am20::Preset& p, bool withFx = false);
    static bool xmlToPreset (const juce::XmlElement& e, am20::Preset& p, bool withFx = false);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AM20Processor)
};
