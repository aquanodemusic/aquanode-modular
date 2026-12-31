// Aquanode Modular - AlphaBeta
#include "PluginAlphaBetaConfig.h"

namespace aqp_alphabeta
{
    #include "Code/PluginProcessor.cpp"
    #include "Code/PluginEditor.cpp"
    #include "Code/Alpha3Import.cpp"
    #include "Code/CrtMatrix.cpp"
    #include "Code/OrigPanel.cpp"
    #include "Code/RandomPatch.cpp"
}

#include "../Host/PluginCatalog.h"

AQP_DEFINE_PLUGIN (AlphaBetaGuiModule, "alphabeta", aqp_alphabeta)
AQP_HEAVY_KNOBS ("alphabeta", aqp_alphabeta::AlphaBetaAudioProcessor)      // (7.6.1) Inertia

#include "../Host/RandomPresetSources.h"
namespace
{
    const bool alphaBetaRandomRegistered = aquanode::plugins::randompreset::registerSource ([]
    {
        aquanode::plugins::randompreset::Source s;
        s.pluginId = "alphabeta";
        s.name = "AlphaBeta";
        s.lists = []
        {
            using namespace aqp_alphabeta;
            aquanode::plugins::randompreset::Lists l;
            const auto names = RandomPatch::characterNames();
            const int nc = names.size() - 2;
            for (int i = 0; i < nc; ++i)
            {
                l.kinds.add (names[i]);
                l.kindHeadings.add (RandomPatch::sectionBefore (i));
            }
            l.kinds.add ("Keys");  l.kindHeadings.add ("From the Alpha presets");
            l.kinds.add ("FX");    l.kindHeadings.add ({});
            l.kinds.add ("Drum");  l.kindHeadings.add ({});
            l.defaultKind = l.kinds.size();
            l.kinds.add ("Anything");      l.kindHeadings.add ("Surprise");
            l.kinds.add ("Super Random");  l.kindHeadings.add ({});
            l.engines = { "Native", "Classic" };
            return l;
        };
        s.roll = [] (juce::AudioProcessor& p, int kind, int, int engine, juce::uint32 seed) -> juce::String
        {
            using namespace aqp_alphabeta;
            auto* ab = dynamic_cast<AlphaBetaAudioProcessor*> (&p);
            if (ab == nullptr)
                return {};
            auto& st = ab->apvts;
            const bool orig = engine == 1;
            if (auto* e = st.getParameter (OrigP::ENGINE))
                e->setValueNotifyingHost (orig ? 1.0f : 0.0f);

            juce::Random rng ((juce::int64) seed);
            const auto names = RandomPatch::characterNames();
            const int nc = names.size() - 2;
            enum { KEYS = 0, FX, DRUM, ANYTHING, SUPER };
            const int extra = kind - nc;
            auto origMode = [] (int ex) { switch (ex) { case KEYS: return 2; case FX: return 5; case DRUM: return 6; case ANYTHING: return 0; default: return -1; } };
            juce::String name;
            if (orig)
            {
                int mode = extra >= 0 ? origMode (extra) : -1;
                if (extra < 0)
                {
                    const auto label = names[juce::jlimit (0, nc - 1, kind)];
                    if (label == "Bass") mode = 1; else if (label == "Lead") mode = 3; else if (label == "Pad") mode = 4;
                }
                if (mode >= 0)
                    name = OrigPanel::randomizeState (*ab, rng, mode);
                else
                {
                    EngineTransfer::Snapshot keep; keep.take (st, false);
                    name = RandomPatch::generate (st, extra < 0 ? kind : RandomPatch::superRandomIndex(), rng);
                    EngineTransfer::nativeToOriginal (st);
                    keep.restore();
                }
            }
            else
            {
                if (extra < 0)              name = RandomPatch::generate (st, kind, rng);
                else if (extra == ANYTHING) name = RandomPatch::generate (st, RandomPatch::anythingIndex(), rng);
                else if (extra >= SUPER)    name = RandomPatch::generate (st, RandomPatch::superRandomIndex(), rng);
                else
                {
                    EngineTransfer::Snapshot keep; keep.take (st, true);
                    name = OrigPanel::randomizeState (*ab, rng, origMode (extra));
                    EngineTransfer::originalToNative (st);
                    keep.restore();
                }
            }
            ab->setPatchName (name);
            return name;
        };
        s.presetExtension = "abpreset";
        s.presetData = [] (juce::AudioProcessor& p, const juce::String& name, juce::MemoryBlock& out)
        {
            auto* ab = dynamic_cast<aqp_alphabeta::AlphaBetaAudioProcessor*> (&p);
            if (ab == nullptr)
                return false;
            if (name.isNotEmpty())
                ab->setPatchName (name);
            ab->getPresetInformation (out);
            return out.getSize() > 0;
        };
        return s;
    }());
}

namespace
{
    const bool alphaBetaTablesTaken = aquanode::plugins::registerTableReceiver ("alphabeta", "OSC 1 A",
        [] (juce::AudioProcessor& p, const std::vector<float>& frames, const juce::String& name) -> juce::String
    {
        using namespace aqp_alphabeta;
        auto* ab = dynamic_cast<AlphaBetaAudioProcessor*> (&p);
        if (ab == nullptr) return "it is not AlphaBeta";
        const auto wav = aquanode::plugins::tableAsWav (frames);
        auto file = juce::File::getSpecialLocation (juce::File::tempDirectory)
                        .getChildFile (juce::File::createLegalFileName (name.isNotEmpty() ? name : juce::String ("Morph")) + ".wav");
        if (! file.replaceWithData (wav.getData(), wav.getSize())) return "the table could not be handed over";
        const auto error = ab->loadWavetable (0, file, 2048);
        file.deleteFile();
        if (error.isNotEmpty()) return error;
        if (auto* prm = ab->apvts.getParameter (PID::O1WA))
            prm->setValueNotifyingHost (prm->convertTo0to1 ((float) MonoOsc::TABLE));
        return {};
    });
}
