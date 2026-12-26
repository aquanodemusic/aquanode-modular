#pragma once
//==============================================================================
// Phrase Maker - the part that needs nothing but sound: lanes of audio cut
// into grains, each grain roughly measured, a phrase laid out on the lanes
// from those grains, every lane given a whimsical filter or shape, and the
// lanes bounced into loops (or played live from the same description).
//==============================================================================
#include <JuceHeader.h>
#include "../../../Modules/Shared/DrumResynth.h"
#include <array>
#include <cmath>
#include <memory>
#include <vector>

namespace phrasemaker
{
    constexpr int kMaxLanes = 24;
    constexpr double kStoreRate = 44100.0;

    enum class Source { Sample = 0, RandomSynth, Synth, Drums, Bloom };
    inline const juce::StringArray& sourceNames()
    {
        static const juce::StringArray n { "Sample", "Random Synth", "Synth", "Drum Pattern", "Chord Bloom" };
        return n;
    }

    inline const juce::StringArray& focusNames()
    {
        static const juce::StringArray n { "Anything", "Mellow Piano Chords", "User Samples Only", "Cozy Filtered" };
        return n;
    }
    enum Focus { fAnything = 0, fMellowPiano, fUserSamples, fCozy };

    inline const juce::StringArray& alignNames()
    {
        static const juce::StringArray n { "Equal Lengths", "Multiples", "Random", "Beats / Offbeats",
                                           "Clicks & Pops", "Drum Focus", "Chord Focus" };
        return n;
    }
    enum Align { aEqual = 0, aMultiples, aRandom, aBeats, aClicks, aDrums, aChords };

    inline const juce::StringArray& scaleNames()
    {
        static const juce::StringArray n { "Major", "Minor", "Dorian", "Mixolydian", "Lydian", "Phrygian",
                                           "Harmonic Minor", "Major Pentatonic", "Minor Pentatonic" };
        return n;
    }
    inline std::vector<int> scaleSteps (int scale)
    {
        switch (scale)
        {
            case 1:  return { 0, 2, 3, 5, 7, 8, 10 };
            case 2:  return { 0, 2, 3, 5, 7, 9, 10 };
            case 3:  return { 0, 2, 4, 5, 7, 9, 10 };
            case 4:  return { 0, 2, 4, 6, 7, 9, 11 };
            case 5:  return { 0, 1, 3, 5, 7, 8, 10 };
            case 6:  return { 0, 2, 3, 5, 7, 8, 11 };
            case 7:  return { 0, 2, 4, 7, 9 };
            case 8:  return { 0, 3, 5, 7, 10 };
            default: return { 0, 2, 4, 5, 7, 9, 11 };
        }
    }
    // the note of a scale degree (any integer; 7 = an octave up in a 7-note scale)
    inline int degreeNote (int root, int scale, int degree, int baseOctaveNote)
    {
        const auto s = scaleSteps (scale);
        const int n = (int) s.size();
        const int oct = (int) std::floor ((double) degree / n);
        const int d = degree - oct * n;
        return baseOctaveNote + root + s[(size_t) d] + 12 * oct;
    }

    inline const juce::StringArray& shapeNames()
    {
        static const juce::StringArray n { "Clean", "Sine Sweep", "Ink Bandpass", "Tide Tremolo", "Tape Wow",
                                           "Bit Dust", "Comb Shimmer", "Rising Highpass", "Vowel Drift" };
        return n;
    }

    //==========================================================================
    struct Audio
    {
        std::vector<float> l, r;      // r empty: mono
        double rate { kStoreRate };
        int size() const { return (int) l.size(); }
        float at (int ch, int i) const { return (ch == 1 && ! r.empty()) ? r[(size_t) i] : l[(size_t) i]; }
    };

    enum Role { rTonal = 0, rLow, rSnap, rTick, rTexture };

    struct Grain
    {
        int start { 0 }, length { 0 };
        float loud { 0 }, centroid { 0 }, flat { 0 }, low { 0 }, high { 0 }, punch { 0 };
        int role { rTonal };
    };

    struct Event
    {
        double beat { 0 }, length { 0.25 };   // in beats, unswung
        int grain { 0 };
        float gain { 1.0f };
        bool reverse { false };
        int semis { 0 };
        float fadeIn { 0.003f }, fadeOut { 0.012f };   // seconds
    };

    struct Shape
    {
        int kind { 0 };
        float amount { 0.5f };   // how far it moves
        float base { 0.5f };     // where it sits (0..1, the filter's place)
        float reso { 0.3f };
        int cycles { 1 };        // the sweep's turns per loop
        float mix { 1.0f };
        std::array<float, 8> vol {};   // the sweep's depth through the loop: the random-volume LFO
        float rootHz { 110.0f };
    };

    // a note played into a synth while it was recorded (seconds from the recording's start)
    struct Note { double start, length; int pitch; float velocity; };

    struct Lane
    {
        Source source { Source::RandomSynth };
        juce::String synth;      // a chosen source ("gen.Pad", "module:osc.x", "plugin:x", "drums:osc.tr808"); empty: any
        juce::String name;       // what it holds
        std::shared_ptr<const Audio> audio;
        bool userSample { false };
        std::vector<Grain> grains;
        std::vector<Event> events;
        Shape shape;
        bool drums { false };

