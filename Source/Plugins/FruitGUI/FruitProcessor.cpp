// Aquanode Modular - Fruit DAW
#include "FruitProcessor.h"
#include "../../Editor/Sidebar.h"
#include "../../Modules/Core/MpeTypes.h"
#include "../AudioStretcher/Code/Rubberband/rubberband/RubberBandStretcher.h"
#include "FruitEditor.h"
#include "../Host/PluginCatalog.h"
#include "../../Modules/Shared/SampleBits.h"
#include "../../Modules/Shared/SoundRefs.h"
#include "../../Modules/SoundGeneration/Oscillators/Acid303Module.h"

using namespace fruit;

float AutoClip::valueAt (float x) const
{
    if (points.empty()) return 0.5f;
    if (points.size() == 1 || x <= points.front().x) return juce::jlimit (0.0f, 1.0f, points.front().y);
    if (x >= points.back().x) return juce::jlimit (0.0f, 1.0f, points.back().y);
    size_t i = 1;
    while (i < points.size() && points[i].x < x) ++i;
    const auto& p1 = points[i - 1];
    const auto& p2 = points[i];
    const auto& p0 = i >= 2 ? points[i - 2] : p1;
    const auto& p3 = i + 1 < points.size() ? points[i + 1] : p2;
    const float t = (p2.x - p1.x) > 1.0e-6f ? (x - p1.x) / (p2.x - p1.x) : 0.0f;

    const float t2 = t * t, t3 = t2 * t;
    const float y = 0.5f * ((2.0f * p1.y) + (-p0.y + p2.y) * t + (2.0f * p0.y - 5.0f * p1.y + 4.0f * p2.y - p3.y) * t2
                            + (-p0.y + 3.0f * p1.y - 3.0f * p2.y + p3.y) * t3);
    return juce::jlimit (0.0f, 1.0f, y);
}

double Song::lengthBeats() const
{
    double end = 0.0;
    for (const auto& c : clips) end = juce::jmax (end, c.start + c.length);
    for (const auto& a : autos) end = juce::jmax (end, a.start + a.length);
    return juce::jmax (4.0, std::ceil (end / 4.0 - 1.0e-9) * 4.0);
}

void fruitRegister (FruitProcessor*, bool add);

FruitProcessor::FruitProcessor()
    : juce::AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    fruitRegister (this, true);
    for (auto& f : feeds) f.store (nullptr);
    engine = std::make_unique<AquanodeModularAudioProcessor>();
    engine->nestingLevel = juce::jmin (AquanodeModularAudioProcessor::kMaxNestingLevel,
                                       AquanodeModularAudioProcessor::creatingLevel() + 1);
    engine->setAlwaysCompensate (true);
    ensureInsert (0);
    // (7.6.1) a clip's treated sound is there: into the clip, if it still wants that one
    clipRenderer = std::make_unique<aquanode::clipaudio::ClipRenderer> ([this] (int clip, const aquanode::clipaudio::ClipSound& what, const aquanode::clipaudio::Rendered& r)
    {
        for (auto& c : song.clips)
            if (c.uid == clip && c.sound.sameTreatment (what))
            {
                c.sound.own = r.audio;
                c.sound.ownFrom = r.from;
                c.sound.ownTo = r.to;
                songChanged();
                return;
            }
    });
    songChanged();
}

FruitProcessor::~FruitProcessor()
{
    fruitRegister (this, false);
    clipRenderer.reset();
    const juce::ScopedLock lk (processLock);
    for (auto& f : feeds) f.store (nullptr);
    engine.reset();
}

juce::AudioProcessorEditor* FruitProcessor::createEditor()
{

    return new FruitEditor (*this, splitKey.isNotEmpty() ? splitPart : (int) FruitEditor::All);
}

void FruitProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    maxBlock = juce::jmax (32, samplesPerBlock);
    engine->setPlayConfigDetails (2, 2, sr, maxBlock);
    engine->prepareToPlay (sr, maxBlock);
    const juce::ScopedLock lk (processLock);
    resolveSamples();
}

void FruitProcessor::releaseResources() { engine->releaseResources(); }

int FruitProcessor::add (const juce::String& typeId, int x, int y)
{
    return engine->addModule (typeId, { x, y });
}

aquanode::SynthModule* FruitProcessor::moduleFor (int id) const
{
    if (id < 0) return nullptr;
    auto* inst = engine->getInstance (id);
    return inst != nullptr ? inst->dsp.get() : nullptr;
}

juce::String FruitProcessor::mainIn (const aquanode::ModuleDescriptor& d)
{
    for (auto& s : d.sockets)
        if (s.direction == aquanode::SocketDirection::Input && s.kind == aquanode::SocketKind::Audio && ! s.hidden) return s.id;
    return {};
}

juce::String FruitProcessor::sideIn (const aquanode::ModuleDescriptor& d)
{
    int n = 0;
    for (auto& s : d.sockets)
        if (s.direction == aquanode::SocketDirection::Input && s.kind == aquanode::SocketKind::Audio && ! s.hidden)
            if (++n == 2) return s.id;
    return {};
}

juce::String FruitProcessor::mainOut (const aquanode::ModuleDescriptor& d)
{
    for (auto& s : d.sockets)
        if (s.direction == aquanode::SocketDirection::Output && s.kind == aquanode::SocketKind::Audio && ! s.hidden) return s.id;
    return {};
}

juce::String FruitProcessor::midiInOf (const aquanode::ModuleDescriptor& d)
{
    for (auto& s : d.sockets)
        if (s.direction == aquanode::SocketDirection::Input && s.kind == aquanode::SocketKind::Midi && ! s.hidden
            && ! aquanode::isKeyMidiIn (s)) return s.id;   // (7.5.1: not Key Track's Midi In)
    return {};
}

void FruitProcessor::removeCablesTouching (int moduleId)
{
    const auto& cables = engine->getCables();
    for (int i = (int) cables.size(); --i >= 0;)
        if (cables[(size_t) i].fromModule == moduleId)
            engine->removeCable (i);
}

void FruitProcessor::removeModuleLocked (int id)
{
    if (id < 0) return;
    const juce::ScopedLock lk (processLock);
    engine->removeModule (id);
}

void FruitProcessor::ensureInsert (int i)
{
    auto& in = inserts[(size_t) i];
    if (in.exists()) return;
    const int x = 200 + i * 40, y = 1200;
    in.inId = add ("util.thru", x, y);
    in.scId = add ("util.thru", x, y + 100);
    in.volId = add ("util.volume", x, y + 200);
    in.meterId = add ("fruit.meter", x, y + 300);
    if (auto* v = moduleFor (in.volId)) v->setParameter ("level", 0.8f);
    if (i == 0 && engine->getInstance (masterOutId) == nullptr)
        masterOutId = add ("io.audioOut", 200, 1700);
    rewire (i);
}

void FruitProcessor::connectSynth (int s)
{
    const auto& slot = slots[(size_t) s];
    auto* inst = engine->getInstance (slot.synthId);
    if (inst == nullptr) return;
    const auto& d = inst->descriptor();
    const auto mi = midiInOf (d), out = mainOut (d);
    if (mi.isNotEmpty() && slot.feedId >= 0) engine->addCable (slot.feedId, "midiOut", slot.synthId, mi);
    if (out.isNotEmpty()) engine->addCable (slot.synthId, out, inserts[(size_t) s].inId, "audioIn");
    wireKeyIns (s);
    if (auto* fi = engine->getInstance (slot.feedId))
        if (auto* feed = dynamic_cast<FruitNoteFeed*> (fi->dsp.get()))
            feed->mpeOk.store (aquanode::playsMpe (d.typeId));
}

// (7.5.1) the effects of a channel's insert that follow the keys (Key Track) follow that channel's
// notes - its own piano roll, nothing from the other channels: their Midi In from its note feed
void FruitProcessor::wireKeyIns (int i)
{
    if (i < 0 || i >= kSlots) return;
    const auto& in = inserts[(size_t) i];
    for (int id : in.fx)
    {
        auto* inst = engine->getInstance (id);
        if (inst == nullptr || inst->descriptor().inputIndexOf ("keyIn") < 0) continue;
        const auto& cables = engine->getCables();
        for (int c = (int) cables.size(); --c >= 0;)
            if (cables[(size_t) c].toModule == id && cables[(size_t) c].toSocket == "keyIn")
                engine->removeCable (c);
        const int feed = i >= 1 ? slots[(size_t) i].feedId : -1;
        if (feed >= 0 && engine->getInstance (feed) != nullptr)
            engine->addCable (feed, "midiOut", id, "keyIn");
    }
}

void FruitProcessor::rewire (int i)
{
    auto& in = inserts[(size_t) i];
    if (! in.exists()) return;

    removeCablesTouching (in.inId);
    removeCablesTouching (in.scId);
    removeCablesTouching (in.volId);
    for (int id : in.fx) if (id >= 0) removeCablesTouching (id);
    for (auto& sd : in.sends) if (sd.gainId >= 0) removeCablesTouching (sd.gainId);

    int prev = in.inId;
    juce::String prevOut = "audioOut";
    for (int id : in.fx)
    {
        auto* inst = engine->getInstance (id);
        if (inst == nullptr) continue;
        const auto& d = inst->descriptor();
        const auto a = mainIn (d), b = sideIn (d), o = mainOut (d);
        if (a.isEmpty() || o.isEmpty()) continue;
        engine->addCable (prev, prevOut, id, a);
        if (b.isNotEmpty()) engine->addCable (in.scId, "audioOut", id, b);
        prev = id;
        prevOut = o;
    }
    engine->addCable (prev, prevOut, in.volId, "audioIn");
    engine->addCable (in.volId, "audioOut", in.meterId, "audioIn");
    wireKeyIns (i);
    removeCablesTouching (in.meterId);

    const int outId = in.meterId;
    if (i == 0)
        engine->addCable (outId, "audioOut", masterOutId, "audioIn");
    else
    {
        for (int k = 0; k < kSends; ++k)
        {
            const int t = inserts[(size_t) i].sends[(size_t) k].target;
            if (t < 0 || t == i || t >= kSlots)
            {

                const int g = inserts[(size_t) i].sends[(size_t) k].gainId;
                if (g >= 0) { removeModuleLocked (g); inserts[(size_t) i].sends[(size_t) k].gainId = -1; }
                continue;
            }
            ensureInsert (t);
            auto& sd = inserts[(size_t) i].sends[(size_t) k];
            if (sd.gainId < 0 || engine->getInstance (sd.gainId) == nullptr)
                sd.gainId = add ("util.volume", 200 + i * 40, 1800 + k * 30);
            if (auto* gm = moduleFor (sd.gainId)) gm->setParameter ("level", juce::jlimit (0.0f, 1.0f, sd.level));
            engine->addCable (outId, "audioOut", sd.gainId, "audioIn");
            engine->addCable (sd.gainId, "audioOut", inserts[(size_t) t].inId, "audioIn");
            if (t > 0)
                engine->addCable (outId, "audioOut", inserts[(size_t) t].scId, "audioIn");
        }
    }
}

void FruitProcessor::rewireAll()
{
    for (int i = 0; i < kSlots; ++i) rewire (i);
}

bool FruitProcessor::loadSynth (int s, const juce::String& typeId)
{
    if (s < 1 || s >= kSlots) return false;
    ensureInsert (s);
    auto& slot = slots[(size_t) s];
    if (slot.synthId >= 0) removeModuleLocked (slot.synthId);
    slot.synthId = add (typeId, 200 + s * 40, 200);
    if (slot.synthId < 0) { slot = {}; return false; }
    if (slot.feedId < 0 || engine->getInstance (slot.feedId) == nullptr)
    {
        slot.feedId = add ("fruit.notefeed", 200 + s * 40, 100);
        feeds[(size_t) s].store (dynamic_cast<FruitNoteFeed*> (moduleFor (slot.feedId)));
    }
    slot.typeId = typeId;
    if (auto* inst = engine->getInstance (slot.synthId)) slot.name = inst->descriptor().displayName;
    connectSynth (s);
    { const juce::ScopedLock lk (processLock); resolveAutomation(); }
    ++uiVersion;
    return true;
}

int FruitProcessor::loadPluginState (const juce::String& pluginId, const juce::MemoryBlock& state, int s)
{
    auto* entry = aquanode::plugins::findEntry (pluginId);
    if (entry == nullptr) return 0;
    for (int k = 1; s < 1 && k < kSlots; ++k)
        if (slots[(size_t) k].synthId < 0) s = k;
    if (s < 1 || s >= kSlots || ! loadSynth (s, entry->guiTypeId)) return 0;
    if (auto* h = dynamic_cast<aquanode::plugins::HostedPluginModule*> (moduleFor (slots[(size_t) s].synthId)))
        if (auto* p = h->getPlugin(); p != nullptr && state.getSize() > 0)
        {
            const juce::ScopedLock lk (processLock);
            p->setStateInformation (state.getData(), (int) state.getSize());
        }
    ++uiVersion;
    return s;
}

