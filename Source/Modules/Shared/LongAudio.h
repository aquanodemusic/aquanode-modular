#pragma once
//==============================================================================
// LongAudio (7.6.1) - audio files of any length, and MP3s read to their real end
//
// JUCE's MP3 reader works its length out from the file's size where the file
// does not say it (and takes every frame for 1152 samples, which an MPEG-2 one
// is not). Read whole, such a file runs out before the reader thinks it does,
// the read fails, and the file seemed unreadable (Fruit DAW, Fruit Arranger).
// Here the frames themselves are counted first, and a file that ends early is
// as long as what was decoded.
//
// A sound longer than kInMemorySeconds is kept in a file in the app's cache
// that the system maps into memory and pages in and out as it is played: an
// AudioBuffer like any other, that does not take the phone's memory.
// Any thread; read() may take its time.
//==============================================================================
#include <JuceHeader.h>
#include <functional>
#include <limits>
#include <memory>
#include <vector>

namespace aquanode::longaudio
{
    constexpr double kInMemorySeconds = 600.0;
    constexpr juce::int64 kInMemoryFrames = (juce::int64) (kInMemorySeconds * 48000.0);
    constexpr juce::int64 kMostFrames = (juce::int64) std::numeric_limits<int>::max() - 65536;   // (12 hours at 48 kHz)

    // every format the app reads. A manager each: they keep no state between files
    inline std::unique_ptr<juce::AudioFormatManager> formats()
    {
        auto fm = std::make_unique<juce::AudioFormatManager>();
        fm->registerBasicFormats();
        bool mp3 = false;
        for (int i = 0; i < fm->getNumKnownFormats(); ++i) mp3 = mp3 || fm->getKnownFormat (i)->getFormatName().containsIgnoreCase ("mp3");
       #if JUCE_USE_MP3AUDIOFORMAT
        if (! mp3) fm->registerFormat (new juce::MP3AudioFormat(), false);
       #endif
        return fm;
    }

    //=== buffers ================================================================
    namespace detail
    {
       #if ! JUCE_WASM
        struct MappedAudio
        {
            juce::File file;
            std::unique_ptr<juce::MemoryMappedFile> map;
            std::unique_ptr<juce::AudioBuffer<float>> buffer;
            ~MappedAudio()
            {
                buffer.reset();
                map.reset();
                file.deleteFile();
            }
        };
        inline juce::File cacheFolder() { return juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("aquanode-long-audio"); }
        // what an app that was ended from outside left behind (once a run; a sound in use is a day old at most)
        inline void tidyOnce()
        {
            static const bool done = []
            {
                const auto old = juce::Time::getCurrentTime() - juce::RelativeTime::days (1.0);
                for (const auto& f : cacheFolder().findChildFiles (juce::File::findFiles, false, "long-*.raw"))
                    if (f.getLastModificationTime() < old) f.deleteFile();
                return true;
            }();
            juce::ignoreUnused (done);
        }
       #endif
    }

    // a cleared buffer of this size, in memory or (a long one) in a file the system pages; nullptr: no room
    inline std::shared_ptr<juce::AudioBuffer<float>> make (int channels, juce::int64 frames)
    {
        if (channels < 1 || frames < 1 || frames > kMostFrames) return nullptr;
       #if ! JUCE_WASM
        if (frames > kInMemoryFrames)
        {
            detail::tidyOnce();
            const auto folder = detail::cacheFolder();
            folder.createDirectory();
            const juce::int64 bytes = frames * (juce::int64) channels * (juce::int64) sizeof (float);
            auto m = std::make_shared<detail::MappedAudio>();
            m->file = folder.getChildFile ("long-" + juce::Uuid().toString() + ".raw");
            if (folder.getBytesFreeOnVolume() > bytes + (juce::int64) 128 * 1024 * 1024)
            {
                // written out in full, so that the room is really there (a hole in the file would fail later, while playing)
                bool ok = false;
                {
                    juce::FileOutputStream out (m->file, 1 << 16);
                    ok = out.openedOk();
                    std::vector<char> zeros ((size_t) 1 << 20, 0);
                    for (juce::int64 left = bytes; ok && left > 0;)
                    {
                        const auto n = (size_t) std::min<juce::int64> (left, (juce::int64) zeros.size());
                        ok = out.write (zeros.data(), n);
                        left -= (juce::int64) n;
                    }
                    out.flush();
                    ok = ok && out.getStatus().wasOk();
                }
                if (ok)
                {
                    m->map = std::make_unique<juce::MemoryMappedFile> (m->file, juce::MemoryMappedFile::readWrite, false);
                    if (m->map->getData() != nullptr && (juce::int64) m->map->getSize() >= bytes)
                    {
                        std::vector<float*> ch;
                        for (int c = 0; c < channels; ++c) ch.push_back (static_cast<float*> (m->map->getData()) + (size_t) c * (size_t) frames);
                        m->buffer = std::make_unique<juce::AudioBuffer<float>> (ch.data(), channels, (int) frames);
                        return { m, m->buffer.get() };   // (the file goes with the last one who holds the buffer)
                    }
                }
            }
        }
       #endif
        try
        {
            auto b = std::make_shared<juce::AudioBuffer<float>> (channels, (int) frames);
            b->clear();
            return b;
        }
        catch (const std::bad_alloc&) { return nullptr; }
    }

