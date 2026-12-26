// Aquanode Modular - Spectral Pitch Quantizer
#include "SpectralPitchQuantizerModule.h"
#include "../../../Platform/AndroidDocuments.h"

using namespace aquanode;

const int SpectralPitchQuantizerModule::kDefaultMap[12] = { 8, 10, 10, 10, 1, 1, 1, 3, 3, 3, 6, 6 };

const char* const SpectralPitchQuantizerModule::kScaleNames[kNumScales] = {
    "Custom", "Major", "Minor", "Penta Major", "Penta Minor", "Blues", "Dorian", "Phrygian", "Lydian",
    "Mixolydian", "Locrian", "Harmonic Minor", "Melodic Minor", "Whole Tone", "Hirajoshi", "Major Triad",
    "Minor Triad", "Chromatic" };

namespace
{

    constexpr int scaleMask (std::initializer_list<int> notes)
    {
        int m = 0;
        for (int n : notes) m |= 1 << n;
        return m;
    }
    const int kScaleMasks[SpectralPitchQuantizerModule::kNumScales] = {
        0,
        scaleMask ({ 0, 2, 4, 5, 7, 9, 11 }),
        scaleMask ({ 0, 2, 3, 5, 7, 8, 10 }),
        scaleMask ({ 0, 2, 4, 7, 9 }),
        scaleMask ({ 0, 3, 5, 7, 10 }),
        scaleMask ({ 0, 3, 5, 6, 7, 10 }),
        scaleMask ({ 0, 2, 3, 5, 7, 9, 10 }),
        scaleMask ({ 0, 1, 3, 5, 7, 8, 10 }),
        scaleMask ({ 0, 2, 4, 6, 7, 9, 11 }),
        scaleMask ({ 0, 2, 4, 5, 7, 9, 10 }),
        scaleMask ({ 0, 1, 3, 5, 6, 8, 10 }),
        scaleMask ({ 0, 2, 3, 5, 7, 8, 11 }),
        scaleMask ({ 0, 2, 3, 5, 7, 9, 11 }),
        scaleMask ({ 0, 2, 4, 6, 8, 10 }),
        scaleMask ({ 0, 2, 3, 7, 8 }),
        scaleMask ({ 0, 4, 7 }),
        scaleMask ({ 0, 3, 7 }),
        0xfff };
}

void SpectralPitchQuantizerModule::setParameter (const juce::String& id, float value)
{
    const bool wasStamping = stamping;
    SynthModule::setParameter (id, value);
    if (wasStamping)
        return;
    if (id == "root" || id == "scale")
        stampScale();
    else if (id.startsWith ("map") && std::lround (getParameter ("scale")) != 0)
    {

        int want[12];
        const int mask = kScaleMasks[juce::jlimit (0, kNumScales - 1, (int) std::lround (getParameter ("scale")))];
        const int root = juce::jlimit (0, 11, (int) std::lround (getParameter ("root")));
        bool same = true;
        for (int pc = 0; pc < 12; ++pc)
        {
            int best = pc, bestDist = 99;
            for (int d = 0; d < 12; ++d)
                if (mask & (1 << d))
                {
                    const int target = (root + d) % 12;
                    int dist = target - pc;
                    if (dist > 6) dist -= 12;
                    if (dist < -6) dist += 12;
                    if (std::abs (dist) < std::abs (bestDist) || (std::abs (dist) == std::abs (bestDist) && dist > bestDist))
                        { bestDist = dist; best = target; }
                }
            want[pc] = best;
            if (std::lround (getParameter ("map" + juce::String (pc))) != want[pc]) same = false;
        }
        if (! same)
            SynthModule::setParameter ("scale", 0.0f);
    }
}

void SpectralPitchQuantizerModule::stampScale()
{
    const int scale = juce::jlimit (0, kNumScales - 1, (int) std::lround (getParameter ("scale")));
    if (scale == 0)
        return;
    const int mask = kScaleMasks[scale];
    const int root = juce::jlimit (0, 11, (int) std::lround (getParameter ("root")));
    const juce::ScopedValueSetter<bool> svs (stamping, true);
    for (int pc = 0; pc < 12; ++pc)
    {

        int best = pc, bestDist = 99;
        for (int d = 0; d < 12; ++d)
            if (mask & (1 << d))
            {
                const int target = (root + d) % 12;
                int dist = target - pc;
                if (dist > 6) dist -= 12;
                if (dist < -6) dist += 12;
                if (std::abs (dist) < std::abs (bestDist) || (std::abs (dist) == std::abs (bestDist) && dist > bestDist))
                    { bestDist = dist; best = target; }
            }
        SynthModule::setParameter ("map" + juce::String (pc), (float) best);
    }
}

static const char* const kNoteNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

SpectralPitchQuantizerModule::SpectralPitchQuantizerModule()
{
    window.resize ((size_t) kN);
    for (int i = 0; i < kN; ++i)
        window[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) kN);

    double acc = 0.0;
    for (int j = 0; j < kHop; ++j)
        for (int i = j; i < kN; i += kHop)
            acc += (double) window[(size_t) i] * window[(size_t) i];
    olaGain = (float) ((double) kHop / acc);

    {
        constexpr int reachCells = (int) (3.0f * warpWidthOct * kGridPerOct);
        for (int d = -reachCells; d <= reachCells; ++d)
        {
            const float x = (float) d / (warpWidthOct * kGridPerOct);
            gridKernel[(size_t) (d + reachCells)] = std::exp (-0.5f * x * x);
        }
    }

    for (int c = 0; c < 2; ++c)
    {
        inRing[c].assign ((size_t) kN, 0.0f);
        dryRing[c].assign ((size_t) kN, 0.0f);
        outAcc[c].assign ((size_t) (2 * kN), 0.0f);
        outSpec[c].assign ((size_t) kBins, {});
        chPhase[c].assign ((size_t) kBins, 0.0f);
    }
    for (auto& s : spec)
        s.assign ((size_t) kBins, {});
    fftBuf.assign ((size_t) (2 * kN), 0.0f);
    midMag.assign ((size_t) kBins, 0.0f);
    midPhase.assign ((size_t) kBins, 0.0f);
    prevMidPhase.assign ((size_t) kBins, 0.0f);
    claimed.assign ((size_t) kBins, 0);
    lobeTaken.assign ((size_t) kBins, 0);
    movedSpec.assign ((size_t) kBins, {});
    movedPow.assign ((size_t) kBins, 0.0f);
}

void SpectralPitchQuantizerModule::prepare (double sr)
{
    SynthModule::prepare (sr);
    airLast = -1.0f;
    reset();
}

void SpectralPitchQuantizerModule::updateAir (float air)
{
    const double sr = sampleRate;
    auto biquad = [sr] (BQ& f, int type, double fc, double q, double gainDb)
    {
        fc = juce::jlimit (20.0, sr * 0.45, fc);
        const double w = juce::MathConstants<double>::twoPi * fc / sr, cw = std::cos (w), sw = std::sin (w);
        const double alpha = sw / (2.0 * q);
        double b0, b1, b2, a0, a1, a2;
        if (type == 0)
        {
            const double A = std::pow (10.0, gainDb / 40.0), sq = 2.0 * std::sqrt (A) * alpha;
            b0 = A * ((A + 1) + (A - 1) * cw + sq); b1 = -2 * A * ((A - 1) + (A + 1) * cw); b2 = A * ((A + 1) + (A - 1) * cw - sq);
            a0 = (A + 1) - (A - 1) * cw + sq;       a1 = 2 * ((A - 1) - (A + 1) * cw);      a2 = (A + 1) - (A - 1) * cw - sq;
        }
        else
        {
            b0 = (1 + cw) * 0.5; b1 = -(1 + cw); b2 = b0; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha;
        }
        f.b0 = (float) (b0 / a0); f.b1 = (float) (b1 / a0); f.b2 = (float) (b2 / a0);
        f.a1 = (float) (a1 / a0); f.a2 = (float) (a2 / a0);
    };
    for (int c = 0; c < 2; ++c)
    {
        biquad (airShelf[c], 0, 2500.0, 0.6, 18.0 * juce::jmin (1.0f, air * 1.4f));
        biquad (airBand[c], 1, 500.0, 0.707, 0.0);
        biquad (airTop[c], 1, 2500.0, 0.707, 0.0);
    }
    airLast = air;
}

void SpectralPitchQuantizerModule::reset()
{
    for (int c = 0; c < 2; ++c)
    {
        std::fill (inRing[c].begin(), inRing[c].end(), 0.0f);
        std::fill (dryRing[c].begin(), dryRing[c].end(), 0.0f);
        std::fill (outAcc[c].begin(), outAcc[c].end(), 0.0f);
        airShelf[c].z1 = airShelf[c].z2 = airBand[c].z1 = airBand[c].z2 = airTop[c].z1 = airTop[c].z2 = 0.0f;
        airEnv[c] = 0.0f;
    }
    std::fill (prevMidPhase.begin(), prevMidPhase.end(), 0.0f);
    numPrevPeaks = 0;
    polyHold = 0;
    noteShift.fill (0.0f);
    noteLastSeen.fill (-100);
    ringPos = 0;
    hopCount = 0;
    frameIndex = 0;
}

void SpectralPitchQuantizerModule::processSample (const StereoFrame* inputs, StereoFrame* outputs)
{
    const int outIdx = (int) (((frameIndex * kHop + hopCount) % (2 * kN)));

    const float mix = juce::jlimit (0.0f, 1.0f, param (pMix) * 0.01f);
    const float wetG = mix * juce::Decibels::decibelsToGain (param (pWetGain));
    const float air = juce::jlimit (0.0f, 1.0f, param (pAir) * 0.01f);
    if (std::abs (air - airLast) > 0.002f)
        updateAir (air);
    const float harmonics = juce::jmax (0.0f, air - 0.25f) / 0.75f * 2.5f;
    const float envA = 1.0f - std::exp (-1.0f / (0.01f * (float) sampleRate));
    for (int c = 0; c < 2; ++c)
    {

        float x = inputs[0][(size_t) c];
        if (air > 0.0f)
        {
            const float band = airBand[c].process (x);
            airEnv[c] += envA * (std::abs (band) - airEnv[c]);
            float y = airShelf[c].process (x);
            if (harmonics > 0.0f && airEnv[c] > 1.0e-6f)
            {

                const float e = airEnv[c] * 1.6f;
                const float shaped = std::tanh (8.0f * band / e) * e;
                y += harmonics * airTop[c].process (shaped - band);
            }
            x = y;
        }
        const float dry = dryRing[c][(size_t) ringPos];
        dryRing[c][(size_t) ringPos] = inputs[0][(size_t) c];
        inRing[c][(size_t) ringPos] = x;
        outputs[0][(size_t) c] = outAcc[c][(size_t) outIdx] * wetG + dry * (1.0f - mix);
        outAcc[c][(size_t) outIdx] = 0.0f;
    }
    ringPos = (ringPos + 1) % kN;

    if (++hopCount >= kHop)
    {
        hopCount = 0;
        processFrame();
        ++frameIndex;
    }
}

static inline std::complex<float> polarSigned (float r, float a) noexcept
{
    return { r * std::cos (a), r * std::sin (a) };
}

static inline float wrapPi (float x) noexcept
{
    return x - juce::MathConstants<float>::twoPi * std::round (x / juce::MathConstants<float>::twoPi);
}

