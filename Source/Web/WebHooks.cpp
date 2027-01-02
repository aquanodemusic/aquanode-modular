// ============================================================================
// Aquanode Modular (Web) - what a plugin card can do on the page besides its
// knobs: pick one of the plugin's own sounds, load a file into it, press one of
// its buttons. Each section below compiles one of the app's own files (in place of it,
// in the web build only: build.py compiles this file with AQWEB_HOOK=<n> instead)
// and registers what the page may call after it. Nothing here changes the
// app's sources; the bridge includes this file for the declarations alone.
//
// describe() gives the page a list of sections:
//   { type: "select", id, label, items: [names] }             a choice the other actions read (args.sel[id])
//   { type: "list",   id, label, items: [{n, g}], cur }       picking item i calls act (id, {index: i, sel})
//   { type: "file",   id, label, accept }                     a file from the device: act (id, {sel}, bytes, name)
//   { type: "button", id, label }                             act (id, {sel})
// and an optional "status" line. act() returns a status line; one starting
// with '!' is an error, '@' a file to download, '#' JSON for the page ("state").
// ============================================================================
#include <JuceHeader.h>

namespace aquanode { class SynthModule; }

namespace aqweb
{
    struct Hooks
    {
        juce::StringArray pluginIds;
        std::function<juce::var (juce::AudioProcessor&)> describe;
        std::function<juce::String (juce::AudioProcessor&, const juce::String& action, const juce::var& args,
                                    const juce::MemoryBlock& data, const juce::String& fileName)> act;
    };

    // the same for a regular module (by type id): its card's own panel did these
    struct ModuleHooks
    {
        juce::StringArray typeIds;
        std::function<juce::var (aquanode::SynthModule&)> describe;
        std::function<juce::String (aquanode::SynthModule&, const juce::String& action, const juce::var& args,
                                    const juce::MemoryBlock& data, const juce::String& fileName)> act;
    };
    inline std::vector<ModuleHooks>& moduleHooks() { static std::vector<ModuleHooks> h; return h; }
    inline bool addModuleHooks (ModuleHooks h) { moduleHooks().push_back (std::move (h)); return true; }
    inline const ModuleHooks* findModuleHooks (const juce::String& typeId)
    {
        for (auto& h : moduleHooks()) if (h.typeIds.contains (typeId)) return &h;
        return nullptr;
    }

    inline std::vector<Hooks>& hooks() { static std::vector<Hooks> h; return h; }
    inline bool addHooks (Hooks h) { hooks().push_back (std::move (h)); return true; }
    inline const Hooks* findHooks (const juce::String& pluginId)
    {
        for (auto& h : hooks()) if (h.pluginIds.contains (pluginId)) return &h;
        return nullptr;
    }

    // small JSON helpers for the hook files
    inline juce::var jobj() { return juce::var (new juce::DynamicObject()); }
    inline void jput (juce::var& o, const juce::Identifier& k, const juce::var& v) { o.getDynamicObject()->setProperty (k, v); }
    inline juce::var section (const char* type, const juce::String& id, const juce::String& label)
    {
        auto s = jobj(); jput (s, "type", type); jput (s, "id", id); jput (s, "label", label); return s;
    }
    inline juce::var item (const juce::String& name, const juce::String& group = {})
    {
        auto o = jobj(); jput (o, "n", name); if (group.isNotEmpty()) jput (o, "g", group); return o;
    }
    inline int selOf (const juce::var& args, const char* id, int fallback = 0)
    {
        const auto s = args["sel"];
        return s.hasProperty (id) ? (int) s[id] : fallback;
    }
    // a file the plugin only reads from disk: written to the in-memory file system first
    inline juce::File tempFileFor (const juce::MemoryBlock& data, const juce::String& fileName)
    {
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("web-load");
        dir.createDirectory();
        auto f = dir.getChildFile (juce::File::createLegalFileName (fileName.isNotEmpty() ? fileName : juce::String ("file")));
        f.replaceWithData (data.getData(), data.getSize());
        return f;
    }

    // the files the page wrote for an action (bridge "writeFile"): kept in /aquanode/Samples, which the page
    // fills again from its own store when it opens, so a sampler that keeps a path finds its file later
    inline juce::Array<juce::File> pathsOf (const juce::var& args)
    {
        juce::Array<juce::File> out;
        if (auto* a = args["paths"].getArray())
            for (auto& v : *a) { juce::File f (v.toString()); if (f.existsAsFile()) out.add (f); }
        return out;
    }
    inline juce::var fileSection (const juce::String& id, const juce::String& label, const juce::String& accept, bool multiple = false)
    {
        auto s = section ("file", id, label); jput (s, "accept", accept); if (multiple) jput (s, "multiple", true); return s;
    }
    inline juce::var listSection (const juce::String& id, const juce::String& label, const juce::Array<juce::var>& items, int cur = -1)
    {
        auto s = section ("list", id, label); jput (s, "items", items); jput (s, "cur", cur); return s;
    }
    inline juce::var selectSection (const juce::String& id, const juce::String& label, const juce::StringArray& names)
    {
        auto s = section ("select", id, label); juce::Array<juce::var> v; for (auto& n : names) v.add (n); jput (s, "items", v); return s;
    }
    inline juce::var described (const juce::Array<juce::var>& secs, const juce::String& status = {})
    {
        auto o = jobj(); jput (o, "sections", secs); if (status.isNotEmpty()) jput (o, "status", status); return o;
    }
    const char* const kAudioFiles = ".wav,.aif,.aiff,.flac,.ogg";

    // the Random Plugin Preset module (its section below): its choices and Apply
    juce::var randomPresetModuleDescribe (void* synthModule);                 // null var: not that module
    juce::String randomPresetModuleAct (void* synthModule, const juce::var& args);
}

// ============================================================================ the hooks
#if ! defined (AQWEB_HOOK)
// (the bridge: the declarations above only)

#elif AQWEB_HOOK == 1   // in place of Source/Modules/SoundGeneration/Drums/DrumMorphModule.cpp
#include "Modules/SoundGeneration/Drums/DrumMorphModule.cpp"
// the Drum Morpher as in the app, plus its corners and random kits from the page
namespace
{
    const bool drumMorphWebHooks = aqweb::addModuleHooks ({ { "osc.drummorph" },
        [] (aquanode::SynthModule& m) -> juce::var
        {
            auto* d = dynamic_cast<DrumMorphModule*> (&m);
            if (d == nullptr) return {};
            using namespace aqweb;
            juce::Array<juce::var> secs;
            {
                juce::Array<juce::var> items;
                for (auto& k : DrumMorphModule::kitNames()) items.add (item (k));
                secs.add (listSection ("kit", "Random kit: four sounds of", items, d->lastKit));
            }
            static const char* names[] = { "Top left", "Top right", "Bottom left", "Bottom right" };
            juce::StringArray corners;
            for (int i = 0; i < drummorph::kCorners; ++i)
                corners.add (juce::String (names[i % 4]) + ": " + (d->corners[(size_t) i].raw.empty() ? juce::String ("empty") : d->corners[(size_t) i].name));
            secs.add (selectSection ("corner", "Corner", corners));
            secs.add (fileSection ("sample", "Load a sound into the corner (its first 10 s)", kAudioFiles));
            secs.add (section ("button", "clear", "Clear the corner"));
            return described (secs);
        },
        [] (aquanode::SynthModule& m, const juce::String& action, const juce::var& args, const juce::MemoryBlock& data, const juce::String& name) -> juce::String
        {
            auto* d = dynamic_cast<DrumMorphModule*> (&m);
            if (d == nullptr) return "!not Drum Morph";
            const int corner = juce::jlimit (0, drummorph::kCorners - 1, aqweb::selOf (args, "corner"));
            if (action == "kit") { d->loadRandomKit ((int) args["index"]); return DrumMorphModule::kitNames()[(int) args["index"]]; }
            if (action == "clear") { d->clearCorner (corner); return "Cleared"; }
            if (action == "sample")
            {
                const auto base = name.upToLastOccurrenceOf (".", false, false);
                return d->loadCornerFromStream (corner, std::make_unique<juce::MemoryInputStream> (data, true), base) ? base : juce::String ("!That sound could not be read");
            }
            return "!unknown action";
        } });
}