    inline std::shared_ptr<juce::AudioBuffer<float>> copyOf (const juce::AudioBuffer<float>& a)
    {
        auto b = make (juce::jmax (1, a.getNumChannels()), juce::jmax (1, a.getNumSamples()));
        if (b != nullptr)
            for (int c = 0; c < a.getNumChannels(); ++c)
                if (a.getNumSamples() > 0) b->copyFrom (c, 0, a, c, 0, a.getNumSamples());
        return b;
    }

    //=== MP3: how long it really is =============================================
    // the frames of the file counted, from the stream's place on (put back after); 0: no MP3 that could be counted
    inline juce::int64 countMp3 (juce::InputStream& in)
    {
        const auto was = in.getPosition();
        const auto size = in.getTotalLength();
        juce::int64 total = 0;
        if (size > 0)
        {
            juce::int64 at = 0;
            in.setPosition (0);
            unsigned char h[10] {};
            while (at + 10 <= size && in.setPosition (at) && in.read (h, 10) == 10 && h[0] == 'I' && h[1] == 'D' && h[2] == '3')
                at += 10 + (((juce::int64) (h[6] & 0x7f) << 21) | ((h[7] & 0x7f) << 14) | ((h[8] & 0x7f) << 7) | (h[9] & 0x7f)) + ((h[5] & 0x10) != 0 ? 10 : 0);

            static const int kRates[4] = { 44100, 48000, 32000, 0 };
            static const int kBits1[3][16] = { { 0, 32, 64, 96, 128, 160, 192, 224, 256, 288, 320, 352, 384, 416, 448, 0 },
                                               { 0, 32, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384, 0 },
                                               { 0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0 } };
            static const int kBits2[3][16] = { { 0, 32, 48, 56, 64, 80, 96, 112, 128, 144, 160, 176, 192, 224, 256, 0 },
                                               { 0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0 },
                                               { 0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0 } };
            constexpr size_t kBuf = 1 << 16;
            std::vector<unsigned char> buf (kBuf);
            juce::int64 bufAt = 0;
            int have = 0, misses = 0;
            auto need = [&] (juce::int64 p) -> const unsigned char*
            {
                if (p < bufAt || p + 4 > bufAt + have)
                {
                    if (p + 4 > size || ! in.setPosition (p)) return nullptr;
                    bufAt = p;
                    have = in.read (buf.data(), (int) std::min<juce::int64> ((juce::int64) kBuf, size - p));
                    if (have < 4) return nullptr;
                }
                return buf.data() + (p - bufAt);
            };
            bool first = true;
            while (const auto* b = need (at))
            {
                const int version = (b[1] >> 3) & 3, layerBits = (b[1] >> 1) & 3, bitIndex = b[2] >> 4, rateIndex = (b[2] >> 2) & 3;
                const bool sync = b[0] == 0xff && (b[1] & 0xe0) == 0xe0 && version != 1 && layerBits != 0 && rateIndex != 3 && bitIndex != 0 && bitIndex != 15;
                if (! sync)
                {
                    if (total == 0 ? ++misses > 1 << 20 : ++misses > 1 << 16) break;
                    ++at;
                    continue;
                }
                misses = 0;
                const int layer = 4 - layerBits;                         // 1, 2, 3
                const bool lsf = version != 3;
                const int rate = kRates[rateIndex] >> (version == 3 ? 0 : version == 2 ? 1 : 2);
                const int kbps = lsf ? kBits2[layer - 1][bitIndex] : kBits1[layer - 1][bitIndex];
                const int pad = (b[2] >> 1) & 1;
                const int samples = layer == 1 ? 384 : (layer == 3 && lsf) ? 576 : 1152;
                const int bytes = layer == 1 ? (12000 * kbps / rate + pad) * 4 : samples / 8 * 1000 * kbps / rate + pad;
                if (bytes < 24) { ++at; continue; }
                // (the first frame of many files only holds the encoder's tag: silence the decoder leaves out)
                bool tag = false;
                if (first)
                {
                    first = false;
                    const bool mono = (b[3] >> 6) == 3;
                    const int side = 4 + (lsf ? (mono ? 9 : 17) : (mono ? 17 : 32));
                    if (need (at + side) != nullptr)
                        if (const auto* t = need (at + side))
                            tag = (t[0] == 'X' && t[1] == 'i' && t[2] == 'n' && t[3] == 'g') || (t[0] == 'I' && t[1] == 'n' && t[2] == 'f' && t[3] == 'o');
                }
                if (! tag) total += samples;
                at += bytes;
            }
        }
        in.setPosition (was);
        return total;
    }

