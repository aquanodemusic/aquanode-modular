// The processor, part 6: saving and loading - the patch as XML, the session state,
// export and import, and the migration of patches made by older versions.
#include "../Plugins/Nordic/NordicPatch.h"
#include "PluginProcessor.h"
#include "../Editor/PluginEditor.h"
#include "../Modules/Core/ModuleRegistry.h"
#include "../Modules/Utilities/MIDI/DiscardMidiModule.h"
#include "../Modules/Utilities/Control/DawModModule.h"
#include "../Modules/Utilities/MIDI/PianoRollModule.h"
#include "PatchStateFiles.h"
#include "PatchFile.h"
#include "../Modules/Shared/LongAudio.h"

#include "../Plugins/Host/HostedPlugin.h"
#include "../Plugins/Host/BorrowedAudio.h"
#include <algorithm>
#include <set>
#include <tuple>
#include "../Modules/Shared/SampleBits.h"
#if ! (JUCE_WINDOWS || JUCE_WASM)
 #include <unistd.h>
#endif

using namespace aquanode;

//==============================================================================
// serialization
//==============================================================================
// Samples ride along in the patch as 16-bit FLAC, about half a WAV's size,
// which matters now that the Sampler takes long files - or, with Patch > Save
// Samples at 24 Bits on, as 24-bit FLAC (SampleBits.h). WAV remains the fallback (a sample rate FLAC
// does not take) and is still read from older patches.
bool AquanodeModularAudioProcessor::writeSampleAsWav (const juce::AudioBuffer<float>& buffer,
                                                      double rate, juce::MemoryBlock& dest,
                                                      juce::String* formatName)
{
    const int bits = aquanode::storedBits (buffer);   // (Patch > Save Samples at 24 Bits)
    auto writeWith = [&] (juce::AudioFormat& format, const char* name)
    {
        dest.reset();
        auto* stream = new juce::MemoryOutputStream (dest, false);
        std::unique_ptr<juce::AudioFormatWriter> writer (
            format.createWriterFor (stream, rate, (unsigned int) buffer.getNumChannels(), bits, {}, 0));

        if (writer == nullptr)
        {
            delete stream;   // writer would have taken ownership on success
            return false;
        }

        if (! aquanode::writeStored (*writer, buffer, bits)) return false;
        writer.reset();      // flushes into dest
        if (dest.getSize() == 0)
            return false;
        if (formatName != nullptr)
            *formatName = name;
        return true;
    };

    juce::FlacAudioFormat flac;
    if (writeWith (flac, "flac"))
        return true;
    juce::WavAudioFormat wav;
    return writeWith (wav, "wav");
}

// A choice that was renamed: a patch saved with its old name keeps it.
// (Patches store a combo's choice by name.)
//==============================================================================
// Module types that were replaced by another one load as that one, so an old
// patch never brings back a module the sidebar no longer offers:
//   Felt / Mid / Hard Piano  -> Piano with Model Felt / Mid / Hard (the same
//                               sound, sample for sample - piano_test)
//   NoteAdder - Chord        -> NoteAdder - Manual / Scale / Per Note Chord,
//                               after its Mode (the same knobs and custom chords)
//   Resonator (Mode A / B)   -> Resonator on the Crisp engine (its ancestor)
// (Resonate and Resonator keep their type ids: the modules behind them were
// rebuilt on the Resonate plugin's own engines, with the same knobs.)
struct ModuleMigration
{
    juce::String type;
    std::vector<std::pair<juce::String, float>> set;   // knobs set after the patch's own
    std::vector<std::pair<juce::String, juce::String>> renamed = {};   // a knob's old id -> its id now (its cables follow)
};

// (7.1.5, DrumPadModules.cpp) the Tabla Kit's bols and where a 7.1.4 single stroke lies by Character
namespace aquanode::drumpads
{
    juce::StringArray tablaSoundNames();
    bool tablaStrokeToCharacter (const juce::String& strokeName, int& soundIndex, float& characterPercent);
}

static ModuleMigration migrateModuleType (const juce::String& typeId, const juce::XmlElement& moduleXml)
{
    if (typeId == "osc.feltpiano") return { "osc.piano", { { "model", 0.0f } } };

    if (typeId == "fx.spectrallock") return { "fx.sineretuner", {} };   // (7.3: renamed)

    // the plugin renamed in 7.3: its cards keep everything under the new type
    if (typeId.startsWith ("plugin.aquamassif"))
        return { "plugin.aquatique" + typeId.substring (17), {} };

    // 7.1.5: the Tabla Kit's single strokes ("Ghe Open 10") left its Sound menu: such a pad plays the
    // same stroke as its bol, Pick Stepped, Character on that stroke
    if (typeId == "osc.tablakit")
    {
        ModuleMigration mm { typeId, {} };
        const auto names = aquanode::drumpads::tablaSoundNames();
        for (auto* pe : moduleXml.getChildWithTagNameIterator ("Param"))
        {
            const auto id = pe->getStringAttribute ("id");
            if (! id.startsWithChar ('p') || ! id.endsWith ("snd")) continue;
            const auto text = pe->getStringAttribute ("value");
            if (names.contains (text) || text.containsOnly ("0123456789.-")) continue;
            int snd = 0; float chr = 50.0f;
            if (! aquanode::drumpads::tablaStrokeToCharacter (text, snd, chr)) continue;
            const auto pad = id.dropLastCharacters (3);
            mm.set.push_back ({ id, (float) snd });
            mm.set.push_back ({ pad + "pick", 1.0f });
            mm.set.push_back ({ pad + "chr", chr });
        }
        return mm;
    }

    // 5.19: Dual VCO and Dual VCO Analog are one card. The old Dual VCO plays
    // on its Oscillators engine (its knobs renamed), and an older Dual VCO
    // Analog patch's preset number moves up one, past the new Init
    // 5.19.2: the EQ Curve Viewer is the Periodogram (its settings carried over)
    if (typeId == "util.eqcurve")
    {
        juce::String range = "96 dB", speed = "Medium", peak = "On", fft = "4096", reassign = "Off";
        for (auto* pe : moduleXml.getChildWithTagNameIterator ("Param"))
        {
            const auto id = pe->getStringAttribute ("id"), v = pe->getStringAttribute ("value");
            if (id == "range") range = v;
            else if (id == "speed") speed = v;
            else if (id == "peak") peak = v;
            else if (id == "fft") fft = v;
            else if (id == "reassign") reassign = v;
        }
        const float speedIndex = speed == "Fast" ? 1.0f : speed == "Slow" ? 3.0f : 2.0f;
        const int size = fft.getIntValue();
        const float fftIndex = size >= 8192 ? 3.0f : size >= 4096 ? 2.0f : size >= 2048 ? 1.0f : 0.0f;
        return { "util.spectrumcompare",
                 { { "view", 3.0f }, { "delta", 0.0f }, { "range", juce::jlimit (24.0f, 140.0f, (float) range.getIntValue()) },
                   { "top", 6.0f }, { "speed", speedIndex }, { "hold", peak == "On" ? 1.0f : 0.0f },
                   { "fft", fftIndex }, { "precision", reassign == "On" ? 1.0f : 0.0f } },
                 { { "range", "_eqRange" }, { "speed", "_eqSpeed" }, { "peak", "_eqPeak" }, { "fft", "_eqFft" }, { "reassign", "_eqReassign" } } };
    }

    // 6.9.19: the SVF Filter's Filter Mode is its Type knob (Lowpass 0, Bandpass 50, Highpass 100 %)
    if (typeId == "filter.svf")
    {
        bool hasMorph = false;
        float morph = 0.0f;
        for (auto* pe : moduleXml.getChildWithTagNameIterator ("Param"))
        {
            const auto id = pe->getStringAttribute ("id"), v = pe->getStringAttribute ("value");
            if (id == "morph") hasMorph = true;
            if (id == "mode") morph = v == "Bandpass" || v == "1" ? 50.0f : v == "Highpass" || v == "2" ? 100.0f : 0.0f;
        }
        if (! hasMorph) return { typeId, { { "morph", morph } } };
    }

    // 5.19.3: the Spectrogram's old Shift limit (bins) is Accuracy (%, higher is stricter)
    if (typeId == "util.spectrogram")
    {
        bool hasAccuracy = false, hasShift = false;
        float shift = 1.0f;
        for (auto* pe : moduleXml.getChildWithTagNameIterator ("Param"))
        {
            const auto id = pe->getStringAttribute ("id");
            if (id == "accuracy") hasAccuracy = true;
            if (id == "maxShift") { hasShift = true; shift = (float) pe->getStringAttribute ("value").getDoubleValue(); }
        }
        if (hasShift && ! hasAccuracy)
        {
            shift = juce::jlimit (0.1f, 4.0f, shift);
            const float a = shift >= 1.0f ? 0.5f * (1.0f - std::log (shift) / std::log (4.0f))
                                          : 0.5f * (1.0f - std::log10 (shift));
            return { typeId, { { "accuracy", std::round (a * 1000.0f) * 0.1f } } };
        }
    }

    if (typeId == "osc.dualvco")
        return { "osc.dualvcoanalog", { { "engine", 1.0f }, { "preset", -1.0f } },
                 { { "wave1", "oWave1" }, { "pw1", "oPw1" }, { "scale1", "oScale1" }, { "wave2", "oWave2" },
                   { "pitch2", "oPitch2" }, { "scale2", "oScale2" }, { "fine", "oFine" }, { "level1", "oLevel1" },
                   { "level2", "oLevel2" }, { "analog", "oAnalog" }, { "pitchMod", "oPitchMod" }, { "glide", "oGlide" } } };
    if (typeId == "osc.dualvcoanalog")
    {
        bool hasEngine = false;
        float preset = 0.0f;
        bool hasPreset = false;
        for (auto* pe : moduleXml.getChildWithTagNameIterator ("Param"))
        {
            const auto id = pe->getStringAttribute ("id");
            if (id == "engine") hasEngine = true;
            if (id == "preset") { preset = (float) pe->getStringAttribute ("value").getDoubleValue(); hasPreset = true; }
        }
        if (! hasEngine)
            return { typeId, { { "engine", 0.0f }, { "preset", hasPreset && preset >= 0.0f ? preset + 1.0f : (hasPreset ? preset : 1.0f) } } };
    }
    // 6.9.10: Midi Add and Graphic Midi Add are one card, MIDI Add (the Graphic
    // one's type): the old Midi Add's four Notes as they were, the other three off
    if (typeId == "util.midiadd")
        return { "util.graphicmidiadd", { { "note5", 0.0f }, { "note6", 0.0f }, { "note7", 0.0f }, { "visuals", 0.0f } } };
    if (typeId == "osc.midpiano")  return { "osc.piano", { { "model", 1.0f } } };
    if (typeId == "osc.hardpiano") return { "osc.piano", { { "model", 2.0f } } };

    // the earlier Resonator (Mode A / B, a comb with an LFO) was the Crisp
    // engine's ancestor: its patches play on that engine of the new one
    if (typeId == "fx.resonate")
        for (auto* pe : moduleXml.getChildWithTagNameIterator ("Param"))
            if (pe->getStringAttribute ("id") == "mode")
            {
                const auto v = pe->getStringAttribute ("value");
                if (v == "A" || v == "B")
                    return { typeId, { { "engine", 2.0f } } };
            }

    // 7.6.1: Tracid, an engine of the 303 at first, is one of the Lemus engine's units
    if (typeId == "osc.acid303")
        for (auto* pe : moduleXml.getChildWithTagNameIterator ("Param"))
            if (pe->getStringAttribute ("id") == "engine" && pe->getStringAttribute ("value") == "Tracid")
                return { typeId, { { "engine", 1.0f }, { "unit", 3.0f } } };

    if (typeId == "plugin.noteadder.chord")
    {
        juce::String mode;
        for (auto* pe : moduleXml.getChildWithTagNameIterator ("Param"))
            if (pe->getStringAttribute ("id") == "mode")
                mode = pe->getStringAttribute ("value");
        const bool numeric = mode.containsOnly ("0123456789.");
        const int m = numeric ? (int) mode.getFloatValue() : (mode == "Scale" ? 1 : mode == "Per Note" ? 2 : 0);
        return { m == 1 ? "plugin.noteadder.scale" : m == 2 ? "plugin.noteadder.pernote" : "plugin.noteadder.manual", {} };
    }
    return { typeId, {} };
}

