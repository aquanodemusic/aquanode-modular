#pragma once
#include <JuceHeader.h>

namespace aquanode::audiofile
{
    // Document providers can supply pipes. Decoders seek, so spool large or
    // unknown-length documents to app cache and remove them after decoding.
    template<class Decode>
    bool read (const juce::URL& url, Decode decode)
    {
        if (url.isEmpty()) return false;
        if (url.getScheme() == "file")
        {
            auto file = url.getLocalFile().createInputStream();
            return file && decode (std::move (file));
        }
       #if JUCE_ANDROID
        auto doc = juce::AndroidDocument::fromDocument (url);
        auto in = doc.hasValue() ? doc.createInputStream() : nullptr;
        if (! in) return false;
        auto size = in->getTotalLength();
        if (size > 0 && size <= 8 * 1024 * 1024)
        {
            juce::MemoryBlock bytes;
            if (in->readIntoMemoryBlock (bytes, (int) size) != size) return false;
            return decode (std::make_unique<juce::MemoryInputStream> (std::move (bytes)));
        }
        juce::TemporaryFile temp (".audio");
        {
            auto out = temp.getFile().createOutputStream();
            if (! out) return false;
            auto n = out->writeFromInputStream (*in, -1);
            out->flush();
            if (n <= 0 || (size > 0 && n != size) || out->failedToOpen() || out->getStatus().failed()) return false;
        }
        auto file = temp.getFile().createInputStream();
        return file && decode (std::move (file));
       #else
        return false;
       #endif
    }
    inline void reportFailure()
    {
        juce::AlertWindow::showMessageBoxAsync (juce::AlertWindow::WarningIcon, "Load sample",
            "Couldn't read this audio file. Check the file format and access, then try again.");
    }
}
