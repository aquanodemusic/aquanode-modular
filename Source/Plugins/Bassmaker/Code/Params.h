#pragma once
// Aquanode Modular - Bassmaker: its parameters

#include <array>
#include <cstring>

namespace bassmaker
{
    enum Param
    {
        // oscillators
        pOsc1Wave, pOsc2Wave, pOsc2Range, pOsc2Semi, pOsc2Detune, pMix, pSync,
        // what moves them (each oscillator has its own)
        pOsc1Env, pOsc1Lfo, pOsc1Pw, pOsc1PwSource,
        pOsc2Env, pOsc2Lfo, pOsc2Pw, pOsc2PwSource,
        // LFO
        pLfoSpeed, pLfoShape, pLfoDelay, pLfoSync,
        // filter
        pCutoff, pResonance, pFilterEnv, pFilterLfo, pSlope,
        // envelope 1: the amplifier; envelope 2: filter, pitch and pulse width
        pAttack1, pDecay1, pSustain1, pRelease1, pVelocity1,
        pAttack2, pDecay2, pSustain2, pRelease2, pVelocity2,
        // playing
        pPoly, pVoices, pTrigger, pPortamento, pBendRange, pTune,
        pWheelPitch, pWheelFilter, pPressPitch, pPressFilter,
        pVolume,
        numParams
    };

    enum { waveSaw, wavePulse };
    enum { pwManual, pwEnv2, pwLfo };
    enum { lfoRandom, lfoTriangle, lfoSaw };
    enum { slope12, slope24 };
    enum { trigAutoglide, trigSingle, trigMulti };

    enum class Kind { choice, toggle, integer, unit, bipolar, cents, hertz, seconds, percent };

    struct Info
    {
        const char* id;
        const char* name;
        const char* label;        // on the panel
        Kind kind;
        float lo, hi, def;
        const char* choices;      // "Saw|Pulse"
    };

