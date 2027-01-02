#pragma once
// Aquanode Modular - Phizmo, PhizmOsc : the waves and presets they had at first (7.6.3)
//
// The first Phizmo made its transwaves itself, from a seed each: 36 of them in its 38 presets. The generator is
// still the same, so a wave here is its kind and its seed, and comes out sample for sample as it was. The presets
// have every knob in common with today's factory presets (20 of them under another name); what differs is the waves.
#include <cstdint>
#include <cstring>

namespace phizmo_classic
{
    struct Wave { const char* name; int archetype; std::int64_t seed; };
    constexpr int kFrames = 131, kCycle = 2048;
    inline constexpr Wave kWaves[] =
    {
        { "Analog Smooth 1", 3, -563179830205422456LL },
        { "Analog Smooth 2", 3, 6411520437001262478LL },
        { "Analog Smooth 3", 3, -2078572457183189445LL },
        { "Analog Smooth 4", 3, 4728008373080319311LL },
        { "Analog Smooth 5", 3, -1889142223960171298LL },
        { "Bell Stack 1", 2, 8567565897011303010LL },
        { "Bell Stack 2", 2, 1916448189232766209LL },
        { "Bell Stack 3", 2, 3400977663669822626LL },
        { "Bell Stack 4", 2, 639026927210595591LL },
        { "Bell Stack 5", 2, -2916732040593359622LL },
        { "Comb Groove", 6, -7704820012308413529LL },
        { "Formant", 1, -3692130063815634476LL },
        { "Hollow 1", 5, 6512343894648172838LL },
        { "Hollow 2", 5, -5235049555107948548LL },
        { "Hollow 3", 5, 8111889870115971562LL },
        { "Hollow 4", 5, 9130528854370584161LL },
        { "Hollow 5", 5, 6946188670066588813LL },
        { "Organ Drawbar 1", 7, 8020617420651664626LL },
        { "Organ Drawbar 2", 7, 2862316336214177707LL },
        { "Random 1", 4, 832147355746991152LL },
        { "Random 2", 4, 3958885051254103704LL },
        { "Random 3", 4, 6617507569837259851LL },
        { "Random 4", 4, 418632752385073619LL },
        { "Random 5", 4, 3741991634493629920LL },
        { "Resonant Sweep 1", 0, 4856568913383637486LL },
        { "Resonant Sweep 2", 0, 499775189102228378LL },
        { "Resonant Sweep 3", 0, 2627276668034926350LL },
        { "Resonant Sweep 4", 0, -2435067364449126165LL },
        { "Resonant Sweep 5", 0, -921779677491362916LL },
        { "Resonant Sweep 6", 0, 3324506557790923404LL },
        { "Resonant Sweep 7", 0, 8728430532336217991LL },
        { "Resonant Sweep 8", 0, 7527523348752975354LL },
        { "Resonant Sweep 9", 0, 9056783569606491573LL },
        { "Resonant Sweep 10", 0, -8507152277397923164LL },
        { "Resonant Sweep 11", 0, -1555487335253350865LL },
        { "Resonant Sweep 12", 0, 6394084650742557630LL },
    };
    inline constexpr int kNumWaves = (int) (sizeof (kWaves) / sizeof (kWaves[0]));
    // one of them by what made it (-1: another wave)
    inline int waveOf (std::int64_t seed, int archetype)
    {
        for (int i = 0; i < kNumWaves; ++i) if (kWaves[i].seed == seed && kWaves[i].archetype == archetype) return i;
        return -1;
    }

