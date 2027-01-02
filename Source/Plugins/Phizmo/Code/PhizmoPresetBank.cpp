// Aquanode Modular - Phizmo : the built-in presets
// A preset is a short text: what differs from the start values, first for the whole
// instrument, then for each sound that plays. The waves are named by their place in
// TranswaveTables, so nothing here is, or refers to, a sample.
//
//   gain=.7 fxAlgo=12 ;0:0-127 g=.8 w=34,32 attack=.4 filterFreq=900 A=000.. B=fff.. ;2:...
//
// The factory presets are loaded whole, from PhizmoFactoryPresets.inl; their short texts here are
// copies for the random generator.

#include "PhizmoPresetBank.inl"
#include "PhizmoFactoryPresets.inl"

// (7.6.3) after the factory's and the Gizmo ones: the presets of the first Phizmo, under their old names (PhizmoClassic.h)
// (7.6.4) and then PhizmOsc's presets, set up on Phizmo's own knobs (PhizmoFromPhizmOsc.inl)
#include "PhizmoFromPhizmOsc.inl"
namespace
{
    constexpr int kOwnPresets = (int) (sizeof (phizmo_bank::kPresets) / sizeof (phizmo_bank::kPresets[0]));
    constexpr int kFromOsc = kOwnPresets + ::phizmo_classic::kNumPresets;       // the first of PhizmOsc's
    constexpr int kNumFromOsc = (int) (sizeof (phizmo_from_osc::kPresets) / sizeof (phizmo_from_osc::kPresets[0]));
}
int PhizmoAudioProcessor::bankSize() { return kFromOsc + kNumFromOsc; }

const char* PhizmoAudioProcessor::bankName (int i)
{
    if (i >= kFromOsc && i < bankSize()) return phizmo_from_osc::kPresets[i - kFromOsc].name;
    if (i >= kOwnPresets && i < bankSize()) return ::phizmo_classic::kPresets[i - kOwnPresets].name;
    return i >= 0 && i < kOwnPresets ? phizmo_bank::kPresets[i].name : "";
}

const char* PhizmoAudioProcessor::bankGroupName (int group)
{
    static const char* names[] = { "Factory", "Gizmo", "Classic", "PhizmOsc" };
    return names[juce::jlimit (0, kBankGroups - 1, group)];
}

int PhizmoAudioProcessor::bankGroup (int i)  { return i >= kFromOsc ? 3 : i >= kOwnPresets ? 2 : i >= 0 ? phizmo_bank::kPresets[i].group : 0; }
// (no style and no text: the random generator does not breed from them)
int PhizmoAudioProcessor::bankStyles (int i) { return i >= 0 && i < kOwnPresets ? phizmo_bank::kPresets[i].styles : 0; }
const char* PhizmoAudioProcessor::bankText (int i) { return i >= 0 && i < kOwnPresets ? phizmo_bank::kPresets[i].text : ""; }

namespace
{
    // what belongs to the window or to the song, not to a preset
    bool isKeptByPresets (const juce::String& id)
    {
        static const juce::StringArray kept { "guiWidth", "genFrames", "genUnpitched", "genArchetype" };
        return kept.contains (id);
    }

    juce::String curveFromHex (const juce::String& hex)
    {
        juce::StringArray points;
        for (int i = 0; i + 3 <= hex.length(); i += 3)
            points.add (juce::String (hex.substring (i, i + 3).getHexValue32() / 4095.0, 5));
        return points.joinIntoString (",");
    }
}

