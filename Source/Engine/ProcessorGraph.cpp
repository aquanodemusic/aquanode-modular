// The processor, part 5: the patch compiled into the graph the audio thread runs.
#include <set>
#include "../Modules/Core/KeylessModule.h"
#include "PluginProcessor.h"
#include "../Editor/PluginEditor.h"
#include "../Modules/Core/ModuleRegistry.h"
#include "../Modules/Core/MpeTypes.h"
#include "../Modules/Utilities/MIDI/DiscardMidiModule.h"
#include "../Modules/Utilities/Control/DawModModule.h"
#include "../Modules/Utilities/MIDI/PianoRollModule.h"
#include "../Modules/Utilities/MIDI/FruitArrangerLinks.h"
#include "PatchStateFiles.h"
#include "../Plugins/Host/HostedPlugin.h"

#include <algorithm>

using namespace aquanode;

//==============================================================================
// graph compilation: DFS topological order + back-edge (feedback) detection
//==============================================================================
void AquanodeModularAudioProcessor::rebuildGraph()
{
    purgeRetired();

    auto graph = std::make_shared<ProcessGraph>();
    graph->serial = ++graphSerial;

    const int n = (int) instances.size();

    // resolve cables to (node, socket) index edges; drop any stale ones
    struct RawEdge { int from, fromSock, to, toSock; SocketKind fromKind, toKind; bool feedback = false;
                     bool isParam = false; int paramIdx = -1; float scale = 0.0f;
                     bool absolute = false; float depth = 0.0f, minValue = 0.0f, maxValue = 1.0f;
                     float polMul = 1.0f, polAdd = 0.0f; };
    std::vector<RawEdge> rawEdges;
    std::vector<std::vector<int>> adjacency ((size_t) n);   // outgoing raw-edge indices

    auto nodeIndexOf = [this, n] (int instanceId) -> int
    {
        for (int i = 0; i < n; ++i)
            if (instances[(size_t) i]->id == instanceId)
                return i;
        return -1;
    };

    // MIDI routing is re-derived from the cables below
    for (auto& inst : instances)
    {
        inst->midiSourceIds.clear();
        inst->midiSourceReplaces = false;
        inst->keySourceIds.clear();
    }

    for (const auto& c : cables)
    {
        const int from = nodeIndexOf (c.fromModule);
        const int to = nodeIndexOf (c.toModule);
        if (from < 0 || to < 0)
            continue;

        const auto& fromDesc = instances[(size_t) from]->descriptor();
        const auto& toDesc = instances[(size_t) to]->descriptor();
        const int fromSock = fromDesc.outputIndexOf (c.fromSocket);
        const int toSock = toDesc.inputIndexOf (c.toSocket);
        if (fromSock < 0 || toSock < 0)
            continue;

        // MIDI cables are not signal flow: they only tell a generator which
        // Midi Add to listen to, so they never become audio/mod graph edges
        if (fromDesc.outputs()[(size_t) fromSock]->kind == SocketKind::Midi
            || toDesc.inputs()[(size_t) toSock]->kind == SocketKind::Midi)
        {
            auto& dstInst = *instances[(size_t) to];
            // (7.5.1) into a Key Track Midi In: only the keys that module follows - it plays no
            // notes, takes no voices and changes nothing of the routing below
            if (aquanode::isKeyMidiIn (*toDesc.inputs()[(size_t) toSock]))
            {
                if (std::find (dstInst.keySourceIds.begin(), dstInst.keySourceIds.end(), c.fromModule) == dstInst.keySourceIds.end())
                    dstInst.keySourceIds.push_back (c.fromModule);
                continue;
            }
            if (! dstInst.listensTo (c.fromModule))
                dstInst.midiSourceIds.push_back (c.fromModule);

            // one replacing source (Arp, Always Midi, Discard Midi) is enough
            // to take the played keys away from this generator
            if (instances[(size_t) from]->dsp->midiSourceReplacesInput())
                dstInst.midiSourceReplaces = true;
            continue;
        }

        RawEdge e;
        e.from = from;  e.fromSock = fromSock;
        e.to = to;      e.toSock = toSock;
        e.fromKind = fromDesc.outputs()[(size_t) fromSock]->kind;
        e.toKind = toDesc.inputs()[(size_t) toSock]->kind;

        adjacency[(size_t) from].push_back ((int) rawEdges.size());
        rawEdges.push_back (e);
    }

    // parameter-modulation cables join the same dependency graph so sources
    // are always computed before the knobs they drive (cycles -> feedback)
    for (const auto& pc : paramCables)
    {
        const int from = nodeIndexOf (pc.fromModule);
        const int to = nodeIndexOf (pc.toModule);
        if (from < 0 || to < 0)
            continue;

        const auto& fromDesc = instances[(size_t) from]->descriptor();
        const auto& toDesc = instances[(size_t) to]->descriptor();
        const int fromSock = fromDesc.outputIndexOf (pc.fromSocket);
        if (fromSock < 0)
            continue;

        int paramIdx = -1;
        float span = 0.0f;
        for (size_t i = 0; i < toDesc.params.size(); ++i)
            if (toDesc.params[i].id == pc.paramId)
            {
                paramIdx = (int) i;
                span = toDesc.params[i].maxValue - toDesc.params[i].minValue;
                break;
            }
        if (paramIdx < 0)
            continue;

        RawEdge e;
        e.from = from;  e.fromSock = fromSock;
        e.to = to;      e.toSock = 0;
        e.fromKind = fromDesc.outputs()[(size_t) fromSock]->kind;
        e.toKind = SocketKind::Modulation;
        e.isParam = true;
        e.paramIdx = paramIdx;
        e.scale = pc.depth * span;
        e.absolute = instances[(size_t) from]->dsp->drivesKnobsAbsolutely();
        e.depth = pc.depth;
        e.minValue = toDesc.params[(size_t) paramIdx].minValue;
        e.maxValue = toDesc.params[(size_t) paramIdx].maxValue;
        {
            const bool unipolarSource = fromDesc.outputs()[(size_t) fromSock]->unipolar;
            if (pc.bipolar && unipolarSource)        { e.polMul = 2.0f; e.polAdd = -1.0f; }
            else if (! pc.bipolar && ! unipolarSource) { e.polMul = 0.5f; e.polAdd = 0.5f; }
        }

        adjacency[(size_t) from].push_back ((int) rawEdges.size());
        rawEdges.push_back (e);
    }

    // Fruit Arranger (6.7.12): its lanes checked against the patch as it is now,
    // and its hidden links - into its piano rolls' Song In, onto the knobs it
    // automates (absolute: the curve is the knob's whole range). Its patterns
    // come back into it, so these links would close loops: they are read a
    // sample late (feedback) and kept out of the ordering, so the patterns'
    // cables into Lanes In stay ordinary - lined up by the compensation.
    FruitArrangerLinks arrangerLinks;
    fruitArrangerSync (*this, arrangerLinks);
    for (const auto& sl : arrangerLinks.songs)
    {
        const int from = nodeIndexOf (sl.arranger), to = nodeIndexOf (sl.roll);
        if (from < 0 || to < 0)
            continue;
        RawEdge e;
        e.from = from;  e.fromSock = instances[(size_t) from]->descriptor().outputIndexOf ("roll" + juce::String (sl.output + 1));
        e.to = to;      e.toSock = instances[(size_t) to]->descriptor().inputIndexOf ("songIn");
        if (e.fromSock < 0 || e.toSock < 0)
            continue;
        e.fromKind = e.toKind = SocketKind::Modulation;
        e.feedback = true;
        rawEdges.push_back (e);
    }
    for (const auto& kl : arrangerLinks.knobs)
    {
        const int from = nodeIndexOf (kl.arranger), to = nodeIndexOf (kl.module);
        if (from < 0 || to < 0)
            continue;
        const auto& toDesc = instances[(size_t) to]->descriptor();
        if (kl.param < 0 || kl.param >= (int) toDesc.params.size())
            continue;
        RawEdge e;
        e.from = from;  e.fromSock = instances[(size_t) from]->descriptor().outputIndexOf ("auto" + juce::String (kl.output + 1));
        e.to = to;      e.toSock = 0;
        if (e.fromSock < 0)
            continue;
        e.fromKind = e.toKind = SocketKind::Modulation;
        e.isParam = true;
        e.paramIdx = kl.param;
        e.absolute = true;
        e.depth = 1.0f;
        e.minValue = toDesc.params[(size_t) kl.param].minValue;
        e.maxValue = toDesc.params[(size_t) kl.param].maxValue;
        e.scale = e.maxValue - e.minValue;
        e.feedback = true;
        rawEdges.push_back (e);
    }

    // AudioReroute: every Reroute Send feeds the Reroute Returns of its bus
    // through their hidden bus sockets, as if a cable ran between them - so a
    // Return is worked out after its Send, and one that feeds back into its
    // own Send becomes a feedback edge (one sample late) like any loop
    for (int s = 0; s < n; ++s)
    {
        auto& send = *instances[(size_t) s];
        if (! send.dsp->isRerouteSend() || send.dsp->rerouteBus() < 0)
            continue;
        const int fromSock = send.descriptor().outputIndexOf ("busOut");
        if (fromSock < 0)
            continue;
        for (int r = 0; r < n; ++r)
        {
            auto& ret = *instances[(size_t) r];
            if (r == s || ret.dsp->isRerouteSend() || ret.dsp->rerouteBus() != send.dsp->rerouteBus())
                continue;
            const int toSock = ret.descriptor().inputIndexOf ("busIn");
            if (toSock < 0)
                continue;
            RawEdge e;
            e.from = s;  e.fromSock = fromSock;
            e.to = r;    e.toSock = toSock;
            e.fromKind = SocketKind::Audio;
            e.toKind = SocketKind::Audio;
            adjacency[(size_t) s].push_back ((int) rawEdges.size());
            rawEdges.push_back (e);
        }
    }

    // iterative DFS: reverse postorder = topological order for forward edges;
    // any edge into a "gray" (on-stack) node closes a cycle -> feedback edge
    enum : char { White = 0, Gray, Black };
    std::vector<char> colour ((size_t) n, White);
    std::vector<int> postorder;
    postorder.reserve ((size_t) n);

    for (int start = 0; start < n; ++start)
    {
        if (colour[(size_t) start] != White)
            continue;

        std::vector<std::pair<int, size_t>> stack;   // (node, next child index)
        stack.emplace_back (start, 0);
        colour[(size_t) start] = Gray;

        while (! stack.empty())
        {
            auto& [node, child] = stack.back();
            if (child < adjacency[(size_t) node].size())
            {
                const int edgeIdx = adjacency[(size_t) node][child++];
                const int target = rawEdges[(size_t) edgeIdx].to;

                if (colour[(size_t) target] == White)
                {
                    colour[(size_t) target] = Gray;
                    stack.emplace_back (target, 0);
                }
                else if (colour[(size_t) target] == Gray)
                {
                    rawEdges[(size_t) edgeIdx].feedback = true;   // back edge
                }
                // Black: forward/cross edge - fine
            }
            else
            {
                colour[(size_t) node] = Black;
                postorder.push_back (node);
                stack.pop_back();
            }
        }
    }

    // (7.6.0, Nordic) rings of doubled modules with sound going round in them: their nodes
    // are put next to each other, to be worked out by halves
    std::vector<int> ringOf ((size_t) n, -1);
    {
        std::vector<const KeylessModule*> own ((size_t) n, nullptr);
        bool any = false;
        for (int i = 0; i < n; ++i) if (const auto* k = dynamic_cast<const KeylessModule*> (instances[(size_t) i]->dsp.get()); k != nullptr && k->runsByHalves()) { own[(size_t) i] = k; any = true; }
        bool looped = false;
        for (const auto& e : rawEdges) looped = looped || (e.feedback && ! e.isParam && own[(size_t) e.from] != nullptr && own[(size_t) e.to] != nullptr);
        if (any && looped)
        {
            // what hangs together both ways (Tarjan, without recursion)
            std::vector<int> index ((size_t) n, -1), low ((size_t) n, 0), part ((size_t) n, -1), waiting;
            std::vector<char> on ((size_t) n, 0);
            int counter = 0, parts = 0;
            for (int start = 0; start < n; ++start)
            {
                if (index[(size_t) start] >= 0) continue;
                std::vector<std::pair<int, size_t>> stack { { start, 0 } };
                index[(size_t) start] = low[(size_t) start] = counter++; waiting.push_back (start); on[(size_t) start] = 1;
                while (! stack.empty())
                {
                    const int at = stack.back().first;
                    if (stack.back().second < adjacency[(size_t) at].size())
                    {
                        const int to = rawEdges[(size_t) adjacency[(size_t) at][stack.back().second++]].to;
                        if (index[(size_t) to] < 0) { index[(size_t) to] = low[(size_t) to] = counter++; waiting.push_back (to); on[(size_t) to] = 1; stack.push_back ({ to, 0 }); }
                        else if (on[(size_t) to]) low[(size_t) at] = juce::jmin (low[(size_t) at], index[(size_t) to]);
                        continue;
                    }
                    if (low[(size_t) at] == index[(size_t) at])
                    {
                        for (int x = -1; x != at;) { x = waiting.back(); waiting.pop_back(); on[(size_t) x] = 0; part[(size_t) x] = parts; }
                        ++parts;
                    }
                    stack.pop_back();
                    if (! stack.empty()) low[(size_t) stack.back().first] = juce::jmin (low[(size_t) stack.back().first], low[(size_t) at]);
                }
            }
            // where sound goes: out of what always makes it, and on through whatever it reaches
            std::vector<char> sounds ((size_t) n, 0);
            for (int i = 0; i < n; ++i) if (own[(size_t) i] == nullptr || own[(size_t) i]->alwaysSounds()) sounds[(size_t) i] = 1;
            for (bool changed = true; changed;)
            {
                changed = false;
                for (const auto& e : rawEdges)
                    if (! e.isParam && sounds[(size_t) e.from] && ! sounds[(size_t) e.to] && e.fromKind == SocketKind::Audio) { sounds[(size_t) e.to] = 1; changed = true; }
            }
            std::vector<char> good ((size_t) parts, 0), whole ((size_t) parts, 1);
            for (const auto& e : rawEdges)
                if (part[(size_t) e.from] == part[(size_t) e.to] && ! e.isParam && e.feedback && sounds[(size_t) e.from]) good[(size_t) part[(size_t) e.from]] = 1;
            for (int i = 0; i < n; ++i) if (own[(size_t) i] == nullptr) whole[(size_t) part[(size_t) i]] = 0;
            for (int i = 0; i < n; ++i) if (good[(size_t) part[(size_t) i]] && whole[(size_t) part[(size_t) i]]) ringOf[(size_t) i] = part[(size_t) i];

            // the order again, with each ring in one piece
            std::vector<int> place ((size_t) n, 0), head ((size_t) n), left ((size_t) n, 0), firstOf ((size_t) parts, -1);
            for (int k = 0; k < n; ++k) place[(size_t) postorder[(size_t) (n - 1 - k)]] = k;
            for (int k = 0; k < n; ++k)
            {
                const int i = postorder[(size_t) (n - 1 - k)];
                if (ringOf[(size_t) i] >= 0) { auto& f = firstOf[(size_t) ringOf[(size_t) i]]; if (f < 0) f = i; head[(size_t) i] = f; } else head[(size_t) i] = i;
            }
            for (const auto& e : rawEdges) if (! e.feedback && head[(size_t) e.from] != head[(size_t) e.to]) ++left[(size_t) head[(size_t) e.to]];
            std::set<std::pair<int, int>> ready;
            for (int i = 0; i < n; ++i) if (head[(size_t) i] == i && left[(size_t) i] == 0) ready.insert ({ place[(size_t) i], i });
            std::vector<int> again;
            while (! ready.empty())
            {
                const int h = ready.begin()->second;
                ready.erase (ready.begin());
                std::vector<int> members;
                for (int k = 0; k < n; ++k) if (const int i = postorder[(size_t) (n - 1 - k)]; head[(size_t) i] == h) members.push_back (i);
                again.insert (again.end(), members.begin(), members.end());
                for (const auto& e : rawEdges)
                    if (! e.feedback && head[(size_t) e.from] == h && head[(size_t) e.to] != h && --left[(size_t) head[(size_t) e.to]] == 0)
                        ready.insert ({ place[(size_t) head[(size_t) e.to]], head[(size_t) e.to] });
            }
            if ((int) again.size() == n) { std::reverse (again.begin(), again.end()); postorder = std::move (again); }
            else std::fill (ringOf.begin(), ringOf.end(), -1);       // (cannot be: then as ever)
        }
    }

    // topological order = reverse postorder
    std::vector<int> orderPosition ((size_t) n, 0);
    graph->nodes.reserve ((size_t) n);
    for (auto it = postorder.rbegin(); it != postorder.rend(); ++it)
    {
        orderPosition[(size_t) *it] = (int) graph->nodes.size();
        graph->nodes.push_back (instances[(size_t) *it]);
    }

    graph->incoming.assign ((size_t) n, {});
    graph->incomingParams.assign ((size_t) n, {});

    // ---- resolve voice lanes -------------------------------------------------
    // PerVoice modules are always per-voice; Flexible modules become per-voice
    // when ANY source feeding them is per-voice (an osc->filter chain runs one
    // filter per note; a reverb->volume chain stays global). Iterate to a
    // fixpoint since flags only ever flip global -> per-voice.
    // (7.0.2) worked out on the side and written to the modules only where a lane really
    // changes: the audio thread plays the modules on meanwhile, and saw a module's lane
    // flicker (reset, then worked out again) while a patch was being changed
    std::vector<char> lane (instances.size(), 0);
    for (size_t i = 0; i < instances.size(); ++i)
        lane[i] = instances[i]->dsp->voiceMode() == VoiceMode::PerVoice;

    //
    // Except where a global AUDIO signal comes in too (a Delay after one
    // synth, met by another synth at a Polyphony Sum): run per voice, that
    // module would get the global audio added to every voice - once per
    // sounding voice, and not at all while none of its own voices sounds (a
    // patch went silent once its other Piano Rolls were emptied). Such a
    // module is where the voices are summed: it stays in the global lane.
    // (Modulation from the global lane - an LFO into a filter's cutoff input -
    // still reaches every voice.)
    auto globalAudioInto = [&] (int to)
    {
        for (const auto& e : rawEdges)
            if (! e.isParam && e.to == to && e.fromKind == SocketKind::Audio && e.toKind == SocketKind::Audio
                && ! lane[(size_t) e.from])
                return true;
        return false;
    };
    // Free-running sources (the LFOs, see freeRunsWhenGlobal) start in the
    // global lane and only go per voice once something they feed - or
    // something feeding them - runs per voice: an LFO on an oscillator's knob
    // still restarts with every note, an LFO on a 303's cutoff or a delay's
    // time now moves it whether or not a voice is playing.
    for (size_t i = 0; i < instances.size(); ++i)
        if (lane[i] && instances[i]->dsp->freeRunsWhenGlobal())
            lane[i] = 0;

    // (7.6.0, Nordic) parts of the patch that no key plays - drones, sequences - run in
    // the global lane as a whole (KeylessModule.h)
    {
        std::vector<const KeylessModule*> own (instances.size(), nullptr);
        std::vector<int> part (instances.size());
        for (size_t i = 0; i < part.size(); ++i) { part[i] = (int) i; own[i] = dynamic_cast<const KeylessModule*> (instances[i]->dsp.get()); }
        const KeylessModule* one = nullptr;      // (the card that says how they are played)
        for (const auto* k : own) if (k != nullptr && k->isVoiceCard()) one = k;
        for (size_t i = 0; i < own.size(); ++i) if (own[i] != nullptr) const_cast<KeylessModule*> (own[i])->followOne (one);
        auto root = [&part] (int i) { while (part[(size_t) i] != i) i = part[(size_t) i] = part[(size_t) part[(size_t) i]]; return i; };
        auto meets = [&] (int i) { return own[(size_t) i] != nullptr ? own[(size_t) i]->meetsLanes() : instances[(size_t) i]->dsp->voiceMode() == VoiceMode::Global; };
        std::vector<juce::uint32> cables (instances.size(), 0u);
        for (const auto& e : rawEdges)
        {
            if (e.isParam) continue;
            if (e.toSock >= 0 && e.toSock < 32) cables[(size_t) e.to] |= 1u << e.toSock;
            if (! meets (e.from) && ! meets (e.to)) part[(size_t) root (e.from)] = root (e.to);
        }
        std::vector<char> keyed (instances.size(), 0);
        auto free = [&] (size_t i) { return own[i] != nullptr && ! instances[i]->dsp->freeRunsWhenGlobal() && ! own[i]->needsKeys (cables[i]); };
        for (size_t i = 0; i < instances.size(); ++i)
            if (lane[i] && ! free (i)) keyed[(size_t) root ((int) i)] = 1;
        for (size_t i = 0; i < instances.size(); ++i)
            if (lane[i] && free (i) && ! keyed[(size_t) root ((int) i)]) lane[i] = 0;
    }

    for (bool settled = false; ! settled;)
    {
        for (bool changed = true; changed;)
        {
            changed = false;
            for (const auto& e : rawEdges)
            {
                if (e.isParam)
                    continue;   // knob modulation is global; it never changes lanes
                if (lane[(size_t) e.from] && ! lane[(size_t) e.to]
                    && instances[(size_t) e.to]->dsp->voiceMode() == VoiceMode::Flexible && ! globalAudioInto (e.to))
                {
                    lane[(size_t) e.to] = 1;
                    changed = true;
                }
            }
        }

        settled = true;
        for (const auto& e : rawEdges)
        {
            auto& src = lane[(size_t) e.from];
            auto& dst = lane[(size_t) e.to];
            const bool srcFree = ! src && instances[(size_t) e.from]->dsp->freeRunsWhenGlobal();
            const bool dstFree = ! dst && instances[(size_t) e.to]->dsp->freeRunsWhenGlobal();
            if (srcFree && dst)       { src = 1; settled = false; }
            else if (dstFree && src)  { dst = 1; settled = false; }
        }
    }

    for (size_t i = 0; i < instances.size(); ++i)
        if (instances[i]->perVoice != (lane[i] != 0))
            instances[i]->perVoice = lane[i] != 0;

    // a lane flip leaves stale state in the other lane's buffers - full refresh
    bool anyLaneChanged = false;
    for (const auto& inst : instances)
    {
        auto it = lastResolvedLanes.find (inst->id);
        if (it != lastResolvedLanes.end() && it->second != inst->perVoice)
            anyLaneChanged = true;
    }
    lastResolvedLanes.clear();
    for (const auto& inst : instances)
        lastResolvedLanes[inst->id] = inst->perVoice;
    if (anyLaneChanged)
        resetAllPending.store (true, std::memory_order_release);

    // reset connection flags, then set from live edges
    for (auto& inst : instances)
        for (int i = 0; i < 8; ++i)
            inst->dsp->setInputConnected (i, false);

    // (6.9.12) the knobs with a cable onto them, and the default MPE map: an MPE
    // module with Ignore Default MPE Map on takes what it cables into a sound
    // source (straight, or through modulation utilities on the way) away from
    // that source's own use of it - bend, pressure, Slide
    {
        std::vector<juce::uint64> cabled (instances.size(), 0);
        std::vector<int> mpeOff (instances.size(), 0);
        for (const auto& e : rawEdges)
            if (e.isParam && e.paramIdx >= 0 && e.paramIdx < 64)
                cabled[(size_t) e.to] |= (juce::uint64) 1 << e.paramIdx;
        auto isSoundSource = [this] (int i)
        {
            const auto& d = instances[(size_t) i]->descriptor();
            return d.section == ModuleSection::Oscillator;
        };
        for (size_t m = 0; m < instances.size(); ++m)
        {
            auto& mi = *instances[m];
            if (mi.descriptor().typeId != "util.mpe")
                continue;
            int taken = 0;
            if (mi.dsp->getParameter ("ignoreDefault") > 0.5f)
                for (int sock = 0; sock < 3; ++sock)   // Slide Out, Press Out, Bend Out
                {
                    const int bit = sock == 0 ? SynthModule::kMpeSlide : sock == 1 ? SynthModule::kMpePressure : SynthModule::kMpeBend;
                    std::vector<char> seen (instances.size(), 0);
                    std::vector<int> queue;
                    for (const auto& e : rawEdges)
                        if (e.from == (int) m && e.fromSock == sock) queue.push_back (e.to);
                    for (size_t qi = 0; qi < queue.size(); ++qi)
                    {
                        const int at = queue[qi];
                        if (seen[(size_t) at]) continue;
                        seen[(size_t) at] = 1;
                        if (isSoundSource (at)) { mpeOff[(size_t) at] |= bit; taken |= bit; continue; }
                        const auto& d = instances[(size_t) at]->descriptor();
                        if (d.section != ModuleSection::Utility || d.typeId == "io.audioOut")
                            continue;   // (an effect or a filter after a synth steers no notes)
                        for (const auto& e : rawEdges)
                            if (e.from == at) queue.push_back (e.to);
                    }
                }
            mi.dsp->setMpeTakenOver (taken);
        }
        for (size_t i = 0; i < instances.size(); ++i)
        {
            instances[i]->dsp->setCabledParams (cabled[i]);
            instances[i]->dsp->setMpeDefaultsOff (mpeOff[i]);
        }
    }

    // (6.9.14) section cards: each engine gets the cards chained into it (up the
    // chain of Link cables, cards only)
    for (size_t i = 0; i < instances.size(); ++i)
    {
        if (! instances[i]->dsp->takesCardLinks())
            continue;
        std::vector<std::shared_ptr<SynthModule::CardLink>> found;
        std::vector<char> seen (instances.size(), 0);
        std::vector<int> queue;
        for (const auto& e : rawEdges)
            if (! e.isParam && e.to == (int) i) queue.push_back (e.from);
        for (size_t qi = 0; qi < queue.size(); ++qi)
        {
            const int at = queue[qi];
            if (at < 0 || at >= (int) instances.size() || seen[(size_t) at]) continue;
            seen[(size_t) at] = 1;
            auto link = instances[(size_t) at]->dsp->cardLink();
            if (link == nullptr) continue;
            found.push_back (std::move (link));
            for (const auto& e : rawEdges)
                if (! e.isParam && e.to == at) queue.push_back (e.from);
        }
        instances[i]->dsp->setCardLinks (std::move (found));
    }

    std::vector<juce::uint32> borderIn (instances.size(), 0u), borderOut (instances.size(), 0u);   // (Nordic, see below)
    for (const auto& e : rawEdges)
    {
        if (e.isParam)
        {
            CompiledParamEdge pe;
            pe.srcNode = orderPosition[(size_t) e.from];
            pe.srcSock = e.fromSock;
            pe.paramIdx = e.paramIdx;
            pe.scale = e.scale;
            pe.feedback = e.feedback;
            pe.absolute = e.absolute;
            pe.absoluteSource = e.absolute ? instances[(size_t) e.from]->dsp.get() : nullptr;
            pe.depth = e.depth;
            pe.minValue = e.minValue;
            pe.maxValue = e.maxValue;
            pe.polMul = e.polMul;
            pe.polAdd = e.polAdd;
            graph->incomingParams[(size_t) orderPosition[(size_t) e.to]].push_back (pe);
            continue;
        }

        CompiledEdge ce;
        ce.srcNode = orderPosition[(size_t) e.from];
        ce.srcSock = e.fromSock;
        ce.dstSock = e.toSock;
        ce.feedback = e.feedback;

        if (e.fromKind == SocketKind::Audio && e.toKind == SocketKind::Modulation)
            ce.conversion = EdgeConversion::AudioToMod;
        else if (e.fromKind == SocketKind::Modulation && e.toKind == SocketKind::Audio)
            ce.conversion = EdgeConversion::ModToAudio;
        else if (e.fromKind == SocketKind::Modulation)
            ce.conversion = EdgeConversion::ModToMod;
        else
            ce.conversion = EdgeConversion::Direct;

        if (e.fromKind == SocketKind::Audio && e.toKind == SocketKind::Audio
            && instances[(size_t) e.from]->descriptor().findParam ("outTrim") != nullptr)
            ce.trimSrc = instances[(size_t) e.from]->dsp.get();

        // (7.6.0) Nordic, at twice the rate: between two of them both samples of the cable go
        // over untouched, whatever the sockets' kinds; audio across the border takes the second bank
        {
            const auto& from = *instances[(size_t) e.from];
            const auto& to = *instances[(size_t) e.to];
            const bool fromTwice = from.dsp->runsDoubled(), toTwice = to.dsp->runsDoubled();
            if (fromTwice && toTwice)
                ce.conversion = EdgeConversion::Direct;
            else if (fromTwice && e.toKind == SocketKind::Audio)
            {
                if (e.fromSock < 32) borderOut[(size_t) e.from] |= 1u << e.fromSock;
                ce.srcSock += from.numOut / 2;
                ce.conversion = EdgeConversion::Direct;
            }
            else if (fromTwice)
                ce.conversion = EdgeConversion::AudioToMod;      // (the mean of the two)
            else if (toTwice && e.fromKind == SocketKind::Audio)
            {
                if (e.toSock < 32) borderIn[(size_t) e.to] |= 1u << e.toSock;
                ce.dstSock += to.numIn / 2;
                ce.conversion = EdgeConversion::Direct;
            }
            else if (toTwice)
                ce.conversion = EdgeConversion::ModToAudio;      // (held for both)
        }

        if (ce.feedback && e.fromKind == SocketKind::Audio && e.toKind == SocketKind::Audio)
        {
            ce.loopIndex = (int) graph->loops.size();
            graph->loops.emplace_back();
        }

        graph->incoming[(size_t) orderPosition[(size_t) e.to]].push_back (ce);
        instances[(size_t) e.to]->dsp->setInputConnected (e.toSock, true);
    }

    for (size_t i = 0; i < instances.size(); ++i)
        if (instances[i]->dsp->runsDoubled())
            instances[i]->dsp->setDoubledBorders (borderIn[i], borderOut[i]);

    // (7.5.5) every socket with a cable in it, for the cards whose sockets come and go
    for (const auto& inst : instances)
    {
        juce::uint32 in = 0, out = 0;
        for (const auto& c : cables)
        {
            if (c.toModule == inst->id)
                if (const int k = inst->descriptor().inputIndexOf (c.toSocket); k >= 0 && k < 32) in |= 1u << k;
            if (c.fromModule == inst->id)
                if (const int k = inst->descriptor().outputIndexOf (c.fromSocket); k >= 0 && k < 32) out |= 1u << k;
        }
        inst->dsp->setConnectedSockets (in, out);
    }

    // DAW Mod slot assignment. A module keeps the slot it already claimed
    // (saved with the patch), so deleting one DAW Mod never re-points another
    // one's automation lane. Only genuinely unclaimed modules take free slots,
    // in creation order; anything past the 24th gets none and stays silent.
    {
        static_assert (DawModModule::kMaxSlots == (int) std::tuple_size<decltype (dawModParams)>::value, "one host parameter per slot");
        bool taken[DawModModule::kMaxSlots] = {};
        std::vector<DawModModule*> unclaimed;

        for (const auto& inst : instances)
        {
            auto* dm = dynamic_cast<DawModModule*> (inst->dsp.get());
            if (dm == nullptr)
                continue;

            const int want = (int) dm->getParameter ("slot");
            if (want >= 0 && want < DawModModule::kMaxSlots && ! taken[want])
            {
                taken[want] = true;
                dm->setSlot (want);
            }
            else
            {
                unclaimed.push_back (dm);   // new, or its slot was taken by a clone
            }
        }

        for (auto* dm : unclaimed)
        {
            int slot = -1;
            for (int i = 0; i < DawModModule::kMaxSlots; ++i)
                if (! taken[i])
                {
                    slot = i;
                    taken[i] = true;
                    break;
                }

            dm->setSlot (slot);
            dm->setParameter ("slot", (float) slot);   // remember the claim
        }
    }

    // ---- MIDI routing, frozen into the graph for the audio thread --------
    // Every module with a Midi Out is a stream. A "note consumer" turns
    // notes into sound: it has a Midi In and no Midi Out (generators, the
    // drums, Noise). A "processor" has both (Midi Add, Discard Midi, Arp) or
    // listens to the keys with no input at all (Keyboard Midi). Streams flow
    // from module to module along the MIDI cables, through any number of
    // processors, and fan out to as many listeners as are patched.
    auto isNoteConsumer = [] (const ModuleInstance& inst)
    {
        bool hasMidiIn = false, hasMidiOut = false;
        for (const auto& sk : inst.descriptor().sockets)
            if (sk.kind == SocketKind::Midi && ! aquanode::isKeyMidiIn (sk))   // (7.5.1: Key Track's Midi In plays nothing)
                (sk.direction == SocketDirection::Input ? hasMidiIn : hasMidiOut) = true;
        return hasMidiIn && ! hasMidiOut;
    };

    graph->midi.resize (graph->nodes.size());
    for (size_t i = 0; i < graph->nodes.size(); ++i)
    {
        const auto& inst = *graph->nodes[i];
        auto& r = graph->midi[i];
        r.sources = inst.midiSourceIds;

        // anything patched into a Midi In replaces the played keys there
        r.replaces = ! r.sources.empty();

        // Generators (Add Midi In) are always gated. Modules that grew a
        // plain "Midi In" (drums, Noise, Droplets) only once it is patched:
        // unpatched they follow every voice exactly as they always did.
        const auto& desc = inst.descriptor();
        r.gated = desc.inputIndexOf ("addMidiIn") >= 0
               || (desc.inputIndexOf ("midiIn") >= 0 && ! r.sources.empty());
        // a drum in the global lane takes notes as hits: those of the stream
        // patched into its Midi In, or - with that empty - the played keys,
        // for the trigger-driven ones (a note is a trigger, alongside Trig In)
        // (and the gate-driven ones - Droplets: a held key runs a stream of drips)
        const bool keysHit = r.sources.empty() && (desc.inputIndexOf ("trigIn") >= 0 || desc.inputIndexOf ("gateIn") >= 0 || [&inst] { const auto* k = dynamic_cast<const KeylessModule*> (inst.dsp.get()); return k != nullptr && k->keysReachGlobalLane(); }());
        r.hitsInGlobalLane = ! inst.perVoice && inst.dsp->acceptsGlobalMidiNotes()
                          && (! r.sources.empty() || keysHit);
        r.raw = inst.dsp->wantsRawMidi();
        if (graph->rawTakesMpe.size() < graph->nodes.size())
            graph->rawTakesMpe.resize (graph->nodes.size(), 0);
        graph->rawTakesMpe[i] = r.raw && aquanode::playsMpe (desc.typeId) ? 1 : 0;

        if (r.raw)
        {
            graph->rawNodes.push_back ((int) i);
            if (r.sources.empty() && inst.dsp->playedKeysReachRawMidi (desc))
                graph->keyboardRawNodes.push_back ((int) i);
        }
    }

    // A chain played only by MIDI streams keeps to them. The modules of a
    // per-voice chain that have no Midi In of their own (ADSR, filters, VCA,
    // Polyphony Sum...) follow every voice, so the played keys used to reach
    // a chain driven by an Arp or a Piano Roll too: its envelopes opened for
    // them (heard wherever they move a knob in the global lane) and its
    // Polyphony Sum counted them and pulled the level down. Now, when every
    // module of a per-voice chain that takes notes listens to a stream (none
    // to the keys), the rest of that chain follows those streams alone.
    {
        const int numNodes = (int) graph->nodes.size();
        std::vector<int> parent ((size_t) numNodes);
        for (int k = 0; k < numNodes; ++k) parent[(size_t) k] = k;
        std::function<int (int)> find = [&] (int k) { return parent[(size_t) k] == k ? k : (parent[(size_t) k] = find (parent[(size_t) k])); };
        for (const auto& e : rawEdges)
        {
            const int a = orderPosition[(size_t) e.from], b = orderPosition[(size_t) e.to];
            if (graph->nodes[(size_t) a]->perVoice && graph->nodes[(size_t) b]->perVoice)
                parent[(size_t) find (a)] = find (b);
        }

        auto takesNotes = [] (const ModuleInstance& inst)
        {
            for (const auto& sk : inst.descriptor().sockets)
                if (sk.kind == SocketKind::Midi && sk.direction == SocketDirection::Input && ! aquanode::isKeyMidiIn (sk))
                    return true;
            return false;
        };

        // per chain: does anything in it take the keys, and which streams
        std::map<int, bool> chainHasKeys;
        std::map<int, std::vector<int>> chainStreams;
        for (int k = 0; k < numNodes; ++k)
        {
            const auto& inst = *graph->nodes[(size_t) k];
            if (! inst.perVoice || ! takesNotes (inst))
                continue;
            const int root = find (k);
            const auto& src = graph->midi[(size_t) k].sources;
            if (src.empty())
                chainHasKeys[root] = true;
            for (int id : src)
                if (std::find (chainStreams[root].begin(), chainStreams[root].end(), id) == chainStreams[root].end())
                    chainStreams[root].push_back (id);
        }
        for (int k = 0; k < numNodes; ++k)
        {
            const auto& inst = *graph->nodes[(size_t) k];
            if (! inst.perVoice || takesNotes (inst))
                continue;
            const int root = find (k);
            if (chainHasKeys[root] || chainStreams[root].empty())
                continue;
            auto& r = graph->midi[(size_t) k];
            r.followsChain = true;
            r.sources = chainStreams[root];
            r.gated = true;     // silent on the voices of the keys and of other streams
        }
    }

    // one stream per module with a Midi Out
    for (const auto& inst : graph->nodes)
    {
        bool hasMidiOut = false;
        for (const auto& sk : inst->descriptor().sockets)
            if (sk.kind == SocketKind::Midi && sk.direction == SocketDirection::Output)
                hasMidiOut = true;
        if (hasMidiOut)
            graph->streams.push_back ({ inst->id, false, {} });
    }

    auto streamOf = [&graph] (int id) -> MidiStream*
    {
        for (auto& st : graph->streams)
            if (st.sourceId == id)
                return &st;
        return nullptr;
    };

    for (size_t i = 0; i < graph->nodes.size(); ++i)
    {
        const auto& inst = *graph->nodes[i];
        const bool raw = graph->midi[i].raw;
        const bool consumer = ! raw && isNoteConsumer (inst);
        const bool processor = ! raw && inst.dsp->isMidiProcessor();

        for (int src : graph->midi[i].sources)
            if (auto* st = streamOf (src))
            {
                if (raw && src != inst.id)
                    st->rawListeners.push_back ((int) i);
                else if (consumer)
                    st->hasConsumers = true;
                else if (processor && src != inst.id)
                    st->processors.push_back ((int) i);
            }

        if (processor && graph->midi[i].sources.empty())
            graph->keyboardProcessors.push_back ((int) i);
    }

    // (7.5.1) Key Track's Midi In: each stream hands its notes to the modules listening there
    for (size_t i = 0; i < graph->nodes.size(); ++i)
    {
        const auto& inst = *graph->nodes[i];
        auto& k = inst.dsp->keyIn;
        int n = 0;
        for (int src : inst.keySourceIds)
            if (auto* st = streamOf (src))
            {
                st->keyListeners.push_back ((int) i);
                if (n < aquanode::SynthModule::KeyIn::kSources) k.sources[n++] = src;
            }
        k.numSources = n;
        if (n == 0) k.allOff();
        k.patched = n > 0;
    }

    // MIDI cables may be patched in a loop (Midi Add A -> B -> A); a note
    // would then circle forever. The loop is broken at its closing cable,
    // found by a depth-first walk over the processor links.
    {
        std::map<int, int> state;   // instance id -> 0 unvisited, 1 on stack, 2 done
        std::function<void (int)> visit = [&] (int id)
        {
            state[id] = 1;
            if (auto* st = streamOf (id))
            {
                auto& procs = st->processors;
                for (size_t k = 0; k < procs.size();)
                {
                    const int target = graph->nodes[(size_t) procs[k]]->id;
                    if (state[target] == 1)
                    {
                        procs.erase (procs.begin() + (long) k);   // closes a loop: dropped
                        continue;
                    }
                    if (state[target] == 0)
                        visit (target);
                    ++k;
                }
            }
            state[id] = 2;
        };
        // walk from where notes are born first (drivers, keyboard-fed
        // processors - anything with an empty Midi In), so the cable that is
        // dropped is the one closing the loop, not one a note needs on its way
        for (int pass = 0; pass < 2; ++pass)
            for (size_t i = 0; i < graph->nodes.size(); ++i)
            {
                const int id = graph->nodes[i]->id;
                const bool root = graph->midi[i].sources.empty();
                if ((pass == 0) == root && streamOf (id) != nullptr && state[id] == 0)
                    visit (id);
            }
    }

    // does a stream end up anywhere audible (or followed by a Key Track Midi In), directly or down a chain?
    std::map<int, int> reachMemo;   // 0 unknown, 1 yes, 2 no
    std::function<bool (int)> reaches = [&] (int id) -> bool
    {
        if (reachMemo[id] != 0)
            return reachMemo[id] == 1;
        reachMemo[id] = 2;   // provisional, guards any leftover cycle
        bool result = false;
        if (const auto* st = streamOf (id))
        {
            // (7.5.1) a Key Track Midi In listening counts too: an Arp or a Piano Roll whose notes only
            // tune effects (a Graphic 7 EQ, a Comb Filter) has to run as much as one playing a synth
            result = st->hasConsumers || ! st->rawListeners.empty() || ! st->keyListeners.empty();
            for (int p : st->processors)
                result = reaches (graph->nodes[(size_t) p]->id) || result;
        }
        reachMemo[id] = result ? 1 : 2;
        return result;
    };

    // ---- tempo per lane (6.9.10). Which Tempo module each module follows
    // (tempoSource; -1 = the patch's BPM):
    //  1. its own Tempo In, patched (one cable: a new one replaces the old);
    //  2. else the lane it is in: the first of its inputs, top to bottom,
    //     whose cable (audio, modulation or MIDI) comes from a module that
    //     follows a Tempo - so the nearest Tempo In upstream wins, and where
    //     lanes meet the top input decides;
    //  3. else the lane it feeds (a clock, an LFO, a Piano Roll with no Tempo
    //     In): the first module it is cabled into (knob cables too) that
    //     follows a Tempo - from the end of a chain back; not passed on.
    // A Tempo whose Tempo Out is patched leaves the patch's BPM alone.
    {
        const size_t nn = graph->nodes.size();
        graph->tempoInNode.assign (nn, -1);
        graph->tempoInSock.assign (nn, 0);
        graph->tempoOutPatched.assign (nn, 0);
        graph->tempoSource.assign (nn, -1);
        graph->tempoOutSock.assign (nn, -1);
        for (size_t ni = 0; ni < nn; ++ni)
            graph->tempoOutSock[ni] = graph->nodes[ni]->descriptor().outputIndexOf ("tempoOut");

        auto nodeOfId = [&] (int id) -> int
        {
            for (size_t k = 0; k < nn; ++k)
                if (graph->nodes[k]->id == id) return (int) k;
            return -1;
        };
        struct Link { int from, to, order; bool signal; };
        std::vector<Link> links;
        for (const auto& c : cables)
        {
            const int a = nodeOfId (c.fromModule), b = nodeOfId (c.toModule);
            if (a < 0 || b < 0) continue;
            if (c.toSocket == "tempoIn")
            {
                if (graph->tempoOutSock[(size_t) a] >= 0 && c.fromSocket == "tempoOut" && graph->tempoInNode[(size_t) b] < 0)
                {
                    graph->tempoInNode[(size_t) b] = a;
                    graph->tempoInSock[(size_t) b] = graph->tempoOutSock[(size_t) a];
                    graph->tempoSource[(size_t) b] = a;
                    graph->tempoOutPatched[(size_t) a] = 1;
                }
                continue;
            }
            links.push_back ({ a, b, graph->nodes[(size_t) b]->descriptor().inputIndexOf (c.toSocket), true });
        }
        for (const auto& pc : paramCables)
        {
            const int a = nodeOfId (pc.fromModule), b = nodeOfId (pc.toModule);
            if (a >= 0 && b >= 0)
                links.push_back ({ a, b, 1 << 20, false });
        }
        std::stable_sort (links.begin(), links.end(), [] (const Link& x, const Link& y) { return x.order < y.order; });

        auto downstream = [&]
        {
            for (bool changed = true; changed;)
            {
                changed = false;
                for (size_t ni = 0; ni < nn; ++ni)
                {
                    if (graph->tempoSource[ni] >= 0) continue;
                    for (const auto& l : links)
                        if (l.signal && l.to == (int) ni && graph->tempoSource[(size_t) l.from] >= 0)
                        {
                            graph->tempoSource[ni] = graph->tempoSource[(size_t) l.from];
                            changed = true;
                            break;
                        }
                }
            }
        };
        downstream();
        // 3. what still follows no Tempo looks downstream (last node first, so
        // a chain of sources - a Clock into a Step Seq into a synth - follows
        // the lane at its end); nothing more is passed on from there
        for (bool changed = true; changed;)
        {
            changed = false;
            for (size_t k = nn; k-- > 0;)
            {
                if (graph->tempoSource[k] >= 0 || graph->tempoOutSock[k] >= 0) continue;   // (not a Tempo itself)
                int best = -1, bestTo = 1 << 30;
                for (const auto& l : links)
                    if (l.from == (int) k && graph->tempoSource[(size_t) l.to] >= 0 && l.to < bestTo)
                    {
                        best = graph->tempoSource[(size_t) l.to];
                        bestTo = l.to;
                    }
                if (best >= 0) { graph->tempoSource[k] = best; changed = true; }
            }
        }
    }

    // MIDI note drivers (Arp, Always Midi, Piano Roll) get ticked every
    // sample when their notes reach something that sounds - or always, for
    // the ones whose clock should run regardless (a Piano Roll's playhead)
    for (const auto& inst : graph->nodes)
        if (inst->dsp->isMidiNoteDriver() && (reaches (inst->id) || inst->dsp->runsWithoutListeners()))
            graph->midiDrivers.push_back ({ inst->id, inst->dsp.get() });

    for (const auto& inst : graph->nodes)
        if (inst->perVoice && inst->dsp->canHoldVoicesOpen())
            graph->voiceHolders.push_back (inst->dsp.get());

    // CPU / RAM modules: their chains, everything upstream of them
    for (size_t ni = 0; ni < graph->nodes.size(); ++ni)
    {
        if (! graph->nodes[ni]->dsp->isCpuMeter())
            continue;
        ProcessGraph::CpuMeterRef ref;
        ref.node = (int) ni;
        ref.dsp = graph->nodes[ni]->dsp.get();
        ref.connected = ! graph->incoming[ni].empty() || ! graph->incomingParams[ni].empty() || ! graph->midi[ni].sources.empty();
        std::vector<char> seen (graph->nodes.size(), 0);
        std::vector<int> todo { (int) ni };
        seen[ni] = 1;
        while (! todo.empty())
        {
            const int at = todo.back();
            todo.pop_back();
            auto visit = [&] (int src) { if (src >= 0 && src < (int) seen.size() && ! seen[(size_t) src]) { seen[(size_t) src] = 1; ref.upstream.push_back (src); todo.push_back (src); } };
            for (const auto& e : graph->incoming[(size_t) at]) visit (e.srcNode);
            for (const auto& pe : graph->incomingParams[(size_t) at]) visit (pe.srcNode);
            for (int id : graph->midi[(size_t) at].sources)
                for (size_t k = 0; k < graph->nodes.size(); ++k)
                    if (graph->nodes[k]->id == id) { visit ((int) k); break; }
        }
        graph->cpuMeters.push_back (std::move (ref));
    }

    graph->ringEnd.assign (graph->nodes.size(), 0);
    graph->ringNodes.assign (graph->nodes.size(), nullptr);
    for (int i = 0; i < n; ++i)
        if (ringOf[(size_t) i] >= 0)
        {
            int first = n, last = 0;
            bool oneLane = true;
            for (int k = 0; k < n; ++k)
                if (ringOf[(size_t) k] == ringOf[(size_t) i]) { first = juce::jmin (first, orderPosition[(size_t) k]); last = juce::jmax (last, orderPosition[(size_t) k]); oneLane = oneLane && instances[(size_t) k]->perVoice == instances[(size_t) i]->perVoice; }
            if (! oneLane) continue;
            graph->ringEnd[(size_t) first] = last + 1;
            graph->ringNodes[(size_t) orderPosition[(size_t) i]] = dynamic_cast<KeylessModule*> (instances[(size_t) i]->dsp.get());
        }
    // (7.6.1) an Inertia module: room for each knob cable's lag, one per voice
    if (std::any_of (graph->nodes.begin(), graph->nodes.end(), [] (const auto& inst) { return inst->dsp->inertiaSettings() != nullptr; }))
    {
        graph->cableLags.resize (graph->nodes.size());
        for (size_t ni = 0; ni < graph->nodes.size(); ++ni)
            graph->cableLags[ni].resize (graph->incomingParams[ni].size() * (size_t) (graph->nodes[ni]->perVoice ? kMaxVoices + 1 : 1));
    }
    graph->thrifty.assign (graph->nodes.size(), nullptr);
    graph->numLooked.assign (graph->nodes.size(), 0);
    graph->numCleared.assign (graph->nodes.size(), 0);
    for (size_t ni = 0; ni < graph->nodes.size(); ++ni)
    {
        auto& node = *graph->nodes[ni];
        graph->numLooked[ni] = node.numOut;
        graph->numCleared[ni] = node.numIn;
        if (auto* k = dynamic_cast<KeylessModule*> (node.dsp.get()))
        {
            graph->thrifty[ni] = k;
            graph->numLooked[ni] = k->soundingOutputs (node.numOut);
            graph->numCleared[ni] = k->hearingInputs (node.numIn);
            k->setKnobsDriven (! graph->incomingParams[ni].empty());
        }
    }
    graph->feedbackSource.assign (graph->nodes.size(), 0);
    graph->hostIn.assign (graph->nodes.size(), 0);
    graph->hostOut.assign (graph->nodes.size(), 0);
    for (size_t ni = 0; ni < graph->nodes.size(); ++ni)
    {
        for (const auto& e : graph->incoming[ni])
            if (e.feedback)
                graph->feedbackSource[(size_t) e.srcNode] = 1;
        for (const auto& pe : graph->incomingParams[ni])
            if (pe.feedback)
                graph->feedbackSource[(size_t) pe.srcNode] = 1;
        graph->hostIn[ni] = graph->nodes[ni]->dsp->wantsHostInput() ? 1 : 0;
        graph->hostOut[ni] = graph->nodes[ni]->dsp->providesHostOutput() ? 1 : 0;
    }

    // latency: the audio thread works it out every block (processBlock) and
    // the watch reports it; here only a first figure for a patch that is not
    // playing yet (an offline host asks before the first block)
    {
        std::vector<int> lat (graph->nodes.size(), 0);
        int longest = 0;
        bool softClip = false;
        for (size_t ni = 0; ni < graph->nodes.size(); ++ni)
        {
            int in = 0;
            for (const auto& e : graph->incoming[ni])
                if (! e.feedback)
                    in = juce::jmax (in, lat[(size_t) e.srcNode]);
            lat[ni] = in + juce::jmax (0, graph->nodes[ni]->dsp->latencySamples());
            if (graph->hostOut[ni])
            {
                longest = juce::jmax (longest, lat[ni]);
                softClip = softClip || graph->nodes[ni]->dsp->hostSoftClip() > 0.0f;
            }
        }
        const int longestPaths = longest;
        if (softClip)
            longest += AudioOutModule::kLatency;
        patchLatency.store (longest, std::memory_order_relaxed);
        if (auto* mm = juce::MessageManager::getInstanceWithoutCreating(); mm != nullptr && mm->isThisTheMessageThread())
            if (getLatencySamples() != reportedLatency (longest))
                setLatencySamples (reportedLatency (longest));

        // ---- latency compensation (6.7.12): a delay line for every cable into a
        // module that lines its inputs up and has more than one coming in (and
        // for the knob cables onto one with audio coming in), sized from the
        // latency as it is now with room to grow; the audio thread sets the
        // delays every block (processBlock)
        // (6.9.10) a plugin's block is always lined up, whatever the Patch
        // menu's switch says; (6.9.11) unless lining up is off for all patches
        bool blockLatency = false;
        for (const auto& np : graph->nodes)
            blockLatency = blockLatency || dynamic_cast<aquanode::plugins::HostedPluginModule*> (np->dsp.get()) != nullptr;
        const bool everywhere = alwaysCompensate || blockLatency || latencyCompensation.load (std::memory_order_relaxed);
        const bool never = neverCompensate().load (std::memory_order_relaxed);
        auto aligns = [&] (size_t ni)
        {
            if (never) return false;
            if (everywhere) return true;
            return std::find (arrangerLinks.aligned.begin(), arrangerLinks.aligned.end(), graph->nodes[ni]->id) != arrangerLinks.aligned.end();
        };
        auto addDelay = [&graph] (int src, int dst, int need) -> int
        {
            ProcessGraph::EdgeDelay d;
            int cap = 4096;
            while (cap < 2 * need + 2048 && cap < (1 << 21))
                cap <<= 1;
            d.buf.assign ((size_t) cap, aquanode::StereoFrame { 0.0f, 0.0f });
            d.mask = cap - 1;
            d.srcNode = src;
            d.dstNode = dst;
            d.delay = juce::jlimit (0, d.mask, need);
            graph->delays.push_back (std::move (d));
            return (int) graph->delays.size() - 1;
        };
        int hostOuts = 0;
        for (size_t ni = 0; ni < graph->nodes.size(); ++ni)
        {
            hostOuts += graph->hostOut[ni] ? 1 : 0;
            if (! aligns (ni) || graph->nodes[ni]->perVoice)
                continue;
            int signals = 0, inMax = 0;
            auto arrives = [&] (int src) { return lat[(size_t) src]; };
            for (const auto& e : graph->incoming[ni])
                if (! e.feedback) { ++signals; inMax = juce::jmax (inMax, arrives (e.srcNode)); }
            if (signals >= 2)
                for (auto& e : graph->incoming[ni])
                    if (! e.feedback)
                        e.delayIndex = addDelay (e.srcNode, (int) ni, inMax - arrives (e.srcNode));
            if (signals >= 1)
                for (auto& pe : graph->incomingParams[ni])
                    if (! pe.feedback)
                        pe.delayIndex = addDelay (pe.srcNode, (int) ni, juce::jmax (0, inMax - arrives (pe.srcNode)));
        }
        graph->hostOutDelay.assign (graph->nodes.size(), -1);
        bool alignOuts = everywhere && ! never;
        for (size_t ni = 0; ni < graph->nodes.size() && ! alignOuts; ++ni)
            alignOuts = graph->hostOut[ni] && aligns (ni);
        if (hostOuts >= 2 && alignOuts)
            for (size_t ni = 0; ni < graph->nodes.size(); ++ni)
                if (graph->hostOut[ni])
                    graph->hostOutDelay[ni] = addDelay ((int) ni, -1, longestPaths - lat[ni]);
    }

    for (size_t ni = 0; ni < graph->nodes.size(); ++ni)
        for (const auto& pe : graph->incomingParams[ni])
            if (pe.delayIndex >= 0) graph->thrifty[ni] = nullptr;       // (a delay line wants every sample)

    // chunks (ProcessGraph::kChunk): which nodes run many samples at a time, and the pieces in between
    {
        const int total = (int) graph->nodes.size();
        graph->chunked.assign ((size_t) total, nullptr);
        std::vector<std::pair<int, int>> spans;                 // (first, last): sample by sample, together
        int firstOther = total, lastOther = -1;
        for (int ni = 0; ni < total; ++ni)
        {
            auto& node = *graph->nodes[(size_t) ni];
            bool late = false;
            for (const auto& e : graph->incoming[(size_t) ni]) { late = late || e.delayIndex >= 0; if (e.feedback) spans.push_back ({ juce::jmin (ni, e.srcNode), juce::jmax (ni, e.srcNode) }); }
            for (const auto& pe : graph->incomingParams[(size_t) ni]) { late = late || pe.delayIndex >= 0; if (pe.feedback) spans.push_back ({ juce::jmin (ni, pe.srcNode), juce::jmax (ni, pe.srcNode) }); }
            if (graph->ringEnd[(size_t) ni] > 0) spans.push_back ({ ni, graph->ringEnd[(size_t) ni] - 1 });
            auto* k = dynamic_cast<KeylessModule*> (node.dsp.get());
            if (k != nullptr && k->runsInChunks() && ! late && node.numIn <= ProcessGraph::kMaxStreams && node.numOut <= ProcessGraph::kMaxStreams)
                graph->chunked[(size_t) ni] = k;
            else if (const auto& type = node.descriptor().typeId; type == "io.audioOut" || type == "io.audioIn")
                spans.push_back ({ ni, ni });
            else { firstOther = juce::jmin (firstOther, ni); lastOther = ni; }      // (they may know of each other without a cable: buses, tempo)
        }
        if (lastOther >= 0) spans.push_back ({ firstOther, lastOther });
        std::sort (spans.begin(), spans.end());
        std::vector<int> pieceOf ((size_t) total, 0);
        for (int ni = 0, sp = 0; ni < total;)
        {
            while (sp < (int) spans.size() && spans[(size_t) sp].second < ni) ++sp;
            ProcessGraph::Piece piece;
            piece.first = ni;
            piece.end = ni + 1;
            if (sp < (int) spans.size() && spans[(size_t) sp].first <= ni)
            {
                for (int q = sp; q < (int) spans.size() && spans[(size_t) q].first < piece.end; ++q) piece.end = juce::jmax (piece.end, spans[(size_t) q].second + 1);
                for (int k = piece.first; k < piece.end; ++k) graph->chunked[(size_t) k] = nullptr;
            }
            else piece.chunk = graph->chunked[(size_t) ni] != nullptr;
            graph->chunky = graph->chunky || piece.chunk;
            for (int k = piece.first; k < piece.end; ++k) pieceOf[(size_t) k] = (int) graph->pieces.size();
            ni = piece.end;
            graph->pieces.push_back (std::move (piece));
        }
        // what makes notes is asked ahead of time: only where no cable reaches into it or tells of it
        for (const auto& md : graph->midiDrivers)
            for (int ni = 0; ni < total; ++ni)
            {
                const bool itself = graph->nodes[(size_t) ni]->dsp.get() == md.dsp;
                if (itself && (! graph->incoming[(size_t) ni].empty() || ! graph->incomingParams[(size_t) ni].empty())) graph->chunky = false;
                for (const auto& e : graph->incoming[(size_t) ni]) if (graph->nodes[(size_t) e.srcNode]->dsp.get() == md.dsp) graph->chunky = false;
                for (const auto& pe : graph->incomingParams[(size_t) ni]) if (graph->nodes[(size_t) pe.srcNode]->dsp.get() == md.dsp) graph->chunky = false;
            }
        if (graph->chunky)
        {
            graph->flows.resize ((size_t) total);
            graph->listeners.resize ((size_t) total);
            graph->behind.resize ((size_t) total);
            graph->canRest.assign ((size_t) total, 0);
            graph->resting.assign ((size_t) total, 0);
            graph->deaf.assign ((size_t) (total * kMaxVoices), -1);
            for (int ni = 0; ni < total; ++ni)
            {
                auto& node = *graph->nodes[(size_t) ni];
                graph->flows[(size_t) ni].assign ((size_t) ((node.perVoice ? kMaxVoices : 1) * node.numOut * 2 * ProcessGraph::kChunk), 0.0f);
                auto& mine = graph->pieces[(size_t) pieceOf[(size_t) ni]];
                auto reads = [&] (int src, int socket)
                {
                    graph->listeners[(size_t) src].push_back ({ ni, socket });
                    if (pieceOf[(size_t) src] == pieceOf[(size_t) ni]) return;
                    if (! mine.chunk && std::find (mine.loads.begin(), mine.loads.end(), src) == mine.loads.end()) mine.loads.push_back (src);
                    auto& theirs = graph->pieces[(size_t) pieceOf[(size_t) src]];
                    if (! theirs.chunk && std::find (theirs.stores.begin(), theirs.stores.end(), src) == theirs.stores.end()) theirs.stores.push_back (src);
                };
                for (const auto& e : graph->incoming[(size_t) ni]) reads (e.srcNode, e.dstSock);
                for (const auto& pe : graph->incomingParams[(size_t) ni]) reads (pe.srcNode, -1);
            }
            for (int ni = total - 1; ni >= 0; --ni)
            {
                const auto* k = graph->chunked[(size_t) ni];
                const auto& hear = graph->listeners[(size_t) ni];
                if (k == nullptr || hear.empty() || ! k->mayRest()) continue;
                bool all = true;
                for (const auto& l : hear)
                {
                    const auto* other = graph->chunked[(size_t) l.node];
                    all = all && other != nullptr && graph->nodes[(size_t) l.node]->perVoice == graph->nodes[(size_t) ni]->perVoice
                       && (graph->canRest[(size_t) l.node] != 0 || (l.socket >= 0 && l.socket < 32 && ((other->mayIgnore() >> l.socket) & 1u) != 0));
                }
                graph->canRest[(size_t) ni] = all ? 1 : 0;
            }
            for (int ni = 0; ni < total; ++ni)
            {
                if (graph->chunked[(size_t) ni] == nullptr || graph->chunked[(size_t) ni]->mayIgnore() == 0) continue;
                std::vector<char> seen ((size_t) total, 0);
                std::vector<int> todo { ni };
                while (! todo.empty())
                {
                    const int at = todo.back();
                    todo.pop_back();
                    auto visit = [&] (int src) { if (graph->canRest[(size_t) src] != 0 && seen[(size_t) src] == 0) { seen[(size_t) src] = 1; todo.push_back (src); } };
                    for (const auto& e : graph->incoming[(size_t) at]) visit (e.srcNode);
                    for (const auto& pe : graph->incomingParams[(size_t) at]) visit (pe.srcNode);
                }
                for (int k = 0; k < total; ++k) if (seen[(size_t) k] != 0) graph->behind[(size_t) ni].push_back (k);     // (in their order)
            }
        }
    }

    // (7.6.2) the lights in the cables: every output that sends audio somewhere, once
    for (const auto& c : cables)
        for (size_t ni = 0; ni < graph->nodes.size(); ++ni)
        {
            const auto& node = *graph->nodes[ni];
            if (node.id != c.fromModule)
                continue;
            const int sock = node.descriptor().outputIndexOf (c.fromSocket);
            if (sock >= 0 && sock < node.numOut && node.wires != nullptr
                && node.descriptor().outputs()[(size_t) sock]->kind == SocketKind::Audio
                && std::none_of (graph->wireTaps.begin(), graph->wireTaps.end(),
                                 [&] (const ProcessGraph::WireTap& t) { return t.node == (int) ni && t.socket == sock; }))
                graph->wireTaps.push_back ({ (int) ni, sock, &node.wires[(size_t) sock] });
            break;
        }

    // publish: keep the old graph alive in the graveyard until the audio
    // thread has adopted the new one, so nothing is freed under its feet
    std::shared_ptr<const ProcessGraph> old;
    {
        const juce::SpinLock::ScopedLockType sl (graphLock);
        old = renderGraph;
        renderGraph = graph;
    }
    if (old != nullptr)
        graveyard.emplace_back (graph->serial, std::const_pointer_cast<ProcessGraph> (old));

    bool hasAudioIn = false;
    for (size_t ni = 0; ni < graph->nodes.size() && ! hasAudioIn; ++ni)
        hasAudioIn = graph->hostIn[ni] != 0;
    updateStandaloneInputMute (hasAudioIn);
}

