// Aquanode Modular - Bassmaker
#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace bassmaker;

//==============================================================================
juce::String BassmakerProcessor::display (int p, float v)
{
    const auto& i = info (p);
    const auto percent = [] (float x) { return juce::String (juce::roundToInt (x * 100.0f)); };
    const auto signedText = [] (float x, int places) { return (x > 0.0f ? "+" : "") + juce::String (x, places); };
    const auto seconds = [] (float s) { return s < 0.1f ? juce::String (s * 1000.0f, s < 0.01f ? 1 : 0) + " ms" : s < 1.0f ? juce::String (juce::roundToInt (s * 1000.0f)) + " ms" : juce::String (s, 2) + " s"; };
    const auto hertz = [] (float f) { return f < 1.0f ? juce::String (f, 2) + " Hz" : f < 100.0f ? juce::String (f, 1) + " Hz" : f < 1000.0f ? juce::String (juce::roundToInt (f)) + " Hz" : juce::String (f / 1000.0f, 2) + " kHz"; };

    switch (p)
    {
        case pOsc2Detune:                 return signedText (curve::detuneCents (v), 1) + " ct";
        case pTune:                       return signedText (v * 100.0f, 0) + " ct";
        case pOsc2Semi:                   return "+" + juce::String (juce::roundToInt (v));
        case pOsc1Env: case pOsc2Env:     return signedText (v * curve::envToPitch, 1) + " st";
        case pOsc1Lfo: case pOsc2Lfo:     return signedText (curve::lfoToPitch (v), 2) + " st";
        case pOsc1Pw: case pOsc2Pw:       return juce::String (juce::roundToInt (curve::duty (v) * 100.0f)) + " %";
        case pLfoSpeed:                   return v < 0.025f ? juce::String ("still") : hertz (curve::lfoHertz (v));
        case pLfoDelay:                   return v < 0.02f ? juce::String ("at once") : seconds (curve::lfoDelaySeconds (v));
        case pCutoff:                     return percent (v);
        case pFilterEnv:                  return signedText (v * 9.0f, 1) + " oct";
        case pFilterLfo:                  return juce::String::fromUTF8 ("\xc2\xb1") + juce::String (std::abs (curve::lfoToFilter (v)) * 10.0f, 1) + " oct";
        case pAttack1: case pAttack2:     return seconds (curve::attackSeconds (v));
        case pDecay1: case pDecay2: case pRelease1: case pRelease2: return seconds (curve::decaySeconds (v));
        case pPortamento:                 return v < 0.02f ? juce::String ("off") : seconds (3.0f * curve::glideTau (v));
        case pBendRange:                  return juce::String (juce::roundToInt (v)) + " st";
        case pVoices:                     return juce::String (juce::roundToInt (v));
        default: break;
    }
    if (i.kind == Kind::bipolar) return signedText (v * 100.0f, 0);
    return percent (v);
}

juce::AudioProcessorValueTreeState::ParameterLayout BassmakerProcessor::layout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    for (int p = 0; p < numParams; ++p)
    {
        const auto& i = info (p);
        const juce::ParameterID id { i.id, 1 };
        switch (i.kind)
        {
            case Kind::choice:
                l.add (std::make_unique<juce::AudioParameterChoice> (id, i.name, juce::StringArray::fromTokens (juce::CharPointer_UTF8 (i.choices), "|", ""), (int) i.def));
                break;
            case Kind::toggle:
                l.add (std::make_unique<juce::AudioParameterBool> (id, i.name, i.def > 0.5f));
                break;
            case Kind::integer:
                l.add (std::make_unique<juce::AudioParameterInt> (id, i.name, (int) i.lo, (int) i.hi, (int) i.def,
                                                                  juce::AudioParameterIntAttributes().withStringFromValueFunction ([p] (int v, int) { return display (p, (float) v); })));
                break;
            default:
                l.add (std::make_unique<juce::AudioParameterFloat> (id, i.name, juce::NormalisableRange<float> (i.lo, i.hi), i.def,
                                                                    juce::AudioParameterFloatAttributes().withStringFromValueFunction ([p] (float v, int) { return display (p, v); })));
                break;
        }
    }
    // the arpeggiator's, beside the sound: a preset leaves them alone
    const auto whole = [] (const char* after, bool sign) { return juce::AudioParameterIntAttributes().withStringFromValueFunction ([after, sign] (int v, int) { return juce::String (sign && v > 0 ? "+" : "") + juce::String (v) + after; }); };
    juce::StringArray styles;
    for (int i = 0; i < Acid303Pattern::kNumHookStyles; ++i) styles.add (Acid303Pattern::hookStyleName (i));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { arpId (0), 1 }, "Arpeggiator", false));
    l.add (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { arpId (1), 1 }, "Arp Bars", 1, (int) Acid303Pattern::kMaxBars, 1, whole ("", false)));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { arpId (2), 1 }, "Arp Tempo", juce::NormalisableRange<float> (20.0f, 300.0f, 0.5f), 126.0f));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { arpId (3), 1 }, "Arp Host Tempo", false));
    l.add (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { arpId (4), 1 }, "Arp Key", -24, 12, 0, whole (" st", true)));
    l.add (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { arpId (5), 1 }, "Arp Swing", 0, 100, 0, whole (" %", false)));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { arpId (6), 1 }, "Arp Style", styles, 0));
    return l;
}

