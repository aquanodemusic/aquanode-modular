#pragma once

#include <JuceHeader.h>
#include <map>
#include <set>
#include <algorithm>
#include <vector>
#include "../Modules/Core/ModuleCore.h"
#include "../Modules/Core/KeylessModule.h"
#include "../Modules/InputOutput/AudioRouting/AudioOutModule.h"
#include "SignalGuard.h"
#include "WireMeter.h"

//==============================================================================
// One patched instance of a module in the graph.
namespace aquanode::patchfiles { class ZipWriter; }
struct AquanodePatchFile;

struct ModuleInstance
{
    int id { 0 };
    // this very card, while the app runs (its number is used again by the next patch)
    const juce::uint64 serial { nextSerial() };
    static juce::uint64 nextSerial() { static std::atomic<juce::uint64> n { 0 }; return ++n; }
    const aquanode::RegisteredModule* reg { nullptr };
    std::unique_ptr<aquanode::SynthModule> dsp;
    juce::Point<int> position;

    // editor-only: module drawn as only its header, controls hidden. Lives
    // here rather than in the ModuleComponent so it survives a canvas rebuild
    // and gets saved with the patch alongside the position.
    bool collapsed { false };

    // editor-only: the card shows its live graph (the filters' visualizer),
    // saved with the patch when on
    bool showGraph { false };
    int graphView { 1 };   // which of its graphs (Clip Preserve, Spline Folder: 0 Spectrum, 1 Wave, 2 Wave at a fixed -1..1 height)

    // editor-only: a colour of its own for this one card (transparent = the
    // module type's colour), saved with the patch only when set
    juce::Colour customColour;
    juce::Colour cardColour() const { return customColour.isTransparent() ? descriptor().colour() : customColour; }

    // resolved voice lane (Flexible modules resolve at graph compile time)
    bool perVoice { false };
    int numIn { 1 }, numOut { 1 };

    // instance ids of every Midi Add / Arp / Always Midi / Discard Midi
    // patched into this module's "Add Midi In" socket. Empty = nothing
    // patched, so the module only hears the keyboard. Several sources may
    // feed one generator at once: it then answers to all of them (three
    // Always Midi drones, or an Arp AND a Midi Add, on one oscillator).
    // midiSourceReplaces is true when ANY connected source answers yes to
    // "do my notes replace the played ones?" (Arp, Always Midi, Discard
    // Midi) - one replacing source is enough to take the keyboard away.
    std::vector<int> midiSourceIds;
    bool midiSourceReplaces { false };
    // (7.5.1) what is patched into its Key Track Midi In ("keyIn"): the keys it follows, nothing it plays
    std::vector<int> keySourceIds;

    bool listensTo (int sourceInstanceId) const
    {
        return std::find (midiSourceIds.begin(), midiSourceIds.end(), sourceInstanceId)
                 != midiSourceIds.end();
    }

    // audio thread only: did this module get a note-on for engine voice v?
    // A gated module (a generator with a Midi In) stays silent on every voice
    // it was not given a note for - otherwise its envelope, shared by the
    // whole voice, would make it sound at a stale pitch on notes that were
    // meant for some OTHER generator (the "phantom note" bug).
    bool voiceHeard[aquanode::kMaxVoices] {};

    // audio thread only, for a global module that counts voices (Polyphony
    // Sum where voices are summed): samples since each voice last reached it
    int voiceQuiet[aquanode::kMaxVoices] {};

    // audio thread only: how many samples of silent input put this module to
    // sleep (sleep on silence) - worked out once a block
    int sleepInNeed { 1 << 30 };

    // audio thread only: the resets spent on this module after it put out NaN or
    // infinity (SignalGuard.h) - [0] the global lane, [1 + v] each voice
    std::array<aquanode::guard::Resets, (size_t) aquanode::kMaxVoices + 1> resets {};

    // runtime socket buffers (audio thread only)
    std::vector<aquanode::StereoFrame> inBuf, outBuf, prevOutBuf;              // global lane
    std::vector<aquanode::StereoFrame> outV, prevOutV;   // per-voice lanes, [voice * numOut + socket]

    // (7.6.2) what the lights in its cables show, one per output socket
    std::unique_ptr<aquanode::WireMeter[]> wires;

    const aquanode::ModuleDescriptor& descriptor() const { return reg->descriptor; }
};

struct CableInfo
{
    int fromModule { 0 };
    juce::String fromSocket;
    int toModule { 0 };
    juce::String toSocket;
};

// modulation of a knob: any output -> a rotary parameter, scaled by depth
// (-1..1 of the parameter's full range). A module running per voice gets each
// voice's own value of a per-voice source; a module in the global lane gets
// per-voice sources voice-summed, like any other global consumer.
struct ParamCableInfo
{
    int fromModule { 0 };
    juce::String fromSocket;
    int toModule { 0 };
    juce::String paramId;
    float depth { 0.25f };
    // the knob moves both ways around its setting (true) or one way (false);
    // a new cable starts as its source runs: an LFO bipolar, an envelope not
    bool bipolar { true };
};

