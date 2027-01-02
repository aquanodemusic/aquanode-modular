#pragma once
//==============================================================================
// Multipart Sampler - one sample cut into up to 16 slices, each a small sampler
// of its own: its own place in the sample, way of playing, chain of effects,
// Mod In and Audio Out. The two sockets of a slice are on the card while the
// slice exists (or while a cable is still in one of them).
//
//   a slice's signal   voices -> bits / rate -> ring mod -> drive -> filter ->
//                      low / high -> tremolo -> chorus -> delay -> reverb ->
//                      pan, volume -> its Out, and the Mix Out
//   Mix Out            every slice whose In Mix is On; Auto: only while its own
//                      Out has no cable, so nothing is heard twice
//   Mod In             moves what Mod To names, by Mod Amount; as Play, a gate
//                      or a clock there plays the slice
//
//   Auto Repeat        a slice pressed once plays on until it is pressed again
//   Ping-Pong          ... goes back and forth, as long as its key is held (or it repeats)
//   REC                what comes in at Audio In, from one tap to the next: the new sample
//
//   Send To            a slice - as it sounds, or dry - to any card of the patch that takes
//                      a sound (SynthModule::soundPlaces), to a new one beside it, or to a file
//
// A slice keeps its number (and its sockets, cables and effects) for as long as
// it exists: deleting one leaves a gap, which the next new slice fills.
//==============================================================================
#include "../../Shared/LongAudio.h"
#include "../../Core/ModuleCore.h"
#include "../../Shared/RateHold.h"
#include "../../Shared/FxKit.h"

class AquanodeModularAudioProcessor;

namespace aquanode::multipart
{
    constexpr int kSlices = 16;
    constexpr int kVoices = 32;
    constexpr int kTick = 16;          // samples between two looks at the knobs
    constexpr int kInAudio = 1, kInMod = 2;     // the inputs: MIDI In, Audio In, then each slice's Mod In
   #if JUCE_WASM
    constexpr double kMaxTakeSeconds = 120.0;   // the longest recording (a page's memory is taken at once)
   #else
    constexpr double kMaxTakeSeconds = 300.0;   // the longest recording
   #endif

    // the module's own knobs, then kKnobs for every slice
    enum Global { gLevel = 0, gKeys, gBase, gOverlap, gSelected, kGlobals };
    enum Knob
    {
        kOn = 0, kStart, kEnd,
        kVolume, kPan, kPitch, kFine, kTime, kAttack, kRelease,
        kPlay, kRepeat, kPing, kDirection, kInMix, kModTo, kModAmount,
        kFilter, kCutoff, kReso, kDrive, kLow, kHigh,
        kBits, kRate, kRingHz, kRing, kChorus, kTremHz, kTrem,
        kDelayMs, kFeedback, kDelay, kRevTime, kReverb,
        kKnobs
    };
    enum Play { OneShot = 0, Hold, Loop, PingPong };     // (Ping-Pong is a switch of its own now, kPing; the fourth is read from older patches)
    enum ModTo { ToVolume = 0, ToPan, ToPitch, ToStart, ToCutoff, ToReso, ToDrive, ToRingHz, ToDelayTime, ToDelay, ToReverb, ToPlay };

    inline int knobIndex (int slice, int knob) { return kGlobals + slice * kKnobs + knob; }
    // (7.6.1) after all of them: the whole card's Sample Rate
    constexpr int gSampleRate = kGlobals + kSlices * kKnobs, gRateMode = gSampleRate + 1;

    // a slice's knobs as the effects read them, once a tick
    struct FxSettings
    {
        float volume { 1.0f }, pan { 0.0f }, vca { 1.0f };
        int filter { 0 };
        float cutoff { 2000.0f }, reso { 0.0f }, drive { 0.0f }, low { 0.0f }, high { 0.0f };
        float bits { 16.0f }, rate { 48000.0f }, ringHz { 200.0f }, ring { 0.0f }, chorus { 0.0f }, tremHz { 4.0f }, trem { 0.0f };
        float delayMs { 250.0f }, feedback { 0.0f }, delay { 0.0f }, revTime { 2.0f }, reverb { 0.0f };
    };

    //==========================================================================
    // one slice's effects (allocates in prepare only)
    class SliceFx
    {
    public:
        void prepare (double sr);
        void reset();
        void tick (const FxSettings& s);            // the knobs' new places: reached over the next kTick samples
        void process (float& l, float& r) noexcept;