#elif AQWEB_HOOK == 2   // in place of Source/Modules/SoundGeneration/Drums/DrumPadModules.cpp
#include "Modules/SoundGeneration/Drums/DrumPadModules.cpp"
// the Drum Pads module as in the app, plus loading its pads' sounds from the page
namespace
{
    const bool drumPadsWebHooks = aqweb::addModuleHooks ({ { "osc.drumpads" },
        [] (aquanode::SynthModule& m) -> juce::var
        {
            auto* d = dynamic_cast<PadDrumModule*> (&m);
            if (d == nullptr) return {};
            using namespace aqweb;
            juce::Array<juce::var> secs;
            juce::StringArray pads;
            for (int i = 0; i < kPads; ++i) pads.add ("Pad " + juce::String (i + 1) + ": " + (d->currentSample (i) != nullptr ? d->padName (i) : juce::String ("empty")));
            auto sel = selectSection ("pad", "Pad", pads);
            secs.add (sel);
            secs.add (fileSection ("sample", "Load a sound onto the pad", kAudioFiles));
            secs.add (section ("button", "clear", "Clear the pad"));
            secs.add (fileSection ("many", "Load up to 16 sounds onto the empty pads", kAudioFiles, true));
            return described (secs);
        },
        [] (aquanode::SynthModule& m, const juce::String& action, const juce::var& args, const juce::MemoryBlock&, const juce::String&) -> juce::String
        {
            auto* d = dynamic_cast<PadDrumModule*> (&m);
            if (d == nullptr) return "!not Drum Pads";
            const int pad = juce::jlimit (0, kPads - 1, aqweb::selOf (args, "pad"));
            const auto files = aqweb::pathsOf (args);
            auto load = [d] (int p, const juce::File& f)
            {
                juce::MemoryBlock mb;
                if (! f.loadFileAsData (mb)) return false;
                auto s = readSampleData (std::move (mb), f.getFileNameWithoutExtension());
                if (s == nullptr) return false;
                d->loadPadSample (p, std::move (s));
                return true;
            };
            if (action == "sample")
                return ! files.isEmpty() && load (pad, files[0]) ? "Pad " + juce::String (pad + 1) + ": " + files[0].getFileNameWithoutExtension()
                                                                   : juce::String ("!That sound could not be read");
            if (action == "clear") { d->clearPadSample (pad); return "Pad " + juce::String (pad + 1) + " cleared"; }
            if (action == "many")
            {
                int p = 0, n = 0;
                for (auto& f : files)
                {
                    while (p < kPads && d->currentSample (p) != nullptr) ++p;
                    if (p >= kPads) break;
                    if (load (p, f)) ++n;
                    ++p;
                }
                return juce::String (n) + (n == 1 ? " sound loaded" : " sounds loaded");
            }
            return "!unknown action";
        } });

    // the Drum Resynthesizer: a loop, its slices, and which pad each goes onto
    const bool drumResynthWebHooks = aqweb::addModuleHooks ({ { "osc.drumresynth" },
        [] (aquanode::SynthModule& m) -> juce::var
        {
            auto* d = dynamic_cast<PadDrumModule*> (&m);
            if (d == nullptr) return {};
            using namespace aqweb;
            juce::Array<juce::var> secs;
            secs.add (fileSection ("loop", "Load a drum loop", kAudioFiles));
            juce::StringArray sens;
            for (int i = 0; i <= 10; ++i) sens.add (juce::String (i * 10) + " %");
            secs.add (selectSection ("sens", "Sensitivity (finds more or fewer hits)", sens));
            juce::StringArray slices;
            for (int i = 0; i < d->sliceCount(); ++i) slices.add ("Slice " + juce::String (i + 1));
            if (slices.isEmpty()) slices.add ("(no loop yet)");
            secs.add (selectSection ("slice", "Slice", slices));
            juce::StringArray pads;
            for (int i = 0; i < kPads; ++i) pads.add ("Pad " + juce::String (i + 1) + ": " + (d->currentSample (i) != nullptr ? d->padName (i) : juce::String ("empty")));
            secs.add (selectSection ("pad", "Pad", pads));
            secs.add (section ("button", "assign", "Put the slice on the pad"));
            secs.add (section ("button", "fill", "The first 16 slices onto the pads"));
            secs.add (section ("button", "clear", "Clear the pad"));
            return described (secs, d->loop != nullptr ? d->loop->name + ": " + juce::String (d->sliceCount()) + " slices" : juce::String ("Load a drum loop"));
        },
        [] (aquanode::SynthModule& m, const juce::String& action, const juce::var& args, const juce::MemoryBlock&, const juce::String&) -> juce::String
        {
            auto* d = dynamic_cast<PadDrumModule*> (&m);
            if (d == nullptr) return "!not the Drum Resynthesizer";
            const int pad = juce::jlimit (0, kPads - 1, aqweb::selOf (args, "pad"));
            const int slice = aqweb::selOf (args, "slice");
            const auto files = aqweb::pathsOf (args);
            if (action == "loop")
            {
                if (files.isEmpty()) return "!no file";
                juce::AudioFormatManager fm;
                fm.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (files[0]));
                if (r == nullptr) return "!That loop could not be read";
                const int n = (int) std::min<juce::int64> (r->lengthInSamples, (juce::int64) (r->sampleRate * 60.0));
                juce::AudioBuffer<float> buf ((int) juce::jlimit (1u, 2u, r->numChannels), n);
                r->read (&buf, 0, n, 0, true, buf.getNumChannels() > 1);
                auto lp = std::make_shared<PadDrumModule::Loop>();
                lp->l.assign (buf.getReadPointer (0), buf.getReadPointer (0) + n);
                if (buf.getNumChannels() > 1) lp->r.assign (buf.getReadPointer (1), buf.getReadPointer (1) + n);
                lp->rate = r->sampleRate;
                lp->name = files[0].getFileNameWithoutExtension();
                d->setLoop (std::move (lp));
                return juce::String (d->sliceCount()) + " slices found";
            }
            if (action == "sens") { d->sensitivity = (float) aqweb::selOf (args, "sens") / 10.0f; d->findHits(); return juce::String (d->sliceCount()) + " slices found"; }
            if (action == "assign")
            {
                if (slice < 0 || slice >= d->sliceCount()) return "!Load a loop first";
                d->assignSlice (pad, slice);
                return "Slice " + juce::String (slice + 1) + " on pad " + juce::String (pad + 1);
            }
            if (action == "fill") { d->assignFirstSlices(); return "The pads are filled"; }
            if (action == "clear") { d->clearPadSample (pad); return "Pad " + juce::String (pad + 1) + " cleared"; }
            return "!unknown action";
        } });
}

