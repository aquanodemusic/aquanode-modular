#include "NordicModules.h"
#include "NordicLook.h"
#include "NordicControl.h"
#include "NordicFx.h"

#include <JuceHeader.h>

using namespace aquanode;

namespace nordic
{
// the all-pass coefficients of an elliptic half-band filter (Valenzuela / Constantinides), worked out once
const std::array<float, 2 * HalfBand::kStages>& HalfBand::coefs()
{
    static const auto made = []
    {
        std::array<float, 2 * kStages> c {};
        constexpr int n = 2 * kStages, order = 2 * n + 1;
        const double transition = 0.0417;                       // 20 -> 28 kHz at 96
        const double k0 = std::tan ((1.0 - transition * 2.0) * juce::MathConstants<double>::pi / 4.0), k = k0 * k0;
        const double kk = std::pow (1.0 - k * k, 0.25), e = 0.5 * (1.0 - kk) / (1.0 + kk), e4 = e * e * e * e;
        const double q = e * (1.0 + e4 * (2.0 + e4 * (15.0 + 150.0 * e4)));
        for (int i = 0; i < n; ++i)
        {
            const double a = (i + 1) * juce::MathConstants<double>::pi / order;
            double num = 0.0, den = 0.5, sign = 1.0;
            for (int j = 0; j < 12; ++j, sign = -sign) num += sign * std::pow (q, j * (j + 1)) * std::sin ((2 * j + 1) * a);
            sign = -1.0;
            for (int j = 1; j < 12; ++j, sign = -sign) den += sign * std::pow (q, j * j) * std::cos (2 * j * a);
            const double w = std::pow (q, 0.25) * num / den, w2 = w * w;
            const double x = std::sqrt ((1.0 - w2 * k) * (1.0 - w2 / k)) / (1.0 + w2);
            c[(size_t) i] = (float) ((1.0 - x) / (1.0 + x));
        }
        return c;
    }();
    return made;
}

//==============================================================================
// How the knobs read
//==============================================================================
namespace
{
juce::String hertz (double f)
{
    return f >= 10000.0 ? juce::String (f / 1000.0, 1) + "k" : f >= 1000.0 ? juce::String (f / 1000.0, 2) + "k"
         : (f >= 100.0 ? juce::String (juce::roundToInt (f)) : juce::String (f, f < 10.0 ? 2 : 1)) + "Hz";
}

juce::String read (Read how, double v)
{
    switch (how)
    {
        case Read::Percent:  return juce::String (juce::roundToInt (v >= 127.0 ? 100.0 : v * 100.0 / 128.0)) + "%";
        case Read::Bipolar:  return (v > 64.0 ? "+" : "") + juce::String (v >= 127.0 ? 64 : juce::roundToInt (v) - 64);
        case Read::Note:     return (v >= 64.0 ? "+" : "") + juce::String (juce::roundToInt (v) - 64) + " st";
        case Read::Fine:     return (v >= 64.0 ? "+" : "") + juce::String (juce::roundToInt ((v - 64.0) * 100.0 / 128.0)) + " ct";
        case Read::Cutoff:   return hertz (440.0 * std::exp2 ((v - 60.0) / 12.0));
        case Read::Time:     { const double ms = envMillis ((float) v); return ms >= 1000.0 ? juce::String (ms / 1000.0, ms < 10000.0 ? 2 : 1) + "s" : (ms >= 10.0 ? juce::String (juce::roundToInt (ms)) : juce::String (ms, 1)) + "ms"; }
        case Read::Amp:      return "x" + juce::String (Level::ampGain ((float) v), 2);
        case Read::Shape:    return juce::String (juce::roundToInt (50.0 + 50.0 * knob01 ((float) v))) + "%";
        case Read::Count:    return juce::String (juce::roundToInt (v) + 1);
        case Read::Gain:     return (v > 64.0 ? "+" : "") + juce::String (18.0 * bipolar ((float) v), 1) + "dB";
        case Read::Bpm:      return juce::String (juce::roundToInt (ClkGen::tempoOf ((float) v))) + "bpm";
        case Read::DrumHz:   return hertz (20.02 * std::exp2 (v / 24.0));
        case Read::DrumRatio: return "x" + juce::String (std::exp2 (v / 48.0), 2);
        case Read::Quarter:  return (v >= 64.0 ? "+" : "") + juce::String ((v - 64.0) * 0.25, 2) + "st";
        case Read::CompDb:   return v >= 41.5 ? juce::String ("Off") : juce::String (juce::roundToInt (v) - 30) + "dB";
        case Read::CompRatio: return juce::String (Compressor::ratioOf ((float) v), 1) + ":1";
        case Read::Bits:     return v >= 11.5 ? juce::String ("Off") : juce::String (juce::roundToInt (v) + 1) + "bit";
        case Read::BandHz:   return hertz (20.0 * std::pow (800.0, v / 127.0));
        case Read::MidHz:    return hertz (100.0 * std::pow (80.0, v / 127.0));
        case Read::KeyName:  return juce::MidiMessage::getMidiNoteName (juce::roundToInt (v), true, true, 4);
        case Read::BreakKey: return juce::MidiMessage::getMidiNoteName (juce::roundToInt (v) + 21, true, true, 4);
        case Read::Detune:   return (v > 7.0 ? "+" : "") + juce::String (juce::roundToInt (v) - 7);
        case Read::LfoRate:
        case Read::Raw:      break;
    }
    return juce::String (juce::roundToInt (v));
}

// what was typed: "440", "1.2k", "300ms", "50%" - the knob position that reads nearest to it
double unread (Read how, const juce::String& text)
{
    const auto t = text.trim().toLowerCase();
    double want = t.retainCharacters ("0123456789.-").getDoubleValue();
    if (how == Read::Raw || how == Read::LfoRate) return want;
    if ((how == Read::Cutoff || how == Read::BandHz || how == Read::MidHz || how == Read::DrumHz) && t.containsChar ('k')) want *= 1000.0;
    if (how == Read::Time && t.containsChar ('s') && ! t.contains ("ms")) want *= 1000.0;
    auto value = [how] (double v) -> double
    {
        switch (how)
        {
            case Read::Percent: return v * 100.0 / 128.0;
            case Read::Bipolar: case Read::Note: return v - 64.0;
            case Read::Fine:    return (v - 64.0) * 100.0 / 128.0;
            case Read::Cutoff:  return 440.0 * std::exp2 ((v - 60.0) / 12.0);
            case Read::Time:    return envMillis ((float) v);
            case Read::Amp:     return Level::ampGain ((float) v);
            case Read::Shape:   return 50.0 + 50.0 * knob01 ((float) v);
            case Read::Count:   return v + 1.0;
            case Read::Gain:    return 18.0 * bipolar ((float) v);
            case Read::Bpm:     return ClkGen::tempoOf ((float) v);
            case Read::DrumHz:  return 20.02 * std::exp2 (v / 24.0);
            case Read::DrumRatio: return std::exp2 (v / 48.0);
            case Read::Quarter: return (v - 64.0) * 0.25;
            case Read::CompDb:  return v - 30.0;
            case Read::CompRatio: return Compressor::ratioOf ((float) v);
            case Read::Bits:    return v + 1.0;
            case Read::BandHz:  return 20.0 * std::pow (800.0, v / 127.0);
            case Read::MidHz:   return 100.0 * std::pow (80.0, v / 127.0);
            case Read::Detune:  return v - 7.0;
            case Read::Raw: case Read::LfoRate: case Read::KeyName: case Read::BreakKey: break;
        }
        return v;
    };
    int best = 0;
    for (int i = 1; i < 128; ++i)
        if (std::abs (value (i) - want) < std::abs (value (best) - want)) best = i;
    return best;
}
} // namespace

juce::Colour groupColour (Group g)
{
    switch (g)
    {
        case Group::Osc:    return juce::Colour (0xffd23b33);   // falu red
        case Group::Filter: return juce::Colour (0xff17817c);   // spruce teal
        case Group::Shaper: return juce::Colour (0xffc7623c);   // copper
        case Group::Env:    return juce::Colour (0xff2f9aa0);   // lake
        case Group::Lfo:    return juce::Colour (0xff3e59b5);   // cornflower
        case Group::Mixer:  return juce::Colour (0xffd18a2c);   // cloudberry
        case Group::Level:  return juce::Colour (0xff5d8f3e);   // moss
        case Group::Delay:  return juce::Colour (0xff7357a8);   // heather
        case Group::Effect: return juce::Colour (0xffa8467f);   // fireweed
        case Group::Logic:  return juce::Colour (0xffb39b1e);   // lichen
        case Group::Switch: return juce::Colour (0xff8a7357);   // bark
        case Group::Seq:    return juce::Colour (0xff2f80c2);   // fjord
        case Group::Note:   return juce::Colour (0xff566b95);   // dusk
        case Group::Random: return juce::Colour (0xffc2506a);   // rowan
        case Group::Patch:  return juce::Colour (0xff2c8f6b);   // northern lights
        case Group::InOut:  break;
    }
    return juce::Colour (0xff59646c);                           // granite
}
} // namespace nordic

