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
static bool takeLoaded (SynthModule& m, const longaudio::Sound& sound, const juce::String& path)
{
    if (sound.audio == nullptr) return false;
    m.setLoadedSample (sound.audio, sound.rate);
    // (the first minutes of a long file: its path alone would bring back more than was loaded)
    const bool part = sound.whole > sound.audio->getNumSamples();
    m.noteSampleSource (path, path.isNotEmpty() ? sound.audio.get() : nullptr,
                        part ? juce::Range<juce::int64> (0, sound.audio->getNumSamples()) : juce::Range<juce::int64>());
    return true;
}

bool SynthModule::loadSampleFromStream (std::unique_ptr<juce::InputStream> stream)
{
    // (7.6.1: MP3s to their real end - one whose length the reader guessed too long failed here, LongAudio.h)
    return stream != nullptr && takeLoaded (*this, longaudio::read (std::move (stream), maxSampleSeconds()), {});
}

bool SynthModule::loadSampleFromFile (const juce::File& file)
{
    return takeLoaded (*this, longaudio::read (file.createInputStream(), maxSampleSeconds()), file.getFullPathName());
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

void SynthModule::loadSampleInBackground (const juce::URL& url, std::function<void (juce::String)> then)
{
    juce::String name = url.isLocalFile() ? url.getLocalFile().getFileName() : juce::URL::removeEscapeChars (url.getFileName());
   #if JUCE_ANDROID
    // getResult() cannot represent a content:// URI: the document is read as a stream
    if (auto doc = juce::AndroidDocument::fromDocument (url); doc.hasValue())
        name = doc.getInfo().getName();
   #endif
    const auto path = url.isLocalFile() ? url.getLocalFile().getFullPathName() : juce::String();
    loadToken = std::make_shared<int> (0);      // (one that is still being read is given up)
    longaudio::loadInBackground (name,
        [url, most = maxSampleSeconds()] (const std::function<bool (double)>& keepGoing)
        {
            longaudio::Sound sound;
            sound.problem = "it could not be opened";
            audiofile::read (url, [&] (std::unique_ptr<juce::InputStream> in)
            {
                sound = longaudio::read (std::move (in), most, keepGoing);
                return sound.audio != nullptr;
            });
            return sound;
        },
        loadToken, [this, path, name, then] (longaudio::Sound sound)
        {
            if (! takeLoaded (*this, sound, path))
                juce::AlertWindow::showMessageBoxAsync (juce::AlertWindow::WarningIcon, "Load sample",
                    "Couldn't read this audio file: " + sound.problem + ".");
            else if (then) then (name);
        });
}

void SynthModule::trimLoadedSample (juce::int64 from, juce::int64 to, std::function<void()> then)
{
    double rate = 44100.0;
    const auto was = getLoadedSample (&rate);
    if (was == nullptr || was->getNumSamples() < 2) return;
    from = juce::jlimit ((juce::int64) 0, (juce::int64) was->getNumSamples() - 2, from);
    to = juce::jlimit (from + 2, (juce::int64) was->getNumSamples(), to);
    if (from == 0 && to == was->getNumSamples()) return;
    // where it came from, and which part of that it is now
    const auto path = sampleSourcePathFor (was.get());
    const auto before = sampleSourcePartFor (was.get()).getStart();
    const auto finish = [this, rate, path, from, to, before, then] (std::shared_ptr<juce::AudioBuffer<float>> part)
    {
        if (part == nullptr) return;
        longaudio::packLater (*part, rate);
        const auto* raw = part.get();
        setLoadedSample (std::move (part), rate);
        noteSampleSource (path, path.isNotEmpty() ? raw : nullptr, { before + from, before + to });
        if (then) then();
    };
    loadToken = std::make_shared<int> (0);
    if (to - from <= longaudio::kInMemoryFrames) { finish (longaudio::partOf (*was, from, to - from)); longaudio::loaded().sendChangeMessage(); return; }
    longaudio::loadInBackground ("the trimmed sample",
        [was, from, to, rate] (const std::function<bool (double)>& keepGoing)
        {
            longaudio::Sound sound;
            sound.rate = rate;
            sound.problem = "there is not enough free storage";
            sound.audio = longaudio::partOf (*was, from, to - from, keepGoing);
            return sound;
        },
        loadToken, [finish] (longaudio::Sound sound)
        {
            if (sound.audio == nullptr)
                juce::AlertWindow::showMessageBoxAsync (juce::AlertWindow::WarningIcon, "Trim Selection", "The sample could not be trimmed: " + sound.problem + ".");
            finish (sound.audio);
        });
}

void SynthModule::openSampleChooser (std::function<void (juce::String)> afterLoad)
{
    activeChooser = std::make_unique<juce::FileChooser> (
        "Load Sample", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");

    juce::WeakReference<SynthModule> weak (this);
    activeChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [weak, afterLoad] (const juce::FileChooser& fc)
        {
            if (auto* owner = weak.get(); owner != nullptr && ! fc.getURLResult().isEmpty())
                owner->loadSampleInBackground (fc.getURLResult(), afterLoad);
        });
}

} // namespace aquanode