#elif AQWEB_HOOK == 3   // in place of Source/Modules/Filters/EQ/FilterTableModule.cpp
#include "Modules/Filters/EQ/FilterTableModule.cpp"
// the Filter Table EQ as in the app, plus its tables from the page
namespace
{
    const bool filterTableWebHooks = aqweb::addModuleHooks ({ { "filter.filtertable" },
        [] (aquanode::SynthModule& m) -> juce::var
        {
            auto* f = dynamic_cast<FilterTableModule*> (&m);
            if (f == nullptr) return {};
            using namespace aqweb;
            juce::Array<juce::var> secs;
            static const char* const groups[3] = { "Vita's Tables", "Aquatique's Tables", "Generate (a new one each time)" };
            juce::Array<juce::var> items;
            for (int g = 0; g < 3; ++g)
                for (int i = 0; i < aqBuiltinTableCount (g); ++i) items.add (item (juce::String (aqBuiltinTableName (g, i)), groups[g]));
            secs.add (listSection ("builtin", "Built-in tables", items));
            secs.add (fileSection ("file", "Load a wavetable or a sound", kAudioFiles));
            return described (secs, f->loadedName());
        },
        [] (aquanode::SynthModule& m, const juce::String& action, const juce::var& args, const juce::MemoryBlock& data, const juce::String& name) -> juce::String
        {
            auto* f = dynamic_cast<FilterTableModule*> (&m);
            if (f == nullptr) return "!not Filter Table";
            if (action == "builtin")
            {
                int idx = (int) args["index"], g = 0;
                while (g < 3 && idx >= aqBuiltinTableCount (g)) idx -= aqBuiltinTableCount (g++);
                if (g >= 3) return "!no such table";
                if (f->loadBuiltIn (g, idx, (uint32_t) juce::Random::getSystemRandom().nextInt (1 << 30)).isEmpty())
                    f->setParameter ("table", (float) (filtertable::tableNames().size() - 1));
                return juce::String (aqBuiltinTableName (g, idx));
            }
            if (action == "file")
            {
                const auto base = name.upToLastOccurrenceOf (".", false, false);
                const auto problem = f->loadWavetable (data, base);
                if (problem.isNotEmpty()) return "!The file could not be loaded: " + problem;
                f->setParameter ("table", (float) (filtertable::tableNames().size() - 1));
                return base;
            }
            return "!unknown action";
        } });
}

#elif AQWEB_HOOK == 4   // in place of Source/Modules/Utilities/MIDI/MicrotuningModule.cpp
#include "Modules/Utilities/MIDI/MicrotuningModule.cpp"
// Microtuning as in the app, plus Scala files from the page
namespace
{
    const bool microtuningWebHooks = aqweb::addModuleHooks ({ { "util.microtuning" },
        [] (aquanode::SynthModule& m) -> juce::var
        {
            if (dynamic_cast<MicrotuningModule*> (&m) == nullptr) return {};
            using namespace aqweb;
            juce::Array<juce::var> secs;
            secs.add (fileSection ("scala", "Load a Scala scale (.scl) or keyboard map (.kbm)", ".scl,.kbm"));
            return described (secs);
        },
        [] (aquanode::SynthModule& m, const juce::String& action, const juce::var&, const juce::MemoryBlock& data, const juce::String& name) -> juce::String
        {
            auto* t = dynamic_cast<MicrotuningModule*> (&m);
            if (t == nullptr) return "!not Microtuning";
            if (action != "scala") return "!unknown action";
            const auto text = data.toString();
            const bool kbm = name.endsWithIgnoreCase (".kbm")
                          || (! name.endsWithIgnoreCase (".scl") && microtuning::dataLines (text).size() >= 7
                              && microtuning::dataLines (text)[5].containsChar ('.'));
            const auto problem = t->loadScalaText (text, kbm, name.upToLastOccurrenceOf (".", false, false));
            return problem.isNotEmpty() ? "!The file could not be loaded: " + problem : name;
        } });
}

#elif AQWEB_HOOK == 5   // in place of Source/Plugins/Aquatique/PluginAquatique.cpp
#include "Plugins/Aquatique/PluginAquatique.cpp"
// Aquatique as in the app, plus what the page can ask of it
namespace
{
    using P = aqp_aquatique::AquatiqueProcessor;
    const bool aquatiqueWebHooks = aqweb::addHooks ({ { "aquatique" },
        [] (juce::AudioProcessor& ap) -> juce::var
        {
            auto* p = dynamic_cast<P*> (&ap);
            if (p == nullptr) return {};
            using namespace aqweb;
            juce::Array<juce::var> secs;
            {
                auto s = section ("list", "factory", "Factory sounds");
                juce::Array<juce::var> items;
                const auto& l = aqp_aquatique::aquatique::factoryPatches();
                for (auto& f : l) items.add (item (f.name, f.category));
                jput (s, "items", items); jput (s, "cur", p->getFactoryIndex()); secs.add (s);
            }
            if (p->getNumBundleSounds() > 0)
            {
                auto s = section ("list", "bundle", p->getBundleName().isNotEmpty() ? p->getBundleName() : juce::String ("Imported sounds"));
                juce::Array<juce::var> items;
                for (int i = 0; i < p->getNumBundleSounds(); ++i) items.add (item (p->getBundleSound (i).name, p->getBundleSound (i).folder));
                jput (s, "items", items); jput (s, "cur", p->getBundleIndex()); secs.add (s);
            }
            {
                auto s = section ("file", "preset", "Load a sound (.aquatique, .nmsv, or a zip of .nmsv)"); jput (s, "accept", ".aquatique,.xml,.nmsv,.zip"); secs.add (s);
            }
            {
                auto s = section ("select", "osc", "Oscillator");
                jput (s, "items", juce::Array<juce::var> { "Oscillator 1", "Oscillator 2", "Oscillator 3" }); secs.add (s);
            }
            {
                auto s = section ("file", "table", "Load a .wav wavetable into the oscillator"); jput (s, "accept", ".wav"); secs.add (s);
            }
            secs.add (section ("button", "init", "Init sound"));
            auto o = jobj(); jput (o, "sections", secs);
            return o;
        },
        [] (juce::AudioProcessor& ap, const juce::String& action, const juce::var& args, const juce::MemoryBlock& data, const juce::String& name) -> juce::String
        {
            auto* p = dynamic_cast<P*> (&ap);
            if (p == nullptr) return "!not Aquatique";
            juce::String error;
            if (action == "factory")
            {
                const int i = (int) args["index"];
                const auto& l = aqp_aquatique::aquatique::factoryPatches();
                if (i < 0 || i >= (int) l.size()) return "!no such sound";
                p->loadFactoryPatch (i);
                return juce::String (l[(size_t) i].name);
            }
            if (action == "bundle")
                return p->loadBundleSound ((int) args["index"], error) ? p->getBundleSound ((int) args["index"]).name : "!" + error;
            if (action == "preset")
            {
                const auto base = juce::File::createFileWithoutCheckingPath ("/" + name);
                if (P::isBundleZip (data))
                {
                    const int n = p->importBundle (data, base.getFileNameWithoutExtension(), error);
                    if (n <= 0) return "!" + (error.isNotEmpty() ? error : juce::String ("no sounds in that zip"));
                    p->loadBundleSound (0, error);
                    return juce::String (n) + " sounds imported";
                }
                if (base.hasFileExtension ("nmsv"))
                    return p->importNmsvData (data, base.getFileNameWithoutExtension(), juce::File(), error) ? base.getFileNameWithoutExtension() : "!" + error;
                return p->loadPresetData (data, base.getFileNameWithoutExtension(), error) ? base.getFileNameWithoutExtension() : "!" + error;
            }
            if (action == "table")
            {
                const int osc = juce::jlimit (0, 2, aqweb::selOf (args, "osc"));
                return p->loadOscTable (osc, data, name, error) >= 0 ? "Oscillator " + juce::String (osc + 1) + ": " + name : "!" + error;
            }
            if (action == "init") { p->initPatch(); return "Init"; }
            return "!unknown action";
        } });
}

#elif AQWEB_HOOK == 6   // in place of Source/Plugins/AudioStretcher/PluginAudioStretcher.cpp
#include "Plugins/AudioStretcher/PluginAudioStretcher.cpp"
// the plugin as in the app, plus what the page can ask of it
namespace
{
    using P = aqp_audiostretcher::AudioStretcherAudioProcessor;

