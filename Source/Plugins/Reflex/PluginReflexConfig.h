#pragma once
// Aquanode Modular - Reflex

#include "../Host/PluginPrelude.h"

#define JucePlugin_Name "Reflex"
#define JucePlugin_IsSynth 1
#define JucePlugin_WantsMidiInput 1
#define JucePlugin_ProducesMidiOutput 0
#define JucePlugin_IsMidiEffect 0

#define AQP_REFLEX_SRC(file) AQP_STRINGIFY(../../Plugins/Reflex/Code/file)
