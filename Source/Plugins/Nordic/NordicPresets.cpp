#include "NordicPresets.h"
#include "NordicPatch.h"
#include "NordicSpecs.h"
#include "NordicSound.h"
#include "NordicDsp.h"
#include "../../Engine/PluginProcessor.h"

#include <cstring>
#include <map>
#include <set>

namespace nordic
{
namespace
{
juce::StringArray& problems() { static juce::StringArray p; return p; }

enum KindOf { Anything, Bass, Acid, Lead, Pad, Strings, Brass, Keys, Pluck, Bell, Organ, Voice, Drone, Texture, DrumKit, Percussive, Sequence, Groove, SpaceFx, Experimental, kKinds };

//==============================================================================
// A sound's room for chance: "cut:40-62 res:10-50", in raw knob positions
//==============================================================================
struct Taste
{
    std::map<juce::String, std::pair<float, float>> all;
    void season (const char* text)
    {
        for (const auto& word : juce::StringArray::fromTokens (text, " ", {}))
        {
            const auto key = word.upToFirstOccurrenceOf (":", false, false), range = word.fromFirstOccurrenceOf (":", false, false);
            if (key.isEmpty() || range.isEmpty()) continue;
            const float lo = range.getFloatValue(), hi = range.containsChar ('-') ? range.fromFirstOccurrenceOf ("-", false, false).getFloatValue() : lo;
            all[key] = { lo, hi };
        }
    }
};

//==============================================================================
// The bench: modules, cables and dials by their names
//==============================================================================
struct Bench
{
    struct Item { const Spec* spec; std::vector<float> v; int column { 0 }; };
    struct Wire { int from, out, to, in; };
    struct Turn { int dial, item, knob; float range; };
    std::vector<Item> items;
    std::vector<Wire> wires;
    std::vector<Turn> turns;
    std::map<int, float> voice;                 // Voice Mode's knobs, where the sound wants the card
    Taste taste;
    juce::Random r;

    float t (const char* key)
    {
        const auto it = taste.all.find (key);
        const float x = r.nextFloat();          // (always drawn, so that a fixed one does not move the others)
        if (it == taste.all.end()) { problems().addIfNotAlreadyThere (juce::String ("no taste for ") + key); return 64.0f; }
        return it->second.first + x * (it->second.second - it->second.first);
    }
    int choose (const char* key) { return juce::roundToInt (t (key)); }
    bool chance (const char* key) { return r.nextFloat() * 100.0f < t (key); }
    int oneOf (std::initializer_list<int> list) { return *(list.begin() + r.nextInt ((int) list.size())); }

    static const Spec& named (const char* id)
    {
        for (const auto& s : specs()) if (std::strcmp (s.id, id) == 0) return s;
        problems().addIfNotAlreadyThere (juce::String ("no module ") + id);
        return specs().front();
    }
    static int knobOf (const Spec& s, const char* label)
    {
        for (size_t i = 0; i < s.knobs.size(); ++i) if (std::strcmp (s.knobs[i].label, label) == 0) return (int) i;
        problems().addIfNotAlreadyThere (juce::String (s.id) + " has no knob " + label);
        return 0;
    }
    static int jackOf (const Spec& s, const char* label, bool in)
    {
        const auto& list = in ? s.ins : s.outs;
        for (size_t i = 0; i < list.size(); ++i) if (std::strcmp (list[i].label, label) == 0) return (int) i;
        problems().addIfNotAlreadyThere (juce::String (s.id) + (in ? " has no input " : " has no output ") + label);
        return 0;
    }

    struct Set { const char* label; float value; };
    int add (const char* id, std::initializer_list<Set> sets = {}, int mode = -1)
    {
        const auto& s = named (id);
        Item it { &s, {}, 0 };
        for (const auto& k : s.knobs) it.v.push_back ((float) k.def);
        if (s.modes != nullptr) it.v.push_back ((float) (mode >= 0 ? mode : s.modeDefault));
        items.push_back (std::move (it));
        const int n = (int) items.size() - 1;
        for (const auto& x : sets) set (n, x.label, x.value);
        return n;
    }
    void set (int item, const char* label, float value)
    {
        const auto& s = *items[(size_t) item].spec;
        const int k = knobOf (s, label);
        const float most = s.knobs[(size_t) k].choices != nullptr ? (float) (juce::StringArray::fromTokens (s.knobs[(size_t) k].choices, "|", {}).size() - 1) : (float) s.knobs[(size_t) k].most;
        items[(size_t) item].v[(size_t) k] = juce::jlimit (0.0f, most, std::round (value));
    }
    float get (int item, const char* label) const { return items[(size_t) item].v[(size_t) knobOf (*items[(size_t) item].spec, label)]; }
    void wire (int from, const char* out, int to, const char* in)
    {
        wires.push_back ({ from, jackOf (*items[(size_t) from].spec, out, false), to, jackOf (*items[(size_t) to].spec, in, true) });
    }
    // a dial that turns a knob: 1 wheel, 2 velocity (upwards from where the knob is) ...
    void dial (int number, int item, const char* label, float range)
    {
        turns.push_back ({ number, item, knobOf (*items[(size_t) item].spec, label), range });
    }
    // ... and 5 Bright, 6 Length, 7 Motion, 8 Space: they stand in the middle, so the knob goes down by half
    void macro (int number, int item, const char* label, float range)
    {
        const int k = knobOf (*items[(size_t) item].spec, label);
        auto& v = items[(size_t) item].v[(size_t) k];
        const float room = 2.0f * juce::jmin (v, 127.0f - v), way = juce::jmin (std::abs (range), room);
        if (way < 4.0f) return;
        v = juce::jlimit (0.0f, 127.0f, std::round (v - (range > 0.0f ? 1.0f : -1.0f) * way * 64.0f / 127.0f));
        turns.push_back ({ number, item, k, range > 0.0f ? way : -way });
    }
    void mono (int glide, float time, bool legato = false) { voice = { { 0, legato ? 2.0f : 1.0f }, { 1, (float) glide }, { 2, time } }; }

    //==========================================================================
    // the last stretch: out of the voices, through an echo and a room
    void finish (int left, const char* outL, int right, const char* outR, float pad = 0.0f)
    {
        // (how loud it is, set once it was listened to: levelled)
        const int loudL = add ("levamp", { { "Gain", 64 } }), loudR = left == right && outL == outR ? loudL : add ("levamp", { { "Gain", 64 } });
        wire (left, outL, loudL, "In");
        if (loudR != loudL) wire (right, outR, loudR, "In");
        const int send = add ("out2", { { "To", 2 }, { "Pad", pad } });
        wire (loudL, "Out", send, "L");
        wire (loudR, "Out", send, "R");
        const int in = add ("fxin", { { "From", 0 } });
        int l = in, rr = in;
        const char* lo = "L";
        const char* ro = "R";
        const float echo = t ("echo"), room = t ("room");
        if (echo > 6.0f)
        {
            static constexpr int times[][2] = { { 44, 68 }, { 52, 76 }, { 68, 52 }, { 60, 44 }, { 76, 68 }, { 52, 52 }, { 28, 44 } };
            const auto& pair = times[r.nextInt (7)];
            const float back = t ("back"), dark = t ("dark");
            const int a = add ("delayb", { { "Time", (float) pair[0] }, { "Tempo", 1 }, { "Feedback", back }, { "High Cut", dark }, { "Low Cut", 30 }, { "Mix", echo } }, 1);
            const int b = add ("delayb", { { "Time", (float) pair[1] }, { "Tempo", 1 }, { "Feedback", back }, { "High Cut", dark }, { "Low Cut", 30 }, { "Mix", echo } }, 1);
            wire (in, "L", a, "In");
            wire (in, "R", b, "In");
            macro (8, a, "Mix", 60);
            macro (8, b, "Mix", 60);
            l = a; rr = b; lo = "Out"; ro = "Out";
        }
        if (room > 6.0f)
        {
            const int hall = add ("reverb", { { "Time", t ("tail") }, { "Bright", t ("air") }, { "Mix", room } }, choose ("hall"));
            wire (l, lo, hall, "In L");
            wire (rr, ro, hall, "In R");
            macro (8, hall, "Mix", 70);
            l = rr = hall; lo = "Out L"; ro = "Out R";
        }
        const int out = add ("out2", { { "To", 0 } });
        wire (l, lo, out, "L");
        wire (rr, ro, out, "R");
    }
    void finish (int mono, const char* outMono, float pad = 0.0f) { finish (mono, outMono, mono, outMono, pad); }
    // what runs by itself is heard while a key is down (which also says how high it plays)
    void finishHeld (int left, const char* outL, int right, const char* outR, float attack, float release)
    {
        int ends[2];
        for (int side = 0; side < 2; ++side)
        {
            ends[side] = add ("envadsr", { { "Attack", attack }, { "Decay", 60 }, { "Sustain", 127 }, { "Release", release }, { "Reset", 0 } });
            wire (side == 0 ? left : right, side == 0 ? outL : outR, ends[side], "In");
        }
        finish (ends[0], "Out", ends[1], "Out");
    }

    // one sound made wide
    int wide (int from, const char* out, float amount)
    {
        const int c = add ("stchorus", { { "Detune", t ("detune") }, { "Amount", amount } });
        wire (from, out, c, "In");
        return c;
    }
    int amplifier (int from, const char* out, float a, float d, float s, float rel)
    {
        const int e = add ("envadsr", { { "Attack", a }, { "Decay", d }, { "Sustain", s }, { "Release", rel }, { "Reset", 0 } });
        wire (from, out, e, "In");
        macro (6, e, "Release", 50);
        if (s < 60.0f) macro (6, e, "Decay", 44);
        return e;
    }
    // how hard the key was struck: a little on the level
    int touched (int from, const char* out, float how = 46.0f)
    {
        const int m = add ("mix11a", { { "Level", 127.0f - how } });
        wire (from, out, m, "In");
        dial (2, m, "Level", how);
        return m;
    }

