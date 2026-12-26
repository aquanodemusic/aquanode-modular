// Aquanode Modular - AlphaBetaFX
#include "PluginAlphaBetaFXConfig.h"

namespace aqp_alphabetafx
{
    #include "Code/PluginProcessor.cpp"
    #include "Code/PluginEditor.cpp"
}

#include "../Host/PluginCatalog.h"

AQP_DEFINE_PLUGIN (AlphaBetaFXGuiModule, "alphabetafx", aqp_alphabetafx)
