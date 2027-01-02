// The processor, part 7: undo / redo of the whole patch.
//
// (7.6.3) A step is the patch as a list of cards, each as it was: its knobs, its own state, its sounds. A card that did
// not change is the very same object in both steps, so a step costs what was edited and nothing else, and the sounds
// are shared with the cards that play them (SoundRefs.h). Undo puts back only what differs between two steps: a knob on
// the card it belongs to, a card that was deleted, a cable; everything else plays on, held notes included.
//
// Nothing is looked at in the background: the editor says when an edit has ended (Editor/HistoryWatch.h) and which card
// it was on. The built-in cards are all compared then, which takes a millisecond or two; a plugin's state, which can
// be large, only when its card was touched.
#include "PluginProcessor.h"
#include "../Editor/PluginEditor.h"
#include "../Modules/Core/ModuleRegistry.h"
#include "../Modules/Utilities/MIDI/DiscardMidiModule.h"
#include "../Modules/Utilities/Control/DawModModule.h"
#include "../Modules/Utilities/MIDI/PianoRollModule.h"
#include "../Modules/Utilities/Control/StateMorphModule.h"
#include "../Modules/Core/PatchTool.h"
#include "../Modules/Shared/LongAudio.h"
#include "../Modules/Shared/SoundRefs.h"
#include "../Plugins/Host/BorrowedAudio.h"
#include <algorithm>
#include <map>
#include <set>

using namespace aquanode;

//==============================================================================
// one card, as it was
struct AquanodeModularAudioProcessor::CardState
{
    juce::String type;
    std::vector<float> params;                     // in its descriptor's order
    juce::String custom;
    std::shared_ptr<const sounds::Kept> kept;      // the sounds its custom state names
    std::vector<SynthModule::HeldSound> held;
    juce::StringArray soundNames;
    int soundCount { 0 };                          // the card's own count of its sounds' changes then
    juce::String sourcePath;
    juce::Range<juce::int64> sourcePart;
    std::vector<float> pluginValues;
    juce::Point<int> position;
    bool collapsed { false }, showGraph { false };
    int graphView { 1 };
    juce::Colour colour;
};

namespace
{
    // knobs that are played or looked through, not edited: they make no step, and Undo leaves them as they are
    bool isQuiet (const ModuleDescriptor& d, const ParamSpec& p)
    {
        if (p.type == ParamType::Button) return true;
        const auto& t = d.typeId;
        if (p.id == "viewZoom" || p.id == "viewPos") return true;
        // transport
        if (p.id == "playing") return t == "util.pianoroll" || t == "util.mperoll" || t == "util.fruitarranger" || t == "osc.multisample";
        if (p.id == "running") return t == "osc.acid303";
        // playing a controller (what it learned is an edit)
        if (t == "io.midilearn") return p.id == "value" || p.id == "active";
        // which slice is looked at
        if (t == "osc.multipart") return p.id == "sel";
        return false;
    }

    // a card's own state without what is only its window's size ("w=520;h=300;")
    juce::String plain (const juce::String& s)
    {
        int at = 0;
        for (int k = 0; k < 2; ++k)
        {
            if (s.length() < at + 3 || (s[at] != 'w' && s[at] != 'h') || s[at + 1] != '=') break;
            const int end = s.indexOfChar (at, ';');
            if (end < 0 || end - at > 12) break;
            at = end + 1;
        }
        return at > 0 ? s.substring (at) : s;
    }

