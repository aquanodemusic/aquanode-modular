#pragma once

#include <JuceHeader.h>
#include <cmath>
#include <vector>

// (7.6.1) Paulstretch, the extreme time stretch of Nasca Octavian Paul (2006): long overlapping windows of the
// sound are taken apart into their frequencies, every phase is thrown away for a random one, and the windows are
// put back together further apart than they were taken. Written anew for the Paulstretch Sampler (which runs
// it to the end in the background) and Paulstretch Live (which runs it a little with every few samples: work()
// takes a share of the frame at a time, so a window of 65536 samples never costs more at once than a small one).
//
// Both channels go through one complex transform, left as its real and right as its imaginary part.
namespace aquanode::paul
{
    struct Shape
    {
        float pitch { 0.0f };                       // semitones
        float octaveDown { 0.0f }, octaveUp { 0.0f };   // how much of the sound an octave away is added, 0..1
        float spread { 0.0f };                      // 0..1: each frequency smeared over its neighbours
        float tonal { 0.0f };                       // -1 only the noise .. 0 all of it .. 1 only the tones
        float lowHz { 20.0f }, highHz { 20000.0f };
        float width { 1.0f };                       // 0: both channels' phases the same, 1: each its own
        float smooth { 0.0f };                      // 0..1: how much of the last frame stays in this one
    };

    class Frame
    {
    public:
        // room for windows of up to 2^most samples (not on the audio thread)
        void prepare (double rate, int most)
        {
            sampleRate = rate;
            mostLog = most;
            const size_t n = (size_t) 1 << most;
            re.assign (n, 0.0f); im.assign (n, 0.0f);
            cosT.resize (n / 2); sinT.resize (n / 2);
            for (size_t i = 0; i < n / 2; ++i)
            {
                const double a = 2.0 * juce::MathConstants<double>::pi * (double) i / (double) n;
                cosT[i] = (float) std::cos (a); sinT[i] = (float) std::sin (a);
            }
            // every size's window, one after the other: (1 - x^2) ^ 1.25
            windows.assign (2 * n, 0.0f);
            for (int l = 1; l <= most; ++l)
            {
                const int size = 1 << l;
                for (int i = 0; i < size; ++i)
                {
                    const double x = 2.0 * ((double) i + 0.5) / size - 1.0;
                    windows[(size_t) (size + i)] = (float) std::pow (1.0 - x * x, 1.25);
                }
            }
            for (auto& m : mag) m.assign (n / 2 + 1, 0.0f);
            for (auto& m : out) m.assign (n / 2 + 1, 0.0f);
            for (auto& m : kept) m.assign (n / 2 + 1, 0.0f);
            for (auto& t : tail) t.assign (n / 2, 0.0f);
            soft.assign (n / 2 + 1, 0.0f);
            setSize (juce::jmin (most, 14));
        }

        // a new size starts from nothing: the tail of the last window fades with the next one
        void setSize (int log)
        {
            sizeLog = juce::jlimit (6, mostLog, log);
            n = 1 << sizeLog; half = n / 2;
            reset();
        }
        void reset()
        {
            stage = idle; at = 0; flux = 0.0f; first = true;
            for (auto& m : kept) std::fill (m.begin(), m.end(), 0.0f);
            for (auto& t : tail) std::fill (t.begin(), t.end(), 0.0f);
        }

        int size() const { return n; }
        int hop() const { return half; }
        bool busy() const { return stage != idle; }
        // about how many units of work a frame is
        int totalWork() const { return n + n + half * sizeLog * 2 + 10 * half + n + n; }
        // how much more there was in the last window than in the one before it, 0 .. (1: as much again)
        float onset() const { return flux; }

        void begin (const Shape& s) { shape = s; stage = load; at = 0; ratio = std::exp2 (-s.pitch / 12.0f); }

