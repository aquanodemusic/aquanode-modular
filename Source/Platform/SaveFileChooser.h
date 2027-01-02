#pragma once
//==============================================================================
// (7.6.3) Saving never replaces a file: a name that is taken already gets " (1)",
// "Take (124).wav" becomes "Take (125).wav" (aqp::files::freeName). Only a patch
// may be saved over an older one, after a question (PluginEditor.cpp).
//
// The merged plugins ask for a name with juce::FileChooser and write the file
// themselves, each in its own way. They get this one instead (PluginPrelude.h):
// what it hands them is a name nobody has yet, with the ending their files
// have, so whatever they do with it writes a new file. On Android the plugins'
// pickers are AndroidFileChooserShim.h, and the system names the document.
//==============================================================================
#include <JuceHeader.h>
#include "AndroidDocuments.h"
#include "../Modules/Shared/LongAudio.h"

#if ! (JUCE_ANDROID || JUCE_WASM)
namespace juce
{
class AqpSaveFileChooser : public FileChooser
{
public:
    AqpSaveFileChooser (const String& title, const File& initial = {}, const String& patterns = {},
                        bool useNative = true, bool treatPackagesAsDirs = false, Component* parent = nullptr)
        : FileChooser (title, initial, patterns, useNative, treatPackagesAsDirs, parent), filePatterns (patterns)
    {
    }

    void launchAsync (int flags, std::function<void (const AqpSaveFileChooser&)> callback, FilePreviewComponent* preview = nullptr)
    {
        const bool saving = (flags & FileBrowserComponent::saveMode) != 0;
        if (saving) flags &= ~FileBrowserComponent::warnAboutOverwriting;      // (nothing is replaced: nothing to ask)
        FileChooser::launchAsync (flags, [this, saving, callback] (const FileChooser& fc)
        {
            results = fc.getResults();
            if (saving)
                for (auto& f : results)
                    f = nameFor (f, filePatterns);
            if (callback != nullptr) callback (*this);
            aquanode::longaudio::loaded().sendChangeMessage();      // (a preset, a sound: an edit for the undo history)
        }, preview);
    }

    // the file the plugin will write: its one ending added as the plugin itself would, then a name not taken
    static File nameFor (File f, const String& patterns)
    {
        if (f == File()) return f;
        const auto all = StringArray::fromTokens (patterns, ";,", "");
        if (all.size() == 1 && all[0].trim().startsWith ("*.") && ! all[0].trim().substring (2).containsAnyOf ("*?"))
            if (const auto ending = all[0].trim().substring (1); ! f.hasFileExtension (ending))
                f = f.getSiblingFile (f.getFileName() + ending);      // ("Pad v1.2" stays whole)
        return aqp::files::freeName (f);
    }

    File getResult() const             { return results.isEmpty() ? File() : results.getReference (0); }
    Array<File> getResults() const     { return results; }
    URL getURLResult() const           { return results.isEmpty() ? URL() : URL (results.getReference (0)); }
    Array<URL> getURLResults() const   { Array<URL> u; for (const auto& f : results) u.add (URL (f)); return u; }

private:
    String filePatterns;
    Array<File> results;
};
}
#endif