    // the same state, but for the last digit of a number? (a knob turned there and back: 100 for 99.9999924)
    bool alike (const juce::String& a, const juce::String& b)
    {
        if (a == b) return true;
        const auto text = [] (const juce::String& s)
        {
            juce::MemoryBlock mb;
            if (! mb.fromBase64Encoding (s)) return std::string (s.toRawUTF8());
            if (const auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) juce::jmin (mb.getSize(), (size_t) 0x7fffffff)))
                return xml->toString (juce::XmlElement::TextFormat().singleLine()).toStdString();
            return std::string ((const char*) mb.getData(), mb.getSize());
        };
        const auto x = text (plain (a)), y = text (plain (b));
        const auto digit = [] (char c) { return c >= '0' && c <= '9'; };
        size_t i = 0, j = 0;
        while (i < x.size() && j < y.size())
        {
            const bool starts = i == 0 || ! (std::isalnum ((unsigned char) x[i - 1]) || x[i - 1] == '_' || x[i - 1] == '.');
            if (starts && (digit (x[i]) || x[i] == '-') && (digit (y[j]) || y[j] == '-'))
            {
                char *ex = nullptr, *ey = nullptr;
                const double u = std::strtod (x.c_str() + i, &ex), v = std::strtod (y.c_str() + j, &ey);
                if (ex == x.c_str() + i || ey == y.c_str() + j)
                {
                    if (x[i] != y[j]) return false;
                    ++i; ++j;
                    continue;
                }
                if (std::abs (u - v) > 1.0e-6 * juce::jmax (1.0, std::abs (u), std::abs (v))) return false;
                i = (size_t) (ex - x.c_str());
                j = (size_t) (ey - y.c_str());
                continue;
            }
            if (x[i++] != y[j++]) return false;
        }
        return i == x.size() && j == y.size();
    }

    std::vector<float> valuesOf (const juce::AudioProcessor* p)
    {
        std::vector<float> v;
        if (p != nullptr)
            for (auto* x : p->getParameters()) v.push_back (x->getValue());
        return v;
    }
}

//==============================================================================
// the knobs something in the patch is moving: a State Morph (7.0.3) or a Nordic tool (7.6.0) while a cable plays it
std::map<int, std::set<juce::String>> AquanodeModularAudioProcessor::knobsPlayed() const
{
    std::map<int, std::set<juce::String>> played;
    for (const auto& inst : instances)
    {
        if (auto* morph = dynamic_cast<const StateMorphModule*> (inst->dsp.get()))
            for (const auto& c : paramCables)
                if (c.toModule == inst->id && c.paramId == "morph")
                {
                    for (const auto& [id, knobs] : morph->drivenKnobs())
                        played[id].insert (knobs.begin(), knobs.end());
                    break;
                }
        if (auto* tool = dynamic_cast<const PatchTool*> (inst->dsp.get()))
            if (const auto* now = tool->knobsItPlays())
                for (const auto& [id, knobs] : *now)
                    played[id].insert (knobs.begin(), knobs.end());
    }
    return played;
}

