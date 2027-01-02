// The processor, part 2: processBlock - the whole patch, sample by sample.
#include "PluginProcessor.h"
#include "../Editor/PluginEditor.h"
#include "../Modules/Core/ModuleRegistry.h"
#include "../Modules/Utilities/MIDI/DiscardMidiModule.h"
#include "../Modules/Utilities/Control/DawModModule.h"
#include "../Modules/Utilities/MIDI/PianoRollModule.h"
#include "PatchStateFiles.h"
#include "../Plugins/Host/HostedPlugin.h"
#include "../Platform/AndroidPerfHint.h"

#include <algorithm>

using namespace aquanode;

// Chunks (ProcessGraph::kChunk). Constants, types and plain functions here rather than inside processBlock, and no
// generic lambdas there: Visual Studio's compiler gives up on them ("internal compiler error")
namespace
{
constexpr int kChunkSize = 16, kMostStreams = 40, kStreamSize = 2 * kChunkSize;
const float kNothing[kStreamSize] {};

struct LaneInputs                       // what comes in at one voice's sockets: a cable as it is, or the sum of several
{
    float sums[kMostStreams][kStreamSize];
    const float* in[kMostStreams];
    bool summed[kMostStreams];
};

bool isQuiet (const float* f, int num) noexcept
{
    for (int i = 0; i < num; ++i)
        if (! (std::abs (f[i]) < aquanode::kSleepSilence))
            return false;
    return true;
}
} // namespace

