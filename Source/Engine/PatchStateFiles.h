#pragma once
//==============================================================================
// How an exported patch (.aqua) keeps each module's own state (its
// CustomState): readable, with no audio in it.
//
// A module's state is often a whole plugin's state - XML or JSON, sometimes a
// zip - packed into one encoded string, with the plugin's loaded sounds
// encoded inside it (Cove Groove's lane samples, Tidebreeze's user waves,
// FlowEQ's and AlphaBeta's wavetables, Phizmo's wavetable files, Aqua
// Vibrio's sampled waves, Vita's sample and wavetables, ...). In a .aqua:
//
//   - the state is written out as what it is - the plugin's XML as XML, its
//     JSON as JSON text, a zip as its entries - inside a <State> element of
//     patch.xml, so patch.xml reads as plain XML;
//   - every sound found in it becomes a file of its own in samples/ - the
//     very file the plugin had (FLAC, WAV, ...) where it kept one, else a WAV
//     of exactly its data - and the place in the state says which file
//     ("aqua-file:<codec>:<base64 flavour>:n=<count>:samples/<name>");
//   - importing the patch puts the very same state back together from these
//     and hands it to the module as before.
//
// Nothing is changed that would not come back exactly: every state is put
// back together right after it is written out and compared with the
// original (a zip: entry by entry); a state that would not come back the
// same stays as it was (encoded, in <CustomState>). The plugins themselves
// know nothing of this.
//
// DAW sessions and the app's own saved state keep the states as before.
//==============================================================================
#include <JuceHeader.h>
#include "../Modules/Shared/LongAudio.h"
#include "../Modules/Shared/SoundRefs.h"
#include <functional>
#include <map>
#include <set>

namespace aquanode::patchfiles
{
    // the most sound a patch takes (7.6.3)
    constexpr juce::int64 kMostSound = (juce::int64) 1 << 30;

    // (7.6.3) The zip a patch is: text and small sounds packed in the memory, long sounds copied straight from their
    // files - juce::ZipFile::Builder takes every entry into the memory first, several times over
    class ZipWriter
    {
    public:
        void add (const juce::String& name, juce::MemoryBlock data, bool pack = true);
        void add (const juce::String& name, std::shared_ptr<const longaudio::Packed> file);
        juce::int64 size() const;                // about what it takes (packed text counted as it is)
        bool writeTo (juce::OutputStream& out, const std::function<bool (double)>& keepGoing = {}) const;
    private:
        struct Entry { juce::String name; juce::MemoryBlock data; std::shared_ptr<const longaudio::Packed> file; bool pack { true }; };
        std::vector<Entry> entries;
    };

    // (7.6.3) the long sounds of a state, each a file: of a .aqua or a DAW's project (ZipWriter)
    class LongSounds final : public sounds::Out
    {
    public:
        explicit LongSounds (ZipWriter& z) : zip (z) {}
        juce::String put (const sounds::Live&) override;
        juce::int64 bytes { 0 };                 // of all of them
        bool failed { false };                   // one could not be packed
        int count() const { return (int) names.size(); }
        juce::int64 most { 0 };                  // > 0: what would go beyond it is left out (left: how many)
        int leftOut { 0 };
    private:
        ZipWriter& zip;
        std::map<juce::String, juce::String> names;      // by what it is: its file in the zip
    };
    // whether a file in a patch is one of those
    inline bool isLongName (const juce::String& path) { return path.contains ("samples/long_"); }

    // (7.6.3) long sounds read before the patch is put together, which takes them from here
    class ReadSounds final : public sounds::In
    {
    public:
        bool get (const juce::String& name, sounds::Live& sound) override
        {
            const auto it = all.find (name);
            if (it == all.end()) return false;
            sound = it->second;
            return true;
        }
        std::map<juce::String, sounds::Live> all;
    };

    // the samples/ files of a patch being exported
    class FileSink
    {
    public:
        explicit FileSink (ZipWriter& zipToFill) : zip (zipToFill) {}

        // keeps the bytes as samples/<base>.<ext> - once: the same bytes again
        // get the same file - and returns that path. Staged until commit().
        juce::String add (const juce::MemoryBlock& bytes, const juce::String& base, const juce::String& ext);
        bool read (const juce::String& path, juce::MemoryBlock& out) const;

        void commit();    // the staged files go into the zip
        void discard();   // forgotten (the state they came from stays as it was)

    private:
        ZipWriter& zip;
        std::map<juce::String, juce::MemoryBlock> committed, staged;   // path -> bytes
        std::set<juce::String> usedNames;
    };

    using FileSource = std::function<bool (const juce::String& path, juce::MemoryBlock& bytes)>;

    // A module's custom state as a .aqua keeps it; nullptr: keep it as it is
    // (as <CustomState> text) - too small to matter, a format of its own, or
    // one that would not come back exactly.
    std::unique_ptr<juce::XmlElement> writeState (const juce::String& customState, const juce::String& typeId,
                                                  int instanceId, FileSink& files);

    // The custom state back from its <State> element. A file that is missing
    // leaves that sound out (silence of the same length where the plugin
    // needs one). False when the element cannot be read at all.
    bool readState (const juce::XmlElement& state, const FileSource& files, juce::String& customState);
}