//==============================================================================
// what plays by itself, or tells about the keys, can be given a stream of notes of its own
static bool takesMidi (const nordic::Spec& s) { return (s.group == nordic::Group::Osc && s.type != 165) || s.type == 1 || s.type == 199 || s.type == 156; }

ModuleDescriptor NordicModule::describe (int type)
{
    using namespace nordic;
    const auto& s = specOf (type);
    ModuleDescriptor d;
    d.typeId = juce::String ("plugin.nordic.") + s.id;
    d.displayName = juce::String ("Nordic - ") + s.title;
    d.description = s.about;
    d.section = s.group == Group::Osc ? ModuleSection::Oscillator : s.group == Group::Filter ? ModuleSection::Filter
              : s.group == Group::Shaper || s.group == Group::Effect || (s.group == Group::Delay && s.type != 178 && s.type != 179) ? ModuleSection::Effect : ModuleSection::Utility;
    d.accent = groupColour (s.group);
    d.searchKeywords = juce::String ("nordic swedish virtual analog modular ") + s.name + (s.type == 1002 ? " genetic mutation breed children" : s.type == 1001 ? " presets eight" : s.type == 1003 || s.type == 1004 ? " morph groups" : "");

    auto socket = [] (const Jack& j, juce::String id, bool in)
    {
        return j.kind == 'r' ? (in ? audioIn (id, j.label) : audioOut (id, j.label)) : (in ? modIn (id, j.label) : modOut (id, j.label));
    };
    for (int i = 0; i < (int) s.ins.size(); ++i)  d.sockets.push_back (socket (s.ins[(size_t) i], "in" + juce::String (i), true));
    if (takesMidi (s))                            d.sockets.push_back (midiIn ("addMidiIn", "Midi In"));
    for (int i = 0; i < (int) s.outs.size(); ++i)
    {
        auto o = socket (s.outs[(size_t) i], "out" + juce::String (i), false);
        // (what runs from 0 to 1, for a cable onto a knob: logic, velocities, wheels and pedals)
        o.unipolar = s.outs[(size_t) i].kind == 'y' || (s.type == 30 && i != 4) || (s.type == 1 && (i == 2 || i == 3 || i == 5)) || (s.type == 199 && i == 2) || (s.type == 156 && i > 0) || s.type == 71 || (s.type == 189 && i == 1);
        d.sockets.push_back (std::move (o));
    }

    for (int i = 0; i < (int) s.knobs.size(); ++i)
    {
        const auto& k = s.knobs[(size_t) i];
        const auto id = "p" + juce::String (i);
        if (k.choices != nullptr)
        {
            d.params.push_back (makeCombo (id, k.label, juce::StringArray::fromTokens (k.choices, "|", {}), k.def, k.row, k.units));
            if (k.lanes) d.params.back().routing();
            continue;
        }
        auto p = makeRotary (id, k.label, 0.0f, (float) k.most, (float) k.def, k.row, {}, false, 1.0f);
        p.textFromValue = [how = k.read] (double v) { return read (how, v); };
        p.valueFromText = [how = k.read] (const juce::String& t) { return unread (how, t); };
        if (k.hidden) p.hide().noMod();
        d.params.push_back (std::move (p));
    }
    if (s.modes != nullptr)
    {
        const bool lfo = s.group == Group::Lfo;
        int row = lfo ? 0 : 1;
        if (s.modeLabel != nullptr)      // (a row of its own, after the last)
        {
            row = 0;
            if (s.type != 64) for (const auto& k : s.knobs) row = juce::jmax (row, k.row + 1);      // (Logic Gates: the first gate above the second)
        }
        d.params.push_back (makeCombo ("mode", s.modeLabel != nullptr ? s.modeLabel : lfo || s.group == Group::Osc ? "Wave" : "Slope", juce::StringArray::fromTokens (s.modes, "|", {}), s.modeDefault, row, lfo ? 3 : 2));
    }
    return d;
}

NordicModule::NordicModule (int type)
    : spec (nordic::specOf (type)), core (nordic::create (type)),
      numKnobs ((int) spec.knobs.size()), numIns ((int) spec.ins.size()), numOuts ((int) spec.outs.size()),
      insHere (juce::jmax (1, numIns + (takesMidi (spec) ? 1 : 0))), outsHere (juce::jmax (1, numOuts)),
      stereoOut (spec.type == 4 ? 2 : spec.type == 3 ? 5 : 0), stereoIn (spec.type == 170 ? 2 : spec.type == 171 ? 4 : -1), every (numKnobs > 24 ? 15 : 3),
      patient (spec.type < 1000 && spec.type != 30 && spec.group != nordic::Group::Seq)
{
    core->seed = (std::uint32_t) juce::Random::getSystemRandom().nextInt() | 1u;
    if (auto* whole = dynamic_cast<nordic::Patchwork*> (core.get())) vibrato = &whole->vibrato;
    ups.resize ((size_t) (kMaxVoices * (numIns + 1)));         // (one more: the right side of a stereo socket)
    downs.resize ((size_t) (kMaxVoices * (numOuts + 1)));       // (one more: the right side of a stereo socket)
    dc.resize (downs.size(), 0.0f);
    later.resize (ups.size(), 0.0f);
}

