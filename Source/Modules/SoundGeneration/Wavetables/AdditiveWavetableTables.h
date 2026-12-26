#pragma once
// Aquanode Modular - Additive Wavetable (7.5.0): the tables of sines and what makes them - the kinds of
// sound to roll (a Sounds set and a Bass set), the built-in wavetables measured partial by partial,
// the tools, and the state in a patch. Shared by the Additive Wavetable module and Additive Keys.
#include <JuceHeader.h>
#include <array>
#include <vector>

// the built-in wavetables (the Wavetable module's: Vita's set, Aquatique's, the generators)
int aqBuiltinTableCount (int group);
std::string aqBuiltinTableName (int group, int i);

namespace aquanode::addwt
{
    constexpr int kMaxPartials = 1024;
    constexpr int kMaxFrames = 64;
    constexpr int kNumTables = 4;
    constexpr int kNumModes = 8;

    inline int partialCount (int mode)
    {
        static const int n[kNumModes] = { 12, 24, 48, 64, 128, 256, 512, 1024 };
        return n[juce::jlimit (0, kNumModes - 1, mode)];
    }

    // one table: frames x kMaxPartials levels (linear, 0 .. 1; a frame of a rolled or taken
    // table has its levels' squares summing to 1, so frames sound equally loud)
    struct Table
    {
        int frames { 1 };
        juce::String name;
        std::vector<float> amp;

        Table() { setFrames (1); amp[0] = 1.0f; }
        void setFrames (int f)
        {
            frames = juce::jlimit (1, kMaxFrames, f);
            amp.assign ((size_t) frames * kMaxPartials, 0.0f);
        }
        float* frame (int f) { return amp.data() + (size_t) juce::jlimit (0, frames - 1, f) * kMaxPartials; }
        const float* frame (int f) const { return amp.data() + (size_t) juce::jlimit (0, frames - 1, f) * kMaxPartials; }
    };

    struct TableSet
    {
        std::array<Table, kNumTables> t;
        std::array<uint8_t, kMaxPartials> assign {};   // each partial's table, 0 .. 3
    };

    // the kinds of sound to roll (bass: the bass set - growls, reeses, wobbles ...)
    juce::StringArray styleNames (bool bass);
    // a table of a kind (style < 0: any of the set), from a seed
    void generate (Table& out, bool bass, int style, juce::uint32 seed);
    // a built-in wavetable (the Wavetable module's), measured partial by partial
    bool importBuiltIn (Table& out, int group, int index, juce::uint32 seed);
    void normalizeFrame (float* a);

    // (7.5.0) a table from audio: a wavetable file (frames of 2048 samples, each measured partial by
    // partial), or any sound resynthesized - its pitch found, the sound cut into frames along its
    // length and every harmonic's level measured in each (frames: how many; up to 64)
    bool fromWavetableAudio (Table& out, const juce::AudioBuffer<float>& audio, const juce::String& name);
    bool fromSound (Table& out, const juce::AudioBuffer<float>& audio, double rate, int frames, const juce::String& name);
    // the device's file picker, then one of those (wavetable: frames of 2048; else a sound); done
    // gets the table on the message thread (not called when nothing was picked or read)
    void chooseAudio (bool wavetable, int frames, std::function<void (Table)> done);
    // (7.5.0) a wavetable file's shape drawn as the spectrum: no FFT - each frame's 2048 dots in as
    // many blocks as there are partials (2 dots a partial at 1024, 4 at 512 ...), each block's
    // average height the level of its partial. Not the sound of the file: its outline, as a spectrum.
    bool fromWavetableShape (Table& out, const juce::AudioBuffer<float>& audio, int partials, const juce::String& name);
    void chooseShape (int partials, std::function<void (Table)> done);

    // (7.5.0) "From a Synth": the synths that make wavetables - Vita (its tables, its generators),
    // Aquatique (its tables, its recipes), Phizmo (its transwave archetypes), Growl (its formula
    // tables) - as a menu (ids from idBase), and the table an id stands for, each frame measured by
    // the FFT and its harmonics laid on the partials
    void addSynthTablesMenu (juce::PopupMenu& menu, int idBase);
    bool tableFromSynthMenu (int id, int idBase, Table& out, juce::uint32 seed);

    // the tools (the editor's Tools menu), on one table (and the assignment)
    enum Tool
    {
        toolDeleteRegion = 0, toolKeepRegion, toolSpreadRegion, toolSqueezeRegion, toolShiftUp, toolShiftDown,
        toolOddOnly, toolEvenOnly, toolRandomizeRegion, toolSmooth, toolReverse, toolNormalize,
        toolCopyFrameToAll, toolFillBetween, toolClear, toolNumTools
    };
    juce::String toolName (int tool);
    void applyTool (Table& t, int tool, int lo, int hi, int editFrame, juce::uint32 seed);
    void resampleFrames (Table& t, int frames);

    // the state in a patch: every table (levels to 0.38 dB, packed), the assignment and the editor's
    juce::String encode (const TableSet& s, int editTable, int styleSet);
    bool decode (const juce::String& text, TableSet& s, int& editTable, int& styleSet);
}
