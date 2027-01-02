#pragma once
//==============================================================================
// Formula Wavetable (7.6.2) - a wavetable written as a formula (Shared/Formula.h):
// a surface z over x and y. One wave is 2048 points of it, each worked out as a
// float; the table is as many waves as Frames says, and Position (or Scan, by
// itself) moves through them. How the waves run over the surface is Coordinates:
//
//   Cartesian  line by line: x runs along the wave, y from the first frame to the
//              last. The surface is a sheet.
//   Polar      in rings around its middle, from the inside out: every wave comes back
//              to where it began, so it closes without a step. The same formula
//              sounds different from its lines. The surface is a disc.
//   Tube       the formula is the radius of a closed curve at the angle p, y goes
//              along the tube, and the wave is the curve's shadow as it turns.
//
// Modify: a second formula that takes the table and makes another of it - in is its wave
// at this point, table (x, y) any other point (x always along the wave, y along the table).
//
// Spectrum: a third one, over the harmonics of every frame - in is a harmonic's level, q
// its number - and worked out again on its own result as often as Passes says (the way a
// table is carved by entering the same formula several times), on all frames alike or
// more and more along the table.
//
// A wavetable can be loaded, picked or sent here: the surface is then that table (its
// formula: in), for the other two to work on. a, b, c and d are four knobs for all three.
//
// Compute: Table makes the frames beside the message thread and hands them over (played
// between its points, band-limited per note while CPU > Anti-alias is on, and faded into
// each other as knobs move). Live works the surface and its modification out while it
// plays, for exactly the place of the wave and of the table a note is at, with a to d as
// they are in that sample (cables, the Inertia module) - each sample, or every second or
// fourth with the ones between interpolated, or twice a sample for cleaner high notes.
// The harmonics need whole waves: with Passes up, the table plays.
// Inputs: 0 = FM In, 1 = Env In, 2 = Add Midi In. Output: 0 = Audio Out.
//==============================================================================
#include "WavetableMorphModule.h"
#include "../../Shared/Formula.h"

namespace aquanode::formulatable
{
    enum Coordinates { Cartesian = 0, Polar, Tube };
    enum Stage { Surface = 0, Modify, Spectrum, kStages };

    // the words the formulas know beside the functions
    const formula::Vocabulary& words (int stage);

    struct Recipe
    {
        std::shared_ptr<const formula::Program> surface, modify, spectrum;     // (modify: none when it is just "in")
        int coordinates { Cartesian }, frames { 64 };
        double knobs[4] { 0.5, 0.5, 0.5, 0.5 };
        double passes { 0.0 };          // of the spectrum formula; a fraction: the last one only so far
        bool growing { false };         // none on the first frame, all of them on the last
        bool live { false };            // the formulas play themselves: no band-limited copies of the frames
        bool wholeTable { false };      // the frames keep their levels between them (else each at full level)
        std::shared_ptr<const std::vector<float>> input;      // frames of 2048, or none: a sine
    };

    // what the card draws: heights of -1 to 1 (the spectrum: 0 to 1), columns x rows
    struct Picture
    {
        static constexpr int kColumns = 192;
        int rows { 0 };
        std::vector<float> wave, spectrum;
    };

    // a formula's results brought to -1 to 1: every frame's middle and its height around it
    struct Measure { std::vector<float> middle, height; };

    // everything a note needs: the frames, and the formulas with their measures for Live
    struct Sound
    {
        std::shared_ptr<const tablemorph::Playable> table;      // (none while only Live plays)
        Recipe recipe;
        Measure first, last;                                     // of the surface's results (where Modify takes them on), and the wave's
        std::shared_ptr<const std::vector<float>> surface;       // what Modify's table (x, y) reads
        bool angles { false }, readsInput { false };             // whether the surface's formula looks at r and p, at in
    };

    struct Made
    {
        std::shared_ptr<const std::vector<float>> frames;
        std::shared_ptr<const Picture> picture;
        std::shared_ptr<Sound> sound;
    };
    Made make (const Recipe&);

