#include "MultipartSamplerModule.h"
#include "SamplerModule.h"
#include "../../Shared/DrumResynth.h"
#include "../../../Engine/PluginProcessor.h"
#include "../../../Platform/AndroidDocuments.h"
#include "../../../Plugins/Host/PluginCatalog.h"

namespace aquanode::multipart
{
namespace
{
    //==========================================================================
    // a slice's knobs, in the order of the enum
    struct KnobInfo
    {
        const char* id;
        const char* label;
        ParamType type;
        float lo, hi, def;
        const char* unit;
        bool log;
        const char* choices;     // "A|B|C" for a list
        bool fixed;              // where it is cut, how it plays and where it goes: no Random touches it
    };
    const KnobInfo kInfo[kKnobs] = {
        { "on",   "In use",     ParamType::Combo,  0, 1, 0, "", false, "No|Yes", true },
        { "a",    "Start",      ParamType::Rotary, 0, 1, 0, "", false, "", true },
        { "b",    "End",        ParamType::Rotary, 0, 1, 1, "", false, "", true },
        { "vol",  "Volume",     ParamType::Rotary, -60, 24, 0, "dB", false, "", true },
        { "pan",  "Pan",        ParamType::Rotary, -1, 1, 0, "", false, "", false },
        { "pit",  "Pitch",      ParamType::Rotary, -24, 24, 0, "st", false, "", false },
        { "fin",  "Fine",       ParamType::Rotary, -100, 100, 0, "ct", false, "", false },
        { "tim",  "Time",       ParamType::Rotary, 25, 400, 100, "%", true, "", false },
        { "atk",  "Attack",     ParamType::Rotary, 0, 1000, 0, "ms", false, "", false },
        { "rel",  "Release",    ParamType::Rotary, 0, 3000, 20, "ms", false, "", false },
        { "play", "Play",       ParamType::Combo,  0, 3, 0, "", false, "One Shot|While Held|Loop|Ping-Pong", true },
        { "rpt",  "Auto Repeat", ParamType::Combo, 0, 1, 0, "", false, "Off|On", true },
        { "png",  "Ping-Pong",  ParamType::Combo,  0, 1, 0, "", false, "Off|On", true },
        { "dir",  "Direction",  ParamType::Combo,  0, 1, 0, "", false, "Forward|Reverse", true },
        { "mix",  "In Mix Out", ParamType::Combo,  0, 2, 0, "", false, "Auto|On|Off", true },
        { "mto",  "Mod In moves", ParamType::Combo, 0, 11, 0, "", false,
                  "Volume|Pan|Pitch|Start|Cutoff|Resonance|Drive|Ring Freq|Delay Time|Delay|Reverb|Play (gate)", true },
        { "mam",  "Mod Amount", ParamType::Rotary, -100, 100, 100, "%", false, "", true },
        { "flt",  "Filter",     ParamType::Combo,  0, 4, 0, "", false, "Off|Low Pass|High Pass|Band Pass|Notch", false },
        { "cut",  "Cutoff",     ParamType::Rotary, 30, 18000, 2000, "Hz", true, "", false },
        { "res",  "Resonance",  ParamType::Rotary, 0, 100, 10, "%", false, "", false },
        { "drv",  "Drive",      ParamType::Rotary, 0, 100, 0, "%", false, "", false },
        { "low",  "Low",        ParamType::Rotary, -18, 18, 0, "dB", false, "", false },
        { "hig",  "High",       ParamType::Rotary, -18, 18, 0, "dB", false, "", false },
        { "bit",  "Bits",       ParamType::Rotary, 2, 16, 16, "", false, "", false },
        { "srr",  "Rate",       ParamType::Rotary, 500, 48000, 48000, "Hz", true, "", false },
        { "rhz",  "Ring Freq",  ParamType::Rotary, 1, 5000, 200, "Hz", true, "", false },
        { "rng",  "Ring Mod",   ParamType::Rotary, 0, 100, 0, "%", false, "", false },
        { "cho",  "Chorus",     ParamType::Rotary, 0, 100, 0, "%", false, "", false },
        { "thz",  "Trem Rate",  ParamType::Rotary, 0.1f, 30, 4, "Hz", true, "", false },
        { "trm",  "Tremolo",    ParamType::Rotary, 0, 100, 0, "%", false, "", false },
        { "dms",  "Delay Time", ParamType::Rotary, 5, 1000, 250, "ms", true, "", false },
        { "dfb",  "Feedback",   ParamType::Rotary, 0, 95, 35, "%", false, "", false },
        { "dly",  "Delay",      ParamType::Rotary, 0, 100, 0, "%", false, "", false },
        { "rvt",  "Reverb Time", ParamType::Rotary, 0.2f, 12, 2, "s", true, "", false },
        { "rvb",  "Reverb",     ParamType::Rotary, 0, 100, 0, "%", false, "", false } };

    juce::String valueText (int k, double v)
    {
        auto sign = [] (double x, int dp) { return (x > 0.0 ? "+" : "") + juce::String (x, dp); };
        switch (k)
        {
            case kVolume:   return v < -59.9 ? juce::String ("off") : sign (v, 1) + " dB";
            case kPan:      return std::abs (v) < 0.005 ? juce::String ("C") : (v < 0.0 ? "L " : "R ") + juce::String (juce::roundToInt (std::abs (v) * 100.0));
            case kPitch:    return sign (v, 2).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " st";
            case kFine:     return sign (v, 0) + " ct";
            case kLow:
            case kHigh:     return sign (v, 1) + " dB";
            case kBits:     return v > 15.9 ? juce::String ("off") : juce::String (v, 1);
            case kRate:     return v > 47000.0 ? juce::String ("off") : juce::String (v / 1000.0, v < 10000.0 ? 2 : 1) + "k";
            case kCutoff:
            case kRingHz:   return v >= 1000.0 ? juce::String (v / 1000.0, 2) + "k" : juce::String (v, v < 100.0 ? 1 : 0) + " Hz";
            case kTremHz:   return juce::String (v, 2) + " Hz";
            case kRevTime:  return juce::String (v, 1) + " s";
            case kAttack:
            case kRelease:
            case kDelayMs:  return juce::String (juce::roundToInt (v)) + " ms";
            default:        return juce::String (juce::roundToInt (v)) + " " + kInfo[k].unit;
        }
    }

    double valueFromText (int k, const juce::String& t)
    {
        const auto s = t.trim().toLowerCase();
        const double x = s.retainCharacters ("0123456789.-+").getDoubleValue();
        if (k == kVolume) return s.contains ("inf") || s == "off" ? -60.0 : x;
        if (k == kPan)    return s.startsWithChar ('c') ? 0.0 : (s.startsWithChar ('l') ? -std::abs (x) : x) / 100.0;
        if (k == kBits && s == "off") return 16.0;
        if (k == kRate && s == "off") return 48000.0;
        if ((k == kRate || k == kCutoff || k == kRingHz) && s.containsChar ('k')) return x * 1000.0;
        return x;
    }

    juce::Colour sliceColour (int slice)
    {
        return juce::Colour::fromHSV (std::fmod (0.52f + (float) slice * 0.381966f, 1.0f), 0.62f, 1.0f, 1.0f);
    }