    //=== reading ================================================================
    struct Sound
    {
        std::shared_ptr<juce::AudioBuffer<float>> audio;   // one or two channels; nullptr: see problem
        double rate { 48000.0 };
        juce::String format;                                // the reader's name of it ("MP3 file")
        juce::String problem;
    };

    // reads a sound to its end (mostSeconds: or at most that much of it). keepGoing: asked now and then, false stops it
    // original: the bytes of a compressed file (MP3, Ogg, FLAC ...) of less than mostOriginalBytes, to be kept as they are
    // instead of a much larger copy; left empty for a WAV or AIFF
    constexpr juce::int64 mostOriginalBytes = (juce::int64) 1 << 30;
    inline Sound read (std::unique_ptr<juce::InputStream> stream, double mostSeconds = 0.0, const std::function<bool (double)>& keepGoing = {},
                       juce::MemoryBlock* original = nullptr)
    {
        Sound s;
        s.problem = "unreadable or unsupported audio";
        if (stream == nullptr) return s;
        auto* raw = stream.get();
        std::unique_ptr<juce::AudioFormatReader> reader (formats()->createReaderFor (std::move (stream)));
        if (reader == nullptr || reader->lengthInSamples <= 0 || reader->numChannels == 0
            || ! (reader->sampleRate > 0 && reader->sampleRate <= 768000))
            return s;
        s.rate = reader->sampleRate;
        s.format = reader->getFormatName();
        const bool mp3 = s.format.containsIgnoreCase ("mp3");
        juce::int64 length = reader->lengthInSamples;
        if (mp3)
            if (const auto counted = countMp3 (*raw); counted > 0) length = counted;
        if (mostSeconds > 0.0) length = std::min (length, (juce::int64) (mostSeconds * s.rate));
        if (length < 1) return s;
        if (length > kMostFrames) { s.problem = "longer than twelve hours"; return s; }

        const int channels = juce::jlimit (1, 2, (int) reader->numChannels);
        auto buffer = make (channels, length);
        if (buffer == nullptr) { s.problem = "more than the memory (or the free space for long sounds) holds"; return s; }
        constexpr int kBlock = 1 << 15;
        juce::AudioBuffer<float> block (2, kBlock);
        juce::int64 done = 0;
        while (done < length)
        {
            const int n = (int) std::min<juce::int64> (kBlock, length - done);
            block.clear();
            const bool ok = reader->read (&block, 0, n, done, true, reader->numChannels > 1);
            if (! ok && ! mp3)
            {
                if (done == 0) return s;
                length = done;                          // (cut off in the middle: what there is of it)
                break;
            }
            for (int c = 0; c < channels; ++c)
                buffer->copyFrom (c, (int) done, block, c, 0, n);
            done += n;
            if (! ok) { length = done; break; }        // (the file ends here, whatever it said)
            if (keepGoing != nullptr && ! keepGoing ((double) done / (double) length)) { s.problem = "called off"; return s; }
        }
        if (length < (juce::int64) buffer->getNumSamples())
        {
            auto shorter = make (channels, length);
            if (shorter == nullptr) return s;
            for (int c = 0; c < channels; ++c) shorter->copyFrom (c, 0, *buffer, c, 0, (int) length);
            buffer = shorter;
        }
        if (original != nullptr)
        {
            original->reset();
            if (! s.format.containsIgnoreCase ("wav") && ! s.format.containsIgnoreCase ("aiff")
                && raw->getTotalLength() > 0 && raw->getTotalLength() < mostOriginalBytes && raw->setPosition (0))
                raw->readIntoMemoryBlock (*original);
        }
        s.audio = buffer;
        s.problem = {};
        return s;
    }
}