VoiceMode NordicModule::voiceMode() const
{
    using G = nordic::Group;
    switch (spec.type)
    {
        case 1: case 197: case 200: case 202: return VoiceMode::PerVoice;          // Keyboard, Status, Random A and B
        case 199: case 156: case 30: case 127: case 68: case 170: case 171: case 1000: case 1001: case 1002: case 1003: return VoiceMode::Global;  // Mono Keyboard, Note Detector, Device, Effects In, Clock Generator
        case 118: case 98: case 178: case 179: case 165: return VoiceMode::Flexible;         // Digitizer, Frequency Shifter, the clocked registers
        case 1004: return needsKeys (0) ? VoiceMode::PerVoice : VoiceMode::Flexible;  // Morph Dials: as many as there are voices, where the velocity or the keys turn one
        case 115: return spec.group == G::Note && getParameterBase (3) >= 0.5f ? VoiceMode::PerVoice : VoiceMode::Flexible;    // Level Scaler: with Keys on
        default: break;
    }
    if (spec.group == G::Delay || spec.group == G::Effect) return VoiceMode::Global;
    return spec.group == G::Osc || spec.group == G::Env || spec.group == G::Lfo ? VoiceMode::PerVoice : VoiceMode::Flexible;
}

bool NordicModule::needsKeys (juce::uint32 cables) const
{
    if (oneVoice() || (spec.type >= 1000 && spec.type <= 1003)) return false;
    if (spec.type == 1004)
    {
        for (int i = 0; i < numKnobs; ++i)
            if (const float by = getParameterBase (i); spec.knobs[(size_t) i].lanes && by > 1.5f && by < 3.5f) return true;
        return false;
    }
    // (a trigger input: Percussion, Drum, Envelope Decay and Hold are struck by the keys while it is empty)
    const int trigger = spec.type == 196 ? 2 : spec.type == 58 || spec.type == 55 || spec.type == 41 ? 0 : -1;
    if (trigger >= 0 && ((cables >> trigger) & 1u) == 0) return true;
    if (spec.type == 1 || spec.type == 197) return true;
    if (spec.type == 180) return getParameterBase (0) >= 0.5f || getParameterBase (24) >= 0.5f;       // (DX Operator: its pitch, or its envelope)
    for (int i = 0; i < numKnobs; ++i)
        if (spec.knobs[(size_t) i].lanes) return getParameterBase (i) >= 0.5f;
    return false;
}

void NordicModule::prepare (double sr)
{
    SynthModule::prepare (sr);
    settle();
}

void NordicModule::settle()
{
    halved = halfRateEnabled().load (std::memory_order_relaxed);
    const double sr = sampleRate;
    twice = sr < 70000.0 && ! halved ? 2 : 1;
    dcK = (float) (1.0 - std::exp (-juce::MathConstants<double>::twoPi * 3.0 / sr));
    core->prepare (sr * twice);
    reset();
}

void NordicModule::reset()
{
    numHeld = 0;
    glideFrom = 0.0f;
    for (int v = 0; v < kMaxVoices; ++v)
        voiceReset (v);
}

void NordicModule::voiceReset (int v)
{
    core->reset (v);
    until[(size_t) v] = 0;
    for (int i = 0; i <= numIns; ++i)  ups[(size_t) (v * (numIns + 1) + i)].reset();
    for (int i = 0; i <= numOuts; ++i) { downs[(size_t) (v * (numOuts + 1) + i)].reset(); dc[(size_t) (v * (numOuts + 1) + i)] = 0.0f; }
}

void NordicModule::press (int v, int note, bool legato)
{
    // (the key as tuned: a Microtuning's scale or an MTS-ESP master reaches it too)
    double tuned = 69.0 + 12.0 * std::log2 (juce::jmax (1.0, midiNoteToHz (note)) / 440.0);
    if (const auto* card = boss.load (std::memory_order_acquire); card != nullptr) tuned += 12.0 * (std::floor (card->getParameterBase (3) + 0.5) - 2.0);
    auto& k = knobs[(size_t) v];
    for (int i = 0; i < numKnobs; ++i) k[(size_t) i] = param (i);
    core->p = k.data();
    core->wired = wired.load (std::memory_order_relaxed);
    core->noteOn (v, (float) tuned, 1.0f, legato);
    until[(size_t) v] = 0;
}

void NordicModule::voiceNoteOn (int v, int note, bool retrigger)
{
    const auto* card = boss.load (std::memory_order_acquire);
    if (! oneVoice() || card == nullptr) { press (v, note, retrigger); return; }

    // one voice: the newest key plays
    const bool wasHeld = numHeld > 0;
    for (int i = 0; i < numHeld; ++i)
        if (held[(size_t) i].slot == v) { for (int k = i; k + 1 < numHeld; ++k) held[(size_t) k] = held[(size_t) k + 1]; --numHeld; break; }
    if (numHeld < (int) held.size()) held[(size_t) numHeld++] = { v, note, 1.0f };
    const int glide = (int) card->getParameterBase (1);
    if (lastKey >= 0.0f && (glide == 2 || (glide == 1 && wasHeld))) glideFrom += lastKey - (float) note; else glideFrom = 0.0f;
    lastKey = (float) note;
    const bool legato = wasHeld && card->getParameterBase (0) >= 1.5f;
    if (legato && spec.group == nordic::Group::Env) return;         // (its envelope goes on)
    press (0, note, legato);
}

void NordicModule::voiceVelocity (int v, float velocity)
{
    if (core == nullptr) return;
    if (oneVoice()) { if (numHeld > 0) held[(size_t) numHeld - 1].velocity = velocity; v = 0; }
    core->velocity (v, velocity);
}

void NordicModule::voiceNoteOff (int v)
{
    if (core == nullptr) return;
    if (! oneVoice()) { core->noteOff (v); return; }
    const bool newest = numHeld > 0 && held[(size_t) numHeld - 1].slot == v;
    for (int i = 0; i < numHeld; ++i)
        if (held[(size_t) i].slot == v) { for (int k = i; k + 1 < numHeld; ++k) held[(size_t) k] = held[(size_t) k + 1]; --numHeld; break; }
    if (numHeld == 0) { core->noteOff (0); return; }
    if (! newest) return;
    const int back = held[(size_t) numHeld - 1].note;               // (back to the key held before it)
    if (const auto* card = boss.load (std::memory_order_acquire); card != nullptr && card->getParameterBase (1) >= 0.5f) glideFrom += lastKey - (float) back;
    lastKey = (float) back;
    if (spec.group != nordic::Group::Env) press (0, back, true);
}

// the glide's rest, once every look at the knobs
void NordicModule::slide() noexcept
{
    if (glideFrom == 0.0f) return;
    const auto* card = boss.load (std::memory_order_acquire);
    if (card == nullptr) { glideFrom = 0.0f; return; }
    const double seconds = (every + 1) / sampleRate, tau = 0.000027 * (double) nordic::envMillis (card->getParameterBase (2));
    glideFrom *= (float) std::exp (-seconds / juce::jmax (1.0e-5, tau));
    if (std::abs (glideFrom) < 0.001f) glideFrom = 0.0f;
}