void SpectralPitchQuantizerModule::processFrame()
{
    constexpr float twoPi = juce::MathConstants<float>::twoPi;
    const float sr = (float) sampleRate;

    for (int c = 0; c < 2; ++c)
    {
        for (int i = 0; i < kN; ++i)
            fftBuf[(size_t) i] = inRing[c][(size_t) ((ringPos + i) % kN)] * window[(size_t) i];
        std::fill (fftBuf.begin() + kN, fftBuf.end(), 0.0f);
        fft.performRealOnlyForwardTransform (fftBuf.data(), true);
        auto& s = spec[c + 1];
        for (int k = 0; k < kBins; ++k)
            s[(size_t) k] = { fftBuf[(size_t) (2 * k)], fftBuf[(size_t) (2 * k + 1)] };
    }
    float maxMag = 0.0f;
    for (int k = 0; k < kBins; ++k)
    {
        const auto m = 0.5f * (spec[1][(size_t) k] + spec[2][(size_t) k]);
        spec[0][(size_t) k] = m;
        midMag[(size_t) k] = std::abs (m);
        midPhase[(size_t) k] = std::arg (m);
        maxMag = juce::jmax (maxMag, midMag[(size_t) k]);
        for (int c = 0; c < 2; ++c)
            chPhase[c][(size_t) k] = std::arg (spec[c + 1][(size_t) k]);
    }

    const int engineChoice = juce::jlimit (0, 4, (int) std::lround (param (pEngine)));
    const bool engineB = engineChoice != 0;
    const bool bright = engineChoice >= 2;
    const int assigner = engineChoice == 0 ? 0 : (engineChoice <= 2 ? 1 : engineChoice - 1);
    if (assigner != engineNow)
    {

        engineNow = assigner;
        numPrevPeaks = 0;
        polyHold = 0;
        noteShift.fill (0.0f);
        noteLastSeen.fill (-100);
        numPrevNotes = 0;
        noteHold.fill (0);
        heardCount.store (0);
    }

    Controls ctl;

    ctl.tolSemis = 0.5f * std::pow (param (pTolerance) * 0.01f, 1.6f);
    ctl.keep = param (pIntonation) * 0.01f;
    const float clean = ctl.clean = param (pClean) * 0.01f;
    const float glide = param (pGlide) * 0.01f;

    ctl.warpKnob = param (pWarp) * 0.01f;
    ctl.noteMix = ctl.warpKnob <= 0.5f ? ctl.warpKnob : 1.0f - ctl.warpKnob;
    ctl.warpSmooth = ctl.warpKnob <= 0.5f ? 0.0f : std::pow ((ctl.warpKnob - 0.5f) * 2.0f, 2.0f);

    ctl.topFold = param (pTopFold) * 0.01f;

    for (int pc = 0; pc < 12; ++pc)
    {
        const int outPc = juce::jlimit (0, 11, (int) std::lround (param (pMap0 + pc)));
        ctl.offsets[pc] = engineB ? offsetForB (pc, outPc) : offsetFor (pc, outPc);
    }

    if (const int req = measureRequest.exchange (0, std::memory_order_relaxed); req != 0)
    {
        if (req == 1)
        {
            for (auto& m : measureSums) m = MeasureSum();
            measuredCount.store (0, std::memory_order_relaxed);
            measuring.store (true, std::memory_order_relaxed);
        }
        else if (measuring.load (std::memory_order_relaxed))
        {
            measuring.store (false, std::memory_order_relaxed);
            buildTable();
        }
    }

    const bool midiNotes = engineChoice == 3 && param (pNoteSource) > 0.5f;
    if (bright && ! midiNotes)
    {
        int held = 0;
        for (int n = 0; n < 128; ++n)
            if (heldNotes[(size_t) n] != 0)
                held |= 1 << (n % 12);

        ctl.snapMask = param (pSnap) > 0.5f ? (0xfff & ~held) : 0;
        if (held != 0)
            for (int pc = 0; pc < 12; ++pc)
                if ((held >> pc) & 1)
                    ctl.offsets[pc] = 0;
    }

    const float hopSec = (float) kHop / sr;
    ctl.devSlowA = 1.0f - std::exp (-hopSec / 0.25f);
    ctl.motionA = 1.0f - std::exp (-hopSec / 0.06f);
    const float glideTau = 0.4f * glide * glide;
    ctl.glideA = glideTau <= 1.0e-4f ? 1.0f : 1.0f - std::exp (-hopSec / glideTau);

    const float tonalFactor = engineB && clean > 0.5f ? 8.0f - 6.4f * (clean - 0.5f) * 2.0f : 8.0f;

    numPeaks = 0;
    const float floorMag = juce::jmax (1.0e-7f, maxMag * 3.0e-4f);
    const int minBin = juce::jmax (3, (int) std::ceil (25.0f * (float) kN / sr));
    const int maxBin = juce::jmin (kBins - 4, (int) (16000.0f * (float) kN / sr));
    auto binFreq = [&] (int k)
    {
        const float omega = twoPi * (float) k / (float) kN;
        const float dphi = wrapPi (midPhase[(size_t) k] - prevMidPhase[(size_t) k] - omega * (float) kHop);
        return (float) k + dphi * (float) kN / (twoPi * (float) kHop);
    };

    const int bassBin = 2 * (int) (300.0f * (float) kN / sr);
    for (int k = minBin; k <= maxBin && numPeaks < kMaxPeaks; ++k)
    {
        const float m = midMag[(size_t) k];
        if (m < floorMag || m <= midMag[(size_t) k - 1] || m < midMag[(size_t) k + 1])
            continue;

        const int a = juce::jmax (0, k - kMedianReach), b = juce::jmin (kBins - 1, k + kMedianReach);
        const int n = b - a + 1;
        std::copy (midMag.begin() + a, midMag.begin() + b + 1, medianScratch.begin());
        std::nth_element (medianScratch.begin(), medianScratch.begin() + n / 5, medianScratch.begin() + n);

        const float factor = engineB && k < bassBin ? juce::jmin (tonalFactor, 4.5f + 3.5f * juce::jmax (0.0f, (float) (k - bassBin / 2) / (float) (bassBin / 2)))
                                                    : tonalFactor;
        if (m < factor * medianScratch[(size_t) (n / 5)])
            continue;

        const float fk = juce::jlimit ((float) k - 0.75f, (float) k + 0.75f, binFreq (k));

        auto& p = peaks[(size_t) numPeaks++];
        p.bin = k;
        p.mag = m;
        p.freq = fk * twoPi / (float) kN;
    }

    constexpr int reach = 6;
    for (int i = 0; i < numPeaks; ++i)
    {
        auto& p = peaks[(size_t) i];
        int lo = p.bin, hi = p.bin;
        const int loLimit = i > 0 ? peaks[(size_t) i - 1].bin + 1 : 1;
        const int hiLimit = i + 1 < numPeaks ? peaks[(size_t) i + 1].bin - 1 : kBins - 2;
        while (lo - 1 >= loLimit && p.bin - (lo - 1) <= reach && midMag[(size_t) lo - 1] <= midMag[(size_t) lo]) --lo;
        while (hi + 1 <= hiLimit && (hi + 1) - p.bin <= reach && midMag[(size_t) hi + 1] <= midMag[(size_t) hi]) ++hi;
        p.lo = lo; p.hi = hi;
    }

    {
        int j = 0;
        for (int i = 0; i < numPeaks; ++i)
        {
            auto& p = peaks[(size_t) i];
            p.prev = -1;
            while (j + 1 < numPrevPeaks && std::abs (prevPeaks[(size_t) j + 1].bin - p.bin) <= std::abs (prevPeaks[(size_t) j].bin - p.bin))
                ++j;
            if (j < numPrevPeaks && std::abs (prevPeaks[(size_t) j].bin - p.bin) <= 2)
                p.prev = j;
        }
    }

    for (int i = 0; i < numPeaks; ++i)
        peakHz[(size_t) i] = peaks[(size_t) i].freq * sr / twoPi;
    if (engineChoice >= 3)
    {

        preparePeaksB (ctl);
        polyLobe = engineChoice == 3;
        if (engineChoice == 3 && measuring.load (std::memory_order_relaxed)) measureFrame();
        if (midiNotes) notesFromMidi (ctl);
        else if (engineChoice == 3) detectPoly (ctl);
        else detectKlapuri (ctl);
        finishNotes (ctl);
        assignNotes (ctl);
    }
    else if (engineB)
        assignShiftsB (ctl);
    else
        assignShiftsA (ctl);
    if (engineChoice < 3 && heardCount.load (std::memory_order_relaxed) != 0)
        heardCount.store (0, std::memory_order_relaxed);

    if (learnRequest.load (std::memory_order_relaxed) || learnFramesLeft > 0)
    {
        const auto hold = noteHold;
        const auto keptNotes = notes;
        const int keptCount = numNotes;
        learnFrame();
        noteHold = hold; notes = keptNotes; numNotes = keptCount;
    }

    {
        const float quietKnob = bright ? param (pQuiet) * 0.01f : 0.0f;
        if (quietKnob > 0.0005f && numPeaks > 0)
        {
            float loudest = 0.0f;
            for (int i = 0; i < numPeaks; ++i)
                loudest = juce::jmax (loudest, peaks[(size_t) i].mag);

            const float fall = std::pow (10.0f, -20.0f / 20.0f * (float) kHop / (float) sampleRate);
            quietRef = juce::jmax (loudest, quietRef * fall);

            const float thrDb = -63.0f + 48.0f * quietKnob;
            for (int i = 0; i < numPeaks; ++i)
            {
                auto& p = peaks[(size_t) i];
                const Peak* q = p.prev >= 0 ? &prevPeaks[(size_t) p.prev] : nullptr;
                const float rel = juce::Decibels::gainToDecibels (p.mag / juce::jmax (1.0e-20f, quietRef), -200.0f);

                const bool wasQuiet = q != nullptr && q->quiet;
                p.quiet = rel < thrDb + (wasQuiet ? 3.0f : -3.0f);
                if (p.quiet)
                {
                    p.shift = 0.0f;
                    p.shiftB = 0.0f;
                    p.mixB = 0.0f;
                    p.cur = 0.0f;
                }
            }
        }
        else
        {
            quietRef = 0.0f;
            for (int i = 0; i < numPeaks; ++i)
                peaks[(size_t) i].quiet = false;
        }
    }

    {
        const float flickerKnob = bright ? param (pFlicker) * 0.01f : 0.0f;
        if (flickerKnob > 0.0005f)
        {
            for (int i = 0; i < numPeaks; ++i)
            {
                auto& p = peaks[(size_t) i];
                const Peak* q = p.prev >= 0 ? &prevPeaks[(size_t) p.prev] : nullptr;
                p.flipped = q != nullptr && q->flipped;

                if (p.quiet || (engineB && p.absorber >= 0))
                {
                    p.flipped = false;
                    continue;
                }
                const float midi = 69.0f + 12.0f * (p.logf - std::log2 (440.0f));
                const float nearNote = std::round (midi);
                const float dev = std::abs (midi - nearNote);
                const float doubt = juce::jlimit (0.0f, 1.0f, (dev - 0.2f) / 0.3f);

                const float chance = flickerKnob * doubt * doubt * 0.35f;
                if (doubt <= 0.0f)
                    p.flipped = false;
                else if (flickerRandom.nextFloat() < chance)
                    p.flipped = ! p.flipped;
                if (! p.flipped)
                    continue;
                const int other = juce::jlimit (0, 127, (int) nearNote + (midi > nearNote ? 1 : -1));
                const float landing = (float) other + (float) ctl.offsets[other % 12];
                p.shift = landing - midi;
                p.shiftB = 0.0f;
                p.mixB = 0.0f;
            }
        }
        else
            for (int i = 0; i < numPeaks; ++i)
                peaks[(size_t) i].flipped = false;
    }

    {
        int delMask = 0;
        for (int pc = 0; pc < 12; ++pc)
            if (param (pDel0 + pc) > 0.5f) delMask |= 1 << pc;

        const float fizzle = juce::jlimit (0.0f, 1.0f, param (pFizzle) * 0.01f);
        const float lineDb = -40.0f + 20.0f * fizzle;
        for (int i = 0; i < numPeaks; ++i)
        {
            auto& p = peaks[(size_t) i];
            const int pc = (engineB && p.rootNote >= 0 ? p.rootNote : p.note) % 12;
            p.deleted = delMask != 0 && ((delMask >> pc) & 1) != 0;
            p.keep = 0.0f;
            if (p.deleted && fizzle > 0.0f)
            {
                const float relDb = 20.0f * std::log10 (juce::jmax (1.0e-9f, p.mag / juce::jmax (1.0e-9f, maxMag)));
                const float t = juce::jlimit (0.0f, 1.0f, (lineDb + 6.0f - relDb) / 12.0f);
                p.keep = t * t * (3.0f - 2.0f * t);
            }
        }
    }

    const float halfN = 0.5f * (float) kN;
    constexpr float piF = juce::MathConstants<float>::pi;
    const float binW = twoPi / (float) kN;
    const float residual = 1.0f - clean;
    const float regionShare = juce::jlimit (0.0f, 1.0f, (clean - 0.5f) * 2.0f);
    auto moves = [] (const Peak& p) { return ! p.deleted && (std::abs (p.shift) >= 0.002f || p.mixB > 0.0f); };

    const bool lobeMode = engineChoice == 3;

    const bool shapeOn = lobeMode && param (pShapeGain) > 0.5f;
    std::array<float, kTemplHarm> shapeLevel {};
    if (shapeOn)
    {
        const int H = juce::jlimit (1, kTemplHarm, tmplHarm);
        float top = 1.0e-9f;
        for (int h = 0; h < H; ++h) top = juce::jmax (top, tmpl[(size_t) h]);
        for (int h = 0; h < kTemplHarm; ++h)
            shapeLevel[(size_t) h] = juce::jmax (0.001f, tmpl[(size_t) juce::jmin (h, H - 1)] / top);
    }
    if (lobeMode)
        for (int i = 0; i < numPeaks; ++i)
        {
            auto& p = peaks[(size_t) i];
            const Peak* q = p.prev >= 0 ? &prevPeaks[(size_t) p.prev] : nullptr;
            {
                const float want = shapeOn && p.rootNote >= 0 && p.rootK > 0
                                 ? shapeLevel[(size_t) juce::jmin (p.rootK, kTemplHarm) - 1] : 1.0f;
                p.shapeGain = q != nullptr ? q->shapeGain + (want - q->shapeGain) * 0.35f : want;
            }
            p.lobe = moves (p);
            p.rot = p.rotB = 0.0f;
            p.lobeBins = p.lobeBinsB = 0;
            p.outFreq = p.outFreqB = p.freq;
            if (! p.lobe)
                continue;
            if (p.mixB > 0.0f)
            {

                p.outFreqB = p.freq * std::exp2 (p.shiftB / 12.0f);
                const float moveB = (p.outFreqB - p.freq) / binW;
                p.lobeBinsB = (int) std::lround (moveB);
                if (q != nullptr && q->lobe && q->mixB > 0.0f && q->rootNote2 == p.rootNote2)
                {
                    p.rotB = wrapPi (q->rotB + 0.5f * ((p.outFreqB - p.freq) + (q->outFreqB - q->freq)) * (float) kHop);
                    if (std::abs (moveB - (float) q->lobeBinsB) <= 0.8f)
                        p.lobeBinsB = q->lobeBinsB;
                }
            }
            p.outFreq = p.freq * std::exp2 (p.shift / 12.0f);
            const float moveBins = (p.outFreq - p.freq) / binW;
            p.lobeBins = (int) std::lround (moveBins);
            if (q != nullptr && q->lobe)
            {
                p.rot = wrapPi (q->rot + 0.5f * ((p.outFreq - p.freq) + (q->outFreq - q->freq)) * (float) kHop);

                if (std::abs (moveBins - (float) q->lobeBins) <= 0.8f)
                    p.lobeBins = q->lobeBins;
            }
        }

    for (int c = 0; c < 2; ++c)
    {
        auto& in = spec[c + 1];
        auto& out = outSpec[c];
        auto& ph = chPhase[c];

        std::fill (claimed.begin(), claimed.end(), (uint8_t) 0);
        for (int i = 0; i < numPeaks; ++i)
            if (moves (peaks[(size_t) i]))
                for (int k = peaks[(size_t) i].lo; k <= peaks[(size_t) i].hi; ++k)
                    claimed[(size_t) k] = 1;
        for (int k = 0; k < kBins; ++k)
            out[(size_t) k] = claimed[(size_t) k] ? std::complex<float>() : in[(size_t) k];

        for (int i = 0; i < numPeaks; ++i)
            if (peaks[(size_t) i].deleted)
                for (int k = peaks[(size_t) i].lo; k <= peaks[(size_t) i].hi; ++k)
                    out[(size_t) k] *= peaks[(size_t) i].keep;

        if (lobeMode)
            for (int i = 0; i < numPeaks; ++i)
            {
                const auto& p = peaks[(size_t) i];
                if (p.lobe || p.deleted || std::abs (p.shapeGain - 1.0f) < 1.0e-4f)
                    continue;
                for (int k = p.lo; k <= p.hi; ++k)
                    if (! claimed[(size_t) k])
                        out[(size_t) k] *= p.shapeGain;
            }

        if (lobeMode)
        {

            std::fill (lobeTaken.begin(), lobeTaken.end(), (uint8_t) 0);
            std::fill (movedSpec.begin(), movedSpec.end(), std::complex<float>());
            std::fill (movedPow.begin(), movedPow.end(), 0.0f);

            auto turnOf = [binW] (const Peak& p, float outFreq, int d, float rot, float weight)
            {
                const float off = juce::jlimit (-1.0f, 1.0f, (outFreq - p.freq) / binW - (float) d), o2 = off * off;
                return std::polar (weight / (1.0f - 0.38f * o2 + 0.05f * o2 * o2), rot);
            };
            for (int i = 0; i < numPeaks; ++i)
            {
                const auto& p = peaks[(size_t) i];
                if (! p.lobe)
                    continue;
                const bool two = p.mixB > 0.0f;
                const auto turnA = turnOf (p, p.outFreq, p.lobeBins, p.rot, (two ? std::sqrt (1.0f - p.mixB) : 1.0f) * p.shapeGain);
                const auto turnB = two ? turnOf (p, p.outFreqB, p.lobeBinsB, p.rotB, std::sqrt (p.mixB) * p.shapeGain) : std::complex<float>();
                for (int k = p.lo; k <= p.hi; ++k)
                {
                    if (lobeTaken[(size_t) k])
                        continue;
                    lobeTaken[(size_t) k] = 1;
                    for (int part = 0; part < (two ? 2 : 1); ++part)
                    {
                        const int j = k + (part == 0 ? p.lobeBins : p.lobeBinsB);
                        if (j < 1 || j >= kBins - 1)
                            continue;
                        const auto v = in[(size_t) k] * (part == 0 ? turnA : turnB);
                        movedSpec[(size_t) j] += v;
                        movedPow[(size_t) j] += std::norm (v);
                    }
                }
            }
            for (int k = 0; k < kBins; ++k)
            {
                auto v = movedSpec[(size_t) k];
                const float pw = movedPow[(size_t) k];
                if (pw <= 0.0f)
                    continue;
                const float m2 = std::norm (v);
                if (m2 < pw && m2 > 1.0e-30f)
                    v *= std::sqrt (pw / m2);
                out[(size_t) k] += v;
            }
        }

        if (engineB && ! lobeMode)
        {
            int count = 0;
            for (int i = 0; i < numPeaks; ++i)
            {
                peakGain[(size_t) i] = 1.0f;
                const auto& p = peaks[(size_t) i];
                if (! moves (p))
                    continue;
                const float kIn = hannKernel (p.freq / binW - (float) p.bin);
                peakScale[(size_t) i] = kIn > 1.0e-6f ? std::abs (in[(size_t) p.bin]) / kIn : 0.0f;
                landing[(size_t) count++] = { p.freq * std::exp2 (p.shift / 12.0f) / binW, i };
            }
            std::sort (landing.begin(), landing.begin() + count,
                       [] (const std::pair<float, int>& x, const std::pair<float, int>& y) { return x.first < y.first; });
            for (int a = 0; a < count;)
            {
                int b = a + 1;
                while (b < count && landing[(size_t) b].first - landing[(size_t) (b - 1)].first < 0.34f)
                    ++b;
                if (b - a > 1)
                {
                    int lead = landing[(size_t) a].second;
                    float sum = 0.0f, power = 0.0f;
                    for (int j = a; j < b; ++j)
                    {
                        const int idx = landing[(size_t) j].second;
                        lead = juce::jmin (lead, idx);
                        sum += peakScale[(size_t) idx];
                        power += peakScale[(size_t) idx] * peakScale[(size_t) idx];
                        peakGain[(size_t) idx] = 0.0f;
                    }
                    const float level = std::pow (sum, 0.55f) * std::pow (power, 0.225f);
                    peakGain[(size_t) lead] = peakScale[(size_t) lead] > 1.0e-9f ? level / peakScale[(size_t) lead] : 1.0f;
                }
                a = b;
            }
        }

        for (int i = 0; i < numPeaks; ++i)
        {
            auto& p = peaks[(size_t) i];

            const float psiIn = wrapPi (ph[(size_t) p.bin] - (p.freq - binW * (float) p.bin) * halfN);

            if (! moves (p))
            {
                p.psi[c] = p.psiB[c] = psiIn;
                p.outFreq = p.outFreqB = p.freq;
                continue;
            }
            if (lobeMode)
            {
                p.psi[c] = p.psiB[c] = psiIn;
                continue;
            }

            const float fIn = p.freq / binW;
            const float kIn = hannKernel (fIn - (float) p.bin);
            const float scale = kIn > 1.0e-6f ? std::abs (in[(size_t) p.bin]) / kIn : 0.0f;
            const Peak* q = p.prev >= 0 ? &prevPeaks[(size_t) p.prev] : nullptr;

            for (int v = 0; v < 2; ++v)
            {
                const float weight = std::sqrt (v == 0 ? 1.0f - p.mixB : p.mixB);
                const float shift = v == 0 ? p.shift : p.shiftB;
                const float newFreq = p.freq * std::exp2 (shift / 12.0f);
                const int newBin = (int) std::lround (newFreq / binW);
                float& psiSlot = v == 0 ? p.psi[c] : p.psiB[c];
                (v == 0 ? p.outFreq : p.outFreqB) = newFreq;

                float psi = psiIn;
                if (q != nullptr)
                {
                    const bool hadIt = v == 0 || q->mixB > 0.0f;
                    if (hadIt)
                        psi = wrapPi ((v == 0 ? q->psi[c] : q->psiB[c])
                                      + 0.5f * ((v == 0 ? q->outFreq : q->outFreqB) + newFreq) * (float) kHop);
                }
                psiSlot = psi;

                if (weight < 1.0e-4f || newBin < 1 || newBin >= kBins - 1)
                    continue;

                const float fOut = newFreq / binW;
                float lobeGain = engineB ? peakGain[(size_t) i] : 1.0f;
                if (engineB && regionShare > 0.0f && lobeGain > 0.0f)
                {

                    float had = 0.0f, ideal = 0.0f;
                    for (int k = p.lo; k <= p.hi; ++k)
                    {
                        had += std::norm (in[(size_t) k]);
                        const float lobe = scale * hannKernel (fIn - (float) k);
                        ideal += lobe * lobe;
                    }
                    if (ideal > 1.0e-18f)
                        lobeGain *= 1.0f + regionShare * (juce::jlimit (1.0f, 4.0f, std::sqrt (had / ideal)) - 1.0f);
                }
                if (lobeGain > 0.0f)
                    for (int m = -kLobe; m <= kLobe; ++m)
                    {
                        const int j = newBin + m;
                        if (j < 1 || j >= kBins - 1)
                            continue;
                        const float dlt = fOut - (float) j;
                        out[(size_t) j] += polarSigned (weight * lobeGain * scale * hannKernel (dlt), psi + piF * dlt);
                    }

                if (residual > 0.001f)
                {
                    const float rot = (psi + piF * (fOut - (float) newBin)) - ph[(size_t) p.bin];
                    const auto turn = std::polar (weight * residual, rot);
                    const int d = newBin - p.bin;
                    for (int k = p.lo; k <= p.hi; ++k)
                    {
                        const int ok = k + d;
                        if (ok < 1 || ok >= kBins - 1)
                            continue;
                        const float dlt = fIn - (float) k;
                        const auto ideal = polarSigned (scale * hannKernel (dlt), psiIn + piF * dlt);
                        out[(size_t) ok] += (in[(size_t) k] - ideal) * turn;
                    }
                }
            }
        }

        for (int k = 0; k < kBins; ++k)
        {
            fftBuf[(size_t) (2 * k)] = out[(size_t) k].real();
            fftBuf[(size_t) (2 * k + 1)] = out[(size_t) k].imag();
        }
        for (int k = kBins; k < kN; ++k)
        {
            fftBuf[(size_t) (2 * k)] = 0.0f;
            fftBuf[(size_t) (2 * k + 1)] = 0.0f;
        }
        fft.performRealOnlyInverseTransform (fftBuf.data());

        const int64_t t = (frameIndex + 1) * kHop;
        for (int i = 0; i < kN; ++i)
        {
            const int idx = (int) ((t + i) % (2 * kN));
            outAcc[c][(size_t) idx] += fftBuf[(size_t) i] * window[(size_t) i] * olaGain;
        }
    }

    numPrevPeaks = numPeaks;
    std::copy (peaks.begin(), peaks.begin() + numPeaks, prevPeaks.begin());

    prevMidPhase = midPhase;
}

