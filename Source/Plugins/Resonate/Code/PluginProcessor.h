#pragma once
// Aquanode Modular - Resonate

#include <JuceHeader.h>
#include <atomic>
#include "ResonatorCore.h"
#include "ResonatorCoreDark.h"
#include "NativeEngine.h"
#include "CrispEngine.h"

class ResonateAudioProcessor : public juce::AudioProcessor,
                               private juce::AudioProcessorValueTreeState::Listener
{
public:
    static constexpr int MAX_RESONATORS = 7;
    static constexpr int NUM_ENGINES = 4;
    enum EngineId { EngineModelled = 0, EngineNative = 1, EngineCrisp = 2, EngineDark = 3 };

    static juce::String enginePrefix(int engine)
    {
        switch (engine)
        {
            case EngineNative: return "nat_";
            case EngineCrisp:  return "crs_";
            case EngineDark:   return "drk_";
            default:           return {};
        }
    }

    ResonateAudioProcessor();
    ~ResonateAudioProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

#ifndef JucePlugin_PreferredChannelConfigurations
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
#endif

    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    const juce::String getName() const override;
    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int index, const juce::String& newName) override;

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getParameters() { return parameters; }

    enum FilterType { Lowpass = 0, Highpass, Bandpass, Notch };
    enum ProcessingMode { ModeA = 0, ModeB = 1 };

    bool savePresetToFile(const juce::File& file);
    bool loadPresetFromFile(const juce::File& file);
    static juce::File getDefaultPresetDirectory();

    int getMidiNoteForResonator(int index) const
    {
        return (index >= 0 && index < MAX_RESONATORS) ? midiDisplayNote[index].load() : -1;
    }

    int getNumRunningEngines() const
    {
        int n = 0;
        for (bool a : engineActive) n += a ? 1 : 0;
        return n;
    }

    int getSelectedEngine() const
    {
        return juce::jlimit(0, NUM_ENGINES - 1,
            static_cast<int>(parameters.getRawParameterValue("engine")->load() + 0.5f));
    }

private:
    juce::AudioProcessorValueTreeState parameters;

    void parameterChanged(const juce::String& id, float newValue) override;
    void restoreState(const juce::ValueTree& state);
    int lastEngine = 0;
    bool restoring = false;
    double currentSampleRate = 44100.0;

    struct ResRefs
    {
        std::atomic<float>* enabled = nullptr; std::atomic<float>* pitch = nullptr;
        std::atomic<float>* fine = nullptr;    std::atomic<float>* gain = nullptr;
        std::atomic<float>* decay = nullptr;   std::atomic<float>* color = nullptr;
        std::atomic<float>* cnst = nullptr;    std::atomic<float>* pan = nullptr;
    };
    struct EngineRefs
    {
        std::atomic<float>* note = nullptr;     std::atomic<float>* decay = nullptr;
        std::atomic<float>* color = nullptr;    std::atomic<float>* constMode = nullptr;
        std::atomic<float>* mode = nullptr;     std::atomic<float>* perRes = nullptr;
        std::atomic<float>* filterOn = nullptr; std::atomic<float>* filterFreq = nullptr;
        std::atomic<float>* filterType = nullptr; std::atomic<float>* width = nullptr;
        ResRefs res[MAX_RESONATORS];

        std::atomic<float>* center = nullptr;  std::atomic<float>* expDecay = nullptr;
        std::atomic<float>* os2x = nullptr;    std::atomic<float>* smooth = nullptr;
        std::atomic<float>* chorus = nullptr;  std::atomic<float>* lfoRate = nullptr;
        std::atomic<float>* lfoDepth = nullptr;
    };
    EngineRefs refs[NUM_ENGINES];
    void cacheRefs();

    struct Snapshot
    {
        double note = 48, decay = 75, color = 45;
        bool   constMode = false, perRes = false, filterOn = false;
        double filterFreq = 1000; int filterType = 0; int mode = 0; float width = 1.0f;
        struct R { bool enabled = false; int pitch = 0; double fine = 0, gain = 0, decay = 50, color = 50; bool cnst = false; double pan = 0; } res[MAX_RESONATORS];
    };
    Snapshot snapshot(int engine) const;
    double midiNoteFor(int idx) const;

    template <class VoiceT, class StageT, class BiquadT>
    struct ModelBank
    {
        VoiceT  voice[MAX_RESONATORS];
        float   resGain[MAX_RESONATORS] = {};
        bool    resOn[MAX_RESONATORS] = {};
        StageT  stage[2];
        BiquadT filt[2];
        bool    filterOn = false;
        float   width = 1.0f;
        float   panL[MAX_RESONATORS] = {}, panR[MAX_RESONATORS] = {};
    };
    ModelBank<ResModel::Voice, ResModel::InputStage, ResModel::InputBiquad>             modelled;
    ModelBank<ResModelDark::Voice, ResModelDark::InputStage, ResModelDark::InputBiquad> dark;

    template <class Bank> void prepareModelBank(Bank& b, double sr);
    template <class Bank> void updateModelBank(Bank& b, const Snapshot& s, double sr);
    template <class Bank> void renderModelBank(Bank& b, const float* const in[2], int n, int nIn, int nOut, float* outL, float* outR);

    struct NativeBank
    {
        NativeEngine::NativeResonate res[MAX_RESONATORS];
        NativeEngine::NativeSVF      filter;
        bool  filterOn = false; int filterType = 0; int mode = 0;
        float width = 1.0f;
        float panL[MAX_RESONATORS] = {}, panR[MAX_RESONATORS] = {};
    } native;
    void updateNative(const Snapshot& s, double sr);
    void renderNative(const float* const in[2], int n, int nIn, int nOut, float* outL, float* outR);

    CrispEngine::Engine crisp;
    CrispEngine::Params crispParams(const Snapshot& s) const;

    static void computePans(const Snapshot& s, float* panL, float* panR);

    juce::AudioBuffer<float> engineOut[NUM_ENGINES];
    juce::AudioBuffer<float> engineIn;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> engineInGain[NUM_ENGINES];
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> engineOutFade[NUM_ENGINES];
    bool engineActive[NUM_ENGINES] = {};
    int  silentSamples[NUM_ENGINES] = {};
    int  ringOutSamples[NUM_ENGINES] = {};
    static constexpr double INPUT_HANDOVER_SECONDS = 0.005;
    static constexpr double SILENCE_HOLD_SECONDS   = 0.1;
    static constexpr double MAX_RINGOUT_SECONDS    = 10.0;
    static constexpr double SAFETY_FADE_SECONDS    = 0.3;
    static constexpr double SILENCE_FADE_SECONDS   = 0.03;
    static constexpr float  SILENCE_THRESHOLD      = 3.1623e-4f;

    void resetEngine(int engine, bool clearOutput = true);

    void renderEngine(int engine, const float* const in[2], int start, int n, int nIn, int nOut);

    struct MidiVoice { int note = -1; bool active = false; juce::uint32 order = 0; };
    MidiVoice     voices[MAX_RESONATORS];
    int           heldNote[MAX_RESONATORS] = { -1, -1, -1, -1, -1, -1, -1 };
    juce::uint32  voiceCounter = 0;
    int           rrPointer = 0;
    bool          midiEnabled = true;
    bool          allocEnabled[MAX_RESONATORS] = { true, false, false, false, false, false, false };
    std::atomic<int> midiDisplayNote[MAX_RESONATORS];

    void handleMidiMessages(const juce::MidiBuffer& midiMessages);
    void handleMidiMessage(const juce::MidiMessage& msg);

    void upgradeStateXml(juce::XmlElement& xml) const;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ResonateAudioProcessor)
};