        // Does up to `units` of the frame. read (i, l, r): sample i of the window. True when it is done: then
        // half a window of sound goes to left and right (hop() samples), the rest waits for the next frame.
        template <typename Read>
        bool work (int units, Read&& read, float* left, float* right)
        {
            while (units > 0 && stage != idle)
            {
                switch (stage)
                {
                    case load:
                    {
                        const float* w = windows.data() + n;
                        const int to = juce::jmin (n, at + units);
                        units -= to - at;
                        for (; at < to; ++at)
                        {
                            float l = 0.0f, r = 0.0f;
                            read (at, l, r);
                            re[(size_t) at] = l * w[at]; im[(size_t) at] = r * w[at];
                        }
                        if (at >= n) next (turn1);
                        break;
                    }
                    case turn1: case turn2:
                        if (reorder (units)) next (stage == turn1 ? pass1 : pass2);
                        break;
                    case pass1: case pass2:
                        if (butterflies (units)) { if (stage == pass1) { gained = lost = 0.0; next (measure); } else next (write); }
                        break;
                    case measure:
                    {
                        fuller[0] = fuller[1] = 1.0f;
                        // both channels' magnitudes, out of the one transform
                        const int to = juce::jmin (half, at + units);
                        units -= to - at;
                        for (; at < to; ++at)
                        {
                            if (at == 0) { mag[0][0] = mag[1][0] = 0.0f; continue; }
                            const size_t k = (size_t) at, m = (size_t) (n - at);
                            const float ar = 0.5f * (re[k] + re[m]), ai = 0.5f * (im[k] - im[m]), br = 0.5f * (im[k] + im[m]), bi = 0.5f * (re[m] - re[k]);
                            const float l = std::sqrt (ar * ar + ai * ai), r = std::sqrt (br * br + bi * bi);
                            const float more = l + r - mag[0][k] - mag[1][k];
                            if (more > 0.0f) gained += more;
                            lost += mag[0][k] + mag[1][k];
                            mag[0][k] = l; mag[1][k] = r;
                        }
                        if (at >= half)
                        {
                            flux = first ? 0.0f : (float) (gained / (lost + 1.0e-3 * n));
                            mag[0][(size_t) half] = mag[1][(size_t) half] = 0.0f;
                            next (std::abs (shape.tonal) > 0.004f ? tones1 : remap);
                            channel = 0;
                        }
                        break;
                    }
                    case tones1: case tones2:       // the spectrum's soft outline, up and then down
                        if (outline (units, mag[(size_t) channel], stage == tones1, 0.03f)) next (stage == tones1 ? tones2 : tones3);
                        break;
                    case tones3:
                    {
                        auto& m = mag[(size_t) channel];
                        const int to = juce::jmin (half, at + units);
                        units -= to - at;
                        const float t = std::abs (shape.tonal);
                        for (; at < to; ++at)
                        {
                            const float x = m[(size_t) at], s = 1.6f * soft[(size_t) at];
                            m[(size_t) at] = x + t * ((shape.tonal > 0.0f ? juce::jmax (0.0f, x - s) * 1.25f : juce::jmin (x, s * 0.8f)) - x);
                        }
                        if (at >= half) { if (channel == 0) { channel = 1; next (tones1); } else { channel = 0; next (remap); } }
                        break;
                    }
                    case remap:
                    {
                        // pitch and octaves: each frequency from where it comes; the band kept; last frame's share
                        const int to = juce::jmin (half, at + units);
                        units -= to - at;
                        const float hz = (float) (sampleRate / n);
                        const bool plain = std::abs (shape.pitch) < 0.001f && shape.octaveDown < 0.001f && shape.octaveUp < 0.001f;
                        // (a shifted peak covers more bins or fewer: its power stays; the sum of the octaves too)
                        const float even = std::sqrt (ratio / (1.0f + 2.0f * shape.octaveDown * shape.octaveDown + 0.5f * shape.octaveUp * shape.octaveUp));
                        for (; at < to; ++at)
                        {
                            const float f = (float) at * hz;
                            float g = 1.0f;
                            if (shape.lowHz > 21.0f) { const float q = f / shape.lowHz; g *= q >= 1.0f ? 1.0f : q * q * q; }
                            if (shape.highHz < 19900.0f) { const float q = shape.highHz / juce::jmax (1.0f, f); g *= q >= 1.0f ? 1.0f : q * q * q; }
                            for (int c = 0; c < 2; ++c)
                            {
                                const auto& m = mag[(size_t) c];
                                float x;
                                if (plain) x = m[(size_t) at];
                                else
                                {
                                    x = pick (m, (float) at * ratio);
                                    if (shape.octaveDown > 0.001f) x += shape.octaveDown * pick (m, (float) at * ratio * 2.0f);
                                    if (shape.octaveUp > 0.001f) x += shape.octaveUp * pick (m, (float) at * ratio * 0.5f);
                                    x *= even;
                                }
                                out[(size_t) c][(size_t) at] = x * g;
                            }
                        }
                        if (at >= half)
                        {
                            next (shape.spread > 0.004f ? spread1 : build);
                            channel = 0;
                        }
                        break;
                    }
                    case spread1: case spread2:
                        if (outline (units, out[(size_t) channel], stage == spread1, 0.0005f + 0.2f * shape.spread * shape.spread))
                            next (stage == spread1 ? spread2 : spread3);
                        break;
                    case spread3:
                    {
                        // smeared over many bins it would be quieter: as much power as before
                        auto& x = out[(size_t) channel];
                        if (at == 0) before = after = 0.0;
                        const int to = juce::jmin (half, at + units);
                        units -= to - at;
                        for (; at < to; ++at) { before += (double) x[(size_t) at] * x[(size_t) at]; after += (double) soft[(size_t) at] * soft[(size_t) at]; }
                        if (at >= half)
                        {
                            fuller[channel] = after > 1.0e-20 ? (float) juce::jmin (30.0, std::sqrt (before / after)) : 1.0f;
                            std::swap (soft, x);
                            if (channel == 0) { channel = 1; next (spread1); } else next (build);
                        }
                        break;
                    }
                    case build:
                    {
                        // new phases; left and right back into one spectrum
                        const int to = juce::jmin (half, at + units / 2 + 1);
                        units -= 2 * (to - at);
                        const float keep = first ? 0.0f : shape.smooth, turn = juce::MathConstants<float>::twoPi;
                        for (; at < to; ++at)
                        {
                            const size_t k = (size_t) at, m = (size_t) ((n - at) & (n - 1));
                            if (at == 0) { re[0] = im[0] = re[(size_t) half] = im[(size_t) half] = 0.0f; continue; }
                            float level[2];
                            for (int c = 0; c < 2; ++c)
                            {
                                auto& was = kept[(size_t) c][k];
                                was += (out[(size_t) c][k] * fuller[c] - was) * (1.0f - keep);
                                level[c] = was;
                            }
                            const float p = turn * random(), q = p + turn * shape.width * (random() - 0.5f);
                            const float ar = level[0] * std::cos (p), ai = level[0] * std::sin (p), br = level[1] * std::cos (q), bi = level[1] * std::sin (q);
                            // (A + iB at k, and its mirror at n - k; the sign of the sine turned: the way back is the way there)
                            re[k] = ar - bi; im[k] = -(ai + br);
                            re[m] = ar + bi; im[m] = -(br - ai);
                        }
                        if (at >= half) next (turn2);
                        break;
                    }
                    case write:
                    {
                        const float* w = windows.data() + n;
                        const float g = 1.427f / (float) n;       // (the window's own power, made up for)
                        const int to = juce::jmin (half, at + units / 2 + 1);
                        units -= 2 * (to - at);
                        for (; at < to; ++at)
                        {
                            const size_t i = (size_t) at, j = (size_t) (at + half);
                            left[at]  = tail[0][i] + re[i] * w[at] * g;
                            right[at] = tail[1][i] - im[i] * w[at] * g;
                            tail[0][i] =  re[j] * w[at + half] * g;
                            tail[1][i] = -im[j] * w[at + half] * g;
                        }
                        if (at >= half) { stage = idle; first = false; return true; }
                        break;
                    }
                    case idle: break;
                }
            }
            return false;
        }

