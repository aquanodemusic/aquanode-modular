// Aquanode Modular - Resonate
#include "PluginResonateConfig.h"

namespace aqp_resonate
{
    #include "Code/PluginProcessor.cpp"
    #include "Code/PluginEditor.cpp"
}

#include "../Host/PluginCatalog.h"

AQP_DEFINE_PLUGIN (ResonateGuiModule, "resonate", aqp_resonate)
