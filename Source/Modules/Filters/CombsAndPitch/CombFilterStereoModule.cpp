//==============================================================================
// (7.5.0) Comb Filter Stereo - the Comb Filter grown into a bank: up to 16 delay-line combs, each one
// wavelength long and fed back on itself, tuned together and spread across the stereo field.
//
//   Combs / Spread: how many, and how they are tuned from Freq - Detune (all near Freq, spread by
//     Detune cents: a thick unison), Harmonics (Freq x 1, 2, 3 ...), Odd Harmonics (x 1, 3, 5 ...),
//     Octaves, Fifths (stacked), or Chord: the combs take the chord's notes (Chord) and go on up an
//     octave at a time, so 6 combs on a Minor 7 are its four notes and the root and third above.
//     Outside Detune, Detune still pulls each comb a little apart, for a wider, livelier ring.
//   Feedback: -110 .. 110 %. Up to 100 % as a comb does; past it the loop rings by itself (Self
//     Resonance): the combs sing with nothing coming in, held at a level by the soft saturation in the
//     loop. Negative feedback: odd harmonics only, hollow. Drive pushes that saturation harder (grit).
//   Damping (the highs lost each round), Low Cut (the lows lost each round: a thinner, glassier ring),
//     Stiffness (an all-pass in the loop: the overtones pulled sharp, bell- and piano-wire-like).
//   Width spreads the combs across the stereo field (each one more to one side), Stereo Detune tunes
//     each comb's left and right a few cents apart; Mod Rate / Mod Depth move every comb's tuning
//     slowly, each on its own phase.
//   Freeze: what rings goes on ringing, endlessly, and nothing new comes in.
//   Key Track / Key Source / Vel Track as everywhere: with Freq at C4 (261.6 Hz) and 100 % the bank is
//     tuned to the note played; Vel Track lets softer notes ring less. Pitch In takes KeyTrack's or a
//     Step Seq's semitones / 60, as the Comb Filter's.
//
// Flexible: inside a per-voice chain every voice has its own bank. Inputs: 0 = Audio In, 1 = Pitch In.
// Output: 0 = Audio Out.
//==============================================================================
#include "../../Core/ModuleCore.h"
#include "../../Core/FilterResponse.h"
#include "../../Shared/SafetyLimiter.h"

using namespace aquanode;

namespace combstereo
{
    constexpr int kMaxCombs = 16;
    constexpr float kMinFreq = 20.0f, kMaxFreq = 8000.0f;

    inline const juce::StringArray& spreadNames()
    {
        static const juce::StringArray n { "Detune", "Harmonics", "Odd Harmonics", "Octaves", "Fifths", "Chord" };
        return n;
    }
    struct Chord { const char* name; std::vector<int> notes; };
    inline const std::vector<Chord>& chords()
    {
        static const std::vector<Chord> c {
            { "Major", { 0, 4, 7 } },            { "Minor", { 0, 3, 7 } },          { "Sus2", { 0, 2, 7 } },
            { "Sus4", { 0, 5, 7 } },             { "Major 7", { 0, 4, 7, 11 } },    { "Minor 7", { 0, 3, 7, 10 } },
            { "Dominant 7", { 0, 4, 7, 10 } },   { "Major 9", { 0, 4, 7, 11, 14 } }, { "Minor 9", { 0, 3, 7, 10, 14 } },
            { "Add 9", { 0, 4, 7, 14 } },        { "6/9", { 0, 4, 7, 9, 14 } },     { "Minor 11", { 0, 3, 7, 10, 14, 17 } },
            { "Diminished 7", { 0, 3, 6, 9 } },  { "Augmented", { 0, 4, 8 } },      { "Power", { 0, 7 } },
            { "Quartal", { 0, 5, 10, 15 } },     { "Cluster", { 0, 2, 3, 5 } },     { "Whole Tone", { 0, 2, 4, 6, 8, 10 } },
        };
        return c;
    }
    inline juce::StringArray chordNames() { juce::StringArray s; for (auto& c : chords()) s.add (c.name); return s; }

