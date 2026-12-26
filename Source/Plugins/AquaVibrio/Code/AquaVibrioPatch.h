#pragma once
// Aquanode Modular - Aqua Vibrio

#include <JuceHeader.h>
#include <cstring>
#include "AquaVibrioParameters.h"

namespace aquavibrio
{

struct Patch
{
    static constexpr int kPresetSizeShort = 256;
    static constexpr int kPresetSizeLong  = 512;
    static constexpr int kHeaderSize    = 9;
    static constexpr int kNameOffset    = 240;
    static constexpr int kNameLength    = 10;

    std::array<juce::uint8, kPresetSizeLong> bytes {};
    bool hasFourPages { false };

    juce::String longName;
    std::array<juce::String, 3> waveFiles;
    std::array<bool, 3> waveIsTable {};
    float trimDb { 0.0f };
    bool hasWaveFiles() const { for (const auto& f : waveFiles) if (f.isNotEmpty()) return true; return false; }

    juce::String getName() const
    {
        if (longName.isNotEmpty())
            return longName;
        juce::String n;
        for (int i = 0; i < kNameLength; ++i)
        {
            const auto c = bytes[(size_t) (kNameOffset + i)];
            n += juce::String::charToString ((juce::juce_wchar) (c >= 32 && c <= 127 ? c : ' '));
        }
        return n.trimEnd();
    }

    void setName (const juce::String& n)
    {
        const auto padded = (n + "          ").substring (0, kNameLength);
        for (int i = 0; i < kNameLength; ++i)
            bytes[(size_t) (kNameOffset + i)] = (juce::uint8) juce::jlimit (32, 127, (int) padded[i]);
    }

    bool looksValid() const
    {
        return bytes[kNameOffset] >= 32 && bytes[kNameOffset] <= 127;
    }

    static int pageOffset (int page)
    {
        switch (page)
        {
            case 112: return 0;
            case 113: return 128;
            case 110: return 256;
            case 111: return 384;
            default:  return -1;
        }
    }

    juce::uint8 byteAt (int page, int index) const
    {
        const int base = pageOffset (page);
        const int offset = base + index;
        return base >= 0 && offset < kPresetSizeLong ? bytes[(size_t) offset] : 0;
    }

