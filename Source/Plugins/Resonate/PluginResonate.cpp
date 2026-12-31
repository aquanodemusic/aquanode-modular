// Aquanode Modular - Resonate
#include "PluginResonateConfig.h"

namespace aqp_resonate
{
    #include "Code/PluginProcessor.cpp"
    #include "Code/PluginEditor.cpp"
}

#include "../Host/PluginCatalog.h"

AQP_DEFINE_PLUGIN (ResonateGuiModule, "resonate", aqp_resonate)
AQP_HEAVY_KNOBS ("resonate", aqp_resonate::ResonateAudioProcessor)      // (7.6.1) Inertia
