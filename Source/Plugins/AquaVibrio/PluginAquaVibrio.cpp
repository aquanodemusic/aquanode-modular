// Aquanode Modular - Aqua Vibrio
#include "PluginAquaVibrioConfig.h"

namespace aqp_aquavibrio
{
    #include "Code/PluginProcessor.cpp"
    #include "Code/PluginEditor.cpp"
    #include "Code/AquaVibrioEngine.cpp"
    #include "Code/AquaVibrioMutator.cpp"
    #include "Code/AquaVibrioNoteLayerManager.cpp"
    #include "Code/AquaVibrioClassicEngine.cpp"
    #include "Code/AquaVibrioRandom.cpp"
    #include "Code/EmbeddedModules/ADSRModule.cpp"
    #include "Code/EmbeddedModules/ADelaySRModule.cpp"
    #include "Code/EmbeddedModules/AnalogDriftModule.cpp"
    #include "Code/EmbeddedModules/AquaFilterModule.cpp"
    #include "Code/EmbeddedModules/ArpModule.cpp"
    #include "Code/EmbeddedModules/BellEQModule.cpp"
    #include "Code/EmbeddedModules/ChorusModule.cpp"
    #include "Code/EmbeddedModules/CombFilterModule.cpp"
    #include "Code/EmbeddedModules/DelayModule.cpp"
    #include "Code/EmbeddedModules/EnvFollowModule.cpp"
    #include "Code/EmbeddedModules/FormantFilterModule.cpp"
    #include "Code/EmbeddedModules/GranulationModule.cpp"
    #include "Code/EmbeddedModules/LFOModule.cpp"
    #include "Code/EmbeddedModules/ModuleCore.cpp"
    #include "Code/EmbeddedModules/ModuleRegistry.cpp"
    #include "Code/EmbeddedModules/NoiseModule.cpp"
    #include "Code/EmbeddedModules/OscillatorModule.cpp"
    #include "Code/EmbeddedModules/PhaserModule.cpp"
    #include "Code/EmbeddedModules/ReverbModule.cpp"
    #include "Code/EmbeddedModules/RingModModule.cpp"
    #include "Code/EmbeddedModules/SVFFilterModule.cpp"
    #include "Code/EmbeddedModules/StereoWidthModule.cpp"
    #include "Code/EmbeddedModules/TapeWobbleModule.cpp"
    #include "Code/EmbeddedModules/VocoderModule.cpp"
    #include "Code/EmbeddedModules/WaveshaperModule.cpp"
    #include "Code/EmbeddedModules/WavetableModule.cpp"
    #include "Code/Modules/ShapedEnvModule.cpp"
    #include "Code/Modules/VibrioDistortionModule.cpp"
    #include "Code/Modules/VibrioEnvModule.cpp"
    #include "Code/Modules/VibrioLfoModule.cpp"
    #include "Code/Modules/VibrioOscModule.cpp"
}

#include "../Host/PluginCatalog.h"

AQP_DEFINE_PLUGIN (AquaVibrioGuiModule, "aquavibrio", aqp_aquavibrio)
AQP_HEAVY_KNOBS ("aquavibrio", aqp_aquavibrio::aquavibrio::AquaVibrioProcessor)      // (7.6.1) Inertia

#include "../Host/RandomPresetSources.h"
namespace
{
    const bool aquaVibrioRandomRegistered = aquanode::plugins::randompreset::registerSource ([]
    {
        aquanode::plugins::randompreset::Source s;
        s.pluginId = "aquavibrio";
        s.name = "Aqua Vibrio";
        s.lists = []
        {
            aquanode::plugins::randompreset::Lists l;
            l.kinds = aqp_aquavibrio::aquavibrio::RandomPreset::characterNames();
            l.defaultKind = (int) aqp_aquavibrio::aquavibrio::RandomPreset::Anything;
            l.engines = { "Native", "Classic" };
            return l;
        };
        s.roll = [] (juce::AudioProcessor& p, int kind, int, int engine, juce::uint32 seed) -> juce::String
        {
            using aqp_aquavibrio::aquavibrio::RandomPreset;
            auto* av = dynamic_cast<aqp_aquavibrio::aquavibrio::AquaVibrioProcessor*> (&p);
            if (av == nullptr)
                return {};

            if (auto* e = av->getState().getParameter ("EngineMode"))
                e->setValueNotifyingHost (engine == 1 ? 1.0f : 0.0f);
            auto rng = std::make_shared<juce::Random> ((juce::int64) seed);
            juce::String name;
            if (kind >= (int) RandomPreset::NumCharacters)
            {
                av->getNoteLayers().loadWholePatch ([av, rng] { RandomPreset::superRandomise (av->getState(), *rng); }, {});
                name = RandomPreset::wildName (*rng);
            }
            else
            {
                const auto c = (RandomPreset::Character) juce::jlimit (0, (int) RandomPreset::Anything, kind);
                av->getNoteLayers().loadWholePatch ([av, rng, c] { RandomPreset::generate (av->getState(), c, *rng); }, {});
                name = RandomPreset::nameFor (c, *rng);
            }
            return name;
        };
        s.presetExtension = "json";
        s.presetData = [] (juce::AudioProcessor& p, const juce::String& name, juce::MemoryBlock& out)
        {
            auto* av = dynamic_cast<aqp_aquavibrio::aquavibrio::AquaVibrioProcessor*> (&p);
            if (av == nullptr)
                return false;
            const auto n = name.isNotEmpty() ? name : juce::String ("Random");
            return aquanode::plugins::randompreset::viaTempFile ("json", [av, n] (const juce::File& f) { av->saveCurrentPatch (f, n); return f.existsAsFile(); }, out);
        };
        return s;
    }());
}