    const bool webHooks = aqweb::addHooks ({ { "audiostretcher" },
        [] (juce::AudioProcessor& ap) -> juce::var
        {
            auto* p = dynamic_cast<P*> (&ap);
            if (p == nullptr) return {};
            using namespace aqweb;
            juce::Array<juce::var> secs;
            secs.add (fileSection ("sample", "Load a sample", kAudioFiles));
            secs.add (section ("button", "preview", "Render and play (with the knobs as they are)"));
            secs.add (section ("button", "stop", "Stop"));
            secs.add (section ("button", "loop", p->isPreviewLooping() ? "Loop: on" : "Loop: off"));
            secs.add (section ("button", "export", "Save the stretched audio (.wav)"));
            return described (secs, p->hasAudioLoaded() ? (p->isPreviewPlaying() ? juce::String ("Playing") : juce::String ("Loaded - press Render and play"))
                                                        : juce::String ("Load a sample, set Pitch and Time Stretch, then Render and play"));
        },
        [] (juce::AudioProcessor& ap, const juce::String& action, const juce::var& args, const juce::MemoryBlock& data, const juce::String& name) -> juce::String
        {
            auto* p = dynamic_cast<P*> (&ap);
            if (p == nullptr) return "!not this plugin";
            juce::ignoreUnused (data, name);
            const auto files = aqweb::pathsOf (args);
            if (action == "preview") { if (! p->hasAudioLoaded()) return "!load a sample first"; p->renderPreview(); p->startPreview(); return "Playing"; }
            if (action == "stop") { p->stopPreview(); return "Stopped"; }
            if (action == "loop") { p->setPreviewLooping (! p->isPreviewLooping()); return p->isPreviewLooping() ? "Loop on" : "Loop off"; }
            if (action == "export")
            {
                if (! p->hasAudioLoaded()) return "!load a sample first";
                const auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("stretched.wav");
                f.deleteFile();
                p->processAndExport (juce::URL (f));
                return f.existsAsFile() ? "@" + f.getFullPathName() : juce::String ("!nothing was written");
            }
            if (action == "sample")
            {
                if (files.isEmpty()) return "!no file";
                p->loadAudioFile (juce::URL (files[0]));
                return files[0].getFileName();
            }
            return "!unknown action";
        } });
}

#elif AQWEB_HOOK == 7   // in place of Source/Plugins/CoveGroove/PluginCoveGroove.cpp
#include "Plugins/CoveGroove/PluginCoveGroove.cpp"
// the plugin as in the app, plus what the page can ask of it
namespace
{
    using P = covegroove::CoveGrooveProcessor;

    const bool webHooks = aqweb::addHooks ({ { "covegroove" },
        [] (juce::AudioProcessor& ap) -> juce::var
        {
            auto* p = dynamic_cast<P*> (&ap);
            if (p == nullptr) return {};
            using namespace aqweb;
            juce::Array<juce::var> secs;
            {
                juce::Array<juce::var> items;
                for (int i = 0; i < P::getNumKits(); ++i) items.add (item (P::getKitName (i)));
                secs.add (listSection ("kit", "Kit (a sound for every lane)", items));
            }
            {
                juce::Array<juce::var> items;
                for (int i = 0; i < P::getNumFxPresets(); ++i) items.add (item (P::getFxPresetName (i)));
                secs.add (listSection ("fx", "Effects preset", items));
            }
            secs.add (section ("button", "generate", "Generate a new groove"));
            secs.add (fileSection ("preset", "Load a .covegroove preset", ".covegroove"));
            {
                juce::StringArray lanes;
                for (int i = 0; i < covegroove::kNumLanes; ++i) lanes.add (covegroove::laneName (i));
                secs.add (selectSection ("lane", "Lane", lanes));
            }
            secs.add (fileSection ("laneSample", "Load a sample into the lane", kAudioFiles));
            return described (secs, "Turn on Run (in Controls) to hear it play");
        },
        [] (juce::AudioProcessor& ap, const juce::String& action, const juce::var& args, const juce::MemoryBlock& data, const juce::String& name) -> juce::String
        {
            auto* p = dynamic_cast<P*> (&ap);
            if (p == nullptr) return "!not this plugin";
            juce::ignoreUnused (data, name);
            const auto files = aqweb::pathsOf (args);
            if (action == "kit") { p->applyKit ((int) args["index"]); return P::getKitName ((int) args["index"]); }
            if (action == "fx") { p->applyFxPreset ((int) args["index"]); return P::getFxPresetName ((int) args["index"]); }
            if (action == "generate") { p->generate(); return "New groove"; }
            if (action == "preset") return ! files.isEmpty() && p->loadPreset (files[0]) ? files[0].getFileNameWithoutExtension() : juce::String ("!That preset could not be read");
            if (action == "laneSample")
            {
                const int lane = juce::jlimit (0, covegroove::kNumLanes - 1, aqweb::selOf (args, "lane"));
                return ! files.isEmpty() && p->loadLaneSample (lane, files[0]) ? juce::String (covegroove::laneName (lane)) + ": " + files[0].getFileName() : juce::String ("!That file could not be read");
            }
            return "!unknown action";
        } });
}

#elif AQWEB_HOOK == 8   // in place of Source/Plugins/FrequencyDrawer/PluginFrequencyDrawer.cpp
#include "Plugins/FrequencyDrawer/PluginFrequencyDrawer.cpp"
// Frequency Drawer as in the app, plus drawing on it from the page: the page sends each
// stroke's points (time s, fundamental Hz); the harmonics and their levels are made as its canvas makes them
namespace
{
    using P = aqp_frequencydrawer::FrequencyDrawerAudioProcessor;
    juce::var stateOf (P& p, bool withDrawing)
    {
        using namespace aqweb;
        auto o = section ("drawer", "draw", "Drawing");
        jput (o, "duration", P::kDuration); jput (o, "fmin", P::kFreqMin); jput (o, "fmax", P::kFreqMax);
        jput (o, "playing", p.getIsPlaying()); jput (o, "playhead", p.getPlayheadSeconds()); jput (o, "rendering", p.getIsRendering());
        jput (o, "harmonics", p.getNumHarmonics()); jput (o, "blur", p.getBlurStrength()); jput (o, "engine", p.getEngineMode());
        if (withDrawing)
        {
            const auto ev = p.getAllEventsCopy();
            juce::Array<juce::var> e;
            const size_t step = juce::jmax ((size_t) 1, ev.size() / 6000);
            for (size_t i = 0; i < ev.size(); i += step) e.add (juce::Array<juce::var> { std::round (ev[i].time * 1000.0) / 1000.0, std::round (ev[i].frequency * 10.0) / 10.0 });
            jput (o, "events", e);
            juce::Array<juce::var> paths;
            for (auto& path : p.getAllPathsCopy())
            {
                juce::Array<juce::var> w;
                for (auto& pt : path.waypoints) w.add (juce::Array<juce::var> { pt.first, pt.second });
                auto po = jobj(); jput (po, "w", w); jput (po, "h", path.numHarmonics); paths.add (po);
            }
            jput (o, "paths", paths);
        }
        return o;
    }