    struct Preset
    {
        const char* name; const char* group;
        int coordinates;
        float a, b, c, d;
        const char* surface;
        const char* modify;                                    // "" : as it is
        const char* spectrum; float passes; bool growing;      // "" : none
        const char* table;                                     // a built-in input by name, or ""
    };
    const std::vector<Preset>& presets();
    struct Pattern { const char* name; const char* text; };
    const std::vector<Pattern>& patterns (int stage);             // Modify, Spectrum
    // a formula nobody has written yet (it can always be read)
    juce::String roll (int stage, int coordinates, juce::Random&);
}

class FormulaWavetableModule final : public aquanode::SynthModule, private juce::Timer
{
public:
    enum ParamIndex { pVolume = 0, pPosition, pA, pB, pC, pD,
                      pScan, pRate, pPasses, pGrow, pVoices, pGlide, pCompute, pFrames, pLevel, pUnison, pDetune, pWidth,
                      pCoordinates, pLoad, pBuiltIn, pSave, pSendTo };
    enum Scan { sOff = 0, sOnce, sLoop, sPingPong };
    enum Compute { cTable = 0, cLive, cEvery2, cEvery4, cTwice };
    static constexpr int kMaxUnison = 7;
    static aquanode::ModuleDescriptor descriptor();

    FormulaWavetableModule();
    ~FormulaWavetableModule() override;
    void attachTo (AquanodeModularAudioProcessor* p) { patch = p; }

    //=== the formulas (message thread) =========================================
    void setFormula (int stage, const juce::String& text);
    const juce::String& formulaText (int stage) const { return text[stage]; }
    const juce::String& problem (int stage) const { return wrong[stage]; }
    int problemAt (int stage) const { return wrongAt[stage]; }
    void applyPreset (int index);
    juce::String presetName;
    std::function<void()> onTextLoaded;      // the card's editor follows

    //=== the table =============================================================
    void setInput (std::vector<float> frames, const juce::String& name);     // a file, or one sent here
    void setBuiltInInput (int group, int index, juce::uint32 seed);
    void clearInput();
    juce::String inputName() const { return inName; }
    std::shared_ptr<const std::vector<float>> result() const { return made.frames; }
    std::shared_ptr<const aquanode::formulatable::Picture> picture() const { return made.picture; }
    int pictureCount() const { return shownCount; }      // goes up with every new one
    int numFrames() const { return made.frames != nullptr ? (int) (made.frames->size() / (size_t) aquanode::tablemorph::kFrame) : 0; }
    bool isBuilding() const { return building; }
    void rebuildNow();                                   // at once (a load, tests)

    //=== SynthModule ===========================================================
    aquanode::VoiceMode voiceMode() const override { return aquanode::VoiceMode::PerVoice; }
    void prepare (double sr) override { SynthModule::prepare (sr); lanes.resize ((size_t) (aquanode::kMaxVoices * kMaxUnison)); reset(); }
    void reset() override { for (int v = 0; v < aquanode::kMaxVoices; ++v) voiceReset (v); }
    void voiceReset (int v) override;
    void blockStart() override;
    void voiceNoteOn (int v, int note, bool retrigger) override;
    void voiceNoteOff (int v) override { pool.noteOff (v, voiceLimit()); gate.noteOff (v); }
    void voiceVelocity (int v, float velocity01) override { gate.setVelocity (v, velocity01); }
    double voiceTailSeconds() const override { return 0.02; }
    void processVoiceSample (int v, const aquanode::StereoFrame* inputs, aquanode::StereoFrame* outputs) override;
    void uiButtonClicked (const juce::String& paramId) override;

    juce::String saveCustomState() const override { return savedText; }
    void loadCustomState (const juce::String& state) override;