double NordicModule::voiceTailSeconds() const
{
    using G = nordic::Group;
    if (spec.group != G::Env && spec.type != 196 && spec.type != 58 && spec.type != 13 && spec.type != 180)
        return 0.0;
    float k[40] {};
    int mode = 0;
    readKnobs (k, mode);
    if (spec.type == 13) return 0.0;                     // (a string dies with its voice's envelope)
    const auto* was = core->p;
    core->p = k;
    const double s = core->tailSeconds();
    core->p = was;
    return s * (spec.group == G::Env ? 1.3 : 1.0);       // (its curve is down to a hundredth in the knob's time; a little longer and it is gone)
}

void NordicModule::readKnobs (float* into, int& mode) const
{
    for (int i = 0; i < numKnobs; ++i) into[i] = getParameterBase (i);
    mode = spec.modes != nullptr ? (int) getParameterBase (numKnobs) : 0;
}

// the knobs (and the cables onto them), every fourth sample; the sockets are at full rate
void NordicModule::lookAtKnobs (int v)
{
    auto& k = knobs[(size_t) v];
    if (--until[(size_t) v] >= 0) return;
    until[(size_t) v] = every;
    for (int i = 0; i < numKnobs; ++i) k[(size_t) i] = param (i);
    core->mode = spec.modes != nullptr ? (int) param (numKnobs) : 0;
    core->wired = wired.load (std::memory_order_relaxed);
    slide();
    core->bend = pitchBendSemitones() + glideFrom;
    if (const auto* card = boss.load (std::memory_order_acquire); card != nullptr && card->vibrato != nullptr) core->bend += card->vibrato->load (std::memory_order_relaxed);
    // (no cable on a knob, no bend, no glide: four times as long until the next look finds the same)
    if (patient && glideFrom == 0.0f && core->bend == bentLast[(size_t) v] && ! knobsDriven.load (std::memory_order_relaxed)) until[(size_t) v] = 15;
    bentLast[(size_t) v] = core->bend;
    core->bpm = (float) currentTempo();
    if ((spec.type == 30 || spec.type == 1000 || spec.type == 1004) && midiControls != nullptr)
    {
        const auto& m = *midiControls;
        const float now[7] = { m.modWheel, m.aftertouch, m.cc[11], m.sustain ? 1.0f : 0.0f, m.bend, m.cc[16], m.cc[17] };
        core->controls (now);
    }
    core->control (v);
    if (spec.group == nordic::Group::Seq) at.store (core->position(), std::memory_order_relaxed);
    if (spec.group == nordic::Group::Env)
    {
        bool longer = false;
        if (spec.type == 23 || spec.type == 169)                // (Envelope ADSR Mod, AHD Mod: sockets for their times)
            for (int i = 0; i < (spec.type == 23 ? 4 : 3); ++i) longer = longer || (core->has (i + 1) && k[(size_t) (i + (spec.type == 23 ? 4 : 3))] > 0.5f);
        for (int i = 0; i < numKnobs && ! longer; ++i) longer = k[(size_t) i] > getParameterBase (i) + 1.0f;
        bool keyed = false;                                     // (one that does not follow the keys must not keep a voice)
        for (int i = 0; i < numKnobs; ++i) keyed = keyed || (spec.knobs[(size_t) i].lanes && k[(size_t) i] >= 0.5f);
        stillOpen[(size_t) v] = longer && keyed && spec.type != 52 && core->level (v) > 0.004f;
    }
}

void NordicModule::run (int v, const StereoFrame* in, StereoFrame* out)
{
    core->p = knobs[(size_t) v].data();
    lookAtKnobs (v);
    runSample (v, in, out);
}

// a stretch of samples, up to the next look at the knobs
int NordicModule::runUntilLook (int v, int at, int most, const float* const* in, float* const* out)
{
    core->p = knobs[(size_t) v].data();
    auto& wait = until[(size_t) v];
    const bool looks = wait <= 0;
    if (looks) lookAtKnobs (v);
    const int num = juce::jmin (most, looks ? 1 + wait : wait);       // (this one, and those until the next look)
    wait -= looks ? num - 1 : num;
    const auto bIn = borderIn.load (std::memory_order_relaxed), bOut = borderOut.load (std::memory_order_relaxed);
    if ((bIn | bOut) == 0 && stereoIn < 0)
    {
        auto* const sound = core.get();
        float x[17] {}, y[16] {};
        // (only the sockets with a cable in them)
        int sockets[16], used = 0;
        const auto cables = wired.load (std::memory_order_relaxed);
        for (int i = 0; i < numIns; ++i) if (((cables >> i) & 1u) != 0) sockets[used++] = i;
        const int first = 2 * at, end = 2 * (at + num);
        if (twice == 2 && used <= 1 && numOuts == 1)            // (most of them)
        {
            const int one = used == 1 ? sockets[0] : 0;
            const float* const from = in[one];
            float* const to = out[0];
            for (int k = first; k < end; ++k)
            {
                x[one] = from[k];
                sound->tick (v, x, y);
                to[k] = y[0];
            }
        }
        else
            for (int k = first; k < end; k += twice == 2 ? 1 : 2)
            {
                for (int i = 0; i < used; ++i) x[sockets[i]] = in[sockets[i]][k];
                sound->tick (v, x, y);
                for (int i = 0; i < numOuts; ++i) out[i][k] = y[i];
                if (twice == 1) for (int i = 0; i < numOuts; ++i) out[i][k + 1] = y[i];
            }
        if (const auto mess = untidy.load (std::memory_order_relaxed); ((mess >> v) & 1u) != 0 && at == 0)
        {
            for (int i = 0; i < numOuts; ++i) std::fill (out[outsHere + i], out[outsHere + i] + 32, 0.0f);      // (ProcessGraph::kChunk)
            untidy.fetch_and (~(1u << v), std::memory_order_relaxed);
        }
        return num;
    }
    StereoFrame from[40], to[40];
    const int ins = bIn != 0 ? 2 * insHere : insHere, outs = 2 * outsHere;
    for (int t = at; t < at + num; ++t)
    {
        for (int i = 0; i < ins; ++i) from[i] = { in[i][2 * t], in[i][2 * t + 1] };
        for (int i = 0; i < outs; ++i) to[i] = { 0.0f, 0.0f };
        runSample (v, from, to);
        for (int i = 0; i < outs; ++i) { out[i][2 * t] = to[i][0]; out[i][2 * t + 1] = to[i][1]; }
    }
    return num;
}