std::unique_ptr<juce::XmlElement> PhizmoAudioProcessor::bankXml (const juce::String& text) const
{
    auto xml = std::make_unique<juce::XmlElement> ("PhizmoState");
    xml->setAttribute ("version", kPresetFormatVersion);
    xml->setAttribute ("activeSlot", 0);
    auto* params = xml->createNewChildElement ("Parameters");
    auto* sounds = xml->createNewChildElement ("SOUNDS");

    std::map<juce::String, juce::RangedAudioParameter*> byId;
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            byId[rp->getParameterID()] = rp;
    auto defaultOf = [&byId] (const juce::String& id, double otherwise) -> double
    {
        const auto it = byId.find (id);
        return it != byId.end() ? (double) it->second->convertFrom0to1 (it->second->getDefaultValue()) : otherwise;
    };

    // every value of a sound, at its start value
    juce::StringArray soundIds;
    {
        std::unique_ptr<juce::XmlElement> now (createSoundsXml());
        if (auto* s = now->getFirstChildElement())
            for (int i = 0; i < s->getNumAttributes(); ++i)
                soundIds.add (s->getAttributeName (i));
    }

    auto sections = juce::StringArray::fromTokens (text, ";", "");
    juce::StringPairArray globals;
    int editSound = -1;
    std::array<bool, NUM_SOUNDS> on {};
    std::array<juce::StringPairArray, NUM_SOUNDS> parts;
    std::array<int, NUM_SOUNDS> low {}, high {};
    high.fill (127);
    for (int n = 0; n < sections.size(); ++n)
    {
        auto body = sections[n].trim();
        juce::StringPairArray* into = &globals;
        if (n > 0)
        {
            const int k = body.upToFirstOccurrenceOf (":", false, false).getIntValue();
            if (k < 0 || k >= NUM_SOUNDS) continue;
            body = body.fromFirstOccurrenceOf (":", false, false);
            on[(size_t) k] = true;
            if (editSound < 0) editSound = k;
            const auto zone = body.upToFirstOccurrenceOf (" ", false, false);
            low[(size_t) k] = zone.upToFirstOccurrenceOf ("-", false, false).getIntValue();
            high[(size_t) k] = zone.fromFirstOccurrenceOf ("-", false, false).getIntValue();
            body = body.fromFirstOccurrenceOf (" ", false, false);
            into = &parts[(size_t) k];
        }
        for (auto& t : juce::StringArray::fromTokens (body, " ", ""))
            if (t.containsChar ('='))
                into->set (t.upToFirstOccurrenceOf ("=", false, false), t.fromFirstOccurrenceOf ("=", false, false));
    }
    editSound = juce::jmax (0, editSound);
    for (int k = 0; k < NUM_SOUNDS; ++k)
    {
        const juce::String ks (k);
        const auto& own = parts[(size_t) k];
        globals.set ("soundOn" + ks,   on[(size_t) k] ? "1" : "0");
        globals.set ("soundLow" + ks,  juce::String (low[(size_t) k]));
        globals.set ("soundHigh" + ks, juce::String (high[(size_t) k]));
        globals.set ("soundGain" + ks, own.containsKey ("g") ? own["g"] : juce::String ("1"));
    }

    sounds->setAttribute ("editSound", editSound);
    juce::String flat;
    for (int i = 0; i < EVO_POINTS; ++i) flat << (i == 0 ? "" : ",") << juce::String ((float) i / (float) (EVO_POINTS - 1), 5);
    for (int k = 0; k < NUM_SOUNDS; ++k)
    {
        const auto& own = parts[(size_t) k];
        auto* e = sounds->createNewChildElement ("SOUND");
        for (auto& id : soundIds)
            e->setAttribute (id, own.containsKey (id) ? own[id].getDoubleValue() : defaultOf (id, 0.0));
        e->setAttribute ("index", k);
        e->setAttribute ("enabled", on[(size_t) k] ? 1 : 0);
        e->setAttribute ("lowKey", low[(size_t) k]);
        e->setAttribute ("highKey", high[(size_t) k]);
        e->setAttribute ("layerGain", own.containsKey ("g") ? own["g"].getDoubleValue() : 1.0);
        e->setAttribute ("curveA", own.containsKey ("A") ? curveFromHex (own["A"]) : flat);
        e->setAttribute ("curveB", own.containsKey ("B") ? curveFromHex (own["B"]) : flat);
        if (own.containsKey ("w"))
            for (int o = 0; o < 2; ++o)
            {
                const auto w = o == 0 ? own["w"].upToFirstOccurrenceOf (",", false, false)
                                      : own["w"].fromFirstOccurrenceOf (",", false, false);
                if (w.isEmpty() || w.getIntValue() < 0) continue;
                const juce::String slot (k * 2 + o);
                xml->setAttribute ("slotOrigin" + slot, 3);
                xml->setAttribute ("slotBuiltin" + slot, ::twtables::name (w.getIntValue()));
            }
    }

    const auto& edited = parts[(size_t) editSound];
    for (auto& [id, p] : byId)
    {
        double v = defaultOf (id, 0.0);
        const bool wasSet = globals.containsKey (id);
        if (wasSet)                                            v = globals[id].getDoubleValue();
        else if (soundIds.contains (id) && edited.containsKey (id)) v = edited[id].getDoubleValue();
        else if (isKeptByPresets (id) || id == "tempo")        v = (double) p->convertFrom0to1 (p->getValue());
        auto* e = params->createNewChildElement ("PARAM");
        e->setAttribute ("id", id);
        e->setAttribute ("value", v);
    }
    return xml;
}