    std::unique_ptr<juce::Component> createExtraContentComponent() override;
    int extraContentHeight() const override { return 380; }
    int preferredModuleWidth() const override { return 500; }
    float getUiPosition() const { return uiPosition.load (std::memory_order_relaxed); }

private:
    void timerCallback() override;
    aquanode::formulatable::Recipe recipe() const;
    void requestBuild();
    void install (aquanode::formulatable::Made);
    bool hears() const;                                  // is audio running (the knobs as the notes have them)
    void stateChanged();
    void loadFile();
    void showBuiltInMenu();
    void saveResult();
    void showSendMenu();
    void layOutUnison();

    AquanodeModularAudioProcessor* patch { nullptr };
    juce::String text[aquanode::formulatable::kStages], wrong[aquanode::formulatable::kStages];
    int wrongAt[aquanode::formulatable::kStages] {};
    std::shared_ptr<const aquanode::formula::Program> program[aquanode::formulatable::kStages];

    std::shared_ptr<const std::vector<float>> input;
    juce::String inName;
    int inGroup { -1 }, inIndex { 0 };
    juce::uint32 inSeed { 0 };

    aquanode::formulatable::Made made;
    std::shared_ptr<const aquanode::formulatable::Sound> ready;
    juce::String savedText;
    bool needsBuild { true }, building { false };
    int wanted { 0 }, shownCount { 0 };
    std::array<float, 10> seen {};
    std::array<float, 10> knobsNow() const;
    double buildTook { 0.0 }, builtAt { 0.0 };           // (made again and again while a knob moves: never more than a third of the time)

    // a, b, c, d and Passes as the notes have them: with what their cables and the Inertia
    // module add, for the table to follow
    std::array<std::atomic<float>, 5> heard {};
    std::atomic<juce::uint32> blocks { 0 };
    juce::uint32 blocksSeen { 0 };
    double blocksAt { -1.0e9 };
    void listen();
    std::unique_ptr<juce::FileChooser> chooser;

    // what the audio thread plays: swapped in at a block's start, the one before it fading out
    juce::SpinLock swapLock;
    std::shared_ptr<const aquanode::formulatable::Sound> pending, playing, before;
    bool pendingSwap { false };
    std::vector<std::shared_ptr<const aquanode::formulatable::Sound>> retired;    // freed here, not there
    float faded[aquanode::kMaxVoices] {};                 // 0 to 1: from `before` to `playing`

    // Live: a formula's memory (smooth, last ...) per voice and copy; the two points a voice is on its way between
    struct Lane { aquanode::formula::Memory first, second; };
    std::vector<Lane> lanes;
    struct Between { float fromL { 0.0f }, fromR { 0.0f }, toL { 0.0f }, toR { 0.0f }; bool fresh { true }; };
    Between between[aquanode::kMaxVoices];
    int until[aquanode::kMaxVoices] {};
    float halves[aquanode::kMaxVoices][2][16] {};         // (twice a sample: its low-pass)
    int halvesAt[aquanode::kMaxVoices] {};
    int lead { 0 };                                       // the newest note
    void startLanes (int v);
    bool playsTable (const aquanode::formulatable::Sound& s) const noexcept
    {
        return s.table != nullptr && (param (pCompute) < 0.5f || s.recipe.passes >= 1.0e-3);
    }
    float live (const aquanode::formulatable::Sound&, double phase01, double along, double step, const double* knobs, Lane&) const noexcept;
    void copiesOf (const aquanode::formulatable::Sound&, int v, double at, bool around, double ahead, double freq, const double* knobs, float fm, float& l, float& r) noexcept;

    aquanode::ModuleVoicePool pool;
    aquanode::ModuleGlide glide;
    aquanode::ModuleVoiceGate gate;
    double phase[aquanode::kMaxVoices][kMaxUnison] {};
    double scanned[aquanode::kMaxVoices] {};              // how far Scan has come since the note
    float ratio[kMaxUnison] {}, panL[kMaxUnison] {}, panR[kMaxUnison] {};
    int unison { 1 };
    float unisonGain { 1.0f }, lastUnison { -1.0f }, lastDetune { -1.0f }, lastWidth { -1.0f };
    juce::uint32 noise { 0x6d2b79f5u };
    std::atomic<float> uiPosition { 0.0f };
    bool uiVoiceShown { false };
};