//==============================================================================
class AquanodeModularAudioProcessor : public juce::AudioProcessor,
                                      public juce::ChangeBroadcaster,
                                      public aquanode::TempoRequester,
                                      public aquanode::SoundHolder
{
public:
    AquanodeModularAudioProcessor();
    int debugLatency() const { return patchLatency.load (std::memory_order_relaxed); }   // (tests)

    // Latency compensation (6.7.12): parallel paths lined up where they meet
    // (see ProcessGraph::delays). Off by default in a patch (live playing would
    // wait for the slowest chain), saved with it; Fruit DAW's engine always.
    bool getLatencyCompensation() const { return latencyCompensation.load (std::memory_order_relaxed); }

    // (7.3) Samples as file paths: a sample a module or plugin read from a file
    // is saved as that file's path instead of its audio (wavetables, recordings
    // and generated sounds are always kept whole). Off by default, saved with
    // the patch; on Android and the web always off (no lasting file paths there).
    bool getSamplesAsPaths() const
    {
       #if JUCE_ANDROID || JUCE_WASM
        return false;
       #else
        return samplesAsPaths.load (std::memory_order_relaxed);
       #endif
    }
    void setSamplesAsPaths (bool asPaths) { samplesAsPaths.store (asPaths, std::memory_order_relaxed); }

    // Keep Feedback Loops Audible (SignalGuard.h): a loop that runs away neither
    // silences the patch nor breaks its modules. On by default; a click holds for every new
    // patch that follows, and a saved one opens with it as it was saved. Off, the engine
    // plays bit for bit as it did without it.
    bool getKeepLoopsAudible() const { return keepLoopsAudible.load (std::memory_order_relaxed); }
    // Message thread; heard at once. Switched on after a loop broke something while it was off: true,
    // the cards were built anew as by an undo (their sounds kept), so the patch plays again
    bool setKeepLoopsAudible (bool keep);
    // the patch was edited: a module that broke for good gets its resets back
    void noteEdit() noexcept { editSerial.fetch_add (1, std::memory_order_release); }

    void setLatencyCompensation (bool shouldCompensate);   // message thread: rebuilds the graph
    void setAlwaysCompensate (bool shouldCompensate);      // Fruit DAW's own engine
    ~AquanodeModularAudioProcessor() override;

    //=== AudioProcessor =======================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Aquanode Modular"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 21.0; }   // covers max 20s ADSR release

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //=== patch model (message thread) =========================================
    int addModule (const juce::String& typeId, juce::Point<int> position);
    void removeModule (int instanceId);                 // removes touching cables too (and the cards linked to it)
    bool removingLinked { false };
    int cloneModule (int instanceId);                   // params + sample, no cables
    void setModulePosition (int instanceId, juce::Point<int> position);

    bool addCable (int fromModule, const juce::String& fromSocket,
                   int toModule, const juce::String& toSocket);
    void removeCable (int cableIndex);

    bool addParamCable (int fromModule, const juce::String& fromSocket,
                        int toModule, const juce::String& paramId, float depth);
    void removeParamCable (int index);
    void setParamCableDepth (int index, float depth);
    void setParamCableDepths (const std::vector<std::pair<int, float>>& depths);   // (7.6.0: many at once, one graph)
    void setParamCableBipolar (int index, bool bipolar);
    // whether a module's output runs 0..1 (SocketSpec::unipolar)
    bool outputIsUnipolar (int moduleId, const juce::String& socket) const;
    const std::vector<ParamCableInfo>& getParamCables() const { return paramCables; }

    std::vector<int> getModuleIds() const;
    ModuleInstance* getInstance (int instanceId) const;

    // (7.6.2) The lights in the cables (WireMeter.h): switched on by the patch area while it shows them.
    // wireTick: how many lights have been written so far (100 a second while sound is made)
    std::atomic<bool> wireLightsWanted { false };
    std::atomic<juce::int64> wireTick { 0 };
    // message thread: an output's lights, nullptr for one that makes no audio
    const aquanode::WireMeter* wireMeter (int moduleId, const juce::String& socket) const;

    static const juce::Array<int>& blockSizeChoices();   // 1, 2, 4 .. 512 (the Plugin Block Size)
    static void rebuildAllGraphs();                     // message thread: every Aquanode rebuilds
    // (6.9.11) for all patches, saved in the settings: no lining up at all
    // (off by default), and the patch's latency told to the host (on by default)
    static std::atomic<bool>& neverCompensate();
    static std::atomic<bool>& reportLatency();
    static int reportedLatency (int samples) { return reportLatency().load (std::memory_order_relaxed) ? samples : 0; }
    static juce::CriticalSection& liveProcessorsLock();
    static std::vector<AquanodeModularAudioProcessor*>& liveProcessors();
    const std::vector<CableInfo>& getCables() const { return cables; }

    bool exportPatchToZip (const juce::File& zipFile);
    // (7.6.3) in steps, for a patch with hours of sound in it: what is still being packed (any thread: longaudio::packed),
    // the patch as it will be written (nullptr: problem), and its file (any thread)
    std::vector<aquanode::SynthModule::HeldSound> soundsToPack() const;
    std::shared_ptr<aquanode::patchfiles::ZipWriter> packPatch (juce::String& problem);
    static bool writePacked (const aquanode::patchfiles::ZipWriter& zip, const juce::File& file, const std::function<bool (double)>& keepGoing);
    // how much room its sounds take in a patch (estimated where one is still being packed), the largest card first
    struct SoundUse
    {
        struct Card { juce::String name, typeId; juce::int64 bytes; };
        juce::int64 bytes { 0 };
        std::vector<Card> cards;
        juce::String tooMuch() const;      // what to say when it is more than a patch holds (1 GB), else empty
    };
    SoundUse soundUse() const;
    void addSounds (std::vector<aquanode::SynthModule::HeldSound>& all) const override;
    // (7.6.3) a patch's file that was opened (PatchFile.h). openInBackground: its long sounds first, then the patch; state: what
    // getStateInformation gives meanwhile, for the app's own session
    bool applyPatchFile (AquanodePatchFile& file, bool asState = false);
    void asSessionLeft (const juce::XmlElement& xml);
    void prepareSession();
    bool takePatch (const std::shared_ptr<AquanodePatchFile>& file, const juce::String& name);
    void openInBackground (std::shared_ptr<AquanodePatchFile> file, const juce::String& name, std::function<void (bool)> then, juce::MemoryBlock state = {});
    struct Opening { juce::String name; juce::MemoryBlock state; std::shared_ptr<std::atomic<double>> progress { std::make_shared<std::atomic<double>> (0.0) }; };
    std::shared_ptr<Opening> stillOpening;      // (message thread. Reset: given up)
    bool importPatchFromZip (const juce::File& zipFile);

    // Stream variants: used by the Android build to write to / read from a
    // document the user picked via the system file dialog (Storage Access
    // Framework). Same .zip container as the File versions -> fully compatible.
    bool exportPatchToStream (juce::OutputStream& out);
    bool importPatchFromStream (juce::InputStream& in, const juce::String& fileName = {});

    // Blank slate: Oscillator -> Polyphony Sum -> Audio Out; in Aquanode
    // Modular FX (AQUANODE_FX_BUILD=1, the only build switch) Audio In -> Audio Out.
    void initializePatch();

    // Clears the patch and lets a patch generator (src/Presets) build a new
    // one into it - the Preset Generation rows (Colorbass, FM, genres). The builder
    // returns the patch's display name, which becomes patchName.
    juce::String generatePatch (const std::function<juce::String (AquanodeModularAudioProcessor&)>& build);
    // set by a generator whose patch is a starting point to build on (DAW):
    // its sound sources keep today's balanced levels instead of the full
    // level generated sounds are designed with (generatePatch resets it)
    bool generatedKeepsTrims { false };

    // A short name for what is loaded ("DnB Bass 07", "Init"), shown in the
    // patch area. Never saved in a patch: an imported patch is called after
    // its file. Message thread only.
    juce::String patchName { "Init" };

    // Aquanode Modular inside itself: 0 for the app, 1 for one on a card in its
    // patch, 2 for one inside that, and so on to 4 - which hosts no further one:
    // five layers in all (6.2; three before). While a patch creates its
    // modules, creatingLevel() says whose they are, so a nested one knows how
    // deep it sits.
    static constexpr int kMaxNestingLevel = 4;
    int nestingLevel { 0 };
    static int& creatingLevel() { static thread_local int level = 0; return level; }
    bool mayHost (const juce::String& typeId) const { return typeId != "plugin.aquanode" || nestingLevel < kMaxNestingLevel; }

    // the top bar's BPM box: the patch's tempo wherever no host gives one
    // (the standalone app, Android); saved with the patch
    std::atomic<double> patchBpm { 120.0 };
    // a tempo asked for from inside while a host sets the tempo: handed on to that host if it is an
    // Aquanode patch (takeTempoRequest); a DAW's tempo stays the DAW's
    std::atomic<double> tempoRequest { 0.0 };
    double takeTempoRequest() override { return tempoRequest.exchange (0.0, std::memory_order_relaxed); }
    // what the last block ran at, and whether a host set it (the box then shows it)
    std::atomic<double> currentBpm { 120.0 };
    std::atomic<bool> hostGivesBpm { false };

    // On-screen keyboard (the bottom keyboard every build shows, toggled by
    // the Keys button). The editor attaches a MidiKeyboardComponent to this
    // state; processBlock merges its events into the incoming MIDI so clicks
    // and taps play exactly like host/keyboard notes. It also records the
    // incoming stream, so on-screen keys light up when a real controller plays.
    juce::MidiKeyboardState keyboardState;

    // MPE (the switch beside the module search, kept in the app's settings):
    // with it on, notes on MIDI channels 2..16 each bend, slide and press on
    // their own (MPE controllers; the on-screen keys, every finger its own
    // note), and MPE modules give each voice's Slide and pressure. Off: every
    // channel plays as before.
    std::atomic<bool> mpeEnabled { false };
    // MIDI the editor makes (the on-screen keys with MPE on): played at the
    // start of the next block. Message thread.
    void addUiMidi (const juce::MidiMessage& m)
    {
        const juce::SpinLock::ScopedLockType sl (uiMidiLock);
        uiMidi.addEvent (m, 0);
    }

    // The Sidebar / Keys panel toggles live here rather than in the editor, so
    // closing and reopening a plugin window keeps them as they were left.
    bool uiSidebarVisible { true };
    bool uiKeyboardVisible { true };
    int uiKeyboardHeight { 0 };            // on-screen keyboard height set by its handle (0 = automatic)
    int uiEditorWidth { 0 };               // desktop: the window's width (0 = not read from the settings yet)
    float uiKeyZoom { 0.0f };              // the on-screen keys' width zoom (0 = not read from the settings yet)
    int uiKeyPinch { -1 };                 // two fingers zoom the keys (1) or play (0); -1 = not read yet
    bool uiRegionSelect { false };         // the top bar's Region Select
    bool uiMoveOnly { false };             // the top bar's Move Only
    juce::StringArray uiExpandedHeaders;   // sidebar categories left open

    // set by generatePatch: the next editor to open zooms to fit the whole
    // patch (a generated patch never fits the window at 100 %)
    bool uiFitOnOpen { false };

    // Preset Generation's "With Mutation" toggle: every generated patch is
    // then mutated (Mutator, 50 %, five times). A session setting of the
    // editor, not part of the patch. Message thread only.
    bool generateWithMutation { false };

    // a setting that changes the wiring (a Reroute module's bus) moved: the
    // graph is put together again (message thread)
    void routingChanged() { rebuildGraph(); }

    // Play All / Stop All on a Piano Roll card (message thread): every Piano
    // Roll of the patch goes back to its start and plays - or stops there -
    // all on the same sample (the command reaches them in one audio block)
    void playAllPianoRolls (bool play);
    bool anyPianoRollPlaying() const;

    // Undo / Redo of the whole patch: 32 steps back and 32 forward, kept while the app runs (an exported patch is the patch
    // as it is now). An edit made after an undo drops the steps that could be redone - no branches. Message thread.
    // (7.6.3) Nothing is compared on a timer any more: whoever shows the patch says which card the mouse went down on
    // (historyTouch) and when an edit has ended (historyTick; commitHistory: even with the mouse down). true: a new step
    static constexpr int kHistorySteps = 32;
    void historyTick();
    bool commitHistory (bool evenWithMouseDown);
    void historyTouch (int instanceId);
    void historyTouchLast() { if (historyLast >= 0) historyTouch (historyLast); }
    bool historySettled() const;
    void startHistoryAfresh();
    bool canUndoPatch() const { return ! undoSteps.empty(); }
    bool canRedoPatch() const { return ! redoSteps.empty(); }
    bool undoPatch();
    bool redoPatch();
    // the cards the last undo / redo made new (or took away), and those it only turned knobs on
    struct HistoryChange { std::set<int> anew, turned; };
    HistoryChange historyChanged;

    // the Mutator's amount (0..1; 25 % to start), used by its Mutate and by
    // every card's own Randomize. UI state, not saved.
    float mutationAmount { 0.25f };

    // Each card's Randomize / Undo pair (in its top row): the knob values a
    // card had before its last Randomize, until Undo puts them back. A card
    // with an entry here can only Undo; one without can only Randomize, so
    // every change stays one step that can be taken back. UI state, not
    // saved; dropped with the module and on every new patch.
    std::map<int, std::map<juce::String, float>> moduleRandomUndo;

private:
    // Audio Out's Soft Clip, on the sum of every Audio Out (audio thread)
    AudioOutModule::Clipper outputClipper;

    // Play All / Stop All: a count that goes up with every press, and what it
    // asked for (read once per block into HostTransport)
    std::atomic<juce::uint32> rollCommandSerial { 0 };

    // (ProcessorHistory.cpp)
    struct CardState;
    struct HistoryStep
    {
        std::vector<std::pair<int, std::shared_ptr<const CardState>>> cards;      // a card that did not change is the same object in both steps
        std::vector<CableInfo> cables;
        std::vector<ParamCableInfo> paramCables;
        juce::String name;
        bool keepLoopsChoice { true }, keepLoops { true };
    };
    std::map<int, std::set<juce::String>> knobsPlayed() const;
    std::shared_ptr<const CardState> captureCard (const ModuleInstance&, const std::shared_ptr<const CardState>& before, bool whole,
                                                  const std::set<juce::String>* played, bool& edited) const;
    HistoryStep captureStep (bool& edited);
    void replaceInHistory (const std::shared_ptr<const CardState>& was, const std::shared_ptr<const CardState>& now);
    void trimHistory();
    std::shared_ptr<ModuleInstance> makeCard (int id, const CardState&);
    void giveState (ModuleInstance&, const CardState&, bool custom, bool sound);
    bool putBack (ModuleInstance&, const CardState& now, const CardState& then, const std::set<juce::String>* played, bool& anew);
    void restoreStep (const HistoryStep& now, HistoryStep& then, bool allAnew);
    bool stepTo (std::vector<HistoryStep>& from, std::vector<HistoryStep>& back);
    std::vector<HistoryStep> undoSteps, redoSteps;
    HistoryStep currentStep;
    bool historyStarted { false };
    std::set<int> historyTouched;                   // the cards the mouse was on since the last look
    std::map<int, juce::uint64> historySeen;        // which card each number was then
    int historyLast { -1 };
    std::set<int> historyCalm;                      // the cards the last undo put back, and until when they may settle
    juce::uint32 historyCalmUntil { 0 };
    std::atomic<bool> rollCommandPlay { false };
    bool hostWasPlaying { false };   // (7.5.3, audio thread) the DAW's transport last block: its Play / Stop act as Play All / Stop All
    void attachModuleHooks (ModuleInstance& inst);   // a new instance's links back to the patch

    //=== compiled process graph (published to the audio thread) ==============
    enum class EdgeConversion { Direct, AudioToMod, ModToAudio, ModToMod };

    struct CompiledEdge
    {
        int srcNode { 0 };          // index into ProcessGraph::nodes (topological order)
        int srcSock { 0 };
        int dstSock { 0 };
        bool feedback { false };    // DFS back-edge -> read previous sample's value
        EdgeConversion conversion { EdgeConversion::Direct };
        // audio into audio from a module with an output trim (makeOutputTrim):
        // the signal is heard at the trimmed level, while the same output into
        // a modulation input (FM In) or onto a knob keeps its full range
        const aquanode::SynthModule* trimSrc { nullptr };
        // latency compensation (6.7.12): its delay line in ProcessGraph::delays (-1 none)
        int delayIndex { -1 };
        // a feedback cable from audio into audio: its guard in ProcessGraph::loops (-1 none)
        int loopIndex { -1 };
    };

    struct CompiledParamEdge
    {
        int srcNode { 0 };
        int srcSock { 0 };
        int paramIdx { 0 };
        float scale { 0.0f };       // depth * (param max - min)
        bool feedback { false };

        // absolute cables (Curve CV): the source's 0..1 is the knob's whole
        // range, blended with the knob's own setting by |depth|
        bool absolute { false };
        float depth { 0.0f };
        float minValue { 0.0f }, maxValue { 1.0f };
        const aquanode::SynthModule* absoluteSource { nullptr };   // asked whether it drives yet

        // the cable's Bipolar switch against how its source runs: the
        // source's value x becomes x * polMul + polAdd (2x - 1 centres a 0..1
        // source, x / 2 + 1/2 lifts a -1..1 one; otherwise as it is)
        float polMul { 1.0f }, polAdd { 0.0f };
        int delayIndex { -1 };      // latency compensation (6.7.12), as CompiledEdge
    };

    // a MIDI note driver (Arp, Always Midi, Piano Roll) whose notes reach
    // something; ticked once per sample so it can emit notes on its own clock
    struct MidiDriverRef
    {
        int instanceId { -1 };
        aquanode::SynthModule* dsp { nullptr };
    };

    // How one node takes part in MIDI routing, frozen into the compiled graph
    // so the audio thread never reads the instances' routing fields while the
    // message thread is rebuilding them.
    struct NodeMidiRouting
    {
        std::vector<int> sources;       // instance ids patched into its Midi In
        bool replaces { false };        // a source that takes the played keys away
        bool gated { false };           // silent on voices it got no note-on for
        bool hitsInGlobalLane { false };// global-lane drum: notes arrive as hits
        bool raw { false };             // wants the MIDI itself (hosted plugin)
        bool followsChain { false };    // no Midi In, in a chain played only by streams:
                                        // hears those (in sources), not the keys

        bool listensTo (int id) const
        {
            return std::find (sources.begin(), sources.end(), id) != sources.end();
        }
    };

    // One MIDI stream: everything a module with a Midi Out sends on. Its notes
    // start voices on the sound-making modules listening to it directly
    // (hasConsumers), and are handed to every MIDI processor listening to it,
    // which in turn send on streams of their own.
    struct MidiStream
    {
        int sourceId { -1 };
        bool hasConsumers { false };
        std::vector<int> processors;    // node indices of listening MIDI processors
        std::vector<int> rawListeners;  // node indices of raw-MIDI modules listening
        std::vector<int> keyListeners;  // (7.5.1) node indices whose Key Track Midi In hears it
    };

    struct ProcessGraph
    {
        std::vector<std::shared_ptr<ModuleInstance>> nodes;      // topological order
        std::vector<NodeMidiRouting> midi;                       // per node
        std::vector<MidiStream> streams;
        std::vector<int> keyboardProcessors;    // processors fed by the played keys (empty Midi In)
        std::vector<int> rawNodes;              // every raw-MIDI module (hosted plugins)
        std::vector<int> keyboardRawNodes;      // raw-MIDI modules hearing the played keys
        std::vector<char> rawTakesMpe;          // per node: a raw-MIDI module that plays MPE (typeAcceptsMpe)
        // tempo per lane (6.9.10), per node: what feeds its Tempo In (-1: nothing),
        // and whether its Tempo Out (a Tempo module's) is patched somewhere
        std::vector<int> tempoInNode, tempoInSock;
        std::vector<char> tempoOutPatched;
        std::vector<int> tempoSource;    // per node: the Tempo (node) it follows, -1 the patch's BPM
        std::vector<int> tempoOutSock;   // per node: its Tempo Out (a Tempo module), -1 none

        const MidiStream* findStream (int sourceId) const
        {
            for (const auto& st : streams)
                if (st.sourceId == sourceId)
                    return &st;
            return nullptr;
        }

        // does this source start voices on anything that makes sound?
        bool feeds (int sourceId) const
        {
            const auto* st = findStream (sourceId);
            return st != nullptr && st->hasConsumers;
        }

        // per node, frozen at compile time: does a feedback cable read its previous
        // sample (only then is its output kept a sample), does it take the host's
        // input, does it give the host's output
        std::vector<char> feedbackSource, hostIn, hostOut;

        // (7.6.0, Nordic) per node: where a ring that is worked out by halves ends (one past
        // its last node), at its first node; 0 for all others (KeylessModule.h). Its nodes follow each other
        std::vector<int> ringEnd;
        std::vector<aquanode::KeylessModule*> ringNodes;
        // ... and per node: the module, where its knobs are read every few samples only (nullptr: every sample),
        // and how many of its outputs have to be looked at, of its inputs to be cleared (in a voice)
        std::vector<const aquanode::KeylessModule*> thrifty;
        std::vector<int> numLooked, numCleared;

        // Chunks: modules that know how (Nordic's) are run up to kChunk samples at a time, one module after the
        // other; everything that has to go sample by sample - loops, all other modules - stays together in pieces
        // of the order that do so. flows: what each node puts out in a chunk, [(voice * numOut + socket) * 2 * kChunk + 2 * sample]
        static constexpr int kChunk = 16, kMaxStreams = 40;
        struct Piece { int first { 0 }, end { 0 }; bool chunk { false }; std::vector<int> loads, stores; };
        bool chunky { false };
        std::vector<Piece> pieces;
        std::vector<aquanode::KeylessModule*> chunked;
        mutable std::vector<std::vector<float>> flows;
        // ... and who may rest while all it plays into is shut: its listeners, the ones behind each such door
        struct Listener { int node, socket; };
        std::vector<std::vector<Listener>> listeners;
        std::vector<std::vector<int>> behind;
        std::vector<char> canRest;
        mutable std::vector<juce::uint32> resting;              // bit: a voice (bit 0: the global lane)
        mutable std::vector<signed char> deaf;                  // [node * kMaxVoices + voice]: the socket it does not hear now

        std::vector<MidiDriverRef> midiDrivers;
        std::vector<const aquanode::SynthModule*> voiceHolders;   // canHoldVoicesOpen() modules
        // CPU / RAM modules: each with the nodes its chain is made of (all that
        // feeds it, by audio, knob or MIDI cables, back to the start)
        struct CpuMeterRef { int node { -1 }; aquanode::SynthModule* dsp { nullptr }; std::vector<int> upstream; bool connected { false }; };
        std::vector<CpuMeterRef> cpuMeters;
        std::vector<std::vector<CompiledEdge>> incoming;         // per node
        std::vector<std::vector<CompiledParamEdge>> incomingParams;
        // (7.6.1) the Inertia module with Modulated Knobs: each knob cable's lag, per node
        // [cable * (kMaxVoices + 1) + voice + 1]; empty without one. Audio thread only, hence mutable
        mutable std::vector<std::vector<aquanode::inertia::CableLag>> cableLags;
        juce::uint64 serial { 0 };

        // Latency compensation (6.7.12). Where cables meet at a module that lines
        // its inputs up (every module with the Patch menu's Latency Compensation
        // on; always inside Fruit DAW and in a Fruit Arranger's lanes), each one
        // but the latest waits in a delay line for the slowest: audio and control
        // signals, and the knob cables onto a module with audio coming in. Several
        // Audio Outs are lined up the same way. The delays follow the modules'
        // latency every block (audio thread only, hence mutable).
        struct EdgeDelay
        {
            std::vector<aquanode::StereoFrame> buf;
            int mask { 0 }, write { 0 }, delay { 0 };
            int srcNode { -1 }, dstNode { -1 };   // dstNode -1: an Audio Out lined up with the others
        };
        mutable std::vector<EdgeDelay> delays;
        std::vector<int> hostOutDelay;            // per node: its EdgeDelay as an Audio Out (-1 none)

        // (7.6.2) the outputs with an audio cable in them, for the lights in the cables (WireMeter.h)
        struct WireTap { int node { 0 }, socket { 0 }; aquanode::WireMeter* meter { nullptr }; };
        std::vector<WireTap> wireTaps;

        // the feedback cables' guards (SignalGuard.h); audio thread only, hence mutable
        mutable std::vector<aquanode::guard::LoopGuard> loops;
    };

    void rebuildGraph();
    void purgeRetired();

    // The standalone app (and Android), 6.7.3: the device input (the
    // microphone) is open only while the patch has an Audio In module; JUCE's
    // own mute and yellow bar are never used. Opening / closing restarts the
    // device and prepareToPlay then keeps the patch (StandaloneInput.cpp).
    // Message thread; only the app's own top-level processor acts on it.
    void updateStandaloneInputMute (bool patchHasAudioIn);
public:
    void refreshStandaloneInputMute()
    {
        bool has = false;
        for (const auto& inst : instances)
            has = has || (inst->dsp != nullptr && inst->dsp->wantsHostInput());
        updateStandaloneInputMute (has);
    }
private:
    // (7.6.2) the lights in the cables (audio thread): samples until the next light is written
    double wireLeft { 0.0 };
    juce::uint32 wireClock { 0 };

    // (7.6.1) the Inertia module (audio thread): the knobs under way
    aquanode::inertia::Glider glider;
    bool inertiaWasOn { false };
    juce::uint64 inertiaGraph { 0 };
    juce::int64 inertiaClock { 0 };

    // CPU / RAM module (audio thread): which samples are timed, the whole block's share
    // one module at a time is timed on every sample for a window of 0.1 s (longer
    // than any FFT hop), then the next: steady figures, two clock reads a sample
    int meterNode { 0 }, meterWindowLeft { 0 }, meterWindowLen { 0 };
    double meterWindowNs { 0.0 };
    float meterGlobalShare { 0.0f };
    // the patch's delay, reported to the host so a DAW lines the track up: the
    // longest chain of late modules (FFTs, hosted plugins and their own
    // latency) to an Audio Out, plus Soft Clip's 31 samples while it is on.
    // The audio thread works it out every block (a knob or a freshly loaded
    // plugin changes it without a new graph); the watch tells the host.
    std::atomic<int> patchLatency { 0 };
    struct LatencyWatch : juce::Timer
    {
        explicit LatencyWatch (AquanodeModularAudioProcessor& p) : owner (p) { startTimerHz (5); }
        ~LatencyWatch() override { stopTimer(); }
        void timerCallback() override
        {
            const int wanted = reportedLatency (owner.patchLatency.load (std::memory_order_relaxed));
            if (owner.getLatencySamples() != wanted)
                owner.setLatencySamples (wanted);
            if (owner.compensationShort.exchange (false))
                owner.rebuildGraph();     // (longer delay lines)
        }
        AquanodeModularAudioProcessor& owner;
    };
    std::unique_ptr<LatencyWatch> latencyWatch;
    std::vector<int> latencyScratch;       // audio thread
    std::vector<int> latencyInScratch;     // audio thread: when the latest input arrives (6.7.12)
    // latency compensation (6.7.12): the Patch menu's switch (saved with the
    // patch), Fruit DAW's own engine (always), and a delay line that ran out of
    // room (a module's latency grew past it: the watch rebuilds the graph)
    std::atomic<bool> latencyCompensation { false };
    std::atomic<bool> samplesAsPaths { false };
    std::atomic<bool> keepLoopsAudible { true };
    bool keepLoopsChoice { true };                // as last clicked: what a patch that does not say plays with (message thread)
    std::atomic<bool> strikeHeldKeys { false };   // the cards were built anew: the keys still held sound again
    juce::uint8 heldKeys[16][128] {};             // audio thread only: the keys down, by channel: their velocity, 0 up
    void noteHeldKey (const juce::MidiMessage& m) noexcept
    {
        if (m.isNoteOnOrOff())
            heldKeys[m.getChannel() - 1][m.getNoteNumber()] = m.isNoteOn() ? m.getVelocity() : (juce::uint8) 0;
        else if (m.isAllNotesOff() || m.isAllSoundOff())
            std::memset (heldKeys, 0, sizeof (heldKeys));
    }
    std::atomic<bool> loopBrokeSomething { false };   // seen while it was off
    bool wasGuarding { true };                    // audio thread only
    std::atomic<juce::uint32> editSerial { 0 };   // (noteEdit)
    juce::uint32 editSeen { 0 };                  // audio thread only
    long long guardClock { 0 };                   // audio thread only: samples played with the guard on
    bool alwaysCompensate { false };
    std::atomic<bool> compensationShort { false };
    void clearPatch();
    static void initInstanceBuffers (ModuleInstance& inst);

    //=== global voice manager (audio thread only; whole-patch voices)
    struct VoiceState
    {
        int note { -1 };            // the pitch this voice sounds
        int midiSource { -1 };      // the stream that started it, -1 = the played keys
        bool active { false };
        bool held { false };
        double countdown { 0.0 };       // seconds of tail left after note-off
        juce::uint64 order { 0 };
    };

    // MIDI routing (audio thread). A note event travels from its source
    // through every processor chain it is patched into; wherever it meets
    // sound-making modules it starts or releases a voice.
    static constexpr int kMaxMidiChainDepth = 16;
    void keyboardEvent (const ProcessGraph& graph, const aquanode::MidiDriverEvent& e);
    void handleControlMessage (const ProcessGraph& graph, const juce::MidiMessage& msg);

    // non-note MIDI (bend, wheels, CCs, sustain), audio thread only
    aquanode::MidiControlState midiState;

    // MPE: which channel each voice's note came on (0: none), and each
    // member channel's latest bend / Slide / pressure (sent before or after
    // its note-on). Audio thread.
    int mpeChannelOfVoice[aquanode::kMaxVoices] {};
    // MPE notes from a module (the MPE Piano Roll) to raw-MIDI modules: the member channel each plays on
    struct MpeOutChannel { int source { -1 }, note { -1 }, channel { 0 }; juce::uint32 age { 0 }; };
    std::array<MpeOutChannel, 15> mpeOutChannels {};
    juce::uint32 mpeOutNext { 0 };
    float mpeChanBend[17] {}, mpeChanSlide[17] {}, mpeChanPressure[17] {};
    bool mpeChanSlideSet[17] {};   // (6.9.12) a CC 74 came on the channel
    // (6.9.10) the on-screen keys' own messages this block (their per-finger
    // pressure, bend and slide), so MIDI Learn learns real controllers only
    std::vector<juce::MidiMessage> screenMidi;   // audio thread (reserved)
    bool screenMidiNow { false };
    int mpeChanNote[17] { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };   // the key held on a member channel (6.9.10)
    void keyboardExpression (const ProcessGraph& graph, int channel);
    void mpeMessage (const ProcessGraph& graph, const juce::MidiMessage& msg);
    juce::SpinLock uiMidiLock;
    juce::MidiBuffer uiMidi;   // MIDI from the editor (the MPE keyboard), merged in at the next block
    bool sustainedKeys[128] {};     // released while the pedal was down
    void emitMidi (const ProcessGraph& graph, int sourceId, const aquanode::MidiDriverEvent& e, int depth);
    void feedProcessor (const ProcessGraph& graph, int nodeIndex, const aquanode::MidiDriverEvent& e, int depth);

    void refreshActiveVoices();
    void startVoice (const ProcessGraph& graph, int note, int midiSource, float velocity01);
    void releaseVoices (const std::vector<std::shared_ptr<ModuleInstance>>& nodes, int midiSource, int note);
    void engineAllNotesOff (const ProcessGraph& graph);
    void deactivateVoice (const std::vector<std::shared_ptr<ModuleInstance>>& nodes, int v);
    double computeVoiceTail (const std::vector<std::shared_ptr<ModuleInstance>>& nodes) const;

    VoiceState voiceStates[aquanode::kMaxVoices];
    juce::uint64 voiceOrderCounter { 0 };
    int activeVoiceList[aquanode::kMaxVoices] {};
    int numActiveVoices { 0 };

    std::unique_ptr<juce::XmlElement> buildPatchXml (bool embedSamplesAsBase64,
                                                     aquanode::patchfiles::ZipWriter* zipBuilder);
    // patchFiles: a file of the patch (samples/...) by its path in it - from
    // the .aqua, or beside a patch.xml opened on its own; nullptr for a state
    // that keeps everything inside it
    void applyPatchXml (const juce::XmlElement& xml,
                        const std::function<bool (const juce::String& path, juce::MemoryBlock& bytes)>& patchFiles);

    static bool writeSampleAsWav (const juce::AudioBuffer<float>& buffer, double rate, juce::MemoryBlock& dest,
                                  juce::String* formatName = nullptr);
    static std::shared_ptr<juce::AudioBuffer<float>> readWavFromMemory (const void* data, size_t size, double& rate);

    //=== state ================================================================
    std::vector<std::shared_ptr<ModuleInstance>> instances;      // message thread owns
    std::vector<CableInfo> cables;
    std::vector<ParamCableInfo> paramCables;

    // 24 host-automatable modulation slots (12 up to 6.2: the new ones come after,
    // so a host's automation of the first twelve stays where it was), claimed by DAW Mod modules
    std::array<juce::AudioParameterFloat*, 24> dawModParams { };
    std::array<float, 24> dawModSnapshot { };   // audio thread: one read per block
    juce::uint64 audioLastGraphSerial { 0 };   // audio thread only: param-mod zeroing on graph swap
    int nextInstanceId { 1 };

    juce::SpinLock graphLock;
    std::shared_ptr<const ProcessGraph> renderGraph;             // audio thread copies under lock
    juce::uint64 graphSerial { 0 };
    std::atomic<juce::uint64> audioAdoptedSerial { 0 };

    // retired objects kept alive until the audio thread has adopted a newer graph
    std::vector<std::pair<juce::uint64, std::shared_ptr<void>>> graveyard;

    juce::AudioBuffer<float> inputScratch;
    double currentSampleRate { 44100.0 };
    bool isPrepared { false };
    std::atomic<bool> resetAllPending { false };   // set on module delete / lane change -> audio thread wipes all voice/DSP state
    std::map<int, bool> lastResolvedLanes;         // instance id -> perVoice, for lane-change detection

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AquanodeModularAudioProcessor)
};