bool PhizmoAudioProcessor::loadBankText (const juce::String& text)
{
    const auto xml = bankXml (text);
    presetLoading.store (true);
    restoreFromXml (*xml, nullptr, false);
    presetLoading.store (false);
    return true;
}

bool PhizmoAudioProcessor::loadBankPreset (int index)
{
    if (index < 0 || index >= bankSize())
        return false;
    if (index >= kFromOsc)                     // (the slots it does not use are empty, as in PhizmOsc)
        for (int i = 0; i < NUM_SOUNDS * 2; ++i)
            if (wt[i].loaded) emptySlot (i);
    const phizmo_factory::Preset* whole = nullptr;
    const auto* classic = index >= kOwnPresets && index < kFromOsc ? &::phizmo_classic::kPresets[index - kOwnPresets] : nullptr;
    if (bankGroup (index) != 1 && index < kFromOsc)
        for (auto& p : phizmo_factory::kPresets)
            if (std::strcmp (p.name, classic != nullptr ? classic->knobs : bankName (index)) == 0)
                whole = &p;
    if (whole != nullptr)
    {
        juce::MemoryInputStream in (whole->data, (size_t) whole->size, false);
        juce::ZipFile zip (&in, false);
        const std::unique_ptr<juce::InputStream> state (zip.createStreamForEntry (zip.getIndexOfFileName ("state.xml")));
        const auto xml = state != nullptr ? juce::parseXML (state->readEntireStreamAsString()) : nullptr;
        if (xml == nullptr)
            return false;
        if (classic != nullptr)
        {
            // the same knobs, its own waves
            for (int i = xml->getNumAttributes(); --i >= 0;)
                if (const auto a = xml->getAttributeName (i); a.startsWith ("slot")) xml->removeAttribute (a);
            for (int s = 0; s < NUM_SOUNDS * 2 && s < 8; ++s)
                if (const int w = classic->waves[s]; w >= 0)
                {
                    const auto& wave = ::phizmo_classic::kWaves[w];
                    const juce::String slot (s);
                    xml->setAttribute ("slotCycle" + slot, ::phizmo_classic::kCycle);
                    xml->setAttribute ("slotFile" + slot, juce::String (wave.name) + ".wav");
                    xml->setAttribute ("slotOrigin" + slot, 1);
                    xml->setAttribute ("slotSeed" + slot, juce::String ((juce::int64) wave.seed));
                    xml->setAttribute ("slotGenArch" + slot, wave.archetype);
                    xml->setAttribute ("slotGenFrames" + slot, ::phizmo_classic::kFrames);
                    xml->setAttribute ("slotGenSlice" + slot, 0);
                }
        }
        // the window keeps its size
        if (auto* params = xml->getChildByName ("Parameters"))
            if (auto* width = params->getChildByAttribute ("id", "guiWidth"))
                width->setAttribute ("value", (double) apvts.getRawParameterValue ("guiWidth")->load());
        presetLoading.store (true);
        restoreFromXml (*xml, &zip, false);
        presetLoading.store (false);
    }
    else if (! loadBankText (index >= kFromOsc ? phizmo_from_osc::kPresets[index - kFromOsc].text : bankText (index)))
        return false;
    storeCompareSnapshot();
    setCurrentPresetName (bankName (index));
    currentBankIndex = index;
    return true;
}