    const bool frequencyDrawerWebHooks = aqweb::addHooks ({ { "frequencydrawer" },
        [] (juce::AudioProcessor& ap) -> juce::var
        {
            auto* p = dynamic_cast<P*> (&ap);
            if (p == nullptr) return {};
            juce::Array<juce::var> secs { stateOf (*p, true) };
            return aqweb::described (secs);
        },
        [] (juce::AudioProcessor& ap, const juce::String& action, const juce::var& args, const juce::MemoryBlock&, const juce::String&) -> juce::String
        {
            auto* p = dynamic_cast<P*> (&ap);
            if (p == nullptr) return "!not Frequency Drawer";
            if (action == "stroke")
            {
                auto* pts = args["points"].getArray();
                if (pts == nullptr || pts->isEmpty()) return {};
                const int nh = p->getNumHarmonics();
                const bool blur = p->getEngineMode() == 0 && p->getBlurStrength() > 0.001f;
                const float blurSecs = p->getBlurStrength();
                if ((bool) args["interp"])
                {
                    aqp_frequencydrawer::DrawnPath path;
                    for (auto& v : *pts) path.waypoints.push_back ({ (double) v[0], (double) v[1] });
                    if (path.waypoints.size() < 2) return {};
                    path.numHarmonics = nh; path.amplitude = 0.25; path.blurEnabled = blur; path.blurSecs = blurSecs;
                    p->addPath (std::move (path));
                }
                else
                {
                    std::vector<aqp_frequencydrawer::DrawnEvent> events;
                    for (auto& v : *pts)
                    {
                        const double t = (double) v[0], f = (double) v[1];
                        double hsum = 0.0;
                        for (int h = 1; h <= nh && f * h <= P::kFreqMax; ++h) hsum += 1.0 / h;
                        if (hsum < 1.0e-10) continue;
                        for (int h = 1; h <= nh && f * h <= P::kFreqMax; ++h)
                            events.push_back ({ t, f * h, (0.25 / h) / hsum, blur, blurSecs });
                    }
                    p->addEvents (std::move (events));
                }
                p->triggerBackgroundRender();
                return "#" + juce::JSON::toString (stateOf (*p, false), true);
            }
            if (action == "play") p->setPlaying (true);
            else if (action == "pause") p->setPlaying (false);
            else if (action == "seek") p->requestSeek (juce::jlimit (0.0, P::kDuration, (double) args["t"]));
            else if (action == "clear") p->clearAllEvents();
            else if (action == "harmonics") p->setNumHarmonics ((int) args["n"]);
            else if (action == "blur") p->setBlurStrength ((float) (double) args["v"]);
            else if (action == "engine") p->setEngineMode ((int) args["v"]);
            else if (action == "export")
            {
                const auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Frequency Drawer.flac");
                f.deleteFile();
                return p->exportToFlac (f) ? "@" + f.getFullPathName() : juce::String ("!nothing was written");
            }
            else if (action != "state") return "!unknown action";
            return "#" + juce::JSON::toString (stateOf (*p, false), true);
        } });
}

#elif AQWEB_HOOK == 9   // in place of Source/Plugins/GrainFreeze/PluginGrainFreeze.cpp
#include "Plugins/GrainFreeze/PluginGrainFreeze.cpp"
// the plugin as in the app, plus what the page can ask of it
namespace
{
    using P = aqp_grainfreeze::GrainfreezeAudioProcessor;

    const bool webHooks = aqweb::addHooks ({ { "grainfreeze" },
        [] (juce::AudioProcessor& ap) -> juce::var
        {
            auto* p = dynamic_cast<P*> (&ap);
            if (p == nullptr) return {};
            using namespace aqweb;
            juce::Array<juce::var> secs;
            secs.add (fileSection ("sample", "Load a sample", kAudioFiles));
            return described (secs);
        },
        [] (juce::AudioProcessor& ap, const juce::String& action, const juce::var& args, const juce::MemoryBlock& data, const juce::String& name) -> juce::String
        {
            auto* p = dynamic_cast<P*> (&ap);
            if (p == nullptr) return "!not this plugin";
            juce::ignoreUnused (data, name);
            const auto files = aqweb::pathsOf (args);
            if (action == "sample")
            {
                if (files.isEmpty()) return "!no file";
                p->loadAudioFile (files[0]);
                return files[0].getFileName();
            }
            return "!unknown action";
        } });
}

#elif AQWEB_HOOK == 10   // in place of Source/Plugins/Granulate/PluginGranulate.cpp
#include "Plugins/Granulate/PluginGranulate.cpp"
// the plugin as in the app, plus what the page can ask of it
namespace
{
    using P = aqp_granulate::GranulateAudioProcessor;

    const bool webHooks = aqweb::addHooks ({ { "granulate" },
        [] (juce::AudioProcessor& ap) -> juce::var
        {
            auto* p = dynamic_cast<P*> (&ap);
            if (p == nullptr) return {};
            using namespace aqweb;
            juce::Array<juce::var> secs;
            secs.add (fileSection ("sample", "Load a sample", kAudioFiles));
            return described (secs);
        },
        [] (juce::AudioProcessor& ap, const juce::String& action, const juce::var& args, const juce::MemoryBlock& data, const juce::String& name) -> juce::String
        {
            auto* p = dynamic_cast<P*> (&ap);
            if (p == nullptr) return "!not this plugin";
            juce::ignoreUnused (data, name);
            const auto files = aqweb::pathsOf (args);
            if (action == "sample")
            {
                if (files.isEmpty()) return "!no file";
                p->loadSample (files[0]);
                return files[0].getFileName();
            }
            return "!unknown action";
        } });
}

#elif AQWEB_HOOK == 11   // in place of Source/Plugins/GranulateFX/PluginGranulateFX.cpp
#include "Plugins/GranulateFX/PluginGranulateFX.cpp"
// the plugin as in the app, plus what the page can ask of it
namespace
{
    using P = aqp_granulatefx::GranulateAudioProcessor;

    const bool webHooks = aqweb::addHooks ({ { "granulatefx" },
        [] (juce::AudioProcessor& ap) -> juce::var
        {
            auto* p = dynamic_cast<P*> (&ap);
            if (p == nullptr) return {};
            using namespace aqweb;
            juce::Array<juce::var> secs;
            secs.add (fileSection ("sample", "Load a sample", kAudioFiles));
            return described (secs);
        },
        [] (juce::AudioProcessor& ap, const juce::String& action, const juce::var& args, const juce::MemoryBlock& data, const juce::String& name) -> juce::String
        {
            auto* p = dynamic_cast<P*> (&ap);
            if (p == nullptr) return "!not this plugin";
            juce::ignoreUnused (data, name);
            const auto files = aqweb::pathsOf (args);
            if (action == "sample")
            {
                if (files.isEmpty()) return "!no file";
                p->loadSample (files[0]);
                return files[0].getFileName();
            }
            return "!unknown action";
        } });
}

#elif AQWEB_HOOK == 12   // in place of Source/Plugins/PhizmOsc/PluginPhizmOsc.cpp
#include "Plugins/PhizmOsc/PluginPhizmOsc.cpp"
// PhizmOsc as in the app, plus what the page can ask of it
namespace
{
    using P = aqp_phizmosc::TranswaveAudioProcessor;
    juce::String slotName (int s) { return "Osc " + juce::String (s + 1); }
    int framesOf (P& p)
    {
        auto* f = p.apvts.getRawParameterValue ("genFrames");
        return f != nullptr ? juce::jlimit (4, 256, (int) f->load()) : 32;
    }
    int cycleOf (P& p, int slot) { const int c = p.getCycleSizeParam (slot % 2); return c >= 16 ? c : 2048; }

