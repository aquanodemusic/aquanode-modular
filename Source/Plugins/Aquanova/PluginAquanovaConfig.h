#pragma once
// Aquanode Modular - Aquanova

#include "../Host/PluginPrelude.h"

#define JucePlugin_Name "AquaNova"
#define JucePlugin_IsSynth 1
#define JucePlugin_WantsMidiInput 1
#define JucePlugin_ProducesMidiOutput 0
#define JucePlugin_IsMidiEffect 0

 #define AQP_AQUANOVA_SRC(file) AQP_STRINGIFY(../../Plugins/Aquanova/Code/file)