void SpectralPitchQuantizerModule::assignShiftsA (const Controls& c)
{
    constexpr float twoPi = juce::MathConstants<float>::twoPi;
    const float sr = (float) sampleRate;
    const int* offsets = c.offsets;
    const float tolSemis = c.tolSemis, keep = c.keep, glideA = c.glideA, devSlowA = c.devSlowA, motionA = c.motionA;
    const float noteMix = c.noteMix, warpSmooth = c.warpSmooth, topFold = c.topFold;

    for (int i = 0; i < numPeaks; ++i)
    {
        auto& p = peaks[(size_t) i];
        const float hz = juce::jmax (1.0f, p.freq * sr / twoPi);
        const float midi = 69.0f + 12.0f * std::log2 (hz / 440.0f);
        int note = juce::jlimit (0, 127, (int) std::lround (midi));

        if (p.prev >= 0)
        {
            const int was = prevPeaks[(size_t) p.prev].note;
            if (std::abs (midi - (float) was) < 0.7f)
                note = was;
        }
        const float dev = midi - (float) note;

        p.motion = 0.0f;
        if (p.prev >= 0)
        {
            const auto& q = prevPeaks[(size_t) p.prev];
            const float inst = std::abs (1200.0f * std::log2 (juce::jmax (1.0e-6f, p.freq) / juce::jmax (1.0e-6f, q.freq)));
            p.motion = q.motion + (juce::jmin (inst, 50.0f) - q.motion) * motionA;
        }

        p.devSlow = dev;
        if (p.prev >= 0 && prevPeaks[(size_t) p.prev].note == note)
        {
            const float was = prevPeaks[(size_t) p.prev].devSlow;
            p.devSlow = was + (dev - was) * devSlowA;
        }
        const float keptDev = std::abs (dev) < tolSemis
                                  ? dev
                                  : keep * p.devSlow + keep * keep * keep * keep * (dev - p.devSlow);

        const float target = c.targetFor (note % 12, keptDev, dev);

        if (frameIndex - noteLastSeen[(size_t) note] > 2)
            noteShift[(size_t) note] = glideA >= 1.0f ? target : 0.0f;
        noteShift[(size_t) note] += (target - noteShift[(size_t) note]) * glideA;
        noteLastSeen[(size_t) note] = frameIndex;

        p.note = note;
        p.shift = noteShift[(size_t) note];
        p.logf = std::log2 (hz);
    }

    {
        float strongest = 0.0f;
        for (int i = 0; i < numPeaks; ++i)
            strongest = juce::jmax (strongest, peaks[(size_t) i].mag);

        int funds[kMaxNotes];
        int numFunds = 0;
        const float maxFundRad = twoPi * 1000.0f / sr;
        for (int i = 0; i < numPeaks && numFunds < kMaxNotes; ++i)
        {
            const auto& p = peaks[(size_t) i];
            if (p.freq > maxFundRad)
                break;
            if (p.mag < 0.0316f * strongest)
                continue;
            bool overtone = false;
            for (int f = 0; f < numFunds && ! overtone; ++f)
            {
                const auto& q = peaks[(size_t) funds[f]];
                const float h = p.freq / q.freq;
                const float k = std::round (h);
                overtone = k >= 2.0f && k <= 40.0f && q.mag >= 0.1f * p.mag
                           && std::abs (1200.0f * std::log2 (h / k)) < 30.0f;
            }
            if (! overtone)
                funds[numFunds++] = i;
        }

        polyHold = numFunds >= 2 ? kPolyHoldFrames : juce::jmax (0, polyHold - 1);
        const bool poly = polyHold > 0;

        for (int i = 0; i < numPeaks; ++i)
        {
            auto& p = peaks[(size_t) i];
            int best = -1;
            float bestK = 1.0e9f;
            for (int f = 0; f < numFunds; ++f)
            {
                const auto& q = peaks[(size_t) funds[f]];
                if (funds[f] == i) { best = -1; break; }
                if (q.freq >= p.freq) continue;
                const float h = p.freq / q.freq;
                const float k = std::round (h);
                if (k < 2.0f || k > 80.0f || std::abs (1200.0f * std::log2 (h / k)) >= 35.0f)
                    continue;
                if (k < bestK || (k == bestK && best >= 0 && q.mag > peaks[(size_t) best].mag))
                {
                    bestK = k;
                    best = funds[f];
                }
            }
            const float noteShiftOf = best >= 0 ? peaks[(size_t) best].shift : p.shift;
            if (poly)
            {

                const float ownShift = p.shift;
                const bool far = best >= 0 && bestK > 24.0f;
                const bool ownLeads = far && topFold >= 0.5f;
                p.shift = ownLeads ? ownShift : noteShiftOf;
                p.shiftB = ownLeads ? noteShiftOf : ownShift;
                p.mixB = far && std::abs (noteShiftOf - ownShift) > 0.01f ? (ownLeads ? 1.0f - topFold : topFold) : 0.0f;
            }
            else
            {

                const float motion = best >= 0 ? peaks[(size_t) best].motion : p.motion;
                const float moving = juce::jlimit (0.0f, 1.0f, (motion - 0.7f) / 1.5f);

                const float upper = best >= 0 ? (1.0f - topFold) * juce::jlimit (0.0f, 1.0f, (bestK - 6.0f) / 10.0f) : 0.0f;
                const float far = best >= 0 && bestK > 24.0f ? 1.0f - topFold : 1.0f;
                const float mix = far * juce::jmax (moving, upper) * (0.35f + 0.65f * juce::jmin (1.0f, 2.0f * noteMix));
                p.shiftB = noteShiftOf;
                p.mixB = std::abs (noteShiftOf - p.shift) > 0.01f ? mix : 0.0f;
            }
        }
    }

    if (warpSmooth > 0.001f && numPeaks > 1)
    {
        std::fill (gridW.begin(), gridW.end(), 0.0f);
        std::fill (gridS.begin(), gridS.end(), 0.0f);
        for (int i = 0; i < numPeaks; ++i)
        {
            const auto& p = peaks[(size_t) i];
            const int g = juce::jlimit (0, kGrid - 1, (int) std::lround ((p.logf - kGridLowOct) * kGridPerOct));
            gridW[(size_t) g] += p.mag;
            gridS[(size_t) g] += p.mag * p.shift;
        }
        constexpr int reachCells = (int) (3.0f * warpWidthOct * kGridPerOct);
        for (int g = 0; g < kGrid; ++g)
        {
            float ws = 0.0f, acc = 0.0f;
            for (int d = -reachCells; d <= reachCells; ++d)
            {
                const int j = g + d;
                if (j < 0 || j >= kGrid || gridW[(size_t) j] <= 0.0f) continue;
                const float w = gridKernel[(size_t) (d + reachCells)];
                ws += w * gridW[(size_t) j];
                acc += w * gridS[(size_t) j];
            }
            gridSmooth[(size_t) g] = ws > 0.0f ? acc / ws : 0.0f;
        }
        for (int i = 0; i < numPeaks; ++i)
        {
            auto& p = peaks[(size_t) i];
            const float gf = juce::jlimit (0.0f, (float) (kGrid - 1), (p.logf - kGridLowOct) * kGridPerOct);
            const int g0 = juce::jmin (kGrid - 2, (int) gf);
            const float fr = gf - (float) g0;
            const float sm = gridSmooth[(size_t) g0] + fr * (gridSmooth[(size_t) g0 + 1] - gridSmooth[(size_t) g0]);
            p.shift += warpSmooth * (sm - p.shift);
        }
    }
}