// (18 names are in two groups: the one that was loaded counts)
bool PhizmoAudioProcessor::isCurrentBankPreset (int index) const
{
    if (index < 0 || index >= bankSize() || currentPresetName != bankName (index)) return false;
    if (currentBankIndex == index) return true;
    if (currentBankIndex >= 0 && currentBankIndex < bankSize() && currentPresetName == bankName (currentBankIndex)) return false;
    for (int i = 0; i < index; ++i) if (currentPresetName == bankName (i)) return false;
    return true;
}

// The left and right arrows: the built-in presets, then the files of the preset folder.
bool PhizmoAudioProcessor::stepPreset (int direction)
{
    auto files = getEffectivePresetsDirectory().findChildFiles (juce::File::findFiles, false, "*.phizmo");
    files.sort();
    const int total = bankSize() + files.size();
    if (total <= 0) return false;

    int at = -1;
    for (int i = 0; i < total && at < 0; ++i)
        if (i < bankSize() ? isCurrentBankPreset (i) : currentPresetName == files[i - bankSize()].getFileNameWithoutExtension())
            at = i;
    for (int tries = 0; tries < total; ++tries)
    {
        at = at < 0 ? (direction > 0 ? 0 : total - 1) : (at + (direction > 0 ? 1 : total - 1)) % total;
        if (at < bankSize())
            return loadBankPreset (at);
        const auto f = files[at - bankSize()];
        if (loadPreset (f))
        {
            setCurrentPresetName (f.getFileNameWithoutExtension());
            return true;
        }
    }
    return false;
}

//==============================================================================
// The random generator's second way: the character of the built-in presets. It takes one
// preset of the wanted kind as its base, exchanges parts of its sounds (the waves and their
// movement, the filter, the envelopes, the effects) with those of related presets, now and
// then swaps a wave, and moves every value a little.
namespace
{
    struct BankParts
    {
        juce::StringPairArray globals;
        struct Sound { int index = 0; juce::String zone; juce::StringPairArray values; };
        std::vector<Sound> sounds;

        static BankParts parse (const juce::String& text)
        {
            BankParts out;
            const auto sections = juce::StringArray::fromTokens (text, ";", "");
            for (int n = 0; n < sections.size(); ++n)
            {
                auto body = sections[n].trim();
                Sound s;
                if (n > 0)
                {
                    s.index = body.upToFirstOccurrenceOf (":", false, false).getIntValue();
                    s.zone = body.fromFirstOccurrenceOf (":", false, false).upToFirstOccurrenceOf (" ", false, false);
                    body = body.fromFirstOccurrenceOf (" ", false, false);
                }
                auto& into = n > 0 ? s.values : out.globals;
                for (auto& t : juce::StringArray::fromTokens (body, " ", ""))
                    if (t.containsChar ('='))
                        into.set (t.upToFirstOccurrenceOf ("=", false, false), t.fromFirstOccurrenceOf ("=", false, false));
                if (n > 0) out.sounds.push_back (std::move (s));
            }
            return out;
        }

        juce::String toText() const
        {
            auto line = [] (const juce::StringPairArray& v)
            {
                juce::StringArray t;
                for (int i = 0; i < v.size(); ++i) t.add (v.getAllKeys()[i] + "=" + v.getAllValues()[i]);
                return t.joinIntoString (" ");
            };
            juce::String t = line (globals);
            for (auto& s : sounds)
                t << ";" << s.index << ":" << s.zone << " " << line (s.values);
            return t;
        }
    };

    enum BankPart { WavePart, PitchPart, FilterPart, LevelPart };

    BankPart partOf (const juce::String& id)
    {
        for (auto* p : { "evo", "scan", "waveMod", "waveStart", "keytrack", "tw", "pos", "frame", "wtSmooth", "jump", "grit", "bitCrush", "ringMod" })
            if (id.startsWith (p)) return WavePart;
        if (id == "w" || id == "A" || id == "B") return WavePart;
        for (auto* p : { "octave", "tune", "fine", "detune", "spread", "pitch", "glide", "uniDetune" })
            if (id.startsWith (p)) return PitchPart;
        for (auto* p : { "filt", "lfo", "noise" })
            if (id.startsWith (p)) return FilterPart;
        return LevelPart;
    }