static int renamedChoice (const juce::String& typeId, const juce::String& paramId, const juce::String& text)
{
    struct Renamed { const char* type; const char* param; const char* old; int index; };
    static const Renamed renamed[] = {
        { "osc.acid303", "engine", "303", 0 },    // the 303's engines, 7.6.1: Original
        { "osc.grand", "mode", "Mode A", 0 },     // Grand's voicings, 6.5: Clear
        { "osc.grand", "mode", "Mode B", 1 },     //                          Felt
        { "fx.resonate", "mode", "A", 0 },        // the earlier Resonator's modes, 6.6: Full
        { "fx.resonate", "mode", "B", 1 },        //                                     Odd
        { "osc.spectralresynth", "reassign", "Off", 0 },   // Spectral Resynthesis 5.6: Reassign Off / On,
        { "osc.spectralresynth", "reassign", "On", 1 },    // since 5.7 the Engine: Bins / Partials
        // Spectrum Compare became the Periodogram (5.19.2): its views named by colour,
        // Precision a Reassign switch, Hold an Envelope (Off / Slow / Hold)
        { "util.spectrumcompare", "view", "1 + 2 + Delta", 0 },
        { "util.spectrumcompare", "view", "1 + 2", 1 },
        { "util.spectrumcompare", "view", "Delta Only", 2 },
        { "util.spectrumcompare", "view", "1 Only", 3 },
        { "util.spectrumcompare", "view", "2 Only", 4 },
        { "util.spectrumcompare", "precision", "FFT", 0 },
        { "util.spectrumcompare", "precision", "Reassigned", 1 },
        { "util.spectrumcompare", "hold", "On", 2 },
        { "util.spectrogram", "window", "Blackman-Harris", 1 },   // 5.19.3: a narrower list, "Blackman"
    };
    for (const auto& r : renamed)
        if (typeId == r.type && paramId == r.param && text == r.old)
            return r.index;
    // 7.3: the second engine of AlphaBeta, AlphaBeta FX and Aqua Vibrio is called Classic
    if (text == "Original" && (typeId.startsWith ("plugin.alphabeta") || typeId.startsWith ("plugin.aquavibrio")))
        return 1;
    return -1;
}

std::shared_ptr<juce::AudioBuffer<float>> AquanodeModularAudioProcessor::readWavFromMemory (
    const void* data, size_t size, double& rate)
{
    // FLAC (current patches), WAV (older ones), or (7.6.3) whatever file the sound came from
    longaudio::How how;
    how.pack = false;
    auto sound = longaudio::readSound (std::make_unique<juce::MemoryInputStream> (data, size, false), how);
    if (sound.audio == nullptr) return nullptr;
    if (longaudio::isLong (*sound.audio)) longaudio::packLater (*sound.audio, sound.rate);
    rate = sound.rate;
    return sound.audio;
}