void FruitProcessor::clearSlot (int s)
{
    if (s < 1 || s >= kSlots) return;
    auto& slot = slots[(size_t) s];
    removeModuleLocked (slot.synthId);
    slot.synthId = -1;
    slot.typeId = slot.name = {};
    { const juce::ScopedLock lk (processLock); resolveAutomation(); }
    ++uiVersion;
}

bool FruitProcessor::loadEffect (int i, int index, const juce::String& typeId)
{
    if (i < 0 || i >= kSlots || index < 0 || index >= kFxPerInsert) return false;
    ensureInsert (i);
    auto& in = inserts[(size_t) i];
    if (in.fx[(size_t) index] >= 0) removeModuleLocked (in.fx[(size_t) index]);
    in.fx[(size_t) index] = add (typeId, 200 + i * 40, 1300 + index * 30);
    rewire (i);
    { const juce::ScopedLock lk (processLock); resolveAutomation(); }
    ++uiVersion;
    return in.fx[(size_t) index] >= 0;
}

void FruitProcessor::clearEffect (int i, int index)
{
    if (i < 0 || i >= kSlots || index < 0 || index >= kFxPerInsert) return;
    auto& in = inserts[(size_t) i];
    removeModuleLocked (in.fx[(size_t) index]);
    in.fx[(size_t) index] = -1;
    rewire (i);
    { const juce::ScopedLock lk (processLock); resolveAutomation(); }
    ++uiVersion;
}

bool FruitProcessor::wouldLoop (int i, int t) const
{

    if (t <= 0) return false;
    if (t == i) return true;
    std::array<bool, kSlots> seen {};
    std::vector<int> todo { t };
    while (! todo.empty())
    {
        const int c = todo.back(); todo.pop_back();
        if (c == i) return true;
        if (c <= 0 || seen[(size_t) c]) continue;
        seen[(size_t) c] = true;
        for (const auto& sd : inserts[(size_t) c].sends) if (sd.target > 0) todo.push_back (sd.target);
    }
    return false;
}

bool FruitProcessor::setSendTarget (int i, int k, int t)
{
    if (i < 1 || i >= kSlots || k < 0 || k >= kSends || t >= kSlots) return false;
    ensureInsert (i);
    auto& sends = inserts[(size_t) i].sends;
    if (t >= 0)
    {
        if (wouldLoop (i, t)) return false;
        for (int j = 0; j < kSends; ++j) if (j != k && sends[(size_t) j].target == t) return false;
    }
    const int was = sends[(size_t) k].target;
    sends[(size_t) k].target = juce::jmax (-1, t);
    rewire (i);

    if (was > 0 && was != t)
        releaseIfUnused (was);
    ++uiVersion;
    return true;
}

bool FruitProcessor::isInsertUsed (int t) const
{
    if (t <= 0) return true;
    if (slots[(size_t) t].synthId >= 0) return true;
    const auto& in = inserts[(size_t) t];
    for (int id : in.fx) if (id >= 0) return true;
    for (const auto& smp : song.samples) if (smp.insert == t) return true;
    for (int j = 1; j < kSlots; ++j)
        if (j != t && inserts[(size_t) j].exists())
            for (const auto& sd : inserts[(size_t) j].sends)
                if (sd.target == t) return true;
    return false;
}

void FruitProcessor::releaseIfUnused (int t)
{
    if (t <= 0 || t >= kSlots || ! inserts[(size_t) t].exists() || isInsertUsed (t)) return;

    auto& in = inserts[(size_t) t];
    std::vector<int> fed;
    for (auto& sd : in.sends)
    {
        if (sd.target > 0) fed.push_back (sd.target);
        if (sd.gainId >= 0) removeModuleLocked (sd.gainId);
    }
    for (int id : { in.inId, in.scId, in.volId, in.meterId, in.audioFeedId }) removeModuleLocked (id);
    in = fruit::Insert();

    for (int j : fed)
        releaseIfUnused (j);
}

float FruitProcessor::getPan (int i) const
{
    if (auto* m = moduleFor (inserts[(size_t) i].meterId)) return m->getParameter ("pan") * 0.01f;
    return 0.0f;
}

void FruitProcessor::setPan (int i, float pan)
{
    ensureInsert (i);
    if (auto* m = moduleFor (inserts[(size_t) i].meterId)) m->setParameter ("pan", juce::jlimit (-1.0f, 1.0f, pan) * 100.0f);
}

bool FruitProcessor::isInverted (int i) const
{
    if (auto* m = moduleFor (inserts[(size_t) i].meterId)) return m->getParameter ("invert") > 0.5f;
    return false;
}

void FruitProcessor::setInverted (int i, bool on)
{
    ensureInsert (i);
    if (auto* m = moduleFor (inserts[(size_t) i].meterId)) m->setParameter ("invert", on ? 1.0f : 0.0f);
}

int FruitProcessor::insertLatency (int i) const
{

    int total = 0;
    for (int id : inserts[(size_t) i].fx)
        if (auto* m = moduleFor (id))
            total += juce::jmax (0, m->latencySamples());
    return total;
}

void FruitProcessor::setSendLevel (int i, int k, float level)
{
    if (i < 1 || i >= kSlots || k < 0 || k >= kSends) return;
    auto& sd = inserts[(size_t) i].sends[(size_t) k];
    sd.level = juce::jlimit (0.0f, 1.0f, level);
    if (auto* gm = moduleFor (sd.gainId)) gm->setParameter ("level", sd.level);
}

void FruitProcessor::setTarget (int i, int t)
{

    if (i < 1 || i >= kSlots) return;
    ensureInsert (i);
    auto& sends = inserts[(size_t) i].sends;
    if (sends[0].target != 0) { sends[0].target = 0; sends[0].level = 1.0f; }
    sends[1].target = (t > 0 && t != i && ! wouldLoop (i, t)) ? t : -1;
    sends[1].level = 0.0f;
    rewire (i);
    ++uiVersion;
}

float FruitProcessor::getVolume (int i) const
{
    if (auto* v = moduleFor (inserts[(size_t) i].volId)) return v->getParameter ("level");
    return 0.8f;
}

void FruitProcessor::setVolume (int i, float level)
{
    ensureInsert (i);
    if (auto* v = moduleFor (inserts[(size_t) i].volId)) v->setParameter ("level", juce::jlimit (0.0f, 2.0f, level));
}

float FruitProcessor::meterLevel (int i) const
{
    if (auto* m = dynamic_cast<FruitMeter*> (moduleFor (inserts[(size_t) i].meterId)))
        return juce::jmax (m->peakL.load(), m->peakR.load());
    return 0.0f;
}

juce::String FruitProcessor::insertName (int i) const
{
    if (i == 0) return "Master";
    if (slots[(size_t) i].name.isNotEmpty()) return slots[(size_t) i].name;
    return "Insert " + juce::String (i);
}

std::vector<FruitProcessor::Choice> FruitProcessor::synthChoices()
{
    std::vector<Choice> v;
    for (const auto& r : aquanode::ModuleFactory::instance().all())
    {
        const auto& d = r.descriptor;

        if (d.section != aquanode::ModuleSection::Oscillator && d.typeId != "fx.externalplugin") continue;
        if (d.typeId == "plugin.fruitgui") continue;
        const bool plugin = d.typeId.startsWith ("plugin.") && ! d.typeId.fromFirstOccurrenceOf ("plugin.", false, false).contains (".");
        if (! d.listedInSidebar && ! plugin) continue;
        if (d.typeId.startsWith ("plugin.") && ! plugin) continue;

        if (! plugin && d.isPluginModule() && ! sidebar_groups::isListedInGroup (d.typeId)) continue;
        v.push_back ({ d.typeId, d.displayName, plugin });
    }
    std::sort (v.begin(), v.end(), [] (const Choice& a, const Choice& b)
               { return a.plugin != b.plugin ? ! a.plugin : a.name.compareIgnoreCase (b.name) < 0; });
    return v;
}

std::vector<FruitProcessor::Choice> FruitProcessor::effectChoices()
{
    std::vector<Choice> v;
    for (const auto& r : aquanode::ModuleFactory::instance().all())
    {
        const auto& d = r.descriptor;
        if (d.section != aquanode::ModuleSection::Effect && d.section != aquanode::ModuleSection::Filter && d.typeId != "fx.externalplugin") continue;
        const bool plugin = d.typeId.startsWith ("plugin.") && ! d.typeId.fromFirstOccurrenceOf ("plugin.", false, false).contains (".");
        if (! d.listedInSidebar && ! plugin) continue;
        if (d.typeId.startsWith ("plugin.") && ! plugin) continue;
        if (! plugin && d.isPluginModule() && ! sidebar_groups::isListedInGroup (d.typeId)) continue;
        if (mainIn (d).isEmpty() || mainOut (d).isEmpty()) continue;
        v.push_back ({ d.typeId, d.displayName, plugin });
    }
    std::sort (v.begin(), v.end(), [] (const Choice& a, const Choice& b)
               { return a.plugin != b.plugin ? ! a.plugin : a.name.compareIgnoreCase (b.name) < 0; });
    return v;
}

void FruitProcessor::songChanged()
{
    for (auto& c : song.clips) if (c.uid == 0) c.uid = newUid();
    for (auto& a : song.autos) if (a.uid == 0) a.uid = newUid();
    for (auto& s : song.samples) if (s.uid == 0) s.uid = newUid();
    ++song.edition;
    renderClips();
    auto snap = std::make_shared<const Song> (song);
    {
        const juce::ScopedLock lk (processLock);
        auto old = std::atomic_exchange (&playing, std::shared_ptr<const Song> (snap));
        if (old != nullptr) retired.push_back (std::move (old));
        resolveAutomation();
        resolveSamples();
    }

    if (retired.size() > 2) retired.erase (retired.begin(), retired.end() - 2);
    ++uiVersion;
}

// (7.6.1) The playlist's history. A step holds the song before and after one edit, and going back (or forward) sets only what
// that edit had changed, and only where it still is as the edit left it. So whatever was done since stays: notes drawn or
// recorded in the piano roll, recorded automation, a sample's tempo
namespace
{
    auto fieldsOf (const Clip& c)
    {
        const auto& s = c.sound;
        return std::tie (c.track, c.start, c.length, c.offset, c.pattern, c.fadeIn, c.fadeOut, s.stretch, s.semitones, s.gain, s.reverse, s.tape, s.mute);
    }
    auto fieldsOf (const AutoClip& a) { return std::tie (a.track, a.start, a.length, a.moduleId, a.paramIndex, a.pluginParam, a.label, a.points, a.mute); }
    auto fieldsOf (const Sample& s) { return std::tie (s.name, s.bpm, s.insert, s.stretch); }

    bool samePattern (const Pattern& a, const Pattern& b)
    {
        return a.lengthBeats == b.lengthBeats && a.slot == b.slot && a.notes.size() == b.notes.size()
            && std::equal (a.notes.begin(), a.notes.end(), b.notes.begin(), [] (const Note& x, const Note& y)
                           { return x.start == y.start && x.length == y.length && x.pitch == y.pitch && x.velocity == y.velocity; });
    }

    template <typename T> int placeOf (const std::vector<T>& v, int uid)
    {
        for (size_t i = 0; i < v.size(); ++i) if (v[i].uid == uid) return (int) i;
        return -1;
    }
    template <typename T> void insertAt (std::vector<T>& v, int place, T item) { v.insert (v.begin() + juce::jlimit (0, (int) v.size(), place), std::move (item)); }

    int sampleUid (const Song& s, int number) { return number > 0 && number <= (int) s.samples.size() ? s.samples[(size_t) number - 1].uid : 0; }

    template <typename T> void put (T& now, const T& from, const T& to, bool& changed)
    {
        if (now == from && ! (from == to)) { now = to; changed = true; }
    }

    template <typename T> bool sameItems (const std::vector<T>& a, const std::vector<T>& b)
    {
        return a.size() == b.size() && std::equal (a.begin(), a.end(), b.begin(), [] (const T& x, const T& y) { return x.uid == y.uid && fieldsOf (x) == fieldsOf (y); });
    }
    bool sameArrangement (const Song& a, const Song& b)
    {
        return sameItems (a.clips, b.clips) && sameItems (a.autos, b.autos) && sameItems (a.samples, b.samples)
            && a.trackMute == b.trackMute && a.once == b.once && a.loopStart == b.loopStart && a.loopEnd == b.loopEnd;
    }
}