void NordicModule::runSample (int v, const StereoFrame* in, StereoFrame* out)
{
    const auto bIn = borderIn.load (std::memory_order_relaxed), bOut = borderOut.load (std::memory_order_relaxed);
    if ((bIn | bOut) == 0 && twice == 2 && stereoIn < 0)
    {
        // most of them: only other Nordic modules around it, so nothing crosses the border
        float x[2][17], y[2][16] {};
        x[0][numIns] = x[1][numIns] = 0.0f;
        const auto* from = in[0].data();
        for (int i = 0; i < numIns; ++i) { x[0][i] = from[2 * i]; x[1][i] = from[2 * i + 1]; }
        auto* const sound = core.get();
        sound->tick (v, x[0], y[0]);
        sound->tick (v, x[1], y[1]);
        auto* to = out[0].data();
        for (int i = 0; i < numOuts; ++i) { to[2 * i] = y[0][i]; to[2 * i + 1] = y[1][i]; }
        if (const auto mess = untidy.load (std::memory_order_relaxed); ((mess >> v) & 1u) != 0)
        {
            for (int i = 0; i < numOuts; ++i) out[outsHere + i] = { 0.0f, 0.0f };
            untidy.fetch_and (~(1u << v), std::memory_order_relaxed);
        }
        return;
    }
    float x[2][16] {}, y[2][16] {};
    for (int i = 0; i < numIns; ++i)
    {
        x[0][i] = in[i][0];
        x[1][i] = in[i][1];
        if (((bIn >> i) & 1u) != 0)
        {
            const auto& f = in[insHere + i];
            const float mono = 0.5f * (f[0] + f[1]) * (1.0f / nordic::kBorderLevel);
            if (twice == 2)
            {
                float a, b;
                ups[(size_t) (v * (numIns + 1) + i)].up (i == stereoIn ? f[0] * (1.0f / nordic::kBorderLevel) : mono, a, b);
                x[0][i] += a;
                x[1][i] += b;
                if (i != stereoIn) continue;
                ups[(size_t) (v * (numIns + 1) + numIns)].up (f[1] * (1.0f / nordic::kBorderLevel), a, b);
                x[0][numIns] = a;
                x[1][numIns] = b;
            }
            else if (i != stereoIn) x[0][i] += mono;
            else { x[0][i] += f[0] * (1.0f / nordic::kBorderLevel); x[0][numIns] = f[1] * (1.0f / nordic::kBorderLevel); }
        }
        else if (i == stereoIn) { x[0][numIns] = x[0][i]; x[1][numIns] = x[1][i]; }       // (another Nordic module's: one sound, both sides)
    }

    core->tick (v, x[0], y[0]);
    if (twice == 2) core->tick (v, x[1], y[1]);

    // output i of the sound, at the patch's rate and level
    auto across = [&] (int i, int slot)
    {
        const auto at = (size_t) (v * (numOuts + 1) + slot);
        const float s = twice == 2 ? downs[at].down (y[0][i], y[1][i]) : y[0][i];
        dc[at] += dcK * (s - dc[at]);
        return (s - dc[at]) * nordic::kBorderLevel;
    };
    for (int i = 0; i < numOuts; ++i)
    {
        out[i] = { y[0][i], twice == 2 ? y[1][i] : y[0][i] };
        const float low = ((bOut >> i) & 1u) != 0 ? across (i, i) : 0.0f;       // (Stereo Out and Quad Out: the first socket carries both sides)
        out[outsHere + i] = { low, stereoOut > 0 && i == 0 && ((bOut >> i) & 1u) != 0 ? across (stereoOut, numOuts) : low };
    }
}

// ... and in a ring: the same, one of the two at a time
void NordicModule::runHalf (int v, int half, const StereoFrame* in, StereoFrame* out)
{
    const auto h = (size_t) half;
    core->p = knobs[(size_t) v].data();
    if (half == 0) lookAtKnobs (v);
    if (twice == 1 && half == 1)
    {
        for (int i = 0; i < numOuts; ++i) out[i][1] = out[i][0];
        return;
    }
    const auto bIn = borderIn.load (std::memory_order_relaxed), bOut = borderOut.load (std::memory_order_relaxed);
    float x[16] {}, y[16] {};
    for (int i = 0; i < numIns; ++i)
    {
        x[i] = in[i][h];
        if (((bIn >> i) & 1u) == 0) continue;
        const auto at = (size_t) (v * (numIns + 1) + i);
        const auto& f = in[insHere + i];
        const float mono = 0.5f * (f[0] + f[1]) * (1.0f / nordic::kBorderLevel);
        if (twice == 1) x[i] += mono;
        else if (half == 0) { float a, b; ups[at].up (mono, a, b); x[i] += a; later[at] = b; }
        else x[i] += later[at];
    }
    core->tick (v, x, y);
    for (int i = 0; i < numOuts; ++i)
    {
        out[i][h] = y[i];
        if (half == 0 && twice == 2) continue;
        float low = 0.0f;
        if (((bOut >> i) & 1u) != 0)
        {
            const auto at = (size_t) (v * (numOuts + 1) + i);
            const float s = twice == 2 ? downs[at].down (out[i][0], out[i][1]) : y[i];
            dc[at] += dcK * (s - dc[at]);
            low = (s - dc[at]) * nordic::kBorderLevel;
        }
        out[outsHere + i] = { low, low };
    }
}

//==============================================================================
// The little screen: the module's own sound, drawn by running it
//==============================================================================
namespace
{
class NordicScreen : public juce::Component, private juce::Timer
{
public:
    NordicScreen (NordicModule& m, const nordic::Spec& s) : module (&m), spec (s) { setInterceptsMouseClicks (false, false); startTimerHz (15); timerCallback(); }

    void paint (juce::Graphics& g) override { nordic::paintScreen (g, getLocalBounds().toFloat().reduced (10.0f, 4.0f), lines, spec.screen, nordic::groupColour (spec.group)); }

private:
    void timerCallback() override
    {
        auto* m = static_cast<NordicModule*> (module.get());
        if (m == nullptr) { stopTimer(); return; }
        float k[40] {};
        int mode = 0;
        m->readKnobs (k, mode);
        if (drawn && mode == lastMode && std::equal (std::begin (k), std::end (k), std::begin (last)))
            return;
        std::copy (std::begin (k), std::end (k), std::begin (last));
        lastMode = mode;
        drawn = true;
        work (k, mode);
        repaint();
    }

