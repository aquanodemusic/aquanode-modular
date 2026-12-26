// Aquanode Modular - VirtualDX7
/*
    RomStore.h  -  runtime loading of the DX7 firmware and factory voice data.

    Nothing copyrighted ships with this plugin. The bit-accurate engine needs
    the original firmware ROM to run at all, and the factory cartridge banks are
    likewise the hardware's, so both are loaded from files the user points us at.

    What the user can supply:

      dx7.bin     16384 bytes   the HD6303 firmware. Required for the emulated
                                engine; without it the plugin runs the native
                                engine instead (see NativeFM.h).
      voices.bin  32768 bytes   the eight factory cartridge banks, 4096 each.
                                Optional. Without it the factory bank selector
                                offers the bundled starter bank instead.

    The third file the original project embedded, example.ram, is deliberately
    NOT loadable here: it is a dump of a real machine's battery-backed memory
    and is not needed. The firmware boots perfectly well from a RAM image we
    synthesise ourselves out of whatever voice bank is available, which is what
    buildBatteryRam() below does.

    Ownership: each plugin instance owns one RomStore (see
    VDX7AudioProcessor::roms_). There is no process-wide sharing any more - two
    instances in the same project can have completely independent ROM
    situations (one loaded, one not; two different files; etc). What each
    instance loaded is written into that instance's own plugin state
    (romPath_ / voicesPath_ in PluginProcessor), so reopening a project puts
    every instance back the way it was, individually.

    The one place bytes still have to cross an instance boundary is the
    emulator itself: External/dx7.cc reaches ROM/voice data through two
    process-wide pointers (`vdx7_firmware_rom`, `vdx7_factory_voices`) because
    that is how the original single-instance code was written. PluginProcessor
    handles that by pointing those two pointers at *this* instance's bytes
    immediately before, and only for the duration of, each call into the
    emulator - see the RomPointerScope guard next to their definition.

    GPLv3.
*/
#pragma once
#include <JuceHeader.h>

#include <vector>
#include <mutex>
#include <memory>
#include <cstdint>
#include <cstring>

namespace vdx7 {

static constexpr size_t kFirmwareSize   = 16384;
static constexpr size_t kBankSize       = 4096;
static constexpr int    kNumFactoryBanksMax = 8;
static constexpr size_t kVoicesSize     = kBankSize * kNumFactoryBanksMax;
static constexpr size_t kBatteryRamSize = 6144;

class RomStore
{
public:
    RomStore() = default;

    bool hasFirmware() const { std::lock_guard<std::mutex> l (m_); return ! firmware_.empty(); }
    bool hasVoices()   const { std::lock_guard<std::mutex> l (m_); return ! voices_.empty(); }

    juce::String firmwareSource() const { std::lock_guard<std::mutex> l (m_); return firmwareSrc_; }
    juce::String voicesSource()   const { std::lock_guard<std::mutex> l (m_); return voicesSrc_; }

    const uint8_t* firmwareData() const { std::lock_guard<std::mutex> l (m_); return firmware_.empty() ? nullptr : firmware_.data(); }
    const uint8_t* voicesData()   const { std::lock_guard<std::mutex> l (m_); return voices_.empty()   ? nullptr : voices_.data(); }

    bool loadFirmware (const void* data, size_t size,
                       const juce::String& source, juce::String& errorOut)
    {
        if (data == nullptr || size == 0)
        {
            errorOut = "The file could not be read.";
            return false;
        }

        const uint8_t* p = static_cast<const uint8_t*> (data);

        if (size < kFirmwareSize)
        {
            errorOut = "That file is " + juce::String ((int) size)
                     + " bytes; the DX7 firmware ROM is 16384.";
            return false;
        }

        std::vector<uint8_t> image (p, p + kFirmwareSize);

        if (! looksLikeFirmware (image))
        {
            errorOut = "That does not look like a DX7 firmware ROM "
                       "(the 6303 reset vector is missing).";
            return false;
        }

        {
            std::lock_guard<std::mutex> l (m_);
            firmware_   = std::move (image);
            firmwareSrc_ = source;
        }
        publish();
        return true;
    }