void FruitProcessor::commitEdit (const std::shared_ptr<const Song>& before, int filledPattern)
{
    const auto after = std::atomic_load (&playing);
    if (before == nullptr || before == after) return;
    // automation that was recorded while the edit was under way is no part of it
    auto was = before;
    std::shared_ptr<Song> amended;
    for (const auto& a : after->autos)
        if (const auto it = recordedAt.find (a.uid); it != recordedAt.end() && it->second > before->edition)
        {
            if (amended == nullptr) was = amended = std::make_shared<Song> (*before);
            if (const int i = placeOf (amended->autos, a.uid); i >= 0) amended->autos[(size_t) i] = a;
            else amended->autos.push_back (a);
        }
    if (filledPattern == 0 && sameArrangement (*was, *after)) return;
    undoEdits.push_back ({ was, after, filledPattern });
    if (undoEdits.size() > 64) undoEdits.erase (undoEdits.begin());
    redoEdits.clear();
}

void FruitProcessor::undo (bool redo)
{
    auto& source = redo ? redoEdits : undoEdits;
    auto& other = redo ? undoEdits : redoEdits;
    while (! source.empty())
    {
        const auto e = source.back();
        source.pop_back();
        if (! (redo ? stepTo (*e.before, *e.after, e.pattern) : stepTo (*e.after, *e.before, e.pattern)))
            continue;   // (nothing of it is left as it was: the next one)
        other.push_back (e);
        songChanged();
        return;
    }
}

bool FruitProcessor::stepTo (const Song& from, const Song& to, int pattern)
{
    bool changed = false;

    // samples that had gone come back first: their clips need them
    for (int i = 0; i < (int) to.samples.size(); ++i)
    {
        const auto& t = to.samples[(size_t) i];
        if (placeOf (from.samples, t.uid) >= 0 || placeOf (song.samples, t.uid) >= 0 || song.samples.size() >= 99) continue;
        const int at = juce::jmin (i, (int) song.samples.size());
        insertAt (song.samples, at, t);
        for (auto& c : song.clips) if (c.sample > at) ++c.sample;
        if (view.sample > at) ++view.sample;
        changed = true;
    }
    auto numberNow = [this] (int uid) { return placeOf (song.samples, uid) + 1; };

    // the clips it had added go, those it had taken away return, the others get their earlier values
    for (const auto& f : from.clips)
        if (const int i = placeOf (song.clips, f.uid); i >= 0 && placeOf (to.clips, f.uid) < 0)
            if (const auto& now = song.clips[(size_t) i]; fieldsOf (now) == fieldsOf (f) && sampleUid (song, now.sample) == sampleUid (from, f.sample))
            {
                song.clips.erase (song.clips.begin() + i);
                changed = true;
            }
    for (int k = 0; k < (int) to.clips.size(); ++k)
    {
        const auto& t = to.clips[(size_t) k];
        const int inFrom = placeOf (from.clips, t.uid), i = placeOf (song.clips, t.uid);
        const int uid = sampleUid (to, t.sample);
        if (inFrom < 0)
        {
            if (i >= 0 || (uid != 0 && numberNow (uid) == 0)) continue;
            auto c = t;
            if (uid != 0) c.sample = numberNow (uid);
            insertAt (song.clips, k, std::move (c));
            changed = true;
            continue;
        }
        if (i < 0) continue;
        const auto& f = from.clips[(size_t) inFrom];
        auto& now = song.clips[(size_t) i];
        const auto old = now.sound;
        auto& s = now.sound;
        put (now.track, f.track, t.track, changed);
        put (now.start, f.start, t.start, changed);
        put (now.length, f.length, t.length, changed);
        put (now.offset, f.offset, t.offset, changed);
        put (now.pattern, f.pattern, t.pattern, changed);
        put (now.fadeIn, f.fadeIn, t.fadeIn, changed);
        put (now.fadeOut, f.fadeOut, t.fadeOut, changed);
        put (s.stretch, f.sound.stretch, t.sound.stretch, changed);
        put (s.semitones, f.sound.semitones, t.sound.semitones, changed);
        put (s.gain, f.sound.gain, t.sound.gain, changed);
        put (s.reverse, f.sound.reverse, t.sound.reverse, changed);
        put (s.tape, f.sound.tape, t.sound.tape, changed);
        put (s.mute, f.sound.mute, t.sound.mute, changed);
        if (! s.sameTreatment (old))   // the sound made for it then, where it is still there (else it is made again)
        {
            s.dropOwn();
            if (s.sameTreatment (t.sound)) { s.own = t.sound.own; s.ownFrom = t.sound.ownFrom; s.ownTo = t.sound.ownTo; }
        }
        // (7.6.3) Trim Left / Trim Right: the sound it plays
        if (const int had = sampleUid (from, f.sample); had != uid && uid != 0 && had == sampleUid (song, now.sample) && numberNow (uid) > 0)
        {
            now.sample = numberNow (uid);
            s.dropOwn();
            if (s.sameTreatment (t.sound)) { s.own = t.sound.own; s.ownFrom = t.sound.ownFrom; s.ownTo = t.sound.ownTo; }
            changed = true;
        }
    }

    // the automations likewise
    for (const auto& f : from.autos)
        if (const int i = placeOf (song.autos, f.uid); i >= 0 && placeOf (to.autos, f.uid) < 0 && fieldsOf (song.autos[(size_t) i]) == fieldsOf (f))
        {
            song.autos.erase (song.autos.begin() + i);
            changed = true;
        }
    for (int k = 0; k < (int) to.autos.size(); ++k)
    {
        const auto& t = to.autos[(size_t) k];
        const int inFrom = placeOf (from.autos, t.uid), i = placeOf (song.autos, t.uid);
        if (inFrom < 0)
        {
            if (i < 0) { insertAt (song.autos, k, t); changed = true; }
            continue;
        }
        if (i < 0) continue;
        const auto& f = from.autos[(size_t) inFrom];
        auto& now = song.autos[(size_t) i];
        put (now.track, f.track, t.track, changed);
        // (its place, its length and its curve belong together once a knob was recorded into it)
        if (now.start == f.start && now.length == f.length && now.points == f.points)
        {
            put (now.start, f.start, t.start, changed);
            put (now.length, f.length, t.length, changed);
            put (now.points, f.points, t.points, changed);
        }
        else if (f.length == t.length && f.points == t.points)
            put (now.start, f.start, t.start, changed);
        put (now.label, f.label, t.label, changed);
        put (now.mute, f.mute, t.mute, changed);
    }

    // samples: their settings, and the ones it had loaded (unless something else plays them by now)
    for (const auto& t : to.samples)
    {
        const int inFrom = placeOf (from.samples, t.uid), i = placeOf (song.samples, t.uid);
        if (inFrom < 0 || i < 0) continue;
        const auto& f = from.samples[(size_t) inFrom];
        auto& now = song.samples[(size_t) i];
        bool timing = false;
        put (now.name, f.name, t.name, changed);
        put (now.insert, f.insert, t.insert, changed);
        put (now.bpm, f.bpm, t.bpm, timing);
        put (now.stretch, f.stretch, t.stretch, timing);
        if (! timing) continue;
        changed = true;
        now.stretched = now.stretch ? t.stretched : nullptr;     // (at the tempo of then: updateStretches() sees to it)
        now.stretchedBpm = now.stretch ? t.stretchedBpm : 0.0;
        for (auto& c : song.clips)
            if (c.sample == i + 1)
            {
                c.sound.dropOwn();
                if (const int k = placeOf (to.clips, c.uid); k >= 0 && to.clips[(size_t) k].sound.sameTreatment (c.sound))
                {
                    const auto& s = to.clips[(size_t) k].sound;
                    c.sound.own = s.own; c.sound.ownFrom = s.ownFrom; c.sound.ownTo = s.ownTo;
                }
            }
    }
    for (const auto& f : from.samples)
    {
        const int i = placeOf (song.samples, f.uid);
        if (i < 0 || placeOf (to.samples, f.uid) >= 0) continue;
        if (std::any_of (song.clips.begin(), song.clips.end(), [i] (const Clip& c) { return c.sample == i + 1; })) continue;
        song.samples.erase (song.samples.begin() + i);
        for (auto& c : song.clips) if (c.sample > i + 1) --c.sample;
        if (view.sample == i + 1) view.sample = 0; else if (view.sample > i + 1) --view.sample;
        changed = true;
    }

    for (size_t t = 0; t < song.trackMute.size(); ++t) put (song.trackMute[t], from.trackMute[t], to.trackMute[t], changed);
    if (song.loopStart == from.loopStart && song.loopEnd == from.loopEnd)
    {
        put (song.loopStart, from.loopStart, to.loopStart, changed);
        put (song.loopEnd, from.loopEnd, to.loopEnd, changed);
    }

    // a pattern the edit had filled (Make unique): only while no note in it was touched since
    if (pattern > 0 && pattern < kSlots)
    {
        auto& now = song.patterns[(size_t) pattern];
        const auto& f = from.patterns[(size_t) pattern];
        const auto& t = to.patterns[(size_t) pattern];
        if (samePattern (now, f) && ! samePattern (f, t)) { now = t; changed = true; }
    }
    return changed;
}

void FruitProcessor::resolveSamples()
{

    sampleBus.fill (-1);
    busInsert.clear();
    for (const auto& c : song.clips)
    {
        if (c.sample <= 0 || c.sample > (int) song.samples.size()) continue;
        const int t = juce::jlimit (0, kSlots - 1, song.samples[(size_t) c.sample - 1].insert);
        if (sampleBus[(size_t) t] >= 0) continue;
        ensureInsert (t);
        auto& in = inserts[(size_t) t];
        if (in.audioFeedId < 0 || engine->getInstance (in.audioFeedId) == nullptr)
        {
            in.audioFeedId = add ("fruit.audiofeed", 120 + t * 40, 2200);
            engine->addCable (in.audioFeedId, "audioOut", in.inId, "audioIn");
        }
        sampleBus[(size_t) t] = (int) busInsert.size();
        busInsert.push_back (t);
    }
    for (int t = 0; t < kSlots; ++t)
    {
        auto* f = dynamic_cast<FruitAudioFeed*> (moduleFor (inserts[(size_t) t].audioFeedId));
        if (f != nullptr && sampleBus[(size_t) t] < 0) f->setBlock (nullptr, nullptr, 0);
        audioFeeds[(size_t) t].store (sampleBus[(size_t) t] >= 0 ? f : nullptr);
    }
    sampleMix.setSize (juce::jmax (2, 2 * (int) busInsert.size()), juce::jmax (8192, maxBlock), false, true, true);
}

void FruitProcessor::mixSamples (const Song& s, double b0, double L, double bps, int n, double S)
{

    const int buses = (int) busInsert.size();
    if (buses == 0) return;
    const bool on = (Mode) mode.load() == Mode::song && n <= sampleMix.getNumSamples() && sampleMix.getNumChannels() >= 2 * buses;
    for (int k = 0; k < buses; ++k)
        if (auto* f = audioFeeds[(size_t) busInsert[(size_t) k]].load())
            f->setBlock (on ? sampleMix.getReadPointer (2 * k) : nullptr, on ? sampleMix.getReadPointer (2 * k + 1) : nullptr, n);
    if (! on) return;
    for (int k = 0; k < 2 * buses; ++k) sampleMix.clear (k, 0, n);
    const double secondsPerBeat = 1.0 / (bps * sr);
    const double fadeBeats = 0.004 / secondsPerBeat;
    for (const auto& c : s.clips)
    {
        if (c.sample <= 0 || c.sample > (int) s.samples.size() || c.length <= 0.0) continue;
        if (c.sound.mute || s.trackMute[(size_t) juce::jlimit (0, kSlots - 1, c.track)]) continue;   // (7.6.1)
        const auto& smp = s.samples[(size_t) c.sample - 1];
        const int bus = sampleBus[(size_t) juce::jlimit (0, kSlots - 1, smp.insert)];
        const auto* audio = smp.playing();
        if (audio == nullptr || bus < 0) continue;
        const double end = c.start + c.length;

        if (! ((c.start < b0 + n * bps && end > b0) || (b0 + n * bps > L && c.start < S + b0 + n * bps - L && end > S))) continue;
        const int len = audio->getNumSamples();
        float* outL = sampleMix.getWritePointer (2 * bus);
        float* outR = sampleMix.getWritePointer (2 * bus + 1);
        for (int i = 0; i < n; ++i)
        {
            double beat = b0 + i * bps;
            if (beat >= L) beat = S + (beat - L);
            if (beat < c.start || beat >= end) continue;
            float a = 0.0f, b = 0.0f;                  // (7.6.1: as it is, or treated)
            aquanode::clipaudio::sampleAt (c.sound, *audio, smp.rate, 0, len, (beat - c.start + c.offset) * secondsPerBeat, a, b);
            float g = c.sound.gain * (float) juce::jmin (1.0, (beat - c.start) / fadeBeats, (end - beat) / fadeBeats);
            // (7.5.3) the clip's fade-in and fade-out (a quarter sine each)
            if (c.fadeIn > 0.0 && beat - c.start < c.fadeIn) g *= (float) std::sin (juce::MathConstants<double>::halfPi * (beat - c.start) / c.fadeIn);
            if (c.fadeOut > 0.0 && end - beat < c.fadeOut) g *= (float) std::sin (juce::MathConstants<double>::halfPi * (end - beat) / c.fadeOut);
            outL[i] += a * g;
            outR[i] += b * g;
        }
    }
}

