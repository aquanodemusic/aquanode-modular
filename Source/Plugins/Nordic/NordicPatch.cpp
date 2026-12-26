#include "NordicPatch.h"
#include "NordicSpecs.h"
#include "NordicDsp.h"
#include "NordicSound.h"

#include <cstring>
#include <functional>
#include <map>
#include <tuple>

namespace nordic
{
namespace
{
//==============================================================================
// The file: a line of text, then sections of bits, one after the other
//==============================================================================
struct Bits
{
    const juce::uint8* d;
    int size, at { 0 };
    bool ok { true };
    Bits (const juce::uint8* data, int bytes) : d (data), size (bytes * 8) {}
    int get (int n)
    {
        if (at + n > size) { ok = false; at = size; return 0; }
        int v = 0;
        for (; n > 0; --n, ++at) v = (v << 1) | ((d[at >> 3] >> (7 - (at & 7))) & 1);
        return v;
    }
    int left() const { return size - at; }
};

struct Module { int type { 0 }, index { 0 }, x { 0 }, y { 0 }; std::vector<int> modes, knobs; juce::String name; };
struct Cable { int from, fromJack; bool fromOut; int to, toJack; };
struct Morph { int area, module, knob, group, range; };

struct File
{
    std::vector<Module> modules[2];         // 0: the effects' area, 1: the voices'
    std::vector<Cable> cables[2];
    std::vector<Morph> morphs;
    int dial[8] {}, dialMode[8] { 1, 1, 1, 1, 1, 1, 1, 1 };
    int level { 100 }, glide { 0 }, glideTime { 0 }, octave { 2 };
    int vibrato { 0 }, vibratoCents { 50 }, vibratoRate { 64 };
    bool arpeggiator { false };
    int variation { 0 }, voices { 1 };
    enum Mode { Poly, Mono, Legato } mode { Poly };
    Module* find (int area, int index) { for (auto& m : modules[area & 1]) if (m.index == index) return &m; return nullptr; }
};

const Spec* specForType (int type)
{
    for (const auto& s : specs()) if (s.type == type) return &s;
    return nullptr;
}

unsigned crc16 (const juce::uint8* p, int n)
{
    unsigned c = 0;
    for (int i = 0; i < n; ++i)
    {
        c ^= (unsigned) p[i] << 8;
        for (int k = 0; k < 8; ++k) c = (c & 0x8000u) != 0 ? ((c << 1) ^ 0x1021u) & 0xffffu : (c << 1) & 0xffffu;
    }
    return c;
}

// variation: 0 .. 7, or -1: the one that was shown when it was saved
bool read (const juce::MemoryBlock& mb, File& f, juce::String& problem, int variation = -1)
{
    const auto* all = static_cast<const juce::uint8*> (mb.getData());
    const int total = (int) mb.getSize();
    int start = 0;
    while (start < total && all[start] != 0) ++start;
    const auto header = juce::String::fromUTF8 (reinterpret_cast<const char*> (all), start);
    if (header.contains ("Type=Performance")) { problem = "it is a performance of four patches; open the patches one by one"; return false; }
    ++start;
    if (total - start < 6) { problem = "the file ends too early"; return false; }
    const auto* body = all + start;
    const bool early = body[0] < 16;         // (the first versions' power buttons said 0 for on)
    const int size = total - start - 2;
    if (crc16 (body, size) != (((unsigned) body[size] << 8) | body[size + 1])) { problem = "it is damaged (its checksum does not fit)"; return false; }

    // two passes: the knobs' sections name modules that must be known
    struct Section { int type, at, length; };
    std::vector<Section> sections;
    for (int p = 2; p + 3 <= size;)
    {
        const int length = (body[p + 1] << 8) | body[p + 2];
        if (p + 3 + length > size) { problem = "a part of it is longer than the file"; return false; }
        sections.push_back ({ body[p], p + 3, length });
        p += 3 + length;
    }
    for (const auto& s : sections)
        if (s.type == 0x21)              // the patch: how many voices, how they are played, the variation shown
        {
            Bits b (body + s.at, s.length);
            b.at = 61; f.voices = b.get (5);
            b.at = 90; const int m = b.get (2); f.mode = m == 1 ? File::Mono : m == 2 ? File::Legato : File::Poly;
            f.variation = juce::jlimit (0, 7, b.get (8));
            if (variation >= 0) f.variation = variation;
        }
        else if (s.type == 0x4a)         // the modules of an area
        {
            Bits b (body + s.at, s.length);
            const int area = b.get (2) & 1, n = b.get (8);
            for (int i = 0; i < n && b.ok; ++i)
            {
                Module m;
                m.type = b.get (8); m.index = b.get (8); m.x = b.get (7); m.y = b.get (7);
                b.get (8); b.get (1); b.get (1); b.get (6);
                const int modes = b.get (4);
                for (int k = 0; k < modes; ++k) m.modes.push_back (b.get (6));
                if (b.ok && f.find (area, m.index) == nullptr) f.modules[area].push_back (std::move (m));      // (twice the same number: a damaged file)
            }
        }
    for (const auto& s : sections)
    {
        Bits b (body + s.at, s.length);
        if (s.type == 0x52)              // the cables
        {
            const int area = b.get (2) & 1;
            b.get (12);
            const int n = b.get (10);
            for (int i = 0; i < n && b.ok; ++i)
            {
                Cable c {};
                b.get (3); c.from = b.get (8); c.fromJack = b.get (6); c.fromOut = b.get (1) != 0; c.to = b.get (8); c.toJack = b.get (6);
                if (b.ok) f.cables[area].push_back (c);
            }
        }
        else if (s.type == 0x4d)         // the knobs of an area (0, 1), or the patch's own (2), in every variation
        {
            const int area = b.get (2), n = b.get (8), variations = b.get (8);
            for (int i = 0; i < n && b.ok; ++i)
            {
                const int index = b.get (8), knobs = b.get (7);
                auto* m = area < 2 ? f.find (area, index) : nullptr;
                for (int v = 0; v < variations && b.ok; ++v)
                {
                    const int which = b.get (8);
                    std::vector<int> k;
                    for (int j = 0; j < knobs; ++j) k.push_back (b.get (7));
                    if (which != f.variation) continue;
                    if (m != nullptr) m->knobs = k;
                    if (area != 2) continue;
                    if (index == 1 && knobs >= 16) for (int j = 0; j < 8; ++j) { f.dial[j] = k[(size_t) j]; f.dialMode[j] = k[(size_t) j + 8]; }
                    if (index == 2 && knobs >= 2) f.level = (k[1] != 0) != early ? k[0] : 0;
                    if (index == 7 && knobs >= 1) f.octave = k[0];
                    if (index == 3 && knobs >= 2) { f.glide = k[0]; f.glideTime = k[1]; }
                    if (index == 5 && knobs >= 3) { f.vibrato = juce::jlimit (0, 2, k[0]); f.vibratoCents = k[1]; f.vibratoRate = k[2]; }
                    if (index == 6 && knobs >= 1) f.arpeggiator = k[0] != 0;
                }
            }
        }
        else if (s.type == 0x5a)         // names
        {
            const int area = b.get (2) & 1;
            b.get (6);
            const int n = b.get (8);
            for (int i = 0; i < n && b.ok; ++i)
            {
                const int index = b.get (8);
                juce::String name;
                for (int k = 0; k < 16; ++k) { const int c = b.get (8); if (c == 0) break; name += (juce::juce_wchar) c; }
                if (auto* m = f.find (area, index)) m->name = name;
            }
        }
        else if (s.type == 0x65)         // the morphs
        {
            const int variations = b.get (8);
            b.get (24);
            for (int v = 0; v < variations && b.ok; ++v)
            {
                const int which = b.get (4);
                b.get (28); b.get (28);
                const int n = b.get (8);
                for (int i = 0; i < n && b.ok; ++i)
                {
                    Morph m {};
                    m.area = b.get (2); m.module = b.get (8); m.knob = b.get (7); m.group = b.get (4); m.range = b.get (8);
                    if (m.range > 127) m.range -= 256;
                    if (b.ok && which == f.variation && m.area < 2 && m.group < 8) f.morphs.push_back (m);
                }
                if (b.left() >= 4) b.get (4);
            }
        }
    }
    for (auto& area : f.modules)
        for (auto& m : area)
        {
            if (m.type == 4 && m.knobs.size() == 2) m.knobs = { m.knobs[0], early ? 0 : 1, m.knobs[1] };       // (the earliest way out had no switch)
            if (early && m.type == 9 && m.knobs.size() > 3)       // (the first Oscillator C: always in semitones, its waves in another order)
            {
                m.knobs[3] = 0;
                if (! m.modes.empty()) m.modes[0] = m.modes[0] == 2 ? 3 : m.modes[0] == 5 ? 2 : m.modes[0];
            }
            const auto* s = early ? specForType (m.type) : nullptr;
            if (s == nullptr || s->group == Group::Mixer || (s->group == Group::Level && m.type != 189) || s->group == Group::Note) continue;
            for (size_t i = 0; i < s->knobs.size() && i < m.knobs.size(); ++i)
                if (s->knobs[i].choices != nullptr && std::strcmp (s->knobs[i].label, "On") == 0) m.knobs[i] = m.knobs[i] == 0 ? 1 : 0;
        }
    if (f.modules[0].empty() && f.modules[1].empty()) { problem = "there are no modules in it"; return false; }
    return true;
}

} // namespace

//==============================================================================
// about how high a card is (ModuleCard.cpp's layout, from the outside)
int cardHeightOf (const Spec& s)
{
    const int left = (int) s.ins.size() + (s.group == Group::Osc || s.type == 1 || s.type == 199 || s.type == 156 ? 1 : 0);
    int h = juce::jmax (68, 26 + 30 * juce::jmax (left, (int) s.outs.size()));
    std::map<int, bool> rows;               // whether there is a knob in it
    int last = -1;
    for (const auto& k : s.knobs) if (! k.hidden) { rows[k.row] = rows[k.row] || k.choices == nullptr; last = juce::jmax (last, k.row); }
    if (s.modes != nullptr) rows[s.group == Group::Lfo ? 0 : s.modeLabel != nullptr ? last + 1 : 1];
    for (const auto& [row, knob] : rows) { juce::ignoreUnused (row); h += knob ? 84 : 50; }
    if (s.screen != Screen::None) h += s.screen == Screen::Steps ? 142 : 84;
    return h + 8;
}


std::vector<Lane> sendsTo (int type, int choice)
{
    if (type == 4 && choice >= 2) return { { 2 * (choice - 2), 1 }, { 2 * (choice - 2) + 1, 2 } };
    if (type == 3 && choice >= 1) { const int first = choice == 1 ? 0 : 4; return { { first, 1 }, { first + 1, 2 }, { first + 2, 3 }, { first + 3, 4 } }; }
    return {};
}
std::vector<Lane> hearsFrom (int type, int choice)
{
    if (type == 127 || (type == 170 && choice >= 2)) return { { 2 * choice, 0 }, { 2 * choice + 1, 1 } };
    if (type == 171 && choice >= 1) return { { 4, 0 }, { 5, 1 }, { 6, 2 }, { 7, 3 } };
    return {};
}

//==============================================================================
bool isPatchFile (const juce::MemoryBlock& mb)
{
    // (a text header that ends with a zero: "Version=... File Format n", then its Type)
    const auto* text = static_cast<const char*> (mb.getData());
    size_t length = 0;
    while (length < juce::jmin (mb.getSize(), (size_t) 256) && text[length] != 0) ++length;
    const auto header = juce::String::fromUTF8 (text, (int) length);
    return length < mb.getSize() && header.startsWith ("Version=") && header.contains (" File Format ") && header.contains ("Type=");
}

juce::StringArray& lastReport()
{
    static juce::StringArray r;
    return r;
}

std::unique_ptr<juce::XmlElement> toAquanodePatch (const juce::MemoryBlock& mb, juce::StringArray& report, juce::String& problem)
{
    File f;
    if (! isPatchFile (mb)) { problem = "it is not a patch"; return nullptr; }
    if (! read (mb, f, problem)) return nullptr;

    auto root = std::make_unique<juce::XmlElement> ("AquanodePatch");
    root->setAttribute ("version", 1);
    root->setAttribute ("bpm", 120.0);
    auto* modules = root->createNewChildElement ("Modules");
    auto* cables = root->createNewChildElement ("Cables");
    auto* onKnobs = root->createNewChildElement ("ParamCables");
    int nextId = 1;

    auto place = [&] (const juce::String& typeId, int x, int y)
    {
        auto* m = modules->createNewChildElement ("Module");
        m->setAttribute ("id", nextId++);
        m->setAttribute ("type", typeId);
        m->setAttribute ("x", x);
        m->setAttribute ("y", y);
        return m;
    };
    auto knob = [] (juce::XmlElement* m, const juce::String& id, const juce::String& value)
    {
        auto* p = m->createNewChildElement ("Param");
        p->setAttribute ("id", id);
        p->setAttribute ("value", value);
    };
    auto wire = [&] (int from, const juce::String& out, int to, const juce::String& in)
    {
        auto* c = cables->createNewChildElement ("Cable");
        c->setAttribute ("fromModule", from); c->setAttribute ("fromSocket", out);
        c->setAttribute ("toModule", to); c->setAttribute ("toSocket", in);
    };

    //---- its eight sounds: the same modules and cables, other knobs
    std::vector<File> sounds;
    for (int v = 0; v < 8; ++v)
    {
        File other;
        juce::String unused;
        if (v == f.variation || ! read (mb, other, unused, v)) other = f;
        sounds.push_back (std::move (other));
    }

    //---- the morphs: each group is a dial, or follows its controller
    // (Wheel, Velocity, Keyboard, Aftertouch, Sustain, Control Pedal, Pitch Stick, Global Wheel 2)
    using Place = std::tuple<int, int, int>;                        // (area, module, knob)
    std::map<std::pair<Place, int>, std::vector<float>> follows;    // (... and group): how far in each sound
    std::vector<std::map<Place, float>> shifts (8);                 // what a list is turned by, for good (it takes no cable)
    for (int v = 0; v < 8; ++v)
        for (const auto& m : sounds[(size_t) v].morphs)
        {
            const auto* target = f.find (m.area, m.module);
            const auto* s = target != nullptr ? specForType (target->type) : nullptr;
            if (s == nullptr || m.knob >= (int) s->knobs.size()) continue;
            const Place at { m.area, m.module, m.knob };
            const auto& k = s->knobs[(size_t) m.knob];
            if (k.choices != nullptr || k.hidden)
            {
                if (sounds[(size_t) v].dialMode[m.group] == 0) shifts[(size_t) v][at] += (float) m.range * (float) sounds[(size_t) v].dial[m.group] / 127.0f;
                continue;
            }
            auto& depth = follows[{ at, m.group }];
            depth.resize (8, 0.0f);
            depth[(size_t) v] += (float) m.range / 127.0f;
        }
    // a module's knobs as numbers, in its card's order
    auto settings = [&] (int v, int area, int index) -> std::vector<float>
    {
        auto* m = sounds[(size_t) v].find (area, index);
        const auto* s = m != nullptr ? specForType (m->type) : nullptr;
        std::vector<float> values;
        if (s == nullptr) return values;
        for (size_t i = 0; i < s->knobs.size(); ++i)
        {
            const auto& k = s->knobs[i];
            float x = m->type == 64 ? (float) (m->modes.size() > 1 ? m->modes[1] : 0) : i < m->knobs.size() ? (float) m->knobs[i] : (float) k.def;
            if (const auto t = shifts[(size_t) v].find ({ area, index, (int) i }); t != shifts[(size_t) v].end()) x += t->second;
            values.push_back (k.choices != nullptr ? (float) juce::jlimit (0, juce::StringArray::fromTokens (k.choices, "|", {}).size() - 1, juce::roundToInt (x)) : juce::jlimit (0.0f, (float) k.most, x));
        }
        if (s->modes != nullptr) values.push_back ((float) juce::jlimit (0, juce::StringArray::fromTokens (s->modes, "|", {}).size() - 1, m->modes.empty() ? 0 : m->modes[0]));
        return values;
    };

    //---- whether anything in it waits for a key, or it sounds by itself
    auto wiredIn = [&] (int area, int index, int jack)
    {
        for (const auto& c : f.cables[area])
            if ((c.to == index && c.toJack == jack) || (! c.fromOut && c.from == index && c.fromJack == jack)) return true;
        return false;
    };
    bool keyed = false;
    for (int area = 0; area < 2; ++area)
        for (const auto& m : f.modules[area])
        {
            const auto* s = specForType (m.type);
            if (s == nullptr) continue;
            if (s->group == Group::Env)
            {
                bool hasButton = false;
                for (size_t i = 0; i < s->knobs.size() && i < m.knobs.size(); ++i)
                    if (s->knobs[i].lanes) { hasButton = true; if (m.knobs[i] != 0) keyed = true; }
                if (! hasButton && ! wiredIn (area, m.index, 0)) keyed = true;
            }
            if (m.type == 1 || m.type == 199 || m.type == 156) keyed = true;
        }
    const bool one = f.mode != File::Poly || ! keyed;

    //---- the modules, in the original's columns, one below the other
    std::map<std::pair<int, int>, int> ids;
    constexpr int column = 290, gap = 22;
    int top = 40, right = 40;
    int unknown = 0;
    for (int area : { 1, 0 })
    {
        std::map<int, std::vector<Module*>> columns;
        for (auto& m : f.modules[area]) if (m.type != 126) columns[m.x].push_back (&m);       // (126: a name on the panel, no sound)
        int x = 40, lowest = top;
        for (auto& [col, list] : columns)
        {
            std::stable_sort (list.begin(), list.end(), [] (auto* a, auto* b) { return a->y < b->y; });
            int y = top;
            for (auto* m : list)
            {
                const auto* s = specForType (m->type);
                if (y > top && y + (s != nullptr ? cardHeightOf (*s) : 420) > top + 2300) { lowest = juce::jmax (lowest, y); y = top; x += column; }     // (the original's modules are flat, a card is not: a tall column goes on beside itself)
                if (s == nullptr)
                {
                    // one that the demo keeps switched off: Aquanode's own in its place where there is one, not wired
                    const int knobs = (int) m->knobs.size();
                    const char* standIn = knobs >= 20 ? "plugin.nordic.standinoperator" : knobs >= 12 ? "plugin.nordic.standinvocoder" : nullptr;
                    report.add ("\"" + (m->name.isNotEmpty() ? m->name : "Module " + juce::String (m->type)) + "\": "
                                + (standIn != nullptr ? "not known yet, a stand-in is there, without its cables and settings" : "not known yet, left out"));
                    ++unknown;
                    if (standIn != nullptr) { place (standIn, x, y); y += 420 + gap; }
                    continue;
                }
                ids[{ area, m->index }] = nextId;
                auto* e = place ("plugin.nordic." + juce::String (s->id), x, y);
                y += cardHeightOf (*s) + gap;
                const auto values = settings (f.variation, area, m->index);
                for (size_t i = 0; i < values.size(); ++i)
                {
                    const bool mode = i >= s->knobs.size();
                    const char* choices = mode ? s->modes : s->knobs[i].choices;
                    knob (e, mode ? juce::String ("mode") : "p" + juce::String ((int) i), choices != nullptr ? juce::StringArray::fromTokens (choices, "|", {})[(int) values[i]] : juce::String (values[i]));
                }
            }
            lowest = juce::jmax (lowest, y);
            x += column;
        }
        if (! columns.empty()) { right = juce::jmax (right, x); top = lowest + 60; }
    }

    //---- the cables. One may run from input to input: what hangs together gets the one output in it
    for (int area = 0; area < 2; ++area)
    {
        std::map<std::tuple<int, int, bool>, std::tuple<int, int, bool>> up;      // (module, jack, is an output)
        std::function<std::tuple<int, int, bool> (std::tuple<int, int, bool>)> root2 = [&] (std::tuple<int, int, bool> j) { auto i = up.find (j); if (i == up.end()) { up[j] = j; return j; } return i->second == j ? j : root2 (i->second); };
        for (const auto& c : f.cables[area])
        {
            const auto a = root2 ({ c.from, c.fromJack, c.fromOut }), b = root2 ({ c.to, c.toJack, false });
            if (a != b) up[a] = b;
        }
        std::map<std::tuple<int, int, bool>, std::vector<std::pair<int, int>>> sources;
        for (const auto& [j, unused] : up) { juce::ignoreUnused (unused); if (std::get<2> (j)) sources[root2 (j)].push_back ({ std::get<0> (j), std::get<1> (j) }); }
        for (const auto& [j, unused] : up)
        {
            juce::ignoreUnused (unused);
            if (std::get<2> (j)) continue;
            const auto to = ids.find ({ area, std::get<0> (j) });
            if (to == ids.end()) continue;
            for (const auto& [module, jack] : sources[root2 (j)])
                if (const auto from = ids.find ({ area, module }); from != ids.end())
                    wire (from->second, "out" + juce::String (jack), to->second, "in" + juce::String (std::get<1> (j)));
        }
    }

    //---- the ways out, and from the voices to the effects
    int outs = 0;
    const int outId = nextId;
    std::vector<std::pair<int, int>> fromOutside;           // (module, jack)
    for (int area = 0; area < 2; ++area)
        for (const auto& m : f.modules[area])
        {
            if (m.knobs.empty()) continue;
            if (outsideJack (m.type, m.knobs[0]) >= 0) fromOutside.push_back ({ ids[{ area, m.index }], outsideJack (m.type, m.knobs[0]) });
            if (m.type != 4 && m.type != 3) continue;
            const int id = ids[{ area, m.index }];
            if (goesOut (m.type, m.knobs[0])) { wire (id, "out0", outId, "audioIn"); ++outs; continue; }
            for (const auto& way : sendsTo (m.type, m.knobs[0]))
                for (int other = 0; other < 2; ++other)
                    for (const auto& in : f.modules[other])
                        if (! in.knobs.empty())
                            for (const auto& ear : hearsFrom (in.type, in.knobs[0]))
                                if (ear.lane == way.lane) wire (id, "out" + juce::String (way.jack), ids[{ other, in.index }], "in" + juce::String (ear.jack));
        }
    // (the patch's own level; a little louder than the original's, whose patches leave room for many voices)
    auto levelOf = [] (const File& x) { return juce::jlimit (0.0f, 2.0f, 2.0f * expLevel ((float) x.level)); };
    auto* out = place ("io.audioOut", right, 40);
    knob (out, "level", juce::String (levelOf (f)));
    if (! fromOutside.empty())
    {
        const int inId = nextId;
        place ("io.audioIn", right, 200);
        for (const auto& [id, jack] : fromOutside) wire (inId, "audioOut", id, "in" + juce::String (jack));
    }
    if (outs == 0) report.add ("Nothing in it leads to an output");
    if (f.arpeggiator) report.add ("Its arpeggiator was on: Aquanode's own can play it");

    int extraY = fromOutside.empty() ? 300 : 460;
    auto below = [&] (int type, int more) { const int y = extraY; extraY += cardHeightOf (specOf (type)) + more + gap; return y; };
    const int variationsY = below (1001, 150);

    int voiceId = -1, dialsId = -1;
    bool vibrato = false;
    for (const auto& x : sounds) vibrato = vibrato || (x.vibrato != 0 && x.vibratoCents > 0);
    auto voicing = [&] (const File& x) -> std::vector<float>
    {
        return { ! one ? 0.0f : x.mode == File::Legato ? 2.0f : 1.0f, (float) juce::jlimit (0, 2, x.glide), (float) x.glideTime, (float) juce::jlimit (0, 4, x.octave), (float) x.vibrato, (float) x.vibratoCents, (float) x.vibratoRate };
    };
    auto dials = [] (const File& x)
    {
        static constexpr int by[8] = { 1, 2, 3, 4, 5, 6, 7, 9 };            // (Morph Dials' list)
        std::vector<float> v (16, 0.0f);
        for (int g = 0; g < 8; ++g) { v[(size_t) (g < 4 ? g : g + 4)] = (float) x.dial[g]; v[(size_t) (g < 4 ? g : g + 4) + 4] = x.dialMode[g] == 0 ? 0.0f : (float) by[g]; }
        return v;
    };
    auto set = [&] (juce::XmlElement* e, int type, const std::vector<float>& v)
    {
        const auto& s = specOf (type);
        for (size_t i = 0; i < v.size() && i < s.knobs.size(); ++i)
            knob (e, "p" + juce::String ((int) i), s.knobs[i].choices != nullptr ? juce::StringArray::fromTokens (s.knobs[i].choices, "|", {})[(int) v[i]] : juce::String (v[i]));
    };
    if (one || f.octave != 2 || vibrato)
    {
        voiceId = nextId;
        set (place ("plugin.nordic.voicemode", right, below (1000, 0)), 1000, voicing (f));
    }

    //---- what the morph groups turn
    if (! follows.empty())
    {
        dialsId = nextId;
        set (place ("plugin.nordic.morphdials", right, below (1004, 0)), 1004, dials (f));
        for (const auto& [where, depth] : follows)
        {
            const auto& [at, group] = where;
            const auto to = ids.find ({ std::get<0> (at), std::get<1> (at) });
            if (to == ids.end()) continue;
            auto* c = onKnobs->createNewChildElement ("ParamCable");
            c->setAttribute ("fromModule", dialsId);
            c->setAttribute ("fromSocket", "out" + juce::String (group));
            c->setAttribute ("toModule", to->second);
            c->setAttribute ("param", "p" + juce::String (std::get<2> (at)));
            c->setAttribute ("depth", (double) depth[(size_t) f.variation]);
            c->setAttribute ("bipolar", 0);          // (the stick goes both ways by itself)
        }
    }

    //---- the eight variations
    {
        juce::XmlElement all ("Variations");
        all.setAttribute ("now", f.variation);
        const int outNumber = outId;
        for (int v = 0; v < 8; ++v)
        {
            Sound sound;
            for (const auto& [where, id] : ids)
            {
                const auto* m = f.find (where.first, where.second);
                sound.parts[id] = { "plugin.nordic." + juce::String (specForType (m->type)->id), settings (v, where.first, where.second) };
            }
            const auto& x = sounds[(size_t) v];
            sound.parts[outNumber] = { "io.audioOut", { levelOf (x) } };
            if (voiceId >= 0) sound.parts[voiceId] = { "plugin.nordic.voicemode", voicing (x) };
            if (dialsId >= 0) sound.parts[dialsId] = { "plugin.nordic.morphdials", dials (x) };
            for (const auto& [where, depth] : follows)
                if (const auto to = ids.find ({ std::get<0> (where.first), std::get<1> (where.first) }); to != ids.end())
                    sound.depths[juce::String (dialsId) + ".out" + juce::String (where.second) + ">" + juce::String (to->second) + ".p" + juce::String (std::get<2> (where.first))] = depth[(size_t) v];
            auto* e = all.createNewChildElement ("V");
            e->setAttribute ("n", v);
            sound.write (*e);
        }
        auto* card = place ("plugin.nordic.variations", right, variationsY);
        knob (card, "p0", juce::String (f.variation));
        card->createNewChildElement ("CustomState")->addTextElement (all.toString (juce::XmlElement::TextFormat().singleLine().withoutHeader()));
    }
    if (unknown > 0) report.insert (0, juce::String (unknown) + (unknown == 1 ? " module" : " modules") + " could not be rebuilt:");
    return root;
}
} // namespace nordic
