#pragma once
//==============================================================================
// Phrase Maker: 12, 16 or 24 lanes of sound - your samples, or synths of the
// app recorded faster than real time - cut into grains and laid out as a beat,
// a phrase or a loop, every lane with a whimsical filter or shape of its own.
//==============================================================================
#include <JuceHeader.h>
#include "PhraseEngine.h"
#include <atomic>
#include <deque>
#include <map>

class AquanodeModularAudioProcessor;

namespace phrasemaker
{
    // a sound a lane can be rendered from
    struct Choice
    {
        juce::String id;      // "gen.Pad", "module:osc.x", "plugin:x", "drums:osc.tr808", "drums:covegroove"
        juce::String name;
        int group { 0 };      // 0 generators, 1 plugins, 2 modules, 3 drums
    };
    const std::vector<Choice>& choices();   // message thread
    juce::String choiceName (const juce::String& id);

    class PhraseMakerProcessor : public juce::AudioProcessor, private juce::Timer, private juce::Thread
    {
    public:
        PhraseMakerProcessor();
        ~PhraseMakerProcessor() override;

        void prepareToPlay (double sampleRate, int samplesPerBlock) override;
        void releaseResources() override {}
        bool isBusesLayoutSupported (const BusesLayout& l) const override
        {
            return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
        }
        void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

        juce::AudioProcessorEditor* createEditor() override;
        bool hasEditor() const override { return true; }
        const juce::String getName() const override { return "Phrase Maker"; }
        bool acceptsMidi() const override { return true; }
        bool producesMidi() const override { return false; }
        bool isMidiEffect() const override { return false; }
        double getTailLengthSeconds() const override { return 0.0; }
        int getNumPrograms() override { return 1; }
        int getCurrentProgram() override { return 0; }
        void setCurrentProgram (int) override {}
        const juce::String getProgramName (int) override { return {}; }
        void changeProgramName (int, const juce::String&) override {}
        void getStateInformation (juce::MemoryBlock&) override;
        void setStateInformation (const void*, int) override;

        juce::AudioProcessorValueTreeState apvts;

        //=== for the editor (message thread) ===================================
        int laneCount() const;
        Settings settings() const;
        Lane lane (int i) const;
        void setLaneSource (int i, Source s);
        void setLaneSynth (int i, const juce::String& choiceId);
        bool loadLaneSample (int i, std::unique_ptr<juce::InputStream> in, const juce::String& name);
        void clearLane (int i);
        void setLaneShape (int i, int kind);

        //=== a lane's synth, kept after it was recorded =========================
        // openSynth: the lane's synth, alive (its editor can be shown; it plays the
        // keys of this card and of its own keyboard); closeSynth: its settings go
        // back into the lane, and the next RENDER records it as it is now
        std::shared_ptr<AquanodeModularAudioProcessor> openSynth (int lane);
        void closeSynth (int lane);
        bool hasSynth (int lane) const;
        bool isSynthOpen (int lane) const;
        bool isSynthEdited (int lane) const { const juce::ScopedLock sl (laneLock); return lanes[(size_t) juce::jlimit (0, kMaxLanes - 1, lane)].synthEdited; }

        void generateAll();          // sounds, slices, phrase
        void renderLane (int i);     // a new sound for one lane
        void reslice();              // new grains from the sounds there are, and a new phrase
        void realign();              // a new phrase from the grains there are
        void reshape();              // new filters and shapes
        void stopRendering();

        enum LaneState { idle = 0, queued, rendering, slicing };
        int laneState (int i) const { return laneStates[(size_t) i].load(); }
        float renderProgress() const { return progress.load(); }
        int renderingLane() const { return currentLane.load(); }
        juce::String statusText() const { const juce::ScopedLock sl (statusLock); return status; }
        juce::uint32 changes() const { return changeCounter.load(); }
        float laneLevel (int i) const { return meters[(size_t) i].load(); }
        double playPosition() const { return lastBeat.load(); }   // in beats, -1: stopped

        std::array<std::atomic<float>, kMaxLanes> gains, pans;
        std::array<std::atomic<bool>, kMaxLanes> mutes, solos, locks;

    private:
        void timerCallback() override;
        void run() override;

        //=== rendering =========================================================
        struct Job
        {
            int lane { -1 };
            int attempt { 0 };
            juce::String choiceId, name, category;
            bool drums { false };
            std::unique_ptr<AquanodeModularAudioProcessor> patch;
            std::vector<std::pair<juce::int64, juce::MidiMessage>> midi;
            size_t midiIndex { 0 };
            juce::int64 total { 0 }, done { 0 };
            bool prepared { false };
            std::vector<float> l, r;
            Settings settings;
            bool gateOnly { false };
            bool keepEdited { false };
            std::vector<Note> perf;          // what it plays, kept with the lane
        };
        std::unique_ptr<Job> job;
        std::atomic<int> jobState { 0 };     // 0 none, 1 running (worker), 2 finished (message thread), 3 cancelled, 4 let go of
        std::deque<int> renderQueue;         // message thread
        std::atomic<int> rendersPending { 0 };
        bool setupJob (int lane, int attempt);
        void finishJob();
        void renderChunk();
        juce::String pickChoice (Source src, const juce::String& fixed, const Settings& s, juce::Random& rnd) const;