double FruitProcessor::detectBpm (const juce::AudioBuffer<float>& audio, double rate)
{
    return aquanode::clipaudio::detectBpm (audio, rate);   // (7.6.1: shared with the Fruit Arranger)
}

int FruitProcessor::addSample (std::unique_ptr<juce::InputStream> stream, const juce::String& name)
{
    juce::String problem;
    return addPrepared (prepareSample (std::move (stream), name, problem));
}

static std::shared_ptr<const juce::MemoryBlock> encodeFlac (const juce::AudioBuffer<float>& audio, double rate)
{
    // (24 bits; a sound of more than ten minutes as the patches' other samples: 16 bits unless Save Samples at 24 Bits is on)
    const int bits = audio.getNumSamples() > aquanode::longaudio::kInMemoryFrames ? aquanode::storedBits (audio) : 24;
    auto mb = std::make_shared<juce::MemoryBlock>();
    {
        juce::FlacAudioFormat flac;
        std::unique_ptr<juce::OutputStream> out = std::make_unique<juce::MemoryOutputStream> (*mb, false);
        auto options = juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (audio.getNumChannels()).withBitsPerSample (bits);
        auto writer = flac.createWriterFor (out, options);
        if (writer == nullptr) return nullptr;
        if (bits == 24 ? ! writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples()) : ! aquanode::writeStored (*writer, audio, bits)) return nullptr;
    }
    return mb->getSize() > 0 ? mb : nullptr;
}

fruit::Sample FruitProcessor::prepareSample (std::unique_ptr<juce::InputStream> stream, const juce::String& name, juce::String& problem,
                                             const std::function<bool (double)>& keepGoing)
{
    // (7.6.1) of any length, MP3s to their real end (LongAudio.h); a compressed file stays what it is in the patch
    juce::MemoryBlock original;
    auto sound = aquanode::longaudio::read (std::move (stream), 0.0, keepGoing, &original);
    problem = sound.problem;
    if (sound.audio == nullptr || sound.audio->getNumSamples() < 2) return {};
    Sample smp;
    smp.audio = sound.audio;
    smp.rate = sound.rate;
    smp.name = name;
    smp.bpm = detectBpm (*sound.audio, sound.rate);
    smp.peaks = aquanode::clipaudio::Peaks::of (*sound.audio, 0, sound.audio->getNumSamples());
    // (7.6.3: a long one's file is made on the disk, LongAudio.h)
    if (! aquanode::longaudio::isLong (*sound.audio))
        smp.file = original.getSize() > 0 ? std::make_shared<const juce::MemoryBlock> (std::move (original)) : encodeFlac (*sound.audio, sound.rate);
    return smp;
}

fruit::Sample FruitProcessor::prepareSample (std::shared_ptr<const juce::AudioBuffer<float>> audio, double rate, const juce::String& name)
{
    if (audio == nullptr || audio->getNumSamples() < 2) return {};
    Sample smp;
    smp.audio = audio;
    smp.rate = rate;
    smp.name = name;
    smp.bpm = detectBpm (*audio, rate);
    smp.peaks = aquanode::clipaudio::Peaks::of (*audio, 0, audio->getNumSamples());
    if (aquanode::longaudio::isLong (*audio)) aquanode::longaudio::packLater (*audio, rate);
    else smp.file = encodeFlac (*audio, rate);
    return smp;
}

int FruitProcessor::addSample (std::shared_ptr<const juce::AudioBuffer<float>> audio, double rate, const juce::String& name)
{
    return addPrepared (prepareSample (std::move (audio), rate, name));
}

int FruitProcessor::addPrepared (fruit::Sample smp)
{
    if (smp.audio == nullptr || (smp.file == nullptr && ! aquanode::longaudio::isLong (*smp.audio)) || song.samples.size() >= 99) return 0;
    song.samples.push_back (smp);
    const int number = (int) song.samples.size();

    const int track = juce::jlimit (1, kSlots - 1, view.track);
    double end = 0.0;
    for (const auto& c : song.clips) if (c.track == track) end = juce::jmax (end, c.start + c.length);
    for (const auto& a : song.autos) if (a.track == track) end = juce::jmax (end, a.start + a.length);
    Clip c;
    c.track = track;
    c.start = std::ceil (end / 4.0 - 1.0e-9) * 4.0;
    c.length = juce::jmax (0.25, smp.seconds() * currentBpm() / 60.0);
    c.pattern = 0;
    c.sample = number;
    song.clips.push_back (c);
    view.sample = number;
    view.track = track;
    songChanged();
    return number;
}

// (7.6.1) the clips whose treated sound is missing, or no longer covers them, given to the renderer
void FruitProcessor::renderClips()
{
    if (clipRenderer == nullptr) return;
    const double spb = 60.0 / juce::jmax (1.0, currentBpm());
    for (auto& c : song.clips)
    {
        if (c.sample <= 0 || c.sample > (int) song.samples.size()) continue;
        auto& snd = c.sound;
        if (! snd.treated()) { snd.dropOwn(); continue; }
        const auto& smp = song.samples[(size_t) c.sample - 1];
        const bool own = smp.stretch && smp.stretched != nullptr;
        auto source = own ? smp.stretched : smp.audio;
        if (source == nullptr) continue;
        const double whole = source->getNumSamples() / smp.rate * snd.stretch;
        const double t0 = juce::jlimit (0.0, whole, c.offset * spb), t1 = juce::jlimit (t0, whole, (c.offset + c.length) * spb);
        if (t1 - t0 < 0.01 || (snd.own != nullptr && snd.ownFrom <= t0 + 0.002 && snd.ownTo >= t1 - 0.02)) continue;
        aquanode::clipaudio::ClipRenderer::Job j;
        j.clip = c.uid != 0 ? c.uid : (c.uid = newUid());
        j.source = source;
        j.rate = smp.rate;
        j.length = source->getNumSamples();
        j.what = snd;
        j.what.dropOwn();
        j.t0 = t0;
        j.t1 = t1;
        clipRenderer->add (std::move (j));
    }
}

void FruitProcessor::removeSample (int number)
{
    if (number < 1 || number > (int) song.samples.size()) return;
    song.clips.erase (std::remove_if (song.clips.begin(), song.clips.end(), [number] (const Clip& c) { return c.sample == number; }), song.clips.end());
    for (auto& c : song.clips) if (c.sample > number) --c.sample;
    song.samples.erase (song.samples.begin() + (number - 1));
    if (view.sample == number) view.sample = 0; else if (view.sample > number) --view.sample;
    songChanged();
}

static void makeStretched (fruit::Sample& smp, double songBpm)
{
    smp.stretched = nullptr;
    smp.stretchedBpm = 0.0;
    if (! smp.stretch || smp.audio == nullptr || smp.bpm <= 0.0 || songBpm <= 0.0) return;
    smp.stretchedBpm = songBpm;
    if (std::abs (smp.bpm / songBpm - 1.0) < 0.0005) { smp.stretched = smp.audio; return; }
    smp.stretched = aquanode::clipaudio::stretchAudio (*smp.audio, smp.rate, smp.bpm / songBpm);   // (7.6.1: ClipAudio.h)
}

void FruitProcessor::trimClips (std::vector<int> uids, bool left, std::function<void()> then)
{
    if (uids.empty()) { if (then) then(); return; }
    const int uid = uids.back();
    uids.pop_back();
    const auto at = [this] (int id) -> Clip* { for (auto& c : song.clips) if (c.uid == id) return &c; return nullptr; };
    const auto* clip = at (uid);
    const auto* smp = clip != nullptr && clip->sample > 0 && clip->sample <= (int) song.samples.size() ? &song.samples[(size_t) clip->sample - 1] : nullptr;
    const auto* played = smp != nullptr ? smp->playing() : nullptr;
    juce::int64 from = 0, to = 0;
    const double spb = 60.0 / juce::jmax (1.0, currentBpm());
    if (played == nullptr || song.samples.size() >= 99
        || ! aquanode::clipaudio::trimmedPart (clip->sound, smp->rate, played->getNumSamples(), clip->offset * spb, (clip->offset + clip->length) * spb, left, from, to))
    {
        trimClips (std::move (uids), left, then);
        return;
    }
    // (stretched to the song's tempo: those places in the sound as it was loaded)
    const double asLoaded = (double) smp->audio->getNumSamples() / played->getNumSamples();
    const auto cut0 = (juce::int64) std::floor (from * asLoaded), cut1 = juce::jmin ((juce::int64) smp->audio->getNumSamples(), (juce::int64) std::ceil (to * asLoaded));
    auto part = std::make_shared<Sample> (*smp);
    const int was = smp->uid != 0 ? smp->uid : (song.samples[(size_t) clip->sample - 1].uid = newUid());
    const double gone = (clip->sound.reverse ? played->getNumSamples() - cut1 / asLoaded : cut0 / asLoaded) / smp->rate * clip->sound.stretch / spb;     // (in beats)
    aquanode::longaudio::loadInBackground ("the trimmed sample",
        [part, cut0, cut1, bpm = currentBpm()] (const std::function<bool (double)>& keepGoing)
        {
            aquanode::longaudio::Sound sound;
            sound.problem = "there is not enough free storage";
            sound.rate = part->rate;
            sound.audio = aquanode::longaudio::partOf (*part->audio, cut0, cut1 - cut0, keepGoing);
            if (sound.audio == nullptr) return sound;
            const auto tempo = part->bpm;
            const bool stretch = part->stretch;
            *part = prepareSample (sound.audio, part->rate, part->name);
            part->bpm = tempo;
            part->stretch = stretch;
            makeStretched (*part, bpm);
            return sound;
        },
        trimming, [this, at, part, uid, was, gone, uids, left, then] (aquanode::longaudio::Sound sound)
        {
            auto* c = at (uid);
            if (sound.audio == nullptr)
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Fruit DAW", "The sample could not be trimmed: " + sound.problem + ".");
            else if (c != nullptr && c->sample > 0 && c->sample <= (int) song.samples.size() && song.samples[(size_t) c->sample - 1].uid == was && song.samples.size() < 99)
            {
                const auto before = snapshot();
                const auto& old = song.samples[(size_t) c->sample - 1];
                part->insert = old.insert;
                part->uid = newUid();
                const int number = c->sample;
                song.samples.push_back (*part);
                c->sample = (int) song.samples.size();
                c->offset = juce::jmax (0.0, c->offset - gone);
                c->sound.dropOwn();
                if (std::none_of (song.clips.begin(), song.clips.end(), [number] (const Clip& q) { return q.sample == number; }))
                {
                    if (view.sample == number) view.sample = (int) song.samples.size();
                    removeSample (number);       // (songChanged too)
                }
                else songChanged();
                commitEdit (before);
                uiVersion.fetch_add (1);
            }
            trimClips (uids, left, then);
        });
}

void FruitProcessor::setSampleStretch (int number, bool on)
{
    if (number < 1 || number > (int) song.samples.size()) return;
    auto& smp = song.samples[(size_t) number - 1];
    if (smp.stretch == on || (on && smp.bpm <= 0.0)) return;

    const double before = smp.beats (currentBpm());
    smp.stretch = on;
    makeStretched (smp, currentBpm());
    const double factor = before > 0.0 ? smp.beats (currentBpm()) / before : 1.0;
    for (auto& c : song.clips)
        if (c.sample == number) { c.length = juce::jmax (0.25, c.length * factor); c.offset *= factor; c.fadeIn *= factor; c.fadeOut *= factor; c.sound.dropOwn(); }
    songChanged();
}

void FruitProcessor::setSampleBpm (int number, double bpm)
{
    if (number < 1 || number > (int) song.samples.size() || bpm <= 0.0) return;
    auto& smp = song.samples[(size_t) number - 1];
    const double before = smp.beats (currentBpm());
    smp.bpm = juce::jlimit (20.0, 999.0, bpm);
    if (smp.stretch)
    {
        makeStretched (smp, currentBpm());
        const double factor = before > 0.0 ? smp.beats (currentBpm()) / before : 1.0;
        for (auto& c : song.clips)
            if (c.sample == number) { c.length = juce::jmax (0.25, c.length * factor); c.offset *= factor; c.fadeIn *= factor; c.fadeOut *= factor; c.sound.dropOwn(); }
    }
    songChanged();
}