// The card as it is. before: as it was last time (nullptr: a new one); whole: its own state and sounds are looked at too.
// What is the same as before is taken from there. edited: whether anything counts as an edit
std::shared_ptr<const AquanodeModularAudioProcessor::CardState> AquanodeModularAudioProcessor::captureCard (
    const ModuleInstance& inst, const std::shared_ptr<const CardState>& before, bool whole, const std::set<juce::String>* played, bool& edited) const
{
    const auto& d = inst.descriptor();
    auto c = std::make_shared<CardState>();
    c->type = d.typeId;
    c->position = inst.position;
    c->collapsed = inst.collapsed;
    c->showGraph = inst.showGraph;
    c->graphView = inst.graphView;
    c->colour = inst.customColour;
    c->params.reserve (d.params.size());
    bool quietly = false;
    edited = before == nullptr || before->type != c->type || before->position != c->position || before->collapsed != c->collapsed || before->colour != c->colour;
    for (size_t i = 0; i < d.params.size(); ++i)
    {
        const float v = inst.dsp->getParameter (d.params[i].id);
        c->params.push_back (v);
        if (before == nullptr || i >= before->params.size() || before->params[i] == v) continue;
        if (isQuiet (d, d.params[i]) || (played != nullptr && played->count (d.params[i].id) > 0)) quietly = true;
        else edited = true;
    }
    quietly = quietly || before == nullptr || before->showGraph != c->showGraph || before->graphView != c->graphView;
    const auto* plugin = inst.dsp->hostedPlugin();
    const bool atWork = inst.dsp->atWork(), filled = ! atWork && inst.dsp->filledByItself.exchange (false);
    if (before == nullptr || (! atWork && (whole || plugin == nullptr)))
    {
        auto kept = std::make_shared<sounds::Kept> (before != nullptr ? before->kept.get() : nullptr);
        {
            const sounds::Writing w (kept.get());
            c->custom = inst.dsp->saveCustomState();
        }
        kept->earlier = nullptr;
        if (! kept->all.empty()) c->kept = kept;
        c->pluginValues = valuesOf (plugin);
        if (before != nullptr)
        {
            if (c->custom == before->custom) c->custom = before->custom;       // (one string)
            else if (plain (c->custom) == plain (before->custom)) quietly = true;
            else
            {
                // a cable that plays a plugin's knob is in the plugin's state too, and is no edit
                bool cabled = filled;
                if (plugin != nullptr)
                    for (const auto& pc : paramCables) cabled = cabled || pc.toModule == inst.id;
                (cabled ? quietly : edited) = true;
            }
        }
    }
    else
    {
        c->custom = before->custom;
        c->kept = before->kept;
        c->pluginValues = before->pluginValues;
    }
    c->soundCount = inst.dsp->getSampleChangeCounter();
    if (whole || before == nullptr || before->soundCount != c->soundCount)
    {
        c->held = inst.dsp->holdSounds();
        for (size_t i = 0; i < c->held.size(); ++i)
        {
            auto& h = c->held[i];
            const bool same = before != nullptr && i < before->held.size() && h.audio != nullptr && h.audio == before->held[i].audio && h.rate == before->held[i].rate;
            const auto name = h.audio == nullptr ? juce::String() : same ? before->soundNames[(int) i] : sounds::nameOf (*h.audio, h.rate);
            if (before != nullptr && ! same && name.isNotEmpty() && name == before->soundNames[(int) i]) h.audio = before->held[i].audio;     // (the same, made anew)
            else if (h.audio != nullptr && std::get_deleter<BorrowedAudio> (h.audio) != nullptr) h.audio = longaudio::copyOf (*h.audio);
            c->soundNames.add (name);
        }
        if (before != nullptr)
        {
            if (c->soundNames != before->soundNames) edited = true;
            else quietly = quietly || before->soundCount != c->soundCount;
        }
        if (! c->held.empty() && ! inst.dsp->keepsSoundsApart() && c->held.size() == 1)
        {
            double rate = 0.0;
            if (const auto a = inst.dsp->getAudioToSave (rate))
            {
                c->sourcePath = inst.dsp->sampleSourcePathFor (a.get());
                c->sourcePart = inst.dsp->sampleSourcePartFor (a.get());
            }
        }
    }
    else
    {
        c->held = before->held;
        c->soundNames = before->soundNames;
        c->sourcePath = before->sourcePath;
        c->sourcePart = before->sourcePart;
    }
    if (! edited && ! quietly) return before;
    return c;
}