void SpectralPitchQuantizerModule::preparePeaksB (const Controls& c)
{
    constexpr float twoPi = juce::MathConstants<float>::twoPi;
    const float sr = (float) sampleRate;
    const float binHz = sr / (float) kN;
    const float hzPerRad = sr / twoPi;

    const float open = juce::jlimit (0.0f, 1.0f, (c.clean - 0.5f) * 2.0f);
    const float roomScale = c.clean <= 0.5f ? 1.0f - 0.6f * c.clean : 0.7f * (1.0f - open);

    auto theirBin = [binHz] (float hz)
    {
        const float low = binHz, mid = 2.0f * binHz, high = 4.0f * binHz;
        const float a = 34.0f * binHz, b = 51.0f * binHz;
        const float c2 = 478.0f * binHz, d = 683.0f * binHz;
        if (hz <= a)  return low;
        if (hz < b)   return low + (mid - low) * (hz - a) / (b - a);
        if (hz <= c2) return mid;
        if (hz < d)   return mid + (high - mid) * (hz - c2) / (d - c2);
        return high;
    };

    for (int i = 0; i < numPeaks; ++i)
    {
        auto& p = peaks[(size_t) i];
        const Peak* q = p.prev >= 0 ? &prevPeaks[(size_t) p.prev] : nullptr;
        const float hz = juce::jmax (1.0f, p.freq * hzPerRad);
        const float midi = 69.0f + 12.0f * std::log2 (hz / 440.0f);
        int note = juce::jlimit (0, 127, (int) std::lround (midi));
        if (q != nullptr && std::abs (midi - (float) q->note) < 0.7f)
            note = q->note;
        const float dev = midi - (float) note;

        p.devSlow = dev;
        if (q != nullptr && q->note == note)
            p.devSlow = q->devSlow + (dev - q->devSlow) * c.devSlowA;
        const float keptDev = std::abs (dev) < c.tolSemis
                                  ? dev
                                  : c.keep * p.devSlow + c.keep * c.keep * c.keep * c.keep * (dev - p.devSlow);
        p.note = note;
        p.logf = std::log2 (hz);

        p.motion = 0.0f;
        if (q != nullptr)
        {
            const float inst = std::abs (1200.0f * std::log2 (juce::jmax (1.0e-6f, p.freq) / juce::jmax (1.0e-6f, q->freq)));
            p.motion = q->motion + (juce::jmin (inst, 200.0f) - q->motion) * c.motionA;
        }
        p.mixB = 0.0f;
        p.shiftB = 0.0f;
        p.own = c.targetFor (note % 12, keptDev, dev);
        p.age = q != nullptr ? juce::jmin (q->age + 1, 100000) : 0;
        p.absorber = -1;

        const bool was = q != nullptr && q->accepted;
        const float bin = theirBin (hz);
        const float room = 2.2f * bin * roomScale * (was ? 0.75f : 1.0f);
        const float lump = 0.8f * bin;
        bool clear = true;
        auto meet = [&] (int j)
        {
            const auto& n = peaks[(size_t) j];
            const float apart = std::abs (n.freq - p.freq) * hzPerRad;
            if (apart >= juce::jmax (room, lump))
                return false;
            if (apart < lump)
            {
                if (n.mag > p.mag && p.absorber < 0)
                    p.absorber = j;
            }
            else if (n.mag >= 0.1f * p.mag)
                clear = false;
            return true;
        };
        for (int j = i - 1; j >= 0 && meet (j); --j) {}
        for (int j = i + 1; j < numPeaks && meet (j); ++j) {}
        p.clear = clear && p.absorber < 0;
    }
}

void SpectralPitchQuantizerModule::assignShiftsB (const Controls& c)
{
    preparePeaksB (c);

    const float open = juce::jlimit (0.0f, 1.0f, (c.clean - 0.5f) * 2.0f);
    const int needAge = c.clean <= 0.5f ? 2 : (open < 0.5f ? 1 : 0);
    const int groupNote = (int) std::lround (58.0f - 35.0f * juce::jlimit (0.0f, 1.0f, c.warpKnob));
    const float unfolded = (1.0f - c.topFold) * (1.0f - c.topFold);
    const int foldFrom = c.topFold <= 0.001f ? 1000 : 2 + (int) std::lround (unfolded * 22.0f);
    constexpr int kMaxHarm = 24;

    int heads[48];
    int numHeads = 0;
    for (int i = 0; i < numPeaks; ++i)
    {
        auto& p = peaks[(size_t) i];
        const Peak* q = p.prev >= 0 ? &prevPeaks[(size_t) p.prev] : nullptr;
        const bool was = q != nullptr && q->accepted;
        p.rootNote = -1;
        p.rootK = 0;
        p.hold = 0;
        p.accepted = false;
        p.target = p.cur = p.shift = 0.0f;

        if (p.absorber >= 0 || ! (was || p.age >= needAge) || p.motion > (was ? 36.0f : 30.0f))
            continue;

        float target = p.own;
        int best = -1, bestK = 0;
        float bestScore = 0.0f;
        for (int h = 0; h < numHeads; ++h)
        {
            const auto& r = peaks[(size_t) heads[h]];
            const float ratio = p.freq / r.freq;
            const int k = (int) std::lround (ratio);
            if (k < 2 || k > kMaxHarm || k >= foldFrom)
                continue;
            if (std::abs (1200.0f * std::log2 (ratio / (float) k)) > juce::jmin (30.0f, 10.0f + 1.5f * (float) k))
                continue;
            float score = r.mag / (float) k;
            if (q != nullptr && q->rootNote == r.note && q->rootK == k)
                score *= 4.0f;
            if (score > bestScore) { bestScore = score; best = heads[h]; bestK = k; }
        }

        if (best >= 0)
        {

            target = peaks[(size_t) best].target;
            p.rootNote = peaks[(size_t) best].note;
            p.rootK = bestK;
            p.hold = 8;
        }
        else if (was && q->rootNote >= 0 && q->hold > 0)
        {

            target = q->target;
            p.rootNote = q->rootNote;
            p.rootK = q->rootK;
            p.hold = q->hold - 1;
        }
        else
        {
            if (! p.clear)
                continue;

            if (p.note >= groupNote && numHeads < 48)
            {
                bool harmonic = false;
                for (int j = i - 1; j >= 0 && ! harmonic; --j)
                {
                    const auto& n = peaks[(size_t) j];
                    const float ratio = p.freq / n.freq;
                    if (ratio > 16.5f)
                        break;
                    const float k = std::round (ratio);
                    harmonic = k >= 2.0f && n.mag >= 0.8f * p.mag
                               && std::abs (1200.0f * std::log2 (ratio / k)) < 20.0f;
                }
                if (! harmonic)
                    heads[numHeads++] = i;
            }
        }

        p.accepted = true;
        p.target = target;

        const float from = was ? q->cur : (c.glideA >= 1.0f ? target : 0.0f);
        p.cur = from + (target - from) * c.glideA;
        p.shift = p.cur;
    }

    for (int i = 0; i < numPeaks; ++i)
    {
        const auto& a = peaks[(size_t) i];
        if (a.absorber < 0)
            continue;
        auto& b = peaks[(size_t) a.absorber];
        if (b.accepted && std::abs (b.shift) >= 0.002f)
        {
            b.lo = juce::jmin (b.lo, a.lo);
            b.hi = juce::jmax (b.hi, a.hi);
        }
    }
}

namespace
{
    constexpr int kPolyLow = 28, kPolyHigh = 100;
    constexpr int kKlapHarm = 20;
    constexpr int kAssignHarm = 24;
    constexpr int kPolyAssignHarm = 48;
    inline float midiOf (float hz) { return 69.0f + 12.0f * std::log2 (juce::jmax (1.0f, hz) / 440.0f); }
    inline float hzOf (float midi) { return 440.0f * std::exp2 ((midi - 69.0f) / 12.0f); }

    inline float compress (float r) { return std::log1p (100.0f * r) * (1.0f / 4.6151205f); }
}

float SpectralPitchQuantizerModule::harmTolCents (int h, float warp) const
{

    const float base = h <= 12 ? 40.0f : 40.0f + 20.0f * (float) juce::jmin (20, h - 12) / 20.0f;
    return base * (1.0f + 2.0f * juce::jlimit (0.0f, 1.0f, warp));
}

int SpectralPitchQuantizerModule::nearestPeak (float hz, float tolCents) const
{
    if (numPeaks == 0 || hz <= 0.0f)
        return -1;
    const float binHz = (float) sampleRate / (float) kN;
    const float tolHz = juce::jmax (0.5f * binHz, hz * (std::exp2 (tolCents / 1200.0f) - 1.0f));
    int lo = 0, hi = numPeaks;
    while (lo < hi)
    {
        const int mid = (lo + hi) / 2;
        if (peakHz[(size_t) mid] < hz) lo = mid + 1; else hi = mid;
    }
    int best = -1;
    float bestD = tolHz;
    for (int j = juce::jmax (0, lo - 1); j <= juce::jmin (numPeaks - 1, lo); ++j)
    {
        const float d = std::abs (peakHz[(size_t) j] - hz);
        if (d <= bestD) { bestD = d; best = j; }
    }
    return best;
}

std::array<float, SpectralPitchQuantizerModule::kTemplHarm> SpectralPitchQuantizerModule::cycleWeightsFrom (const float* x, int n)
{

    std::array<float, kTemplHarm> w {};
    if (x == nullptr || n < 8)
        return w;
    double mean = 0.0;
    for (int i = 0; i < n; ++i) mean += x[i];
    mean /= n;
    float top = 0.0f;
    for (int h = 1; h <= kTemplHarm; ++h)
    {
        double re = 0.0, im = 0.0;
        const double step = juce::MathConstants<double>::twoPi * h / n;
        for (int i = 0; i < n; ++i)
        {
            const double v = x[i] - mean;
            re += v * std::cos (step * i);
            im -= v * std::sin (step * i);
        }
        w[(size_t) h - 1] = (float) std::sqrt (re * re + im * im);
        top = juce::jmax (top, w[(size_t) h - 1]);
    }
    for (auto& v : w) v = top > 0.0f ? v / top : 0.0f;
    return w;
}

void SpectralPitchQuantizerModule::setCycleWeights (const std::array<float, kTemplHarm>& w)
{
    for (int h = 0; h < kTemplHarm; ++h) cycleW[(size_t) h].store (w[(size_t) h]);
    weightsVersion.fetch_add (1);
}

int SpectralPitchQuantizerModule::templateHarmonics() const
{
    return juce::jlimit (1, kTemplHarm, (int) std::lround (getParameter ("harmonics")));
}

std::array<float, SpectralPitchQuantizerModule::kTemplHarm> SpectralPitchQuantizerModule::templateView() const
{

    std::array<float, kTemplHarm> a {};
    const int kind = juce::jlimit (0, 5, (int) std::lround (getParameter ("template")));
    const int H = templateHarmonics();
    juce::Random rnd ((juce::int64) juce::jmax (1, (int) std::lround (getParameter ("seed"))) * 7919);
    for (int h = 1; h <= kTemplHarm; ++h)
    {
        float v = 0.0f;
        switch (kind)
        {
            case tSaw:      v = 1.0f / (float) h; break;
            case tSquare:   v = (h & 1) ? 1.0f / (float) h : 0.0f; break;
            case tTriangle: v = (h & 1) ? 1.0f / (float) (h * h) : 0.0f; break;
            case tRandom:   v = (0.1f + 0.9f * rnd.nextFloat()) / std::sqrt ((float) h); break;
            case tCycle:    v = cycleW[(size_t) h - 1].load(); break;
            case tLearn:    v = learnedW[(size_t) h - 1].load(); break;
            default: break;
        }
        a[(size_t) h - 1] = h <= H ? v : 0.0f;
    }
    float top = 0.0f;
    for (float v : a) top = juce::jmax (top, v);
    if (top > 0.0f) for (auto& v : a) v /= top;
    return a;
}

void SpectralPitchQuantizerModule::updateTemplate()
{
    const int kind = juce::jlimit (0, 5, (int) std::lround (param (pTemplate)));
    const int H = juce::jlimit (1, kTemplHarm, (int) std::lround (param (pHarmonics)));
    const int seed = juce::jmax (1, (int) std::lround (param (pSeed)));
    const int ver = weightsVersion.load (std::memory_order_relaxed);
    if (kind == tmplKind && H == tmplHarm && seed == tmplSeed && ver == tmplVersion)
        return;
    tmplKind = kind; tmplHarm = H; tmplSeed = seed; tmplVersion = ver;

    juce::Random rnd ((juce::int64) seed * 7919);
    float sum = 0.0f;
    for (int h = 1; h <= kTemplHarm; ++h)
    {
        float v = 0.0f;
        switch (kind)
        {
            case tSaw:      v = 1.0f / (float) h; break;
            case tSquare:   v = (h & 1) ? 1.0f / (float) h : 0.0f; break;
            case tTriangle: v = (h & 1) ? 1.0f / (float) (h * h) : 0.0f; break;
            case tRandom:   v = (0.1f + 0.9f * rnd.nextFloat()) / std::sqrt ((float) h); break;
            case tCycle:    v = cycleW[(size_t) h - 1].load (std::memory_order_relaxed); break;
            case tLearn:    v = learnedW[(size_t) h - 1].load (std::memory_order_relaxed); break;
            default: break;
        }
        tmpl[(size_t) h - 1] = h <= H ? v : 0.0f;
        sum += tmpl[(size_t) h - 1];
    }
    if (sum <= 1.0e-9f)
        for (int h = 1; h <= kTemplHarm; ++h) { tmpl[(size_t) h - 1] = h <= H ? 1.0f / (float) h : 0.0f; sum += tmpl[(size_t) h - 1]; }
    for (auto& v : tmpl) v /= sum;
}

static float templateCloseness (int kind, const float* w, const float* o, float wsum, float osum, int H)
{
    float unexpected = 0.0f;
    for (int h = 0; h < H; ++h)
        if (w[h] <= 0.0f) unexpected += o[h] / osum;
    switch (kind)
    {
        case 0:
        {
            double dot = 0.0, tt = 0.0, xx = 0.0;
            for (int h = 0; h < H; ++h)
            {
                const double t = w[h] / wsum, x = o[h] / osum;
                dot += t * x; tt += t * t;
                xx += (t > 0.0 ? 1.0 : 0.5) * x * x;
            }
            const double cs = tt > 0.0 && xx > 0.0 ? dot / std::sqrt (tt * xx) : 0.0;
            return (float) (cs * cs);
        }
        case 1:
        {
            float dist = 0.0f;
            for (int h = 0; h < H; ++h)
            {
                const float t = w[h] / wsum, x = o[h] / osum;
                dist += t > 0.0f ? std::abs (x - t) : 0.5f * x;
            }
            return 1.0f - 0.5f * juce::jmin (2.0f, dist);
        }
        case 3:
        {
            const float expected = 1.0f - unexpected;
            if (expected <= 1.0e-6f) return 0.0f;
            int n = 0;
            float d = 0.0f;
            const float eps = 0.05f / (float) H;
            for (int h = 0; h < H; ++h)
            {
                if (w[h] <= 0.0f) continue;
                const float t = w[h] / wsum, x = o[h] / osum / expected;
                const float r = (x + eps) / (t + eps);
                d += juce::jmin (3.0f, r - std::log (r) - 1.0f);
                ++n;
            }
            return n > 0 ? std::exp (-d / (float) n) * (1.0f - 0.5f * unexpected) : 0.0f;
        }
        default:
        {
            const float norm = 1.0f - 0.5f * unexpected;
            float bc = 0.0f;
            for (int h = 0; h < H; ++h)
                if (w[h] > 0.0f)
                    bc += std::sqrt ((w[h] / wsum) * (o[h] / osum / norm));
            return juce::jlimit (0.0f, 1.0f, bc);
        }
    }
}