    void work (const float* k, int mode)
    {
        using namespace nordic;
        auto core = create (spec.type);
        core->seed = 0;
        for (int i = 0; i < 40; ++i) core->own[i] = k[i];
        core->mode = mode;
        lines.clear();
        float in[16] {}, out[16] {};
        constexpr int n = 180;
        switch (spec.screen)
        {
            case Screen::Wave:       // a period and a half, at a fixed pitch
            {
                const bool random = spec.type == 200 || spec.type == 202;
                if (spec.type == 106) { core->own[0] = 64.0f; core->own[2] = 0.0f; core->own[4] = 0.0f; }
                else if (spec.type == 29) {}
                else if (spec.type == 190) { core->own[0] = 124.0f; core->own[2] = 2.0f; core->own[3] = 0.0f; }
                else if (spec.type == 25) { core->own[0] = 124.0f; core->own[1] = 2.0f; core->own[2] = 0.0f; }
                else if (random) { core->own[0] = 127.0f; core->own[spec.type == 200 ? 3 : 7] = 2.0f; if (spec.type == 202) core->own[2] = 0.0f; }
                else if (spec.group == Group::Osc) { core->own[0] = core->own[1] = 64.0f; core->own[2] = 0.0f; if (auto* o = dynamic_cast<OscBase*> (core.get()); o != nullptr && o->pTune >= 0) core->own[o->pTune] = 0.0f; }
                else { core->own[0] = 124.0f; core->own[2] = spec.type == 26 ? 0.0f : core->own[2]; core->own[spec.type == 26 ? 7 : 3] = 2.0f; }
                core->prepare (96000.0);
                core->control (0);
                std::vector<float> y;
                const int warm = spec.group == Group::Osc ? 291 * 24 : 0, thin = random ? 6 : 1;      // (Random: some ten steps)
                for (int i = 0; i < warm + 437 * thin; ++i) { core->tick (0, in, out); if (i >= warm && i % thin == 0) y.push_back (out[0]); }
                float most = 1.0f, mean = 0.0f;
                for (auto v : y) mean += v / (float) y.size();
                if (spec.group == Group::Osc) for (auto& v : y) v -= mean;      // (TriSaw's offset would only push it off the screen)
                for (auto v : y) most = juce::jmax (most, std::abs (v));
                for (auto& v : y) v /= most;
                lines.push_back (std::move (y));
                break;
            }
            case Screen::Curve:
            {
                core->prepare (96000.0);
                std::vector<float> y;
                for (int i = 0; i <= n; ++i) { in[0] = -1.0f + 2.0f * (float) i / n; core->tick (0, in, out); y.push_back (juce::jlimit (-1.0f, 1.0f, out[0])); }
                lines.push_back (std::move (y));
                break;
            }
            case Screen::Response:   // an impulse through it, read at n frequencies, 20 Hz .. 20 kHz; +18 .. -48 dB
            {
                core->prepare (96000.0);
                core->control (0);
                constexpr int len = 6000;
                std::vector<float> h[3];
                for (int i = 0; i < len; ++i)
                {
                    in[0] = i == 0 ? 0.01f : 0.0f;
                    core->tick (0, in, out);
                    for (int o = 0; o < (int) spec.outs.size() && o < 3; ++o) h[o].push_back (out[o] * 100.0f);
                }
                for (int o = 0; o < (int) spec.outs.size() && o < 3; ++o)
                {
                    std::vector<float> y;
                    for (int i = 0; i <= 90; ++i)
                    {
                        const double w = juce::MathConstants<double>::twoPi * 20.0 * std::pow (1000.0, i / 90.0) / 96000.0, c = 2.0 * std::cos (w);
                        double a = 0.0, b = 0.0;
                        for (auto v : h[o]) { const double t = v + c * a - b; b = a; a = t; }
                        const double power = a * a + b * b - c * a * b;
                        y.push_back ((float) juce::jlimit (-1.0, 1.0, (10.0 * std::log10 (juce::jmax (1.0e-12, power)) + 15.0) / 33.0));
                    }
                    lines.push_back (std::move (y));
                }
                break;
            }
            case Screen::Envelope:
            {
                // its course from key to rest, the key held for a while where the envelope waits for it
                float total = 0.0f, release = 0.0f;
                bool waits = false;
                auto ms = [&] (int i) { return envMillis (k[i]); };
                int keys = -1, polarity = 1, reset = -1;
                switch (spec.type)
                {
                    case 20:  total = ms (1) + ms (2) + ms (4); release = ms (4); waits = true; keys = 6; polarity = 5; break;
                    case 46:  total = ms (1) + ms (2) + ms (4); keys = 6; polarity = 5; break;
                    case 84:  total = ms (1) + ms (3); release = ms (3); waits = k[4] >= 0.5f && k[7] >= 0.5f; keys = 6; polarity = 5; reset = 2; break;
                    case 119: total = ms (2) + ms (3) + ms (5) + ms (7); release = ms (7) + (k[8] >= 0.5f ? 0.0f : ms (5)); waits = true; keys = 0; polarity = 9; break;
                    case 52:  total = ms (4) + ms (5) + ms (6) + ms (7); waits = k[9] < 2.5f; for (int i = 1 + (int) (k[9] + 0.5f); i < 4; ++i) release += ms (4 + i); keys = 11; polarity = 10; break;
                    case 169: total = ms (0) + ms (1) + ms (2); keys = 7; polarity = 6; break;
                    case 23:  total = ms (0) + ms (1) + ms (3); release = ms (3); waits = true; keys = 9; polarity = 8; break;
                    default:  total = ms (0); break;
                }
                const float hold = waits ? 0.2f * total : 0.0f, all = juce::jmax (1.0f, (total + hold) * 1.05f);
                core->fs = 1000.0 * n / all;                       // (n points over its whole course)
                if (keys >= 0) core->own[keys] = 1.0f;
                if (reset >= 0) core->own[reset] = 1.0f;
                core->own[polarity] = 0.0f;
                core->reset (0);
                core->control (0);
                core->noteOn (0, 64.0f, 1.0f, false);
                const int off = waits ? (int) ((total - release + hold) / all * n) : spec.type == 84 && k[4] >= 0.5f ? (int) (ms (1) / all * n) + 1 : n - 1;
                std::vector<float> y { -1.0f };
                for (int i = 0; i < n; ++i) { if (i == off) core->noteOff (0); core->tick (0, in, out); y.push_back (2.0f * out[0] - 1.0f); }
                lines.push_back (std::move (y));
                break;
            }
            case Screen::Hit:        // the first forty milliseconds after a stroke
            {
                if (spec.type != 58) core->own[2] = 0.0f;
                core->prepare (96000.0);
                core->control (0);
                core->noteOn (0, 64.0f, 1.0f, false);
                core->velocity (0, 1.0f);
                std::vector<float> y;
                float most = 0.4f;
                for (int i = 0; i < 3840; ++i)
                {
                    in[0] = spec.type == 13 && i < 200 ? std::sin ((float) i * 0.0314159f) : 0.0f;       // (the string: a soft pluck)
                    core->tick (0, in, out);
                    if (i % 6 == 0) { y.push_back (out[0]); most = juce::jmax (most, std::abs (out[0])); }
                }
                for (auto& v : y) v /= most;
                lines.push_back (std::move (y));
                break;
            }
            case Screen::Steps: case Screen::Rows: case Screen::Keys:
            case Screen::None: break;
        }
    }

    juce::WeakReference<SynthModule> module;
    const nordic::Spec& spec;
    std::vector<std::vector<float>> lines;
    float last[40] {};
    int lastMode { -1 };
    bool drawn { false };
};

// The sixteen steps of a sequencer: draw the values with a finger (or type them by dragging one),
// tap the triggers below. A step beyond the length is faint; the one that plays has a light.
class NordicSteps : public juce::Component, private juce::Timer
{
public:
    NordicSteps (NordicModule& m, const nordic::Spec& s) : module (&m), spec (s) { startTimerHz (30); }

