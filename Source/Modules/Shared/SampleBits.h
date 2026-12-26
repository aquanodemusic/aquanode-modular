#pragma once
// (7.5.5) Patch > Save Samples at 24 Bits: one switch for the whole app (remembered, not part of a patch). It says how
// finely the sounds inside a patch are stored - loaded and recorded samples, Cove Groove's and Phrase Maker's lanes,
// Vita's sampler. Off (the default): 16 bits, the smaller files. On: 24 bits, but only for a sound that has something
// finer than 16 bits in it (one read from a 16-bit file stays as small as it was). Opening a patch needs no switch.
//
// writeStored() rounds to the nearest step and hands the writer whole numbers, so a sound that is saved, opened and
// saved again stays exactly what it was. (JUCE's writers cut the lower bits off floats: until now a loud sample lost
// one more step of 16 bits every time.)
// The plugins read it as ::aquanode::... (their sources sit inside namespaces of their own); their Plugin<Name>.cpp
// includes this before the namespace opens.
#include <JuceHeader.h>
#include <atomic>
#include <cmath>
#include <vector>

namespace aquanode
{
    inline std::atomic<bool>& samples24Enabled()
    {
        static std::atomic<bool> on { false };
        return on;
    }
    inline bool samples24() { return samples24Enabled().load (std::memory_order_relaxed); }

    // whether a sound has anything that 16 bits would lose
    inline bool finerThan16Bits (const float* d, int n)
    {
        for (int i = 0; i < n; ++i)
            if (const float x = d[i] * 32768.0f; x != std::rint (x)) return true;
        return false;
    }

    // the bits a sound is stored with now
    inline int storedBits (const juce::AudioBuffer<float>& b)
    {
        if (samples24())
            for (int c = 0; c < b.getNumChannels(); ++c)
                if (finerThan16Bits (b.getReadPointer (c), b.getNumSamples())) return 24;
        return 16;
    }

    // the whole sound into a writer of that many bits (a FLAC or WAV of whole numbers)
    inline bool writeStored (juce::AudioFormatWriter& writer, const juce::AudioBuffer<float>& b, int bits)
    {
        constexpr int chunk = 8192;
        const int channels = b.getNumChannels(), total = b.getNumSamples();
        const double full = (double) (1 << (bits - 1));
        std::vector<int> numbers ((size_t) (channels * chunk));
        std::vector<const int*> places ((size_t) channels + 1, nullptr);
        for (int c = 0; c < channels; ++c) places[(size_t) c] = numbers.data() + (size_t) c * chunk;
        for (int at = 0; at < total; at += chunk)
        {
            const int n = juce::jmin (chunk, total - at);
            for (int c = 0; c < channels; ++c)
            {
                const float* in = b.getReadPointer (c, at);
                int* out = numbers.data() + (size_t) c * chunk;
                for (int i = 0; i < n; ++i)
                {
                    const double v = std::isfinite (in[i]) ? juce::jlimit (-full, full - 1.0, std::rint ((double) in[i] * full)) : 0.0;
                    out[i] = (int) v * (1 << (32 - bits));
                }
            }
            if (! writer.write (places.data(), n)) return false;
        }
        return true;
    }
}
