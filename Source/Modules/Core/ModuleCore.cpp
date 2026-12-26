#include "../../Platform/AudioDocument.h"
#include "ModuleCore.h"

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
static juce::AudioFormatManager& sharedFormatManager()
{
    static juce::AudioFormatManager manager;
    static bool initialised = false;
    if (! initialised)
    {
        manager.registerBasicFormats();   // WAV, AIFF, FLAC, Ogg Vorbis - but not MP3
       #if JUCE_USE_MP3AUDIOFORMAT
        manager.registerFormat (new juce::MP3AudioFormat(), false);
       #endif
        initialised = true;
    }
    return manager;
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

    std::unique_ptr<juce::AudioFormatReader> reader (
        sharedFormatManager().createReaderFor (std::move (stream)));
    if (! reader || reader->lengthInSamples <= 0 || reader->numChannels == 0
        || ! (reader->sampleRate > 0 && reader->sampleRate <= 768000))
        return false;

    const auto cap = (juce::int64) (maxSampleSeconds() * reader->sampleRate);
    const int numSamples = (int) std::min<juce::int64> ({ reader->lengthInSamples, cap, (juce::int64) std::numeric_limits<int>::max() });
    const int numChannels = juce::jmax (1, juce::jmin (2, (int) reader->numChannels));

    auto buffer = std::make_shared<juce::AudioBuffer<float>> (numChannels, juce::jmax (1, numSamples));
    buffer->clear();
    if (numSamples <= 0 || ! reader->read (buffer.get(), 0, numSamples, 0, true, numChannels > 1))
        return false;
    noteSampleSource ({}, nullptr);

    setLoadedSample (std::move (buffer), reader->sampleRate);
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
