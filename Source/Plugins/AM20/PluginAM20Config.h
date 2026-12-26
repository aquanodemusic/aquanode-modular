#pragma once
// Aquanode Modular - AM-20

#include "../Host/PluginPrelude.h"

#define JucePlugin_Name "AM-20"
#define JucePlugin_IsSynth 1
#define JucePlugin_WantsMidiInput 1
#define JucePlugin_ProducesMidiOutput 0
#define JucePlugin_IsMidiEffect 0

#define AQP_AM20_SRC(file) AQP_STRINGIFY(../../Plugins/AM20/Code/file)
