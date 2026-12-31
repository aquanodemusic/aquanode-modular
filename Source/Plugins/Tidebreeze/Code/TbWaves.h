#pragma once
// Aquanode Modular - Tidebreeze

#include "TbCommon.h"

namespace tb
{
    struct WaveSpec
    {

        float rootHz = 261.63f;
        float attackSec = 0.4f;
        float loopSec = 2.0f;
        float xfadeSec = 0.3f;
        float attackRise = 0.05f;
        bool  oneShot = false;
        float oneShotDecay = 1.5f;

        float harmDb = 0.0f;
        float harm[32] = {};
        float tiltDbOct = -6.0f;
        float evenDb = 0.0f;
        float stretch = 0.0f;
        int   maxPartials = 200;
        int   copies = 1;
        float detuneCents = 0.0f;
        float vibRateHz = 0.0f, vibCents = 0.0f;
        float driftCents = 0.0f, driftRateHz = 0.3f;
        float scoopCents = 0.0f, scoopSec = 0.1f;
        float harmAmRateHz = 0.0f, harmAmDb = 0.0f;

        int   numFormants = 0;
        float formHz[4] = {}, formBw[4] = {}, formDb[4] = {};
        float formBHz[4] = {}, formBBw[4] = {}, formBDb[4] = {};
        float formMorphCycles = 0.0f;
        float formFloorDb = -30.0f;

        struct Sweep { float fromHz = 0, toHz = 0, widthOct = 1.0f, gainDb = 0, cycles = 1; int shape = 0; float phase = 0; };
        int   numSweeps = 0;
        Sweep sweep[2];

        float noiseDb = -100.0f;
        float noiseLowHz = 100.0f, noiseHighHz = 12000.0f;
        float noiseTiltDbOct = 0.0f;
        float noiseFocus = 0.0f;
        float noiseFocusBw = 0.08f;
        bool  noiseFormants = true;
        bool  noiseSweeps = true;
        float noiseAmRateHz = 0.0f, noiseAmDb = 0.0f;
        float attackNoiseDb = -100.0f;
        float attackNoiseSec = 0.08f;

        int   eventType = 0;
        float eventRateHz = 3.0f;
        float eventDb = 0.0f;
        float eventDecaySec = 0.03f;
        juce::uint32 eventAccents = 0xF;
        float clickHarm[12] = { 0, -6, -12, -18, -24, -30, -36, -42, -48, -54, -60, -66 };
        float clickGateSec = 0.0f;
        float clickNoiseDb = -100.0f;
        float clickThumpDb = -100.0f;
        float clickThumpMul = 0.3f;
        float clickPitchMul = 1.0f;
        float bubbleLowMul = 2.0f, bubbleHighMul = 8.0f;
        float bubbleChirp = 0.15f;
        bool  bubbleHarmonic = true;
        bool  eventsReplaceTone = false;

        int   trainCount = 2;
        float trainSec = 1.6f;
        float trainToneHz = 1500.0f;
        float trainToneTrack = 0.3f, trainRateTrack = 0.25f;
        float trainGlideOct = 0.25f;

        // (7.6.1) eventType 4: trains of clacks written down one by one. From one clack to the next: `from` ms at the train's
        // start, `to` at its end; a clack's tone goes with that distance (a recording played slower: lower, and further apart)
        struct Train { float start; int clacks; float from, to; float db[4]; };
        std::vector<Train> trains;

        float levelSwellCycles = 0.0f, levelSwellDb = 0.0f;

        int zoneStepSemis = 0;
        float zoneLowNote = 24.0f;

        juce::uint32 seed = 1;
        float gainDb = 0.0f;
    };

    struct Zone
    {
        std::vector<std::vector<float>> levels;
        float rootHz = 261.63f;
        float topNote = 127.0f;
        int loopStart = 0, loopEnd = 0;
        int length() const { return levels.empty() ? 0 : (int) levels[0].size(); }
    };

    struct Wave
    {
        std::vector<Zone> zones;
        double renderRate = 44100.0;
        bool oneShot = false;
        const Zone& zoneFor (float note) const
        {
            for (const auto& z : zones) if (note <= z.topNote) return z;
            return zones.back();
        }
    };

    using WavePtr = std::shared_ptr<const Wave>;

    WavePtr render (const WaveSpec& spec, double rate = 44100.0);

    struct FactoryWave
    {
        const char* name;
        const char* group;
        std::function<WaveSpec()> make;
    };
    const std::vector<FactoryWave>& factoryWaves();

    // (7.6.1) waves fitted to recordings (TbPrints.cpp), for the presets that use them: they go into the user slots
    int printWaveIndex (const juce::String& name);     // -1: there is none of that name
    const char* printWaveName (int index);
    WavePtr renderPrintWave (int index);

    enum Archetype
    {
        ArchAirPad, ArchGlassVox, ArchVoice, ArchBreathFlute, ArchWaveSweep, ArchClicks,
        ArchStrings, ArchSuperSaw, ArchGhost, ArchNoiseSpectrum, ArchDigitalBell,
        ArchBubbles, ArchSurf, ArchWhale, NumArchetypes
    };
    const char* archetypeName (int a);
    WaveSpec roll (int archetype, juce::uint32 seed);

    struct SampleData
    {
        std::vector<float> audio;
        double rate = 44100.0;
        juce::MemoryBlock encoded;
        juce::String key;
        juce::String fileName;
    };
    using SamplePtr = std::shared_ptr<const SampleData>;

    enum SampleLoopMode { LoopOneShot, LoopSustain, NumLoopModes };
    inline const juce::StringArray& loopModeNames() { static const juce::StringArray n { "One-Shot", "Loop" }; return n; }

    struct SampleSettings
    {
        int rootNote = 60;
        int loopMode = LoopSustain;
        float loopStart = 0.5f;
        float xfadeMs = 80.0f;
        bool operator== (const SampleSettings& o) const
        {
            return rootNote == o.rootNote && loopMode == o.loopMode
                && std::abs (loopStart - o.loopStart) < 1.0e-6f && std::abs (xfadeMs - o.xfadeMs) < 1.0e-4f;
        }
    };

    WavePtr fromSample (const SampleData& data, const SampleSettings& settings);

    SamplePtr readSampleFile (const juce::File& file, double maxSeconds, juce::String& error);

    SamplePtr decodeSample (const juce::MemoryBlock& encoded, const juce::String& fileName);

    SampleSettings guessSettings (const SampleData& data);
}
