// ============================================================================
// Aquanode Modular (Web) - the bridge between the browser page and the real
// AquanodeModularAudioProcessor compiled to WebAssembly. Not part of the
// plugin sources: it only uses the processor's public API.
//
// Everything runs on one thread (the AudioWorklet): the page sends commands
// between audio blocks, so no locks are needed beyond what the engine has.
// ============================================================================
#include <JuceHeader.h>
#include <emscripten/emscripten.h>
#include "Engine/PluginProcessor.h"
#include "Modules/Core/ModuleCore.h"
#include "Modules/Shared/SampleBits.h"
#include "Editor/Sidebar.h"
#include "Plugins/Host/PluginCatalog.h"
#include "Engine/Presets/PresetGenerators.h"
#include "Engine/Presets/EffectAdders.h"
#include "Engine/Presets/CuratedPresets.h"
#include "Plugins/Host/HostedPlugin.h"
#include "Plugins/Host/RandomPresetSources.h"
#include "WebHooks.cpp"   // (its declarations: the hooks themselves are built on their own)
#include "Modules/Effects/Reverbs/ConvolverModule.h"
#include "Modules/Effects/Reverbs/IRForgeModule.h"
#include "Modules/Utilities/MIDI/PianoRollModule.h"

namespace juce
{
    int juce_wasmPumpMessages (int maxMessages); int juce_wasmRunThreadTurns();
    // juce_Headless_wasm.cpp: file choosers, menus and message boxes, for the page to answer
    StringArray juce_wasmTakeEvents();
    bool juce_wasmPeerRender (ComponentPeer*, float scale, bool full, MemoryBlock& out, Rectangle<int>& area);
    void juce_wasmPeerMouse (ComponentPeer*, int kind, float x, float y, int mods, float wx, float wy, int touchIndex, bool touch);
    bool juce_wasmPeerKey (ComponentPeer*, int keyCode, int mods, juce_wchar ch);
    void juce_wasmFinishChooser (int serial, const StringArray& paths);
    void juce_wasmFinishMenu (int serial, const String& path);
}

namespace
{
    std::unique_ptr<juce::ScopedJuceInitialiser_GUI> juceInit;
    std::unique_ptr<AquanodeModularAudioProcessor> proc;
    juce::AudioBuffer<float> buffer;
    juce::MidiBuffer midi;
    std::vector<float> outL, outR, inL, inR;
    double sampleRate = 48000.0;
    int maxBlock = 128;
    std::string result;          // the last JSON handed to the page
    juce::MemoryBlock blob;      // the last binary handed to the page
    juce::MemoryBlock input;     // the bytes the page sent with its next command (a file to load)
    std::vector<juce::MemoryBlock> undoSteps, redoSteps;

    // the page's transport (Play / Stop in its top bar), as a DAW's would be: the Piano Rolls, Cove Groove,
    // the sequencers and the song players follow it. Until Play is first pressed there is none (as in the
    // standalone app), so nothing locks to it.
    struct WebPlayHead final : public juce::AudioPlayHead
    {
        bool used = false, playing = false;
        juce::int64 samples = 0;
        juce::Optional<PositionInfo> getPosition() const override
        {
            if (! used || proc == nullptr) return {};
            PositionInfo p;
            const double bpm = juce::jlimit (20.0, 999.0, proc->patchBpm.load());
            const double secs = (double) samples / sampleRate, ppq = secs * bpm / 60.0;
            p.setBpm (bpm); p.setIsPlaying (playing); p.setTimeInSamples (samples); p.setTimeInSeconds (secs);
            p.setPpqPosition (ppq); p.setPpqPositionOfLastBarStart (std::floor (ppq / 4.0) * 4.0);
            p.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
            p.setBarCount ((juce::int64) std::floor (ppq / 4.0));
            return p;
        }
    } playHead;

    const char* hand (const juce::String& s) { result = s.toStdString(); return result.c_str(); }
    const char* hand (const juce::var& v) { return hand (juce::JSON::toString (v, true)); }

    juce::var obj() { return juce::var (new juce::DynamicObject()); }
    void put (juce::var& o, const juce::Identifier& k, const juce::var& v) { o.getDynamicObject()->setProperty (k, v); }

    juce::var socketJson (const aquanode::SocketSpec& s)
    {
        auto o = obj();
        put (o, "id", s.id); put (o, "label", s.label);
        put (o, "kind", (int) s.kind);                 // 0 audio, 1 modulation, 2 midi
        put (o, "out", s.direction == aquanode::SocketDirection::Output);
        if (s.hidden) put (o, "hidden", true);
        if (s.unipolar) put (o, "uni", true);
        return o;
    }

    juce::var paramJson (const aquanode::ParamSpec& p)
    {
        auto o = obj();
        put (o, "id", p.id); put (o, "label", p.label);
        put (o, "type", (int) p.type);                 // 0 rotary, 1 stepped list, 2 combo, 3 button, 4 hbar
        put (o, "min", p.minValue); put (o, "max", p.maxValue); put (o, "def", p.defaultValue);
        if (p.logarithmic) put (o, "log", true);
        if (p.evenDecades) put (o, "decades", true);
        if (p.interval > 0.0f) put (o, "step", p.interval);
        if (! p.choices.isEmpty()) { juce::Array<juce::var> c; for (auto& s : p.choices) c.add (s); put (o, "choices", c); }
        if (p.widthUnits != 1) put (o, "w", p.widthUnits);
        put (o, "row", p.row);
        if (p.unitSuffix.isNotEmpty()) put (o, "unit", p.unitSuffix);
        if (p.visibleWhenParamId.isNotEmpty())
        {
            put (o, "vw", p.visibleWhenParamId); put (o, "vwEq", p.visibleWhenEquals);
            if (p.visibleFromMin) put (o, "vwMin", true);
        }
        if (p.visibleWhen2ParamId.isNotEmpty()) { put (o, "vw2", p.visibleWhen2ParamId); put (o, "vw2Eq", p.visibleWhen2Equals); }
        if (p.hidden) put (o, "hidden", true);
        if (! p.modulatable) put (o, "noMod", true);
        if (p.calibration) put (o, "cal", true);
        if (p.affectsRouting) put (o, "routing", true);
        // a knob that writes its value its own way: a few sample points so the page can show it
        if (p.textFromValue != nullptr)
        {
            juce::Array<juce::var> pts;
            const int n = p.choices.isEmpty() ? 64 : 0;
            for (int i = 0; i <= n; ++i)
            {
                const double v = p.minValue + (p.maxValue - p.minValue) * i / juce::jmax (1, n);
                pts.add (juce::Array<juce::var> { v, p.textFromValue (v) });
            }
            put (o, "text", pts);
        }
        return o;
    }