    bool loadVoices (const void* data, size_t size,
                     const juce::String& source, juce::String& errorOut)
    {
        if (data == nullptr || size < kBankSize)
        {
            errorOut = "That file is too small to contain a 32-voice bank.";
            return false;
        }

        const uint8_t* p = static_cast<const uint8_t*> (data);

        const size_t usable = juce::jmin (size, kVoicesSize);
        const size_t banks  = usable / kBankSize;

        if (banks == 0)
        {
            errorOut = "That file is not a whole number of 4096-byte banks.";
            return false;
        }

        std::vector<uint8_t> image (kVoicesSize);
        for (size_t b = 0; b < (size_t) kNumFactoryBanksMax; ++b)
            std::memcpy (image.data() + b * kBankSize,
                         p + (b % banks) * kBankSize, kBankSize);

        {
            std::lock_guard<std::mutex> l (m_);
            voices_    = std::move (image);
            voicesSrc_ = source;
            numRealBanks_ = (int) banks;
        }
        publish();
        return true;
    }

    void clearFirmware()
    {
        { std::lock_guard<std::mutex> l (m_); firmware_.clear(); firmwareSrc_.clear(); }
        publish();
    }

    void clearVoices()
    {
        { std::lock_guard<std::mutex> l (m_); voices_.clear(); voicesSrc_.clear(); numRealBanks_ = 0; }
        publish();
    }

    int numRealBanks() const { std::lock_guard<std::mutex> l (m_); return numRealBanks_; }

    bool copyBank (int index, uint8_t* dest4096) const
    {
        std::lock_guard<std::mutex> l (m_);
        if (voices_.empty()) return false;
        index = juce::jlimit (0, kNumFactoryBanksMax - 1, index);
        std::memcpy (dest4096, voices_.data() + (size_t) index * kBankSize, kBankSize);
        return true;
    }

    std::vector<uint8_t> buildBatteryRam (const uint8_t* fallbackBank4096) const
    {
        std::vector<uint8_t> ram (kBatteryRamSize, 0);

        std::lock_guard<std::mutex> l (m_);
        if (! voices_.empty())
            std::memcpy (ram.data(), voices_.data(), kBankSize);
        else if (fallbackBank4096 != nullptr)
            std::memcpy (ram.data(), fallbackBank4096, kBankSize);

        return ram;
    }

    bool tryLoadFromPath (const juce::String& path, bool isFirmware)
    {
       #if JUCE_ANDROID
        juce::ignoreUnused (path, isFirmware);
        return false;
       #else
        if (path.isEmpty()) return false;

        juce::File f (path);
        if (! f.existsAsFile()) return false;

        juce::MemoryBlock mb;
        if (! f.loadFileAsData (mb)) return false;

        juce::String err;
        return isFirmware ? loadFirmware (mb.getData(), mb.getSize(), path, err)
                          : loadVoices   (mb.getData(), mb.getSize(), path, err);
       #endif
    }

    juce::ChangeBroadcaster changed;

private:

    static bool looksLikeFirmware (const std::vector<uint8_t>& image)
    {
        if (image.size() < kFirmwareSize) return false;

        const uint16_t reset = (uint16_t) ((image[kFirmwareSize - 2] << 8)
                                          | image[kFirmwareSize - 1]);
        if (reset < 0xC000) return false;

        size_t same = 0;
        for (size_t i = 1; i < 512; ++i)
            if (image[i] == image[0]) ++same;
        return same < 500;
    }

    void publish()
    {
        juce::MessageManager::callAsync ([this] { changed.sendChangeMessage(); });
    }

    mutable std::mutex m_;
    std::vector<uint8_t> firmware_, voices_;
    juce::String firmwareSrc_, voicesSrc_;
    int numRealBanks_ = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RomStore)
};

}
