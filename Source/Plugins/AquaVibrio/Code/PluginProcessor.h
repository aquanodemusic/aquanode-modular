#pragma once
// Aquanode Modular - Aqua Vibrio

#include <JuceHeader.h>
#include "AquaVibrioParameters.h"
#include "AquaVibrioPatch.h"
#include "AquaVibrioFxbBank.h"
#include "AquaVibrioEngine.h"
#include "AquaVibrioClassicEngine.h"
#include "AquaVibrioNoteLayerManager.h"
#include "EmbeddedModules/ModuleRegistry.h"

namespace aquavibrio
{

class AquaVibrioProcessor : public juce::AudioProcessor,
                            public ::aquanode::MpeReceiver,
                            private juce::Timer
{
public:
    void enableMpe (bool on) override { engine.mpe = on; originalEngine.mpe = on; }
    AquaVibrioProcessor();
    ~AquaVibrioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Aqua Vibrio"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState& getState() { return apvts; }
    juce::MidiKeyboardState& getKeyboardState() { return keyboardState; }

    int loadBank (const juce::File& file);

    bool isHardwareBank() const { return ! bankPatches.empty(); }

    juce::StringArray getMissingWaveFiles() const { return missingWaveFiles; }

    float getPatchTrimDb() const { return patchTrimDb.load(); }

    int setSampledWaveFolder (const juce::File& folder);
    void refreshPatchWaves();
    juce::File getSampledWaveFolder() const { return sampledWaveFolder; }
    int getNumSampledWaves() const { return originalEngine.getNumSampledWaves(); }
    int getNumSampledTables() const { return originalEngine.getNumSampledTables(); }
    void serviceWavetables() { originalEngine.serviceWavetables(); }

    bool isClassicEngine() const { return engineMode != nullptr && engineMode->load() > 0.5f; }

    original::Engine& getClassicEngine() { return originalEngine; }

    void useClassicEngineKeepingLevel()
    {
        engineSeen.store (1);
        if (auto* p = apvts.getParameter ("EngineMode"))
            p->setValueNotifyingHost (1.0f);
    }

    static constexpr float kClassicMasterDb = 12.0f;
    void setMasterVolumeDb (float db);
    void selectPatch (int index);
    void saveCurrentPatch (const juce::File& file, const juce::String& name);

    int getCurrentPatchIndex() const { return currentPatch; }
    int getNumPatches() const { return presetNames.size(); }
    juce::String getPatchName (int index) const;
    juce::String getCurrentPatchName() const;

    NoteLayerManager& getNoteLayers() { return noteLayers; }

    int getNumEffectChains() const { return engine.getNumChains(); }
    int getEffectChainsInUse() const { return engine.getChainsInUse(); }

private:
    void timerCallback() override;

    struct ModuleLinkGuard { ModuleLinkGuard() { aquanode::forceLinkAllModules(); } };
    ModuleLinkGuard moduleLinkGuard;

    juce::AudioProcessorValueTreeState apvts;
    juce::MidiKeyboardState keyboardState;
    Engine engine;

    original::Engine originalEngine;
    std::atomic<float>* engineMode { nullptr };

    std::atomic<float>* masterVolume { nullptr };
    juce::LinearSmoothedValue<float> masterGain { 1.0f };
    std::atomic<int> engineSeen { 0 };
    int activeEngine { -1 };

    NoteLayerManager noteLayers { apvts, engine };

    std::vector<juce::File> presetFiles;
    std::vector<Patch> bankPatches;
    juce::File bankFile;
    juce::File sampledWaveFolder;

    void applyPatchWaves (const Patch& patch);
    juce::File findWaveFile (const juce::String& bankWavePath, bool wavetable) const;
    void writeCustomWaves (juce::ValueTree& state) const;
    void readCustomWaves (const juce::ValueTree& state);
    juce::var customWavesToJson() const;
    void customWavesFromJson (const juce::var& v);
    std::map<juce::String, std::vector<float>> waveFileCache;
    juce::StringArray missingWaveFiles;
    std::atomic<float> patchTrimDb { 0.0f };

    void writeSampledAudio (juce::ValueTree& state);
    void readSampledAudio (const juce::ValueTree& state);
    juce::String wavesCode, wavesLengths;
    int wavesCodeSerial { -1 };
    std::map<int, std::pair<juce::String, juce::String>> tableCodes;
    juce::StringArray presetNames;
    int currentPatch { -1 };

    double currentSampleRate { 44100.0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AquaVibrioProcessor)
};

}
