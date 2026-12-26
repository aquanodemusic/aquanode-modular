#pragma once
// Aquanode Modular - Resonate

#include "../Host/PluginPrelude.h"

#define JucePlugin_Name "Resonate"
#define JucePlugin_IsSynth 0
#define JucePlugin_WantsMidiInput 1
#define JucePlugin_ProducesMidiOutput 0
#define JucePlugin_IsMidiEffect 0

 #define AQP_RESONATE_SRC(file) AQP_STRINGIFY(../../Plugins/Resonate/Code/file)