    private:
        struct Ramp                                   // a value gliding to its next place, sample by sample
        {
            float v { 0.0f }, step { 0.0f };
            void to (float target) noexcept { step = (target - v) / (float) kTick; }
            float next() noexcept { v += step; return v; }
            void snap (float x) noexcept { v = x; step = 0.0f; }
        };
        static float driveShape (float x, float& x1, float& f1) noexcept;

        double sampleRate { 48000.0 };
        bool fresh { true };
        Ramp volL, volR, vca, drive, driveGain, ring, trem, chorus, delayMix, revMix, lowGain, highGain;
        // lo-fi
        bool crushOn { false }, holdOn { false };
        float steps { 32768.0f }, holdStep { 1.0f }, holdPhase { 1.0f }, held[2] {};
        // ring, tremolo, chorus: phases 0..1
        float ringPhase { 0.0f }, ringStep { 0.0f }, tremPhase { 0.0f }, tremStep { 0.0f }, choPhase { 0.0f }, choStep { 0.0f };
        // drive (first-order antiderivative antialiasing)
        float dx[2] {}, df[2] {};
        // filter
        int filterType { 0 };
        float cutoffNow { 2000.0f }, resoNow { 0.0f };
        fxkit::Svf svf[2][2];
        // shelves
        float lowState[2] {}, highState[2] {}, lowK { 0.02f }, highK { 0.4f };
        // chorus, delay
        fxkit::DelayLine chorusLine[2], delayLine[2];
        float delayNow { 0.0f }, delayTarget { 0.0f }, delaySlew { 0.001f }, feedbackNow { 0.0f }, delayDamp[2] {}, dampK { 0.6f };
        // reverb: eight lines, each damped, mixed by a Hadamard matrix
        fxkit::DelayLine rev[8];
        fxkit::Allpass diffuse[4];
        float revLen[8] {}, revGain[8] {}, revDamp[8] {}, revK { 0.5f }, diffLen[4] {}, revTimeNow { -1.0f };
        bool chorusAwake { false }, delayAwake { false }, revAwake { false };
    };

    //==========================================================================
    class MultipartSamplerModule : public SynthModule
    {
    public:
        MultipartSamplerModule();
        ~MultipartSamplerModule() override = default;
        static ModuleDescriptor makeDescriptor();

        VoiceMode voiceMode() const override { return VoiceMode::Global; }
        bool wantsRawMidi() const override { return true; }
        void rawMidiMessage (const juce::MidiMessage& m) override;
        void midiAllNotesOff() override { stopAll.store (true, std::memory_order_relaxed); }

        void prepare (double sr) override;
        void reset() override;
        void blockStart() override;
        void processSample (const StereoFrame* inputs, StereoFrame* outputs) override;
        void setParameter (const juce::String& id, float value) override;

        // a slice's sockets: shown while the slice is there, or a cable is still in one
        bool showsSocket (const SocketSpec& s) const override;
        void setConnectedSockets (juce::uint32 inputs, juce::uint32 outputs) override;
        juce::uint32 connectedInputs() const { return inMask.load (std::memory_order_relaxed); }
        juce::uint32 connectedOutputs() const { return outMask.load (std::memory_order_relaxed); }

        bool usesLoadedSample() const override { return true; }
       #if JUCE_WASM
        double maxSampleSeconds() const override { return 1200.0; }
       #else
        double maxSampleSeconds() const override { return 1800.0; }      // (7.6.3)
       #endif
        juce::String saveCustomState() const override { return sampleName.isEmpty() ? juce::String() : "name|" + sampleName; }
        void loadCustomState (const juce::String& state) override { sampleName = state.startsWith ("name|") ? state.substring (5) : juce::String(); }

        std::unique_ptr<juce::Component> createExtraContentComponent() override;
        int preferredModuleWidth() const override { return 476; }
        int extraContentHeight() const override;