void SpectralPitchQuantizerModule::detectPoly (const Controls& c)
{
    numNotes = 0;
    const int matchKind = juce::jlimit (0, 3, (int) std::lround (param (pMatch)));
    updateTemplate();
    const int maxNotes = juce::jlimit (1, kMaxVoices, (int) std::lround (param (pMaxNotes)));
    float loud = 0.0f;
    for (int i = 0; i < numPeaks; ++i) loud = juce::jmax (loud, peaks[(size_t) i].mag);
    if (loud <= 1.0e-9f) return;
    double total = 0.0;
    for (int i = 0; i < numPeaks; ++i)
    {
        peakRes[(size_t) i] = peaks[(size_t) i].mag / loud;
        total += (double) peakRes[(size_t) i] * peakRes[(size_t) i];
    }
    const float nyq = juce::jmin (16000.0f, 0.45f * (float) sampleRate);
    std::array<int, kTemplHarm> match {};
    std::array<float, kTemplHarm> w {}, o {};

    constexpr int kCands = kPolyHigh - kPolyLow + 1;
    std::array<std::array<int16_t, kTemplHarm>, kCands> semiPeak {};
    for (int n = kPolyLow; n <= kPolyHigh; ++n)
    {
        const float F = hzOf ((float) n);
        for (int h = 1; h <= kTemplHarm; ++h)
            semiPeak[(size_t) (n - kPolyLow)][(size_t) h - 1] = (h <= tmplHarm && (float) h * F < nyq)
                ? (int16_t) nearestPeak ((float) h * F, harmTolCents (h, c.warpKnob)) : (int16_t) -1;
    }

    std::array<float, kCands> scoreOf {};

    const bool useTable = tableCount.load (std::memory_order_relaxed) > 0;
    if (useTable)
        for (int n = kPolyLow; n <= kPolyHigh; ++n) templateWeightsFor (n, candW[(size_t) n].data());
    const auto T = [&] (int n) -> const float* { return useTable ? candW[(size_t) n].data() : tmpl.data(); };

    std::array<float, kMaxPeaks> level0 {};
    for (int i = 0; i < numPeaks; ++i) level0[(size_t) i] = peakRes[(size_t) i];
    for (int iter = 0; iter < maxNotes; ++iter)
    {
        float bestScore = 0.0f;
        int bestNote = -1;
        scoreOf.fill (0.0f);
        for (int n = kPolyLow; n <= kPolyHigh; ++n)
        {
            const float F = hzOf ((float) n);

            bool skip = false;
            for (int q = 0; q < numNotes && ! skip; ++q)
            {
                if (notes[(size_t) q].note == n) { skip = true; break; }
                const float ratio = F / juce::jmax (1.0f, notes[(size_t) q].f0), k = std::round (ratio);
                if (k < 2.0f || k > 4.0f || std::abs (1200.0f * std::log2 (ratio / k)) > 30.0f) continue;
                float left = 0.0f, held = 0.0f;
                for (int h = 1; h <= juce::jmin (6, tmplHarm); ++h)
                {
                    const int j = semiPeak[(size_t) (n - kPolyLow)][(size_t) h - 1];
                    if (j < 0) continue;
                    left += T (n)[h - 1] * peakRes[(size_t) j];
                    held += T (n)[h - 1] * level0[(size_t) j];
                }
                skip = held <= 0.0f || left < (k == 3.0f ? 0.5f : 0.45f) * held;
            }
            if (skip) continue;

            float wsum = 0.0f;
            int H = 0;
            for (int h = 1; h <= tmplHarm && (float) h * F < nyq; ++h)
            {
                w[(size_t) h - 1] = T (n)[h - 1] * (h > 12 ? 0.5f : 1.0f);
                wsum += w[(size_t) h - 1];
                H = h;
            }
            if (H == 0 || wsum <= 0.0f) continue;
            float osum = 0.0f, explained = 0.0f;
            for (int h = 1; h <= H; ++h)
            {
                const int j = semiPeak[(size_t) (n - kPolyLow)][(size_t) h - 1];
                o[(size_t) h - 1] = j >= 0 ? compress (peakRes[(size_t) j]) : 0.0f;
                osum += o[(size_t) h - 1];
                explained += w[(size_t) h - 1] / wsum * o[(size_t) h - 1];
            }
            if (osum <= 1.0e-6f || o[0] + (H > 1 ? o[1] : 0.0f) <= 1.0e-6f) continue;

            float score = explained * templateCloseness (matchKind, w.data(), o.data(), wsum, osum, H);
            if (noteHold[(size_t) n] > 0) score *= 1.25f;
            scoreOf[(size_t) (n - kPolyLow)] = score;
            if (score > bestScore) { bestScore = score; bestNote = n; }
        }
        if (bestNote < 0 || bestScore < 0.03f)
            break;

        for (bool moved = true; moved;)
        {
            moved = false;
            const auto levelAt = [&] (int n, int h) {
                const int j = semiPeak[(size_t) (n - kPolyLow)][(size_t) h - 1];
                return j >= 0 ? compress (peakRes[(size_t) j]) : 0.0f; };
            float top = 0.0f;
            for (int h = 1; h <= 3 && h <= tmplHarm; ++h) top += levelAt (bestNote, h) / 3.0f;
            for (const int d : { 12, 19, 24 })
            {
                const int m = bestNote - d, r = d == 12 ? 2 : (d == 19 ? 3 : 4);
                if (m < kPolyLow || scoreOf[(size_t) (m - kPolyLow)] < 0.3f * bestScore) continue;
                const float fund = levelAt (m, 1);
                if (fund < 0.25f * levelAt (bestNote, 1)) continue;
                float own = 0.0f, ownW = 0.0f;
                for (int h = 1; h <= juce::jmin (tmplHarm, 4 * r); ++h)
                {
                    if (h % r == 0 || (float) h * hzOf ((float) m) >= nyq) continue;
                    own += T (m)[h - 1] * levelAt (m, h);
                    ownW += T (m)[h - 1];
                }
                if (ownW > 0.0f && own / ownW >= 0.5f * top)
                {
                    bestNote = m; bestScore = scoreOf[(size_t) (m - kPolyLow)]; moved = true;
                    break;
                }
            }
        }

        const float F = hzOf ((float) bestNote);
        Note nt;
        double fw = 0.0, fsum = 0.0, g = 0.0, gn = 0.0;
        int H = 0;
        for (int h = 1; h <= tmplHarm && (float) h * F < nyq; ++h)
        {
            H = h;
            const int j = semiPeak[(size_t) (bestNote - kPolyLow)][(size_t) h - 1];
            match[(size_t) h - 1] = j;
            if (j < 0) continue;
            const double r = peakRes[(size_t) j];
            if (T (bestNote)[h - 1] > 0.0f)
            {
                fw += r * peakHz[(size_t) j] / h; fsum += r;
                g += r * T (bestNote)[h - 1]; gn += (double) T (bestNote)[h - 1] * T (bestNote)[h - 1];
            }
        }
        nt.f0 = fsum > 0.0 ? (float) (fw / fsum) : F;
        nt.note = bestNote;
        nt.strength = bestScore;
        const double gain = gn > 0.0 ? g / gn : 0.0;
        for (int h = 1; h <= H; ++h)
        {
            const int j = match[(size_t) h - 1];
            if (j < 0) { nt.share[(size_t) h] = 0.0f; continue; }

            float pred = (float) (gain * T (bestNote)[h - 1]);
            float nb = peakRes[(size_t) j], cnt = 1.0f;
            if (h > 1 && match[(size_t) h - 2] >= 0) { nb += peakRes[(size_t) match[(size_t) h - 2]]; cnt += 1.0f; }
            if (h < H && match[(size_t) h] >= 0) { nb += peakRes[(size_t) match[(size_t) h]]; cnt += 1.0f; }

            float env = -1.0f;
            const int jl = h > 1 ? match[(size_t) h - 2] : -1, jh = h < H ? match[(size_t) h] : -1;
            if (jl >= 0 && jh >= 0) env = 0.5f * (level0[(size_t) jl] + level0[(size_t) jh]);
            else if (jl >= 0 || jh >= 0) env = 0.5f * level0[(size_t) (jl >= 0 ? jl : jh)];
            pred = juce::jmax (juce::jmin (pred, nb / cnt * 1.5f), env);
            pred = juce::jmin (pred, peakRes[(size_t) j]);
            nt.share[(size_t) h] = pred;
            peakRes[(size_t) j] = juce::jmax (0.0f, peakRes[(size_t) j] - pred);
        }

        {
            float f0w = nt.f0, prevLevel = -1.0f;
            int prevJ = H >= 1 ? match[(size_t) H - 1] : -1;
            if (prevJ >= 0) prevLevel = level0[(size_t) prevJ];
            for (int h = H + 1; h <= kPolyAssignHarm; ++h)
            {
                const float hz = (float) h * f0w;
                if (hz >= nyq) break;
                const int j = nearestPeak (hz, harmTolCents (h, c.warpKnob));
                if (j < 0 || j == prevJ) { prevLevel = -1.0f; continue; }
                if (std::abs (1200.0f * std::log2 (peakHz[(size_t) j] / hz)) < 12.0f)
                    f0w = juce::jlimit (nt.f0 * 0.995f, nt.f0 * 1.12f, peakHz[(size_t) j] / (float) h);
                const int jn = nearestPeak ((float) (h + 1) * f0w, harmTolCents (h + 1, c.warpKnob));
                const float up = jn >= 0 && jn != j ? level0[(size_t) jn] : -1.0f;
                const float env = prevLevel >= 0.0f && up >= 0.0f ? 0.5f * (prevLevel + up)
                                : 0.5f * juce::jmax (prevLevel, up);
                const float pred = juce::jmin (peakRes[(size_t) j], juce::jmax (0.0f, env));
                if (h <= 32) nt.share[(size_t) h] = pred;
                peakRes[(size_t) j] = juce::jmax (0.0f, peakRes[(size_t) j] - pred);
                prevJ = j; prevLevel = level0[(size_t) j];
            }
        }
        notes[(size_t) numNotes++] = nt;

        double left = 0.0;
        for (int i = 0; i < numPeaks; ++i) left += (double) peakRes[(size_t) i] * peakRes[(size_t) i];
        if (left < 0.125 * total)
            break;
    }

    for (auto& hcount : noteHold) if (hcount > 0) --hcount;
    for (int k = 0; k < numNotes; ++k) noteHold[(size_t) notes[(size_t) k].note] = 2;
}

int SpectralPitchQuantizerModule::profileFor (int note) const
{
    for (int d = 0; d <= 12; ++d)
        for (const int n : { note - d, note + d })
            if (n >= 0 && n < kTableNotes && table[(size_t) n].valid.load (std::memory_order_relaxed) > 0.5f)
                return n;
    return -1;
}

void SpectralPitchQuantizerModule::templateWeightsFor (int note, float* w) const
{
    const int pr = profileFor (note);
    float sum = 0.0f;
    for (int h = 1; h <= kTemplHarm; ++h)
    {
        w[h - 1] = pr >= 0 && h <= tmplHarm ? table[(size_t) pr].level[(size_t) h - 1].load (std::memory_order_relaxed) : 0.0f;
        sum += w[h - 1];
    }
    if (pr < 0 || sum <= 1.0e-9f)
    {
        std::copy (tmpl.begin(), tmpl.end(), w);
        return;
    }
    for (int h = 0; h < kTemplHarm; ++h) w[h] /= sum;
}

void SpectralPitchQuantizerModule::notesFromMidi (const Controls& c)
{
    numNotes = 0;
    updateTemplate();
    float loud = 0.0f;
    for (int i = 0; i < numPeaks; ++i) loud = juce::jmax (loud, peaks[(size_t) i].mag);
    if (loud <= 1.0e-9f) return;
    for (int i = 0; i < numPeaks; ++i) peakRes[(size_t) i] = peaks[(size_t) i].mag / loud;
    const float nyq = juce::jmin (16000.0f, 0.45f * (float) sampleRate);
    std::array<float, kTemplHarm> w {};
    std::array<int, kTemplHarm> match {};
    for (int n = 0; n < 128 && numNotes < kMaxVoices; ++n)
    {
        if ((heldNotes[(size_t) n] | keyNotes[(size_t) n]) == 0) continue;
        const int pr = profileFor (n);
        const float detune = pr >= 0 ? table[(size_t) pr].detune.load (std::memory_order_relaxed) : 0.0f;
        const float stretch = pr >= 0 ? table[(size_t) pr].stretch.load (std::memory_order_relaxed) : 0.0f;
        templateWeightsFor (n, w.data());
        const float F = hzOf ((float) n) * std::exp2 (detune / 1200.0f);
        int H = 0, early = 0;
        double fw = 0.0, fsum = 0.0, g = 0.0, gn = 0.0;
        for (int h = 1; h <= kTemplHarm; ++h)
        {
            const float st = std::sqrt (1.0f + stretch * (float) (h * h));
            const float hz = (float) h * F * st;
            if (hz >= nyq) break;
            H = h;
            const int j = nearestPeak (hz, harmTolCents (h, c.warpKnob));
            match[(size_t) h - 1] = j;
            if (j < 0) continue;
            if (h <= 4) ++early;
            const double r = peakRes[(size_t) j];
            if (w[(size_t) h - 1] > 0.0f)
            {
                fw += r * peakHz[(size_t) j] / ((double) h * st); fsum += r;
                g += r * w[(size_t) h - 1]; gn += (double) w[(size_t) h - 1] * w[(size_t) h - 1];
            }
        }
        if (early == 0 || fsum <= 0.0) continue;
        Note nt;
        nt.f0 = (float) (fw / fsum);
        nt.note = n;
        nt.strength = 1.0f;
        nt.stretch = stretch;
        const double gain = gn > 0.0 ? g / gn : 0.0;
        for (int h = 1; h <= H; ++h)
        {
            const int j = match[(size_t) h - 1];
            if (j < 0) continue;
            const float pred = juce::jmin (peakRes[(size_t) j], (float) (gain * w[(size_t) h - 1]));
            if (h <= 32) nt.share[(size_t) h] = pred;
            peakRes[(size_t) j] = juce::jmax (0.0f, peakRes[(size_t) j] - pred);
        }
        notes[(size_t) numNotes++] = nt;
    }
    for (auto& hcount : noteHold) if (hcount > 0) --hcount;
    for (int k = 0; k < numNotes; ++k) noteHold[(size_t) notes[(size_t) k].note] = 2;
}

void SpectralPitchQuantizerModule::measureFrame()
{
    float loud = 0.0f;
    for (int i = 0; i < numPeaks; ++i) loud = juce::jmax (loud, peaks[(size_t) i].mag);
    if (loud <= 1.0e-9f) return;
    std::array<int, 16> held {};
    int numHeld = 0;
    for (int n = 0; n < 128 && numHeld < 16; ++n)
        if ((heldNotes[(size_t) n] | keyNotes[(size_t) n]) != 0) held[(size_t) numHeld++] = n;
    const float nyq = juce::jmin (16000.0f, 0.45f * (float) sampleRate);
    std::array<float, kTemplHarm> lv {};
    for (int a = 0; a < numHeld; ++a)
    {
        const int n = held[(size_t) a];
        auto& m = measureSums[(size_t) n];
        const float guess = hzOf ((float) n) * std::exp2 ((m.detuneN > 0.0 ? (float) (m.detune / m.detuneN) : 0.0f) / 1200.0f);
        float f0w = guess, f1 = 0.0f, top = 0.0f;
        lv.fill (-1.0f);
        for (int h = 1; h <= kTemplHarm; ++h)
        {
            const float hz = (float) h * f0w;
            if (hz >= nyq) break;
            const int j = nearestPeak (hz, h == 1 ? 50.0f : 35.0f);
            if (j < 0) continue;
            const float f = peakHz[(size_t) j];
            if (std::abs (1200.0f * std::log2 (f / hz)) < 15.0f) f0w = f / (float) h;

            bool shared = false;
            for (int b = 0; b < numHeld && ! shared; ++b)
            {
                if (b == a) continue;
                const float ratio = f / hzOf ((float) held[(size_t) b]), k = std::round (ratio);
                shared = k >= 1.0f && std::abs (1200.0f * std::log2 (ratio / k)) < 30.0f;
            }
            if (shared) continue;
            lv[(size_t) h - 1] = peaks[(size_t) j].mag;
            top = juce::jmax (top, peaks[(size_t) j].mag);
            if (h == 1) f1 = f;
            else if (f1 > 0.0f)
            {
                const double x = (double) h * h - 1.0, y = std::pow ((double) f / ((double) h * f1), 2.0) - 1.0;
                m.sxy += x * y; m.sxx += x * x;
            }
        }
        if (top < loud * 0.003f) continue;
        for (int h = 0; h < kTemplHarm; ++h)
            if (lv[(size_t) h] >= 0.0f) { m.level[(size_t) h] += lv[(size_t) h] / top; ++m.count[(size_t) h]; }
        if (f1 > 0.0f) { m.detune += 1200.0 * std::log2 ((double) f1 / hzOf ((float) n)); m.detuneN += 1.0; }
        if (++m.frames == 6) measuredCount.fetch_add (1, std::memory_order_relaxed);
    }
}

