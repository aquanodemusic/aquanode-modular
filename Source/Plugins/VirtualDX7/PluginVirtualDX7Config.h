#pragma once
// Aquanode Modular - VirtualDX7

#include "../Host/PluginPrelude.h"

#define JucePlugin_Name "VirtualDX7"
#define JucePlugin_IsSynth 1
#define JucePlugin_WantsMidiInput 1
#define JucePlugin_ProducesMidiOutput 0
#define JucePlugin_IsMidiEffect 0

#define INLINE_EGS 1
#if JUCE_ANDROID
 #define VDX7_USE_MTS_ESP 0
#else
 #define VDX7_USE_MTS_ESP 1
#endif

 #define AQP_VIRTUALDX7_SRC(file) AQP_STRINGIFY(../../Plugins/VirtualDX7/Code/Source/file)
