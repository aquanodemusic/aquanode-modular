#pragma once

#include "../../Core/ModuleCore.h"
#include "AdditiveWavetableTables.h"
#include <array>
#include <atomic>
#include <memory>
#include <vector>

//==============================================================================
// Additive Wavetable (7.5.0) - a wavetable made of sines. Every frame of a table is a
// level for each partial (12 to 1024 of them); Position moves through the frames and
// every partial's level glides there in a straight line from one frame to the next, so
// a sweep morphs the spectrum partial by partial rather than crossfading two waveforms.
//
// Four tables (A B C D). Each partial plays from the table it is assigned to, so the
// lows can come from one table and the highs from another - or the odd partials from
// one and the even from another - each table with its own Position offset.
//
// A Region (a range of partials) takes the mangling: Stretch / Squeeze (the partials
// pulled apart or pushed together, inharmonic), Shift (Hz), Spread and Drift (detuned
// apart, wandering), Lock To a scale or a chord, Gain (down to deleted) and Odd/Even.
//
// The tables are made in the editor on the card: rolled from a kind of sound (the
// harmonic series, shapes, vowels, sweeps ... or, chosen in the editor, the bass set:
// growls, reeses, wobbles, screeches), taken from the built-in wavetables (measured
// partial by partial), drawn per frame, and changed with the tools (delete, keep,
// spread, squeeze, shift, smooth, reverse, normalize ...).
//
// Nyquist Skip (on unless turned off) leaves out every partial at or above half the
// sample rate: clean, and the less work the higher the note. Off, they fold back down
// as aliases - grit on purpose.
//
// The engine: a bank of sine rotators per voice, only the partials that sound, packed
// together and stepped four at a time where the CPU can; the levels and angles worked
// out every 32 samples, the levels gliding in between.
//
// Inputs: 0 = Env In, 1 = Add MIDI In. Output: 0 = Audio Out.
//==============================================================================
class AdditiveWavetableModule : public aquanode::SynthModule
{
public:
    enum ParamIndex
    {
        pVolume = 0, pPartials, pPosition, pVoices, pGlide,
        pTilt, pWidth, pNyquist, pPhase, pVelPos,
        pPosB, pPosC, pPosD,
        pRegionLo, pRegionHi, pRegionGain, pRegionOddEven,
        pStretch, pShift, pSpread, pDrift, pDriftRate,
        pLockScale, pLockRoot, pLockAmount,
        pRoll, pOutTrim,
        // (7.5.0) Position moving by itself: an LFO and a sweep from each note's start
        pPosLfo, pPosLfoShape, pPosLfoSync, pPosLfoRate, pPosEnv, pPosEnvTime,
        pFade   // (7.5.0) each note fading by itself (dB a second; 0: held) - bells, plucks
    };

    AdditiveWavetableModule();
    ~AdditiveWavetableModule() override;

    aquanode::VoiceMode voiceMode() const override { return aquanode::VoiceMode::PerVoice; }

    void prepare (double sr) override;
    void reset() override;
    void blockStart() override;
    void voiceReset (int v) override;
    void voiceNoteOn (int v, int note, bool retrigger) override;
    void voiceNoteOff (int v) override;
    void voiceVelocity (int v, float velocity01) override;
    double voiceTailSeconds() const override { return 0.02; }

    void processVoiceSample (int v, const aquanode::StereoFrame* inputs, aquanode::StereoFrame* outputs) override;

    std::unique_ptr<juce::Component> createExtraContentComponent() override;
    int preferredModuleWidth() const override { return 600; }
    int extraContentHeight() const override { return 344; }
    void uiButtonClicked (const juce::String& paramId) override;

    juce::String saveCustomState() const override;
    void loadCustomState (const juce::String& state) override;

    //=== the editor (message thread) ===========================================
    const aquanode::addwt::TableSet& editSet() const { return edit; }
    int editTable { 0 }, editFrame { 0 }, styleSet { 0 }, editMode { 0 };   // editMode: 0 Draw, 1 Region, 2 Assign
    bool editFramePicked { false };   // (a frame picked on the editor: kept; else the editor opens on Position's)
    std::atomic<int> version { 0 };   // up by one on every change (the editor redraws)

    void beginEdit();                                      // keeps an undo step
    void setLevel (int table, int frame, int partial, float level);   // while drawing
    void setAssign (int partialLo, int partialHi, int table);
    void roll (int style);                                 // -1: any of the chosen set
    void loadBuiltIn (int group, int index);
    void loadTable (aquanode::addwt::Table t);              // (from a file: a wavetable or a sound)
    void applyTool (int tool);
    void setFrames (int frames);
    void copyTable (int from, int to);
    void assignPreset (int preset);
    void undo();
    // (7.5.0) the presets: tables, assignment and knobs together (AdditiveWavetablePresets.cpp)
    static int numPresets();
    static juce::String presetName (int i);
    static juce::String presetCategory (int i);
    void applyPreset (int i);
    juce::String currentPreset;
    bool canUndo() const { return hasUndo; }
    void publish();                                        // the edits to the engine
    void publishSoon() { dirty = true; }
    void flushIfDirty() { if (dirty) publish(); }

    // the live partials of the last note (the editor's visualizer)
    std::array<std::atomic<float>, aquanode::addwt::kMaxPartials> snapHz, snapAmp;
    std::atomic<int> snapCount { 0 };
    std::atomic<float> lastNote { 48.0f };
    double currentSampleRate() const { return sampleRate > 0.0 ? sampleRate : 48000.0; }

private:
    struct Voice;
    void updateVoice (int v, double f0);
    void restartVoice (int v);

    // the tables: edited here (message thread), the engine reads its own copy, handed over
    // without a lock (pending -> active at a block's start, the old one back for deleting)
    aquanode::addwt::TableSet edit, undoSet;
    bool hasUndo { false };
    std::atomic<bool> dirty { false };
    std::atomic<aquanode::addwt::TableSet*> pending { nullptr }, trash { nullptr };
    aquanode::addwt::TableSet* active { nullptr };
    mutable juce::CriticalSection editLock;

    std::vector<std::unique_ptr<Voice>> voices;
    aquanode::ModuleVoicePool pool;
    aquanode::ModuleGlide glide;
    aquanode::ModuleVoiceGate gate;
    std::atomic<int> displayVoice { 0 };
    juce::Random noteRandom;
};
