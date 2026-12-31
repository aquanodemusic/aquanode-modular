// Aquanode Modular 7.6.0 - Bassmaker: its sources inside namespace aqp_bassmaker, and its GUI module.
#include "PluginBassmakerConfig.h"

namespace aqp_bassmaker
{
    #include "Code/PluginProcessor.cpp"
    #include "Code/PluginEditor.cpp"
}

#include "../Host/PluginCatalog.h"

AQP_DEFINE_PLUGIN (BassmakerGuiModule, "bassmaker", aqp_bassmaker)
AQP_HEAVY_KNOBS ("bassmaker", aqp_bassmaker::BassmakerProcessor)      // (7.6.1) Inertia

// new sounds for the Random Plugin Preset module, saved as .bassmaker presets
#include "../Host/RandomPresetSources.h"
namespace
{
    const bool bassmakerRandomRegistered = aquanode::plugins::randompreset::registerSource ([]
    {
        aquanode::plugins::randompreset::Source s;
        s.pluginId = "bassmaker";
        s.name = "Bassmaker";
        s.lists = [] { aquanode::plugins::randompreset::Lists l; l.kinds = aqp_bassmaker::BassmakerProcessor::rollKinds(); return l; };
        s.roll = [] (juce::AudioProcessor& p, int kind, int, int, juce::uint32 seed) -> juce::String
        {
            auto* b = dynamic_cast<aqp_bassmaker::BassmakerProcessor*> (&p);
            return b != nullptr ? b->roll (kind, seed) : juce::String();
        };
        s.presetExtension = "bassmaker";
        s.presetData = [] (juce::AudioProcessor& p, const juce::String& name, juce::MemoryBlock& out)
        {
            auto* b = dynamic_cast<aqp_bassmaker::BassmakerProcessor*> (&p);
            if (b == nullptr) return false;
            out = b->presetData (name);
            return out.getSize() > 0;
        };
        return s;
    }());
}