//==============================================================================
// the patch as it is now, sharing with the step before it whatever is the same. edited: whether it differs in an edit
AquanodeModularAudioProcessor::HistoryStep AquanodeModularAudioProcessor::captureStep (bool& edited)
{
    HistoryStep h;
    edited = ! historyStarted;
    const auto played = knobsPlayed();
    std::vector<std::pair<std::shared_ptr<const CardState>, std::shared_ptr<const CardState>>> quiet;
    for (const auto& inst : instances)
    {
        std::shared_ptr<const CardState> before;
        for (const auto& [id, card] : currentStep.cards) if (id == inst->id) { before = card; break; }
        // (another card under the same number: a patch that was opened)
        const auto seen = historySeen.find (inst->id);
        const bool another = seen == historySeen.end() || seen->second != inst->serial;
        historySeen[inst->id] = inst->serial;
        bool changed = false;
        const auto p = played.find (inst->id);
        auto card = captureCard (*inst, before, another || historyTouched.count (inst->id) > 0 || inst->dsp->editedByItself.exchange (false), p != played.end() ? &p->second : nullptr, changed);
        // (what a card still settles into right after an undo is no edit: Redo would be gone)
        if (changed && before != nullptr && ! another && historyCalm.count (inst->id) > 0 && historyTouched.count (inst->id) == 0
            && juce::Time::getMillisecondCounter() < historyCalmUntil) changed = false;
        if (! changed && before != nullptr && card != before) quiet.push_back ({ before, card });
        edited = edited || changed;
        h.cards.push_back ({ inst->id, std::move (card) });
    }
    historyTouched.clear();
    h.cables = cables;
    h.paramCables = paramCables;
    h.keepLoopsChoice = keepLoopsChoice;
    h.keepLoops = getKeepLoopsAudible();
    h.name = patchName;
    if (historyStarted)
    {
        const auto ids = [] (const HistoryStep& s) { std::vector<int> v; for (const auto& c : s.cards) v.push_back (c.first); return v; };
        edited = edited || ids (h) != ids (currentStep) || h.name != currentStep.name || h.keepLoops != currentStep.keepLoops
              || ! std::equal (h.cables.begin(), h.cables.end(), currentStep.cables.begin(), currentStep.cables.end(), [] (const auto& a, const auto& b)
                               { return a.fromModule == b.fromModule && a.fromSocket == b.fromSocket && a.toModule == b.toModule && a.toSocket == b.toSocket; })
              || ! std::equal (h.paramCables.begin(), h.paramCables.end(), currentStep.paramCables.begin(), currentStep.paramCables.end(), [] (const auto& a, const auto& b)
                               { return a.fromModule == b.fromModule && a.fromSocket == b.fromSocket && a.toModule == b.toModule && a.paramId == b.paramId
                                     && a.depth == b.depth && a.bipolar == b.bipolar; });
    }
    for (const auto& [was, now] : quiet) replaceInHistory (was, now);
    return h;
}

// what changed without being an edit is so in every step that had it: Undo does not bring the old view back
void AquanodeModularAudioProcessor::replaceInHistory (const std::shared_ptr<const CardState>& was, const std::shared_ptr<const CardState>& now)
{
    const auto in = [&] (HistoryStep& s) { for (auto& c : s.cards) if (c.second == was) c.second = now; };
    for (auto& s : undoSteps) in (s);
    for (auto& s : redoSteps) in (s);
    in (currentStep);
}

// (7.0.3) a State Morph's knob moved, the knobs it moves not yet: one step, once they have
bool AquanodeModularAudioProcessor::historySettled() const
{
    for (const auto& inst : instances)
    {
        if (auto* morph = dynamic_cast<const StateMorphModule*> (inst->dsp.get()); morph != nullptr && ! morph->isSettled()) return false;
        if (auto* tool = dynamic_cast<const PatchTool*> (inst->dsp.get()); tool != nullptr && ! tool->isSettled()) return false;
    }
    return true;
}

// a card the mouse went down on. What its plugin did by itself since it was looked at last is none of the user's edits
void AquanodeModularAudioProcessor::historyTouch (int id)
{
    historyLast = id;
    auto* inst = getInstance (id);
    if (inst == nullptr) return;
    if (historyStarted && historyTouched.count (id) == 0 && inst->dsp->hostedPlugin() != nullptr)
        for (const auto& [cardId, card] : currentStep.cards)
            if (cardId == id && historySeen[id] == inst->serial && card->pluginValues != valuesOf (inst->dsp->hostedPlugin()))
            {
                bool edited = false;
                const auto was = card;       // (replaceInHistory changes the list this is in)
                if (const auto now = captureCard (*inst, was, true, nullptr, edited); now != was)
                {
                    // (its knobs on the card stay as they were: turned since, they are the next step)
                    auto c = std::make_shared<CardState> (*now);
                    c->params = was->params; c->position = was->position; c->collapsed = was->collapsed; c->colour = was->colour;
                    c->held = was->held; c->soundNames = was->soundNames; c->soundCount = was->soundCount;
                    replaceInHistory (was, c);
                }
                break;
            }
    historyTouched.insert (id);
}