void SpectralPitchQuantizerModule::buildTable()
{
    int count = 0;
    for (const auto& m : measureSums) if (m.frames >= 6) ++count;
    if (count == 0) return;
    for (int n = 0; n < kTableNotes; ++n)
    {
        const auto& m = measureSums[(size_t) n];
        auto& t = table[(size_t) n];
        if (m.frames < 6) { t.valid.store (0.0f); continue; }
        std::array<float, kTemplHarm> l {};
        float top = 0.0f;
        for (int h = 0; h < kTemplHarm; ++h)
        {
            l[(size_t) h] = m.count[(size_t) h] > 0 ? (float) (m.level[(size_t) h] / m.count[(size_t) h]) : -1.0f;
            top = juce::jmax (top, l[(size_t) h]);
        }

        for (int h = 0; h < kTemplHarm; ++h)
            if (l[(size_t) h] < 0.0f)
            {
                const float a = h > 0 ? l[(size_t) h - 1] : -1.0f, b = h + 1 < kTemplHarm ? l[(size_t) h + 1] : -1.0f;
                l[(size_t) h] = a >= 0.0f && b >= 0.0f ? 0.5f * (a + b) : juce::jmax (0.0f, juce::jmax (a, b));
            }
        for (int h = 0; h < kTemplHarm; ++h) t.level[(size_t) h].store (top > 0.0f ? juce::jlimit (0.0f, 1.0f, l[(size_t) h] / top) : 0.0f);
        t.detune.store (m.detuneN > 0.0 ? (float) juce::jlimit (-100.0, 100.0, m.detune / m.detuneN) : 0.0f);
        t.stretch.store (m.sxx > 0.0 ? (float) juce::jlimit (0.0, 0.002, m.sxy / m.sxx) : 0.0f);
        t.valid.store (1.0f);
    }
    tableCount.store (count, std::memory_order_relaxed);
    weightsVersion.fetch_add (1);
}

void SpectralPitchQuantizerModule::updateWhitening()
{

    const float binHz = (float) sampleRate / (float) kN;
    if ((int) gammaK.size() != kBins) gammaK.assign ((size_t) kBins, 1.0f);
    for (int b = 0; b <= 31; ++b) bandCentre[(size_t) b] = 229.0 * (std::pow (10.0, (b + 1) / 21.4) - 1.0);
    std::array<double, 32> gam {};
    for (int b = 1; b <= 30; ++b)
    {
        const double lo = bandCentre[(size_t) b - 1], mid = bandCentre[(size_t) b], hi = bandCentre[(size_t) b + 1];
        double acc = 0.0;
        const int k0 = juce::jmax (1, (int) std::floor (lo / binHz)), k1 = juce::jmin (kBins - 1, (int) std::ceil (hi / binHz));
        for (int k = k0; k <= k1; ++k)
        {
            const double f = k * binHz;
            const double wt = f < mid ? (f - lo) / (mid - lo) : (hi - f) / (hi - mid);
            if (wt > 0.0) acc += wt * (double) midMag[(size_t) k] * midMag[(size_t) k];
        }
        const double sigma = std::sqrt (acc / (double) kN);
        gam[(size_t) b] = std::pow (juce::jmax (1.0e-12, sigma), 0.33 - 1.0);
    }
    int band = 1;
    for (int k = 0; k < kBins; ++k)
    {
        const double f = k * binHz;
        double v;
        if (f <= bandCentre[1]) v = gam[1];
        else if (f >= bandCentre[30]) v = gam[30];
        else
        {
            while (band < 29 && bandCentre[(size_t) band + 1] < f) ++band;
            const double t = (f - bandCentre[(size_t) band]) / (bandCentre[(size_t) band + 1] - bandCentre[(size_t) band]);
            v = gam[(size_t) band] + (gam[(size_t) band + 1] - gam[(size_t) band]) * t;
        }
        gammaK[(size_t) k] = (float) v;
    }
}

void SpectralPitchQuantizerModule::detectKlapuri (const Controls& c)
{
    numNotes = 0;
    const int maxNotes = juce::jlimit (1, kMaxVoices, (int) std::lround (param (pMaxNotes)));
    if (numPeaks == 0) return;
    updateWhitening();
    for (int i = 0; i < numPeaks; ++i)
    {
        peakW[(size_t) i] = peaks[(size_t) i].mag * gammaK[(size_t) peaks[(size_t) i].bin];
        peakRes[(size_t) i] = peakW[(size_t) i];
        peakYD[(size_t) i] = 0.0f;
    }

    const float frameMs = 1000.0f * (float) kN / (float) sampleRate;
    const float t = juce::jlimit (0.0f, 1.0f, (frameMs - 46.0f) / (93.0f - 46.0f));
    const float alpha = 27.0f + 25.0f * t, beta = 320.0f, dCancel = 1.0f - 0.11f * t;
    constexpr float gammaStop = 0.70f;
    const float nyq = juce::jmin (16000.0f, 0.45f * (float) sampleRate);

    std::array<int, kMaxPeaks> order {};
    int nOrd = 0;
    for (int i = 0; i < numPeaks; ++i) if (peakHz[(size_t) i] < 2100.0f) order[(size_t) nOrd++] = i;
    std::sort (order.begin(), order.begin() + nOrd, [this] (int a, int b) { return peakW[(size_t) a] > peakW[(size_t) b]; });
    nOrd = juce::jmin (nOrd, 30);
    std::array<float, 30 * 8> cand {};
    int nCand = 0;
    for (int q = 0; q < nOrd; ++q)
        for (int d = 1; d <= 8; ++d)
        {
            const float f0 = peakHz[(size_t) order[(size_t) q]] / (float) d;
            if (f0 < 40.0f) break;
            bool dup = false;
            for (int k = 0; k < nCand && ! dup; ++k) dup = std::abs (1200.0f * std::log2 (f0 / cand[(size_t) k])) < 15.0f;
            if (! dup) cand[(size_t) nCand++] = f0;
        }
    auto gw = [alpha, beta] (float f0, int m) { return (f0 + alpha) / ((float) m * f0 + beta); };

    std::array<std::array<int16_t, kKlapHarm>, 30 * 8> candPeak {};
    std::array<std::array<float, kKlapHarm>, 30 * 8> candG {};
    for (int k = 0; k < nCand; ++k)
        for (int m = 1; m <= kKlapHarm; ++m)
        {
            const float f0 = cand[(size_t) k];
            candPeak[(size_t) k][(size_t) m - 1] = (float) m * f0 < nyq
                ? (int16_t) nearestPeak ((float) m * f0, juce::jmin (30.0f, 10.0f + 1.5f * (float) m) * (1.0f + 2.0f * c.warpKnob)) : (int16_t) -1;
            candG[(size_t) k][(size_t) m - 1] = gw (f0, m);
        }
    auto candSalience = [&] (int k)
    {
        float s = 0.0f;
        for (int m = 0; m < kKlapHarm; ++m)
        {
            const int j = candPeak[(size_t) k][(size_t) m];
            if (j >= 0) s += candG[(size_t) k][(size_t) m] * peakRes[(size_t) j];
        }
        return s;
    };
    auto salience = [&] (float f0, std::array<int, kKlapHarm + 1>* found)
    {
        float s = 0.0f;
        for (int m = 1; m <= kKlapHarm && (float) m * f0 < nyq; ++m)
        {
            const int j = nearestPeak ((float) m * f0, juce::jmin (30.0f, 10.0f + 1.5f * (float) m) * (1.0f + 2.0f * c.warpKnob));
            if (found != nullptr) (*found)[(size_t) m] = j;
            if (j >= 0) s += gw (f0, m) * peakRes[(size_t) j];
        }
        return s;
    };

    std::array<float, kMaxPeaks> smoothPred {};
    std::array<float, 16> banned {};
    int numBanned = 0;
    float sumS = 0.0f, prevS = 0.0f;
    for (int attempt = 0; attempt < maxNotes + 8 && numNotes < maxNotes; ++attempt)
    {
        float best = 0.0f, bestF = 0.0f;
        for (int k = 0; k < nCand; ++k)
        {

            bool taken = false;
            for (int q = 0; q < numNotes && ! taken; ++q)
                taken = std::abs (1200.0f * std::log2 (cand[(size_t) k] / notes[(size_t) q].f0)) < 80.0f;
            for (int q = 0; q < numBanned && ! taken; ++q)
                taken = std::abs (1200.0f * std::log2 (cand[(size_t) k] / banned[(size_t) q])) < 40.0f;
            if (taken) continue;
            float s = candSalience (k);

            const int nn = juce::jlimit (0, 127, (int) std::lround (midiOf (cand[(size_t) k])));
            if (noteHold[(size_t) nn] > 0) s *= 1.15f;
            if (s > best) { best = s; bestF = cand[(size_t) k]; }
        }
        if (best <= 1.0e-12f) break;
        auto ban = [&] (float f) { if (numBanned < (int) banned.size()) banned[(size_t) numBanned++] = f; };

        {
            const float half = 0.5f * bestF;
            if (half >= 40.0f)
            {
                float odd = 0.0f;
                for (int m = 1; m <= kKlapHarm && (float) m * half < nyq; m += 2)
                {
                    const int j = nearestPeak ((float) m * half, juce::jmin (30.0f, 10.0f + 1.5f * (float) m) * (1.0f + 2.0f * c.warpKnob));
                    if (j >= 0) odd += gw (half, m) * peakRes[(size_t) j];
                }
                bool halfTaken = false;
                for (int q = 0; q < numNotes && ! halfTaken; ++q)
                    halfTaken = std::abs (1200.0f * std::log2 (half / notes[(size_t) q].f0)) < 80.0f;
                if (! halfTaken && odd > 0.2f * best)
                {
                    const float sh = salience (half, nullptr);
                    if (sh > 0.8f * best) { bestF = half; best = sh; }
                }
            }
        }

        std::array<int, kKlapHarm + 1> found {};
        found.fill (-1);
        (void) salience (bestF, &found);
        double fw = 0.0, ws = 0.0;
        for (int m = 1; m <= kKlapHarm; ++m)
            if (found[(size_t) m] >= 0)
            {
                const double wgt = gw (bestF, m) * peakRes[(size_t) found[(size_t) m]];
                fw += wgt * peakHz[(size_t) found[(size_t) m]] / m; ws += wgt;
            }
        Note nt;
        nt.f0 = ws > 0.0 ? (float) (fw / ws) : bestF;
        nt.note = juce::jlimit (0, 127, (int) std::lround (midiOf (nt.f0)));
        nt.strength = best;

        bool again = false;
        for (int q = 0; q < numNotes && ! again; ++q)
            again = std::abs (1200.0f * std::log2 (nt.f0 / notes[(size_t) q].f0)) < 80.0f;

        if (! again && numNotes > 0)
        {
            bool multiple = false;
            for (int q = 0; q < numNotes && ! multiple; ++q)
            {
                const float ratio = nt.f0 / notes[(size_t) q].f0, k = std::round (ratio);
                multiple = k >= 2.0f && std::abs (1200.0f * std::log2 (ratio / k)) < 30.0f;
            }
            if (multiple)
            {
                float total = 0.0f, excess = 0.0f;
                for (int m = 1; m <= kKlapHarm; ++m)
                    if (found[(size_t) m] >= 0)
                    {
                        const int j = found[(size_t) m];
                        total += gw (nt.f0, m) * peakW[(size_t) j];
                        excess += gw (nt.f0, m) * juce::jmax (0.0f, peakW[(size_t) j] - smoothPred[(size_t) j]);
                    }
                again = excess < 0.25f * total;
            }
        }
        if (again) { ban (bestF); continue; }

        const float S = (sumS + best) / std::pow ((float) (numNotes + 1), gammaStop);
        if (numNotes > 0 && S <= prevS) break;
        sumS += best; prevS = S;

        for (int m = 1; m <= kKlapHarm; ++m)
        {
            const int j = found[(size_t) m];
            if (j < 0) continue;
            nt.share[(size_t) juce::jmin (32, m)] = gw (nt.f0, m) * peakRes[(size_t) j];
            peakYD[(size_t) j] += gw (nt.f0, m) * peakRes[(size_t) j];
            peakRes[(size_t) j] = juce::jmax (0.0f, peakW[(size_t) j] - dCancel * peakYD[(size_t) j]);

            float nb = 0.0f; int cnt = 0;
            for (int mm : { m - 1, m + 1 })
                if (mm >= 1 && mm <= kKlapHarm && found[(size_t) mm] >= 0) { nb += peakW[(size_t) found[(size_t) mm]]; ++cnt; }
            smoothPred[(size_t) j] = juce::jmin (peakW[(size_t) j], smoothPred[(size_t) j] + (cnt > 0 ? nb / (float) cnt : peakW[(size_t) j]));
        }
        notes[(size_t) numNotes++] = nt;
    }
    for (auto& hcount : noteHold) if (hcount > 0) --hcount;
    for (int k = 0; k < numNotes; ++k) noteHold[(size_t) notes[(size_t) k].note] = 2;
}

void SpectralPitchQuantizerModule::finishNotes (const Controls& c)
{
    for (int k = 0; k < numNotes; ++k)
    {
        auto& nt = notes[(size_t) k];
        nt.midi = midiOf (nt.f0);
        const Note* was = nullptr;
        for (int q = 0; q < numPrevNotes && was == nullptr; ++q)
            if (std::abs (prevNotes[(size_t) q].midi - nt.midi) < 0.7f) was = &prevNotes[(size_t) q];
        nt.note = was != nullptr ? was->note : juce::jlimit (0, 127, (int) std::lround (nt.midi));
        const float dev = nt.midi - (float) nt.note;

        float& slow = noteShift[(size_t) nt.note];
        slow = (was != nullptr && frameIndex - noteLastSeen[(size_t) nt.note] <= 2) ? slow + (dev - slow) * c.devSlowA : dev;
        noteLastSeen[(size_t) nt.note] = frameIndex;

        const float fastKept = polyLobe ? 1.0f : c.keep * c.keep * c.keep * c.keep;
        const float keptDev = std::abs (dev) < c.tolSemis ? dev : c.keep * slow + fastKept * (dev - slow);
        nt.target = c.targetFor (nt.note % 12, keptDev, dev);
        const float from = was != nullptr ? was->cur : (c.glideA >= 1.0f ? nt.target : 0.0f);
        nt.cur = from + (nt.target - from) * c.glideA;
    }

    for (int k = 0; k < kMaxVoices; ++k)
        heard[(size_t) k].store (k < numNotes ? notes[(size_t) k].midi : 0.0f, std::memory_order_relaxed);
    heardCount.store (numNotes, std::memory_order_relaxed);
}

