#pragma once
//==============================================================================
// What each Nordic module is made of: its number in the original's patch files,
// its knobs in that file's order (raw 0..127, so a patch maps one to one) and its
// sockets in that file's order.
//==============================================================================
#include <vector>

namespace nordic
{
enum class Group { InOut, Osc, Filter, Shaper, Env, Lfo, Mixer, Level, Delay, Effect, Logic, Switch, Seq, Note, Random, Patch };
const char* groupTitle (Group);          // "Oscillators" ...: the headings in the sidebar
enum class Screen
{
    None, Wave, Response, Curve, Envelope,
    Hit,        // the first moments after a stroke
    Steps,      // sixteen steps to draw (Steps: knobs 0..15 the values, 16..31 their triggers; both rows triggers: Rows)
    Rows,
    Keys        // an octave of keys to switch (knobs 2..13, from E up)
};

// how a knob reads
enum class Read
{
    Raw, Percent, Bipolar, Note, Fine, Cutoff, Time, LfoRate, Amp, Shape,
    Count,      // one more than it is: 1 .. 128 of something
    Gain,       // 18 dB either way
    Bpm, DrumHz, DrumRatio, Quarter,       // quarters of a semitone
    CompDb, CompRatio, Bits, BandHz, MidHz, KeyName,
    Detune, BreakKey    // -7 .. +7; A-1 .. C8 (the DX operator)
};

struct Knob
{
    const char* label;
    int def;
    int row;
    Read read { Read::Raw };
    const char* choices { nullptr };    // "Off|On": a list instead of a knob
    int units { 2 };                    // (lists) how wide
    int most { 127 };
    bool hidden { false };              // (the screen has it)
    bool lanes { false };               // whether the module needs the keys hangs on it
};

// 'r' audio (red), 'b' control (blue), 'y' logic (yellow); 'm': the notes
struct Jack { const char* label; char kind; };

struct Spec
{
    int type;
    const char* id;
    const char* name;                   // as the original called it (the sidebar's search knows it too)
    const char* title;                  // written out, as the card shows it
    Group group;
    const char* about;
    std::vector<Knob> knobs;
    const char* modes;                  // the list behind the original's "mode" (nullptr: none)
    int modeDefault;
    std::vector<Jack> ins, outs;
    Screen screen;
    const char* modeLabel { nullptr };
};

const std::vector<Spec>& specs();
const Spec& specOf (int type);
} // namespace nordic
