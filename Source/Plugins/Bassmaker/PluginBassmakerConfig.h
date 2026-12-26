#pragma once
// Bassmaker inside Aquanode Modular: the context its sources are compiled in
// (by PluginBassmaker.cpp, inside namespace aqp_bassmaker).
#include "../Host/PluginPrelude.h"
#include "../Host/HostedPlugin.h"                                     // SongPlayer
#include "../../Modules/SoundGeneration/Oscillators/Acid303Module.h"   // the arpeggiator's patterns are the 303 module's

// the standard headers its sources include (they must be in before the namespace opens)
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <utility>
#include <vector>

#define JucePlugin_Name "Bassmaker"
#define JucePlugin_IsSynth 1
#define JucePlugin_WantsMidiInput 1
#define JucePlugin_ProducesMidiOutput 0
#define JucePlugin_IsMidiEffect 0
