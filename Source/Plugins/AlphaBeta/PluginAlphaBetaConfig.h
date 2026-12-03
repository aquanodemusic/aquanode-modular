#pragma once
// Aquanode Modular - AlphaBeta

#include "../Host/PluginPrelude.h"

#define JucePlugin_Name "AlphaBeta"
#define JucePlugin_IsSynth 1
#define JucePlugin_WantsMidiInput 1
#define JucePlugin_ProducesMidiOutput 0
#define JucePlugin_IsMidiEffect 0

 #define AQP_ALPHABETA_SRC(file) AQP_STRINGIFY(../../Plugins/AlphaBeta/Code/file)
