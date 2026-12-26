#pragma once
//==============================================================================
// DrumResynth - slicing a drum loop into its hits and resynthesizing a hit.
//
// findHits()  onsets where the loudness jumps and the spectrum changes, at
//             least 50 ms apart; a hit lasts until the next one (at most 2 s).
// analyse()   a hit taken apart by a short STFT (1024 points, 128 hop):
//               partials  spectral peaks tracked from frame to frame (each a
//                         frequency and a level per frame);
//               noise     what is left once the peaks are taken out, as the
//                         level of 32 bands per frame;
//               attack    the first milliseconds of the hit as it was.
// render()    the hit back from that: the partials as sines, the noise as
//             random-phase spectra shaped by the bands (overlap-added), the
//             attack on top - retuned, stretched or shortened in time, tilted,
//             each part at its own level, and blended with the hit itself.
//==============================================================================
#include <JuceHeader.h>
#include <algorithm>
#include <cmath>
#include <vector>

namespace aquanode::drumresynth
{
    constexpr int kOrder = 10, kN = 1 << kOrder, kHop = 128, kBands = 32, kMaxPeaks = 48;

    struct Track
    {
        int start { 0 };                      // first frame
        std::vector<float> hz, amp;           // per frame from start
    };

    struct Model
    {
        double rate { 48000.0 };
        int frames { 0 };
        std::vector<Track> tracks;
        std::vector<std::array<float, kBands>> noise;   // band amplitude per frame
        std::vector<float> attackL, attackR;            // the first ms of the hit
        std::vector<float> srcL, srcR;                  // the hit itself
        float peak { 1.0f };
    };

    struct Mods
    {
        double pitch { 1.0 };     // frequency ratio
        double stretch { 1.0 };   // time: > 1 longer, < 1 shorter (and faded)
        double tone { 0.5 };      // 0 dark .. 1 bright
        double attack { 1.0 };    // the original attack's level (0 .. 2)
        double body { 1.0 };      // the partials' level (0 .. 2)
        double noise { 1.0 };     // the noise's level (0 .. 2)
        double resynth { 1.0 };   // 0 the hit itself .. 1 its resynthesis
    };

    inline const std::array<float, kBands + 1>& bandEdges()
    {
        static const auto e = []
        {
            std::array<float, kBands + 1> x {};
            for (int b = 0; b <= kBands; ++b) x[(size_t) b] = 30.0f * std::pow (18000.0f / 30.0f, (float) b / (float) kBands);
            return x;
        }();
        return e;
    }

