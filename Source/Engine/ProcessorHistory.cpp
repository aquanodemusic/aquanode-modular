// The processor, part 7: undo / redo of the whole patch.
#include "PluginProcessor.h"
#include "../Editor/PluginEditor.h"
#include "../Modules/Core/ModuleRegistry.h"
#include "../Modules/Utilities/MIDI/DiscardMidiModule.h"
#include "../Modules/Utilities/Control/DawModModule.h"
#include "../Modules/Utilities/MIDI/PianoRollModule.h"
#include "../Modules/Utilities/Control/StateMorphModule.h"
#include "../Modules/Core/PatchTool.h"
#include "PatchStateFiles.h"
#include "../Modules/Shared/LongAudio.h"
#include <cstring>
#include <map>

#include <algorithm>

using namespace aquanode;

//==============================================================================
// Undo / Redo of the whole patch
juce::String AquanodeModularAudioProcessor::patchFingerprint() const
{
    // cheap enough to take a few times a second: everything an edit changes, without
    // encoding samples or the plugins' own (large) states
    juce::String s;
    s.preallocateBytes (4096);
    s << patchName << "|";
    if (! getKeepLoopsAudible())   // (the Patch menu's switch is a step of its own)
        s << "loops|";
    // (7.0.3) the knobs a State Morph moves while a cable plays its Morph: playing, not edits
    std::map<int, std::set<juce::String>> morphed;
    for (const auto& inst : instances)
        if (auto* morph = dynamic_cast<const StateMorphModule*> (inst->dsp.get()))
            for (const auto& c : paramCables)
                if (c.toModule == inst->id && c.paramId == "morph")
                {
                    for (const auto& [id, knobs] : morph->drivenKnobs())
                        morphed[id].insert (knobs.begin(), knobs.end());
                    break;
                }
    for (const auto& inst : instances)          // (7.6.0: and what a cable plays through Nordic's Variations and Morph Pad)
        if (auto* tool = dynamic_cast<const aquanode::PatchTool*> (inst->dsp.get()))
            if (const auto* played = tool->knobsItPlays())
                for (const auto& [id, knobs] : *played)
                    morphed[id].insert (knobs.begin(), knobs.end());
    for (const auto& inst : instances)
    {
        const auto& d = inst->descriptor();
        const auto driven = morphed.find (inst->id);
        s << inst->id << ":" << d.typeId << "@" << inst->position.x << "," << inst->position.y
          << (inst->collapsed ? "c" : "") << inst->customColour.toString() << "[";
        for (const auto& p : d.params)
        {
            if (p.type == ParamType::Button)
                continue;
            // transport, not an edit
            if (((d.typeId == "util.pianoroll" || d.typeId == "util.mperoll") && p.id == "playing") || (d.typeId == "osc.acid303" && p.id == "running"))
                continue;
            // playing a controller, not an edit (what it learned is one)
            if (d.typeId == "io.midilearn" && (p.id == "value" || p.id == "active"))
                continue;
            if (driven != morphed.end() && driven->second.count (p.id) > 0)
                continue;
            s << juce::String (inst->dsp->getParameter (p.id), 5) << ",";
        }
        s << "]";
        if (d.typeId == "fx.externalplugin")
            s << inst->dsp->titleSuffix();   // which plugin (its own state is the plugin's, like the built-in ones')
        else if (! d.typeId.startsWith ("plugin."))
            s << inst->dsp->saveCustomState().hashCode64() << "/" << inst->dsp->getSampleChangeCounter();
        s << ";";
    }
    for (const auto& c : cables)
        s << c.fromModule << c.fromSocket << ">" << c.toModule << c.toSocket << ";";
    for (const auto& c : paramCables)
        s << c.fromModule << c.fromSocket << ">" << c.toModule << c.paramId << "=" << juce::String (c.depth, 4) << ";";
    return s;
}

//==============================================================================
// (7.5.3) Samples are not part of the history. A step keeps only a
// short fingerprint of each card's sound (its length, rate and a sparse sum of
// its samples), never the audio, so undo / redo hold no copies of long samples.
namespace
{
    juce::String soundPrint (const SynthModule& dsp)
    {
        if (! dsp.hasAudioToSave())
            return {};
        double rate = 44100.0;
        const auto a = dsp.getAudioToSave (rate);
        if (a == nullptr || a->getNumSamples() <= 0)
            return {};
        const int n = a->getNumSamples(), channels = a->getNumChannels();
        const int step = juce::jmax (1, n / 4096);
        juce::uint64 h = 1469598103934665603ull;
        for (int c = 0; c < channels; ++c)
        {
            const float* d = a->getReadPointer (c);
            for (int i = 0; i < n; i += step)
            {
                juce::uint32 bits;
                std::memcpy (&bits, d + i, sizeof bits);
                h = (h ^ bits) * 1099511628211ull;
            }
        }
        return juce::String (channels) + ":" + juce::String (n) + ":" + juce::String (rate, 3) + ":" + juce::String::toHexString ((juce::int64) h);
    }
}

AquanodeModularAudioProcessor::HistoryStep AquanodeModularAudioProcessor::captureStep()
{
    HistoryStep h;
    {
        const juce::ScopedValueSetter<bool> svs (skipAudioInXml, true);
        const juce::ScopedValueSetter<bool> history (aquanode::historyCapture(), true);   // (7.6.1)
        h.xml = buildPatchXml (false, nullptr);
    }
    if (h.xml != nullptr)
        if (auto* col = h.xml->getChildByName ("Colours"))
            h.xml->removeChildElement (col, true);   // colours are not part of the patch's history
    for (const auto& inst : instances)
        if (auto print = soundPrint (*inst->dsp); print.isNotEmpty())
            h.sounds[inst->id] = print;
    h.keepLoopsChoice = keepLoopsChoice;
    h.name = patchName;
    h.print = patchFingerprint();
    return h;
}

