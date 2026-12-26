// Aquanode Modular - Additive Wavetable (7.5.0): the engine and the card (see the header)
#include "AdditiveWavetableModule.h"
#include "../../Utilities/MIDI/RollScales.h"

using namespace aquanode;
using namespace aquanode::addwt;

namespace
{
    constexpr int kUpdate = 32;                 // the levels and angles, every 32 samples
    constexpr int kPad = kMaxPartials + 8;      // (the packed bank, padded to whole SIMD steps)
    constexpr double kTwoPi = 6.283185307179586;

    // Lock To: the scales, then chords (a chord's notes in any octave), as the Additive module's
    struct LockChord { const char* name; int size; int steps[7]; };
    const LockChord kChords[] = {
        { "Major",   3, { 0, 4, 7 } },          { "Minor",   3, { 0, 3, 7 } },
        { "5",       2, { 0, 7 } },             { "Sus2",    3, { 0, 2, 7 } },
        { "Sus4",    3, { 0, 5, 7 } },          { "6",       4, { 0, 4, 7, 9 } },
        { "m6",      4, { 0, 3, 7, 9 } },       { "6/9",     5, { 0, 2, 4, 7, 9 } },
        { "Maj7",    4, { 0, 4, 7, 11 } },      { "7",       4, { 0, 4, 7, 10 } },
        { "m7",      4, { 0, 3, 7, 10 } },      { "m7b5",    4, { 0, 3, 6, 10 } },
        { "Dim7",    4, { 0, 3, 6, 9 } },       { "Aug",     3, { 0, 4, 8 } },
        { "add9",    4, { 0, 2, 4, 7 } },       { "m9",      5, { 0, 2, 3, 7, 10 } },
        { "Maj9",    5, { 0, 2, 4, 7, 11 } },   { "11",      6, { 0, 2, 4, 5, 7, 10 } },
        { "Quartal", 4, { 0, 3, 5, 10 } },      { "Octaves", 1, { 0 } }
    };
    constexpr int kNumChords = (int) (sizeof (kChords) / sizeof (kChords[0]));

    juce::StringArray lockChoices()
    {
        auto c = rollscale::typeChoices();
        for (const auto& ch : kChords)
            c.add (juce::String ("Chord ") + ch.name);
        return c;
    }

    double snapToScale (int type, double root, double pitch)
    {
        const int* steps = nullptr;
        int size = 0;
        if (rollscale::isOn (type))
        {
            const auto& sc = rollscale::scales()[(size_t) (type - 1)];
            steps = sc.steps;
            size = sc.size;
        }
        else if (type >= rollscale::numTypes() && type < rollscale::numTypes() + kNumChords)
        {
            const auto& ch = kChords[type - rollscale::numTypes()];
            steps = ch.steps;
            size = ch.size;
        }
        else
            return pitch;
        const double rel = pitch - (double) root;
        const double octave = std::floor (rel / 12.0);
        const double pc = rel - octave * 12.0;
        double best = 0.0, bestD = 1.0e9;
        for (int k = 0; k <= size; ++k)
        {
            const double step = k < size ? (double) steps[k] : 12.0;
            const double d = std::abs (pc - step);
            if (d < bestD - 1.0e-9) { bestD = d; best = step; }
        }
        return (double) root + octave * 12.0 + best;
    }

    // a partial's own drift speed, 0.6 .. 1.4 of Drift Rate (fixed by its number)
    inline float driftSpeed (int i)
    {
        juce::uint32 h = (juce::uint32) i * 2654435761u;
        h ^= h >> 15;
        return 0.6f + 0.8f * (float) (h & 0xFFFF) / 65535.0f;
    }

    // above full scale only, a soft knee (an all-in-step flat spectrum can peak far above it)
    inline float guard (float x)
    {
        const float ax = std::abs (x);
        return ax <= 1.0f ? x : std::copysign (1.0f + std::tanh (ax - 1.0f), x);
    }
}

//==============================================================================
struct AdditiveWavetableModule::Voice
{
    // the packed bank: only the partials that sound (or are fading out), in partial order
    alignas (32) float pc[kPad], ps[kPad], pcr[kPad], psr[kPad], pa[kPad], pda[kPad], pgl[kPad], pgr[kPad];
    int pidx[kPad];
    // every partial's rotator, level and drift between the updates
    float fc[kMaxPartials], fs[kMaxPartials], famp[kMaxPartials], driftPh[kMaxPartials], tiltGain[kMaxPartials];
    int np { 0 }, npPad { 0 }, untilUpdate { 0 }, prevTop { 0 }, snapTick { 0 };
    bool fresh { true }, stereo { false };
    double age { 0.0 }, lfoPhase { 0.0 };   // (7.5.0) seconds since the note began; the Position LFO's phase
    juce::uint32 lfoCycle { 0 };             // (its cycles so far: Random Steps' next step)
    float lastTilt { 1.0e9f }, vel { 1.0f };
};

