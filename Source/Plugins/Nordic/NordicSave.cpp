#include "NordicPatch.h"
#include "NordicSpecs.h"
#include "NordicDsp.h"
#include "NordicSound.h"
#include "NordicLook.h"
#include "NordicTools.h"
#include "../../Engine/PluginProcessor.h"

#include <functional>
#include <map>
#include <set>

//==============================================================================
// A patch file of the original, written: the way back from NordicPatch.cpp. What it can
// hold is written - the Nordic modules, their cables, eight variations, the morph groups
// and how it is played -, what it cannot is named.
//==============================================================================
namespace nordic
{
namespace
{
struct Writer
{
    std::vector<juce::uint8> d;
    int at { 0 };
    void put (int bits, int value)
    {
        for (int i = bits - 1; i >= 0; --i, ++at)
        {
            if ((at & 7) == 0) d.push_back (0);
            if (((value >> i) & 1) != 0) d.back() |= (juce::uint8) (0x80 >> (at & 7));
        }
    }
    void zeros (int bits) { for (; bits > 0; bits -= 8) put (juce::jmin (8, bits), 0); }
};

// how high a module is on the original's panel, in its rows (two where nothing is said)
int rowsOf (int type)
{
    static const std::map<int, int> rows { { 7, 5 }, { 8, 4 }, { 9, 3 }, { 12, 3 }, { 13, 3 }, { 15, 4 }, { 20, 4 }, { 23, 5 }, { 25, 5 }, { 26, 3 }, { 27, 3 }, { 30, 3 }, { 32, 3 }, { 33, 4 }, { 40, 4 }, { 45, 4 }, { 46, 4 }, { 48, 5 }, { 49, 4 }, { 51, 5 }, { 52, 6 }, { 54, 3 }, { 58, 8 }, { 60, 3 }, { 63, 3 }, { 68, 4 }, { 78, 4 }, { 79, 3 }, { 84, 3 }, { 88, 3 }, { 89, 3 }, { 92, 4 }, { 94, 3 }, { 97, 3 }, { 98, 3 }, { 102, 5 }, { 103, 4 }, { 106, 3 }, { 115, 3 }, { 117, 3 }, { 118, 3 }, { 119, 5 }, { 121, 9 }, { 123, 4 }, { 126, 1 }, { 140, 4 }, { 144, 5 }, { 145, 8 }, { 146, 8 }, { 150, 5 }, { 154, 8 }, { 161, 9 }, { 162, 4 }, { 163, 5 }, { 164, 5 }, { 167, 3 }, { 169, 5 }, { 174, 3 }, { 175, 5 }, { 176, 3 }, { 177, 4 }, { 181, 3 }, { 182, 5 }, { 183, 3 }, { 189, 3 }, { 190, 4 }, { 196, 3 }, { 202, 3 }, { 206, 3 }, { 208, 3 }, { 180, 12 }, { 165, 6 }, { 108, 8 } };
    const auto it = rows.find (type);
    return it != rows.end() ? it->second : 2;
}

struct Node
{
    int id { 0 };                       // in the patch; -1: put in here (a way out, a sum)
    const Spec* spec { nullptr };
    int x { 0 }, y { 0 };
    std::vector<std::vector<int>> values;       // [variation][knob], the "mode" last
    juce::String name;
    int area { 1 }, index { 0 }, column { 0 }, row { 0 };
    bool sounds { false };
};
struct Wire { int from, fromJack, to, toJack; };        // (positions in the list of nodes)

bool alwaysSounds (const Spec& s)
{
    return s.group == Group::Osc || s.group == Group::Filter || s.group == Group::Shaper || s.group == Group::Effect || (s.group == Group::Delay && s.type != 178 && s.type != 179);
}
// the modules whose light shows that they run at the sounds' rate when a sound comes in (the others always do, or never)
bool changesRate (const Spec& s)
{
    return s.group == Group::Mixer || s.group == Group::Level || s.group == Group::Env || s.group == Group::Switch || s.group == Group::Logic || s.group == Group::Note;
}
int jackNumber (const juce::String& socket) { return socket.retainCharacters ("0123456789").getIntValue(); }
} // namespace

bool toPatchFile (const AquanodeModularAudioProcessor& patch, juce::MemoryBlock& file, juce::StringArray& left, juce::String& problem)
{
    left.clear();
    auto nameOf = [&patch] (int id) { const auto* i = patch.getInstance (id); return i != nullptr ? i->descriptor().displayName : juce::String ("?"); };

    //---- the modules, and the patch's own cards
    std::vector<Node> nodes;
    std::map<int, int> at;                                  // the patch's number -> its place in the list
    const NordicVariationsModule* variations = nullptr;
    int voiceCard = -1, dialsCard = -1, audioOut = -1, audioIn = -1;
    for (const int id : patch.getModuleIds())
    {
        const auto* inst = patch.getInstance (id);
        const auto& d = inst->descriptor();
        if (d.typeId == "io.audioOut") { audioOut = id; continue; }
        if (d.typeId == "io.audioIn") { audioIn = id; continue; }
        const auto* s = specFor (d);
        if (s == nullptr) { left.add (d.displayName + ": not one of the original's modules"); continue; }
        if (s->type == 1000) { voiceCard = id; continue; }
        if (s->type == 1004) { if (dialsCard < 0) dialsCard = id; else left.add ("A second Morph Dials card"); continue; }
        if (const auto* v = dynamic_cast<const NordicVariationsModule*> (inst->dsp.get())) { variations = v; continue; }
        if (s->type >= 1000) { left.add (d.displayName + ": a tool of Aquanode's, the file has no place for it"); continue; }
        Node n;
        n.id = id;
        n.spec = s;
        n.x = inst->position.x;
        n.y = inst->position.y;
        at[id] = (int) nodes.size();
        nodes.push_back (std::move (n));
    }
    if (nodes.empty()) { problem = "there is no Nordic module in it"; return false; }

    //---- eight sounds
    const auto here = capture (patch, Keeps::Nordic);
    std::vector<Sound> sounds;
    for (int v = 0; v < 8; ++v)
    {
        auto s = variations != nullptr ? variations->at (v) : here;
        for (const auto& [id, part] : here.parts)           // (a module that came later has the same knobs in all of them)
            if (const auto it = s.parts.find (id); it == s.parts.end() || it->second.type != part.type || it->second.v.size() != part.v.size()) s.parts[id] = part;
        for (const auto& [key, depth] : here.depths) s.depths.emplace (key, depth);
        sounds.push_back (std::move (s));
    }
    auto settings = [&sounds] (int v, int id, size_t i, float otherwise)
    {
        const auto it = sounds[(size_t) v].parts.find (id);
        return it != sounds[(size_t) v].parts.end() && i < it->second.v.size() ? it->second.v[i] : otherwise;
    };
    for (auto& n : nodes)
    {
        const auto count = n.spec->knobs.size() + (n.spec->modes != nullptr ? 1u : 0u);
        for (int v = 0; v < 8; ++v)
        {
            std::vector<int> k;
            for (size_t i = 0; i < count; ++i) k.push_back (juce::jlimit (0, 127, juce::roundToInt (settings (v, n.id, i, i < n.spec->knobs.size() ? (float) n.spec->knobs[i].def : 0.0f))));
            n.values.push_back (std::move (k));
        }
    }

    //---- the cables
    auto extra = [&nodes] (int type, int nearTo, int area)
    {
        Node n;
        n.id = -1;
        n.spec = &specOf (type);
        n.x = nodes[(size_t) nearTo].x;
        n.y = nodes[(size_t) nearTo].y + 1;
        n.area = area;
        std::vector<int> k;
        for (const auto& knob : n.spec->knobs) k.push_back (knob.def);
        if (n.spec->modes != nullptr) k.push_back (n.spec->modeDefault);
        for (int v = 0; v < 8; ++v) n.values.push_back (k);
        nodes.push_back (std::move (n));
        return (int) nodes.size() - 1;
    };
    std::vector<Wire> wires;
    std::map<std::pair<int, int>, bool> bare;               // sounds that go straight to Audio Out, without a Stereo Out
    for (const auto& c : patch.getCables())
    {
        const auto a = at.find (c.fromModule), b = at.find (c.toModule);
        if (c.toModule == audioOut && a != at.end())
        {
            if (nodes[(size_t) a->second].spec->type != 4 && nodes[(size_t) a->second].spec->type != 3) bare[{ a->second, jackNumber (c.fromSocket) }] = true;
            continue;
        }
        if (c.fromModule == audioIn && b != at.end() && outsideJack (nodes[(size_t) b->second].spec->type, 0) == jackNumber (c.toSocket)) continue;     // (Stereo In says so itself)
        if (a == at.end() || b == at.end())
        {
            if (nameOf (c.fromModule).startsWith ("Nordic") || nameOf (c.toModule).startsWith ("Nordic")) left.add ("The cable from " + nameOf (c.fromModule) + " to " + nameOf (c.toModule));
            continue;
        }
        if (! c.toSocket.startsWith ("in") || ! c.fromSocket.startsWith ("out")) { left.add ("The notes' cable into " + nameOf (c.toModule)); continue; }
        auto& from = nodes[(size_t) a->second];
        auto& to = nodes[(size_t) b->second];
        if (from.spec->type == 4 || from.spec->type == 3)   // out of a Stereo Out: the way to the effects, which the original draws no cable for
        {
            bool meant = true;                              // (they find each other by what they are set to)
            for (int v = 0; v < 8 && meant; ++v)
            {
                bool met = false;
                for (const auto& way : sendsTo (from.spec->type, from.values[(size_t) v][0]))
                    for (const auto& ear : hearsFrom (to.spec->type, to.values[(size_t) v][0]))
                        met = met || (way.lane == ear.lane && way.jack == jackNumber (c.fromSocket) && ear.jack == jackNumber (c.toSocket));
                meant = met;
            }
            if (meant) continue;
            if (from.spec->type == 3) { left.add ("The cable from Quad Out to " + nameOf (c.toModule) + " (set both to the same FX or Bus instead)"); continue; }
            if (to.spec->type != 127) { left.add ("The cable from Stereo Out to " + nameOf (c.toModule)); continue; }
            for (int v = 0; v < 8; ++v)
                if (from.values[(size_t) v][0] < 2 || from.values[(size_t) v][0] - 2 != to.values[(size_t) v][0]) { if (from.values[(size_t) v][0] < 2) from.values[(size_t) v][0] = 2; to.values[(size_t) v][0] = from.values[(size_t) v][0] - 2; }
            continue;
        }
        wires.push_back ({ a->second, jackNumber (c.fromSocket), b->second, jackNumber (c.toSocket) });
    }
    for (const auto& [where, unused] : bare)
    {
        juce::ignoreUnused (unused);
        const int out = extra (4, where.first, 1);
        nodes[(size_t) out].x += 290;
        for (int side = 0; side < 2; ++side) wires.push_back ({ where.first, where.second, out, side });
    }

    //---- the two areas: what hangs together with an Effects In is worked out once, for all voices
    {
        std::vector<int> up (nodes.size());
        for (size_t i = 0; i < up.size(); ++i) up[i] = (int) i;
        std::function<int (int)> root = [&] (int i) { while (up[(size_t) i] != i) i = up[(size_t) i] = up[(size_t) up[(size_t) i]]; return i; };
        for (const auto& w : wires) up[(size_t) root (w.from)] = root (w.to);
        std::set<int> effects;
        for (size_t i = 0; i < nodes.size(); ++i) if (nodes[i].spec->type == 127) effects.insert (root ((int) i));
        // (what a Stereo In brings in goes there too, unless something in it is played by the keys)
        std::set<int> played;
        for (size_t i = 0; i < nodes.size(); ++i) if (const auto& s = *nodes[i].spec; s.group == Group::Osc || s.group == Group::Env || s.type == 1 || s.type == 199) played.insert (root ((int) i));
        for (size_t i = 0; i < nodes.size(); ++i) if (const int t = nodes[i].spec->type; (t == 170 || t == 171) && played.count (root ((int) i)) == 0) effects.insert (root ((int) i));
        for (size_t i = 0; i < nodes.size(); ++i) nodes[i].area = effects.count (root ((int) i)) > 0 ? 0 : 1;
    }

    //---- with nothing at their Trig these answer the keys here; the original's wait for a cable, so they get one from a Keyboard
    {
        int keyboard = -1;
        for (size_t i = 0; i < nodes.size(); ++i) if (nodes[i].spec->type == 1 && nodes[i].area == 1) keyboard = (int) i;
        for (size_t i = 0, all = nodes.size(); i < all; ++i)
        {
            const int type = nodes[i].spec->type, jack = type == 196 ? 2 : type == 55 || type == 41 || type == 58 ? 0 : -1;
            if (jack < 0 || nodes[i].area != 1 || std::any_of (wires.begin(), wires.end(), [&] (const Wire& w) { return w.to == (int) i && w.toJack == jack; })) continue;
            if (keyboard < 0) keyboard = extra (1, (int) i, 1);
            wires.push_back ({ keyboard, 1, (int) i, jack });
        }
    }

    //---- an input of the original takes one cable: several go through a mixer
    {
        std::map<std::pair<int, int>, std::vector<Wire>> into;
        for (const auto& w : wires) into[{ w.to, w.toJack }].push_back (w);
        wires.clear();
        for (auto& [where, list] : into)
        {
            while (list.size() > 1)
            {
                const auto many = juce::jmin ((size_t) 8, list.size());
                const int sum = extra (many <= 4 ? 193 : 116, where.first, nodes[(size_t) where.first].area);
                for (size_t i = 0; i < many; ++i) wires.push_back ({ list[i].from, list[i].fromJack, sum, (int) i });
                list.erase (list.begin(), list.begin() + (std::ptrdiff_t) many);
                list.push_back ({ sum, 0, where.first, where.second });
            }
            wires.push_back (list.front());
        }
    }

    //---- where sounds run, and not just control signals
    for (auto& n : nodes) n.sounds = alwaysSounds (*n.spec);
    for (bool changed = true; changed;)
    {
        changed = false;
        for (const auto& w : wires)
        {
            const auto& from = nodes[(size_t) w.from];
            auto& to = nodes[(size_t) w.to];
            const bool red = from.sounds && w.fromJack < (int) from.spec->outs.size() && from.spec->outs[(size_t) w.fromJack].kind == 'r';
            if (red && ! to.sounds) { to.sounds = true; changed = true; }
        }
    }

    //---- the panel: the cards' columns, one module below the other
    for (int area : { 1, 0 })
    {
        std::vector<Node*> list;
        for (auto& n : nodes) if (n.area == area) list.push_back (&n);
        std::stable_sort (list.begin(), list.end(), [] (const Node* a, const Node* b) { return a->x < b->x; });
        int column = -1, last = -100000, index = 0;
        std::map<int, std::vector<Node*>> columns;
        for (auto* n : list) { if (n->x - last > 150) { ++column; last = n->x; } columns[column].push_back (n); }
        int shift = 0;
        for (auto& [col, stack] : columns)
        {
            std::stable_sort (stack.begin(), stack.end(), [] (const Node* a, const Node* b) { return a->y < b->y; });
            int row = 0;
            for (auto* n : stack)
            {
                if (row + rowsOf (n->spec->type) > 100) { row = 0; ++shift; }
                n->column = juce::jmin (127, col + shift);
                n->row = row;
                n->index = ++index;
                row += rowsOf (n->spec->type);
            }
        }
        if (index > 127) { problem = "the original's areas hold 127 modules each, this has " + juce::String (index) + " in one"; return false; }
    }
    {
        std::map<juce::String, int> used;
        for (auto& n : nodes) n.name = (juce::String (n.spec->name).removeCharacters (" ") + juce::String (++used[juce::String (n.spec->id)])).substring (0, 16);
    }

    //---- the morph groups: cables from Morph Dials (or straight from a wheel, the keys ...) onto knobs
    struct Morph { int area, module, knob, group, range; };
    std::vector<std::vector<Morph>> morphs (8);
    std::vector<std::array<int, 16>> dials (8);              // dials, then who turns them (1: the group's own controller)
    static constexpr int own[8] = { 1, 2, 3, 4, 5, 6, 7, 9 };                // (Morph Dials' list)
    int groupOf[8] { -1, -1, -1, -1, -1, -1, -1, -1 };       // a dial of the card -> the original's group
    if (dialsCard >= 0)
    {
        // the original's controllers belong to a group each: a dial handed over to another one takes that one's place
        bool taken[8] {};
        auto by = [&] (int i) { return juce::roundToInt (settings (0, dialsCard, (size_t) (i < 4 ? i : i + 4) + 4, 0.0f)); };
        for (int i = 0; i < 8; ++i) for (int g = 0; g < 8; ++g) if (by (i) == own[g] && ! taken[g]) { groupOf[i] = g; taken[g] = true; break; }
        for (int i = 0; i < 8; ++i) if (groupOf[i] < 0 && ! taken[i]) { groupOf[i] = i; taken[i] = true; }
        for (int i = 0; i < 8; ++i) for (int g = 0; g < 8 && groupOf[i] < 0; ++g) if (! taken[g]) { groupOf[i] = g; taken[g] = true; }
    }
    for (int v = 0; v < 8; ++v)
    {
        auto& d = dials[(size_t) v];
        for (int g = 0; g < 8; ++g) { d[(size_t) g] = 0; d[(size_t) g + 8] = 1; }
        for (int i = 0; i < 8 && dialsCard >= 0; ++i)
        {
            const auto k = (size_t) (i < 4 ? i : i + 4);
            const int g = groupOf[i], by = juce::roundToInt (settings (v, dialsCard, k + 4, 0.0f));
            d[(size_t) g] = juce::jlimit (0, 127, juce::roundToInt (settings (v, dialsCard, k, 0.0f)));
            d[(size_t) g + 8] = by == own[g] ? 1 : 0;
        }
    }
    for (const auto& c : patch.getParamCables())
    {
        const auto to = at.find (c.toModule);
        const auto* from = patch.getInstance (c.fromModule);
        if (from == nullptr) continue;
        int group = -1;
        if (c.fromModule == dialsCard) group = groupOf[juce::jlimit (0, 7, jackNumber (c.fromSocket))];
        else if (const auto type = from->descriptor().typeId; type == "plugin.nordic.device") { static constexpr int of[7] = { 0, 3, 5, 4, 6, -1, 7 }; group = of[juce::jlimit (0, 6, jackNumber (c.fromSocket))]; }
        else if (type == "plugin.nordic.keyboard") { const int j = jackNumber (c.fromSocket); group = j == 2 || j == 5 ? 1 : j == 4 || j == 0 ? 2 : -1; }
        const int knob = jackNumber (c.paramId);
        if (group < 0 || to == at.end() || ! c.paramId.startsWithChar ('p') || knob >= (int) nodes[(size_t) to->second].spec->knobs.size())
        {
            left.add ("The cable from " + nameOf (c.fromModule) + " onto a knob of " + nameOf (c.toModule) + " (put a Morph Dials output on it, or use the socket beside the knob)");
            continue;
        }
        const auto& n = nodes[(size_t) to->second];
        const auto key = juce::String (c.fromModule) + "." + c.fromSocket + ">" + juce::String (c.toModule) + "." + c.paramId;
        for (int v = 0; v < 8; ++v)
        {
            const auto it = sounds[(size_t) v].depths.find (key);
            const int range = juce::jlimit (-127, 127, juce::roundToInt (127.0f * (it != sounds[(size_t) v].depths.end() ? it->second : c.depth)));
            if (range != 0) morphs[(size_t) v].push_back ({ n.area, n.index, knob, group, range });
        }
    }
    bool tooMany = false;
    for (auto& m : morphs) if (m.size() > 127) { m.resize (127); tooMany = true; }
    if (tooMany) left.add ("More than 127 knobs on the morph groups: the first 127 are in");

    //==========================================================================
    std::vector<juce::uint8> body { 22, 0 };                 // (the format's version)
    auto section = [&body] (int type, const Writer& w)
    {
        body.push_back ((juce::uint8) type);
        body.push_back ((juce::uint8) (w.d.size() >> 8));
        body.push_back ((juce::uint8) (w.d.size() & 255));
        body.insert (body.end(), w.d.begin(), w.d.end());
    };
    auto card = [&] (int v, size_t i, float otherwise) { return voiceCard >= 0 ? juce::roundToInt (settings (v, voiceCard, i, otherwise)) : juce::roundToInt (otherwise); };
    const int now = variations != nullptr ? juce::jmax (0, variations->current()) : 0;
    {
        Writer w;
        w.zeros (61);
        const int mode = card (now, 0, 0.0f);               // Poly, Mono, Legato
        w.put (5, mode == 0 ? 7 : 1);
        w.put (14, 420);
        w.put (3, 2);
        for (int i = 0; i < 7; ++i) w.put (1, 1);           // (all cables to be seen)
        w.put (2, mode);
        w.put (8, now);
        w.put (8, 0);
        w.zeros (12);
        section (0x21, w);
    }
    for (int area : { 1, 0 })
    {
        Writer w;
        int n = 0;
        for (const auto& m : nodes) n += m.area == area ? 1 : 0;
        w.put (2, area); w.put (8, n);
        for (const auto& m : nodes)
        {
            if (m.area != area) continue;
            w.put (8, m.spec->type); w.put (8, m.index); w.put (7, m.column); w.put (7, m.row);
            w.put (8, 0); w.put (1, m.sounds && changesRate (*m.spec) ? 1 : 0); w.put (1, 0); w.put (6, 0);
            const auto& k = m.values[(size_t) now];
            if (m.spec->type == 64) { w.put (4, 2); w.put (6, k.back()); w.put (6, k[0]); }                  // (Logic Gates: two lists)
            else if (m.spec->modes != nullptr) { w.put (4, 1); w.put (6, k.back()); }
            else w.put (4, 0);
        }
        section (0x4a, w);
    }
    {
        Writer w;                                            // (the note last played, and the two after it)
        w.put (7, 64); w.put (7, 0); w.put (7, 0); w.put (5, 1);
        for (int i = 0; i < 2; ++i) { w.put (7, 64); w.put (7, 0); w.put (7, 0); }
        w.zeros (4);
        section (0x69, w);
    }
    for (int area : { 1, 0 })
    {
        std::vector<const Wire*> list;
        for (const auto& c : wires) if (nodes[(size_t) c.from].area == area) list.push_back (&c);
        Writer w;
        w.put (2, area); w.put (12, 0); w.put (10, (int) list.size());
        for (const auto* c : list)
        {
            const auto& from = nodes[(size_t) c->from];
            const char kind = c->fromJack < (int) from.spec->outs.size() ? from.spec->outs[(size_t) c->fromJack].kind : 'r';
            w.put (3, kind == 'y' ? 2 : kind == 'b' || ! from.sounds ? 1 : 0);
            w.put (8, from.index); w.put (6, c->fromJack); w.put (1, 1); w.put (8, nodes[(size_t) c->to].index); w.put (6, c->toJack);
        }
        section (0x52, w);
    }
    constexpr int kVariations = 9;                           // (the ninth: what Init brings back - here the one shown)
    {
        Writer w;                                            // the patch's own settings
        w.put (2, 2); w.put (8, 7); w.put (8, kVariations);
        auto each = [&] (int number, const std::function<std::vector<int> (int)>& of)
        {
            w.put (8, number);
            w.put (7, (int) of (0).size());
            for (int v = 0; v < kVariations; ++v) { w.put (8, v); for (const int x : of (v < 8 ? v : now)) w.put (7, juce::jlimit (0, 127, x)); }
        };
        each (1, [&] (int v) { return std::vector<int> (dials[(size_t) v].begin(), dials[(size_t) v].end()); });
        each (2, [&] (int v)
        {
            const float want = juce::jlimit (0.0f, 1.0f, 0.5f * settings (v, audioOut, 0, audioOut >= 0 ? patch.getInstance (audioOut)->dsp->getParameterBase (0) : 1.0f));
            int best = 0;
            for (int k = 0; k < 128; ++k) if (std::abs (expLevel ((float) k) - want) < std::abs (expLevel ((float) best) - want)) best = k;
            return std::vector<int> { best, 1 };
        });
        each (3, [&] (int v) { return std::vector<int> { card (v, 1, 0.0f), card (v, 2, 64.0f) }; });
        each (4, [] (int) { return std::vector<int> { 1, 1 }; });
        each (5, [&] (int v) { return std::vector<int> { card (v, 4, 0.0f), card (v, 5, 50.0f), card (v, 6, 64.0f) }; });
        each (6, [] (int) { return std::vector<int> { 0, 3, 0, 0 }; });
        each (7, [&] (int v) { return std::vector<int> { card (v, 3, 2.0f), 1 }; });
        section (0x4d, w);
    }
    for (int area : { 1, 0 })
    {
        auto knobs = [] (const Node& m) { return m.spec->type == 64 ? 0 : m.spec->type == 181 ? 1 : (int) m.spec->knobs.size(); };       // (Delay Eight Taps' Timing is Aquanode's)
        int n = 0;
        for (const auto& m : nodes) n += m.area == area && knobs (m) > 0 ? 1 : 0;
        Writer w;
        w.put (2, area); w.put (8, n); w.put (8, n > 0 ? kVariations : 0);
        for (const auto& m : nodes)
        {
            if (m.area != area || knobs (m) == 0) continue;
            w.put (8, m.index); w.put (7, knobs (m));
            for (int v = 0; v < kVariations; ++v)
            {
                w.put (8, v);
                for (int i = 0; i < knobs (m); ++i) w.put (7, m.values[(size_t) (v < 8 ? v : now)][(size_t) i]);
            }
        }
        section (0x4d, w);
    }
    {
        Writer w;
        w.put (8, kVariations); w.put (4, 8); w.zeros (20);
        for (int v = 0; v < kVariations; ++v)
        {
            const auto& list = morphs[(size_t) (v < 8 ? v : now)];
            w.put (4, v); w.zeros (56); w.put (8, (int) list.size());
            for (const auto& m : list) { w.put (2, m.area); w.put (8, m.module); w.put (7, m.knob); w.put (4, m.group); w.put (8, m.range < 0 ? m.range + 256 : m.range); }
            if (v + 1 < kVariations) w.put (4, 0);           // (nothing after the last: the original stumbles over it)
        }
        section (0x65, w);
    }
    {
        Writer w;                                            // no knob of the front panel has a job
        w.put (16, 120);
        w.zeros (120);
        section (0x62, w);
    }
    {
        // the controllers that turn the patch's settings, as every new patch of the original has them
        static constexpr int cc[13][3] = { { 7, 2, 0 }, { 9, 2, 1 }, { 65, 3, 0 }, { 5, 3, 1 }, { 14, 4, 0 }, { 16, 4, 1 }, { 56, 5, 0 }, { 55, 5, 1 }, { 47, 6, 0 }, { 50, 6, 1 }, { 53, 6, 2 }, { 54, 6, 3 }, { 17, 7, 0 } };
        Writer w;
        w.put (7, 13);
        for (const auto& c : cc) { w.put (7, c[0]); w.put (2, 2); w.put (8, c[1]); w.put (7, c[2]); }
        section (0x60, w);
    }
    {
        Writer w;                                            // the morph groups' names
        w.put (2, 2); w.put (8, 1); w.put (8, 1); w.put (8, 80);
        for (int g = 0; g < 8; ++g)
        {
            w.put (8, 1); w.put (8, 8); w.put (8, 8 + g);
            const auto name = "Group " + juce::String (g + 1);
            for (int i = 0; i < 7; ++i) w.put (8, (int) name[i]);
        }
        section (0x5b, w);
        for (int area : { 1, 0 }) { Writer none; none.put (2, area); none.put (8, 0); section (0x5b, none); }
    }
    for (int area : { 1, 0 })
    {
        Writer w;
        int n = 0;
        for (const auto& m : nodes) n += m.area == area ? 1 : 0;
        w.put (2, area); w.put (6, 0); w.put (8, n);
        for (const auto& m : nodes)
        {
            if (m.area != area) continue;
            w.put (8, m.index);
            for (int i = 0; i < juce::jmin (16, m.name.length()); ++i) w.put (8, (int) m.name[i] & 127);
            if (m.name.length() < 16) w.put (8, 0);
        }
        section (0x5a, w);
    }
    section (0x6f, {});

    unsigned crc = 0;
    for (const auto b : body)
    {
        crc ^= (unsigned) b << 8;
        for (int k = 0; k < 8; ++k) crc = (crc & 0x8000u) != 0 ? ((crc << 1) ^ 0x1021u) & 0xffffu : (crc << 1) & 0xffffu;
    }
    body.push_back ((juce::uint8) (crc >> 8));
    body.push_back ((juce::uint8) (crc & 255));
    // the header every .pch2 begins with. Its first line carries the format's mark, which other programs look for
    static constexpr char mark[] = { 78, 111, 114, 100, 32, 77, 111, 100, 117, 108, 97, 114, 32, 71, 50 };
    static constexpr char format[] = " File Format 1\r\nType=Patch\r\nVersion=22\r\nInfo=BUILD 209\r\n";
    file.reset();
    file.append ("Version=", 8);
    file.append (mark, sizeof (mark));
    file.append (format, sizeof (format));                  // (with the zero that ends it)
    file.append (body.data(), body.size());
    left.removeDuplicates (false);
    return true;
}
} // namespace nordic