//==============================================================================
// (7.6.3) The app's own session (what it opens with again) keeps long sounds as files in the app's folder: a settings
// file is no place for an hour of music. A file goes once neither the session saved last nor the one before it has it.
#if ! JUCE_WASM
// (7.6.4) Android's session is written as the app goes to the back, where nothing may wait: there every sound of more than
// a second is a file in that folder, made on a thread while the app is in use (StandaloneInput.cpp)
namespace aquanode::leftopen
{
    bool& soundsApart()
    {
       #if JUCE_ANDROID
        static bool b = true;
       #else
        static bool b = false;
       #endif
        return b;
    }
}
namespace
{
    juce::File sessionFolder()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Aquanode Modular").getChildFile ("Session");
    }
    juce::File sessionFile (const juce::String& name)
    {
        const auto n = name.fromFirstOccurrenceOf ("session:", false, false);
        return n.isNotEmpty() && ! n.containsAnyOf ("/\\") ? sessionFolder().getChildFile (n) : juce::File();
    }
    // the same file under a second name where the disk allows it, else a copy
    bool linkOrCopy (const juce::File& from, const juce::File& to)
    {
        to.getParentDirectory().createDirectory();
       #if ! JUCE_WINDOWS
        if (::link (from.getFullPathName().toRawUTF8(), to.getFullPathName().toRawUTF8()) == 0) return true;
       #endif
        const auto part = to.getSiblingFile (to.getFileName() + ".part");
        if (! from.copyFileTo (part)) { part.deleteFile(); return false; }
        return part.moveFileTo (to);
    }

    class SessionSounds final : public sounds::Out
    {
    public:
        // is it a file of its own in the session, and not in the state?
        static bool apart (const juce::AudioBuffer<float>& a)
        {
            return longaudio::isLong (a) || (aquanode::leftopen::soundsApart() && (juce::int64) a.getNumSamples() * a.getNumChannels() > 48000);
        }
        juce::String put (const sounds::Live& s) override
        {
            if (s.audio == nullptr || ! apart (*s.audio)) return {};
            const auto called = sounds::nameOf (*s.audio, s.rate);
            if (failed().contains (called)) return {};
            auto& file = known()[called];
            if (file.isEmpty() || (! sessionFile (file).existsAsFile() && ! waiting().contains (file)))
            {
                auto packed = longaudio::packedAlready (*s.audio);
                if (packed == nullptr && ! aquanode::leftopen::soundsApart()) packed = longaudio::packed (*s.audio, s.rate);      // (the app closes: now or never)
                if (packed != nullptr)
                {
                    file = "session:" + juce::Uuid().toString() + "." + packed->format;
                    if (! linkOrCopy (packed->file, sessionFile (file))) { file = {}; return "left-out"; }
                }
                else
                {
                    // (Android: the file follows as soon as it is packed)
                    auto audio = s.audio;
                    if (std::get_deleter<BorrowedAudio> (audio) != nullptr) audio = longaudio::copyOf (*audio);      // (a plugin's own, lent for the moment)
                    if (audio == nullptr) { file = {}; return {}; }
                    file = "session:" + juce::Uuid().toString() + ".flac";
                    waiting().add (file);
                    static auto* oneByOne = new juce::ThreadPool (juce::ThreadPoolOptions{}.withThreadName ("Aquanode session").withNumberOfThreads (1)
                                                                      .withDesiredThreadPriority (juce::Thread::Priority::low));
                    oneByOne->addJob ([audio, rate = s.rate, name = file, called]
                    {
                        bool there = false;
                        if (const auto p = longaudio::packed (*audio, rate)) there = linkOrCopy (p->file, sessionFile (name));
                        juce::MessageManager::callAsync ([name, called, there] { waiting().removeString (name); if (! there) failed().addIfNotAlreadyThere (called); });
                    });
                }
            }
            used.addIfNotAlreadyThere (file);
            return file;
        }
        // the sounds of a session that was opened are in its files already
        static void openedWith (const std::map<juce::String, sounds::Live>& all)
        {
            for (const auto& [name, s] : all)
                if (name.startsWith ("session:") && s.audio != nullptr) known()[sounds::nameOf (*s.audio, s.rate)] = name;
        }
        void tidy()
        {
            static juce::StringArray last;
            for (const auto& f : sessionFolder().findChildFiles (juce::File::findFiles, false))
                if (const auto n = "session:" + f.getFileName(); ! used.contains (n) && ! last.contains (n) && ! waiting().contains (n)) f.deleteFile();
            last = used;
        }
        juce::StringArray used;
    private:
        static std::map<juce::String, juce::String>& known() { static std::map<juce::String, juce::String> m; return m; }
        static juce::StringArray& waiting() { static juce::StringArray a; return a; }
        static juce::StringArray& failed() { static juce::StringArray a; return a; }       // (no room for their file: into the state, if that can be written)
    };
}

// (message thread, every few seconds while the app is in use) the files of the sounds that have none yet
void AquanodeModularAudioProcessor::prepareSession()
{
    if (stillOpening != nullptr) return;
    std::vector<SynthModule::HeldSound> all;
    addSounds (all);
    static std::set<std::tuple<const float*, int, double>> seen;
    std::set<std::tuple<const float*, int, double>> now;
    SessionSounds session;
    for (const auto& h : all)
    {
        if (h.audio == nullptr || h.audio->getNumChannels() < 1 || ! SessionSounds::apart (*h.audio)) continue;
        if (longaudio::isLong (*h.audio) && longaudio::packedAlready (*h.audio) == nullptr) continue;      // (being packed)
        const auto which = std::make_tuple (h.audio->getReadPointer (0), h.audio->getNumSamples(), h.rate);
        if (seen.count (which) == 0) session.put ({ h.audio, h.rate, nullptr });
        now.insert (which);
    }
    seen = std::move (now);
}
#endif

