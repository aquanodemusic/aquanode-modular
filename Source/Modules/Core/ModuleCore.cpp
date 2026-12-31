#include "../../Platform/AudioDocument.h"
#include "ModuleCore.h"
#include "../Shared/LongAudio.h"

namespace aquanode
{

//==============================================================================
ModuleFactory& ModuleFactory::instance()
{
    // Meyer's singleton: function-local static sidesteps the static-init-order
    // problem across the per-module registration translation units.
    static ModuleFactory factory;
    return factory;
}

//==============================================================================
// Reads whatever the picker handed back into the module's sample buffer.
// Split out from loadSampleFromFile so both the desktop File path and the
// Android document-stream path end up in the same place. Takes ownership of
// the stream (AudioFormatManager's stream overload does too).
bool SynthModule::loadSampleFromStream (std::unique_ptr<juce::InputStream> stream)
{
    if (stream == nullptr)
        return false;

    // (7.6.1: MP3s to their real end - one whose length the reader guessed too long failed here, LongAudio.h)
    auto sound = longaudio::read (std::move (stream), maxSampleSeconds());
    if (sound.audio == nullptr) return false;
    noteSampleSource ({}, nullptr);

    setLoadedSample (std::move (sound.audio), sound.rate);
    return true;
}

bool SynthModule::loadSampleFromFile (const juce::File& file)
{
    if (! loadSampleFromStream (file.createInputStream())) return false;
    noteSampleSource (file.getFullPathName(), getLoadedSample().get());
    return true;
}

#if JUCE_ANDROID
bool SynthModule::loadSampleFromURL (const juce::URL& url)
{
    return audiofile::read (url, [this] (std::unique_ptr<juce::InputStream> in)
    {
        return loadSampleFromStream (std::move (in));
    });
}
#endif

void SynthModule::openSampleChooser (std::function<void (juce::String)> afterLoad)
{
    activeChooser = std::make_unique<juce::FileChooser> (
        "Load Sample", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");

    juce::WeakReference<SynthModule> weak (this);
    activeChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [weak, afterLoad] (const juce::FileChooser& fc)
        {
            auto* owner = weak.get();
            if (! owner || fc.getURLResult().isEmpty()) return;
           #if JUCE_ANDROID
            // getResult() cannot represent a content:// URI: the document is read as a stream
            const auto url = fc.getURLResult();
            auto doc = juce::AndroidDocument::fromDocument (url);
            auto name = doc.hasValue() ? doc.getInfo().getName() : juce::String();
            bool ok = owner->loadSampleFromURL (url);
           #else
            auto name = fc.getResult().getFileName();
            bool ok = owner->loadSampleFromFile (fc.getResult());
           #endif
            if (! ok) audiofile::reportFailure();
            else if (afterLoad) afterLoad (name);
        });
}

} // namespace aquanode