    void setByteAt (int page, int index, juce::uint8 value)
    {
        const int base = pageOffset (page);
        const int offset = base + index;
        if (base >= 0 && offset < kPresetSizeLong)
            bytes[(size_t) offset] = value;
    }
};

inline juce::uint8 checksum (const juce::uint8* data, int start, int end)
{
    int sum = 0;
    for (int i = start; i < end; ++i)
        sum += data[i];
    return (juce::uint8) (sum & 0x7f);
}

inline bool isHardwareSingleDump (const juce::uint8* d, int size)
{
    return size > Patch::kHeaderSize + 2
        && d[0] == 0xf0 && d[1] == 0x00 && d[2] == 0x20 && d[3] == 0x33
        && d[4] == 0x01 && d[6] == 0x10;
}

inline void translateLegacyEffects (Patch& p)
{
    const int mode = p.byteAt (112, 112);
    if (mode >= 2 && mode <= 4)
    {
        p.setByteAt (110, 1, (juce::uint8) (mode - 1));
        p.setByteAt (110, 2, p.byteAt (112, 113));
        p.setByteAt (110, 3, (juce::uint8) juce::jmin (3, (int) p.byteAt (112, 117)));
        p.setByteAt (110, 4, p.byteAt (112, 116));
        p.setByteAt (110, 5, p.byteAt (112, 118));
        p.setByteAt (110, 6, p.byteAt (112, 119));
        p.setByteAt (110, 7, (juce::uint8) juce::jmin (92, (int) p.byteAt (112, 114)));
        p.setByteAt (110, 9, mode >= 3 ? p.byteAt (112, 115) : (juce::uint8) 0);
        p.setByteAt (112, 112, 0);
        p.setByteAt (112, 113, 0);
    }
    else
    {
        p.setByteAt (110, 1, 0);
        p.setByteAt (110, 2, 0);
        if (mode >= 5)
            p.setByteAt (112, 112, (juce::uint8) juce::jmin (22, mode - 3));
    }
}

inline bool parseSingleDump (const juce::uint8* d, int size, Patch& out, bool* checksumOk = nullptr)
{
    if (! isHardwareSingleDump (d, size))
        return false;

    const int payload = size - Patch::kHeaderSize - 1;

    const bool fourPages = payload >= Patch::kPresetSizeLong + 2;
    if (! fourPages && payload < Patch::kPresetSizeShort + 1)
        return false;

    out = {};
    out.hasFourPages = fourPages;

    const int firstHalf = Patch::kHeaderSize;
    std::memcpy (out.bytes.data(), d + firstHalf, Patch::kPresetSizeShort);

    bool ok = d[firstHalf + Patch::kPresetSizeShort]
                == checksum (d, 5, firstHalf + Patch::kPresetSizeShort);

    if (fourPages)
    {
        const int secondHalf = firstHalf + Patch::kPresetSizeShort + 1;
        std::memcpy (out.bytes.data() + Patch::kPresetSizeShort, d + secondHalf, Patch::kPresetSizeShort);
        ok = ok && d[secondHalf + Patch::kPresetSizeShort]
                     == checksum (d, 5, secondHalf + Patch::kPresetSizeShort);
    }

    if (! fourPages)
        for (const auto& info : allParameters())
        {
            const int base = Patch::pageOffset (info.page);
            const int offset = base + info.index;
            if (base >= 0 && offset >= Patch::kPresetSizeShort && offset < Patch::kPresetSizeLong)
                out.bytes[(size_t) offset] = (juce::uint8) juce::jlimit (0, 127, info.defaultValue);
        }

    if (! fourPages)
        translateLegacyEffects (out);

    if (checksumOk != nullptr)
        *checksumOk = ok;

    return out.looksValid();
}

inline juce::MemoryBlock createSingleDump (const Patch& p, int bank = 0, int program = 0, int deviceId = 0x10)
{
    std::vector<juce::uint8> s;
    s.reserve (Patch::kPresetSizeLong + 16);

    for (auto b : { 0xf0, 0x00, 0x20, 0x33, 0x01 })
        s.push_back ((juce::uint8) b);
    s.push_back ((juce::uint8) deviceId);
    s.push_back (0x10);
    s.push_back ((juce::uint8) bank);
    s.push_back ((juce::uint8) program);

    for (int i = 0; i < Patch::kPresetSizeShort; ++i)
        s.push_back (p.bytes[(size_t) i]);
    s.push_back (checksum (s.data(), 5, (int) s.size()));

    if (p.hasFourPages)
    {
        for (int i = Patch::kPresetSizeShort; i < Patch::kPresetSizeLong; ++i)
            s.push_back (p.bytes[(size_t) i]);
        s.push_back (checksum (s.data(), 5, (int) s.size()));
    }

    s.push_back (0xf7);
    return { s.data(), s.size() };
}

inline juce::uint32 readVarLen (const juce::uint8*& p, const juce::uint8* end)
{
    juce::uint32 value = 0;
    while (p < end)
    {
        const juce::uint8 b = *p++;
        value = (value << 7) | (juce::uint32) (b & 0x7f);
        if ((b & 0x80) == 0)
            break;
    }
    return value;
}

inline int dataBytesForStatus (juce::uint8 status)
{
    const auto hi = status & 0xf0;
    return (hi == 0xc0 || hi == 0xd0) ? 1 : 2;
}

inline std::vector<std::vector<juce::uint8>> extractSysexFromMidiFile (const juce::uint8* d, int size)
{
    std::vector<std::vector<juce::uint8>> messages;
    if (size < 14 || std::memcmp (d, "MThd", 4) != 0)
        return messages;

    const juce::uint8* end = d + size;
    const juce::uint8* p = d + 8 + (int) ((d[4] << 24) | (d[5] << 16) | (d[6] << 8) | d[7]);

    while (p + 8 <= end && std::memcmp (p, "MTrk", 4) == 0)
    {
        p += 4;
        const size_t trackLen = ((size_t) p[0] << 24) | ((size_t) p[1] << 16)
                               | ((size_t) p[2] << 8)  | (size_t) p[3];
        p += 4;
        const juce::uint8* trackEnd = ((size_t) (end - p) >= trackLen) ? p + trackLen : end;

        juce::uint8 runningStatus = 0;
        std::vector<juce::uint8> pending;

        while (p < trackEnd)
        {
            readVarLen (p, trackEnd);
            if (p >= trackEnd)
                break;

            juce::uint8 status = *p;
            if (status & 0x80)
                ++p;
            else
                status = runningStatus;

            if (status == 0xf0 || status == 0xf7)
            {
                runningStatus = 0;
                const auto len = juce::jmin (readVarLen (p, trackEnd), (juce::uint32) (trackEnd - p));

                if (status == 0xf0)
                {
                    pending.clear();
                    pending.push_back (0xf0);
                }

                pending.insert (pending.end(), p, p + len);
                p += len;

                if (! pending.empty() && pending.back() == 0xf7)
                {
                    messages.push_back (pending);
                    pending.clear();
                }

            }
            else if (status == 0xff)
            {
                runningStatus = 0;
                if (p < trackEnd)
                    ++p;
                const auto len = juce::jmin (readVarLen (p, trackEnd), (juce::uint32) (trackEnd - p));
                p += len;
            }
            else if (status >= 0x80 && status < 0xf0)
            {
                runningStatus = status;
                p += juce::jmin ((size_t) dataBytesForStatus (status), (size_t) (trackEnd - p));
            }
            else
            {
                break;
            }
        }

        p = trackEnd;
    }

    return messages;
}

inline std::vector<Patch> parseBankFile (const juce::MemoryBlock& data)
{
    std::vector<Patch> patches;
    const auto* d = static_cast<const juce::uint8*> (data.getData());
    const int size = (int) data.getSize();

    if (size >= 4 && std::memcmp (d, "MThd", 4) == 0)
    {
        for (const auto& message : extractSysexFromMidiFile (d, size))
        {
            Patch p;
            if (parseSingleDump (message.data(), (int) message.size(), p))
                patches.push_back (p);
        }
        return patches;
    }

    for (int i = 0; i < size; ++i)
    {
        if (d[i] != 0xf0)
            continue;

        int end = i + 1;
        while (end < size && d[end] != 0xf7)
            ++end;
        if (end >= size)
            break;

        Patch p;
        if (parseSingleDump (d + i, end - i + 1, p))
            patches.push_back (p);

        i = end;
    }

    return patches;
}

inline void applyPatch (const Patch& patch, juce::AudioProcessorValueTreeState& apvts)
{
    for (const auto& info : allParameters())
    {
        auto* param = apvts.getParameter (info.id);
        if (param == nullptr)
            continue;

        const int raw = juce::jlimit (info.minValue, info.maxValue,
                                      (int) patch.byteAt (info.page, info.index));

        const int span = info.scale == ValueScale::Enum
                           ? juce::jmax (1, info.maxValue - info.minValue)
                           : juce::jmax (1, info.maxValue - info.minValue);
        const float norm = (float) (raw - info.minValue) / (float) span;

        param->beginChangeGesture();
        param->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, norm));
        param->endChangeGesture();
    }
}

