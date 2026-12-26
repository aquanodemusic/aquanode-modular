#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "../../../Engine/PluginProcessor.h"
#include "../../../Engine/Presets/PresetGenerators.h"
#include "../../../Engine/Mutation.h"
#include "../../Host/RandomPresetSources.h"
#include "../../Host/PluginCatalog.h"

namespace phrasemaker
{
    namespace
    {
        const juce::StringArray& laneChoices() { static const juce::StringArray c { "12", "16", "24" }; return c; }
        const juce::StringArray& barChoices() { static const juce::StringArray c { "1", "2", "4", "8" }; return c; }
        const juce::StringArray& lengthChoices() { static const juce::StringArray c { "10 s", "20 s", "30 s", "45 s" }; return c; }
        const juce::StringArray& noteNames() { static const juce::StringArray c { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; return c; }

        juce::AudioProcessorValueTreeState::ParameterLayout layout()
        {
            using namespace juce;
            std::vector<std::unique_ptr<RangedAudioParameter>> p;
            p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "lanes", 1 }, "Lanes", laneChoices(), 0));
            p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "bars", 1 }, "Bars", barChoices(), 1));
            p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "root", 1 }, "Root", noteNames(), 9));
            p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "scale", 1 }, "Scale", scaleNames(), 1));
            p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "focus", 1 }, "Preset Focus", focusNames(), 0));
            p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "align", 1 }, "Alignment", alignNames(), 3));
            p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "length", 1 }, "Render Length", lengthChoices(), 2));
            p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "density", 1 }, "Density", 0.0f, 1.0f, 0.5f));
            p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "whimsy", 1 }, "Whimsy", 0.0f, 1.0f, 0.5f));
            p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "swing", 1 }, "Swing", 0.0f, 1.0f, 0.0f));
            p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "grain", 1 }, "Grain Size", 0.0f, 1.0f, 0.4f));
            p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "level", 1 }, "Level", 0.0f, 1.5f, 0.8f));
            p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "live", 1 }, "Live", false));
            p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "synthlive", 1 }, "Live Synths", false));
            p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "play", 1 }, "Play", false));
            p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "trigger", 1 }, "Trigger", StringArray { "Free", "Keys" }, 0));
            return { p.begin(), p.end() };
        }

        bool hasSocket (const aquanode::ModuleDescriptor& d, aquanode::SocketKind k, aquanode::SocketDirection dir, juce::String* id = nullptr)
        {
            for (const auto& s : d.sockets)
                if (s.kind == k && s.direction == dir && ! s.hidden)
                {
                    if (id != nullptr) *id = s.id;
                    return true;
                }
            return false;
        }

        bool isDrumKit (const juce::String& typeId)
        {
            return typeId == "osc.tr808" || typeId == "osc.tr909" || typeId == "osc.aquadrumkit" || typeId == "osc.tablakit";
        }

        // modules that need something loaded before they make a sound
        bool needsMaterial (const juce::String& t)
        {
            for (auto* w : { "sampl", "slicer", "gran", "resynth", "foundry", "loop", "drumpads", "audioin", "vocod", "tape", "phrase" })
                if (t.containsIgnoreCase (w)) return true;
            return false;
        }

        juce::uint32 laneBit (int i) { return 1u << (juce::uint32) i; }
    }

    //==========================================================================
    const std::vector<Choice>& choices()
    {
        static const std::vector<Choice> list = []
        {
            std::vector<Choice> v;
            for (const auto& g : aquanode::presets::generators())
                if (g.id != "gen.DAW" && g.id != "gen.random" && g.random != nullptr)
                    v.push_back ({ g.id, g.label, 0 });
            namespace rp = aquanode::plugins::randompreset;
            for (const auto* s : rp::sources())
            {
                if (s->pluginId == "covegroove" || s->pluginId == "phrasemaker" || s->pluginId == "aquanode" || s->pluginId == "fruitgui"
                    || aquanode::plugins::isEffectPluginId (s->pluginId))
                    continue;
                v.push_back ({ "plugin:" + s->pluginId, s->name, 1 });
            }
            for (const auto& r : aquanode::ModuleFactory::instance().all())
            {
                const auto& d = r.descriptor;
                if (d.section != aquanode::ModuleSection::Oscillator || ! d.listedInSidebar || d.typeId.startsWith ("plugin.")
                    || isDrumKit (d.typeId) || needsMaterial (d.typeId)
                    || ! hasSocket (d, aquanode::SocketKind::Midi, aquanode::SocketDirection::Input)
                    || ! hasSocket (d, aquanode::SocketKind::Audio, aquanode::SocketDirection::Output))
                    continue;
                v.push_back ({ "module:" + d.typeId, d.displayName, 2 });
            }
            if (rp::find ("covegroove") != nullptr) v.push_back ({ "drums:covegroove", "Cove Groove", 3 });
            for (auto* t : { "osc.tr808", "osc.tr909", "osc.aquadrumkit", "osc.tablakit" })
                if (auto* r = aquanode::ModuleFactory::instance().find (t))
                    v.push_back ({ juce::String ("drums:") + t, r->descriptor.displayName, 3 });
            return v;
        }();
        return list;
    }

    juce::String choiceName (const juce::String& id)
    {
        for (const auto& c : choices())
            if (c.id == id) return c.name;
        return {};
    }

    //==========================================================================
    PhraseMakerProcessor::PhraseMakerProcessor()
        : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
          juce::Thread ("Phrase Maker"),
          apvts (*this, nullptr, "PhraseMaker", layout()),
          lanes ((size_t) kMaxLanes)
    {
        for (int i = 0; i < kMaxLanes; ++i)
        {
            gains[(size_t) i] = 0.8f; pans[(size_t) i] = 0.0f;
            mutes[(size_t) i] = false; solos[(size_t) i] = false; locks[(size_t) i] = false;
            meters[(size_t) i] = 0.0f;
            laneStates[(size_t) i] = idle;
            liveVol[(size_t) i] = liveVolTarget[(size_t) i] = 0.5f;
        }
        // a start: two drum lanes, a chord bloom, the rest any synth
        lanes[0].source = Source::Drums;
        lanes[1].source = Source::Drums;
        lanes[2].source = Source::Bloom;
        noteScratch.reserve (64);
        apvts.addParameterListener ("live", &liveWatch);
        apvts.addParameterListener ("synthlive", &liveWatch);
        synthEvents.reserve (2048);
        startTimerHz (20);
        startThread (juce::Thread::Priority::low);
    }

    PhraseMakerProcessor::~PhraseMakerProcessor()
    {
        stopTimer();
        apvts.removeParameterListener ("live", &liveWatch);
        apvts.removeParameterListener ("synthlive", &liveWatch);
        {
            const juce::SpinLock::ScopedLockType sl (synthLock);
            synthSet = nullptr;
        }
        for (auto& ls : laneSynths) ls = nullptr;
        retiredSets.clear();
        retiredSynths.clear();
        signalThreadShouldExit();
        notify();
        stopThread (4000);
        job.reset();
    }

    //==========================================================================
    int PhraseMakerProcessor::laneCount() const
    {
        const int i = (int) apvts.getRawParameterValue ("lanes")->load();
        return i == 2 ? 24 : i == 1 ? 16 : 12;
    }

    Settings PhraseMakerProcessor::settings() const
    {
        Settings s;
        auto v = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
        const int bi = (int) v ("bars");
        s.bars = bi == 0 ? 1 : bi == 1 ? 2 : bi == 2 ? 4 : 8;
        s.bpm = juce::jlimit (30.0, 300.0, hostBpm.load());
        s.root = (int) v ("root");
        s.scale = (int) v ("scale");
        s.focus = (int) v ("focus");
        s.align = (int) v ("align");
        s.density = v ("density");
        s.whimsy = v ("whimsy");
        s.swing = v ("swing");
        s.grainSize = v ("grain");
        return s;
    }

    Lane PhraseMakerProcessor::lane (int i) const
    {
        const juce::ScopedLock sl (laneLock);
        return lanes[(size_t) juce::jlimit (0, kMaxLanes - 1, i)];
    }

    void PhraseMakerProcessor::setLaneSource (int i, Source s)
    {
        {
            const juce::ScopedLock sl (laneLock);
            auto& l = lanes[(size_t) i];
            if (l.source == s) return;
            l.source = s;
            l.synth = {};
            l.synthEdited = false;
        }
        bump();
    }

    void PhraseMakerProcessor::setLaneSynth (int i, const juce::String& id)
    {
        {
            const juce::ScopedLock sl (laneLock);
            auto& l = lanes[(size_t) i];
            l.synth = id;
            l.synthEdited = false;
            if (id.startsWith ("drums:")) l.source = Source::Drums;
            else if (l.source != Source::Bloom) l.source = id.isEmpty() ? Source::RandomSynth : Source::Synth;
        }
        bump();
    }

    bool PhraseMakerProcessor::loadLaneSample (int i, std::unique_ptr<juce::InputStream> in, const juce::String& name)
    {
        if (in == nullptr) return false;
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (std::move (in)));
        if (r == nullptr || r->lengthInSamples <= 0) return false;
        const int n = (int) std::min<juce::int64> (r->lengthInSamples, (juce::int64) (r->sampleRate * 60.0));
        juce::AudioBuffer<float> buf ((int) juce::jlimit (1u, 2u, r->numChannels), n);
        r->read (&buf, 0, n, 0, true, buf.getNumChannels() > 1);
        // kept at the store rate
        auto a = std::make_shared<Audio>();
        const double ratio = r->sampleRate / kStoreRate;
        const int m = juce::jmax (1, (int) (n / ratio));
        a->l.resize ((size_t) m);
        if (buf.getNumChannels() > 1) a->r.resize ((size_t) m);
        for (int ch = 0; ch < buf.getNumChannels(); ++ch)
        {
            auto& dst = ch == 0 ? a->l : a->r;
            const float* src = buf.getReadPointer (ch);
            for (int k = 0; k < m; ++k)
            {
                const double p = k * ratio;
                const int i0 = juce::jmin (n - 1, (int) p);
                const int i1 = juce::jmin (n - 1, i0 + 1);
                dst[(size_t) k] = src[i0] + (src[i1] - src[i0]) * (float) (p - i0);
            }
        }
        {
            const juce::ScopedLock sl (laneLock);
            auto& l = lanes[(size_t) i];
            l.source = Source::Sample;
            l.audio = a;
            l.userSample = true;
            l.drums = false;
            l.name = name;
            l.grains.clear();
            l.events.clear();
            l.synthState = nullptr;
            l.synthEdited = false;
            l.notes.clear();
            l.gateOnly = false;
            ++l.synthVersion;
        }
        requestPipeline (laneBit (i), laneBit (i), laneBit (i));
        bump();
        return true;
    }

    void PhraseMakerProcessor::clearLane (int i)
    {
        {
            const juce::ScopedLock sl (laneLock);
            auto& l = lanes[(size_t) i];
            l.audio = nullptr;
            l.userSample = false;
            l.name = {};
            l.grains.clear();
            l.events.clear();
            l.synthState = nullptr;
            l.synthEdited = false;
            l.notes.clear();
            ++l.synthVersion;
            if (l.source == Source::Sample) l.source = Source::RandomSynth;
        }
        needBounce = true;
        notify();
        bump();
    }

    void PhraseMakerProcessor::setLaneShape (int i, int kind)
    {
        {
            const juce::ScopedLock sl (laneLock);
            auto& sh = lanes[(size_t) i].shape;
            if (kind != 0 && sh.kind == 0)
            {
                // a shape of that kind with movements of its own
                auto s = settings();
                s.whimsy = juce::jmax (0.6f, s.whimsy);
                juce::Random rnd;
                do sh = randomShape (s, lanes[(size_t) i].drums, rnd); while (sh.kind == 0);
            }
            sh.kind = juce::jlimit (0, shapeNames().size() - 1, kind);
        }
        needBounce = true;
        notify();
        bump();
    }

    //==========================================================================
    // the lanes' synths, alive
    bool PhraseMakerProcessor::hasSynth (int i) const
    {
        const juce::ScopedLock sl (laneLock);
        const auto& st = lanes[(size_t) juce::jlimit (0, kMaxLanes - 1, i)].synthState;
        return st != nullptr && st->getSize() > 0;
    }

    std::shared_ptr<PhraseMakerProcessor::LaneSynth> PhraseMakerProcessor::makeLaneSynth (int i)
    {
        std::shared_ptr<const juce::MemoryBlock> state;
        int version = 0;
        {
            const juce::ScopedLock sl (laneLock);
            state = lanes[(size_t) i].synthState;
            version = lanes[(size_t) i].synthVersion;
        }
        if (state == nullptr || state->getSize() == 0) return nullptr;
        auto ls = std::make_shared<LaneSynth>();
        ls->proc = std::make_unique<AquanodeModularAudioProcessor>();
        ls->proc->nestingLevel = AquanodeModularAudioProcessor::kMaxNestingLevel;
        ls->proc->setStateInformation (state->getData(), (int) state->getSize());
        ls->proc->patchBpm.store (hostBpm.load());
        ls->block = juce::jmax (32, maxBlock);
        const int chans = juce::jmax (2, ls->proc->getTotalNumInputChannels(), ls->proc->getTotalNumOutputChannels());
        ls->proc->setPlayConfigDetails (ls->proc->getTotalNumInputChannels(), ls->proc->getTotalNumOutputChannels(), sampleRate, ls->block);
        ls->proc->prepareToPlay (sampleRate, ls->block);
        ls->buf.setSize (chans, ls->block);
        ls->midi.ensureSize (4096);
        ls->offs.reserve (256);
        ls->version = version;
        return ls;
    }

    void PhraseMakerProcessor::publishSynths()
    {
        auto set = std::make_shared<SynthSet> (laneSynths);
        std::shared_ptr<const SynthSet> old;
        {
            const juce::SpinLock::ScopedLockType sl (synthLock);
            old = std::move (synthSet);
            synthSet = std::move (set);
        }
        // the old set (and any synth only it still holds) goes once the audio thread has let go
        if (old != nullptr)
        {
            for (auto& ls : *old)
                if (ls != nullptr) retiredSynths.push_back (ls);
            retiredSets.push_back (std::move (old));
        }
    }

    // Live Synths on: every lane with a synth runs it; off: only an opened one runs
    void PhraseMakerProcessor::syncLiveSynths()
    {
        const bool live = apvts.getRawParameterValue ("synthlive")->load() > 0.5f;
        const bool rebuild = synthsNeedRebuild.exchange (false);
        bool changed = false;
        for (int i = 0; i < kMaxLanes; ++i)
        {
            auto& ls = laneSynths[(size_t) i];
            const bool opened = ls != nullptr && ls->opened.load();
            int version = 0;
            bool has = false;
            {
                const juce::ScopedLock sl (laneLock);
                version = lanes[(size_t) i].synthVersion;
                has = lanes[(size_t) i].synthState != nullptr && lanes[(size_t) i].synthState->getSize() > 0;
            }
            const bool want = has && ((live && i < laneCount()) || opened);
            if (! want)
            {
                if (ls != nullptr) { ls = nullptr; changed = true; }
                continue;
            }
            if (ls == nullptr || (! opened && (ls->version != version || rebuild)))
            {
                ls = makeLaneSynth (i);
                changed = true;
            }
        }
        if (changed || live != synthsWereLive) publishSynths();
        synthsWereLive = live;
    }

    void PhraseMakerProcessor::captureOpenSynth (int i)
    {
        auto& ls = laneSynths[(size_t) i];
        if (ls == nullptr || ! ls->opened.load() || ls->proc == nullptr) return;
        auto st = std::make_shared<juce::MemoryBlock>();
        ls->proc->getStateInformation (*st);
        const juce::ScopedLock sl (laneLock);
        auto& l = lanes[(size_t) i];
        l.synthState = st;
        l.synthEdited = true;
        ls->version = ++l.synthVersion;   // the open one is this version
    }

    bool PhraseMakerProcessor::isSynthOpen (int i) const
    {
        if (i < 0 || i >= kMaxLanes) return false;
        const auto& ls = laneSynths[(size_t) i];
        return ls != nullptr && ls->opened.load();
    }

    std::shared_ptr<AquanodeModularAudioProcessor> PhraseMakerProcessor::openSynth (int i)
    {
        if (i < 0 || i >= kMaxLanes || ! hasSynth (i)) return nullptr;
        auto& ls = laneSynths[(size_t) i];
        if (ls == nullptr)
        {
            ls = makeLaneSynth (i);
            if (ls == nullptr) return nullptr;
        }
        ls->opened = true;
        publishSynths();
        return std::shared_ptr<AquanodeModularAudioProcessor> (ls, ls->proc.get());   // keeps it while the editor shows it
    }

    void PhraseMakerProcessor::closeSynth (int i)
    {
        if (i < 0 || i >= kMaxLanes || ! isSynthOpen (i)) return;
        captureOpenSynth (i);
        if (auto& ls = laneSynths[(size_t) i]; ls != nullptr) ls->opened = false;
        syncLiveSynths();   // kept for Live Synths, or let go
        bump();
    }

    //==========================================================================
    void PhraseMakerProcessor::requestPipeline (juce::uint32 slice, juce::uint32 align, juce::uint32 shape)
    {
        actionSeed = (juce::uint32) juce::Random::getSystemRandom().nextInt() ^ (juce::uint32) juce::Time::getMillisecondCounter();
        sliceMask.fetch_or (slice);
        alignMask.fetch_or (align);
        shapeMask.fetch_or (shape);
        needBounce = true;
        notify();
    }

    void PhraseMakerProcessor::setStatus (const juce::String& s)
    {
        { const juce::ScopedLock sl (statusLock); status = s; }
        bump();
    }

    void PhraseMakerProcessor::generateAll()
    {
        const int n = laneCount();
        const auto s = settings();
        juce::uint32 all = 0;
        for (int i = 0; i < n; ++i) all |= laneBit (i);

        if (s.focus == fUserSamples)
        {
            // every lane from the samples there are
            std::vector<std::shared_ptr<const Audio>> mine;
            std::vector<juce::String> names;
            {
                const juce::ScopedLock sl (laneLock);
                for (int i = 0; i < kMaxLanes; ++i)
                    if (lanes[(size_t) i].userSample && lanes[(size_t) i].audio != nullptr)
                    {
                        mine.push_back (lanes[(size_t) i].audio);
                        names.push_back (lanes[(size_t) i].name);
                    }
                if (! mine.empty())
                    for (int i = 0, k = 0; i < n; ++i)
                    {
                        auto& l = lanes[(size_t) i];
                        if (l.userSample || locks[(size_t) i].load()) continue;
                        l.source = Source::Sample;
                        l.audio = mine[(size_t) (k % (int) mine.size())];
                        l.name = names[(size_t) (k % (int) mine.size())];
                        l.drums = false;
                        ++k;
                    }
            }
            if (mine.empty())
            {
                setStatus ("User Samples Only: load a sample into a lane first (the folder button on a lane)");
                return;
            }
            requestPipeline (all, all, all);
            setStatus ("Cutting your samples into grains");
            return;
        }

        stopRendering();
        for (int i = 0; i < n; ++i) captureOpenSynth (i);
        juce::uint32 rendering = 0;
        {
            const juce::ScopedLock sl (laneLock);
            for (int i = 0; i < n; ++i)
            {
                if (locks[(size_t) i].load() || lanes[(size_t) i].source == Source::Sample) continue;
                renderQueue.push_back (i);
                laneStates[(size_t) i] = queued;
                rendering |= laneBit (i);
            }
        }
        rendersPending = (int) renderQueue.size();
        generationMask = rendering;
        // lanes with nothing to render get their grains and place in the phrase now
        sliceMask.fetch_or (all & ~rendering);
        if (rendering == 0) requestPipeline (all, all, all);
        setStatus (rendering != 0 ? "Rendering " + juce::String (renderQueue.size()) + " lanes" : "Cutting the lanes into grains");
    }

    void PhraseMakerProcessor::renderLane (int i)
    {
        captureOpenSynth (i);
        {
            const juce::ScopedLock sl (laneLock);
            if (lanes[(size_t) i].source == Source::Sample) return;
        }
        if (std::find (renderQueue.begin(), renderQueue.end(), i) != renderQueue.end()) return;
        if (currentLane.load() == i && jobState.load() != 0) return;
        renderQueue.push_back (i);
        laneStates[(size_t) i] = queued;
        rendersPending.fetch_add (1);
        bump();
    }

    void PhraseMakerProcessor::reslice()
    {
        juce::uint32 all = 0;
        for (int i = 0; i < laneCount(); ++i) all |= laneBit (i);
        requestPipeline (all, all, 0);
        setStatus ("New grains and a new phrase");
    }

    void PhraseMakerProcessor::realign()
    {
        juce::uint32 all = 0;
        for (int i = 0; i < laneCount(); ++i) all |= laneBit (i);
        requestPipeline (0, all, 0);
        setStatus ("A new phrase");
    }

    void PhraseMakerProcessor::reshape()
    {
        juce::uint32 all = 0;
        for (int i = 0; i < laneCount(); ++i) all |= laneBit (i);
        requestPipeline (0, 0, all);
        setStatus ("New filters and shapes");
    }

    void PhraseMakerProcessor::stopRendering()
    {
        for (int i : renderQueue) laneStates[(size_t) i] = idle;
        renderQueue.clear();
        int running = 1;
        if (jobState.compare_exchange_strong (running, 3))
            notify();   // the worker lets go of it (4), then the timer drops it
        rendersPending = jobState.load() != 0 ? 1 : 0;
        generationMask = 0;
        bump();
    }

    //==========================================================================
    juce::String PhraseMakerProcessor::pickChoice (Source src, const juce::String& fixed, const Settings& s, juce::Random& rnd) const
    {
        if (fixed.isNotEmpty()) return fixed;
        const auto& all = choices();
        std::vector<const Choice*> pool;
        auto matches = [] (const Choice& c, std::initializer_list<const char*> words)
        {
            for (auto* w : words) if (c.name.containsIgnoreCase (w) || c.id.containsIgnoreCase (w)) return true;
            return false;
        };
        for (const auto& c : all)
        {
            if (src == Source::Drums) { if (c.group == 3) pool.push_back (&c); continue; }
            if (c.group == 3) continue;
            if (c.id == "gen.Kick" || c.id == "gen.Perc") { if (src == Source::RandomSynth && s.focus == fAnything) pool.push_back (&c); continue; }
            const bool chordy = matches (c, { "pad", "keys", "chord", "piano", "rhodes", "organ", "suitcase", "bell", "pluck", "string" });
            if (s.focus == fMellowPiano)
            {
                if (matches (c, { "keys", "piano", "rhodes", "suitcase", "chord", "organ", "bell" }) || c.group == 1) pool.push_back (&c);
            }
            else if (s.focus == fCozy || src == Source::Bloom)
            {
                if (chordy || c.group == 1) pool.push_back (&c);
            }
            else
                pool.push_back (&c);
        }
        if (pool.empty()) for (const auto& c : all) if (c.group != 3) pool.push_back (&c);
        if (pool.empty()) return {};
        // the generators a little more often: they are built for this
        for (int tries = 0; tries < 3; ++tries)
        {
            const auto* c = pool[(size_t) rnd.nextInt ((int) pool.size())];
            if (c->group == 0 || src == Source::Drums || rnd.nextFloat() < 0.45f) return c->id;
        }
        return pool[(size_t) rnd.nextInt ((int) pool.size())]->id;
    }

    bool PhraseMakerProcessor::setupJob (int laneIndex, int attempt)
    {
        auto j = std::make_unique<Job>();
        j->lane = laneIndex;
        j->attempt = attempt;
        j->settings = settings();
        Lane l = lane (laneIndex);
        juce::Random rnd ((juce::int64) juce::Time::getHighResolutionTicks() + laneIndex * 7919 + attempt * 104729);
        // an opened and changed synth is recorded again as it is
        const bool edited = attempt == 0 && l.synthEdited && l.synthState != nullptr && l.synthState->getSize() > 0;
        j->choiceId = edited ? (l.synth.isNotEmpty() ? l.synth : juce::String ("edited"))
                             : pickChoice (l.source, attempt > 0 ? juce::String() : l.synth, j->settings, rnd);
        if (j->choiceId.isEmpty()) return false;
        j->drums = edited ? l.drums : j->choiceId.startsWith ("drums:");
        const auto lengthIdx = (int) apvts.getRawParameterValue ("length")->load();
        const double seconds = lengthIdx == 0 ? 10.0 : lengthIdx == 1 ? 20.0 : lengthIdx == 3 ? 45.0 : 30.0;
        j->total = (juce::int64) (seconds * kStoreRate);

        auto patch = std::make_unique<AquanodeModularAudioProcessor>();
        patch->nestingLevel = AquanodeModularAudioProcessor::kMaxNestingLevel;
        patch->patchBpm.store (j->settings.bpm);
        const bool bloom = l.source == Source::Bloom;
        int baseNote = 36;
        juce::String name, category;
        const auto id = j->choiceId;
        const juce::uint32 seed = (juce::uint32) rnd.nextInt();

        auto wireOut = [] (AquanodeModularAudioProcessor& p, int mod)
        {
            const int out = p.addModule ("io.audioOut", { 520, 60 });
            if (auto* inst = p.getInstance (mod))
            {
                // every audio output into the one Audio Out (a stereo pair, or one mono out)
                for (const auto& s : inst->descriptor().sockets)
                    if (s.kind == aquanode::SocketKind::Audio && s.direction == aquanode::SocketDirection::Output && ! s.hidden)
                        p.addCable (mod, s.id, out, "audioIn");
            }
        };
        auto rollPlugin = [&] (AquanodeModularAudioProcessor& p, int mod, const juce::String& pluginId)
        {
            namespace rp = aquanode::plugins::randompreset;
            auto* inst = p.getInstance (mod);
            auto* host = inst != nullptr ? dynamic_cast<aquanode::plugins::HostedPluginModule*> (inst->dsp.get()) : nullptr;
            const auto* src = rp::find (pluginId);
            if (host == nullptr || host->getPlugin() == nullptr || src == nullptr) return juce::String();
            const auto& lists = rp::listsOf (*src);
            int kind = lists.defaultKind;
            // a kind that suits the focus, where the plugin has one
            juce::StringArray want;
            if (j->settings.focus == fMellowPiano) want = { "Keys", "Piano", "EP", "Chord" };
            else if (j->settings.focus == fCozy || bloom) want = { "Pad", "Keys", "Pluck", "Chord" };
            for (const auto& w : want)
            {
                const int k = lists.kinds.indexOf (w, true);
                if (k >= 0) { kind = k; break; }
                bool found = false;
                for (int k2 = 0; k2 < lists.kinds.size(); ++k2)
                    if (lists.kinds[k2].containsIgnoreCase (w)) { kind = k2; found = true; break; }
                if (found) break;
            }
            category = lists.kinds[kind];
            return src->name + ": " + src->roll (*host->getPlugin(), kind, lists.defaultGenre, lists.defaultEngine, seed);
        };

        bool ok = true;
        if (edited)
        {
            patch->setStateInformation (l.synthState->getData(), (int) l.synthState->getSize());
            name = l.name;
            category = l.name;
            if (j->drums)
                for (int m : patch->getModuleIds())
                    if (auto* inst = patch->getInstance (m); inst != nullptr && inst->dsp->paramIndex ("base") >= 0)
                        { baseNote = (int) inst->dsp->getParameter ("base"); break; }
        }
        else if (id.startsWith ("gen."))
        {
            const auto* g = aquanode::presets::findGenerator (id);
            auto build = g != nullptr ? g->random (seed) : nullptr;
            if (build == nullptr) ok = false;
            else name = patch->generatePatch (build);
            category = g != nullptr ? g->label : juce::String();
        }
        else
        {
            patch->generatePatch ([&] (AquanodeModularAudioProcessor& p) -> juce::String
            {
                if (id.startsWith ("plugin:") || id == "drums:covegroove")
                {
                    const auto pid = id.fromFirstOccurrenceOf (":", false, false);
                    const int m = p.addModule ("plugin." + pid, { 60, 60 });
                    if (m < 0) { ok = false; return {}; }
                    wireOut (p, m);
                    name = rollPlugin (p, m, pid);
                    if (pid == "covegroove")
                        if (auto* host = dynamic_cast<aquanode::plugins::HostedPluginModule*> (p.getInstance (m)->dsp.get()))
                            for (auto* prm : host->getPlugin()->getParameters())
                                if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (prm))
                                {
                                    if (ranged->getParameterID() == "run") ranged->setValueNotifyingHost (1.0f);
                                    if (ranged->getParameterID() == "clock") ranged->setValueNotifyingHost (ranged->convertTo0to1 (1.0f));
                                }
                }
                else
                {
                    const auto type = id.fromFirstOccurrenceOf (":", false, false);
                    const int m = p.addModule (type, { 60, 60 });
                    if (m < 0) { ok = false; return {}; }
                    wireOut (p, m);
                    auto* inst = p.getInstance (m);
                    const auto& d = inst->descriptor();
                    name = d.displayName;
                    category = d.displayName;
                    if (j->drums)
                    {
                        if (inst->dsp->paramIndex ("base") >= 0) baseNote = (int) inst->dsp->getParameter ("base");
                    }
                    else
                    {
                        // a sound of its own: its knobs moved from where they start
                        juce::Random mr ((juce::int64) seed);
                        for (const auto& prm : d.params)
                            if (! aquanode::mutation::skipsParam (d, prm))
                                inst->dsp->setParameter (prm.id, aquanode::mutation::mutateValue (prm, inst->dsp->getParameter (prm.id), 0.45f, mr));
                    }
                }
                return name;
            });
        }
        if (! ok) return false;
        patch->patchBpm.store (j->settings.bpm);   // a generator may have set its own

        if (! edited && bloom && ! j->drums)
        {
            // a MIDI Bloom in front, autoplaying in the key: every MIDI In there is hears it
            const int b = patch->addModule ("util.midibloom", { 60, 400 });
            if (auto* inst = patch->getInstance (b))
            {
                inst->dsp->setParameter ("play", 1.0f);
                inst->dsp->setParameter ("key", (float) j->settings.root);
                if (inst->dsp->paramIndex ("character") >= 0)
                    inst->dsp->setParameter ("character", (float) rnd.nextInt (juce::jmax (1, inst->descriptor().params[(size_t) inst->dsp->paramIndex ("character")].choices.size())));
                for (int other : patch->getModuleIds())
                {
                    if (other == b) continue;
                    if (auto* o = patch->getInstance (other))
                        for (const auto& s : o->descriptor().sockets)
                            if (s.kind == aquanode::SocketKind::Midi && s.direction == aquanode::SocketDirection::Input && ! s.hidden)
                                patch->addCable (b, "midiOut", other, s.id);
                }
                patch->routingChanged();
            }
            name = "Bloom: " + name;
        }

        // what it plays while it is recorded
        std::vector<Note> notes;
        const double secs = (double) j->total / kStoreRate;
        // a groove or a bloom plays by itself: no notes for it
        j->gateOnly = edited ? l.gateOnly : (id == "drums:covegroove" || (bloom && ! j->drums));
        j->keepEdited = edited;
        if (j->gateOnly) {}
        else if (j->drums)
            notes = drumPerformance (j->settings, baseNote, secs, rnd);
        else
        {
            const bool chords = j->settings.focus == fMellowPiano
                             || (category.containsIgnoreCase ("pad") || category.containsIgnoreCase ("chord") || category.containsIgnoreCase ("keys"))
                                    ? rnd.nextFloat() < 0.8f : rnd.nextFloat() < 0.25f;
            notes = performance (j->settings, category, chords, secs, rnd);
        }
        const juce::int64 settle = 1024;
        for (const auto& nt : notes)
        {
            const auto on = settle + (juce::int64) (nt.start * kStoreRate);
            const auto off = settle + (juce::int64) ((nt.start + nt.length) * kStoreRate);
            j->midi.push_back ({ on, juce::MidiMessage::noteOn (1, juce::jlimit (0, 127, nt.pitch), juce::jlimit (0.05f, 1.0f, nt.velocity)) });
            j->midi.push_back ({ off, juce::MidiMessage::noteOff (1, juce::jlimit (0, 127, nt.pitch)) });
        }
        std::stable_sort (j->midi.begin(), j->midi.end(), [] (auto& a, auto& b) { return a.first < b.first; });
        j->perf = notes;
        j->total += settle;
        j->name = name.isNotEmpty() ? name : choiceName (id);
        j->category = category;
        j->patch = std::move (patch);
        job = std::move (j);
        currentLane = laneIndex;
        progress = 0.0f;
        laneStates[(size_t) laneIndex] = rendering;
        jobState = 1;
        notify();
        return true;
    }

    void PhraseMakerProcessor::renderChunk()
    {
        auto& j = *job;
        const juce::ScopedNoDenormals noDenormals;
        if (! j.prepared)
        {
            j.patch->setPlayConfigDetails (j.patch->getTotalNumInputChannels(), j.patch->getTotalNumOutputChannels(), kStoreRate, 512);
            j.patch->prepareToPlay (kStoreRate, 512);
            j.l.reserve ((size_t) j.total);
            j.r.reserve ((size_t) j.total);
            j.prepared = true;
        }
        const int chans = juce::jmax (2, j.patch->getTotalNumInputChannels(), j.patch->getTotalNumOutputChannels());
        juce::AudioBuffer<float> buf (chans, 512);
        juce::MidiBuffer midi;
       #if JUCE_WASM
        const double budget = 8.0;
       #else
        const double budget = 40.0;
       #endif
        const double t0 = juce::Time::getMillisecondCounterHiRes();
        while (j.done < j.total && juce::Time::getMillisecondCounterHiRes() - t0 < budget && jobState.load() == 1)
        {
            const int n = (int) std::min<juce::int64> (512, j.total - j.done);
            buf.clear();
            midi.clear();
            while (j.midiIndex < j.midi.size() && j.midi[j.midiIndex].first < j.done + n)
            {
                const auto& e = j.midi[j.midiIndex++];
                midi.addEvent (e.second, (int) std::max<juce::int64> (0, e.first - j.done));
            }
            juce::AudioBuffer<float> view (buf.getArrayOfWritePointers(), chans, n);
            j.patch->processBlock (view, midi);
            const float* L = view.getReadPointer (0);
            const float* R = view.getReadPointer (juce::jmin (1, chans - 1));
            j.l.insert (j.l.end(), L, L + n);
            j.r.insert (j.r.end(), R, R + n);
            j.done += n;
        }
        progress = (float) j.done / (float) std::max<juce::int64> (1, j.total);
        if (j.done >= j.total)
        {
            j.patch->releaseResources();
            int running = 1;
            jobState.compare_exchange_strong (running, 2);
        }
    }

    void PhraseMakerProcessor::finishJob()
    {
        auto j = std::move (job);
        const int li = j->lane;
        // the synth itself, kept with the lane (to open it, or to play it live)
        auto synthState = std::make_shared<juce::MemoryBlock>();
        if (j->patch != nullptr) j->patch->getStateInformation (*synthState);
        j->patch.reset();    // the scratch patch goes on the message thread
        // the settle blocks off; one sound at full scale, no click at the end
        const int settle = 1024;
        if ((int) j->l.size() > settle)
        {
            j->l.erase (j->l.begin(), j->l.begin() + settle);
            j->r.erase (j->r.begin(), j->r.begin() + settle);
        }
        float pk = 0.0f;
        bool stereo = false;
        for (size_t i = 0; i < j->l.size(); ++i)
        {
            if (! std::isfinite (j->l[i]) || ! std::isfinite (j->r[i])) { j->l[i] = j->r[i] = 0.0f; }
            pk = juce::jmax (pk, std::abs (j->l[i]), std::abs (j->r[i]));
            if (! stereo && std::abs (j->l[i] - j->r[i]) > 1.0e-4f) stereo = true;
        }
        if (pk < 1.0e-4f)
        {
            // silent: another sound (three tries)
            if (j->attempt < 3 && setupJob (li, j->attempt + 1)) return;
            laneStates[(size_t) li] = idle;
            setStatus ("Lane " + juce::String (li + 1) + " stayed silent - try RENDER on it again");
        }
        else
        {
            const float g = 0.9f / pk;
            const int fade = juce::jmin ((int) j->l.size(), 441);
            for (size_t i = 0; i < j->l.size(); ++i) { j->l[i] *= g; j->r[i] *= g; }
            for (int i = 0; i < fade; ++i)
            {
                const float f = (float) i / fade;
                j->l[j->l.size() - 1 - (size_t) i] *= f;
                j->r[j->r.size() - 1 - (size_t) i] *= f;
            }
            auto a = std::make_shared<Audio>();
            a->l = std::move (j->l);
            if (stereo) a->r = std::move (j->r);
            a->rate = kStoreRate;
            {
                const juce::ScopedLock sl (laneLock);
                auto& l = lanes[(size_t) li];
                l.audio = a;
                l.name = j->name;
                l.drums = j->drums;
                l.userSample = false;
                l.synthState = synthState;
                l.synthEdited = j->keepEdited;
                l.notes = j->perf;
                l.renderGain = g;
                l.gateOnly = j->gateOnly;
                ++l.synthVersion;
            }
            laneStates[(size_t) li] = slicing;
            sliceMask.fetch_or (laneBit (li));
            if ((generationMask & laneBit (li)) == 0)
            {
                // a lane rendered on its own: a new place in the phrase for it alone
                alignMask.fetch_or (laneBit (li));
                shapeMask.fetch_or (laneBit (li));
                needBounce = true;
            }
        }
        currentLane = -1;
        jobState = 0;
        rendersPending = (int) renderQueue.size();
        if (renderQueue.empty() && generationMask != 0)
        {
            juce::uint32 all = 0;
            for (int i = 0; i < laneCount(); ++i) all |= laneBit (i);
            generationMask = 0;
            requestPipeline (0, all, all);
        }
        notify();
        bump();
    }

    void PhraseMakerProcessor::timerCallback()
    {
        if (jobState.load() == 4)
        {
            // stopped, and the worker has let go of it
            if (job != nullptr) { laneStates[(size_t) job->lane] = idle; job.reset(); }
            currentLane = -1;
            jobState = 0;
        }
        if (jobState.load() == 2) finishJob();
        while (jobState.load() == 0 && ! renderQueue.empty())
        {
            const int li = renderQueue.front();
            renderQueue.pop_front();
            setStatus ("Rendering lane " + juce::String (li + 1) + (renderQueue.empty() ? juce::String() : "  (" + juce::String (renderQueue.size()) + " more to go)"));
            if (! setupJob (li, 0))
            {
                laneStates[(size_t) li] = idle;
                continue;
            }
        }
        rendersPending = (int) renderQueue.size() + (jobState.load() != 0 ? 1 : 0);
        syncLiveSynths();
        retiredSets.erase (std::remove_if (retiredSets.begin(), retiredSets.end(), [] (auto& p) { return p.use_count() <= 1; }),
                           retiredSets.end());
        retiredSynths.erase (std::remove_if (retiredSynths.begin(), retiredSynths.end(), [] (auto& p) { return p.use_count() <= 1; }),
                             retiredSynths.end());
        // Live and Live Synths: one at a time (the one turned on last stays on)
        if (apvts.getRawParameterValue ("live")->load() > 0.5f && apvts.getRawParameterValue ("synthlive")->load() > 0.5f)
            apvts.getParameter (lastLiveOn.load() == 2 ? "live" : "synthlive")->setValueNotifyingHost (0.0f);
        // what the audio thread let go of
        const juce::ScopedLock rl (retiredLock);
        retired.erase (std::remove_if (retired.begin(), retired.end(), [] (auto& p) { return p.use_count() <= 1; }), retired.end());
    }

    //==========================================================================
    void PhraseMakerProcessor::run()
    {
        while (! threadShouldExit())
        {
            bool did = false;
            int cancelled = 3;
            jobState.compare_exchange_strong (cancelled, 4);
            if (jobState.load() == 1 && job != nullptr)
            {
                renderChunk();
                did = true;
            }
            else if (auto m = sliceMask.exchange (0); m != 0)
            {
                doSlice (m);
                did = true;
            }
            else if (rendersPending.load() == 0 && generationMask == 0)
            {
                if (auto a = alignMask.exchange (0); a != 0) { doAlign (a); did = true; }
                else if (auto s = shapeMask.exchange (0); s != 0) { doShape (s); did = true; }
                else if (needBounce.exchange (false)) { doBounce(); did = true; }
            }
            if (! did) wait (100);
           #if JUCE_WASM
            else wait (1);
           #endif
        }
    }

    void PhraseMakerProcessor::doSlice (juce::uint32 mask)
    {
        const auto s = settings();
        juce::Random rnd ((juce::int64) actionSeed.load() + 17);
        for (int i = 0; i < kMaxLanes; ++i)
        {
            if (((mask >> i) & 1u) == 0) continue;
            std::shared_ptr<const Audio> audio;
            bool drums;
            {
                const juce::ScopedLock sl (laneLock);
                audio = lanes[(size_t) i].audio;
                drums = lanes[(size_t) i].drums;
            }
            if (audio == nullptr) continue;
            laneStates[(size_t) i] = slicing;
            bump();
            auto grains = chop (*audio, drums, s, rnd);
            {
                const juce::ScopedLock sl (laneLock);
                if (lanes[(size_t) i].audio == audio)
                {
                    lanes[(size_t) i].grains = std::move (grains);
                    lanes[(size_t) i].events.clear();
                }
            }
            if (laneStates[(size_t) i].load() == slicing) laneStates[(size_t) i] = idle;
            alignMask.fetch_or (1u << i);
            bump();
            if (threadShouldExit()) return;
        }
        needBounce = true;
    }

    void PhraseMakerProcessor::doAlign (juce::uint32 mask)
    {
        const auto s = settings();
        juce::Random rnd ((juce::int64) actionSeed.load() + 31);
        std::vector<Lane> copy;
        { const juce::ScopedLock sl (laneLock); copy = lanes; }
        align (copy, laneCount(), s, rnd, mask);
        {
            const juce::ScopedLock sl (laneLock);
            for (int i = 0; i < kMaxLanes; ++i)
                if (((mask >> i) & 1u) != 0 && lanes[(size_t) i].audio == copy[(size_t) i].audio)
                {
                    lanes[(size_t) i].grains = copy[(size_t) i].grains;
                    lanes[(size_t) i].events = copy[(size_t) i].events;
                }
        }
        // a lane new to the phrase gets a shape too
        for (int i = 0; i < kMaxLanes; ++i)
            if (((mask >> i) & 1u) != 0)
            {
                const juce::ScopedLock sl (laneLock);
                if (lanes[(size_t) i].shape.vol[0] == 0.0f && lanes[(size_t) i].shape.vol[1] == 0.0f) shapeMask.fetch_or (1u << i);
            }
        needBounce = true;
        setStatus ("Phrase laid out: " + alignNames()[s.align] + ", " + juce::String (s.bars) + (s.bars == 1 ? " bar" : " bars")
                   + (apvts.getRawParameterValue ("play")->load() > 0.5f ? juce::String() : juce::String ("  -  press PLAY to hear it")));
    }

    void PhraseMakerProcessor::doShape (juce::uint32 mask)
    {
        const auto s = settings();
        juce::Random rnd ((juce::int64) actionSeed.load() + 47);
        const juce::ScopedLock sl (laneLock);
        for (int i = 0; i < kMaxLanes; ++i)
            if (((mask >> i) & 1u) != 0)
                lanes[(size_t) i].shape = randomShape (s, lanes[(size_t) i].drums, rnd);
        needBounce = true;
        bump();
    }

    void PhraseMakerProcessor::doBounce()
    {
        auto pb = std::make_shared<Playback>();
        { const juce::ScopedLock sl (laneLock); pb->lanes = lanes; }
        pb->settings = settings();
        pb->sr = sampleRate;
        const int n = laneCount();
        pb->loops.resize ((size_t) kMaxLanes);
        for (int i = 0; i < n; ++i)
        {
            pb->loops[(size_t) i] = bounce (pb->lanes[(size_t) i], pb->settings, pb->sr);
            if (threadShouldExit()) return;
        }
        std::shared_ptr<const Playback> old;
        {
            const juce::SpinLock::ScopedLockType sl (playLock);
            old = std::move (playback);
            playback = std::move (pb);
        }
        if (old != nullptr)
        {
            const juce::ScopedLock sl (retiredLock);
            retired.push_back (std::move (old));
        }
        bump();
    }

    std::shared_ptr<const PhraseMakerProcessor::Playback> PhraseMakerProcessor::currentPlayback()
    {
        const juce::SpinLock::ScopedTryLockType sl (playLock);
        if (! sl.isLocked()) return nullptr;
        return playback;
    }

    //==========================================================================
    void PhraseMakerProcessor::prepareToPlay (double sr, int block)
    {
        const bool changed = std::abs (sr - sampleRate) > 0.5;
        if (changed || block > maxBlock) synthsNeedRebuild = true;
        sampleRate = sr;
        maxBlock = juce::jmax (block, 32);
        scratch.setSize (4, maxBlock * 2);
        for (auto& st : liveShapes) st.reset (sr);
        if (changed) { needBounce = true; notify(); }
    }

    void PhraseMakerProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
    {
        const juce::ScopedNoDenormals noDenormals;
        const int n = buffer.getNumSamples();
        buffer.clear();

        bool restart = false;
        for (const auto m : midi)
        {
            const auto msg = m.getMessage();
            if (msg.isNoteOn()) { if (keysHeld == 0) restart = true; ++keysHeld; }
            else if (msg.isNoteOff()) keysHeld = juce::jmax (0, keysHeld - 1);
            else if (msg.isAllNotesOff()) keysHeld = 0;
        }

        // the synths alive (Live Synths, an opened lane)
        std::shared_ptr<const SynthSet> synths;
        {
            const juce::SpinLock::ScopedTryLockType sl (synthLock);
            if (sl.isLocked()) synths = synthSet;
            else synths = lastSynths;   // being swapped: the set of the block before
        }
        lastSynths = synths;
        const bool synthLive = apvts.getRawParameterValue ("synthlive")->load() > 0.5f;

        // where in the phrase: the transport's beat while it runs, else our own clock
        double bpm = 120.0, beat = 0.0;
        bool playing = false;
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
            {
                if (auto b = pos->getBpm(); b && *b > 1.0) bpm = *b;
                if (pos->getIsPlaying())
                    if (auto ppq = pos->getPpqPosition()) { beat = *ppq; playing = true; }
            }
        hostBpm = bpm;
        const bool keysMode = apvts.getRawParameterValue ("trigger")->load() > 0.5f;
        if (! playing)
        {
            if (restart && keysMode) ownBeat = 0.0;
            const bool own = keysMode ? keysHeld > 0 : apvts.getRawParameterValue ("play")->load() > 0.5f;
            if (own) { beat = ownBeat; playing = true; ownBeat += n * bpm / 60.0 / sampleRate; }
            else ownBeat = 0.0;
        }
        else if (keysMode && keysHeld == 0)
            playing = false;

        auto pb = currentPlayback();
        if (! playing || pb == nullptr)
        {
            lastBeat = -1.0;
            for (auto& m : meters) m = m.load() * 0.8f;
            // an opened synth still plays the keys; the others let their notes go
            if (synths != nullptr && scratch.getNumSamples() >= n)
                for (int i = 0; i < kMaxLanes; ++i)
                    if (auto* ls = (*synths)[(size_t) i].get())
                    {
                        const bool opened = ls->opened.load();
                        if (! opened && ! ls->wasPlaying && ls->offs.empty()) continue;
                        float* L = scratch.getWritePointer (0);
                        float* R = scratch.getWritePointer (1);
                        juce::FloatVectorOperations::clear (L, n);
                        juce::FloatVectorOperations::clear (R, n);
                        synthEvents.clear();
                        releaseAll (*ls);
                        if (opened) keysInto (midi);
                        runSynth (*ls, n, L, R);
                        if (! opened) continue;
                        const float g = gains[(size_t) i].load() * apvts.getRawParameterValue ("level")->load();
                        for (int k = 0; k < n; ++k)
                        {
                            buffer.addSample (0, k, std::tanh (L[k] * g));
                            if (buffer.getNumChannels() > 1) buffer.addSample (1, k, std::tanh (R[k] * g));
                        }
                    }
            synthClock += n;
            return;
        }
        lastBeat = beat;
        if (std::abs (pb->settings.bpm - bpm) > 0.05 || std::abs (pb->sr - sampleRate) > 0.5)
            if (! needBounce.load()) { needBounce = true; notify(); }

        const double loop = pb->settings.loopBeats();
        const double phaseBeat = beat - std::floor (beat / loop) * loop;
        const double beatsPerSample = bpm / 60.0 / sampleRate;
        const bool live = apvts.getRawParameterValue ("live")->load() > 0.5f;
        const float level = apvts.getRawParameterValue ("level")->load();
        const int count = juce::jmin (laneCount(), (int) pb->lanes.size());
        bool anySolo = false;
        for (int i = 0; i < count; ++i) anySolo = anySolo || solos[(size_t) i].load();
        float* outL = buffer.getWritePointer (0);
        float* outR = buffer.getWritePointer (juce::jmin (1, buffer.getNumChannels() - 1));
        if (scratch.getNumSamples() < n) return;   // a block larger than promised

        for (int i = 0; i < count; ++i)
        {
            const auto& ln = pb->lanes[(size_t) i];
            if (mutes[(size_t) i].load() || (anySolo && ! solos[(size_t) i].load()))
            {
                meters[(size_t) i] = 0.0f;
                if (synths != nullptr)
                    if (auto* ls = (*synths)[(size_t) i].get(); ls != nullptr && ! ls->offs.empty() && scratch.getNumSamples() >= n)
                    {
                        synthEvents.clear();
                        releaseAll (*ls);
                        runSynth (*ls, n, scratch.getWritePointer (0), scratch.getWritePointer (1));
                    }
                continue;
            }
            float* L = scratch.getWritePointer (0);
            float* R = scratch.getWritePointer (1);
            juce::FloatVectorOperations::clear (L, n);
            juce::FloatVectorOperations::clear (R, n);
            const float* auditionL = nullptr;
            const float* auditionR = nullptr;
            auto* ls = synths != nullptr ? (*synths)[(size_t) i].get() : nullptr;
            if (ls != nullptr && ! synthLive && ls->opened.load())
            {
                // opened: it plays the keys over the lane as it is
                float* aL = scratch.getWritePointer (2);
                float* aR = scratch.getWritePointer (3);
                synthEvents.clear();
                keysInto (midi);
                runSynth (*ls, n, aL, aR);
                auditionL = aL; auditionR = aR;
            }
            if (ls != nullptr && ! ln.userSample && synthLive)
            {
                // the lane's own synth, played by the phrase (and by the keys, while it is open)
                synthEvents.clear();
                phraseInto (*ls, ln, *pb, phaseBeat, loop, bpm, n);
                if (ls->opened.load()) keysInto (midi);
                runSynth (*ls, n, L, R);
                ls->wasPlaying = true;
                const float rg = ln.renderGain;
                if (synthLive && ln.gateOnly)
                {
                    // it plays by itself: the phrase opens and closes it
                    const float target = gateTarget (ln, *pb, phaseBeat, loop, bpm, n);
                    const float step = 1.0f / (float) juce::jmax (1.0, sampleRate * 0.006);
                    float gte = ls->gate;
                    for (int k = 0; k < n; ++k)
                    {
                        gte += juce::jlimit (-step, step, target - gte);
                        L[k] *= gte * rg;
                        R[k] *= gte * rg;
                    }
                    ls->gate = gte;
                }
                else
                {
                    juce::FloatVectorOperations::multiply (L, rg, n);
                    juce::FloatVectorOperations::multiply (R, rg, n);
                }
                {
                    auto& v = liveVol[(size_t) i];
                    if (std::abs (v - liveVolTarget[(size_t) i]) < 0.01f) liveVolTarget[(size_t) i] = audioRandom.nextFloat();
                    v += (liveVolTarget[(size_t) i] - v) * juce::jmin (1.0f, (float) n / (float) (sampleRate * 0.8));
                    processShape (ln.shape, liveShapes[(size_t) i], L, R, n, phaseBeat / loop, beatsPerSample / loop, sampleRate, v);
                }
            }
            else if (live || (synthLive && ln.userSample))
            {
                if (ln.audio == nullptr || ln.events.empty()) { meters[(size_t) i] = 0.0f; continue; }
                const double spb = 60.0 / bpm * sampleRate;
                for (const auto& e : ln.events)
                {
                    const double sb = swungBeat (e.beat, pb->settings.swing);
                    const int len = eventSamples (ln, e, sampleRate, bpm);
                    for (int m = -2; m <= 1; ++m)
                    {
                        const juce::int64 rel = (juce::int64) std::llround ((sb + m * loop - phaseBeat) * spb);
                        if (rel >= n || rel + len <= 0) continue;
                        const int at = (int) std::max<juce::int64> (0, rel);
                        renderEvent (ln, e, sampleRate, bpm, (int) std::max<juce::int64> (0, -rel), n - at, L + at, R + at);
                    }
                }
                // the depth wanders on its own, live
                auto& v = liveVol[(size_t) i];
                if (std::abs (v - liveVolTarget[(size_t) i]) < 0.01f) liveVolTarget[(size_t) i] = audioRandom.nextFloat();
                v += (liveVolTarget[(size_t) i] - v) * juce::jmin (1.0f, (float) n / (float) (sampleRate * 0.8));
                processShape (ln.shape, liveShapes[(size_t) i], L, R, n, phaseBeat / loop, beatsPerSample / loop, sampleRate, v);
            }
            else
            {
                const auto& b = pb->loops[(size_t) i];
                const int len = (int) b.l.size();
                if (len < 2 || b.peak <= 0.0f) { meters[(size_t) i] = 0.0f; continue; }
                const double bLoopBeats = pb->settings.loopBeats();
                const double toIndex = (double) len / bLoopBeats;
                for (int k = 0; k < n; ++k)
                {
                    double pbeat = phaseBeat + k * beatsPerSample;
                    if (pbeat >= bLoopBeats) pbeat -= bLoopBeats;
                    const double p = pbeat * toIndex;
                    const int i0 = juce::jlimit (0, len - 1, (int) p);
                    const int i1 = (i0 + 1) % len;
                    const float f = (float) (p - i0);
                    L[k] = b.l[(size_t) i0] + (b.l[(size_t) i1] - b.l[(size_t) i0]) * f;
                    R[k] = b.r[(size_t) i0] + (b.r[(size_t) i1] - b.r[(size_t) i0]) * f;
                }
            }
            if (auditionL != nullptr)
            {
                juce::FloatVectorOperations::add (L, auditionL, n);
                juce::FloatVectorOperations::add (R, auditionR, n);
                auditionL = auditionR = nullptr;
            }
            const float g = gains[(size_t) i].load() * level;
            const float pan = juce::jlimit (-1.0f, 1.0f, pans[(size_t) i].load());
            const float gl = g * std::cos ((pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f) * juce::MathConstants<float>::sqrt2;
            const float gr = g * std::sin ((pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f) * juce::MathConstants<float>::sqrt2;
            float pk = 0.0f;
            for (int k = 0; k < n; ++k)
            {
                outL[k] += L[k] * gl;
                outR[k] += R[k] * gr;
                pk = juce::jmax (pk, std::abs (L[k]), std::abs (R[k]));
            }
            meters[(size_t) i] = juce::jmax (pk * g, meters[(size_t) i].load() * 0.85f);
        }
        // lanes past the count, or not live any more: their synths let go
        if (synths != nullptr)
            for (int i = 0; i < kMaxLanes; ++i)
                if (auto* ls = (*synths)[(size_t) i].get(); ls != nullptr && (i >= count || ! (synthLive || ls->opened.load())) && ! ls->offs.empty())
                {
                    synthEvents.clear();
                    releaseAll (*ls);
                    runSynth (*ls, n, scratch.getWritePointer (0), scratch.getWritePointer (1));
                }
        synthClock += n;
        // the sum kept under full scale, softly
        for (int k = 0; k < n; ++k)
        {
            outL[k] = std::tanh (outL[k]);
            outR[k] = std::tanh (outR[k]);
        }
    }

    //==========================================================================
    // the lanes' synths on the audio thread
    void PhraseMakerProcessor::keysInto (const juce::MidiBuffer& midi)
    {
        for (const auto m : midi)
        {
            const auto msg = m.getMessage();
            if (msg.isNoteOnOrOff() || msg.isController() || msg.isPitchWheel() || msg.isAllNotesOff())
                if (synthEvents.size() < synthEvents.capacity()) synthEvents.push_back ({ m.samplePosition, msg });
        }
    }

    void PhraseMakerProcessor::releaseAll (LaneSynth& ls)
    {
        for (const auto& o : ls.offs)
            if (synthEvents.size() < synthEvents.capacity())
                synthEvents.push_back ({ 0, juce::MidiMessage::noteOff (1, o.second) });
        ls.offs.clear();
        ls.wasPlaying = false;
        ls.gate = 0.0f;
    }

    void PhraseMakerProcessor::phraseInto (LaneSynth& ls, const Lane& ln, const Playback& pb, double phaseBeat, double loop, double bpm, int n)
    {
        // note-offs due in this block
        for (size_t k = 0; k < ls.offs.size();)
        {
            const auto when = ls.offs[k].first - synthClock;
            if (when < n)
            {
                if (synthEvents.size() < synthEvents.capacity())
                    synthEvents.push_back ({ (int) std::clamp<juce::int64> (when, 0, n - 1), juce::MidiMessage::noteOff (1, ls.offs[k].second) });
                ls.offs[k] = ls.offs.back();
                ls.offs.pop_back();
            }
            else ++k;
        }
        if (ln.gateOnly || ln.notes.empty() || ln.audio == nullptr) return;
        const double spb = 60.0 / bpm * sampleRate;
        for (const auto& e : ln.events)
        {
            const double sb = swungBeat (e.beat, pb.settings.swing);
            for (int m = -1; m <= 1; ++m)
            {
                const juce::int64 rel = (juce::int64) std::llround ((sb + m * loop - phaseBeat) * spb);
                if (rel < 0 || rel >= n) continue;   // starts in this block
                if (e.grain < 0 || e.grain >= (int) ln.grains.size()) continue;
                const auto& gr = ln.grains[(size_t) e.grain];
                // the notes the recording held where the grain was cut
                const double t = (gr.start + 0.25 * gr.length) / juce::jmax (1.0, ln.audio->rate);
                notesAt (ln.notes, t, noteScratch);
                const juce::int64 len = std::max<juce::int64> (64, eventSamples (ln, e, sampleRate, bpm));
                for (const auto* nt : noteScratch)
                {
                    const int pitch = juce::jlimit (0, 127, nt->pitch + (ln.drums ? 0 : e.semis));
                    // a note still held on that key ends first
                    for (size_t k = 0; k < ls.offs.size();)
                        if (ls.offs[k].second == pitch)
                        {
                            if (synthEvents.size() < synthEvents.capacity())
                                synthEvents.push_back ({ (int) rel, juce::MidiMessage::noteOff (1, pitch) });
                            ls.offs[k] = ls.offs.back();
                            ls.offs.pop_back();
                        }
                        else ++k;
                    const float vel = juce::jlimit (0.05f, 1.0f, nt->velocity * juce::jlimit (0.3f, 1.4f, e.gain));
                    if (synthEvents.size() < synthEvents.capacity())
                        synthEvents.push_back ({ (int) rel, juce::MidiMessage::noteOn (1, pitch, vel) });
                    if (ls.offs.size() < ls.offs.capacity())
                        ls.offs.push_back ({ synthClock + rel + len, pitch });
                }
            }
        }
    }

    float PhraseMakerProcessor::gateTarget (const Lane& ln, const Playback& pb, double phaseBeat, double loop, double bpm, int n) const
    {
        const double spb = 60.0 / bpm * sampleRate;
        float g = 0.0f;
        for (const auto& e : ln.events)
        {
            const double sb = swungBeat (e.beat, pb.settings.swing);
            const juce::int64 len = eventSamples (ln, e, sampleRate, bpm);
            for (int m = -2; m <= 1; ++m)
            {
                const juce::int64 rel = (juce::int64) std::llround ((sb + m * loop - phaseBeat) * spb);
                if (rel < n && rel + len > 0) g = juce::jmax (g, juce::jlimit (0.0f, 1.2f, e.gain));
            }
        }
        return g;
    }

    void PhraseMakerProcessor::runSynth (LaneSynth& ls, int n, float* L, float* R)
    {
        auto& p = *ls.proc;
        p.patchBpm.store (hostBpm.load());
        std::stable_sort (synthEvents.begin(), synthEvents.end(), [] (const auto& a, const auto& b) { return a.first < b.first; });
        const int outs = juce::jmax (1, p.getTotalNumOutputChannels());
        for (int done = 0; done < n;)
        {
            const int c = juce::jmin (ls.block, n - done);
            ls.buf.clear();
            ls.midi.clear();
            for (const auto& ev : synthEvents)
                if (ev.first >= done && ev.first < done + c)
                    ls.midi.addEvent (ev.second, ev.first - done);
            juce::AudioBuffer<float> view (ls.buf.getArrayOfWritePointers(), ls.buf.getNumChannels(), c);
            p.processBlock (view, ls.midi);
            const float* a = view.getReadPointer (0);
            const float* b = view.getReadPointer (juce::jmin (1, outs - 1));
            juce::FloatVectorOperations::copy (L + done, a, c);
            juce::FloatVectorOperations::copy (R + done, b, c);
            done += c;
        }
    }

    //==========================================================================
    namespace
    {
        juce::String flacOf (const Audio& a)
        {
            const int ch = a.r.empty() ? 1 : 2;
            juce::AudioBuffer<float> buf (ch, a.size());
            buf.copyFrom (0, 0, a.l.data(), a.size());
            if (ch == 2) buf.copyFrom (1, 0, a.r.data(), a.size());
            juce::MemoryBlock mb;
            juce::FlacAudioFormat flac;
            const int bits = ::aquanode::storedBits (buf);        // (Patch > Save Samples at 24 Bits)
            auto os = std::make_unique<juce::MemoryOutputStream> (mb, false);
            std::unique_ptr<juce::AudioFormatWriter> w (flac.createWriterFor (os.get(), a.rate, (unsigned int) ch, bits, {}, 0));
            if (w == nullptr) return {};
            os.release();
            ::aquanode::writeStored (*w, buf, bits);
            w.reset();
            return mb.toBase64Encoding();
        }

        std::shared_ptr<Audio> audioOf (const juce::String& b64)
        {
            juce::MemoryBlock mb;
            if (! mb.fromBase64Encoding (b64)) return nullptr;
            juce::FlacAudioFormat flac;
            std::unique_ptr<juce::AudioFormatReader> r (flac.createReaderFor (new juce::MemoryInputStream (mb, false), true));
            if (r == nullptr) return nullptr;
            const int n = (int) r->lengthInSamples;
            juce::AudioBuffer<float> buf ((int) juce::jmin (2u, r->numChannels), n);
            r->read (&buf, 0, n, 0, true, buf.getNumChannels() > 1);
            auto a = std::make_shared<Audio>();
            a->rate = r->sampleRate;
            a->l.assign (buf.getReadPointer (0), buf.getReadPointer (0) + n);
            if (buf.getNumChannels() > 1) a->r.assign (buf.getReadPointer (1), buf.getReadPointer (1) + n);
            return a;
        }
    }

    juce::int64 PhraseMakerProcessor::stateSignature() const
    {
        // everything the state holds, cheaply: the lanes' edits count, the mix and the knobs
        juce::int64 h = (juce::int64) changeCounter.load() * 1000003;
        auto mixIn = [&h] (double v) { h = h * 31 + (juce::int64) std::llround (v * 100000.0); };
        for (int i = 0; i < kMaxLanes; ++i)
        {
            mixIn (gains[(size_t) i].load()); mixIn (pans[(size_t) i].load());
            mixIn (mutes[(size_t) i].load() ? 1 : 0); mixIn (solos[(size_t) i].load() ? 1 : 0); mixIn (locks[(size_t) i].load() ? 1 : 0);
        }
        for (auto* prm : getParameters()) mixIn (prm->getValue());
        mixIn (::aquanode::samples24() ? 1 : 0);       // (the sounds are stored finer with it on)
        return h;
    }

    void PhraseMakerProcessor::getStateInformation (juce::MemoryBlock& dest)
    {
        // the same state again (a patch's undo steps ask for it after every edit anywhere):
        // the bytes made last time, not 24 lanes of FLAC encoded once more
        const auto sig = stateSignature();
        {
            const juce::ScopedLock cl (cacheLock);
            if (sig == cachedSignature && cachedState.getSize() > 0) { dest = cachedState; return; }
        }
        juce::XmlElement x ("PhraseMaker");
        x.setAttribute ("version", 1);
        if (auto p = apvts.copyState().createXml()) x.addChildElement (p.release());
        const juce::ScopedLock sl (laneLock);
        for (int i = 0; i < kMaxLanes; ++i)
        {
            const auto& l = lanes[(size_t) i];
            auto* e = x.createNewChildElement ("LANE");
            e->setAttribute ("i", i);
            e->setAttribute ("source", (int) l.source);
            e->setAttribute ("synth", l.synth);
            e->setAttribute ("name", l.name);
            e->setAttribute ("user", l.userSample);
            e->setAttribute ("drums", l.drums);
            e->setAttribute ("gain", (double) gains[(size_t) i].load());
            e->setAttribute ("pan", (double) pans[(size_t) i].load());
            e->setAttribute ("mute", mutes[(size_t) i].load());
            e->setAttribute ("solo", solos[(size_t) i].load());
            e->setAttribute ("lock", locks[(size_t) i].load());
            juce::StringArray g;
            for (const auto& gr : l.grains)
                g.add (juce::String (gr.start) + " " + juce::String (gr.length) + " " + juce::String (gr.loud, 5) + " " + juce::String (gr.centroid, 1)
                       + " " + juce::String (gr.flat, 4) + " " + juce::String (gr.low, 4) + " " + juce::String (gr.high, 4) + " "
                       + juce::String (gr.punch, 3) + " " + juce::String (gr.role));
            e->setAttribute ("grains", g.joinIntoString (";"));
            juce::StringArray ev;
            for (const auto& v : l.events)
                ev.add (juce::String (v.beat, 6) + " " + juce::String (v.length, 6) + " " + juce::String (v.grain) + " " + juce::String (v.gain, 3)
                        + " " + juce::String ((int) v.reverse) + " " + juce::String (v.semis) + " " + juce::String (v.fadeIn, 4) + " " + juce::String (v.fadeOut, 4));
            e->setAttribute ("events", ev.joinIntoString (";"));
            const auto& sh = l.shape;
            juce::StringArray vol;
            for (float v : sh.vol) vol.add (juce::String (v, 4));
            e->setAttribute ("shape", juce::String (sh.kind) + " " + juce::String (sh.amount, 4) + " " + juce::String (sh.base, 4) + " "
                             + juce::String (sh.reso, 4) + " " + juce::String (sh.cycles) + " " + juce::String (sh.mix, 4) + " "
                             + juce::String (sh.rootHz, 3) + " " + vol.joinIntoString (" "));
            // the synth it was recorded from, and what it played
            if (l.synthState != nullptr && l.synthState->getSize() > 0)
            {
                auto* sy = e->createNewChildElement ("SYNTH");
                sy->setAttribute ("edited", l.synthEdited);
                sy->setAttribute ("gain", (double) l.renderGain);
                sy->setAttribute ("gate", l.gateOnly);
                juce::StringArray nts;
                for (const auto& nt : l.notes)
                    nts.add (juce::String (nt.start, 4) + " " + juce::String (nt.length, 4) + " " + juce::String (nt.pitch) + " " + juce::String (nt.velocity, 3));
                sy->setAttribute ("notes", nts.joinIntoString (";"));
                sy->setAttribute ("state", l.synthState->toBase64Encoding());
            }
            // the sound itself, always inside the patch
            if (l.audio != nullptr)
            {
                // a lane sharing another's sample stores a reference to it
                int same = -1;
                for (int k = 0; k < i; ++k) if (lanes[(size_t) k].audio == l.audio) { same = k; break; }
                if (same >= 0) e->setAttribute ("sameAs", same);
                else
                {
                    auto* a = e->createNewChildElement ("AUDIO");
                    a->setAttribute ("rate", l.audio->rate);
                    juce::String code;
                    const std::pair<const Audio*, bool> key { l.audio.get(), ::aquanode::samples24() };
                    {
                        const juce::ScopedLock cl (cacheLock);
                        if (auto it = flacCache.find (key); it != flacCache.end() && it->second.first.lock() == l.audio)
                            code = it->second.second;
                    }
                    if (code.isEmpty())
                    {
                        code = flacOf (*l.audio);
                        const juce::ScopedLock cl (cacheLock);
                        flacCache[key] = { l.audio, code };
                    }
                    a->setAttribute ("flac", code);
                }
            }
        }
        copyXmlToBinary (x, dest);
        const juce::ScopedLock cl (cacheLock);
        // codes of sounds no lane holds any more go
        for (auto it = flacCache.begin(); it != flacCache.end();)
            it = it->second.first.expired() ? flacCache.erase (it) : std::next (it);
        cachedState = dest;
        cachedSignature = sig;
    }

    void PhraseMakerProcessor::setStateInformation (const void* data, int size)
    {
        auto x = getXmlFromBinary (data, size);
        if (x == nullptr || ! x->hasTagName ("PhraseMaker")) return;
        stopRendering();
        if (auto* p = x->getChildByName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*p));
        std::vector<Lane> loaded ((size_t) kMaxLanes);
        for (auto* e : x->getChildWithTagNameIterator ("LANE"))
        {
            const int i = e->getIntAttribute ("i", -1);
            if (i < 0 || i >= kMaxLanes) continue;
            auto& l = loaded[(size_t) i];
            l.source = (Source) juce::jlimit (0, 4, e->getIntAttribute ("source", 1));
            l.synth = e->getStringAttribute ("synth");
            l.name = e->getStringAttribute ("name");
            l.userSample = e->getBoolAttribute ("user");
            l.drums = e->getBoolAttribute ("drums");
            gains[(size_t) i] = (float) e->getDoubleAttribute ("gain", 0.8);
            pans[(size_t) i] = (float) e->getDoubleAttribute ("pan", 0.0);
            mutes[(size_t) i] = e->getBoolAttribute ("mute");
            solos[(size_t) i] = e->getBoolAttribute ("solo");
            locks[(size_t) i] = e->getBoolAttribute ("lock");
            for (const auto& t : juce::StringArray::fromTokens (e->getStringAttribute ("grains"), ";", ""))
            {
                auto f = juce::StringArray::fromTokens (t, " ", "");
                if (f.size() < 9) continue;
                Grain g;
                g.start = f[0].getIntValue(); g.length = f[1].getIntValue();
                g.loud = f[2].getFloatValue(); g.centroid = f[3].getFloatValue(); g.flat = f[4].getFloatValue();
                g.low = f[5].getFloatValue(); g.high = f[6].getFloatValue(); g.punch = f[7].getFloatValue(); g.role = f[8].getIntValue();
                l.grains.push_back (g);
            }
            for (const auto& t : juce::StringArray::fromTokens (e->getStringAttribute ("events"), ";", ""))
            {
                auto f = juce::StringArray::fromTokens (t, " ", "");
                if (f.size() < 8) continue;
                Event v;
                v.beat = f[0].getDoubleValue(); v.length = f[1].getDoubleValue(); v.grain = f[2].getIntValue();
                v.gain = f[3].getFloatValue(); v.reverse = f[4].getIntValue() != 0; v.semis = f[5].getIntValue();
                v.fadeIn = f[6].getFloatValue(); v.fadeOut = f[7].getFloatValue();
                l.events.push_back (v);
            }
            auto sf = juce::StringArray::fromTokens (e->getStringAttribute ("shape"), " ", "");
            if (sf.size() >= 7 + (int) l.shape.vol.size())
            {
                l.shape.kind = sf[0].getIntValue(); l.shape.amount = sf[1].getFloatValue(); l.shape.base = sf[2].getFloatValue();
                l.shape.reso = sf[3].getFloatValue(); l.shape.cycles = juce::jmax (1, sf[4].getIntValue()); l.shape.mix = sf[5].getFloatValue();
                l.shape.rootHz = sf[6].getFloatValue();
                for (size_t k = 0; k < l.shape.vol.size(); ++k) l.shape.vol[k] = sf[7 + (int) k].getFloatValue();
            }
            if (auto* a = e->getChildByName ("AUDIO")) l.audio = audioOf (a->getStringAttribute ("flac"));
            const int same = e->getIntAttribute ("sameAs", -1);
            if (same >= 0 && same < i) l.audio = loaded[(size_t) same].audio;
            // grains that no longer fit the sound are dropped
            if (l.audio != nullptr)
                l.grains.erase (std::remove_if (l.grains.begin(), l.grains.end(), [&] (const Grain& g)
                                { return g.start < 0 || g.length < 2 || g.start + g.length > l.audio->size(); }), l.grains.end());
            for (auto& v : l.events) v.grain = juce::jlimit (0, juce::jmax (0, (int) l.grains.size() - 1), v.grain);
            if (auto* sy = e->getChildByName ("SYNTH"))
            {
                auto st = std::make_shared<juce::MemoryBlock>();
                if (st->fromBase64Encoding (sy->getStringAttribute ("state")) && st->getSize() > 0)
                {
                    l.synthState = st;
                    l.synthEdited = sy->getBoolAttribute ("edited");
                    l.renderGain = (float) sy->getDoubleAttribute ("gain", 1.0);
                    l.gateOnly = sy->getBoolAttribute ("gate");
                    for (const auto& t : juce::StringArray::fromTokens (sy->getStringAttribute ("notes"), ";", ""))
                    {
                        auto f = juce::StringArray::fromTokens (t, " ", "");
                        if (f.size() < 4) continue;
                        l.notes.push_back ({ f[0].getDoubleValue(), f[1].getDoubleValue(), f[2].getIntValue(), f[3].getFloatValue() });
                    }
                }
            }
        }
        // a synth opened before is closed (the editor lets go of it); the rest are made anew
        for (auto& ls : laneSynths) if (ls != nullptr) ls->opened = false;
        {
            const juce::ScopedLock sl (laneLock);
            for (int i = 0; i < kMaxLanes; ++i) loaded[(size_t) i].synthVersion = lanes[(size_t) i].synthVersion + 1;
            lanes = std::move (loaded);
        }
        needBounce = true;
        notify();
        bump();
    }

    juce::AudioProcessorEditor* PhraseMakerProcessor::createEditor() { return new PhraseMakerEditor (*this); }
}

namespace aqp_phrasemaker
{
    juce::AudioProcessor* createPluginFilter() { return new phrasemaker::PhraseMakerProcessor(); }
}
