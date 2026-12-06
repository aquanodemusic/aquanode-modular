#pragma once
// Additive Keys inside Aquanode Modular: the context its original sources are compiled
// in - by PluginAdditiveKeys.cpp (the whole plugin, for its GUI version) and by any
// other file that includes its headers the same way:
//     #include "PluginAdditiveKeysConfig.h"
//     namespace aqp_additivekeys { #include AQP_ADDITIVEKEYS_SRC(PluginProcessor.h) }
#include "../Host/PluginPrelude.h"
// (7.5.0) the wavetables of sines (Roll, Built-in, Tools) and the silver-and-glass look, shared with
// the app (before the plugin's namespace opens: the plugin reaches them as ::aquanode::...)
#include "../../Modules/SoundGeneration/Wavetables/AdditiveWavetableTables.h"
#include "../../Modules/Shared/MetalLook.h"

#define JucePlugin_Name "Additive Keys"
#define JucePlugin_IsSynth 1
#define JucePlugin_WantsMidiInput 1
#define JucePlugin_ProducesMidiOutput 0
#define JucePlugin_IsMidiEffect 0

// where Aquanode Modular's copy of the plugin's sources is, relative to
// src/Plugins:
//     #include AQP_ADDITIVEKEYS_SRC(PluginProcessor.h)
 #define AQP_ADDITIVEKEYS_SRC(file) AQP_STRINGIFY(../../Plugins/AdditiveKeys/Code/file)
