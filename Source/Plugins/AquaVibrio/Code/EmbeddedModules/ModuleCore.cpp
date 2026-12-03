// Aquanode Modular - Aqua Vibrio
#include "ModuleCore.h"

namespace aquanode
{

ModuleFactory& ModuleFactory::instance()
{

    static ModuleFactory factory;
    return factory;
}

static juce::AudioFormatManager& sharedFormatManager()
{
    static juce::AudioFormatManager manager;
    static bool initialised = false;
    if (! initialised)
    {
        manager.registerBasicFormats();
       #if JUCE_USE_MP3AUDIOFORMAT
        manager.registerFormat (new juce::MP3AudioFormat(), false);
       #endif
        initialised = true;
    }
    return manager;
}

void SynthModule::loadSampleFromStream (std::unique_ptr<juce::InputStream> stream)
{
    if (stream == nullptr)
        return;

    std::unique_ptr<juce::AudioFormatReader> reader (
        sharedFormatManager().createReaderFor (std::move (stream)));
    if (reader == nullptr)
        return;

    const int numSamples = (int) std::min<juce::int64> (reader->lengthInSamples, 60ll * 4 * (juce::int64) reader->sampleRate);
    const int numChannels = juce::jmax (1, juce::jmin (2, (int) reader->numChannels));

    auto buffer = std::make_shared<juce::AudioBuffer<float>> (numChannels, juce::jmax (1, numSamples));
    buffer->clear();
    reader->read (buffer.get(), 0, numSamples, 0, true, numChannels > 1);

    setLoadedSample (std::move (buffer), reader->sampleRate);
}

void SynthModule::loadSampleFromFile (const juce::File& file)
{
    if (! file.existsAsFile())
        return;

    loadSampleFromStream (std::make_unique<juce::FileInputStream> (file));
}

#if JUCE_ANDROID
void SynthModule::loadSampleFromURL (const juce::URL& url)
{
    if (url.isEmpty())
        return;

    auto doc = juce::AndroidDocument::fromDocument (url);
    if (! doc.hasValue())
        return;

    auto in = doc.createInputStream();
    if (in == nullptr)
        return;

    juce::MemoryBlock mb;
    in->readIntoMemoryBlock (mb);
    if (mb.getSize() == 0)
        return;

    loadSampleFromStream (std::make_unique<juce::MemoryInputStream> (std::move (mb)));
}
#endif

void SynthModule::openSampleChooser()
{
    activeChooser = std::make_unique<juce::FileChooser> (
        "Load Sample", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");

    juce::WeakReference<SynthModule> weakThis (this);
    activeChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [weakThis] (const juce::FileChooser& fc)
        {
            if (auto* self = weakThis.get())
            {
               #if JUCE_ANDROID

                self->loadSampleFromURL (fc.getURLResult());
               #else
                const auto file = fc.getResult();
                if (file.existsAsFile())
                    self->loadSampleFromFile (file);
               #endif
            }
        });
}

}