    inline const std::vector<float>& hann()
    {
        static const auto w = []
        {
            std::vector<float> v ((size_t) kN);
            for (int i = 0; i < kN; ++i) v[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) kN);
            return v;
        }();
        return w;
    }

    //==========================================================================
    // the hits of a loop: sample positions where they start
    inline std::vector<int> findHits (const std::vector<float>& mono, double rate, float sensitivity)
    {
        std::vector<int> hits;
        const int n = (int) mono.size();
        if (n == 0) return hits;
        const float sens = juce::jlimit (0.0f, 1.0f, sensitivity);

        // loudness in short blocks (about 1.5 ms): of the whole sound, and of
        // its top (the difference from sample to sample), so a hat over a
        // ringing kick is heard as well
        const int blk = juce::jmax (16, (int) (0.0015 * rate));
        const int nb = (n + blk - 1) / blk;
        std::vector<float> rms ((size_t) nb, 0.0f), top ((size_t) nb, 0.0f);
        for (int b = 0; b < nb; ++b)
        {
            double e = 0.0, t = 0.0;
            const int a = b * blk, z = juce::jmin (n, a + blk);
            for (int i = a; i < z; ++i)
            {
                const double x = mono[(size_t) i], d = i > 0 ? x - mono[(size_t) i - 1] : 0.0;
                e += x * x;
                t += d * d;
            }
            rms[(size_t) b] = (float) std::sqrt (e / juce::jmax (1, z - a));
            top[(size_t) b] = (float) std::sqrt (t / juce::jmax (1, z - a));
        }
        float loudest = 1.0e-9f, loudestTop = 1.0e-9f;
        for (int b = 0; b < nb; ++b) { loudest = juce::jmax (loudest, rms[(size_t) b]); loudestTop = juce::jmax (loudestTop, top[(size_t) b]); }

        // spectral flux, short windows
        constexpr int order = 9, N = 1 << order, hop = 128;
        std::vector<float> flux ((size_t) (n / hop + 1), 0.0f);
        if (n >= N)
        {
            juce::dsp::FFT fft (order);
            std::vector<float> buf ((size_t) N * 2), prev ((size_t) N / 2 + 1, 0.0f), win ((size_t) N);
            for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) N);
            for (int pos = 0; pos + N <= n; pos += hop)
            {
                std::fill (buf.begin(), buf.end(), 0.0f);
                for (int i = 0; i < N; ++i) buf[(size_t) i] = mono[(size_t) (pos + i)] * win[(size_t) i];
                fft.performFrequencyOnlyForwardTransform (buf.data(), true);
                float f = 0.0f;
                for (int k = 1; k <= N / 2; ++k)
                {
                    const float m = std::log1p (1000.0f * buf[(size_t) k] / (float) N);
                    f += std::max (0.0f, m - prev[(size_t) k]);
                    prev[(size_t) k] = m;
                }
                // the frame centre is where its flux belongs
                const size_t at = (size_t) ((pos + N / 2) / hop);
                if (at < flux.size()) flux[at] = f;
            }
        }
        float fluxMax = 1.0e-9f;
        for (float v : flux) fluxMax = juce::jmax (fluxMax, v);

        // a hit: the loudness jumps over what came before, and (when there
        // is a spectrum to look at) something new turns up in it
        const float needRise = 1.2f + 1.8f * (1.0f - sens);            // x louder than before
        const float floorDb = std::pow (10.0f, (-46.0f + 30.0f * (1.0f - sens)) / 20.0f);
        const float needLevel = loudest * floorDb, needTop = loudestTop * floorDb;
        const float needFlux = fluxMax * (0.01f + 0.09f * (1.0f - sens));
        const int lookBack = juce::jmax (2, (int) (0.012 * rate / blk));
        const int lookAhead = juce::jmax (1, (int) (0.004 * rate / blk));
        const int minGap = juce::jmax (1, (int) (0.05 * rate / blk));
        int last = -minGap;
        for (int b = 1; b < nb; ++b)
        {
            auto rises = [&] (const std::vector<float>& v, float need)
            {
                float before = 0.0f, after = 0.0f;
                for (int j = juce::jmax (0, b - lookBack); j < b; ++j) before = juce::jmax (before, v[(size_t) j]);
                for (int j = b; j < juce::jmin (nb, b + lookAhead); ++j) after = juce::jmax (after, v[(size_t) j]);
                return after >= need && after >= before * needRise;
            };
            if (! rises (rms, needLevel) && ! rises (top, needTop)) continue;
            if (n >= N)
            {
                float f = 0.0f;
                const int c = b * blk / hop;
                for (int j = juce::jmax (0, c - 2); j <= juce::jmin ((int) flux.size() - 1, c + 4); ++j) f = juce::jmax (f, flux[(size_t) j]);
                if (f < needFlux) continue;
            }
            if (b - last < minGap) continue;
            // the start: back to the quietest sample of the block before
            int best = b * blk;
            float lo = 1.0e9f;
            for (int i = juce::jmax (0, (b - 1) * blk); i <= juce::jmin (n - 1, b * blk); ++i)
                if (std::abs (mono[(size_t) i]) < lo) { lo = std::abs (mono[(size_t) i]); best = i; }
            hits.push_back (best);
            last = b;
        }
        if (hits.empty() || hits.front() > (int) (0.03 * rate)) hits.insert (hits.begin(), 0);
        else hits.front() = 0;
        return hits;
    }

    //==========================================================================
    inline Model analyse (const std::vector<float>& l, const std::vector<float>& r, double rate)
    {
        Model m;
        m.rate = rate;
        m.srcL = l;
        m.srcR = r;
        const int n = (int) l.size();
        std::vector<float> mono ((size_t) n);
        for (int i = 0; i < n; ++i) mono[(size_t) i] = r.empty() ? l[(size_t) i] : 0.5f * (l[(size_t) i] + r[(size_t) i]);
        float pk = 1.0e-6f;
        for (float v : mono) pk = std::max (pk, std::abs (v));
        m.peak = pk;

        // the attack: 6 ms, faded out over its second half
        const int att = juce::jmin (n, (int) (0.006 * rate));
        m.attackL.assign (l.begin(), l.begin() + att);
        if (! r.empty()) m.attackR.assign (r.begin(), r.begin() + att);

        juce::dsp::FFT fft (kOrder);
        const auto& w = hann();
        const auto& edges = bandEdges();
        const double binHz = rate / kN;
        std::vector<float> buf ((size_t) kN * 2);
        struct Live { int track; float hz; int missed; };
        std::vector<Live> live;
        const int frames = juce::jmax (1, (n + kHop - 1) / kHop);
        m.frames = frames;
        m.noise.assign ((size_t) frames, {});
        const float windowGain = 2.0f / (0.5f * (float) kN);   // a sine's amplitude from its peak bin
        for (int fr = 0; fr < frames; ++fr)
        {
            const int pos = fr * kHop - kN / 2;
            std::fill (buf.begin(), buf.end(), 0.0f);
            for (int i = 0; i < kN; ++i)
            {
                const int at = pos + i;
                if (at >= 0 && at < n) buf[(size_t) i] = mono[(size_t) at] * w[(size_t) i];
            }
            fft.performFrequencyOnlyForwardTransform (buf.data(), true);
            std::vector<float> mag (buf.begin(), buf.begin() + kN / 2 + 1);
            float frameMax = 1.0e-9f;
            for (float v : mag) frameMax = std::max (frameMax, v);

            // peaks: local maxima within 60 dB of the frame's loudest, the strongest first
            struct Peak { float hz, amp; int bin; };
            std::vector<Peak> peaks;
            for (int k = 2; k < kN / 2 - 1; ++k)
                if (mag[(size_t) k] > mag[(size_t) (k - 1)] && mag[(size_t) k] >= mag[(size_t) (k + 1)] && mag[(size_t) k] > frameMax * 0.001f)
                {
                    const float a = std::log (mag[(size_t) (k - 1)] + 1e-12f), b = std::log (mag[(size_t) k] + 1e-12f), c = std::log (mag[(size_t) (k + 1)] + 1e-12f);
                    const float d = 0.5f * (a - c) / (a - 2.0f * b + c + 1e-12f);
                    const float amp = std::exp (b - 0.25f * (a - c) * d) * windowGain;
                    peaks.push_back ({ (float) ((k + d) * binHz), amp, k });
                }
            std::sort (peaks.begin(), peaks.end(), [] (const Peak& x, const Peak& y) { return x.amp > y.amp; });
            if ((int) peaks.size() > kMaxPeaks) peaks.resize ((size_t) kMaxPeaks);

            // tracking: each peak continues the nearest live track (within 3 %), else starts one
            std::vector<bool> used (live.size(), false);
            for (const auto& p : peaks)
            {
                int best = -1; float bestD = 0.03f;
                for (size_t t = 0; t < live.size(); ++t)
                {
                    if (used[t]) continue;
                    const float d = std::abs (p.hz - live[t].hz) / live[t].hz;
                    if (d < bestD) { bestD = d; best = (int) t; }
                }
                if (best >= 0)
                {
                    used[(size_t) best] = true;
                    auto& tr = m.tracks[(size_t) live[(size_t) best].track];
                    while ((int) tr.hz.size() < fr - tr.start) { tr.hz.push_back (tr.hz.back()); tr.amp.push_back (0.0f); }
                    tr.hz.push_back (p.hz); tr.amp.push_back (p.amp);
                    live[(size_t) best].hz = p.hz; live[(size_t) best].missed = 0;
                }
                else
                {
                    Track tr; tr.start = fr; tr.hz.push_back (p.hz); tr.amp.push_back (p.amp);
                    m.tracks.push_back (std::move (tr));
                    live.push_back ({ (int) m.tracks.size() - 1, p.hz, 0 });
                    used.push_back (true);
                }
            }
            for (size_t t = 0; t < live.size();)
            {
                if (! used[t] && ++live[t].missed > 2) { live.erase (live.begin() + (long) t); used.erase (used.begin() + (long) t); }
                else ++t;
            }

            // the noise: the spectrum with the peaks' lobes taken out, as band levels
            std::vector<float> res = mag;
            for (const auto& p : peaks)
                for (int k = juce::jmax (0, p.bin - 3); k <= juce::jmin (kN / 2, p.bin + 3); ++k)
                    res[(size_t) k] = std::min (res[(size_t) k], 0.5f * (mag[(size_t) juce::jmax (0, p.bin - 5)] + mag[(size_t) juce::jmin (kN / 2, p.bin + 5)]));
            for (int b = 0; b < kBands; ++b)
            {
                const int k0 = juce::jmax (1, (int) (edges[(size_t) b] / binHz)), k1 = juce::jmax (k0 + 1, (int) (edges[(size_t) (b + 1)] / binHz));
                double e = 0.0; int cnt = 0;
                for (int k = k0; k < k1 && k <= kN / 2; ++k) { e += (double) res[(size_t) k] * res[(size_t) k]; ++cnt; }
                m.noise[(size_t) fr][(size_t) b] = cnt > 0 ? (float) std::sqrt (e / cnt) : 0.0f;
            }
        }
        // drop tracks too short or too quiet to matter
        m.tracks.erase (std::remove_if (m.tracks.begin(), m.tracks.end(), [&] (const Track& t)
        {
            float mx = 0.0f;
            for (float a : t.amp) mx = std::max (mx, a);
            return t.hz.size() < 3 || mx < pk * 0.003f;
        }), m.tracks.end());
        return m;
    }

    //==========================================================================
    struct Sound { std::vector<float> l, r; bool stereo { false }; };

    inline Sound render (const Model& m, const Mods& mods, double sr)
    {
        Sound out;
        const int srcN = (int) m.srcL.size();
        if (srcN <= 0 || m.frames <= 0) return out;
        const double rateRatio = sr / m.rate;
        const double stretch = juce::jlimit (0.25, 4.0, mods.stretch);
        const double modelLen = (double) srcN * rateRatio * juce::jmax (1.0, stretch);
        int len = (int) (modelLen + 0.02 * sr);
        if (stretch < 1.0) len = juce::jmax (64, (int) ((double) srcN * rateRatio * stretch));
        out.l.assign ((size_t) len, 0.0f);
        const bool st = ! m.srcR.empty();
        out.stereo = st;
        if (st) out.r.assign ((size_t) len, 0.0f);

        const double framesPerOut = 1.0 / (kHop * rateRatio * juce::jmax (1.0, stretch));   // model frames per output sample
        const double pitch = juce::jlimit (0.125, 8.0, mods.pitch);
        const double nyq = sr * 0.45;

        // tilt: the partials and the noise bands weighted around 1 kHz
        auto tiltGain = [&] (double hz) { return std::pow (std::max (20.0, hz) / 1000.0, (mods.tone - 0.5) * 1.6); };

        std::vector<float> synth ((size_t) len, 0.0f);
        // partials
        if (mods.body > 0.0 && mods.resynth > 0.0)
            for (const auto& t : m.tracks)
            {
                double ph = 0.0;
                const int startOut = (int) (t.start / framesPerOut);
                const int count = (int) t.hz.size();
                std::vector<float> tg ((size_t) count);
                for (int k = 0; k < count; ++k) tg[(size_t) k] = (float) tiltGain (t.hz[(size_t) k] * pitch);
                for (int i = juce::jmax (0, startOut); i < len; ++i)
                {
                    const double f = (double) i * framesPerOut - t.start;
                    if (f >= count - 1) break;
                    const int k = juce::jmax (0, (int) f); const double fr = f - k;
                    const double hz = (t.hz[(size_t) k] + fr * (t.hz[(size_t) (k + 1)] - t.hz[(size_t) k])) * pitch;
                    if (hz >= nyq) continue;
                    const double a = t.amp[(size_t) k] + fr * (t.amp[(size_t) (k + 1)] - t.amp[(size_t) k]);
                    ph += hz / sr;
                    ph -= std::floor (ph);
                    synth[(size_t) i] += (float) (a * tg[(size_t) k] * std::sin (juce::MathConstants<double>::twoPi * ph) * mods.body);
                }
            }
        // noise: random-phase frames shaped by the band levels, overlap-added
        if (mods.noise > 0.0 && mods.resynth > 0.0)
        {
            juce::dsp::FFT fft (kOrder);
            const auto& w = hann();
            const auto& edges = bandEdges();
            juce::Random rng (0x5eedu);
            std::vector<float> buf ((size_t) kN * 2);
            const int outHop = kN / 4;
            const double binHz = sr / kN;
            // each bin's band (looked up at the source pitch) and its tilt
            std::vector<int> bandOf ((size_t) kN / 2, -1);
            std::vector<float> tiltOf ((size_t) kN / 2, 0.0f);
            for (int bin = 1; bin < kN / 2; ++bin)
            {
                const double srcHz = bin * binHz / pitch;
                if (srcHz < edges[0] || srcHz > edges[(size_t) kBands]) continue;
                int b = 0;
                while (b < kBands - 1 && srcHz > edges[(size_t) (b + 1)]) ++b;
                bandOf[(size_t) bin] = b;
                tiltOf[(size_t) bin] = (float) tiltGain (bin * binHz);
            }
            for (int pos = -kN / 2; pos < len; pos += outHop)
            {
                const double f = (double) (pos + kN / 2) * framesPerOut;
                if (f >= m.frames - 1) break;
                const int k = juce::jmax (0, (int) f); const double fr = f - k;
                std::fill (buf.begin(), buf.end(), 0.0f);
                for (int bin = 1; bin < kN / 2; ++bin)
                {
                    const int b = bandOf[(size_t) bin];
                    if (b < 0) continue;
                    const double lv = m.noise[(size_t) k][(size_t) b] + fr * (m.noise[(size_t) (k + 1)][(size_t) b] - m.noise[(size_t) k][(size_t) b]);
                    const double ang = rng.nextDouble() * juce::MathConstants<double>::twoPi;
                    const double g = lv * tiltOf[(size_t) bin] * mods.noise;
                    buf[(size_t) (2 * bin)] = (float) (g * std::cos (ang));
                    buf[(size_t) (2 * bin + 1)] = (float) (g * std::sin (ang));
                }
                // (a real signal: the upper half mirrored)
                for (int bin = 1; bin < kN / 2; ++bin)
                {
                    buf[(size_t) (2 * (kN - bin))] = buf[(size_t) (2 * bin)];
                    buf[(size_t) (2 * (kN - bin) + 1)] = -buf[(size_t) (2 * bin + 1)];
                }
                fft.performRealOnlyInverseTransform (buf.data());
                for (int i = 0; i < kN; ++i)
                {
                    const int at = pos + i;
                    if (at < 0 || at >= len) continue;
                    synth[(size_t) at] += buf[(size_t) i] * w[(size_t) i] * 1.3333f;   // (Hann-windowed analysis and synthesis, 4x overlap)
                }
            }
        }
        // the attack, retuned with the rest
        const int attN = (int) m.attackL.size();
        auto readSrc = [&] (const std::vector<float>& x, double p)
        {
            const int i = (int) p; const double f = p - i;
            if (i < 0 || i + 1 >= (int) x.size()) return 0.0;
            return (double) x[(size_t) i] + f * (x[(size_t) (i + 1)] - x[(size_t) i]);
        };
        const double srcStep = (1.0 / rateRatio) * pitch;
        for (int c = 0; c < (st ? 2 : 1); ++c)
        {
            auto& o = c == 0 ? out.l : out.r;
            const auto& src = c == 0 ? m.srcL : m.srcR;
            const auto& atk = c == 0 ? m.attackL : m.attackR;
            for (int i = 0; i < len; ++i)
            {
                double v = synth[(size_t) i] * mods.resynth;
                const double sp = i * srcStep;
                if (sp < attN && mods.resynth > 0.0)
                {
                    const double fade = sp < attN * 0.5 ? 1.0 : 1.0 - (sp - attN * 0.5) / (attN * 0.5);
                    v += readSrc (atk, sp) * fade * mods.attack * mods.resynth;
                }
                if (mods.resynth < 1.0) v += readSrc (src, sp) * (1.0 - mods.resynth);
                o[(size_t) i] = (float) v;
            }
        }
        // shortened: faded out at its new end; any length: a short fade at the very end
        const int fade = stretch < 1.0 ? juce::jmax (8, len / 3) : juce::jmax (8, (int) (0.01 * sr));
        for (int c = 0; c < (st ? 2 : 1); ++c)
        {
            auto& o = c == 0 ? out.l : out.r;
            for (int i = juce::jmax (0, len - fade); i < len; ++i)
                o[(size_t) i] *= (float) std::pow ((double) (len - i) / fade, stretch < 1.0 ? 2.0 : 1.0);
        }
        // the level of the hit itself
        float pk = 1.0e-6f;
        for (float v : out.l) pk = std::max (pk, std::abs (v));
        if (st) for (float v : out.r) pk = std::max (pk, std::abs (v));
        const float g = std::min (4.0f, m.peak / pk);
        for (auto& v : out.l) v *= g;
        if (st) for (auto& v : out.r) v *= g;
        return out;
    }
}