void AquanodeModularAudioProcessor::historyTick() { commitHistory (false); }

// an edit has ended (or may have): if the patch differs from the last step it is a new one
bool AquanodeModularAudioProcessor::commitHistory (bool evenWithMouseDown)
{
    bool edited = false;
    if (! historyStarted)
    {
        currentStep = captureStep (edited);
        historyStarted = true;
        return false;
    }
    if (! evenWithMouseDown && (juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown() || ! historySettled()))
        return false;   // a drag still going: it becomes one step when it ends
    auto now = captureStep (edited);
    if (! edited) { currentStep = std::move (now); return false; }
    noteEdit();
    undoSteps.push_back (std::move (currentStep));
    currentStep = std::move (now);
    redoSteps.clear();
    trimHistory();
    return true;
}

// 32 steps, and less where the sounds only they hold take too much room: in the memory, and, long ones, on the disk
void AquanodeModularAudioProcessor::trimHistory()
{
    while ((int) undoSteps.size() > kHistorySteps) undoSteps.erase (undoSteps.begin());
    while ((int) redoSteps.size() > kHistorySteps) redoSteps.erase (redoSteps.begin());
   #if JUCE_ANDROID
    constexpr juce::int64 mostMemory = (juce::int64) 192 << 20, mostDisk = (juce::int64) 4 << 30;
   #else
    constexpr juce::int64 mostMemory = (juce::int64) 768 << 20, mostDisk = (juce::int64) 16 << 30;
   #endif
    std::set<const void*> counted;
    juce::int64 memory = 0, disk = 0;
    const auto take = [&] (const HistoryStep& s, bool free)
    {
        for (const auto& [id, card] : s.cards)
        {
            if (! counted.insert (card.get()).second) continue;
            const auto sound = [&] (const std::shared_ptr<const juce::AudioBuffer<float>>& a)
            {
                if (a == nullptr || ! counted.insert (a->getNumSamples() > 0 ? (const void*) a->getReadPointer (0) : a.get()).second || free) return;
                (longaudio::isLong (*a) ? disk : memory) += (juce::int64) a->getNumSamples() * a->getNumChannels() * 4;
            };
            for (const auto& h : card->held) sound (h.audio);
            if (card->kept != nullptr) for (const auto& [name, l] : card->kept->all) sound (l.audio);
            if (! free) memory += card->custom.getNumBytesAsUTF8();
        }
    };
    take (currentStep, true);           // (what plays now is there anyway)
    for (auto* steps : { &undoSteps, &redoSteps })
        for (size_t i = steps->size(); i-- > 0;)
        {
            take ((*steps)[i], false);
            if (memory > mostMemory || disk > mostDisk) { steps->erase (steps->begin(), steps->begin() + (std::ptrdiff_t) i + 1); break; }
        }
}

void AquanodeModularAudioProcessor::startHistoryAfresh()
{
    undoSteps.clear();
    redoSteps.clear();
    currentStep = {};
    historySeen.clear();
    historyTouched.clear();
    historyStarted = false;
    commitHistory (true);
}

//==============================================================================
// a card from what was kept of it
std::shared_ptr<ModuleInstance> AquanodeModularAudioProcessor::makeCard (int id, const CardState& c)
{
    auto* reg = ModuleFactory::instance().find (c.type);
    if (reg == nullptr || ! mayHost (c.type)) return nullptr;
    auto inst = std::make_shared<ModuleInstance>();
    inst->id = id;
    inst->reg = reg;
    {
        const int before = creatingLevel();
        creatingLevel() = nestingLevel;
        inst->dsp = ModuleFactory::instance().createInstance (c.type);
        creatingLevel() = before;
    }
    inst->position = c.position;
    inst->collapsed = c.collapsed;
    inst->showGraph = c.showGraph;
    inst->graphView = c.graphView;
    inst->customColour = c.colour;
    initInstanceBuffers (*inst);
    attachModuleHooks (*inst);
    const auto& params = reg->descriptor.params;
    for (size_t i = 0; i < params.size() && i < c.params.size(); ++i)
        if (params[i].type != ParamType::Button) inst->dsp->setParameter (params[i].id, c.params[i]);
    giveState (*inst, c, true, true);
    if (isPrepared) inst->dsp->prepare (currentSampleRate);
    return inst;
}