    float exp2f (float x) { return std::exp2 (x); }
}

//==============================================================================
// SliceFx
//==============================================================================
void SliceFx::prepare (double sr)
{
    sampleRate = sr;
    for (auto& d : chorusLine) d.prepare ((int) (0.05 * sr) + 8);
    for (auto& d : delayLine) d.prepare ((int) (1.01 * sr) + 8);
    static const float ms[8] { 32.4f, 37.1f, 42.9f, 48.3f, 55.7f, 61.1f, 68.9f, 74.3f };
    for (int i = 0; i < 8; ++i)
    {
        revLen[i] = std::floor (ms[i] * 0.001f * (float) sr);
        rev[i].prepare ((int) revLen[i] + 8);
    }
    static const float dms[4] { 4.7f, 7.9f, 5.3f, 8.9f };
    for (int i = 0; i < 4; ++i)
    {
        diffLen[i] = std::floor (dms[i] * 0.001f * (float) sr);
        diffuse[i].prepare ((int) diffLen[i] + 8);
    }
    auto k = [sr] (double hz) { return (float) (1.0 - std::exp (-juce::MathConstants<double>::twoPi * hz / sr)); };
    lowK = k (220.0);
    highK = k (3500.0);
    dampK = k (6500.0);
    revK = k (5200.0);
    delaySlew = k (2.5);
    choStep = (float) (0.6 / sr);
    reset();
}

void SliceFx::reset()
{
    fresh = true;
    for (auto& d : chorusLine) d.reset();
    for (auto& d : delayLine) d.reset();
    for (auto& d : rev) d.reset();
    for (auto& d : diffuse) d.reset();
    for (auto& ch : svf) for (auto& f : ch) f.reset();
    for (int c = 0; c < 2; ++c) { held[c] = dx[c] = df[c] = lowState[c] = highState[c] = delayDamp[c] = 0.0f; }
    std::fill (std::begin (revDamp), std::end (revDamp), 0.0f);
    holdPhase = 1.0f;
    ringPhase = tremPhase = choPhase = 0.0f;
    chorusAwake = delayAwake = revAwake = false;
}

void SliceFx::tick (const FxSettings& s)
{
    const float sr = (float) sampleRate;
    auto set = [this] (Ramp& r, float x) { if (fresh) r.snap (x); else r.to (x); };
    set (volL, s.volume * juce::jmin (1.0f, 1.0f - s.pan));       // (a balance: the middle leaves the sound as it is)
    set (volR, s.volume * juce::jmin (1.0f, 1.0f + s.pan));
    set (vca, s.vca);
    set (drive, juce::jmin (1.0f, s.drive * 8.0f));               // how much of the shaped sound: all of it from an eighth up
    set (driveGain, 1.0f + 24.0f * s.drive * s.drive);
    set (ring, s.ring);
    set (trem, s.trem);
    set (chorus, s.chorus);
    set (delayMix, s.delay);
    set (revMix, s.reverb);
    set (lowGain, juce::Decibels::decibelsToGain (s.low) - 1.0f);
    set (highGain, juce::Decibels::decibelsToGain (s.high) - 1.0f);

    crushOn = s.bits < 15.95f;
    steps = std::exp2 (juce::jmax (1.0f, s.bits) - 1.0f);
    holdOn = s.rate < 47000.0f && s.rate < sr;
    holdStep = s.rate / sr;
    ringStep = s.ringHz / sr;
    tremStep = s.tremHz / sr;

    // the filter: its cutoff glides (in octaves), its coefficients follow once a tick
    if (fresh || s.filter != filterType) { cutoffNow = s.cutoff; resoNow = s.reso; }
    if (s.filter != filterType) for (auto& ch : svf) for (auto& f : ch) f.reset();
    filterType = s.filter;
    if (filterType != 0)
    {
        cutoffNow *= std::pow (juce::jlimit (30.0f, 18000.0f, s.cutoff) / cutoffNow, 0.25f);
        resoNow += (s.reso - resoNow) * 0.25f;
        const bool twice = filterType <= 2;
        const float q = 0.6f * std::pow (20.0f, resoNow);
        for (auto& ch : svf)
        {
            ch[0].set (sampleRate, cutoffNow, twice ? 0.54f : q);
            if (twice) ch[1].set (sampleRate, cutoffNow, juce::jmax (0.7f, q));
        }
    }

    delayTarget = juce::jlimit (2.0f, 1.0f * sr, s.delayMs * 0.001f * sr);
    if (fresh || ! delayAwake) delayNow = delayTarget;
    feedbackNow = juce::jlimit (0.0f, 0.95f, s.feedback);
    if (s.revTime != revTimeNow)
    {
        revTimeNow = s.revTime;
        for (int i = 0; i < 8; ++i) revGain[i] = std::pow (10.0f, -3.0f * revLen[i] / (juce::jmax (0.05f, s.revTime) * sr));
    }
    if (s.chorus > 0.0f) chorusAwake = true;
    if (s.delay > 0.0f) delayAwake = true;
    if (s.reverb > 0.0f) revAwake = true;
    fresh = false;
}

// tanh by its antiderivative (ln cosh): the harmonics that would fold back stay out
float SliceFx::driveShape (float x, float& x1, float& f1) noexcept
{
    const float ax = std::abs (x);
    const float f = ax > 12.0f ? ax - 0.69314718f : std::log (std::cosh (x));
    const float d = x - x1;
    const float y = std::abs (d) < 1.0e-3f ? std::tanh (0.5f * (x + x1)) : (f - f1) / d;
    x1 = x; f1 = f;
    return y;
}

void SliceFx::process (float& l, float& r) noexcept
{
    float x[2] { l, r };

    if (holdOn)
    {
        holdPhase += holdStep;
        if (holdPhase >= 1.0f) { holdPhase -= std::floor (holdPhase); held[0] = x[0]; held[1] = x[1]; }
        x[0] = held[0]; x[1] = held[1];
    }
    if (crushOn)
        for (auto& v : x) v = std::round (v * steps) / steps;

    if (const float d = ring.next(); d > 1.0e-5f)
    {
        ringPhase += ringStep; ringPhase -= std::floor (ringPhase);
        const float g = 1.0f - d + d * std::sin (6.2831853f * ringPhase);
        x[0] *= g; x[1] *= g;
    }

    const float dm = drive.next(), dg = driveGain.next();
    if (dm > 1.0e-5f)
        for (int c = 0; c < 2; ++c)
        {
            // (as loud as before at about -6 dB)
            const float y = driveShape (x[c] * dg, dx[c], df[c]) * 0.5f / std::tanh (0.5f * dg);
            x[c] += (y - x[c]) * dm;
        }

    if (filterType != 0)
        for (int c = 0; c < 2; ++c)
        {
            const auto o = svf[c][0].process (x[c]);
            x[c] = filterType == 1 ? svf[c][1].process (o.lp).lp
                 : filterType == 2 ? svf[c][1].process (o.hp).hp
                 : filterType == 3 ? o.bp * svf[c][0].k : o.lp + o.hp;
        }

    const float lg = lowGain.next(), hg = highGain.next();
    if (std::abs (lg) + std::abs (hg) > 1.0e-5f)
        for (int c = 0; c < 2; ++c)
        {
            lowState[c] = fxkit::flushDenormal (lowState[c] + lowK * (x[c] - lowState[c]));
            highState[c] = fxkit::flushDenormal (highState[c] + highK * (x[c] - highState[c]));
            x[c] += lg * lowState[c] + hg * (x[c] - highState[c]);
        }

    float g = vca.next();
    if (const float d = trem.next(); d > 1.0e-5f)
    {
        tremPhase += tremStep; tremPhase -= std::floor (tremPhase);
        g *= 1.0f - d * (0.5f - 0.5f * std::cos (6.2831853f * tremPhase));
    }
    x[0] *= g; x[1] *= g;

    const float cm = chorus.next();
    if (chorusAwake)
    {
        choPhase += choStep; choPhase -= std::floor (choPhase);
        const float ms = 0.001f * (float) sampleRate;
        for (int c = 0; c < 2; ++c)
        {
            chorusLine[c].push (x[c]);
            const float p = 6.2831853f * (choPhase + 0.25f * (float) c);
            const float wet = 0.5f * (chorusLine[c].read ((11.0f + 3.2f * std::sin (p)) * ms) + chorusLine[c].read ((17.0f + 4.1f * std::sin (p + 2.3f)) * ms));
            x[c] = x[c] * (1.0f - 0.35f * cm) + wet * cm * 0.8f;
        }
    }

    const float dl = delayMix.next();
    if (delayAwake)
    {
        delayNow += (delayTarget - delayNow) * delaySlew;
        for (int c = 0; c < 2; ++c)
        {
            const float echo = delayLine[c].read (delayNow);
            delayDamp[c] = fxkit::flushDenormal (delayDamp[c] + dampK * (echo - delayDamp[c]));
            delayLine[c].push (x[c] + delayDamp[c] * feedbackNow);
            x[c] += echo * dl;
        }
    }

    const float rv = revMix.next();
    if (revAwake)
    {
        const float inL = diffuse[1].process (diffuse[0].process (x[0], diffLen[0], 0.6f), diffLen[1], 0.6f);
        const float inR = diffuse[3].process (diffuse[2].process (x[1], diffLen[2], 0.6f), diffLen[3], 0.6f);
        float t[8];
        for (int i = 0; i < 8; ++i)
        {
            const float o = rev[i].readInt ((int) revLen[i]);
            revDamp[i] = fxkit::flushDenormal (revDamp[i] + revK * (o - revDamp[i]));
            t[i] = revDamp[i] * revGain[i];
        }
        const float wetL = (t[0] - t[2] + t[4] - t[6]) * 0.5f, wetR = (t[1] - t[3] + t[5] - t[7]) * 0.5f;
        for (int span = 1; span < 8; span <<= 1)             // Hadamard: every line into every line, no energy added
            for (int i = 0; i < 8; i += span << 1)
                for (int j = i; j < i + span; ++j) { const float a = t[j], b = t[j + span]; t[j] = a + b; t[j + span] = a - b; }
        for (int i = 0; i < 8; ++i)
            rev[i].push (t[i] * 0.35355339f + ((i & 1) == 0 ? inL : inR) * 0.5f);
        x[0] += wetL * rv * 1.4f;
        x[1] += wetR * rv * 1.4f;
    }

    l = x[0] * volL.next();
    r = x[1] * volR.next();
}

//==============================================================================
// the module: what it is
//==============================================================================
juce::String MultipartSamplerModule::pid (int slice, int k) { return "s" + juce::String (slice + 1) + "_" + kInfo[k].id; }

ModuleDescriptor MultipartSamplerModule::makeDescriptor()
{
    ModuleDescriptor d;
    d.typeId = "osc.multipart";
    d.displayName = "Multipart Sampler";
    d.description =
        "One sample cut into up to 16 slices, each a sampler of its own with its own effects, Mod In and Audio Out - the two sockets "
        "appear when you make the slice. LOAD a sound - or REC what comes in at Audio In, from one tap to the next - light CUT and tap the waveform where it should be cut, or let AUTO cut it at its "
        "hits or into equal parts; drag a slice's edges to move them. Each slice has Volume, Pan, Pitch, Time (longer or shorter at the "
        "same pitch), a filter, drive, tone, bits and rate, ring mod, chorus, tremolo, delay and reverb, and plays once, while held or "
        "looped, forward or reversed. PING-PONG: back and forth while the key is held. AUTO REPEAT: one press plays it on and on, the "
        "next one stops it. Mix Out carries every slice that has no cable in its own Out. What a Mod In "
        "moves is the slice's to choose (Play: a gate or clock there plays it), and every knob takes cables too. SEND TO puts a slice "
        "into any other card that takes a sound - Sampler, Granulator, Vita ... - or into a new one. Keys: a slice per key from Base "
        "Note up, or the selected slice over the whole keyboard (C4: as it is). The sample and its slices are saved with the patch. "
        "Loads only up to 30 minutes of a sample due to its construction.";
    d.section = ModuleSection::Oscillator;
    d.sidebarOrder = 1;
    d.searchKeywords = "slice slicer chop loop cut record repeat ping-pong";
    d.listedAfter = "osc.multisample";
    d.sockets.push_back (midiIn ("midiIn", "MIDI In"));
    d.sockets.push_back (audioIn ("audioIn", "Audio In"));       // (kInAudio)
    d.sockets.push_back (audioOut ("audioOut", "Mix Out"));
    for (int s = 0; s < kSlices; ++s)
    {
        d.sockets.push_back (modIn ("mod" + juce::String (s + 1), "Mod " + juce::String (s + 1)));
        d.sockets.push_back (audioOut ("out" + juce::String (s + 1), "Out " + juce::String (s + 1)));
    }
    d.params.push_back (makeRotary ("level", "Level", 0.0f, 1.0f, 0.8f, 0));
    d.params.push_back (makeCombo ("keys", "Keys", { "Slices", "Selected" }, 0, 0, 2).noMod());
    d.params.push_back (makeSteppedList ("base", "Base Note", midiNoteNameChoices(), 48, 0).noMod().visibleWhen ("keys", 0.0f));
    d.params.push_back (makeCombo ("overlap", "Overlap", { "On", "Off" }, 0, 0, 2).noMod());
    {
        auto p = makeRotary ("sel", "Selected", 0.0f, (float) (kSlices - 1), 0.0f, 0, {}, false, 1.0f);
        p.hidden = p.calibration = true;
        d.params.push_back (p.noMod());
    }
    for (int s = 0; s < kSlices; ++s)
        for (int k = 0; k < kKnobs; ++k)
        {
            const auto& i = kInfo[k];
            const auto label = "Slice " + juce::String (s + 1) + " " + i.label;
            ParamSpec p = i.type == ParamType::Combo ? makeCombo (pid (s, k), label, juce::StringArray::fromTokens (i.choices, "|", ""), (int) i.def)
                                                     : makeRotary (pid (s, k), label, i.lo, i.hi, i.def, 0, i.unit, i.log);
            p.hidden = true;
            p.calibration = i.fixed;
            if (i.type == ParamType::Rotary && k >= kVolume) p.cableTargetInCustomUI();
            else p.modulatable = false;
            d.params.push_back (std::move (p));
        }
    d.params.push_back (RateHold::knob (0));
    d.params.push_back (RateHold::mode (0));
    return d;
}

MultipartSamplerModule::MultipartSamplerModule()
{
    for (auto& f : fx) f.store (nullptr);
    for (auto& p : uiPos) p.store (-1.0f);
    for (auto& p : uiLevel) p.store (0.0f);
}

bool MultipartSamplerModule::showsSocket (const SocketSpec& s) const
{
    const bool in = s.id.startsWith ("mod"), out = s.id.startsWith ("out");
    if (! in && ! out) return true;
    const int slice = s.id.substring (3).getIntValue() - 1;
    return exists (slice) || (((in ? connectedInputs() >> kInMod : connectedOutputs() >> 1) >> slice) & 1u) != 0;
}

void MultipartSamplerModule::setConnectedSockets (juce::uint32 inputs, juce::uint32 outputs)
{
    inMask.store (inputs, std::memory_order_relaxed);
    outMask.store (outputs, std::memory_order_relaxed);
}

//==============================================================================
// the slices (message thread)
//==============================================================================
void MultipartSamplerModule::setKnob (int slice, int k, float v)
{
    setParameterByIndex (knobIndex (slice, k), juce::jlimit (kInfo[k].lo, kInfo[k].hi, v));
    if (k == kOn && v > 0.5f) ensureFx();
}

void MultipartSamplerModule::setParameter (const juce::String& id, float value)
{
    if (id.endsWith ("_play") && value > 2.5f)                    // (a patch from before Ping-Pong was a switch)
    {
        SynthModule::setParameter (id, (float) Hold);
        SynthModule::setParameter (id.upToLastOccurrenceOf ("_", true, false) + kInfo[kPing].id, 1.0f);
        return;
    }
    SynthModule::setParameter (id, value);
    if (value > 0.5f && id.endsWith ("_on")) ensureFx();
}

void MultipartSamplerModule::ensureFx()
{
    if (fxRate <= 0.0) return;
    for (int s = 0; s < kSlices; ++s)
        if (exists (s) && ownedFx[(size_t) s] == nullptr)
        {
            ownedFx[(size_t) s] = std::make_unique<SliceFx>();
            ownedFx[(size_t) s]->prepare (fxRate);
            fx[(size_t) s].store (ownedFx[(size_t) s].get(), std::memory_order_release);
        }
}

int MultipartSamplerModule::numSlices() const
{
    int n = 0;
    for (int s = 0; s < kSlices; ++s) n += exists (s) ? 1 : 0;
    return n;
}

int MultipartSamplerModule::sliceAt (double pos) const
{
    int best = -1;
    for (int s = 0; s < kSlices; ++s)
        if (exists (s) && pos >= startOf (s) && pos < endOf (s) && (best < 0 || endOf (s) - startOf (s) < endOf (best) - startOf (best)))
            best = s;
    return best;
}

double MultipartSamplerModule::shortest() const
{
    double rate = 48000.0;
    const auto s = getLoadedSample (&rate);
    return s != nullptr && s->getNumSamples() > 1 ? juce::jmin (0.5, 0.002 * rate / s->getNumSamples()) : 0.001;
}

void MultipartSamplerModule::chooseSample (std::function<void()> then)
{
    openSampleChooser ([this, then] (juce::String name)
    {
        sampleName = name.containsChar ('.') ? name.upToLastOccurrenceOf (".", false, false) : name;
        sampleArrived();
        if (then) then();
    });
}

// the slices there are stay where they are, so another take of the same loop can take its place
void MultipartSamplerModule::sampleArrived()
{
    viewStart = 0.0;
    viewLength = 1.0;
    if (numSlices() == 0) { addSlice (0.0, 1.0); select (0); }
}

juce::String MultipartSamplerModule::takeSound (int, std::shared_ptr<juce::AudioBuffer<float>> audio, double rate, const juce::String& name)
{
    if (audio == nullptr || audio->getNumSamples() < 2) return "there is no sound in it";
    setLoadedSample (std::move (audio), rate);
    noteSampleSource ({}, nullptr);
    sampleName = name;
    sampleArrived();
    return {};
}

int MultipartSamplerModule::addSlice (double a, double b)
{
    a = juce::jlimit (0.0, 1.0, a);
    b = juce::jlimit (0.0, 1.0, b);
    if (b < a) std::swap (a, b);
    if (b - a < shortest()) return -1;
    for (int s = 0; s < kSlices; ++s)
        if (! exists (s))
        {
            setKnob (s, kStart, (float) a);
            setKnob (s, kEnd, (float) b);
            setKnob (s, kOn, 1.0f);
            return s;
        }
    return -1;
}

int MultipartSamplerModule::cutAt (double pos)
{
    const int in = sliceAt (pos);
    if (in < 0)
    {
        double end = 1.0;
        for (int s = 0; s < kSlices; ++s) if (exists (s) && startOf (s) > pos) end = juce::jmin (end, startOf (s));
        return addSlice (pos, end);
    }
    const double a = startOf (in), b = endOf (in);
    if (pos - a < shortest() || b - pos < shortest()) return -1;
    const int made = addSlice (pos, b);
    if (made >= 0)
    {
        copySettings (in, made);
        setKnob (in, kStart, (float) a);
        setKnob (in, kEnd, knob (made, kStart));     // (the very same place, so the edge between them moves as one)
    }
    return made;
}

void MultipartSamplerModule::deleteSlice (int slice)
{
    if (! exists (slice)) return;
    setKnob (slice, kOn, 0.0f);
    resetSettings (slice);
    if (selected() == slice)
    {
        int next = -1;                                // the one before it in the sample, else any
        for (int s = 0; s < kSlices; ++s)
            if (exists (s) && (next < 0 || (startOf (s) <= startOf (slice) && (startOf (s) > startOf (next) || startOf (next) > startOf (slice))))) next = s;
        if (next >= 0) select (next);
    }
}

void MultipartSamplerModule::clearSlices()
{
    for (int s = 0; s < kSlices; ++s) if (exists (s)) { setKnob (s, kOn, 0.0f); resetSettings (s); }
    select (0);
}

int MultipartSamplerModule::sliceEqually (int parts, double a, double b)
{
    parts = juce::jlimit (1, kSlices, parts);
    if ((b - a) / parts < shortest()) return 0;
    for (int s = 0; s < kSlices; ++s)
    {
        if (s < parts)
        {
            setKnob (s, kStart, (float) (a + (b - a) * s / parts));
            setKnob (s, kEnd, (float) (a + (b - a) * (s + 1) / parts));
        }
        setKnob (s, kOn, s < parts ? 1.0f : 0.0f);
    }
    if (! exists (selected())) select (0);
    return parts;
}

int MultipartSamplerModule::sliceAtHits (float sensitivity, double a, double b)
{
    double rate = 48000.0;
    const auto audio = getLoadedSample (&rate);
    if (audio == nullptr) return 0;
    const double total = (double) audio->getNumSamples();
    const int from = (int) (a * total);
    const int n = juce::jmin ((int) ((b - a) * total), (int) (rate * 120.0), audio->getNumSamples() - from);   // (at most two minutes at once)
    if (n < 64) return 0;
    std::vector<float> mono ((size_t) n);
    for (int c = 0; c < audio->getNumChannels(); ++c)
        for (int i = 0; i < n; ++i) mono[(size_t) i] += audio->getSample (c, from + i) / (float) audio->getNumChannels();
    auto hits = drumresynth::findHits (mono, rate, sensitivity);
    if (hits.empty()) return 0;
    std::sort (hits.begin(), hits.end());
    const int count = juce::jmin (kSlices, (int) hits.size());
    for (int s = 0; s < kSlices; ++s)
    {
        if (s < count)
        {
            // (a slice lasts until the next hit, the last one to the end of what was cut)
            const double end = s + 1 < (int) hits.size() ? (from + hits[(size_t) s + 1]) / total : b;
            setKnob (s, kStart, (float) ((from + hits[(size_t) s]) / total));
            setKnob (s, kEnd, (float) end);
        }
        setKnob (s, kOn, s < count ? 1.0f : 0.0f);
    }
    if (! exists (selected())) select (0);
    return count;
}

void MultipartSamplerModule::copySettings (int from, int to)
{
    for (int k = kVolume; k < kKnobs; ++k) setKnob (to, k, knob (from, k));
}

void MultipartSamplerModule::resetSettings (int slice)
{
    for (int k = kVolume; k < kKnobs; ++k) setKnob (slice, k, kInfo[k].def);
}

void MultipartSamplerModule::scatterEffects (int slice)
{
    auto& r = juce::Random::getSystemRandom();
    auto between = [&r] (float a, float b) { return a + (b - a) * r.nextFloat(); };
    for (int k = kFilter; k < kKnobs; ++k) setKnob (slice, k, kInfo[k].def);
    std::array<int, 8> order { 0, 1, 2, 3, 4, 5, 6, 7 };
    for (int i = 7; i > 0; --i) std::swap (order[(size_t) i], order[(size_t) r.nextInt (i + 1)]);
    for (int i = 0, n = 2 + r.nextInt (3); i < n; ++i)
        switch (order[(size_t) i])
        {
            case 0: setKnob (slice, kFilter, (float) (1 + r.nextInt (4))); setKnob (slice, kCutoff, 200.0f * std::exp2 (between (0.0f, 5.0f))); setKnob (slice, kReso, between (10, 70)); break;
            case 1: setKnob (slice, kDrive, between (15, 70)); break;
            case 2: setKnob (slice, kBits, between (4, 10)); setKnob (slice, kRate, 3000.0f * std::exp2 (between (0.0f, 2.5f))); break;
            case 3: setKnob (slice, kRing, between (20, 80)); setKnob (slice, kRingHz, 40.0f * std::exp2 (between (0.0f, 5.0f))); break;
            case 4: setKnob (slice, kChorus, between (30, 90)); break;
            case 5: setKnob (slice, kTrem, between (40, 100)); setKnob (slice, kTremHz, between (2, 14)); break;
            case 6: setKnob (slice, kDelay, between (20, 60)); setKnob (slice, kDelayMs, between (80, 450)); setKnob (slice, kFeedback, between (20, 65)); break;
            default: setKnob (slice, kReverb, between (15, 60)); setKnob (slice, kRevTime, between (0.8f, 5.0f)); break;
        }
}

//==============================================================================
// recording
//==============================================================================
juce::String MultipartSamplerModule::startRecording()
{
    if (take != nullptr) return {};
    if (((connectedInputs() >> kInAudio) & 1u) == 0) return "Patch a sound into Audio In first, then REC";
    auto t = std::make_unique<Take>();
    t->rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    t->size = (int) (kMaxTakeSeconds * t->rate);
    t->left.calloc ((size_t) t->size);
    t->right.calloc ((size_t) t->size);
    if (t->left.get() == nullptr || t->right.get() == nullptr) return "There is not enough memory to record";
    recorded.store (0, std::memory_order_relaxed);
    takeEnded.store (false, std::memory_order_relaxed);
    recordingNews = {};
    take = std::move (t);
    recorder.store (take.get(), std::memory_order_release);
    // ends it when it is full, wherever the card is; frees the memory a while after
    watch.tick = [this]
    {
        if (take != nullptr && takeEnded.load (std::memory_order_acquire)) recordingNews = stopRecording();
        if (spent != nullptr && --spentFor <= 0) spent = nullptr;
        if (take == nullptr && spent == nullptr) watch.stopTimer();
    };
    watch.startTimer (100);
    return {};
}

juce::String MultipartSamplerModule::stopRecording()
{
    if (take == nullptr) return {};
    recorder.store (nullptr, std::memory_order_release);
    const int n = juce::jmin (take->size, recorded.load (std::memory_order_acquire));
    spent = std::move (take);
    spentFor = 20;
    if (n < 64) return "Nothing was recorded";
    auto audio = std::make_shared<juce::AudioBuffer<float>> (2, n);
    audio->copyFrom (0, 0, spent->left.get(), n);
    audio->copyFrom (1, 0, spent->right.get(), n);
    const float peak = audio->getMagnitude (0, n);
    if (peak < 1.0e-5f) return "Only silence came in: the sample stays as it was";
    // (it is saved with the patch as a file, which ends at full scale)
    if (peak > 0.999f) audio->applyGain (0.999f / peak);
    const double seconds = n / spent->rate;
    setLoadedSample (std::move (audio), spent->rate);
    noteSampleSource ({}, nullptr);
    sampleName = "Recording " + juce::String (++takes);
    sampleArrived();
    return sampleName + ": " + juce::String (seconds, 2) + " s" + (peak > 0.999f ? ", " + juce::String (juce::Decibels::gainToDecibels (peak), 1) + " dB too loud: turned down to fit" : juce::String());
}

//==============================================================================
// Send To
//==============================================================================
juce::String MultipartSamplerModule::sliceName (int slice) const
{
    return (sampleName.isNotEmpty() ? sampleName : juce::String ("Sample")) + " " + juce::String (slice + 1);
}

std::shared_ptr<juce::AudioBuffer<float>> MultipartSamplerModule::renderSlice (int slice, bool dry, double& rate) const
{
    auto audio = getLoadedSample (&rate);
    if (audio == nullptr || audio->getNumSamples() < 2 || ! exists (slice)) return nullptr;
    // (nothing turned: it is the sample itself, however long - no need to play it. At the top of Sample Rate either Rate Mode leaves it alone)
    const float hz = getParameterBase (gSampleRate), rateMode = getParameterBase (gRateMode);
    bool untouched = RateHold::full (hz);
    for (int k = kVolume; k < kKnobs; ++k)
        untouched = untouched && (k == kPlay || k == kRepeat || k == kPing || k == kInMix || k == kModTo || k == kModAmount || k == kRelease || knob (slice, k) == kInfo[k].def);
    if (dry || untouched)
    {
        const int n = audio->getNumSamples();
        const int a = juce::jlimit (0, n - 2, (int) std::llround (startOf (slice) * n)), b = juce::jlimit (a + 2, n, (int) std::llround (endOf (slice) * n));
        return longaudio::partOf (*audio, a, b - a);
    }
    // a module of its own, playing the slice at the sample's own rate, faster than real time
    auto m = ModuleFactory::instance().createInstance ("osc.multipart");
    auto* twin = dynamic_cast<MultipartSamplerModule*> (m.get());
    if (twin == nullptr) return nullptr;
    for (int i = 0; i <= gRateMode; ++i) twin->setParameterByIndex (i, getParameterBase (i));
    twin->setParameterByIndex (gLevel, 1.0f);
    twin->setKnob (slice, kInMix, 1.0f);
    // (a loop: once round; back and forth: once there; what is held: all of it)
    twin->setKnob (slice, kPlay, (float) OneShot);
    twin->setKnob (slice, kRepeat, 0.0f);
    twin->setKnob (slice, kPing, 0.0f);
    twin->setLoadedSample (audio, rate);
    twin->prepare (rate);
    const float reverb = knob (slice, kReverb) > 0.0f ? knob (slice, kRevTime) : 0.0f;
    const double echo = knob (slice, kDelay) > 0.0f ? 8.0 : 0.0;
    const double played = (endOf (slice) - startOf (slice)) * audio->getNumSamples() / rate * (knob (slice, kTime) / 100.0)
                        * std::exp2 (-(knob (slice, kPitch) + knob (slice, kFine) / 100.0) / 12.0) / RateHold::speed (hz, rateMode);
    const int most = (int) (rate * juce::jlimit (0.05, 600.0, played + 0.1 + juce::jmax ((double) reverb * 1.2, echo)));
    auto out = std::make_shared<juce::AudioBuffer<float>> (2, most);
    std::vector<StereoFrame> in ((size_t) (kInMod + kSlices), StereoFrame { 0.0f, 0.0f }), o ((size_t) kSlices + 1);
    twin->triggerFromUi (slice, 1.0f);
    twin->blockStart();
    int last = 0;
    for (int i = 0; i < most; ++i)
    {
        twin->processSample (in.data(), o.data());
        out->setSample (0, i, o[0][0]);
        out->setSample (1, i, o[0][1]);
        if (juce::jmax (std::abs (o[0][0]), std::abs (o[0][1])) > 1.0e-4f) last = i;
    }
    last = juce::jmin (most, last + (int) (0.01 * rate));
    out->setSize (2, juce::jmax (2, last), true);
    out->applyGainRamp (juce::jmax (0, last - (int) (0.005 * rate)), juce::jmin (last, (int) (0.005 * rate)), 1.0f, 0.0f);
    return out;
}

std::vector<MultipartSamplerModule::Target> MultipartSamplerModule::sendTargets() const
{
    std::vector<Target> v;
    if (patch == nullptr) return v;
    std::map<juce::String, int> count, seen;
    const auto ids = patch->getModuleIds();
    for (int id : ids)
        if (auto* inst = patch->getInstance (id); inst != nullptr && inst->dsp.get() != this && ! inst->dsp->soundPlaces().isEmpty())
            ++count[inst->descriptor().displayName];
    for (int id : ids)
    {
        auto* inst = patch->getInstance (id);
        if (inst == nullptr || inst->dsp.get() == this) continue;
        const auto places = inst->dsp->soundPlaces();
        if (places.isEmpty()) continue;
        auto name = inst->descriptor().displayName;
        if (count[name] > 1) name << " " << ++seen[name];
        for (int p = 0; p < places.size(); ++p)
            v.push_back ({ places[p].isEmpty() ? name : name + " - " + places[p], id, p });
    }
    return v;
}

// what a slice can be sent to that is not in the patch yet
std::vector<MultipartSamplerModule::NewTarget> MultipartSamplerModule::newTargets (bool wantPlugins)
{
    std::vector<NewTarget> v;
    if (! wantPlugins)
    {
        static const char* const ids[] = { "osc.sampler", "osc.paulstretch", "osc.granulate", "osc.samplefoundry", "osc.spectralresynth", "osc.multisample",
                                           "osc.multipart", "osc.drumpads", "osc.drumresynth", "osc.drummorph", "fx.convolver" };
        for (auto* id : ids)
            if (const auto* r = ModuleFactory::instance().find (id))
                v.push_back ({ r->descriptor.displayName, id, {}, 0 });
        return v;
    }
    for (const auto& e : plugins::catalog())
        if (const auto* r = plugins::soundReceiverFor (e.id); r != nullptr && ! r->places.isEmpty())
            v.push_back ({ e.name + (r->places[0].isEmpty() ? juce::String() : " - " + r->places[0]), {}, e.id, 0 });
    return v;
}

juce::String MultipartSamplerModule::sendTo (AquanodeModularAudioProcessor& p, int moduleId, int place,
                                             std::shared_ptr<juce::AudioBuffer<float>> audio, double rate, const juce::String& name)
{
    auto* inst = p.getInstance (moduleId);
    if (inst == nullptr) return "that card is gone";
    if (audio == nullptr || audio->getNumSamples() < 2) return "there is no sound in the slice";
    return inst->dsp->takeSound (place, std::move (audio), rate, name);
}

int MultipartSamplerModule::sendToNew (AquanodeModularAudioProcessor& p, int self, const NewTarget& what,
                                       std::shared_ptr<juce::AudioBuffer<float>> audio, double rate, const juce::String& name, juce::String& problem)
{
    auto* me = p.getInstance (self);
    if (me == nullptr) { problem = "the sampler is gone"; return -1; }
    // beside this card, below what was sent there before
    auto where = me->position + juce::Point<int> (me->dsp->preferredModuleWidth() + 60, 0);
    for (bool moved = true; moved;)
    {
        moved = false;
        for (int id : p.getModuleIds())
            if (auto* i = p.getInstance (id); i != nullptr && id != self && std::abs (i->position.x - where.x) < 200 && std::abs (i->position.y - where.y) < 60)
                { where.y += 70; moved = true; }
    }
    int made = -1;
    if (what.pluginId.isNotEmpty())
        made = plugins::addGuiVersion (p, what.pluginId, where);
    else if ((made = p.addModule (what.typeId, where)) >= 0)
    {
        // into what the Mix Out plays into, else Audio Out
        juce::String out;
        if (auto* inst = p.getInstance (made))
            for (const auto* s : inst->descriptor().outputs()) if (out.isEmpty() && s->kind == SocketKind::Audio) out = s->id;
        bool wired = false;
        const auto cables = p.getCables();
        for (const auto& c : cables)
            if (c.fromModule == self && c.fromSocket == "audioOut") wired = p.addCable (made, out, c.toModule, c.toSocket) || wired;
        if (! wired)
            for (int id : p.getModuleIds())
                if (auto* i = p.getInstance (id); i != nullptr && ! wired && i->descriptor().typeId == "io.audioOut")
                    wired = p.addCable (made, out, id, "audioIn");
    }
    if (made < 0) { problem = "the card could not be made"; return -1; }
    problem = sendTo (p, made, what.place, std::move (audio), rate, name);
    return made;
}

void MultipartSamplerModule::saveSlice (int slice)
{
    double rate = 48000.0;
    auto audio = renderSlice (slice, sendDry, rate);
    if (audio == nullptr) return;
    // (a file holds at most full scale: a slice turned up past it is brought down to fit)
    if (const float peak = audio->getMagnitude (0, audio->getNumSamples()); peak > 0.99f) audio->applyGain (0.99f / peak);
    const auto suggested = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                               .getNonexistentChildFile (juce::File::createLegalFileName (sliceName (slice)), ".flac", false);
    saveChooser = std::make_unique<juce::FileChooser> ("Save the slice as a FLAC file", suggested, "*.flac");
    saveChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                              [audio, rate] (const juce::FileChooser& fc)
    {
        const auto url = fc.getURLResult();
        if (url.isEmpty()) return;
        const auto data = SamplerModule::encode (*audio, rate, true);
        const auto problem = data.getSize() == 0 ? juce::String ("it could not be made") : aqp::files::writeDocument (url, data.getData(), data.getSize());
        if (problem.isNotEmpty())
            juce::NativeMessageBox::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Multipart Sampler", "The file could not be saved: " + problem + ".");
    });
}