bool FruitProcessor::updateStretches()
{
    const double bpm = currentBpm();
    bool changed = false;
    for (auto& smp : song.samples)
        if (smp.stretch && smp.bpm > 0.0 && std::abs (smp.stretchedBpm - bpm) > 0.005)
        {
            makeStretched (smp, bpm);
            for (auto& c : song.clips) if (&song.samples[(size_t) juce::jlimit (1, (int) song.samples.size(), c.sample) - 1] == &smp) c.sound.dropOwn();
            changed = true;
        }
    if (changed) songChanged();
    else renderClips();   // (7.6.1: a treated clip may need more of its sample at another tempo)
    return changed;
}

namespace
{
    struct FixedTempoHead : public juce::AudioPlayHead
    {
        double bpm = 120.0;
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo p;
            p.setBpm (bpm);
            p.setIsPlaying (true);
            return p;
        }
    };
}

juce::AudioBuffer<float> FruitProcessor::renderRegion (double& rate, double wantRate)
{
    juce::String problem;
    auto r = beginRegionRender (wantRate, problem);
    rate = r != nullptr ? r->rate : (wantRate > 0.0 ? wantRate : sr);
    if (r == nullptr || ! r->run()) return {};
    juce::AudioBuffer<float> out;
    out.makeCopyOf (*r->audio);
    return out;
}

FruitProcessor::RegionRender::~RegionRender()
{
    if (copy != nullptr) copy->setPlayHead (nullptr);
    copy.reset();
}

std::unique_ptr<FruitProcessor::RegionRender> FruitProcessor::beginRegionRender (double wantRate, juce::String& problem)
{
    if (song.clips.empty() && song.autos.empty()) { problem = "There is nothing on the playlist to save yet."; return nullptr; }
    auto r = std::make_unique<RegionRender>();
    r->rate = wantRate > 0.0 ? wantRate : (sr > 0.0 ? sr : 48000.0);
    double from = 0.0, to = 0.0;
    song.loopRange (from, to);
    const double bpm = currentBpm();
    const auto length = (juce::int64) std::llround ((to - from) * 60.0 / bpm * r->rate);
    if (length < 16) { problem = "The region is empty."; return nullptr; }
    r->audio = aquanode::longaudio::make (2, length);
    if (r->audio == nullptr) { problem = "The region is longer than there is room for."; return nullptr; }

    // a second Fruit DAW plays it: the same samples (not read again), the clips' treated sounds taken along
    r->copy = std::make_unique<FruitProcessor>();
    auto& copy = *r->copy;
    aquanode::sounds::copyState (*this, copy);
    copy.clipRenderer.reset();
    for (auto& smp : copy.song.samples)
        if (smp.stretch && std::abs (smp.stretchedBpm - bpm) > 0.005) makeStretched (smp, bpm);
    const double spb = 60.0 / bpm;
    for (size_t i = 0; i < copy.song.clips.size() && i < song.clips.size(); ++i)
    {
        auto& c = copy.song.clips[i];
        if (c.sample <= 0 || c.sample > (int) copy.song.samples.size() || ! c.sound.treated()) continue;
        const auto& was = song.clips[i].sound;
        const double t0 = c.offset * spb, t1 = (c.offset + c.length) * spb;
        if (was.own != nullptr && was.ownFrom <= t0 + 0.002 && was.ownTo >= t1 - 0.02) { c.sound = was; continue; }
        const auto& smp = copy.song.samples[(size_t) c.sample - 1];
        if (const auto* src = smp.playing())
        {
            const auto made = aquanode::clipaudio::render (*src, smp.rate, 0, src->getNumSamples(), c.sound, t0, t1);
            c.sound.own = made.audio;
            c.sound.ownFrom = made.from;
            c.sound.ownTo = made.to;
        }
    }
    copy.song.once = false;
    copy.songChanged();
    auto head = std::make_unique<FixedTempoHead>();
    head->bpm = bpm;
    r->head = std::move (head);
    copy.setPlayHead (r->head.get());
    copy.setPlayConfigDetails (0, 2, r->rate, 256);
    copy.prepareToPlay (r->rate, 256);
    return r;
}

// the region twice over, the second time kept: its end's tails are in its start. A region of more than two
// minutes is only run in on by its last 30 seconds
bool FruitProcessor::RegionRender::run()
{
    if (copy == nullptr || audio == nullptr) return false;
    const auto length = (juce::int64) audio->getNumSamples();
    const auto lead = length > (juce::int64) (rate * 120.0) ? (juce::int64) (rate * 30.0) : length;
    double from = 0.0, to = 0.0;
    copy->song.loopRange (from, to);
    copy->playSong();
    if (lead < length) copy->seekTo.store (to - (double) lead / (double) length * (to - from));
    juce::AudioBuffer<float> buf (2, 256);
    juce::MidiBuffer midi;
    for (juce::int64 pos = 0; pos < lead + length;)
    {
        if (stop.load()) return false;
        const int n = (int) std::min<juce::int64> (pos < lead ? lead - pos : 256, std::min<juce::int64> (256, lead + length - pos));
        buf.setSize (2, n, false, false, true);
        buf.clear();
        midi.clear();
        copy->processBlock (buf, midi);
        if (pos >= lead)
            for (int c = 0; c < 2; ++c) audio->copyFrom (c, (int) (pos - lead), buf, c, 0, n);
        pos += n;
        progress.store ((float) ((double) pos / (double) (lead + length)));
    }
    return true;
}

void FruitProcessor::setSampleInsert (int number, int insert)
{
    if (number < 1 || number > (int) song.samples.size()) return;
    song.samples[(size_t) number - 1].insert = juce::jlimit (0, kSlots - 1, insert);
    songChanged();
}

// (7.6.1) an automated knob as it stands, and set, both as 0..1
float FruitProcessor::AutoTarget::now() const
{
    if (param != nullptr) return param->getValue();
    if (dsp == nullptr) return 0.0f;
    const float x = dsp->getParameterBase (index);
    return log ? std::log (juce::jmax (lo, x) / lo) / std::log (hi / lo) : (x - lo) / juce::jmax (1.0e-9f, hi - lo);
}
void FruitProcessor::AutoTarget::put (float v)
{
    if (param != nullptr) param->setValue (v);
    else if (dsp != nullptr) dsp->setParameterByIndex (index, log ? lo * std::pow (hi / lo, v) : lo + (hi - lo) * v);
    set = now();
}

void FruitProcessor::resolveAutomation()
{
    autoTargets.assign (song.autos.size(), {});
    for (auto& t : autoTouched) t.store (false);
    for (size_t i = 0; i < song.autos.size(); ++i)
    {
        const auto& a = song.autos[i];
        auto* dsp = moduleFor (a.moduleId);
        if (dsp == nullptr) continue;
        auto& t = autoTargets[i];
        if (a.pluginParam >= 0)
        {
            if (auto* h = dynamic_cast<aquanode::plugins::HostedPluginModule*> (dsp))
                if (auto* pl = h->getPlugin())
                    if (a.pluginParam < pl->getParameters().size())
                        t.param = pl->getParameters()[a.pluginParam];
        }
        else if (auto* inst = engine->getInstance (a.moduleId))
        {
            const auto& params = inst->descriptor().params;
            if (juce::isPositiveAndBelow (a.paramIndex, (int) params.size()))
            {
                t.dsp = dsp;
                t.index = a.paramIndex;
                t.lo = params[(size_t) a.paramIndex].minValue;
                t.hi = params[(size_t) a.paramIndex].maxValue;
                t.log = params[(size_t) a.paramIndex].logarithmic && t.lo > 0.0f;
                // (7.6.1) an automated 303 engine is turned on the audio thread: what it needs is built here
                if (auto* acid = dynamic_cast<Acid303Module*> (dsp); acid != nullptr && a.paramIndex == Acid303Module::pEngine)
                    acid->keepCircuitReady();
            }
        }
    }
}

double FruitProcessor::songBeats() const
{
    auto s = std::atomic_load (&playing);
    return (s != nullptr && (! s->clips.empty() || ! s->autos.empty())) ? s->lengthBeats() : 0.0;
}

void FruitProcessor::playSongFromStart (bool play) { command.store (play ? 4 : 3); }
void FruitProcessor::playPattern (int p) { playingPattern.store (juce::jlimit (1, kSlots - 1, p)); command.store (1); }
void FruitProcessor::playSong() { command.store (2); }
void FruitProcessor::stop() { command.store (3); }

void FruitProcessor::pushNote (int slot, int offset, int pitch, float vel, bool on)
{
    if (slot < 1 || slot >= kSlots) return;
    if (auto* f = feeds[(size_t) slot].load()) f->push (offset, pitch, vel, on);
}

namespace
{
    juce::SpinLock& allFruitLock() { static juce::SpinLock l; return l; }
    std::vector<FruitProcessor*>& allFruit() { static std::vector<FruitProcessor*> v; return v; }
}
void fruitRegister (FruitProcessor* f, bool add)
{
    const juce::SpinLock::ScopedLockType sl (allFruitLock());
    auto& v = allFruit();
    v.erase (std::remove (v.begin(), v.end(), f), v.end());
    if (add) v.push_back (f);
}
void FruitProcessor::setSplit (const juce::String& key, int part)
{
    const juce::SpinLock::ScopedLockType sl (allFruitLock());
    splitKey = key;
    splitPart = part;
}
void FruitProcessor::sendMidiTo (const juce::String& key, const juce::MidiMessage& m)
{
    const juce::SpinLock::ScopedTryLockType sl (allFruitLock());
    if (! sl.isLocked() || key.isEmpty()) return;
    for (auto* f : allFruit())
        if (f->splitKey == key)
        {
            if (f->numSentMidi < (int) f->sentMidi.size()) f->sentMidi[(size_t) f->numSentMidi++] = m;
            return;
        }
}

void FruitProcessor::collectRecorded()
{
    int i1, n1, i2, n2;
    recFifo.prepareToRead (recFifo.getNumReady(), i1, n1, i2, n2);
    if (n1 + n2 == 0) return;
    auto& pat = song.patterns[(size_t) juce::jlimit (1, kSlots - 1, playingPattern.load())];
    for (int k = 0; k < n1 + n2; ++k)
    {
        auto nt = recBuf[(size_t) (k < n1 ? i1 + k : i2 + k - n1)];
        nt.start = std::round (nt.start * 4.0) / 4.0;
        if (nt.start >= pat.lengthBeats) nt.start = 0.0;
        nt.length = juce::jmax (0.25, std::round (nt.length * 4.0) / 4.0);

        pat.notes.erase (std::remove_if (pat.notes.begin(), pat.notes.end(), [&nt] (const Note& o)
                             { return o.pitch == nt.pitch && std::abs (o.start - nt.start) < 0.01; }), pat.notes.end());
        pat.notes.push_back (nt);
    }
    recFifo.finishedRead (n1 + n2);
    songChanged();
    ++uiVersion;
}

void FruitProcessor::allNotesOff (int offset)
{
    for (int i = 0; i < numActive; ++i)
        pushNote (active[(size_t) i].slot, offset, active[(size_t) i].pitch, 0.0f, false);
    numActive = 0;
}

void FruitProcessor::emitClip (const Pattern& pat, double clipStart, double clipEnd, double offset,
                               double b0, double b1, double bps, int startSample)
{
    const double L = juce::jmax (0.25, pat.lengthBeats);
    for (const auto& n : pat.notes)
    {
        if (n.start >= L) continue;
        double t0 = n.start - offset;
        if (t0 < 0.0) t0 += std::ceil (-t0 / L) * L;
        const double first = clipStart + t0;
        double k = std::max (0.0, std::ceil ((b0 - first) / L - 1.0e-9));
        for (double t = first + k * L; t < b1 && t < clipEnd; t += L)
        {
            if (t < b0) continue;
            const int off = startSample + juce::jlimit (0, 1 << 20, (int) ((t - b0) / bps));
            pushNote (pat.slot, off, n.pitch, n.velocity, true);
            if (numActive < (int) active.size())
                active[(size_t) numActive++] = { pat.slot, n.pitch, juce::jmin (t + juce::jmax (0.01, n.length), clipEnd) };
        }
    }
}

