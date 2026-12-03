#pragma once
// Aquanode Modular - Aqua Vibrio

#include <JuceHeader.h>
#include <array>
#include <string>
#include <unordered_map>
#include <vector>
#include "AquaVibrioParameters.h"

namespace aquavibrio
{

namespace layers
{
    enum class Scope : juce::uint8 { Voice, Chain, Global };

    inline int numParams() { return (int) allParameters().size(); }

    inline int indexOf (const juce::String& id)
    {
        static const std::unordered_map<std::string, int> map = []
        {
            std::unordered_map<std::string, int> m;
            int i = 0;
            for (const auto& p : allParameters())
                m[std::string (p.id)] = i++;
            return m;
        }();

        const auto it = map.find (id.toStdString());
        return it != map.end() ? it->second : -1;
    }

    inline const std::vector<Scope>& scopes()
    {
        static const std::vector<Scope> table = []
        {
            const juce::StringArray globalIds { "KeyMode", "ClockTempo", "InputMode", "InputSelect",
                                                "InputFollowerMode", "InputFollowerAttack",
                                                "InputFollowerRelease", "InputFollowerLevel",
                                                "ControlSmoothMode" };
            const juce::StringArray chainRegions { "distortion", "filterBank", "vocoder", "character", "eq",
                                                   "phaser", "chorus", "delay", "reverb", "granulator", "fx" };
            std::vector<Scope> v;
            for (const auto& p : allParameters())
            {
                const juce::String id (p.id), region (p.region);

                if (region == "arp" || globalIds.contains (id))
                    v.push_back (Scope::Global);
                else if (chainRegions.contains (region) || id == "InputRingmodulator" || id == "SecondOutputBalance")
                    v.push_back (Scope::Chain);
                else
                    v.push_back (Scope::Voice);
            }
            return v;
        }();
        return table;
    }

    inline Scope scopeOf (int index)
    {
        const auto& s = scopes();
        return index >= 0 && index < (int) s.size() ? s[(size_t) index] : Scope::Voice;
    }

    inline bool isGlobal (const juce::String& id) { return scopeOf (indexOf (id)) == Scope::Global; }

    inline const std::vector<int>& indicesWithScope (Scope scope)
    {
        static const std::array<std::vector<int>, 3> lists = []
        {
            std::array<std::vector<int>, 3> l;
            for (int i = 0; i < numParams(); ++i)
                l[(size_t) scopeOf (i)].push_back (i);
            return l;
        }();
        return lists[(size_t) scope];
    }

    inline juce::String noteName (int note)
    {
        return juce::MidiMessage::getMidiNoteName (note, true, true, 4);
    }
}

struct NoteLayerSnapshot
{
    static constexpr int kMaxSlots = 128 + 2;

    juce::uint64 serial { 0 };

    std::array<juce::uint8, 128> slotForNote {};

    struct Slot
    {
        int uid { 0 };
        bool live { false };
        std::vector<std::pair<int, float>> overrides;
    };

    std::vector<Slot> slots { Slot {} };

    bool sessionOpen { false };
    std::vector<float> stash;
};

}