void SpectralPitchQuantizerModule::assignNotes (const Controls& c)
{
    const float open = juce::jlimit (0.0f, 1.0f, (c.clean - 0.5f) * 2.0f);
    const int needAge = c.clean <= 0.5f ? 2 : (open < 0.5f ? 1 : 0);
    const float unfolded = (1.0f - c.topFold) * (1.0f - c.topFold);
    const int foldFrom = c.topFold <= 0.001f ? 1000 : 2 + (int) std::lround (unfolded * 22.0f);
    for (int i = 0; i < numPeaks; ++i)
    {
        owner[(size_t) i] = -1; ownerK[(size_t) i] = 0; ownerShare[(size_t) i] = 0.0f;
        owner2[(size_t) i] = -1; owner2Share[(size_t) i] = 0.0f;
    }
    for (int k = 0; k < numNotes; ++k)
    {
        const auto& nt = notes[(size_t) k];
        for (int h = 1; h <= kAssignHarm && h < foldFrom; ++h)
        {

            const float hz = (float) h * nt.f0 * (nt.stretch > 0.0f ? std::sqrt (1.0f + nt.stretch * (float) (h * h)) : 1.0f);
            if (hz > 0.47f * (float) sampleRate) break;
            const int j = nearestPeak (hz, harmTolCents (h, c.warpKnob));
            if (j < 0) continue;

            const float share = (h <= 32 ? nt.share[(size_t) h] : 0.0f) + 1.0e-6f / (float) h;
            if (owner[(size_t) j] < 0 || share > ownerShare[(size_t) j])
            {

                if (owner[(size_t) j] >= 0 && owner[(size_t) j] != k)
                {
                    owner2[(size_t) j] = owner[(size_t) j]; owner2Share[(size_t) j] = ownerShare[(size_t) j];
                }
                owner[(size_t) j] = k; ownerK[(size_t) j] = h; ownerShare[(size_t) j] = share;
            }
            else if (owner[(size_t) j] != k && share > owner2Share[(size_t) j])
            {
                owner2[(size_t) j] = k; owner2Share[(size_t) j] = share;
            }
        }
    }
    for (int i = 0; i < numPeaks; ++i)
    {
        auto& p = peaks[(size_t) i];
        const Peak* q = p.prev >= 0 ? &prevPeaks[(size_t) p.prev] : nullptr;
        const bool was = q != nullptr && q->accepted;
        p.rootNote = -1;
        p.rootNote2 = -1;
        p.rootK = 0;
        p.hold = 0;
        p.accepted = false;
        p.target = p.cur = p.shift = 0.0f;
        if (p.absorber >= 0)
            continue;
        if (owner[(size_t) i] >= 0)
        {

            const auto& nt = notes[(size_t) owner[(size_t) i]];
            p.rootNote = nt.note;
            p.rootK = ownerK[(size_t) i];
            p.hold = 8;
            p.accepted = true;
            p.target = nt.target;
            p.cur = p.shift = nt.cur;
            if (polyLobe && owner2[(size_t) i] >= 0)
            {

                const auto& n2 = notes[(size_t) owner2[(size_t) i]];
                if (std::abs (n2.cur - nt.cur) >= 0.002f)
                {
                    const bool swap = n2.note < nt.note;
                    const auto& lo = swap ? n2 : nt;
                    const auto& hi = swap ? nt : n2;
                    const float sLo = swap ? owner2Share[(size_t) i] : ownerShare[(size_t) i];
                    const float sHi = swap ? ownerShare[(size_t) i] : owner2Share[(size_t) i];
                    float mixHi = sHi * sHi / juce::jmax (1.0e-20f, sLo * sLo + sHi * sHi);
                    if (q != nullptr && q->rootNote == lo.note && q->rootNote2 == hi.note)
                        mixHi = q->mixB + (mixHi - q->mixB) * 0.3f;
                    p.rootNote = lo.note;
                    p.rootNote2 = hi.note;
                    p.target = lo.target;
                    p.cur = p.shift = lo.cur;
                    p.shiftB = hi.cur;
                    p.mixB = juce::jlimit (0.0f, 1.0f, mixHi);
                }
            }
            continue;
        }

        if (! (was || p.age >= needAge) || p.motion > (was ? 36.0f : 30.0f))
            continue;
        float target = p.own;
        if (was && q->rootNote >= 0 && q->hold > 0)
        {

            target = q->target;
            p.rootNote = q->rootNote;
            p.rootK = q->rootK;
            p.hold = q->hold - 1;
        }
        else if (! p.clear)
            continue;
        p.accepted = true;
        p.target = target;
        const float from = was ? q->cur : (c.glideA >= 1.0f ? target : 0.0f);
        p.cur = from + (target - from) * c.glideA;
        p.shift = p.cur;
    }

    for (int i = 0; i < numPeaks; ++i)
    {
        const auto& a = peaks[(size_t) i];
        if (a.absorber < 0)
            continue;
        auto& b = peaks[(size_t) a.absorber];
        if (b.accepted && std::abs (b.shift) >= 0.002f)
        {
            b.lo = juce::jmin (b.lo, a.lo);
            b.hi = juce::jmax (b.hi, a.hi);
        }
    }
    numPrevNotes = numNotes;
    std::copy (notes.begin(), notes.begin() + numNotes, prevNotes.begin());
}

void SpectralPitchQuantizerModule::learnFrame()
{
    if (learnRequest.exchange (false))
    {
        learnFramesLeft = (int) std::lround (0.75 * sampleRate / kHop);
        learnFramesDone = 0; learnQuiet = 0; learnRef = 0.0f; learnLo = learnHi = 0.0f;
        learnAcc.fill (0.0);
        learnStatus.store (1);
    }
    if (learnFramesLeft <= 0)
        return;
    --learnFramesLeft;
    float loud = 0.0f;
    for (int i = 0; i < numPeaks; ++i) loud = juce::jmax (loud, peaks[(size_t) i].mag);
    const float loudDb = juce::Decibels::gainToDecibels (loud / (0.5f * (float) kN * 0.5f), -200.0f);
    if (loudDb < -60.0f)
        ++learnQuiet;
    else
    {

        const int keep = (int) std::lround (param (pMaxNotes));
        juce::ignoreUnused (keep);
        Controls c0;
        detectKlapuri (c0);
        if (numNotes > 0)
        {
            const float f0 = notes[0].f0;
            const float cents = learnFramesDone == 0 ? 0.0f : 1200.0f * std::log2 (f0 / learnRef);
            if (learnFramesDone == 0) learnRef = f0;
            learnLo = juce::jmin (learnLo, cents); learnHi = juce::jmax (learnHi, cents);
            std::array<float, kTemplHarm> lv {};
            float top = 0.0f;
            for (int h = 1; h <= kTemplHarm; ++h)
            {
                const int j = (float) h * f0 < 0.45f * (float) sampleRate ? nearestPeak ((float) h * f0, harmTolCents (h, 0.0f)) : -1;
                lv[(size_t) h - 1] = j >= 0 ? peaks[(size_t) j].mag : 0.0f;
                top = juce::jmax (top, lv[(size_t) h - 1]);
            }
            if (top > 0.0f)
            {
                for (int h = 0; h < kTemplHarm; ++h) learnAcc[(size_t) h] += lv[(size_t) h] / top;
                ++learnFramesDone;
            }
        }
        numNotes = 0;
    }
    if (learnFramesLeft == 0)
    {

        if (learnFramesDone < 8 && learnQuiet > learnFramesDone) { learnStatus.store (4); return; }
        if (learnFramesDone < 8 || learnHi - learnLo > 30.0f) { learnStatus.store (3); return; }
        float top = 0.0f;
        for (auto v : learnAcc) top = juce::jmax (top, (float) v);
        for (int h = 0; h < kTemplHarm; ++h) learnedW[(size_t) h].store (top > 0.0f ? (float) (learnAcc[(size_t) h] / top) : 0.0f);
        weightsVersion.fetch_add (1);
        learnStatus.store (2);
    }
}

int SpectralPitchQuantizerModule::heardNotes (std::array<float, kMaxVoices>& out) const
{
    const int n = juce::jlimit (0, kMaxVoices, heardCount.load (std::memory_order_relaxed));
    for (int k = 0; k < kMaxVoices; ++k) out[(size_t) k] = k < n ? heard[(size_t) k].load (std::memory_order_relaxed) : 0.0f;
    return n;
}

void SpectralPitchQuantizerModule::uiButtonClicked (const juce::String& paramId)
{
    if (paramId == "roll")
    {

        setParameter ("seed", (float) juce::Random::getSystemRandom().nextInt (juce::Range<int> (1, 10000)));
        setParameter ("template", (float) tRandom);
        return;
    }
    if (paramId == "measure")
    {

        measureRequest.store (measuring.load() ? 2 : 1);
        return;
    }
    if (paramId == "learn")
    {
        setParameter ("template", (float) tLearn);
        learnNow();
        return;
    }
    if (paramId != "loadCycle")
        return;

    chooser = std::make_shared<juce::FileChooser> ("Load a single-cycle waveform", juce::File(),
                                                   aqp::android::pickerPatterns ("*.wav;*.aif;*.aiff;*.flac"));
    juce::WeakReference<SynthModule> weak (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [weak] (const juce::FileChooser& fc)
        {
            auto* self = dynamic_cast<SpectralPitchQuantizerModule*> (weak.get());
            if (self == nullptr || fc.getURLResults().isEmpty()) return;
            juce::MemoryBlock data;
            if (aqp::files::readDocument (fc.getURLResult(), data).isNotEmpty() || data.getSize() == 0) return;
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (std::make_unique<juce::MemoryInputStream> (std::move (data), false)));
            if (r == nullptr) return;
            const int n = (int) std::min<juce::int64> (r->lengthInSamples, (juce::int64) (1 << 20));
            if (n < 8) return;
            juce::AudioBuffer<float> buf ((int) juce::jlimit (1u, 2u, r->numChannels), n);
            r->read (&buf, 0, n, 0, true, buf.getNumChannels() > 1);
            std::vector<float> mono ((size_t) n);
            for (int i = 0; i < n; ++i)
                mono[(size_t) i] = buf.getNumChannels() > 1 ? 0.5f * (buf.getSample (0, i) + buf.getSample (1, i)) : buf.getSample (0, i);
            self->setCycleWeights (cycleWeightsFrom (mono.data(), n));
            self->setParameter ("template", (float) tCycle);
        });
}

juce::String SpectralPitchQuantizerModule::saveCustomState() const
{

    juce::XmlElement x ("SPQ");
    auto list = [] (const std::array<std::atomic<float>, kTemplHarm>& w)
    {
        juce::StringArray s;
        bool any = false;
        for (const auto& v : w) { s.add (juce::String (v.load(), 5)); any = any || v.load() > 0.0f; }
        return any ? s.joinIntoString (" ") : juce::String();
    };
    const auto c = list (cycleW), l = list (learnedW);

    juce::StringArray rows;
    for (int n = 0; n < kTableNotes; ++n)
    {
        const auto& t = table[(size_t) n];
        if (t.valid.load() < 0.5f) continue;
        juce::StringArray r;
        r.add (juce::String (n)); r.add (juce::String (t.detune.load(), 2)); r.add (juce::String (t.stretch.load(), 7));
        for (const auto& v : t.level) r.add (juce::String (v.load(), 4));
        rows.add (r.joinIntoString (" "));
    }
    if (c.isEmpty() && l.isEmpty() && rows.isEmpty()) return {};
    if (c.isNotEmpty()) x.setAttribute ("cycle", c);
    if (l.isNotEmpty()) x.setAttribute ("learned", l);
    if (! rows.isEmpty()) x.setAttribute ("table", rows.joinIntoString ("|"));
    return x.toString (juce::XmlElement::TextFormat().singleLine().withoutHeader());
}

void SpectralPitchQuantizerModule::loadCustomState (const juce::String& state)
{
    auto x = juce::parseXML (state);
    if (x == nullptr || ! x->hasTagName ("SPQ")) return;
    auto read = [] (const juce::String& text, std::array<std::atomic<float>, kTemplHarm>& w)
    {
        juce::StringArray s;
        s.addTokens (text, " ", {});
        for (int h = 0; h < kTemplHarm; ++h) w[(size_t) h].store (h < s.size() ? juce::jlimit (0.0f, 1.0f, s[h].getFloatValue()) : 0.0f);
    };
    read (x->getStringAttribute ("cycle"), cycleW);
    read (x->getStringAttribute ("learned"), learnedW);

    for (auto& t : table) t.valid.store (0.0f);
    juce::StringArray rows;
    rows.addTokens (x->getStringAttribute ("table"), "|", {});
    int count = 0;
    for (const auto& row : rows)
    {
        juce::StringArray v;
        v.addTokens (row, " ", {});
        if (v.size() < 3) continue;
        const int n = v[0].getIntValue();
        if (n < 0 || n >= kTableNotes) continue;
        auto& t = table[(size_t) n];
        t.detune.store (juce::jlimit (-100.0f, 100.0f, v[1].getFloatValue()));
        t.stretch.store (juce::jlimit (0.0f, 0.002f, v[2].getFloatValue()));
        for (int h = 0; h < kTemplHarm; ++h) t.level[(size_t) h].store (h + 3 < v.size() ? juce::jlimit (0.0f, 1.0f, v[h + 3].getFloatValue()) : 0.0f);
        t.valid.store (1.0f);
        ++count;
    }
    tableCount.store (count);
    weightsVersion.fetch_add (1);
}

class SpectralPitchQuantizerPanel : public juce::Component, private juce::Timer
{
public:
    explicit SpectralPitchQuantizerPanel (SpectralPitchQuantizerModule& m) : module (&m)
    {
        startTimerHz (15);
        syncFromModule();
    }

    void paint (juce::Graphics& g) override
    {
        const auto dim = juce::Colours::white.withAlpha (0.45f);

        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRoundedRectangle (getLocalBounds().withHeight (juce::jmin (getHeight(), kMatrixH)).toFloat(), 4.0f);
        paintStrip (g);

        for (int c = 0; c < 12; ++c)
        {
            const bool gone = deleted[(size_t) c];
            for (int r = 0; r < 12; ++r)
            {
                auto cb = cellBounds (c, r).reduced (1.0f);
                if (current[(size_t) c] == r && ! gone)
                    g.setColour (spectrum ((float) r / 11.0f));
                else
                    g.setColour (gone ? juce::Colour (0xffd04848).withAlpha (0.10f)
                                      : juce::Colours::white.withAlpha (c == r ? 0.13f : 0.06f));
                g.fillRoundedRectangle (cb, 2.0f);
            }
            if (gone)
            {

                auto x = cellBounds (c, juce::jmax (0, current[(size_t) c])).reduced (2.5f);
                g.setColour (juce::Colour (0xffe06060).withAlpha (0.9f));
                g.drawLine (x.getX(), x.getY(), x.getRight(), x.getBottom(), 1.4f);
                g.drawLine (x.getRight(), x.getY(), x.getX(), x.getBottom(), 1.4f);
            }

            g.setColour (dim);
            g.setFont (juce::Font (juce::FontOptions (8.0f)));
            auto lb = cellBounds (0, c);
            g.drawText (kNoteNames[c], juce::Rectangle<float> (2.0f, lb.getY(), kLeft - 5.0f, lb.getHeight()),
                        juce::Justification::centredRight, false);
            auto bb = cellBounds (c, 0);
            g.drawText (kNoteNames[c], juce::Rectangle<float> (bb.getX(), bb.getBottom() + 1.0f, bb.getWidth(), 10.0f),
                        juce::Justification::centred, false);
        }

        g.setColour (dim);
        g.setFont (juce::Font (juce::FontOptions (7.5f, juce::Font::bold)));
        g.drawText ("IN", juce::Rectangle<float> (2.0f, cellBounds (0, 0).getBottom() + 1.0f, kLeft - 5.0f, 10.0f),
                    juce::Justification::centredRight, false);
        g.drawText ("OUT", juce::Rectangle<float> (2.0f, 3.0f, kLeft, 9.0f), juce::Justification::centredLeft, false);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const int c = columnAt (e.position);
        if (e.getNumberOfClicks() >= 2 && c >= 0)
        {
            if (! wasDeleted)
                setDeleted (c, true);
            return;
        }
        wasDeleted = c >= 0 && deleted[(size_t) c];
        handleMatrix (e.position);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (e.getNumberOfClicks() < 2) handleMatrix (e.position);
    }

private:
    bool wasDeleted = false;

