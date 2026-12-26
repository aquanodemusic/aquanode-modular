#pragma once
// (7.5.3) Save Region (Fruit DAW's playlist, the Fruit Arranger): the audio as a FLAC file of 16 bits at
// 48 kHz, compression level 8 (FLAC's smallest; lossless at every level). The 16 bits are made with TPDF dither.
#include <JuceHeader.h>

namespace fruitflac
{
    constexpr double kRate = 48000.0;

    // the region's audio (already at 48 kHz, one or two channels) as the file's bytes (empty: it could not be encoded)
    inline juce::MemoryBlock encode (const juce::AudioBuffer<float>& audio)
    {
        juce::MemoryBlock mb;
        const int n = audio.getNumSamples(), chans = audio.getNumChannels();
        if (n <= 0 || chans <= 0) return mb;
        // the 16-bit values, dithered (TPDF, one step), handed to the writer so that it keeps them as they are
        juce::AudioBuffer<float> q (2, n);
        juce::Random rng (0x5eed);
        for (int c = 0; c < 2; ++c)
        {
            const float* in = audio.getReadPointer (juce::jmin (c, chans - 1));
            float* out = q.getWritePointer (c);
            for (int i = 0; i < n; ++i)
            {
                const double x = (double) in[i] * 32768.0 + (double) (rng.nextFloat() - rng.nextFloat());
                const double v = juce::jlimit (-32768.0, 32767.0, std::floor (x + 0.5));
                out[i] = (float) ((v + 0.5) / 32768.0);   // (the writer's rounding and 16-bit shift give back v)
            }
        }
        bool ok = false;
        {
            juce::FlacAudioFormat flac;
            std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::MemoryOutputStream> (mb, false);
            if (auto writer = flac.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (kRate).withNumChannels (2)
                                                                .withBitsPerSample (16).withQualityOptionIndex (8)))
                ok = writer->writeFromAudioSampleBuffer (q, 0, n);
        }   // (the writer finishes the file as it goes)
        if (! ok) mb.reset();
        return mb;
    }
}
