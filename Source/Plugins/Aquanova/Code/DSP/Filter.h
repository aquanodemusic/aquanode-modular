#pragma once
// Aquanode Modular - Aquanova
#include <JuceHeader.h>

namespace aquanova {

struct SvfStage
{
    void reset() noexcept { ic1 = ic2 = 0.0f; }

    inline void setCoeffs (float g_, float k_) noexcept
    {
        g = g_;
        k = k_;
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }

    inline void tick (float in) noexcept
    {
        const float v3 = in - ic2;
        v1 = a1 * ic1 + a2 * v3;
        v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
    }

    inline float lp() const noexcept    { return v2; }
    inline float bp() const noexcept    { return v1; }
    inline float hp() const noexcept    { return (v1 * -k) - v2 + lastIn; }
    inline float notch() const noexcept { return lastIn - k * v1; }

    inline float process (float in, int mode) noexcept
    {
        lastIn = in;
        tick (in);

        switch (mode)
        {
            case 1:  return bp();
            case 2:  return hp();
            case 3:  return notch();
            default: return lp();
        }
    }

    float g = 0.1f, k = 1.0f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;
    float ic1 = 0.0f, ic2 = 0.0f, v1 = 0.0f, v2 = 0.0f, lastIn = 0.0f;
};

class Filter
{
public:
    void prepare (double sr) noexcept
    {
        sampleRate = sr;
        reset();
    }

    void reset() noexcept
    {
        for (auto& s : a) s.reset();
        for (auto& s : b) s.reset();
        onePoleA = onePoleB = 0.0f;
        cacheA = cacheB = { };
    }

    inline float process (float in, float cutoffHz, float resonance, int type,
                          int slope, float qNorm, float overdrive, float width,
                          float curve) noexcept
    {
        if (overdrive > 0.0005f)
            in = saturate (in, overdrive, curve);

        const bool split = type >= 7;
        const float nyq = (float) sampleRate * 0.49f;

        const float res = juce::jlimit (0.0f, 0.995f, resonance);
        float k = 2.0f - 1.96f * res;

        if (type >= 3 && type <= 5)
            k *= 0.55f;

        float fA = juce::jlimit (15.0f, nyq, cutoffHz);
        float fB = fA;

        if (split)
        {

            const float spread = 1.0f + width * 3.0f;
            fA = juce::jlimit (15.0f, nyq, cutoffHz / spread);
            fB = juce::jlimit (15.0f, nyq, cutoffHz * spread);
        }

        const int modeA = modeForA (type);
        const int modeB = modeForB (type);

        float outA = runChain (a, onePoleA, cacheA, in, fA, k, modeA, slope);
        float out;

        if (split)
        {
            const float outB = runChain (b, onePoleB, cacheB, in, fB, k, modeB, slope);
            out = 0.7f * (outA + outB);
        }
        else
        {
            out = outA;
        }

        if (qNorm > 0.0f)
            out *= juce::jmap (qNorm, 1.0f, 1.0f / (1.0f + res * 2.5f));

        return out;
    }

private:
    static inline int modeForA (int type) noexcept
    {
        switch (type)
        {
            case 1: case 4: case 8: case 11: return 1;
            case 2: case 5: case 9:          return 2;
            case 6:                          return 3;
            default:                         return 0;
        }
    }

    static inline int modeForB (int type) noexcept
    {
        switch (type)
        {
            case 7:  return 0;
            case 8:  return 1;
            case 9:  return 2;
            case 10: return 1;
            case 11: return 2;
            default: return 0;
        }
    }

    struct CoeffCache
    {
        float freq = -1.0f, g = 0.0f, onePoleA = 0.0f;
    };

    inline void updateCache (CoeffCache& cache, float freq) noexcept
    {
        if (cache.freq > 0.0f && std::abs (freq - cache.freq) < cache.freq * 0.004f)
            return;

        cache.freq = freq;
        cache.g = std::tan (juce::MathConstants<float>::pi * freq / (float) sampleRate);
        cache.onePoleA = std::exp (-juce::MathConstants<float>::twoPi
                                   * juce::jlimit (0.0005f, 0.49f, freq / (float) sampleRate));
    }

    inline float runChain (SvfStage* stages, float& onePole, CoeffCache& cache, float in,
                           float freq, float k, int mode, int slope) noexcept
    {
        updateCache (cache, freq);

        stages[0].setCoeffs (cache.g, k);

        float x = stages[0].process (in, mode);

        if (slope >= 2)
        {
            stages[1].setCoeffs (cache.g, 1.4f);
            x = stages[1].process (x, mode);
        }
        else if (slope == 1)
        {
            const float a1 = cache.onePoleA;

            if (mode == 2)
            {
                const float lpNew = x + a1 * (onePole - x);
                const float hp = x - lpNew;
                onePole = lpNew;
                x = hp;
            }
            else
            {
                onePole = x + a1 * (onePole - x);
                x = onePole;
            }
        }

        return x;
    }

    inline float saturate (float x, float amount, float curve) noexcept
    {
        const float drive = 1.0f + amount * 24.0f;
        const float hard = juce::jlimit (0.0f, 1.0f, curve);

        const float soft = std::tanh (x * drive);
        const float fold = std::sin (juce::jlimit (-6.0f, 6.0f, x * drive));

        const float y = soft * (1.0f - hard) + fold * hard;

        return y / (1.0f + amount * 2.0f);
    }

    double sampleRate = 44100.0;
    SvfStage a[2], b[2];
    float onePoleA = 0.0f, onePoleB = 0.0f;
    CoeffCache cacheA, cacheB;
};

}
