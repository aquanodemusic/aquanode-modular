#pragma once
// Aquanode Modular - Aquatique

#include "../Host/PluginPrelude.h"

#define JucePlugin_Name "Aquatique"
#define JucePlugin_IsSynth 1
#define JucePlugin_WantsMidiInput 1
#define JucePlugin_ProducesMidiOutput 0
#define JucePlugin_IsMidiEffect 0

#define AQP_AQUATIQUE_SRC(file) AQP_STRINGIFY(../../Plugins/Aquatique/Code/file)