    // comb k of n: its tuning from Freq, in semitones (before Detune's pull)
    inline float semitonesOf (int spread, int chord, int k, int n, float detuneCents)
    {
        switch (spread)
        {
            case 0: return n <= 1 ? 0.0f : ((float) k / (float) (n - 1) * 2.0f - 1.0f) * detuneCents * 0.01f;
            case 1: return 12.0f * std::log2 ((float) (k + 1));
            case 2: return 12.0f * std::log2 ((float) (2 * k + 1));
            case 3: return 12.0f * (float) k;
            case 4: return 7.0f * (float) k;
            default:
            {
                const auto& c = chords()[(size_t) juce::jlimit (0, (int) chords().size() - 1, chord)].notes;
                return (float) c[(size_t) (k % (int) c.size())] + 12.0f * (float) (k / (int) c.size());
            }
        }
    }
    // outside Detune: each comb pulled a little apart by Detune, alternately up and down
    inline float pullOf (int spread, int k, float detuneCents)
    {
        if (spread == 0 || k == 0) return 0.0f;
        const float h = (float) ((k * 2654435761u) >> 16 & 0xff) / 255.0f;
        return (k % 2 == 0 ? 1.0f : -1.0f) * (0.35f + 0.65f * h) * detuneCents * 0.01f;
    }
    // its place in the stereo field, -1 .. 1: one to the left, the next to the right, outwards
    inline float panOf (int k, int n)
    {
        if (n <= 1) return 0.0f;
        const float side = k % 2 == 0 ? -1.0f : 1.0f;
        const float reach = (float) (k / 2 + 1) / (float) ((n + 1) / 2);
        return side * reach;
    }
    // the loop gain at Feedback (percent, -110 .. 110)
    inline float loopGain (float percent) { return juce::jlimit (-1.1f, 1.1f, percent * 0.01f); }
}

class CombFilterStereoModule final : public SynthModule
{
public:
    enum P { pFreq = 0, pFeedback, pDamping, pLowCut, pDrive, pStiffness,
             pCombs, pSpread, pChord, pDetune,
             pWidth, pStereoDetune, pModRate, pModDepth,
             pFreeze, pPitchDepth, pDryWet, pOutput, pLimiter,
             pKeyTrack, pKeySource, pVelTrack,
             pTune, pNote, pFine };   // (tuned by Hz or by a Note and Fine)

    float tunedFreq (bool live) const
    {
        auto get = [this, live] (int i) { return live ? param (i) : playedParam (i); };
        if (get (pTune) > 0.5f)
            return (float) midiNoteToHz ((double) std::lround (get (pNote)) + (double) get (pFine) * 0.01);
        return get (pFreq);
    }

    static ModuleDescriptor descriptor()
    {
        using namespace combstereo;
        ModuleDescriptor d;
        d.typeId = "filter.combstereo";
        d.displayName = "Comb Filter Stereo";
        d.searchKeywords = "comb filter stereo bank chord harmonics resonator karplus string self resonance freeze";
        d.description =
            "The Comb Filter grown into a bank: up to 16 combs ringing together, tuned by Spread - a detuned "
            "unison, the harmonics, octaves, stacked fifths or a Chord's notes going on up - and spread across "
            "the stereo field (Width, Stereo Detune). Feedback goes past 100 %: the combs then ring by themselves "
            "(Self Resonance), held by the saturation in the loop (Drive: harder). Damping and Low Cut take highs "
            "and lows away each round, Stiffness pulls the overtones sharp like a bell. Mod moves every comb's "
            "tuning slowly, Freeze keeps what rings ringing. Tune it by Hz or by Note (and Fine); Key Track tunes the "
            "bank to the note played (Note at C4, 100 %: exactly the note; G4: a fifth above); Pitch In takes KeyTrack's "
            "semitones / 60 too.";
        d.section = ModuleSection::Filter;
        d.sidebarOrder = 6;
        d.sockets = { audioIn ("audioIn", "Audio In"), modIn ("pitchIn", "Pitch In"), audioOut ("audioOut", "Audio Out") };
        d.params = {
            makeRotary ("freq",      "Freq",      kMinFreq, kMaxFreq, 261.63f, 0, "Hz", true).visibleWhen ("tune", 0.0f),
            makeRotary ("feedback",  "Feedback",  -110.0f, 110.0f, 85.0f, 0, "%"),
            makeRotary ("damping",   "Damping",   0.0f, 100.0f, 55.0f, 0, "%"),
            makeRotary ("lowCut",    "Low Cut",   20.0f, 2000.0f, 20.0f, 0, "Hz", true),
            makeRotary ("drive",     "Drive",     0.0f, 24.0f, 0.0f, 0, "dB"),
            makeRotary ("stiffness", "Stiffness", 0.0f, 100.0f, 0.0f, 0, "%"),

            makeRotary ("combs",     "Combs",     1.0f, 16.0f, 4.0f, 1, {}, false, 1.0f),
            makeCombo  ("spread",    "Spread",    spreadNames(), 5, 1, 2),
            makeCombo  ("chord",     "Chord",     chordNames(), 5, 1, 2),
            makeRotary ("detune",    "Detune",    0.0f, 100.0f, 10.0f, 1, "ct"),

            makeRotary ("width",     "Width",     0.0f, 100.0f, 70.0f, 2, "%"),
            makeRotary ("stereoDetune", "Stereo Detune", 0.0f, 50.0f, 4.0f, 2, "ct"),
            makeRotary ("modRate",   "Mod Rate",  0.01f, 10.0f, 0.3f, 2, "Hz", true),
            makeRotary ("modDepth",  "Mod Depth", 0.0f, 50.0f, 0.0f, 2, "ct"),

            makeCombo  ("freeze",    "Freeze",    { "Off", "On" }, 0, 3, 1),
            makeRotary ("pitchDepth","Pitch Depth", 0.0f, 100.0f, 100.0f, 3, "%"),
            makeRotary ("dryWet",    "Dry/Wet",   0.0f, 100.0f, 100.0f, 3, "%"),
            makeRotary ("output",    "Output",    -24.0f, 12.0f, 0.0f, 3, "dB"),
            makeCombo  ("limiter",   "Limiter",   { "Off", "On" }, 1, 3, 1).noMod(),
        };
        d.params[(size_t) pChord].visibleWhen ("spread", 5.0f);
        addKeyTrackParams (d.params, 4);
        d.params.push_back (makeCombo ("tune", "Tune", { "Hz", "Note" }, 1, 0, 2).noMod());
        d.params.push_back (makeSteppedList ("note", "Note", midiNoteNameChoices(), 60, 0).visibleWhen ("tune", 1.0f));
        d.params.push_back (makeRotary ("fine", "Fine", -50.0f, 50.0f, 0.0f, 0, "ct").visibleWhen ("tune", 1.0f));
        return d;
    }