std::unique_ptr<juce::XmlElement> AquanodeModularAudioProcessor::buildPatchXml (
    bool embedSamplesAsBase64, aquanode::patchfiles::ZipWriter* zipBuilder)
{
    std::unique_ptr<aquanode::patchfiles::FileSink> patchFiles;
    if (zipBuilder != nullptr)
        patchFiles = std::make_unique<aquanode::patchfiles::FileSink> (*zipBuilder);

    auto root = std::make_unique<juce::XmlElement> ("AquanodePatch");
    root->setAttribute ("version", 1);
    // the patch's own tempo (the top bar's BPM box), used where no host gives one
    root->setAttribute ("bpm", patchBpm.load());
    // latency compensation (6.7.12): the Patch menu's switch (older patches: off)
    if (latencyCompensation.load (std::memory_order_relaxed))
        root->setAttribute ("latencyCompensation", 1);
    if (samplesAsPaths.load (std::memory_order_relaxed))
        root->setAttribute ("samplesAsPaths", 1);
    // Keep Feedback Loops Audible, on or off (an older patch does not say: it plays as last clicked)
    root->setAttribute ("keepLoopsAudible", keepLoopsAudible.load (std::memory_order_relaxed) ? 1 : 0);

    // the colours travel with the patch (and with the session the app and a DAW keep)
    {
        const auto& t = aquanode::themeColours();
        auto* col = root->createNewChildElement ("Colours");
        for (int i = 0; i < aquanode::ThemeColours::NumSlots; ++i)
            col->setAttribute (aquanode::ThemeColours::key (i), t.colour[i].toDisplayString (false));
        col->setAttribute ("grid", t.showGrid ? 1 : 0);
        col->setAttribute ("wires", t.wireLines ? 1 : 0);
        col->setAttribute ("wireLights", t.liveWires ? 1 : 0);
        col->setAttribute ("leaves", t.fallingLeaves ? 1 : 0);
    }

    auto* modulesEl = root->createNewChildElement ("Modules");
    for (const auto& inst : instances)
    {
        auto* m = modulesEl->createNewChildElement ("Module");
        m->setAttribute ("id", inst->id);
        m->setAttribute ("type", inst->descriptor().typeId);
        m->setAttribute ("x", inst->position.x);
        m->setAttribute ("y", inst->position.y);
        if (inst->collapsed)
            m->setAttribute ("collapsed", 1);
        if (inst->showGraph)
            m->setAttribute ("graph", 1);
        if (inst->showGraph)
            m->setAttribute ("graphView", inst->graphView);
        if (! inst->customColour.isTransparent())
            m->setAttribute ("colour", inst->customColour.toDisplayString (false));

        for (const auto& p : inst->descriptor().params)
        {
            if (p.type == ParamType::Button)
                continue;

            auto* pe = m->createNewChildElement ("Param");
            pe->setAttribute ("id", p.id);

            const float v = inst->dsp->getParameter (p.id);
            if ((p.type == ParamType::Combo || p.type == ParamType::RotarySteppedList)
                && p.choices.size() > 0)
                pe->setAttribute ("value", p.choices[juce::jlimit (0, p.choices.size() - 1, (int) v)]);
            else
                pe->setAttribute ("value", v);
        }

        // opaque per-module blob (Draw LFO's curve, a plugin's whole state, ...).
        // A .aqua keeps it readable, its sounds as files in samples/
        // (PatchStateFiles.h); a host's state keeps it as it is.
        {
            const auto custom = inst->dsp->saveCustomState();
            std::unique_ptr<juce::XmlElement> readable;
            if (! embedSamplesAsBase64 && patchFiles != nullptr)
                readable = aquanode::patchfiles::writeState (custom, inst->descriptor().typeId, inst->id, *patchFiles);
            if (readable != nullptr)
                m->addChildElement (readable.release());
            else if (custom.isNotEmpty())
                m->createNewChildElement ("CustomState")->addTextElement (custom);
        }

        // loaded samples, and Record's take
        if (inst->dsp->hasAudioToSave())
        {
            // one sound: as it is (SoundRefs.h: the undo history, a clone ...), a long one as a file of its own, any other encoded
            const auto write = [&] (const std::shared_ptr<const juce::AudioBuffer<float>>& sample, double rate, int index) -> bool
            {
                if (sample == nullptr || sample->getNumSamples() < 1) return true;
                auto element = std::make_unique<juce::XmlElement> ("EmbeddedSample");
                auto* se = element.get();
                if (index >= 0) se->setAttribute ("index", index);
                if (auto* to = sounds::out())
                    if (const auto name = to->put ({ sample, rate, nullptr }); name.isNotEmpty())
                    {
                        se->setAttribute (to->live() ? "sound" : "file", name);
                        m->addChildElement (element.release());
                        return true;
                    }
                juce::MemoryBlock wavData;
                juce::String formatName { "wav" };
                // (7.5.3) An exported patch never claims success with a sample missing. The
                // host's / app's own session state keeps everything else instead of losing
                // the whole patch over one sound.
                if (! writeSampleAsWav (*sample, rate, wavData, &formatName))
                {
                    DBG ("Aquanode: a sample could not be encoded and was left out of the session state");
                    return zipBuilder == nullptr;
                }
                se->setAttribute ("format", formatName);
                if (embedSamplesAsBase64)
                    se->setAttribute ("base64", juce::Base64::toBase64 (wavData.getData(), wavData.getSize()));
                else if (zipBuilder != nullptr)
                {
                    const auto fileName = "samples/" + juce::String (inst->id) + "_" + inst->descriptor().typeId.replaceCharacter ('.', '_')
                                        + (index > 0 ? "_" + juce::String (index + 1) : juce::String()) + "." + formatName;
                    se->setAttribute ("file", fileName);
                    zipBuilder->add (fileName, std::move (wavData), formatName == "wav");
                }
                m->addChildElement (element.release());
                return true;
            };

            if (sounds::live() || inst->dsp->keepsSoundsApart())
            {
                const auto held = inst->dsp->holdSounds();
                for (int i = 0; i < (int) held.size(); ++i)
                    if (! write (held[(size_t) i].audio, held[(size_t) i].rate, held.size() > 1 ? i : -1)) return nullptr;
            }
            else
            {
                double rate = 44100.0;
                auto sample = inst->dsp->getAudioToSave (rate);
                const auto sourcePath = sample != nullptr && getSamplesAsPaths() ? inst->dsp->sampleSourcePathFor (sample.get()) : juce::String();
                if (sourcePath.isNotEmpty() && juce::File::isAbsolutePath (sourcePath) && juce::File (sourcePath).existsAsFile())
                {
                    // (7.3) the file it came from, not its audio (7.6.3: and which part of it)
                    auto* se = m->createNewChildElement ("EmbeddedSample");
                    se->setAttribute ("path", sourcePath);
                    if (const auto part = inst->dsp->sampleSourcePartFor (sample.get()); ! part.isEmpty())
                    {
                        se->setAttribute ("from", juce::String (part.getStart()));
                        se->setAttribute ("to", juce::String (part.getEnd()));
                    }
                }
                else if (! write (sample, rate, -1)) return nullptr;
            }
        }
    }

    // The host's automation values belong to the DAW session, not to a patch
    // that gets shared around, so they only ride along in the plugin's own
    // state blob (base64 mode) and never in an exported patch zip.
    if (embedSamplesAsBase64)
    {
        auto* hm = root->createNewChildElement ("HostMods");
        for (size_t i = 0; i < dawModParams.size(); ++i)
            if (dawModParams[i] != nullptr)
                hm->setAttribute ("m" + juce::String ((int) i + 1),
                                  (double) dawModParams[i]->get());
    }

    auto* cablesEl = root->createNewChildElement ("Cables");
    for (const auto& c : cables)
    {
        auto* ce = cablesEl->createNewChildElement ("Cable");
        ce->setAttribute ("fromModule", c.fromModule);
        ce->setAttribute ("fromSocket", c.fromSocket);
        ce->setAttribute ("toModule", c.toModule);
        ce->setAttribute ("toSocket", c.toSocket);
    }

    auto* paramCablesEl = root->createNewChildElement ("ParamCables");
    for (const auto& pc : paramCables)
    {
        auto* pe = paramCablesEl->createNewChildElement ("ParamCable");
        pe->setAttribute ("fromModule", pc.fromModule);
        pe->setAttribute ("fromSocket", pc.fromSocket);
        pe->setAttribute ("toModule", pc.toModule);
        pe->setAttribute ("param", pc.paramId);
        pe->setAttribute ("depth", pc.depth);
        pe->setAttribute ("bipolar", pc.bipolar ? 1 : 0);
    }

    return root;
}

