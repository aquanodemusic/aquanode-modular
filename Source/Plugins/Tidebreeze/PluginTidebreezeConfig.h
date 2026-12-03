#pragma once
// Aquanode Modular - Tidebreeze

#include "../Host/PluginPrelude.h"

#define JucePlugin_Name "Tidebreeze"
#define JucePlugin_IsSynth 1
#define JucePlugin_WantsMidiInput 1
#define JucePlugin_ProducesMidiOutput 0
#define JucePlugin_IsMidiEffect 0

#define AQP_TIDEBREEZE_SRC(file) AQP_STRINGIFY(../../Plugins/Tidebreeze/Code/file)