    int columnAt (juce::Point<float> p) const
    {
        for (int c = 0; c < 12; ++c)
            for (int r = 0; r < 12; ++r)
                if (cellBounds (c, r).contains (p)) return c;
        return -1;
    }

    void setDeleted (int c, bool on)
    {
        if (auto* mod = module.get())
        {
            mod->setParameter ("del" + juce::String (c), on ? 1.0f : 0.0f);
            syncFromModule();
            repaint();
        }
    }

    static constexpr float kLeft = 28.0f;
    static constexpr int kMatrixH = 214;

    void paintStrip (juce::Graphics& g)
    {
        auto* mod = dynamic_cast<SpectralPitchQuantizerModule*> (module.get());
        if (mod == nullptr || getHeight() <= kMatrixH + 8)
            return;
        auto area = getLocalBounds().withTrimmedTop (kMatrixH + 4).toFloat();
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRoundedRectangle (area, 4.0f);
        area = area.reduced (6.0f, 4.0f);
        const bool poly = std::lround (mod->getParameter ("engine")) == 3;
        static const char* const names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        std::array<float, SpectralPitchQuantizerModule::kMaxVoices> heardNow {};
        const int n = mod->heardNotes (heardNow);
        std::sort (heardNow.begin(), heardNow.begin() + n);
        juce::String heardText = n == 0 ? juce::String ("-") : juce::String();
        for (int k = 0; k < n; ++k)
        {
            const int note = juce::jlimit (0, 127, (int) std::lround (heardNow[(size_t) k]));
            heardText << (k > 0 ? " " : "") << names[note % 12] << juce::String (note / 12 - 1);
        }
        g.setFont (juce::Font (juce::FontOptions (10.0f)));
        if (! poly)
        {
            g.setColour (juce::Colours::white.withAlpha (0.45f));
            g.drawText ("HEARD", area.removeFromTop (12.0f), juce::Justification::centredLeft, false);
            g.setColour (juce::Colours::white.withAlpha (0.9f));
            g.setFont (juce::Font (juce::FontOptions (15.0f, juce::Font::bold)));
            g.drawFittedText (heardText, area.toNearestInt(), juce::Justification::centredLeft, 1);
            return;
        }
        auto bars = area.removeFromLeft (area.getWidth() * 0.55f);
        const auto a = mod->templateView();
        const int H = mod->templateHarmonics();
        static const char* const kinds[6] = { "Saw", "Square", "Triangle", "Random", "Single Cycle", "Learn" };
        const int kind = juce::jlimit (0, 5, (int) std::lround (mod->getParameter ("template")));
        g.setColour (juce::Colours::white.withAlpha (0.45f));
        const int tableNotes = mod->tableSize();
        g.drawText (juce::String (kinds[kind]) + ", " + juce::String (H) + " harmonics"
                        + (tableNotes > 0 ? ", table of " + juce::String (tableNotes) : juce::String()),
                    bars.removeFromTop (12.0f), juce::Justification::centredLeft, false);
        const float bw = bars.getWidth() / (float) juce::jmax (1, H);
        for (int h = 0; h < H; ++h)
        {
            const float v = juce::jlimit (0.0f, 1.0f, a[(size_t) h]);
            auto b = juce::Rectangle<float> (bars.getX() + bw * (float) h + 0.5f, bars.getBottom() - v * bars.getHeight(),
                                             juce::jmax (1.0f, bw - 1.0f), juce::jmax (1.0f, v * bars.getHeight()));
            g.setColour (spectrum ((float) h / (float) juce::jmax (1, H - 1)).withAlpha (0.85f));
            g.fillRect (b);
        }
        area.removeFromLeft (6.0f);
        const int ls = mod->learnState();
        const char* learn = ls == 1 ? "Listening..." : ls == 2 ? "Learned" : ls == 3 ? "No steady note" : ls == 4 ? "Too quiet" : nullptr;
        const bool fromMidi = mod->getParameter ("noteSource") > 0.5f;
        juce::String label = learn != nullptr && (ls == 1 || ls >= 3) ? juce::String (learn) : juce::String (fromMidi ? "HELD (MIDI IN)" : "HEARD");
        if (mod->measureState() == 1)
            label = "Measuring " + juce::String (mod->measuredNow()) + " notes: play, then Measure Notes";
        g.setColour (juce::Colours::white.withAlpha (mod->measureState() == 1 ? 0.85f : 0.45f));
        g.drawText (label, area.removeFromTop (12.0f), juce::Justification::centredLeft, false);
        g.setColour (juce::Colours::white.withAlpha (0.9f));
        g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
        g.drawFittedText (heardText, area.toNearestInt(), juce::Justification::centredLeft, 2);
    }

    static juce::Colour spectrum (float t)
    {
        t = juce::jlimit (0.0f, 1.0f, t);
        return juce::Colour::fromHSV (0.75f - 0.75f * t, 0.62f, 0.95f, 1.0f);
    }

    juce::Rectangle<float> cellBounds (int col, int rowFromBottom) const
    {
        const float top = 14.0f;
        const float bottom = (float) juce::jmin (getHeight(), kMatrixH) - 14.0f;
        const float h = (bottom - top) / 12.0f;
        const float w = ((float) getWidth() - kLeft - 4.0f) / 12.0f;
        return { kLeft + w * (float) col, top + h * (float) (11 - rowFromBottom), w, h };
    }

    void handleMatrix (juce::Point<float> p)
    {
        auto* mod = module.get();
        if (mod == nullptr)
            return;
        for (int c = 0; c < 12; ++c)
            for (int r = 0; r < 12; ++r)
                if (cellBounds (c, r).contains (p))
                {
                    if (deleted[(size_t) c])
                        setDeleted (c, false);
                    if (current[(size_t) c] != r)
                    {
                        mod->setParameter ("map" + juce::String (c), (float) r);
                        syncFromModule();
                    }
                    return;
                }
    }

    void syncFromModule()
    {
        auto* mod = module.get();
        if (mod == nullptr)
            return;
        bool changed = false;
        for (int i = 0; i < 12; ++i)
        {
            const int v = juce::jlimit (0, 11, (int) std::lround (mod->getParameter ("map" + juce::String (i))));
            if (v != current[(size_t) i]) { current[(size_t) i] = v; changed = true; }
            const bool d = mod->getParameter ("del" + juce::String (i)) > 0.5f;
            if (d != deleted[(size_t) i]) { deleted[(size_t) i] = d; changed = true; }
        }
        if (changed)
            repaint();
    }

    void timerCallback() override
    {
        syncFromModule();
        if (getHeight() > kMatrixH + 8) repaint (0, kMatrixH, getWidth(), getHeight() - kMatrixH);
    }

    juce::WeakReference<aquanode::SynthModule> module;
    std::array<int, 12> current { { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 } };
    std::array<bool, 12> deleted {};
};

std::unique_ptr<juce::Component> SpectralPitchQuantizerModule::createExtraContentComponent()
{
    return std::make_unique<SpectralPitchQuantizerPanel> (*this);
}

static ModuleDescriptor spectralPitchQuantizerDescriptor()
{
    ModuleDescriptor d;
    d.typeId = "fx.specquantize";
    d.displayName = "Spectral Pitch Quantizer";
    d.description =
        "A polyphonic FFT pitch quantizer: every tonal partial is heard as a note and moved where the 12 x 12 matrix "
        "says (columns: the note heard; rows: where it goes); noise and drums pass. Tap a column twice to delete that "
        "pitch class, once more to bring it back. Engines: Multi (the default), Mono, Bright (Pass Quiet, Flicker, "
        "Snap, MIDI In), Klapuri, and Poly, which moves whole notes with their harmonics: Notes Detect finds them by "
        "the harmonic template, MIDI In takes the keys held there (with nothing patched, the keys played); Measure "
        "Notes learns each held note's spectrum, Learn Template one template from a held note; Shape Gain scales each "
        "harmonic by the template's level; Match sets how notes are compared with the template. Fizzle leaves a "
        "deleted pitch class's quiet partials. Latency: 4096 samples.";
    d.section = ModuleSection::Effect;
    d.sidebarOrder = 62;
    d.sockets = {
        audioIn  ("audioIn",  "Audio In"),
        midiIn   ("midiIn",   "MIDI In"),
        audioOut ("audioOut", "Audio Out")
    };

    d.params = {
        makeRotary ("tolerance",  "Tolerance",  0.0f, 100.0f, 0.0f,  0, "%", false, 1.0f),
        makeRotary ("intonation", "Intonation", 0.0f, 100.0f, 50.0f, 0, "%", false, 1.0f),
        makeRotary ("clean",      "Clean",      0.0f, 100.0f, 50.0f, 0, "%", false, 1.0f),
        makeRotary ("glide",      "Glide",      0.0f, 100.0f, 0.0f,  0, "%", false, 1.0f),
        makeRotary ("warp",       "Warp",       0.0f, 100.0f, 0.0f,  0, "%", false, 1.0f)
    };
    for (int i = 0; i < 12; ++i)
        d.params.push_back (makeRotary ("map" + juce::String (i), "Map " + juce::String (kNoteNames[i]),
                                        0.0f, 11.0f, (float) SpectralPitchQuantizerModule::kDefaultMap[i],
                                        1, {}, false, 1.0f).hide().noMod());

    d.params.push_back (makeRotary ("topFold", "Top Fold", 0.0f, 100.0f, 0.0f, 0, "%", false, 1.0f));

    d.params.push_back (makeRotary ("mix",     "Dry/Wet",  0.0f, 100.0f, 100.0f, 2, "%", false, 1.0f));

    d.params.push_back (makeRotary ("wetGain", "Wet Gain", -12.0f, 24.0f, 0.0f, 2, "dB").whenMissing (0.0f));
    d.params.push_back (makeRotary ("air",     "Air",      0.0f, 100.0f, 0.0f, 2, "%").whenMissing (0.0f));

    {
        juce::StringArray roots, scales;
        for (auto* n : kNoteNames) roots.add (n);
        for (auto* n : SpectralPitchQuantizerModule::kScaleNames) scales.add (n);
        d.params.push_back (makeCombo ("root",  "Root",  roots, 0, 1, 1).noMod().whenMissing (0.0f));
        d.params.push_back (makeCombo ("scale", "Scale", scales, 0, 1, 2).noMod().whenMissing (0.0f));
    }

    d.params.push_back (makeCombo ("engine", "Engine", { "Mono", "Multi", "Bright", "Poly", "Klapuri" }, 1, 1, 2).noMod().whenMissing (0.0f));

    d.params.push_back (makeRotary ("passQuiet", "Pass Quiet", 0.0f, 100.0f, 50.0f, 2, "%", false, 1.0f).whenMissing (50.0f).visibleFrom ("engine", 2.0f));

    d.params.push_back (makeRotary ("flicker", "Flicker", 0.0f, 100.0f, 0.0f, 2, "%", false, 1.0f).whenMissing (0.0f).visibleFrom ("engine", 2.0f));

    d.params.push_back (makeCombo ("snap", "Snap", { "Off", "On" }, 0, 1, 1).noMod().whenMissing (0.0f).visibleFrom ("engine", 2.0f));

    d.params.push_back (makeRotary ("maxNotes", "Note Limit", 1.0f, 8.0f, 6.0f, 3, {}, false, 1.0f).noMod().whenMissing (6.0f).visibleFrom ("engine", 3.0f));
    d.params.push_back (makeRotary ("harmonics", "Harmonics", 1.0f, 32.0f, 10.0f, 5, {}, false, 1.0f).noMod().whenMissing (10.0f).visibleWhen ("engine", 3.0f));
    d.params.push_back (makeCombo ("template", "Template", { "Saw", "Square", "Triangle", "Random", "Single Cycle", "Learn" }, 0, 5, 2)
                            .noMod().whenMissing (0.0f).visibleWhen ("engine", 3.0f));
    d.params.push_back (makeRotary ("seed", "Seed", 1.0f, 9999.0f, 1.0f, 6, {}, false, 1.0f).noMod().whenMissing (1.0f)
                            .visibleWhen ("engine", 3.0f).alsoVisibleWhen ("template", 3.0f));
    d.params.push_back (makeButton ("roll", "Roll", 6).visibleWhen ("engine", 3.0f));
    d.params.push_back (makeButton ("loadCycle", "Load Cycle", 6, 2).visibleWhen ("engine", 3.0f));
    d.params.push_back (makeButton ("learn", "Learn Template", 4, 2).visibleWhen ("engine", 3.0f));

    d.params.push_back (makeCombo ("noteSource", "Notes", { "Detect", "MIDI In" }, 0, 3, 2).noMod().whenMissing (0.0f).visibleWhen ("engine", 3.0f));
    d.params.push_back (makeButton ("measure", "Measure Notes", 4, 2).visibleWhen ("engine", 3.0f));

    for (int pc = 0; pc < 12; ++pc)
        d.params.push_back (makeRotary ("del" + juce::String (pc), juce::String ("Delete ") + kNoteNames[pc], 0.0f, 1.0f, 0.0f, 0, {}, false, 1.0f)
                                .hide().noMod().whenMissing (0.0f));

    d.params.push_back (makeCombo ("shapeGain", "Shape Gain", { "Off", "On" }, 0, 6, 1).noMod().whenMissing (0.0f).visibleWhen ("engine", 3.0f));

    d.params.push_back (makeCombo ("match", "Match", { "Cosine", "L1", "Bhattacharyya", "Itakura-Saito" }, 2, 5, 2)
                            .noMod().whenMissing (1.0f).visibleWhen ("engine", 3.0f));

    d.params.push_back (makeRotary ("fizzle", "Fizzle", 0.0f, 100.0f, 0.0f, 0, "%", false, 1.0f).noMod().whenMissing (0.0f));

    d.rowSections = { { 3, "Notes: heard, or from MIDI In" }, { 4, "Learn from what plays" }, { 5, "Harmonic template" } };
    return d;
}

AQUANODE_REGISTER_MODULE (SpectralPitchQuantizerModule, spectralPitchQuantizerDescriptor)