    // the GUI type id of the plugin a plugin module comes from (as the sidebar works it out)
    juce::String pluginOfModule (const aquanode::ModuleDescriptor& d)
    {
        juce::String best;
        for (const auto& entry : aquanode::plugins::catalog())
            if (d.typeId.startsWith (entry.guiTypeId + ".") && entry.guiTypeId.length() > best.length())
                best = entry.guiTypeId;
        if (best.isEmpty())
        {
            const auto name = d.displayName.upToFirstOccurrenceOf (" - ", false, false).trim();
            for (const auto& entry : aquanode::plugins::catalog())
                if (entry.name.equalsIgnoreCase (name))
                    return entry.guiTypeId;
        }
        return best;
    }
    int pluginKind (const juce::String& id, aquanode::ModuleSection section)
    {
        static const juce::StringArray utilityIds { "noteadder", "precisionutility", "fruitgui", "aquanode", "spectralcompare", "ecosee" };
        if (utilityIds.contains (id) || section == aquanode::ModuleSection::Utility) return 2;
        return section == aquanode::ModuleSection::Effect || section == aquanode::ModuleSection::Filter ? 1 : 0;
    }

    juce::var descriptorJson (const aquanode::ModuleDescriptor& d)
    {
        auto o = obj();
        put (o, "type", d.typeId); put (o, "name", d.displayName); put (o, "desc", d.description);
        put (o, "section", (int) d.section); put (o, "family", (int) d.family); put (o, "order", d.sidebarOrder);
        put (o, "colour", d.colour().toDisplayString (false));
        if (! d.listedInSidebar) put (o, "unlisted", true);
        if (d.listedWithPlugin.isNotEmpty()) put (o, "withPlugin", d.listedWithPlugin);
        if (d.searchKeywords.isNotEmpty()) put (o, "keywords", d.searchKeywords);
        if (d.listedAfter.isNotEmpty()) put (o, "after", d.listedAfter);
        if (d.isPluginModule()) { put (o, "plugin", true); put (o, "pluginOf", pluginOfModule (d)); }
        put (o, "group", sidebar_groups::groupOf (d));
        juce::Array<juce::var> socks, params;
        for (auto& s : d.sockets) socks.add (socketJson (s));
        for (auto& p : d.params) params.add (paramJson (p));
        put (o, "sockets", socks); put (o, "params", params);
        if (! d.rowSections.empty())
        {
            auto rs = obj();
            for (auto& [row, title] : d.rowSections) put (rs, juce::String (row), title);
            put (o, "rowSections", rs);
        }
        if (d.extraSection.isNotEmpty()) put (o, "extraSection", d.extraSection);
        return o;
    }

    juce::var patchJson()
    {
        auto o = obj();
        put (o, "name", proc->patchName);
        put (o, "bpm", proc->patchBpm.load());
        put (o, "keepLoops", proc->getKeepLoopsAudible());
        put (o, "samples24", aquanode::samples24());
        put (o, "halfRate", aquanode::halfRateEnabled().load());
        juce::Array<juce::var> mods, cables, knobs;
        for (int id : proc->getModuleIds())
        {
            auto* inst = proc->getInstance (id);
            if (inst == nullptr || inst->dsp == nullptr) continue;
            auto m = obj();
            const auto& d = inst->descriptor();
            put (m, "id", id); put (m, "type", d.typeId);
            put (m, "x", inst->position.x); put (m, "y", inst->position.y);
            if (inst->collapsed) put (m, "collapsed", true);
            // (7.5.5) the sockets the card does not show now (the Multipart Sampler's: a slice's come and go with it)
            juce::StringArray away;
            for (auto& s : d.sockets) if (! s.hidden && ! inst->dsp->showsSocket (s)) away.add (s.id);
            if (! away.isEmpty()) put (m, "away", away.joinIntoString (" "));
            if (const int pw = inst->dsp->preferredModuleWidth(); pw > 0) put (m, "w", pw);
            // the card's own panel (createExtraContentComponent), drawn by the engine (aq_frames)
            if (const int xh = inst->dsp->extraContentHeight(); xh > 0) put (m, "xh", xh);
            if (inst->descriptor().extraSection.isNotEmpty()) put (m, "xs", inst->descriptor().extraSection);
            if (! inst->customColour.isTransparent()) put (m, "colour", inst->customColour.toDisplayString (false));
            auto ps = obj();
            for (int i = 0; i < (int) d.params.size(); ++i)
                put (ps, d.params[(size_t) i].id, inst->dsp->getParameterBase (i));
            put (m, "params", ps);
            const auto suffix = inst->dsp->titleSuffix();
            if (suffix.isNotEmpty()) put (m, "suffix", suffix);
            mods.add (m);
        }
        for (auto& c : proc->getCables())
        {
            auto e = obj();
            put (e, "from", c.fromModule); put (e, "fs", c.fromSocket); put (e, "to", c.toModule); put (e, "ts", c.toSocket);
            cables.add (e);
        }
        for (auto& c : proc->getParamCables())
        {
            auto e = obj();
            put (e, "from", c.fromModule); put (e, "fs", c.fromSocket); put (e, "to", c.toModule); put (e, "p", c.paramId);
            put (e, "depth", c.depth); put (e, "bi", c.bipolar);
            knobs.add (e);
        }
        put (o, "modules", mods); put (o, "cables", cables); put (o, "knobs", knobs);
        return o;
    }

    juce::MemoryBlock snapshot() { juce::MemoryBlock mb; proc->getStateInformation (mb); return mb; }
    void pushUndo() { proc->noteEdit(); undoSteps.push_back (snapshot()); if (undoSteps.size() > 64) undoSteps.erase (undoSteps.begin()); redoSteps.clear(); }
    void restore (const juce::MemoryBlock& mb)
    {
        const auto name = proc->patchName;   // (the state does not carry the name)
        proc->setStateInformation (mb.getData(), (int) mb.getSize());
        proc->patchName = name;
    }
}