        //=== the slices (message thread) =======================================
        static juce::String pid (int slice, int knob);
        float knob (int slice, int k) const { return getParameterBase (knobIndex (slice, k)); }
        void setKnob (int slice, int k, float v);
        bool exists (int slice) const { return slice >= 0 && slice < kSlices && knob (slice, kOn) > 0.5f; }
        int numSlices() const;
        int selected() const { return juce::jlimit (0, kSlices - 1, juce::roundToInt (getParameterBase (gSelected))); }
        void select (int slice) { setParameterByIndex (gSelected, (float) juce::jlimit (0, kSlices - 1, slice)); }
        double startOf (int slice) const { return juce::jmin (knob (slice, kStart), knob (slice, kEnd)); }
        double endOf (int slice) const { return juce::jmax (knob (slice, kStart), knob (slice, kEnd)); }
        int sliceAt (double pos) const;                      // the shortest slice over this place (0..1), -1: none

        void chooseSample (std::function<void()> then);
        void sampleArrived();                                // the first sample: one slice over all of it
        int addSlice (double a, double b);                   // its number, -1: all 16 in use, or too short
        int cutAt (double pos);                              // the slice there in two (both sound as it did); no slice there: a new one from here
        void deleteSlice (int slice);
        void clearSlices();
        int sliceEqually (int parts, double a, double b);    // the stretch a..b in equal parts, instead of the slices there were
        int sliceAtHits (float sensitivity, double a, double b);   // ... cut where something is struck (the first 16)
        void copySettings (int from, int to);
        void resetSettings (int slice);
        void scatterEffects (int slice);                     // a few of its effects, by chance
        double shortest() const;                             // the shortest slice (0..1): 2 ms

        //=== Send To (message thread) ==========================================
        void attachTo (AquanodeModularAudioProcessor* p) { patch = p; }      // the patch it is in
        bool sendDry { false };                              // the slice as cut, without its pitch and effects
        // the slice as a sound: played once from its start (a loop: once round), until its tail is gone
        std::shared_ptr<juce::AudioBuffer<float>> renderSlice (int slice, bool dry, double& rate) const;
        juce::String sliceName (int slice) const;
        struct Target { juce::String label; int moduleId { -1 }; int place { 0 }; };
        std::vector<Target> sendTargets() const;             // the cards of the patch that take a sound
        struct NewTarget { juce::String label, typeId, pluginId; int place { 0 }; };
        static std::vector<NewTarget> newTargets (bool plugins);
        static juce::String sendTo (AquanodeModularAudioProcessor& patch, int moduleId, int place,
                                    std::shared_ptr<juce::AudioBuffer<float>> audio, double rate, const juce::String& name);
        // a new card beside this one with the sound in it, wired where the Mix Out goes; its id, -1: none
        static int sendToNew (AquanodeModularAudioProcessor& patch, int self, const NewTarget& what,
                              std::shared_ptr<juce::AudioBuffer<float>> audio, double rate, const juce::String& name, juce::String& problem);
        void saveSlice (int slice);

        //=== recording (message thread) ========================================
        juce::String startRecording();                       // what is in the way, or empty
        juce::String stopRecording();                        // the take is the sample now; what became of it, to say on the card
        bool isRecording() const { return take != nullptr; }
        int recordedSamples() const { return recorded.load (std::memory_order_acquire); }
        double recordingRate() const { return take != nullptr ? take->rate : 48000.0; }
        const float* recordedLeft() const { return take != nullptr ? take->left.get() : nullptr; }     // (the first recordedSamples() of it)
        juce::String recordingNews;                          // set when a take ended by itself

        // how a slice plays: Ping-Pong and Auto Repeat go before Play
        bool repeats (int slice) const { return param (knobIndex (slice, kRepeat)) > 0.5f; }
        int playWay (int slice) const
        {
            const int p = juce::roundToInt (param (knobIndex (slice, kPlay)));
            return p == PingPong || param (knobIndex (slice, kPing)) > 0.5f ? (int) PingPong : repeats (slice) ? (int) Loop : p;
        }

        juce::StringArray soundPlaces() const override { return { juce::String() }; }
        juce::String takeSound (int place, std::shared_ptr<juce::AudioBuffer<float>> audio, double rate, const juce::String& name) override;

        void triggerFromUi (int slice, float velocity);
        void releaseFromUi();
        float playhead (int slice) const { return uiPos[(size_t) slice].load (std::memory_order_relaxed); }   // 0..1 of the sample, -1: silent
        float level (int slice) const { return uiLevel[(size_t) slice].load (std::memory_order_relaxed); }
        void freeRetired() { if (retiredFull.load (std::memory_order_acquire)) { retired = nullptr; retiredFull.store (false, std::memory_order_release); } }

