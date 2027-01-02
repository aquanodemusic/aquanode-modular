#pragma once
// Aquanode Modular - Phizmo

#include "../Host/PluginPrelude.h"
#include "../Host/NoteExpression.h"
#include "../Host/PresetIcons.h"
#include "Code/PhizmoClassic.h"

#if __has_include(<BinaryData.h>)
 #include <BinaryData.h>
#endif

#define JucePlugin_Name "Phizmo"
#define JucePlugin_IsSynth 1
#define JucePlugin_WantsMidiInput 1
#define JucePlugin_ProducesMidiOutput 0
#define JucePlugin_IsMidiEffect 0

 #define AQP_PHIZMO_SRC(file) AQP_STRINGIFY(../../Plugins/Phizmo/Code/file)