    inline const Info& info (int p)
    {
        static const Info t[numParams] = {
            { "osc1_wave",   "Osc 1 Wave",            "WAVE",     Kind::choice,  0, 1, 0, "Saw|Pulse" },
            { "osc2_wave",   "Osc 2 Wave",            "WAVE",     Kind::choice,  0, 1, 0, "Saw|Pulse" },
            { "osc2_range",  "Osc 2 Range",           "RANGE",    Kind::choice,  0, 3, 1, "16'|8'|4'|2'" },
            { "osc2_semi",   "Osc 2 Semitones",       "SEMI",     Kind::integer, 0, 12, 0, nullptr },
            { "osc2_detune", "Osc 2 Detune",          "DETUNE",   Kind::cents,  -1, 1, 0, nullptr },
            { "mix",         "Osc Mix",               "MIX",      Kind::unit,    0, 1, 0.5f, nullptr },
            { "sync",        "Osc 2 Sync to 1",       "SYNC",     Kind::toggle,  0, 1, 0, nullptr },

            { "osc1_env",    "Osc 1 Pitch Env 2",     "ENV 2",    Kind::bipolar, -1, 1, 0, nullptr },
            { "osc1_lfo",    "Osc 1 Pitch LFO",       "LFO",      Kind::bipolar, -1, 1, 0, nullptr },
            { "osc1_pw",     "Osc 1 Pulse Width",     "WIDTH",    Kind::bipolar, -1, 1, -0.4f, nullptr },
            { "osc1_pwsrc",  "Osc 1 PWM Source",      "PWM BY",   Kind::choice,  0, 2, 0, "Hand|Env 2|LFO" },
            { "osc2_env",    "Osc 2 Pitch Env 2",     "ENV 2",    Kind::bipolar, -1, 1, 0, nullptr },
            { "osc2_lfo",    "Osc 2 Pitch LFO",       "LFO",      Kind::bipolar, -1, 1, 0, nullptr },
            { "osc2_pw",     "Osc 2 Pulse Width",     "WIDTH",    Kind::bipolar, -1, 1, -0.4f, nullptr },
            { "osc2_pwsrc",  "Osc 2 PWM Source",      "PWM BY",   Kind::choice,  0, 2, 0, "Hand|Env 2|LFO" },

            { "lfo_speed",   "LFO Speed",             "SPEED",    Kind::hertz,   0, 1, 0.55f, nullptr },
            { "lfo_shape",   "LFO Shape",             "SHAPE",    Kind::choice,  0, 2, 1, "Random|Triangle|Saw" },
            { "lfo_delay",   "LFO Delay",             "DELAY",    Kind::unit,    0, 1, 0, nullptr },
            { "lfo_sync",    "LFO Tempo Sync",        "CLOCK",    Kind::choice,  0, 15, 0,
              "Off|1/32T|1/32|1/16T|1/16|1/8T|1/16D|1/8|1/4T|1/8D|1/4|1/2T|1/4D|1/2|1/2D|1/1" },

            { "cutoff",      "Filter Frequency",      "FREQUENCY", Kind::unit,   0, 1, 0.6f, nullptr },
            { "resonance",   "Filter Resonance",      "RESONANCE", Kind::unit,   0, 1, 0.2f, nullptr },
            { "filter_env",  "Filter Env 2",          "ENV 2",    Kind::bipolar, -1, 1, 0.2f, nullptr },
            { "filter_lfo",  "Filter LFO",            "LFO",      Kind::bipolar, -1, 1, 0, nullptr },
            { "slope",       "Filter Slope",          "SLOPE",    Kind::choice,  0, 1, 1, "12 dB|24 dB" },

            { "env1_a",      "Env 1 Attack",          "ATTACK",   Kind::seconds, 0, 1, 0, nullptr },
            { "env1_d",      "Env 1 Decay",           "DECAY",    Kind::seconds, 0, 1, 0.6f, nullptr },
            { "env1_s",      "Env 1 Sustain",         "SUSTAIN",  Kind::unit,    0, 1, 0.8f, nullptr },
            { "env1_r",      "Env 1 Release",         "RELEASE",  Kind::seconds, 0, 1, 0.35f, nullptr },
            { "env1_vel",    "Env 1 Velocity",        "VEL", Kind::unit,    0, 1, 0.2f, nullptr },
            { "env2_a",      "Env 2 Attack",          "ATTACK",   Kind::seconds, 0, 1, 0, nullptr },
            { "env2_d",      "Env 2 Decay",           "DECAY",    Kind::seconds, 0, 1, 0.55f, nullptr },
            { "env2_s",      "Env 2 Sustain",         "SUSTAIN",  Kind::unit,    0, 1, 0.3f, nullptr },
            { "env2_r",      "Env 2 Release",         "RELEASE",  Kind::seconds, 0, 1, 0.35f, nullptr },
            { "env2_vel",    "Env 2 Velocity",        "VEL", Kind::unit,    0, 1, 0, nullptr },

            { "poly",        "Poly",                  "POLY",     Kind::toggle,  0, 1, 0, nullptr },
            { "voices",      "Poly Voices",           "VOICES",   Kind::integer, 2, 8, 8, nullptr },
            { "trigger",     "Triggering",            "TRIGGER",  Kind::choice,  0, 2, 2, "Autoglide|Single|Multi" },
            { "porta",       "Portamento",            "GLIDE",    Kind::unit,    0, 1, 0, nullptr },
            { "bend_range",  "Pitch Bend Range",      "BEND",     Kind::integer, 0, 12, 2, nullptr },
            { "tune",        "Tune",                  "TUNE",     Kind::cents,  -1, 1, 0, nullptr },
            { "wheel_pitch", "Mod Wheel to Vibrato",  "WHEEL VIB", Kind::unit,   0, 1, 0.3f, nullptr },
            { "wheel_filter","Mod Wheel to Filter",   "WHEEL CUT", Kind::bipolar, -1, 1, 0, nullptr },
            { "press_pitch", "Pressure to Vibrato",   "PRESS VIB", Kind::unit,   0, 1, 0, nullptr },
            { "press_filter","Pressure to Filter",    "PRESS CUT", Kind::bipolar, -1, 1, 0.1f, nullptr },
            { "volume",      "Volume",                "VOLUME",   Kind::unit,    0, 1, 0.7f, nullptr },
        };
        return t[p];
    }

    using Values = std::array<float, (size_t) numParams>;

    inline Values defaults()
    {
        Values v {};
        for (int i = 0; i < numParams; ++i)
            v[(size_t) i] = info (i).def;
        return v;
    }
}