    void paint (juce::Graphics& g) override
    {
        auto* m = static_cast<NordicModule*> (module.get());
        if (m == nullptr) return;
        nordic::StepsView v;
        look (*m, v);
        nordic::paintSteps (g, area(), v, nordic::groupColour (spec.group));
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const int i = stepAt (e.position.x);
        row = rowAt (e.position.y);
        lastStep = -1;
        if (auto* m = static_cast<NordicModule*> (module.get()); m != nullptr && row > 0)
            paintsOn = m->getParameterBase (paramOf (row, i)) < 0.5f;
        mouseDrag (e);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        auto* m = static_cast<NordicModule*> (module.get());
        if (m == nullptr) return;
        const int i = stepAt (e.position.x);
        if (row > 0) { if (i != lastStep) m->setParameter ("p" + juce::String (paramOf (row, i)), paintsOn ? 1.0f : 0.0f); }
        else
        {
            const auto bars = nordic::stepsRow (area(), values(), 0);
            const float v = juce::jlimit (0.0f, 127.0f, std::round (127.0f * (bars.getBottom() - e.position.y) / juce::jmax (1.0f, bars.getHeight())));
            for (int k = lastStep < 0 ? i : lastStep; ; k += i > k ? 1 : -1)      // (a quick stroke leaves none out)
            {
                m->setParameter ("p" + juce::String (k), v);
                if (k == i) break;
            }
        }
        lastStep = i;
        repaint();
    }
    // a double tap in the values: back to nothing
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (auto* m = static_cast<NordicModule*> (module.get()); m != nullptr && rowAt (e.position.y) == 0)
            m->setParameter ("p" + juce::String (stepAt (e.position.x)), (float) spec.knobs[0].def);
        repaint();
    }

private:
    bool values() const { return spec.screen == nordic::Screen::Steps; }
    juce::Rectangle<float> area() const { return getLocalBounds().toFloat().reduced (8.0f, 4.0f); }
    int stepAt (float x) const { const auto a = nordic::stepsRow (area(), values(), 0); return juce::jlimit (0, 15, (int) ((x - a.getX()) * 16.0f / juce::jmax (1.0f, a.getWidth()))); }
    int rowAt (float y) const
    {
        if (! values()) return y < area().getCentreY() ? 1 : 2;      // (1: the first row's triggers, knobs 0..15; 2: the second's)
        return y < nordic::stepsRow (area(), true, 1).getY() ? 0 : 2;
    }
    static int paramOf (int r, int i) { return r == 2 ? 16 + i : i; }

    void look (NordicModule& m, nordic::StepsView& v) const
    {
        float k[40] {};
        int mode = 0;
        m.readKnobs (k, mode);
        v.values = values();
        for (int i = 0; i < 16; ++i) { v.value[i] = k[i] / 127.0f; v.on[0][i] = k[i] >= 0.5f; v.on[1][i] = k[16 + i] >= 0.5f; }
        v.length = spec.type == 154 ? 16 : juce::roundToInt (k[33]) + 1;
        v.centred = spec.type == 121 || (spec.type == 154 ? k[33] < 0.5f : k[34] < 0.5f);
        v.at = m.position();
    }
    void timerCallback() override
    {
        auto* m = static_cast<NordicModule*> (module.get());
        if (m == nullptr) { stopTimer(); return; }
        nordic::StepsView v;
        look (*m, v);
        if (std::memcmp (&v, &shown, sizeof (v)) != 0) { shown = v; repaint(); }
    }

    juce::WeakReference<SynthModule> module;
    const nordic::Spec& spec;
    nordic::StepsView shown;
    int row { 0 }, lastStep { -1 };
    bool paintsOn { true };
};

// The Key Quantizer's octave
class NordicKeys : public juce::Component, private juce::Timer
{
public:
    explicit NordicKeys (NordicModule& m) : module (&m) { startTimerHz (10); }
    void paint (juce::Graphics& g) override { nordic::paintKeys (g, area(), lit()); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        auto* m = static_cast<NordicModule*> (module.get());
        const int key = nordic::keyAt (area(), e.position);
        if (m == nullptr || key < 0) return;
        const int p = 2 + (key + 8) % 12;      // (its knobs begin at E)
        m->setParameter ("p" + juce::String (p), m->getParameterBase (p) >= 0.5f ? 0.0f : 1.0f);
        repaint();
    }

private:
    juce::Rectangle<float> area() const { return getLocalBounds().toFloat().reduced (10.0f, 4.0f); }
    int lit() const
    {
        auto* m = static_cast<NordicModule*> (module.get());
        int bits = 0;
        if (m != nullptr) for (int key = 0; key < 12; ++key) if (m->getParameterBase (2 + (key + 8) % 12) >= 0.5f) bits |= 1 << key;
        return bits;
    }
    void timerCallback() override { if (const int b = lit(); b != shown) { shown = b; repaint(); } }
    juce::WeakReference<SynthModule> module;
    int shown { -1 };
};
} // namespace

std::unique_ptr<juce::Component> NordicModule::createExtraContentComponent()
{
    using S = nordic::Screen;
    if (spec.screen == S::None) return nullptr;
    if (spec.screen == S::Steps || spec.screen == S::Rows) return std::make_unique<NordicSteps> (*this, spec);
    if (spec.screen == S::Keys) return std::make_unique<NordicKeys> (*this);
    return std::make_unique<NordicScreen> (*this, spec);
}

int NordicModule::extraContentHeight() const { return spec.screen == nordic::Screen::None ? 0 : spec.screen == nordic::Screen::Steps ? 132 : 74; }

