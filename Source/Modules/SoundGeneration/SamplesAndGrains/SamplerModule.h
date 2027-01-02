#pragma once

#include "../../Core/ModuleCore.h"
#include "../../Shared/RateHold.h"
#include "../../Shared/LongAudio.h"

// Sampler - keyboard-mapped one-shot playback (root fixed at C4). PerVoice:
// each engine voice plays its own copy of the sample; Env In arrives as that
// voice's own envelope signal.
// Inputs: 0 = FM In (Mod, playback-rate mod), 1 = Env In (Mod). Output: 0 = Audio Out.
class SamplerModule : public aquanode::SynthModule
{
public:
    // NB: these indices must match the order of d.params in the descriptor.
    // voices/glide are read through voiceLimit()/glideMillis(), but they still
    // occupy slots 2 and 3, so the new params start at 4.
    enum ParamIndex { pVolume = 0, pLoadSample, pVoices, pGlide, pStart, pEnd, pCycle, pViewZoom, pViewPos,
                      pSaveSample, pSaveAs, pSaveFormat,    // (6.7.12: Save Sample, Save As, Format)
                      pSampleRate, pRateMode,               // (7.6.1)
                      pTrim };                              // (7.6.3)

    aquanode::VoiceMode voiceMode() const override { return aquanode::VoiceMode::PerVoice; }

    void prepare (double sr) override;
    void reset() override;
    void blockStart() override;

    void processVoiceSample (int voice, const aquanode::StereoFrame* inputs,
                             aquanode::StereoFrame* outputs) override;
    void renderVoice (int voice, const aquanode::StereoFrame* inputs,
                      aquanode::StereoFrame* outputs);

    void voiceNoteOn (int voice, int note, bool retrigger) override;
    void voiceVelocity (int voice, float velocity01) override { vel[voice] = velocity01; }
    void voiceNoteOff (int voice) override;
    void voiceReset (int voice) override;
    double voiceTailSeconds() const override { return 0.02; }

    bool usesLoadedSample() const override { return true; }
    void uiButtonClicked (const juce::String& paramId) override
    {
        if (paramId == "loadSample")
            openSampleChooser();
        else if (paramId == "saveSample")
            saveInterval();
        else if (paramId == "trimSample")
            trimSelection();
    }

    // (7.5.5) a sound sent here from another card
    juce::StringArray soundPlaces() const override { return { juce::String() }; }
    juce::String takeSound (int place, std::shared_ptr<juce::AudioBuffer<float>> audio, double rate, const juce::String& name) override
    {
        juce::ignoreUnused (place, name);
        if (audio == nullptr || audio->getNumSamples() < 2) return "there is no sound in it";
        setLoadedSample (std::move (audio), rate);
        noteSampleSource ({}, nullptr);
        setParameter ("start", 0.0f);
        setParameter ("end", 1.0f);
        return {};
    }

    // Save Sample (6.7.12): Start..End, played as the key Save As semitones
    // from C4 plays it - pitch and speed together, as the keys do (+12: an
    // octave up, twice as fast) - written as FLAC (smaller, lossless) or WAV
    void saveInterval();
    // the interval as it would be saved (message thread; tests too); empty: no sample
    juce::AudioBuffer<float> renderInterval (double& rate) const;
    // a windowed-sinc resampler: src[a..b] read speed times as fast, low-passed
    // below the new Nyquist when it speeds up (no aliasing at +36)
    static juce::AudioBuffer<float> resample (const juce::AudioBuffer<float>& src, int a, int b, double speed);
    static juce::MemoryBlock encode (const juce::AudioBuffer<float>& audio, double rate, bool flac);

    // the same straight into a file, a stretch at a time: of any length (7.6.3)
    static bool writeInterval (const juce::AudioBuffer<float>& src, int a, int b, double speed, double rate, bool flac, const juce::File& to);

    // (7.6.3) Start..End is all that is kept of the sample
    void trimSelection();

    std::unique_ptr<juce::Component> createExtraContentComponent() override;
    int extraContentHeight() const override { return 84; }

    // (7.6.3) of any length, as in Fruit DAW (LongAudio.h); the web page has it all in its memory
   #if JUCE_WASM
    double maxSampleSeconds() const override { return 1200.0; }
   #else
    double maxSampleSeconds() const override { return 0.0; }
   #endif

private:
    aquanode::ModuleVoicePool pool;
    aquanode::ModuleGlide glide;
    double position [aquanode::kMaxVoices] {};

    // resolved once per sample from the Start/End params, so a voice always
    // sees a consistent window even while the sliders are being dragged
    void windowFor (int& startIdx, int& endIdx, int total) const;
    double rate     [aquanode::kMaxVoices] {};
    float  gateLvl  [aquanode::kMaxVoices] {};
    bool   gateOn   [aquanode::kMaxVoices] {};
    float  vel      [aquanode::kMaxVoices] {};
    aquanode::RateHold hold [aquanode::kMaxVoices];
    int iSampleRate { -1 }, iRateMode { -1 };

