#pragma once
//==============================================================================
// (7.5.0) The piano views' analysis and keyboard, shared by the Piano Periodogram and the Piano
// Spectrogram (and Aquanode Music's own).
//
// column(): the 88 keys (key 0 = A0, 27.5 Hz .. key 87 = C8), maxN points evenly from keyLo to keyHi
// (fractional keys), in dB. Only tones are shown: a spectral peak becomes a spike when its neighbouring
// bins agree on its reassigned frequency (one steady partial) and it stands well out of what is around
// it (noise's chance peaks do not); it lands at its reassigned frequency - between two keys when it is
// between them - as loud as the partial (its level read back through the window's own shape). The
// lowest octaves are measured with the longest windows (A0 and A#0 lie 1.6 Hz apart): below A2
// maxOrder, one order less each octave up to A4, above A4 maxOrder - 3 (never below minOrder).
//==============================================================================
#include <JuceHeader.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <vector>

namespace aquanode::piano
{
    // ---- the keyboard's geometry: positions in white-key widths ------------------------------------
    inline int pitchClass (int k) { return (k + 9) % 12; }   // (C = 0)
    inline bool isBlack (int k) { const int p = pitchClass (k); return p == 1 || p == 3 || p == 6 || p == 8 || p == 10; }
    inline juce::String noteName (int k)
    {
        static const char* n[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        return juce::String (n[pitchClass (k)]) + juce::String ((k + 9) / 12);
    }

    // each key's centre: a white key's middle, a black key on the line between its two white neighbours
    inline const std::array<float, 88>& centres()
    {
        static const std::array<float, 88> c = []
        {
            std::array<float, 88> a {};
            int white = -1;
            for (int k = 0; k < 88; ++k)
            {
                if (! isBlack (k)) { ++white; a[(size_t) k] = (float) white + 0.5f; }
                else a[(size_t) k] = (float) white + 1.0f;
            }
            return a;
        }();
        return c;
    }

    // where a fractional key lies (between two keys: between their centres)
    inline float cx (float key)
    {
        const auto& c = centres();
        if (key <= 0.0f) return c[0] + key * 0.5f;
        if (key >= 87.0f) return c[87] + (key - 87.0f) * 0.5f;
        const int k = (int) std::floor (key);
        return c[(size_t) k] + (c[(size_t) k + 1] - c[(size_t) k]) * (key - (float) k);
    }

    // the part shown: keys lo .. hi across a width w starting at x0
    struct KeyView
    {
        float lo, hi, x0, w;
        float u0() const { return cx (lo) - 0.6f; }
        float u1() const { return cx (hi) + 0.6f; }
        float x (float u) const { return x0 + (u - u0()) / (u1() - u0()) * w; }
        float xKey (float key) const { return x (cx (key)); }
        float whiteWidth() const { return w / (u1() - u0()); }
    };

    // the keys in area; lit (88 values, 0..1) tints the ones that sound with accent
    inline void drawKeyboard (juce::Graphics& g, juce::Rectangle<float> area, const KeyView& v, const float* lit, juce::Colour accent)
    {
        // (7.5.0) a keyboard that sits on the dark cards: soft grey-white keys with a little shade at the
        // foot, near-black ones with a sheen, the sounding ones in the accent
        const auto white = juce::Colour (0xffd6dbe2), whiteFoot = juce::Colour (0xffa9b1bc);
        const auto black = juce::Colour (0xff1b1f25), blackFoot = juce::Colour (0xff07080a);
        const auto& c = centres();
        const float top = area.getY(), h = area.getHeight();
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (area.toNearestInt());
        for (int k = 0; k < 88; ++k)
        {
            if (isBlack (k)) continue;
            const float x0 = v.x (c[(size_t) k] - 0.5f) + 0.5f, x1 = v.x (c[(size_t) k] + 0.5f) - 0.5f;
            if (x1 < area.getX() || x0 > area.getRight()) continue;
            const float l = juce::jlimit (0.0f, 1.0f, lit[k]);
            g.setGradientFill (juce::ColourGradient (white.interpolatedWith (accent, l * 0.8f), 0.0f, top,
                                                     whiteFoot.interpolatedWith (accent, l * 0.9f), 0.0f, top + h, false));
            g.fillRoundedRectangle (x0, top - 3.0f, x1 - x0, h + 3.0f, 2.5f);
        }
        for (int k = 0; k < 88; ++k)
        {
            if (! isBlack (k)) continue;
            const float x0 = v.x (c[(size_t) k] - 0.29f), x1 = v.x (c[(size_t) k] + 0.29f);
            if (x1 < area.getX() || x0 > area.getRight()) continue;
            const float l = juce::jlimit (0.0f, 1.0f, lit[k]);
            g.setGradientFill (juce::ColourGradient (black.interpolatedWith (accent, l * 0.9f), 0.0f, top,
                                                     blackFoot.interpolatedWith (accent, l * 0.7f), 0.0f, top + h * 0.6f, false));
            g.fillRoundedRectangle (x0, top - 3.0f, x1 - x0, h * 0.6f + 3.0f, 2.0f);
        }
    }

    // which keys light up: each key as loud as the tones within a third of a semitone of it
    inline void litKeys (const float* db, int n, float lo, float hi, float floorDb, float* lit)
    {
        std::fill (lit, lit + 88, 0.0f);
        for (int i = 0; i < n; ++i)
        {
            const float v = db[i];
            if (v <= floorDb) continue;
            const float key = lo + (float) i * (hi - lo) / (float) (n - 1);
            const int k = (int) std::lround (key);
            if (k < 0 || k > 87 || std::abs (key - (float) k) > 0.33f) continue;
            lit[k] = juce::jmax (lit[k], juce::jlimit (0.0f, 1.0f, (v - floorDb) / -floorDb));
        }
    }

    // one step of a Smoothing: each point's power follows what comes in over tau seconds, in dB
    inline void smooth (const float* fresh, float* pow, float* out, int n, float tau, float dt)
    {
        const float k = tau <= 0.002f ? 1.0f : 1.0f - std::exp (-dt / tau);
        for (int i = 0; i < n; ++i)
        {
            const float pw = fresh[i] <= -119.0f ? 0.0f : std::pow (10.0f, fresh[i] / 10.0f);
            pow[i] += k * (pw - pow[i]);
            out[i] = pow[i] <= 1.0e-12f ? -120.0f : 10.0f * std::log10 (pow[i]);
        }
    }

    // ---- the analysis ---------------------------------------------------------------------------------
    namespace detail
    {
        struct Res
        {
            int order { 0 };
            std::unique_ptr<juce::dsp::FFT> fft;
            std::vector<float> h, dh, fh, fd;
            double wsum { 0.0 };
            void prepare (int o)
            {
                if (order == o) return;
                order = o;
                const int n = 1 << o;
                fft = std::make_unique<juce::dsp::FFT> (o);
                h.resize ((size_t) n); dh.resize ((size_t) n);
                fh.assign ((size_t) n * 2, 0.0f); fd.assign ((size_t) n * 2, 0.0f);
                wsum = 0.0;
                for (int i = 0; i < n; ++i)
                {
                    const double a = juce::MathConstants<double>::twoPi * i / (n - 1);
                    h[(size_t) i]  = (float) (0.5 - 0.5 * std::cos (a));
                    dh[(size_t) i] = (float) (juce::MathConstants<double>::pi / (n - 1) * std::sin (a));
                    wsum += h[(size_t) i];
                }
            }
        };

        // the Hann window's response d bins away from a partial, against its peak
        inline double hannGain (double d)
        {
            d = std::abs (d);
            if (d < 1.0e-6) return 1.0;
            if (std::abs (d - 1.0) < 1.0e-6) return 0.5;
            const double pd = juce::MathConstants<double>::pi * d;
            return std::abs (std::sin (pd) / pd / (1.0 - d * d));
        }
    }

    // x: the newest (1 << maxOrder) samples, oldest first
    inline void column (const float* x, int maxOrder, double sr, float* out, int maxN, double keyLo, double keyHi,
                        int minOrder = 11, bool centred = false)
    {
        static thread_local detail::Res res[4];
        static thread_local std::vector<double> acc;
        acc.assign ((size_t) maxN, 0.0);
        const double span = juce::jmax (1.0e-3, keyHi - keyLo);
        const int total = 1 << maxOrder;
        // the bands of keys and their windows: below A2, A2 .. A3, A3 .. A4, above A4 (the borders lie
        // between two notes, so a note's partial is never counted twice)
        const double edges[5] = { -100.0, 23.5, 35.5, 47.5, 200.0 };
        for (int band = 0; band < 4; ++band)
        {
            const double kLo = juce::jmax (edges[band], keyLo - 0.5), kHi = juce::jmin (edges[band + 1], keyHi + 0.5);
            if (kHi <= kLo) continue;
            auto& r = res[band];
            r.prepare (juce::jmax (minOrder, maxOrder - band));
            const int n = 1 << r.order;
            const float* xs = x + (centred ? (total - n) / 2 : total - n);
            for (int i = 0; i < n; ++i)
            {
                r.fh[(size_t) i] = xs[i] * r.h[(size_t) i];
                r.fd[(size_t) i] = xs[i] * r.dh[(size_t) i];
            }
            std::fill (r.fh.begin() + n, r.fh.end(), 0.0f);
            std::fill (r.fd.begin() + n, r.fd.end(), 0.0f);
            r.fft->performRealOnlyForwardTransform (r.fh.data(), true);
            r.fft->performRealOnlyForwardTransform (r.fd.data(), true);

            const double binHz = sr / n;
            const int bins = n / 2;
            auto pw = [&] (int b) { const double re = r.fh[(size_t) 2 * b], im = r.fh[(size_t) 2 * b + 1]; return re * re + im * im; };
            auto dkOf = [&] (int b, double p)   // a bin's instantaneous frequency, in bins from the bin
            {
                const double re = r.fh[(size_t) 2 * b], im = r.fh[(size_t) 2 * b + 1];
                const double dre = r.fd[(size_t) 2 * b], dim = r.fd[(size_t) 2 * b + 1];
                return -(dim * re - dre * im) / p * n / juce::MathConstants<double>::twoPi;
            };
            const double fLo = 27.5 * std::exp2 (kLo / 12.0), fHi = 27.5 * std::exp2 (kHi / 12.0);
            const int b0 = juce::jmax (2, (int) std::floor (fLo / binHz) - 2);
            const int b1 = juce::jmin (bins - 3, (int) std::ceil (fHi / binHz) + 2);
            const double ampNorm = 2.0 / juce::jmax (1.0, r.wsum);
            for (int b = b0; b <= b1; ++b)
            {
                const double p = pw (b);
                if (p < 1.0e-16 || p <= pw (b - 1) || p < pw (b + 1)) continue;   // a peak
                const double dk = dkOf (b, p);
                if (std::abs (dk) > 0.6) continue;                                  // it is where it says
                const double here = b + dk;
                bool steady = true;   // its neighbours point at the same frequency
                for (int j : { b - 1, b + 1 })
                {
                    const double pj = pw (j);
                    if (pj > 0.1 * p && std::abs (j + dkOf (j, pj) - here) > 0.35) { steady = false; break; }
                }
                if (! steady) continue;
                {
                    // and it stands well out of what is around it
                    double around[12];
                    int m = 0;
                    for (int k = 3; k <= 8; ++k) { around[m++] = pw (juce::jmax (0, b - k)); around[m++] = pw (juce::jmin (bins - 1, b + k)); }
                    std::nth_element (around, around + m / 2, around + m);
                    if (p < 12.0 * around[m / 2]) continue;
                }
                const double f = here * binHz;
                if (f <= 0.0) continue;
                const double key = 12.0 * std::log2 (f / 27.5);
                if (key < kLo || key >= kHi) continue;
                const double amp = std::sqrt (p) * ampNorm / detail::hannGain (dk);
                if (amp < 1.0e-4) continue;
                const long idx = std::lround ((key - keyLo) / span * (maxN - 1));
                if (idx >= 0 && idx < maxN) acc[(size_t) idx] += amp * amp;
            }
        }
        for (int i = 0; i < maxN; ++i)
            out[i] = acc[(size_t) i] > 0.0 ? (float) (10.0 * std::log10 (acc[(size_t) i])) : -120.0f;
    }

    // the longest window for a quality (0 Fast, 1 Balanced, 2 Finest) at a sample rate: as 2^13 .. 2^15 at 44.1 / 48 kHz
    inline int maxOrderFor (int quality, double sr)
    {
        return juce::jlimit (12, 16, 13 + juce::jlimit (0, 2, quality) + (sr > 60000.0 ? 1 : 0));
    }
}