//==============================================================================
// playing (audio thread)
//==============================================================================
void MultipartSamplerModule::prepare (double sr)
{
    SynthModule::prepare (sr);
    if (auto* t = recorder.load (std::memory_order_acquire); t != nullptr && t->rate != sr)      // (another device: the take ends here)
    {
        recorder.store (nullptr, std::memory_order_release);
        takeEnded.store (true, std::memory_order_release);
    }
    if (fxRate != sr)
    {
        fxRate = sr;
        for (auto& f : ownedFx) if (f != nullptr) f->prepare (sr);
    }
    ensureFx();
    reset();
}

void MultipartSamplerModule::reset()
{
    for (auto& v : voices) v = {};
    for (int s = 0; s < kSlices; ++s)
    {
        state[(size_t) s] = {};
        if (auto* f = fx[(size_t) s].load (std::memory_order_acquire)) f->reset();
        uiPos[(size_t) s].store (-1.0f, std::memory_order_relaxed);
        uiLevel[(size_t) s].store (0.0f, std::memory_order_relaxed);
    }
    tickLeft = 0;
    pedalDown = false;
    levelNow = param (gLevel);
    levelStep = 0.0f;
}

void MultipartSamplerModule::blockStart()
{
    if (const int c = getSampleChangeCounter(); c != seenSample)
    {
        seenSample = c;
        for (auto& v : voices) v.active = false;       // (they were reading the old one)
        // the old sample is freed by the card, not here
        if (sample != nullptr && ! retiredFull.load (std::memory_order_acquire))
        {
            retired = std::move (sample);
            retiredFull.store (true, std::memory_order_release);
        }
        sample = getLoadedSample (&sourceRate);
    }
    // (7.6.3) a long sample: what each voice plays next, and where the slices begin
    if (sample != nullptr && sample->getNumSamples() > longaudio::kInMemoryFrames)
    {
        for (auto& v : voices)
            if (v.active)
            {
                const double len = juce::jmax (1.0, v.length), x = v.play == Loop || v.play == PingPong ? std::fmod (juce::jmax (0.0, v.at), len) : juce::jlimit (0.0, len, v.at);
                v.ahead.play (*sample, v.from + (v.reverse ? len - x : x), v.reverse ? -2.0 : 2.0);
            }
        if (places.due (*sample, 256))
            for (int s = 0; s < kSlices; ++s)
                if (exists (s))
                {
                    const double n = sample->getNumSamples();
                    longaudio::soon (*sample, (juce::int64) (startOf (s) * n), 16384);
                    longaudio::soon (*sample, (juce::int64) juce::jmax (0.0, endOf (s) * n - 16384.0), 16384);
                }
    }
    if (stopAll.exchange (false, std::memory_order_relaxed))
        for (auto& v : voices) if (v.active) quickFade (v);

    const auto scope = uiFifo.read (uiFifo.getNumReady());
    for (int i = 0; i < scope.blockSize1 + scope.blockSize2; ++i)
    {
        const auto& q = uiQueue[(size_t) (i < scope.blockSize1 ? scope.startIndex1 + i : scope.startIndex2 + i - scope.blockSize1)];
        trigger (q.first, q.second, 60, false, false, true);
    }
    if (uiRelease.exchange (false, std::memory_order_relaxed))
        for (auto& v : voices) if (v.active && v.fromUi) letGo (v);
}

