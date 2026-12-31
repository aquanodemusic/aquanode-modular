// Aquanode Modular - Tidebreeze
#include "PluginTidebreezeConfig.h"

namespace aqp_tidebreeze
{
    #include "Code/TbWaves.cpp"
    #include "Code/TbPrints.cpp"
    #include "Code/TbWaveLibrary.cpp"
    #include "Code/TbPrograms.cpp"
    #include "Code/TbWaveBank.cpp"
    #include "Code/PluginProcessor.cpp"
    #include "Code/PluginEditor.cpp"
}

#include "../Host/PluginCatalog.h"

AQP_DEFINE_PLUGIN (TidebreezeGuiModule, "tidebreeze", aqp_tidebreeze)
AQP_HEAVY_KNOBS ("tidebreeze", aqp_tidebreeze::TidebreezeAudioProcessor)      // (7.6.1) Inertia

namespace aquanode::plugins::tidebreeze
{
    bool rollProgram (juce::AudioProcessor& p, int category, juce::uint32 seed)
    {
        auto* tb = dynamic_cast<aqp_tidebreeze::TidebreezeAudioProcessor*> (&p);
        if (tb == nullptr)
            return false;
        tb->rollProgram (category, seed | 1u);
        return true;
    }
}

#include "../Host/RandomPresetSources.h"
namespace
{
    const bool tidebreezeRandomRegistered = aquanode::plugins::randompreset::registerSource ([]
    {
        aquanode::plugins::randompreset::Source s;
        s.pluginId = "tidebreeze";
        s.name = "Tidebreeze";
        s.lists = []
        {
            namespace tb = aqp_tidebreeze::tb;
            aquanode::plugins::randompreset::Lists l;
            for (int c : tb::categoryMenuOrder())
                l.kinds.add (tb::categoryNames()[c]);
            l.defaultKind = l.kinds.size();
            l.kinds.add ("Surprise Me (any category)");
            l.kinds.add ("Super Random");
            return l;
        };
        s.roll = [] (juce::AudioProcessor& p, int kind, int, int, juce::uint32 seed) -> juce::String
        {
            namespace tb = aqp_tidebreeze::tb;
            auto* t = dynamic_cast<aqp_tidebreeze::TidebreezeAudioProcessor*> (&p);
            if (t == nullptr)
                return {};
            const auto& order = tb::categoryMenuOrder();
            const int n = (int) order.size();
            const int category = kind < n ? order[(size_t) juce::jmax (0, kind)] : (kind == n ? -1 : tb::kSuperRandom);
            t->rollProgram (category, seed | 1u);
            return t->programName;
        };
        s.presetExtension = "tidebreeze";
        s.presetData = [] (juce::AudioProcessor& p, const juce::String& name, juce::MemoryBlock& out)
        {
            auto* t = dynamic_cast<aqp_tidebreeze::TidebreezeAudioProcessor*> (&p);
            if (t == nullptr)
                return false;
            if (name.isNotEmpty())
                t->programName = name;
            t->getStateInformation (out);
            return out.getSize() > 0;
        };
        return s;
    }());
}

//==============================================================================
// (7.5.5) a sound sent here from another card (the Multipart Sampler's Send To)
// as its next user wave (the WAVES page)
namespace
{
    const bool tidebreezeSoundsTaken = aquanode::plugins::registerSoundReceiver ("tidebreeze", { { "its next user wave" },
        [] (juce::AudioProcessor& p, int, std::shared_ptr<juce::AudioBuffer<float>> audio, double rate, const juce::String& name) -> juce::String
    {
        auto* t = dynamic_cast<aqp_tidebreeze::TidebreezeAudioProcessor*> (&p);
        if (t == nullptr) return "it is not Tidebreeze";
        juce::String error;
        const bool ok = aquanode::plugins::withSoundFile (*audio, rate, name, [&] (const juce::File& f) { return t->loadUserWave (f, -1, error) >= 0; });
        if (ok) t->ensureProgramWaves();
        return ok ? juce::String() : (error.isNotEmpty() ? error : juce::String ("the wave could not be loaded"));
    } });
}
