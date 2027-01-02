#pragma once
//==============================================================================
// PatchFile (7.6.3) - a patch's file, opened and not yet played
//
// open() finds out what it is and takes its XML (message thread, quick: the
// file itself is not read into the memory). readLong() then reads the long
// sounds in it, on any thread, as long as that takes; and the patch is put
// together on the message thread, AquanodeModularAudioProcessor::applyPatchFile.
//==============================================================================
#include <JuceHeader.h>
#include "PatchStateFiles.h"

struct AquanodePatchFile
{
    // what its bytes are decides, whatever it is called (ProcessorState.cpp); nullptr: no patch
    static std::shared_ptr<AquanodePatchFile> open (const juce::File&);
    static std::shared_ptr<AquanodePatchFile> open (juce::MemoryBlock bytes, const juce::File& folder = {});
    // a document (Android): a large one by way of a file of the app's own
    static std::shared_ptr<AquanodePatchFile> open (juce::InputStream&);

    bool hasLong() const { return ! longOnes.empty(); }
    double longBytes() const { double all = 0.0; for (const auto& l : longOnes) all += l.weight; return all; }
    // false: called off. What could not be read is in problem
    bool readLong (const std::function<bool (double)>& keepGoing = {});
    // a file of the patch (samples/...)
    bool bytesOf (const juce::String& path, juce::MemoryBlock&) const;

    std::unique_ptr<juce::XmlElement> xml;
    aquanode::patchfiles::ReadSounds sounds;
    juce::String problem;
    bool nordic { false };
    std::function<juce::File (const juce::String&)> sessionFile;     // (the app's own session: where a name is)

    void findLong();

private:
    bool takeXml();
    struct LongOne { juce::String name; juce::File file; int entry { -1 }; juce::Range<juce::int64> part; double weight { 1.0 }; };
    std::vector<LongOne> longOnes;
    std::shared_ptr<const aquanode::longaudio::Packed> spooled;      // (the file is ours, and goes with this)
    std::unique_ptr<juce::ZipFile> zip;
    juce::String prefix;
    juce::File folder;
    juce::MemoryBlock whole;
};

// what a sound kept as its path is called among the sounds read beforehand
inline juce::String aquanodePathKey (const juce::String& path, juce::Range<juce::int64> part)
{
    return "path|" + path + "|" + juce::String (part.getStart()) + "|" + juce::String (part.getEnd());
}