        juce::String sampleName;
        double viewStart { 0.0 }, viewLength { 1.0 };        // the part of the sample on the card (kept while the app runs)
        bool cutting { false };                              // the card's CUT button

    private:
        struct Voice
        {
            bool active { false }, gate { false }, held { false }, pedal { false }, chromatic { false }, stretched { false }, fromMod { false }, fromUi { false };
            int slice { 0 }, note { 60 };
            juce::uint32 age { 0 };
            double from { 0.0 }, length { 0.0 };             // its stretch of the sample (source samples), as when it started
            double at { 0.0 }, rate { 1.0 }, rateTarget { 1.0 }, timeRate { 1.0 };   // the way gone in it, and the step per sample
            float velocity { 1.0f }, env { 0.0f }, attack { 1.0f }, release { 0.99f }, kill { 1.0f }, killStep { 0.0f };
            double fade { 96.0 };                            // the fade before its end (output samples)
            int play { OneShot };
            bool reverse { false };
            // Time apart from pitch: two overlapping grains read at the pitch's rate while `at` moves at the time's.
            // A new grain starts where it runs on best from the one still sounding (within 10 ms), so tones stay tones
            double head[2] {}, grainAge[2] {}, grain { 2640.0 };
            longaudio::Ahead ahead;                          // (7.6.3: a long sample, from the disk)
        };
        longaudio::Places places;
        struct SliceState
        {
            bool awake { false }, gateHigh { false };
            RateHold hold;
            int quiet { 0 };
            float mod { 0.0f }, peak { 0.0f }, inMix { 1.0f }, inMixStep { 0.0f };
        };

        void ensureFx();                                     // message thread
        void trigger (int slice, float velocity, int note, bool chromatic, bool fromMod, bool fromUi);
        void releaseNote (int note);
        void letGo (Voice& v);
        void quickFade (Voice& v);
        static double wayIn (const Voice& v, double x, double sourceRate) noexcept;      // the place in the slice after going x
        void control (const StereoFrame* inputs);
        void voiceSettings (Voice& v, bool first);
        bool renderVoice (Voice& v, float& l, float& r) noexcept;
        void read (const Voice& v, double x, float& l, float& r) const noexcept;     // x: the way gone in the slice
        void source (double pos, float& l, float& r) const noexcept;
        void nextGrains (Voice& v, float& l, float& r) const noexcept;
        double bestStart (const Voice& v, double from, double runningOn) const noexcept;
        float glance (const Voice& v, double x) const noexcept;                      // one point, both sides, not interpolated
        float modulated (int slice, int k, float add) const;

        std::array<std::unique_ptr<SliceFx>, kSlices> ownedFx;
        std::array<std::atomic<SliceFx*>, kSlices> fx;
        double fxRate { 0.0 };

        // audio thread
        std::array<Voice, kVoices> voices;
        std::array<SliceState, kSlices> state;
        std::shared_ptr<const juce::AudioBuffer<float>> sample, retired;
        std::atomic<bool> retiredFull { false };
        double sourceRate { 48000.0 };
        int seenSample { -1 }, tickLeft { 0 };
        juce::uint32 clock { 0 };
        bool pedalDown { false };
        float levelNow { 0.0f }, levelStep { 0.0f };

        std::atomic<bool> stopAll { false }, uiRelease { false };
        juce::AbstractFifo uiFifo { 32 };
        std::array<std::pair<int, float>, 32> uiQueue {};
        std::array<std::atomic<float>, kSlices> uiPos, uiLevel;
        std::atomic<juce::uint32> inMask { 0 }, outMask { 0 };
        AquanodeModularAudioProcessor* patch { nullptr };
        std::unique_ptr<juce::FileChooser> saveChooser;

        // A take: made here whole (its pages come as they are filled), written by the audio thread, kept a while after
        // its end so that nothing is freed under that
        struct Take { juce::HeapBlock<float> left, right; int size { 0 }; double rate { 48000.0 }; };
        std::unique_ptr<Take> take, spent;
        std::atomic<Take*> recorder { nullptr };
        std::atomic<int> recorded { 0 };
        std::atomic<bool> takeEnded { false };               // full, or the sample rate has changed
        int takes { 0 }, spentFor { 0 };
        struct Watch : juce::Timer { std::function<void()> tick; void timerCallback() override { if (tick) tick(); } };
        Watch watch;
    };
}
