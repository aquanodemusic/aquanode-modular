#pragma once
// Aquanode Modular - Sine Filterbank Retuner

#include "../../Core/ModuleCore.h"

class SineRetunerModule : public aquanode::SynthModule
{
public:
    enum ParamIndex
    {
        pMix = 0, pAmount, pIsolate, pGlide, pLevel,
        pPitch, pBend, pBendRange, pShimmer, pSpray,
        pWidth, pTilt, pRangeLo, pRangeHi,
        pMuteLow, pMuteHigh, pMidi, pFreeze,
        pRoot, pMatrix0,
        pLowCpu = pMatrix0 + 12
    };

    static constexpr int numScales = 12;
    static constexpr int kDefaultScale = 9;
    static const char* const scaleNames[numScales];
    static const int scaleTables[numScales][12];
    static constexpr int numDisplayBins = 120;

    void prepare (double sr) override;
    void reset() override;
    void processSample (const aquanode::StereoFrame* inputs, aquanode::StereoFrame* outputs) override;

    bool acceptsGlobalMidiNotes() const override { return true; }
    void voiceNoteOn (int slot, int note, bool retrigger) override;
    void voiceNoteOff (int slot) override;
    void midiAllNotesOff() override;

    std::unique_ptr<juce::Component> createExtraContentComponent() override;
    int preferredModuleWidth() const override { return 330; }
    int extraContentHeight() const override { return 292; }

    float displayBin (int i) const { return display[(size_t) juce::jlimit (0, numDisplayBins - 1, i)].load (std::memory_order_relaxed); }
    bool midiIsActive() const { return midiActive.load (std::memory_order_relaxed); }

private:

    static constexpr int bandsPerOctave = 36;
    static constexpr float bankLowHz = 55.0f, bankHighHz = 5000.0f;
    static float bandQ() { static const float q = 0.5f / (std::pow (2.0f, 0.5f / (float) bandsPerOctave) - std::pow (2.0f, -0.5f / (float) bandsPerOctave)); return q; }
    static constexpr int maxBands = 240;
    static constexpr int tableSize = 2048;
    static constexpr int kCtrlBlock = 64;

    struct Band
    {
        float fc = 0, noteIn = 0, detune = 0, panL = 0.707f, panR = 0.707f;
        float b0 = 0, b2 = 0, a1 = 0, a2 = 0;
        float s1a = 0, s2a = 0, s1b = 0, s2b = 0;
        float envCoef = 0, envSq = 0, amp = 0, gate = 1;
        float phase = 0, freq = 0, targetFreq = 0, ampGain = 0;
        bool muted = false;
        float lastOutNote = std::numeric_limits<float>::quiet_NaN();

        float lb0 = 0, lb2 = 0, la1 = 0, la2 = 0, envCoefLow = 0;
    };

    void buildFilterbank();
    void updateRangeWindow (float loHz, float hiHz);
    void updateBandMapping();
    void controlUpdate();
    void processBandsLowCpu (float mono, bool freeze, float invSR, float& tonalL, float& tonalR);
    template <bool Freeze, bool Shimmer> void runBands (float mono, float invSR, float& tonalL, float& tonalR);

    float sine (float p01) const noexcept
    {
        const float p = p01 * (float) tableSize;
        const int i = (int) p;
        const float f = p - (float) i;
        return sineTable[(size_t) i] + f * (sineTable[(size_t) i + 1] - sineTable[(size_t) i]);
    }

    std::array<Band, maxBands> bands;
    std::array<float, tableSize + 1> sineTable {};
    int numBands { 0 }, firstBand { 0 }, lastBand { -1 };

    juce::dsp::LinkwitzRileyFilter<float> loSplit, hiSplit;

    bool noteHeld[128] {};
    int slotNote[aquanode::kMaxVoices];
    std::vector<int> heldSorted;

    float envCoefGate = 0, gateAttack = 0, gateRelease = 0, gateThresh = 0, glideCoef = 0;
    float globalPeak = 0, blockPeak = 0, transFast = 0, transSlow = 0, audioGate = 1;
    float transFastC = 0, transSlowC = 0, agC = 0;
    float smMix = 1, smAmount = 1, smLevel = 1, smShimmer = 0, smCoef = 0;
    int ctrlLeft { 0 };

    float lastTilt = std::numeric_limits<float>::quiet_NaN(), lastWidth = std::numeric_limits<float>::quiet_NaN();

    bool lowCpuOk { false };
    bool lowCpuWas { false };
    int lowPhase { 0 };
    float aa[2][5] {};
    float aaS[2][2] {};
    float upS[2][2][2] {};
    float heldL = 0, heldR = 0;
    float gateAttackLow = 0, gateReleaseLow = 0, glideCoefLow = 0;

    std::array<std::atomic<float>, numDisplayBins> display {};
    std::atomic<bool> midiActive { false };
};
