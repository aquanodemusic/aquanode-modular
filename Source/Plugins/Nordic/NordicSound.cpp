#include "NordicSound.h"
#include "NordicLook.h"
#include "../../Engine/PluginProcessor.h"
#include "../../Engine/StateMorph.h"

#include <cstring>

using namespace aquanode;

namespace nordic
{
namespace
{
bool nordicType (const juce::String& t) { return t.startsWith ("plugin.nordic.") && ! t.startsWith ("plugin.nordic.standin"); }

const ModuleDescriptor* describes (const juce::String& type)
{
    const auto* r = ModuleFactory::instance().find (type);
    return r != nullptr ? &r->descriptor : nullptr;
}

bool isList (const ParamSpec& p) { return p.type == ParamType::Combo || p.type == ParamType::RotarySteppedList || ! p.choices.isEmpty(); }
bool isSwitch (const ParamSpec& p) { return isList (p) || p.maxValue - p.minValue < 1.5f; }

juce::String keyOf (const ParamCableInfo& c) { return juce::String (c.fromModule) + "." + c.fromSocket + ">" + juce::String (c.toModule) + "." + c.paramId; }

juce::String shortest (float v)
{
    const auto s = juce::String (v, 4);
    return s.containsChar ('.') ? s.trimCharactersAtEnd ("0").trimCharactersAtEnd (".") : s;
}
} // namespace

const std::vector<int>& keptParams (const juce::String& type)
{
    static std::map<juce::String, std::vector<int>> made;           // (message thread)
    if (const auto it = made.find (type); it != made.end()) return it->second;
    std::vector<int> kept;
    if (const auto* d = describes (type))
    {
        const bool own = nordicType (type);
        const auto* s = own ? specFor (*d) : nullptr;
        const bool tool = (s != nullptr && s->group == Group::Patch && s->type != 1000 && s->type != 1004) || type == "util.statemorph" || (own && s == nullptr);
        if (! tool)
            for (int i = 0; i < (int) d->params.size(); ++i)
            {
                const auto& p = d->params[(size_t) i];
                if (own ? p.type != ParamType::Button : statemorph::morphs (*d, p)) kept.push_back (i);
            }
    }
    return made.emplace (type, std::move (kept)).first->second;
}

//==============================================================================
void Sound::write (juce::XmlElement& x) const
{
    for (const auto& [id, part] : parts)
    {
        auto* m = x.createNewChildElement ("M");
        m->setAttribute ("id", id);
        m->setAttribute ("t", part.type.startsWith ("plugin.nordic.") ? "~" + part.type.substring (14) : part.type);
        juce::StringArray v;
        for (const auto f : part.v) v.add (shortest (f));
        m->setAttribute ("v", v.joinIntoString (" "));
    }
    for (const auto& [key, depth] : depths)
    {
        auto* d = x.createNewChildElement ("D");
        d->setAttribute ("k", key);
        d->setAttribute ("v", (double) depth);
    }
}

Sound Sound::read (const juce::XmlElement& x)
{
    Sound s;
    for (auto* m : x.getChildWithTagNameIterator ("M"))
    {
        auto t = m->getStringAttribute ("t");
        if (t.startsWithChar ('~')) t = "plugin.nordic." + t.substring (1);
        auto& part = s.parts[m->getIntAttribute ("id")];
        part.type = t;
        for (const auto& f : juce::StringArray::fromTokens (m->getStringAttribute ("v"), " ", {})) part.v.push_back (f.getFloatValue());
    }
    for (auto* d : x.getChildWithTagNameIterator ("D")) s.depths[d->getStringAttribute ("k")] = (float) d->getDoubleAttribute ("v");
    return s;
}

juce::String renumbered (const juce::String& state, const std::map<int, int>& now)
{
    const auto x = juce::parseXML (state);
    if (x == nullptr || (! x->hasTagName ("Variations") && ! x->hasTagName ("Mutator"))) return state;
    juce::XmlElement again (x->getTagName());
    for (int i = 0; i < x->getNumAttributes(); ++i) again.setAttribute (x->getAttributeName (i), x->getAttributeValue (i));
    auto other = [&now] (int id) { const auto it = now.find (id); return it != now.end() ? it->second : -1; };
    for (auto* v : x->getChildWithTagNameIterator ("V"))
    {
        const auto was = Sound::read (*v);
        Sound is;
        for (const auto& [id, part] : was.parts) if (const int n = other (id); n >= 0) is.parts[n] = part;
        for (const auto& [key, depth] : was.depths)              // "3.out0>7.p1"
        {
            const auto from = key.upToFirstOccurrenceOf (">", false, false), to = key.fromFirstOccurrenceOf (">", false, false);
            const int a = other (from.upToFirstOccurrenceOf (".", false, false).getIntValue()), b = other (to.upToFirstOccurrenceOf (".", false, false).getIntValue());
            if (a >= 0 && b >= 0) is.depths[juce::String (a) + "." + from.fromFirstOccurrenceOf (".", false, false) + ">" + juce::String (b) + "." + to.fromFirstOccurrenceOf (".", false, false)] = depth;
        }
        auto* e = again.createNewChildElement ("V");
        e->setAttribute ("n", v->getIntAttribute ("n"));
        is.write (*e);
    }
    return again.toString (juce::XmlElement::TextFormat().singleLine().withoutHeader());
}

//==============================================================================
Sound capture (const AquanodeModularAudioProcessor& patch, Keeps keeps)
{
    Sound s;
    for (const int id : patch.getModuleIds())
    {
        const auto* inst = patch.getInstance (id);
        if (inst == nullptr) continue;
        const auto& type = inst->descriptor().typeId;
        if (keeps == Keeps::Nordic && ! nordicType (type) && type != "io.audioOut") continue;
        const auto& kept = keptParams (type);
        if (kept.empty()) continue;
        Sound::Part part { type, {} };
        for (const int i : kept) part.v.push_back (inst->dsp->getParameterBase (i));
        s.parts[id] = std::move (part);
    }
    for (const auto& c : patch.getParamCables())
        if (s.parts.count (c.toModule) > 0) s.depths[keyOf (c)] = c.depth;
    return s;
}

bool apply (AquanodeModularAudioProcessor& patch, const Sound& s, bool* lists)
{
    bool moved = false, routing = false;
    for (const auto& [id, part] : s.parts)
    {
        auto* inst = patch.getInstance (id);
        if (inst == nullptr || inst->descriptor().typeId != part.type) continue;
        const auto& kept = keptParams (part.type);
        for (size_t k = 0; k < kept.size() && k < part.v.size(); ++k)
        {
            const auto& p = inst->descriptor().params[(size_t) kept[k]];
            const float was = inst->dsp->getParameterBase (kept[k]), v = juce::jlimit (juce::jmin (p.minValue, p.maxValue), juce::jmax (p.minValue, p.maxValue), part.v[k]);
            if (std::abs (v - was) <= 1.0e-5f * juce::jmax (1.0f, std::abs (v))) continue;
            inst->dsp->setParameter (p.id, v);
            moved = true;
            routing = routing || p.affectsRouting;
            if (lists != nullptr && isList (p)) *lists = true;
        }
    }
    if (! s.depths.empty())
    {
        std::vector<std::pair<int, float>> depths;
        const auto& cables = patch.getParamCables();
        for (int i = 0; i < (int) cables.size(); ++i)
            if (const auto it = s.depths.find (keyOf (cables[(size_t) i])); it != s.depths.end() && std::abs (it->second - cables[(size_t) i].depth) > 1.0e-5f)
                depths.push_back ({ i, it->second });
        if (! depths.empty()) { patch.setParamCableDepths (depths); moved = true; routing = false; }     // (a new graph already)
    }
    if (routing) patch.routingChanged();
    return moved;
}

Sound between (const std::vector<std::pair<const Sound*, float>>& all)
{
    Sound s;
    const std::pair<const Sound*, float>* most = nullptr;
    float sum = 0.0f;
    for (const auto& e : all)
        if (! e.first->empty() && e.second > 0.0f) { if (most == nullptr || e.second > most->second) most = &e; sum += e.second; }
    if (most == nullptr) return s;
    s = *most->first;
    for (auto& [id, part] : s.parts)
    {
        const auto* d = describes (part.type);
        const auto& kept = keptParams (part.type);
        for (size_t k = 0; d != nullptr && k < part.v.size() && k < kept.size(); ++k)
        {
            const auto& p = d->params[(size_t) kept[k]];
            if (isSwitch (p)) continue;
            const bool ratio = p.logarithmic && p.minValue > 0.0f;
            float v = 0.0f, w = 0.0f;
            for (const auto& e : all)
            {
                if (e.second <= 0.0f) continue;
                const auto it = e.first->parts.find (id);
                if (it == e.first->parts.end() || it->second.type != part.type || k >= it->second.v.size()) continue;
                v += e.second * (ratio ? std::log (juce::jmax (p.minValue, it->second.v[k])) : it->second.v[k]);
                w += e.second;
            }
            if (w > 0.0f) part.v[k] = ratio ? std::exp (v / w) : v / w;
        }
    }
    for (auto& [key, depth] : s.depths)
    {
        float v = 0.0f, w = 0.0f;
        for (const auto& e : all)
            if (const auto it = e.first->depths.find (key); it != e.first->depths.end()) { v += e.second * it->second; w += e.second; }
        if (w > 0.0f) depth = v / w;
    }
    return s;
}

std::map<int, std::set<juce::String>> differing (const std::vector<const Sound*>& all)
{
    std::map<int, std::set<juce::String>> d;
    if (all.empty()) return d;
    for (const auto& [id, part] : all.front()->parts)
    {
        const auto* desc = describes (part.type);
        const auto& kept = keptParams (part.type);
        for (size_t k = 0; desc != nullptr && k < part.v.size() && k < kept.size(); ++k)
            for (const auto* other : all)
                if (const auto it = other->parts.find (id); it != other->parts.end() && k < it->second.v.size() && it->second.v[k] != part.v[k])
                {
                    d[id].insert (desc->params[(size_t) kept[k]].id);
                    break;
                }
    }
    return d;
}

//==============================================================================
// Genetics
//==============================================================================
const char* traitName (int t)
{
    static const char* const names[kTraits] = { "Osc", "Filter", "Env", "LFO", "Shape", "Mix", "Space", "Steps" };
    return names[juce::jlimit (0, kTraits - 1, t)];
}

juce::Colour traitColour (int t)
{
    static constexpr Group g[kTraits] = { Group::Osc, Group::Filter, Group::Env, Group::Lfo, Group::Shaper, Group::Mixer, Group::Delay, Group::Seq };
    return groupColour (g[juce::jlimit (0, kTraits - 1, t)]);
}

Trait traitOf (const Spec& s)
{
    switch (s.group)
    {
        case Group::Osc:    return Osc;
        case Group::Filter: return Filter;
        case Group::Env:    return Envelope;
        case Group::Lfo:    return Modulation;
        case Group::Shaper: return Shape;
        case Group::Delay: case Group::Effect: return s.type == 178 || s.type == 179 ? Steps : Space;
        case Group::Mixer: case Group::Level: case Group::InOut: case Group::Patch: return Mix;
        case Group::Logic: case Group::Switch: case Group::Seq: case Group::Note: case Group::Random: break;
    }
    return Steps;
}

namespace
{
enum class Gene { Fixed, Knob, Semitones, Cents, List, StepValue, StepTrigger, Slow, Loud };

// what may become of a knob. Fixed: what would only take the sound apart - power buttons, what follows
// the keys, how a tuning is read, where a way out leads
Gene geneOf (const Spec& s, int knob)
{
    const auto& k = s.knobs[(size_t) knob];
    auto is = [&k] (const char* l) { return std::strcmp (k.label, l) == 0; };
    auto starts = [&k] (const char* l) { return std::strncmp (k.label, l, std::strlen (l)) == 0; };
    if (s.group == Group::InOut || s.group == Group::Patch) return Gene::Fixed;
    if (is ("On") || starts ("On ") || is ("Keys") || is ("Keyboard") || is ("Tuning") || is ("Law") || is ("Pad") || is ("Reads") || is ("Dice") || is ("Random") || is ("Clear")
        || is ("Voices") || is ("Source") || is ("Tempo") || is ("Runs") || is ("Runs By") || starts ("Row") || is ("Listen") || is ("To") || is ("From") || is ("Gain") || is ("Level") || starts ("Inv") || is ("Range"))
        return s.group == Group::Lfo && is ("Range") ? Gene::List : is ("Gain") && k.read == Read::Gain ? Gene::Knob : Gene::Fixed;
    if (s.screen == Screen::Steps || s.screen == Screen::Rows)
    {
        if (knob < 16) return s.screen == Screen::Rows ? Gene::StepTrigger : Gene::StepValue;
        if (knob < 32) return Gene::StepTrigger;
        return Gene::Fixed;             // (its length, its polarity)
    }
    if (s.screen == Screen::Keys && k.hidden) return Gene::Fixed;       // (a scale)
    if (k.hidden) return Gene::Fixed;
    if (k.read == Read::Note) return Gene::Semitones;
    if (k.read == Read::Fine) return Gene::Cents;
    if (k.choices != nullptr) return s.group == Group::Env ? Gene::Fixed : Gene::List;
    if (s.group == Group::Env && (is ("Attack") || is ("Hold"))) return Gene::Slow;
    if (is ("Feedback") || is ("FB L") || is ("FB R")) return Gene::Loud;
    if (s.group == Group::Logic || s.group == Group::Switch) return Gene::Fixed;
    return Gene::Knob;
}

const Spec* specOfType (const juce::String& type)
{
    const auto* d = nordicType (type) ? describes (type) : nullptr;
    return d != nullptr ? specFor (*d) : nullptr;
}

float bell (juce::Random& r) { return (r.nextFloat() + r.nextFloat() + r.nextFloat() + r.nextFloat() - 2.0f) * 0.85f; }

float newPitch (float v, Pitches how, bool far, juce::Random& r)
{
    if (how == Pitches::Free) return juce::jlimit (28.0f, 100.0f, std::round (v + (far ? 24.0f : 7.0f) * bell (r)));
    static constexpr int steps[] = { -12, 12, 7, -5, 5, -7, 12, -12, 19, 24 };
    const float next = v + (float) steps[r.nextInt (far ? 10 : 8)];
    return next < 28.0f ? next + 24.0f : next > 100.0f ? next - 24.0f : next;
}

// one knob; fresh: a new value, not one near the old
float bred (Gene g, const Knob& k, float v, const Breeding& how, bool fresh, juce::Random& r)
{
    const float most = (float) k.most, far = juce::jlimit (0.0f, 1.0f, how.range);
    auto around = [&] (float low, float high)
    {
        const float next = fresh ? v + far * (low + (high - low) * r.nextFloat() - v) : v + far * 0.6f * (high - low) * bell (r);
        return juce::jlimit (juce::jmin (v, low), juce::jmax (v, high), std::round (next));
    };
    switch (g)
    {
        case Gene::Fixed:     return v;
        case Gene::Knob:      return around (0.0f, most);
        case Gene::Slow:      return around (0.0f, juce::jmax (v, 78.0f));          // (no attack of half a minute out of the blue)
        case Gene::Loud:      return around (0.0f, juce::jmax (v, 100.0f));         // (no echo that never ends)
        case Gene::Semitones: return how.pitches == Pitches::Keep || r.nextFloat() > 0.2f + 0.5f * far ? v : newPitch (v, how.pitches, fresh || far > 0.6f, r);
        case Gene::Cents:     return juce::jlimit (30.0f, 98.0f, std::round (v + (how.pitches == Pitches::Free ? 40.0f : 14.0f) * juce::jmax (0.3f, far) * bell (r)));
        case Gene::List:      return r.nextFloat() < (fresh ? 0.8f : 0.45f) * (0.35f + 0.65f * far) ? (float) r.nextInt (juce::jmax (1, juce::StringArray::fromTokens (k.choices, "|", {}).size())) : v;
        case Gene::StepValue:
            if (k.def == 64)            // (a note)
            {
                static constexpr int degrees[] = { -12, -7, -5, -3, -2, 0, 0, 2, 3, 5, 7, 10, 12, 12 };
                return how.pitches == Pitches::Keep ? v : how.pitches == Pitches::Free ? juce::jlimit (40.0f, 88.0f, std::round (v + 12.0f * far * 2.0f * bell (r))) : 64.0f + (float) degrees[r.nextInt (14)];
            }
            return around (0.0f, most);
        case Gene::StepTrigger: return r.nextFloat() < (fresh ? 0.5f : 0.35f) ? 1.0f - v : v;
    }
    return v;
}

Sound breed (const Sound& mother, const Breeding& how, bool fresh, juce::Random& r)
{
    Sound s = mother;
    for (auto& [id, part] : s.parts)
    {
        juce::ignoreUnused (id);
        const auto* spec = specOfType (part.type);
        if (spec == nullptr || how.locked[traitOf (*spec)]) continue;
        for (size_t i = 0; i < spec->knobs.size() && i < part.v.size(); ++i)
            if (const auto g = geneOf (*spec, (int) i); g != Gene::Fixed && r.nextFloat() < how.chance)
                part.v[i] = bred (g, spec->knobs[i], part.v[i], how, fresh, r);
        // the list behind the original's "mode" (a waveform, a slope, a room)
        if (const auto at = spec->knobs.size(); spec->modes != nullptr && at < part.v.size() && r.nextFloat() < how.chance * 0.5f && spec->group != Group::Delay && spec->group != Group::Logic && spec->group != Group::Switch)
            part.v[at] = bred (Gene::List, Knob { "Mode", 0, 0, Read::Raw, spec->modes }, part.v[at], how, fresh, r);
    }
    return s;
}
} // namespace

Sound mutated (const Sound& mother, const Breeding& how, juce::Random& r) { return breed (mother, how, false, r); }
Sound randomised (const Sound& mother, const Breeding& how, juce::Random& r) { return breed (mother, how, true, r); }

Sound crossed (const Sound& mother, const Sound& father, const Breeding& how, juce::Random& r)
{
    Sound s = mother;
    bool fathers = r.nextBool();
    for (auto& [id, part] : s.parts)
    {
        const auto it = father.parts.find (id);
        if (it == father.parts.end() || it->second.type != part.type) continue;
        const auto* spec = specOfType (part.type);
        if (spec != nullptr && how.locked[traitOf (*spec)]) continue;
        // (a stretch goes on from module to module; now and then it breaks off inside one)
        if (r.nextFloat() < 0.4f) fathers = ! fathers;
        for (size_t i = 0; i < part.v.size() && i < it->second.v.size(); ++i)
        {
            if (r.nextFloat() < 0.04f) fathers = ! fathers;
            if (fathers) part.v[i] = it->second.v[i];
        }
    }
    return s;
}

//==============================================================================
std::vector<Bar> faceOf (const Sound& s, int bars)
{
    std::vector<Bar> all;
    for (const auto& [id, part] : s.parts)
    {
        juce::ignoreUnused (id);
        const auto* spec = specOfType (part.type);
        if (spec == nullptr) continue;
        const auto c = groupColour (spec->group);
        for (size_t i = 0; i < spec->knobs.size() && i < part.v.size(); ++i)
            if (const auto g = geneOf (*spec, (int) i); g != Gene::Fixed)
            {
                const auto& k = spec->knobs[i];
                const float most = k.choices != nullptr ? (float) juce::jmax (1, juce::StringArray::fromTokens (k.choices, "|", {}).size() - 1) : (float) k.most;
                all.push_back ({ juce::jlimit (0.0f, 1.0f, part.v[i] / most), c });
            }
    }
    if ((int) all.size() <= bars) return all;
    std::vector<Bar> few;
    for (int b = 0; b < bars; ++b)
    {
        const size_t from = (size_t) b * all.size() / (size_t) bars, to = juce::jmax (from + 1, (size_t) (b + 1) * all.size() / (size_t) bars);
        float mean = 0.0f, far = 0.0f;                       // (the one furthest from the middle speaks for its neighbours)
        for (size_t i = from; i < to; ++i) { mean += all[i].height / (float) (to - from); if (std::abs (all[i].height - 0.5f) > std::abs (far - 0.5f) || i == from) far = all[i].height; }
        few.push_back ({ 0.5f * (mean + far), all[from].colour });
    }
    return few;
}

void paintFace (juce::Graphics& g, juce::Rectangle<float> r, const std::vector<Bar>& bars, float alpha)
{
    if (bars.empty()) return;
    const float w = r.getWidth() / (float) bars.size();
    for (size_t i = 0; i < bars.size(); ++i)
    {
        const float h = juce::jmax (1.5f, bars[i].height * r.getHeight());
        g.setColour (bars[i].colour.brighter (0.35f).withAlpha (alpha));
        g.fillRect (r.getX() + (float) i * w, r.getBottom() - h, juce::jmax (1.0f, w - 0.8f), h);
    }
}
} // namespace nordic
