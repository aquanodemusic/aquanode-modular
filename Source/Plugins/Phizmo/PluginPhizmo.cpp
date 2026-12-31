// Aquanode Modular - Phizmo
#include "PluginPhizmoConfig.h"
#include "Code/TranswaveTables.h"

namespace aqp_phizmo
{
    #include "Code/PluginProcessor.cpp"
    #include "Code/PluginEditor.cpp"
    #include "Code/PhizmoBandlimit.cpp"
    #include "Code/PhizmoWaveFactory.cpp"
    #include "Code/PhizmoPatchVoice.cpp"
    #include "Code/PhizmoPresetBank.cpp"
    #include "Code/PhizmoRandomPreset.cpp"
}

#include "../Host/PluginCatalog.h"

AQP_DEFINE_PLUGIN (PhizmoGuiModule, "phizmo", aqp_phizmo)
AQP_HEAVY_KNOBS ("phizmo", aqp_phizmo::PhizmoAudioProcessor)      // (7.6.1) Inertia

namespace aquanode::plugins::phizmo
{
    bool randomPreset (juce::AudioProcessor& p, int style, juce::uint32 seed)
    {
        auto* ph = dynamic_cast<aqp_phizmo::PhizmoAudioProcessor*> (&p);
        juce::String status;
        return ph != nullptr && ph->randomPreset (style, (juce::int64) seed | 1, status);
    }
}

#include "../Host/RandomPresetSources.h"
namespace
{
    const bool phizmoRandomRegistered = aquanode::plugins::randompreset::registerSource ([]
    {
        aquanode::plugins::randompreset::Source s;
        s.pluginId = "phizmo";
        s.name = "Phizmo";
        s.lists = []
        {
            using P = aqp_phizmo::PhizmoAudioProcessor;
            aquanode::plugins::randompreset::Lists l;
            for (int i = 0; i < (int) P::NumRandomStyles; ++i)
                l.kinds.add (P::randomStyleName (i));
            l.defaultKind = (int) P::RandSurprise;
            return l;
        };
        s.roll = [] (juce::AudioProcessor& p, int kind, int, int, juce::uint32 seed) -> juce::String
        {
            auto* ph = dynamic_cast<aqp_phizmo::PhizmoAudioProcessor*> (&p);
            juce::String status;
            if (ph == nullptr || ! ph->randomPreset (kind, (juce::int64) seed | 1, status))
                return {};
            return ph->getCurrentPresetName().isNotEmpty() ? ph->getCurrentPresetName() : status;
        };
        s.presetExtension = "phizmo";
        s.presetData = [] (juce::AudioProcessor& p, const juce::String& name, juce::MemoryBlock& out)
        {
            auto* ph = dynamic_cast<aqp_phizmo::PhizmoAudioProcessor*> (&p);
            if (ph == nullptr)
                return false;
            if (name.isNotEmpty())
                ph->setCurrentPresetName (name);
            return aquanode::plugins::randompreset::viaTempFile ("phizmo", [ph] (const juce::File& f) { return ph->savePreset (f); }, out);
        };
        return s;
    }());
}

#if AQUANODE_TEST_HARNESS

bool aqPhizmoGenerate (juce::AudioProcessor& p, int seed)
{
    auto* ph = dynamic_cast<aqp_phizmo::PhizmoAudioProcessor*> (&p);
    if (ph == nullptr) return false;
    juce::String status;
    return ph->generateRandomWavetable (0, (juce::int64) seed, 64, ph->getCycleSizeParam (0), status, 0)
        && ph->generateRandomWavetable (1, (juce::int64) seed + 1, 64, ph->getCycleSizeParam (1), status, 0);
}
#endif

#if AQUANODE_TEST_HARNESS

#include <sstream>
std::string aqPhizmoRound701()
{
    std::ostringstream os;
    auto check = [&os] (bool ok, const juce::String& what) { os << (ok ? "  ok   " : "  FAIL ") << what << "\n"; };
    aqp_phizmo::PhizmoAudioProcessor p;
    p.prepareToPlay (48000.0, 512);
    juce::String st;
    const int idx = ::twtables::indexOf ("Deep Gong");
    check (idx >= 0 && p.loadBuiltinTranswave (3, idx, st) && p.getNumFrames (3) == 74 && p.getSlotOrigin (3) == 3,
           "Phizmo: built-in Deep Gong in slot 3, 74 frames (" + st + ")");
    juce::MemoryBlock mb;
    p.getStateInformation (mb);
    aqp_phizmo::PhizmoAudioProcessor q;
    q.setStateInformation (mb.getData(), (int) mb.getSize());
    check (q.isWavetableLoaded (3) && q.getWavetableName (3) == "Deep Gong" && q.getNumFrames (3) == 74,
           "Phizmo: the state reopens with the built-in rebuilt (" + juce::String ((int) mb.getSize()) + " bytes)");
    int builtins = 0, slots = 0;
    for (int seed = 1; seed <= 24; ++seed)
    {
        aqp_phizmo::PhizmoAudioProcessor r;
        r.prepareToPlay (48000.0, 512);
        juce::String s2;
        r.randomPreset (seed % 8, seed * 7919, s2);
        for (int sl = 0; sl < 8; ++sl)
            if (r.isWavetableLoaded (sl)) { ++slots; if (r.getSlotOrigin (sl) == 3) ++builtins; }
    }
    check (builtins > 0 && builtins < slots, "Phizmo random presets: " + juce::String (builtins) + " of " + juce::String (slots)
           + " tables are built-in transwaves");
    return os.str();
}
#endif
