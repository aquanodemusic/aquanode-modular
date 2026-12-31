// Granulate FX, compiled into Aquanode Modular: the plugin's sources (Aquanode
// Modular's own copy, in Source/Plugins/GranulateFX/Code, from aquanode-plugins)
// inside namespace aqp_granulatefx (see PluginPrelude.h), and its GUI module.
#include "PluginGranulateFXConfig.h"

namespace aqp_granulatefx
{
    #include "Code/PluginProcessor.cpp"
    #include "Code/PluginEditor.cpp"
}

#include "../Host/PluginCatalog.h"

AQP_DEFINE_PLUGIN (GranulateFXGuiModule, "granulatefx", aqp_granulatefx)
AQP_HEAVY_KNOBS ("granulatefx", aqp_granulatefx::GranulateAudioProcessor)      // (7.6.1) Inertia

//==============================================================================
// its sound kept in the patch (or as its file, with "Samples as file paths")
//==============================================================================
namespace
{
    using GranProc = aqp_granulatefx::GranulateAudioProcessor;

    std::shared_ptr<const juce::AudioBuffer<float>> granSoundOf (juce::AudioProcessor& p, double& rate)
    {
        auto* g = dynamic_cast<GranProc*> (&p);
        if (g == nullptr || ! g->hasSample())
            return nullptr;
        rate = g->getLoadedSampleRate();
        return std::shared_ptr<const juce::AudioBuffer<float>> (&g->getSampleBuffer(), [] (const juce::AudioBuffer<float>*) {});
    }

    void granSetSound (juce::AudioProcessor& p, std::shared_ptr<juce::AudioBuffer<float>> audio, double rate)
    {
        if (auto* g = dynamic_cast<GranProc*> (&p); g != nullptr && audio != nullptr)
            g->setSampleFromHost (std::move (*audio), rate);
    }

    juce::String granPathOf (juce::AudioProcessor& p)
    {
        auto* g = dynamic_cast<GranProc*> (&p);
        return g != nullptr ? g->getLoadedSamplePath() : juce::String();
    }

    const bool granAudioRegistered = aquanode::plugins::registerAudioAccess ("granulatefx", { granSoundOf, granSetSound, granPathOf });
}

//==============================================================================
// the patch version: the plugin whole, one module (Host/WholePluginPatch.h)
//==============================================================================
#include "../Host/WholePluginPatch.h"

namespace
{
    const aquanode::plugins::whole::Def& GranulateFXWholeModuleDef()
    {
        static const aquanode::plugins::whole::Def def = []
        {
            aquanode::plugins::whole::Def x;
            x.pluginId = "granulatefx";
            x.kind = "Effect";
            x.description = "Granulate FX whole, as one module: grains taken from the incoming audio, kept in a ring "
                            "buffer whose length you set - number, size, position, spray, window, reversed grains, each "
                            "grain's envelope, amplitude modulation, pitch and its dispersion, stereo spread and volume - "
                            "played by the plugin's own engine.";
            x.section = aquanode::ModuleSection::Effect;
            x.midi = false;
            x.audioIn = true;
            x.sideIn = false;
            return x;
        }();
        return def;
    }
}

AQP_WHOLE_PLUGIN_PATCH (GranulateFXWholeModule, GranulateFXWholeModuleDef, nullptr)