void FruitProcessor::sequence (const Song& s, double b0, double b1, double bps, int startSample, int numSamples)
{
    if ((Mode) mode.load() == Mode::pattern)
    {
        const auto& pat = s.patterns[(size_t) playingPattern.load()];
        emitClip (pat, 0.0, pat.lengthBeats, 0.0, b0, b1, bps, startSample);
    }
    else
        for (const auto& c : s.clips)
            if (c.sample <= 0 && c.start < b1 && c.start + c.length > b0 && juce::isPositiveAndBelow (c.pattern, kSlots)
                && ! c.sound.mute && ! s.trackMute[(size_t) juce::jlimit (0, kSlots - 1, c.track)])   // (7.6.1)
                emitClip (s.patterns[(size_t) c.pattern], c.start, c.start + c.length, c.offset, b0, b1, bps, startSample);

    for (int i = 0; i < numActive;)
    {
        auto& a = active[(size_t) i];
        if (a.offBeat < b1)
        {
            const int off = startSample + juce::jlimit (0, numSamples - 1, (int) ((a.offBeat - b0) / bps) + 1);
            pushNote (a.slot, off, a.pitch, 0.0f, false);
            active[(size_t) i] = active[(size_t) --numActive];
        }
        else ++i;
    }
}

void FruitProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const juce::ScopedTryLock lk (processLock);
    if (! lk.isLocked()) { buffer.clear(); return; }

    const int n = buffer.getNumSamples();
    double bpm = 120.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto b = pos->getBpm(); b && *b > 0.0) bpm = *b;
    const double bps = bpm / 60.0 / sr;
    lastBpm.store (bpm, std::memory_order_relaxed);
    auto s = std::atomic_load (&playing);

    for (auto& f : feeds)
        if (auto* fp = f.load()) fp->beginBlock();

    const int cmd = command.exchange (0);
    const bool command4 = cmd == 4;
    switch (cmd)
    {
        case 1: allNotesOff (0); mode.store ((int) Mode::pattern); position.store (0.0); break;
        case 2:
        case 4:
        {
            const bool whole = command4;
            allNotesOff (0); mode.store ((int) Mode::song); wholeSong = whole;
            double from = 0.0, to = 0.0;
            if (s != nullptr && ! whole) s->loopRange (from, to);
            if (const double mark = startMark.load(); ! whole && mark >= from && mark < to) from = mark;   // (7.6.1: from where the ruler was tapped)
            position.store (from);
            break;
        }
        case 3: allNotesOff (0); mode.store ((int) Mode::stopped); position.store (0.0); break;
        default: break;
    }

    if (const double to = seekTo.exchange (-1.0); to >= 0.0 && (Mode) mode.load() == Mode::song) { allNotesOff (0); position.store (to); }   // (7.6.1)

    const int ks = juce::jlimit (1, kSlots - 1, keysSlot.load());
    if (ks != liveSlot)
    {
        for (int p = 0; p < 128; ++p)
            if (liveHeld[(size_t) liveSlot][(size_t) p]) { pushNote (liveSlot, 0, p, 0.0f, false); liveHeld[(size_t) liveSlot][(size_t) p] = false; }
        liveSlot = ks;
    }
    for (int i = 0; i < numSentMidi; ++i) midi.addEvent (sentMidi[(size_t) i], 0);
    numSentMidi = 0;

    const bool rec = recording.load (std::memory_order_relaxed) && (Mode) mode.load() == Mode::pattern && s != nullptr;
    const double recL = rec ? juce::jmax (0.25, s->patterns[(size_t) playingPattern.load()].lengthBeats) : 1.0;
    if (! rec) recStart.fill (-1.0);
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        const int off = juce::jlimit (0, n - 1, meta.samplePosition);
        if (rec && (m.isNoteOn() || m.isNoteOff()))
        {
            const int p = m.getNoteNumber();
            const double beat = std::fmod (position.load() + off * bps, recL);
            if (m.isNoteOn()) { recStart[(size_t) p] = beat; recVel[(size_t) p] = m.getFloatVelocity(); }
            else if (recStart[(size_t) p] >= 0.0)
            {
                double len = beat - recStart[(size_t) p];
                if (len <= 0.0) len += recL;
                int i1, n1, i2, n2;
                recFifo.prepareToWrite (1, i1, n1, i2, n2);
                if (n1 > 0) { recBuf[(size_t) i1] = { recStart[(size_t) p], len, p, recVel[(size_t) p] }; recFifo.finishedWrite (1); }
                recStart[(size_t) p] = -1.0;
            }
        }

        const int ch = m.getChannel();
        if (ch >= 2 && ch <= 16)
        {
            auto* lf = feeds[(size_t) liveSlot].load();
            const bool mpe = lf != nullptr && lf->mpeOk.load (std::memory_order_relaxed);
            const auto c = (size_t) ch;
            bool expression = false;
            if (m.isPitchWheel())             { mpeBend[c] = (float) (m.getPitchWheelValue() - 8192) / 8192.0f * 48.0f; expression = true; }
            else if (m.isChannelPressure())   { mpePress[c] = (float) m.getChannelPressureValue() / 127.0f; expression = true; }
            else if (m.isControllerOfType (74)) { mpeSlide[c] = (float) m.getControllerValue() / 127.0f; expression = true; }
            if (expression)
            {
                if (mpe && mpeNote[c] >= 0)
                {
                    aquanode::MidiDriverEvent e;
                    e.note = mpeNote[c]; e.mpe = true; e.isExpression = true;
                    e.bend = mpeBend[c]; e.pressure = mpePress[c]; e.slide = mpeSlide[c];
                    lf->pushEvent (off, e);
                }
                continue;
            }
            if (m.isNoteOn() && mpe)
            {
                aquanode::MidiDriverEvent e;
                e.note = m.getNoteNumber(); e.velocity = m.getFloatVelocity(); e.isOn = true; e.mpe = true;
                e.bend = mpeBend[c]; e.pressure = mpePress[c]; e.slide = mpeSlide[c];
                lf->pushEvent (off, e);
                mpeNote[c] = m.getNoteNumber();
                liveHeld[(size_t) liveSlot][(size_t) m.getNoteNumber()] = true;
                continue;
            }
            if (m.isNoteOff() && mpeNote[c] == m.getNoteNumber())
            {
                mpeNote[c] = -1; mpeBend[c] = 0.0f; mpePress[c] = -1.0f; mpeSlide[c] = -1.0f;
            }
        }
        if (m.isNoteOn()) { pushNote (liveSlot, off, m.getNoteNumber(), m.getFloatVelocity(), true); liveHeld[(size_t) liveSlot][(size_t) m.getNoteNumber()] = true; }
        else if (m.isNoteOff()) { pushNote (liveSlot, off, m.getNoteNumber(), 0.0f, false); liveHeld[(size_t) liveSlot][(size_t) m.getNoteNumber()] = false; }
        else if (m.isAllNotesOff() || m.isAllSoundOff())
            for (int p = 0; p < 128; ++p)
                if (liveHeld[(size_t) liveSlot][(size_t) p]) { pushNote (liveSlot, off, p, 0.0f, false); liveHeld[(size_t) liveSlot][(size_t) p] = false; }
    }

    const auto m = (Mode) mode.load();
    if (s != nullptr && (m != Mode::song || s->samples.empty())) mixSamples (*s, 0.0, 1.0, bps, n, 0.0);
    if (m != Mode::stopped && s != nullptr)
    {

        double S = 0.0, L = s->lengthBeats();
        if (m == Mode::pattern) L = juce::jmax (0.25, s->patterns[(size_t) playingPattern.load()].lengthBeats);
        else if (! wholeSong) s->loopRange (S, L);
        double b0 = position.load();
        if (b0 >= L || b0 < S) b0 = S + std::fmod (juce::jmax (0.0, b0 - S), juce::jmax (0.25, L - S));
        // (7.6.1) Once: at the end it stops there (the sound of its first beats is not mixed in after it)
        const bool ends = m == Mode::song && s->once && ! wholeSong && b0 + n * bps > L;
        if (m == Mode::song && ! s->samples.empty()) mixSamples (*s, b0, ends ? 1.0e15 : L, bps, n, S);
        const double b1 = b0 + n * bps;
        if (ends)
        {
            const int split = juce::jlimit (0, n - 1, (int) ((L - b0) / bps));
            sequence (*s, b0, L, bps, 0, split + 1);
            allNotesOff (split);
            mode.store ((int) Mode::stopped);
        }
        else if (b1 <= L)
            sequence (*s, b0, b1, bps, 0, n);
        else
        {
            const int split = juce::jlimit (0, n - 1, (int) ((L - b0) / bps));
            sequence (*s, b0, L, bps, 0, split + 1);
            allNotesOff (split);
            sequence (*s, S, S + b1 - L, bps, split, n - split);
        }
        const double newPos = ends ? 0.0 : b1 > L ? S + b1 - L : b1;
        position.store (newPos);

        if (m == Mode::song && autoTargets.size() == s->autos.size())
            for (size_t i = 0; i < s->autos.size(); ++i)
            {
                const auto& a = s->autos[i];
                auto& t = autoTargets[i];
                if (b0 < a.start || b0 >= a.start + a.length || a.length <= 0.0 || a.mute
                    || s->trackMute[(size_t) juce::jlimit (0, kSlots - 1, a.track)] || (t.param == nullptr && t.dsp == nullptr))
                {
                    t.set = -1.0f;
                    if (i < autoTouched.size()) autoTouched[i].store (false, std::memory_order_relaxed);
                    continue;
                }
                // (7.6.1) a hand on the knob comes first: the automation takes it back once it has been still for a
                // moment (recording with Latch: only when the song stops)
                if (const float is = t.now(); t.set >= 0.0f && std::abs (is - t.set) > 2.0e-4f)
                {
                    t.set = is;
                    t.heldFor = knobRecord.load (std::memory_order_relaxed) == aquanode::clipaudio::recordLatch ? 1.0e12 : 0.35;
                }
                const bool held = t.heldFor > 0.0;
                if (i < autoTouched.size()) autoTouched[i].store (held, std::memory_order_relaxed);
                if (held) { t.heldFor -= n / sr; continue; }
                t.put (a.valueAt ((float) ((b0 - a.start) / a.length)));
            }
    }
    if (m != Mode::song)
        for (size_t i = 0; i < autoTargets.size(); ++i) { autoTargets[i].set = -1.0f; autoTargets[i].heldFor = 0.0; }

    for (auto& f : feeds)
        if (auto* fp = f.load()) fp->sortBlock();

    engine->setPlayHead (getPlayHead());
    juce::MidiBuffer none;
    buffer.clear();
    engine->processBlock (buffer, none);
}

void FruitProcessor::scanForTurnedKnobs()
{
    turned.clear();
    std::vector<std::pair<int, juce::String>> modules;
    for (int s = 1; s < kSlots; ++s)
        if (slots[(size_t) s].synthId >= 0) modules.push_back ({ slots[(size_t) s].synthId, juce::String (s).paddedLeft ('0', 2) + " " + slots[(size_t) s].name });
    for (int i = 0; i < kSlots; ++i)
    {
        const auto& in = inserts[(size_t) i];
        if (! in.exists()) continue;
        const auto where = i == 0 ? juce::String ("Master") : "Insert " + juce::String (i).paddedLeft ('0', 2);
        modules.push_back ({ in.volId, where + " Volume" });
        for (int id : in.fx)
            if (auto* inst = engine->getInstance (id))
                modules.push_back ({ id, where + " " + inst->descriptor().displayName });
    }

    std::set<std::pair<int, int>> automated;
    if (getMode() == Mode::song)
        for (size_t i = 0; i < song.autos.size(); ++i)
        {
            // (7.6.1: one a hand has hold of right now is turned, not automated)
            const auto& a = song.autos[i];
            if (i < autoTouched.size() && autoTouched[i].load (std::memory_order_relaxed)) continue;
            automated.insert ({ a.moduleId, a.pluginParam >= 0 ? 100000 + a.pluginParam : a.paramIndex });
        }

    for (const auto& [id, where] : modules)
    {
        auto* inst = engine->getInstance (id);
        if (inst == nullptr) continue;
        if (auto* h = dynamic_cast<aquanode::plugins::HostedPluginModule*> (inst->dsp.get()))
        {
            if (auto* pl = h->getPlugin())
            {
                const auto& ps = pl->getParameters();
                for (int k = 0; k < juce::jmin (ps.size(), 4096); ++k)
                {
                    const auto key = std::make_pair (id, 100000 + k);
                    const float v = ps[k]->getValue();
                    auto it = knobSnapshot.find (key);
                    if (it == knobSnapshot.end()) { knobSnapshot[key] = v; continue; }
                    if (std::abs (it->second - v) > 1.0e-5f)
                    {
                        it->second = v;
                        if (automated.count (key) == 0)
                        {
                            lastKnob = { id, -1, k, where + ": " + ps[k]->getName (40) };
                            turned.push_back ({ lastKnob, v });
                        }
                    }
                }
            }
            continue;
        }
        const auto& params = inst->descriptor().params;
        for (int k = 0; k < (int) params.size(); ++k)
        {
            if (params[(size_t) k].hidden) continue;
            const auto key = std::make_pair (id, k);
            const float v = inst->dsp->getParameterBase (k);
            auto it = knobSnapshot.find (key);
            if (it == knobSnapshot.end()) { knobSnapshot[key] = v; continue; }
            if (std::abs (it->second - v) > 1.0e-6f)
            {
                it->second = v;
                if (automated.count (key) == 0)
                {
                    lastKnob = { id, k, -1, where + ": " + params[(size_t) k].label };
                    turned.push_back ({ lastKnob, knobValue01 (lastKnob) });
                }
            }
        }
    }
}

