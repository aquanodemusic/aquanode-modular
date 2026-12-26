#include "NordicSpecs.h"

namespace nordic
{
namespace
{
constexpr const char* kOnOff = "Off|On";
constexpr const char* kTune = "Semi|Freq|Fac|Part";
constexpr const char* kKbt = "KBT Off|KBT On";
constexpr const char* kKbt4 = "KBT Off|KBT 25|KBT 50|KBT 75|KBT 100";
constexpr const char* kFm = "FM Lin|FM Trk";
constexpr const char* kSix = "Sine|Triangle|Saw|Square|Pulse 25|Pulse 10";
constexpr const char* kPol = "Pos|Pos Inv|Neg|Neg Inv|Bip|Bip Inv";
constexpr const char* kPol4 = "Pos|Pos Inv|Neg|Neg Inv";
constexpr const char* kLaw = "Exp|Lin|dB";
constexpr const char* kEnvShape = "Log Exp|Lin Exp|Exp Exp|Lin Lin";
constexpr const char* kLfoWave = "Sine|Triangle|Saw|Square|Rnd Step|Random";
constexpr const char* kRange = "Rate Sub|Rate Lo|Rate Hi|BPM";
constexpr const char* kGate = "Gate Free|Gate Key";
constexpr const char* kPol3 = "Bip|Pos|Neg";
constexpr const char* kSeven = "5 ms|25 ms|100 ms|500 ms|1.0 s|2.0 s|2.7 s";
constexpr const char* kFour = "500 ms|1.0 s|2.0 s|2.7 s";
constexpr const char* kSync = "Free|Synced";
constexpr const char* kPulseRange = "Sub|Lo|Hi";
constexpr const char* kVowels = "A|E|I|O|U|Y|AA|AE|OE";
constexpr const char* kGates = "AND|NAND|OR|NOR|XOR|XNOR";
constexpr const char* kEdges = "0 %|25 %|50 %|75 %|100 %";
constexpr const char* kDxCurve = "-Lin|-Exp|+Exp|+Lin";
constexpr const char* kTrig = "Trigger|Gate";
constexpr const char* kMorphBy = "Dial|Wheel|Velocity|Keys|Aftertouch|Sustain|Pedal|Stick|Global 1|Global 2";

Knob coarse (int row = 0) { return { "Semi", 64, row, Read::Note }; }
Knob fine (int row = 0) { return { "Cent", 64, row, Read::Fine }; }
Knob list (const char* label, const char* choices, int def, int row, int units = 2) { return { label, def, row, Read::Raw, choices, units }; }
Knob amount (const char* label, int row, int def = 0) { return { label, def, row, Read::Percent }; }
Knob raw (const char* label, int def, int row = 0, int most = 127) { return { label, def, row, Read::Raw, nullptr, 2, most }; }
Knob reads (const char* label, int def, int row, Read how, int most = 127) { return { label, def, row, how, nullptr, 2, most }; }
// whether it needs the keys (a drone, or a sequencer's, does not and then sounds without them)
Knob keyed (Knob k) { k.lanes = true; return k; }
// the sixteen steps' knobs, drawn by the screen, and what comes after them
std::vector<Knob> steps (bool values, int def, std::vector<Knob> rest)
{
    static const char* const names[32] = { "Step 1", "Step 2", "Step 3", "Step 4", "Step 5", "Step 6", "Step 7", "Step 8", "Step 9", "Step 10", "Step 11", "Step 12", "Step 13", "Step 14", "Step 15", "Step 16",
                                           "Trig 1", "Trig 2", "Trig 3", "Trig 4", "Trig 5", "Trig 6", "Trig 7", "Trig 8", "Trig 9", "Trig 10", "Trig 11", "Trig 12", "Trig 13", "Trig 14", "Trig 15", "Trig 16" };
    std::vector<Knob> k;
    for (int i = 0; i < 32; ++i)
    {
        Knob n { names[i], i < 16 ? def : 0, 0, Read::Raw };
        if (! values || i >= 16) n.most = 1;
        n.hidden = true;
        k.push_back (n);
    }
    for (auto& r : rest) k.push_back (r);
    return k;
}
Knob unseen (const char* label, int def = 0, int most = 1) { Knob k { label, def, 0, Read::Raw, nullptr, 2, most }; k.hidden = true; return k; }
} // namespace

const std::vector<Spec>& specs()
{
    using G = Group; using S = Screen;
    static const std::vector<Spec> all {
        // ---- oscillators
        { 97, "osca", "OscA", "Oscillator A", G::Osc, "Six waveforms with the smoother edges, tuned on the original's own pitch grid (steps of 0.18 Hz: low notes sit a little flat, as they did).",
          { coarse(), fine(), keyed (list ("Keys", kKbt, 1, 1)), amount ("Pitch Mod", 0), list ("Wave", kSix, 2, 1), list ("On", kOnOff, 1, 2, 1), list ("Tuning", kTune, 0, 2) },
          nullptr, 0, { { "Pitch", 'b' }, { "Pitch Var", 'b' } }, { { "Out", 'r' } }, S::Wave },
        { 7, "oscb", "OscB", "Oscillator B", G::Osc, "Sine, triangle, saw, pulse or dual saw with a Shape that can be modulated, linear FM through zero and a raw hard sync.",
          { coarse(), fine(), keyed (list ("Keys", kKbt, 1, 1)), amount ("Pitch Mod", 0), list ("Tuning", kTune, 0, 3), amount ("FM", 2), { "Shape", 0, 2, Read::Shape }, amount ("Shp Mod", 2),
            list ("Wave", "Sine|Triangle|Saw|Pulse|Dual Saw", 2, 1), list ("On", kOnOff, 1, 3, 1), list ("FM Kind", kFm, 0, 3) },
          nullptr, 0, { { "Pitch", 'b' }, { "Pitch Var", 'b' }, { "Sync", 'r' }, { "FM", 'r' }, { "Shape", 'b' } }, { { "Out", 'r' } }, S::Wave },
        { 9, "oscc", "OscC", "Oscillator C", G::Osc, "The waveforms of Oscillator A with cheaper, brighter edges, plus sync and FM.",
          { coarse(), fine(), keyed (list ("Keys", kKbt, 1, 1)), list ("Tuning", kTune, 0, 2), amount ("FM", 0), list ("On", kOnOff, 1, 2, 1), list ("FM Kind", kFm, 0, 2), amount ("Pitch Mod", 0) },
          kSix, 0, { { "Pitch Var", 'b' }, { "Sync", 'r' }, { "FM", 'r' }, { "Pitch", 'b' } }, { { "Out", 'r' } }, S::Wave },
        { 96, "oscd", "OscD", "Oscillator D", G::Osc, "The small oscillator: the waveforms of Oscillator C and a pitch input. Seven of them, a little apart, are the classic big saw.",
          { coarse(), fine(), keyed (list ("Keys", kKbt, 1, 1)), list ("Tuning", kTune, 0, 2), list ("On", kOnOff, 1, 2, 1) },
          kSix, 2, { { "Pitch", 'b' } }, { { "Out", 'r' } }, S::Wave },
        { 163, "oscshpa", "OscShpA", "Shape Oscillator A", G::Osc, "Six waves that bend with Shape: squeezed sines, even or odd harmonics, triangle to saw, a three-level pulse. (TriSaw swings around +2, not 0: so did the original.)",
          { coarse(), fine(), keyed (list ("Keys", kKbt, 1, 1)), amount ("Pitch Mod", 0), list ("Tuning", kTune, 0, 3), amount ("FM", 2), list ("FM Kind", kFm, 0, 3), { "Shape", 0, 2, Read::Shape }, amount ("Shp Mod", 2),
            list ("Wave", "Sine 1|Sine 2|Sine 3|Sine 4|Tri Saw|Sym Pulse", 0, 1), list ("On", kOnOff, 1, 3, 1) },
          nullptr, 0, { { "Pitch", 'b' }, { "Pitch Var", 'b' }, { "Sync", 'r' }, { "FM", 'r' }, { "Shape", 'b' } }, { { "Out", 'r' } }, S::Wave },
        { 8, "oscshpb", "OscShpB", "Shape Oscillator B", G::Osc, "Shape Oscillator A's sibling with two waves more: Double Saw and a pulse that never quite closes.",
          { coarse(), fine(), keyed (list ("Keys", kKbt, 1, 1)), amount ("Pitch Mod", 0), list ("Tuning", kTune, 0, 3), amount ("FM", 2), { "Shape", 0, 2, Read::Shape }, amount ("Shp Mod", 2), list ("On", kOnOff, 1, 3, 1), list ("FM Kind", kFm, 0, 3) },
          "Sine 1|Sine 2|Sine 3|Sine 4|Tri Saw|Double Saw|Pulse|Sym Pulse", 0, { { "Pitch", 'b' }, { "Pitch Var", 'b' }, { "Sync", 'r' }, { "FM", 'r' }, { "Shape", 'b' } }, { { "Out", 'r' } }, S::Wave },
        { 183, "oscpm", "OscPM", "Phase Mod Oscillator", G::Osc, "The FM oscillator: another signal pushes its phase, up to eight turns each way, so it stays in tune whatever comes in. Sine or triangle.",
          { coarse(), fine(), keyed (list ("Keys", kKbt, 1, 1)), list ("Tuning", kTune, 0, 2), amount ("PM", 0), list ("On", kOnOff, 1, 2, 1), amount ("Pitch Mod", 0) },
          "Sine|Triangle", 0, { { "Pitch Var", 'b' }, { "Sync", 'r' }, { "Phase", 'r' }, { "Pitch", 'b' } }, { { "Out", 'r' } }, S::Wave },
        { 164, "oscdual", "OscDual", "Dual Oscillator", G::Osc, "Pulse, saw and a square an octave below in one, for the big old polysynths: move the width and the saw's phase with two LFOs.",
          { coarse(), fine(), keyed (list ("Keys", kKbt, 1, 3)), amount ("Pitch Mod", 0), list ("Tuning", kTune, 0, 3), amount ("Pulse", 1, 127), amount ("Width Mod", 2), amount ("Saw", 1), amount ("Phase", 1), amount ("Sub", 1), list ("On", kOnOff, 1, 3, 1),
            { "Width", 0, 1, Read::Shape }, amount ("Phs Mod", 2), list ("Sub Edge", "Hard|Soft", 0, 2) },
          nullptr, 0, { { "Pitch", 'b' }, { "Pitch Var", 'b' }, { "Sync", 'r' }, { "Width", 'r' }, { "Phase", 'r' } }, { { "Out", 'r' } }, S::Wave },
        { 31, "noise", "Noise", "Noise", G::Osc, "White to a deep rumble.",
          { { "Color", 0, 0, Read::Percent }, list ("On", kOnOff, 1, 0, 1) }, nullptr, 0, {}, { { "Out", 'r' } }, S::Wave },
        { 27, "oscmaster", "OscMaster", "Master Oscillator", G::Osc, "No sound of its own: one tuning, sent as a pitch signal to any number of oscillators (turn their Keys off).",
          { coarse(), fine(), keyed (list ("Keys", kKbt, 1, 1)), list ("Tuning", "Semi|Freq|Fac", 0, 1), amount ("Pitch Mod", 0) },
          nullptr, 0, { { "Pitch", 'b' }, { "Pitch Var", 'b' } }, { { "Pitch", 'b' } }, S::None },

        // ---- filters
        { 92, "fltclassic", "FltClassic", "Filter Classic", G::Filter, "The ladder: 12, 18 or 24 dB, a narrow resonance that takes the bass away and sings at the top, and a soft cubic clip inside.",
          { { "Freq", 75, 0, Read::Cutoff }, amount ("Pitch Mod", 0), list ("Keys", kKbt4, 0, 1), { "Res", 0, 0, Read::Raw }, list ("Slope", "12 dB|18 dB|24 dB", 2, 1), list ("On", kOnOff, 1, 1, 1) },
          nullptr, 0, { { "In", 'r' }, { "Pitch Var", 'b' }, { "Pitch", 'b' } }, { { "Out", 'r' } }, S::Response },
        { 51, "fltnord", "FltNordic", "Filter Nordic", G::Filter, "The house filter: low, band, high pass or notch at 12 or 24 dB, linear FM of the cutoff up to audio rates, modulated resonance. GC keeps the peak level.",
          { { "Freq", 75, 0, Read::Cutoff }, amount ("Pitch Mod", 0), list ("Keys", kKbt4, 0, 2), list ("Gain", "GC Off|GC On", 1, 2), { "Res", 0, 0, Read::Percent }, list ("Slope", "12 dB|24 dB", 1, 1), list ("On", kOnOff, 1, 2, 1),
            amount ("FM Lin", 0), list ("Kind", "LP|BP|HP|BR", 0, 1), amount ("Res Mod", 0) },
          nullptr, 0, { { "In", 'r' }, { "Pitch Var", 'b' }, { "Pitch", 'b' }, { "FM Lin", 'r' }, { "Res", 'b' } }, { { "Out", 'r' } }, S::Response },
        { 49, "fltmulti", "FltMulti", "Filter Multi", G::Filter, "Filter Nordic's core with low, band and high pass out at once, at 6 or 12 dB (at 6 dB the middle one is low minus high).",
          { { "Freq", 75, 0, Read::Cutoff }, amount ("Pitch Mod", 0), list ("Keys", kKbt4, 0, 1), list ("Gain", "GC Off|GC On", 1, 2), { "Res", 0, 0, Read::Percent }, list ("Slope", "6 dB|12 dB", 1, 1), list ("On", kOnOff, 1, 2, 1) },
          nullptr, 0, { { "In", 'r' }, { "Pitch Var", 'b' }, { "Pitch", 'b' } }, { { "LP", 'r' }, { "BP", 'r' }, { "HP", 'r' } }, S::Response },
        { 54, "fltstatic", "FltStatic", "Filter Static", G::Filter, "A light low, band or high pass that stays where it is put.",
          { { "Freq", 75, 0, Read::Cutoff }, { "Res", 0, 0, Read::Percent }, list ("Kind", "LP|BP|HP", 0, 1), list ("On", kOnOff, 1, 1, 1), list ("Gain", "GC Off|GC On", 0, 1) },
          nullptr, 0, { { "In", 'r' } }, { { "Out", 'r' } }, S::Response },
        { 87, "fltlp", "FltLP", "Filter Low Pass", G::Filter, "Plain low pass, 6 to 36 dB, no resonance.",
          { { "Freq", 75, 0, Read::Cutoff }, amount ("Pitch Mod", 0), list ("Keys", kKbt4, 0, 1), list ("On", kOnOff, 1, 1, 1) },
          "6 dB|12 dB|18 dB|24 dB|30 dB|36 dB", 0, { { "In", 'r' }, { "Pitch Var", 'b' } }, { { "Out", 'r' } }, S::Response },
        { 134, "flthp", "FltHP", "Filter High Pass", G::Filter, "Plain high pass, 6 to 36 dB, no resonance.",
          { { "Freq", 75, 0, Read::Cutoff }, amount ("Pitch Mod", 0), list ("Keys", kKbt4, 0, 1), list ("On", kOnOff, 1, 1, 1) },
          "6 dB|12 dB|18 dB|24 dB|30 dB|36 dB", 0, { { "In", 'r' }, { "Pitch Var", 'b' } }, { { "Out", 'r' } }, S::Response },

        // ---- shapers
        { 61, "clip", "Clip", "Clip", G::Shaper, "Cuts what is above its level: the top only, or both sides.",
          { amount ("Mod", 0), amount ("Clip", 0), list ("Sides", "Asym|Sym", 0, 1), list ("On", kOnOff, 1, 1, 1) },
          nullptr, 0, { { "In", 'r' }, { "Mod", 'b' } }, { { "Out", 'r' } }, S::Curve },
        { 28, "saturate", "Saturate", "Saturate", G::Shaper, "Rounds a signal up towards a square: four curves, from gentle to steep.",
          { amount ("Amount", 0), amount ("Mod", 0), list ("On", kOnOff, 1, 1, 1), list ("Curve", "Curve 1|Curve 2|Curve 3|Curve 4", 0, 1) },
          nullptr, 0, { { "In", 'r' }, { "Mod", 'b' } }, { { "Out", 'r' } }, S::Curve },
        { 34, "shpexp", "ShpExp", "Shape Exponential", G::Shaper, "Bends a signal towards its square, cube, fourth or fifth power.",
          { amount ("Amount", 0), amount ("Mod", 0), list ("On", kOnOff, 1, 1, 1), list ("Curve", "x2|x3|x4|x5", 0, 1) },
          nullptr, 0, { { "In", 'r' }, { "Mod", 'b' } }, { { "Out", 'r' } }, S::Curve },
        { 74, "wavewrap", "WaveWrap", "Wave Wrapper", G::Shaper, "Folds the signal back at the edges, up to sixteen times over.",
          { amount ("Mod", 0), amount ("Amount", 0), list ("On", kOnOff, 1, 1, 1) },
          nullptr, 0, { { "In", 'r' }, { "Mod", 'b' } }, { { "Out", 'r' } }, S::Curve },
        { 83, "shpstatic", "ShpStatic", "Shape Static", G::Shaper, "One of four fixed curves.",
          { list ("Curve", "Inv x3|Inv x2|x2|x3", 1, 0, 3), list ("On", kOnOff, 1, 0) },
          nullptr, 0, { { "In", 'r' } }, { { "Out", 'r' } }, S::Curve },
        { 82, "rect", "Rect", "Rectifier", G::Shaper, "Rectifier: half or full, up or down.",
          { list ("Kind", "Half Pos|Half Neg|Full Pos|Full Neg", 0, 0, 3), list ("On", kOnOff, 1, 0) },
          nullptr, 0, { { "In", 'r' } }, { { "Out", 'r' } }, S::Curve },

        // ---- envelopes
        { 20, "envadsr", "EnvADSR", "Envelope ADSR", G::Env, "Attack, decay, sustain, release and an amplifier in one: patch the sound into In and take it from Out, or take Env for a filter. Half a millisecond to 45 seconds.",
          { list ("Shape", kEnvShape, 0, 1), { "Attack", 0, 0, Read::Time }, { "Decay", 54, 0, Read::Time }, { "Sustain", 100, 0, Read::Raw }, { "Release", 14, 0, Read::Time },
            list ("Polarity", kPol, 0, 1), keyed (list ("Keyboard", kGate, 1, 2)), list ("Reset", "Legato|Reset", 0, 2) },
          nullptr, 0, { { "In", 'r' }, { "Gate", 'y' }, { "AM", 'b' } }, { { "Env", 'b' }, { "Out", 'r' } }, S::Envelope },
        { 55, "envd", "EnvD", "Envelope Decay", G::Env, "Straight up, then a decay. Played by the keys, or by Trig once something is patched there.",
          { { "Decay", 54, 0, Read::Time }, list ("Polarity", kPol4, 0, 0) },
          nullptr, 0, { { "Trig", 'y' }, { "AM", 'b' }, { "In", 'r' } }, { { "Env", 'b' }, { "Out", 'r' } }, S::Envelope },
        { 41, "envh", "EnvH", "Envelope Hold", G::Env, "Open for a set time, then shut.",
          { { "Hold", 32, 0, Read::Time }, list ("Polarity", kPol4, 0, 0) },
          nullptr, 0, { { "Trig", 'y' }, { "AM", 'b' }, { "In", 'r' } }, { { "Env", 'b' }, { "Out", 'r' } }, S::Envelope },
        { 46, "envahd", "EnvAHD", "Envelope AHD", G::Env, "Attack, hold, decay: runs to its end once it is triggered.",
          { list ("Shape", kEnvShape, 0, 1), { "Attack", 0, 0, Read::Time }, { "Hold", 32, 0, Read::Time }, list ("Reset", "Legato|Reset", 0, 2), { "Decay", 54, 0, Read::Time }, list ("Polarity", kPol4, 0, 1), keyed (list ("Keyboard", kGate, 1, 2)) },
          nullptr, 0, { { "Trig", 'y' }, { "AM", 'b' }, { "In", 'r' } }, { { "Env", 'b' }, { "Out", 'r' } }, S::Envelope },

        // ---- LFOs
        { 26, "lfoa", "LfoA", "LFO A", G::Lfo, "From one turn in eleven minutes to 392 Hz; Random glides from step to step, half the last value and half chance.",
          { { "Rate", 64, 0, Read::LfoRate }, list ("Voices", "Poly|Mono", 0, 2), list ("Keys", kKbt4, 0, 2), amount ("Rate Mod", 0), list ("Wave", kLfoWave, 0, 0, 3), list ("On", kOnOff, 1, 2, 1), list ("Polarity", kPol, 4, 1), list ("Range", kRange, 1, 1) },
          nullptr, 0, { { "Rate", 'b' }, { "Rate Var", 'b' } }, { { "Out", 'b' } }, S::Wave },
        { 24, "lfoc", "LfoC", "LFO C", G::Lfo, "The small LFO.",
          { { "Rate", 64, 0, Read::LfoRate }, list ("Voices", "Poly|Mono", 0, 1, 1), list ("Polarity", kPol, 4, 1), list ("Range", kRange, 1, 1), list ("On", kOnOff, 1, 0, 1) },
          kLfoWave, 0, { { "Rate", 'b' } }, { { "Out", 'b' } }, S::Wave },

        // ---- mixers
        { 184, "mix11a", "Mix1-1A", "Mixer 1-1 A", G::Mixer, "One level with a chain input.", { { "Level", 100, 0, Read::Raw }, list ("On", kOnOff, 1, 0), list ("Law", kLaw, 0, 0) },
          nullptr, 0, { { "In", 'r' }, { "Chain", 'r' } }, { { "Out", 'r' } }, S::None },
        { 185, "mix11s", "Mix1-1S", "Mixer 1-1 Stereo", G::Mixer, "One stereo level with a chain input.", { { "Level", 100, 0, Read::Raw }, list ("On", kOnOff, 1, 0), list ("Law", kLaw, 0, 0) },
          nullptr, 0, { { "In L", 'r' }, { "In R", 'r' }, { "Chain L", 'r' }, { "Chain R", 'r' } }, { { "Out L", 'r' }, { "Out R", 'r' } }, S::None },
        { 194, "mix21a", "Mix2-1A", "Mixer 2-1 A", G::Mixer, "Two in, each with its switch.", { { "Lev 1", 100, 0, Read::Raw }, list ("On 1", kOnOff, 1, 1, 1), { "Lev 2", 100, 0, Read::Raw }, list ("On 2", kOnOff, 1, 1, 1), list ("Law", kLaw, 0, 1) },
          nullptr, 0, { { "In 1", 'r' }, { "In 2", 'r' }, { "Chain", 'r' } }, { { "Out", 'r' } }, S::None },
        { 66, "mix21b", "Mix2-1B", "Mixer 2-1 B", G::Mixer, "Two in, each can be turned upside down.", { list ("Inv 1", "+|Inv", 0, 1, 1), { "Lev 1", 100, 0, Read::Raw }, list ("Inv 2", "+|Inv", 0, 1, 1), { "Lev 2", 100, 0, Read::Raw }, list ("Law", kLaw, 0, 1) },
          nullptr, 0, { { "In 1", 'r' }, { "In 2", 'r' }, { "Chain", 'r' } }, { { "Out", 'r' } }, S::None },
        { 193, "mix41a", "Mix4-1A", "Mixer 4-1 A", G::Mixer, "Four in, summed as they are.", {}, nullptr, 0, { { "In 1", 'r' }, { "In 2", 'r' }, { "In 3", 'r' }, { "In 4", 'r' } }, { { "Out", 'r' } }, S::None },
        { 19, "mix41b", "Mix4-1B", "Mixer 4-1 B", G::Mixer, "Four levels and a chain input.", { { "Lev 1", 100, 0, Read::Raw }, { "Lev 2", 100, 0, Read::Raw }, { "Lev 3", 100, 0, Read::Raw }, { "Lev 4", 100, 0, Read::Raw }, list ("Law", kLaw, 0, 1) },
          nullptr, 0, { { "In 1", 'r' }, { "In 2", 'r' }, { "In 3", 'r' }, { "In 4", 'r' }, { "Chain", 'r' } }, { { "Out", 'r' } }, S::None },
        { 123, "mix41c", "Mix4-1C", "Mixer 4-1 C", G::Mixer, "Four levels with switches, a pad and a chain input.",
          { { "Lev 1", 100, 0, Read::Raw }, { "Lev 2", 100, 0, Read::Raw }, { "Lev 3", 100, 0, Read::Raw }, { "Lev 4", 100, 0, Read::Raw },
            list ("On 1", kOnOff, 1, 1, 1), list ("On 2", kOnOff, 1, 1, 1), list ("On 3", kOnOff, 1, 1, 1), list ("On 4", kOnOff, 1, 1, 1), list ("Pad", "0 dB|-6 dB", 0, 2), list ("Law", kLaw, 0, 2) },
          nullptr, 0, { { "In 1", 'r' }, { "In 2", 'r' }, { "In 3", 'r' }, { "In 4", 'r' }, { "Chain", 'r' } }, { { "Out", 'r' } }, S::None },
        { 116, "mix81a", "Mix8-1A", "Mixer 8-1 A", G::Mixer, "Eight in, summed, with a pad.", { list ("Pad", "0 dB|-6 dB", 0, 0) },
          nullptr, 0, { { "In 1", 'r' }, { "In 2", 'r' }, { "In 3", 'r' }, { "In 4", 'r' }, { "In 5", 'r' }, { "In 6", 'r' }, { "In 7", 'r' }, { "In 8", 'r' } }, { { "Out", 'r' } }, S::None },
        { 40, "mix81b", "Mix8-1B", "Mixer 8-1 B", G::Mixer, "Eight levels, a pad and a chain input.",
          { { "Lev 1", 100, 0, Read::Raw }, { "Lev 2", 100, 0, Read::Raw }, { "Lev 3", 100, 0, Read::Raw }, { "Lev 4", 100, 0, Read::Raw }, { "Lev 5", 100, 1, Read::Raw }, { "Lev 6", 100, 1, Read::Raw }, { "Lev 7", 100, 1, Read::Raw }, { "Lev 8", 100, 1, Read::Raw },
            list ("Law", kLaw, 0, 2), list ("Pad", "0 dB|-6 dB", 0, 2) },
          nullptr, 0, { { "In 1", 'r' }, { "In 2", 'r' }, { "In 3", 'r' }, { "In 4", 'r' }, { "In 5", 'r' }, { "In 6", 'r' }, { "In 7", 'r' }, { "In 8", 'r' }, { "Chain", 'r' } }, { { "Out", 'r' } }, S::None },
        { 47, "pan", "Pan", "Pan", G::Mixer, "Places a sound between two outputs.", { amount ("Pan Mod", 0), { "Pan", 64, 0, Read::Bipolar }, list ("Law", "Log|Lin", 0, 0) },
          nullptr, 0, { { "In", 'r' }, { "Mod", 'b' } }, { { "L", 'r' }, { "R", 'r' } }, S::None },
        { 18, "xfade", "X-Fade", "Crossfade", G::Mixer, "From one sound to the other.", { amount ("Mix Mod", 0), { "Mix", 64, 0, Read::Bipolar }, list ("Law", "Log|Lin", 0, 0) },
          nullptr, 0, { { "In 1", 'r' }, { "In 2", 'r' }, { "Mod", 'b' } }, { { "Out", 'r' } }, S::None },

        // ---- levels
        { 43, "constant", "Constant", "Constant", G::Level, "A steady value.", { { "Value", 64, 0, Read::Bipolar }, list ("Range", "Bipolar|Positive", 0, 0, 3) }, nullptr, 0, {}, { { "Out", 'b' } }, S::None },
        { 112, "levadd", "LevAdd", "Level Add", G::Level, "Adds a steady value.", { { "Value", 64, 0, Read::Bipolar }, list ("Range", "Bipolar|Positive", 0, 0, 3) }, nullptr, 0, { { "In", 'r' } }, { { "Out", 'r' } }, S::None },
        { 81, "levamp", "LevAmp", "Level Amplifier", G::Level, "From nothing to four times as loud; it stops hard at the headroom.", { { "Gain", 64, 0, Read::Amp }, list ("Reads", "Lin|dB", 0, 0) }, nullptr, 0, { { "In", 'r' } }, { { "Out", 'r' } }, S::None },
        { 44, "levmult", "LevMult", "Level Multiplier", G::Level, "One signal times the other: a VCA with an envelope, a ring modulator with a sound.", {}, nullptr, 0, { { "In", 'r' }, { "Mod", 'b' } }, { { "Out", 'r' } }, S::None },
        { 157, "levconv", "LevConv", "Level Converter", G::Level, "Turns one range into another: 0..1 into -1..1, upside down and so on.", { list ("To", kPol, 4, 0, 3), list ("From", "Bip|Pos|Neg", 0, 0) }, nullptr, 0, { { "In", 'b' } }, { { "Out", 'b' } }, S::None },
        { 117, "levmod", "LevMod", "Level Modulator", G::Level, "From untouched over amplitude to ring modulation.", { amount ("Dpt Mod", 0), { "Depth", 64, 0, Read::Percent } }, nullptr, 0, { { "In", 'r' }, { "Mod", 'r' }, { "Depth", 'b' } }, { { "Out", 'r' } }, S::None },
        { 195, "modamt", "ModAmt", "Modulation Amount", G::Level, "How much of a modulation another signal lets through.", { { "Depth", 100, 0, Read::Raw }, list ("On", kOnOff, 1, 0), list ("Law", "Exp|Lin", 0, 1), list ("Mode", "m|1-m", 0, 1) }, nullptr, 0, { { "Mod", 'r' }, { "Depth", 'b' } }, { { "Out", 'r' } }, S::None },
        { 128, "minmax", "MinMax", "Minimum Maximum", G::Level, "The lower and the higher of two signals.", {}, nullptr, 0, { { "A", 'r' }, { "B", 'r' } }, { { "Min", 'r' }, { "Max", 'r' } }, S::None },

        // ---- out
        { 4, "out2", "2-Out", "Stereo Out", G::InOut, "The way out of a Nordic patch: two mono cables in, one stereo cable out, stopped hard at the headroom. Patch it into Audio Out. L and R are the same two sides for other Nordic modules (an Effects In).",
          { list ("To", "Out 1/2|Out 3/4|FX 1/2|FX 3/4|Bus 1/2|Bus 3/4", 0, 0, 2), list ("On", kOnOff, 1, 0, 1), list ("Pad", "0 dB|+6 dB", 0, 0) },
          nullptr, 0, { { "L", 'r' }, { "R", 'r' } }, { { "Out", 'r' }, { "L", 'r' }, { "R", 'r' } }, S::None },
        { 127, "fxin", "Fx-In", "Effects In", G::InOut, "Where the voices are summed for the effects: into L and R of this, and on to a Reverb or a Delay.",
          { list ("From", "FX 1/2|FX 3/4|Bus 1/2|Bus 3/4", 0, 0, 2), list ("On", kOnOff, 1, 0, 1), list ("Pad", "+6 dB|0 dB|-6 dB|-12 dB", 1, 0, 1) },
          nullptr, 0, { { "L", 'r' }, { "R", 'r' } }, { { "L", 'r' }, { "R", 'r' } }, S::None },
        // (these two from the manual and patches made for it: the demo keeps them switched off)
        { 170, "in2", "2-In", "Stereo In", G::InOut, "A stereo sound from outside: the Audio In of the patch (or of the Nordic Canvas card), or a Bus some Stereo Out plays into - L and R take that one's cables.",
          { list ("From", "In 1/2|In 3/4|Bus 1/2|Bus 3/4", 0, 0, 2), list ("On", kOnOff, 1, 0, 1), list ("Pad", "+6 dB|0 dB|-6 dB|-12 dB", 1, 0, 1) },
          nullptr, 0, { { "L", 'r' }, { "R", 'r' }, { "Audio", 'r' } }, { { "L", 'r' }, { "R", 'r' } }, S::None },
        { 171, "in4", "4-In", "Quad In", G::InOut, "Four sounds from outside, one by one: a Bus' four, or the Audio In's left and right on 1 and 2.",
          { list ("From", "In|Bus", 0, 0, 1), list ("On", kOnOff, 1, 0, 1), list ("Pad", "+6 dB|0 dB|-6 dB|-12 dB", 1, 0, 1) },
          nullptr, 0, { { "1", 'r' }, { "2", 'r' }, { "3", 'r' }, { "4", 'r' }, { "Audio", 'r' } }, { { "1", 'r' }, { "2", 'r' }, { "3", 'r' }, { "4", 'r' } }, S::None },
        { 3, "out4", "4-Out", "Quad Out", G::InOut, "Four ways out: heard as stereo (1 and 3 left, 2 and 4 right) from Out, or one by one to the effects or a Bus.",
          { list ("To", "Out|FX|Bus", 0, 0, 1), list ("On", kOnOff, 1, 0, 1), list ("Pad", "0 dB|+6 dB", 0, 0) },
          nullptr, 0, { { "1", 'r' }, { "2", 'r' }, { "3", 'r' }, { "4", 'r' } }, { { "Out", 'r' }, { "1", 'r' }, { "2", 'r' }, { "3", 'r' }, { "4", 'r' } }, S::None },
        { 1, "keyboard", "Keyboard", "Keyboard", G::InOut, "What the key says: pitch, gate, how hard, how it was let go.",
          {}, nullptr, 0, {}, { { "Pitch", 'b' }, { "Gate", 'y' }, { "Lin Vel", 'b' }, { "Rel Vel", 'b' }, { "Note", 'b' }, { "Exp Vel", 'b' } }, S::None },
        { 199, "monokey", "MonoKey", "Mono Keyboard", G::InOut, "One key out of all that are held: the last, the lowest or the highest.",
          { list ("Priority", "Last|Lowest|Highest", 0, 0, 3) }, nullptr, 0, {}, { { "Pitch", 'b' }, { "Gate", 'y' }, { "Vel", 'b' } }, S::None },
        { 30, "device", "Device", "Device Controls", G::InOut, "The wheels, pedals and aftertouch as signals.",
          {}, nullptr, 0, {}, { { "Wheel", 'b' }, { "Aftertouch", 'b' }, { "Pedal", 'b' }, { "Sustain", 'y' }, { "Pitch Stick", 'b' }, { "Global 1", 'b' }, { "Global 2", 'b' } }, S::None },
        { 156, "notedet", "NoteDet", "Note Detector", G::InOut, "Listens for a single key.",
          { reads ("Key", 64, 0, Read::KeyName) }, nullptr, 0, {}, { { "Gate", 'y' }, { "Vel", 'b' }, { "Rel Vel", 'b' } }, S::None },
        { 197, "status", "Status", "Status", G::InOut, "Patch and variation active (always, here), and which voice this is, in sixteenths.",
          {}, nullptr, 0, {}, { { "Patch", 'y' }, { "Variation", 'y' }, { "Voice", 'b' } }, S::None },

        { 1000, "voicemode", "Voice Mode", "Voice Mode", G::Patch, "How the whole patch is played: Poly (as without this card), or all Nordic modules as one voice that never stops, as a mono patch of the original is (a drone or a sequence then runs by itself, and the keys transpose it). Mono starts the envelopes with every key, Legato only with the first. Glide slides from key to key; Octave moves the keys. Vibrato bends all that follows the keys, as far as the wheel or the aftertouch says.",
          { keyed (list ("Voices", "Poly|Mono|Legato", 1, 0)), list ("Glide", "Off|Legato|Always", 0, 0), reads ("Time", 64, 1, Read::Time), list ("Octave", "-2|-1|0|+1|+2", 2, 1), list ("Vibrato", "Off|Aftertouch|Wheel", 0, 2), raw ("Cents", 50, 2), reads ("Rate", 64, 2, Read::Raw) }, nullptr, 0, {}, {}, S::None },
        { 1001, "variations", "Variations", "Variations", G::Patch, "Eight sounds out of one patch: every pad keeps the settings of all Nordic modules (or of the whole patch). Tap a pad and its sound is there; what you turn belongs to the pad that is lit. Copy To puts the sound you hear onto another pad. With Glide the knobs travel there. Select (0 to 1) and Next (a trigger) let the patch change its own sound. A patch file of the original brings its eight along.",
          { reads ("Variation", 0, 0, Read::Count, 7), reads ("Glide", 0, 0, Read::Time), list ("Keeps", "Nordic|Whole Patch", 0, 1, 3) },
          nullptr, 0, { { "Select", 'b' }, { "Next", 'y' } }, { { "Number", 'b' }, { "Changed", 'y' } }, S::None },
        { 1002, "mutator", "Patch Mutator", "Mutator", G::Patch, "Breeds sounds. The patch as it is becomes the Mother; Mutate makes eight children a little different from her, Randomize eight much further off, Cross mixes her with the Father, Between walks from her to him. Tap a child to hear it, make the best one the new Mother, and go on. Chance is how many knobs change, Range how far; a trait switched off stays as it is. Pitches: tuning knobs untouched, by octaves and fifths, or anywhere.",
          { { "Chance", 45, 0, Read::Percent }, { "Range", 32, 0, Read::Percent }, list ("Pitches", "Keep|Musical|Free", 0, 1, 3) },
          nullptr, 0, { { "Next", 'y' }, { "Breed", 'y' } }, { { "Child", 'b' }, { "Changed", 'y' } }, S::None },
        { 1003, "morphpad", "Morph Pad", "Morph Pad", G::Patch, "A finger between four variations: each corner is a pad of the Variations card, and wherever the dot is, every knob stands that far between the four (choices are those of the nearest corner). X and Y take cables: an LFO on each and the sound goes for a walk.",
          { { "X", 0, 0, Read::Percent }, { "Y", 0, 0, Read::Percent }, list ("Up Left", "1|2|3|4|5|6|7|8", 0, 1, 1), list ("Up Right", "1|2|3|4|5|6|7|8", 1, 1, 1), list ("Low Left", "1|2|3|4|5|6|7|8", 2, 1, 1), list ("Low Right", "1|2|3|4|5|6|7|8", 3, 1, 1) },
          nullptr, 0, { { "X", 'b' }, { "Y", 'b' } }, {}, S::None },
        { 1004, "morphdials", "Morph Groups", "Morph Dials", G::Patch, "The eight morph groups: one dial turns as many knobs as you like, each as far as its cable says. Cable an output onto any knob. A dial can be handed over to the velocity, the keys, the aftertouch, a wheel or a pedal; the last three take it over when they are moved. The morphs of a patch file arrive here.",
          { { "Dial 1", 0, 0, Read::Percent }, { "Dial 2", 0, 0, Read::Percent }, { "Dial 3", 0, 0, Read::Percent }, { "Dial 4", 0, 0, Read::Percent }, keyed (list ("By 1", kMorphBy, 0, 1, 1)), keyed (list ("By 2", kMorphBy, 0, 1, 1)), keyed (list ("By 3", kMorphBy, 0, 1, 1)), keyed (list ("By 4", kMorphBy, 0, 1, 1)), { "Dial 5", 0, 2, Read::Percent }, { "Dial 6", 0, 2, Read::Percent }, { "Dial 7", 0, 2, Read::Percent }, { "Dial 8", 0, 2, Read::Percent }, keyed (list ("By 5", kMorphBy, 0, 3, 1)), keyed (list ("By 6", kMorphBy, 0, 3, 1)), keyed (list ("By 7", kMorphBy, 0, 3, 1)), keyed (list ("By 8", kMorphBy, 0, 3, 1)) },
          nullptr, 0, {}, { { "1", 'y' }, { "2", 'y' }, { "3", 'y' }, { "4", 'y' }, { "5", 'y' }, { "6", 'y' }, { "7", 'y' }, { "8", 'y' } }, S::None },
        { 1005, "canvas", "Canvas", "Canvas", G::Patch, "", {}, nullptr, 0, {}, {}, S::None },          // (NordicCanvas.cpp: a hosted plugin; its words are in the catalogue)
        { 1006, "presets", "Preset Generator", "Preset Generator", G::Patch, "", {}, nullptr, 0, {}, {}, S::None },

        // ---- more oscillators
        { 106, "oscnoise", "OscNoise", "Noise Oscillator", G::Osc, "Noise squeezed around a pitch, from a hiss to nearly a sine; loudest in the middle of the keyboard, as it was.",
          { coarse(), fine(), keyed (list ("Keys", kKbt, 1, 1)), amount ("Pitch Mod", 0), list ("Tuning", kTune, 0, 2), amount ("Wdt Mod", 0), { "Width", 0, 2, Read::Percent }, list ("On", kOnOff, 1, 1, 1) },
          nullptr, 0, { { "Pitch", 'b' }, { "Pitch Var", 'b' }, { "Width", 'b' } }, { { "Out", 'r' } }, S::Wave },
        { 29, "metnoise", "MetNoise", "Metallic Noise", G::Osc, "Six square waves out of tune, as clicks, through a steep high-pass: cymbals and hats.",
          { { "Color", 64, 0, Read::Percent }, { "Freq", 64, 0, Read::Percent }, list ("On", kOnOff, 1, 1, 1), amount ("Frq Mod", 0), amount ("Clr Mod", 0) },
          nullptr, 0, { { "Freq", 'b' }, { "Color", 'b' } }, { { "Out", 'r' } }, S::Wave },
        { 196, "oscperc", "OscPerc", "Percussion", G::Osc, "A struck resonator: Click bends its start from a sine to a cosine, Punch plays the first turn at twice the speed. Struck by Trig, or by the keys while nothing is patched there.",
          { coarse(), fine(), keyed (list ("Keys", kKbt, 0, 1)), amount ("Pitch Mod", 0), list ("Tuning", kTune, 0, 1), { "Decay", 64, 2, Read::Percent }, amount ("Click", 2, 64), list ("Punch", "Punch Off|Punch On", 0, 2), list ("On", kOnOff, 1, 0, 1) },
          nullptr, 0, { { "Pitch", 'b' }, { "Pitch Var", 'b' }, { "Trig", 'y' } }, { { "Out", 'r' } }, S::Hit },
        { 13, "oscstring", "OscString", "String Oscillator", G::Osc, "A string: put a short noise or a click in and it rings. It sounds an octave below what its tuning says, as the original did.",
          { coarse(), fine(), keyed (list ("Keys", kKbt, 1, 1)), amount ("Pitch Mod", 0), list ("Tuning", kTune, 0, 1), { "Decay", 80, 2, Read::Percent }, amount ("Damp", 2), list ("On", kOnOff, 1, 0, 1) },
          nullptr, 0, { { "In", 'r' }, { "Pitch", 'b' }, { "Pitch Var", 'b' } }, { { "Out", 'r' } }, S::Hit },
        // (from the manual and the DX7's own laws: the demo keeps these two switched off)
        { 180, "operator", "Operator", "DX Operator", G::Osc, "One operator of the classic six-operator FM synthesizer: a sine with its four rates and four levels, keyboard scaling and velocity, every knob in that synthesizer's own numbers. Six of them and a DX Router play its voices.",
          { keyed (list ("Keys", kKbt, 1, 2)), list ("Sync", kOnOff, 0, 2, 1), list ("Tuning", "Ratio|Fixed", 0, 2, 1), raw ("Coarse", 1, 0, 31), raw ("Fine", 0, 0, 99), reads ("Detune", 7, 0, Read::Detune, 14), raw ("Vel", 0, 5, 7), raw ("Rate Scl", 0, 5, 7),
            raw ("R1", 99, 3, 99), raw ("L1", 99, 4, 99), raw ("R2", 80, 3, 99), raw ("L2", 99, 4, 99), raw ("R3", 70, 3, 99), raw ("L3", 99, 4, 99), raw ("R4", 70, 3, 99), raw ("L4", 0, 4, 99),
            raw ("Amp Mod", 0, 5, 7), reads ("Break Pt", 39, 6, Read::BreakKey, 99), list ("L Curve", kDxCurve, 0, 7, 1), raw ("L Depth", 0, 6, 99), list ("R Curve", kDxCurve, 0, 7, 1), raw ("R Depth", 0, 6, 99), raw ("Level", 99, 0, 99),
            list ("On", kOnOff, 1, 8, 1), keyed (list ("Keyboard", kGate, 1, 8)) },
          nullptr, 0, { { "Pitch Mod", 'b' }, { "FM", 'r' }, { "Gate", 'y' }, { "Note", 'b' }, { "AM", 'b' }, { "Vel", 'b' }, { "Pitch", 'b' } }, { { "Out", 'r' } }, S::None },
        { 165, "dxrouter", "DXRouter", "DX Router", G::Osc, "The 32 algorithms: every DX Operator's Out into its number here, and every FM here back into that operator's FM. Main is what is heard. Feedback goes round the operator the algorithm says.",
          { reads ("Algorithm", 0, 0, Read::Count, 31), raw ("Feedback", 0, 0, 7) },
          nullptr, 0, { { "Op 1", 'r' }, { "Op 2", 'r' }, { "Op 3", 'r' }, { "Op 4", 'r' }, { "Op 5", 'r' }, { "Op 6", 'r' } }, { { "FM 1", 'r' }, { "FM 2", 'r' }, { "FM 3", 'r' }, { "FM 4", 'r' }, { "FM 5", 'r' }, { "FM 6", 'r' }, { "Main", 'r' } }, S::None },
        { 58, "drumsynth", "DrumSynth", "Drum Synthesizer", G::Osc, "Two struck resonators, noise through a filter that falls, a bend and a click. The resonators are reckoned at a quarter of the rate and held in between: that is its grit.",
          { reads ("Tune", 42, 0, Read::DrumHz), reads ("Ratio", 15, 1, Read::DrumRatio), reads ("Decay 1", 46, 0, Read::Time), reads ("Decay 2", 50, 1, Read::Time), raw ("Level 1", 120, 0), raw ("Level 2", 102, 1),
            raw ("Noise Frq", 57, 2), amount ("Res", 2, 32), amount ("Sweep", 3, 39), reads ("Nse Dcy", 49, 2, Read::Time), list ("Noise Kind", "LP|BP|HP", 1, 3, 1), amount ("Bend", 3, 68), reads ("Bend Dcy", 61, 3, Read::Time),
            raw ("Click", 79, 0), raw ("Noise", 115, 1), list ("On", kOnOff, 1, 2, 1) },
          nullptr, 0, { { "Trig", 'y' }, { "Vel", 'b' }, { "Pitch", 'b' } }, { { "Out", 'r' } }, S::Hit },

        // ---- more filters
        { 103, "eqpeak", "EqPeak", "Equalizer Peak", G::Filter, "One bell, 18 dB up or down.",
          { reads ("Freq", 60, 0, Read::BandHz), reads ("Gain", 64, 0, Read::Gain), { "Width", 64, 0, Read::Percent }, list ("On", kOnOff, 1, 1, 1), raw ("Level", 127, 0) },
          nullptr, 0, { { "In", 'r' } }, { { "Out", 'r' } }, S::Response },
        { 32, "eq2band", "Eq2Band", "Equalizer 2 Band", G::Filter, "Bass and treble. (The original's list for the treble said 6, 8, 12 kHz, but the first two sounded the other way round: labelled here as they sound.)",
          { reads ("Low", 64, 0, Read::Gain), reads ("High", 64, 0, Read::Gain), raw ("Level", 127, 0), list ("On", kOnOff, 1, 0, 1), list ("Low At", "80 Hz|110 Hz|160 Hz", 0, 1), list ("High At", "8 kHz|6 kHz|12 kHz", 2, 1) },
          nullptr, 0, { { "In", 'r' } }, { { "Out", 'r' } }, S::Response },
        { 33, "eq3band", "Eq3band", "Equalizer 3 Band", G::Filter, "Bass, a bell in the middle, treble. (The treble's list as it sounds, see Equalizer 2 Band.)",
          { reads ("Low", 64, 0, Read::Gain), reads ("Mid", 64, 0, Read::Gain), reads ("Mid At", 93, 0, Read::MidHz), reads ("High", 64, 0, Read::Gain), raw ("Level", 127, 1), list ("On", kOnOff, 1, 1, 1), list ("Low At", "80 Hz|110 Hz|160 Hz", 0, 1, 1), list ("High At", "8 kHz|6 kHz|12 kHz", 2, 1, 1) },
          nullptr, 0, { { "In", 'r' } }, { { "Out", 'r' } }, S::Response },
        { 125, "wahwah", "WahWah", "Wah Wah", G::Filter, "The pedal: 290 Hz to 2.2 kHz, wider and louder on the way up.",
          { amount ("Mod", 0), { "Sweep", 64, 0, Read::Percent }, list ("On", kOnOff, 1, 0, 1) },
          nullptr, 0, { { "In", 'r' }, { "Mod", 'b' } }, { { "Out", 'r' } }, S::Response },
        { 102, "fltphase", "FltPhase", "Filter Phase", G::Filter, "A phaser's inside to move by hand: up to six notches or peaks, spread apart or together, with feedback.",
          { amount ("Pitch Mod", 0), raw ("Freq", 64, 0), amount ("Sprd Mod", 1), reads ("Feedback", 64, 0, Read::Bipolar), list ("Notches", "1|2|3|4|5|6", 2, 2, 1), { "Spread", 64, 0, Read::Percent }, list ("On", kOnOff, 1, 2, 1), raw ("Level", 127, 1), amount ("FB Mod", 1),
            list ("Kind", "Notch|Peak|Deep", 0, 2), list ("Keys", kKbt4, 0, 3) },
          nullptr, 0, { { "In", 'r' }, { "Pitch Var", 'b' }, { "Spread", 'b' }, { "FB", 'b' }, { "Pitch", 'b' } }, { { "Out", 'r' } }, S::Response },
        { 162, "fltcomb", "FltComb", "Filter Comb", G::Filter, "A comb tuned like an oscillator: with the feedback up it rings by itself. Three ways of mixing it.",
          { raw ("Freq", 64, 0), amount ("Pitch Mod", 0), list ("Keys", kKbt4, 0, 1), reads ("Feedback", 64, 0, Read::Bipolar), amount ("FB Mod", 0), list ("Kind", "Notch|Peak|Deep", 0, 1), raw ("Level", 127, 2), list ("On", kOnOff, 1, 2, 1) },
          nullptr, 0, { { "In", 'r' }, { "Pitch", 'b' }, { "Pitch Var", 'b' }, { "FB", 'b' } }, { { "Out", 'r' } }, S::Response },
        { 45, "fltvoice", "FltVoice", "Filter Voice", G::Filter, "Three vowels to glide between, moved up or down as a whole. (Its fourth formant has the wrong sign, as in the original.)",
          { list ("Vowel 1", kVowels, 0, 1, 1), list ("Vowel 2", kVowels, 1, 1, 1), list ("Vowel 3", kVowels, 2, 1, 1), raw ("Level", 100, 0), { "Position", 64, 0, Read::Percent }, amount ("Pos Mod", 0), reads ("Freq", 64, 0, Read::Bipolar), amount ("Frq Mod", 2), amount ("Res", 2, 64), list ("On", kOnOff, 1, 1, 1) },
          nullptr, 0, { { "In", 'r' }, { "Position", 'b' }, { "Freq", 'b' } }, { { "Out", 'r' } }, S::Response },
        // (from the manual: the demo keeps it switched off)
        { 108, "vocoder", "Vocoder", "Vocoder", G::Filter, "Sixteen bands: how loud each is in Voice makes the same band of Synth that loud - or another one's, by the sixteen knobs (which band of the voice stands behind each band of the synthesizer, 0 none).",
          { raw ("1", 1, 0, 16), raw ("2", 2, 0, 16), raw ("3", 3, 0, 16), raw ("4", 4, 0, 16), raw ("5", 5, 1, 16), raw ("6", 6, 1, 16), raw ("7", 7, 1, 16), raw ("8", 8, 1, 16),
            raw ("9", 9, 2, 16), raw ("10", 10, 2, 16), raw ("11", 11, 2, 16), raw ("12", 12, 2, 16), raw ("13", 13, 3, 16), raw ("14", 14, 3, 16), raw ("15", 15, 3, 16), raw ("16", 16, 3, 16),
            list ("Emphasis", kOnOff, 0, 4, 1), list ("Monitor", kOnOff, 0, 4, 1) },
          nullptr, 0, { { "Voice", 'r' }, { "Synth", 'r' } }, { { "Out", 'r' } }, S::None },
        { 62, "overdrive", "Overdrive", "Overdrive", G::Shaper, "Four amps between clean and torn, even or odd harmonics.",
          { amount ("Mod", 0), amount ("Amount", 0), list ("On", kOnOff, 1, 0, 1), list ("Kind", "Soft|Hard|Heavy|Fat", 0, 1), list ("Sides", "Asym|Sym", 1, 1) },
          nullptr, 0, { { "In", 'r' }, { "Mod", 'b' } }, { { "Out", 'r' } }, S::Curve },

        // ---- delays
        { 172, "dlysinglea", "DlySingleA", "Delay Single A", G::Delay, "One delay, nothing else.",
          { { "Time", 64, 0, Read::Percent } }, kSeven, 0, { { "In", 'r' } }, { { "Out", 'r' } }, S::None, "Range" },
        { 173, "dlysingleb", "DlySingleB", "Delay Single B", G::Delay, "One delay whose time can be moved.",
          { { "Time", 64, 0, Read::Percent }, amount ("Time Mod", 0, 64) }, kSeven, 0, { { "In", 'r' }, { "Time", 'b' } }, { { "Out", 'r' } }, S::None, "Range" },
        { 174, "delaydual", "DelayDual", "Delay Dual", G::Delay, "Two taps of one line, each to be moved.",
          { { "Time 1", 64, 0, Read::Percent }, amount ("Mod 1", 0, 64), { "Time 2", 64, 0, Read::Percent }, amount ("Mod 2", 0, 64) },
          kSeven, 0, { { "In", 'r' }, { "Time 1", 'b' }, { "Time 2", 'b' } }, { { "Tap 1", 'r' }, { "Tap 2", 'r' } }, S::None, "Range" },
        { 175, "delayquad", "DelayQuad", "Delay Quad", G::Delay, "Four taps of one line, free or in time with the patch; Main is the line's end.",
          { { "Time 1", 64, 0, Read::Percent }, amount ("Mod 1", 1, 64), { "Time 2", 64, 0, Read::Percent }, amount ("Mod 2", 1, 64), { "Time 3", 64, 0, Read::Percent }, amount ("Mod 3", 1, 64), { "Time 4", 64, 0, Read::Percent }, amount ("Mod 4", 1, 64), list ("Tempo", kSync, 0, 2) },
          kSeven, 0, { { "In", 'r' }, { "Time 1", 'b' }, { "Time 2", 'b' }, { "Time 3", 'b' }, { "Time 4", 'b' } }, { { "Main", 'r' }, { "Tap 1", 'r' }, { "Tap 2", 'r' }, { "Tap 3", 'r' }, { "Tap 4", 'r' } }, S::None, "Range" },
        { 181, "dlyeight", "DlyEight", "Delay Eight Taps", G::Delay, "Eight taps, evenly apart: the last one at Time times the Range. (The demo played them twice as fast as its own display and manual said; Timing has that too.)",
          { { "Time", 0, 0, Read::Percent }, list ("Timing", "As Shown|As The Demo", 0, 1, 3) }, kSeven, 0, { { "In", 'r' } }, { { "Tap 1", 'r' }, { "Tap 2", 'r' }, { "Tap 3", 'r' }, { "Tap 4", 'r' }, { "Tap 5", 'r' }, { "Tap 6", 'r' }, { "Tap 7", 'r' }, { "Tap 8", 'r' } }, S::None, "Range" },
        { 176, "delaya", "DelayA", "Delay A", G::Delay, "An echo: feedback, a filter in it, a mix. The time slides when it is turned.",
          { { "Time", 64, 0, Read::Percent }, amount ("Feedback", 0, 64), amount ("Filter", 0, 64), reads ("Mix", 64, 0, Read::Bipolar), list ("On", kOnOff, 1, 1, 1), list ("Tempo", kSync, 0, 1, 1) },
          kFour, 0, { { "In", 'r' } }, { { "Out", 'r' } }, S::None, "Range" },
        { 177, "delayb", "DelayB", "Delay B", G::Delay, "An echo with a low and a high cut in its feedback; the feedback and the mix can be moved.",
          { { "Time", 64, 0, Read::Percent }, amount ("Feedback", 0, 64), amount ("High Cut", 0, 127), reads ("Mix", 64, 0, Read::Bipolar), list ("Tempo", kSync, 0, 1, 1), amount ("FB Mod", 2), amount ("Mix Mod", 2), list ("On", kOnOff, 1, 1, 1), amount ("Low Cut", 2) },
          kFour, 0, { { "In", 'r' }, { "FB", 'b' }, { "Mix", 'b' } }, { { "Out", 'r' } }, S::None, "Range" },
        { 182, "dlystereo", "DlyStereo", "Delay Stereo", G::Delay, "Two echoes, each into itself and across into the other.",
          { { "Time L", 64, 0, Read::Percent }, { "Time R", 64, 0, Read::Percent }, amount ("FB L", 0, 64), amount ("FB R", 0, 64), amount ("Cross L", 1), amount ("Cross R", 1), list ("Tempo", kSync, 0, 3, 1), amount ("High Cut", 1, 127), reads ("Mix", 64, 2, Read::Bipolar), list ("On", kOnOff, 1, 3, 1), amount ("Low Cut", 1) },
          "500 ms|1.0 s|1.35 s", 0, { { "In", 'r' } }, { { "L", 'r' }, { "R", 'r' } }, S::None, "Range" },
        { 179, "dlyshiftreg", "DlyShiftReg", "Shift Register", G::Delay, "Eight memories in a row: every clock moves all of them on by one.",
          {}, nullptr, 0, { { "In", 'b' }, { "Clk", 'y' } }, { { "1", 'b' }, { "2", 'b' }, { "3", 'b' }, { "4", 'b' }, { "5", 'b' }, { "6", 'b' }, { "7", 'b' }, { "8", 'b' } }, S::None },
        { 178, "dlyclock", "DlyClock", "Clocked Delay", G::Delay, "A value, so many clocks later.",
          { reads ("Clocks", 0, 0, Read::Count) }, nullptr, 0, { { "In", 'b' }, { "Clk", 'y' } }, { { "Out", 'b' } }, S::None },

        // ---- effects
        { 12, "reverb", "Reverb", "Reverb", G::Effect, "Four rooms. Its beginning was read off sample by sample; its tail is built to the same length, level and tone.",
          { { "Time", 64, 0, Read::Percent }, { "Bright", 64, 0, Read::Percent }, reads ("Mix", 64, 0, Read::Bipolar), list ("On", kOnOff, 1, 1, 1) },
          "Small|Medium|Large|Hall", 0, { { "In L", 'r' }, { "In R", 'r' } }, { { "Out L", 'r' }, { "Out R", 'r' } }, S::None, "Room" },
        { 94, "stchorus", "StChorus", "Stereo Chorus", G::Effect, "Mono in, wide out. Its speed is a little different every time a patch is loaded, as it was.",
          { { "Detune", 20, 0, Read::Percent }, amount ("Amount", 0, 127), list ("On", kOnOff, 1, 0, 1) }, nullptr, 0, { { "In", 'r' } }, { { "L", 'r' }, { "R", 'r' } }, S::None },
        { 192, "phaser", "Phaser", "Phaser", G::Effect, "Kind 1: two notches that sweep up and jump back; Kind 2: three, up and down.",
          { list ("Kind", "Kind 1|Kind 2", 0, 1), { "Rate", 64, 0, Read::Percent }, amount ("Feedback", 0), list ("On", kOnOff, 1, 1, 1) }, nullptr, 0, { { "In", 'r' } }, { { "Out", 'r' } }, S::None },
        { 89, "flanger", "Flanger", "Flanger", G::Effect, "The jet.",
          { { "Rate", 64, 0, Read::Percent }, amount ("Range", 0, 64), amount ("Feedback", 0, 64), list ("On", kOnOff, 1, 1, 1) }, nullptr, 0, { { "In", 'r' } }, { { "Out", 'r' } }, S::None },
        { 118, "digitizer", "Digitizer", "Digitizer", G::Effect, "Fewer bits and fewer samples. It cuts off instead of rounding, so quiet sounds lean down.",
          { reads ("Bits", 11, 0, Read::Bits, 12), raw ("Rate", 64, 0), amount ("Rate Mod", 0), list ("On", kOnOff, 1, 0, 1) }, nullptr, 0, { { "In", 'r' }, { "Rate", 'b' } }, { { "Out", 'r' } }, S::None },
        { 98, "freqshift", "FreqShift", "Frequency Shifter", G::Effect, "Moves every frequency by the same number of Hertz, down out of one socket, up out of the other.",
          { amount ("Shift", 0), amount ("Shf Mod", 0), list ("Range", kPulseRange, 2, 0, 1), list ("On", kOnOff, 1, 0, 1) }, nullptr, 0, { { "In", 'r' }, { "Shift", 'b' } }, { { "Down", 'r' }, { "Up", 'r' } }, S::None },
        { 167, "pshift", "PShift", "Pitch Shifter", G::Effect, "Sixteen semitones either way, in quarters. It comes out upside down, as it did.",
          { reads ("Semi", 64, 0, Read::Quarter), { "Fine", 64, 0, Read::Bipolar }, amount ("Mod", 0), list ("Window", "12 ms|25 ms|50 ms|100 ms", 2, 1), list ("On", kOnOff, 1, 1, 1) }, nullptr, 0, { { "In", 'r' }, { "Pitch", 'b' } }, { { "Out", 'r' } }, S::None },
        { 63, "scratch", "Scratch", "Scratch", G::Effect, "A record under the hand: up to four times as fast, forwards or backwards. (The demo's own was broken, so this one follows its description.)",
          { reads ("Speed", 80, 0, Read::Bipolar), amount ("Mod", 0), list ("Window", "12 ms|25 ms|50 ms|100 ms", 2, 1), list ("On", kOnOff, 1, 1, 1) }, nullptr, 0, { { "In", 'r' }, { "Speed", 'b' } }, { { "Out", 'r' } }, S::None },
        { 150, "compress", "Compress", "Compressor", G::Effect, "Stereo, with a side chain. Its sense of loudness is made of straight lines (half a dB out here and there), as it was.",
          { reads ("Thresh", 18, 0, Read::CompDb, 42), reads ("Ratio", 20, 0, Read::CompRatio, 66), raw ("Attack", 1, 0), raw ("Release", 20, 0), reads ("Ref Lev", 30, 1, Read::CompDb, 42), list ("Listen", "Input|Side", 0, 1, 1), list ("On", kOnOff, 1, 1, 1) },
          nullptr, 0, { { "In R", 'r' }, { "In L", 'r' }, { "Side", 'r' } }, { { "Out L", 'r' }, { "Out R", 'r' } }, S::None },

        // ---- more envelopes
        { 84, "envadr", "EnvADR", "Envelope ADR", G::Env, "Attack, then a decay or a release; End is high while it rests, to start the next one.",
          { list ("Shape", kEnvShape, 0, 1), { "Attack", 0, 0, Read::Time }, list ("Reset", "Legato|Reset", 0, 2), { "Release", 54, 0, Read::Time }, list ("Runs By", "Trigger|Gate", 1, 0), list ("Polarity", kPol, 0, 1), keyed (list ("Keyboard", kGate, 1, 2)), list ("Falls", "Decay|Release", 0, 3) },
          nullptr, 0, { { "Gate", 'y' }, { "In", 'r' }, { "AM", 'b' } }, { { "Env", 'b' }, { "Out", 'r' }, { "End", 'y' } }, S::Envelope },
        { 119, "envaddsr", "EnvADDSR", "Envelope ADDSR", G::Env, "Two decays, each to a level of its own.",
          { keyed (list ("Keyboard", kGate, 1, 2)), list ("Shape", kEnvShape, 0, 2), { "Attack", 0, 0, Read::Time }, { "Decay 1", 54, 0, Read::Time }, { "Level 1", 100, 1, Read::Raw }, { "Decay 2", 54, 0, Read::Time }, { "Level 2", 70, 1, Read::Raw }, { "Release", 14, 0, Read::Time },
            list ("Sustain", "At 1|At 2", 1, 1, 1), list ("Polarity", kPol, 0, 3), list ("Reset", "Legato|Reset", 0, 3) },
          nullptr, 0, { { "Gate", 'y' }, { "AM", 'b' }, { "In", 'r' } }, { { "Env", 'b' }, { "Out", 'r' } }, S::Envelope },
        { 52, "envmulti", "EnvMulti", "Envelope Multi", G::Env, "Four levels, four times; it waits at one of them while the key is down.",
          { { "Level 1", 127, 0, Read::Raw }, { "Level 2", 45, 0, Read::Raw }, { "Level 3", 64, 0, Read::Raw }, { "Level 4", 0, 0, Read::Raw }, { "Time 1", 0, 1, Read::Time }, { "Time 2", 30, 1, Read::Time }, { "Time 3", 30, 1, Read::Time }, { "Time 4", 14, 1, Read::Time },
            list ("Reset", "Legato|Reset", 0, 2), list ("Sustain", "Level 1|Level 2|Level 3|Level 4|None", 2, 2), list ("Polarity", kPol, 0, 3), keyed (list ("Keyboard", kGate, 1, 3)), list ("Shape", kEnvShape, 0, 4) },
          nullptr, 0, { { "Gate", 'y' }, { "In", 'r' }, { "AM", 'b' } }, { { "Env", 'b' }, { "Out", 'r' } }, S::Envelope },
        { 169, "modahd", "ModAHD", "Envelope AHD Mod", G::Env, "Attack, hold, decay, every time to be moved by a cable.",
          { { "Attack", 0, 0, Read::Time }, { "Hold", 32, 0, Read::Time }, { "Decay", 14, 0, Read::Time }, amount ("Atk Mod", 1), amount ("Hld Mod", 1), amount ("Dcy Mod", 1), list ("Polarity", kPol, 0, 2), keyed (list ("Keyboard", kGate, 1, 2)) },
          nullptr, 0, { { "Trig", 'y' }, { "Attack", 'b' }, { "Hold", 'b' }, { "Decay", 'b' }, { "In", 'r' }, { "AM", 'b' } }, { { "Env", 'b' }, { "Out", 'r' } }, S::Envelope },
        { 23, "modadsr", "ModADSR", "Envelope ADSR Mod", G::Env, "The classic one, every stage to be moved by a cable.",
          { { "Attack", 0, 0, Read::Time }, { "Decay", 54, 0, Read::Time }, { "Sustain", 100, 0, Read::Raw }, { "Release", 14, 0, Read::Time }, amount ("Atk Mod", 1), amount ("Dcy Mod", 1), amount ("Sus Mod", 1), amount ("Rel Mod", 1), list ("Polarity", kPol, 0, 2), keyed (list ("Keyboard", kGate, 1, 2)) },
          nullptr, 0, { { "Gate", 'y' }, { "Attack", 'b' }, { "Decay", 'b' }, { "Sustain", 'b' }, { "Release", 'b' }, { "In", 'r' }, { "AM", 'b' } }, { { "Env", 'b' }, { "Out", 'r' } }, S::Envelope },

        // ---- more LFOs and clocks
        { 190, "lfob", "LfoB", "LFO B", G::Lfo, "An LFO that can be started again and pushed in its phase. Sync is high for the first half of every turn.",
          { { "Rate", 64, 0, Read::LfoRate }, amount ("Rate Mod", 0), list ("Range", kRange, 1, 1), list ("Keys", kKbt4, 0, 2), list ("Wave", "Sine|Triangle|Saw|Square", 0, 1), list ("Voices", "Poly|Mono", 0, 2), { "Phase", 0, 0, Read::Percent }, list ("On", kOnOff, 1, 3, 1), list ("Polarity", kPol, 4, 3), amount ("Phs Mod", 0) },
          nullptr, 0, { { "Rate", 'b' }, { "Rate Var", 'b' }, { "Reset", 'y' }, { "Phase", 'b' } }, { { "Out", 'b' }, { "Sync", 'y' } }, S::Wave },
        { 25, "lfoshpa", "LfoShpA", "LFO Shape A", G::Lfo, "Six waves that bend with Shape; Direction runs it slower, still or backwards.",
          { { "Rate", 64, 0, Read::LfoRate }, list ("Range", kRange, 1, 2), list ("Keys", kKbt4, 0, 3), amount ("Rate Mod", 0), list ("On", kOnOff, 1, 4, 1), { "Shape", 64, 0, Read::Percent }, amount ("Phs Mod", 1), { "Phase", 0, 0, Read::Percent }, amount ("Shp Mod", 1), list ("Voices", "Poly|Mono", 0, 3), list ("Polarity", kPol, 4, 4),
            list ("Wave", "Sine|Cos Bell|Tri Bell|Saw 2 Tri|Tri 2 Square|Pulse", 0, 2) },
          nullptr, 0, { { "Rate", 'b' }, { "Rate Var", 'b' }, { "Reset", 'y' }, { "Shape", 'b' }, { "Phase", 'b' }, { "Dir", 'b' } }, { { "Out", 'b' }, { "Sync", 'y' } }, S::Wave },
        { 68, "clkgen", "ClkGen", "Clock Generator", G::Seq, "The heart of a sequence: 24 ticks a beat, sixteenths (with Swing), a pulse every so many beats. Its own tempo or the patch's.",
          { reads ("Tempo", 64, 0, Read::Bpm), list ("On", kOnOff, 1, 1, 1), list ("Source", "Internal|Patch", 0, 1, 1), list ("Sync Every", "1 beat|2 beats|4 beats|8 beats|16 beats|32 beats", 2, 1), { "Swing", 0, 0, Read::Percent } },
          nullptr, 0, { { "Reset", 'y' } }, { { "1/96", 'y' }, { "1/16", 'y' }, { "Active", 'y' }, { "Sync", 'y' } }, S::None },

        // ---- random
        { 200, "randoma", "RandomA", "Random A", G::Random, "Random steps; Step says how far each may go from the last, Edge how sharply.",
          { { "Rate", 64, 0, Read::LfoRate }, list ("Voices", "Poly|Mono", 0, 1), list ("Polarity", kPol3, 0, 1), list ("Range", kRange, 1, 0), list ("On", kOnOff, 1, 0, 1), list ("Edge", kEdges, 4, 2), list ("Step", "25 %|50 %|75 %|100 %", 3, 2) },
          nullptr, 0, { { "Rate", 'b' } }, { { "Out", 'b' } }, S::Wave },
        { 202, "randomb", "RandomB", "Random B", G::Random, "Random A with a Step knob, a rate to be moved and the keys.",
          { { "Rate", 64, 0, Read::LfoRate }, list ("Voices", "Poly|Mono", 0, 1), list ("Keys", kKbt4, 0, 1), amount ("Rate Mod", 0), { "Step", 127, 0, Read::Percent }, list ("On", kOnOff, 1, 0, 1), list ("Polarity", kPol3, 0, 2), list ("Range", kRange, 1, 2), list ("Edge", kEdges, 4, 3) },
          nullptr, 0, { { "Rate", 'b' }, { "Rate Var", 'b' } }, { { "Out", 'b' } }, S::Wave },
        { 204, "rndclka", "RndClkA", "Random Clocked A", G::Random, "A new random value at every clock; a Reset starts the same row again (Seed chooses which).",
          { { "Step", 127, 0, Read::Percent }, list ("Voices", "Poly|Mono", 0, 1), unseen ("Dice"), list ("Polarity", kPol3, 0, 1), list ("On", kOnOff, 1, 0, 1) },
          nullptr, 0, { { "Clk", 'y' }, { "Reset", 'y' }, { "Seed", 'b' } }, { { "Out", 'b' } }, S::None },
        { 206, "rndclkb", "RndClkB", "Random Clocked B", G::Random, "Random Clocked A with Step to be moved. Shift Register: chance bits pushed through seven places, which makes little runs upwards.",
          { { "Step", 127, 0, Read::Percent }, list ("Polarity", kPol3, 0, 1), list ("On", kOnOff, 1, 0, 1), list ("Voices", "Poly|Mono", 0, 2), amount ("Stp Mod", 0) },
          "Steps|Shift Register", 0, { { "Clk", 'y' }, { "Reset", 'y' }, { "Seed", 'b' }, { "Step", 'b' } }, { { "Out", 'b' } }, S::None, "Kind" },
        { 205, "rndtrig", "RndTrig", "Random Trigger", G::Random, "Lets a clock through now and then.",
          { { "Chance", 64, 0, Read::Percent }, amount ("Mod", 0), list ("On", kOnOff, 1, 0, 1), list ("Voices", "Poly|Mono", 0, 1) },
          nullptr, 0, { { "Clk", 'y' }, { "Reset", 'y' }, { "Seed", 'b' }, { "Chance", 'b' } }, { { "Out", 'y' } }, S::None },
        { 208, "rndpattern", "RndPattern", "Random Pattern", G::Random, "Two numbers make a row of values that comes round again: the same two, the same row. Two Levels lets the clock itself through instead, now and then, Step being how often.",
          { raw ("Pattern A", 64, 0), raw ("Pattern B", 64, 0), { "Step", 127, 0, Read::Percent }, reads ("Loop", 15, 0, Read::Count), amount ("Stp Mod", 1), list ("Polarity", kPol3, 0, 1), list ("On", kOnOff, 1, 1, 1) },
          "Steps|Two Levels", 0, { { "Clk", 'y' }, { "Reset", 'y' }, { "A", 'b' }, { "B", 'b' }, { "Step", 'b' } }, { { "Out", 'b' } }, S::None, "Kind" },

        // ---- sequencers
        { 144, "seqevent", "SeqEvent", "Sequencer Event", G::Seq, "Two rows of sixteen triggers. A Reset waits for the next clock; Link starts the next sequencer.",
          steps (false, 0, { list ("Runs", "Once|Loop", 1, 0), reads ("Length", 15, 0, Read::Count, 15), list ("Row 1", kTrig, 0, 1), list ("Row 2", kTrig, 0, 1) }),
          nullptr, 0, { { "Clk", 'y' }, { "Reset", 'y' }, { "Loop", 'y' }, { "Park", 'y' }, { "Chain 1", 'y' }, { "Chain 2", 'y' } }, { { "Link", 'y' }, { "Row 1", 'y' }, { "Row 2", 'y' } }, S::Rows },
        { 145, "seqval", "SeqVal", "Sequencer Values", G::Seq, "Sixteen values and a row of triggers.",
          steps (true, 0, { list ("Runs", "Once|Loop", 1, 0), reads ("Length", 15, 0, Read::Count, 15), list ("Polarity", "Bipolar|Positive", 0, 1), list ("Row", kTrig, 0, 1), unseen ("Random"), unseen ("Clear") }),
          nullptr, 0, { { "Clk", 'y' }, { "Reset", 'y' }, { "Loop", 'y' }, { "Park", 'y' }, { "Chain V", 'b' }, { "Chain T", 'y' } }, { { "Link", 'y' }, { "Value", 'b' }, { "Trig", 'y' } }, S::Steps },
        { 146, "seqlev", "SeqLev", "Sequencer Levels", G::Seq, "Sixteen levels and a row of triggers.",
          steps (true, 0, { list ("Runs", "Once|Loop", 1, 0), reads ("Length", 15, 0, Read::Count, 15), list ("Polarity", "Bipolar|Positive", 1, 1), list ("Row", kTrig, 0, 1), unseen ("Random"), unseen ("Clear") }),
          nullptr, 0, { { "Clk", 'y' }, { "Reset", 'y' }, { "Loop", 'y' }, { "Park", 'y' }, { "Chain V", 'b' }, { "Chain T", 'y' } }, { { "Link", 'y' }, { "Value", 'b' }, { "Trig", 'y' } }, S::Steps },
        { 121, "seqnote", "SeqNote", "Sequencer Notes", G::Seq, "Sixteen notes and a row of triggers. With Rec On high it keeps what comes in at Rec, step by step.",
          steps (true, 64, { list ("Runs", "Once|Loop", 1, 0), reads ("Length", 15, 0, Read::Count, 15), list ("Row", kTrig, 0, 1), unseen ("Random"), unseen ("Clear") }),
          nullptr, 0, { { "Clk", 'y' }, { "Reset", 'y' }, { "Loop", 'y' }, { "Park", 'y' }, { "Chain N", 'b' }, { "Chain T", 'y' }, { "Rec", 'b' }, { "Rec On", 'y' } }, { { "Link", 'y' }, { "Note", 'b' }, { "Trig", 'y' } }, S::Steps },
        { 154, "seqctr", "SeqCtr", "Sequencer Controlled", G::Seq, "Sixteen levels read by a signal instead of a clock, one fading into the next if you like. Set to Trigger its row is silent: there is no clock to copy (it was).",
          steps (true, 0, { list ("Row", kTrig, 0, 0), list ("Polarity", "Bipolar|Positive", 0, 0), list ("Fade", "Off|25 %|50 %|100 %", 0, 1), unseen ("Random"), unseen ("Clear") }),
          nullptr, 0, { { "Ctrl", 'b' }, { "Chain V", 'b' }, { "Chain T", 'y' } }, { { "Value", 'b' }, { "Trig", 'y' } }, S::Steps },

        // ---- more mixers
        { 140, "mix41s", "Mix4-1S", "Mixer 4-1 Stereo", G::Mixer, "Four stereo levels with switches and a chain input.",
          { { "Lev 1", 100, 0, Read::Raw }, { "Lev 2", 100, 0, Read::Raw }, { "Lev 3", 100, 0, Read::Raw }, { "Lev 4", 100, 0, Read::Raw }, list ("On 1", kOnOff, 1, 1, 1), list ("On 2", kOnOff, 1, 1, 1), list ("On 3", kOnOff, 1, 1, 1), list ("On 4", kOnOff, 1, 1, 1), list ("Law", kLaw, 0, 2) },
          nullptr, 0, { { "L 1", 'r' }, { "R 1", 'r' }, { "L 2", 'r' }, { "R 2", 'r' }, { "L 3", 'r' }, { "R 3", 'r' }, { "L 4", 'r' }, { "R 4", 'r' }, { "Chain L", 'r' }, { "Chain R", 'r' } }, { { "Out L", 'r' }, { "Out R", 'r' } }, S::None },
        { 161, "mixfader", "MixFader", "Mixer 8 Faders", G::Mixer, "Eight levels with switches, a pad and a chain input.",
          { { "Lev 1", 100, 0, Read::Raw }, { "Lev 2", 100, 0, Read::Raw }, { "Lev 3", 100, 0, Read::Raw }, { "Lev 4", 100, 0, Read::Raw }, { "Lev 5", 100, 2, Read::Raw }, { "Lev 6", 100, 2, Read::Raw }, { "Lev 7", 100, 2, Read::Raw }, { "Lev 8", 100, 2, Read::Raw },
            list ("On 1", kOnOff, 1, 1, 1), list ("On 2", kOnOff, 1, 1, 1), list ("On 3", kOnOff, 1, 1, 1), list ("On 4", kOnOff, 1, 1, 1), list ("On 5", kOnOff, 1, 3, 1), list ("On 6", kOnOff, 1, 3, 1), list ("On 7", kOnOff, 1, 3, 1), list ("On 8", kOnOff, 1, 3, 1), list ("Law", kLaw, 0, 4), list ("Pad", "0 dB|-6 dB", 0, 4) },
          nullptr, 0, { { "In 1", 'r' }, { "In 2", 'r' }, { "In 3", 'r' }, { "In 4", 'r' }, { "In 5", 'r' }, { "In 6", 'r' }, { "In 7", 'r' }, { "In 8", 'r' }, { "Chain", 'r' } }, { { "Out", 'r' } }, S::None },
        { 48, "mixstereo", "MixStereo", "Mixer 6 Pans", G::Mixer, "Six mono sounds placed between left and right.",
          { { "Lev 1", 100, 0, Read::Raw }, { "Lev 2", 100, 0, Read::Raw }, { "Lev 3", 100, 0, Read::Raw }, { "Lev 4", 100, 2, Read::Raw }, { "Lev 5", 100, 2, Read::Raw }, { "Lev 6", 100, 2, Read::Raw }, { "Pan 1", 64, 1, Read::Bipolar }, { "Pan 2", 64, 1, Read::Bipolar }, { "Pan 3", 64, 1, Read::Bipolar }, { "Pan 4", 64, 3, Read::Bipolar }, { "Pan 5", 64, 3, Read::Bipolar }, { "Pan 6", 64, 3, Read::Bipolar }, { "Master", 100, 0, Read::Raw } },
          nullptr, 0, { { "In 1", 'r' }, { "In 2", 'r' }, { "In 3", 'r' }, { "In 4", 'r' }, { "In 5", 'r' }, { "In 6", 'r' } }, { { "L", 'r' }, { "R", 'r' } }, S::None },
        { 113, "fade12", "Fade1-2", "Fade 1 to 2", G::Mixer, "One sound to the left, to nothing, to the right.",
          { reads ("Position", 64, 0, Read::Bipolar), amount ("Mod", 0) }, nullptr, 0, { { "In", 'r' }, { "Mod", 'b' } }, { { "1", 'r' }, { "2", 'r' } }, S::None },
        { 114, "fade21", "Fade2-1", "Fade 2 to 1", G::Mixer, "The first sound, nothing, the second.",
          { reads ("Position", 64, 0, Read::Bipolar), amount ("Mod", 0) }, nullptr, 0, { { "In 1", 'r' }, { "In 2", 'r' }, { "Mod", 'b' } }, { { "Out", 'r' } }, S::None },

        // ---- more levels
        { 50, "constswt", "ConstSwT", "Constant Switch T", G::Level, "A steady value with a switch.", { { "Value", 64, 0, Read::Bipolar }, list ("On", kOnOff, 0, 0, 1), list ("Range", "Bipolar|Positive", 0, 1) }, nullptr, 0, {}, { { "Out", 'b' } }, S::None },
        { 188, "constswm", "ConstSwM", "Constant Switch M", G::Level, "A steady value with a switch.", { { "Value", 64, 0, Read::Bipolar }, list ("On", kOnOff, 0, 0, 1), list ("Range", "Bipolar|Positive", 0, 1) }, nullptr, 0, {}, { { "Out", 'b' } }, S::None },
        { 71, "envfollow", "EnvFollow", "Envelope Follower", G::Level, "How loud a sound is, as a signal.", { raw ("Attack", 0, 0), raw ("Release", 20, 0) }, nullptr, 0, { { "In", 'r' } }, { { "Out", 'b' } }, S::None },
        { 189, "noisegate", "NoiseGate", "Noise Gate", G::Level, "Shut below its threshold.", { { "Thresh", 20, 0, Read::Percent }, raw ("Attack", 0, 0), raw ("Release", 64, 0), list ("On", kOnOff, 1, 0, 1) }, nullptr, 0, { { "In", 'r' } }, { { "Out", 'r' }, { "Env", 'b' } }, S::None },
        { 59, "complev", "CompLev", "Compare to Level", G::Logic, "High while the signal is at least the level.", { reads ("Level", 64, 0, Read::Bipolar) }, nullptr, 0, { { "In", 'b' } }, { { "Out", 'y' } }, S::None },
        { 159, "compsig", "CompSig", "Compare Signals", G::Logic, "High while A is at least B.", {}, nullptr, 0, { { "A", 'b' }, { "B", 'b' } }, { { "A >= B", 'y' } }, S::None },

        // ---- logic
        { 64, "gate", "Gate", "Logic Gates", G::Logic, "Two gates.", { list ("Gate 2", kGates, 0, 1) }, kGates, 0, { { "1 A", 'y' }, { "1 B", 'y' }, { "2 A", 'y' }, { "2 B", 'y' } }, { { "Out 1", 'y' }, { "Out 2", 'y' } }, S::None, "Gate 1" },
        { 5, "invert", "Invert", "Logic Inverters", G::Logic, "Two inverters.", {}, nullptr, 0, { { "In 1", 'y' }, { "In 2", 'y' } }, { { "Out 1", 'y' }, { "Out 2", 'y' } }, S::None },
        { 91, "flipflop", "FlipFlop", "Flip Flop", G::Logic, "D: keeps D at every clock. RS: set and reset, and a clock turns it over.", {}, "D|RS", 0, { { "Clk", 'y' }, { "D / S", 'y' }, { "Reset", 'y' } }, { { "Not Q", 'y' }, { "Q", 'y' } }, S::None, "Kind" },
        { 69, "clkdiv", "ClkDiv", "Clock Divider", G::Logic, "Every so many clocks: Gated lets that one through, Toggled is a square as long as all of them.", { reads ("Divide", 0, 0, Read::Count) }, "Gated|Toggled", 0, { { "Clk", 'y' }, { "Reset", 'y' } }, { { "Out", 'y' } }, S::None, "Kind" },
        { 38, "pulse", "Pulse", "Logic Pulse", G::Logic, "A pulse of a set length at every edge.", { { "Time", 1, 0, Read::Percent }, amount ("Mod", 0), list ("Range", kPulseRange, 0, 0, 1) }, "Up|Down", 0, { { "In", 'y' }, { "Time", 'b' } }, { { "Out", 'y' } }, S::None, "Edge" },
        { 42, "delay", "Delay", "Logic Delay", G::Logic, "A gate, later: its start, its end, or both.", { { "Time", 64, 0, Read::Percent }, amount ("Mod", 0), list ("Range", kPulseRange, 1, 0, 1) }, "Up|Down|Both", 0, { { "In", 'y' }, { "Time", 'b' } }, { { "Out", 'y' } }, S::None, "Edge" },
        { 86, "counter8", "8Counter", "Counter 8", G::Logic, "One of eight outputs at a time.", {}, nullptr, 0, { { "Clk", 'y' }, { "Reset", 'y' } }, { { "1", 'y' }, { "2", 'y' }, { "3", 'y' }, { "4", 'y' }, { "5", 'y' }, { "6", 'y' }, { "7", 'y' }, { "8", 'y' } }, S::None },
        { 130, "bincounter", "BinCounter", "Binary Counter", G::Logic, "Counts clocks in binary, 0 to 255.", {}, nullptr, 0, { { "Clk", 'y' }, { "Reset", 'y' } }, { { "1", 'y' }, { "2", 'y' }, { "4", 'y' }, { "8", 'y' }, { "16", 'y' }, { "32", 'y' }, { "64", 'y' }, { "128", 'y' } }, S::None },
        { 131, "adconv", "ADConv", "Analog to Digital", G::Logic, "A signal as eight bits, half a unit each.", {}, nullptr, 0, { { "In", 'b' } }, { { "D0", 'y' }, { "D1", 'y' }, { "D2", 'y' }, { "D3", 'y' }, { "D4", 'y' }, { "D5", 'y' }, { "D6", 'y' }, { "D7", 'y' } }, S::None },
        { 132, "daconv", "DAConv", "Digital to Analog", G::Logic, "Eight bits back to a signal.", {}, nullptr, 0, { { "D0", 'y' }, { "D1", 'y' }, { "D2", 'y' }, { "D3", 'y' }, { "D4", 'y' }, { "D5", 'y' }, { "D6", 'y' }, { "D7", 'y' } }, { { "Out", 'b' } }, S::None },

        // ---- switches
        { 76, "swonofft", "SwOnOffT", "Switch On Off T", G::Switch, "On or off; with nothing in it gives a steady 64. Ctrl says how it stands, in sixteenths, to steer a multiplexer.", { list ("Switch", kOnOff, 0, 0) }, nullptr, 0, { { "In", 'r' } }, { { "Out", 'r' }, { "Ctrl", 'b' } }, S::None },
        { 36, "swonoffm", "SwOnOffM", "Switch On Off M", G::Switch, "On or off; with nothing in it gives a steady 64.", { list ("Switch", kOnOff, 0, 0) }, nullptr, 0, { { "In", 'r' } }, { { "Out", 'r' }, { "Ctrl", 'b' } }, S::None },
        { 100, "sw21", "Sw2-1", "Switch 2 to 1", G::Switch, "One of two.", { list ("Switch", "In 1|In 2", 0, 0) }, nullptr, 0, { { "In 1", 'r' }, { "In 2", 'r' } }, { { "Out", 'r' }, { "Ctrl", 'b' } }, S::None },
        { 187, "sw21m", "Sw2-1M", "Switch 2 to 1 M", G::Switch, "One of two.", { list ("Switch", "In 1|In 2", 0, 0) }, nullptr, 0, { { "In 1", 'r' }, { "In 2", 'r' } }, { { "Out", 'r' }, { "Ctrl", 'b' } }, S::None },
        { 79, "sw41", "Sw4-1", "Switch 4 to 1", G::Switch, "One of four.", { list ("Switch", "In 1|In 2|In 3|In 4", 0, 0) }, nullptr, 0, { { "In 1", 'r' }, { "In 2", 'r' }, { "In 3", 'r' }, { "In 4", 'r' } }, { { "Out", 'r' }, { "Ctrl", 'b' } }, S::None },
        { 15, "sw81", "Sw8-1", "Switch 8 to 1", G::Switch, "One of eight.", { list ("Switch", "In 1|In 2|In 3|In 4|In 5|In 6|In 7|In 8", 0, 0) }, nullptr, 0, { { "In 1", 'r' }, { "In 2", 'r' }, { "In 3", 'r' }, { "In 4", 'r' }, { "In 5", 'r' }, { "In 6", 'r' }, { "In 7", 'r' }, { "In 8", 'r' } }, { { "Out", 'r' }, { "Ctrl", 'b' } }, S::None },
        { 90, "sw12", "Sw1-2", "Switch 1 to 2", G::Switch, "One way or the other.", { list ("Switch", "Out 1|Out 2", 0, 0) }, nullptr, 0, { { "In", 'r' } }, { { "Out 2", 'r' }, { "Out 1", 'r' }, { "Ctrl", 'b' } }, S::None },
        { 186, "sw12m", "Sw1-2M", "Switch 1 to 2 M", G::Switch, "One way or the other.", { list ("Switch", "Out 1|Out 2", 0, 0) }, nullptr, 0, { { "In", 'r' } }, { { "Out 2", 'r' }, { "Out 1", 'r' }, { "Ctrl", 'b' } }, S::None },
        { 88, "sw14", "Sw1-4", "Switch 1 to 4", G::Switch, "One way out of four.", { list ("Switch", "Out 1|Out 2|Out 3|Out 4", 0, 0) }, nullptr, 0, { { "In", 'r' } }, { { "Out 1", 'r' }, { "Out 2", 'r' }, { "Out 3", 'r' }, { "Out 4", 'r' }, { "Ctrl", 'b' } }, S::None },
        { 78, "sw18", "Sw1-8", "Switch 1 to 8", G::Switch, "One way out of eight.", { list ("Switch", "Out 1|Out 2|Out 3|Out 4|Out 5|Out 6|Out 7|Out 8", 0, 0) }, nullptr, 0, { { "In", 'r' } }, { { "Out 1", 'r' }, { "Out 2", 'r' }, { "Out 3", 'r' }, { "Out 4", 'r' }, { "Out 5", 'r' }, { "Out 6", 'r' }, { "Out 7", 'r' }, { "Out 8", 'r' }, { "Ctrl", 'b' } }, S::None },
        { 105, "valsw21", "ValSw2-1", "Value Switch 2 to 1", G::Switch, "The second input while Ctrl has just this value, else the first.", { raw ("Value", 0, 0, 63) }, nullptr, 0, { { "Off", 'r' }, { "On", 'r' }, { "Ctrl", 'b' } }, { { "Out", 'r' } }, S::None },
        { 17, "valsw12", "ValSw1-2", "Value Switch 1 to 2", G::Switch, "To the first output while Ctrl has just this value, else to the second.", { raw ("Value", 0, 0, 63) }, nullptr, 0, { { "In", 'r' }, { "Ctrl", 'b' } }, { { "On", 'r' }, { "Off", 'r' } }, S::None },
        { 85, "windsw", "WindSw", "Window Switch", G::Switch, "Open while Ctrl is between two values.", { { "From", 40, 0, Read::Percent }, { "To", 80, 0, Read::Percent } }, nullptr, 0, { { "In", 'r' }, { "Ctrl", 'b' } }, { { "Out", 'r' }, { "Gate", 'y' } }, S::None },
        { 124, "mux81", "Mux8-1", "Multiplexer 8 to 1", G::Switch, "A signal says which of eight gets through: a sixteenth more, the next.", {}, nullptr, 0, { { "In 1", 'r' }, { "In 2", 'r' }, { "In 3", 'r' }, { "In 4", 'r' }, { "In 5", 'r' }, { "In 6", 'r' }, { "In 7", 'r' }, { "In 8", 'r' }, { "Ctrl", 'b' } }, { { "Out", 'r' } }, S::None },
        { 60, "mux81x", "Mux8-1X", "Multiplexer 8 to 1 X", G::Switch, "The same over the whole range of Ctrl, fading from one to the next.", { amount ("Fade", 0) }, nullptr, 0, { { "In 1", 'r' }, { "In 2", 'r' }, { "In 3", 'r' }, { "In 4", 'r' }, { "In 5", 'r' }, { "In 6", 'r' }, { "In 7", 'r' }, { "In 8", 'r' }, { "Ctrl", 'b' } }, { { "Out", 'r' } }, S::None },
        { 21, "mux18", "Mux1-8", "Multiplexer 1 to 8", G::Switch, "A signal says which of eight outputs it goes to.", {}, nullptr, 0, { { "In", 'r' }, { "Ctrl", 'b' } }, { { "Out 1", 'r' }, { "Out 2", 'r' }, { "Out 3", 'r' }, { "Out 4", 'r' }, { "Out 5", 'r' }, { "Out 6", 'r' }, { "Out 7", 'r' }, { "Out 8", 'r' } }, S::None },
        { 53, "sh", "S&H", "Sample and Hold", G::Switch, "Keeps what is there at every clock.", {}, nullptr, 0, { { "In", 'r' }, { "Clk", 'y' } }, { { "Out", 'r' } }, S::None },
        { 139, "th", "T&H", "Track and Hold", G::Switch, "Lets through while Ctrl is high, and keeps the last of it.", {}, nullptr, 0, { { "In", 'r' }, { "Ctrl", 'y' } }, { { "Out", 'r' } }, S::None },

        // ---- notes
        { 75, "notequant", "NoteQuant", "Note Quantizer", G::Note, "Rounds to every so many semitones.", { amount ("Range", 0, 127), raw ("Notes", 0, 0) }, nullptr, 0, { { "In", 'b' } }, { { "Out", 'b' } }, S::None },
        { 152, "keyquant", "KeyQuant", "Key Quantizer", G::Note, "Rounds to the keys you light. Closest takes the nearest, Evenly gives each the same share.",
          { amount ("Range", 0, 127), list ("Capture", "Closest|Evenly", 0, 0), unseen ("E"), unseen ("F"), unseen ("F#"), unseen ("G"), unseen ("G#"), unseen ("A"), unseen ("A#"), unseen ("B"), unseen ("C"), unseen ("C#"), unseen ("D"), unseen ("D#") },
          nullptr, 0, { { "In", 'b' } }, { { "Out", 'b' } }, S::Keys },
        { 22, "partquant", "PartQuant", "Partial Quantizer", G::Note, "Rounds to the overtone row: 1st to 32nd partial, up or down.", { amount ("Range", 0, 127) }, nullptr, 0, { { "In", 'b' } }, { { "Out", 'b' } }, S::None },
        { 72, "notescaler", "NoteScaler", "Note Scaler", G::Note, "Less of a pitch signal.", { amount ("Range", 0) }, nullptr, 0, { { "In", 'b' } }, { { "Out", 'b' } }, S::None },
        { 158, "glide", "Glide", "Glide", G::Note, "Slides from value to value: Linear takes longer for a longer way.", { reads ("Time", 64, 0, Read::Time), list ("Glide", kOnOff, 1, 0, 1), list ("Shape", "Log|Linear", 0, 1) }, nullptr, 0, { { "In", 'b' }, { "On", 'y' } }, { { "Out", 'b' } }, S::None },
        { 198, "pitchtrack", "PitchTrack", "Pitch Tracker", G::Note, "Follows the pitch of a sound: a pulse every period, the pitch, and whether there is one.", { amount ("Thresh", 0, 20) }, nullptr, 0, { { "In", 'r' } }, { { "Period", 'y' }, { "Pitch", 'b' }, { "Gate", 'y' } }, S::None },
        { 160, "zerocnt", "ZeroCnt", "Zero Crossing Counter", G::Note, "The pitch from one rise through zero to the next.", {}, nullptr, 0, { { "In", 'r' } }, { { "Out", 'b' } }, S::None },
        { 115, "levscaler", "LevScaler", "Level Scaler", G::Note, "Louder or softer along the keyboard, on either side of a break point: 8 dB an octave at most.",
          { reads ("Left", 64, 0, Read::Bipolar), reads ("Break", 64, 0, Read::KeyName), reads ("Right", 64, 0, Read::Bipolar), keyed (list ("Keys", kKbt, 1, 1)) }, nullptr, 0, { { "Note", 'b' }, { "In", 'r' } }, { { "Level", 'b' }, { "Out", 'r' } }, S::None },
    };
    return all;
}

const char* groupTitle (Group g)
{
    switch (g)
    {
        case Group::InOut:  return "In and Out";
        case Group::Osc:    return "Oscillators";
        case Group::Filter: return "Filters";
        case Group::Shaper: return "Shapers";
        case Group::Env:    return "Envelopes";
        case Group::Lfo:    return "LFOs";
        case Group::Mixer:  return "Mixers";
        case Group::Level:  return "Levels";
        case Group::Delay:  return "Delays";
        case Group::Effect: return "Effects";
        case Group::Logic:  return "Logic";
        case Group::Switch: return "Switches";
        case Group::Seq:    return "Sequencers";
        case Group::Note:   return "Notes";
        case Group::Random: return "Random";
        case Group::Patch:  return "Whole Patch";
    }
    return "";
}

const Spec& specOf (int type)
{
    for (const auto& s : specs())
        if (s.type == type)
            return s;
    return specs().front();
}
} // namespace nordic