AdditiveWavetableModule::AdditiveWavetableModule()
{
    for (int v = 0; v < kMaxVoices; ++v)
        voices.push_back (std::make_unique<Voice>());
    for (auto& x : snapHz) x.store (0.0f);
    for (auto& x : snapAmp) x.store (0.0f);

    // a new card: the basic shapes in A (Position at the saw), and three more to assign
    generate (edit.t[0], false, 3, 1);
    edit.t[0].name = "Basic Shapes";
    generate (edit.t[1], false, 0, 11);
    generate (edit.t[2], false, 7, 12);
    generate (edit.t[3], false, 1, 13);
    edit.assign.fill (0);
    publish();
}

AdditiveWavetableModule::~AdditiveWavetableModule()
{
    delete pending.exchange (nullptr);
    delete trash.exchange (nullptr);
    delete active;
}

void AdditiveWavetableModule::prepare (double sr)
{
    SynthModule::prepare (sr);
    blockStart();
    reset();
}

void AdditiveWavetableModule::reset()
{
    pool.resetAll();
    glide.resetAll();
    gate.resetAll();
    for (int v = 0; v < kMaxVoices; ++v)
        restartVoice (v);
}

void AdditiveWavetableModule::blockStart()
{
    // the tables edited since: taken over here, the old ones handed back for deleting
    if (pending.load (std::memory_order_acquire) != nullptr && trash.load (std::memory_order_acquire) == nullptr)
        if (auto* p = pending.exchange (nullptr, std::memory_order_acq_rel))
        {
            trash.store (active, std::memory_order_release);
            active = p;
        }
}

void AdditiveWavetableModule::voiceReset (int v)
{
    pool.resetVoice (v);
    glide.resetVoice (v);
    gate.resetVoice (v);
    restartVoice (v);
}

void AdditiveWavetableModule::restartVoice (int v)
{
    auto& vo = *voices[(size_t) v];
    // the partials' starting phases: all at 0 (Sine), spread (the default: h squared times the golden
    // ratio, around the circle - a low peak for the loudness whatever the spectrum, a formant's narrow
    // hump or a flat band, where Newman's phases only suit the flat one) or at random for each note
    const int phaseMode = juce::jlimit (0, 2, (int) std::lround (getParameterBase (pPhase)));
    for (int i = 0; i < kMaxPartials; ++i)
    {
        double ph = 0.0;
        if (phaseMode == 1)
        {
            const double h2 = (double) (i + 1) * (double) (i + 1) * 0.6180339887498949;
            ph = kTwoPi * (h2 - std::floor (h2));
        }
        else if (phaseMode == 2) ph = kTwoPi * noteRandom.nextDouble();
        vo.fc[i] = (float) std::cos (ph);
        vo.fs[i] = (float) std::sin (ph);
        vo.famp[i] = 0.0f;
        vo.driftPh[i] = std::fmod ((float) i * 0.618034f, 1.0f);
    }
    vo.np = vo.npPad = 0;
    vo.prevTop = 0;
    vo.untilUpdate = 0;
    vo.fresh = true;
    vo.age = 0.0;
    vo.lfoPhase = 0.0;
    vo.lfoCycle = (juce::uint32) noteRandom.nextInt();
}

void AdditiveWavetableModule::voiceNoteOn (int v, int note, bool retrigger)
{
    pool.noteOn (v, voiceLimit());
    glide.noteOn (v, (float) note, isMonoVoice());
    gate.noteOn (v);
    if (! retrigger)
        restartVoice (v);
    else
    {
        // (struck again while still sounding: the partials keep their phases, but the Sweep, the LFO
        // and Fade begin again - a bell struck again rings anew)
        auto& vo = *voices[(size_t) v];
        vo.age = 0.0;
        vo.lfoPhase = 0.0;
    }
    displayVoice.store (v, std::memory_order_relaxed);
}

void AdditiveWavetableModule::voiceNoteOff (int v)
{
    pool.noteOff (v, voiceLimit());
    gate.noteOff (v);
}

void AdditiveWavetableModule::voiceVelocity (int v, float velocity01)
{
    gate.setVelocity (v, velocity01);
    voices[(size_t) v]->vel = juce::jlimit (0.0f, 1.0f, velocity01);
}

