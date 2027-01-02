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
//
// (7.6.3) Such a long sound also has, made in the background once it is there:
//   Packed   the file a patch keeps of it (the MP3, Ogg or FLAC it came from, or a
//            FLAC), on the disk too: saving a patch copies it, and encodes nothing
//   peaks    its waveform, for the cards
// and soon() (audio thread) has the part that is played next brought in from
// the disk before it is needed. The files go with the last one who holds the
// sound; what an app that was ended from outside left is cleared at the next start.
// Any thread; reading may take its time.
//==============================================================================
#include <JuceHeader.h>
#include <atomic>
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
    // the file a patch keeps of a sound
    struct Packed
    {
        juce::File file;
        juce::String format;            // its ending: "flac", "mp3" ...
        int bits { 0 };                 // what a FLAC or WAV made here was written with; 0: the file the sound came from
        bool owned { true };            // (false: it stays when this goes)
        mutable std::atomic<juce::uint64> crc { 0 };      // (ZipWriter's: bit 32 set, and its checksum)
        ~Packed() { if (owned) file.deleteFile(); }
        juce::int64 size() const { return file.getSize(); }
    };
    using Audio = juce::AudioBuffer<float>;
    using Peaks = std::vector<std::pair<float, float>>;      // lowest and highest of every kPeakFrames frames (the left channel)
    constexpr int kPeakFrames = 256;

    juce::File cacheFolder();                                // this run's own
    void tidyLeftovers();                                    // of earlier runs: once, when the app starts

    // a cleared buffer of this size, in memory or (a long one) in a file the system pages; nullptr: no room
    std::shared_ptr<Audio> make (int channels, juce::int64 frames);
    std::shared_ptr<Audio> copyOf (const Audio&);
    std::shared_ptr<Audio> partOf (const Audio&, juce::int64 from, juce::int64 frames, const std::function<bool (double)>& keepGoing = {});
    bool isLong (const Audio&);                              // made by make(), and in a file

    // the file for a patch. packLater: made in the background (a long sound; does nothing for others). packed: that file,
    // waited for if need be; any other sound is encoded there and then. nullptr: it could not be written
    void packLater (const Audio&, double rate);
    void attachPacked (const Audio&, std::shared_ptr<const Packed>);
    std::shared_ptr<const Packed> packed (const Audio&, double rate);
    std::shared_ptr<const Packed> packedAlready (const Audio&);       // (nullptr: not there yet)
    juce::int64 packedSize (const Audio&);                   // what it will take in a patch (an estimate until it is packed)
    struct Packing { int left { 0 }; double done { 1.0 }; }; // what is still being packed, all sounds
    Packing packing();

    std::shared_ptr<const Peaks> peaksOf (const Audio&);     // a long sound's are made while it is read
    void attachPeaks (const Audio&, std::shared_ptr<const Peaks>);

    // audio thread: these frames are played soon (a long sound's are fetched from the disk meanwhile; any other: nothing)
    void soon (const Audio&, juce::int64 from, int frames) noexcept;

    // a player's hints, asked for as it goes on: play() for each of its places once a block, keep() for a place that may be
    // jumped to any time (the start of a note, a loop, a slice)
    struct Ahead
    {
        juce::int64 asked { -1 };
        void play (const Audio& a, double at, double speed) noexcept
        {
            if (a.getNumSamples() <= kInMemoryFrames) return;
            const auto i = (juce::int64) at;
            if (asked >= 0 && std::abs (i - asked) < 24576) return;
            asked = i;
            const int span = (int) juce::jmin (262144.0, 98304.0 * juce::jmax (1.0, std::abs (speed)));
            soon (a, speed < 0.0 ? juce::jmax ((juce::int64) 0, i - span + 8192) : juce::jmax ((juce::int64) 0, i - 64), span);
        }
        void stop() noexcept { asked = -1; }
    };
    struct Places                                           // (about once a second)
    {
        int left { 0 };
        bool due (const Audio& a, int blockFrames) noexcept
        {
            if (a.getNumSamples() <= kInMemoryFrames) return false;
            if ((left -= blockFrames) > 0) return false;
            left = 48000;
            return true;
        }
    };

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
        int bits { 24 };                                    // the file's own
        juce::int64 whole { 0 };                            // how long the file is, in frames (more than the audio: a part of it)
        explicit operator bool() const { return audio != nullptr; }
    };

    struct How
    {
        double mostSeconds { 0.0 };                         // at most that much of it (0: to its end)
        juce::int64 from { 0 }, to { 0 };                   // a part of it, in frames (to 0: the end)
        bool pack { true };                                 // a long sound: its file for the patch is made too
        std::function<bool (double)> keepGoing {};          // asked now and then with how far it is (0..1), false stops it
        juce::MemoryBlock* original { nullptr };            // the bytes of a compressed file, for a sound that is not long
    };
    // reads a sound to its end
    Sound readSound (std::unique_ptr<juce::InputStream>, const How& = {});
    // the same from a file of this app's that it may keep as the sound's Packed
    Sound readPacked (std::shared_ptr<const Packed>, const How& = {});

    inline Sound read (std::unique_ptr<juce::InputStream> stream, double mostSeconds = 0.0, const std::function<bool (double)>& keepGoing = {},
                       juce::MemoryBlock* original = nullptr)
    {
        How how;
        how.mostSeconds = mostSeconds; how.keepGoing = keepGoing; how.original = original;
        return readSound (std::move (stream), how);
    }

    // In the background (the web page: at once), then back on the message thread. alive: a thing of the one who asked;
    // gone by then: done is not called
    void loadInBackground (const juce::String& name, std::function<Sound (const std::function<bool (double)>&)> work, std::weak_ptr<void> alive,
                           std::function<void (Sound)> done);

    // (name: what the app says it is loading meanwhile)
    struct Loading { juce::String name; double done { 0.0 }; int count { 0 }; };
    Loading loading();                                      // the first of them; count 0: nothing is being loaded

    juce::String lengthText (double seconds);               // "1:02:03", "4:05"

    //=== for the plugins, whose code reads a buffer of its own ==================
    // a buffer that only points at another one's samples: hold the shared pointer as long as it
    inline juce::AudioBuffer<float> viewOf (const juce::AudioBuffer<float>& a)
    {
        std::vector<float*> ch;
        for (int c = 0; c < a.getNumChannels(); ++c) ch.push_back (const_cast<float*> (a.getReadPointer (c)));
        return juce::AudioBuffer<float> (ch.data(), a.getNumChannels(), a.getNumSamples());
    }
    // the copy Android made of a picked document for a plugin, where it is a large one: no longer needed. true: it is gone
    bool letGoOfImport (const juce::File&);
    // the same once the last one who holds this is gone: a load that is called off leaves no copy behind either
    std::shared_ptr<void> importInUse (const juce::File&);

    // told when a background load has ended, and when a sound was trimmed (the editor: undo, how large the patch is). Message thread
    juce::ChangeBroadcaster& loaded();
}