void MultipartSamplerModule::triggerFromUi (int slice, float velocity)
{
    uiRelease.store (false, std::memory_order_relaxed);
    const auto scope = uiFifo.write (1);
    if (scope.blockSize1 > 0) uiQueue[(size_t) scope.startIndex1] = { slice, velocity };
    else if (scope.blockSize2 > 0) uiQueue[(size_t) scope.startIndex2] = { slice, velocity };
}

void MultipartSamplerModule::releaseFromUi() { uiRelease.store (true, std::memory_order_relaxed); }

void MultipartSamplerModule::rawMidiMessage (const juce::MidiMessage& m)
{
    if (m.isNoteOn())
    {
        const int note = m.getNoteNumber();
        if (getParameterBase (gKeys) > 0.5f)
            trigger (juce::roundToInt (getParameterBase (gSelected)), m.getFloatVelocity(), note, true, false, false);
        else
            trigger (note - juce::roundToInt (getParameterBase (gBase)), m.getFloatVelocity(), note, false, false, false);
    }
    else if (m.isNoteOff())
        releaseNote (m.getNoteNumber());
    else if (m.isSustainPedalOn())
        pedalDown = true;
    else if (m.isSustainPedalOff())
    {
        pedalDown = false;
        for (auto& v : voices) if (v.active && v.pedal) { v.pedal = false; letGo (v); }
    }
    else if (m.isAllNotesOff() || m.isAllSoundOff())
        stopAll.store (true, std::memory_order_relaxed);
}

void MultipartSamplerModule::releaseNote (int note)
{
    for (auto& v : voices)
        if (v.active && v.gate && v.note == note && ! v.fromMod && ! v.fromUi)
        {
            if (pedalDown && ! repeats (v.slice)) v.pedal = true;
            else letGo (v);
        }
}

// (a One Shot plays to its end whatever the key does, and what repeats until it is pressed again)
void MultipartSamplerModule::letGo (Voice& v)
{
    v.held = false;
    if (v.gate && v.play != OneShot && ! repeats (v.slice)) v.gate = false;
}

void MultipartSamplerModule::quickFade (Voice& v) { if (v.killStep == 0.0f) v.killStep = (float) (1.0 / (0.004 * sampleRate)); }

float MultipartSamplerModule::modulated (int slice, int k, float add) const
{
    return juce::jlimit (kInfo[k].lo, kInfo[k].hi, param (knobIndex (slice, k)) + add);
}

void MultipartSamplerModule::trigger (int slice, float velocity, int note, bool chromatic, bool fromMod, bool fromUi)
{
    if (slice < 0 || slice >= kSlices || param (knobIndex (slice, kOn)) < 0.5f || sample == nullptr || sample->getNumSamples() < 4) return;
    auto* f = fx[(size_t) slice].load (std::memory_order_acquire);
    if (f == nullptr) return;

    // Auto Repeat: pressed again while it plays, it stops
    if (repeats (slice))
    {
        bool stopped = false;
        for (auto& o : voices)
            if (o.active && o.gate && o.killStep == 0.0f && o.slice == slice && (! chromatic || o.note == note)) { o.gate = o.held = false; stopped = true; }
        if (stopped) return;
    }

    // Overlap Off: one slice at a time. On: a slice starting again still ends the one before it (its own, on that key)
    const bool alone = getParameterBase (gOverlap) > 0.5f;
    Voice* v = nullptr;
    for (auto& o : voices)
    {
        if (o.active && (alone || (o.slice == slice && (! chromatic || o.note == note)))) quickFade (o);
        if (! o.active && v == nullptr) v = &o;
    }
    if (v == nullptr)
        for (auto& o : voices) if (v == nullptr || o.age < v->age) v = &o;

    *v = {};
    v->active = v->gate = v->held = true;
    v->slice = slice;
    v->note = note;
    v->chromatic = chromatic;
    v->fromMod = fromMod;
    v->fromUi = fromUi;
    v->velocity = velocity;
    v->age = ++clock;
    const double n = (double) sample->getNumSamples();
    const double a = startOf (slice) * n, b = endOf (slice) * n;
    v->length = juce::jmax (2.0, b - a);
    v->from = a;
    auto& st = state[(size_t) slice];
    if (juce::roundToInt (param (knobIndex (slice, kModTo))) == ToStart)
        v->from = juce::jlimit (0.0, juce::jmax (0.0, n - v->length), a + (double) st.mod * v->length);
    v->play = playWay (slice);
    v->reverse = param (knobIndex (slice, kDirection)) > 0.5f;
    voiceSettings (*v, true);
    if (! st.awake)
    {
        st.awake = true;
        st.inMix = -1.0f;                                       // (set at the next look at the knobs, which is now)
        f->reset();
        tickLeft = 0;
    }
    st.quiet = 0;
}

double MultipartSamplerModule::wayIn (const Voice& v, double x, double rate) noexcept
{
    if (x < 0.0) return x;
    if (v.play == Loop) return std::fmod (x, juce::jmax (1.0, v.length - juce::jmin (0.01 * rate, 0.25 * v.length)));
    if (v.play == PingPong) { const double way = juce::jmax (1.0, v.length - 1.0); x = std::fmod (x, 2.0 * way); return x > way ? 2.0 * way - x : x; }
    return x;
}

void MultipartSamplerModule::voiceSettings (Voice& v, bool first)
{
    const int s = v.slice;
    // Play, Auto Repeat or Ping-Pong turned while it sounds: on from the very place it is at
    if (const int way = playWay (s); way != v.play)
    {
        for (double* x : { &v.at, &v.head[0], &v.head[1] }) *x = wayIn (v, *x, sourceRate);
        v.play = way;
    }
    if (v.gate && ! v.held && ! v.pedal && v.play != OneShot && ! repeats (s)) v.gate = false;      // (Auto Repeat turned off, its key long up)
    const float m = state[(size_t) s].mod;
    const int to = juce::roundToInt (param (knobIndex (s, kModTo)));
    const double semis = param (knobIndex (s, kPitch)) + 0.01f * param (knobIndex (s, kFine)) + (to == ToPitch ? 24.0f * m : 0.0f)
                       + pitchBendSemitones() + (v.chromatic ? MidiControlState::tunedKey (v.note) - 60.0f : 0.0f);
    v.rate = std::exp2 (juce::jlimit (-96.0, 96.0, semis) / 12.0) * sourceRate / sampleRate * RateHold::speed (param (gSampleRate), param (gRateMode));
    const float time = param (knobIndex (s, kTime));
    v.timeRate = v.rate * 100.0 / juce::jmax (1.0f, time);
    if (! v.stretched && std::abs (time - 100.0f) > 0.5f)
    {
        // (each voice's grains a little shorter or longer than the next one's, so a chord's do not all start at once)
        v.stretched = true;
        v.grain = 0.055 * sampleRate * (0.9 + 0.2 * std::fmod (v.age * 0.618034, 1.0));
        v.head[0] = v.head[1] = v.at;
        v.grainAge[0] = 0.0;
        v.grainAge[1] = 0.5 * v.grain;                          // (the second at the top of its window: the start at full level)
    }
    v.attack = 1.0f / (float) juce::jmax (0.0004 * sampleRate, 0.001 * param (knobIndex (s, kAttack)) * sampleRate);
    const double release = juce::jmax (0.002, 0.001 * (double) param (knobIndex (s, kRelease)));
    v.release = (float) std::exp (-6.9 / (release * sampleRate));
    // before its end: a One Shot fades over its Release (at most nine tenths of it), the others as good as at once
    const double whole = v.length / juce::jmax (1.0e-6, v.stretched ? v.timeRate : v.rate);
    v.fade = v.play == OneShot ? juce::jmin (release * sampleRate, 0.9 * whole) : juce::jmin (0.002 * sampleRate, 0.5 * whole);
    if (! first && (v.play == Loop || v.play == PingPong) && to != ToStart)
    {
        // the edges can be moved while it goes round
        const double n = (double) sample->getNumSamples();
        v.from = startOf (s) * n;
        v.length = juce::jmax (2.0, endOf (s) * n - v.from);
    }
}

void MultipartSamplerModule::source (double pos, float& l, float& r) const noexcept
{
    const int n = sample->getNumSamples();
    const int i = (int) std::floor (pos);
    const float f = (float) (pos - i);
    const int i0 = juce::jlimit (0, n - 1, i - 1), i1 = juce::jlimit (0, n - 1, i), i2 = juce::jlimit (0, n - 1, i + 1), i3 = juce::jlimit (0, n - 1, i + 2);
    auto cubic = [&] (const float* d)
    {
        const float y0 = d[i0], y1 = d[i1], y2 = d[i2], y3 = d[i3];
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    };
    l = cubic (sample->getReadPointer (0));
    r = sample->getNumChannels() > 1 ? cubic (sample->getReadPointer (1)) : l;
}

void MultipartSamplerModule::read (const Voice& v, double x, float& l, float& r) const noexcept
{
    l = r = 0.0f;
    if (x < 0.0) return;
    const double len = v.length;
    auto at = [&] (double p, float& a, float& b) { source (v.reverse ? v.from + len - 1.0 - p : v.from + p, a, b); };
    if (v.play == Loop)
    {
        // the end fades into the start over its last hundredth of a second (a quarter of a short loop)
        const double fade = juce::jmin (0.01 * sourceRate, 0.25 * len), round = len - fade;
        if (x < round) { at (x, l, r); return; }
        const double p = std::fmod (x, round);
        at (p, l, r);
        if (p < fade)
        {
            float a, b;
            at (p + round, a, b);
            const float w = (float) (p / fade);
            l = l * w + a * (1.0f - w);
            r = r * w + b * (1.0f - w);
        }
        return;
    }
    if (v.play == PingPong)
    {
        const double way = juce::jmax (1.0, len - 1.0);
        double p = std::fmod (x, 2.0 * way);
        if (p > way) p = 2.0 * way - p;
        at (p, l, r);
        return;
    }
    if (x < len) at (x, l, r);
}

float MultipartSamplerModule::glance (const Voice& v, double x) const noexcept
{
    if (x < 0.0) return 0.0f;
    if (v.play == Loop) x = std::fmod (x, v.length - juce::jmin (0.01 * sourceRate, 0.25 * v.length));
    else if (v.play == PingPong) { const double way = juce::jmax (1.0, v.length - 1.0); x = std::fmod (x, 2.0 * way); if (x > way) x = 2.0 * way - x; }
    else if (x >= v.length) return 0.0f;
    const int i = juce::jlimit (0, sample->getNumSamples() - 1, (int) (v.reverse ? v.from + v.length - 1.0 - x : v.from + x));
    return sample->getReadPointer (0)[i] + (sample->getNumChannels() > 1 ? sample->getReadPointer (1)[i] : 0.0f);
}