//==============================================================================
BassmakerProcessor::BassmakerProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Bassmaker", layout())
{
    for (int p = 0; p < numParams; ++p)
        raw[(size_t) p] = apvts.getRawParameterValue (info (p).id);
    for (int i = 0; i < 7; ++i)
        arpRaw[(size_t) i] = apvts.getRawParameterValue (arpId (i));
    engine.noteToHz = [] (double note) { return aquanode::tuning::noteToHz (note); };
    setCurrentProgram (0);
}

bool BassmakerProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void BassmakerProcessor::prepareToPlay (double sampleRate, int)
{
    engine.set (values());
    engine.prepare (sampleRate);
    arp.prepare (sampleRate);
    patternSeen = 0;
}

void BassmakerProcessor::handle (const juce::MidiMessage& m)
{
    const int ch = juce::jlimit (1, 16, m.getChannel());
    if (arp.isRunning() && m.isNoteOnOrOff())   { if (m.isNoteOn()) arp.setRoot (m.getNoteNumber()); }     // the line moves there
    else if (m.isNoteOn())             { if (! aquanode::tuning::shouldFilterNote (m.getNoteNumber())) engine.noteOn (ch, m.getNoteNumber(), m.getFloatVelocity()); }
    else if (m.isNoteOff())            engine.noteOff (ch, m.getNoteNumber());
    else if (m.isPitchWheel())         engine.bend (ch, (float) (m.getPitchWheelValue() - 8192) / 8192.0f);
    else if (m.isChannelPressure())    engine.pressure (ch, (float) m.getChannelPressureValue() / 127.0f);
    else if (m.isAftertouch())         engine.pressure (ch, (float) m.getAfterTouchValue() / 127.0f);
    else if (m.isSustainPedalOn())     engine.sustainPedal (true);
    else if (m.isSustainPedalOff())    engine.sustainPedal (false);
    else if (m.isController())
    {
        const int c = m.getControllerNumber();
        if (c == 1)        engine.wheel ((float) m.getControllerValue() / 127.0f);
        else if (c == 74)  engine.slide (ch, (float) m.getControllerValue() / 127.0f);
        else if (c == 120) engine.allSoundOff();
        else if (c >= 123) engine.allNotesOff();
    }
}

void BassmakerProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    if (resetWanted.exchange (false)) { arp.restart (engine); engine.reset(); }
    engine.set (values());

    double beats = 2.0, beat = -1.0;
    const double rate = getSampleRate() > 0.0 ? getSampleRate() : 48000.0;
    if (auto* head = getPlayHead())
        if (const auto pos = head->getPosition())
        {
            if (const auto bpm = pos->getBpm()) beats = *bpm / 60.0;
            if (pos->getIsPlaying())
                if (const auto ppq = pos->getPpqPosition()) beat = *ppq;
        }

    if (const int v = patternVersion.load (std::memory_order_acquire); v != patternSeen)
    {
        const juce::SpinLock::ScopedTryLockType sl (patternLock);
        if (sl.isLocked()) { arp.setPattern (patternPending); patternSeen = v; }
    }
    ArpSettings line;
    line.playing = arpOn() && arpRunning.load (std::memory_order_relaxed);
    line.bars = arpBars();
    line.bpm = juce::jlimit (10.0, 999.0, arpRaw[3]->load() > 0.5f ? beats * 60.0 : (double) arpRaw[2]->load());
    line.key = juce::roundToInt (arpRaw[4]->load());
    line.swing = arpRaw[5]->load() * 0.01f;
    tempoShown.store (line.bpm, std::memory_order_relaxed);
    if (arpRestart.exchange (false)) arp.restart (engine);
    arp.set (line, engine);

    patchTempo.store (beats * 60.0, std::memory_order_relaxed);

    const int total = buffer.getNumSamples();
    auto* out = buffer.getWritePointer (0);
    int at = 0;
    const auto renderTo = [&] (int end)
    {
        while (at < end)
        {
            const bool running = arp.isRunning();
            const int n = running ? juce::jmin (end - at, arp.until()) : end - at;
            // (the LFO's clock is the line's while it plays, the song's otherwise)
            if (running) engine.render (out + at, n, line.bpm / 60.0, arp.beats());
            else         engine.render (out + at, n, beats, beat >= 0.0 ? beat + at / rate * beats : -1.0);
            at += n;
            if (running) arp.moved (n, engine);
        }
    };
    for (const auto meta : midi)
    {
        renderTo (juce::jlimit (at, total, meta.samplePosition));
        handle (meta.getMessage());
    }
    renderTo (total);
    for (int c = 1; c < buffer.getNumChannels(); ++c)
        buffer.copyFrom (c, 0, buffer, 0, 0, total);
    midi.clear();
}