    const bool phizmoscWebHooks = aqweb::addHooks ({ { "phizmosc" },
        [] (juce::AudioProcessor& ap) -> juce::var
        {
            auto* p = dynamic_cast<P*> (&ap);
            if (p == nullptr) return {};
            using namespace aqweb;
            juce::Array<juce::var> secs;
            {
                auto s = section ("file", "preset", "Load a preset"); jput (s, "accept", ".phizm"); secs.add (s);
            }
            {
                auto s = section ("select", "slot", "Wavetable slot");
                juce::Array<juce::var> items;
                for (int i = 0; i < 2; ++i)
                    items.add (slotName (i) + ": " + (p->isWavetableLoaded (i) ? p->getWavetableName (i) : juce::String ("empty")));
                jput (s, "items", items); secs.add (s);
            }
            {
                auto s = section ("list", "transwave", "Built-in Transwave into the slot");
                static const char* styleNames[] = { "Pad", "Bass", "Lead", "Pluck", "Keys", "Bell", "Texture", "Arp" };
                juce::Array<juce::var> items;
                for (int i = 0; i < ::twtables::count(); ++i)
                {
                    const int bits = ::twtables::styles (i);
                    juce::String g = "Other";
                    for (int b = 0; b < 8; ++b) if (bits & (1 << b)) { g = styleNames[b]; break; }
                    items.add (item (::twtables::name (i), g));
                }
                for (const auto& w : ::phizmo_classic::kWaves) items.add (item (w.name, "Classic"));      // (7.6.3)
                jput (s, "items", items); jput (s, "cur", -1); secs.add (s);
            }
            secs.add (section ("button", "generate", "Generate a random wavetable into the slot"));
            {
                secs.add (fileSection ("wav", "Load audio into the slot (.wav: a wavetable; other audio is Transwavified)", kAudioFiles));
            }
            auto o = jobj(); jput (o, "sections", secs);
            return o;
        },
        [] (juce::AudioProcessor& ap, const juce::String& action, const juce::var& args, const juce::MemoryBlock& data, const juce::String& name) -> juce::String
        {
            auto* p = dynamic_cast<P*> (&ap);
            if (p == nullptr) return "!not PhizmOsc";
            const int slot = juce::jlimit (0, 1, aqweb::selOf (args, "slot"));
            juce::String status;
            if (action == "preset")
            {
                const auto f = aqweb::tempFileFor (data, name.isNotEmpty() ? name : juce::String ("preset.phizmo"));
                const bool ok = p->loadPreset (f);
                f.deleteFile();
                return ok ? "Loaded " + f.getFileNameWithoutExtension() : juce::String ("!That preset could not be read");
            }
            if (const int classic = (int) args["index"] - ::twtables::count(); action == "transwave" && classic >= 0)
                return p->loadClassicTranswave (slot, classic, status) ? slotName (slot) + ": " + ::phizmo_classic::kWaves[classic].name : "!" + status;
            if (action == "transwave")
                return p->loadBuiltinTranswave (slot, (int) args["index"], status) ? slotName (slot) + ": " + ::twtables::name ((int) args["index"]) : "!" + status;
            if (action == "generate")
                return p->generateRandomWavetable (slot, 0, framesOf (*p), cycleOf (*p, slot), status) ? slotName (slot) + ": " + status : "!" + status;
            if (action == "wav")
            {
                const auto files = aqweb::pathsOf (args);
                if (files.isEmpty()) return "!no file";
                if (files[0].hasFileExtension ("wav"))
                    return p->loadWavetableFromMemory (data, name, cycleOf (*p, slot), slot) ? slotName (slot) + ": " + name : juce::String ("!That file could not be read as a wavetable");
                return p->transwavifyFile (slot, files[0], framesOf (*p), cycleOf (*p, slot), false, status) ? slotName (slot) + ": " + status : "!" + status;
            }
            return "!unknown action";
        } });
}

#elif AQWEB_HOOK == 13   // in place of Source/Plugins/Phizmo/PluginPhizmo.cpp
#include "Plugins/Phizmo/PluginPhizmo.cpp"
// Phizmo as in the app, plus what the page can ask of it
namespace
{
    using P = aqp_phizmo::PhizmoAudioProcessor;
    juce::String slotName (int s) { return "Sound " + juce::String (s / 2 + 1) + " · Osc " + juce::String (s % 2 + 1); }
    int framesOf (P& p)
    {
        auto* f = p.apvts.getRawParameterValue ("genFrames");
        return f != nullptr ? juce::jlimit (4, 256, (int) f->load()) : 32;
    }
    int cycleOf (P& p, int slot) { const int c = p.getCycleSizeParam (slot % 2); return c >= 16 ? c : 2048; }

    const bool phizmoWebHooks = aqweb::addHooks ({ { "phizmo" },
        [] (juce::AudioProcessor& ap) -> juce::var
        {
            auto* p = dynamic_cast<P*> (&ap);
            if (p == nullptr) return {};
            using namespace aqweb;
            juce::Array<juce::var> secs;
            {
                // (7.6.1) the built-in presets
                auto s = section ("list", "builtin", "Built-in presets");
                juce::Array<juce::var> items;
                int cur = -1;
                for (int i = 0; i < P::bankSize(); ++i)
                {
                    items.add (item (P::bankName (i), P::bankGroupName (P::bankGroup (i))));
                    if (p->isCurrentBankPreset (i)) cur = i;
                }
                jput (s, "items", items); jput (s, "cur", cur); secs.add (s);
            }
            {
                auto s = section ("file", "preset", "Load a .phizmo preset"); jput (s, "accept", ".phizmo"); secs.add (s);
            }
            {
                auto s = section ("select", "slot", "Wavetable slot");
                juce::Array<juce::var> items;
                for (int i = 0; i < 8; ++i)
                    items.add (slotName (i) + ": " + (p->isWavetableLoaded (i) ? p->getWavetableName (i) : juce::String ("empty")));
                jput (s, "items", items); secs.add (s);
            }
            {
                auto s = section ("list", "transwave", "Built-in Transwave into the slot");
                static const char* styleNames[] = { "Pad", "Bass", "Lead", "Pluck", "Keys", "Bell", "Texture", "Arp" };
                juce::Array<juce::var> items;
                for (int i = 0; i < ::twtables::count(); ++i)
                {
                    const int bits = ::twtables::styles (i);
                    juce::String g = "Other";
                    for (int b = 0; b < 8; ++b) if (bits & (1 << b)) { g = styleNames[b]; break; }
                    items.add (item (::twtables::name (i), g));
                }
                for (const auto& w : ::phizmo_classic::kWaves) items.add (item (w.name, "Classic"));      // (7.6.3)
                jput (s, "items", items); jput (s, "cur", -1); secs.add (s);
            }
            secs.add (section ("button", "generate", "Generate a random wavetable into the slot"));
            {
                secs.add (fileSection ("wav", "Load audio into the slot (.wav: a wavetable; other audio is Transwavified)", kAudioFiles));
            }
            auto o = jobj(); jput (o, "sections", secs);
            jput (o, "status", p->getCurrentPresetName());
            return o;
        },
        [] (juce::AudioProcessor& ap, const juce::String& action, const juce::var& args, const juce::MemoryBlock& data, const juce::String& name) -> juce::String
        {
            auto* p = dynamic_cast<P*> (&ap);
            if (p == nullptr) return "!not Phizmo";
            const int slot = juce::jlimit (0, 7, aqweb::selOf (args, "slot"));
            juce::String status;
            if (action == "preset")
            {
                const auto f = aqweb::tempFileFor (data, name.isNotEmpty() ? name : juce::String ("preset.phizmo"));
                const bool ok = p->loadPreset (f);
                f.deleteFile();
                return ok ? "Loaded " + f.getFileNameWithoutExtension() : juce::String ("!That preset could not be read");
            }
            if (action == "builtin")
                return p->loadBankPreset ((int) args["index"]) ? juce::String (P::bankName ((int) args["index"])) : juce::String ("!That preset could not be loaded");
            if (const int classic = (int) args["index"] - ::twtables::count(); action == "transwave" && classic >= 0)
                return p->loadClassicTranswave (slot, classic, status) ? slotName (slot) + ": " + ::phizmo_classic::kWaves[classic].name : "!" + status;
            if (action == "transwave")
                return p->loadBuiltinTranswave (slot, (int) args["index"], status) ? slotName (slot) + ": " + ::twtables::name ((int) args["index"]) : "!" + status;
            if (action == "generate")
                return p->generateRandomWavetable (slot, 0, framesOf (*p), cycleOf (*p, slot), status) ? slotName (slot) + ": " + status : "!" + status;
            if (action == "wav")
            {
                const auto files = aqweb::pathsOf (args);
                if (files.isEmpty()) return "!no file";
                if (files[0].hasFileExtension ("wav"))
                    return p->loadWavetableFromMemory (data, name, cycleOf (*p, slot), slot) ? slotName (slot) + ": " + name : juce::String ("!That file could not be read as a wavetable");
                return p->transwavifyFile (slot, files[0], framesOf (*p), cycleOf (*p, slot), false, status) ? slotName (slot) + ": " + status : "!" + status;
            }
            return "!unknown action";
        } });
}