// near `from`, the place whose next 10 ms are most like what the other grain is about to read
double MultipartSamplerModule::bestStart (const Voice& v, double from, double runningOn) const noexcept
{
    constexpr int points = 32;
    const double stride = v.rate * 0.010 * sampleRate / points, reach = 0.010 * sourceRate;
    float want[points];
    float energy = 0.0f;
    for (int i = 0; i < points; ++i) { want[i] = glance (v, runningOn + stride * i); energy += want[i] * want[i]; }
    if (energy < 1.0e-9f) return from;
    double best = from;
    float bestLike = -1.0e30f;
    auto look = [&] (double at)
    {
        if (at < 0.0) return;
        float xy = 0.0f, yy = 1.0e-9f;
        for (int i = 0; i < points; ++i) { const float y = glance (v, at + stride * i); xy += want[i] * y; yy += y * y; }
        const float like = xy / std::sqrt (yy);
        if (like > bestLike) { bestLike = like; best = at; }
    };
    for (double d = -reach; d <= reach; d += 8.0) look (from + d);
    const double coarse = best;
    for (int d = -7; d <= 7; ++d) if (d != 0) look (coarse + d);
    return best;
}

void MultipartSamplerModule::nextGrains (Voice& v, float& l, float& r) const noexcept
{
    for (int g = 0; g < 2; ++g)
    {
        if (v.grainAge[g] >= v.grain)
        {
            v.grainAge[g] -= v.grain;
            // (half way through, at its loudest, it reads where the time is then)
            v.head[g] = bestStart (v, v.at + (v.timeRate - v.rate) * v.grain * 0.5, v.head[1 - g]);
        }
        const float w = (float) (0.5 - 0.5 * std::cos (6.283185307179586 * v.grainAge[g] / v.grain));
        float a, b;
        read (v, v.head[g], a, b);
        l += a * w; r += b * w;
        v.head[g] += v.rate;
        v.grainAge[g] += 1.0;
    }
    v.at += v.timeRate;
}

bool MultipartSamplerModule::renderVoice (Voice& v, float& l, float& r) noexcept
{
    const bool ends = v.play == OneShot || v.play == Hold;
    const double step = v.stretched ? v.timeRate : v.rate;
    const double left = ends ? (v.length - v.at) / juce::jmax (1.0e-9, step) : 1.0e12;
    if (left <= 0.0) return false;

    if (v.stretched)
    {
        nextGrains (v, l, r);
    }
    else
    {
        // (read faster than the output can carry: the mean of a few points on the way, against the harshest fold-back)
        const int points = v.rate > 1.3 ? juce::jmin (4, (int) std::ceil (v.rate)) : 1;
        read (v, v.at, l, r);
        for (int i = 1; i < points; ++i)
        {
            float a, b;
            read (v, v.at + v.rate * i / points, a, b);
            l += a; r += b;
        }
        if (points > 1) { l /= (float) points; r /= (float) points; }
        v.at += v.rate;
    }

    if (v.gate) v.env = juce::jmin (1.0f, v.env + v.attack);
    else if ((v.env *= v.release) < 1.0e-4f) return false;
    float g = v.env * v.velocity;
    if (left < v.fade) g *= (float) (left / v.fade);
    if (v.killStep > 0.0f)
    {
        v.kill -= v.killStep;
        if (v.kill <= 0.0f) return false;
        g *= v.kill;
    }
    l *= g; r *= g;
    return true;
}

void MultipartSamplerModule::control (const StereoFrame* inputs)
{
    const auto in = inMask.load (std::memory_order_relaxed), out = outMask.load (std::memory_order_relaxed);
    const float inTicks = 1.0f / (float) kTick;
    levelStep = (param (gLevel) - levelNow) * inTicks;

    for (int s = 0; s < kSlices; ++s)
    {
        auto& st = state[(size_t) s];
        const bool there = param (knobIndex (s, kOn)) > 0.5f;
        if (! there && ! st.awake) continue;

        // Mod In: what it moves, by how much - or a gate that plays the slice
        const int to = juce::roundToInt (param (knobIndex (s, kModTo)));
        const float amount = 0.01f * param (knobIndex (s, kModAmount));
        const bool cabled = ((in >> (s + kInMod)) & 1u) != 0;
        const float value = cabled ? inputs[s + kInMod][0] : 0.0f;
        st.mod = cabled && to != ToPlay ? juce::jlimit (-4.0f, 4.0f, value * amount) : 0.0f;
        if (cabled && to == ToPlay && there)
        {
            if (! st.gateHigh && value > 0.5f) { st.gateHigh = true; trigger (s, juce::jmax (0.05f, std::abs (amount)), 60, false, true, false); }
            else if (st.gateHigh && value < 0.25f)
            {
                st.gateHigh = false;
                for (auto& v : voices) if (v.active && v.fromMod && v.slice == s) letGo (v);
            }
        }
        else st.gateHigh = false;

        if (! st.awake) continue;
        auto* f = fx[(size_t) s].load (std::memory_order_acquire);
        if (f == nullptr) { st.awake = false; continue; }

        const Voice* newest = nullptr;
        for (auto& v : voices)
            if (v.active && v.slice == s)
            {
                if (! there) quickFade (v);
                voiceSettings (v, false);
                if (newest == nullptr || v.age > newest->age) newest = &v;
            }

        // asleep once nothing plays and nothing has come out for longer than the longest echo
        st.quiet = newest == nullptr && st.peak < 1.0e-5f ? st.quiet + kTick : 0;
        if (st.quiet > (int) (1.2 * sampleRate))
        {
            st.awake = false;
            f->reset();
            uiPos[(size_t) s].store (-1.0f, std::memory_order_relaxed);
            uiLevel[(size_t) s].store (0.0f, std::memory_order_relaxed);
            continue;
        }
        if (newest != nullptr && sample != nullptr)
        {
            double p = wayIn (*newest, newest->at, sourceRate);
            if (newest->reverse) p = newest->length - 1.0 - p;
            uiPos[(size_t) s].store ((float) ((newest->from + p) / sample->getNumSamples()), std::memory_order_relaxed);
        }
        else uiPos[(size_t) s].store (-1.0f, std::memory_order_relaxed);
        uiLevel[(size_t) s].store (juce::jmax (st.peak, uiLevel[(size_t) s].load (std::memory_order_relaxed) * 0.995f), std::memory_order_relaxed);
        st.peak = 0.0f;

        const float m = st.mod;
        auto percent = [&] (int k, bool moved) { return 0.01f * modulated (s, k, moved ? 100.0f * m : 0.0f); };
        FxSettings x;
        x.volume = juce::Decibels::decibelsToGain (param (knobIndex (s, kVolume)), -59.9f);
        x.pan = modulated (s, kPan, to == ToPan ? m : 0.0f);
        // (Volume: at 100 % the cable alone - an envelope is a VCA; at 50 % half of it: an LFO's tremolo)
        x.vca = ! cabled || to != ToVolume ? 1.0f
              : juce::jlimit (0.0f, 2.0f, 1.0f - std::abs (amount) + (amount >= 0.0f ? amount * value : -amount * (1.0f - value)));
        x.filter = juce::roundToInt (param (knobIndex (s, kFilter)));
        x.cutoff = juce::jlimit (30.0f, 18000.0f, param (knobIndex (s, kCutoff)) * (to == ToCutoff ? exp2f (5.0f * m) : 1.0f));
        x.reso = percent (kReso, to == ToReso);
        x.drive = percent (kDrive, to == ToDrive);
        x.low = param (knobIndex (s, kLow));
        x.high = param (knobIndex (s, kHigh));
        x.bits = param (knobIndex (s, kBits));
        x.rate = param (knobIndex (s, kRate));
        x.ringHz = juce::jlimit (1.0f, 8000.0f, param (knobIndex (s, kRingHz)) * (to == ToRingHz ? exp2f (4.0f * m) : 1.0f));
        x.ring = percent (kRing, false);
        x.chorus = percent (kChorus, false);
        x.tremHz = param (knobIndex (s, kTremHz));
        x.trem = percent (kTrem, false);
        x.delayMs = juce::jlimit (5.0f, 1000.0f, param (knobIndex (s, kDelayMs)) * (to == ToDelayTime ? exp2f (2.0f * m) : 1.0f));
        x.feedback = percent (kFeedback, false);
        x.delay = percent (kDelay, to == ToDelay);
        x.revTime = param (knobIndex (s, kRevTime));
        x.reverb = percent (kReverb, to == ToReverb);
        f->tick (x);

        const int way = juce::roundToInt (param (knobIndex (s, kInMix)));
        const float mix = way == 1 || (way == 0 && ((out >> (s + 1)) & 1u) == 0) ? 1.0f : 0.0f;
        if (st.inMix < 0.0f) st.inMix = mix;
        st.inMixStep = (mix - st.inMix) * inTicks;
    }
}

void MultipartSamplerModule::processSample (const StereoFrame* inputs, StereoFrame* outputs)
{
    if (tickLeft <= 0)
    {
        control (inputs);
        tickLeft = kTick;
    }
    --tickLeft;

    if (auto* t = recorder.load (std::memory_order_acquire))
    {
        const int n = recorded.load (std::memory_order_relaxed);
        if (n < t->size)
        {
            t->left[n] = inputs[kInAudio][0];
            t->right[n] = inputs[kInAudio][1];
            recorded.store (n + 1, std::memory_order_release);
        }
        else
        {
            recorder.store (nullptr, std::memory_order_release);
            takeEnded.store (true, std::memory_order_release);
        }
    }

    for (int o = 0; o <= kSlices; ++o) outputs[o] = { 0.0f, 0.0f };
    levelNow += levelStep;

    for (auto& v : voices)
    {
        if (! v.active) continue;
        float l = 0.0f, r = 0.0f;
        if (! renderVoice (v, l, r)) { v.active = false; continue; }
        auto& o = outputs[v.slice + 1];
        o[0] += l; o[1] += r;
    }

    float mixL = 0.0f, mixR = 0.0f;
    const float hz = param (gSampleRate);
    const bool lofi = param (gRateMode) < 0.5f;
    for (int s = 0; s < kSlices; ++s)
    {
        auto& st = state[(size_t) s];
        if (! st.awake) continue;
        auto& o = outputs[s + 1];
        if (lofi) st.hold.process (o[0], o[1], hz, sampleRate);
        fx[(size_t) s].load (std::memory_order_relaxed)->process (o[0], o[1]);
        o[0] *= levelNow; o[1] *= levelNow;
        st.peak = juce::jmax (st.peak, std::abs (o[0]), std::abs (o[1]));
        st.inMix += st.inMixStep;
        mixL += o[0] * st.inMix; mixR += o[1] * st.inMix;
    }
    outputs[0] = { mixL, mixR };
}

//==============================================================================
// the card
//==============================================================================
namespace
{
    constexpr int kToolsH = 28, kWaveH = 124, kOverH = 14, kPadsH = 30, kTitleH = 20, kSwitchesH = 30, kChoicesH = 44, kRowH = 78, kColumns = 7;

