#pragma once
// Aquanode Modular - PhizmOsc

#include "../Host/PluginPrelude.h"
#include "../Host/NoteExpression.h"
#include "../Host/PresetIcons.h"
#include "../Phizmo/Code/PhizmoClassic.h"

#define JucePlugin_Name "PhizmOsc"
#define JucePlugin_IsSynth 1
#define JucePlugin_WantsMidiInput 1
#define JucePlugin_ProducesMidiOutput 0
#define JucePlugin_IsMidiEffect 0

 #define AQP_PHIZMOSC_SRC(file) AQP_STRINGIFY(../../Plugins/PhizmOsc/Code/file)