//==============================================================================
void AquanodeModularAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer,
                                                  juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;

    // "Don't slow down" (Android): the app's own patch reports each block's
    // work against its length, so the phone keeps the clock up (AndroidPerfHint.h)
    struct BlockTimer
    {
        bool on { false };
        long long blockNs { 0 };
        std::chrono::steady_clock::time_point t0;
        ~BlockTimer()
        {
            if (on)
                aquanode::perfhint::reportBlock ((long long) std::chrono::duration_cast<std::chrono::nanoseconds> (
                                                     std::chrono::steady_clock::now() - t0).count(), blockNs);
        }
    } blockTimer;
   #if JUCE_ANDROID
    if (wrapperType == wrapperType_Standalone && aquanode::perfhint::switchedOn().load (std::memory_order_relaxed)
        && currentSampleRate > 0.0)
    {
        blockTimer.on = true;
        blockTimer.blockNs = (long long) (1.0e9 * buffer.getNumSamples() / currentSampleRate);
        blockTimer.t0 = std::chrono::steady_clock::now();
    }
   #endif

    // (read before the graph: the cards built anew are in it then)
    const bool strikeKeys = strikeHeldKeys.exchange (false, std::memory_order_acquire);
    std::shared_ptr<const ProcessGraph> graph;
    {
        const juce::SpinLock::ScopedLockType sl (graphLock);
        graph = renderGraph;
    }

    if (graph != nullptr)
    {
        audioAdoptedSerial.store (graph->serial, std::memory_order_release);

        // a fresh graph may have dropped param cables -> wipe stale offsets
        if (graph->serial != audioLastGraphSerial)
        {
            audioLastGraphSerial = graph->serial;
            for (const auto& node : graph->nodes)
            {
                node->dsp->clearParamMods();
                // only feedback sources keep their previous sample from here on:
                // bring every node's copy up to date once, so a new feedback
                // cable reads the last sample as before
                std::copy (node->outBuf.begin(), node->outBuf.end(), node->prevOutBuf.begin());
                if (node->perVoice)
                    for (int k = 0; k < numActiveVoices; ++k)
                    {
                        const size_t at = (size_t) (activeVoiceList[k] * node->numOut);
                        std::copy (node->outV.begin() + (std::ptrdiff_t) at,
                                   node->outV.begin() + (std::ptrdiff_t) (at + (size_t) node->numOut),
                                   node->prevOutV.begin() + (std::ptrdiff_t) at);
                    }
            }
        }
    }

    const int numSamples = buffer.getNumSamples();
    const auto blockStartTime = std::chrono::steady_clock::now();   // (the CPU / RAM module's global reading)
    const bool metering = aquanode::cpuMeterActive();

    // copy the host input before clearing (in and out may share the buffer)
    if (inputScratch.getNumSamples() < numSamples)
        inputScratch.setSize (2, numSamples, false, false, true);

    const int numHostIns = getTotalNumInputChannels();
    for (int ch = 0; ch < 2; ++ch)
    {
        if (ch < numHostIns)
            inputScratch.copyFrom (ch, 0, buffer, ch, 0, numSamples);
        else if (numHostIns == 1)
            inputScratch.copyFrom (ch, 0, buffer, 0, 0, numSamples);
        else
            inputScratch.clear (ch, 0, numSamples);
    }

    buffer.clear();

    if (graph == nullptr || graph->nodes.empty())
    {
        for (const auto meta : midiMessages)
            noteHeldKey (meta.getMessage());
        return;
    }

    // host tempo (120 BPM fallback). The standalone app and Android have no
    // play head at all, so HostTransport::hasBpm tells modules that offer a
    // "lock to host" whether there is anything to lock to.
    double bpm = patchBpm.load();      // the BPM box
    HostTransport hostTransport;
    bool hostHasTransport = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            hostHasTransport = true;
            if (auto hostBpm = pos->getBpm(); hostBpm && *hostBpm > 0.0)
            {
                bpm = *hostBpm;
                hostTransport.hasBpm = true;
                hostTransport.bpm = *hostBpm;
            }
            hostTransport.isPlaying = pos->getIsPlaying();
        }
    currentBpm.store (bpm, std::memory_order_relaxed);
    hostGivesBpm.store (hostTransport.hasBpm, std::memory_order_relaxed);
    // MTS-ESP: a master may have come or gone since the last block
    aquanode::tuning::refresh();

    // (7.5.3) Play in the DAW starts every Piano Roll of the patch from its start, as Play All on a card
    // does, and Stop stops them (Stop All). The standalone app and Android have no play head: nothing changes.
    if (hostHasTransport && hostTransport.isPlaying != hostWasPlaying)
    {
        hostWasPlaying = hostTransport.isPlaying;
        playAllPianoRolls (hostTransport.isPlaying);
    }

    // Play All / Stop All: the count first (it is raised after the request
    // was stored), so every module sees the same command this block
    hostTransport.rollCommand = rollCommandSerial.load (std::memory_order_acquire);
    hostTransport.rollCommandPlays = rollCommandPlay.load (std::memory_order_relaxed);

    const auto& nodes = graph->nodes;

    if (resetAllPending.exchange (false, std::memory_order_acquire))
    {
        for (auto& n : nodes)
        {
            n->dsp->reset();
            n->dsp->resetGlobalMidiHits();
            n->dsp->midiAllNotesOff();
            std::fill (std::begin (n->voiceHeard), std::end (n->voiceHeard), false);
            std::fill (n->outBuf.begin(), n->outBuf.end(), StereoFrame { 0.0f, 0.0f });
            std::fill (n->prevOutBuf.begin(), n->prevOutBuf.end(), StereoFrame { 0.0f, 0.0f });
            std::fill (n->outV.begin(), n->outV.end(), StereoFrame { 0.0f, 0.0f });
            std::fill (n->prevOutV.begin(), n->prevOutV.end(), StereoFrame { 0.0f, 0.0f });
        }
        for (auto& loop : graph->loops)
            loop.reset();
        for (auto& vs : voiceStates)
            vs = VoiceState();
        refreshActiveVoices();
    }

    // one read of the host's automation values per block; every module gets a
    // pointer to this snapshot so the values are stable across the block
    for (size_t i = 0; i < dawModParams.size(); ++i)
        dawModSnapshot[i] = dawModParams[i] != nullptr ? dawModParams[i]->get() : 0.0f;

    for (size_t ni = 0; ni < nodes.size(); ++ni)
    {
        auto& n = nodes[ni];
        n->dsp->setHostPlayHead (getPlayHead());
        // tempo per lane (6.9.10): a patched Tempo In wins over the patch's BPM
        // (its own Tempo In, or the lane it is in - see rebuildGraph)
        double laneBpm = bpm;
        bool fromLane = false;
        if (ni < graph->tempoSource.size() && graph->tempoSource[ni] >= 0)
        {
            const size_t ti = (size_t) graph->tempoSource[ni];
            const auto& src = *nodes[ti];
            const int sock = graph->tempoOutSock[ti];
            if (! src.perVoice && sock >= 0 && sock < (int) src.outBuf.size())
            {
                // (its value this block; before the first sample the knob itself)
                double v = (double) src.outBuf[(size_t) sock][0] * aquanode::kTempoSignalScale;
                if (v < 19.5) v = (double) src.dsp->getParameter ("bpm");
                if (v >= 19.5 && v <= 1000.5)
                {
                    laneBpm = juce::jlimit (20.0, 999.0, v);
                    fromLane = true;
                }
            }
        }
        n->dsp->setTempoFromLane (fromLane);
        n->dsp->setTempo (laneBpm);
        n->dsp->setHostTransport (hostTransport);
        n->dsp->setMidiControls (&midiState);
        n->dsp->setHostModValues (dawModSnapshot.data());
        // a tempo a module asks for: into the BPM box - or, where a host sets the tempo (a nested
        // Aquanode's is the patch around it), on to that host
        if (const double wanted = n->dsp->takeTempoRequest(); wanted > 0.0
            && ! (ni < graph->tempoOutPatched.size() && graph->tempoOutPatched[ni] != 0))   // (a Tempo feeding lanes: theirs only)
        {
            if (hostTransport.hasBpm) tempoRequest.store (wanted, std::memory_order_relaxed);
            else patchBpm.store (juce::jlimit (20.0, 999.0, wanted));
        }
        n->dsp->blockStart();
    }

    // (7.6.1) an Inertia module: the other modules' knobs are read where a heavy one would have got to (Inertia.h)
    const inertia::Settings* inertiaNow = nullptr;
    {
        SynthModule* heavy = nullptr;
        for (auto& n : nodes)
            if (const auto* x = n->dsp->inertiaSettings(); x != nullptr && x->on)
            {
                inertiaNow = x;
                heavy = n->dsp.get();
                break;
            }
        const bool newGraph = graph->serial != inertiaGraph;
        inertiaGraph = graph->serial;
        if (inertiaNow != nullptr)
        {
            if (newGraph)
                glider.forget ([&nodes] (void* owner) { return std::any_of (nodes.begin(), nodes.end(), [owner] (const auto& n) { return static_cast<SynthModule*> (n->dsp.get()) == owner; }); });
            for (auto& n : nodes)
            {
                if (n->dsp->inertiaSettings() == nullptr) n->dsp->inertiaLook (glider, (float) (numSamples / currentSampleRate));
                n->dsp->setInertia (inertiaNow);
            }
            heavy->inertiaShown (glider.shownHand, glider.shownKnob, glider.size());
        }
        else if (inertiaWasOn || newGraph)
        {
            for (auto& n : nodes) { n->dsp->inertiaOff(); n->dsp->setInertia (nullptr); }
            glider.clear();
        }
        inertiaWasOn = inertiaNow != nullptr;
    }
    const juce::int64 inertiaFrom = inertiaClock;
    int inertiaNext = 0;
    inertiaClock += numSamples;

    // (6.9.12) how far Slide moves a wavetable in the default MPE map: the first MPE module's knob
    midiState.slideWavetableDepth = 0.0f;   // (6.9.15: 0 without an MPE module)
    midiState.mpeBendRange = 48.0f;
    for (auto& n : nodes) if (const float r = n->dsp->mpeBendRangeSetting(); r >= 0.0f) { midiState.mpeBendRange = r; break; }
    for (auto& n : nodes)
        if (const float d = n->dsp->slideWavetableSetting(); d >= 0.0f)
        {
            midiState.slideWavetableDepth = d;
            break;
        }

    // the pitch-bend range comes from the first Midi Controls module, if any
    midiState.bendRangeSemis = 2.0f;
    for (auto& n : nodes)
        if (const float r = n->dsp->bendRangeSetting(); r >= 0.0f)
        {
            midiState.bendRangeSemis = r;
            break;
        }

    // the patch's own tuning (a Microtuning module in Global mode, 6.9.10):
    // every pitch this block goes through it (a nested patch keeps the one
    // around it unless it has its own), and whether the keys are Linear steps
    const aquanode::tuning::Table* patchTuning = nullptr;
    bool linearKeys = false;
    for (auto& n : nodes)
    {
        if (patchTuning == nullptr)
            patchTuning = n->dsp->globalTuningTable();
        linearKeys = linearKeys || n->dsp->usesLinearKeys();
    }
    const aquanode::tuning::Scope tuningScope (patchTuning);
    for (auto& n : nodes)
        n->dsp->setLinearKeysInPatch (linearKeys);

    // a played key a Discard MIDI in Global mode leaves out: no one hears it
    auto keyDiscarded = [&nodes] (int note)
    {
        for (auto& n : nodes)
            if (n->dsp->discardsPlayedKey (note))
                return true;
        return false;
    };

    // the editor's own MIDI (the on-screen keys with MPE on) joins at the start
    {
        const juce::SpinLock::ScopedTryLockType sl (uiMidiLock);
        screenMidi.clear();
        if (sl.isLocked() && ! uiMidi.isEmpty())
        {
            midiMessages.addEvents (uiMidi, 0, -1, 0);
            for (const auto meta : uiMidi)
                if (! meta.getMessage().isNoteOnOrOff() && screenMidi.size() < screenMidi.capacity())
                    screenMidi.push_back (meta.getMessage());
            uiMidi.clear();
        }
    }

    // Fold in any notes played on the on-screen keyboard (and mirror the
    // incoming stream back onto it for visual feedback). Must run before the
    // engine walks the buffer below so tapped notes are seen this block.
    keyboardState.processNextMidiBuffer (midiMessages, 0, numSamples, true);

    // Keep Feedback Loops Audible was switched on and the cards built anew: the keys
    // still held are struck again (but for one let go on this very sample)
    if (strikeKeys)
    {
        for (const auto meta : midiMessages)
            if (meta.samplePosition <= 0)
                if (const auto m = meta.getMessage(); m.isNoteOff())
                    heldKeys[m.getChannel() - 1][m.getNoteNumber()] = 0;
        for (int ch = 0; ch < 16; ++ch)
            for (int note = 0; note < 128; ++note)
                if (const auto velocity = heldKeys[ch][note]; velocity != 0)
                    midiMessages.addEvent (juce::MidiMessage::noteOn (ch + 1, note, velocity), 0);
    }
    const bool mpe = mpeEnabled.load (std::memory_order_relaxed);
    midiState.mpeSwitch = mpe;

    auto midiIt = midiMessages.begin();
    const auto midiEnd = midiMessages.end();

    auto* outL = buffer.getWritePointer (0);
    auto* outR = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;
    const auto* hostInL = inputScratch.getReadPointer (0);
    const auto* hostInR = inputScratch.getReadPointer (1);

    const double invSr = 1.0 / currentSampleRate;
    MidiDriverEvent driverEvents[kMaxDriverEventsPerSample];

    // reused per-contribution accumulator (all edge type conversions)
    auto accumulate = [] (StereoFrame& dst, const StereoFrame& frame, EdgeConversion conv)
    {
        switch (conv)
        {
            case EdgeConversion::AudioToMod:
                dst[0] += (frame[0] + frame[1]) * 0.5f;   // stereo -> mono
                break;
            case EdgeConversion::ModToAudio:
                dst[0] += frame[0];                        // mono -> both channels
                dst[1] += frame[0];
                break;
            case EdgeConversion::ModToMod:
                dst[0] += frame[0];
                break;
            case EdgeConversion::Direct:
                dst[0] += frame[0];
                dst[1] += frame[1];
                break;
        }
    };
    auto accumulateEdge = [&accumulate] (StereoFrame& dst, const StereoFrame& frame, const CompiledEdge& e)
    {
        if (e.trimSrc != nullptr)
        {
            const float g = e.trimSrc->outputTrim();
            dst[0] += frame[0] * g;
            dst[1] += frame[1] * g;
        }
        else
            accumulate (dst, frame, e.conversion);
    };

    // Keep Feedback Loops Audible (SignalGuard.h), one read a block. Off, nothing below
    // touches the signal: looped() hands the frame through, contain() only takes a note
    auto& outside = aquanode::guard::outside();
    const bool guarding = keepLoopsAudible.load (std::memory_order_relaxed) && ! outside.off;
    if (! outside.off)
        outside.broke = false;   // (the outermost engine's block starts)
    const juce::ScopedValueSetter<bool> guardInside (outside.off, ! guarding);
    if (guarding != wasGuarding)
    {
        wasGuarding = guarding;
        for (auto& loop : graph->loops)
            loop.reset();
    }
    if (guarding)
    {
        guardClock += numSamples;
        if (const auto edits = editSerial.load (std::memory_order_acquire); edits != editSeen)
        {
            editSeen = edits;
            for (const auto& n : nodes)
                n->resets.fill ({});
        }
    }
    // what a feedback cable brings back (lane 0 the global one, 1 + v each voice's) ...
    const aquanode::guard::LoopGuard::Coeffs loopCoeffs (currentSampleRate);
    auto looped = [&graph, &loopCoeffs, guarding] (const CompiledEdge& e, const StereoFrame& frame, int lane)
    {
        return e.loopIndex < 0 || ! guarding ? frame : graph->loops[(size_t) e.loopIndex].process (lane, frame, loopCoeffs);
    };
    // ... and what a module puts out: held to the wall, and a module that put out NaN
    // or infinity silent for this sample and reset (Resets: a few times, then no more)
    auto contain = [this, guarding, &outside] (ModuleInstance& node, StereoFrame* out, int voice)
    {
        if (! guarding)
        {
            outside.broke = outside.broke || aquanode::guard::isBeyond (out, node.numOut, node.dsp->audioOutMask);
            return;
        }
        if (aquanode::guard::contain (out, node.numOut, node.dsp->audioOutMask)
            || ! node.resets[(size_t) (1 + voice)].take (guardClock, currentSampleRate))
            return;
        if (voice >= 0) node.dsp->voiceReset (voice);
        else            node.dsp->reset();
    };

    // Soft Clip on the whole output: the highest of the Audio Outs' (0 = off)
    float softClip = 0.0f;
    for (size_t ni = 0; ni < graph->nodes.size(); ++ni)
        if (graph->hostOut[ni])
            softClip = juce::jmax (softClip, graph->nodes[ni]->dsp->hostSoftClip());

    // Sleep on silence: a sleeping module wakes when one of its knobs is
    // moved, it gets a new sample or its switch is turned off. Once a block.
    for (const auto& np : graph->nodes)
    {
        auto* d = np->dsp.get();
        if (! d->hasSleepSwitch())
            continue;
        np->sleepInNeed = (int) (currentSampleRate * juce::jlimit (1.0, 30.0, d->silenceMemorySeconds() + 1.0))
                        + juce::jmax (0, d->latencySamples());
        const auto& sl = d->sleepState;
        if (sl.asleep && (! d->sleepSwitchedOn()
                          || d->getSampleChangeCounter() != sl.sampleCounter
                          || std::abs (d->baseParamSum() - sl.paramSum) > 1.0e-9))
            d->wakeFromSleep();
    }
    const int sleepOutNeed = (int) currentSampleRate;   // a second of silence coming out

    // the patch's delay as it is right now (see patchLatency)
    {
        if (latencyScratch.size() < graph->nodes.size())
            latencyScratch.resize (graph->nodes.size());   // (reserved in prepareToPlay; a bigger patch grows it once)
        if (latencyInScratch.size() < graph->nodes.size())
            latencyInScratch.resize (graph->nodes.size());
        int longest = 0;
        for (size_t ni = 0; ni < graph->nodes.size(); ++ni)
        {
            int in = 0;
            for (const auto& e : graph->incoming[ni])
                if (! e.feedback)
                    in = juce::jmax (in, latencyScratch[(size_t) e.srcNode]);
            latencyInScratch[ni] = in;
            latencyScratch[ni] = in + juce::jmax (0, graph->nodes[ni]->dsp->latencySamples());
            if (graph->hostOut[ni])
                longest = juce::jmax (longest, latencyScratch[ni]);
        }

        // latency compensation (6.7.12): each delay line waits for the latest
        // input of its module (or, for an Audio Out, for the latest Audio Out)
        for (auto& d : graph->delays)
        {
            const int want = d.dstNode >= 0 ? latencyInScratch[(size_t) d.dstNode] - latencyScratch[(size_t) d.srcNode]
                                            : longest - latencyScratch[(size_t) d.srcNode];
            if (want > d.mask)
                compensationShort.store (true, std::memory_order_relaxed);
            d.delay = juce::jlimit (0, d.mask, want);
        }

        if (softClip > 0.0f)
            longest += AudioOutModule::kLatency;
        patchLatency.store (longest, std::memory_order_relaxed);
    }

    // a delay line: this sample in, the one from its delay ago out
    auto delayed = [&graph] (int index, aquanode::StereoFrame x) noexcept
    {
        auto& d = graph->delays[(size_t) index];
        d.buf[(size_t) d.write] = x;
        const auto y = d.buf[(size_t) ((d.write - d.delay) & d.mask)];
        d.write = (d.write + 1) & d.mask;
        return y;
    };

    // a knob cable's value onto its knob
    auto applyKnobNow = [] (ModuleInstance& node, const CompiledParamEdge& pe, float value)
    {
        if (pe.absolute)
        {
            if (pe.absoluteSource != nullptr && ! pe.absoluteSource->drivesKnobsNow())
                return;   // (MIDI Learn before its control has moved: the knob as it is)

            // 0..1 -> the knob's whole range (inverted for a negative depth),
            // blended with the knob's own setting by |depth|: 100% = the curve alone
            const float v = juce::jlimit (0.0f, 1.0f, value);
            const float span = pe.maxValue - pe.minValue;
            const float target = pe.depth >= 0.0f ? pe.minValue + v * span
                                                  : pe.maxValue - v * span;
            const float base = node.dsp->liveBase (pe.paramIdx);
            node.dsp->addParamMod (pe.paramIdx, std::abs (pe.depth) * (target - base));
        }
        else
        {
            node.dsp->addParamMod (pe.paramIdx, (value * pe.polMul + pe.polAdd) * pe.scale);
        }
    };
    // (7.6.1) the Inertia module's Modulated Knobs: what a cable brings lags behind it as well. voice -1: the global lane
    const float cableTau = inertiaNow != nullptr && inertiaNow->modulated && ! graph->cableLags.empty()
                               ? (float) (0.35 * inertiaNow->time * currentSampleRate) : 0.0f;
    auto applyKnob = [this, &graph, &applyKnobNow, cableTau] (size_t ni, int voice, ModuleInstance& node, const CompiledParamEdge& pe, float value)
    {
        if (cableTau >= 1.0f)
        {
            const size_t cable = (size_t) (&pe - graph->incomingParams[ni].data());
            auto& lags = graph->cableLags[ni];
            const size_t at = node.perVoice ? cable * (size_t) (kMaxVoices + 1) + (size_t) (voice + 1) : cable;
            if (at < lags.size() && ! (pe.absolute && pe.absoluteSource != nullptr && ! pe.absoluteSource->drivesKnobsNow()))
                value = lags[at].next (value, voice >= 0 ? (juce::uint64) voiceStates[voice].order : 0, inertiaClock, cableTau);
        }
        applyKnobNow (node, pe, value);
    };

    // (7.6.0, Nordic) a ring of doubled modules, half a sample at a time: what goes round in
    // it comes back one sample of the doubled rate later (KeylessModule.h, ProcessorGraph.cpp)
    auto runRing = [&, this] (size_t first, size_t end)
    {
        auto inRing = [first, end] (int n) { return (size_t) n >= first && (size_t) n < end; };
        auto cableValue = [&] (const CompiledParamEdge& pe, int voice)
        {
            auto& src = *nodes[(size_t) pe.srcNode];
            float value = 0.0f;
            auto add = [&] (const StereoFrame& f) { value += 0.5f * (f[0] + f[1]); };
            if (! src.perVoice) add ((pe.feedback ? src.prevOutBuf : src.outBuf)[(size_t) pe.srcSock]);
            else if (voice >= 0) add ((pe.feedback ? src.prevOutV : src.outV)[(size_t) (voice * src.numOut + pe.srcSock)]);
            else for (int k = 0; k < numActiveVoices; ++k) add ((pe.feedback ? src.prevOutV : src.outV)[(size_t) (activeVoiceList[k] * src.numOut + pe.srcSock)]);
            return value;
        };
        auto oneVoice = [&] (int v)          // -1: the global lane
        {
            for (int half = 0; half < 2; ++half)
                for (size_t ni = first; ni < end; ++ni)
                {
                    auto& node = *nodes[ni];
                    auto* out = v >= 0 ? node.outV.data() + (size_t) (v * node.numOut) : node.outBuf.data();
                    if (v >= 0 && graph->midi[ni].gated && ! node.voiceHeard[v])
                    {
                        for (int i = 0; i < node.numOut; ++i) out[i] = { 0.0f, 0.0f };
                        continue;
                    }
                    if (half == 0)
                    {
                        const auto& pedges = graph->incomingParams[ni];
                        if (! pedges.empty() && (graph->thrifty[ni] == nullptr || graph->thrifty[ni]->readsKnobsNow (juce::jmax (0, v))))
                        {
                            for (const auto& pe : pedges) node.dsp->setParamMod (pe.paramIdx, 0.0f);
                            for (const auto& pe : pedges) applyKnob (ni, v, node, pe, cableValue (pe, v));
                        }
                        for (int i = 0; i < node.numIn; ++i) node.inBuf[(size_t) i] = { 0.0f, 0.0f };
                    }
                    for (const auto& e : graph->incoming[ni])
                    {
                        auto& src = *nodes[(size_t) e.srcNode];
                        auto& dst = node.inBuf[(size_t) e.dstSock];
                        if (inRing (e.srcNode))      // (a step back: the half before this one)
                        {
                            const size_t at = (size_t) ((v >= 0 ? v * src.numOut : 0) + e.srcSock);
                            const auto& now = v >= 0 ? src.outV : src.outBuf;
                            const auto& before = v >= 0 ? src.prevOutV : src.prevOutBuf;
                            const float x = ! e.feedback ? now[at][(size_t) half] : half == 0 ? before[at][1] : now[at][0];
                            dst[(size_t) half] += e.feedback ? juce::jlimit (-4.0f, 4.0f, x) : x;       // (4: the original's headroom)
                        }
                        else if (half == 0)
                        {
                            if (v < 0 && src.perVoice)
                                for (int k = 0; k < numActiveVoices; ++k) accumulateEdge (dst, (e.feedback ? src.prevOutV : src.outV)[(size_t) (activeVoiceList[k] * src.numOut + e.srcSock)], e);
                            else if (src.perVoice) accumulateEdge (dst, (e.feedback ? src.prevOutV : src.outV)[(size_t) (v * src.numOut + e.srcSock)], e);
                            else accumulateEdge (dst, (e.feedback ? src.prevOutBuf : src.outBuf)[(size_t) e.srcSock], e);
                        }
                    }
                    graph->ringNodes[ni]->runHalf (juce::jmax (0, v), half, node.inBuf.data(), out);
                    if (half == 1 && ! aquanode::guard::allWithinWall (out, node.numOut)) contain (node, out, v);
                }
        };
        for (size_t ni = first; ni < end; ++ni) nodes[ni]->dsp->tickKeyGlide();
        if (nodes[first]->perVoice)
        {
            for (int k = 0; k < numActiveVoices; ++k) { midiState.currentVoice = activeVoiceList[k]; oneVoice (activeVoiceList[k]); }
            midiState.currentVoice = -1;
        }
        else oneVoice (-1);
    };

    // the nodes [firstNode, endNode) at sample s
    auto runNodes = [&, this] (int s, size_t firstNode, size_t endNode, float& sumL, float& sumR)
    {

        // CPU / RAM module: the module whose turn it is, timed on this sample
        const int timedNode = metering && meterNode < (int) nodes.size() ? meterNode : -1;

        for (size_t ni = firstNode; ni < endNode; ++ni)
        {
            if (graph->ringEnd[ni] > 0)      // (7.6.0, Nordic: a ring, by halves)
            {
                runRing (ni, (size_t) graph->ringEnd[ni]);
                ni = (size_t) graph->ringEnd[ni] - 1;
                continue;
            }
            auto& node = *nodes[ni];
            struct NodeClock
            {
                aquanode::SynthModule* dsp { nullptr };
                std::chrono::steady_clock::time_point t0;
                ~NodeClock()
                {
                    if (dsp != nullptr)
                        dsp->cpuNs += (double) std::chrono::duration_cast<std::chrono::nanoseconds> (std::chrono::steady_clock::now() - t0).count();
                }
            } nodeClock;
            if ((int) ni == timedNode && ! node.dsp->timesItself())
            {
                nodeClock.dsp = node.dsp.get();
                nodeClock.t0 = std::chrono::steady_clock::now();
            }

            // ---- knob modulation: sum every param cable into its offset.
            // A module running in the global lane gets per-voice sources
            // voice-summed, like any global consumer. A module running per
            // voice gets each voice's OWN value of a per-voice source (an
            // envelope on a cutoff knob moves each note's filter by that
            // note's envelope) - that part is applied in the voice loop below.
            const auto& pedges = graph->incomingParams[ni];
            int knobVoice = -1;
            auto applyParamEdge = [&node, &applyKnob, &knobVoice, ni] (const CompiledParamEdge& pe, float value) { applyKnob (ni, knobVoice, node, pe, value); };

            auto globalEdgeValue = [&nodes, this] (const CompiledParamEdge& pe)
            {
                auto& psrc = *nodes[(size_t) pe.srcNode];
                float value = 0.0f;
                if (psrc.perVoice)
                {
                    const auto& lanes = pe.feedback ? psrc.prevOutV : psrc.outV;
                    for (int k = 0; k < numActiveVoices; ++k)
                    {
                        const int v = activeVoiceList[k];
                        const auto& f = lanes[(size_t) (v * psrc.numOut + pe.srcSock)];
                        value += 0.5f * (f[0] + f[1]);
                    }
                }
                else
                {
                    const auto& f = (pe.feedback ? psrc.prevOutBuf : psrc.outBuf)[(size_t) pe.srcSock];
                    value = 0.5f * (f[0] + f[1]);
                }
                return value;
            };

            const auto* thrifty = graph->thrifty[ni];      // (reads its knobs every few samples only)
            const int numLooked = graph->numLooked[ni];
            if (! pedges.empty() && ! node.perVoice && (thrifty == nullptr || thrifty->readsKnobsNow (0)))
            {
                for (const auto& pe : pedges)
                    node.dsp->setParamMod (pe.paramIdx, 0.0f);
                for (const auto& pe : pedges)
                {
                    const float v = globalEdgeValue (pe);
                    applyParamEdge (pe, pe.delayIndex >= 0 ? delayed (pe.delayIndex, { v, v })[0] : v);
                }
            }

            // (7.5.2) Key Mode Mono: its one key slides on (Key Glide), once a sample
            node.dsp->tickKeyGlide();

            if (node.perVoice)
            {
                // an input the module listens to outside its voices (a
                // recorder's): voice-summed, every sample, notes or not
                if (const int tap = node.dsp->globalTapInput(); tap >= 0)
                {
                    StereoFrame heard { 0.0f, 0.0f };
                    for (const auto& e : graph->incoming[ni])
                    {
                        if (e.dstSock != tap)
                            continue;
                        auto& src = *nodes[(size_t) e.srcNode];
                        if (src.perVoice)
                        {
                            const auto& lanes = e.feedback ? src.prevOutV : src.outV;
                            for (int k = 0; k < numActiveVoices; ++k)
                                accumulateEdge (heard, lanes[(size_t) (activeVoiceList[k] * src.numOut + e.srcSock)], e);
                        }
                        else
                            accumulateEdge (heard, (e.feedback ? src.prevOutBuf : src.outBuf)[(size_t) e.srcSock], e);
                    }
                    node.dsp->globalTapSample (heard);
                }

                // ---- per-voice lane: run this module once for every active
                // voice, with that voice's own inputs
                const bool gated = graph->midi[ni].gated;
                const bool tapping = node.dsp->tapOn.load (std::memory_order_relaxed);   // (its card's graph)
                float tapIn = 0.0f, tapOut = 0.0f;
                auto* const inputs = node.inBuf.data();
                const int numCleared = graph->numCleared[ni];
                const auto& cables = graph->incoming[ni];

                for (int k = 0; k < numActiveVoices; ++k)
                {
                    const int v = activeVoiceList[k];
                    knobVoice = v;

                    // a generator that was never given this voice's note
                    // stays silent on it, whatever its envelope is doing
                    if (gated && ! node.voiceHeard[v])
                    {
                        for (int i = 0; i < node.numOut; ++i)
                            node.outV[(size_t) (v * node.numOut + i)] = { 0.0f, 0.0f };
                        continue;
                    }

                    // this voice's knob modulation
                    if (! pedges.empty() && (thrifty == nullptr || thrifty->readsKnobsNow (v)))
                    {
                        for (const auto& pe : pedges)
                            node.dsp->setParamMod (pe.paramIdx, 0.0f);
                        for (const auto& pe : pedges)
                        {
                            auto& psrc = *nodes[(size_t) pe.srcNode];
                            if (psrc.perVoice)
                            {
                                const auto& f = (pe.feedback ? psrc.prevOutV : psrc.outV)
                                                    [(size_t) (v * psrc.numOut + pe.srcSock)];
                                applyParamEdge (pe, 0.5f * (f[0] + f[1]));
                            }
                            else
                            {
                                applyParamEdge (pe, globalEdgeValue (pe));
                            }
                        }
                    }

                    for (int i = 0; i < numCleared; ++i)
                        inputs[i] = { 0.0f, 0.0f };

                    for (const auto& e : cables)
                    {
                        auto& src = *nodes[(size_t) e.srcNode];
                        const StereoFrame* frame;
                        if (src.perVoice)
                            frame = &(e.feedback ? src.prevOutV : src.outV)
                                        [(size_t) (v * src.numOut + e.srcSock)];
                        else   // global source broadcasts to every voice
                            frame = &(e.feedback ? src.prevOutBuf : src.outBuf)[(size_t) e.srcSock];

                        accumulateEdge (inputs[e.dstSock], looped (e, *frame, 1 + v), e);
                    }

                    midiState.currentVoice = v;   // its own MPE bend
                    auto* voiceOut = node.outV.data() + (size_t) (v * node.numOut);
                    node.dsp->processVoiceSample (v, inputs, voiceOut);
                    if (! aquanode::guard::allWithinWall (voiceOut, numLooked))
                        contain (node, voiceOut, v);
                    if (tapping)
                    {
                        if (node.numIn > 0) tapIn += 0.5f * (node.inBuf[0][0] + node.inBuf[0][1]);
                        if (node.numOut > 0)
                        {
                            const auto& o = node.outV[(size_t) (v * node.numOut)];
                            tapOut += 0.5f * (o[0] + o[1]);
                        }
                    }
                }
                midiState.currentVoice = -1;
                if (tapping)
                    node.dsp->tapWrite (tapIn, tapOut);
            }
            else
            {
                // ---- global lane: per-voice sources are summed here - this
                // is THE polyphonic voice sum (at Audio Out, effects, etc.)
                if (graph->hostIn[ni])
                    node.dsp->setHostInput (hostInL[s], hostInR[s]);

                for (int i = 0; i < node.numIn; ++i)
                    node.inBuf[(size_t) i] = { 0.0f, 0.0f };

                // voices reaching a module that counts them: those whose
                // signal arrived at its inputs within the last 20 ms
                if (node.dsp->wantsVoiceCount())
                {
                    const int hold = (int) (0.02 * currentSampleRate);
                    for (int v = 0; v < kMaxVoices; ++v)
                        if (node.voiceQuiet[v] < hold) ++node.voiceQuiet[v];
                    for (const auto& e : graph->incoming[ni])
                    {
                        auto& src = *nodes[(size_t) e.srcNode];
                        if (! src.perVoice)
                            continue;
                        const auto& lanes = e.feedback ? src.prevOutV : src.outV;
                        for (int k = 0; k < numActiveVoices; ++k)
                        {
                            const int v = activeVoiceList[k];
                            const auto& f = lanes[(size_t) (v * src.numOut + e.srcSock)];
                            if (std::abs (f[0]) > 1.0e-6f || std::abs (f[1]) > 1.0e-6f)
                                node.voiceQuiet[v] = 0;
                        }
                    }
                    int count = 0;
                    for (int k = 0; k < numActiveVoices; ++k)
                        if (node.voiceQuiet[activeVoiceList[k]] < hold) ++count;
                    node.dsp->setVoiceCount (count);
                }

                for (const auto& e : graph->incoming[ni])
                {
                    auto& src = *nodes[(size_t) e.srcNode];
                    // (a cable that waits for a slower one (6.7.12) is summed on its own, then delayed)
                    StereoFrame waiting { 0.0f, 0.0f };
                    auto& dst = e.delayIndex >= 0 ? waiting : node.inBuf[(size_t) e.dstSock];

                    if (src.perVoice)
                    {
                        const auto& lanes = e.feedback ? src.prevOutV : src.outV;
                        for (int k = 0; k < numActiveVoices; ++k)
                        {
                            const int v = activeVoiceList[k];
                            accumulateEdge (dst, looped (e, lanes[(size_t) (v * src.numOut + e.srcSock)], 1 + v), e);
                        }
                    }
                    else
                    {
                        accumulateEdge (dst, looped (e, (e.feedback ? src.prevOutBuf : src.outBuf)[(size_t) e.srcSock], 0), e);
                    }

                    if (e.delayIndex >= 0)
                    {
                        const auto late = delayed (e.delayIndex, waiting);
                        auto& in = node.inBuf[(size_t) e.dstSock];
                        in[0] += late[0];
                        in[1] += late[1];
                    }
                }

                // ---- sleep on silence: once the audio going in has been
                // silent for longer than the module can hold it and nothing has
                // come out for a second, it is not run until sound comes in
                bool sleeping = false;
                if (node.dsp->sleepSwitchedOn())
                {
                    auto& sl = node.dsp->sleepState;
                    bool quietIn = true;
                    for (int i = 0; i < node.numIn && quietIn; ++i)
                        if ((node.dsp->audioInMask >> i) & 1u)
                            quietIn = std::abs (node.inBuf[(size_t) i][0]) < aquanode::kSleepSilence
                                   && std::abs (node.inBuf[(size_t) i][1]) < aquanode::kSleepSilence;
                    sl.quietIn = quietIn ? juce::jmin (sl.quietIn + 1, 1 << 30) : 0;
                    if (sl.asleep)
                    {
                        if (quietIn)
                            sleeping = true;
                        else
                            node.dsp->wakeFromSleep();
                    }
                }
                else if (node.dsp->sleepState.asleep)
                    node.dsp->wakeFromSleep();

                if (sleeping)
                {
                    for (int i = 0; i < node.numOut; ++i)
                        node.outBuf[(size_t) i] = { 0.0f, 0.0f };
                }
                else
                {
                    node.dsp->processSample (node.inBuf.data(), node.outBuf.data());
                    if (! aquanode::guard::allWithinWall (node.outBuf.data(), numLooked))
                        contain (node, node.outBuf.data(), -1);

                    if (node.dsp->sleepSwitchedOn())
                    {
                        auto& sl = node.dsp->sleepState;
                        bool quietOut = true;
                        for (int i = 0; i < node.numOut && quietOut; ++i)
                            if ((node.dsp->audioOutMask >> i) & 1u)
                                quietOut = std::abs (node.outBuf[(size_t) i][0]) < aquanode::kSleepSilence
                                        && std::abs (node.outBuf[(size_t) i][1]) < aquanode::kSleepSilence;
                        sl.quietOut = quietOut ? juce::jmin (sl.quietOut + 1, 1 << 30) : 0;
                        if (sl.quietOut >= sleepOutNeed && sl.quietIn >= node.sleepInNeed)
                        {
                            sl.asleep = true;
                            sl.paramSum = node.dsp->baseParamSum();
                            sl.sampleCounter = node.dsp->getSampleChangeCounter();
                            node.dsp->sleepingNow.store (true, std::memory_order_relaxed);
                        }
                    }
                }
                if (node.dsp->tapOn.load (std::memory_order_relaxed))
                    node.dsp->tapWrite (node.numIn > 0 ? 0.5f * (node.inBuf[0][0] + node.inBuf[0][1]) : 0.0f,
                                        node.numOut > 0 ? 0.5f * (node.outBuf[0][0] + node.outBuf[0][1]) : 0.0f);

                if (graph->hostOut[ni])
                {
                    float l = 0.0f, r = 0.0f;
                    node.dsp->getHostOutput (l, r);
                    if (const int di = graph->hostOutDelay.empty() ? -1 : graph->hostOutDelay[ni]; di >= 0)
                    {
                        const auto late = delayed (di, { l, r });   // lined up with the latest Audio Out (6.7.12)
                        l = late[0];
                        r = late[1];
                    }
                    sumL += l;
                    sumR += r;
                }
            }
        }

        // cache this sample's outputs for next sample's feedback edges
        for (size_t ni = firstNode; ni < endNode; ++ni)
        {
            if (! graph->feedbackSource[ni])
                continue;
            auto* n = nodes[ni].get();
            if (n->perVoice)
            {
                for (int k = 0; k < numActiveVoices; ++k)
                {
                    const int v = activeVoiceList[k];
                    for (int i = 0; i < n->numOut; ++i)
                        n->prevOutV[(size_t) (v * n->numOut + i)] = n->outV[(size_t) (v * n->numOut + i)];
                }
            }
            else
            {
                std::copy (n->outBuf.begin(), n->outBuf.end(), n->prevOutBuf.begin());
            }
        }
    };

    //==========================================================================
    // Chunks (ProcessGraph::kChunk): a node that knows how, many samples at a time
    //==========================================================================
    static_assert (kChunkSize == ProcessGraph::kChunk && kMostStreams == ProcessGraph::kMaxStreams, "one size");
    auto streamOf = [&graph, &nodes] (int ni, int v, int socket) -> float*
    {
        return graph->flows[(size_t) ni].data() + (size_t) ((v * nodes[(size_t) ni]->numOut + socket) * kStreamSize);
    };

    // what one voice of it hears (v = -1: the global lane)
    auto gather = [&, this] (size_t ni, int v, int count, LaneInputs& heard)
    {
        const int numIn = graph->numCleared[ni];
        for (int i = 0; i < numIn; ++i) { heard.in[i] = kNothing; heard.summed[i] = false; }
        for (const auto& e : graph->incoming[ni])
        {
            const auto& src = *nodes[(size_t) e.srcNode];
            const int sock = e.dstSock, voices = src.perVoice && v < 0 ? numActiveVoices : 1;
            const bool plain = e.conversion == EdgeConversion::Direct && e.trimSrc == nullptr;
            for (int k = 0; k < voices; ++k)
            {
                const float* from = streamOf (e.srcNode, ! src.perVoice ? 0 : v >= 0 ? v : activeVoiceList[k], e.srcSock);
                if (plain && heard.in[sock] == kNothing) { heard.in[sock] = from; continue; }     // (one cable: as it is)
                float* sum = heard.sums[sock];
                if (! heard.summed[sock])
                {
                    std::copy (heard.in[sock], heard.in[sock] + kStreamSize, sum);
                    heard.in[sock] = sum;
                    heard.summed[sock] = true;
                }
                if (plain)
                {
                    for (int i = 0; i < 2 * count; ++i) sum[i] += from[i];
                    continue;
                }
                for (int t = 0; t < count; ++t)
                {
                    StereoFrame f { sum[2 * t], sum[2 * t + 1] };
                    const StereoFrame g { from[2 * t], from[2 * t + 1] };
                    accumulateEdge (f, g, e);
                    sum[2 * t] = f[0];
                    sum[2 * t + 1] = f[1];
                }
            }
        }
    };

    // ... and what it makes of it
    auto playLane = [&, this] (size_t ni, int v, int count, const LaneInputs& heard, float* tapIn, float* tapOut)
    {
        auto& node = *nodes[ni];
        auto* const mod = graph->chunked[ni];
        const int lane = juce::jmax (0, v), numIn = graph->numCleared[ni], numOut = node.numOut;
        float* const mine = streamOf ((int) ni, lane, 0);
        const float* const* const in = heard.in;

        float* out[kMostStreams];
        for (int i = 0; i < numOut; ++i) out[i] = mine + i * kStreamSize;
        midiState.currentVoice = v;
        const auto& pedges = graph->incomingParams[ni];
        for (int t = 0; t < count;)
        {
            if (! pedges.empty() && mod->readsKnobsNow (lane))
            {
                for (const auto& pe : pedges) node.dsp->setParamMod (pe.paramIdx, 0.0f);
                for (const auto& pe : pedges)
                {
                    const auto& src = *nodes[(size_t) pe.srcNode];
                    float value = 0.0f;
                    const int voices = src.perVoice && v < 0 ? numActiveVoices : 1;
                    for (int k = 0; k < voices; ++k)
                    {
                        const float* f = streamOf (pe.srcNode, ! src.perVoice ? 0 : v >= 0 ? v : activeVoiceList[k], pe.srcSock) + 2 * t;
                        value += 0.5f * (f[0] + f[1]);
                    }
                    applyKnob (ni, v, node, pe, value);
                }
            }
            t += juce::jmax (1, mod->runUntilLook (lane, t, count - t, in, out));
        }
        midiState.currentVoice = -1;

        auto* const last = v >= 0 ? node.outV.data() + (size_t) (v * numOut) : node.outBuf.data();
        int past = 0;                                           // (as guard::allWithinWall)
        for (int i = 0; i < graph->numLooked[ni]; ++i)
            for (int t = 0; t < 2 * count; ++t) past |= (int) (aquanode::guard::magnitudeBits (out[i][t]) > 0x447a0000);
        if (past != 0)
            for (int t = 0; t < count; ++t)
            {
                for (int i = 0; i < numOut; ++i) last[i] = { out[i][2 * t], out[i][2 * t + 1] };
                contain (node, last, v);
                for (int i = 0; i < numOut; ++i) { out[i][2 * t] = last[i][0]; out[i][2 * t + 1] = last[i][1]; }
            }
        for (int i = 0; i < numOut; ++i) last[i] = { out[i][2 * count - 2], out[i][2 * count - 1] };
        if (tapIn != nullptr)
            for (int t = 0; t < count; ++t)
            {
                if (numIn > 0) tapIn[t] += 0.5f * (in[0][2 * t] + in[0][2 * t + 1]);
                tapOut[t] += 0.5f * (out[0][2 * t] + out[0][2 * t + 1]);
            }
    };

    LaneInputs heardHere, heardBehind;
    auto runLane = [&, this] (size_t ni, int v, int count, float* tapIn, float* tapOut)
    {
        auto& node = *nodes[ni];
        const int lane = juce::jmax (0, v);
        if (v >= 0 && graph->midi[ni].gated && ! node.voiceHeard[v])
        {
            float* const mine = streamOf ((int) ni, lane, 0);
            std::fill (mine, mine + node.numOut * kStreamSize, 0.0f);
            for (int i = 0; i < node.numOut; ++i) node.outV[(size_t) (v * node.numOut + i)] = StereoFrame { 0.0f, 0.0f };
            return;
        }
        gather (ni, v, count, heardHere);
        // it was shut and what is behind it rested, but it opens in these samples: they are made now after all, in their order
        if (! graph->behind[ni].empty() && graph->deaf[ni * (size_t) kMaxVoices + (size_t) lane] >= 0 && graph->chunked[ni]->hearsAgain (lane, heardHere.in, count))
        {
            for (const int b : graph->behind[ni])
            {
                if (((graph->resting[(size_t) b] >> lane) & 1u) == 0) continue;
                graph->resting[(size_t) b] &= ~(1u << lane);
                gather ((size_t) b, v, count, heardBehind);
                playLane ((size_t) b, v, count, heardBehind, nullptr, nullptr);
            }
            gather (ni, v, count, heardHere);
        }
        playLane (ni, v, count, heardHere, tapIn, tapOut);
    };

    auto runChunk = [&, this] (size_t ni, int count)
    {
        auto& node = *nodes[ni];
        const bool timed = metering && (int) ni == meterNode && ! node.dsp->timesItself();
        const auto t0 = timed ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point {};
        for (int t = 0; t < count; ++t) node.dsp->tickKeyGlide();
        const bool tapping = node.dsp->tapOn.load (std::memory_order_relaxed);
        float tapIn[kChunkSize] {}, tapOut[kChunkSize] {};
        if (node.perVoice)
        {
            for (int k = 0; k < numActiveVoices; ++k)
                if (const int v = activeVoiceList[k]; ((graph->resting[ni] >> v) & 1u) == 0)
                    runLane (ni, v, count, tapping ? tapIn : nullptr, tapOut);
        }
        else if ((graph->resting[ni] & 1u) == 0)
        {
            // sleep on silence, as below for one sample
            auto& sl = node.dsp->sleepState;
            const bool sleeps = node.dsp->sleepSwitchedOn();
            if (sleeps)
            {
                bool quietIn = true;
                for (const auto& e : graph->incoming[ni])
                    if (quietIn && ((node.dsp->audioInMask >> e.dstSock) & 1u) != 0)
                    {
                        const auto& src = *nodes[(size_t) e.srcNode];
                        if (! src.perVoice) quietIn = isQuiet (streamOf (e.srcNode, 0, e.srcSock), 2 * count);
                        else for (int k = 0; k < numActiveVoices && quietIn; ++k) quietIn = isQuiet (streamOf (e.srcNode, activeVoiceList[k], e.srcSock), 2 * count);
                    }
                sl.quietIn = quietIn ? juce::jmin (sl.quietIn + count, 1 << 30) : 0;
                if (sl.asleep && ! quietIn) node.dsp->wakeFromSleep();
            }
            else if (sl.asleep) node.dsp->wakeFromSleep();

            if (sl.asleep)
            {
                std::fill (graph->flows[ni].begin(), graph->flows[ni].end(), 0.0f);
                std::fill (node.outBuf.begin(), node.outBuf.end(), StereoFrame { 0.0f, 0.0f });
            }
            else
            {
                runLane (ni, -1, count, tapping ? tapIn : nullptr, tapOut);
                if (sleeps)
                {
                    bool quietOut = true;
                    for (int i = 0; i < node.numOut && quietOut; ++i)
                        if (((node.dsp->audioOutMask >> i) & 1u) != 0) quietOut = isQuiet (streamOf ((int) ni, 0, i), 2 * count);
                    sl.quietOut = quietOut ? juce::jmin (sl.quietOut + count, 1 << 30) : 0;
                    if (sl.quietOut >= sleepOutNeed && sl.quietIn >= node.sleepInNeed)
                    {
                        sl.asleep = true;
                        sl.paramSum = node.dsp->baseParamSum();
                        sl.sampleCounter = node.dsp->getSampleChangeCounter();
                        node.dsp->sleepingNow.store (true, std::memory_order_relaxed);
                    }
                }
            }
        }
        if (tapping) for (int t = 0; t < count; ++t) node.dsp->tapWrite (tapIn[t], tapOut[t]);
        if (timed) node.dsp->cpuNs += (double) std::chrono::duration_cast<std::chrono::nanoseconds> (std::chrono::steady_clock::now() - t0).count();
    };

    // one sample of a node's outputs, from its streams to its frames or back
    auto carry = [&, this] (int ni, int t, bool toFrames)
    {
        auto& n = *nodes[(size_t) ni];
        const int lanes = n.perVoice ? numActiveVoices : 1;
        for (int k = 0; k < lanes; ++k)
        {
            const int v = n.perVoice ? activeVoiceList[k] : 0;
            float* f = streamOf (ni, v, 0) + 2 * t;
            StereoFrame* frames = n.perVoice ? n.outV.data() + (size_t) (v * n.numOut) : n.outBuf.data();
            for (int i = 0; i < n.numOut; ++i, f += kStreamSize)
            {
                if (toFrames) { frames[i][0] = f[0]; frames[i][1] = f[1]; }
                else          { f[0] = frames[i][0]; f[1] = frames[i][1]; }
            }
        }
    };

    // who rests in this chunk: all it plays into rests too, or is deaf to it (a shut envelope)
    const bool resting = aquanode::cpuSleepEnabled().load (std::memory_order_relaxed);
    auto whoRests = [&, this]
    {
        juce::uint32 playing = 0;
        for (int k = 0; k < numActiveVoices; ++k) playing |= 1u << activeVoiceList[k];
        for (size_t ni = nodes.size(); ni-- > 0;)
        {
            graph->resting[ni] = 0;
            const auto lanes = nodes[ni]->perVoice ? playing : 1u;
            if (! graph->behind[ni].empty())
                for (int v = 0; v < kMaxVoices; ++v)
                    if (((lanes >> v) & 1u) != 0) graph->deaf[ni * (size_t) kMaxVoices + (size_t) v] = resting ? (signed char) graph->chunked[ni]->ignoresNow (v) : (signed char) -1;
            if (! resting || graph->canRest[ni] == 0 || nodes[ni]->dsp->tapOn.load (std::memory_order_relaxed)) continue;
            auto bits = lanes;
            for (const auto& l : graph->listeners[ni])
            {
                auto fine = graph->resting[(size_t) l.node];
                if (! graph->behind[(size_t) l.node].empty())
                    for (int v = 0; v < kMaxVoices; ++v)
                        if (((bits >> v) & 1u) != 0 && l.socket >= 0 && graph->deaf[(size_t) l.node * (size_t) kMaxVoices + (size_t) v] == l.socket) fine |= 1u << v;
                bits &= fine;
                if (bits == 0) break;
            }
            graph->resting[ni] = bits;
        }
    };

    // (7.6.2) the lights in the cables (WireMeter.h): how loud every output with an audio
    // cable in it is, its voices summed as the cable carries them. Only while an editor shows
    // them; a module that runs sample by sample is looked at every fourth sample
    const bool wireLights = wireLightsWanted.load (std::memory_order_relaxed) && ! graph->wireTaps.empty();
    auto watchWires = [&, this] (int count)
    {
        const bool look = graph->chunky || (wireClock & 3u) == 0;
        wireClock += (juce::uint32) count;
        if (look)
            for (const auto& tap : graph->wireTaps)
            {
                const auto& n = *nodes[(size_t) tap.node];
                const int lanes = n.perVoice ? numActiveVoices : 1;
                float squares = 0.0f;
                if (graph->chunky && graph->chunked[(size_t) tap.node] != nullptr)
                {
                    float sum[kStreamSize] {};
                    for (int k = 0; k < lanes; ++k)
                    {
                        const int v = n.perVoice ? activeVoiceList[k] : 0;
                        if (((graph->resting[(size_t) tap.node] >> v) & 1u) != 0) continue;   // (nobody hears it: not worked out)
                        const float* f = streamOf (tap.node, v, tap.socket);
                        for (int i = 0; i < 2 * count; ++i) sum[i] += f[i];
                    }
                    for (int i = 0; i < 2 * count; ++i) squares += sum[i] * sum[i];
                    squares /= (float) (2 * count);
                }
                else
                {
                    float l = 0.0f, r = 0.0f;
                    for (int k = 0; k < lanes; ++k)
                    {
                        const auto& f = n.perVoice ? n.outV[(size_t) (activeVoiceList[k] * n.numOut + tap.socket)] : n.outBuf[(size_t) tap.socket];
                        l += f[0];
                        r += f[1];
                    }
                    squares = 0.5f * (l * l + r * r);
                }
                tap.meter->hear (squares, count);
            }
        if ((wireLeft -= count) > 0.0)
            return;
        wireLeft += currentSampleRate / aquanode::WireMeter::kPerSecond;
        const auto tick = wireTick.load (std::memory_order_relaxed);
        for (const auto& tap : graph->wireTaps)
            tap.meter->put (tick, nodes[(size_t) tap.node]->dsp->outputTrim());
        wireTick.store (tick + 1, std::memory_order_release);
    };

    size_t nextDriver = 0;      // note drivers asked ahead of time: the one whose notes wait, and how many
    int notesWaiting = 0;
    bool askedAhead = false;
    for (int s = 0; s < numSamples;)
    {
        // sample-accurate MIDI -> global voice events (omni)
        while (midiIt != midiEnd && (*midiIt).samplePosition <= s)
        {
            const auto rawMsg = (*midiIt).getMessage();
            auto msg = rawMsg;
            noteHeldKey (rawMsg);
            // (6.9.15) the MPE module's Bend Range: a member channel's bend scaled from MPE's 48
            // semitones, for everything that hears it (the voices, the plugins, MIDI Add)
            if (mpe && msg.isPitchWheel() && msg.getChannel() >= 2 && midiState.mpeBendRange < 47.999f)
                msg = juce::MidiMessage::pitchWheel (msg.getChannel(), juce::jlimit (0, 16383,
                          8192 + (int) std::lround ((msg.getPitchWheelValue() - 8192) * (double) midiState.mpeBendRange / 48.0)));

            // one of the on-screen keys' own (pressure, bend, slide): played, not learned
            screenMidiNow = false;
            if (! screenMidi.empty() && ! msg.isNoteOnOrOff())
                for (auto it = screenMidi.begin(); it != screenMidi.end(); ++it)
                    if (it->getRawDataSize() == rawMsg.getRawDataSize()
                        && std::memcmp (it->getRawData(), rawMsg.getRawData(), (size_t) rawMsg.getRawDataSize()) == 0)
                    {
                        screenMidi.erase (it);
                        screenMidiNow = true;
                        break;
                    }

            // hosted plugins hear the host MIDI as it is: notes when their
            // Midi In is empty, everything else always
            const bool keyLeftOut = msg.isNoteOn()
                                    && (aquanode::tuning::shouldFilterNote (msg.getNoteNumber()) || keyDiscarded (msg.getNoteNumber()));
            if (! graph->rawNodes.empty() && ! keyLeftOut)
            {
                const bool isNote = msg.isNoteOnOrOff();
                // (6.9.12) with MPE, a finger's own bend, pressure and Slide (on its
                // member channel) belong to its note: only what plays the keys hears
                // them - a plugin fed by MIDI Add has its own notes on those channels,
                // and the finger's bend would detune whichever of them sat there
                const bool fingerExpression = mpe && msg.getChannel() >= 2
                    && (msg.isPitchWheel() || msg.isChannelPressure() || msg.isAftertouch()
                        || (msg.isController() && msg.getControllerNumber() == 74));
                for (int ni : ((isNote || fingerExpression) ? graph->keyboardRawNodes : graph->rawNodes))
                {
                    // (7.2.0) whether it came from the played keys (and not a cable into Midi In)
                    auto& dsp = *nodes[(size_t) ni]->dsp;
                    dsp.rawMidiFromKeys = isNote || fingerExpression;
                    dsp.deliverRawMidi (msg);
                    dsp.rawMidiFromKeys = false;
                }
            }
            if (keyLeftOut)
                {}   // a key the tuning's keyboard map (or a Global Discard MIDI) leaves out
            else if (mpe && msg.getChannel() >= 2 && ! msg.isNoteOff() && ! msg.isAllNotesOff() && ! msg.isAllSoundOff())
                mpeMessage (*graph, msg);   // a member channel: its note's own expression
            else if (msg.isNoteOn())
                keyboardEvent (*graph, { msg.getNoteNumber(), msg.getFloatVelocity(), true });
            else if (msg.isNoteOff())
            {
                if (mpe && msg.getChannel() >= 2 && mpeChanNote[msg.getChannel()] == msg.getNoteNumber())
                    mpeChanNote[msg.getChannel()] = -1;   // the finger let go
                keyboardEvent (*graph, { msg.getNoteNumber(), 0.0f, false });
            }
            else if (msg.isAllNotesOff() || msg.isAllSoundOff())
            {
                std::fill (std::begin (sustainedKeys), std::end (sustainedKeys), false);
                engineAllNotesOff (*graph);
            }
            else
                handleControlMessage (*graph, msg);
            screenMidiNow = false;
            ++midiIt;
        }

        // note drivers run on their own clock, emitting their own notes
        // (several per sample for a Piano Roll chord, each with a velocity),
        // which travel down whatever their Midi Out is patched into
        {
            size_t from = 0;
            if (askedAhead)
            {
                for (int ev = 0; ev < notesWaiting; ++ev)
                    emitMidi (*graph, graph->midiDrivers[nextDriver].instanceId, driverEvents[ev], 0);
                from = nextDriver + 1;
                askedAhead = false;
            }
            for (size_t k = from; k < graph->midiDrivers.size(); ++k)
            {
                const auto& md = graph->midiDrivers[k];
                const int numEvents = md.dsp->midiDriverAdvanceEvents (currentSampleRate, driverEvents, kMaxDriverEventsPerSample);
                for (int ev = 0; ev < numEvents; ++ev)
                    emitMidi (*graph, md.instanceId, driverEvents[ev], 0);
            }
        }

        // released voices die once their patch-wide tail has elapsed
        juce::uint32 keptOpen = 0;
        for (int v = 0; v < kMaxVoices; ++v)
        {
            if (voiceStates[v].active && ! voiceStates[v].held)
            {
                bool heldOpen = false;
                for (const auto* h : graph->voiceHolders)
                    if (h->voiceHeldOpen (v)) { heldOpen = true; break; }
                if (heldOpen)
                {
                    keptOpen |= 1u << v;
                    continue;
                }
                voiceStates[v].countdown -= invSr;
                if (voiceStates[v].countdown <= 0.0)
                    deactivateVoice (nodes, v);
            }
        }

        // as many samples as nothing happens in: no event, no voice that ends, no note of a driver
        if (inertiaNow != nullptr)
        {
            inertiaClock = inertiaFrom + s;
            if (s >= inertiaNext)
            {
                const int step = juce::jmin (kChunkSize, numSamples - s);
                glider.advance (step, *inertiaNow, [] (void* owner, int index, float place, bool arrived) { static_cast<SynthModule*> (owner)->inertiaPut (index, place, arrived); });
                inertiaNext = s + step;
            }
        }

        int count = 1;
        if (graph->chunky)
        {
            count = juce::jmin (kChunkSize, numSamples - s);
            if (midiIt != midiEnd) count = juce::jlimit (1, count, (*midiIt).samplePosition - s);
            for (int v = 0; v < kMaxVoices; ++v)
                if (voiceStates[v].active && ! voiceStates[v].held && ((keptOpen >> v) & 1u) == 0)
                    count = juce::jlimit (1, count, (int) (voiceStates[v].countdown * currentSampleRate));
            for (int t = 1; t < count && ! askedAhead; ++t)
                for (size_t k = 0; k < graph->midiDrivers.size(); ++k)
                {
                    notesWaiting = graph->midiDrivers[k].dsp->midiDriverAdvanceEvents (currentSampleRate, driverEvents, kMaxDriverEventsPerSample);
                    if (notesWaiting <= 0) continue;
                    askedAhead = true;
                    nextDriver = k;
                    count = t;
                    break;
                }
        }

        float left[kChunkSize] {}, right[kChunkSize] {};
        if (! graph->chunky)
            runNodes (s, 0, nodes.size(), left[0], right[0]);
        else
        {
            whoRests();
            for (const auto& piece : graph->pieces)
            {
                if (piece.chunk) { runChunk ((size_t) piece.first, count); continue; }
                // sample by sample: what comes from other pieces laid out before each, what goes to them kept after it
                for (int t = 0; t < count; ++t)
                {
                    for (const int ni : piece.loads) carry (ni, t, true);
                    runNodes (s + t, (size_t) piece.first, (size_t) piece.end, left[t], right[t]);
                    for (const int ni : piece.stores) carry (ni, t, false);
                }
            }
            for (int v = 0; v < kMaxVoices; ++v)
                if (voiceStates[v].active && ! voiceStates[v].held && ((keptOpen >> v) & 1u) == 0)
                    for (int t = 1; t < count; ++t) voiceStates[v].countdown -= invSr;
        }

        for (int t = 0; t < count; ++t)
        {
            float sumL = left[t], sumR = right[t];
            if (softClip > 0.0f)
                outputClipper.process (sumL, sumR, softClip);
            outL[s + t] = sumL;
            if (outR != nullptr)
                outR[s + t] = sumR;
        }
        if (wireLights) watchWires (count);
        s += count;
    }
    inertiaClock = inertiaFrom + numSamples;

    // (7.6.3) the knobs as the cables have them now, for the graphs on the cards: of the newest note, where each has its own
    for (size_t ni = 0; ni < nodes.size(); ++ni)
    {
        const auto& pedges = graph->incomingParams[ni];
        auto& node = *nodes[ni];
        const int controls = juce::jmin (node.dsp->graphInputs(), node.numIn - 1);
        if (pedges.empty() && controls < 1) continue;
        int voice = -1, heard = 0;
        if (node.perVoice)
            for (int k = 0; k < numActiveVoices; ++k)
            {
                const int v = activeVoiceList[k];
                if (graph->midi[ni].gated && ! node.voiceHeard[v]) continue;
                ++heard;
                if (voice < 0 || voiceStates[v].order > voiceStates[voice].order) voice = v;
            }
        for (int i = 1; i <= controls; ++i)
        {
            StereoFrame sum { 0.0f, 0.0f };
            if (! node.perVoice || voice >= 0)
                for (const auto& e : graph->incoming[ni])
                {
                    if (e.dstSock != i) continue;
                    const auto& src = *nodes[(size_t) e.srcNode];
                    if (! src.perVoice) accumulateEdge (sum, src.outBuf[(size_t) e.srcSock], e);
                    else if (voice >= 0) accumulateEdge (sum, src.outV[(size_t) (voice * src.numOut + e.srcSock)], e);
                    else for (int k = 0; k < numActiveVoices; ++k) accumulateEdge (sum, src.outV[(size_t) (activeVoiceList[k] * src.numOut + e.srcSock)], e);
                }
            node.dsp->sayPlayedIn (i, sum[0]);
        }
        if (! node.perVoice || heard == 1)          // (one lane: what its knobs have been given is still there)
        {
            for (const auto& pe : pedges) node.dsp->sayPlayed (pe.paramIdx, node.dsp->paramModNow (pe.paramIdx));
            continue;
        }
        for (size_t i = 0; i < pedges.size(); ++i)
        {
            const int knob = pedges[i].paramIdx;
            float mod = 0.0f;
            if (voice >= 0)
                for (const auto& pe : pedges)
                {
                    if (pe.paramIdx != knob) continue;
                    const auto& src = *nodes[(size_t) pe.srcNode];
                    float value = 0.0f;
                    const auto add = [&value] (const aquanode::StereoFrame& f) { value += 0.5f * (f[0] + f[1]); };
                    if (src.perVoice) add (src.outV[(size_t) (voice * src.numOut + pe.srcSock)]);
                    else add (src.outBuf[(size_t) pe.srcSock]);
                    if (! pe.absolute) { mod += (value * pe.polMul + pe.polAdd) * pe.scale; continue; }
                    if (pe.absoluteSource != nullptr && ! pe.absoluteSource->drivesKnobsNow()) continue;
                    const float v = juce::jlimit (0.0f, 1.0f, value), span = pe.maxValue - pe.minValue;
                    mod += std::abs (pe.depth) * ((pe.depth >= 0.0f ? pe.minValue + v * span : pe.maxValue - v * span) - node.dsp->liveBase (knob));
                }
            node.dsp->sayPlayed (knob, mod);
        }
    }

    // CPU / RAM module: this block's shares (of real time), and each meter's chain
    {
        const double blockNs = 1.0e9 * (double) numSamples / juce::jmax (1.0, currentSampleRate);
        const double used = (double) std::chrono::duration_cast<std::chrono::nanoseconds> (std::chrono::steady_clock::now() - blockStartTime).count();
        meterGlobalShare += 0.03f * ((float) (used / blockNs) - meterGlobalShare);
        if (metering)
        {
            // hosted plugins: their own exact time, every block
            for (const auto& n : nodes)
            {
                auto& d = *n->dsp;
                if (! d.timesItself()) continue;
                const float now = (float) (d.cpuNs / blockNs);
                d.cpuNs = 0.0;
                const float prev = d.cpuShare.load (std::memory_order_relaxed);
                d.cpuShare.store (prev + 0.03f * (now - prev), std::memory_order_relaxed);
            }
            // the module whose turn it is: its window so far, and on to the next when it is over
            if (meterNode >= (int) nodes.size()) { meterNode = 0; meterWindowLeft = 0; }
            if (meterWindowLen <= 0 || meterWindowLeft <= 0)
            {
                meterWindowLen = meterWindowLeft = juce::jmax (numSamples, (int) (0.1 * currentSampleRate));
                meterWindowNs = 0.0;
            }
            if (meterNode < (int) nodes.size())
            {
                auto& d = *nodes[(size_t) meterNode]->dsp;
                if (d.timesItself()) meterWindowLeft = 0;   // (a hosted plugin: nothing to do, on to the next)
                else { meterWindowNs += d.cpuNs; d.cpuNs = 0.0; meterWindowLeft -= numSamples; }
                if (meterWindowLeft <= 0)
                {
                    if (! d.timesItself())
                    {
                        const double windowNs = 1.0e9 * (double) (meterWindowLen - meterWindowLeft) / juce::jmax (1.0, currentSampleRate);
                        const float now = (float) (meterWindowNs / juce::jmax (1.0, windowNs));
                        const float prev = d.cpuShare.load (std::memory_order_relaxed);
                        d.cpuShare.store (prev <= 0.0f ? now : prev + 0.5f * (now - prev), std::memory_order_relaxed);
                    }
                    meterNode = (meterNode + 1) % (int) nodes.size();
                    meterWindowLeft = 0;
                }
            }
            for (const auto& m : graph->cpuMeters)
            {
                aquanode::SynthModule::CpuReading r;
                r.globalShare = meterGlobalShare;
                r.connected = m.connected;
                for (int ni : m.upstream)
                {
                    const auto& inst = *nodes[(size_t) ni];
                    const float share = inst.dsp->cpuShare.load (std::memory_order_relaxed);
                    r.chainShare += share;
                    r.chainRam += inst.dsp->ramBytes.load (std::memory_order_relaxed);
                    // the three heaviest
                    int at = r.numTop;
                    while (at > 0 && r.topShare[at - 1] < share) --at;
                    if (at < 3)
                    {
                        for (int k = juce::jmin (2, r.numTop); k > at; --k) { r.topShare[k] = r.topShare[k - 1]; r.topName[k] = r.topName[k - 1]; }
                        r.topShare[at] = share;
                        r.topName[at] = inst.reg != nullptr ? &inst.reg->descriptor.displayName : nullptr;
                        r.numTop = juce::jmin (3, r.numTop + 1);
                    }
                }
                r.chainShare = juce::jmin (r.chainShare, juce::jmax (r.globalShare, 0.0f));   // (a chain is never more than the whole)
                m.dsp->setCpuReading (r);
            }
        }
    }

    if (! guarding && outside.broke)   // (here, or in an engine inside the patch)
        loopBrokeSomething.store (true, std::memory_order_relaxed);

    // Safety net (the last one: SignalGuard.h catches a loop that ran away at
    // the module it broke, and Audio Out plays NaN as silence, so next to nothing
    // gets this far): if anything in the patch produced NaN or infinity, never
    // hand it to the host - a single NaN reaching a DAW channel can silence a
    // whole bus (its reverbs and EQs keep recirculating it). The block is
    // muted and every module's state is wiped, so the patch heals itself on
    // the next block instead of staying broken.
    bool finite = true;
    for (int ch = 0; ch < buffer.getNumChannels() && finite; ++ch)
    {
        const auto* d = buffer.getReadPointer (ch);
        for (int i = 0; i < numSamples; ++i)
            if (! std::isfinite (d[i]))
            {
                finite = false;
                break;
            }
    }
    if (! finite)
    {
        buffer.clear();
        resetAllPending.store (true, std::memory_order_release);
    }
}

const juce::Array<int>& AquanodeModularAudioProcessor::blockSizeChoices()
{
    static const juce::Array<int> c { 1, 2, 4, 8, 16, 32, 64, 128, 256, 512 };
    return c;
}

