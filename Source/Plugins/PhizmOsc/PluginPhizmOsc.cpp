// Aquanode Modular - PhizmOsc
#include "PluginPhizmOscConfig.h"
#include "../Phizmo/Code/TranswaveTables.h"

namespace aqp_phizmosc
{
    #include "Code/PluginProcessor.cpp"
    #include "Code/PluginEditor.cpp"
    #include "Code/PhizmOscWaveFactory.cpp"
}

#include "../Host/PluginCatalog.h"

AQP_DEFINE_PLUGIN (PhizmOscGuiModule, "phizmosc", aqp_phizmosc)
AQP_HEAVY_KNOBS ("phizmosc", aqp_phizmosc::TranswaveAudioProcessor)      // (7.6.1) Inertia

namespace
{
    const bool phizmOscTablesTaken = aquanode::plugins::registerTableReceiver ("phizmosc", "wavetable A",
        [] (juce::AudioProcessor& p, const std::vector<float>& frames, const juce::String& name) -> juce::String
    {
        auto* t = dynamic_cast<aqp_phizmosc::TranswaveAudioProcessor*> (&p);
        if (t == nullptr) return "it is not PhizmOsc";
        const auto wav = aquanode::plugins::tableAsWav (frames);
        const auto file = juce::File::createLegalFileName (name.isNotEmpty() ? name : juce::String ("Morph")) + ".wav";
        return t->loadWavetableFromMemory (wav, file, 2048, 0) ? juce::String() : juce::String ("PhizmOsc could not read it");
    });
}

#if AQUANODE_TEST_HARNESS

#include <sstream>
std::string aqPhizmOscRound701()
{
    std::ostringstream os;
    auto check = [&os] (bool ok, const juce::String& what) { os << (ok ? "  ok   " : "  FAIL ") << what << "\n"; };
    aqp_phizmosc::TranswaveAudioProcessor p;
    p.prepareToPlay (48000.0, 512);
    juce::String st;
    const int idx = ::twtables::indexOf ("Vowel A");
    check (idx >= 0 && p.loadBuiltinTranswave (0, idx, st) && p.getNumFrames (0) == 131 && p.getSlotOrigin (0) == 3,
           "PhizmOsc: built-in Vowel A in slot A, 131 frames, origin 3 (" + st + ")");
    juce::MemoryBlock mb;
    p.getStateInformation (mb);
    check (mb.getSize() < 20000, "PhizmOsc: its state carries the name, not the audio (" + juce::String ((int) mb.getSize()) + " bytes)");
    aqp_phizmosc::TranswaveAudioProcessor q;
    q.setStateInformation (mb.getData(), (int) mb.getSize());
    check (q.isWavetableLoaded (0) && q.getWavetableName (0) == "Vowel A" && q.getNumFrames (0) == 131 && q.getSlotOrigin (0) == 3,
           "PhizmOsc: the state reopens with the built-in rebuilt");
    bool allOk = aqp_phizmosc::TranswaveAudioProcessor::getNumFactoryPresets() == 5;
    juce::String names;
    for (int i = 0; i < aqp_phizmosc::TranswaveAudioProcessor::getNumFactoryPresets(); ++i)
    {
        aqp_phizmosc::TranswaveAudioProcessor r;
        const bool ok = r.loadFactoryPreset (i) && r.isWavetableLoaded (0) && r.getSlotOrigin (0) == 3;
        allOk = allOk && ok;
        names << aqp_phizmosc::TranswaveAudioProcessor::getFactoryPresetName (i) << " [" << r.getWavetableName (0)
              << (r.isWavetableLoaded (1) ? " + " + r.getWavetableName (1) : juce::String()) << "] ";
    }
    check (allOk, "PhizmOsc factory presets load with built-in tables: " + names);
    return os.str();
}
#endif