// a knob as it stands, 0..1 as an automation clip draws it
float FruitProcessor::knobValue01 (const fruit::LastKnob& k) const
{
    auto* inst = engine->getInstance (k.moduleId);
    if (inst == nullptr) return 0.5f;
    if (k.pluginParam >= 0)
    {
        if (auto* h = dynamic_cast<aquanode::plugins::HostedPluginModule*> (inst->dsp.get()))
            if (auto* pl = h->getPlugin())
                if (k.pluginParam < pl->getParameters().size()) return juce::jlimit (0.0f, 1.0f, pl->getParameters()[k.pluginParam]->getValue());
        return 0.5f;
    }
    if (! juce::isPositiveAndBelow (k.paramIndex, (int) inst->descriptor().params.size())) return 0.5f;
    const auto& ps = inst->descriptor().params[(size_t) k.paramIndex];
    const float x = inst->dsp->getParameterBase (k.paramIndex);
    return juce::jlimit (0.0f, 1.0f, (ps.logarithmic && ps.minValue > 0.0f) ? std::log (x / ps.minValue) / std::log (ps.maxValue / ps.minValue)
                                                                            : (x - ps.minValue) / juce::jmax (1.0e-9f, ps.maxValue - ps.minValue));
}

void FruitProcessor::addKnobRecordClip (int track, double start)
{
    if (lastKnob.moduleId < 0 || engine->getInstance (lastKnob.moduleId) == nullptr) return;
    AutoClip a;
    a.track = juce::jlimit (1, kSlots - 1, track);
    a.start = juce::jmax (0.0, start);
    a.length = 16.0;
    a.moduleId = lastKnob.moduleId;
    a.paramIndex = lastKnob.paramIndex;
    a.pluginParam = lastKnob.pluginParam;
    a.label = lastKnob.label;
    const float v = knobValue01 (lastKnob);
    a.points = { { 0.0f, v }, { 1.0f, v } };
    song.autos.push_back (a);
    songChanged();
}

// (7.6.1) Knobs recorded as they are turned (as FL Studio's Automation recording): Touch writes while a knob moves,
// Latch from its first move until the song stops. Into the clip of that knob where there is one, else a new one
void FruitProcessor::recordKnobs()
{
    using namespace aquanode::clipaudio;
    const int how = knobRecord.load();
    const bool rolling = how != recordOff && getMode() == Mode::song;
    scanForTurnedKnobs();
    auto finishAll = [this]
    {
        const auto done = std::move (takes);
        takes.clear();
        for (const auto& [key, take] : done) finishTake (key, take);
    };
    if (! rolling) { if (! takes.empty()) finishAll(); recordedTo = 0.0; return; }
    const double pos = getPosition();
    if (pos < recordedTo - 1.0e-6 && ! takes.empty()) finishAll();   // (the song looped, or was set back)
    recordedTo = pos;
    const auto now = juce::Time::getMillisecondCounter();
    for (const auto& t : turned)
    {
        auto& take = takes[{ t.knob.moduleId, t.knob.paramIndex, t.knob.pluginParam }];
        take.label = t.knob.label;
        take.knob.add (pos, (double) t.value);
        take.knob.movedAt = now;
    }
    std::vector<std::pair<TakeKey, Take>> done;
    for (auto& [key, take] : takes)
    {
        if (take.knob.movedAt == now) continue;
        if (how == recordLatch) take.knob.add (pos, take.knob.points.back().y);
        else if (now - take.knob.movedAt > 350) done.push_back ({ key, take });
    }
    for (const auto& [key, take] : done) { takes.erase (key); finishTake (key, take); }
}

void FruitProcessor::finishTake (const TakeKey& key, const Take& take)
{
    if (take.knob.points.empty() || engine->getInstance (key.moduleId) == nullptr) return;
    auto knob = take.knob;
    if (knob.last - knob.from < 0.02) knob.add (knob.from + 0.05, knob.points.back().y);
    auto same = [&key] (const AutoClip& a) { return a.moduleId == key.moduleId && a.paramIndex == key.paramIndex && a.pluginParam == key.pluginParam; };
    AutoClip* into = nullptr;
    for (auto& a : song.autos)
        if (same (a) && ! a.mute && knob.from < a.start + a.length && knob.last > a.start) { into = &a; break; }
    if (into != nullptr)
    {
        // the clip made to cover the whole take
        const double start = juce::jmin (into->start, std::floor (knob.from)), end = juce::jmax (into->start + into->length, std::ceil (knob.last - 1.0e-6));
        if (start < into->start || end > into->start + into->length)
        {
            const double len = end - start;
            for (auto& p : into->points) p.x = (float) ((into->start + p.x * into->length - start) / len);
            if (into->points.empty()) into->points = { { 0.0f, 0.5f } };
            if (into->points.front().x > 0.0f) into->points.insert (into->points.begin(), { 0.0f, into->points.front().y });
            if (into->points.back().x < 1.0f) into->points.push_back ({ 1.0f, into->points.back().y });
            into->start = start;
            into->length = len;
        }
        into->points = aquanode::clipaudio::written (into->points, [into] (float x) { return into->valueAt (x); }, into->start, into->length, knob);
        recordedAt[into->uid] = song.edition + 1;
        songChanged();
        return;
    }
    AutoClip a;
    a.moduleId = key.moduleId; a.paramIndex = key.paramIndex; a.pluginParam = key.pluginParam;
    a.label = take.label;
    a.start = juce::jmax (0.0, std::floor (knob.from));
    a.length = juce::jmax (1.0, std::ceil (knob.last - 1.0e-6) - a.start);
    const float first = (float) knob.points.front().y;
    a.points = aquanode::clipaudio::written ({}, [first] (float) { return first; }, a.start, a.length, knob);
    // on the track of this knob's other clips where it is free there, else on the first empty one
    auto freeAt = [this, &a] (int track)
    {
        for (const auto& c : song.clips) if (c.track == track && c.start < a.start + a.length && c.start + c.length > a.start) return false;
        for (const auto& c : song.autos) if (c.track == track && c.start < a.start + a.length && c.start + c.length > a.start) return false;
        return true;
    };
    int track = 0;
    for (const auto& o : song.autos) if (same (o) && freeAt (o.track)) { track = o.track; break; }
    for (int t = 1; track == 0 && t < kSlots; ++t)
    {
        bool used = false;
        for (const auto& c : song.clips) used = used || c.track == t;
        for (const auto& c : song.autos) used = used || c.track == t;
        if (! used) track = t;
    }
    a.track = juce::jlimit (1, kSlots - 1, track == 0 ? view.track : track);
    a.uid = newUid();
    recordedAt[a.uid] = song.edition + 1;
    song.autos.push_back (a);
    songChanged();
}

static juce::String doublesToBase64 (const std::vector<double>& v)
{
    juce::MemoryOutputStream mo;
    for (double d : v) mo.writeDouble (d);
    return mo.getMemoryBlock().toBase64Encoding();
}

static std::vector<double> base64ToDoubles (const juce::String& s)
{
    std::vector<double> v;
    juce::MemoryBlock mb;
    if (! mb.fromBase64Encoding (s)) return v;
    juce::MemoryInputStream mi (mb, false);
    while (mi.getNumBytesRemaining() >= 8) v.push_back (mi.readDouble());
    return v;
}

// (7.6.3) what goes along with a sample whose sound is kept as it is (the undo history, Save Region's second player)
namespace { struct KeptSample { std::shared_ptr<const juce::MemoryBlock> file; std::shared_ptr<const aquanode::clipaudio::Peaks> peaks;
                                bool stretch = false; std::shared_ptr<const juce::AudioBuffer<float>> stretched; double stretchedBpm = 0.0, bpm = 0.0; }; }

void FruitProcessor::addSounds (std::vector<aquanode::SynthModule::HeldSound>& all) const
{
    for (const auto& smp : song.samples) if (smp.audio != nullptr) all.push_back ({ smp.audio, smp.rate });
    engine->addSounds (all);
}

void FruitProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::XmlElement xml ("FruitGUI");
    xml.setAttribute ("version", 1);
    if (! aquanode::sounds::live())       // (7.6.3: which channel and pattern are looked at is no step of the undo history)
    {
        xml.setAttribute ("keysSlot", keysSlot.load());
        xml.setAttribute ("pattern", playingPattern.load());
    }
    xml.setAttribute ("masterOut", masterOutId);
    if (splitKey.isNotEmpty()) { xml.setAttribute ("split", splitKey); xml.setAttribute ("splitPart", splitPart); }
    {
        juce::MemoryBlock eng;
        engine->getStateInformation (eng);
        xml.createNewChildElement ("Engine")->addTextElement (eng.toBase64Encoding());
    }
    auto* sl = xml.createNewChildElement ("Slots");
    for (int s = 1; s < kSlots; ++s)
    {
        const auto& slot = slots[(size_t) s];
        if (slot.synthId < 0 && slot.feedId < 0) continue;
        auto* e = sl->createNewChildElement ("Slot");
        e->setAttribute ("index", s); e->setAttribute ("synth", slot.synthId); e->setAttribute ("feed", slot.feedId);
        e->setAttribute ("type", slot.typeId); e->setAttribute ("name", slot.name);
    }
    auto* ins = xml.createNewChildElement ("Inserts");
    for (int i = 0; i < kSlots; ++i)
    {
        const auto& in = inserts[(size_t) i];
        if (! in.exists()) continue;
        auto* e = ins->createNewChildElement ("Insert");
        e->setAttribute ("index", i); e->setAttribute ("in", in.inId); e->setAttribute ("sc", in.scId);
        e->setAttribute ("vol", in.volId); e->setAttribute ("meter", in.meterId);
        if (in.audioFeedId >= 0) e->setAttribute ("afeed", in.audioFeedId);
        {
            juce::StringArray sd;
            for (const auto& x : in.sends) sd.add (juce::String (x.target) + ":" + juce::String (x.level, 4) + ":" + juce::String (x.gainId));
            e->setAttribute ("sends", sd.joinIntoString (","));
        }
        juce::StringArray fx;
        for (int id : in.fx) fx.add (juce::String (id));
        e->setAttribute ("fx", fx.joinIntoString (","));
    }
    auto* pats = xml.createNewChildElement ("Patterns");
    for (int p = 1; p < kSlots; ++p)
    {
        const auto& pat = song.patterns[(size_t) p];
        if (pat.notes.empty() && pat.slot == 1 && pat.lengthBeats == 16.0) continue;
        auto* e = pats->createNewChildElement ("Pattern");
        e->setAttribute ("index", p); e->setAttribute ("length", pat.lengthBeats); e->setAttribute ("slot", pat.slot);
        std::vector<double> d;
        for (const auto& nt : pat.notes) { d.push_back (nt.start); d.push_back (nt.length); d.push_back (nt.pitch); d.push_back (nt.velocity); }
        e->addTextElement (doublesToBase64 (d));
    }
    if (song.loopEnd > song.loopStart) { xml.setAttribute ("loopStart", song.loopStart); xml.setAttribute ("loopEnd", song.loopEnd); }
    auto* clips = xml.createNewChildElement ("Clips");
    for (const auto& c : song.clips)
    {
        auto* e = clips->createNewChildElement ("Clip");
        e->setAttribute ("track", c.track); e->setAttribute ("start", c.start); e->setAttribute ("length", c.length);
        e->setAttribute ("offset", c.offset); e->setAttribute ("pattern", c.pattern);
        if (c.sample > 0) e->setAttribute ("sample", c.sample);
        if (c.fadeIn > 0.0) e->setAttribute ("fadeIn", c.fadeIn);
        if (c.fadeOut > 0.0) e->setAttribute ("fadeOut", c.fadeOut);
        c.sound.write (*e);   // (7.6.1)
    }
    if (song.once) xml.setAttribute ("once", 1);
    if (const int kr = knobRecord.load(); kr != 0) xml.setAttribute ("knobRecord", kr);
    {
        juce::StringArray muted;
        for (int t = 1; t < kSlots; ++t) if (song.trackMute[(size_t) t]) muted.add (juce::String (t));
        if (! muted.isEmpty()) xml.setAttribute ("muted", muted.joinIntoString (","));
    }
    if (! song.samples.empty())
    {
        auto* samples = xml.createNewChildElement ("Samples");
        for (auto& smp : song.samples)
        {
            auto* e = samples->createNewChildElement ("Sample");
            e->setAttribute ("name", smp.name); e->setAttribute ("bpm", smp.bpm); e->setAttribute ("insert", smp.insert);
            if (smp.stretch) e->setAttribute ("stretchBpm", smp.stretchedBpm > 0.0 ? smp.stretchedBpm : currentBpm());
            if (smp.path.isNotEmpty() && aquanode::sounds::live()) e->setAttribute ("path", smp.path);
            // (7.6.3) as it is for who keeps it so, a long one as a file of the patch (SoundRefs.h); else in here
            // (7.6.4: a short one that still has its own file stays in here with it, whoever asks)
            const bool withFile = smp.file != nullptr && smp.audio != nullptr && ! aquanode::longaudio::isLong (*smp.audio);
            if (auto* to = aquanode::sounds::out(); to != nullptr && smp.audio != nullptr && (to->live() || ! withFile))
            {
                aquanode::sounds::Live l { smp.audio, smp.rate, nullptr };
                if (to->live()) l.extra = std::make_shared<KeptSample> (KeptSample { smp.file, smp.peaks, smp.stretch, smp.stretched, smp.stretchedBpm, smp.bpm });
                if (const auto kept = to->put (l); kept.isNotEmpty()) { e->setAttribute (to->live() ? "sound" : "file", kept); continue; }
            }
            if (smp.file != nullptr) e->addTextElement (smp.file->toBase64Encoding());
            else if (const auto packed = smp.audio != nullptr ? aquanode::longaudio::packed (*smp.audio, smp.rate) : nullptr)
            {
                // (nobody took it: in here all the same, as long as that fits)
                juce::MemoryBlock all;
                if (packed->size() < (juce::int64) 1 << 30 && packed->file.loadFileAsData (all)) e->addTextElement (all.toBase64Encoding());
                else if (smp.path.isNotEmpty()) e->setAttribute ("path", smp.path);
            }
        }
    }
    auto* autos = xml.createNewChildElement ("Autos");
    for (const auto& a : song.autos)
    {
        auto* e = autos->createNewChildElement ("Auto");
        e->setAttribute ("track", a.track); e->setAttribute ("start", a.start); e->setAttribute ("length", a.length);
        e->setAttribute ("module", a.moduleId); e->setAttribute ("param", a.paramIndex); e->setAttribute ("pluginParam", a.pluginParam);
        e->setAttribute ("label", a.label);
        if (a.mute) e->setAttribute ("off", 1);
        std::vector<double> d;
        for (const auto& p : a.points) { d.push_back (p.x); d.push_back (p.y); }
        e->addTextElement (doublesToBase64 (d));
    }
    copyXmlToBinary (xml, dest);
}

void FruitProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName ("FruitGUI")) return;

    {
        const juce::ScopedLock lk (processLock);
        for (auto& f : feeds) f.store (nullptr);
        numActive = 0;
        if (auto* e = xml->getChildByName ("Engine"))
        {
            juce::MemoryBlock eng;
            if (eng.fromBase64Encoding (e->getAllSubText().trim()))
                engine->setStateInformation (eng.getData(), (int) eng.getSize());
        }
    }
    masterOutId = xml->getIntAttribute ("masterOut", -1);
    const bool asItWas = aquanode::sounds::in() != nullptr;
    keysSlot.store (juce::jlimit (1, kSlots - 1, xml->getIntAttribute ("keysSlot", asItWas ? keysSlot.load() : 1)));
    playingPattern.store (juce::jlimit (1, kSlots - 1, xml->getIntAttribute ("pattern", asItWas ? playingPattern.load() : 1)));

    bool converted = false;
    slots.fill ({});
    for (auto& in : inserts) in = {};
    song = {};
    if (auto* sl = xml->getChildByName ("Slots"))
        for (auto* e : sl->getChildWithTagNameIterator ("Slot"))
        {
            const int s = e->getIntAttribute ("index");
            if (s < 1 || s >= kSlots) continue;
            auto& slot = slots[(size_t) s];
            slot.synthId = engine->getInstance (e->getIntAttribute ("synth", -1)) != nullptr ? e->getIntAttribute ("synth") : -1;
            slot.feedId = e->getIntAttribute ("feed", -1);
            slot.typeId = slot.synthId >= 0 ? e->getStringAttribute ("type") : juce::String();
            slot.name = slot.synthId >= 0 ? e->getStringAttribute ("name") : juce::String();
            feeds[(size_t) s].store (dynamic_cast<FruitNoteFeed*> (moduleFor (slot.feedId)));
        }
    if (auto* ins = xml->getChildByName ("Inserts"))
        for (auto* e : ins->getChildWithTagNameIterator ("Insert"))
        {
            const int i = e->getIntAttribute ("index");
            if (i < 0 || i >= kSlots) continue;
            auto& in = inserts[(size_t) i];
            in.inId = e->getIntAttribute ("in", -1); in.scId = e->getIntAttribute ("sc", -1);
            in.volId = e->getIntAttribute ("vol", -1); in.meterId = e->getIntAttribute ("meter", -1);
            in.audioFeedId = e->getIntAttribute ("afeed", -1);
            if (e->hasAttribute ("sends"))
            {
                const auto sd = juce::StringArray::fromTokens (e->getStringAttribute ("sends"), ",", "");
                for (int k = 0; k < kSends; ++k)
                {
                    auto& x = in.sends[(size_t) k];
                    x = {};
                    if (k >= sd.size()) continue;
                    const auto f = juce::StringArray::fromTokens (sd[k], ":", "");
                    x.target = juce::jlimit (-1, kSlots - 1, f[0].getIntValue());
                    x.level = juce::jlimit (0.0f, 1.0f, f[1].getFloatValue());
                    x.gainId = engine->getInstance (f[2].getIntValue()) != nullptr ? f[2].getIntValue() : -1;
                }
            }
            else
            {

                const int t = e->getIntAttribute ("target", 0);
                in.sends[0] = { 0, 1.0f, -1 };
                if (t > 0 && t != i) in.sends[1] = { t, 0.0f, -1 };
                converted = true;
            }
            const auto fx = juce::StringArray::fromTokens (e->getStringAttribute ("fx"), ",", "");
            for (int k = 0; k < kFxPerInsert && k < fx.size(); ++k)
                in.fx[(size_t) k] = engine->getInstance (fx[k].getIntValue()) != nullptr ? fx[k].getIntValue() : -1;
        }
    if (auto* pats = xml->getChildByName ("Patterns"))
        for (auto* e : pats->getChildWithTagNameIterator ("Pattern"))
        {
            const int p = e->getIntAttribute ("index");
            if (p < 1 || p >= kSlots) continue;
            auto& pat = song.patterns[(size_t) p];
            pat.lengthBeats = juce::jmax (1.0, e->getDoubleAttribute ("length", 16.0));
            pat.slot = juce::jlimit (1, kSlots - 1, e->getIntAttribute ("slot", 1));
            const auto d = base64ToDoubles (e->getAllSubText().trim());
            for (size_t k = 0; k + 3 < d.size(); k += 4)
                pat.notes.push_back ({ d[k], d[k + 1], (int) d[k + 2], (float) d[k + 3] });
        }
    song.loopStart = xml->getDoubleAttribute ("loopStart", 0.0);
    song.loopEnd = xml->getDoubleAttribute ("loopEnd", 0.0);
    song.once = xml->getIntAttribute ("once") != 0;
    knobRecord.store (juce::jlimit (0, 2, xml->getIntAttribute ("knobRecord")));
    for (const auto& t : juce::StringArray::fromTokens (xml->getStringAttribute ("muted"), ",", ""))
        if (const int n = t.getIntValue(); n > 0 && n < kSlots) song.trackMute[(size_t) n] = true;
    if (auto* clips = xml->getChildByName ("Clips"))
        for (auto* e : clips->getChildWithTagNameIterator ("Clip"))
        {
            Clip c;
            c.track = e->getIntAttribute ("track", 1);
            c.start = e->getDoubleAttribute ("start");
            c.length = e->getDoubleAttribute ("length", 16.0);
            c.offset = e->getDoubleAttribute ("offset");
            c.pattern = e->getIntAttribute ("pattern", 1);
            c.sample = e->getIntAttribute ("sample", 0);
            c.fadeIn = juce::jmax (0.0, e->getDoubleAttribute ("fadeIn"));
            c.fadeOut = juce::jmax (0.0, e->getDoubleAttribute ("fadeOut"));
            c.sound.read (*e);
            song.clips.push_back (std::move (c));
        }
    if (auto* samples = xml->getChildByName ("Samples"))
        for (auto* e : samples->getChildWithTagNameIterator ("Sample"))
        {

            Sample smp;
            smp.name = e->getStringAttribute ("name"); smp.bpm = e->getDoubleAttribute ("bpm"); smp.insert = e->getIntAttribute ("insert");
            if (const auto kept = e->getStringAttribute ("sound", e->getStringAttribute ("file")); kept.isNotEmpty())
            {
                smp.path = e->getStringAttribute ("path");
                aquanode::sounds::Live l;
                if (auto* from = aquanode::sounds::in(); from != nullptr && from->get (kept, l))
                {
                    smp.audio = l.audio; smp.rate = l.rate;
                    if (const auto x = std::static_pointer_cast<const KeptSample> (l.extra))
                    {
                        smp.file = x->file; smp.peaks = x->peaks;
                        if (x->stretch && x->stretched != nullptr && std::abs (x->stretchedBpm - e->getDoubleAttribute ("stretchBpm", 0.0)) < 0.005 && x->bpm == smp.bpm)
                        {
                            smp.stretch = true; smp.stretched = x->stretched; smp.stretchedBpm = x->stretchedBpm;
                            song.samples.push_back (std::move (smp));
                            continue;
                        }
                    }
                    if (smp.peaks == nullptr && smp.audio != nullptr) smp.peaks = aquanode::clipaudio::Peaks::of (*smp.audio, 0, smp.audio->getNumSamples());
                }
            }
            else
            {
                std::unique_ptr<juce::InputStream> in;
                auto mb = std::make_shared<juce::MemoryBlock>();
                if (mb->fromBase64Encoding (e->getAllSubText().trim()) && mb->getSize() > 0)
                {
                    smp.file = mb;
                    in = std::make_unique<juce::MemoryInputStream> (*mb, false);
                }
                else if (const auto path = e->getStringAttribute ("path"); juce::File::isAbsolutePath (path) && juce::File (path).existsAsFile())
                {
                    smp.path = path;
                    in = juce::File (path).createInputStream();
                }
                if (in != nullptr)
                {
                    auto sound = aquanode::longaudio::read (std::move (in));
                    smp.audio = sound.audio;
                    smp.rate = sound.rate;
                    if (smp.audio != nullptr) smp.peaks = aquanode::clipaudio::Peaks::of (*smp.audio, 0, smp.audio->getNumSamples());
                }
            }

            if (const double sb = e->getDoubleAttribute ("stretchBpm", 0.0); sb > 0.0) { smp.stretch = true; makeStretched (smp, sb); }
            song.samples.push_back (std::move (smp));
        }
    if (auto* autos = xml->getChildByName ("Autos"))
        for (auto* e : autos->getChildWithTagNameIterator ("Auto"))
        {
            AutoClip a;
            a.track = e->getIntAttribute ("track", 1); a.start = e->getDoubleAttribute ("start"); a.length = e->getDoubleAttribute ("length", 16.0);
            a.moduleId = e->getIntAttribute ("module", -1); a.paramIndex = e->getIntAttribute ("param", -1);
            a.pluginParam = e->getIntAttribute ("pluginParam", -1); a.label = e->getStringAttribute ("label");
            const auto d = base64ToDoubles (e->getAllSubText().trim());
            for (size_t k = 0; k + 1 < d.size(); k += 2) a.points.push_back ({ (float) d[k], (float) d[k + 1] });
            a.mute = e->getIntAttribute ("off") != 0;
            song.autos.push_back (a);
        }
    if (! inserts[0].exists()) ensureInsert (0);

    juce::ignoreUnused (converted);
    rewireAll();

    for (int t = 1; t < kSlots; ++t)
        if (inserts[(size_t) t].exists() && ! isInsertUsed (t) && slots[(size_t) t].name.isEmpty()
            && std::abs (getVolume (t) - 0.8f) < 1.0e-4f && std::abs (getPan (t)) < 1.0e-4f && ! isInverted (t))
            releaseIfUnused (t);
    setSplit (xml->getStringAttribute ("split"), xml->getIntAttribute ("splitPart", FruitEditor::RackPart));
    knobSnapshot.clear();
    takes.clear();
    undoEdits.clear();
    redoEdits.clear();
    recordedAt.clear();
    startMark.store (-1.0);
    songChanged();
}