void AquanodeModularAudioProcessor::giveState (ModuleInstance& inst, const CardState& c, bool custom, bool sound)
{
    if (custom && c.custom.isNotEmpty())
    {
        auto* kept = const_cast<sounds::Kept*> (c.kept.get());        // (only read)
        const sounds::Reading r (kept);
        inst.dsp->loadCustomState (c.custom);
    }
    if (sound && ! c.held.empty())
    {
        inst.dsp->giveSounds (c.held);
        if (c.sourcePath.isNotEmpty())
        {
            double rate = 44100.0;
            if (const auto a = inst.dsp->getAudioToSave (rate)) inst.dsp->noteSampleSource (c.sourcePath, a.get(), c.sourcePart);
        }
    }
}

// The card that is there, back to how it was. false: that needs a new one. anew: its picture has to be made again
bool AquanodeModularAudioProcessor::putBack (ModuleInstance& inst, const CardState& now, const CardState& then, const std::set<juce::String>* played, bool& anew)
{
    inst.position = then.position;
    inst.collapsed = then.collapsed;
    inst.customColour = then.colour;
    const auto& d = inst.descriptor();
    const auto knobs = [&]
    {
        for (size_t i = 0; i < d.params.size() && i < then.params.size(); ++i)
            if (! isQuiet (d, d.params[i]) && ! (played != nullptr && played->count (d.params[i].id) > 0) && inst.dsp->getParameter (d.params[i].id) != then.params[i])
                inst.dsp->setParameter (d.params[i].id, then.params[i]);
    };
    knobs();
    const bool sound = now.soundNames != then.soundNames, custom = plain (now.custom) != plain (then.custom);
    if (! sound && ! custom) return true;
    if (sound && then.held.empty()) return false;           // (a sound that was not there: nothing takes one away)
    if (custom && then.custom.isEmpty()) return false;
    auto* plugin = inst.dsp->hostedPlugin();
    if (custom && ! sound && plugin != nullptr && plugin->getParameters().size() == (int) then.pluginValues.size())
    {
        // a plugin's knobs: turned back like a hand would, its window and its sound stay as they are
        const auto& all = plugin->getParameters();
        for (int i = 0; i < all.size(); ++i)
            if (all[i]->getValue() != then.pluginValues[(size_t) i])
            {
                all[i]->beginChangeGesture();
                all[i]->setValueNotifyingHost (then.pluginValues[(size_t) i]);
                all[i]->endChangeGesture();
            }
        sounds::Kept kept (then.kept.get());
        const sounds::Writing w (&kept);
        if (alike (inst.dsp->saveCustomState(), then.custom)) return true;
    }
    anew = true;
    giveState (inst, then, custom, sound);
    knobs();                                                // (the state may have moved one)
    return true;
}

