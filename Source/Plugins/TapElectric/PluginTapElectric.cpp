// Aquanode Modular - TapElectric
#include "PluginTapElectricConfig.h"

namespace aqp_tapelectric
{
    #include "Code/PluginProcessor.cpp"
    #include "Code/PluginEditor.cpp"
}

#include "../Host/PluginCatalog.h"

AQP_DEFINE_PLUGIN (TapElectricGuiModule, "tapelectric", aqp_tapelectric)
AQP_HEAVY_KNOBS ("tapelectric", aqp_tapelectric::TapElectricAudioProcessor)      // (7.6.1) Inertia