void AquanodeModularAudioProcessor::applyPatchXml (const juce::XmlElement& xml,
    const std::function<bool (const juce::String&, juce::MemoryBlock&)>& patchFiles)
{
    // a sample file of the patch, decoded
    auto sampleLoader = [&patchFiles] (const juce::String& fileRef, double& rate) -> std::shared_ptr<juce::AudioBuffer<float>>
    {
        juce::MemoryBlock data;
        if (patchFiles == nullptr || fileRef.isEmpty() || ! patchFiles (fileRef, data) || data.getSize() == 0)
            return nullptr;
        return readWavFromMemory (data.getData(), data.getSize(), rate);
    };

    if (! xml.hasTagName ("AquanodePatch"))
        return;

    stillOpening.reset();       // (7.6.3: whatever was on its way is not wanted any more)
    clearPatch();
    patchName = "Patch";   // a patch never stores a name; importPatchFrom* name it after its file
    patchBpm.store (juce::jlimit (20.0, 400.0, xml.getDoubleAttribute ("bpm", 120.0)));   // older patches: 120
    latencyCompensation.store (xml.getBoolAttribute ("latencyCompensation", false), std::memory_order_relaxed);   // (the graph is rebuilt below)
    keepLoopsAudible.store (xml.getBoolAttribute ("keepLoopsAudible", keepLoopsChoice), std::memory_order_relaxed);
    if (nestingLevel == 0)
        samplesAsPaths.store (xml.getBoolAttribute ("samplesAsPaths", false), std::memory_order_relaxed);

    // its colours; a patch saved before they were kept with it leaves the
    // current ones as they are
    {
        auto& t = aquanode::themeColours();
        if (auto* col = nestingLevel == 0 ? xml.getChildByName ("Colours") : nullptr)   // a nested Aquanode leaves the app's colours alone
        {
            for (int i = 0; i < aquanode::ThemeColours::NumSlots; ++i)
                if (col->hasAttribute (aquanode::ThemeColours::key (i)))
                    t.colour[i] = juce::Colour::fromString (col->getStringAttribute (aquanode::ThemeColours::key (i))).withAlpha (1.0f);
            t.showGrid = col->getIntAttribute ("grid", 1) != 0;
            // (patches from before Wire and Leaves leave them as they are)
            if (col->hasAttribute ("wires"))  t.wireLines = col->getIntAttribute ("wires") != 0;
            // (7.6.2 and 7.6.3 called it liveWires and had it off by default: only on says something)
            if (col->hasAttribute ("wireLights")) t.liveWires = col->getIntAttribute ("wireLights") != 0;
            else if (col->getIntAttribute ("liveWires") != 0) t.liveWires = true;
            if (col->hasAttribute ("leaves")) t.fallingLeaves = col->getIntAttribute ("leaves") != 0;
        }
    }

    int maxId = 0;
    std::map<int, std::vector<std::pair<juce::String, juce::String>>> renamedKnobs;   // by module: its knobs renamed on loading

    if (auto* modulesEl = xml.getChildByName ("Modules"))
    {
        for (auto* m : modulesEl->getChildWithTagNameIterator ("Module"))
        {
            const auto migration = migrateModuleType (m->getStringAttribute ("type"), *m);
            const auto typeId = migration.type;
            auto* reg = ModuleFactory::instance().find (typeId);
            if (reg == nullptr || ! mayHost (typeId))
                continue;   // module type no longer registered (or nested too deep) - skip gracefully

            auto inst = std::make_shared<ModuleInstance>();
            inst->id = m->getIntAttribute ("id");
            inst->reg = reg;
            {
                const int before = creatingLevel();
                creatingLevel() = nestingLevel;
                inst->dsp = ModuleFactory::instance().createInstance (typeId);
                creatingLevel() = before;
            }
            inst->position = { m->getIntAttribute ("x"), m->getIntAttribute ("y") };
            inst->collapsed = m->getBoolAttribute ("collapsed", false);
            inst->showGraph = m->getBoolAttribute ("graph", false);
            inst->graphView = m->getIntAttribute ("graphView", 1);   // (Wave unless saved otherwise)
            if (m->hasAttribute ("colour"))
                inst->customColour = juce::Colour::fromString ("ff" + m->getStringAttribute ("colour")).withAlpha (1.0f);
            maxId = juce::jmax (maxId, inst->id);
            initInstanceBuffers (*inst);
            attachModuleHooks (*inst);

            if (! migration.renamed.empty())
                renamedKnobs[inst->id] = migration.renamed;
            for (auto* pe : m->getChildWithTagNameIterator ("Param"))
            {
                auto paramId = pe->getStringAttribute ("id");
                for (const auto& [from, to] : migration.renamed)
                    if (paramId == from) { paramId = to; break; }
                const auto* spec = reg->descriptor.findParam (paramId);
                if (spec == nullptr)
                {
                    // a removed depth knob: kept for the cable into its removed input
                    inst->dsp->setParameter (paramId, (float) pe->getStringAttribute ("value").getDoubleValue());
                    continue;
                }

                const auto text = pe->getStringAttribute ("value");
                float value = (float) text.getDoubleValue();

                if ((spec->type == ParamType::Combo || spec->type == ParamType::RotarySteppedList))
                {
                    int idx = spec->choices.indexOf (text);
                    if (idx < 0)
                        idx = spec->choices.indexOf (text, true);   // a choice whose case changed ("Midi" -> "MIDI", 6.9.10)
                    if (idx < 0 && text.startsWith ("Just Intonation"))
                        idx = spec->choices.indexOf (text.replace ("Just Intonation", "Pure Intonation"));   // (renamed in 6.9.10)
                    if (idx >= 0)
                        value = (float) idx;
                    else if (const int old = renamedChoice (typeId, paramId, text); old >= 0)
                        value = (float) old;
                }

                inst->dsp->setParameter (paramId, value);
            }

            // parameters the patch was saved without: those that say what an
            // older patch meant by their absence (a level trim: the old level)
            for (const auto& spec : reg->descriptor.params)
                if (spec.hasMissingValue)
                {
                    bool saved = false;
                    for (auto* pe : m->getChildWithTagNameIterator ("Param"))
                        if (pe->getStringAttribute ("id") == spec.id) { saved = true; break; }
                    if (! saved)
                        inst->dsp->setParameter (spec.id, spec.missingValue);
                }

            for (const auto& [id, v] : migration.set)
                inst->dsp->setParameter (id, v);

            if (auto* cs = m->getChildByName ("CustomState"))
                inst->dsp->loadCustomState (cs->getAllSubText());
            else if (auto* st = m->getChildByName ("State"))
            {
                // a .aqua's readable state: put back together, its sounds from samples/
                juce::String custom;
                if (aquanode::patchfiles::readState (*st, patchFiles, custom))
                    inst->dsp->loadCustomState (custom);
            }

            std::vector<SynthModule::HeldSound> several;
            for (auto* se : m->getChildWithTagNameIterator ("EmbeddedSample"))
            {
                double rate = 44100.0;
                std::shared_ptr<const juce::AudioBuffer<float>> sample;
                juce::String source;
                juce::Range<juce::int64> part;

                const auto base64 = se->getStringAttribute ("base64");
                const auto path = se->getStringAttribute ("path");
                const auto kept = se->getStringAttribute ("sound", se->getStringAttribute ("file"));
                // (7.6.3) as it is, or read beforehand
                const auto there = [&] (const juce::String& name)
                {
                    sounds::Live s;
                    if (name.isEmpty() || sounds::in() == nullptr || ! sounds::in()->get (name, s)) return false;
                    sample = s.audio;
                    rate = s.rate;
                    return true;
                };
                if (path.isNotEmpty())
                {
                    // (7.3) a sample saved as its file: read it from there (missing: the module stays empty)
                    const juce::File f (juce::File::isAbsolutePath (path) ? path : juce::String());
                    part = { se->getStringAttribute ("from").getLargeIntValue(), se->getStringAttribute ("to").getLargeIntValue() };
                    if (! there (aquanodePathKey (path, part)) && f.existsAsFile())
                    {
                        longaudio::How how;            // (7.6.1: as it was loaded, MP3s to their end)
                        how.from = part.getStart();
                        how.to = part.getEnd();
                        auto sound = longaudio::readSound (f.createInputStream(), how);
                        sample = sound.audio;
                        rate = sound.rate;
                    }
                    source = f.getFullPathName();
                }
                else if (base64.isNotEmpty())
                {
                    juce::MemoryOutputStream decoded;
                    if (juce::Base64::convertFromBase64 (decoded, base64))
                        sample = readWavFromMemory (decoded.getData(), decoded.getDataSize(), rate);
                }
                else if (! there (kept))
                    sample = sampleLoader (se->getStringAttribute ("file"), rate);

                if (const int index = se->getIntAttribute ("index", -1); index >= 0 && index < 64)
                {
                    if ((int) several.size() <= index) several.resize ((size_t) index + 1);
                    several[(size_t) index] = { sample, rate };
                    continue;
                }
                if (sample == nullptr) break;
                inst->dsp->restoreSavedAudio (std::const_pointer_cast<juce::AudioBuffer<float>> (sample), rate);
                if (source.isNotEmpty())
                    inst->dsp->noteSampleSource (source, inst->dsp->getAudioToSave (rate).get(), part);
                break;
            }
            if (! several.empty()) inst->dsp->giveSounds (std::move (several));

            if (isPrepared)
                inst->dsp->prepare (currentSampleRate);

            instances.push_back (inst);
        }
    }

    nextInstanceId = maxId + 1;

    if (auto* cablesEl = xml.getChildByName ("Cables"))
    {
        for (auto* ce : cablesEl->getChildWithTagNameIterator ("Cable"))
        {
            CableInfo c { ce->getIntAttribute ("fromModule"), ce->getStringAttribute ("fromSocket"),
                          ce->getIntAttribute ("toModule"), ce->getStringAttribute ("toSocket") };

            // an input that was renamed when its module type was merged into another
            if (auto* dst = getInstance (c.toModule))
                if (dst->descriptor().typeId == "util.graphicmidiadd" && c.toSocket == "alwaysMidiIn")
                    c.toSocket = "midiIn";   // the old Midi Add's (6.9.10)

            // (6.9.19) the Dual Filter's MG inputs went: a cable into one comes into
            // the filter's CV input, which takes the MG depth if it had none of its own
            if (auto* dst = getInstance (c.toModule))
                if (dst->descriptor().typeId == "filter.dualfilter" && (c.toSocket == "hpfMg" || c.toSocket == "lpfMg"))
                {
                    const juce::String cvIn = c.toSocket == "hpfMg" ? "hpfExt" : "lpfExt";
                    if (dst->dsp->getParameter (cvIn) < 0.001f)
                        dst->dsp->setParameter (cvIn, dst->dsp->getParameter (c.toSocket));
                    c.toSocket = cvIn;
                }

            // into an input that is a knob cable now (patches saved before it was removed)
            if (auto* dst = getInstance (c.toModule))
                if (dst->descriptor().inputIndexOf (c.toSocket) < 0)
                    if (const auto* legacy = aquanode::legacyKnobInput (dst->descriptor().typeId, c.toSocket))
                    {
                        ParamCableInfo pc;
                        pc.fromModule = c.fromModule;
                        pc.fromSocket = c.fromSocket;
                        pc.toModule = c.toModule;
                        pc.paramId = legacy->param;
                        pc.depth = juce::jlimit (-1.0f, 1.0f, legacy->depthParam != nullptr
                                       ? dst->dsp->legacyValue (legacy->depthParam, legacy->depthDefault) * legacy->depthScale
                                       : legacy->fixedDepth);
                        pc.bipolar = ! outputIsUnipolar (pc.fromModule, pc.fromSocket);   // as the input took it
                        paramCables.push_back (pc);
                        continue;
                    }
            cables.push_back (c);
        }
    }

    if (auto* hm = xml.getChildByName ("HostMods"))
    {
        for (size_t i = 0; i < dawModParams.size(); ++i)
        {
            const auto attr = "m" + juce::String ((int) i + 1);
            if (dawModParams[i] != nullptr && hm->hasAttribute (attr))
                *dawModParams[i] = (float) hm->getDoubleAttribute (attr);
        }
    }

    if (auto* paramCablesEl = xml.getChildByName ("ParamCables"))
    {
        for (auto* pe : paramCablesEl->getChildWithTagNameIterator ("ParamCable"))
        {
            ParamCableInfo pc;
            pc.fromModule = pe->getIntAttribute ("fromModule");
            pc.fromSocket = pe->getStringAttribute ("fromSocket");
            pc.toModule = pe->getIntAttribute ("toModule");
            pc.paramId = pe->getStringAttribute ("param");
            if (const auto rk = renamedKnobs.find (pc.toModule); rk != renamedKnobs.end())
                for (const auto& [from, to] : rk->second)
                    if (pc.paramId == from) { pc.paramId = to; break; }
            pc.depth = juce::jlimit (-1.0f, 1.0f, (float) pe->getDoubleAttribute ("depth", 0.3));

            // Curve CV cables set the knob absolutely now, and start at 100 %.
            // Patches saved before that carry the old 30 % default (which the
            // depth menu never offers), so 30 % from a Curve CV means "default":
            // lift it to 100 % so the saved curve covers the whole knob range.
            if (std::abs (pc.depth - 0.3f) < 0.001f)
                if (auto* src = getInstance (pc.fromModule))
                    if (src->dsp != nullptr && src->dsp->drivesKnobsAbsolutely())
                        pc.depth = 1.0f;

            // saved before the Bipolar switch: as its source runs (what it did then)
            pc.bipolar = pe->hasAttribute ("bipolar") ? pe->getIntAttribute ("bipolar") != 0
                                                      : ! outputIsUnipolar (pc.fromModule, pc.fromSocket);
            paramCables.push_back (pc);
        }
    }

    rebuildGraph();
    resetAllPending.store (true, std::memory_order_release);   // fresh patch: wipe voices + DSP state
    sendChangeMessage();
}