//==============================================================================
// every partial's level (its table's two frames around Position, in a straight line between
// them), its frequency (harmonic, or - in the Region, mangled - its own) and its pan; the
// sounding ones packed for the sample loop
void AdditiveWavetableModule::updateVoice (int v, double f0)
{
    auto& vo = *voices[(size_t) v];
    vo.untilUpdate = kUpdate;

    // the bank as it stands back into every partial's own place
    for (int j = 0; j < vo.np; ++j)
    {
        const int i = vo.pidx[j];
        vo.fc[i] = vo.pc[j];
        vo.fs[i] = vo.ps[j];
        vo.famp[i] = vo.pa[j];
    }
    const int prevTop = vo.prevTop;
    vo.np = 0;

    const TableSet* ts = active;
    const int n = partialCount ((int) param (pPartials));
    const double sr = sampleRate > 0.0 ? sampleRate : 48000.0, nyq = sr * 0.5;
    const bool skip = param (pNyquist) > 0.5f;

    // each table's two frames around its Position (B C D: offset from it)
    float pos = param (pPosition) * 0.01f + param (pVelPos) * 0.01f * vo.vel;
    // (7.5.0) Position moving by itself: the LFO (a sine, from each note's start) and the sweep (from 0 to
    // its amount over Sweep Time, a smooth curve, then held)
    {
        const float lfoDepth = param (pPosLfo) * 0.01f, envDepth = param (pPosEnv) * 0.01f;
        const double dt = (double) kUpdate / sr;
        if (lfoDepth != 0.0f)
        {
            const double ph = vo.lfoPhase;
            float lfo = 0.0f;
            switch ((int) std::lround (param (pPosLfoShape)))
            {
                case 1:  lfo = (float) (1.0 - 4.0 * std::abs (ph - 0.5)); break;                 // triangle (from the bottom)
                case 2:  lfo = (float) (2.0 * ph - 1.0); break;                                   // ramp up
                case 3:  lfo = (float) (1.0 - 2.0 * ph); break;                                   // ramp down
                case 4:  lfo = ph < 0.5 ? 1.0f : -1.0f; break;                                    // square
                case 5:                                                                            // random steps
                {
                    juce::uint32 h = vo.lfoCycle * 2654435761u;
                    h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
                    lfo = (float) (h & 0xFFFF) / 32767.5f - 1.0f;
                    break;
                }
                default: lfo = (float) std::sin (kTwoPi * ph); break;                             // sine
            }
            pos += 0.5f * lfoDepth * lfo;
            // the rate: Hz, or a note length at the tempo (Sync)
            const int sync = (int) std::lround (param (pPosLfoSync));
            const double hz = sync <= 0 ? (double) param (pPosLfoRate)
                                        : currentTempo() / 60.0 / seqDivisionBeats (sync - 1);
            vo.lfoPhase += hz * dt;
            if (vo.lfoPhase >= 1.0) { vo.lfoPhase -= std::floor (vo.lfoPhase); ++vo.lfoCycle; }
        }
        if (envDepth != 0.0f)
        {
            const double x = juce::jlimit (0.0, 1.0, vo.age / juce::jmax (0.01, (double) param (pPosEnvTime)));
            pos += envDepth * (float) (x * x * (3.0 - 2.0 * x));
        }
        vo.age += dt;
    }
    const float offs[kNumTables] = { 0.0f, param (pPosB) * 0.01f, param (pPosC) * 0.01f, param (pPosD) * 0.01f };
    const float* fa[kNumTables] {};
    const float* fb[kNumTables] {};
    float frac[kNumTables] {};
    if (ts != nullptr)
        for (int t = 0; t < kNumTables; ++t)
        {
            const auto& tb = ts->t[(size_t) t];
            const float x = juce::jlimit (0.0f, 1.0f, pos + offs[t]) * (float) (tb.frames - 1);
            const int i0 = juce::jlimit (0, tb.frames - 1, (int) x), i1 = juce::jmin (tb.frames - 1, i0 + 1);
            frac[t] = x - (float) i0;
            fa[t] = tb.frame (i0);
            fb[t] = tb.frame (i1);
        }

    const float tilt = param (pTilt);
    const bool useTilt = std::abs (tilt) > 0.01f;
    if (useTilt && std::abs (tilt - vo.lastTilt) > 0.005f)
    {
        vo.lastTilt = tilt;
        const float e = tilt / 6.0206f;   // (dB per octave as a power of the partial's number)
        for (int i = 0; i < kMaxPartials; ++i)
            vo.tiltGain[i] = std::pow ((float) (i + 1), e);
    }

    // the Region and its mangling
    const int lo = juce::jlimit (1, n, (int) std::lround (param (pRegionLo)));
    const int hi = juce::jlimit (lo, n, (int) std::lround (param (pRegionHi)));
    const float rgDb = param (pRegionGain);
    const float regionGain = rgDb <= -59.9f ? 0.0f : juce::Decibels::decibelsToGain (rgDb);
    // Fade: the note dying away by itself (its age counted where Position's sweep counts it)
    const float fadeDbps = param (pFade);
    const float fadeGain = fadeDbps > 0.0f ? (float) std::exp (-0.11512925 * (double) fadeDbps * juce::jmax (0.0, vo.age)) : 1.0f;
    const float oe = param (pRegionOddEven) * 0.01f;
    const float evenG = juce::jlimit (0.0f, 1.0f, oe * 2.0f), oddG = juce::jlimit (0.0f, 1.0f, (1.0f - oe) * 2.0f);
    const double stretch = param (pStretch) * 0.01;
    const double shift = param (pShift);
    const double spreadCents = param (pSpread) * 0.3;     // (up to 30 cents apart)
    const double driftCents = param (pDrift) * 0.5;       // (up to 50 cents)
    const float driftStep = param (pDriftRate) * (float) kUpdate / (float) sr;
    const int lockType = (int) std::lround (param (pLockScale));
    // (Root: C .. B, or the note played - a chord then built on each note, whatever key)
    const int lockRootIndex = (int) std::lround (param (pLockRoot));
    const double lockRoot = lockRootIndex >= 12 ? 69.0 + 12.0 * std::log2 (juce::jmax (1.0, f0) / 440.0) : (double) lockRootIndex;
    const double lockAmount = juce::jlimit (0.0, 1.0, (double) param (pLockAmount) * 0.01);
    const bool lockOn = lockType > 0 && lockAmount > 0.0;
    const bool mangle = stretch != 0.0 || shift != 0.0 || spreadCents > 0.0 || driftCents > 0.0 || lockOn;
    const bool regionTouched = mangle || regionGain != 1.0f || oe != 0.5f;

    const float width = juce::jlimit (0.0f, 1.0f, param (pWidth) * 0.01f);
    vo.stereo = width > 0.001f;

    const bool snapNow = v == displayVoice.load (std::memory_order_relaxed) && (++vo.snapTick & 3) == 0;

    // the harmonics' angles, one complex step after another (exact to double)
    const double w1 = kTwoPi * f0 / sr;
    const double c1 = std::cos (w1), s1 = std::sin (w1);
    double zr = 1.0, zi = 0.0;

    auto pack = [&vo] (int i, float target, float cr, float sr_, float width_, bool fresh)
    {
        const int j = vo.np++;
        vo.pidx[j] = i;
        const float c = vo.fc[i], s = vo.fs[i];
        const float k = 1.5f - 0.5f * (c * c + s * s);   // (back onto the unit circle)
        vo.pc[j] = c * k;
        vo.ps[j] = s * k;
        vo.pcr[j] = cr;
        vo.psr[j] = sr_;
        const float from = fresh ? target : vo.famp[i];
        vo.pa[j] = from;
        vo.pda[j] = (target - from) / (float) kUpdate;
        if (width_ > 0.001f)
        {
            const float pan = width_ * ((i & 1) ? 1.0f : -1.0f) * juce::jmin (1.0f, (float) i / 4.0f);
            const float th = (pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
            vo.pgl[j] = 1.41421356f * std::cos (th);
            vo.pgr[j] = 1.41421356f * std::sin (th);
        }
        else
            vo.pgl[j] = vo.pgr[j] = 1.0f;
    };

    for (int i = 0; i < n; ++i)
    {
        const int h = i + 1;
        { const double nr = zr * c1 - zi * s1; zi = zr * s1 + zi * c1; zr = nr; }

        float amp = 0.0f;
        double f = f0 * h;
        bool harmonic = true;
        if (ts != nullptr)
        {
            const int t = ts->assign[(size_t) i] & 3;
            amp = (fa[t][i] + (fb[t][i] - fa[t][i]) * frac[t]) * fadeGain;
        }
        if (amp > 0.0f)
        {
            if (useTilt) amp *= vo.tiltGain[i];
            if (regionTouched && h >= lo && h <= hi)
            {
                amp *= regionGain * ((h & 1) ? oddG : evenG);
                if (mangle && amp > 0.0f)
                {
                    const double ratio = stretch != 0.0 ? (double) lo * std::pow ((double) h / (double) lo, 1.0 + 0.6 * stretch) : (double) h;
                    f = f0 * ratio;
                    double cents = 0.0;
                    if (spreadCents > 0.0 && h > 1) cents += spreadCents * ((h & 1) ? 1.0 : -1.0);
                    if (driftCents > 0.0)
                    {
                        float& ph = vo.driftPh[i];
                        ph += driftStep * driftSpeed (i);
                        ph -= std::floor (ph);
                        cents += driftCents * (double) (4.0f * std::abs (ph - 0.5f) - 1.0f);
                    }
                    if (cents != 0.0) f *= std::exp2 (cents / 1200.0);
                    f += shift;
                    if (lockOn && f > 1.0)
                    {
                        const double pitch = 69.0 + 12.0 * std::log2 (f / 440.0);
                        f = 440.0 * std::exp2 ((pitch + (snapToScale (lockType, lockRoot, pitch) - pitch) * lockAmount - 69.0) / 12.0);
                    }
                    harmonic = false;
                }
            }
            // Nyquist Skip: what lies at or above half the sample rate is left out (off: it folds)
            if (skip ? (f >= nyq || f <= 0.0) : f == 0.0)
                amp = 0.0f;
        }
        if (snapNow)
        {
            snapHz[(size_t) i].store ((float) f, std::memory_order_relaxed);
            snapAmp[(size_t) i].store (amp, std::memory_order_relaxed);
        }
        if (amp <= 1.0e-6f && vo.famp[i] <= 1.0e-6f)
        {
            vo.famp[i] = 0.0f;
            continue;
        }
        if (harmonic)
            pack (i, amp, (float) zr, (float) zi, width, vo.fresh);
        else
        {
            const double w = kTwoPi * f / sr;
            pack (i, amp, (float) std::cos (w), (float) std::sin (w), width, vo.fresh);
        }
    }
    // partials above the count still ringing (Partials turned down): they fade out
    for (int i = n; i < prevTop; ++i)
        if (vo.famp[i] > 1.0e-6f)
        {
            const double w = kTwoPi * f0 * (i + 1) / sr;
            pack (i, 0.0f, (float) std::cos (w), (float) std::sin (w), width, false);
        }
        else
            vo.famp[i] = 0.0f;

    if (snapNow) snapCount.store (n, std::memory_order_relaxed);
    vo.prevTop = vo.np > 0 ? vo.pidx[vo.np - 1] + 1 : 0;
    vo.npPad = (vo.np + 7) & ~7;
    for (int j = vo.np; j < vo.npPad; ++j)
    {
        vo.pc[j] = 1.0f; vo.ps[j] = 0.0f; vo.pcr[j] = 1.0f; vo.psr[j] = 0.0f;
        vo.pa[j] = vo.pda[j] = vo.pgl[j] = vo.pgr[j] = 0.0f;
    }
    vo.fresh = false;
}

void AdditiveWavetableModule::processVoiceSample (int v, const StereoFrame* inputs, StereoFrame* outputs)
{
    const float voiceGain = pool.nextGain (v, sampleRate);
    if (pool.isSilent (v))
    {
        outputs[0][0] = outputs[0][1] = 0.0f;
        return;
    }

    auto& vo = *voices[(size_t) v];
    const double f0 = midiNoteToHz ((double) (glide.next (v, glideMillis(), isMonoVoice(), ! pool.isMuted (v), sampleRate)
                                              + pitchBendSemitones()));
    if (v == 0 || gate.isOn (v))
        lastNote.store ((float) (69.0 + 12.0 * std::log2 (juce::jmax (1.0, f0) / 440.0)), std::memory_order_relaxed);

    if (vo.untilUpdate <= 0)
        updateVoice (v, f0);
    --vo.untilUpdate;

    float sumL = 0.0f, sumR = 0.0f;
    const int n = vo.npPad;
    float* const pc = vo.pc;
    float* const ps = vo.ps;
    float* const pa = vo.pa;
    const float* const pcr = vo.pcr;
    const float* const psr = vo.psr;
    const float* const pda = vo.pda;
   #if JUCE_USE_SIMD
    using V = juce::dsp::SIMDRegister<float>;
    constexpr int w = (int) V::SIMDNumElements;
    V accL = V::expand (0.0f), accR = V::expand (0.0f);
    if (vo.stereo)
    {
        for (int j = 0; j < n; j += w)
        {
            const V c = V::fromRawArray (pc + j), s = V::fromRawArray (ps + j);
            const V cr = V::fromRawArray (pcr + j), sr = V::fromRawArray (psr + j);
            const V nc = c * cr - s * sr, ns = s * cr + c * sr;
            nc.copyToRawArray (pc + j);
            ns.copyToRawArray (ps + j);
            const V a = V::fromRawArray (pa + j);
            (a + V::fromRawArray (pda + j)).copyToRawArray (pa + j);
            const V sa = ns * a;
            accL += sa * V::fromRawArray (vo.pgl + j);
            accR += sa * V::fromRawArray (vo.pgr + j);
        }
        sumL = accL.sum();
        sumR = accR.sum();
    }
    else
    {
        for (int j = 0; j < n; j += w)
        {
            const V c = V::fromRawArray (pc + j), s = V::fromRawArray (ps + j);
            const V cr = V::fromRawArray (pcr + j), sr = V::fromRawArray (psr + j);
            const V nc = c * cr - s * sr, ns = s * cr + c * sr;
            nc.copyToRawArray (pc + j);
            ns.copyToRawArray (ps + j);
            const V a = V::fromRawArray (pa + j);
            (a + V::fromRawArray (pda + j)).copyToRawArray (pa + j);
            accL += ns * a;
        }
        sumL = sumR = accL.sum();
    }
   #else
    for (int j = 0; j < n; ++j)
    {
        const float c = pc[j] * pcr[j] - ps[j] * psr[j];
        const float s = ps[j] * pcr[j] + pc[j] * psr[j];
        pc[j] = c;
        ps[j] = s;
        const float sa = s * pa[j];
        pa[j] += pda[j];
        sumL += sa * vo.pgl[j];
        sumR += sa * vo.pgr[j];
    }
   #endif

    const float gain = gate.next (v, isInputConnected (0), inputs[0][0], sampleRate) * 0.5f * param (pVolume) * voiceGain;
    outputs[0][0] = guard (sumL * gain);
    outputs[0][1] = guard (sumR * gain);
}

//==============================================================================
// the editor's side (message thread)
void AdditiveWavetableModule::publish()
{
    dirty = false;
    delete trash.exchange (nullptr, std::memory_order_acq_rel);
    auto* copy = new TableSet (edit);
    delete pending.exchange (copy, std::memory_order_acq_rel);
    ++version;
}

void AdditiveWavetableModule::beginEdit()
{
    const juce::ScopedLock sl (editLock);
    undoSet = edit;
    hasUndo = true;
}

void AdditiveWavetableModule::setLevel (int table, int frame, int partial, float level)
{
    {
        const juce::ScopedLock sl (editLock);
        auto& t = edit.t[(size_t) juce::jlimit (0, kNumTables - 1, table)];
        t.frame (frame)[juce::jlimit (0, kMaxPartials - 1, partial)] = juce::jlimit (0.0f, 1.0f, level);
    }
    publishSoon();
    ++version;
}

void AdditiveWavetableModule::setAssign (int partialLo, int partialHi, int table)
{
    {
        const juce::ScopedLock sl (editLock);
        for (int i = juce::jmax (0, juce::jmin (partialLo, partialHi)); i <= juce::jmin (kMaxPartials - 1, juce::jmax (partialLo, partialHi)); ++i)
            edit.assign[(size_t) i] = (uint8_t) juce::jlimit (0, kNumTables - 1, table);
    }
    publishSoon();
    ++version;
}

void AdditiveWavetableModule::roll (int style)
{
    beginEdit();
    {
        const juce::ScopedLock sl (editLock);
        generate (edit.t[(size_t) editTable], styleSet == 1, style, (juce::uint32) juce::Random::getSystemRandom().nextInt (1 << 30));
        editFrame = juce::jlimit (0, edit.t[(size_t) editTable].frames - 1, editFrame);
    }
    publish();
}

void AdditiveWavetableModule::loadBuiltIn (int group, int index)
{
    Table t;
    if (! importBuiltIn (t, group, index, (juce::uint32) juce::Random::getSystemRandom().nextInt (1 << 30)))
        return;
    beginEdit();
    {
        const juce::ScopedLock sl (editLock);
        edit.t[(size_t) editTable] = std::move (t);
        editFrame = juce::jlimit (0, edit.t[(size_t) editTable].frames - 1, editFrame);
    }
    publish();
}

void AdditiveWavetableModule::loadTable (Table t)
{
    beginEdit();
    {
        const juce::ScopedLock sl (editLock);
        edit.t[(size_t) editTable] = std::move (t);
        editFrame = juce::jlimit (0, edit.t[(size_t) editTable].frames - 1, editFrame);
    }
    publish();
}

void AdditiveWavetableModule::applyTool (int tool)
{
    beginEdit();
    {
        const juce::ScopedLock sl (editLock);
        const int n = partialCount ((int) std::lround (getParameter ("partials")));
        const int lo = juce::jlimit (1, n, (int) std::lround (getParameter ("regionLo")));
        const int hi = juce::jlimit (lo, n, (int) std::lround (getParameter ("regionHi")));
        addwt::applyTool (edit.t[(size_t) editTable], tool, lo, hi, editFrame, (juce::uint32) juce::Random::getSystemRandom().nextInt (1 << 30));
        editFrame = juce::jlimit (0, edit.t[(size_t) editTable].frames - 1, editFrame);
    }
    publish();
}

void AdditiveWavetableModule::setFrames (int frames)
{
    beginEdit();
    {
        const juce::ScopedLock sl (editLock);
        resampleFrames (edit.t[(size_t) editTable], frames);
        editFrame = juce::jlimit (0, edit.t[(size_t) editTable].frames - 1, editFrame);
    }
    publish();
}

void AdditiveWavetableModule::copyTable (int from, int to)
{
    if (from == to) return;
    beginEdit();
    {
        const juce::ScopedLock sl (editLock);
        edit.t[(size_t) juce::jlimit (0, kNumTables - 1, to)] = edit.t[(size_t) juce::jlimit (0, kNumTables - 1, from)];
    }
    publish();
}

// the assignment, at once: 0 all on the table being edited, 1 odd / even (A / B), 2 the Region on the
// table being edited, 3 below / in / above the Region (A / B / C), 4 A B C D in turn, 5 octave bands
// (A B C D up the octaves)
void AdditiveWavetableModule::assignPreset (int preset)
{
    beginEdit();
    {
        const juce::ScopedLock sl (editLock);
        const int n = partialCount ((int) std::lround (getParameter ("partials")));
        const int lo = juce::jlimit (1, n, (int) std::lround (getParameter ("regionLo")));
        const int hi = juce::jlimit (lo, n, (int) std::lround (getParameter ("regionHi")));
        for (int i = 0; i < kMaxPartials; ++i)
        {
            const int h = i + 1;
            int t = edit.assign[(size_t) i];
            switch (preset)
            {
                case 0: t = editTable; break;
                case 1: t = (h & 1) ? 0 : 1; break;
                case 2: if (h >= lo && h <= hi) t = editTable; break;
                case 3: t = h < lo ? 0 : (h <= hi ? 1 : 2); break;
                case 4: t = i & 3; break;
                case 5: default: t = juce::jlimit (0, 3, (int) std::floor (std::log2 ((double) h) / 2.5)); break;
            }
            edit.assign[(size_t) i] = (uint8_t) t;
        }
    }
    publish();
}

void AdditiveWavetableModule::undo()
{
    if (! hasUndo) return;
    {
        const juce::ScopedLock sl (editLock);
        std::swap (edit, undoSet);
        editFrame = juce::jlimit (0, edit.t[(size_t) editTable].frames - 1, editFrame);
    }
    publish();
}

void AdditiveWavetableModule::uiButtonClicked (const juce::String& paramId)
{
    if (paramId == "roll")
        roll (-1);
}

juce::String AdditiveWavetableModule::saveCustomState() const
{
    const juce::ScopedLock sl (editLock);
    return encode (edit, editTable, styleSet);
}

void AdditiveWavetableModule::loadCustomState (const juce::String& state)
{
    TableSet s;
    int et = 0, ss = 0;
    if (! decode (state, s, et, ss))
        return;
    {
        const juce::ScopedLock sl (editLock);
        edit = std::move (s);
        editTable = et;
        styleSet = ss;
        editFrame = 0;
        hasUndo = false;
    }
    publish();
}

//==============================================================================
static ModuleDescriptor additiveWavetableDescriptor()
{
    ModuleDescriptor d;
    d.typeId = "osc.additivewt";
    d.displayName = "Additive Wavetable";
    d.description =
        "A wavetable made of sines: each frame is a level for every partial (12 to 1024 of them), and Position glides "
        "every partial's level from one frame to the next in a straight line - the spectrum morphs partial by partial. "
        "Presets (on the editor) set the tables and the knobs at once: growls, basses, inharmonic bells, leads, pads, keys, "
        "plucks, voices, chords. Four tables, A B C D: each partial plays from the table it is assigned to (Assign on the "
        "editor), B C D with their own Position offsets. The Region - a range of partials - takes the mangling: Gain (all "
        "the way down: deleted), Odd/Even, Stretch (- squeezes; up: bells), Shift, Spread, Drift and Lock To a scale or a "
        "chord (Root: a key, or the note played). Position Moves: an LFO (shapes, Sync to the tempo) and a Sweep from each "
        "note's start. Make the tables on the editor: New (a kind of sound - or the Bass set: growls, reeses, wobbles), "
        "Load (a synth's wavetables, a wavetable file, a sound resynthesized, or a file's shape as the spectrum), Draw, "
        "and the Tools. The ? on the editor names every part. Nyquist Skip leaves out what lies above half the sample "
        "rate (off: it folds back, gritty). Many partials on many voices is real work: Partials and Voices are the throttle.";
    d.section = ModuleSection::Oscillator;
    d.sidebarOrder = 17;
    d.searchKeywords = "additive wavetable partials harmonics spectral morph sines resynthesis growl bass dubstep reese wobble";
    d.sockets = {
        modIn    ("envIn",     "Env In"),
        midiIn   ("addMidiIn", "Add MIDI In"),
        audioOut ("audioOut",  "Audio Out")
    };
    d.params = {
        makeRotary ("volume",     "Volume",     0.0f, 1.0f, 0.8f, 0),
        makeCombo  ("partials",   "Partials",   { "12", "24", "48", "64", "128", "256", "512", "1024" }, 5, 0, 2).noMod(),
        makeRotary ("position",   "Position",   0.0f, 100.0f, 66.67f, 0, "%"),
        makeRotary ("voices",     "Voices",     1.0f, (float) kMaxVoices, 8.0f, 0, {}, false, 1.0f).noMod(),
        makeRotary ("glide",      "Glide",      0.0f, 1000.0f, 0.0f, 0, "ms").visibleWhen ("voices", 1.0f),

        makeRotary ("tilt",       "Tilt",       -12.0f, 12.0f, 0.0f, 1, "dB/oct"),
        makeRotary ("width",      "Width",      0.0f, 100.0f, 0.0f, 1, "%"),
        makeCombo  ("nyquist",    "Nyquist Skip", { "Off", "On" }, 1, 1, 2).noMod(),
        makeCombo  ("phase",      "Phases",     { "Sine", "Spread", "Random" }, 1, 1, 2).noMod(),
        makeRotary ("velPos",     "Vel > Pos",  -100.0f, 100.0f, 0.0f, 1, "%"),

        makeRotary ("posB",       "Pos B",      -100.0f, 100.0f, 0.0f, 2, "%"),
        makeRotary ("posC",       "Pos C",      -100.0f, 100.0f, 0.0f, 2, "%"),
        makeRotary ("posD",       "Pos D",      -100.0f, 100.0f, 0.0f, 2, "%"),

        makeRotary ("regionLo",   "Region From", 1.0f, (float) kMaxPartials, 1.0f, 3, {}, true, 1.0f),
        makeRotary ("regionHi",   "Region To",   1.0f, (float) kMaxPartials, (float) kMaxPartials, 3, {}, true, 1.0f),
        makeRotary ("regionGain", "Gain",        -60.0f, 24.0f, 0.0f, 3, "dB"),
        makeRotary ("regionOddEven", "Odd/Even", 0.0f, 100.0f, 50.0f, 3, "%"),

        makeRotary ("stretch",    "Stretch",    -100.0f, 100.0f, 0.0f, 4, "%"),
        makeRotary ("shift",      "Shift",      -1000.0f, 1000.0f, 0.0f, 4, "Hz"),
        makeRotary ("spread",     "Spread",     0.0f, 100.0f, 0.0f, 4, "%"),
        makeRotary ("drift",      "Drift",      0.0f, 100.0f, 0.0f, 4, "%"),
        makeRotary ("driftRate",  "Drift Rate", 0.02f, 8.0f, 0.5f, 4, "Hz", true),

        makeCombo  ("lockScale",  "Lock To",    lockChoices(), 0, 5, 2).noMod(),
        makeCombo  ("lockRoot",   "Root",       [] { auto c = rollscale::rootChoices(); c.add ("Note Played"); return c; }(), 0, 5, 2).noMod(),
        makeRotary ("lockAmount", "Amount",     0.0f, 100.0f, 100.0f, 5, "%", false, 1.0f),
        makeButton ("roll",       "Roll", 5, 2),
        makeOutputTrim (-2.0f),
        // (7.5.0) Position moving by itself
        makeRotary ("posLfo",     "Pos LFO",    -100.0f, 100.0f, 0.0f, 6, "%"),
        makeCombo  ("posLfoShape", "LFO Shape", { "Sine", "Triangle", "Ramp Up", "Ramp Down", "Square", "Random Steps" }, 0, 6, 2).noMod(),
        makeCombo  ("posLfoSync", "LFO Sync",   [] { juce::StringArray c { "Off (Hz)" }; c.addArray (seqDivisionChoices()); return c; }(), 0, 6, 2).noMod(),
        makeRotary ("posLfoRate", "LFO Rate",   0.02f, 20.0f, 0.5f, 6, "Hz", true).visibleWhen ("posLfoSync", 0.0f),
        makeRotary ("posEnv",     "Pos Sweep",  -100.0f, 100.0f, 0.0f, 6, "%"),
        makeRotary ("posEnvTime", "Sweep Time", 0.01f, 10.0f, 1.0f, 6, "s", true),
        makeRotary ("fade",       "Fade",       0.0f, 120.0f, 0.0f, 1, "dB/s")
    };
    d.rowSections = { { 2, "Tables" }, { 3, "Region" }, { 5, "Lock To" }, { 6, "Position Moves" } };
    d.extraSection = "Wavetable Editor";
    return d;
}

AQUANODE_REGISTER_MODULE (AdditiveWavetableModule, additiveWavetableDescriptor)