        //=== the pipeline after rendering (worker) =============================
        std::atomic<juce::uint32> sliceMask { 0 }, alignMask { 0 }, shapeMask { 0 };
        std::atomic<bool> needBounce { false };
        std::atomic<juce::uint32> actionSeed { 1 };
        void doSlice (juce::uint32 mask);
        void doAlign (juce::uint32 mask);
        void doShape (juce::uint32 mask);
        void doBounce();
        void requestPipeline (juce::uint32 slice, juce::uint32 align, juce::uint32 shape);
        void setStatus (const juce::String& s);
        void bump() { changeCounter.fetch_add (1); }

        mutable juce::CriticalSection laneLock;

        // the state as saved last, and each sound's FLAC (by the sound it was made from)
        juce::int64 stateSignature() const;
        juce::CriticalSection cacheLock;
        juce::MemoryBlock cachedState;
        juce::int64 cachedSignature { 0 };
        std::map<std::pair<const Audio*, bool>, std::pair<std::weak_ptr<const Audio>, juce::String>> flacCache;   // (the bool: made with 24-bit samples on)
        std::vector<Lane> lanes;

        //=== playback ==========================================================
        struct Playback
        {
            std::vector<Lane> lanes;
            std::vector<Bounced> loops;
            Settings settings;
            double sr { 44100.0 };
        };
        std::shared_ptr<const Playback> playback;
        juce::SpinLock playLock;
        std::vector<std::shared_ptr<const Playback>> retired;   // freed off the audio thread
        juce::CriticalSection retiredLock;
        std::shared_ptr<const Playback> currentPlayback();

        double sampleRate { 44100.0 };
        int maxBlock { 512 };
        std::atomic<double> hostBpm { 120.0 };
        double ownBeat { 0.0 };
        int keysHeld { 0 };
        std::atomic<double> lastBeat { -1.0 };
        std::array<ShapeState, kMaxLanes> liveShapes;
        std::array<float, kMaxLanes> liveVol {}, liveVolTarget {};
        juce::Random audioRandom;
        juce::AudioBuffer<float> scratch;
        std::array<std::atomic<float>, kMaxLanes> meters;

        std::array<std::atomic<int>, kMaxLanes> laneStates;

        //=== synths alive: Live Synths, and an opened lane =====================
        struct LaneSynth
        {
            std::unique_ptr<AquanodeModularAudioProcessor> proc;
            juce::AudioBuffer<float> buf;      // its channels, one block
            juce::MidiBuffer midi;
            int block { 512 };
            int version { -1 };                // the lane's synthVersion it was made from
            std::atomic<bool> opened { false };
            // audio thread
            std::vector<std::pair<juce::int64, int>> offs;   // note-offs due: when, which note
            float gate { 0.0f };
            bool wasPlaying { false };
        };
        std::array<std::shared_ptr<LaneSynth>, kMaxLanes> laneSynths;   // message thread
        using SynthSet = std::array<std::shared_ptr<LaneSynth>, kMaxLanes>;
        std::shared_ptr<const SynthSet> synthSet;                        // what the audio thread plays
        juce::SpinLock synthLock;
        std::vector<std::shared_ptr<LaneSynth>> retiredSynths;           // let go of on the message thread
        std::vector<std::shared_ptr<const SynthSet>> retiredSets;
        std::shared_ptr<const SynthSet> lastSynths;                      // audio thread
        std::vector<std::pair<int, juce::MidiMessage>> synthEvents;      // audio thread: one lane's MIDI for a block
        // which LIVE was turned on last (1 grains, 2 synths): any thread may tell it
        std::atomic<int> lastLiveOn { 0 };
        struct LiveWatch : juce::AudioProcessorValueTreeState::Listener
        {
            std::atomic<int>& last;
            explicit LiveWatch (std::atomic<int>& l) : last (l) {}
            void parameterChanged (const juce::String& id, float v) override { if (v > 0.5f) last = id == "live" ? 1 : 2; }
        } liveWatch { lastLiveOn };
        void keysInto (const juce::MidiBuffer& midi);
        void releaseAll (LaneSynth& ls);
        void phraseInto (LaneSynth& ls, const Lane& ln, const Playback& pb, double phaseBeat, double loop, double bpm, int n);
        float gateTarget (const Lane& ln, const Playback& pb, double phaseBeat, double loop, double bpm, int n) const;
        void runSynth (LaneSynth& ls, int n, float* L, float* R);
        std::shared_ptr<LaneSynth> makeLaneSynth (int lane);
        void publishSynths();
        void syncLiveSynths();
        void captureOpenSynth (int lane);
        std::atomic<bool> synthsNeedRebuild { false };
        bool synthsWereLive { false };
        juce::int64 synthClock { 0 };                                    // audio thread
        std::vector<const Note*> noteScratch;
        std::atomic<float> progress { 0.0f };
        std::atomic<int> currentLane { -1 };
        std::atomic<juce::uint32> changeCounter { 0 };
        juce::CriticalSection statusLock;
        juce::String status { "Ready: GENERATE renders the lanes, cuts them into grains and lays out a phrase" };
        std::atomic<juce::uint32> generationMask { 0 };   // lanes of a GENERATE still rendering

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PhraseMakerProcessor)
    };
}