    void takePart (juce::StringPairArray& into, const juce::StringPairArray& from, BankPart part)
    {
        for (int i = into.size(); --i >= 0;)
            if (partOf (into.getAllKeys()[i]) == part)
                into.remove (i);
        for (auto& id : from.getAllKeys())
            if (partOf (id) == part)
                into.set (id, from[id]);
    }
}

juce::String PhizmoAudioProcessor::breedBankText (int styleBits, juce::Random& r) const
{
    std::vector<int> kin;
    for (int i = 0; i < bankSize(); ++i)
        if ((bankStyles (i) & styleBits) != 0)
            kin.push_back (i);
    if (kin.empty()) return {};
    auto any = [&] { return BankParts::parse (bankText (kin[(size_t) r.nextInt ((int) kin.size())])); };
    auto chance = [&r] (float p) { return r.nextFloat() < p; };

    auto child = any();
    const auto other = any(), third = any();
    if (child.sounds.empty() || other.sounds.empty() || third.sounds.empty()) return {};

    for (auto& s : child.sounds)
    {
        auto from = [&r] (const BankParts& p) -> const juce::StringPairArray& { return p.sounds[(size_t) r.nextInt ((int) p.sounds.size())].values; };
        if (chance (0.5f))  takePart (s.values, from (chance (0.5f) ? other : third), WavePart);
        if (chance (0.35f)) takePart (s.values, from (other), FilterPart);
        if (chance (0.12f)) takePart (s.values, from (third), PitchPart);
        if (chance (0.2f))
        {
            const auto g = s.values["g"];
            takePart (s.values, from (other), LevelPart);
            if (g.isNotEmpty()) s.values.set ("g", g); else s.values.remove ("g");
        }

        // a wave of the same kind in place of the preset's own
        auto w = juce::StringArray::fromTokens (s.values["w"], ",", "");
        for (auto& one : w)
            if (one.getIntValue() >= 0 && chance (0.3f))
            {
                const int pick = ::twtables::pick (styleBits, r);
                if (pick >= 0) one = juce::String (pick);
            }
        if (! w.isEmpty()) s.values.set ("w", w.joinIntoString (","));

        for (auto& id : s.values.getAllKeys())
        {
            double v = s.values[id].getDoubleValue();
            const double wide = std::pow (2.0, (r.nextDouble() - r.nextDouble()) * 0.7);
            const double near1 = std::pow (2.0, (r.nextDouble() - r.nextDouble()) * 0.35);
            if (id.startsWith ("attack") || id.startsWith ("decay") || id.startsWith ("release") || id.startsWith ("evoTime")
                || id == "filterAtt" || id == "filterDec" || id == "filterRel" || id == "filterFreq" || id == "lfoSpeed")
                v *= wide;
            else if (id == "filterQ" || id == "filterEnvAmt" || id.startsWith ("fine") || id == "detune" || id == "spread"
                     || id.startsWith ("filtModAmt") || id.startsWith ("pitchModAmt") || id.startsWith ("waveMod") || id.startsWith ("pan"))
                { if (id.startsWith ("waveModSrc")) continue; v *= near1; }
            else
                continue;
            s.values.set (id, juce::String (v, 5));
        }
    }

    const auto gain = child.globals["gain"];
    if (chance (0.4f))
        for (auto* id : { "fxAlgo", "fxVariation", "fxMix", "revAmount", "revVariation" })
        {
            if (other.globals.containsKey (id)) child.globals.set (id, other.globals[id]);
            else child.globals.remove (id);
        }
    if ((styleBits & ::twtables::Arp) != 0)
    {
        if (third.globals.containsKey ("arpOn") && chance (0.5f))
            for (auto* id : { "arpOn", "arpMode", "arpRange", "arpRate", "arpGate" })
                if (third.globals.containsKey (id)) child.globals.set (id, third.globals[id]);
        child.globals.set ("arpOn", "1");
    }
    child.globals.remove ("tempo");
    if (gain.isNotEmpty())
        child.globals.set ("gain", juce::String (juce::jmin (0.75, gain.getDoubleValue()), 4));
    return child.toText();
}
