#pragma once
// Aquanode Modular - Aqua Vibrio

#include <JuceHeader.h>

namespace aquavibrio
{

class HilbertPair
{
public:
    void reset()
    {
        for (auto& s : stateA) s.reset();
        for (auto& s : stateB) s.reset();
        delayed = 0.0f;
    }

    void process (float x, float& inPhase, float& quadrature)
    {
        float a = x;
        for (int i = 0; i < 4; ++i)
            a = stateA[(size_t) i].process (a, coeffsA[i]);

        float b = delayed;
        for (int i = 0; i < 4; ++i)
            b = stateB[(size_t) i].process (b, coeffsB[i]);

        delayed = x;

        inPhase = b;
        quadrature = a;
    }

private:

    struct Allpass
    {
        float x1 { 0.0f }, x2 { 0.0f }, y1 { 0.0f }, y2 { 0.0f };

        void reset() { x1 = x2 = y1 = y2 = 0.0f; }

        float process (float x, float a)
        {
            const float y = a * a * (x + y2) - x2;
            x2 = x1;  x1 = x;
            y2 = y1;  y1 = y;
            return y;
        }
    };

    static constexpr float coeffsA[4] { 0.6923877f, 0.9360654f, 0.9882295f, 0.9987488f };
    static constexpr float coeffsB[4] { 0.4021921f, 0.8561711f, 0.9722910f, 0.9952885f };

    std::array<Allpass, 4> stateA {}, stateB {};
    float delayed { 0.0f };
};

class FrequencyShifter
{
public:
    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        reset();
    }

    void reset()
    {
        left.reset();
        right.reset();
        phase = 0.0;
    }

    void setShift (float shiftHz) { shift = shiftHz; }
    void setMix (float newMix)    { mix = juce::jlimit (0.0f, 1.0f, newMix); }

    void process (float& l, float& r)
    {
        if (mix <= 0.0f)
            return;

        phase += (double) shift / sampleRate;
        phase -= std::floor (phase);

        const float angle = (float) (phase * juce::MathConstants<double>::twoPi);
        const float cosine = std::cos (angle);
        const float sine = std::sin (angle);

        float li, lq, ri, rq;
        left.process (l, li, lq);
        right.process (r, ri, rq);

        const float wetL = li * cosine - lq * sine;
        const float wetR = ri * cosine - rq * sine;

        l += (wetL - l) * mix;
        r += (wetR - r) * mix;
    }

private:
    HilbertPair left, right;
    double sampleRate { 44100.0 }, phase { 0.0 };
    float shift { 0.0f }, mix { 0.0f };
};

class Atomizer
{
public:
    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        buffer.setSize (2, (int) (newSampleRate * 2.0) + 4);
        reset();
    }

    void reset()
    {
        buffer.clear();
        writePos = 0;
        sliceStart = 0;
        sliceCounter = 0;
        active = false;
    }

    void setTempo (double bpm) { tempoBpm = bpm > 1.0 ? bpm : 120.0; }

    void setAmount (float newAmount)
    {
        const bool wasActive = active;
        amount = juce::jlimit (0.0f, 1.0f, newAmount);
        active = amount > 0.01f;

        if (active && ! wasActive)
        {

            sliceStart = writePos;
            sliceCounter = 0;
        }
    }

    void process (float& l, float& r)
    {
        const int size = buffer.getNumSamples();

        if (size <= 0)
            return;

        buffer.setSample (0, writePos, l);
        buffer.setSample (1, writePos, r);

        if (! active)
        {
            writePos = (writePos + 1) % size;
            return;
        }

        const double beatSamples = 60.0 / tempoBpm * sampleRate;
        const double fraction = std::pow (0.5, std::floor ((double) amount * 5.0));
        const int sliceSamples = juce::jmax (32, (int) (beatSamples * fraction));

        const int tap = (sliceStart + sliceCounter) % size;

        l = buffer.getSample (0, tap);
        r = buffer.getSample (1, tap);

        if (++sliceCounter >= sliceSamples)
        {
            sliceCounter = 0;
            sliceStart = ((writePos - sliceSamples) % size + size) % size;
        }

        writePos = (writePos + 1) % size;
    }

private:
    juce::AudioBuffer<float> buffer;
    double sampleRate { 44100.0 }, tempoBpm { 120.0 };
    int writePos { 0 }, sliceStart { 0 }, sliceCounter { 0 };
    float amount { 0.0f };
    bool active { false };
};

}
