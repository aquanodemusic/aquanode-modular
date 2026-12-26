#pragma once
// Aquanode Modular - Spectral Pitch Quantizer

#include "../../Core/ModuleCore.h"

class SpectralPitchQuantizerModule : public aquanode::SynthModule
{
public:
    enum ParamIndex
    {
        pTolerance = 0, pIntonation, pClean, pGlide, pWarp,
        pMap0,
        pTopFold = pMap0 + 12,
        pMix, pWetGain, pAir, pRoot, pScale,
        pEngine,

        pQuiet,
        pFlicker,
        pSnap,
        pMaxNotes,
        pHarmonics,
        pTemplate,
        pSeed,
        pRoll, pLoadCycle, pLearn,
        pNoteSource,
        pMeasure,
        pDel0,
        pShapeGain = pDel0 + 12,
        pMatch,

        pFizzle
    };

    static constexpr int kTableNotes = 128;
    int measureState() const { return measuring.load (std::memory_order_relaxed) ? 1 : 0; }
    int measuredNow() const { return measuredCount.load (std::memory_order_relaxed); }
    int tableSize() const { return tableCount.load (std::memory_order_relaxed); }
    bool isDeleted (int pc) const { return getParameter ("del" + juce::String (pc)) > 0.5f; }

    enum Template { tSaw = 0, tSquare, tTriangle, tRandom, tCycle, tLearn };
    static constexpr int kTemplHarm = 32;
    static constexpr int kMaxVoices = 8;

    std::array<float, kTemplHarm> templateView() const;
    int templateHarmonics() const;

    int learnState() const { return learnStatus.load (std::memory_order_relaxed); }

    int heardNotes (std::array<float, kMaxVoices>& out) const;
    void uiButtonClicked (const juce::String& paramId) override;
    juce::String saveCustomState() const override;
    void loadCustomState (const juce::String& state) override;

    void setCycleWeights (const std::array<float, kTemplHarm>& w);
    void learnNow() { learnRequest.store (true); }
    static std::array<float, kTemplHarm> cycleWeightsFrom (const float* samples, int n);

    static constexpr int kNumScales = 18;
    static const char* const kScaleNames[kNumScales];
    void setParameter (const juce::String& id, float value) override;

    static const int kDefaultMap[12];

    static constexpr int kOrder = 12;
    static constexpr int kN = 1 << kOrder;
    static constexpr int kHop = kN / 8;
    static constexpr int kBins = kN / 2 + 1;
    static constexpr int kMaxPeaks = 600;
    static constexpr int kMedianReach = 32;
    static constexpr int kMaxNotes = 16, kPolyHoldFrames = 8;

    static constexpr float warpWidthOct = 0.25f;
    static constexpr float kGridLowOct = 4.0f, kGridPerOct = 24.0f;
    static constexpr int kGrid = 11 * 24 + 1;

    SpectralPitchQuantizerModule();

    void prepare (double sr) override;
    void reset() override;
    void processSample (const aquanode::StereoFrame* inputs, aquanode::StereoFrame* outputs) override;
    int latencySamples() const override { return kN; }

    bool wantsRawMidi() const override { return true; }
    bool playedKeysReachRawMidi (const aquanode::ModuleDescriptor&) const override { return true; }
    void rawMidiMessage (const juce::MidiMessage& m) override
    {
        auto& notes = rawMidiFromKeys ? keyNotes : heldNotes;
        if (m.isNoteOn())
            notes[(size_t) juce::jlimit (0, 127, m.getNoteNumber())] = 1;
        else if (m.isNoteOff())
            notes[(size_t) juce::jlimit (0, 127, m.getNoteNumber())] = 0;
        else if (m.isAllNotesOff() || m.isAllSoundOff())
        {
            heldNotes.fill (0);
            keyNotes.fill (0);
        }
    }
    void midiAllNotesOff() override { heldNotes.fill (0); keyNotes.fill (0); }

    std::unique_ptr<juce::Component> createExtraContentComponent() override;
    int preferredModuleWidth() const override { return 300; }

    int extraContentHeight() const override { return getParameter ("engine") > 2.5f ? 270 : 214; }

    static int offsetFor (int pc, int outPc) noexcept
    {
        int d = ((outPc - pc) % 12 + 12) % 12;
        return d > 5 ? d - 12 : d;
    }

    static int offsetForB (int pc, int outPc) noexcept
    {
        const int d = ((outPc - pc) % 12 + 12) % 12;
        if (d == 6) return pc < 6 ? 6 : -6;
        return d > 5 ? d - 12 : d;
    }

private:
    void stampScale();
    bool stamping { false };
    void processFrame();

    static float hannKernel (float dlt) noexcept
    {
        auto sinc = [] (float x) { return std::abs (x) < 1.0e-5f ? 1.0f : std::sin (juce::MathConstants<float>::pi * x) / (juce::MathConstants<float>::pi * x); };
        return 0.5f * sinc (dlt) + 0.25f * sinc (dlt - 1.0f) + 0.25f * sinc (dlt + 1.0f);
    }
    static constexpr int kLobe = 3;

    struct Peak
    {
        int bin = 0, lo = 0, hi = 0;
        float freq = 0;
        float mag = 0;
        int note = 0;
        float shift = 0;
        float logf = 0;
        int prev = -1;
        float psi[2] {};
        float outFreq = 0;
        float devSlow = 0;
        float motion = 0;

        float shiftB = 0, mixB = 0;
        float psiB[2] {};
        float outFreqB = 0;

        float own = 0;
        float target = 0, cur = 0;
        int age = 0;
        bool clear = false;
        bool quiet = false;
        bool flipped = false;
        bool accepted = false;
        int absorber = -1;
        int rootNote = -1, rootK = 0;
        int hold = 0;

