// Aquanode Modular - Aquatique
#include "PluginAquatiqueConfig.h"

namespace aqp_aquatique
{
    #include "Code/PluginProcessor.cpp"
    #include "Code/PluginEditor.cpp"
}

#include "../Host/PluginCatalog.h"

AQP_DEFINE_PLUGIN (AquatiqueGuiModule, "aquatique", aqp_aquatique)
AQP_HEAVY_KNOBS ("aquatique", aqp_aquatique::AquatiqueProcessor)      // (7.6.1) Inertia

namespace
{
    const bool aquatiqueTablesTaken = aquanode::plugins::registerTableReceiver ("aquatique", "oscillator 1",
        [] (juce::AudioProcessor& p, const std::vector<float>& frames, const juce::String& name) -> juce::String
    {
        auto* m = dynamic_cast<aqp_aquatique::AquatiqueProcessor*> (&p);
        if (m == nullptr) return "it is not Aquatique";
        juce::String error;

        const auto file = "Aquanode " + juce::File::createLegalFileName (name.isNotEmpty() ? name : juce::String ("Morph")) + ".wav";
        return m->loadOscTable (0, aquanode::plugins::tableAsWav (frames), file, error) >= 0 ? juce::String() : error;
    });
}

#include "../Host/RandomPresetSources.h"
namespace
{
    const bool aquatiqueRandomRegistered = aquanode::plugins::randompreset::registerSource ([]
    {
        aquanode::plugins::randompreset::Source s;
        s.pluginId = "aquatique";
        s.name = "Aquatique";
        s.lists = []
        {
            namespace gen = aqp_aquatique::aquatique::generator;
            aquanode::plugins::randompreset::Lists l;
            for (int t = 0; t <= gen::tAnything; ++t)
            {
                l.kinds.add (gen::typeName (t));
                const char* h = gen::sectionBefore (t);
                l.kindHeadings.add (h != nullptr ? juce::String (h) : juce::String());
            }
            l.kinds.add ("Super Random");
            l.defaultKind = gen::tAnything;
            for (int g = 0; g < gen::gNumGenres; ++g)
                l.genres.add (gen::genreName (g));
            l.defaultGenre = gen::gAny;
            return l;
        };
        s.roll = [] (juce::AudioProcessor& p, int kind, int genre, int, juce::uint32) -> juce::String
        {
            namespace gen = aqp_aquatique::aquatique::generator;
            auto* m = dynamic_cast<aqp_aquatique::AquatiqueProcessor*> (&p);
            if (m == nullptr)
                return {};
            const int type = kind > gen::tAnything ? -1 : juce::jlimit (0, (int) gen::tAnything, kind);
            return m->generatePatch (type, juce::jlimit (0, (int) gen::gNumGenres - 1, genre));
        };
        s.presetExtension = "aquatique";
        s.presetData = [] (juce::AudioProcessor& p, const juce::String& name, juce::MemoryBlock& out)
        {
            auto* m = dynamic_cast<aqp_aquatique::AquatiqueProcessor*> (&p);
            if (m == nullptr)
                return false;
            if (name.isNotEmpty())
                m->extra.name = name.toStdString();
            out = m->presetData();
            return out.getSize() > 0;
        };
        return s;
    }());
}