extern "C"
{
EMSCRIPTEN_KEEPALIVE int aq_init (double sr, int blockSize)
{
    sampleRate = sr; maxBlock = juce::jmax (16, blockSize);
    if (juceInit == nullptr) juceInit = std::make_unique<juce::ScopedJuceInitialiser_GUI>();
    proc = std::make_unique<AquanodeModularAudioProcessor>();
    proc->setPlayConfigDetails (2, 2, sr, maxBlock);
    proc->setPlayHead (&playHead);
    proc->prepareToPlay (sr, maxBlock);
    buffer.setSize (2, maxBlock);
    outL.assign ((size_t) maxBlock, 0.0f); outR.assign ((size_t) maxBlock, 0.0f);
    inL.assign ((size_t) maxBlock, 0.0f);  inR.assign ((size_t) maxBlock, 0.0f);
    midi.ensureSize (4096);
    juce::juce_wasmPumpMessages (1000);
    return (int) aquanode::ModuleFactory::instance().all().size();
}

EMSCRIPTEN_KEEPALIVE float* aq_out (int ch) { return ch == 0 ? outL.data() : outR.data(); }
EMSCRIPTEN_KEEPALIVE float* aq_in (int ch)  { return ch == 0 ? inL.data() : inR.data(); }

EMSCRIPTEN_KEEPALIVE void aq_midi (int b0, int b1, int b2, int offset)
{
    const juce::uint8 bytes[3] { (juce::uint8) b0, (juce::uint8) b1, (juce::uint8) b2 };
    const int len = juce::MidiMessage::getMessageLengthFromFirstByte (bytes[0]);
    midi.addEvent (bytes, len, juce::jlimit (0, maxBlock - 1, offset));
}

EMSCRIPTEN_KEEPALIVE void aq_process (int n)
{
    if (proc == nullptr) return;
    n = juce::jlimit (1, maxBlock, n);
    buffer.setSize (2, n, false, false, true);
    buffer.copyFrom (0, 0, inL.data(), n);
    buffer.copyFrom (1, 0, inR.data(), n);
    proc->processBlock (buffer, midi);
    if (playHead.playing) playHead.samples += n;
    midi.clear();
    std::memcpy (outL.data(), buffer.getReadPointer (0), sizeof (float) * (size_t) n);
    std::memcpy (outR.data(), buffer.getReadPointer (1), sizeof (float) * (size_t) n);
}

// messages posted by the engine (async updates) - the page calls this between blocks
EMSCRIPTEN_KEEPALIVE int aq_pump()
{
    juce::Timer::callPendingTimersSynchronously();   // the timers (no timer thread here)
    juce::juce_wasmRunThreadTurns();                 // the background threads' turns
    return juce::juce_wasmPumpMessages (64);
}

EMSCRIPTEN_KEEPALIVE const char* aq_registry()
{
    juce::Array<juce::var> all;
    for (auto& r : aquanode::ModuleFactory::instance().all())
        all.add (descriptorJson (r.descriptor));
    auto o = obj();
    juce::Array<juce::var> sections;
    for (auto s : aquanode::allSections())
    {
        auto so = obj();
        put (so, "id", (int) s);
        put (so, "colour", aquanode::sectionColour (s).toDisplayString (false));
        sections.add (so);
    }
    juce::Array<juce::var> cat;
    for (const auto& e : aquanode::plugins::catalog())
    {
        auto c = obj();
        put (c, "id", e.id); put (c, "name", e.name); put (c, "gui", e.guiTypeId);
        if (auto* reg = aquanode::ModuleFactory::instance().find (e.guiTypeId)) put (c, "kind", pluginKind (e.id, reg->descriptor.section));
        else put (c, "missing", true);
        if (e.hasPatchVersion()) put (c, "hasPatch", true);
        if (e.thirdParty) put (c, "thirdParty", true);
        if (! e.listedInSidebar) put (c, "unlisted", true);
        cat.add (c);
    }
    put (o, "catalog", cat);
    juce::Array<juce::var> gens, fx, cur;
    for (const auto& g : aquanode::presets::generators())
    {
        auto c = obj();
        put (c, "id", g.id); put (c, "label", g.label); put (c, "title", g.tooltipTitle); put (c, "body", g.tooltipBody);
        gens.add (c);
    }
    for (const auto& e : aquanode::presets::effectAdders())
    {
        auto c = obj();
        put (c, "id", e.id); put (c, "label", e.label); put (c, "body", e.tooltipBody);
        fx.add (c);
    }
    for (int i = 0; i < aquanode::presets::curatedPresetCount(); ++i)
        cur.add (aquanode::presets::curatedPresetName (i));
    put (o, "generators", gens); put (o, "effects", fx); put (o, "curated", cur);
    juce::Array<juce::var> mh;
    for (auto& h : aqweb::moduleHooks()) for (auto& t : h.typeIds) mh.add (t);
    put (o, "moduleHooks", mh);
    put (o, "modules", all); put (o, "sections", sections);
    put (o, "plugins", aquanode::pluginSectionColour().toDisplayString (false));
    put (o, "presets", aquanode::presetSectionColour().toDisplayString (false));
    return hand (o);
}

// the descriptor as it is once a live instance completed it (plugin modules)
EMSCRIPTEN_KEEPALIVE const char* aq_descriptor (const char* typeId)
{
    if (auto* r = aquanode::ModuleFactory::instance().find (juce::String::fromUTF8 (typeId)))
        return hand (descriptorJson (r->descriptor));
    return hand (juce::String ("null"));
}

EMSCRIPTEN_KEEPALIVE const char* aq_patch() { return hand (patchJson()); }

EMSCRIPTEN_KEEPALIVE void aq_param (int id, const char* pid, float value)
{
    if (auto* inst = proc->getInstance (id))
        if (inst->dsp != nullptr)
        {
            const auto p = juce::String::fromUTF8 (pid);
            inst->dsp->setParameter (p, value);
            proc->noteEdit();
            if (auto* spec = inst->descriptor().findParam (p); spec != nullptr && spec->affectsRouting)
                proc->routingChanged();
        }
}

// the effective (modulated) values of a module's knobs, for the moving rings
EMSCRIPTEN_KEEPALIVE const char* aq_live()
{
    auto o = obj();
    for (int id : proc->getModuleIds())
    {
        auto* inst = proc->getInstance (id);
        if (inst == nullptr || inst->dsp == nullptr) continue;
        juce::Array<juce::var> vals;
        const auto& d = inst->descriptor();
        bool any = false;
        for (auto& pc : proc->getParamCables())
            if (pc.toModule == id)
                for (int i = 0; i < (int) d.params.size(); ++i)
                    if (d.params[(size_t) i].id == pc.paramId) { vals.add (juce::Array<juce::var> { i, inst->dsp->param (i) }); any = true; }
        const auto suffix = inst->dsp->titleSuffix();
        if (any || suffix.isNotEmpty())
        {
            auto m = obj();
            if (any) put (m, "v", vals);
            if (suffix.isNotEmpty()) put (m, "s", suffix);
            put (o, juce::String (id), m);
        }
    }
    return hand (o);
}

// one command as JSON; the answer as JSON
// ---------------------------------------------------------------- modules whose card panel loads files
namespace
{
    const bool bridgeModuleHooks = []
    {
        using namespace aqweb;
        addModuleHooks ({ { "fx.convolver" },
            [] (aquanode::SynthModule& m) -> juce::var
            {
                auto* c = dynamic_cast<ConvolverModule*> (&m); if (c == nullptr) return {};
                juce::Array<juce::var> secs;
                secs.add (section ("button", "load", "Load an impulse response…"));
                secs.add (section ("button", "clear", "Clear"));
                auto v = c->view();
                juce::String st = c->isLoading() ? juce::String ("Loading…")
                                : v != nullptr && v->name.isNotEmpty() ? v->name + " (" + juce::String (v->seconds, 2) + " s)" : juce::String ("No impulse response loaded");
                if (c->lastError().isNotEmpty()) st = c->lastError();
                return described (secs, st);
            },
            [] (aquanode::SynthModule& m, const juce::String& a, const juce::var&, const juce::MemoryBlock&, const juce::String&) -> juce::String
            {
                auto* c = dynamic_cast<ConvolverModule*> (&m); if (c == nullptr) return "!";
                if (a == "load") { c->openChooser(); return {}; }
                if (a == "clear") { c->clearIR(); return "Cleared"; }
                return "!unknown action";
            } });
        addModuleHooks ({ { "fx.irforge" },
            [] (aquanode::SynthModule& m) -> juce::var
            {
                auto* c = dynamic_cast<IRForgeModule*> (&m); if (c == nullptr) return {};
                juce::Array<juce::var> secs;
                secs.add (section ("button", "load", "Load a source sound…"));
                secs.add (section ("button", "record", "Record / Stop (from its input)"));
                secs.add (section ("button", "clear", "Clear"));
                auto v = c->sourceInfo();
                return described (secs, v != nullptr && v->name.isNotEmpty() ? v->name + " (" + juce::String (v->seconds, 2) + " s)" : juce::String ("No source yet"));
            },
            [] (aquanode::SynthModule& m, const juce::String& a, const juce::var&, const juce::MemoryBlock&, const juce::String&) -> juce::String
            {
                auto* c = dynamic_cast<IRForgeModule*> (&m); if (c == nullptr) return "!";
                if (a == "load") { c->openSourceChooser(); return {}; }
                if (a == "record") { c->toggleRecording(); return "Recording toggled"; }
                if (a == "clear") { c->clearAll(); return "Cleared"; }
                return "!unknown action";
            } });
        addModuleHooks ({ { "util.pianoroll" },
            [] (aquanode::SynthModule& m) -> juce::var
            {
                if (dynamic_cast<PianoRollModule*> (&m) == nullptr) return {};
                juce::Array<juce::var> secs;
                secs.add (section ("button", "import", "Import a MIDI file…"));
                secs.add (section ("button", "export", "Export as a MIDI file"));
                return described (secs);
            },
            [] (aquanode::SynthModule& m, const juce::String& a, const juce::var&, const juce::MemoryBlock&, const juce::String&) -> juce::String
            {
                auto* c = dynamic_cast<PianoRollModule*> (&m); if (c == nullptr) return "!";
                if (a == "import") { c->chooseAndImportMidi(); return {}; }
                if (a == "export") { c->chooseAndExportMidi(); return {}; }
                return "!unknown action";
            } });
        return true;
    }();

    // save choosers are answered at once with a file here; when it has been written, the page downloads it
    struct Watched { juce::File file; juce::int64 lastSize = -1; double since = 0; };
    std::vector<Watched> watched;
    juce::StringArray pendingDownloads;
}

// the engine's requests for the page (a file to choose, a menu, a message, a file to download) - polled by the host
EMSCRIPTEN_KEEPALIVE const char* aq_events()
{
    juce::StringArray out;
    for (auto& e : juce::juce_wasmTakeEvents())
    {
        auto v = juce::JSON::parse (e);
        if (v["type"].toString() == "chooser" && (bool) v["save"])
        {
            auto dir = juce::File ("/aquanode/Downloads"); dir.createDirectory();
            juce::String name = juce::File::createLegalFileName (v["name"].toString());
            if (name.isEmpty()) name = juce::File::createLegalFileName (v["title"].toString().fromFirstOccurrenceOf (" ", false, false));
            if (name.isEmpty()) name = "file";
            const auto pat = v["filters"].toString().upToFirstOccurrenceOf (";", false, false).trim();
            if (! name.containsChar ('.') && pat.startsWith ("*.") && pat.length() > 2) name << pat.substring (1);
            auto f = dir.getChildFile (name);
            f.deleteFile();
            juce::juce_wasmFinishChooser ((int) v["serial"], { f.getFullPathName() });
            watched.push_back ({ f, -1, juce::Time::getMillisecondCounterHiRes() });
            juce::juce_wasmRunThreadTurns();
            juce::juce_wasmPumpMessages (256);
            continue;
        }
        out.add (e);
    }
    const double now = juce::Time::getMillisecondCounterHiRes();
    for (size_t i = 0; i < watched.size();)
    {
        auto& w = watched[i];
        const auto size = w.file.existsAsFile() ? w.file.getSize() : (juce::int64) -1;
        if (size > 0 && size == w.lastSize)
        {
            auto e = obj(); put (e, "type", "download"); put (e, "path", w.file.getFullPathName()); put (e, "name", w.file.getFileName());
            out.add (juce::JSON::toString (e, true));
            watched.erase (watched.begin() + (long) i);
            continue;
        }
        w.lastSize = size;
        if (now - w.since > 120000.0) { watched.erase (watched.begin() + (long) i); continue; }
        ++i;
    }
    if (out.isEmpty() && watched.empty()) return nullptr;
    if (out.isEmpty()) return nullptr;
    return hand ("[" + out.joinIntoString (",") + "]");
}
EMSCRIPTEN_KEEPALIVE int aq_watching() { return (int) watched.size(); }

// ---------------------------------------------------------------- the cards' own panels, drawn by the engine
// Each card with a panel of its own (the Piano Roll's editor, a waveform, a plugin's window ...) gets that
// component made here, as the app's card makes it, on a window of its own (juce_Headless_wasm.cpp); the page
// asks for what changed in it (aq_frames) and passes the pointer and keys on (aq_panel_mouse / aq_panel_key).
namespace
{
    struct Panel
    {
        aquanode::SynthModule* dsp = nullptr;
        std::unique_ptr<juce::Component> comp;
        bool none = false;            // the module has no panel
        juce::Component* lent = nullptr;   // a plugin's editor shown alone at its own size ("full")
    };
    std::map<juce::String, Panel> panels;   // "<module id>" or "<module id>:full"
    bool patchTouched = false;              // a panel moved knobs or changed the patch: the page reads it again

    void dropPanels()
    {
        for (auto& [k, p] : panels)
            if (p.lent != nullptr)
                if (auto c = panels.find (k.upToFirstOccurrenceOf (":", false, false)); c != panels.end())
                    if (auto* l = dynamic_cast<aquanode::plugins::PluginEditorLender*> (c->second.comp.get()))
                    { p.lent->removeFromDesktop(); l->returnEditor(); p.lent = nullptr; }
        panels.clear();
    }

    Panel* panelFor (const juce::String& key, int w, int h)
    {
        const bool full = key.endsWith (":full");
        const int id = key.upToFirstOccurrenceOf (":", false, false).getIntValue();
        auto* inst = proc->getInstance (id);
        if (inst == nullptr || inst->dsp == nullptr) { panels.erase (key); return nullptr; }
        auto it = panels.find (key);
        if (it != panels.end() && it->second.dsp != inst->dsp.get()) { panels.erase (it); it = panels.end(); }
        if (it == panels.end())
        {
            Panel p; p.dsp = inst->dsp.get();
            if (full)
            {
                // the plugin's own editor at its own size, off its card
                auto* card = panelFor (juce::String (id), 400, 300);
                auto* lender = card != nullptr ? dynamic_cast<aquanode::plugins::PluginEditorLender*> (card->comp.get()) : nullptr;
                p.lent = lender != nullptr ? lender->lendEditor() : nullptr;
                if (p.lent == nullptr) p.none = true;
                else { p.lent->addToDesktop (0); p.lent->setVisible (true); }
            }
            else
            {
                p.comp = p.dsp->createExtraContentComponent();
                if (p.comp == nullptr) p.none = true;
                else
                {
                    if (auto* l = dynamic_cast<aquanode::ExtraContentParamListener*> (p.comp.get()))
                    {
                        l->paramsChangedByContent = [] { patchTouched = true; };
                        l->paramValuesChangedByContent = [] { patchTouched = true; };
                        l->patchValuesChangedByContent = [] (bool) { patchTouched = true; };
                    }
                    if (auto* r = dynamic_cast<aquanode::plugins::PatchEditRequester*> (p.comp.get()))
                        r->requestPatchEdit = [id] (std::function<void (AquanodeModularAudioProcessor&, int)> edit)
                        {
                            juce::MessageManager::callAsync ([id, edit] { if (proc != nullptr && edit) { edit (*proc, id); patchTouched = true; } });
                        };
                    p.comp->setBounds (0, 0, juce::jmax (1, w), juce::jmax (1, h));
                    p.comp->addToDesktop (0);
                    p.comp->setVisible (true);
                }
            }
            it = panels.emplace (key, std::move (p)).first;
        }
        auto& p = it->second;
        if (! full && p.comp != nullptr && (p.comp->getWidth() != w || p.comp->getHeight() != h) && w > 0 && h > 0)
            p.comp->setSize (w, h);
        return &p;
    }

    juce::Component* panelComponent (Panel& p) { return p.lent != nullptr ? p.lent : p.comp.get(); }
}

// the panels the page shows: [{key, w, h, s, full, draw}]; keeps those, drops the others; draws what changed
// in the ones to draw (within a few milliseconds) into one block of RGBA rows
EMSCRIPTEN_KEEPALIVE const char* aq_frames (const char* json)
{
    const auto v = juce::JSON::parse (juce::String::fromUTF8 (json));
    juce::StringArray keep;
    if (auto* a = v["list"].getArray()) for (auto& e : *a) keep.add (e["key"].toString());
    for (auto it = panels.begin(); it != panels.end();)
    {
        if (! keep.contains (it->first) && ! it->first.endsWith (":full")) { it = panels.erase (it); continue; }
        if (! keep.contains (it->first) && it->second.lent != nullptr)
        {
            if (auto c = panels.find (it->first.upToFirstOccurrenceOf (":", false, false)); c != panels.end())
                if (auto* l = dynamic_cast<aquanode::plugins::PluginEditorLender*> (c->second.comp.get()))
                { it->second.lent->removeFromDesktop(); l->returnEditor(); }
            it = panels.erase (it); continue;
        }
        ++it;
    }
    blob.reset();
    juce::MemoryOutputStream out (blob, false);
    juce::Array<juce::var> frames;
    const double t0 = juce::Time::getMillisecondCounterHiRes(), budget = (double) v.getProperty ("budget", 6.0);
    if (auto* a = v["list"].getArray())
        for (auto& e : *a)
        {
            auto* p = panelFor (e["key"].toString(), (int) e["w"], (int) e["h"]);
            auto f = obj(); put (f, "key", e["key"]);
            if (p == nullptr || p->none) { put (f, "none", true); frames.add (f); continue; }
            auto* c = panelComponent (*p);
            put (f, "cw", c->getWidth()); put (f, "ch", c->getHeight());
            if (! (bool) e["draw"] || juce::Time::getMillisecondCounterHiRes() - t0 > budget) { frames.add (f); continue; }
            juce::MemoryBlock px; juce::Rectangle<int> area;
            if (juce::juce_wasmPeerRender (c->getPeer(), (float) (double) e.getProperty ("s", 1.0), (bool) e["full"], px, area))
            {
                put (f, "x", area.getX()); put (f, "y", area.getY()); put (f, "w", area.getWidth()); put (f, "h", area.getHeight());
                const float sc = (float) (double) e.getProperty ("s", 1.0);
                put (f, "pw", juce::jmax (1, juce::roundToInt ((float) area.getRight() * sc) - juce::roundToInt ((float) area.getX() * sc)));
                put (f, "ph", juce::jmax (1, juce::roundToInt ((float) area.getBottom() * sc) - juce::roundToInt ((float) area.getY() * sc)));
                put (f, "at", (int) out.getPosition()); out.write (px.getData(), px.getSize());
            }
            frames.add (f);
        }
    out.flush();
    auto o = obj(); put (o, "frames", frames); put (o, "size", (int) blob.getSize());
    if (patchTouched) { patchTouched = false; put (o, "touched", true); }
    return hand (o);
}
EMSCRIPTEN_KEEPALIVE int aq_panel_mouse (const char* key, int kind, float x, float y, int mods, float wx, float wy, int touchIndex, int touch)
{
    auto it = panels.find (juce::String::fromUTF8 (key));
    if (it == panels.end() || it->second.none) return 0;
    auto* c = panelComponent (it->second);
    juce::juce_wasmPeerMouse (c->getPeer(), kind, x, y, mods, wx, wy, touchIndex, touch != 0);
    juce::juce_wasmPumpMessages (64);
    // whether the panel now takes typing (a text field has the focus)
    auto* f = juce::Component::getCurrentlyFocusedComponent();
    return f != nullptr && (c == f || c->isParentOf (f)) && dynamic_cast<juce::TextEditor*> (f) != nullptr ? 1 : 0;
}
EMSCRIPTEN_KEEPALIVE int aq_panel_key (const char* key, int keyCode, int mods, int ch)
{
    auto it = panels.find (juce::String::fromUTF8 (key));
    if (it == panels.end() || it->second.none) return 0;
    const bool used = juce::juce_wasmPeerKey (panelComponent (it->second)->getPeer(), keyCode, mods, (juce::juce_wchar) ch);
    juce::juce_wasmPumpMessages (64);
    return used ? 1 : 0;
}
// the key codes the page maps its keys to (juce::KeyPress's, which differ by platform)
EMSCRIPTEN_KEEPALIVE const char* aq_keycodes()
{
    auto o = obj();
    put (o, "Backspace", juce::KeyPress::backspaceKey); put (o, "Delete", juce::KeyPress::deleteKey); put (o, "Enter", juce::KeyPress::returnKey);
    put (o, "Escape", juce::KeyPress::escapeKey); put (o, "Tab", juce::KeyPress::tabKey); put (o, "ArrowLeft", juce::KeyPress::leftKey);
    put (o, "ArrowRight", juce::KeyPress::rightKey); put (o, "ArrowUp", juce::KeyPress::upKey); put (o, "ArrowDown", juce::KeyPress::downKey);
    put (o, "Home", juce::KeyPress::homeKey); put (o, "End", juce::KeyPress::endKey); put (o, "PageUp", juce::KeyPress::pageUpKey);
    put (o, "PageDown", juce::KeyPress::pageDownKey); put (o, " ", juce::KeyPress::spaceKey);
    return hand (o);
}

// a hook's answer into the reply: '!' an error, '@' a file to download, '#' JSON state, else a status line
static void replyTo (juce::var& ok, const juce::String& st)
{
    if (st.startsWithChar ('!')) put (ok, "fail", st.substring (1));
    else if (st.startsWithChar ('#')) put (ok, "state", juce::JSON::parse (st.substring (1)));
    else if (st.startsWithChar ('@'))
    {
        const juce::File f (st.substring (1));
        blob.reset();
        if (f.loadFileAsData (blob)) { put (ok, "blobSize", (int) blob.getSize()); put (ok, "fileName", f.getFileName()); put (ok, "name", "Saved " + f.getFileName()); }
        else put (ok, "fail", "nothing to save");
    }
    else if (st.isNotEmpty()) put (ok, "name", st);
}

// ---------------------------------------------------------------- the plugin on a card
// the processor a card plays: a plugin card's own, or the one a Random Plugin Preset module holds
static juce::AudioProcessor* pluginOf (int id, juce::String& pluginId, aquanode::SynthModule** module = nullptr)
{
    auto* inst = proc->getInstance (id);
    if (inst == nullptr || inst->dsp == nullptr) return nullptr;
    if (module != nullptr) *module = inst->dsp.get();
    if (auto* h = dynamic_cast<aquanode::plugins::HostedPluginModule*> (inst->dsp.get())) { pluginId = h->getSpec().pluginId; return h->getPlugin(); }
    if (auto* r = dynamic_cast<aquanode::plugins::randompreset::PluginPresetHolder*> (inst->dsp.get())) { pluginId = r->heldPluginId(); return r->heldPlugin(); }
    return nullptr;
}
static juce::var stringsJson (const juce::StringArray& a) { juce::Array<juce::var> v; for (auto& x : a) v.add (x); return v; }
static juce::var pluginInfoJson (int id)
{
    auto o = obj();
    juce::String pid;
    aquanode::SynthModule* module = nullptr;
    auto* p = pluginOf (id, pid, &module);
    if (module != nullptr)
    {
        auto r = aqweb::randomPresetModuleDescribe (module);
        if (! r.isVoid()) put (o, "rpm", r);
    }
    if (p == nullptr)
    {
        // a regular module with a panel of its own (Convolver, Drum Pads, Filter Table, Microtuning ...)
        if (auto* inst = proc->getInstance (id))
            if (auto* h = aqweb::findModuleHooks (inst->descriptor().typeId); h != nullptr && module != nullptr)
            {
                auto d = h->describe (*module);
                if (! d.isVoid()) { put (o, "hooks", d); put (o, "name", inst->descriptor().displayName); put (o, "module", true); }
            }
        return o;
    }
    put (o, "pluginId", pid);
    put (o, "name", p->getName());
    const int np = p->getNumPrograms();
    if (np > 1)
    {
        juce::Array<juce::var> progs;
        for (int i = 0; i < np; ++i) progs.add (p->getProgramName (i));
        put (o, "programs", progs); put (o, "program", p->getCurrentProgram());
    }
    if (auto* s = aquanode::plugins::randompreset::find (pid))
    {
        const auto& l = aquanode::plugins::randompreset::listsOf (*s);
        auto rnd = obj();
        put (rnd, "kinds", stringsJson (l.kinds)); put (rnd, "kindHeadings", stringsJson (l.kindHeadings)); put (rnd, "kind", l.defaultKind);
        put (rnd, "genres", stringsJson (l.genres)); put (rnd, "genre", l.defaultGenre);
        put (rnd, "engines", stringsJson (l.engines)); put (rnd, "engine", l.defaultEngine);
        put (o, "random", rnd);
        if (s->presetData != nullptr) put (o, "saveExt", s->presetExtension);
    }
    if (auto* h = aqweb::findHooks (pid))
    {
        auto d = h->describe (*p);
        if (! d.isVoid()) put (o, "hooks", d);
    }
    put (o, "nParams", p->getParameters().size());
    return o;
}
static juce::var pluginParamsJson (juce::AudioProcessor& p)
{
    // each parameter's group: the top-level group it sits in
    std::map<const juce::AudioProcessorParameter*, juce::String> groupOf;
    for (auto* node : p.getParameterTree())
        if (auto* g = node->getGroup())
            for (auto* q : g->getParameters (true)) groupOf[q] = g->getName();
    juce::Array<juce::var> out;
    const auto& all = p.getParameters();
    for (int i = 0; i < all.size(); ++i)
    {
        auto* q = all[i];
        const auto name = q->getName (48);
        if (name.isEmpty()) continue;
        auto e = obj();
        put (e, "i", i); put (e, "n", name);
        const float v = q->getValue();
        put (e, "v", v); put (e, "t", q->getText (v, 24)); put (e, "d", q->getDefaultValue());
        const auto lab = q->getLabel(); if (lab.isNotEmpty()) put (e, "u", lab);
        const int steps = q->getNumSteps();
        if (q->isDiscrete() || q->isBoolean() || steps <= 64)
        {
            auto strs = q->getAllValueStrings();
            if (! strs.isEmpty() && strs.size() <= 64) put (e, "c", stringsJson (strs));
            else if (steps > 1 && steps <= 64) put (e, "s", steps);
        }
        if (q->isBoolean()) put (e, "b", true);
        auto it = groupOf.find (q);
        if (it != groupOf.end()) put (e, "g", it->second);
        out.add (e);
    }
    return out;
}

EMSCRIPTEN_KEEPALIVE void aq_input (const void* data, int size) { input.replaceAll (data, (size_t) juce::jmax (0, size)); }

EMSCRIPTEN_KEEPALIVE const char* aq_command (const char* json)
{
    const auto v = juce::JSON::parse (juce::String::fromUTF8 (json));
    const auto cmd = v["cmd"].toString();
    auto ok = obj();
    auto I = [&v] (const char* k) { return (int) v[k]; };
    auto S = [&v] (const char* k) { return v[k].toString(); };
    auto F = [&v] (const char* k) { return (float) (double) v[k]; };

    // what can remove or replace modules: their panels go first (the page asks for them again)
    static const juce::StringArray replacing { "remove", "init", "clear", "undo", "redo", "generate", "addEffect", "curated", "pluginPatch", "toPatch", "rpm", "keepLoops" };
    if (replacing.contains (cmd)) dropPanels();
    if (cmd == "snapshot") { pushUndo(); }
    else if (cmd == "undo")
    {
        if (! undoSteps.empty()) { redoSteps.push_back (snapshot()); restore (undoSteps.back()); undoSteps.pop_back(); }
    }
    else if (cmd == "redo")
    {
        if (! redoSteps.empty()) { undoSteps.push_back (snapshot()); restore (redoSteps.back()); redoSteps.pop_back(); }
    }
    else if (cmd == "add")
    {
        const int id = proc->addModule (S ("type"), { I ("x"), I ("y") });
        put (ok, "id", id);
    }
    else if (cmd == "remove") proc->removeModule (I ("id"));
    else if (cmd == "clone") put (ok, "id", proc->cloneModule (I ("id")));
    else if (cmd == "move") proc->setModulePosition (I ("id"), { I ("x"), I ("y") });
    else if (cmd == "collapse") { if (auto* inst = proc->getInstance (I ("id"))) inst->collapsed = (bool) v["on"]; }
    else if (cmd == "cable") put (ok, "ok", proc->addCable (I ("from"), S ("fs"), I ("to"), S ("ts")));
    else if (cmd == "uncable") proc->removeCable (I ("index"));
    else if (cmd == "knob")
    {
        const bool added = proc->addParamCable (I ("from"), S ("fs"), I ("to"), S ("p"), v.hasProperty ("depth") ? F ("depth") : 0.25f);
        put (ok, "ok", added);
    }
    else if (cmd == "unknob") proc->removeParamCable (I ("index"));
    else if (cmd == "depth") proc->setParamCableDepth (I ("index"), F ("v"));
    else if (cmd == "bipolar") proc->setParamCableBipolar (I ("index"), (bool) v["on"]);
    else if (cmd == "init") proc->initializePatch();
    else if (cmd == "clear") proc->generatePatch ([] (AquanodeModularAudioProcessor&) { return juce::String ("Empty"); });   // (as the app's)
    else if (cmd == "bpm") proc->patchBpm.store (juce::jlimit (20.0, 999.0, (double) v["v"]));
    else if (cmd == "keepLoops") proc->setKeepLoopsAudible ((bool) v["on"]);
    else if (cmd == "halfRate")      // (7.6.0) as the app's CPU > Process 96 kHz modules at 48 kHz
    {
        juce::PropertiesFile::Options o;
        o.applicationName = "Aquanode Modular"; o.filenameSuffix = ".settings"; o.folderName = "Aquanode Modular";
        o.storageFormat = juce::PropertiesFile::storeAsXML;
        juce::PropertiesFile file (o);
        const bool on = (bool) v["on"];
        if (on) file.setValue ("audio.halfrate", true); else file.removeValue ("audio.halfrate");
        file.saveIfNeeded();
        aquanode::halfRateEnabled().store (on);
    }
    else if (cmd == "samples24")
    {
        // (7.5.5) in the settings file as the app has it: an engine inside this one reads it there. The page keeps it for the next visit
        juce::PropertiesFile::Options o;
        o.applicationName = "Aquanode Modular"; o.filenameSuffix = ".settings"; o.folderName = "Aquanode Modular";
        o.storageFormat = juce::PropertiesFile::storeAsXML;
        juce::PropertiesFile file (o);
        const bool on = (bool) v["on"];
        if (on) file.setValue ("patch.samples24", true); else file.removeValue ("patch.samples24");
        file.saveIfNeeded();
        aquanode::samples24Enabled().store (on);
    }
    else if (cmd == "name") proc->patchName = S ("v");
    else if (cmd == "button")
    {
        if (auto* inst = proc->getInstance (I ("id")))
            if (inst->dsp != nullptr) inst->dsp->uiButtonClicked (S ("p"));
    }
    else if (cmd == "allOff")
    {
        for (int ch = 1; ch <= 16; ++ch) { midi.addEvent (juce::MidiMessage::allNotesOff (ch), 0); midi.addEvent (juce::MidiMessage::allSoundOff (ch), 0); }
    }
    else if (cmd == "mpe") proc->mpeEnabled.store ((bool) v["on"]);
    else if (cmd == "transport")
    {
        playHead.used = true;
        if (v.hasProperty ("play")) playHead.playing = (bool) v["play"];
        if ((bool) v["rewind"]) playHead.samples = 0;
        put (ok, "playing", playHead.playing);
    }
    else if (cmd == "probe")
    {
        // (debugging) every module's lane and the loudest of its outputs in the last block
        juce::Array<juce::var> out;
        for (int id : proc->getModuleIds())
            if (auto* inst = proc->getInstance (id))
            {
                float mx = 0.0f;
                for (auto& f : inst->outBuf) mx = juce::jmax (mx, std::abs (f[0]), std::abs (f[1]));
                for (auto& f : inst->outV) mx = juce::jmax (mx, std::abs (f[0]), std::abs (f[1]));
                auto e = obj();
                put (e, "id", id); put (e, "type", inst->descriptor().typeId); put (e, "perVoice", inst->perVoice);
                put (e, "out", mx); put (e, "nOut", (int) inst->outBuf.size()); put (e, "nOutV", (int) inst->outV.size());
                out.add (e);
            }
        put (ok, "probe", out);
    }
    else if (cmd == "generate")
    {
        if (auto* g = aquanode::presets::findGenerator (S ("id")))
            if (g->random != nullptr)
            {
                auto build = g->random ((juce::uint32) (juce::int64) v["seed"]);
                if (build != nullptr) put (ok, "name", proc->generatePatch (build));
            }
    }
    else if (cmd == "addEffect")
    {
        if (auto* e = aquanode::presets::findEffectAdder (S ("id")))
        {
            if (v.hasProperty ("anchor")) aquanode::presets::setQuickAddAnchor (I ("anchor"));
            put (ok, "name", e->apply (*proc, (juce::uint32) (juce::int64) v["seed"]));
        }
    }
    else if (cmd == "curated") put (ok, "name", aquanode::presets::loadCuratedPreset (*proc, I ("index")));
    else if (cmd == "pluginPatch") put (ok, "name", aquanode::plugins::addPatchVersion (*proc, S ("id"), juce::File(), (bool) v["replace"]));
    else if (cmd == "toPatch") put (ok, "name", aquanode::plugins::convertGuiToPatch (*proc, I ("id")));
    // the plugin on a card: its sounds, files, parameters (see WebHooks.cpp)
    else if (cmd == "pluginInfo") put (ok, "info", pluginInfoJson (I ("id")));
    // the page's answers to the engine's file choosers and menus (aq_events)
    else if (cmd == "chooserDone")
    {
        juce::StringArray paths;
        if (auto* a = v["paths"].getArray()) for (auto& x : *a) paths.add (x.toString());
        juce::juce_wasmFinishChooser (I ("serial"), paths);
    }
    else if (cmd == "menuDone") juce::juce_wasmFinishMenu (I ("serial"), S ("path"));
    else if (cmd == "readFile")
    {
        blob.reset();
        const juce::File f (S ("path"));
        if (f.existsAsFile() && f.loadFileAsData (blob)) { put (ok, "blobSize", (int) blob.getSize()); put (ok, "fileName", f.getFileName()); }
        else put (ok, "fail", "no such file");
    }
    // a file from the page, kept where the plugins can find it again: /aquanode/Samples/<name> (a folder's
    // files keep their folders below it)
    else if (cmd == "writeFile")
    {
        auto dir = juce::File ("/aquanode/Samples");
        dir.createDirectory();
        auto f = dir;
        for (auto& part : juce::StringArray::fromTokens (S ("name"), "/", ""))
            if (part.isNotEmpty() && part != "." && part != "..") f = f.getChildFile (juce::File::createLegalFileName (part));
        f.getParentDirectory().createDirectory();
        const bool written = f.replaceWithData (input.getData(), input.getSize());
        input.reset();
        if (written) put (ok, "path", f.getFullPathName()); else put (ok, "fail", "could not write " + S ("name"));
    }
    else if (cmd.startsWith ("plugin") || cmd == "rpm")
    {
        juce::String pid;
        aquanode::SynthModule* module = nullptr;
        auto* p = pluginOf (I ("id"), pid, &module);
        if (cmd == "rpm")
        {
            put (ok, "status", aqweb::randomPresetModuleAct (module, v));
            put (ok, "info", pluginInfoJson (I ("id")));
        }
        else if (p == nullptr && cmd == "pluginAct" && module != nullptr && proc->getInstance (I ("id")) != nullptr
                 && aqweb::findModuleHooks (proc->getInstance (I ("id"))->descriptor().typeId) != nullptr)
        {
            const auto* h = aqweb::findModuleHooks (proc->getInstance (I ("id"))->descriptor().typeId);
            const auto files = aqweb::pathsOf (v["args"]);
            if (input.isEmpty() && ! files.isEmpty()) { files[0].loadFileAsData (input); v.getDynamicObject()->setProperty ("fileName", files[0].getFileName()); }
            replyTo (ok, h->act (*module, S ("action"), v["args"], input, S ("fileName")));
            input.reset();
        }
        else if (p == nullptr) put (ok, "error", "no plugin on that card");
        else if (cmd == "pluginParams") put (ok, "params", pluginParamsJson (*p));
        else if (cmd == "pluginValues")
        {
            juce::Array<juce::var> vals;
            for (auto* q : p->getParameters()) { juce::Array<juce::var> e { q->getValue(), q->getText (q->getValue(), 24) }; vals.add (e); }
            put (ok, "values", vals);
        }
        else if (cmd == "pluginSet")
        {
            const auto& all = p->getParameters();
            const int i = I ("i");
            if (juce::isPositiveAndBelow (i, all.size()))
            {
                auto* q = all[i];
                const float nv = juce::jlimit (0.0f, 1.0f, F ("v"));
                q->setValueNotifyingHost (nv);
                put (ok, "t", q->getText (q->getValue(), 24));
            }
        }
        else if (cmd == "pluginProgram") { p->setCurrentProgram (I ("index")); put (ok, "name", p->getProgramName (p->getCurrentProgram())); }
        else if (cmd == "pluginRoll")
        {
            if (auto* s = aquanode::plugins::randompreset::find (pid))
            {
                const auto seed = (juce::uint32) juce::Random::getSystemRandom().nextInt (0x7fffffff) | 1u;
                const auto name = s->roll (*p, I ("kind"), I ("genre"), I ("engine"), seed);
                put (ok, "name", name.isNotEmpty() ? name : juce::String ("Random preset"));
            }
            else put (ok, "error", "that plugin has no random presets");
        }
        else if (cmd == "pluginAct")
        {
            if (auto* h = aqweb::findHooks (pid))
            {
                // a file the page wrote first: its bytes and name for the hooks that read them
                const auto files = aqweb::pathsOf (v["args"]);
                if (input.isEmpty() && ! files.isEmpty()) { files[0].loadFileAsData (input); v.getDynamicObject()->setProperty ("fileName", files[0].getFileName()); }
                replyTo (ok, h->act (*p, S ("action"), v["args"], input, S ("fileName")));
            }
            input.reset();
        }
        else if (cmd == "pluginSave")
        {
            auto* s = aquanode::plugins::randompreset::find (pid);
            blob.reset();
            if (s != nullptr && s->presetData != nullptr && s->presetData (*p, S ("name"), blob))
            {
                put (ok, "blobSize", (int) blob.getSize()); put (ok, "ext", s->presetExtension);
            }
            else put (ok, "fail", "this plugin cannot save its sound here");
        }
        else put (ok, "error", "unknown command " + cmd);
        if (cmd != "pluginParams" && cmd != "pluginValues" && cmd != "pluginSet" && cmd != "pluginSave" && cmd != "rpm")
            put (ok, "info", pluginInfoJson (I ("id")));
    }
    else { put (ok, "error", "unknown command " + cmd); }

    juce::Timer::callPendingTimersSynchronously();
    juce::juce_wasmRunThreadTurns();
    juce::juce_wasmPumpMessages (256);
    if (! (bool) v["quiet"]) put (ok, "patch", patchJson());
    put (ok, "canUndo", ! undoSteps.empty()); put (ok, "canRedo", ! redoSteps.empty());
    return hand (ok);
}

// .aqua (zip or bare XML) or a host state blob, from the page's bytes
EMSCRIPTEN_KEEPALIVE int aq_import (const void* data, int size, const char* name)
{
    dropPanels();
    pushUndo();
    juce::MemoryInputStream in (data, (size_t) size, false);
    const bool okay = proc->importPatchFromStream (in, juce::String::fromUTF8 (name));
    juce::juce_wasmPumpMessages (1000);
    return okay ? 1 : 0;
}

// an .aqua (zip) of the patch as it is; read it with aq_blob / aq_blob_size
EMSCRIPTEN_KEEPALIVE int aq_export()
{
    juce::MemoryOutputStream out;
    const bool okay = proc->exportPatchToStream (out);
    out.flush();
    blob = out.getMemoryBlock();
    return okay ? (int) blob.getSize() : 0;
}
EMSCRIPTEN_KEEPALIVE const void* aq_blob() { return blob.getData(); }

// the whole state (for the page's autosave) and back
EMSCRIPTEN_KEEPALIVE int aq_state() { blob = snapshot(); return (int) blob.getSize(); }
EMSCRIPTEN_KEEPALIVE int aq_set_state (const void* data, int size)
{
    dropPanels();
    proc->setStateInformation (data, size);
    juce::juce_wasmPumpMessages (1000);
    return 1;
}

EMSCRIPTEN_KEEPALIVE void* aq_malloc (int n) { return std::malloc ((size_t) n); }
EMSCRIPTEN_KEEPALIVE void aq_free (void* p) { std::free (p); }
}