    std::unique_ptr<juce::XmlElement> patch (juce::Random& chance) const;
};

std::unique_ptr<juce::XmlElement> Bench::patch (juce::Random& chance) const
{
    // the columns: every module one to the right of what feeds it
    std::vector<int> column (items.size(), 0);
    for (size_t round = 0; round < items.size(); ++round)
    {
        bool moved = false;
        for (const auto& w : wires)
            if (w.from < w.to || column[(size_t) w.from] + 1 <= 24)
                if (w.from != w.to && column[(size_t) w.to] <= column[(size_t) w.from] && column[(size_t) w.from] < 24 && w.from < w.to) { column[(size_t) w.to] = column[(size_t) w.from] + 1; moved = true; }
        if (! moved) break;
    }
    // (what only feeds - an LFO, an envelope - stands right before what it feeds)
    for (size_t i = 0; i < items.size(); ++i)
    {
        bool fed = false;
        int next = 1000;
        for (const auto& w : wires) { if (w.to == (int) i) fed = true; if (w.from == (int) i && w.to > (int) i) next = juce::jmin (next, column[(size_t) w.to]); }
        if (! fed && next < 1000) column[i] = juce::jmax (0, next - 1);
    }

    auto root = std::make_unique<juce::XmlElement> ("AquanodePatch");
    root->setAttribute ("version", 1);
    root->setAttribute ("bpm", 120.0);
    auto* modules = root->createNewChildElement ("Modules");
    auto* cables = root->createNewChildElement ("Cables");
    auto* onKnobs = root->createNewChildElement ("ParamCables");
    auto place = [modules] (int id, const juce::String& type, int x, int y)
    {
        auto* m = modules->createNewChildElement ("Module");
        m->setAttribute ("id", id);
        m->setAttribute ("type", type);
        m->setAttribute ("x", x);
        m->setAttribute ("y", y);
        return m;
    };
    auto fill = [] (juce::XmlElement* m, const Spec& s, const std::vector<float>& v)
    {
        for (size_t i = 0; i < v.size(); ++i)
        {
            const bool mode = i >= s.knobs.size();
            const char* choices = mode ? s.modes : s.knobs[i].choices;
            auto* p = m->createNewChildElement ("Param");
            p->setAttribute ("id", mode ? juce::String ("mode") : "p" + juce::String ((int) i));
            p->setAttribute ("value", choices != nullptr ? juce::StringArray::fromTokens (choices, "|", {})[(int) v[i]] : juce::String (v[i]));
        }
    };

    Sound first;
    std::map<int, int> low;
    int right = 0;
    for (size_t i = 0; i < items.size(); ++i)
    {
        const int id = (int) i + 1, col = column[i];
        auto& y = low[col];
        fill (place (id, "plugin.nordic." + juce::String (items[i].spec->id), 40 + col * 290, 40 + y), *items[i].spec, items[i].v);
        y += cardHeightOf (*items[i].spec) + 22;
        right = juce::jmax (right, 40 + (col + 1) * 290);
        first.parts[id] = { "plugin.nordic." + juce::String (items[i].spec->id), items[i].v };
    }
    for (const auto& w : wires)
    {
        auto* c = cables->createNewChildElement ("Cable");
        c->setAttribute ("fromModule", w.from + 1); c->setAttribute ("fromSocket", "out" + juce::String (w.out));
        c->setAttribute ("toModule", w.to + 1); c->setAttribute ("toSocket", "in" + juce::String (w.in));
    }
    // (Stereo Out's way to the effects, drawn for a patch outside the Canvas)
    for (size_t a = 0; a < items.size(); ++a)
        for (size_t b = 0; b < items.size(); ++b)
            if (items[a].spec->type == 4 && items[b].spec->type == 127 && (int) items[a].v[0] - 2 == (int) items[b].v[0])
                for (int side = 0; side < 2; ++side)
                {
                    auto* c = cables->createNewChildElement ("Cable");
                    c->setAttribute ("fromModule", (int) a + 1); c->setAttribute ("fromSocket", "out" + juce::String (side + 1));
                    c->setAttribute ("toModule", (int) b + 1); c->setAttribute ("toSocket", "in" + juce::String (side));
                }

    int next = (int) items.size() + 1, y = 40;
    const int outId = next++;
    {
        auto* p = place (outId, "io.audioOut", right, y)->createNewChildElement ("Param");
        p->setAttribute ("id", "level");
        p->setAttribute ("value", 1.0);
        y += 260;
        first.parts[outId] = { "io.audioOut", { 1.0f } };
        for (size_t i = 0; i < items.size(); ++i)
            if (items[i].spec->type == 4 && items[i].v[0] < 2.0f)
            {
                auto* c = cables->createNewChildElement ("Cable");
                c->setAttribute ("fromModule", (int) i + 1); c->setAttribute ("fromSocket", "out0");
                c->setAttribute ("toModule", outId); c->setAttribute ("toSocket", "audioIn");
            }
    }
    const int variationsId = next++, dialsId = next++;
    const int variationsY = y;
    y += cardHeightOf (specOf (1001)) + 172;
    {
        const auto& s = specOf (1004);
        std::vector<float> v;
        for (const auto& k : s.knobs) v.push_back ((float) k.def);
        static constexpr int by[8] = { 1, 2, 3, 4, 0, 0, 0, 0 };
        for (int g = 0; g < 8; ++g) { v[(size_t) (g < 4 ? g : g + 4)] = g < 4 ? 0.0f : 64.0f; v[(size_t) (g < 4 ? g : g + 4) + 4] = (float) by[g]; }
        fill (place (dialsId, "plugin.nordic.morphdials", right, y), s, v);
        first.parts[dialsId] = { "plugin.nordic.morphdials", v };
        y += cardHeightOf (s) + 22;
        for (const auto& d : turns)
        {
            auto* c = onKnobs->createNewChildElement ("ParamCable");
            c->setAttribute ("fromModule", dialsId);
            c->setAttribute ("fromSocket", "out" + juce::String (d.dial - 1));
            c->setAttribute ("toModule", d.item + 1);
            c->setAttribute ("param", "p" + juce::String (d.knob));
            c->setAttribute ("depth", (double) d.range / 127.0);
            c->setAttribute ("bipolar", 0);
            first.depths[juce::String (dialsId) + ".out" + juce::String (d.dial - 1) + ">" + juce::String (d.item + 1) + ".p" + juce::String (d.knob)] = d.range / 127.0f;
        }
    }
    if (! voice.empty())
    {
        const auto& s = specOf (1000);
        std::vector<float> v;
        for (const auto& k : s.knobs) v.push_back ((float) k.def);
        for (const auto& [knob, value] : voice) v[(size_t) knob] = value;
        const int id = next++;
        fill (place (id, "plugin.nordic.voicemode", right, y), s, v);
        first.parts[id] = { "plugin.nordic.voicemode", v };
    }
    // its eight variations: itself, then further and further off
    {
        juce::XmlElement all ("Variations");
        all.setAttribute ("now", 0);
        for (int i = 0; i < 8; ++i)
        {
            Breeding how;
            how.chance = 0.10f + 0.035f * (float) i;
            how.range = 0.12f + 0.05f * (float) i;
            how.pitches = i < 6 ? Pitches::Keep : Pitches::Musical;
            auto* e = all.createNewChildElement ("V");
            e->setAttribute ("n", i);
            (i == 0 ? first : mutated (first, how, chance)).write (*e);
        }
        auto* card = place (variationsId, "plugin.nordic.variations", right, variationsY);
        card->createNewChildElement ("CustomState")->addTextElement (all.toString (juce::XmlElement::TextFormat().singleLine().withoutHeader()));
    }
    return root;
}

//==============================================================================
// The instruments
//==============================================================================
constexpr const char* kRoom = "echo:0 back:40-70 dark:60-110 room:15-40 tail:40-80 air:40-90 hall:0-3 detune:10-40 ";

// two oscillators, a sub, a little noise; the house filter, a drive, a chorus
void analog (Bench& b)
{
    const float base = 64.0f + 12.0f * std::round (b.t ("oct"));
    const float bend = b.t ("beat"), shape = b.t ("shape");
    const int wave = b.choose ("wave"), second = b.choose ("wave2");
    const int lfo = b.add ("lfoa", { { "Rate", b.t ("rate") }, { "Wave", 0 }, { "Voices", 0 } });
    const int o1 = b.add ("oscb", { { "Semi", base }, { "Cent", 64 - bend }, { "Wave", (float) wave }, { "Shape", shape }, { "Shp Mod", b.t ("pwm") } });
    const int o2 = b.add ("oscb", { { "Semi", base + (float) b.oneOf ({ 0, 0, 0, 0, 12, 7, -12 }) * (b.chance ("spread") ? 1.0f : 0.0f) }, { "Cent", 64 + bend }, { "Wave", (float) second }, { "Shape", shape }, { "Shp Mod", b.t ("pwm") } });
    const int o3 = b.add ("oscshpb", { { "Semi", base - 12 }, { "Shape", b.t ("subshape") } }, b.oneOf ({ 0, 4, 7 }));
    const int hiss = b.add ("noise", { { "Color", b.t ("hisscolor") } });
    for (const int o : { o1, o2 })
    {
        b.wire (lfo, "Out", o, "Shape");
        b.wire (lfo, "Out", o, "Pitch Var");
        b.dial (1, o, "Pitch Mod", 30);          // (the wheel: vibrato)
        b.macro (7, o, "Shp Mod", 50);
    }
    const int mix = b.add ("mix41b", { { "Lev 1", 100 }, { "Lev 2", b.t ("two") }, { "Lev 3", b.t ("sub") }, { "Lev 4", b.t ("hiss") } });
    b.wire (o1, "Out", mix, "In 1"); b.wire (o2, "Out", mix, "In 2"); b.wire (o3, "Out", mix, "In 3"); b.wire (hiss, "Out", mix, "In 4");
    const int fenv = b.add ("envadsr", { { "Attack", b.t ("fa") }, { "Decay", b.t ("fd") }, { "Sustain", b.t ("fs") }, { "Release", b.t ("fr") }, { "Reset", 0 } });
    const int flt = b.add ("fltnord", { { "Freq", b.t ("cut") }, { "Pitch Mod", b.t ("env") }, { "Res", b.t ("res") }, { "Keys", (float) b.choose ("track") }, { "Slope", (float) b.choose ("slope") }, { "Gain", 1 }, { "Kind", b.chance ("band") ? 1.0f : 0.0f } });
    b.wire (mix, "Out", flt, "In");
    b.wire (fenv, "Env", flt, "Pitch Var");
    b.macro (5, flt, "Freq", 60);
    b.dial (2, flt, "Pitch Mod", 26);
    b.macro (6, fenv, "Decay", 40);
    int last = flt;
    if (b.t ("drive") > 8.0f)
    {
        const int od = b.add ("overdrive", { { "Amount", b.t ("drive") }, { "Kind", (float) b.r.nextInt (4) } });
        b.wire (flt, "Out", od, "In");
        last = od;
    }
    const int amp = b.amplifier (last, "Out", b.t ("a"), b.t ("d"), b.t ("s"), b.t ("r"));
    const int m = b.touched (amp, "Out");
    if (b.t ("chorus") > 10.0f) { const int c = b.wide (m, "Out", b.t ("chorus")); b.finish (c, "L", c, "R"); }
    else b.finish (m, "Out");
    if (b.t ("mono") > 50.0f) b.mono (b.t ("glide") > 20.0f ? 1 : 0, b.t ("glide"));
}
constexpr const char* kAnalog = "oct:0 beat:2-9 shape:0-50 wave:2-4 wave2:2-4 rate:56-78 pwm:0-40 spread:25 subshape:0-60 hisscolor:0-60 two:80-105 sub:40-90 hiss:0-30 "
    "fa:0-20 fd:44-70 fs:0-60 fr:30-60 cut:50-76 env:20-60 res:5-50 track:1-4 slope:0-1 band:4 drive:0-40 a:0-8 d:50-80 s:60-110 r:24-50 chorus:0-80 mono:0 glide:0-50 ";

// seven small saws, a little apart, through the ladder
void bigSaw (Bench& b)
{
    const float base = 64.0f + 12.0f * std::round (b.t ("oct")), far = b.t ("beat");
    const int wave = b.oneOf ({ 2, 2, 2, 3 });
    const int mixL = b.add ("mix41b", {}), mixR = b.add ("mix41b", {});
    static constexpr float where[7] = { 0.0f, 0.18f, -0.21f, 0.52f, -0.49f, 1.0f, -0.93f };
    static const char* const ins[4] = { "In 1", "In 2", "In 3", "In 4" };
    static const char* const levels[4] = { "Lev 1", "Lev 2", "Lev 3", "Lev 4" };
    for (int i = 0; i < 7; ++i)
    {
        const int o = b.add ("oscd", { { "Semi", i == 0 ? base + (float) b.oneOf ({ 0, 0, -12 }) : base }, { "Cent", 64 + far * where[i] } }, wave);
        if (i == 0) { b.wire (o, "Out", mixL, ins[0]); b.wire (o, "Out", mixR, ins[0]); }
        else { const int side = i % 2 == 0 ? mixR : mixL; b.wire (o, "Out", side, ins[(i + 1) / 2]); b.set (side, levels[(i + 1) / 2], i > 4 ? 88.0f : 96.0f); }
    }
    const int fenv = b.add ("envadsr", { { "Attack", b.t ("fa") }, { "Decay", b.t ("fd") }, { "Sustain", b.t ("fs") }, { "Release", b.t ("fr") }, { "Reset", 0 } });
    const int lfo = b.add ("lfoa", { { "Rate", b.t ("rate") }, { "Voices", 1 }, { "Wave", (float) b.oneOf ({ 0, 1, 5 }) } });
    const float cut = b.t ("cut"), env = b.t ("env"), res = b.t ("res"), slow = b.t ("sway"), slope = (float) b.oneOf ({ 0, 1, 2 }), a = b.t ("a"), d = b.t ("d"), s = b.t ("s"), rel = b.t ("r");
    int ends[2];
    for (int side = 0; side < 2; ++side)
    {
        const int in = side == 0 ? mixL : mixR;
        const int sum = b.add ("mix21a", { { "Lev 1", env }, { "Lev 2", slow } });
        b.wire (fenv, "Env", sum, "In 1"); b.wire (lfo, "Out", sum, "In 2");
        const int flt = b.add ("fltclassic", { { "Freq", cut }, { "Res", res }, { "Pitch Mod", 127 }, { "Slope", slope }, { "Keys", 2 } });
        b.wire (in, "Out", flt, "In"); b.wire (sum, "Out", flt, "Pitch Var");
        b.macro (5, flt, "Freq", 56);
        b.macro (7, sum, "Lev 2", 60);
        b.dial (1, sum, "Lev 2", 60);
        const int amp = b.amplifier (flt, "Out", a, d, s, rel);
        ends[side] = b.touched (amp, "Out", 36);
    }
    b.finish (ends[0], "Out", ends[1], "Out");
    if (b.t ("mono") > 50.0f) b.mono (1, b.t ("glide"));
}
constexpr const char* kBigSaw = "oct:0 beat:6-24 fa:0-40 fd:60-90 fs:30-90 fr:50-80 rate:20-50 cut:60-88 env:30-60 res:0-40 sway:0-50 a:0-30 d:60-90 s:90-120 r:40-70 mono:0 glide:30-60 ";

// four operators in two stacks, each with an envelope of its own
void operators (Bench& b)
{
    static constexpr float ratio[] = { 64, 64, 76, 83, 88, 92, 95, 100, 104 };      // (semitones over the key: 1, 1, 2, 3, 4, 5, 6, 8, 10 times)
    const float base = 12.0f * std::round (b.t ("oct"));
    const int lfo = b.add ("lfoa", { { "Rate", b.t ("rate") }, { "Voices", 0 } });
    int ends[2];
    for (int stack = 0; stack < 2; ++stack)
    {
        const int pick = juce::jlimit (0, 8, b.choose (stack == 0 ? "ratio" : "ratio2"));
        const int top = b.add ("oscpm", { { "Semi", ratio[pick] + base }, { "Cent", 64 + (stack == 0 ? 0.0f : b.t ("beat")) + b.t ("inharmonic") } });
        const int fb = b.add ("mix11a", { { "Level", b.t ("fb") } });
        b.wire (top, "Out", fb, "In");
        b.wire (fb, "Out", top, "Phase");
        b.set (top, "PM", 64);
        const int env = b.add ("envadsr", { { "Attack", b.t ("fa") }, { "Decay", b.t ("fd") * (stack == 0 ? 1.0f : 0.82f) }, { "Sustain", b.t ("fs") }, { "Release", b.t ("fr") }, { "Reset", 1 } });
        b.wire (top, "Out", env, "In");
        const int hit = b.touched (env, "Out", b.t ("touch"));
        const int low = b.add ("oscpm", { { "Semi", 64 + base + (stack == 0 ? 0.0f : 12.0f * (float) b.oneOf ({ 0, 0, 1 })) }, { "Cent", 64 + (stack == 0 ? 0.0f : -b.t ("beat")) }, { "PM", b.t (stack == 0 ? "index" : "index2") } }, b.oneOf ({ 0, 0, 0, 1 }));
        b.wire (hit, "Out", low, "Phase");
        b.wire (lfo, "Out", low, "Pitch Var");
        b.dial (1, low, "Pitch Mod", 28);
        b.macro (5, low, "PM", 50);
        b.macro (6, env, "Decay", 40);
        const int amp = b.amplifier (low, "Out", b.t ("a"), b.t ("d") * (stack == 0 ? 1.0f : 0.92f), b.t ("s"), b.t ("r"));
        ends[stack] = b.touched (amp, "Out", 40);
    }
    const int mix = b.add ("mix21a", { { "Lev 1", 100 }, { "Lev 2", b.t ("two") } });
    b.wire (ends[0], "Out", mix, "In 1"); b.wire (ends[1], "Out", mix, "In 2");
    if (b.t ("chorus") > 10.0f) { const int c = b.wide (mix, "Out", b.t ("chorus")); b.macro (7, c, "Amount", 60); b.finish (c, "L", c, "R"); }
    else b.finish (mix, "Out");
    if (b.t ("mono") > 50.0f) b.mono (1, 40);
}
constexpr const char* kOperators = "oct:0 rate:60-80 ratio:0-8 ratio2:0-8 beat:0-6 inharmonic:0-6 fb:0-60 fa:0-6 fd:50-90 fs:0-60 fr:40-70 touch:20-70 index:30-80 index2:20-80 a:0-4 d:70-100 s:0-60 r:40-70 two:60-100 chorus:0-60 mono:0 ";

// a breath of noise in two strings, a wooden body round them
void plucked (Bench& b)
{
    const float base = 76.0f + 12.0f * std::round (b.t ("oct"));               // (the string sounds an octave lower than it says)
    const int hiss = b.add ("noise", { { "Color", b.t ("hand") } });
    const int hit = b.add ("envd", { { "Decay", b.t ("nail") } });
    b.wire (hiss, "Out", hit, "In");
    const int push = b.touched (hit, "Out", b.t ("touch"));
    const int s1 = b.add ("oscstring", { { "Semi", base }, { "Decay", b.t ("ring") }, { "Damp", b.t ("damp") } });
    const int s2 = b.add ("oscstring", { { "Semi", base + (float) b.oneOf ({ 0, 0, 0, 12, 7, -12 }) * (b.chance ("spread") ? 1.0f : 0.0f) }, { "Cent", 64 + b.t ("beat") }, { "Decay", b.t ("ring") }, { "Damp", b.t ("damp") } });
    b.wire (push, "Out", s1, "In"); b.wire (push, "Out", s2, "In");
    b.macro (5, s1, "Damp", -50); b.macro (5, s2, "Damp", -50);
    b.macro (6, s1, "Decay", 40); b.macro (6, s2, "Decay", 40);
    const int mix = b.add ("mix21a", { { "Lev 1", 100 }, { "Lev 2", b.t ("two") } });
    b.wire (s1, "Out", mix, "In 1"); b.wire (s2, "Out", mix, "In 2");
    const int wood = b.add ("eqpeak", { { "Freq", b.t ("body") }, { "Gain", b.t ("wood") }, { "Width", b.t ("round") } });
    b.wire (mix, "Out", wood, "In");
    const int louder = b.add ("levamp", { { "Gain", b.t ("gain") } });
    b.wire (wood, "Out", louder, "In");
    const int amp = b.amplifier (louder, "Out", 0, 110, 127, b.t ("r"));
    const int c = b.wide (amp, "Out", b.t ("chorus"));
    b.macro (7, c, "Amount", 70);
    b.finish (c, "L", c, "R");
}
constexpr const char* kPlucked = "oct:0 hand:0-90 nail:14-40 touch:30-80 ring:88-122 damp:0-70 spread:40 beat:0-8 two:70-100 body:30-90 wood:64-100 round:30-90 gain:70-100 r:50-84 chorus:0-60 ";

// two oscillators that speak
void speaking (Bench& b)
{
    const float base = 64.0f + 12.0f * std::round (b.t ("oct"));
    const int o1 = b.add ("oscb", { { "Semi", base }, { "Cent", 64 - b.t ("beat") }, { "Wave", (float) b.oneOf ({ 2, 3, 4 }) }, { "Shape", b.t ("shape") } });
    const int o2 = b.add ("oscdual", { { "Semi", base }, { "Cent", 64 + b.t ("beat") }, { "Pulse", 80 }, { "Saw", 90 }, { "Sub", b.t ("sub") } });
    const int air = b.add ("noise", { { "Color", 30 } });
    const int mix = b.add ("mix41b", { { "Lev 1", 100 }, { "Lev 2", 90 }, { "Lev 3", b.t ("breath") }, { "Lev 4", 0 } });
    b.wire (o1, "Out", mix, "In 1"); b.wire (o2, "Out", mix, "In 2"); b.wire (air, "Out", mix, "In 3");
    const int mouth = b.add ("lfoa", { { "Rate", b.t ("rate") }, { "Voices", 0 }, { "Wave", (float) b.oneOf ({ 0, 1, 4, 5 }) } });
    const int word = b.add ("envadsr", { { "Attack", b.t ("fa") }, { "Decay", b.t ("fd") }, { "Sustain", b.t ("fs") }, { "Release", 70 }, { "Reset", 0 } });
    const int both = b.add ("mix21a", { { "Lev 1", b.t ("talk") }, { "Lev 2", b.t ("say") } });
    b.wire (mouth, "Out", both, "In 1"); b.wire (word, "Env", both, "In 2");
    b.macro (7, both, "Lev 1", 80);
    b.dial (1, both, "Lev 1", 50);
    const int voice = b.add ("fltvoice", { { "Vowel 1", (float) b.r.nextInt (9) }, { "Vowel 2", (float) b.r.nextInt (9) }, { "Vowel 3", (float) b.r.nextInt (9) }, { "Position", b.t ("pos") }, { "Pos Mod", 110 }, { "Res", b.t ("res") }, { "Freq", b.t ("size") }, { "Level", 110 } });
    b.wire (mix, "Out", voice, "In"); b.wire (both, "Out", voice, "Position");
    b.macro (5, voice, "Freq", 40);
    const int amp = b.amplifier (voice, "Out", b.t ("a"), 90, b.t ("s"), b.t ("r"));
    const int m = b.touched (amp, "Out", 30);
    const int c = b.wide (m, "Out", b.t ("chorus"));
    b.finish (c, "L", c, "R");
    if (b.t ("mono") > 50.0f) b.mono (1, b.t ("glide"));
}
constexpr const char* kSpeaking = "oct:0 beat:2-9 shape:0-60 sub:0-60 breath:0-50 rate:20-70 fa:20-80 fd:60-90 fs:20-100 talk:20-110 say:0-110 pos:20-100 res:50-90 size:50-78 a:20-80 s:90-120 r:60-90 chorus:60-127 mono:0 glide:40-60 ";

// one oscillator times the other, every partial pushed off its place
void ringing (Bench& b)
{
    const float base = 64.0f + 12.0f * std::round (b.t ("oct"));
    const int o1 = b.add ("oscshpa", { { "Semi", base }, { "Wave", (float) b.r.nextInt (4) }, { "Shape", b.t ("shape") } });
    const int o2 = b.add ("oscshpa", { { "Semi", base + b.t ("apart") }, { "Cent", b.t ("odd") }, { "Wave", (float) b.r.nextInt (4) }, { "Shape", b.t ("shape") } });
    const int ring = b.add ("levmod", { { "Depth", b.t ("ring") } });
    b.wire (o1, "Out", ring, "In"); b.wire (o2, "Out", ring, "Mod");
    const int more = b.add ("levamp", { { "Gain", 112 } });          // (what is multiplied gets quieter)
    b.wire (ring, "Out", more, "In");
    const int slide = b.add ("envd", { { "Decay", b.t ("fd") } });
    const int shift = b.add ("freqshift", { { "Shift", b.t ("shift") }, { "Shf Mod", b.t ("fall") }, { "Range", (float) b.oneOf ({ 0, 1, 1 }) } });
    b.wire (more, "Out", shift, "In"); b.wire (slide, "Env", shift, "Shift");
    b.macro (7, shift, "Shift", 50);
    b.dial (1, shift, "Shift", 40);
    int ends[2];
    for (int side = 0; side < 2; ++side)
    {
        const int flt = b.add ("fltmulti", { { "Freq", b.t ("cut") }, { "Res", b.t ("res") }, { "Keys", 3 }, { "Pitch Mod", b.t ("env") } });
        b.wire (shift, side == 0 ? "Down" : "Up", flt, "In"); b.wire (slide, "Env", flt, "Pitch Var");
        b.macro (5, flt, "Freq", 56);
        const int amp = b.amplifier (flt, b.t ("band") > 50.0f ? "BP" : "LP", b.t ("a"), b.t ("d"), b.t ("s"), b.t ("r"));
        ends[side] = b.touched (amp, "Out");
    }
    b.finish (ends[0], "Out", ends[1], "Out");
}
constexpr const char* kRinging = "oct:0 shape:0-90 apart:-12-31 odd:50-78 ring:50-127 fd:40-90 shift:0-60 fall:0-70 cut:60-100 res:0-60 env:0-60 band:0-100 a:0-6 d:70-100 s:0-40 r:60-90 ";

// drawbars, a click, a valve and a turning speaker
void drawbars (Bench& b)
{
    static constexpr float foot[8] = { 52, 64, 71, 76, 83, 88, 92, 100 };       // (16', 8', 5 1/3', 4', 2 2/3', 2', 1 3/5', 1')
    static const char* const ins[8] = { "In 1", "In 2", "In 3", "In 4", "In 5", "In 6", "In 7", "In 8" };
    static const char* const bars[8] = { "Lev 1", "Lev 2", "Lev 3", "Lev 4", "Lev 5", "Lev 6", "Lev 7", "Lev 8" };
    static const char* const tastes[8] = { "b1", "b2", "b3", "b4", "b5", "b6", "b7", "b8" };
    const int mix = b.add ("mix81b", { { "Pad", 1 } });
    for (int i = 0; i < 8; ++i)
    {
        const int o = b.add ("oscc", { { "Semi", foot[i] + 12.0f * std::round (b.t ("oct")) }, { "Cent", 64 + (float) (b.r.nextInt (3) - 1) } }, i < 2 && b.t ("reed") > 50.0f ? 1 : 0);
        b.wire (o, "Out", mix, ins[i]);
        b.set (mix, bars[i], b.t (tastes[i]));
        if (i > 2) b.macro (5, mix, bars[i], 60);
    }
    const int click = b.add ("noise", { { "Color", 0 } });
    const int tick = b.add ("envd", { { "Decay", 14 } });
    b.wire (click, "Out", tick, "In");
    const int sum = b.add ("mix21a", { { "Lev 1", 110 }, { "Lev 2", b.t ("click") } });
    b.wire (mix, "Out", sum, "In 1"); b.wire (tick, "Out", sum, "In 2");
    const int amp = b.amplifier (sum, "Out", b.t ("a"), 60, 127, b.t ("r"));
    const int valve = b.add ("overdrive", { { "Amount", b.t ("drive") }, { "Kind", 0 }, { "Sides", 0 } });
    b.wire (amp, "Out", valve, "In");
    b.dial (1, valve, "Amount", 40);
    const int turn = b.add ("phaser", { { "Kind", 1 }, { "Rate", b.t ("rate") }, { "Feedback", b.t ("whirl") } });
    b.wire (valve, "Out", turn, "In");
    b.macro (7, turn, "Rate", 60);
    const int c = b.wide (turn, "Out", b.t ("chorus"));
    b.finish (c, "L", c, "R");
}
constexpr const char* kDrawbars = "oct:0 b1:70-110 b2:90-115 b3:40-105 b4:60-110 b5:0-90 b6:20-90 b7:0-70 b8:0-80 reed:0-100 click:0-60 a:6-20 r:14-34 drive:0-60 rate:20-90 whirl:0-50 chorus:40-110 ";

// a scale for whatever finds its own notes: lit keys of the Key Quantizer, from E up
void scale (Bench& b, int quantizer, int which)
{
    static const char* const keys[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    static constexpr int scales[6][8] = { { 0, 3, 5, 7, 10, -1 }, { 0, 2, 3, 5, 7, 8, 10, -1 }, { 0, 2, 4, 7, 9, -1 }, { 0, 2, 3, 5, 7, 9, 10, -1 }, { 0, 1, 5, 7, 8, -1 }, { 0, 2, 4, 6, 8, 10, -1 } };
    for (int i = 0; i < 8 && scales[which % 6][i] >= 0; ++i) b.set (quantizer, keys[(scales[which % 6][i] + 4) % 12], 1);      // (E: the note a pitch of nothing stands for)
}

// what a clock strikes: kick, snare or clap, hats
struct Kit { int left, right; const char* outL; const char* outR; };
Kit drums (Bench& b, int clock)
{
    static constexpr int kicks[6] = { 0b0001000100010001, 0b0000010000100001, 0b0100000100000001, 0b0001010000001001, 0b0000100100000001, 0b0010000100010001 };
    static constexpr int snares[4] = { 0b0001000000010000, 0b1001000000010000, 0b0001001000010000, 0b0001000010010000 };
    static constexpr int hats[5] = { 0b0100010001000100, 0b1111111111111111, 0b0101010101010101, 0b1101110111011101, 0b0111011101110111 };
    static constexpr int opens[4] = { 0b0000010000000000, 0b0100000001000000, 0b0000000000000100, 0b0001000000000000 };
    auto row = [&b] (int seq, int from, int bits) { for (int i = 0; i < 16; ++i) b.set (seq, ((from == 0 ? "Step " : "Trig ") + juce::String (i + 1)).toRawUTF8(), (float) ((bits >> i) & 1)); };
    const int low = b.add ("seqevent", {}), high = b.add ("seqevent", {});
    row (low, 0, kicks[b.r.nextInt (6)]); row (low, 1, snares[b.r.nextInt (4)] | (b.chance ("ghost") ? 1 << b.r.nextInt (16) : 0));
    row (high, 0, hats[b.r.nextInt (5)]); row (high, 1, opens[b.r.nextInt (4)]);
    for (const int s : { low, high }) { b.wire (clock, "1/16", s, "Clk"); b.wire (clock, "Sync", s, "Reset"); }
    const int kick = b.add ("drumsynth", { { "Tune", b.t ("ktune") }, { "Ratio", b.t ("kratio") }, { "Decay 1", b.t ("kdecay") }, { "Decay 2", b.t ("kdecay") - 14 }, { "Level 1", 127 }, { "Level 2", 60 }, { "Bend", b.t ("kbend") }, { "Bend Dcy", b.t ("kfall") }, { "Click", b.t ("kclick") }, { "Noise", b.t ("kdust") }, { "Noise Frq", 60 }, { "Nse Dcy", 24 } });
    const int snare = b.add ("drumsynth", { { "Tune", b.t ("stune") }, { "Ratio", b.t ("sratio") }, { "Decay 1", b.t ("sdecay") - 8 }, { "Decay 2", b.t ("sdecay") - 14 }, { "Level 1", 90 }, { "Level 2", 80 }, { "Noise", 120 }, { "Noise Frq", b.t ("scolor") }, { "Nse Dcy", b.t ("sdecay") }, { "Res", 20 }, { "Noise Kind", (float) b.oneOf ({ 1, 1, 2 }) }, { "Bend", 30 }, { "Bend Dcy", 30 }, { "Click", 60 } });
    b.wire (low, "Row 1", kick, "Trig"); b.wire (low, "Row 2", snare, "Trig");
    const int metal = b.add ("metnoise", { { "Color", b.t ("hcolor") }, { "Freq", b.t ("hfreq") } });
    const int shut = b.add ("envd", { { "Decay", b.t ("hdecay") } }), open = b.add ("envd", { { "Decay", b.t ("odecay") } });
    b.wire (high, "Row 1", shut, "Trig"); b.wire (high, "Row 2", open, "Trig");
    b.wire (metal, "Out", shut, "In"); b.wire (metal, "Out", open, "In");
    b.macro (5, metal, "Freq", 40);
    b.macro (6, kick, "Decay 1", 40); b.macro (6, snare, "Nse Dcy", 40); b.macro (6, open, "Decay", 40);
    const int desk = b.add ("mixstereo", { { "Lev 1", 115 }, { "Lev 2", b.t ("slevel") }, { "Lev 3", b.t ("hlevel") }, { "Lev 4", b.t ("hlevel") }, { "Lev 5", 100 }, { "Lev 6", 100 }, { "Pan 2", b.t ("span") }, { "Pan 3", b.t ("hpan") }, { "Pan 4", 128 - b.t ("hpan") }, { "Master", 100 } });
    b.wire (kick, "Out", desk, "In 1"); b.wire (snare, "Out", desk, "In 2"); b.wire (shut, "Out", desk, "In 3"); b.wire (open, "Out", desk, "In 4");
    return { desk, desk, "L", "R" };
}
constexpr const char* kDrums = "ghost:40 swing:0-60 ktune:26-46 kratio:10-40 kdecay:48-72 kbend:50-90 kfall:36-58 kclick:20-90 kdust:0-60 stune:54-74 sratio:14-36 sdecay:42-62 scolor:70-104 "
    "hcolor:40-110 hfreq:60-110 hdecay:20-36 odecay:44-60 slevel:90-112 hlevel:70-96 span:54-74 hpan:44-84 press:4-16 ratio2:10-30 ";

// (in the patch's tempo; a key starts the bar)
int beatClock (Bench& b)
{
    const int key = b.add ("keyboard"), clock = b.add ("clkgen", { { "Source", 1 }, { "Sync Every", 2 }, { "Swing", b.t ("swing") } });
    b.wire (key, "Gate", clock, "Reset");
    return clock;
}

// a drum machine by itself, squeezed together
void drumMachine (Bench& b)
{
    const int clock = beatClock (b);
    const auto kit = drums (b, clock);
    const int tom = b.add ("oscperc", { { "Semi", b.t ("tom") }, { "Keys", 0 }, { "Decay", b.t ("tomdecay") }, { "Click", 90 }, { "Punch", 1 } });
    const int now = b.add ("rndtrig", { { "Chance", b.t ("often") } });
    const int where = b.add ("rndclka", { { "Step", 127 } });
    b.wire (clock, "1/16", now, "Clk"); b.wire (clock, "1/16", where, "Clk");
    b.wire (now, "Out", tom, "Trig"); b.wire (where, "Out", tom, "Pitch Var");
    b.set (tom, "Pitch Mod", b.t ("jump"));
    b.macro (7, now, "Chance", 60);
    b.wire (tom, "Out", kit.left, "In 5");
    b.set (kit.left, "Lev 5", b.t ("tomlevel"));
    const int squeeze = b.add ("compress", { { "Thresh", b.t ("press") }, { "Ratio", b.t ("ratio2") }, { "Attack", 12 }, { "Release", 30 } });
    b.wire (kit.left, "L", squeeze, "In L"); b.wire (kit.left, "R", squeeze, "In R");
    b.finishHeld (squeeze, "Out L", squeeze, "Out R", 0, 24);
    b.mono (0, 0);
}
constexpr const char* kDrumMachine = "tom:50-76 tomdecay:50-84 often:6-34 jump:30-80 tomlevel:60-92 ";

// a bass line that runs: slides, accents, the ladder, dirt
struct Line { int out; const char* socket; };
Line acidLine (Bench& b, int clock)
{
    static constexpr int notes[] = { 0, 0, 0, 0, 12, 12, -12, 3, 5, 7, 10, 1, -2, 15 };
    const int seq = b.add ("seqnote", {}), accents = b.add ("seqevent", {});
    const float base = b.t ("low");
    const int length = b.oneOf ({ 16, 16, 16, 12, 14 });
    for (int i = 0; i < 16; ++i)
    {
        b.set (seq, ("Step " + juce::String (i + 1)).toRawUTF8(), base + (float) (i == 0 ? 0 : notes[b.r.nextInt (14)]));
        b.set (seq, ("Trig " + juce::String (i + 1)).toRawUTF8(), i == 0 || b.chance ("busy") ? 1.0f : 0.0f);
        b.set (accents, ("Step " + juce::String (i + 1)).toRawUTF8(), b.chance ("accent") ? 1.0f : 0.0f);
        b.set (accents, ("Trig " + juce::String (i + 1)).toRawUTF8(), b.chance ("slide") ? 1.0f : 0.0f);
    }
    for (const int s : { seq, accents }) { b.set (s, "Length", (float) length - 1.0f); b.wire (clock, "1/16", s, "Clk"); b.wire (clock, "Sync", s, "Reset"); }
    b.set (accents, "Row 1", 1); b.set (accents, "Row 2", 1);
    const int slide = b.add ("glide", { { "Time", b.t ("glide") } });
    b.wire (seq, "Note", slide, "In"); b.wire (accents, "Row 2", slide, "On");
    const int osc = b.add ("oscb", { { "Wave", b.t ("square") > 60.0f ? 3.0f : 2.0f }, { "Shape", b.t ("shape") } });
    b.wire (slide, "Out", osc, "Pitch");
    const int env = b.add ("envd", { { "Decay", b.t ("fd") } }), hard = b.add ("envd", { { "Decay", b.t ("fd") - 10 } });
    b.wire (seq, "Trig", env, "Trig"); b.wire (accents, "Row 1", hard, "Trig");
    const int sum = b.add ("mix21a", { { "Lev 1", b.t ("env") }, { "Lev 2", b.t ("bite") } });
    b.wire (env, "Env", sum, "In 1"); b.wire (hard, "Env", sum, "In 2");
    const int flt = b.add ("fltclassic", { { "Freq", b.t ("cut") }, { "Res", b.t ("res") }, { "Pitch Mod", 127 }, { "Slope", 2 } });
    b.wire (osc, "Out", flt, "In"); b.wire (sum, "Out", flt, "Pitch Var");
    b.macro (5, flt, "Freq", 60); b.macro (7, flt, "Res", 40); b.macro (6, env, "Decay", 40);
    b.dial (1, flt, "Freq", 40);
    const int amp = b.add ("envahd", { { "Attack", 4 }, { "Hold", 36 }, { "Decay", b.t ("d") }, { "Keyboard", 0 } });
    b.wire (seq, "Trig", amp, "Trig"); b.wire (flt, "Out", amp, "In");
    const int dirt = b.add ("overdrive", { { "Amount", b.t ("drive") }, { "Kind", (float) b.r.nextInt (4) } });
    b.wire (amp, "Out", dirt, "In");
    return { dirt, "Out" };
}
constexpr const char* kAcid = "swing:0-40 low:40-46 busy:72 accent:30 slide:26 glide:30-46 square:0-100 shape:0-40 fd:44-66 env:50-80 bite:40-80 cut:36-58 res:70-112 d:40-56 drive:20-80 ";

void acid (Bench& b)
{
    const auto line = acidLine (b, beatClock (b));
    b.finishHeld (line.out, line.socket, line.out, line.socket, 0, 30);
    b.mono (0, 0);
}

// chance walks along a scale
void walk (Bench& b)
{
    const int clock = beatClock (b);
    const int divide = b.add ("clkdiv", { { "Divide", (float) (b.oneOf ({ 1, 2, 2, 3, 4 }) - 1) } }, 0);
    b.wire (clock, "1/16", divide, "Clk");
    const int maybe = b.add ("rndtrig", { { "Chance", b.t ("often") } });
    b.wire (divide, "Out", maybe, "Clk");
    b.macro (7, maybe, "Chance", 60);
    const bool loops = b.t ("loops") > 50.0f;
    const int chance = loops ? b.add ("rndpattern", { { "Pattern A", (float) b.r.nextInt (128) }, { "Pattern B", (float) b.r.nextInt (128) }, { "Step", b.t ("step") }, { "Loop", (float) (b.oneOf ({ 8, 16, 16, 12, 5, 7 }) - 1) } })
                             : b.add ("rndclka", { { "Step", b.t ("step") } });
    b.wire (divide, "Out", chance, "Clk");
    const int keys = b.add ("keyquant", { { "Range", b.t ("range") } });
    scale (b, keys, b.choose ("scale"));
    b.wire (chance, "Out", keys, "In");
    const int hold = b.add ("sh", {});
    b.wire (keys, "Out", hold, "In"); b.wire (maybe, "Out", hold, "Clk");
    const bool fm = b.t ("fm") > 50.0f;
    int osc;
    if (fm)
    {
        const int top = b.add ("oscpm", { { "Semi", (float) b.oneOf ({ 64, 76, 83, 88, 95 }) + 12.0f * std::round (b.t ("oct")) }, { "Cent", 64 + b.t ("beat") } });
        osc = b.add ("oscpm", { { "Semi", 64 + 12.0f * std::round (b.t ("oct")) }, { "PM", b.t ("index") } });
        const int bite = b.add ("envd", { { "Decay", b.t ("fd") } });
        b.wire (maybe, "Out", bite, "Trig"); b.wire (top, "Out", bite, "In"); b.wire (bite, "Out", osc, "Phase");
        b.wire (hold, "Out", top, "Pitch");
        b.macro (5, osc, "PM", 60);
    }
    else osc = b.add ("oscdual", { { "Semi", 64 + 12.0f * std::round (b.t ("oct")) }, { "Pulse", 90 }, { "Width", b.t ("shape") }, { "Saw", b.t ("saw") }, { "Sub", b.t ("sub") } });
    b.wire (hold, "Out", osc, "Pitch");
    const int env = b.add ("envd", { { "Decay", b.t ("fd") } });
    b.wire (maybe, "Out", env, "Trig");
    const int flt = b.add ("fltnord", { { "Freq", b.t ("cut") }, { "Pitch Mod", b.t ("env") }, { "Res", b.t ("res") }, { "Slope", 1 }, { "Gain", 1 } });
    b.wire (osc, "Out", flt, "In"); b.wire (env, "Env", flt, "Pitch Var");
    if (! fm) b.macro (5, flt, "Freq", 60);
    b.dial (1, flt, "Freq", 40);
    const int amp = b.add ("envahd", { { "Attack", b.t ("a") }, { "Hold", 20 }, { "Decay", b.t ("d") }, { "Keyboard", 0 } });
    b.wire (maybe, "Out", amp, "Trig"); b.wire (flt, "Out", amp, "In");
    b.macro (6, amp, "Decay", 50);
    const int drift = b.add ("lfoa", { { "Rate", 30 }, { "Voices", 1 } });
    const int pan = b.add ("pan", { { "Pan Mod", b.t ("pan") } });
    b.wire (amp, "Out", pan, "In"); b.wire (drift, "Out", pan, "Mod");
    b.finishHeld (pan, "L", pan, "R", 0, 50);
    b.mono (0, 0);
}
constexpr const char* kWalk = "swing:0-40 often:70-120 loops:0-100 step:40-127 range:30-80 scale:0-5 fm:0-100 oct:0 beat:0-8 index:30-80 fd:40-70 shape:0-70 saw:0-90 sub:20-90 cut:50-84 env:20-60 res:10-70 a:0-10 d:54-84 pan:20-90 ";

// weather: three slow oscillators, wind, a phaser moved by hand and by tides
void weather (Bench& b)
{
    const float base = 64.0f + 12.0f * std::round (b.t ("oct"));
    // (two tides that start with the key: the same key gives the same weather)
    const int key = b.add ("keyboard");
    const int tideA = b.add ("lfoshpa", { { "Rate", b.t ("tide") }, { "Range", 0 }, { "Shape", 40 }, { "Voices", 1 }, { "Phase", (float) b.r.nextInt (128) } });
    const int tideB = b.add ("lfoshpa", { { "Rate", b.t ("tide2") }, { "Range", 0 }, { "Shape", (float) (30 + b.r.nextInt (70)) }, { "Voices", 1 }, { "Phase", (float) b.r.nextInt (128) }, { "Wave", (float) b.r.nextInt (4) } });
    b.wire (key, "Gate", tideA, "Reset"); b.wire (key, "Gate", tideB, "Reset");
    const int mix = b.add ("mix41b", { { "Lev 1", 100 }, { "Lev 2", b.t ("two") }, { "Lev 3", b.t ("three") }, { "Lev 4", b.t ("wind") } });
    static const char* const ins[3] = { "In 1", "In 2", "In 3" };
    const float apart[3] = { 0.0f, b.t ("beat"), -b.t ("beat") }, up[3] = { 0.0f, (float) b.oneOf ({ 0, 7, 12, 5 }), (float) b.oneOf ({ -12, 0, 12, 19 }) };
    for (int i = 0; i < 3; ++i)
    {
        const int o = b.add ("oscshpb", { { "Semi", base + up[i] }, { "Cent", 64 + apart[i] }, { "Shape", b.t ("shape") }, { "Shp Mod", b.t ("morph") } }, b.oneOf ({ 1, 2, 4, 5, 7 }));
        b.wire (i == 1 ? tideB : tideA, "Out", o, "Shape");
        b.macro (7, o, "Shp Mod", 60);
        b.wire (o, "Out", mix, ins[i]);
    }
    const int wind = b.add ("oscnoise", { { "Semi", base + 12 }, { "Width", b.t ("gust") } });
    b.wire (wind, "Out", mix, "In 4");
    const float sway = b.t ("sway");
    const int flt = b.add ("fltnord", { { "Freq", juce::jmax (b.t ("cut"), std::round (34.0f + 0.5f * sway)) }, { "Res", b.t ("res") }, { "Pitch Mod", sway }, { "Keys", 2 }, { "Slope", 1 }, { "Gain", 1 } });       // (at low tide something still has to come through)
    b.wire (mix, "Out", flt, "In"); b.wire (tideB, "Out", flt, "Pitch Var");
    b.macro (5, flt, "Freq", 60);
    b.dial (1, flt, "Freq", 40);
    const int phase = b.add ("fltphase", { { "Freq", b.t ("phase") }, { "Pitch Mod", b.t ("drift") }, { "Feedback", b.t ("pfb") }, { "Notches", (float) b.r.nextInt (6) }, { "Spread", b.t ("pspread") } });
    b.wire (flt, "Out", phase, "In"); b.wire (tideA, "Out", phase, "Pitch Var");
    const int c = b.wide (phase, "Out", b.t ("chorus"));
    const int calm = b.add ("compress", { { "Thresh", 0 }, { "Ratio", 40 }, { "Attack", 40 }, { "Release", 70 }, { "Ref Lev", 24 } });       // (the tides may meet: no flood)
    b.wire (c, "L", calm, "In L"); b.wire (c, "R", calm, "In R");
    b.finishHeld (calm, "Out L", calm, "Out R", b.t ("dawn"), b.t ("dusk"));
    b.mono (2, b.t ("glide"), true);
}
constexpr const char* kWeather = "oct:-1-0 tide:20-80 tide2:20-90 two:70-105 three:50-105 wind:0-70 beat:3-14 shape:0-90 morph:20-110 gust:20-100 cut:46-80 res:10-80 sway:10-60 phase:40-90 drift:20-80 pfb:40-100 pspread:20-100 chorus:60-127 glide:60-100 dawn:60-96 dusk:80-104 ";

// bass, drums and a chord on the off-beat
void groove (Bench& b)
{
    const int clock = beatClock (b);
    const auto kit = drums (b, clock);
    const auto line = acidLine (b, clock);
    b.wire (line.out, line.socket, kit.left, "In 5");
    b.set (kit.left, "Lev 5", b.t ("line"));
    // three notes at once, struck now and then
    const int stab = b.add ("seqevent", {});
    static constexpr int stabs[5] = { 0b0100010001000100, 0b0000100000100000, 0b0100000001000100, 0b0001000001000000, 0b0100000000000000 };
    const int bits = stabs[b.r.nextInt (5)];
    for (int i = 0; i < 16; ++i) b.set (stab, ("Step " + juce::String (i + 1)).toRawUTF8(), (float) ((bits >> i) & 1));
    b.wire (clock, "1/16", stab, "Clk"); b.wire (clock, "Sync", stab, "Reset");
    const int chord = b.add ("mix41b", { { "Lev 4", 0 } });
    static constexpr int chords[4][3] = { { 0, 3, 7 }, { 0, 3, 10 }, { 0, 5, 10 }, { 0, 7, 14 } };
    const auto& notes = chords[b.r.nextInt (4)];
    static const char* const ins[3] = { "In 1", "In 2", "In 3" };
    const float key = std::fmod (b.t ("low"), 12.0f);
    juce::ignoreUnused (key);
    for (int i = 0; i < 3; ++i)
    {
        const int o = b.add ("oscd", { { "Semi", 64 + (float) notes[i] }, { "Cent", 62 + (float) i * 2 } }, b.oneOf ({ 2, 2, 3 }));
        b.wire (o, "Out", chord, ins[i]);
    }
    const int env = b.add ("envd", { { "Decay", b.t ("stab") } });
    b.wire (stab, "Row 1", env, "Trig");
    const int flt = b.add ("fltnord", { { "Freq", b.t ("scut") }, { "Pitch Mod", 50 }, { "Res", b.t ("sres") }, { "Slope", 0 }, { "Gain", 1 } });
    b.wire (chord, "Out", flt, "In"); b.wire (env, "Env", flt, "Pitch Var");
    const int amp = b.add ("envd", { { "Decay", b.t ("stab") + 6 } });
    b.wire (stab, "Row 1", amp, "Trig"); b.wire (flt, "Out", amp, "In");
    b.wire (amp, "Out", kit.left, "In 6");
    b.set (kit.left, "Lev 6", b.t ("chords"));
    b.finishHeld (kit.left, "L", kit.left, "R", 0, 24);
    b.mono (0, 0);
}
constexpr const char* kGroove = "line:84-100 stab:46-66 scut:56-80 sres:10-60 chords:70-92 ";

// a sine folded over and over
void folded (Bench& b)
{
    const float base = 64.0f + 12.0f * std::round (b.t ("oct"));
    const int lfo = b.add ("lfoa", { { "Rate", b.t ("rate") }, { "Voices", 0 } });
    const int o = b.add ("oscshpa", { { "Semi", base }, { "Wave", (float) b.oneOf ({ 0, 1, 2, 4 }) }, { "Shape", b.t ("shape") } });
    const int o2 = b.add ("oscc", { { "Semi", base + (float) b.oneOf ({ -12, 0, 7, 12 }) }, { "Cent", 64 + b.t ("beat") } }, 0);
    const int mix = b.add ("mix21a", { { "Lev 1", 100 }, { "Lev 2", b.t ("two") } });
    b.wire (o, "Out", mix, "In 1"); b.wire (o2, "Out", mix, "In 2");
    const int env = b.add ("envadsr", { { "Attack", b.t ("fa") }, { "Decay", b.t ("fd") }, { "Sustain", b.t ("fs") }, { "Release", 50 }, { "Reset", 0 } });
    const int sum = b.add ("mix21a", { { "Lev 1", b.t ("env") }, { "Lev 2", b.t ("sway") } });
    b.wire (env, "Env", sum, "In 1"); b.wire (lfo, "Out", sum, "In 2");
    const int fold = b.add ("wavewrap", { { "Amount", b.t ("fold") }, { "Mod", 100 } });
    b.wire (mix, "Out", fold, "In"); b.wire (sum, "Out", fold, "Mod");
    b.macro (5, fold, "Amount", 50); b.macro (7, sum, "Lev 2", 60); b.dial (1, fold, "Amount", 40);
    const int flt = b.add ("fltnord", { { "Freq", b.t ("cut") }, { "Res", b.t ("res") }, { "Keys", 2 }, { "Slope", 1 }, { "Gain", 1 } });
    b.wire (fold, "Out", flt, "In");
    const int amp = b.amplifier (flt, "Out", b.t ("a"), b.t ("d"), b.t ("s"), b.t ("r"));
    const int m = b.touched (amp, "Out");
    if (b.t ("chorus") > 10.0f) { const int c = b.wide (m, "Out", b.t ("chorus")); b.finish (c, "L", c, "R"); }
    else b.finish (m, "Out");
    if (b.t ("mono") > 50.0f) b.mono (1, b.t ("glide"));
}
constexpr const char* kFolded = "oct:0 rate:30-80 shape:0-90 beat:0-8 two:0-90 fa:0-20 fd:50-80 fs:0-70 env:30-90 sway:0-50 fold:10-60 cut:66-104 res:0-40 a:0-6 d:60-90 s:60-110 r:24-50 chorus:0-50 mono:0 glide:30-50 ";

// things to strike, each key another size
void struck (Bench& b)
{
    const int skin = b.add ("oscperc", { { "Semi", b.t ("size") }, { "Keys", 1 }, { "Decay", b.t ("ring") }, { "Click", b.t ("click") }, { "Punch", (float) b.r.nextInt (2) } });
    const int rim = b.add ("oscperc", { { "Semi", b.t ("size") + b.t ("apart") }, { "Cent", b.t ("odd") }, { "Keys", 1 }, { "Decay", b.t ("ring") - 12 }, { "Click", b.t ("click") } });
    const int metal = b.add ("metnoise", { { "Color", b.t ("hcolor") }, { "Freq", b.t ("hfreq") } });
    const int dust = b.add ("envd", { { "Decay", b.t ("fd") } });
    b.wire (metal, "Out", dust, "In");
    const int mix = b.add ("mix41b", { { "Lev 1", 105 }, { "Lev 2", b.t ("two") }, { "Lev 3", b.t ("dust") }, { "Lev 4", 0 } });
    b.wire (skin, "Out", mix, "In 1"); b.wire (rim, "Out", mix, "In 2"); b.wire (dust, "Out", mix, "In 3");
    b.macro (5, mix, "Lev 3", 60); b.macro (6, skin, "Decay", 40); b.macro (6, rim, "Decay", 40);
    const int comb = b.add ("fltcomb", { { "Freq", b.t ("tube") }, { "Keys", 4 }, { "Feedback", b.t ("tubefb") }, { "Kind", (float) b.r.nextInt (3) } });
    b.wire (mix, "Out", comb, "In");
    b.macro (7, comb, "Feedback", 40);
    const int amp = b.amplifier (comb, "Out", 0, b.t ("d"), 0, b.t ("r"));
    const int m = b.touched (amp, "Out", 70);
    b.finish (m, "Out");
}
constexpr const char* kStruck = "size:58-76 ring:50-100 click:30-120 apart:5-31 odd:50-78 hcolor:20-110 hfreq:40-110 fd:20-60 two:40-100 dust:0-90 tube:40-90 tubefb:40-100 d:70-96 r:60-90 ";

// up it goes, or down
void rocket (Bench& b)
{
    const int hiss = b.add ("noise", { { "Color", b.t ("hisscolor") } });
    const int o = b.add ("oscb", { { "Semi", b.t ("from") }, { "Wave", (float) b.oneOf ({ 2, 3, 4 }) }, { "Pitch Mod", b.t ("climb") }, { "Shape", 30 } });
    const int rise = b.add ("envahd", { { "Attack", b.t ("up") }, { "Hold", 40 }, { "Decay", b.t ("down") }, { "Shape", (float) b.r.nextInt (4) } });
    const int shake = b.add ("lfoa", { { "Rate", b.t ("rate") }, { "Rate Mod", b.t ("faster") }, { "Wave", (float) b.r.nextInt (6) }, { "Range", 1 } });
    b.wire (rise, "Env", shake, "Rate Var");
    const int sum = b.add ("mix21a", { { "Lev 1", 110 }, { "Lev 2", b.t ("shake") } });
    b.wire (rise, "Env", sum, "In 1"); b.wire (shake, "Out", sum, "In 2");
    b.macro (7, sum, "Lev 2", 60);
    b.wire (sum, "Out", o, "Pitch Var");
    const int mix = b.add ("mix21a", { { "Lev 1", b.t ("hiss") }, { "Lev 2", b.t ("tone") } });
    b.wire (hiss, "Out", mix, "In 1"); b.wire (o, "Out", mix, "In 2");
    const int flt = b.add ("fltnord", { { "Freq", b.t ("cut") }, { "Pitch Mod", b.t ("env") }, { "Res", b.t ("res") }, { "Kind", (float) b.oneOf ({ 0, 1, 1, 2 }) }, { "Slope", 1 }, { "Gain", 1 } });
    b.wire (mix, "Out", flt, "In"); b.wire (sum, "Out", flt, "Pitch Var");
    b.macro (5, flt, "Freq", 60);
    const int phase = b.add ("fltphase", { { "Freq", b.t ("phase") }, { "Pitch Mod", 60 }, { "Feedback", b.t ("pfb") } });
    b.wire (flt, "Out", phase, "In"); b.wire (rise, "Env", phase, "Pitch Var");
    const int amp = b.add ("envadsr", { { "Attack", b.t ("a") }, { "Decay", 90 }, { "Sustain", 120 }, { "Release", b.t ("r") } });
    b.macro (6, amp, "Release", 50);
    const int calm = b.add ("compress", { { "Thresh", 0 }, { "Ratio", 20 }, { "Attack", 30 }, { "Release", 60 }, { "Ref Lev", 24 } });       // (from far away and right overhead)
    b.wire (phase, "Out", calm, "In L"); b.wire (calm, "Out L", amp, "In");
    const int c = b.wide (amp, "Out", 100);
    b.finish (c, "L", c, "R");
}
constexpr const char* kRocket = "hisscolor:0-60 from:40-70 climb:30-90 up:60-108 down:60-100 rate:50-90 faster:0-70 shake:0-70 hiss:50-110 tone:40-105 cut:30-70 env:40-90 res:20-90 phase:30-90 pfb:40-110 a:10-60 r:70-100 ";

//==============================================================================
struct Way { void (*build) (Bench&); const char* room; };
const Way kWays[] = {
    { analog, kAnalog }, { bigSaw, kBigSaw }, { operators, kOperators }, { plucked, kPlucked }, { speaking, kSpeaking }, { ringing, kRinging }, { drawbars, kDrawbars },
    { drumMachine, kDrumMachine }, { acid, kAcid }, { walk, kWalk }, { weather, kWeather }, { groove, kGroove }, { folded, kFolded }, { struck, kStruck }, { rocket, kRocket }
};
enum { Analog, BigSaw, Operators, Plucked, Speaking, Ringing, Drawbars, DrumMachine, AcidWay, Walk, Weather, GrooveWay, Folded, Struck, Rocket, kWaysCount };

// a kind of sound: how it may be built, and what is typical of it
struct Typical { int kind, way; const char* taste; };
const Typical kTypical[] = {
    { Bass, Analog,    "oct:-1 mono:100 glide:0-46 cut:36-60 env:24-64 res:8-56 fd:36-60 fs:0-30 sub:84-112 hiss:0-10 a:0-4 d:50-74 s:40-110 r:10-24 chorus:0-20 room:0-16 drive:0-56" },
    { Bass, Folded,    "oct:-1 mono:100 cut:56-84 fold:10-44 a:0-3 s:50-110 r:10-24 room:0-14 chorus:0-10" },
    { Bass, Operators, "oct:-1 mono:100 ratio:0-3 ratio2:0-4 index:40-76 index2:30-70 fd:36-62 d:60-80 s:30-100 r:12-24 chorus:0-10 room:0-14 inharmonic:0" },
    { Acid, AcidWay,   "echo:0-46 room:0-24" },
    { Lead, Analog,    "mono:100 glide:24-54 cut:58-90 res:20-80 env:14-50 spread:50 s:80-115 r:24-46 drive:0-60 echo:20-46 room:14-34 a:0-14" },
    { Lead, BigSaw,    "beat:10-26 cut:74-98 a:0-10 s:100-120 r:40-60 echo:18-42 room:18-38" },
    { Lead, Folded,    "mono:100 glide:30-54 fold:20-60 cut:78-104 echo:18-44 room:14-32" },
    { Lead, Operators, "mono:100 ratio:0-4 index:40-80 fs:40-90 s:90-120 a:0-16 echo:16-40 room:14-30 inharmonic:0" },
    { Pad, Analog,     "a:66-94 d:80-104 s:84-118 r:78-98 fa:60-98 fd:80-104 fs:40-100 fr:76-96 cut:44-72 env:8-40 res:4-40 pwm:20-70 rate:24-54 chorus:70-127 room:36-66 tail:70-110 echo:0-34 hall:2-3 drive:0-10" },
    { Pad, BigSaw,     "a:60-88 s:90-118 r:74-94 fa:60-96 fd:80-100 cut:52-76 env:16-50 res:0-34 sway:10-60 room:36-64 tail:70-110 hall:2-3 beat:8-22" },
    { Pad, Speaking,   "a:60-86 room:36-60 tail:70-100 hall:2-3 rate:14-46" },
    { Pad, Operators,  "a:60-84 d:90-110 s:80-110 r:74-94 fa:50-90 fs:40-90 index:16-56 index2:12-50 chorus:70-120 room:36-60 tail:70-110 inharmonic:0-1 hall:2-3" },
    { Strings, Analog, "wave:2 wave2:2 shape:0 beat:4-10 sub:0-40 hiss:0-24 a:50-78 s:96-118 r:64-82 cut:66-84 env:4-24 res:0-16 pwm:0 chorus:96-127 detune:20-50 room:30-52 drive:0 band:0 spread:30" },
    { Strings, BigSaw, "beat:6-16 a:52-76 s:100-118 r:64-80 cut:70-88 env:10-30 res:0-12 sway:0-20 room:30-54" },
    { Brass, Analog,   "wave:2-3 wave2:2 beat:2-6 sub:0-40 fa:22-46 fd:60-80 fs:50-90 cut:40-56 env:40-68 res:0-26 a:8-28 s:96-118 r:24-42 track:3-4 chorus:0-50 room:18-40 drive:0-24 band:0" },
    { Keys, Operators, "ratio:0-8 index:30-66 index2:24-70 fd:56-84 fs:0-20 d:84-104 s:0-20 r:44-60 chorus:20-80 room:16-36 inharmonic:0-1" },
    { Keys, Analog,    "a:0-2 d:76-94 s:0-40 r:40-56 cut:50-74 env:16-44 fd:64-88 fs:0-30 chorus:30-90 room:16-36 drive:0-26" },
    { Pluck, Analog,   "a:0 d:46-66 s:0-8 r:44-60 cut:40-62 env:44-86 fd:34-56 fs:0 res:10-66 echo:24-50 room:22-44 hiss:0-20" },
    { Pluck, Plucked,  "" },
    { Pluck, Operators, "d:52-72 s:0 r:46-62 fd:34-58 fs:0 index:40-84 echo:20-46 room:20-42" },
    { Bell, Operators, "ratio:3-8 ratio2:4-8 inharmonic:0-24 index:26-60 index2:20-56 fd:76-100 fs:0 d:94-112 s:0 r:80-98 room:28-54 chorus:10-60" },
    { Bell, Ringing,   "ring:90-127 a:0 d:86-104 s:0 r:80-98 shift:0-20 fall:0-10 room:26-54 cut:76-104" },
    { Organ, Drawbars, "" },
    { Voice, Speaking, "breath:10-60" },
    { Drone, Weather,  "" },
    { Texture, Weather, "wind:50-105 gust:40-120 echo:20-50 room:40-70" },
    { Texture, Walk,   "often:20-70 d:80-104 a:20-60 echo:36-60 room:44-70 tail:80-112 hall:2-3" },
    { Texture, Ringing, "a:50-80 d:90-110 s:50-90 r:84-104 shift:10-70 echo:30-54 room:40-66 hall:2-3" },
    { DrumKit, DrumMachine, "room:0-20 echo:0" },
    { Percussive, Struck, "" },
    { Percussive, Ringing, "a:0 d:44-66 s:0 r:40-60 fd:30-54 fall:30-110 echo:0-30" },
    { Sequence, Walk,  "loops:100 often:90-127 echo:24-50 room:18-40" },
    { Sequence, AcidWay, "low:52-60 res:20-70 drive:0-40 cut:50-72 echo:24-50 room:16-36" },
    { Groove, GrooveWay, "room:0-22 echo:0-16 cut:36-52 res:40-96" },
    { SpaceFx, Rocket, "echo:30-60 room:36-66 hall:2-3 tail:70-110" },
    { SpaceFx, Weather, "sway:50-110 drift:60-120 wind:40-100 room:44-70 echo:20-50" },
    { Experimental, Ringing,  "shift:20-90 fall:20-90 apart:-12-31 echo:10-50 s:20-90" },
    { Experimental, Folded,   "fold:40-110 sway:30-90 rate:60-110 env:50-110 echo:0-44 mono:0-100" },
    { Experimental, Speaking, "rate:60-104 talk:70-127 size:30-100 res:70-110 a:0-30 mono:0-100" },
    { Experimental, Walk,     "often:90-127 step:110-127 range:70-127 fm:100 index:50-110 beat:0-30 echo:20-50" },
};

const char* const kKindNames[kKinds] = { "Anything", "Bass", "Acid", "Lead", "Pad", "Strings", "Brass", "Keys", "Pluck", "Bell", "Organ", "Voice", "Drone", "Texture", "Drum Kit", "Percussion", "Sequence", "Groove", "Space FX", "Experimental" };

MadeSound make (int kind, int typical, const char* extra, juce::uint32 seed, const juce::String& name)
{
    Bench b;
    b.r.setSeed ((juce::int64) seed * 7919 + 17);
    const auto& t = kTypical[typical];
    b.taste.season (kRoom);
    if (t.way == GrooveWay || t.way == DrumMachine) b.taste.season (kDrums);
    if (t.way == GrooveWay) b.taste.season (kAcid);
    b.taste.season (kWays[t.way].room);
    b.taste.season (t.taste);
    if (extra != nullptr) b.taste.season (extra);
    kWays[t.way].build (b);
    MadeSound s;
    juce::Random chance ((juce::int64) seed + 99);
    s.patch = b.patch (chance);
    s.name = name;
    s.kind = kind;
    // which instrument it is: its modules and cables, as a number
    juce::String shape;
    for (const auto& i : b.items) shape << i.spec->type << ",";
    for (const auto& w : b.wires) shape << w.from << "." << w.out << ">" << w.to << "." << w.in << ",";
    for (const auto& d : b.turns) shape << d.dial << ">" << d.item << "." << d.knob << ",";
    shape << (int) b.voice.size();
    s.build = shape.hashCode() & 0x7fffffff;
    return s;
}

// a new one is called after its kind, with four digits: "Pad 4821" (the shelf's have two)
juce::String christen (int kind, juce::Random& r)
{
    const int a = r.nextInt (100), b = r.nextInt (100);         // (two draws, always: what a seed gives hangs on it)
    return juce::String (kKindNames[juce::jlimit (0, (int) kKinds - 1, kind)]) + " " + juce::String (a * 100 + b).paddedLeft ('0', 4);
}

//==============================================================================
// The shelf
//==============================================================================
struct Finished { int kind, way; juce::uint32 seed; const char* taste; };
#include "NordicShelf.inc"

int typicalOf (int kind, int way)
{
    int some = -1;
    for (int i = 0; i < (int) std::size (kTypical); ++i)
    {
        if (kTypical[i].kind == kind && kTypical[i].way == way) return i;
        if (kTypical[i].way == way) some = i;
    }
    return juce::jmax (0, some);
}

//==============================================================================
// how loud it is, and its level put right
//==============================================================================
struct Loudness { int knob; float out; bool pad; };             // the two amplifiers, Audio Out, 6 dB more on the way to the effects
#include "NordicShelfLevels.inc"

bool loudnessFrom (float loudest, float peak, int kind, Loudness& l)
{
    if (! std::isfinite (peak) || ! std::isfinite (loudest) || peak < 0.004f) return false;
    const bool firm = kind == Bass || kind == Acid || kind == DrumKit || kind == Groove || kind == Lead || kind == Sequence;
    const float gain = juce::jmin ((firm ? 0.16f : 0.115f) / juce::jmax (1.0e-6f, std::sqrt (loudest)), 0.75f / peak);
    if (gain > 16.0f) return false;
    // the two amplifiers before the way out take what they can (a quarter to four times), Audio Out the rest
    l.knob = 0;
    const float amp = juce::jlimit (0.25f, 4.0f, gain);
    for (int k = 0; k < 128; ++k) if (std::abs (std::log (juce::jmax (0.01f, Level::ampGain ((float) k)) / amp)) < std::abs (std::log (juce::jmax (0.01f, Level::ampGain ((float) l.knob)) / amp))) l.knob = k;
    l.out = gain / juce::jmax (0.01f, Level::ampGain ((float) l.knob));
    l.pad = l.out > 2.0f;                                        // (and the way to the effects, twice as loud, where that is not enough)
    l.out = juce::jlimit (0.1f, 2.0f, l.pad ? 0.5f * l.out : l.out);
    return true;
}

void setLevel (MadeSound& s, const Loudness& level)
{
    const auto [knob, out, pad] = level;
    std::vector<int> amps, sends;
    int outId = -1;
    for (auto* e : s.patch->getChildByName ("Modules")->getChildIterator())
    {
        const auto type = e->getStringAttribute ("type");
        const bool isAmp = type == "plugin.nordic.levamp", isOut = type == "io.audioOut";
        if (pad && type == "plugin.nordic.out2")
            if (auto* to = e->getChildByAttribute ("id", "p0"); to != nullptr && to->getStringAttribute ("value").startsWith ("FX"))
            {
                sends.push_back (e->getIntAttribute ("id"));
                if (auto* p = e->getChildByAttribute ("id", "p2")) p->setAttribute ("value", "+6 dB");
            }
        if (isOut) outId = e->getIntAttribute ("id");
        if (! isAmp && ! isOut) continue;
        if (isAmp) { auto* first = e->getChildByAttribute ("id", "p0"); if (first == nullptr || first->getDoubleAttribute ("value") != 64.0) continue; }     // (another one, inside the sound)
        if (isAmp) amps.push_back (e->getIntAttribute ("id"));
        if (auto* p = e->getChildByAttribute ("id", isAmp ? "p0" : "level")) p->setAttribute ("value", isAmp ? (double) knob : (double) out);
    }
    // ... in all eight variations
    for (auto* e : s.patch->getChildByName ("Modules")->getChildIterator())
        if (auto* state = e->getChildByName ("CustomState"); state != nullptr && e->getStringAttribute ("type") == "plugin.nordic.variations")
            if (auto x = juce::parseXML (state->getAllSubText()))
            {
                juce::XmlElement again ("Variations");
                again.setAttribute ("now", x->getIntAttribute ("now"));
                for (auto* v : x->getChildWithTagNameIterator ("V"))
                {
                    auto sound = Sound::read (*v);
                    for (const int id : amps) if (auto it = sound.parts.find (id); it != sound.parts.end() && ! it->second.v.empty()) it->second.v[0] = (float) knob;
                    for (const int id : sends) if (auto it = sound.parts.find (id); it != sound.parts.end() && it->second.v.size() > 2) it->second.v[2] = 1.0f;
                    if (auto it = sound.parts.find (outId); it != sound.parts.end() && ! it->second.v.empty()) it->second.v[0] = out;
                    auto* e2 = again.createNewChildElement ("V");
                    e2->setAttribute ("n", v->getIntAttribute ("n"));
                    sound.write (*e2);
                }
                state->deleteAllChildElements();
                state->addTextElement (again.toString (juce::XmlElement::TextFormat().singleLine().withoutHeader()));
            }
}

// one go at a new sound (a seed has several: the ones that say nothing are thrown away)
MadeSound attempt (int kind, juce::uint32 seed, int go)
{
    juce::Random r ((juce::int64) seed * 104729 + 5);
    if (kind <= Anything || kind >= kKinds) kind = 1 + r.nextInt (kKinds - 1);
    std::vector<int> ways;
    for (int i = 0; i < (int) std::size (kTypical); ++i) if (kTypical[i].kind == kind) ways.push_back (i);
    int way = 0;
    juce::String name;
    for (int i = 0; i <= go; ++i) { way = ways[(size_t) r.nextInt ((int) ways.size())]; name = christen (kind, r); }
    return make (kind, way, nullptr, seed + (juce::uint32) go * 1009u, name);
}
constexpr int kGoes = 6;
} // namespace

//==============================================================================
// Played once, out of hearing
//==============================================================================
struct Audition::Player { AquanodeModularAudioProcessor p; float loudest { 0 }, peak { 0 }; };
Audition::Audition (int kind, juce::uint32 seed) : kindWanted (kind), seedWanted (seed) { next(); }
Audition::Audition (MadeSound s) : sound (std::move (s)), go (kGoes - 1) { next(); }
Audition::~Audition() = default;

// (message thread)
void Audition::next()
{
    if (seedWanted != 0) sound = attempt (kindWanted, seedWanted, go);
    player.reset();
    if (sound.patch == nullptr) return;
    player = std::make_unique<Player>();
    player->p.nestingLevel = 1;                                  // (it leaves the app's own things alone)
    const auto text = sound.patch->toString();
    juce::MemoryInputStream in (text.toRawUTF8(), text.getNumBytesAsUTF8(), false);
    player->p.importPatchFromStream (in, sound.name);
    player->p.setPlayConfigDetails (0, 2, kRate, kBlock);
    player->p.prepareToPlay (kRate, kBlock);
}

// (any thread)
void Audition::listen (const std::atomic<bool>* stop)
{
    if (player == nullptr) return;
    const int kind = sound.kind;
    const bool low = kind == Bass || kind == Acid, slow = kind == Pad || kind == Strings || kind == SpaceFx, slowest = kind == Drone || kind == Texture;
    const int length = (int) (kRate * (slowest ? 5.0 : slow ? 3.0 : 1.8)) / kBlock;
    juce::AudioBuffer<float> b (2, kBlock);
    juce::MidiBuffer m;
    float sum = 0.0f;
    for (int i = 0; i < length && (stop == nullptr || ! stop->load()); ++i)
    {
        b.clear();
        m.clear();
        if (i == 4) m.addEvent (juce::MidiMessage::noteOn (1, low ? 48 : 60, 0.8f), 0);
        player->p.processBlock (b, m);
        const float l = b.getRMSLevel (0, 0, kBlock), r = b.getRMSLevel (1, 0, kBlock), now = juce::jmax (l * l, r * r);
        player->peak = juce::jmax (player->peak, b.getMagnitude (0, kBlock));
        sum += (now - sum) * 0.04f;                              // (over an eighth of a second)
        player->loudest = juce::jmax (player->loudest, sum);
    }
}

// (message thread)
bool Audition::done()
{
    Loudness l {};
    const bool heard = player != nullptr && loudnessFrom (player->loudest, player->peak, sound.kind, l);
    player.reset();
    if (heard) { setLevel (sound, l); gain = Level::ampGain ((float) l.knob) * l.out * (l.pad ? 2.0f : 1.0f); level = juce::String (l.knob) + ", " + juce::String (l.out, 3) + "f, " + (l.pad ? "true" : "false"); return true; }
    if (++go >= kGoes) return true;                              // (it is what it is)
    next();
    return false;
}

const juce::StringArray& presetKinds() { static const juce::StringArray k (kKindNames, kKinds); return k; }
juce::StringArray presetProblems() { return problems(); }

static std::vector<std::function<std::vector<Bank>()>>& bankMakers() { static std::vector<std::function<std::vector<Bank>()>> m; return m; }
bool registerBanks (std::function<std::vector<Bank>()> make) { bankMakers().push_back (std::move (make)); return true; }
const std::vector<Bank>& presetBanks()
{
    static const auto all = []
    {
        std::vector<Bank> b;
        b.push_back ({ "Nordic Shelf", {} });
        for (const auto& e : presetShelf()) b.back().sounds.push_back ({ presetKinds()[e.kind], e.name, nullptr });
        for (const auto& make : bankMakers()) for (auto& more : make()) b.push_back (std::move (more));
        return b;
    }();
    return all;
}

void Audition::forget() { player.reset(); }

void Kitchen::cook (std::shared_ptr<Audition> a, std::weak_ptr<int> alive, std::function<void (Audition&)> ready)
{
    pool.addJob ([this, a, alive, ready]
    {
        a->listen (&stop);
        juce::MessageManager::callAsync ([a, alive, ready]
        {
            if (alive.expired()) { a->forget(); return; }
            if (a->done()) ready (*a);
            else juce::SharedResourcePointer<Kitchen>()->cook (a, alive, ready);
        });
    });
}

MadeSound makeSound (int kind, juce::uint32 seed)
{
    Audition a (kind, juce::jmax ((juce::uint32) 1, seed));
    do a.listen(); while (! a.done());
    return std::move (a.sound);
}

MadeSound sketchSound (int kind, juce::uint32 seed) { return attempt (kind, juce::jmax ((juce::uint32) 1, seed), 0); }

const std::vector<ShelfEntry>& presetShelf()
{
    // "Bass 01", "Bass 02" ... "Drone 01"
    static const auto all = []
    {
        std::vector<ShelfEntry> v;
        int count[kKinds] {};
        for (const auto& f : kShelf) v.push_back ({ juce::String (kKindNames[f.kind]) + " " + juce::String (++count[f.kind]).paddedLeft ('0', 2), f.kind });
        return v;
    }();
    return all;
}

MadeSound shelfSound (int index, bool levelled)
{
    index = juce::jlimit (0, (int) std::size (kShelf) - 1, index);
    const auto& f = kShelf[index];
    auto s = make (f.kind, typicalOf (f.kind, f.way), f.taste, f.seed, presetShelf()[(size_t) index].name);
    if (levelled && index < (int) std::size (kShelfLevels)) setLevel (s, kShelfLevels[index]);
    return s;
}
} // namespace nordic