inline Patch capturePatch (const juce::AudioProcessorValueTreeState& apvts, bool withFourPages = true)
{
    Patch p;
    p.hasFourPages = withFourPages;

    for (const auto& info : allParameters())
        p.setByteAt (info.page, info.index, (juce::uint8) info.defaultValue);

    for (const auto& info : allParameters())
    {
        if (auto* param = apvts.getParameter (info.id))
        {
            const int span = juce::jmax (1, info.maxValue - info.minValue);
            const int raw = info.minValue + juce::roundToInt (param->getValue() * (float) span);
            p.setByteAt (info.page, info.index, (juce::uint8) juce::jlimit (0, 127, raw));
        }
    }

    return p;
}

inline juce::String presetToJson (const juce::AudioProcessorValueTreeState& apvts, const juce::String& name,
                                  const juce::var& noteLayers = {}, const std::vector<float>* rawValues = nullptr)
{

    auto params = std::make_unique<juce::DynamicObject>();
    size_t index = 0;
    for (const auto& info : allParameters())
    {
        if (auto* param = apvts.getParameter (info.id))
            params->setProperty (juce::String (info.id),
                                 rawValues != nullptr && index < rawValues->size()
                                     ? param->convertTo0to1 ((*rawValues)[index])
                                     : param->getValue());
        ++index;
    }

    const bool hasLayers = noteLayers.isArray() && noteLayers.size() > 0;

    auto root = std::make_unique<juce::DynamicObject>();
    root->setProperty ("format", "AquaVibrioPreset");
    root->setProperty ("version", hasLayers ? 2 : 1);
    root->setProperty ("name", name);
    root->setProperty ("parameters", juce::var (params.release()));

    if (hasLayers)
        root->setProperty ("noteLayers", noteLayers);

    return juce::JSON::toString (juce::var (root.release()));
}

inline juce::String presetNameFromJson (const juce::String& json, const juce::File& fallback)
{
    const auto parsed = juce::JSON::parse (json);
    if (parsed.isObject())
    {
        const auto name = parsed.getProperty ("name", {}).toString();
        if (name.isNotEmpty())
            return name;
    }
    return fallback.getFileNameWithoutExtension();
}

inline bool applyJsonPreset (const juce::String& json, juce::AudioProcessorValueTreeState& apvts)
{
    const auto parsed = juce::JSON::parse (json);
    if (! parsed.isObject())
        return false;

    if (parsed.getProperty ("format", {}).toString() != "AquaVibrioPreset")
        return false;

    auto* params = parsed.getProperty ("parameters", {}).getDynamicObject();
    if (params == nullptr)
        return false;

    for (const auto& prop : params->getProperties())
    {
        if (auto* param = apvts.getParameter (prop.name.toString()))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, (float) prop.value));
            param->endChangeGesture();
        }
    }

    return true;
}

}
