#pragma once
// Vita in Aquanode Modular (6.9.12): wavetables of its own, without any files.
//  - the Aquanode Tables: a default set, made by the generator below with fixed settings
//  - the Aquatique Tables: Aquatique's 87 table names - the user's own table file for one where
//    Aquatique would find it (its folders), else Aquatique's own stand-in for it
//  - Generate: a new table of a kind each time (a sweep, so the frame knob always has somewhere to go)
// Everything is computed here (Aquatique's table recipes and some of Vita's own); no table data is shipped.

#include "JuceHeader.h"
#include "json/json.h"

#include <string>
#include <vector>

using json = nlohmann::json;

namespace VitaWavetables {
  // the generator's kinds, and a new table of one (seed: which one)
  const std::vector<std::string>& generatorKinds();
  json generate(int kind, uint32_t seed);

  // the default set
  const std::vector<std::string>& defaultNames();
  json defaultTable(int index);

  // Aquatique's tables: a file of the user's for it (or File()), else Aquatique's stand-in
  int aquatiqueCount();
  std::string aquatiqueName(int slot);
  File aquatiqueFile(int slot);
  json aquatiqueStandIn(int slot);

  // frames of 2048 samples into a table Vita loads (a wave source of keyframes across the frames)
  json fromFrames(const std::string& name, const std::vector<float>& frames);

  // (6.9.15) the same tables as 2048-sample frames (raw; prepareFrames evens them out)
  std::vector<float> generateFrames(int kind, uint32_t seed, std::string& name);
  std::vector<float> defaultFrames(int index, std::string& name);
  std::vector<float> aquatiqueFrames(int slot);
  std::vector<float> prepareFrames(const std::vector<float>& frames);
}