//==============================================================================
// host state: one opaque blob, the samples in it. (7.6.3) With long sounds in the patch it is a .aqua, the long ones its
// files; the app's own session has those as files in its folder. An Aquanode inside another thing (a card, Fruit DAW)
// leaves them to whoever asked (SoundRefs.h)
void AquanodeModularAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (stillOpening != nullptr && sounds::out() == nullptr) { destData = stillOpening->state; return; }     // (not there yet: as it was saved)
    const auto build = [this]
    {
        auto xml = buildPatchXml (true, nullptr);
        // (a session keeps how the switch was last clicked too, where its patch has it the other way)
        if (xml != nullptr && keepLoopsChoice != keepLoopsAudible.load (std::memory_order_relaxed))
            xml->setAttribute ("keepLoopsChoice", keepLoopsChoice ? 1 : 0);
        if (xml != nullptr && wrapperType == wrapperType_Standalone && nestingLevel == 0)
            xml->setAttribute ("sessionName", patchName);      // (7.6.4) the app opens again with the patch's name too
        return xml;
    };
   #if JUCE_WASM
    constexpr bool plainly = true;             // (the page keeps everything in its memory anyway)
   #else
    const bool plainly = sounds::out() != nullptr || nestingLevel > 0;
   #endif
    if (plainly)
    {
        if (auto xml = build()) copyXmlToBinary (*xml, destData);
        return;
    }
   #if ! JUCE_WASM
    if (wrapperType == wrapperType_Standalone)
    {
        SessionSounds session;
        std::unique_ptr<juce::XmlElement> xml;
        {
            const sounds::Writing w (&session);
            xml = build();
        }
        if (xml == nullptr) return;
        if (! session.used.isEmpty())
        {
            auto* list = xml->createNewChildElement ("LongSounds");
            for (const auto& n : session.used) list->createNewChildElement ("Sound")->setAttribute ("name", n);
        }
        copyXmlToBinary (*xml, destData);
        session.tidy();
        return;
    }
    patchfiles::ZipWriter zip;
    patchfiles::LongSounds files (zip);
    files.most = patchfiles::kMostSound;       // (the editor has said so by then; the rest of the project is saved all the same)
    std::unique_ptr<juce::XmlElement> xml;
    {
        const sounds::Writing w (&files);
        xml = build();
    }
    if (xml == nullptr) return;
    if (files.count() == 0) { copyXmlToBinary (*xml, destData); return; }
    const auto text = xml->toString();
    zip.add ("patch.xml", juce::MemoryBlock (text.toRawUTF8(), text.getNumBytesAsUTF8()));
    destData.reset();
    juce::MemoryOutputStream mo (destData, false);
    mo.preallocate ((size_t) zip.size() + 65536);
    zip.writeTo (mo);
   #endif
}

void AquanodeModularAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    stillOpening.reset();
    if (sounds::in() == nullptr)
        if (auto file = AquanodePatchFile::open (juce::MemoryBlock (data, (size_t) juce::jmax (0, sizeInBytes))))
        {
           #if ! JUCE_WASM
            file->sessionFile = [] (const juce::String& n) { return sessionFile (n); };
            file->findLong();
            // the app starts: its session's long sounds are read in the background, and the patch follows
            // (Android's small ones right here: quicker than it takes to say so)
            if (wrapperType == wrapperType_Standalone && nestingLevel == 0 && file->hasLong()
                && (! aquanode::leftopen::soundsApart() || file->longBytes() > 4.0e6))
            {
                openInBackground (file, {}, [this] (bool) { if (historyStarted) startHistoryAfresh(); }, juce::MemoryBlock (data, (size_t) sizeInBytes));
                return;
            }
           #endif
            applyPatchFile (*file, true);
            return;
        }
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        applyPatchXml (*xml, nullptr);
        if (xml->hasTagName ("AquanodePatch"))
            asSessionLeft (*xml);
    }
}

bool AquanodeModularAudioProcessor::applyPatchFile (AquanodePatchFile& file, bool asState)
{
    if (file.xml == nullptr) return false;
    if (file.hasLong()) file.readLong();       // (nothing to do where that has been done)
    {
        const sounds::Reading r (&file.sounds);
        applyPatchXml (*file.xml, [&file] (const juce::String& path, juce::MemoryBlock& bytes) { return file.bytesOf (path, bytes); });
    }
    if (asState) asSessionLeft (*file.xml);
   #if ! JUCE_WASM
    if (asState && aquanode::leftopen::soundsApart() && nestingLevel == 0) SessionSounds::openedWith (file.sounds.all);
   #endif
    return true;
}

// what a session keeps besides its patch
void AquanodeModularAudioProcessor::asSessionLeft (const juce::XmlElement& xml)
{
    keepLoopsChoice = xml.getBoolAttribute ("keepLoopsChoice", keepLoopsAudible.load (std::memory_order_relaxed));
    if (const auto name = xml.getStringAttribute ("sessionName"); name.isNotEmpty() && wrapperType == wrapperType_Standalone)
        patchName = name;
}

// (7.6.3) a patch with hours of sound in it: read in the background, then put together here. then: whether it was
void AquanodeModularAudioProcessor::openInBackground (std::shared_ptr<AquanodePatchFile> file, const juce::String& name,
                                                      std::function<void (bool)> then, juce::MemoryBlock state)
{
    auto opening = std::make_shared<Opening>();
    opening->name = name;
    opening->state = std::move (state);
    stillOpening = opening;
    const std::weak_ptr<Opening> still (opening);
    juce::Thread::launch ([this, file, still, then, name, asState = opening->state.getSize() > 0, progress = opening->progress]
    {
        const bool ok = file->readLong ([&] (double x) { *progress = x; return ! still.expired(); });
        juce::MessageManager::callAsync ([this, file, still, then, ok, asState, name]
        {
            if (still.expired()) return;         // (called off, another patch opened, or the app closed)
            stillOpening.reset();
            const bool done = ok && applyPatchFile (*file, asState);
            if (done && name.isNotEmpty()) patchName = name;
            if (then) then (done);
        });
    });
}

//==============================================================================
// (7.6.3) the sounds in a patch, and how much room they take in its file
static std::vector<SynthModule::HeldSound> soundsIn (const SynthModule& dsp)
{
    std::vector<SynthModule::HeldSound> all;
    for (const auto& h : dsp.holdSounds()) if (h.audio != nullptr && h.audio->getNumSamples() > 0) all.push_back (h);
    if (auto* holder = dynamic_cast<const SoundHolder*> (dsp.hostedPlugin())) holder->addSounds (all);      // (Fruit DAW, a nested Aquanode)
    return all;
}

void AquanodeModularAudioProcessor::addSounds (std::vector<SynthModule::HeldSound>& all) const
{
    for (const auto& inst : instances)
        for (const auto& h : soundsIn (*inst->dsp)) all.push_back (h);
}

