// Aquanode Modular - Aqua Vibrio
#include "VibrioOscModule.h"

namespace aquavibrio
{

using namespace aquanode;

void VibrioOscModule::resolveIndices()
{
    pVolume = paramIndex ("volume");
    pRatio = paramIndex ("fmRatio");
    pMode = paramIndex ("mode");
    pWave = paramIndex ("wave");
    pShape = paramIndex ("shape");
    pPulseWidth = paramIndex ("pulseWidth");
    pUnison = paramIndex ("unison");
    pDetune = paramIndex ("detune");
    pSpread = paramIndex ("spread");
    pPanMode = paramIndex ("panMode");
    pDrift = paramIndex ("drift");
    pSync = paramIndex ("sync");
    pSyncRatio = paramIndex ("syncRatio");
    pFormant = paramIndex ("formant");
    pSyncOut = paramIndex ("syncOut");
    pInitPhase = paramIndex ("initPhase");
    pSyncEnv = paramIndex ("syncEnvAmount");
    indicesResolved = true;
}

void VibrioOscModule::voiceNoteOn (int voice, int note, bool retrigger)
{
    if (! indicesResolved)
        resolveIndices();

    pool.noteOn (voice, voiceLimit());
    glide.noteOn (voice, (float) note, isMonoVoice());
    gateOn[voice] = true;

    if (retrigger)
        return;

    if (instantGate)
        gateLvl[voice] = 1.0f;

    const float initPhase = param (pInitPhase);

    for (int u = 0; u < kMaxUnison; ++u)
    {
        phaseSeed = phaseSeed * 1664525u + 1013904223u;
        phase[voice][u] = initPhase > 0.0f ? (double) initPhase
                                           : (double) (phaseSeed >> 8) / 16777216.0;
        held[voice][u] = 0.0f;
    }

    syncPhase[voice] = 0.0;
}

void VibrioOscModule::voiceNoteOff (int voice)
{
    pool.noteOff (voice, voiceLimit());
    gateOn[voice] = false;
}

void VibrioOscModule::voiceReset (int voice)
{
    pool.resetVoice (voice);
    gateOn[voice] = false;
    gateLvl[voice] = 0.0f;
    syncPhase[voice] = 0.0;
    lastSyncHigh[voice] = false;

    for (int u = 0; u < kMaxUnison; ++u)
    {
        phase[voice][u] = 0.0;
        drift[voice][u] = 0.0f;
        driftCount[voice][u] = 0.0;
        held[voice][u] = 0.0f;
    }
}

float VibrioOscModule::naiveValue (float wave, double p, float shape, float pulseWidth,
                                   float formant, int mip, float waveGain, float pulseGain) const
{
    const double formantPhase = formant == 1.0f ? p : std::fmod (p * (double) formant, 1.0);
    const int w0 = juce::jlimit (0, VibrioWaveTable::kNumWaves - 1, (int) wave);
    const float wf = juce::jlimit (0.0f, 1.0f, wave - (float) w0);
    const auto* tbl = table.load (std::memory_order_relaxed);
    float wavePart = tbl->readMip (w0, formantPhase, mip);

    if (wf > 0.001f && w0 < VibrioWaveTable::kNumWaves - 1)
        wavePart += (tbl->readMip (w0 + 1, formantPhase, mip) - wavePart) * wf;

    wavePart *= waveGain;

    if (shape <= 0.0f)
        return wavePart;

    const float saw = (float) (1.0 - 2.0 * p);

    if (shape <= 0.5f)
        return wavePart + (saw - wavePart) * (shape * 2.0f);

    const float pulse = (p < 1.0 - (double) pulseWidth ? pulseWidth : pulseWidth - 1.0f) * pulseGain;
    return saw + (pulse - saw) * ((shape - 0.5f) * 2.0f);
}

float VibrioOscModule::renderPartial (float wave, double p, float shape, float pulseWidth,
                                     float formant, double frequency, int mip, float waveGain, float pulseGain)
{

    const double formantPhase = formant == 1.0f
                                  ? p
                                  : std::fmod (p * (double) formant, 1.0);

    const int w0 = juce::jlimit (0, VibrioWaveTable::kNumWaves - 1, (int) wave);
    const float wf = juce::jlimit (0.0f, 1.0f, wave - (float) w0);
    const auto* tbl = table.load (std::memory_order_relaxed);
    float wavePart = tbl->readMip (w0, formantPhase, mip);

    if (wf > 0.001f && w0 < VibrioWaveTable::kNumWaves - 1)
        wavePart += (tbl->readMip (w0 + 1, formantPhase, mip) - wavePart) * wf;

    wavePart *= waveGain;

    if (shape <= 0.0f)
        return wavePart;

    const auto blep = [] (double t, double dt)
    {
        if (t < dt)        { t /= dt;  return (float) (t + t - t * t - 1.0); }
        if (t > 1.0 - dt)  { t = (t - 1.0) / dt;  return (float) (t * t + t + t + 1.0); }
        return 0.0f;
    };

    const double dt = frequency / sampleRate;
    const float saw = blep (p, dt) - (float) (2.0 * p - 1.0);

    if (shape <= 0.5f)
        return wavePart + (saw - wavePart) * (shape * 2.0f);

    const double shifted = p + (double) pulseWidth >= 1.0
                             ? p + (double) pulseWidth - 1.0
                             : p + (double) pulseWidth;

    const float saw2 = blep (shifted, dt) - (float) (2.0 * shifted - 1.0);

    const float pulse = (saw - saw2) * 0.5f * pulseGain;

    return saw + (pulse - saw) * ((shape - 0.5f) * 2.0f);
}

float VibrioOscModule::renderBandLimited (int v, int u, double freq, bool reset, double sinceWrap,
                                          float wave, float shape, float pulseWidth, float formant,
                                          float waveGainNow, float pulseGainNow)
{
    const double inc = freq / sampleRate;
    const int mip = mips[v][u].get (std::abs (freq), [this] (double f) { return VibrioWaveTable::mipFor (f, sampleRate); });
    const auto value = [&] (double p) { return naiveValue (wave, p, shape, pulseWidth, formant, mip, waveGainNow, pulseGainNow); };

    const bool hasEdge = pulseWidth > 1.0e-6f && pulseWidth < 1.0f - 1.0e-6f;
    const float pulseW = shape <= 0.5f || ! hasEdge ? 0.0f : shape * 2.0f - 1.0f;
    const auto wrapStep = [&] { return value (0.0) - value (1.0 - 1.0e-9); };
    const float edgeStep = -pulseGainNow * pulseW;
    const double edge = 1.0 - (double) pulseWidth;

    float before = 0.0f, after = 0.0f;
    const auto step = [&] (float size, double tau)
    {
        tau = juce::jlimit (0.0, 1.0, tau);
        before += size * (float) (0.5 * tau * tau);
        after  -= size * (float) (0.5 * (1.0 - tau) * (1.0 - tau));
    };

    const auto run = [&] (double p0, double span, double endTau)
    {
        double p1 = p0 + inc * span;
        if (inc > 0.0)
        {
            if (pulseW > 0.0f)
                for (double e : { edge, edge + 1.0 })
                    if (p0 < e && p1 >= e)
                        step (edgeStep, endTau + (p1 - e) / inc);
            if (p1 >= 1.0)
            {
                step (wrapStep(), endTau + (p1 - 1.0) / inc);
                p1 -= std::floor (p1);
            }
        }
        else if (inc < 0.0)
        {
            if (pulseW > 0.0f)
                for (double e : { edge, edge - 1.0 })
                    if (p0 > e && p1 <= e)
                        step (-edgeStep, endTau + (p1 - e) / inc);
            if (p1 < 0.0)
            {
                step (-wrapStep(), endTau + p1 / inc);
                p1 -= std::floor (p1);
            }
        }
        return p1;
    };

    double p;
    if (reset && inc != 0.0)
    {

        const double atReset = run (phase[v][u], 1.0 - sinceWrap, sinceWrap);
        const double start = inc > 0.0 ? syncResetPhase : juce::jmin (1.0 - 1.0e-9, 1.0 - syncResetPhase);
        step (value (start) - value (atReset), sinceWrap);
        p = run (start, sinceWrap, 0.0);
    }
    else
    {
        p = run (phase[v][u], 1.0, 0.0);
    }
    phase[v][u] = p;

    const float out = held[v][u] + before;
    held[v][u] = value (p) + after;
    return out;
}

void VibrioOscModule::processVoiceSample (int v, const StereoFrame* inputs, StereoFrame* outputs)
{
    if (! indicesResolved)
        resolveIndices();

    zeroOutputs (outputs);

    const float voiceGain = pool.nextGain (v, sampleRate);

    if (pool.isSilent (v) && ! gateOn[v] && gateLvl[v] <= 0.0f)
        return;

    freqHz[v] = noteHz[v].get (glide.next (v, glideMillis(), isMonoVoice(),
                                                   ! pool.isMuted (v), sampleRate),
                               [] (float note) { return midiNoteToHz ((double) note); });

    const float fmIn = isInputConnected (0) ? inputs[0][0] : 0.0f;
    const float syncIn = isInputConnected (1) ? inputs[1][0] : 0.0f;
    const float envIn = isInputConnected (2) ? inputs[2][0] : 1.0f;

    const int mode = (int) param (pMode);
    const float wave = juce::jlimit (0.0f, (float) (VibrioWaveTable::kNumWaves - 1), param (pWave));
    const float shape = juce::jlimit (0.0f, 1.0f, param (pShape));
    const float pulseWidth = juce::jlimit (narrowestPulse, 1.0f - narrowestPulse, param (pPulseWidth));
    const float formant = juce::jmax (0.25f, param (pFormant));
    const bool syncEnabled = param (pSync) > 0.5f;

    const int unison = juce::jlimit (1, kMaxUnison, (int) param (pUnison));
    const float detuneCents = param (pDetune);
    const float spread = param (pSpread);
    const bool alternatePan = pPanMode >= 0 && param (pPanMode) > 0.5f;
    const float driftCents = param (pDrift);

    const double fmFreq = freqHz[v] * (double) param (pRatio) * (1.0 + (double) fmIn);
    const double baseFreq = throughZero ? juce::jlimit (-sampleRate * 0.49, sampleRate * 0.49, fmFreq)
                                        : juce::jlimit (0.05, sampleRate * 0.49, fmFreq);

    bool masterWrapped = false;
    double sinceWrap = 0.0;

    if (syncEnabled || param (pSyncOut) > 0.5f)
    {

        const double syncRatio = juce::jmax (0.05,
            (double) param (pSyncRatio) * (1.0 + (double) param (pSyncEnv) * (double) (isInputConnected (2) ? envIn : 0.0f)));

        const double masterInc = (bandLimitedSync ? freqHz[v] * (double) param (pRatio) : std::abs (baseFreq))
                                   * syncRatio / sampleRate;
        syncPhase[v] += masterInc;

        if (syncPhase[v] >= 1.0)
        {
            syncPhase[v] -= std::floor (syncPhase[v]);
            masterWrapped = true;
            sinceWrap = juce::jlimit (0.0, 1.0, syncPhase[v] / juce::jmax (1.0e-9, masterInc));
        }
    }

    const bool syncedFromInput = syncIn > 0.5f && ! lastSyncHigh[v];
    lastSyncHigh[v] = syncIn > 0.5f;

    float sumL = 0.0f, sumR = 0.0f;

    for (int u = 0; u < unison; ++u)
    {

        if ((driftCount[v][u] -= 1.0) <= 0.0)
        {
            drift[v][u] = rng.nextFloat() * 2.0f - 1.0f;
            driftCount[v][u] = sampleRate * (0.1 + rng.nextDouble() * 0.9);
        }

        const float unisonPos = unison > 1 ? 2.0f * (float) u / (float) (unison - 1) - 1.0f : 0.0f;
        const double cents = (double) (drift[v][u] * driftCents + unisonPos * detuneCents + partialCents[v][u]);
        const double freq = baseFreq * centsRatio[v][u].get (cents, [] (double c) { return std::pow (2.0, c / 1200.0); });

        if (bandLimitedSync && ! syncedFromInput)
        {
            const float value = renderBandLimited (v, u, freq, syncEnabled && masterWrapped, sinceWrap,
                                                   wave, mode == 1 ? 0.5f : shape, pulseWidth,
                                                   mode == 2 ? formant : 1.0f,
                                                   mode == 0 ? waveGain : 1.0f, mode == 0 ? pulseGain : 1.0f);
            const float pan = juce::jlimit (-1.0f, 1.0f, (alternatePan && unison > 1 ? ((u & 1) ? 1.0f : -1.0f) : unisonPos) * spread);
            const auto gains = panGains[v][u].get (pan, [] (float p)
            {
                return std::make_pair (std::sqrt (0.5f * (1.0f - p)), std::sqrt (0.5f * (1.0f + p)));
            });
            sumL += value * gains.first;
            sumR += value * gains.second;
            continue;
        }

        phase[v][u] += freq / sampleRate;

        if (phase[v][u] >= 1.0 || phase[v][u] < 0.0)
            phase[v][u] -= std::floor (phase[v][u]);

        if (syncEnabled && (masterWrapped || syncedFromInput))
            phase[v][u] = freq >= 0.0 ? syncResetPhase : juce::jmin (1.0 - 1.0e-9, 1.0 - syncResetPhase);

        const float sampleValue = renderPartial (wave, phase[v][u],
                                       mode == 1 ? 0.5f : shape,
                                       pulseWidth,
                                       mode == 2 ? formant : 1.0f,
                                       std::abs (freq),
                                       mips[v][u].get (std::abs (freq), [this] (double f) { return VibrioWaveTable::mipFor (f, sampleRate); }),
                                       mode == 0 ? waveGain : 1.0f,
                                       mode == 0 ? pulseGain : 1.0f);

        const float pan = juce::jlimit (-1.0f, 1.0f, (alternatePan && unison > 1 ? ((u & 1) ? 1.0f : -1.0f) : unisonPos) * spread);
        const auto gains = panGains[v][u].get (pan, [] (float p)
        {
            return std::make_pair (std::sqrt (0.5f * (1.0f - p)), std::sqrt (0.5f * (1.0f + p)));
        });
        sumL += sampleValue * gains.first;
        sumR += sampleValue * gains.second;
    }

    const float target = gateOn[v] ? 1.0f : 0.0f;
    const float step = (float) (1.0 / (sampleRate * 0.003));
    gateLvl[v] += juce::jlimit (-step, step, target - gateLvl[v]);

    static const auto norms = []
    {
        std::array<float, kMaxUnison + 1> n {};
        for (int k = 1; k <= kMaxUnison; ++k)
            n[(size_t) k] = 1.0f / std::sqrt ((float) k);
        return n;
    }();
    const float norm = norms[(size_t) unison];
    const float amp = voiceGain * gateLvl[v] * vel[v] * param (pVolume) * envIn * norm;

    outputs[0][0] = sumL * amp;
    outputs[0][1] = sumR * amp;

    if (param (pSyncOut) > 0.5f)
        outputs[0][1] = masterWrapped ? 1.0f : 0.0f;
}

static ModuleDescriptor vibrioOscDescriptor()
{
    ModuleDescriptor d;
    d.typeId = "osc.vibrio";
    d.displayName = "Vibrio Oscillator";
    d.description =
        "The hardware-style oscillator: a 64-waveform table with Shape morphing towards a saw and "
        "then a pulse, hard sync with its own sync frequency, a unison stack for Multi Saw, and a "
        "formant shift that moves the spectrum without moving the pitch. Mode picks which of the "
        "three oscillator models is running.";
    d.section = ModuleSection::Oscillator;
    d.sidebarOrder = 0;
    d.sockets = {
        modIn ("fmIn", "FM In"),
        modIn ("syncIn", "Sync In"),
        modIn ("envIn", "Env In"),
        audioOut ("audioOut", "Audio Out")
    };
    d.params = {
        makeRotary ("volume", "Volume", 0.0f, 1.0f, 0.8f, 0),
        makeRotary ("fmRatio", "FM Ratio", 0.001f, 100.0f, 1.0f, 0, {}, true),
        makeCombo  ("mode", "Mode", { "Classic", "Multi Saw", "Wavetable" }, 0, 0, 2),
        makeRotary ("wave", "Wave", 0.0f, 63.0f, 2.0f, 1, {}, false, 1.0f),
        makeRotary ("shape", "Shape", 0.0f, 1.0f, 0.5f, 1),
        makeRotary ("pulseWidth", "Pulse Width", 0.0f, 1.0f, 0.5f, 1),
        makeRotary ("formant", "Formant", 0.25f, 4.0f, 1.0f, 1, {}, true),
        makeRotary ("unison", "Unison", 1.0f, (float) VibrioOscModule::kMaxUnison, 1.0f, 2, {}, false, 1.0f),
        makeRotary ("detune", "Detune", 0.0f, 100.0f, 0.0f, 2, "ct"),
        makeRotary ("spread", "Spread", 0.0f, 1.0f, 0.5f, 2),
        makeCombo  ("panMode", "Unison Pan", { "Even", "Alternate" }, 0, 2, 2),
        makeRotary ("drift", "Drift", 0.0f, 50.0f, 3.0f, 2, "ct"),
        makeCombo  ("sync", "Sync", { "Off", "On" }, 0, 3, 2),
        makeRotary ("syncRatio", "Sync Freq", 0.02f, 32.0f, 1.0f, 3, {}, true),
        makeRotary ("syncEnvAmount", "Sync Env", -1.0f, 1.0f, 0.0f, 3),
        makeCombo  ("syncOut", "Sync Out", { "Off", "On" }, 0, 3, 2),
        makeRotary ("initPhase", "Init Phase", 0.0f, 1.0f, 0.0f, 3),
        makeRotary ("voices", "Voices", 1.0f, (float) kMaxVoices, (float) kMaxVoices, 4, {}, false, 1.0f).noMod(),
        makeRotary ("glide", "Glide", 0.0f, 1000.0f, 0.0f, 4, "ms").visibleWhen ("voices", 1.0f)
    };
    return d;
}

}

using VibrioOscModule = aquavibrio::VibrioOscModule;
AQUANODE_REGISTER_MODULE (VibrioOscModule, aquavibrio::vibrioOscDescriptor)
