// Aquanode Modular - Fruit DAW
#include "../Host/PluginCatalog.h"
#include "FruitProcessor.h"

namespace
{
    const aquanode::plugins::HostedSpec& FruitGuiSpec()
    {
        static const aquanode::plugins::HostedSpec s = []
        {
            auto x = aquanode::plugins::baseSpec ("fruitgui");
            x.create = [] () -> juce::AudioProcessor* { return new FruitProcessor(); };
            return x;
        }();
        return s;
    }
    const bool fruitCreatorRegistered = aquanode::plugins::registerCreate ("fruitgui", [] () -> juce::AudioProcessor* { return new FruitProcessor(); });
}

AQUANODE_HOSTED_PLUGIN (FruitGuiModule, FruitGuiSpec)

namespace
{
    const aquanode::plugins::HostedSpec& FruitMixerSpec()
    {
        static const aquanode::plugins::HostedSpec s = []
        {
            auto x = FruitGuiSpec();
            x.typeId = "plugin.fruitgui.mixer";
            x.displayName = "Fruit DAW - Mixer";
            x.description = "The mixer of Fruit DAW's patch version, with its Audio Out. The channel rack, piano roll and playlist are cards of their own; "
                            "the four work as one and are deleted together.";
            x.midiIn = false;
            x.defaultWidth = 900; x.defaultHeight = 440;
            return x;
        }();
        return s;
    }
}
AQUANODE_HOSTED_PLUGIN (FruitMixerModule, FruitMixerSpec)

//==============================================================================
// (7.5.5) a sound sent here from another card (the Multipart Sampler's Send To)
// as a clip on the selected track of the playlist
namespace
{
    const bool fruitSoundsTaken = aquanode::plugins::registerSoundReceiver ("fruitgui", { { "a clip in its playlist" },
        [] (juce::AudioProcessor& p, int, std::shared_ptr<juce::AudioBuffer<float>> audio, double rate, const juce::String& name) -> juce::String
    {
        auto* f = dynamic_cast<FruitProcessor*> (&p);
        if (f == nullptr || f->addSample (std::shared_ptr<const juce::AudioBuffer<float>> (std::move (audio)), rate, name) == 0)
            return "the playlist did not take it";
        return {};
    } });
}