AquanodeModularAudioProcessor::SoundUse AquanodeModularAudioProcessor::soundUse() const
{
    SoundUse u;
    std::set<const float*> seen;       // (a long one that two cards have is one file)
    for (const auto& inst : instances)
    {
        juce::int64 bytes = 0;
        for (const auto& h : soundsIn (*inst->dsp))
        {
            if (longaudio::isLong (*h.audio) && ! seen.insert (h.audio->getReadPointer (0)).second) continue;
            bytes += longaudio::packedSize (*h.audio);
        }
        if (bytes == 0) continue;
        u.bytes += bytes;
        u.cards.push_back ({ inst->descriptor().displayName, inst->descriptor().typeId, bytes });
    }
    std::sort (u.cards.begin(), u.cards.end(), [] (const auto& a, const auto& b) { return a.bytes > b.bytes; });
    return u;
}

juce::String AquanodeModularAudioProcessor::SoundUse::tooMuch() const
{
    if (bytes <= patchfiles::kMostSound) return {};
    const auto size = [] (juce::int64 b) { return b >= (juce::int64) 1 << 30 ? juce::String ((double) b / 1073741824.0, 2) + " GB" : juce::String (b >> 20) + " MB"; };
    juce::String s;
    s << "The sounds in this patch take " << size (bytes) << ", and a patch holds 1 GB: please trim the samples down.\n\n";
    bool rows = false, daw = false;
    for (size_t i = 0; i < cards.size() && i < 6; ++i)
    {
        s << cards[i].name << ": " << size (cards[i].bytes) << "\n";
        rows = rows || cards[i].typeId == "osc.multisample";
        daw = daw || cards[i].typeId.contains ("fruit");
    }
    s << "\nTrim Selection (Sampler, Raw Data, Sample Foundry, Paulstretch Sampler) keeps only Start to End of a sample";
    if (daw) s << "; Trim Left and Trim Right do that with a clip in Fruit DAW and in the Fruit Arranger";
    if (rows) s << "; in the Multi Sample, remove a row";
    return s + ".";
}

//==============================================================================
// (7.6.3) the patch packed for saving, in two steps: first the long sounds' files, which may still be on their way
// (any thread), then the patch itself
std::vector<SynthModule::HeldSound> AquanodeModularAudioProcessor::soundsToPack() const
{
    std::vector<SynthModule::HeldSound> all, left;
    addSounds (all);
    for (const auto& h : all)
        if (longaudio::isLong (*h.audio) && longaudio::packedAlready (*h.audio) == nullptr) left.push_back (h);
    return left;
}

std::shared_ptr<patchfiles::ZipWriter> AquanodeModularAudioProcessor::packPatch (juce::String& problem)
{
    auto zip = std::make_shared<patchfiles::ZipWriter>();
    patchfiles::LongSounds files (*zip);
    std::unique_ptr<juce::XmlElement> xml;
    {
        const sounds::Writing w (&files);
        xml = buildPatchXml (false, zip.get());   // samples as real files in the zip
    }
    if (xml == nullptr || files.failed) { problem = "a sample could not be packed (there may not be enough free storage)"; return nullptr; }
    if (zip->size() > patchfiles::kMostSound)
    {
        problem = soundUse().tooMuch();
        if (problem.isEmpty()) problem = "its sounds take more than 1 GB: please trim the samples down";
        return nullptr;
    }
    const auto text = xml->toString();
    zip->add ("patch.xml", juce::MemoryBlock (text.toRawUTF8(), text.getNumBytesAsUTF8()));
    return zip;
}

bool AquanodeModularAudioProcessor::exportPatchToStream (juce::OutputStream& out)
{
    juce::String problem;
    const auto zip = packPatch (problem);
    return zip != nullptr && zip->writeTo (out);
}

// (7.5.3) written to a temporary file first: a failed export leaves no half-written patch
static bool writePatchTo (const juce::File& file, const std::function<bool (juce::OutputStream&)>& write)
{
    juce::TemporaryFile temp (file);
    {
        juce::FileOutputStream out (temp.getFile());
        if (! out.openedOk() || ! write (out)) return false;
        out.flush();
        if (out.getStatus().failed()) return false;
    }
    return temp.overwriteTargetFileWithTemporary();
}

bool AquanodeModularAudioProcessor::exportPatchToZip (const juce::File& zipFile)
{
    return writePatchTo (zipFile, [this] (juce::OutputStream& out) { return exportPatchToStream (out); });
}

bool AquanodeModularAudioProcessor::writePacked (const patchfiles::ZipWriter& zip, const juce::File& file, const std::function<bool (double)>& keepGoing)
{
    return writePatchTo (file, [&] (juce::OutputStream& out) { return zip.writeTo (out, keepGoing); });
}

//==============================================================================
// Import Patch, whatever the file is called: what its bytes are decides.
//   a zip (.aqua, or an older .zip): patch.xml - at the top, or in the one
//       folder a zip made of a patch's folder has - and the samples/ it names
//   a patch's XML on its own (.xml, patch.xml taken out of a .aqua, say):
//       samples embedded in it, or the files it names beside it
//   a saved app state (the binary blob a host keeps)
namespace
{
    enum class PatchFileKind { zip, xml, state, unknown };

    PatchFileKind kindOfPatchFile (const juce::MemoryBlock& data)
    {
        const auto* b = static_cast<const char*> (data.getData());
        auto starts = [&data, b] (const char* magic)
        {
            const auto n = std::strlen (magic);
            return data.getSize() >= n && std::memcmp (b, magic, n) == 0;
        };
        if (starts ("PK\x03\x04") || starts ("PK\x05\x06")) return PatchFileKind::zip;
        if (starts ("VC2!"))                                 return PatchFileKind::state;
        size_t i = starts ("\xef\xbb\xbf") ? 3 : 0;
        while (i < data.getSize() && i < 4096 && juce::CharacterFunctions::isWhitespace ((juce::juce_wchar) (unsigned char) b[i])) ++i;
        if (i < data.getSize() && b[i] == '<')              return PatchFileKind::xml;
        return PatchFileKind::unknown;
    }

    // the zip entry of patch.xml (-1: none), and the folder it is in
    int findPatchXml (juce::ZipFile& zip, juce::String& prefix)
    {
        prefix.clear();
        if (const int top = zip.getIndexOfFileName ("patch.xml"); top >= 0)
            return top;
        for (int i = 0; i < zip.getNumEntries(); ++i)
            if (const auto* e = zip.getEntry (i); e != nullptr && e->filename.endsWithIgnoreCase ("/patch.xml")
                                                    && ! e->filename.startsWith ("__MACOSX"))
            {
                prefix = e->filename.upToLastOccurrenceOf ("/", true, false);
                return i;
            }
        return -1;
    }
}

// (7.6.3) a zip opened where it is, the sounds in it read one at a time (PatchFile.h)
std::shared_ptr<AquanodePatchFile> AquanodePatchFile::open (const juce::File& file)
{
    juce::MemoryBlock head;
    {
        auto in = file.createInputStream();
        if (in == nullptr) return nullptr;
        in->readIntoMemoryBlock (head, 16);
    }
    if (kindOfPatchFile (head) != PatchFileKind::zip)
    {
        juce::MemoryBlock all;
        return file.loadFileAsData (all) ? open (std::move (all), file.getParentDirectory()) : nullptr;
    }
    auto p = std::make_shared<AquanodePatchFile>();
    p->zip = std::make_unique<juce::ZipFile> (file);
    return p->takeXml() ? p : nullptr;
}

std::shared_ptr<AquanodePatchFile> AquanodePatchFile::open (juce::InputStream& in)
{
    const auto size = in.getTotalLength();
   #if ! JUCE_WASM
    if (size > (juce::int64) 64 * 1024 * 1024 || size <= 0)
    {
        auto own = std::make_shared<longaudio::Packed>();
        own->file = longaudio::cacheFolder().getChildFile ("patch-" + juce::Uuid().toString());
        {
            juce::FileOutputStream out (own->file, 1 << 16);
            if (! out.openedOk() || out.writeFromInputStream (in, -1) <= 0) return nullptr;
            out.flush();
            if (out.getStatus().failed()) return nullptr;
        }
        auto p = open (own->file);
        if (p != nullptr) p->spooled = own;
        return p;
    }
   #endif
    juce::ignoreUnused (size);
    juce::MemoryBlock all;
    in.readIntoMemoryBlock (all);
    return open (std::move (all));
}