//==============================================================================
Values BassmakerProcessor::values() const
{
    Values v;
    for (int p = 0; p < numParams; ++p)
        v[(size_t) p] = raw[(size_t) p]->load (std::memory_order_relaxed);
    return v;
}

void BassmakerProcessor::apply (const Values& v, const juce::String& name, int factoryIndex)
{
    for (int p = 0; p < numParams; ++p)
        if (auto* q = apvts.getParameter (info (p).id))
            q->setValueNotifyingHost (q->convertTo0to1 (juce::jlimit (info (p).lo, info (p).hi, v[(size_t) p])));
    presetName = name;
    program = juce::jmax (0, factoryIndex);
    saved = values();
}

bool BassmakerProcessor::isEdited() const
{
    const auto v = values();
    for (int p = 0; p < numParams; ++p)
        if (std::abs (v[(size_t) p] - saved[(size_t) p]) > 1.0e-4f)
            return true;
    return false;
}

void BassmakerProcessor::setCurrentProgram (int index)
{
    const auto& bank = factory();
    if (index < 0 || index >= (int) bank.size()) return;
    apply (bank[(size_t) index].values(), bank[(size_t) index].name, index);
}

const juce::String BassmakerProcessor::getProgramName (int index)
{
    const auto& bank = factory();
    return index >= 0 && index < (int) bank.size() ? juce::String (bank[(size_t) index].name) : juce::String();
}

void BassmakerProcessor::setArpPattern (const Acid303Pattern& p)
{
    patternShown = p;
    {
        const juce::SpinLock::ScopedLockType sl (patternLock);
        patternPending = p;
    }
    patternVersion.fetch_add (1, std::memory_order_release);
}

//==============================================================================
std::unique_ptr<juce::XmlElement> BassmakerProcessor::toXml (const juce::String& name) const
{
    auto e = std::make_unique<juce::XmlElement> ("BassmakerPreset");
    e->setAttribute ("version", 1);
    e->setAttribute ("name", name);
    const auto v = values();
    for (int p = 0; p < numParams; ++p)
    {
        auto* x = e->createNewChildElement ("Param");
        x->setAttribute ("id", info (p).id);
        x->setAttribute ("value", juce::String (v[(size_t) p], 6));
    }
    return e;
}

bool BassmakerProcessor::fromXml (const juce::XmlElement& e, const juce::String& fallbackName)
{
    if (! e.hasTagName ("BassmakerPreset")) return false;
    auto v = defaults();        // (a knob the file does not know stands at its default)
    for (auto* x : e.getChildWithTagNameIterator ("Param"))
        for (int p = 0; p < numParams; ++p)
            if (x->getStringAttribute ("id") == info (p).id)
                if (const double d = x->getDoubleAttribute ("value", v[(size_t) p]); std::isfinite (d))
                    v[(size_t) p] = (float) d;
    auto name = e.getStringAttribute ("name");
    apply (v, name.isNotEmpty() ? name : fallbackName);
    return true;
}

juce::MemoryBlock BassmakerProcessor::presetData (const juce::String& name) const
{
    juce::MemoryBlock out;
    const auto text = toXml (name.isNotEmpty() ? name : presetName)->toString();
    out.append (text.toRawUTF8(), text.getNumBytesAsUTF8());
    return out;
}

bool BassmakerProcessor::loadPresetData (const juce::MemoryBlock& data, const juce::String& fallbackName, juce::String& error)
{
    if (const auto xml = juce::parseXML (data.toString()))
        if (fromXml (*xml, fallbackName))
            return true;
    error = "That is not a Bassmaker preset.";
    return false;
}

void BassmakerProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::XmlElement root ("Bassmaker");
    root.setAttribute ("uiScale", (double) uiScale);
    root.setAttribute ("program", program);
    root.addChildElement (toXml (presetName).release());
    juce::String was;
    for (auto f : saved) was << juce::String (f, 6) << ' ';
    root.setAttribute ("saved", was.trimEnd());
    auto* a = root.createNewChildElement ("Arpeggiator");
    for (int i = 0; i < 7; ++i) a->setAttribute (arpId (i), (double) arpRaw[(size_t) i]->load());
    a->setAttribute ("running", arpRunning.load());
    a->setAttribute ("pattern", patternShown.toString());
    copyXmlToBinary (root, dest);
}