        bool lobe = false;
        float rot = 0, rotB = 0;
        int lobeBins = 0, lobeBinsB = 0;
        int rootNote2 = -1;
        bool deleted = false;
        float shapeGain = 1.0f;
        float keep = 0.0f;
    };

    struct Controls
    {
        int offsets[12] {};
        float tolSemis = 0, keep = 0, clean = 0, glideA = 1, devSlowA = 1, motionA = 1;
        float warpKnob = 0, noteMix = 0, warpSmooth = 0, topFold = 0;
        int snapMask = 0;

        float targetFor (int pc, float keptDev, float dev) const
        {
            if (offsets[pc] == 0 && ((snapMask >> pc) & 1) == 0)
                return 0.0f;
            return (float) offsets[pc] + keptDev - dev;
        }
    };
    void assignShiftsA (const Controls&);
    void assignShiftsB (const Controls&);
    int engineNow = -1;

    struct Note
    {
        float f0 = 0;
        float midi = 0;
        int note = 0;
        float target = 0, cur = 0;
        float strength = 0;
        std::array<float, 33> share {};
        float stretch = 0;
    };
    void preparePeaksB (const Controls&);
    void detectPoly (const Controls&);
    void notesFromMidi (const Controls&);
    void measureFrame();
    void buildTable();
    int profileFor (int note) const;
    void templateWeightsFor (int note, float* w) const;
    void detectKlapuri (const Controls&);
    void finishNotes (const Controls&);
    void assignNotes (const Controls&);
    float harmTolCents (int h, float warp) const;
    int nearestPeak (float hz, float tolCents) const;
    void updateTemplate();
    void updateWhitening();
    void learnFrame();
    std::array<Note, kMaxVoices> notes {}, prevNotes {};
    int numNotes = 0, numPrevNotes = 0;
    std::array<float, kMaxPeaks> peakHz {}, peakW {}, peakRes {}, peakYD {};
    std::array<float, kMaxPeaks> ownerShare {};
    std::array<int, kMaxPeaks> owner {}, ownerK {};
    std::array<int, kMaxPeaks> owner2 {};
    std::array<float, kMaxPeaks> owner2Share {};
    std::array<int8_t, 128> noteHold {};
    std::array<float, kTemplHarm> tmpl {};
    int tmplHarm = 10, tmplKind = -1, tmplSeed = -1, tmplVersion = -1;
    std::array<std::atomic<float>, kTemplHarm> cycleW {}, learnedW {};
    std::atomic<int> weightsVersion { 0 };
    std::vector<float> gammaK;
    std::array<double, 32> bandCentre {};

    std::atomic<bool> learnRequest { false };
    std::atomic<int> learnStatus { 0 };
    int learnFramesLeft = 0, learnFramesDone = 0, learnQuiet = 0;
    float learnRef = 0, learnLo = 0, learnHi = 0;
    std::array<double, kTemplHarm> learnAcc {};

    std::array<std::atomic<float>, kMaxVoices> heard {};
    std::atomic<int> heardCount { 0 };
    std::shared_ptr<juce::FileChooser> chooser;
    std::array<uint8_t, 128> heldNotes {};
    std::array<uint8_t, 128> keyNotes {};

    struct Profile { std::atomic<float> valid { 0 }, detune { 0 }, stretch { 0 }; std::array<std::atomic<float>, kTemplHarm> level {}; };
    std::array<Profile, kTableNotes> table;
    std::array<std::array<float, kTemplHarm>, kTableNotes> candW {};
    std::atomic<int> tableCount { 0 }, measuredCount { 0 };
    std::atomic<bool> measuring { false };
    std::atomic<int> measureRequest { 0 };
    struct MeasureSum { int frames = 0; double detune = 0, detuneN = 0, sxy = 0, sxx = 0; std::array<double, kTemplHarm> level {}; std::array<int, kTemplHarm> count {}; };
    std::array<MeasureSum, kTableNotes> measureSums;
    float quietRef = 0.0f;
    juce::Random flickerRandom { 0x5eed };

    juce::dsp::FFT fft { kOrder };
    std::vector<float> window;
    float olaGain = 1.0f;

    std::vector<float> inRing[2], dryRing[2], outAcc[2];

    struct BQ
    {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        float process (float x) noexcept { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    };
    BQ airShelf[2], airBand[2], airTop[2];
    float airEnv[2] {};
    float airLast = -1.0f;
    void updateAir (float air);
    int ringPos = 0, hopCount = 0;
    int64_t frameIndex = 0;

    std::vector<float> fftBuf;
    std::vector<std::complex<float>> spec[3];
    std::vector<std::complex<float>> outSpec[2];
    std::vector<float> midMag, midPhase, prevMidPhase;
    std::vector<float> chPhase[2];
    std::vector<uint8_t> claimed;
    bool polyLobe = false;
    std::vector<uint8_t> lobeTaken;
    std::vector<std::complex<float>> movedSpec;
    std::vector<float> movedPow;
    std::array<float, 2 * 32 + 1> medianScratch {};
    std::array<float, kGrid> gridW {}, gridS {}, gridSmooth {};
    std::array<float, 2 * 18 + 1> gridKernel {};
    std::array<Peak, kMaxPeaks> peaks, prevPeaks;
    std::array<float, kMaxPeaks> peakScale {}, peakGain {};
    std::array<std::pair<float, int>, kMaxPeaks> landing {};
    int numPeaks = 0, numPrevPeaks = 0;
    int polyHold = 0;

    std::array<float, 128> noteShift {};
    std::array<int64_t, 128> noteLastSeen {};
};