std::shared_ptr<AquanodePatchFile> AquanodePatchFile::open (juce::MemoryBlock data, const juce::File& beside)
{
    auto p = std::make_shared<AquanodePatchFile>();
    switch (kindOfPatchFile (data))
    {
        case PatchFileKind::zip:
            p->whole = std::move (data);
            p->zip = std::make_unique<juce::ZipFile> (new juce::MemoryInputStream (p->whole, false), true);   // ZipFile needs random access
            return p->takeXml() ? p : nullptr;
        case PatchFileKind::state:
            p->xml = juce::AudioProcessor::getXmlFromBinary (data.getData(), (int) data.getSize());
            break;
        case PatchFileKind::xml:
            // samples embedded in the XML (base64), or files it names beside
            // it - patch.xml and samples/ unpacked from a .aqua into one folder
            p->xml = juce::parseXML (juce::String::createStringFromData (data.getData(), (int) data.getSize()));
            p->folder = beside;
            break;
        case PatchFileKind::unknown:
        default:
            // (7.6.0) a .pch2 patch: every module as its Nordic counterpart (NordicPatch.h)
            if (nordic::isPatchFile (data))
            {
                juce::String why;
                auto& report = nordic::lastReport();
                report.clear();
                p->xml = nordic::toAquanodePatch (data, report, why);
                p->nordic = true;
            }
            break;
    }
    if (p->xml == nullptr || ! p->xml->hasTagName ("AquanodePatch")) return nullptr;
    p->findLong();
    return p;
}

bool AquanodePatchFile::takeXml()
{
    const int xmlIndex = findPatchXml (*zip, prefix);
    if (xmlIndex < 0) return false;
    juce::String text;
    {
        std::unique_ptr<juce::InputStream> stream (zip->createStreamForEntry (xmlIndex));
        if (stream == nullptr) return false;
        text = stream->readEntireStreamAsString();
    }
    xml = juce::parseXML (text);
    if (xml == nullptr || ! xml->hasTagName ("AquanodePatch")) return false;
    findLong();
    return true;
}

bool AquanodePatchFile::bytesOf (const juce::String& path, juce::MemoryBlock& data) const
{
    data.reset();
    if (zip != nullptr)
    {
        int idx = zip->getIndexOfFileName (prefix + path);
        if (idx < 0) idx = zip->getIndexOfFileName (path);
        std::unique_ptr<juce::InputStream> stream (idx >= 0 ? zip->createStreamForEntry (idx) : nullptr);
        if (stream == nullptr) return false;
        stream->readIntoMemoryBlock (data);
        return true;
    }
    if (folder == juce::File() || path.isEmpty() || path.contains ("..")) return false;
    return folder.getChildFile (path).loadFileAsData (data);
}

void AquanodePatchFile::findLong()
{
    longOnes.clear();
    if (xml == nullptr) return;
    constexpr juce::int64 kLarge = 24 * 1024 * 1024;
    if (zip != nullptr)
        for (int i = 0; i < zip->getNumEntries(); ++i)
            if (const auto* e = zip->getEntry (i); e != nullptr && aquanode::patchfiles::isLongName (e->filename))
                longOnes.push_back ({ e->filename.substring (prefix.length()), {}, i, {}, (double) e->uncompressedSize });
    if (sessionFile != nullptr)
        if (auto* list = xml->getChildByName ("LongSounds"))
            for (auto* e : list->getChildWithTagNameIterator ("Sound"))
                if (const auto n = e->getStringAttribute ("name"); sessionFile (n).existsAsFile())
                    longOnes.push_back ({ n, sessionFile (n), -1, {}, (double) sessionFile (n).getSize() });
    if (auto* modules = xml->getChildByName ("Modules"))
        for (auto* m : modules->getChildWithTagNameIterator ("Module"))
            for (auto* se : m->getChildWithTagNameIterator ("EmbeddedSample"))
            {
                if (const auto path = se->getStringAttribute ("path"); path.isNotEmpty() && juce::File::isAbsolutePath (path))
                {
                    const juce::File f (path);
                    const juce::Range<juce::int64> part (se->getStringAttribute ("from").getLargeIntValue(), se->getStringAttribute ("to").getLargeIntValue());
                    const bool packed = ! f.hasFileExtension ("wav;aif;aiff");
                    if (f.existsAsFile() && f.getSize() > (packed ? kLarge / 6 : kLarge))
                        longOnes.push_back ({ aquanodePathKey (path, part), f, -1, part, (double) f.getSize() });
                }
                else if (const auto name = se->getStringAttribute ("file"); zip != nullptr && name.isNotEmpty() && ! aquanode::patchfiles::isLongName (name))
                {
                    // (7.6.2 and older: a large one among the others)
                    const int i = juce::jmax (zip->getIndexOfFileName (prefix + name), prefix.isEmpty() ? -1 : zip->getIndexOfFileName (name));
                    if (const auto* e = i >= 0 ? zip->getEntry (i) : nullptr; e != nullptr && e->uncompressedSize > kLarge)
                        longOnes.push_back ({ name, {}, i, {}, (double) e->uncompressedSize });
                }
            }
}

bool AquanodePatchFile::readLong (const std::function<bool (double)>& keepGoing)
{
    double all = 0.0, done = 0.0;
    for (const auto& l : longOnes) all += l.weight;
    for (const auto& l : longOnes)
    {
        if (sounds.all.count (l.name) > 0) { done += l.weight; continue; }
        longaudio::How how;
        how.from = l.part.getStart();
        how.to = l.part.getEnd();
        if (keepGoing != nullptr) how.keepGoing = [&] (double x) { return keepGoing ((done + x * l.weight) / juce::jmax (1.0, all)); };
        longaudio::Sound sound;
        if (l.entry >= 0)
        {
            // out of the zip into a file of its own, which then stays the sound's
            auto own = std::make_shared<longaudio::Packed>();
            own->format = l.name.fromLastOccurrenceOf (".", false, false).toLowerCase();
            own->file = longaudio::cacheFolder().getChildFile ("packed-" + juce::Uuid().toString() + "." + own->format);
            std::unique_ptr<juce::InputStream> in (zip->createStreamForEntry (l.entry));
            bool ok = in != nullptr;
            if (ok)
            {
                juce::FileOutputStream out (own->file, 1 << 16);
                ok = out.openedOk() && out.writeFromInputStream (*in, -1) > 0;
                out.flush();
                ok = ok && out.getStatus().wasOk();
            }
            if (ok) sound = longaudio::readPacked (own, how);
            else sound.problem = "there is not enough free storage";
        }
        else if (l.name.startsWith ("session:"))
        {
            auto own = std::make_shared<longaudio::Packed>();
            own->format = l.file.getFileExtension().substring (1).toLowerCase();
            own->file = longaudio::cacheFolder().getChildFile ("packed-" + juce::Uuid().toString() + l.file.getFileExtension());
           #if ! JUCE_WASM
            if (linkOrCopy (l.file, own->file)) sound = longaudio::readPacked (own, how);
            else sound.problem = "there is not enough free storage";
           #endif
        }
        else
            sound = longaudio::readSound (l.file.createInputStream(), how);
        if (sound.audio != nullptr) sounds.all[l.name] = { sound.audio, sound.rate, nullptr };
        else if (keepGoing != nullptr && ! keepGoing (done / juce::jmax (1.0, all))) return false;
        else if (problem.isEmpty()) problem = "a long sound in it could not be read: " + sound.problem;
        done += l.weight;
    }
    longOnes.clear();
    return true;
}

// importPatchFromStream / importPatchFromZip: read and put together at once
bool AquanodeModularAudioProcessor::importPatchFromStream (juce::InputStream& in, const juce::String& fileName)
{
    return takePatch (AquanodePatchFile::open (in), fileName);
}

bool AquanodeModularAudioProcessor::importPatchFromZip (const juce::File& zipFile)
{
    return takePatch (AquanodePatchFile::open (zipFile), zipFile.getFileNameWithoutExtension());
}

bool AquanodeModularAudioProcessor::takePatch (const std::shared_ptr<AquanodePatchFile>& file, const juce::String& name)
{
    if (file == nullptr || ! applyPatchFile (*file)) return false;
    // the patch is called after the file it came from
    if (name.isNotEmpty()) patchName = name;
    if (file->nordic) uiFitOnOpen = true;
    return true;
}