        // the synth the sound was recorded from, kept: it opens (OPEN) and plays live (Live Synths)
        std::shared_ptr<const juce::MemoryBlock> synthState;   // its whole patch
        bool synthEdited { false };      // opened and changed: RENDER records this synth again
        std::vector<Note> notes;         // what it played while recorded
        float renderGain { 1.0f };       // how far the recording was raised to full scale
        bool gateOnly { false };         // it plays by itself (a groove, a bloom): the phrase opens and closes it
        int synthVersion { 0 };          // counts the changes of synthState
    };

    // the notes sounding at a moment of a recording (the latest before it, if none)
    inline void notesAt (const std::vector<Note>& notes, double t, std::vector<const Note*>& out)
    {
        out.clear();
        const Note* before = nullptr;
        for (const auto& n : notes)
        {
            if (n.start <= t && t < n.start + n.length) out.push_back (&n);
            else if (n.start <= t && (before == nullptr || n.start > before->start)) before = &n;
        }
        if (out.empty() && before != nullptr)
            for (const auto& n : notes)
                if (std::abs (n.start - before->start) < 0.02) out.push_back (&n);   // its chord
        if (out.empty() && ! notes.empty()) out.push_back (&notes.front());
    }

    struct Settings
    {
        int bars { 2 };
        double bpm { 120.0 };
        int root { 0 }, scale { 1 };
        int focus { fAnything }, align { aBeats };
        float density { 0.5f }, whimsy { 0.5f }, swing { 0.0f }, grainSize { 0.5f };
        double loopBeats() const { return bars * 4.0; }
    };