void AquanodeModularAudioProcessor::restoreStep (const HistoryStep& h)
{
    if (h.xml == nullptr)
        return;
    // The patch is rebuilt from the step's XML, which holds no audio. Every
    // card that has a sound now, or had one in the step, is noted first:
    //  - the same sound as in the step: the card goes back to the step and
    //    gets its sound back (a copy, taken before the old card goes - a
    //    plugin's sound is a view of its own buffer - and freed right after);
    //  - another sound (a sample loaded, replaced or recorded since): the card
    //    stays as it is now, settings and sound together, since the step's
    //    settings describe a sound the history does not keep.
    // A card that comes back from being deleted returns without its sound.
    struct Live
    {
        juce::String type, print, state, sourcePath;
        std::vector<std::pair<juce::String, float>> params;
        std::shared_ptr<juce::AudioBuffer<float>> audio;
        double rate = 44100.0;
    };
    std::map<int, Live> live;
    for (const auto& inst : instances)
    {
        const auto it = h.sounds.find (inst->id);
        const auto print = soundPrint (*inst->dsp);
        if (print.isEmpty() && it == h.sounds.end())
            continue;
        Live l;
        l.type = inst->descriptor().typeId;
        l.print = print;
        if (print.isNotEmpty())
            if (auto a = inst->dsp->getAudioToSave (l.rate))
            {
                l.audio = aquanode::longaudio::copyOf (*a);   // (7.6.1: a long one not in memory)
                l.sourcePath = inst->dsp->sampleSourcePathFor (a.get());
            }
        if (it == h.sounds.end() || it->second != print)
        {
            l.state = inst->dsp->saveCustomState();
            for (const auto& p : inst->descriptor().params)
                if (p.type != ParamType::Button)
                    l.params.push_back ({ p.id, inst->dsp->getParameter (p.id) });
        }
        live[inst->id] = std::move (l);
    }

    {
        const juce::ScopedValueSetter<bool> history (aquanode::historyCapture(), true);   // (7.6.1)
        applyPatchXml (*h.xml, nullptr);
    }
    keepLoopsChoice = h.keepLoopsChoice;
    patchName = h.name;
    for (auto& [id, l] : live)
    {
        auto* inst = getInstance (id);
        if (inst == nullptr || inst->descriptor().typeId != l.type)
            continue;
        const auto it = h.sounds.find (id);
        if (it == h.sounds.end() || it->second != l.print)
        {
            for (const auto& [paramId, value] : l.params)
                inst->dsp->setParameter (paramId, value);
            if (l.state.isNotEmpty())
                inst->dsp->loadCustomState (l.state);
        }
        if (l.audio != nullptr)
        {
            inst->dsp->restoreSavedAudio (std::move (l.audio), l.rate);
            if (l.sourcePath.isNotEmpty())
            {
                double rate = 44100.0;
                inst->dsp->noteSampleSource (l.sourcePath, inst->dsp->getAudioToSave (rate).get());
            }
        }
    }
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
    const auto name = patchName;
    restoreStep (captureStep());
    patchName = name;
    strikeHeldKeys.store (true, std::memory_order_release);
    return true;
}

void AquanodeModularAudioProcessor::historyTick()
{
    commitHistory (false);
}

void AquanodeModularAudioProcessor::commitHistory (bool evenWithMouseDown)
{
    if (! historyStarted)
    {
        currentStep = captureStep();
        historyStarted = true;
        return;
    }
    if (! evenWithMouseDown && juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown())
        return;   // a drag still going: it becomes one step when it ends
    // (7.0.3) a State Morph's knob moved, the knobs it moves not yet: one step, once they have
    if (! evenWithMouseDown)
        for (const auto& inst : instances)
        {
            if (auto* morph = dynamic_cast<const StateMorphModule*> (inst->dsp.get()); morph != nullptr && ! morph->isSettled())
                return;
            if (auto* tool = dynamic_cast<const aquanode::PatchTool*> (inst->dsp.get()); tool != nullptr && ! tool->isSettled())
                return;
        }
    if (patchFingerprint() == currentStep.print)
        return;
    noteEdit();
    undoSteps.push_back (std::move (currentStep));
    if ((int) undoSteps.size() > kHistorySteps)
        undoSteps.erase (undoSteps.begin());
    redoSteps.clear();
    currentStep = captureStep();
}

bool AquanodeModularAudioProcessor::undoPatch()
{
    commitHistory (true);   // an edit not yet taken in is the newest step
    if (undoSteps.empty())
        return false;
    redoSteps.push_back (std::move (currentStep));
    if ((int) redoSteps.size() > kHistorySteps)
        redoSteps.erase (redoSteps.begin());
    currentStep = std::move (undoSteps.back());
    undoSteps.pop_back();
    restoreStep (currentStep);
    currentStep.print = patchFingerprint();
    return true;
}

bool AquanodeModularAudioProcessor::redoPatch()
{
    commitHistory (true);
    if (redoSteps.empty())
        return false;
    undoSteps.push_back (std::move (currentStep));
    currentStep = std::move (redoSteps.back());
    redoSteps.pop_back();
    restoreStep (currentStep);
    currentStep.print = patchFingerprint();
    return true;
}