    VoiceMode voiceMode() const override { return VoiceMode::Flexible; }

    void prepare (double sr) override
    {
        SynthModule::prepare (sr);
        // the longest delay: the lowest Freq, pulled down by Detune, Stereo Detune and Mod (at most 2 semitones)
        lineLength = (int) std::ceil (sr / combstereo::kMinFreq * 1.13) + 8;
        lines.assign ((size_t) kLanes * combstereo::kMaxCombs * 2 * (size_t) lineLength, 0.0f);
        for (auto& l : lanes) l.limiter.prepare (sr);
        smoothK = 1.0f - std::exp (-1.0f / (0.004f * (float) sr));
        reset();
    }

    void reset() override { for (int l = 0; l < kLanes; ++l) clearLane (l); }
    void voiceReset (int v) override { clearLane (v); }

    void processVoiceSample (int v, const StereoFrame* in, StereoFrame* out) override { renderLane (v, in, out); }
    void processSample (const StereoFrame* in, StereoFrame* out) override { renderLane (kLanes - 1, in, out); }

    // the bank's ring as tuned, where Key Track has it now (Pitch In left out): every comb's loop, averaged
    int graphInputs() const override { return 1; }
    bool magnitudeResponseDb (const float* hz, float* db, int n) const override
    {
        using namespace combstereo;
        const double sr = sampleRate;
        const int combs = juce::jlimit (1, kMaxCombs, (int) std::lround (playedParam (pCombs)));
        const int spread = (int) std::lround (playedParam (pSpread)), chord = (int) std::lround (playedParam (pChord));
        const float detune = playedParam (pDetune);
        const double g = juce::jlimit (-0.999, 0.999, (double) loopGain (playedParam (pFeedback)));
        const double dampHz = juce::jlimit (200.0, sr * 0.45, (double) playedParam (pDamping) * 200.0);
        const double c = 1.0 - std::exp (-juce::MathConstants<double>::twoPi * dampHz / sr);
        const double wet = playedParam (pDryWet) * 0.01;
        double delays[kMaxCombs];
        for (int k = 0; k < combs; ++k)
        {
            const float st = semitonesOf (spread, chord, k, combs, detune) + pullOf (spread, k, detune);
            const double f = juce::jlimit ((double) kMinFreq, sr * 0.45, (double) tunedFreq (false) * std::exp2 (st / 12.0)
                                            * keyTrackRatio (-1, playedParam (pKeyTrack), (int) std::lround (playedParam (pKeySource)))
                                            * std::exp2 (playedIn (1) * 0.05 * playedParam (pPitchDepth)));   // (7.6.3)
            delays[k] = sr / f;
        }
        for (int i = 0; i < n; ++i)
        {
            const auto z1 = response::zInv (hz[i], sr);
            double sum = 0.0;
            for (int k = 0; k < combs; ++k)
            {
                const int di = (int) delays[k];
                const double frac = delays[k] - di;
                const auto delay = response::zPow (hz[i], sr, (double) di) * ((1.0 - frac) + frac * z1);
                sum += std::abs (1.0 / (1.0 - g * response::onePole (c, z1) * delay));
            }
            const double ring = sum / std::sqrt ((double) combs) * (1.0 - std::abs (g)) * 2.0;
            db[i] = response::db (std::complex<double> ((1.0 - wet) + wet * ring, 0.0));
        }
        return true;
    }

private:
    static constexpr int kLanes = kMaxVoices + 1;
    struct Comb
    {
        float delay[2] { 0.0f, 0.0f };   // smoothed, in samples
        float lp[2] {}, hp[2] {}, ap1[2] {}, ap2[2] {};
    };
    struct Lane
    {
        Comb combs[combstereo::kMaxCombs];
        // (worked out every 16 samples) each comb's delay, left and right, and its place in the field
        float target[combstereo::kMaxCombs][2] {};
        float gainL[combstereo::kMaxCombs] {}, gainR[combstereo::kMaxCombs] {};
        int countdown { 0 };
        int writePos { 0 };
        double modPhase { 0.0 };
        bool fresh { true };
        SafetyLimiter limiter;
        juce::uint32 seed { 12345u };
    };

