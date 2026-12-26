#pragma once
// Aquanode Modular - Fruit DAW

#include <JuceHeader.h>
#include <array>
#include <map>
#include <memory>
#include <set>
#include <vector>
#include "../../Engine/PluginProcessor.h"
#include "../Host/HostedPlugin.h"
#include "FruitModules.h"

namespace fruit
{
    constexpr int kSlots = 100;
    constexpr int kFxPerInsert = 10;
    constexpr int kSends = 9;

    struct Note { double start = 0, length = 0.25; int pitch = 60; float velocity = 0.8f; };

    struct Pattern
    {
        std::vector<Note> notes;
        double lengthBeats = 16.0;
        int slot = 1;
    };

    struct Clip
    {
        int track = 1;
        double start = 0, length = 16, offset = 0;
        int pattern = 1;
        int sample = 0;
        double fadeIn = 0, fadeOut = 0;   // (7.5.3) a sample clip's fades, in beats
    };

    struct Sample
    {
        std::shared_ptr<const juce::AudioBuffer<float>> audio;
        double rate = 48000.0;
        juce::String name;
        double bpm = 0.0;
        int insert = 0;
        juce::String encoded;

        bool stretch = false;
        std::shared_ptr<const juce::AudioBuffer<float>> stretched;
        double stretchedBpm = 0.0;
        const juce::AudioBuffer<float>* playing() const { return stretch && stretched != nullptr ? stretched.get() : audio.get(); }
        double seconds() const { return audio != nullptr && rate > 0.0 ? audio->getNumSamples() / rate : 0.0; }

        double beats (double songBpm) const { return seconds() * (stretch && bpm > 0.0 ? bpm : songBpm) / 60.0; }
    };

    struct AutoClip
    {
        int track = 1;
        double start = 0, length = 16;
        int moduleId = -1;
        int paramIndex = -1;
        int pluginParam = -1;
        juce::String label;
        std::vector<juce::Point<float>> points;
        float valueAt (float x) const;
    };

    struct Song
    {
        std::array<Pattern, kSlots> patterns;
        std::vector<Clip> clips;
        std::vector<AutoClip> autos;
        std::vector<Sample> samples;

        double loopStart = 0.0, loopEnd = 0.0;
        void loopRange (double& from, double& to) const
        {
            if (loopEnd > loopStart + 0.01) { from = loopStart; to = loopEnd; }
            else { from = 0.0; to = lengthBeats(); }
        }
        double lengthBeats() const;
    };

    struct Slot { int synthId = -1, feedId = -1; juce::String typeId, name; };

    struct Insert
    {
        int inId = -1, scId = -1, volId = -1, meterId = -1;
        int audioFeedId = -1;
        std::array<int, kFxPerInsert> fx;

        struct Send { int target = -1; float level = 1.0f; int gainId = -1; };
        std::array<Send, kSends> sends;
        Insert() { fx.fill (-1); sends[0].target = 0; }
        bool exists() const { return inId >= 0; }
    };

    struct LastKnob { int moduleId = -1, paramIndex = -1, pluginParam = -1; juce::String label; };
}