    //==========================================================================
    // a grain measured: loudness, brightness, noisiness, low and high share, punch
    inline void measure (const Audio& a, Grain& g)
    {
        constexpr int order = 11, N = 1 << order;
        const int n = juce::jmin (g.length, N);
        if (n < 16) return;
        double e = 0.0;
        float pk = 0.0f;
        for (int i = 0; i < g.length; ++i)
        {
            const float v = 0.5f * (a.at (0, g.start + i) + a.at (1, g.start + i));
            e += (double) v * v;
        }
        g.loud = (float) std::sqrt (e / g.length);
        const int early = juce::jmin (g.length, (int) (0.015 * a.rate));
        for (int i = 0; i < early; ++i) pk = juce::jmax (pk, std::abs (0.5f * (a.at (0, g.start + i) + a.at (1, g.start + i))));
        g.punch = pk / juce::jmax (1.0e-6f, g.loud);

        juce::dsp::FFT fft (order);
        std::vector<float> buf ((size_t) N * 2, 0.0f);
        for (int i = 0; i < n; ++i)
        {
            const float w = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) n);
            buf[(size_t) i] = w * 0.5f * (a.at (0, g.start + i) + a.at (1, g.start + i));
        }
        fft.performFrequencyOnlyForwardTransform (buf.data(), true);
        const double binHz = a.rate / N;
        double sum = 1.0e-12, wsum = 0.0, lowE = 0.0, highE = 0.0, logSum = 0.0;
        int bins = 0;
        for (int k = 1; k <= N / 2; ++k)
        {
            const double m = buf[(size_t) k] + 1.0e-9, p = m * m;
            const double hz = k * binHz;
            sum += p;
            wsum += p * hz;
            if (hz < 200.0) lowE += p;
            if (hz > 5000.0) highE += p;
            logSum += std::log (m);
            ++bins;
        }
        double ampSum = 0.0;
        for (int k = 1; k <= N / 2; ++k) ampSum += buf[(size_t) k] + 1.0e-9;
        g.centroid = (float) (wsum / sum);
        g.low = (float) (lowE / sum);
        g.high = (float) (highE / sum);
        g.flat = (float) juce::jlimit (0.0, 1.0, std::exp (logSum / bins) / (ampSum / bins));
    }

    inline int classify (const Grain& g, double rate)
    {
        const double secs = g.length / rate;
        if (g.low > 0.45f && g.punch > 2.0f) return rLow;
        if (g.high > 0.25f && secs < 0.15) return rTick;
        if (g.flat > 0.25f && g.punch > 2.2f) return rSnap;
        if (g.flat > 0.3f || secs > 1.2) return rTexture;
        return rTonal;
    }

    //==========================================================================
    // the lane's audio cut into grains: at its hits (drums), or anywhere it is not quiet
    inline std::vector<Grain> chop (const Audio& a, bool drums, const Settings& s, juce::Random& rnd)
    {
        std::vector<Grain> out;
        const int n = a.size();
        if (n < 64) return out;
        std::vector<float> mono ((size_t) n);
        float peak = 1.0e-6f;
        for (int i = 0; i < n; ++i) { mono[(size_t) i] = 0.5f * (a.at (0, i) + a.at (1, i)); peak = juce::jmax (peak, std::abs (mono[(size_t) i])); }

        const bool clicks = s.align == aClicks;
        const float g = juce::jlimit (0.0f, 1.0f, s.grainSize);
        const double minS = clicks ? 0.002 : 0.008 + 0.11 * g;
        const double maxS = clicks ? 0.03 : 0.12 + 2.9 * g * g;
        const int maxGrains = 48;

        auto rmsAt = [&] (int start, int len)
        {
            double e = 0.0;
            const int step = juce::jmax (1, len / 256);
            int c = 0;
            for (int i = start; i < start + len && i < n; i += step) { e += (double) mono[(size_t) i] * mono[(size_t) i]; ++c; }
            return (float) std::sqrt (e / juce::jmax (1, c));
        };
        const float quiet = peak * 0.01f;   // -40 dB

        if (drums || clicks)
        {
            auto hits = aquanode::drumresynth::findHits (mono, a.rate, 0.6f);
            for (size_t h = 0; h < hits.size() && (int) out.size() < maxGrains * 2; ++h)
            {
                const int st = hits[h];
                const int next = h + 1 < hits.size() ? hits[h + 1] : n;
                int len = juce::jmin (next - st, (int) (a.rate * (clicks ? maxS : juce::jmax (0.25, maxS))));
                if (clicks) len = juce::jmin (len, (int) (a.rate * juce::jmap (rnd.nextDouble(), minS, maxS)));
                if (len < (int) (a.rate * 0.002)) continue;
                if (rmsAt (st, len) < quiet) continue;
                out.push_back ({ st, len });
            }
            // too few hits for a pattern: random cuts as well
        }
        int tries = 0;
        while ((int) out.size() < (drums ? 8 : maxGrains / 2) && tries++ < 400)
        {
            const double secs = std::exp (juce::jmap (rnd.nextDouble(), std::log (minS), std::log (maxS)));
            const int len = juce::jlimit (16, n, (int) (secs * a.rate));
            const int st = len < n ? rnd.nextInt (n - len) : 0;
            if (rmsAt (st, len) < quiet) continue;
            // starts at a quiet point near where it fell (no click)
            int best = st;
            float lo = 1.0e9f;
            for (int i = st; i < juce::jmin (n - len, st + (int) (0.004 * a.rate)); ++i)
                if (std::abs (mono[(size_t) i]) < lo) { lo = std::abs (mono[(size_t) i]); best = i; }
            out.push_back ({ best, len });
        }
        if ((int) out.size() > maxGrains)
        {
            // the loudest ones
            for (auto& gr : out) gr.loud = rmsAt (gr.start, gr.length);
            std::sort (out.begin(), out.end(), [] (const Grain& x, const Grain& y) { return x.loud > y.loud; });
            out.resize ((size_t) maxGrains);
        }
        for (auto& gr : out)
        {
            measure (a, gr);
            gr.role = classify (gr, a.rate);
        }
        std::sort (out.begin(), out.end(), [] (const Grain& x, const Grain& y) { return x.start < y.start; });
        return out;
    }

    //==========================================================================
    // the grains of a lane that suit a role best (by score), at most `count`
    inline std::vector<int> pickGrains (const Lane& lane, int role, int count, juce::Random& rnd)
    {
        std::vector<std::pair<float, int>> sc;
        for (int i = 0; i < (int) lane.grains.size(); ++i)
        {
            const auto& g = lane.grains[(size_t) i];
            float s = 0.0f;
            switch (role)
            {
                case rLow:     s = g.low * 2.0f + g.punch * 0.2f; break;
                case rSnap:    s = g.flat * 2.0f + g.punch * 0.2f - g.low; break;
                case rTick:    s = g.high * 2.0f + g.punch * 0.15f - (float) (g.length / 44100.0); break;
                case rTexture: s = g.flat + (float) (g.length / 44100.0) * 0.3f; break;
                default:       s = (1.0f - g.flat) * 1.5f + (float) juce::jmin (1.0, g.length / 44100.0) * 0.5f; break;
            }
            s += g.loud * 0.5f + rnd.nextFloat() * 0.35f;
            sc.push_back ({ s, i });
        }
        std::sort (sc.begin(), sc.end(), [] (auto& x, auto& y) { return x.first > y.first; });
        std::vector<int> out;
        for (int i = 0; i < count && i < (int) sc.size(); ++i) out.push_back (sc[(size_t) i].second);
        return out;
    }

    inline float laneScore (const Lane& lane, int role)
    {
        float best = -1.0e9f;
        for (const auto& g : lane.grains)
        {
            float s = 0.0f;
            if (role == rLow) s = g.low * 2.0f + g.punch * 0.2f;
            else if (role == rSnap) s = g.flat * 2.0f + g.punch * 0.2f - g.low;
            else if (role == rTick) s = g.high * 2.0f + g.punch * 0.15f;
            else s = 1.0f - g.flat;
            best = juce::jmax (best, s);
        }
        return best;
    }

    //==========================================================================
    // The phrase: events on the lanes in `mask`, after the alignment chosen
    inline void align (std::vector<Lane>& lanes, int count, const Settings& s, juce::Random& rnd, std::uint32_t mask = 0xffffffu)
    {
        const double loop = s.loopBeats();
        const int steps = s.bars * 16;              // sixteenths
        const float dens = juce::jlimit (0.0f, 1.0f, s.density);
        const float whim = juce::jlimit (0.0f, 1.0f, s.whimsy);

        // how many lanes play: busier lane sets thin out each lane
        int filled = 0;
        for (int i = 0; i < count; ++i) if (! lanes[(size_t) i].grains.empty()) ++filled;
        const float thin = 1.0f / std::sqrt (juce::jmax (1.0f, (float) filled / 6.0f));

        // Drum Focus: the lanes that do the kick, the snare and the hats
        int kickLane = -1, snareLane = -1, hatLane = -1;
        int pattern = rnd.nextInt (3);
        if (s.align == aDrums)
        {
            auto best = [&] (int role, std::initializer_list<int> not_)
            {
                int b = -1; float bs = -1.0e9f;
                for (int i = 0; i < count; ++i)
                {
                    if (lanes[(size_t) i].grains.empty()) continue;
                    bool skip = false;
                    for (int x : not_) if (x == i) skip = true;
                    if (skip) continue;
                    const float sc = laneScore (lanes[(size_t) i], role) + (lanes[(size_t) i].drums ? 0.5f : 0.0f);
                    if (sc > bs) { bs = sc; b = i; }
                }
                return b;
            };
            kickLane = best (rLow, {});
            snareLane = best (rSnap, { kickLane });
            hatLane = best (rTick, { kickLane, snareLane });
        }

        // Equal Lengths: one unit for every lane
        const double equalUnit = rnd.nextBool() ? 0.5 : (rnd.nextFloat() < 0.3f ? 1.0 : 0.25);
        // Chord Focus: one rhythm of chord changes, shared
        std::vector<double> chordTimes;
        {
            double t = 0.0;
            while (t < loop - 1.0e-6)
            {
                chordTimes.push_back (t);
                const double lens[] = { 2.0, 4.0, 4.0, 8.0 };
                t += lens[rnd.nextInt (4)];
            }
        }

        for (int li = 0; li < count; ++li)
        {
            if (((mask >> li) & 1u) == 0) continue;
            auto& lane = lanes[(size_t) li];
            lane.events.clear();
            if (lane.grains.empty()) continue;

            auto addEv = [&] (double beat, double len, int grain, float gain)
            {
                if (beat < 0.0 || beat >= loop) return;
                Event e;
                e.beat = beat;
                e.length = juce::jmax (1.0 / 64.0, len);
                e.grain = juce::jlimit (0, (int) lane.grains.size() - 1, grain);
                e.gain = juce::jlimit (0.05f, 1.2f, gain);
                e.reverse = rnd.nextFloat() < whim * 0.12f;
                if (! lane.drums && rnd.nextFloat() < whim * 0.2f) e.semis = rnd.nextBool() ? 12 : -12;
                lane.events.push_back (e);
            };

            // a little motif of grains, played again and again, now and then another
            const int laneRole = s.align == aDrums ? (li == kickLane ? rLow : li == snareLane ? rSnap : li == hatLane ? rTick : rTonal)
                                : s.align == aClicks ? rTick
                                : s.align == aChords ? rTonal
                                : lane.drums ? (rnd.nextBool() ? rLow : rSnap)
                                : (int) rnd.nextInt (5);
            const auto motif = pickGrains (lane, laneRole, 1 + rnd.nextInt (3), rnd);
            int mi = 0;
            auto nextGrain = [&]
            {
                if (motif.empty()) return 0;
                if (rnd.nextFloat() < whim * 0.25f) return rnd.nextInt ((int) lane.grains.size());
                return motif[(size_t) (mi++ % (int) motif.size())];
            };
            const float p = juce::jlimit (0.02f, 0.95f, (0.15f + 0.7f * dens) * thin);

            switch (s.align)
            {
                case aEqual:
                {
                    const int per = (int) std::lround (equalUnit * 4.0);   // sixteenths
                    for (int st = 0; st < steps; st += per)
                        if (rnd.nextFloat() < p) addEv (st * 0.25, equalUnit, nextGrain(), st % 16 == 0 ? 1.0f : 0.8f);
                    break;
                }
                case aMultiples:
                {
                    const int periods[] = { 1, 2, 3, 4, 6, 8, 12, 16 };
                    const int per = periods[juce::jlimit (0, 7, (int) (rnd.nextFloat() * (4 + 4 * (1.0f - dens))) + (dens > 0.7f ? 0 : 1))];
                    const int off = rnd.nextInt (per);
                    const double len = per * 0.25 * (rnd.nextBool() ? 1.0 : 0.5);
                    for (int st = off; st < steps; st += per)
                        if (rnd.nextFloat() < juce::jmin (0.95f, p * 1.4f)) addEv (st * 0.25, len, nextGrain(), 0.75f + 0.25f * rnd.nextFloat());
                    break;
                }
                case aRandom:
                {
                    const int n = juce::jmax (1, (int) std::lround ((1.0f + 10.0f * dens) * s.bars * thin * (0.5f + rnd.nextFloat())));
                    for (int k = 0; k < n; ++k)
                    {
                        double b = rnd.nextDouble() * loop;
                        if (rnd.nextFloat() < 0.7f) b = std::floor (b * 8.0) / 8.0;
                        const double len = std::exp (juce::jmap (rnd.nextDouble(), std::log (0.125), std::log (4.0)));
                        addEv (b, len, nextGrain(), 0.5f + 0.5f * rnd.nextFloat());
                    }
                    break;
                }
                case aBeats:
                {
                    // on the beat, on the offbeat, or the sixteenth before / after
                    const int place = (li % 3 == 0) ? 0 : (li % 3 == 1) ? 2 : (rnd.nextBool() ? 3 : 1);
                    for (int st = place; st < steps; st += 4)
                        if (rnd.nextFloat() < juce::jmin (0.95f, p * 1.3f))
                            addEv (st * 0.25, place == 0 ? 0.5 : 0.25, nextGrain(), place == 0 ? 1.0f : 0.75f);
                    break;
                }
                case aClicks:
                {
                    const double unit = rnd.nextFloat() < 0.4f ? 0.125 : 0.25;
                    const int n = (int) std::lround (loop / unit);
                    for (int k = 0; k < n; ++k)
                        if (rnd.nextFloat() < p * 0.8f)
                            addEv (k * unit, unit * 0.5, nextGrain(), 0.4f + 0.6f * rnd.nextFloat());
                    break;
                }
                case aDrums:
                {
                    if (li == kickLane)
                    {
                        static const char* const kicks[] = { "x...x...x...x...", "x.....x...x.....", "x.........x....." };
                        for (int st = 0; st < steps; ++st)
                            if (kicks[pattern][st % 16] == 'x' || (rnd.nextFloat() < dens * 0.08f && st % 2 == 0))
                                addEv (st * 0.25, 0.5, nextGrain(), st % 16 == 0 ? 1.0f : 0.9f);
                    }
                    else if (li == snareLane)
                    {
                        static const char* const snares[] = { "....x.......x...", "....x.......x...", "........x......." };
                        for (int st = 0; st < steps; ++st)
                        {
                            if (snares[pattern][st % 16] == 'x') addEv (st * 0.25, 0.5, nextGrain(), 1.0f);
                            else if (rnd.nextFloat() < dens * 0.1f) addEv (st * 0.25, 0.25, nextGrain(), 0.3f);   // ghosts
                        }
                    }
                    else if (li == hatLane)
                    {
                        const int every = dens > 0.6f ? 1 : 2;
                        for (int st = 0; st < steps; st += every)
                            addEv (st * 0.25, 0.25, nextGrain(), (st % 4 == 2) ? 0.9f : 0.55f + 0.2f * rnd.nextFloat());
                    }
                    else if (lane.drums || rnd.nextFloat() < 0.5f)
                    {
                        for (int st = 0; st < steps; ++st)
                            if (rnd.nextFloat() < p * 0.25f) addEv (st * 0.25, 0.25, nextGrain(), 0.5f + 0.4f * rnd.nextFloat());
                    }
                    else
                    {
                        // a long sound under the beat now and then
                        for (int b = 0; b < s.bars; ++b)
                            if (rnd.nextFloat() < 0.3f + 0.4f * dens) addEv (b * 4.0, 4.0, nextGrain(), 0.45f);
                    }
                    break;
                }
                case aChords:
                default:
                {
                    if (lane.drums)
                    {
                        for (int st = 0; st < steps; st += 8)
                            if (rnd.nextFloat() < p * 0.4f) addEv (st * 0.25, 0.5, nextGrain(), 0.45f);
                        break;
                    }
                    const int oct = rnd.nextFloat() < 0.25f ? (rnd.nextBool() ? 12 : -12) : 0;
                    for (size_t c = 0; c < chordTimes.size(); ++c)
                    {
                        if (rnd.nextFloat() > 0.35f + 0.6f * dens) continue;
                        const double end = c + 1 < chordTimes.size() ? chordTimes[c + 1] : loop;
                        addEv (chordTimes[c], end - chordTimes[c], nextGrain(), 0.7f);
                        auto& e = lane.events.back();
                        e.semis = oct;
                        e.reverse = false;
                        e.fadeIn = 0.03f + 0.15f * rnd.nextFloat();
                        e.fadeOut = 0.12f + 0.3f * rnd.nextFloat();
                    }
                    break;
                }
            }
            // a lane left silent by chance still says something once
            if (lane.events.empty() && rnd.nextFloat() < 0.6f)
                addEv (std::floor (rnd.nextDouble() * loop * 2.0) / 2.0, 1.0, nextGrain(), 0.6f);
            std::sort (lane.events.begin(), lane.events.end(), [] (const Event& x, const Event& y) { return x.beat < y.beat; });
        }
    }

    //==========================================================================
    // a whimsical filter or shape for a lane
    inline Shape randomShape (const Settings& s, bool drums, juce::Random& rnd)
    {
        Shape sh;
        const float whim = juce::jlimit (0.0f, 1.0f, s.whimsy);
        if (rnd.nextFloat() > 0.2f + 0.8f * whim) { sh.kind = 0; return sh; }
        if (s.focus == fCozy)
        {
            const int cozy[] = { 1, 1, 4, 4, 3, 8 };
            sh.kind = cozy[rnd.nextInt (6)];
        }
        else
            sh.kind = 1 + rnd.nextInt (8);
        if (drums && sh.kind == 6 && rnd.nextBool()) sh.kind = 7;
        sh.amount = (0.25f + 0.75f * rnd.nextFloat()) * (0.4f + 0.6f * whim);
        sh.base = s.focus == fCozy ? 0.25f + 0.25f * rnd.nextFloat() : 0.2f + 0.7f * rnd.nextFloat();
        sh.reso = 0.1f + 0.6f * rnd.nextFloat();
        const int cyc[] = { 1, 1, 2, 2, 3, 4, 8 };
        sh.cycles = cyc[rnd.nextInt (7)] * juce::jmax (1, s.bars / 2);
        sh.mix = 0.6f + 0.4f * rnd.nextFloat();
        for (auto& v : sh.vol) v = rnd.nextFloat();
        sh.rootHz = (float) (440.0 * std::pow (2.0, (s.root + 48 - 69) / 12.0)) * (rnd.nextBool() ? 1.0f : 2.0f);
        return sh;
    }

    // the random-volume LFO: smooth through the vol table, round the loop
    inline float volAt (const Shape& sh, double phase01)
    {
        const double x = (phase01 - std::floor (phase01)) * (double) sh.vol.size();
        const int i = (int) x;
        const float f = (float) (x - i);
        const float a = sh.vol[(size_t) (i % (int) sh.vol.size())], b = sh.vol[(size_t) ((i + 1) % (int) sh.vol.size())];
        const float w = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * f);
        return a + (b - a) * w;
    }

    struct ShapeState
    {
        float ic1[2] {}, ic2[2] {}, ic3[2] {}, ic4[2] {};   // two state-variable filters per channel
        std::vector<float> delay[2];
        int dpos { 0 };
        float held[2] {};
        float holdCount { 0 };
        void reset (double sr)
        {
            for (int c = 0; c < 2; ++c) { ic1[c] = ic2[c] = ic3[c] = ic4[c] = held[c] = 0.0f; delay[c].assign ((size_t) (sr * 0.06) + 4, 0.0f); }
            dpos = 0; holdCount = 0;
        }
    };

    // one Simper state-variable filter step: returns { low, band, high }
    struct Svf3 { float lp, bp, hp; };
    inline Svf3 svf (float v0, float& a, float& b, float g, float k)
    {
        const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
        const float v3 = v0 - b;
        const float v1 = a1 * a + a2 * v3;
        const float v2 = b + a2 * a + a3 * v3;
        a = 2.0f * v1 - a;
        b = 2.0f * v2 - b;
        return { v2, v1, v0 - k * v1 - v2 };
    }

    // the shape over a stretch of the loop: phase01 where it starts (0..1 of the loop),
    // inc per sample; volOverride >= 0 replaces the random-volume LFO (live mode)
    inline void processShape (const Shape& sh, ShapeState& st, float* L, float* R, int n, double phase01, double inc,
                              double sr, float volOverride = -1.0f)
    {
        if (sh.kind == 0 || n <= 0) return;
        const juce::ScopedNoDenormals noDenormals;
        const float twoPi = juce::MathConstants<float>::twoPi;
        const int dlen = (int) st.delay[0].size();
        // the filters' coefficients move every 16 samples
        float g = 0.1f, g1 = 0.1f, g2 = 0.1f, lfo = 0.0f, depth = 0.0f;
        const float gl = std::tan (juce::MathConstants<float>::pi * 5500.0f / (float) sr);
        for (int i = 0; i < n; ++i)
        {
            const bool newCoeffs = (i & 15) == 0;
            const double ph = phase01 + inc * i;
            if (newCoeffs)
            {
                lfo = std::sin (twoPi * (float) (ph * sh.cycles));
                depth = sh.amount * (volOverride >= 0.0f ? volOverride : volAt (sh, ph));
            }
            float* chans[2] = { L + i, R + i };
            switch (sh.kind)
            {
                case 1: case 2: case 7: case 8:
                {
                    if (newCoeffs)
                    {
                        float hz;
                        if (sh.kind == 7)
                        {
                            const double saw = std::fmod (ph * sh.cycles, 1.0);
                            hz = 40.0f * std::pow (2.0f, (float) (saw * (1.0 + 4.5 * depth)));
                        }
                        else
                            hz = 120.0f * std::pow (2.0f, sh.base * 6.5f + lfo * depth * 3.0f);
                        hz = juce::jlimit (25.0f, (float) (sr * 0.45), hz);
                        g = std::tan (juce::MathConstants<float>::pi * hz / (float) sr);
                        if (sh.kind == 8)
                        {
                            // two formants drifting between vowels
                            const float f1 = juce::jlimit (150.0f, 1200.0f, 500.0f * std::pow (2.0f, lfo * depth * 1.2f));
                            const float f2 = juce::jlimit (600.0f, 3500.0f, 1600.0f * std::pow (2.0f, -lfo * depth * 0.9f));
                            g1 = std::tan (juce::MathConstants<float>::pi * f1 / (float) sr);
                            g2 = std::tan (juce::MathConstants<float>::pi * f2 / (float) sr);
                        }
                    }
                    const float k = sh.kind == 2 ? 2.0f - 1.9f * sh.reso : 2.0f - 1.6f * sh.reso;
                    for (int c = 0; c < 2; ++c)
                    {
                        const float x = *chans[c];
                        float y;
                        if (sh.kind == 8)
                            y = 0.7f * (svf (x, st.ic1[c], st.ic2[c], g1, 0.35f).bp + 0.7f * svf (x, st.ic3[c], st.ic4[c], g2, 0.45f).bp);
                        else
                        {
                            const auto o = svf (x, st.ic1[c], st.ic2[c], g, k);
                            y = sh.kind == 1 ? o.lp : sh.kind == 2 ? o.bp * (1.0f + sh.reso) : o.hp;
                        }
                        *chans[c] = x + (y - x) * sh.mix;
                    }
                    break;
                }
                case 3:
                {
                    // smoothed: the control steps every 16 samples
                    st.held[0] += (1.0f - depth * (0.5f + 0.5f * lfo) - st.held[0]) * 0.02f;
                    *chans[0] *= st.held[0]; *chans[1] *= st.held[0];
                    break;
                }
                case 4:
                {
                    st.holdCount += (3.0f + 4.0f * (1.0f + lfo * depth) - st.holdCount) * 0.01f;
                    const float ms = st.holdCount;
                    const float d = juce::jlimit (1.0f, (float) dlen - 2.0f, ms * 0.001f * (float) sr);
                    for (int c = 0; c < 2; ++c)
                    {
                        st.delay[c][(size_t) st.dpos] = *chans[c];
                        float rp = (float) st.dpos - d;
                        while (rp < 0) rp += (float) dlen;
                        const int i0 = (int) rp;
                        const float fr = rp - (float) i0;
                        const float y = st.delay[c][(size_t) i0] * (1.0f - fr) + st.delay[c][(size_t) ((i0 + 1) % dlen)] * fr;
                        // and a soft top
                        *chans[c] = svf (y, st.ic1[c], st.ic2[c], gl, 1.4f).lp;
                    }
                    st.dpos = (st.dpos + 1) % dlen;
                    break;
                }
                case 5:
                {
                    const float hold = 1.0f + 10.0f * depth * (0.5f + 0.5f * lfo);
                    st.holdCount -= 1.0f;
                    if (st.holdCount <= 0.0f)
                    {
                        st.holdCount += hold;
                        const float q = std::exp2 (11.0f - 5.0f * depth);
                        for (int c = 0; c < 2; ++c) st.held[c] = std::round (*chans[c] * q) / q;
                    }
                    for (int c = 0; c < 2; ++c) *chans[c] = *chans[c] + (st.held[c] - *chans[c]) * sh.mix;
                    break;
                }
                case 6:
                {
                    const float d = juce::jlimit (2.0f, (float) dlen - 2.0f, (float) sr / sh.rootHz * (1.0f + 0.01f * lfo * depth));
                    const float fb = 0.45f + 0.4f * sh.reso;
                    for (int c = 0; c < 2; ++c)
                    {
                        float rp = (float) st.dpos - d;
                        while (rp < 0) rp += (float) dlen;
                        const int i0 = (int) rp;
                        const float fr = rp - (float) i0;
                        const float y = st.delay[c][(size_t) i0] * (1.0f - fr) + st.delay[c][(size_t) ((i0 + 1) % dlen)] * fr;
                        const float in = *chans[c] + y * fb;
                        st.delay[c][(size_t) st.dpos] = in / (1.0f + std::abs (in) * 0.3f);
                        *chans[c] = *chans[c] + y * (0.25f + 0.35f * depth);
                    }
                    st.dpos = (st.dpos + 1) % dlen;
                    break;
                }
                default: break;
            }
        }
    }

    //==========================================================================
    inline double swungBeat (double beat, float swing)
    {
        const double six = beat * 4.0;
        const double frac = six - std::floor (six + 1.0e-9);
        const bool odd = ((int) std::floor (six + 1.0e-9)) % 2 == 1;
        return (odd && frac < 1.0e-6) ? beat + swing * (1.0 / 12.0) : beat;
    }

    // one event's sound added into out (L, R from `offset` in the event, `n` samples);
    // ratio = how fast the grain is read (pitch and rate together)
    inline void renderEvent (const Lane& lane, const Event& e, double sr, double bpm, int offset, int n, float* L, float* R)
    {
        if (lane.audio == nullptr || e.grain < 0 || e.grain >= (int) lane.grains.size()) return;
        const auto& a = *lane.audio;
        const auto& g = lane.grains[(size_t) e.grain];
        const double ratio = a.rate / sr * std::pow (2.0, e.semis / 12.0);
        const int evLen = juce::jmax (1, (int) std::floor (juce::jmin (e.length * 60.0 / bpm * sr, (g.length - 1) / ratio)));
        const int fi = juce::jmax (1, (int) (e.fadeIn * sr)), fo = juce::jmax (1, juce::jmin (evLen / 2, (int) (e.fadeOut * sr)));
        const int st = juce::jmax (0, offset), en = juce::jmin (evLen, offset + n);
        const bool stereo = ! a.r.empty();
        for (int i = st; i < en; ++i)
        {
            double pos = i * ratio;
            if (e.reverse) pos = (g.length - 1) - pos;
            const int i0 = juce::jlimit (0, g.length - 2, (int) pos);
            const float fr = (float) (pos - i0);
            const int s0 = g.start + i0;
            float env = e.gain;
            if (i < fi) env *= (float) i / fi;
            if (i > evLen - fo) env *= (float) (evLen - i) / fo;
            const float l = a.l[(size_t) s0] + (a.l[(size_t) s0 + 1] - a.l[(size_t) s0]) * fr;
            const float r = stereo ? a.r[(size_t) s0] + (a.r[(size_t) s0 + 1] - a.r[(size_t) s0]) * fr : l;
            L[i - offset] += l * env;
            R[i - offset] += r * env;
        }
    }

    inline int eventSamples (const Lane& lane, const Event& e, double sr, double bpm)
    {
        if (lane.audio == nullptr || e.grain < 0 || e.grain >= (int) lane.grains.size()) return 0;
        const auto& g = lane.grains[(size_t) e.grain];
        const double ratio = lane.audio->rate / sr * std::pow (2.0, e.semis / 12.0);
        return juce::jmax (1, (int) std::floor (juce::jmin (e.length * 60.0 / bpm * sr, (g.length - 1) / ratio)));
    }

    //==========================================================================
    // the lane's loop, shaped: L and R of the loop's length (events running past
    // the end come round to its start)
    struct Bounced
    {
        std::vector<float> l, r;
        double sr { 44100.0 }, bpm { 120.0 };
        float peak { 0.0f };
    };

    inline Bounced bounce (const Lane& lane, const Settings& s, double sr)
    {
        Bounced b;
        b.sr = sr;
        b.bpm = s.bpm;
        const int len = juce::jmax (16, (int) std::lround (s.loopBeats() * 60.0 / s.bpm * sr));
        b.l.assign ((size_t) len, 0.0f);
        b.r.assign ((size_t) len, 0.0f);
        if (lane.audio == nullptr || lane.events.empty()) return b;
        std::vector<float> tl, tr;
        for (const auto& e : lane.events)
        {
            const int n = eventSamples (lane, e, sr, s.bpm);
            tl.assign ((size_t) n, 0.0f);
            tr.assign ((size_t) n, 0.0f);
            renderEvent (lane, e, sr, s.bpm, 0, n, tl.data(), tr.data());
            const int at = (int) std::lround (swungBeat (e.beat, s.swing) * 60.0 / s.bpm * sr);
            for (int i = 0; i < n; ++i)
            {
                const int p = (at + i) % len;
                b.l[(size_t) p] += tl[(size_t) i];
                b.r[(size_t) p] += tr[(size_t) i];
            }
        }
        if (lane.shape.kind != 0)
        {
            // twice round, the second kept: the filters' state carries over the loop's seam
            ShapeState st;
            st.reset (sr);
            std::vector<float> wl = b.l, wr = b.r;
            processShape (lane.shape, st, wl.data(), wr.data(), len, 0.0, 1.0 / len, sr);
            wl = b.l; wr = b.r;
            processShape (lane.shape, st, wl.data(), wr.data(), len, 0.0, 1.0 / len, sr);
            b.l = std::move (wl);
            b.r = std::move (wr);
        }
        for (int i = 0; i < len; ++i) b.peak = juce::jmax (b.peak, std::abs (b.l[(size_t) i]), std::abs (b.r[(size_t) i]));
        // a lane never louder than full scale on its own
        if (b.peak > 1.0f)
        {
            const float g = 0.98f / b.peak;
            for (auto& v : b.l) v *= g;
            for (auto& v : b.r) v *= g;
            b.peak = 0.98f;
        }
        return b;
    }

    //==========================================================================
    // the notes a synth lane is played with while it is recorded: a scale's
    // notes in a register that suits the sound, as single notes or chords

    inline std::vector<Note> performance (const Settings& s, const juce::String& category, bool chords, double seconds,
                                          juce::Random& rnd)
    {
        std::vector<Note> out;
        const double beat = 60.0 / s.bpm;
        int low = 60;
        const auto c = category.toLowerCase();
        if (c.contains ("bass") || c.contains ("303") || c.contains ("growl") || c.contains ("kick")) low = 36;
        else if (c.contains ("pad") || c.contains ("chord") || c.contains ("keys") || c.contains ("piano")) low = 48;
        else if (c.contains ("bell") || c.contains ("lead") || c.contains ("arp")) low = 60;
        const bool mellow = s.focus == fMellowPiano;
        double t = 0.05;
        int degree = 0;
        while (t < seconds - 0.5)
        {
            const double lens[] = { 0.25, 0.5, 1.0, 1.0, 2.0, 2.0, 4.0 };
            double len = lens[rnd.nextInt (7)] * (chords ? 2.0 : 1.0);
            if (mellow) len = juce::jmax (len, 1.0);
            len = juce::jmin (len * beat, seconds - 0.3 - t);
            if (len < 0.08) break;
            degree = juce::jlimit (-3, 9, degree + rnd.nextInt (7) - 3);
            const float vel = mellow ? 0.35f + 0.3f * rnd.nextFloat() : 0.55f + 0.4f * rnd.nextFloat();
            if (chords)
            {
                const int top = rnd.nextFloat() < 0.4f ? 4 : 3;
                for (int k = 0; k < top; ++k)
                    out.push_back ({ t + (mellow ? 0.012 * k : 0.0), len * 0.95, degreeNote (s.root, s.scale, degree + 2 * k, low), vel });
                if (rnd.nextFloat() < 0.5f) out.push_back ({ t, len * 0.95, degreeNote (s.root, s.scale, degree, low - 12), vel });
            }
            else
                out.push_back ({ t, len * (0.5 + 0.45 * rnd.nextFloat()), degreeNote (s.root, s.scale, degree, low), vel });
            // a rest now and then
            t += len + (rnd.nextFloat() < 0.25f ? beat * (rnd.nextBool() ? 0.5 : 1.0) : 0.0);
        }
        return out;
    }

    // a drum pattern for a pad kit, `seconds` long, from `baseNote`
    inline std::vector<Note> drumPerformance (const Settings& s, int baseNote, double seconds, juce::Random& rnd)
    {
        std::vector<Note> out;
        const double six = 60.0 / s.bpm / 4.0;
        const int kick = baseNote, snare = baseNote + 1 + rnd.nextInt (2), hat = baseNote + 2 + rnd.nextInt (6), perc = baseNote + 4 + rnd.nextInt (12);
        const char* const kicks[] = { "x...x...x...x...", "x.....x...x.....", "x..x..x...x..x.." };
        const int kp = rnd.nextInt (3);
        int step = 0;
        for (double t = 0.02; t < seconds - 0.3; t += six, ++step)
        {
            const int st = step % 16;
            if (kicks[kp][st] == 'x') out.push_back ({ t, six * 2, kick, 0.9f });
            if (st == 4 || st == 12) out.push_back ({ t, six * 2, snare, 0.85f });
            if (st % 2 == 0 || rnd.nextFloat() < 0.3f) out.push_back ({ t, six, hat, st % 4 == 2 ? 0.8f : 0.5f });
            if (rnd.nextFloat() < 0.12f) out.push_back ({ t, six, perc, 0.6f });
            // now and then a different sound of the kit
            if (rnd.nextFloat() < 0.05f) out.push_back ({ t, six, baseNote + rnd.nextInt (16), 0.7f });
        }
        return out;
    }
}