    private:
        enum Stage { idle, load, turn1, pass1, measure, tones1, tones2, tones3, remap, spread1, spread2, spread3, build, turn2, pass2, write };

        void next (Stage s) { stage = s; at = 0; rev = 0; level = 0; soFar = 0.0f; }

        static float pick (const std::vector<float>& m, float x)
        {
            const int i = (int) x;
            if (i < 0 || i + 1 >= (int) m.size()) return 0.0f;
            const float f = x - (float) i;
            return m[(size_t) i] * (1.0f - f) + m[(size_t) i + 1] * f;
        }

        bool reorder (int& units)
        {
            const int to = juce::jmin (n, at + units);
            units -= to - at;
            for (; at < to; ++at)
            {
                if (at < rev) { std::swap (re[(size_t) at], re[(size_t) rev]); std::swap (im[(size_t) at], im[(size_t) rev]); }
                int bit = half;
                while (bit > 0 && (rev & bit) != 0) { rev ^= bit; bit >>= 1; }
                rev |= bit;
            }
            return at >= n;
        }

        // decimation in time, one level after the other; at counts the butterflies of a level
        bool butterflies (int& units)
        {
            while (units > 0 && level < sizeLog)
            {
                const int span = 1 << level, step = (1 << (mostLog - 1)) >> level;
                int block = at >> level, k = at & (span - 1);
                int todo = juce::jmin (units, half - at);
                units -= todo; at += todo;
                while (todo > 0)
                {
                    const int count = juce::jmin (todo, span - k);
                    float* const ar = re.data() + (size_t) (block * 2 * span + k); float* const ai = im.data() + (size_t) (block * 2 * span + k);
                    float* const br = ar + span; float* const bi = ai + span;
                    const float* c = cosT.data() + (size_t) (k * step); const float* s = sinT.data() + (size_t) (k * step);
                    for (int i = 0; i < count; ++i, c += step, s += step)
                    {
                        const float xr = br[i] * *c + bi[i] * *s, xi = bi[i] * *c - br[i] * *s;
                        br[i] = ar[i] - xr; bi[i] = ai[i] - xi;
                        ar[i] += xr; ai[i] += xi;
                    }
                    todo -= count; k = 0; ++block;
                }
                if (at >= half) { at = 0; ++level; }
            }
            return level >= sizeLog;
        }

