#pragma once
// Aquanode Modular - Aqua Vibrio

#include <JuceHeader.h>

namespace aquavibrio
{

struct RegionSlot
{
    const char* regionId;
    const char* title;
    int         row;
    float       widthWeight;
    int         knobColumns;

    const char* group;
};

struct RowSpec
{
    int row;
    int minHeight;
};

inline const std::vector<RowSpec>& panelRows()
{
    static const std::vector<RowSpec> rows
    {
        { 0, 200 },
        { 1, 180 },
        { 2, 150 },
        { 3, 150 },
    };
    return rows;
}

inline const std::vector<RegionSlot>& panelLayout()
{
    static const std::vector<RegionSlot> slots
    {

        { "oscCommon",     "Osc Mixer",         0, 1.30f, 3 , "Oscillator" },
        { "oscA",          "Oscillator 1",      0, 1.45f, 3 , "Oscillator" },
        { "oscB",          "Oscillator 2",      0, 1.45f, 3 , "Oscillator" },
        { "oscC",          "Oscillator 3",      0, 0.72f, 3 , "Oscillator" },

        { "unison",        "Unison",            0, 0.62f, 3 , "Oscillator" },

        { "filterA",       "Filter 1",          1, 0.95f, 3 , "Filter" },
        { "filterB",       "Filter 2",          1, 0.95f, 3 , "Filter" },
        { "filterCommon",  "Filter Common",     1, 0.85f, 3 , "Filter" },

        { "input",         "Input",             2, 0.60f, 3 , "Effects" },
        { "distortion",    "Distortion",        2, 0.62f, 3 , "Effects" },
        { "filterBank",    "Filter Bank",       2, 0.70f, 3 , "Effects" },
        { "vocoder",       "Vocoder",           2, 0.70f, 3 , "Effects" },
        { "character",     "Character",         2, 0.42f, 3 , "Effects" },
        { "eq",            "EQ",                2, 0.80f, 3 , "Effects" },
        { "phaser",        "Phaser",            2, 0.80f, 3 , "Effects" },
        { "chorus",        "Chorus",            2, 0.75f, 3 , "Effects" },
        { "delay",         "Delay",             2, 0.85f, 3 , "Effects" },
        { "reverb",        "Reverb",            2, 0.85f, 3 , "Effects" },
        { "granulator",    "Granulator",        2, 0.60f, 3 , "Effects" },

        { "amp",           "Amp",               3, 1.05f, 3 , "" },

        { "envFilter",     "Filter Envelope",   4, 0.70f, 3 , "Envelope" },
        { "envAmp",        "Amp Envelope",      4, 0.70f, 3 , "Envelope" },
        { "env3",          "Env 3",             4, 0.62f, 3 , "Envelope" },
        { "env4",          "Env 4",             4, 0.62f, 3 , "Envelope" },
        { "lfoA",          "LFO 1",             4, 1.00f, 3 , "LFO" },
        { "lfoB",          "LFO 2",             4, 1.00f, 3 , "LFO" },
        { "lfoC",          "LFO 3",             4, 0.85f, 3 , "LFO" },

        { "assignA",       "Slot 1",            4, 0.72f, 3 , "Matrix" },
        { "assignB",       "Slot 2",            4, 0.72f, 3 , "Matrix" },
        { "assignC",       "Slot 3",            4, 0.72f, 3 , "Matrix" },
        { "assignD",       "Slot 4",            4, 0.72f, 3 , "Matrix" },
        { "assignE",       "Slot 5",            4, 0.72f, 3 , "Matrix" },
        { "assignF",       "Slot 6",            4, 0.72f, 3 , "Matrix" },
        { "arp",           "Arpeggiator",       4, 1.40f, 3 , "" },
        { "common",        "Common",            4, 0.70f, 3 , "" },
    };
    return slots;
}

}