void BassmakerProcessor::setStateInformation (const void* data, int size)
{
    const auto root = getXmlFromBinary (data, size);
    if (root == nullptr || ! root->hasTagName ("Bassmaker")) return;
    uiScale = (float) juce::jlimit (0.5, 2.0, root->getDoubleAttribute ("uiScale", 1.0));
    if (auto* e = root->getChildByName ("BassmakerPreset"))
        fromXml (*e, "Untitled");
    program = juce::jlimit (0, juce::jmax (0, getNumPrograms() - 1), root->getIntAttribute ("program"));
    if (auto* a = root->getChildByName ("Arpeggiator"))
    {
        for (int i = 0; i < 7; ++i)
            if (auto* q = apvts.getParameter (arpId (i)); q != nullptr && a->hasAttribute (arpId (i)))
                q->setValueNotifyingHost (q->convertTo0to1 ((float) a->getDoubleAttribute (arpId (i))));
        Acid303Pattern p;
        if (Acid303Pattern::fromString (a->getStringAttribute ("pattern"), p)) setArpPattern (p);
        arpRunning.store (a->getBoolAttribute ("running"));
    }
    const auto was = juce::StringArray::fromTokens (root->getStringAttribute ("saved"), " ", "");
    if (was.size() == numParams)
        for (int p = 0; p < numParams; ++p) saved[(size_t) p] = was[p].getFloatValue();
}

//==============================================================================
juce::StringArray BassmakerProcessor::rollKinds()
{
    juce::StringArray kinds { "Anything" };
    for (const auto& p : factory()) kinds.addIfNotAlreadyThere (p.group);
    return kinds;
}

juce::String BassmakerProcessor::roll (int kind, juce::uint32 seed)
{
    juce::Random r ((juce::int64) seed);
    const auto kinds = rollKinds();
    const auto group = kinds[juce::isPositiveAndBelow (kind, kinds.size()) && kind > 0 ? kind : 1 + r.nextInt (kinds.size() - 1)];
    std::vector<const Patch*> from;
    for (const auto& p : factory()) if (group == p.group) from.push_back (&p);
    // two sounds of that kind: each section of the new one comes from either, and its knobs then wander
    const auto a = from[(size_t) r.nextInt ((int) from.size())]->values(), b = from[(size_t) r.nextInt ((int) from.size())]->values();
    auto v = a;
    const std::initializer_list<std::pair<int, int>> sections { { pOsc1Wave, pOsc2PwSource }, { pLfoSpeed, pLfoSync }, { pCutoff, pSlope }, { pAttack1, pVelocity1 }, { pAttack2, pVelocity2 } };
    for (const auto& s : sections)
        if (r.nextBool())
            for (int p = s.first; p <= s.second; ++p) v[(size_t) p] = b[(size_t) p];
    // the filter's envelope belongs to its section
    const auto wander = [&] (int p, float by) { v[(size_t) p] = juce::jlimit (info (p).lo, info (p).hi, v[(size_t) p] + by * (r.nextFloat() * 2.0f - 1.0f)); };
    for (int p : { pMix, pLfoSpeed, pResonance }) wander (p, 0.1f);
    for (int p : { pCutoff, pFilterEnv }) wander (p, 0.06f);
    for (int p : { pDecay1, pRelease1, pDecay2, pSustain2 }) wander (p, 0.08f);
    if (std::abs (v[pOsc2Detune]) > 0.02f) wander (pOsc2Detune, 0.12f);
    for (int p : { pOsc1Pw, pOsc2Pw }) wander (p, 0.35f);
    if (r.nextInt (4) == 0) v[pOsc1Wave] = (float) r.nextInt (2);
    if (r.nextInt (4) == 0) v[pOsc2Wave] = (float) r.nextInt (2);
    if (group != "Zap" && r.nextInt (6) == 0) v[pOsc2Semi] = r.nextBool() ? 7.0f : 5.0f;
    v[pPoly] = group == "Poly" ? 1.0f : 0.0f;
    v[pVolume] = 0.5f * (a[pVolume] + b[pVolume]);

    static const char* first[] = { "Iron", "Copper", "Damp", "Heavy", "Quiet", "Crooked", "Midnight", "Oily", "Velvet", "Rusty", "Hollow", "Slow", "Bright", "Muddy", "Electric", "Lazy" };
    static const char* second[] = { "Anvil", "Bellows", "Chisel", "Mallet", "Lathe", "Rivet", "Pulley", "Crank", "Hinge", "Vice", "Piston", "Ladder", "Barrel", "Clamp", "Furnace", "Workshop" };
    const juce::String name = juce::String (first[r.nextInt (16)]) + " " + second[r.nextInt (16)];
    apply (v, name);
    return name;
}

juce::AudioProcessorEditor* BassmakerProcessor::createEditor() { return new BassmakerEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new BassmakerProcessor(); }