        // a one-pole along the spectrum, wider the higher (even in pitch): up over `from` into soft, then down
        bool outline (int& units, const std::vector<float>& from, bool up, float wide)
        {
            const int to = juce::jmin (half, at + units);
            units -= to - at;
            for (; at < to; ++at)
            {
                const int k = up ? at : half - 1 - at;
                const float a = 1.0f / (1.0f + wide * (float) k);
                soFar += ((up ? from[(size_t) k] : soft[(size_t) k]) - soFar) * a;
                soft[(size_t) k] = soFar;
            }
            return at >= half;
        }

        float random() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (float) (seed >> 8) * (1.0f / 16777216.0f); }

        double sampleRate { 48000.0 }, gained { 0.0 }, lost { 0.0 }, before { 0.0 }, after { 0.0 };
        float fuller[2] { 1.0f, 1.0f };
        int mostLog { 14 }, sizeLog { 14 }, n { 1 << 14 }, half { 1 << 13 };
        Stage stage { idle };
        int at { 0 }, rev { 0 }, level { 0 }, channel { 0 };
        float soFar { 0.0f }, ratio { 1.0f }, flux { 0.0f };
        bool first { true };
        Shape shape;
        juce::uint32 seed { 0x9E3779B9u };
        std::vector<float> re, im, cosT, sinT, windows, soft;
        std::array<std::vector<float>, 2> mag, out, kept, tail;
    };
}