    // a preset: the factory preset that has its knobs, and the wave of each slot (two to a sound; -1: none)
    struct Preset { const char* name; const char* knobs; signed char waves[8]; };
    inline constexpr Preset kPresets[] =
    {
        { "4 Analog Strings", "4 Analogs", { 12, -1, 0, -1, 24, -1, 5, -1 } },
        { "Analog Arpeggiator", "Ana Arp Selects", { 25, -1, 12, -1, 24, -1, -1, -1 } },
        { "Analog String Pad", "AnaStrng Pad", { 0, 26, 1, -1, 27, -1, -1, -1 } },
        { "Anno Bass", "Anno Bass", { 13, 28, 2, -1, 1, -1, 14, -1 } },
        { "Annoyer", "Annoyer", { 13, 28, 2, -1, 1, -1, 14, -1 } },
        { "Another Organ", "Another Organ", { 17, -1, 29, -1, -1, -1, -1, -1 } },
        { "Arp Layer", "Del Arp Layers", { 5, -1, 6, -1, 0, -1, -1, -1 } },
        { "Arp Percs", "Arp Percs", { 30, -1, 15, -1, 27, -1, 14, -1 } },
        { "Atom Splash", "Atomic Splash Down", { 10, -1, 16, -1, -1, -1, -1, -1 } },
        { "Belly Bass", "Belly Bass", { 3, -1, 7, -1, -1, -1, -1, -1 } },
        { "Big Pad", "Big Pad", { 28, 0, 1, -1, -1, -1, -1, -1 } },
        { "Chime Horn Plus", "Chime Horn Plus", { 17, -1, 7, -1, -1, -1, -1, -1 } },
        { "Cosmic Pad", "Cozmic Pad", { 18, 31, 32, -1, 0, -1, -1, -1 } },
        { "Crystals", "Crystals", { 31, -1, 8, -1, -1, -1, -1, -1 } },
        { "Dark Pad", "DK Pad", { 0, -1, 11, -1, 9, -1, -1, -1 } },
        { "EPiano Pad", "EP Pad", { 4, -1, 0, -1, -1, -1, -1, -1 } },
        { "Eden Pad", "Eden Pad", { 18, 33, 32, -1, 0, -1, -1, -1 } },
        { "Fat Squares", "Fat Squarez", { 12, 25, -1, -1, -1, -1, -1, -1 } },
        { "Horn Stab", "Horn Frogg Stab", { 17, -1, 24, -1, -1, -1, -1, -1 } },
        { "Interupt", "Interupt", { 19, 20, 18, -1, -1, -1, -1, -1 } },
        { "Lead", "Lead", { 28, 25, 12, -1, -1, -1, -1, -1 } },
        { "Life Pad", "Life Pad", { 0, 18, 33, -1, -1, -1, -1, -1 } },
        { "Motion Pad", "Motion Pad", { 34, 1, 0, -1, -1, -1, -1, -1 } },
        { "Multi Bass", "Multi Bass", { 35, 12, 24, -1, -1, -1, -1, -1 } },
        { "Northern Pad", "North Hunting Pad", { 33, 32, 0, -1, 18, -1, -1, -1 } },
        { "Not Okay", "Not Okay", { 31, 4, -1, -1, -1, -1, -1, -1 } },
        { "O Pad", "Rez O Pad", { 25, 28, 26, -1, -1, -1, -1, -1 } },
        { "Orchestral Key", "OrchKey", { 0, 33, 27, -1, 1, -1, -1, -1 } },
        { "Organ", "Organs", { 17, -1, 29, -1, -1, -1, -1, -1 } },
        { "Percussive Bass", "Percolator Bass", { 35, -1, 25, -1, -1, -1, -1, -1 } },
        { "Phizmo Split", "Phiz Split", { 24, -1, 28, -1, -1, -1, -1, -1 } },
        { "Resonant Pad", "New Rez", { 21, 28, 26, -1, 1, -1, 14, -1 } },
        { "Sample Holder", "SHs", { 22, -1, 23, -1, -1, -1, -1, -1 } },
        { "Sand Soft Pad", "Sand Soft Pad", { 4, -1, 27, -1, -1, -1, -1, -1 } },
        { "Sunrise", "Sunrise", { 1, 0, 5, -1, -1, -1, -1, -1 } },
        { "Talkbox Bass", "Talkbox Bass", { 25, 28, 26, -1, 1, -1, 14, -1 } },
        { "The Pad", "4 Pads 3", { 0, -1, 27, -1, 1, -1, -1, -1 } },
        { "Zap Pad", "YesZap Stab", { 30, 0, 27, -1, 24, -1, -1, -1 } },
    };
    inline constexpr int kNumPresets = (int) (sizeof (kPresets) / sizeof (kPresets[0]));
}