#elif AQWEB_HOOK == 14   // in place of Source/Plugins/SampleField/PluginSampleField.cpp
#include "Plugins/SampleField/PluginSampleField.cpp"
// the plugin as in the app, plus what the page can ask of it
namespace
{
    using P = aqp_samplefield::SampleFieldAudioProcessor;

    const bool webHooks = aqweb::addHooks ({ { "samplefield" },
        [] (juce::AudioProcessor& ap) -> juce::var
        {
            auto* p = dynamic_cast<P*> (&ap);
            if (p == nullptr) return {};
            using namespace aqweb;
            juce::Array<juce::var> secs;
            secs.add (fileSection ("samples", "Load samples (several at once)", kAudioFiles, true));
            secs.add (section ("button", "clear", "Unload all samples"));
            return described (secs);
        },
        [] (juce::AudioProcessor& ap, const juce::String& action, const juce::var& args, const juce::MemoryBlock& data, const juce::String& name) -> juce::String
        {
            auto* p = dynamic_cast<P*> (&ap);
            if (p == nullptr) return "!not this plugin";
            juce::ignoreUnused (data, name);
            const auto files = aqweb::pathsOf (args);
            if (action == "samples")
            {
                if (files.isEmpty()) return "!no file";
                p->loadSamples (files);
                return juce::String (files.size()) + (files.size() == 1 ? " sample" : " samples");
            }
            if (action == "clear") { p->unloadAllSamples(); return "No samples"; }
            return "!unknown action";
        } });
}

#elif AQWEB_HOOK == 15   // in place of Source/Plugins/Slicer/PluginSlicer.cpp
#include "Plugins/Slicer/PluginSlicer.cpp"
// the plugin as in the app, plus what the page can ask of it
namespace
{
    using P = aqp_slicer::SlicerAudioProcessor;

    const bool webHooks = aqweb::addHooks ({ { "slicer" },
        [] (juce::AudioProcessor& ap) -> juce::var
        {
            auto* p = dynamic_cast<P*> (&ap);
            if (p == nullptr) return {};
            using namespace aqweb;
            juce::Array<juce::var> secs;
            secs.add (fileSection ("sample", "Load a sample", kAudioFiles));
            return described (secs);
        },
        [] (juce::AudioProcessor& ap, const juce::String& action, const juce::var& args, const juce::MemoryBlock& data, const juce::String& name) -> juce::String
        {
            auto* p = dynamic_cast<P*> (&ap);
            if (p == nullptr) return "!not this plugin";
            juce::ignoreUnused (data, name);
            const auto files = aqweb::pathsOf (args);
            if (action == "sample")
            {
                if (files.isEmpty()) return "!no file";
                p->loadSample (files[0]);
                return files[0].getFileName();
            }
            return "!unknown action";
        } });
}

#elif AQWEB_HOOK == 16   // in place of Source/Plugins/Soundscape/PluginSoundscape.cpp
#include "Plugins/Soundscape/PluginSoundscape.cpp"
// the plugin as in the app, plus what the page can ask of it
namespace
{
    using P = aqp_soundscape::SoundscapeEcologyAudioProcessor;

    const bool webHooks = aqweb::addHooks ({ { "soundscape" },
        [] (juce::AudioProcessor& ap) -> juce::var
        {
            auto* p = dynamic_cast<P*> (&ap);
            if (p == nullptr) return {};
            using namespace aqweb;
            juce::Array<juce::var> secs;
            if (p->presets != nullptr)
            {
                juce::Array<juce::var> items;
                const auto names = p->presets->getAllNames();
                for (int i = 0; i < names.size(); ++i) items.add (item (names[i], i < p->presets->getNumFactory() ? "Factory" : "Yours"));
                secs.add (listSection ("preset", "Presets", items, p->presets->getCurrentIndex()));
            }
            secs.add (fileSection ("file", "Load a preset file", ".xml"));
            return described (secs, p->presets != nullptr ? p->presets->getCurrentName() : juce::String());
        },
        [] (juce::AudioProcessor& ap, const juce::String& action, const juce::var& args, const juce::MemoryBlock& data, const juce::String& name) -> juce::String
        {
            auto* p = dynamic_cast<P*> (&ap);
            if (p == nullptr) return "!not this plugin";
            juce::ignoreUnused (data, name);
            const auto files = aqweb::pathsOf (args);
            if (action == "preset" && p->presets != nullptr) { p->presets->loadByIndex ((int) args["index"]); return p->presets->getCurrentName(); }
            if (action == "file") return ! files.isEmpty() && p->loadPresetFile (files[0]) ? files[0].getFileNameWithoutExtension() : juce::String ("!That preset could not be read");
            return "!unknown action";
        } });
}

#elif AQWEB_HOOK == 17   // in place of Source/Plugins/Vita/PluginVita.cpp
#include "Plugins/Vita/PluginVita.cpp"
// Vita as in the app, plus what the page can ask of it
namespace
{
    using P = aqp_vita::SynthPlugin;
    namespace SS = aqp_vita::VitaSoundscapes;
    const bool vitaWebHooks = aqweb::addHooks ({ { "vita", "vitafx" },
        [] (juce::AudioProcessor& ap) -> juce::var
        {
            auto* p = dynamic_cast<P*> (&ap);
            if (p == nullptr) return {};
            using namespace aqweb;
            juce::Array<juce::var> secs;
            {
                auto s = section ("list", "soundscape", "Aquanode Soundscapes");
                juce::Array<juce::var> items;
                for (int i = 0; i < SS::count(); ++i) items.add (item (juce::String (SS::name (i)), juce::String (SS::category (i))));
                jput (s, "items", items); jput (s, "cur", p->currentSoundscape()); secs.add (s);
            }
            {
                auto s = section ("file", "preset", "Load a .vital preset"); jput (s, "accept", ".vital"); secs.add (s);
            }
            auto o = jobj(); jput (o, "sections", secs);
            jput (o, "status", p->getPresetName());
            return o;
        },
        [] (juce::AudioProcessor& ap, const juce::String& action, const juce::var& args, const juce::MemoryBlock& data, const juce::String& name) -> juce::String
        {
            auto* p = dynamic_cast<P*> (&ap);
            if (p == nullptr) return "!not Vita";
            std::string error;
            if (action == "soundscape")
            {
                const int i = (int) args["index"];
                return p->loadSoundscape (i, error) ? juce::String (SS::name (i)) : "!" + juce::String (error);
            }
            if (action == "preset")
            {
                const auto f = aqweb::tempFileFor (data, name.isNotEmpty() ? name : juce::String ("preset.vital"));
                const bool ok = p->loadFromFile (f, error);
                f.deleteFile();
                return ok ? f.getFileNameWithoutExtension() : "!" + juce::String (error.empty() ? "That preset could not be read" : error);
            }
            return "!unknown action";
        } });
}