    std::unique_ptr<juce::FileChooser> saveChooser;
    aquanode::longaudio::Ahead ahead [aquanode::kMaxVoices];      // (what a long sample's voices play next, from the disk)
    aquanode::longaudio::Places places;
    std::shared_ptr<const juce::AudioBuffer<float>> latchedSample;
    double latchedSourceRate { 44100.0 };

    static constexpr double rootHz = 261.6255653005986;   // C4 (MIDI note 60)
    static constexpr double gateRampSeconds = 0.003;
};

// Multi Sample - up to eight audio files played side by side from one common
// position, and a Track knob for which one goes out (or all of them). For
// comparing takes or renders, for stems, or as a test-signal player: switch
// the track while it plays and it stays in place. No sockets but Audio Out.
// The files are saved with the patch.
class MultiSampleModule : public aquanode::SynthModule
{
public:
    static constexpr int kSlots = 8;
    enum ParamIndex { pPlaying = 0, pLoop, pTrack, pLevel, pRestart };

    struct Slot
    {
        std::shared_ptr<const juce::AudioBuffer<float>> audio;
        double rate { 48000.0 };
        juce::String name;
        double seconds() const { return audio != nullptr && rate > 0.0 ? audio->getNumSamples() / rate : 0.0; }
    };

    void prepare (double sr) override { sampleRate = juce::jmax (1000.0, sr); }
    void blockStart() override;
    void processSample (const aquanode::StereoFrame* inputs, aquanode::StereoFrame* outputs) override;
    void uiButtonClicked (const juce::String& paramId) override;
    std::unique_ptr<juce::Component> createExtraContentComponent() override;
    int extraContentHeight() const override { return kSlots * 26 + 14; }
   #if JUCE_WASM
    double maxSampleSeconds() const override { return 600.0; }
   #else
    double maxSampleSeconds() const override { return 1800.0; }        // (7.6.3: eight at a time)
   #endif

    // saved with the patch: the files one after the other as one stereo buffer, and who is who
    bool hasAudioToSave() const override { return true; }
    std::shared_ptr<const juce::AudioBuffer<float>> getAudioToSave (double& rate) const override;
    void restoreSavedAudio (std::shared_ptr<juce::AudioBuffer<float>> audio, double rate) override;
    std::vector<HeldSound> holdSounds() const override;
    void giveSounds (std::vector<HeldSound> sounds) override;
    bool keepsSoundsApart() const override;
    juce::String saveCustomState() const override;
    void loadCustomState (const juce::String& state) override;

    // message thread
    Slot getSlot (int index) const;
    void setSlot (int index, Slot slot);
    void chooseFile (int index);
    // (7.5.5) a sound sent here from another card: into the first empty row (none: the last)
    juce::StringArray soundPlaces() const override { return { juce::String() }; }
    juce::String takeSound (int place, std::shared_ptr<juce::AudioBuffer<float>> audio, double rate, const juce::String& name) override
    {
        juce::ignoreUnused (place);
        if (audio == nullptr || audio->getNumSamples() < 2) return "there is no sound in it";
        int row = kSlots - 1;
        for (int i = kSlots; --i >= 0;) if (getSlot (i).audio == nullptr) row = i;
        setSlot (row, { audio, rate, name });
        return {};
    }
    double positionSeconds() const { return uiPosition.load (std::memory_order_relaxed); }
    double lengthSeconds() const;
    int version() const { return slotVersion.load (std::memory_order_acquire); }

private:
    void unpackIfComplete();

    mutable juce::SpinLock slotLock;
    std::array<Slot, kSlots> slots;                                   // guarded by slotLock
    std::vector<std::shared_ptr<const juce::AudioBuffer<float>>> retired;   // freed here, never on the audio thread
    std::atomic<int> slotVersion { 0 };
    std::shared_ptr<juce::AudioBuffer<float>> packed;                 // from a saved patch, until the index arrives
    juce::String packedIndex;
    std::unique_ptr<juce::FileChooser> chooser;
    std::array<std::shared_ptr<int>, kSlots> rowTokens;               // a row's load that is under way

    // audio thread
    std::array<Slot, kSlots> playing;
    std::array<aquanode::longaudio::Ahead, kSlots> ahead;
    std::array<aquanode::longaudio::Places, kSlots> places;
    int seenVersion { -1 };
    double sampleRate { 48000.0 }, position { 0.0 }, length { 0.0 };
    std::atomic<bool> restart { false };
    std::atomic<double> uiPosition { 0.0 };
};