    float* line (int lane, int comb, int ch) { return lines.data() + (((size_t) lane * combstereo::kMaxCombs + (size_t) comb) * 2 + (size_t) ch) * (size_t) lineLength; }

    void clearLane (int lane)
    {
        if (lane < 0 || lane >= kLanes || lines.empty()) return;
        std::fill (line (lane, 0, 0), line (lane, 0, 0) + (size_t) combstereo::kMaxCombs * 2 * (size_t) lineLength, 0.0f);
        auto& L = lanes[lane];
        for (auto& c : L.combs) c = Comb();
        L.writePos = 0; L.modPhase = 0.0; L.fresh = true; L.countdown = 0;
        L.limiter.reset();
    }

    float read (const float* buf, int writePos, float d) const
    {
        d = juce::jlimit (1.0f, (float) (lineLength - 3), d);
        const int di = (int) d;
        const float t = d - (float) di;
        int i0 = writePos - di; if (i0 < 0) i0 += lineLength;
        int i1 = i0 - 1;        if (i1 < 0) i1 += lineLength;
        return buf[i0] + t * (buf[i1] - buf[i0]);
    }

    void renderLane (int lane, const StereoFrame* in, StereoFrame* out)
    {
        using namespace combstereo;
        if (lines.empty() || lane < 0 || lane >= kLanes) { out[0] = in[0]; return; }
        auto& L = lanes[lane];
        const double sr = sampleRate;
        const int voice = lane < kMaxVoices ? lane : -1;


        const int combs = juce::jlimit (1, kMaxCombs, (int) std::lround (param (pCombs)));
        const bool freeze = param (pFreeze) > 0.5f;
        float g = loopGain (param (pFeedback)) * (1.0f + velTrackAmount (voice, param (pVelTrack)));
        if (freeze) g = 1.0f;
        const float drive = juce::Decibels::decibelsToGain (param (pDrive));
        const float dampHz = juce::jlimit (200.0f, (float) (sr * 0.45), param (pDamping) * 200.0f);
        const float dampC = freeze ? 1.0f : 1.0f - std::exp ((float) (-juce::MathConstants<double>::twoPi * dampHz / sr));
        const float cutHz = param (pLowCut);
        const float cutC = freeze || cutHz <= 20.5f ? 0.0f : 1.0f - std::exp ((float) (-juce::MathConstants<double>::twoPi * cutHz / sr));
        const float stiff = param (pStiffness) * 0.01f * 0.7f;
        L.modPhase += param (pModRate) / sr;
        if (L.modPhase >= 1.0) L.modPhase -= 1.0;
        if (--L.countdown <= 0)
        {
            L.countdown = 16;
            // the root: Freq, Key Track, Pitch In
            float root = tunedFreq (true) * keyTrackRatio (voice, param (pKeyTrack), (int) std::lround (param (pKeySource)));
            if (isInputConnected (1)) root *= std::exp2 (in[1][0] * 60.0f * param (pPitchDepth) * 0.01f / 12.0f);
            const int spread = (int) std::lround (param (pSpread)), chord = (int) std::lround (param (pChord));
            const float detune = param (pDetune), stereoDetune = param (pStereoDetune), width = param (pWidth) * 0.01f;
            const float modDepth = param (pModDepth);
            const float half = std::exp2 (0.5f * stereoDetune * 0.01f / 12.0f);
            for (int k = 0; k < combs; ++k)
            {
                float st = semitonesOf (spread, chord, k, combs, detune) + pullOf (spread, k, detune);
                if (modDepth > 0.0f)
                    st += modDepth * 0.01f * (float) std::sin (juce::MathConstants<double>::twoPi * (L.modPhase + (double) k / combs));
                const float f = juce::jlimit (kMinFreq * 0.9f, (float) (sr * 0.45), root * std::exp2 (st / 12.0f));
                // left and right a few cents apart
                L.target[k][0] = (float) sr / (f / half);
                L.target[k][1] = (float) sr / juce::jmin ((float) (sr * 0.45), f * half);
                const float pan = panOf (k, combs) * width;
                L.gainL[k] = std::sqrt (0.5f * (1.0f - pan)) * 1.41421356f;
                L.gainR[k] = std::sqrt (0.5f * (1.0f + pan)) * 1.41421356f;
            }
        }
        // (past 100 %, a breath of noise so the loop starts to sing by itself)
        float seedNoise = 0.0f;
        if (std::abs (g) > 1.0f && ! freeze)
        {
            L.seed = L.seed * 1664525u + 1013904223u;
            seedNoise = ((float) (L.seed >> 9) * (1.0f / 8388608.0f) - 0.5f) * 1.0e-4f;
        }

        const float inL = freeze ? 0.0f : in[0][0] + seedNoise, inR = freeze ? 0.0f : in[0][1] + seedNoise;
        float sumL = 0.0f, sumR = 0.0f;
        for (int k = 0; k < combs; ++k)
        {
            auto& c = L.combs[k];
            const float gl = L.gainL[k], gr = L.gainR[k];
            for (int ch = 0; ch < 2; ++ch)
            {
                const float target = L.target[k][ch];
                c.delay[ch] = L.fresh ? target : c.delay[ch] + (target - c.delay[ch]) * smoothK;
                float* buf = line (lane, k, ch);
                float v = read (buf, L.writePos, c.delay[ch]);
                // round the loop: damping, low cut, stiffness, the soft saturation
                c.lp[ch] += dampC * (v - c.lp[ch]);
                v = c.lp[ch];
                if (cutC > 0.0f) { c.hp[ch] += cutC * (v - c.hp[ch]); v -= c.hp[ch]; }
                if (stiff > 0.0f)
                {
                    const float a1 = -stiff * v + c.ap1[ch]; c.ap1[ch] = v + stiff * a1; v = a1;   // (two first-order all-passes)
                    const float a2 = -stiff * v + c.ap2[ch]; c.ap2[ch] = v + stiff * a2; v = a2;
                }
                const float sat = std::tanh (v * drive) / drive;
                const float y = (ch == 0 ? inL : inR) + g * sat;
                buf[L.writePos] = juce::jlimit (-4.0f, 4.0f, std::isfinite (y) ? y : 0.0f);
                (ch == 0 ? sumL : sumR) += y * (ch == 0 ? gl : gr);
            }
        }
        L.fresh = false;
        L.writePos = (L.writePos + 1) % lineLength;

        // the bank together, its ring kept musical, the dry sound mixed back
        const float norm = 1.0f / std::sqrt ((float) combs);
        const float wet = param (pDryWet) * 0.01f, outG = juce::Decibels::decibelsToGain (param (pOutput));
        float ol = in[0][0] * (1.0f - wet) + std::tanh (sumL * norm * 0.6f) * 1.25f * wet;
        float orr = in[0][1] * (1.0f - wet) + std::tanh (sumR * norm * 0.6f) * 1.25f * wet;
        ol *= outG; orr *= outG;
        if (param (pLimiter) > 0.5f) L.limiter.process (ol, orr);
        out[0] = { ol, orr };
    }

    std::vector<float> lines;
    Lane lanes[kLanes];
    int lineLength { 4 };
    float smoothK { 0.01f };
};

AQUANODE_REGISTER_MODULE (CombFilterStereoModule, CombFilterStereoModule::descriptor)
