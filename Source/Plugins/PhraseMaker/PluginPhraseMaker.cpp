// Phrase Maker, compiled into Aquanode Modular: its sources (Code/, written for
// Aquanode Modular, in namespace phrasemaker) and its GUI module.
#include "../Host/PluginPrelude.h"
#include "../../Modules/Shared/SampleBits.h"

#include "Code/PluginProcessor.cpp"
#include "Code/PluginEditor.cpp"

#include "../Host/PluginCatalog.h"

AQP_DEFINE_PLUGIN (PhraseMakerGuiModule, "phrasemaker", aqp_phrasemaker)
AQP_HEAVY_KNOBS ("phrasemaker", phrasemaker::PhraseMakerProcessor)      // (7.6.1) Inertia

//==============================================================================
// (7.5.5) a sound sent here from another card (the Multipart Sampler's Send To)
// into a lane
namespace
{
    juce::StringArray phraseLanes()
    {
        juce::StringArray a;
        for (int i = 1; i <= 12; ++i) a.add ("lane " + juce::String (i));
        return a;
    }
    const bool phraseSoundsTaken = aquanode::plugins::registerSoundReceiver ("phrasemaker", { phraseLanes(),
        [] (juce::AudioProcessor& p, int lane, std::shared_ptr<juce::AudioBuffer<float>> audio, double rate, const juce::String& name) -> juce::String
    {
        auto* m = dynamic_cast<phrasemaker::PhraseMakerProcessor*> (&p);
        if (m == nullptr || ! m->loadLaneSample (lane, std::make_unique<juce::MemoryInputStream> (aquanode::plugins::soundAsWav (*audio, rate)), name))
            return "the lane did not take it";
        return {};
    } });
}
