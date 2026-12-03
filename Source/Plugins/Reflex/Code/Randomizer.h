#pragma once
// Aquanode Modular - Reflex
#include "Params.h"
#include <array>
#include <random>
#include <string>
#include <vector>

namespace rfx { namespace randomizer {

using Patch = std::array<float, NumParams>;

enum class Kind { Category, Anything, SuperRandom, Mutate, Blend };
struct MenuEntry { std::string name; Kind kind; int category; std::string heading; };
const std::vector<MenuEntry>& menu();

Patch generate(int menuIndex, const Patch& current, float variation, std::mt19937& rng, std::string& name);

} }