#elif AQWEB_HOOK == 18   // in place of Source/Plugins/Vita/PluginVitaEnhanced.cpp
#include "Plugins/Vita/PluginVitaEnhanced.cpp"
// Vita Enhanced as in the app, plus what the page can ask of it
namespace
{
    using P = aqp_vitae::SynthPlugin;
    namespace SS = aqp_vitae::VitaSoundscapes;
    const bool vitaWebHooks = aqweb::addHooks ({ { "vitae", "vitafxe" },
        [] (juce::AudioProcessor& ap) -> juce::var
        {
            auto* p = dynamic_cast<P*> (&ap);
            if (p == nullptr) return {};
            using namespace aqweb;
            juce::Array<juce::var> secs;
            {
                auto s = section ("list", "soundscape", "Aquanode Soundscapes");
                juce::Array<juce::var> items;
                for (int i = 0; i < SS::count(); ++i) items.add (item (juce::String (SS::name (i)), juce::String (SS::category (i))));
                jput (s, "items", items); jput (s, "cur", p->currentSoundscape()); secs.add (s);
            }
            {
                auto s = section ("file", "preset", "Load a .vital preset"); jput (s, "accept", ".vital"); secs.add (s);
            }
            auto o = jobj(); jput (o, "sections", secs);
            jput (o, "status", p->getPresetName());
            return o;
        },
        [] (juce::AudioProcessor& ap, const juce::String& action, const juce::var& args, const juce::MemoryBlock& data, const juce::String& name) -> juce::String
        {
            auto* p = dynamic_cast<P*> (&ap);
            if (p == nullptr) return "!not Vita";
            std::string error;
            if (action == "soundscape")
            {
                const int i = (int) args["index"];
                return p->loadSoundscape (i, error) ? juce::String (SS::name (i)) : "!" + juce::String (error);
            }
            if (action == "preset")
            {
                const auto f = aqweb::tempFileFor (data, name.isNotEmpty() ? name : juce::String ("preset.vital"));
                const bool ok = p->loadFromFile (f, error);
                f.deleteFile();
                return ok ? f.getFileNameWithoutExtension() : "!" + juce::String (error.empty() ? "That preset could not be read" : error);
            }
            return "!unknown action";
        } });
}

#elif AQWEB_HOOK == 19   // in place of Source/Modules/SoundGeneration/Oscillators/RandomPresetModule.cpp
#include "Modules/SoundGeneration/Oscillators/RandomPresetModule.cpp"
// the Random Plugin Preset module as in the app, plus its choices
// and Apply for the page (the app has them on the card's own panel)
namespace aqweb
{
    static juce::var strings (const juce::StringArray& a) { juce::Array<juce::var> v; for (auto& s : a) v.add (s); return v; }

    juce::var randomPresetModuleDescribe (void* m)
    {
        auto* r = dynamic_cast<RandomPresetModule*> (static_cast<aquanode::SynthModule*> (m));
        if (r == nullptr) return {};
        auto o = jobj();
        juce::Array<juce::var> plugins;
        for (auto* s : rp::sources()) { auto e = jobj(); jput (e, "id", s->pluginId); jput (e, "name", s->name); plugins.add (e); }
        jput (o, "plugins", plugins);
        jput (o, "plugin", r->chosenPluginId());
        jput (o, "kind", r->chosenKindIndex()); jput (o, "genre", r->chosenGenreIndex()); jput (o, "engine", r->chosenEngineIndex());
        if (auto* s = rp::find (r->chosenPluginId()))
        {
            const auto& l = rp::listsOf (*s);
            jput (o, "kinds", strings (l.kinds)); jput (o, "kindHeadings", strings (l.kindHeadings));
            jput (o, "genres", strings (l.genres)); jput (o, "engines", strings (l.engines));
        }
        jput (o, "status", r->statusText().isNotEmpty() ? r->statusText() : juce::String ("Press Apply to roll a preset"));
        jput (o, "playing", r->heldPluginId());
        return o;
    }

    juce::String randomPresetModuleAct (void* m, const juce::var& args)
    {
        auto* r = dynamic_cast<RandomPresetModule*> (static_cast<aquanode::SynthModule*> (m));
        if (r == nullptr) return "!not a Random Plugin Preset module";
        if (args.hasProperty ("plugin")) r->choosePlugin (args["plugin"].toString());
        if (args.hasProperty ("kind")) r->chooseKind ((int) args["kind"]);
        if (args.hasProperty ("genre")) r->chooseGenre ((int) args["genre"]);
        if (args.hasProperty ("engine")) r->chooseEngine ((int) args["engine"]);
        if ((bool) args["apply"]) r->apply();
        return r->statusText();
    }
}


#elif AQWEB_HOOK == 20   // in place of Source/Plugins/PhraseMaker/PluginPhraseMaker.cpp
#include "Plugins/PhraseMaker/PluginPhraseMaker.cpp"
// Phrase Maker as in the app, plus its buttons and lanes from the page
namespace
{
    using P = phrasemaker::PhraseMakerProcessor;

    const bool phraseMakerWebHooks = aqweb::addHooks ({ { "phrasemaker" },
        [] (juce::AudioProcessor& ap) -> juce::var
        {
            auto* p = dynamic_cast<P*> (&ap);
            if (p == nullptr) return {};
            using namespace aqweb;
            juce::Array<juce::var> secs;
            secs.add (section ("button", "generate", "Generate: render, slice and lay out a phrase"));
            secs.add (section ("button", "slice", "New grains and a new phrase"));
            secs.add (section ("button", "align", "A new phrase"));
            secs.add (section ("button", "shape", "New filters and shapes"));
            secs.add (section ("button", "stop", "Stop rendering"));
            juce::StringArray lanes;
            for (int i = 0; i < p->laneCount(); ++i)
            {
                const auto l = p->lane (i);
                lanes.add (juce::String (i + 1) + ": " + phrasemaker::sourceNames()[(int) l.source]
                           + (l.name.isNotEmpty() ? " - " + l.name : juce::String()));
            }
            secs.add (selectSection ("lane", "Lane", lanes));
            secs.add (selectSection ("source", "The lane's source", phrasemaker::sourceNames()));
            juce::StringArray synths { "Any" };
            for (const auto& c : phrasemaker::choices()) synths.add (c.name);
            secs.add (selectSection ("synth", "The lane's synth", synths));
            secs.add (section ("button", "render", "Render the lane"));
            secs.add (fileSection ("sample", "Load a sample into the lane", kAudioFiles));
            secs.add (section ("button", "clear", "Clear the lane"));
            return described (secs, p->statusText());
        },
        [] (juce::AudioProcessor& ap, const juce::String& action, const juce::var& args, const juce::MemoryBlock&, const juce::String&) -> juce::String
        {
            auto* p = dynamic_cast<P*> (&ap);
            if (p == nullptr) return "!not this plugin";
            const int lane = juce::jlimit (0, p->laneCount() - 1, aqweb::selOf (args, "lane"));
            const auto files = aqweb::pathsOf (args);
            if (action == "generate") { p->generateAll(); return p->statusText(); }
            if (action == "slice") { p->reslice(); return "New grains"; }
            if (action == "align") { p->realign(); return "A new phrase"; }
            if (action == "shape") { p->reshape(); return "New shapes"; }
            if (action == "stop") { p->stopRendering(); return "Stopped"; }
            if (action == "source") { p->setLaneSource (lane, (phrasemaker::Source) juce::jlimit (0, 4, aqweb::selOf (args, "source"))); return "Lane " + juce::String (lane + 1); }
            if (action == "synth")
            {
                const int k = aqweb::selOf (args, "synth");
                const auto& cs = phrasemaker::choices();
                p->setLaneSynth (lane, k <= 0 || k > (int) cs.size() ? juce::String() : cs[(size_t) (k - 1)].id);
                return "Lane " + juce::String (lane + 1);
            }
            if (action == "render") { p->renderLane (lane); return "Rendering lane " + juce::String (lane + 1); }
            if (action == "clear") { p->clearLane (lane); return "Lane " + juce::String (lane + 1) + " cleared"; }
            if (action == "sample")
                return ! files.isEmpty() && p->loadLaneSample (lane, files[0].createInputStream(), files[0].getFileNameWithoutExtension())
                           ? "Lane " + juce::String (lane + 1) + ": " + files[0].getFileNameWithoutExtension() : juce::String ("!That file could not be read");
            return "!unknown action";
        } });
}

#endif