class FruitProcessor : public juce::AudioProcessor,
                       public aquanode::plugins::SongPlayer,
                       public aquanode::TempoRequester,
                       public aquanode::plugins::LinkedGroupPlugin
{
public:
    FruitProcessor();
    ~FruitProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    bool isBusesLayoutSupported (const BusesLayout&) const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Fruit DAW"; }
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

    double songBeats() const override;
    void playSongFromStart (bool play) override;

    AquanodeModularAudioProcessor& getEngine() { return *engine; }
    fruit::Song song;
    void songChanged();
    std::array<fruit::Slot, fruit::kSlots> slots;
    std::array<fruit::Insert, fruit::kSlots> inserts;

    bool loadSynth (int slot, const juce::String& typeId);
    void clearSlot (int slot);

    int loadPluginState (const juce::String& pluginId, const juce::MemoryBlock& state, int slot = 0);

    bool loadEffect (int insert, int index, const juce::String& typeId);
    void clearEffect (int insert, int index);

    int addSample (std::unique_ptr<juce::InputStream> stream, const juce::String& name);
    int addSample (std::shared_ptr<const juce::AudioBuffer<float>> audio, double rate, const juce::String& name);
    void removeSample (int number);
    void setSampleInsert (int number, int insert);
    void setSampleBpm (int number, double bpm);
    void setSampleStretch (int number, bool on);
    bool updateStretches();

    void setSongTempo (double bpm) { tempoRequest.store (bpm); }
    double takeTempoRequest() override { return tempoRequest.exchange (0.0); }

    juce::AudioBuffer<float> renderRegion (double& rate, double wantRate = 0.0);   // (7.5.3: wantRate, > 0: at that rate)
    double currentBpm() const { return lastBpm.load(); }
    static double detectBpm (const juce::AudioBuffer<float>& audio, double rate);

    bool setSendTarget (int insert, int send, int target);
    void setSendLevel (int insert, int send, float level);
    bool wouldLoop (int insert, int target) const;
    void setTarget (int insert, int target);
    float getVolume (int insert) const;
    void setVolume (int insert, float level);
    float getPan (int insert) const;
    void setPan (int insert, float pan);
    bool isInverted (int insert) const;
    void setInverted (int insert, bool on);
    int insertLatency (int insert) const;
    bool isInsertUsed (int insert) const;
    void releaseIfUnused (int insert);
    float meterLevel (int insert) const;
    juce::String insertName (int insert) const;
    aquanode::SynthModule* moduleFor (int moduleId) const;

    struct Choice { juce::String typeId, name; bool plugin; };
    static std::vector<Choice> synthChoices();
    static std::vector<Choice> effectChoices();

    enum class Mode { stopped, pattern, song };
    void playPattern (int pattern);
    void playSong();
    void stop();
    Mode getMode() const { return (Mode) mode.load(); }
    double getPosition() const { return position.load(); }
    std::atomic<int> keysSlot { 1 };
    std::atomic<int> playingPattern { 1 };

    void scanForTurnedKnobs();
    fruit::LastKnob lastKnob;
    void addKnobRecordClip (int track, double start);

    std::atomic<int> uiVersion { 0 };

    struct View { int pattern = 1, insert = 1, track = 1, sample = 0; } view;

    juce::String splitKey;

    int splitPart = 1;
    juce::String linkGroup() const override { return splitKey; }
    void setSplit (const juce::String& key, int part);

    static void sendMidiTo (const juce::String& key, const juce::MidiMessage&);

    std::atomic<bool> recording { false };
    void collectRecorded();

private:
    std::unique_ptr<AquanodeModularAudioProcessor> engine;
    int masterOutId = -1;
    juce::CriticalSection processLock;
    double sr = 48000.0;
    int maxBlock = 512;

    std::shared_ptr<const fruit::Song> playing;
    std::vector<std::shared_ptr<const fruit::Song>> retired;
    std::array<std::atomic<FruitNoteFeed*>, fruit::kSlots> feeds;

    std::atomic<int> mode { (int) Mode::stopped };
    std::atomic<double> position { 0.0 };
    std::atomic<int> command { 0 };
    struct Active { int slot = 0, pitch = 0; double offBeat = 0; };
    std::array<Active, 512> active;
    int numActive = 0;
    std::array<std::array<bool, 128>, fruit::kSlots> liveHeld {};

    std::array<int, 17> mpeNote { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };
    std::array<float, 17> mpeBend {}, mpePress { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 },
                          mpeSlide { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };
    int liveSlot = 1;

    void resolveSamples();
    void mixSamples (const fruit::Song&, double b0, double L, double bps, int n, double S);
    std::array<std::atomic<FruitAudioFeed*>, fruit::kSlots> audioFeeds {};
    std::array<int, fruit::kSlots> sampleBus {};
    std::vector<int> busInsert;
    juce::AudioBuffer<float> sampleMix;
    std::atomic<double> lastBpm { 120.0 };
    std::atomic<double> tempoRequest { 0.0 };
    bool wholeSong = false;
    std::array<juce::MidiMessage, 64> sentMidi;
    int numSentMidi = 0;

    std::array<double, 128> recStart {};
    std::array<float, 128> recVel {};
    juce::AbstractFifo recFifo { 512 };
    std::array<fruit::Note, 512> recBuf {};

    struct AutoTarget { aquanode::SynthModule* dsp = nullptr; int index = -1; float lo = 0, hi = 1; bool log = false;
                        juce::AudioProcessorParameter* param = nullptr; };
    std::vector<AutoTarget> autoTargets;
    void resolveAutomation();

    std::map<std::pair<int, int>, float> knobSnapshot;

    int add (const juce::String& typeId, int x, int y);
    void ensureInsert (int insert);
    void wireKeyIns (int insert);   // (7.5.1) its effects' Key Track Midi In from its channel
    void rewire (int insert);
    void rewireAll();
    void removeModuleLocked (int id);
    void connectSynth (int slot);
    void removeCablesTouching (int moduleId);
    static juce::String mainIn (const aquanode::ModuleDescriptor&);
    static juce::String sideIn (const aquanode::ModuleDescriptor&);
    static juce::String mainOut (const aquanode::ModuleDescriptor&);
    static juce::String midiInOf (const aquanode::ModuleDescriptor&);

    void sequence (const fruit::Song& s, double b0, double b1, double beatsPerSample, int startSample, int numSamples);
    void emitClip (const fruit::Pattern& pat, double clipStart, double clipEnd, double offset,
                   double b0, double b1, double beatsPerSample, int startSample);
    void allNotesOff (int sampleOffset);
    void pushNote (int slot, int offset, int pitch, float vel, bool on);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FruitProcessor)
};