    class MultipartPanel : public juce::Component, public CustomParamCableTargets, public ExtraContentParamListener,
                           public plugins::PatchEditRequester, private juce::Timer
    {
    public:
        explicit MultipartPanel (MultipartSamplerModule& m) : module (&m)
        {
            auto button = [this] (juce::TextButton& b, const juce::String& tip, std::function<void()> f)
            {
                addAndMakeVisible (b);
                b.setTooltip (tip);
                b.onClick = std::move (f);
            };
            button (loadButton, "A sound to cut up (wav, aiff, flac, ogg, mp3). Slices already there stay where they are", [this] { loadSound(); });
            button (recButton, "Records what comes in at Audio In, until you tap it again (at most " + juce::String ((int) kMaxTakeSeconds / 60) + " minutes). The take is the new sample; slices already there stay where they are", [this] { toggleRecording(); });
            recButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffd03030));
            button (repeatButton, "One press - of the key, the slice or its number - plays the slice on and on, the next press stops it", [this] { flip (kRepeat); });
            button (pingButton, "Forward, backward, forward ... as long as the key is held; with AUTO REPEAT on, until the next press", [this] { flip (kPing); });
            button (cutButton, "While lit, a tap on the waveform cuts it there", [this] { if (auto* mm = mod()) mm->cutting = cutButton.getToggleState(); repaint(); });
            for (auto* b : { &cutButton, &repeatButton, &pingButton }) b->setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff25935c));     // (lit)
            cutButton.setClickingTogglesState (true);
            cutButton.setToggleState (m.cutting, juce::dontSendNotification);
            button (autoButton, "Cut what the waveform shows: at its hits, or into equal parts", [this] { autoMenu(); });
            button (sliceButton, "The selected slice: copy its settings, start over, delete it ...", [this] { sliceMenu(); });
            button (sendButton, "The selected slice into another card - in the patch, or a new one - or into a file", [this] { sendMenu(); });
            button (outButton, "Zoom out", [this] { zoom (2.0); });
            button (inButton, "Zoom in on the selected slice", [this] { zoom (0.5); });

            for (int k : { kPlay, kDirection, kInMix, kModTo, kFilter }) addChoice (k);
            for (int k : { kModAmount, kVolume, kPan, kPitch, kFine, kTime, kAttack, kRelease,
                           kCutoff, kReso, kDrive, kLow, kHigh,
                           kBits, kRate, kRingHz, kRing, kChorus, kTremHz, kTrem,
                           kDelayMs, kFeedback, kDelay, kRevTime, kReverb }) addKnob (k);
            getProperties().set ("cardKnobs", true);
            refresh();
            startTimerHz (24);
        }

        //=== layout ============================================================
        void resized() override
        {
            auto r = getLocalBounds();
            auto tools = r.removeFromTop (kToolsH).withTrimmedBottom (3);
            loadButton.setBounds (tools.removeFromLeft (56).reduced (1, 0));
            recButton.setBounds (tools.removeFromLeft (52).reduced (1, 0));
            cutButton.setBounds (tools.removeFromLeft (48).reduced (1, 0));
            autoButton.setBounds (tools.removeFromLeft (56).reduced (1, 0));
            sliceButton.setBounds (tools.removeFromLeft (58).reduced (1, 0));
            inButton.setBounds (tools.removeFromRight (34).reduced (1, 0));
            outButton.setBounds (tools.removeFromRight (34).reduced (1, 0));
            sendButton.setBounds (tools.removeFromLeft (80).reduced (1, 0));
            waveArea = r.removeFromTop (kWaveH);
            overArea = r.removeFromTop (kOverH).withTrimmedTop (3).withTrimmedBottom (2);
            padsArea = r.removeFromTop (kPadsH).withTrimmedTop (3).withTrimmedBottom (3);
            titleRow = r.removeFromTop (kTitleH);
            {
                auto switches = r.removeFromTop (kSwitchesH).withTrimmedTop (1).withTrimmedBottom (3);
                repeatButton.setBounds (switches.removeFromLeft (108).reduced (1, 0));
                pingButton.setBounds (switches.removeFromLeft (92).reduced (1, 0));
                switchArea = switches.withTrimmedLeft (8);
            }

            const int cell = r.getWidth() / kColumns;
            auto choices = r.removeFromTop (kChoicesH + 26);
            {
                auto knobCell = choices.removeFromRight (cell + 6);
                place (kModAmount, knobCell);
                auto boxes = choices.removeFromTop (kChoicesH);
                const int w = boxes.getWidth() / 4;
                for (int k : { kPlay, kDirection, kInMix, kModTo }) place (k, boxes.removeFromLeft (w));
                hintArea = choices.reduced (2, 0);
            }
            auto row = r.removeFromTop (kRowH);
            for (int k : { kVolume, kPan, kPitch, kFine, kTime, kAttack, kRelease }) place (k, row.removeFromLeft (cell));
            row = r.removeFromTop (kRowH);
            place (kFilter, row.removeFromLeft (cell * 2).withHeight (kChoicesH));
            for (int k : { kCutoff, kReso, kDrive, kLow, kHigh }) place (k, row.removeFromLeft (cell));
            row = r.removeFromTop (kRowH);
            for (int k : { kBits, kRate, kRingHz, kRing, kChorus, kTremHz, kTrem }) place (k, row.removeFromLeft (cell));
            row = r.removeFromTop (kRowH);
            row.removeFromLeft (cell);
            for (int k : { kDelayMs, kFeedback, kDelay, kRevTime, kReverb }) place (k, row.removeFromLeft (cell));

            // a right click (a held finger) on a knob with a cable: the card's own cable menu
            if (auto* card = getParentComponent(); card != nullptr && card != listening)
            {
                listening = card;
                for (auto& k : knobs) k->slider.addMouseListener (card, false);
            }
        }

        //=== drawing ===========================================================
        void paint (juce::Graphics& g) override
        {
            auto* mm = mod();
            if (mm == nullptr) return;
            const auto text = findColour (juce::Label::textColourId);
            paintWave (g, *mm);
            paintOverview (g, *mm);
            paintPads (g, *mm);

            const int sel = mm->selected();
            const bool there = mm->exists (sel) && sample != nullptr;
            g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
            auto title = titleRow;
            if (there)
            {
                g.setColour (sliceColour (sel));
                g.fillEllipse (title.removeFromLeft (14).toFloat().withSizeKeepingCentre (9.0f, 9.0f));
                g.setColour (text);
                g.drawText ("Slice " + juce::String (sel + 1), title.removeFromLeft (62), juce::Justification::centredLeft);
                const double secs = (double) sample->getNumSamples() / rate, a = mm->startOf (sel) * secs, b = mm->endOf (sel) * secs;
                g.setFont (juce::Font (juce::FontOptions (11.0f)));
                g.setColour (text.withAlpha (0.8f));
                g.drawText (juce::String (a, 3) + " - " + juce::String (b, 3) + " s   (" + juce::String (b - a, 3) + " s)", title, juce::Justification::centredLeft);
                const bool chromatic = mm->getParameter ("keys") > 0.5f;
                const int key = juce::roundToInt (mm->getParameter ("base")) + sel;
                g.drawText (chromatic ? "all keys (C4: as it is)" : key < 128 ? "key " + midiNoteName (key) : juce::String(), title, juce::Justification::centredRight);
            }
            else
            {
                g.setColour (text.withAlpha (0.8f));
                g.drawText (sample == nullptr ? "Nothing loaded yet" : "No slice selected", title, juce::Justification::centredLeft);
            }
            g.setFont (juce::Font (juce::FontOptions (10.5f)));
            g.setColour (text.withAlpha (0.65f));
            g.drawText (hintText (*mm), hintArea, juce::Justification::centredLeft, true);
            if (there) g.drawText (switchText (*mm, sel), switchArea, juce::Justification::centredLeft, true);
        }

        void paintWave (juce::Graphics& g, MultipartSamplerModule& mm)
        {
            const auto area = waveArea.toFloat();
            g.setColour (juce::Colours::black.withAlpha (0.55f));
            g.fillRoundedRectangle (area, 4.0f);
            if (mm.isRecording()) { paintTake (g, mm); return; }
            if (sample == nullptr)
            {
                g.setColour (juce::Colours::white.withAlpha (0.6f));
                g.setFont (juce::Font (juce::FontOptions (12.5f)));
                g.drawText (message.isNotEmpty() ? message : juce::String ("LOAD a sound to cut it up, or REC what comes in at Audio In"), waveArea, juce::Justification::centred);
                return;
            }
            juce::Graphics::ScopedSaveState clip (g);
            g.reduceClipRegion (waveArea);
            const int sel = mm.selected();
            for (int pass = 0; pass < 2; ++pass)                       // the selected one last, on top
                for (int s = 0; s < kSlices; ++s)
                {
                    if (! mm.exists (s) || (s == sel) != (pass == 1)) continue;
                    const float x0 = xOf (mm.startOf (s)), x1 = xOf (mm.endOf (s));
                    const float lit = juce::jlimit (0.0f, 1.0f, mm.level (s) * 1.5f);
                    g.setColour (sliceColour (s).withAlpha ((s == sel ? 0.36f : 0.17f) + 0.3f * lit));
                    g.fillRect (juce::Rectangle<float> (x0, area.getY(), juce::jmax (1.0f, x1 - x0), area.getHeight()));
                }
            drawWave (g);
            for (int pass = 0; pass < 2; ++pass)
                for (int s = 0; s < kSlices; ++s)
                {
                    if (! mm.exists (s) || (s == sel) != (pass == 1)) continue;
                    const float x0 = xOf (mm.startOf (s)), x1 = xOf (mm.endOf (s));
                    const auto col = sliceColour (s);
                    g.setColour (col.withAlpha (s == sel ? 1.0f : 0.75f));
                    g.fillRect (x0, area.getY(), s == sel ? 2.0f : 1.0f, area.getHeight());
                    g.fillRect (x1 - (s == sel ? 2.0f : 1.0f), area.getY(), s == sel ? 2.0f : 1.0f, area.getHeight());
                    if (s == sel)                                       // the handles to drag it by
                        for (float x : { x0, x1 }) g.fillRoundedRectangle (x - 4.0f, area.getBottom() - 26.0f, 8.0f, 22.0f, 3.0f);
                    const juce::Rectangle<float> tag (juce::jmax (x0, area.getX()) + 2.0f, area.getY() + 2.0f, 18.0f, 13.0f);
                    if (x1 - x0 > 14.0f || s == sel)
                    {
                        g.fillRoundedRectangle (tag, 3.0f);
                        g.setColour (juce::Colours::black);
                        g.setFont (juce::Font (juce::FontOptions (10.0f, juce::Font::bold)));
                        g.drawText (juce::String (s + 1), tag, juce::Justification::centred);
                    }
                    if (const float p = mm.playhead (s); p >= 0.0f)
                    {
                        g.setColour (juce::Colours::white);
                        g.fillRect (xOf (p) - 0.75f, area.getY(), 1.5f, area.getHeight());
                    }
                }
            if (drawing)
            {
                g.setColour (juce::Colours::white.withAlpha (0.25f));
                g.fillRect (juce::Rectangle<float> (juce::jmin (xOf (drawFrom), xOf (drawTo)), area.getY(), std::abs (xOf (drawTo) - xOf (drawFrom)), area.getHeight()));
            }
            if (mm.cutting)
            {
                g.setColour (juce::Colours::white.withAlpha (0.9f));
                g.setFont (juce::Font (juce::FontOptions (10.5f, juce::Font::bold)));
                g.drawText ("CUT: tap where to cut", waveArea.reduced (6, 3), juce::Justification::bottomLeft);
            }
            else if (mm.sampleName.isNotEmpty())
            {
                g.setColour (juce::Colours::white.withAlpha (0.6f));
                g.setFont (juce::Font (juce::FontOptions (10.0f)));
                g.drawText (mm.sampleName, waveArea.reduced (8, 3), juce::Justification::bottomRight, true);
            }
        }

        // the take so far: its whole length over the panel
        void paintTake (juce::Graphics& g, MultipartSamplerModule& mm)
        {
            const int n = mm.recordedSamples();
            const double r = mm.recordingRate();
            if (const float* d = mm.recordedLeft())
                for (int i = (int) takePeaks.size(); (i + 1) * kBlock <= n; ++i)
                {
                    float p = 0.0f;
                    for (int k = i * kBlock; k < (i + 1) * kBlock; ++k) p = juce::jmax (p, std::abs (d[k]));
                    takePeaks.push_back (p);
                    takeLoudest = juce::jmax (takeLoudest, p);
                }
            const int w = waveArea.getWidth(), blocks = (int) takePeaks.size();
            const auto body = waveArea.toFloat().withTrimmedTop (24.0f).withTrimmedBottom (18.0f);      // (the clock above it, a word below)
            const float mid = body.getCentreY(), h = body.getHeight() * 0.5f / juce::jmax (0.05f, takeLoudest);
            // (the first four seconds fill it from the left)
            const double per = juce::jmax (4.0 * r / kBlock, (double) blocks) / juce::jmax (1, w);
            g.setColour (juce::Colour (0xffff7a70));
            for (int x = 0; x < w; ++x)
            {
                const int b0 = (int) (per * x), b1 = juce::jmin (blocks, juce::jmax (b0 + 1, (int) (per * (x + 1))));
                if (b0 >= blocks) break;
                float p = 0.0f;
                for (int b = b0; b < b1; ++b) p = juce::jmax (p, takePeaks[(size_t) b]);
                g.drawVerticalLine (waveArea.getX() + x, mid - p * h, mid + p * h + 1.0f);
            }
            const double s = n / juce::jmax (1.0, r);
            auto row = waveArea.reduced (8, 5).removeFromTop (16);
            g.setColour (juce::Colour (0xffff3b30));
            g.fillEllipse (row.removeFromLeft (14).toFloat().withSizeKeepingCentre (9.0f, 9.0f));
            g.setColour (juce::Colours::white);
            g.setFont (juce::Font (juce::FontOptions (12.0f, juce::Font::bold)));
            const int whole = (int) s;
            g.drawText ("REC  " + juce::String (whole / 60) + ":" + juce::String (whole % 60).paddedLeft ('0', 2) + "." + juce::String ((int) (s * 10.0) % 10)
                            + "  of " + juce::String ((int) kMaxTakeSeconds / 60) + ":00", row, juce::Justification::centredLeft);
            g.setColour (juce::Colours::white.withAlpha (0.7f));
            g.setFont (juce::Font (juce::FontOptions (10.5f)));
            const bool quiet = takeLoudest < 1.0e-4f && s > 0.5;
            g.drawText (quiet ? "Nothing to hear at Audio In yet" : "Tap REC again to stop", waveArea.reduced (8, 4), juce::Justification::bottomLeft);
        }

        void drawWave (juce::Graphics& g)
        {
            const int w = waveArea.getWidth();
            const double n = sample->getNumSamples(), from = view().first * n, per = view().second * n / juce::jmax (1, w);
            if (columns.size() != (size_t) w || columnsFrom != from || columnsPer != per)
            {
                // the peaks of each column, kept until the view moves
                columns.assign ((size_t) w, { 0.0f, 0.0f });
                columnsFrom = from; columnsPer = per;
                const float* d = sample->getReadPointer (0);
                for (int x = 0; x < w; ++x)
                {
                    const auto s0 = (juce::int64) (from + per * x), s1 = juce::jmin ((juce::int64) n, juce::jmax (s0 + 1, (juce::int64) (from + per * (x + 1))));
                    auto& c = columns[(size_t) x];
                    if (s0 < 0 || s0 >= s1) continue;
                    c = { d[s0], d[s0] };
                    if (s1 - s0 >= 2 * kBlock)
                        for (auto b = s0 / kBlock; b < juce::jmin ((juce::int64) peaks.size(), s1 / kBlock + 1); ++b)
                            c = { juce::jmin (c.first, peaks[(size_t) b].first), juce::jmax (c.second, peaks[(size_t) b].second) };
                    else
                        for (auto i = s0; i < s1; ++i) c = { juce::jmin (c.first, d[i]), juce::jmax (c.second, d[i]) };
                }
            }
            // as tall as the panel: zoomed in on a quiet tail, the tail fills it (by how much more than the whole: "x 12")
            float here = loudest * 0.001f;
            for (const auto& c : columns) here = juce::jmax (here, -c.first, c.second);
            const float mid = (float) waveArea.getCentreY(), h = (float) waveArea.getHeight() * 0.44f / here;
            if (loudest > here * 1.5f)
            {
                g.setColour (juce::Colours::white.withAlpha (0.6f));
                g.setFont (juce::Font (juce::FontOptions (10.0f)));
                g.drawText ("x " + juce::String (loudest / here, loudest / here < 10.0f ? 1 : 0), waveArea.reduced (6, 3), juce::Justification::topRight);
            }
            g.setColour (juce::Colours::white.withAlpha (0.88f));
            for (int x = 0; x < w; ++x)
                g.drawVerticalLine (waveArea.getX() + x, mid - columns[(size_t) x].second * h, mid - columns[(size_t) x].first * h + 1.0f);
        }

        void paintOverview (juce::Graphics& g, MultipartSamplerModule& mm)
        {
            const auto r = overArea.toFloat();
            g.setColour (juce::Colours::black.withAlpha (0.4f));
            g.fillRoundedRectangle (r, 3.0f);
            if (sample == nullptr) return;
            for (int s = 0; s < kSlices; ++s)
                if (mm.exists (s))
                {
                    g.setColour (sliceColour (s).withAlpha (0.75f));
                    g.fillRect (r.getX() + (float) mm.startOf (s) * r.getWidth(), r.getY() + 2.0f, juce::jmax (1.0f, (float) (mm.endOf (s) - mm.startOf (s)) * r.getWidth() - 0.5f), r.getHeight() - 4.0f);
                }
            g.setColour (juce::Colours::white.withAlpha (0.9f));
            g.drawRoundedRectangle (r.getX() + (float) view().first * r.getWidth() + 0.5f, r.getY() + 0.5f,
                                    juce::jmax (8.0f, (float) view().second * r.getWidth() - 1.0f), r.getHeight() - 1.0f, 3.0f, 1.2f);
        }

        void paintPads (juce::Graphics& g, MultipartSamplerModule& mm)
        {
            g.setFont (juce::Font (juce::FontOptions (12.0f, juce::Font::bold)));
            for (int s = 0; s < kSlices; ++s)
            {
                const auto r = padRect (s).toFloat().reduced (1.0f);
                if (! mm.exists (s))
                {
                    g.setColour (juce::Colours::black.withAlpha (0.18f));
                    g.fillRoundedRectangle (r, 4.0f);
                    continue;
                }
                const float lit = juce::jlimit (0.0f, 1.0f, mm.level (s) * 1.5f);
                g.setColour (sliceColour (s).withAlpha (0.55f + 0.45f * lit).interpolatedWith (juce::Colours::white, 0.5f * lit));
                g.fillRoundedRectangle (r, 4.0f);
                g.setColour (s == mm.selected() ? juce::Colours::white : juce::Colours::black.withAlpha (0.35f));
                g.drawRoundedRectangle (r, 4.0f, s == mm.selected() ? 2.0f : 1.0f);
                g.setColour (juce::Colours::black.withAlpha (0.85f));
                g.drawText (juce::String (s + 1), r, juce::Justification::centred);
            }
        }

        static juce::String switchText (MultipartSamplerModule& mm, int s)
        {
            const bool again = mm.repeats (s);
            if (mm.playWay (s) == PingPong) return again ? "back and forth, until the next press" : "back and forth while the key is held";
            return again ? "over and over, until the next press" : juce::String();
        }

        juce::String hintText (MultipartSamplerModule& mm) const
        {
            if (message.isNotEmpty()) return message;
            const int s = mm.selected();
            if (! mm.exists (s)) return {};
            const bool cabled = ((mm.connectedInputs() >> (s + kInMod)) & 1u) != 0;
            if (! cabled) return "Mod " + juce::String (s + 1) + " is free: patch an LFO, envelope or clock into it";
            return "Mod " + juce::String (s + 1) + " moves this slice's " + choiceName (kModTo, juce::roundToInt (mm.knob (s, kModTo)));
        }

        //=== touching ==========================================================
        void mouseDown (const juce::MouseEvent& e) override
        {
            auto* mm = mod();
            if (mm == nullptr || e.mods.isPopupMenu()) return;
            message = {};
            drag = Drag::None;
            const auto p = e.getPosition();
            if (padsArea.contains (p))
            {
                for (int s = 0; s < kSlices; ++s)
                    if (padRect (s).contains (p) && mm->exists (s)) { choose (s); play (s); }
                return;
            }
            if (mm->isRecording()) return;
            if (sample == nullptr)
            {
                if (waveArea.contains (p) && loadButton.onClick) loadButton.onClick();
                return;
            }
            if (overArea.expanded (0, 6).contains (p) && ! waveArea.contains (p))
            {
                drag = Drag::View;
                const double at = (p.x - overArea.getX()) / (double) juce::jmax (1, overArea.getWidth());
                grab = at >= mm->viewStart && at <= mm->viewStart + mm->viewLength ? at - mm->viewStart : mm->viewLength * 0.5;
                mouseDrag (e);
                return;
            }
            if (! waveArea.contains (p)) return;
            const double at = posOf (p.x);
            if (mm->cutting)
            {
                const int made = mm->cutAt (at);
                if (made >= 0) { mm->select (made); slicesChanged(); }
                else say (mm->numSlices() >= kSlices ? "All 16 slices are in use" : "Too close to an edge to cut there");
                return;
            }
            // the selected slice's edges first (its handles), then what lies under the finger
            const int sel = mm->selected();
            const int reach = e.source.isTouch() ? 13 : 7;
            if (mm->exists (sel))
            {
                const float x0 = xOf (mm->startOf (sel)), x1 = xOf (mm->endOf (sel));
                const float d0 = std::abs ((float) p.x - x0), d1 = std::abs ((float) p.x - x1);
                const bool narrow = x1 - x0 < (float) reach * 3.0f;
                if (juce::jmin (d0, d1) <= (float) reach && (! narrow || p.x < (int) x0 || p.x > (int) x1 || p.y > waveArea.getBottom() - 30))
                {
                    drag = d0 < d1 ? Drag::Start : Drag::End;
                    linked = neighbourAt (*mm, sel, drag == Drag::Start);
                    return;
                }
            }
            if (const int s = mm->sliceAt (at); s >= 0) { choose (s); play (s); return; }
            drag = Drag::New;                                    // empty: drag a new one out
            drawing = false;
            drawFrom = drawTo = at;
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            auto* mm = mod();
            if (mm == nullptr || drag == Drag::None) return;
            if (drag == Drag::View)
            {
                const double at = (e.x - overArea.getX()) / (double) juce::jmax (1, overArea.getWidth());
                setView (*mm, at - grab, mm->viewLength);
                return;
            }
            const double at = juce::jlimit (0.0, 1.0, posOf (e.x));
            if (drag == Drag::New)
            {
                drawTo = at;
                drawing = drawing || e.getDistanceFromDragStart() > 6;
                repaint();
                return;
            }
            const int s = mm->selected();
            if (! mm->exists (s)) return;
            const double a = mm->startOf (s), b = mm->endOf (s), least = mm->shortest();
            if (drag == Drag::Start)
            {
                double x = juce::jmin (at, b - least);
                if (linked >= 0) x = juce::jmax (x, mm->startOf (linked) + least);
                setEdges (*mm, s, juce::jmax (0.0, x), b);
                if (linked >= 0) setEdges (*mm, linked, mm->startOf (linked), mm->startOf (s));
            }
            else
            {
                double x = juce::jmax (at, a + least);
                if (linked >= 0) x = juce::jmin (x, mm->endOf (linked) - least);
                setEdges (*mm, s, a, juce::jmin (1.0, x));
                if (linked >= 0) setEdges (*mm, linked, mm->endOf (s), mm->endOf (linked));
            }
            repaint();
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            auto* mm = mod();
            if (mm == nullptr) return;
            mm->releaseFromUi();
            if (drag == Drag::New && drawing)
            {
                const int made = mm->addSlice (drawFrom, drawTo);
                if (made >= 0) { mm->select (made); drawing = false; drag = Drag::None; slicesChanged(); return; }
                say (mm->numSlices() >= kSlices ? "All 16 slices are in use" : "Too short for a slice");
            }
            drawing = false;
            drag = Drag::None;
            repaint();
        }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
        {
            auto* mm = mod();
            if (mm == nullptr || sample == nullptr || ! (waveArea.contains (e.getPosition()) || overArea.contains (e.getPosition()))) return;
            if (e.mods.isShiftDown() || std::abs (wheel.deltaX) > std::abs (wheel.deltaY))
                setView (*mm, mm->viewStart - (double) (wheel.deltaX != 0.0f ? wheel.deltaX : wheel.deltaY) * mm->viewLength * 0.5, mm->viewLength);
            else
                zoomAround (posOf (e.x), std::pow (0.5, (double) wheel.deltaY * 2.0));
        }
        void mouseMagnify (const juce::MouseEvent& e, float scale) override
        {
            if (sample != nullptr && scale > 0.0f && waveArea.contains (e.getPosition())) zoomAround (posOf (e.x), 1.0 / (double) scale);
        }

        //=== cables onto the knobs =============================================
        juce::String paramTargetAt (juce::Point<int> p) const override
        {
            auto* mm = mod();
            if (mm == nullptr || ! mm->exists (mm->selected())) return {};
            for (const auto& k : knobs)
                if (k->slider.getBounds().expanded (2, 14).contains (p)) return MultipartSamplerModule::pid (mm->selected(), k->knob);
            return {};
        }
        // a knob of a slice that is not selected: its number in the row of slices
        juce::Point<int> paramTargetCentre (const juce::String& id) const override
        {
            auto* mm = mod();
            if (mm == nullptr || ! id.startsWithChar ('s') || ! id.containsChar ('_')) return { -1, -1 };
            const int s = id.substring (1).upToFirstOccurrenceOf ("_", false, false).getIntValue() - 1;
            if (s < 0 || s >= kSlices) return { -1, -1 };
            if (s == mm->selected())
                for (const auto& k : knobs)
                    if (MultipartSamplerModule::pid (s, k->knob) == id) return k->slider.getBounds().getCentre().translated (0, -8);
            return padRect (s).getCentre();
        }

    private:
        struct KnobUi { int knob { 0 }; juce::Slider slider; juce::Label label; };
        struct ChoiceUi { int knob { 0 }; juce::ComboBox box; juce::Label label; };
        enum class Drag { None, Start, End, New, View };
        static constexpr int kBlock = 256;

        MultipartSamplerModule* mod() const { return dynamic_cast<MultipartSamplerModule*> (module.get()); }
        std::pair<double, double> view() const { auto* mm = mod(); return mm != nullptr ? std::pair<double, double> { mm->viewStart, mm->viewLength } : std::pair<double, double> { 0.0, 1.0 }; }
        float xOf (double pos) const { return (float) waveArea.getX() + (float) ((pos - view().first) / view().second * waveArea.getWidth()); }
        double posOf (int x) const { return view().first + view().second * (x - waveArea.getX()) / (double) juce::jmax (1, waveArea.getWidth()); }
        juce::Rectangle<int> padRect (int s) const
        {
            const float w = (float) padsArea.getWidth() / (float) kSlices;
            return juce::Rectangle<float> ((float) padsArea.getX() + w * (float) s, (float) padsArea.getY(), w, (float) padsArea.getHeight()).toNearestInt();
        }
        static juce::String choiceName (int k, int i) { return juce::StringArray::fromTokens (kInfo[k].choices, "|", "")[i]; }

        void addKnob (int k)
        {
            auto u = std::make_unique<KnobUi>();
            const auto& i = kInfo[k];
            u->knob = k;
            u->slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
            u->slider.setRange (i.lo, i.hi, k == kPitch ? 0.01 : 0.0);
            if (i.log) u->slider.setSkewFactorFromMidPoint (std::sqrt ((double) i.lo * i.hi));
            if (k == kAttack || k == kRelease) u->slider.setSkewFactor (0.4);
            if (k == kVolume) u->slider.setSkewFactorFromMidPoint (-6.0);
            u->slider.textFromValueFunction = [k] (double v) { return valueText (k, v); };
            u->slider.valueFromTextFunction = [k] (const juce::String& t) { return valueFromText (k, t); };
            u->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 56, 16);
            u->slider.setDoubleClickReturnValue (true, i.def);
            u->slider.onValueChange = [this, k, s = &u->slider] { set (k, (float) s->getValue()); };
            u->label.setText (i.label, juce::dontSendNotification);
            u->label.setJustificationType (juce::Justification::centred);
            u->label.setFont (juce::Font (juce::FontOptions (10.5f)));
            u->label.setInterceptsMouseClicks (false, false);
            addAndMakeVisible (u->slider);
            addAndMakeVisible (u->label);
            knobs.push_back (std::move (u));
        }
        void addChoice (int k)
        {
            auto u = std::make_unique<ChoiceUi>();
            u->knob = k;
            auto names = juce::StringArray::fromTokens (kInfo[k].choices, "|", "");
            if (k == kPlay) names.removeRange (PingPong, 1);         // (a switch of its own)
            u->box.addItemList (names, 1);
            u->box.onChange = [this, k, b = &u->box] { set (k, (float) (b->getSelectedId() - 1)); };
            u->label.setText (kInfo[k].label, juce::dontSendNotification);
            u->label.setJustificationType (juce::Justification::centredLeft);
            u->label.setFont (juce::Font (juce::FontOptions (10.5f)));
            addAndMakeVisible (u->box);
            addAndMakeVisible (u->label);
            choices.push_back (std::move (u));
        }
        void place (int k, juce::Rectangle<int> cell)
        {
            for (auto& u : knobs) if (u->knob == k) { u->label.setBounds (cell.removeFromTop (14)); u->slider.setBounds (cell.reduced (2, 0)); return; }
            for (auto& u : choices) if (u->knob == k) { u->label.setBounds (cell.removeFromTop (16)); u->box.setBounds (cell.removeFromTop (25).reduced (2, 0)); return; }
        }

        void set (int k, float v)
        {
            auto* mm = mod();
            if (syncing || mm == nullptr || ! mm->exists (mm->selected())) return;
            mm->setKnob (mm->selected(), k, v);
            if (paramValuesChangedByContent) paramValuesChangedByContent();
            repaint();
        }
        void flip (int k)
        {
            auto* mm = mod();
            if (mm == nullptr || ! mm->exists (mm->selected())) return;
            const int s = mm->selected();
            const bool on = k == kPing ? mm->playWay (s) == PingPong : mm->repeats (s);
            if (k == kPing && juce::roundToInt (mm->knob (s, kPlay)) == PingPong) mm->setKnob (s, kPlay, (float) Hold);
            set (k, on ? 0.0f : 1.0f);
            refresh();
        }
        void toggleRecording()
        {
            auto* mm = mod();
            if (mm == nullptr) return;
            if (mm->isRecording()) { say (mm->stopRecording()); slicesChanged(); return; }
            takePeaks.clear();
            takeLoudest = 0.0f;
            say (mm->startRecording());
            refresh();
        }
        static void setEdges (MultipartSamplerModule& mm, int s, double a, double b)
        {
            mm.setKnob (s, kStart, (float) a);
            mm.setKnob (s, kEnd, (float) b);
        }
        // the slice whose edge lies exactly on this one's: a cut, whose two sides move together
        static int neighbourAt (MultipartSamplerModule& mm, int s, bool start)
        {
            for (int o = 0; o < kSlices; ++o)
                if (o != s && mm.exists (o) && (start ? mm.endOf (o) == mm.startOf (s) : mm.startOf (o) == mm.endOf (s))) return o;
            return -1;
        }

        void choose (int s) { if (auto* mm = mod()) { mm->select (s); refresh(); repaint(); } }
        void play (int s) { if (auto* mm = mod()) mm->triggerFromUi (s, 0.9f); }
        void say (const juce::String& t) { message = t; repaint(); }

        // slices came, went or moved: the knobs, and the card's sockets
        void slicesChanged()
        {
            takeSample();
            refresh();
            repaint();
            shownSockets = socketsNow();
            if (paramsChangedByContent) paramsChangedByContent();     // (the card lays its sockets out again)
        }
        juce::uint32 socketsNow() const
        {
            auto* mm = mod();
            if (mm == nullptr) return 0;
            juce::uint32 u = 0;
            for (int s = 0; s < kSlices; ++s) if (mm->exists (s)) u |= 1u << (s + 1);
            return u | (((mm->connectedInputs() >> (kInMod - 1)) | mm->connectedOutputs()) & 0x1fffeu);
        }

        void takeSample()
        {
            auto* mm = mod();
            if (mm == nullptr || mm->getSampleChangeCounter() == seen) return;
            seen = mm->getSampleChangeCounter();
            sample = mm->getLoadedSample (&rate);
            if (sample != nullptr && sample->getNumSamples() < 2) sample = nullptr;
            rate = juce::jmax (1.0, rate);
            columns.clear();
            peaks.clear();
            loudest = 1.0e-4f;
            if (sample == nullptr) return;
            static_assert (kBlock == longaudio::kPeakFrames);
            peaks = *longaudio::peaksOf (*sample);
            for (const auto& p : peaks) loudest = juce::jmax (loudest, -p.first, p.second);
        }

        void refresh()
        {
            auto* mm = mod();
            if (mm == nullptr) return;
            const juce::ScopedValueSetter<bool> svs (syncing, true);
            const int s = mm->selected();
            const bool there = mm->exists (s);
            for (auto& u : knobs)
            {
                if (! u->slider.isMouseButtonDown()) u->slider.setValue (mm->knob (s, u->knob), juce::dontSendNotification);
                u->slider.updateText();
                u->slider.setEnabled (there);
                u->slider.setAlpha (there ? 1.0f : 0.4f);
            }
            for (auto& u : choices)
            {
                u->box.setSelectedId (juce::roundToInt (mm->knob (s, u->knob)) + 1, juce::dontSendNotification);
                u->box.setEnabled (there && (u->knob != kPlay || (! mm->repeats (s) && mm->playWay (s) != PingPong)));    // (the switches go before Play)
            }
            repeatButton.setToggleState (there && mm->repeats (s), juce::dontSendNotification);
            pingButton.setToggleState (there && mm->playWay (s) == PingPong, juce::dontSendNotification);
            for (auto* b : { &repeatButton, &pingButton }) b->setEnabled (there);
            const bool busy = mm->isRecording();
            recButton.setToggleState (busy, juce::dontSendNotification);
            loadButton.setEnabled (! busy);
            for (auto* b : { &cutButton, &autoButton }) b->setEnabled (sample != nullptr && ! busy);
            for (auto* b : { &sliceButton, &sendButton }) b->setEnabled (there && sample != nullptr && ! busy);
        }

        void timerCallback() override
        {
            auto* mm = mod();
            if (mm == nullptr) return;
            mm->freeRetired();
            if (mm->recordingNews.isNotEmpty()) { say (mm->recordingNews); mm->recordingNews = {}; }
            if (const bool now = mm->isRecording(); now || now != wasRecording)
            {
                if (now != wasRecording) { wasRecording = now; refresh(); repaint(); }
                repaint (waveArea);
            }
            const bool newSample = mm->getSampleChangeCounter() != seen;
            if (newSample) takeSample();
            // a knob moved from elsewhere (a mutation, an undo, a patch), another slice, a cable in or out of a socket
            double sum = mm->selected();
            for (int s = 0; s < kSlices; ++s)
                for (int k = 0; k < kKnobs; ++k) sum += (double) mm->knob (s, k) * (1.0 + 0.37 * k + 0.0137 * s);
            sum += mm->getParameter ("keys") * 11.0 + mm->getParameter ("base") * 0.71;
            bool lively = false;
            for (int s = 0; s < kSlices; ++s) lively = lively || mm->playhead (s) >= 0.0f || mm->level (s) > 1.0e-3f;
            if (newSample || sum != shownSum) { shownSum = sum; refresh(); repaint(); }
            else if (lively || wasLively) { repaint (waveArea); repaint (padsArea); }
            wasLively = lively;
            if (const auto now = socketsNow(); now != shownSockets)
            {
                const bool first = shownSockets == 0xffffffffu;
                shownSockets = now;
                if (! first && paramsChangedByContent) paramsChangedByContent();
                repaint();
            }
        }

        //=== the view ==========================================================
        void setView (MultipartSamplerModule& mm, double start, double length)
        {
            const double least = sample != nullptr ? juce::jmin (1.0, 200.0 / sample->getNumSamples()) : 1.0;
            mm.viewLength = juce::jlimit (least, 1.0, length);
            mm.viewStart = juce::jlimit (0.0, 1.0 - mm.viewLength, start);
            repaint();
        }
        void zoomAround (double at, double factor)
        {
            if (auto* mm = mod())
            {
                const double where = (at - mm->viewStart) / mm->viewLength;
                const double least = sample != nullptr ? juce::jmin (1.0, 200.0 / sample->getNumSamples()) : 1.0;
                const double length = juce::jlimit (least, 1.0, mm->viewLength * factor);
                setView (*mm, at - where * length, length);
            }
        }
        void zoom (double factor)
        {
            auto* mm = mod();
            if (mm == nullptr) return;
            double middle = mm->viewStart + mm->viewLength * 0.5;
            if (factor < 1.0 && mm->exists (mm->selected())) middle = 0.5 * (mm->startOf (mm->selected()) + mm->endOf (mm->selected()));
            setView (*mm, middle - mm->viewLength * factor * 0.5, mm->viewLength * factor);
        }

        //=== the menus =========================================================
        // (a function of its own: Visual Studio does not take `this` in a capture like this one inside another lambda)
        void loadSound()
        {
            if (auto* mm = mod())
                mm->chooseSample ([safe = juce::Component::SafePointer<MultipartPanel> (this)] { if (safe != nullptr) safe->slicesChanged(); });
        }

        void autoMenu()
        {
            juce::PopupMenu m, equal;
            m.addSectionHeader ("Cut what is in view");
            m.addItem (1, "At its hits - only the strong ones");
            m.addItem (2, "At its hits");
            m.addItem (3, "At its hits - the soft ones too");
            for (int n : { 2, 3, 4, 6, 8, 12, 16 }) m.addItem (100 + n, "Into " + juce::String (n) + " equal parts");
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&autoButton), [safe = juce::Component::SafePointer<MultipartPanel> (this)] (int r)
            {
                auto* mm = safe != nullptr ? safe->mod() : nullptr;
                if (mm == nullptr || r <= 0) return;
                const double a = mm->viewStart, b = mm->viewStart + mm->viewLength;
                const int made = r > 100 ? mm->sliceEqually (r - 100, a, b) : mm->sliceAtHits (r == 1 ? 0.25f : r == 2 ? 0.5f : 0.8f, a, b);
                safe->message = made > 0 ? juce::String (made) + (made == 1 ? " slice" : " slices") + (r < 100 && made == kSlices ? " (the first 16 hits)" : "")
                                         : juce::String (r > 100 ? "Too short for that many slices" : "No hits found here");
                if (made > 0) safe->slicesChanged(); else safe->repaint();
            });
        }

        void sliceMenu()
        {
            auto* mm = mod();
            if (mm == nullptr) return;
            const int s = mm->selected();
            juce::PopupMenu m, to;
            m.addSectionHeader ("Slice " + juce::String (s + 1));
            m.addItem (1, "Surprise me: a few effects by chance");
            m.addItem (2, "Its settings back to where they start");
            m.addItem (3, "Copy its settings to every slice", mm->numSlices() > 1);
            for (int o = 0; o < kSlices; ++o) if (o != s && mm->exists (o)) to.addItem (100 + o, "Slice " + juce::String (o + 1));
            m.addSubMenu ("Copy its settings to", to, to.getNumItems() > 0);
            m.addItem (4, "The same stretch once more, as a new slice", mm->numSlices() < kSlices);
            m.addSeparator();
            m.addItem (5, "Delete this slice");
            m.addItem (6, "Delete every slice");
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&sliceButton), [safe = juce::Component::SafePointer<MultipartPanel> (this), s] (int r)
            {
                auto* p = safe != nullptr ? safe->mod() : nullptr;
                if (p == nullptr || r <= 0 || ! p->exists (s)) return;
                if (r == 1) { p->scatterEffects (s); if (! p->repeats (s) || p->playhead (s) < 0.0f) { p->triggerFromUi (s, 0.9f); p->releaseFromUi(); } }
                if (r == 2) p->resetSettings (s);
                if (r == 3) for (int o = 0; o < kSlices; ++o) if (o != s && p->exists (o)) p->copySettings (s, o);
                if (r >= 100) p->copySettings (s, r - 100);
                if (r == 4) if (const int made = p->addSlice (p->startOf (s), p->endOf (s)); made >= 0) { p->copySettings (s, made); p->select (made); }
                if (r == 5) p->deleteSlice (s);
                if (r == 6) p->clearSlices();
                safe->slicesChanged();
            });
        }

        void sendMenu()
        {
            auto* mm = mod();
            if (mm == nullptr) return;
            const int s = mm->selected();
            const auto here = mm->sendTargets();
            const auto newModules = MultipartSamplerModule::newTargets (false), newPlugins = MultipartSamplerModule::newTargets (true);
            juce::PopupMenu m, modules, plugs;
            m.addSectionHeader ("Slice " + juce::String (s + 1) + " to");
            for (size_t i = 0; i < here.size(); ++i) m.addItem (1000 + (int) i, here[i].label);
            if (here.empty()) m.addItem (-1, "(no card in this patch takes a sound yet)", false);
            m.addSeparator();
            for (size_t i = 0; i < newModules.size(); ++i) modules.addItem (3000 + (int) i, newModules[i].label);
            for (size_t i = 0; i < newPlugins.size(); ++i) plugs.addItem (4000 + (int) i, newPlugins[i].label);
            const bool mayAdd = requestPatchEdit != nullptr;
            m.addSubMenu ("A new module", modules, mayAdd);
            m.addSubMenu ("A new plugin", plugs, mayAdd && plugs.getNumItems() > 0);
            m.addSeparator();
            m.addItem (1, "A file (FLAC) ...");
            m.addSeparator();
            m.addItem (2, "With its pitch and effects", true, ! mm->sendDry);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&sendButton),
                             [safe = juce::Component::SafePointer<MultipartPanel> (this), s, here, newModules, newPlugins] (int r)
            {
                auto* p = safe != nullptr ? safe->mod() : nullptr;
                if (p == nullptr || r <= 0 || ! p->exists (s)) return;
                if (r == 2) { p->sendDry = ! p->sendDry; safe->sendMenu(); return; }
                if (r == 1) { p->saveSlice (s); return; }
                double rate = 48000.0;
                auto audio = p->renderSlice (s, p->sendDry, rate);
                if (audio == nullptr || audio->getNumSamples() < 2) { safe->say ("There is no sound in this slice"); return; }
                const auto name = p->sliceName (s);
                auto tell = [] (const juce::String& problem)
                {
                    if (problem.isNotEmpty())
                        juce::NativeMessageBox::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Multipart Sampler", "The slice could not be sent: " + problem + ".");
                };
                std::function<void (AquanodeModularAudioProcessor&, int)> edit;
                if (r >= 4000 && r - 4000 < (int) newPlugins.size())
                    edit = [what = newPlugins[(size_t) (r - 4000)], audio, rate, name, tell] (AquanodeModularAudioProcessor& patch, int self)
                        { juce::String problem; MultipartSamplerModule::sendToNew (patch, self, what, audio, rate, name, problem); tell (problem); };
                else if (r >= 3000 && r - 3000 < (int) newModules.size())
                    edit = [what = newModules[(size_t) (r - 3000)], audio, rate, name, tell] (AquanodeModularAudioProcessor& patch, int self)
                        { juce::String problem; MultipartSamplerModule::sendToNew (patch, self, what, audio, rate, name, problem); tell (problem); };
                else if (r >= 1000 && r - 1000 < (int) here.size())
                    edit = [to = here[(size_t) (r - 1000)], audio, rate, name, tell] (AquanodeModularAudioProcessor& patch, int)
                        { tell (MultipartSamplerModule::sendTo (patch, to.moduleId, to.place, audio, rate, name)); };
                // (the patch area is drawn anew afterwards, so every card shows the sound it was given)
                if (edit != nullptr && safe->requestPatchEdit != nullptr) safe->requestPatchEdit (std::move (edit));
            });
        }

        juce::WeakReference<SynthModule> module;
        juce::TextButton loadButton { "LOAD" }, cutButton { "CUT" }, autoButton { "AUTO" }, sliceButton { "SLICE" }, sendButton { "SEND TO" },
                         outButton { "-" }, inButton { "+" }, recButton { "REC" }, repeatButton { "AUTO REPEAT" }, pingButton { "PING-PONG" };
        std::vector<std::unique_ptr<KnobUi>> knobs;
        std::vector<std::unique_ptr<ChoiceUi>> choices;
        juce::Rectangle<int> waveArea, overArea, padsArea, titleRow, switchArea, hintArea;
        juce::Component* listening { nullptr };

        std::shared_ptr<const juce::AudioBuffer<float>> sample;
        double rate { 48000.0 };
        std::vector<std::pair<float, float>> peaks, columns;
        std::vector<float> takePeaks;                        // the recording's, as it grows
        float takeLoudest { 0.0f };
        double columnsFrom { -1.0 }, columnsPer { 0.0 };
        float loudest { 1.0f };
        int seen { -1 };
        double shownSum { -1.0e30 };
        juce::uint32 shownSockets { 0xffffffffu };
        bool syncing { false }, wasLively { false }, wasRecording { false };

        Drag drag { Drag::None };
        int linked { -1 };
        bool drawing { false };
        double drawFrom { 0.0 }, drawTo { 0.0 }, grab { 0.0 };
        juce::String message;
    };
}

int MultipartSamplerModule::extraContentHeight() const
{
    return kToolsH + kWaveH + kOverH + kPadsH + kTitleH + kSwitchesH + kChoicesH + 26 + 4 * kRowH + 2;
}

std::unique_ptr<juce::Component> MultipartSamplerModule::createExtraContentComponent()
{
    return std::make_unique<MultipartPanel> (*this);
}
} // namespace aquanode::multipart

using aquanode::multipart::MultipartSamplerModule;
AQUANODE_REGISTER_MODULE (MultipartSamplerModule, MultipartSamplerModule::makeDescriptor)