// From the step the patch is in (now) to another one. What had to change is in historyChanged, for the editor
void AquanodeModularAudioProcessor::restoreStep (const HistoryStep& now, HistoryStep& then, bool allAnew)
{
    historyChanged = {};
    historyCalm.clear();
    historyCalmUntil = juce::Time::getMillisecondCounter() + 600;
    const auto played = knobsPlayed();
    const auto find = [] (const HistoryStep& s, int id) -> std::shared_ptr<const CardState>
    {
        for (const auto& c : s.cards) if (c.first == id) return c.second;
        return nullptr;
    };
    // cards that belong together (Fruit DAW's four parts) come back together
    std::vector<std::shared_ptr<ModuleInstance>> next;
    for (auto& [id, card] : then.cards)
    {
        std::shared_ptr<ModuleInstance> inst;
        for (const auto& i : instances) if (i->id == id && i->descriptor().typeId == card->type) inst = i;
        const auto was = find (now, id);
        if (inst != nullptr && was == card && ! allAnew) { next.push_back (inst); continue; }
        bool anew = false;
        const auto p = played.find (id);
        const auto* playedHere = p != played.end() ? &p->second : nullptr;
        bool good = inst != nullptr && was != nullptr && ! allAnew && putBack (*inst, *was, *card, playedHere, anew);
        bool differs = false;
        // as it was? (a built-in card that will not come back the same is made anew)
        if (good)
            if (captureCard (*inst, card, true, playedHere, differs); differs && inst->dsp->hostedPlugin() == nullptr) good = false;
        if (! good)
        {
            inst = makeCard (id, *card);
            if (inst == nullptr) continue;
            anew = true;
        }
        // (how it came back is how it was, whatever small thing it does not keep)
        if (const auto check = captureCard (*inst, card, true, playedHere, differs); check != card)
        {
            const auto old = card;
            replaceInHistory (old, check);
            for (auto& c : then.cards) if (c.second == old) c.second = check;
        }
        historyCalm.insert (id);
        (anew ? historyChanged.anew : historyChanged.turned).insert (id);
        historySeen[id] = inst->serial;
        moduleRandomUndo.erase (id);
        next.push_back (inst);
    }
    for (const auto& i : instances)
        if (std::find (next.begin(), next.end(), i) == next.end())
        {
            graveyard.emplace_back (graphSerial + 1, std::static_pointer_cast<void> (i));
            historyChanged.anew.insert (i->id);
            if (find (then, i->id) == nullptr) moduleRandomUndo.erase (i->id);
        }
    instances = std::move (next);
    for (const auto& i : instances) nextInstanceId = juce::jmax (nextInstanceId, i->id + 1);
    cables = then.cables;
    paramCables = then.paramCables;
    keepLoopsChoice = then.keepLoopsChoice;
    if (then.keepLoops != getKeepLoopsAudible()) keepLoopsAudible.store (then.keepLoops, std::memory_order_relaxed);
    patchName = then.name;
    rebuildGraph();
    noteEdit();
}

// Keep Feedback Loops Audible (SignalGuard.h). A click holds until the next one: every new
// patch has it as last clicked. A patch that is loaded has it as it was saved, itself only.
// Off, a loop can leave a module broken for good, some of them past what their reset() wipes:
// then switching on builds the cards anew, and the keys held down go on sounding
bool AquanodeModularAudioProcessor::setKeepLoopsAudible (bool keep)
{
    keepLoopsChoice = keep;
    const bool was = keepLoopsAudible.exchange (keep);
    const bool broke = loopBrokeSomething.exchange (false);
    noteEdit();
    if (! keep || was || ! broke)
        return false;
    for (const auto& inst : instances) historyTouched.insert (inst->id);
    commitHistory (true);
    auto same = currentStep;
    restoreStep (currentStep, same, true);
    currentStep = std::move (same);
    resetAllPending.store (true, std::memory_order_release);
    strikeHeldKeys.store (true, std::memory_order_release);
    return true;
}

bool AquanodeModularAudioProcessor::stepTo (std::vector<HistoryStep>& from, std::vector<HistoryStep>& back)
{
    // an edit not yet taken in is the newest step (it may have been on the card touched last, wherever the mouse is now)
    if (historyLast >= 0 && getInstance (historyLast) != nullptr) historyTouched.insert (historyLast);
    commitHistory (true);
    if (from.empty()) return false;
    auto then = std::move (from.back());
    from.pop_back();
    back.push_back (currentStep);
    const auto now = currentStep;
    restoreStep (now, then, false);
    currentStep = std::move (then);
    trimHistory();
    return true;
}

bool AquanodeModularAudioProcessor::undoPatch() { return stepTo (undoSteps, redoSteps); }
bool AquanodeModularAudioProcessor::redoPatch() { return stepTo (redoSteps, undoSteps); }