const aquanode::WireMeter* AquanodeModularAudioProcessor::wireMeter (int moduleId, const juce::String& socket) const
{
    const auto* inst = getInstance (moduleId);
    if (inst == nullptr || inst->wires == nullptr)
        return nullptr;
    const int sock = inst->descriptor().outputIndexOf (socket);
    return sock >= 0 && sock < inst->numOut && inst->descriptor().outputs()[(size_t) sock]->kind == SocketKind::Audio
               ? &inst->wires[(size_t) sock] : nullptr;
}

void AquanodeModularAudioProcessor::purgeRetired()
{
    const auto adopted = audioAdoptedSerial.load (std::memory_order_acquire);
    graveyard.erase (std::remove_if (graveyard.begin(), graveyard.end(),
        [adopted] (const auto& entry) { return adopted >= entry.first; }),
        graveyard.end());
}

//==============================================================================
// latency compensation (6.7.12)
void AquanodeModularAudioProcessor::setLatencyCompensation (bool shouldCompensate)
{
    if (latencyCompensation.exchange (shouldCompensate) != shouldCompensate)
        rebuildGraph();
}

void AquanodeModularAudioProcessor::setAlwaysCompensate (bool shouldCompensate)
{
    if (alwaysCompensate != shouldCompensate)
    {
        alwaysCompensate = shouldCompensate;
        rebuildGraph();
    }
}