//==============================================================================
#define NORDIC_MODULE(ClassName, number) \
    struct ClassName final : NordicModule { ClassName() : NordicModule (number) {} }; \
    static ModuleDescriptor ClassName##Descriptor() { return NordicModule::describe (number); } \
    AQUANODE_REGISTER_MODULE (ClassName, ClassName##Descriptor)

NORDIC_MODULE (NordicOscA, 97)
NORDIC_MODULE (NordicOscB, 7)
NORDIC_MODULE (NordicOscC, 9)
NORDIC_MODULE (NordicOscD, 96)
NORDIC_MODULE (NordicOscShpA, 163)
NORDIC_MODULE (NordicOscShpB, 8)
NORDIC_MODULE (NordicOscPM, 183)
NORDIC_MODULE (NordicOscDual, 164)
NORDIC_MODULE (NordicNoise, 31)
NORDIC_MODULE (NordicOscMaster, 27)
NORDIC_MODULE (NordicFltClassic, 92)
NORDIC_MODULE (NordicFltNordic, 51)
NORDIC_MODULE (NordicFltMulti, 49)
NORDIC_MODULE (NordicFltStatic, 54)
NORDIC_MODULE (NordicFltLP, 87)
NORDIC_MODULE (NordicFltHP, 134)
NORDIC_MODULE (NordicClip, 61)
NORDIC_MODULE (NordicSaturate, 28)
NORDIC_MODULE (NordicShpExp, 34)
NORDIC_MODULE (NordicWaveWrap, 74)
NORDIC_MODULE (NordicShpStatic, 83)
NORDIC_MODULE (NordicRect, 82)
NORDIC_MODULE (NordicEnvADSR, 20)
NORDIC_MODULE (NordicEnvD, 55)
NORDIC_MODULE (NordicEnvH, 41)
NORDIC_MODULE (NordicEnvAHD, 46)
NORDIC_MODULE (NordicLfoA, 26)
NORDIC_MODULE (NordicLfoC, 24)
NORDIC_MODULE (NordicMix11A, 184)
NORDIC_MODULE (NordicMix11S, 185)
NORDIC_MODULE (NordicMix21A, 194)
NORDIC_MODULE (NordicMix21B, 66)
NORDIC_MODULE (NordicMix41A, 193)
NORDIC_MODULE (NordicMix41B, 19)
NORDIC_MODULE (NordicMix41C, 123)
NORDIC_MODULE (NordicMix81A, 116)
NORDIC_MODULE (NordicMix81B, 40)
NORDIC_MODULE (NordicPan, 47)
NORDIC_MODULE (NordicXFade, 18)
NORDIC_MODULE (NordicConstant, 43)
NORDIC_MODULE (NordicLevAdd, 112)
NORDIC_MODULE (NordicLevAmp, 81)
NORDIC_MODULE (NordicLevMult, 44)
NORDIC_MODULE (NordicLevConv, 157)
NORDIC_MODULE (NordicLevMod, 117)
NORDIC_MODULE (NordicModAmt, 195)
NORDIC_MODULE (NordicMinMax, 128)
NORDIC_MODULE (NordicOut2, 4)
NORDIC_MODULE (NordicFxIn, 127)
NORDIC_MODULE (NordicKeyboard, 1)
NORDIC_MODULE (NordicMonoKey, 199)
NORDIC_MODULE (NordicDevice, 30)
NORDIC_MODULE (NordicNoteDet, 156)
NORDIC_MODULE (NordicStatus, 197)
NORDIC_MODULE (NordicOscNoise, 106)
NORDIC_MODULE (NordicMetNoise, 29)
NORDIC_MODULE (NordicOscPerc, 196)
NORDIC_MODULE (NordicOscString, 13)
NORDIC_MODULE (NordicDrumSynth, 58)
NORDIC_MODULE (NordicEqPeak, 103)
NORDIC_MODULE (NordicEq2Band, 32)
NORDIC_MODULE (NordicEq3Band, 33)
NORDIC_MODULE (NordicWahWah, 125)
NORDIC_MODULE (NordicFltPhase, 102)
NORDIC_MODULE (NordicFltComb, 162)
NORDIC_MODULE (NordicFltVoice, 45)
NORDIC_MODULE (NordicOverdrive, 62)
NORDIC_MODULE (NordicDlySingleA, 172)
NORDIC_MODULE (NordicDlySingleB, 173)
NORDIC_MODULE (NordicDelayDual, 174)
NORDIC_MODULE (NordicDelayQuad, 175)
NORDIC_MODULE (NordicDlyEight, 181)
NORDIC_MODULE (NordicDelayA, 176)
NORDIC_MODULE (NordicDelayB, 177)
NORDIC_MODULE (NordicDlyStereo, 182)
NORDIC_MODULE (NordicDlyShiftReg, 179)
NORDIC_MODULE (NordicDlyClock, 178)
NORDIC_MODULE (NordicReverb, 12)
NORDIC_MODULE (NordicStChorus, 94)
NORDIC_MODULE (NordicPhaser, 192)
NORDIC_MODULE (NordicFlanger, 89)
NORDIC_MODULE (NordicDigitizer, 118)
NORDIC_MODULE (NordicFreqShift, 98)
NORDIC_MODULE (NordicPShift, 167)
NORDIC_MODULE (NordicScratch, 63)
NORDIC_MODULE (NordicCompress, 150)
NORDIC_MODULE (NordicEnvADR, 84)
NORDIC_MODULE (NordicEnvADDSR, 119)
NORDIC_MODULE (NordicEnvMulti, 52)
NORDIC_MODULE (NordicModAHD, 169)
NORDIC_MODULE (NordicModADSR, 23)
NORDIC_MODULE (NordicLfoB, 190)
NORDIC_MODULE (NordicLfoShpA, 25)
NORDIC_MODULE (NordicClkGen, 68)
NORDIC_MODULE (NordicRandomA, 200)
NORDIC_MODULE (NordicRandomB, 202)
NORDIC_MODULE (NordicRndClkA, 204)
NORDIC_MODULE (NordicRndClkB, 206)
NORDIC_MODULE (NordicRndTrig, 205)
NORDIC_MODULE (NordicRndPattern, 208)
NORDIC_MODULE (NordicSeqEvent, 144)
NORDIC_MODULE (NordicSeqVal, 145)
NORDIC_MODULE (NordicSeqLev, 146)
NORDIC_MODULE (NordicSeqNote, 121)
NORDIC_MODULE (NordicSeqCtr, 154)
NORDIC_MODULE (NordicMix41S, 140)
NORDIC_MODULE (NordicMixFader, 161)
NORDIC_MODULE (NordicMixStereo, 48)
NORDIC_MODULE (NordicFade12, 113)
NORDIC_MODULE (NordicFade21, 114)
NORDIC_MODULE (NordicConstSwT, 50)
NORDIC_MODULE (NordicConstSwM, 188)
NORDIC_MODULE (NordicEnvFollow, 71)
NORDIC_MODULE (NordicNoiseGate, 189)
NORDIC_MODULE (NordicCompLev, 59)
NORDIC_MODULE (NordicCompSig, 159)
NORDIC_MODULE (NordicGate, 64)
NORDIC_MODULE (NordicInvert, 5)
NORDIC_MODULE (NordicFlipFlop, 91)
NORDIC_MODULE (NordicClkDiv, 69)
NORDIC_MODULE (NordicPulse, 38)
NORDIC_MODULE (NordicLogicDelay, 42)
NORDIC_MODULE (NordicCounter8, 86)
NORDIC_MODULE (NordicBinCounter, 130)
NORDIC_MODULE (NordicADConv, 131)
NORDIC_MODULE (NordicDAConv, 132)
NORDIC_MODULE (NordicSwOnOffT, 76)
NORDIC_MODULE (NordicSwOnOffM, 36)
NORDIC_MODULE (NordicSw21, 100)
NORDIC_MODULE (NordicSw21M, 187)
NORDIC_MODULE (NordicSw41, 79)
NORDIC_MODULE (NordicSw81, 15)
NORDIC_MODULE (NordicSw12, 90)
NORDIC_MODULE (NordicSw12M, 186)
NORDIC_MODULE (NordicSw14, 88)
NORDIC_MODULE (NordicSw18, 78)
NORDIC_MODULE (NordicValSw21, 105)
NORDIC_MODULE (NordicValSw12, 17)
NORDIC_MODULE (NordicWindSw, 85)
NORDIC_MODULE (NordicMux81, 124)
NORDIC_MODULE (NordicMux81X, 60)
NORDIC_MODULE (NordicMux18, 21)
NORDIC_MODULE (NordicSampleHold, 53)
NORDIC_MODULE (NordicTrackHold, 139)
NORDIC_MODULE (NordicNoteQuant, 75)
NORDIC_MODULE (NordicKeyQuant, 152)
NORDIC_MODULE (NordicPartQuant, 22)
NORDIC_MODULE (NordicNoteScaler, 72)
NORDIC_MODULE (NordicGlide, 158)
NORDIC_MODULE (NordicPitchTrack, 198)
NORDIC_MODULE (NordicZeroCnt, 160)
NORDIC_MODULE (NordicLevScaler, 115)
NORDIC_MODULE (NordicDxOperator, 180)
NORDIC_MODULE (NordicDxRouter, 165)
NORDIC_MODULE (NordicVocoder, 108)
NORDIC_MODULE (NordicIn2, 170)
NORDIC_MODULE (NordicIn4, 171)
NORDIC_MODULE (NordicOut4, 3)
NORDIC_MODULE (NordicVoiceMode, 1000)
NORDIC_MODULE (NordicMorphDials, 1004)
