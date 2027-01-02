#pragma once

#include <JuceHeader.h>
#include <cmath>
#include <cstring>
#include <vector>

// (7.6.1) A small formula language for the Formula Control module: a line such as
//     0.5 + 0.5 * sin (2 * pi * beat / 4) * x
// is read once (message thread) into a short program for a stack, which the audio thread then runs without
// allocating. Upper and lower case are the same; // starts a comment; several lines may name things first:
//     speed = 1 + 7 * y
//     sine (time * speed)
// The last line is the result.
//
// (7.6.2) A Vocabulary gives a formula words of its own instead of the inputs, the
// time and the keys (the Formula Wavetable's x, y, r, p ...); insertion() puts an
// entry of a card's list into a formula at the caret, ready to play.
namespace aquanode::formula
{
    constexpr int kStack = 48, kNames = 24, kMemories = 16;
    constexpr double kPi = 3.14159265358979323846;

    // what a formula can read
    struct Inputs
    {
        double x { 0.0 }, y { 0.0 }, z { 0.0 }, w { 0.0 };
        double time { 0.0 }, note { 0.0 };      // seconds running, seconds since the note (or the start)
        double beat { 0.0 }, bpm { 120.0 };     // the song in quarter notes
        double key { 60.0 }, velocity { 0.8 }, gate { 0.0 }, wheel { 0.0 }, bend { 0.0 }, pressure { 0.0 };
        double seconds { 1.0 / 48000.0 };       // since the last time it was worked out

        // (7.6.2) a Vocabulary's words by their place in it, and what its two functions read
        const double* own { nullptr };
        const void* source { nullptr };
        double (*table) (const void*, double, double) { nullptr };     // table (x, y)
        double (*bin) (const void*, double) { nullptr };                // bin (n)
    };

    // what a formula keeps from one time to the next (smooth, hold, count ...): one per voice
    struct Memory
    {
        struct Slot { double a { 0.0 }, b { 0.0 }; bool used { false }; };
        Slot slots[kMemories];
        juce::uint32 seed { 0x2545F491u };
        double last { 0.0 };
        void clear() { for (auto& s : slots) s = {}; last = 0.0; }
    };

    enum Op : int
    {
        // values
        oNumber, oX, oY, oZ, oW, oTime, oNote, oBeat, oBpm, oKey, oVel, oGate, oWheel, oBend, oPress, oLast, oRandom, oName, oStore,
        // operators
        oNeg, oNot, oFactorial, oAdd, oSub, oMul, oDiv, oMod, oPow, oIntDiv,
        oLess, oLessEq, oMore, oMoreEq, oEqual, oUnequal, oAnd, oOr, oXor, oBitAnd, oBitOr, oShl, oShr, oIf,
        // functions
        oAbs, oSign, oFloor, oCeil, oRound, oInt, oFrac, oSqrt, oSqr, oExp, oLn, oLog2, oLog10, oLog,
        oSin, oCos, oTan, oAsin, oAcos, oAtan, oAtan2, oSinh, oCosh, oTanh, oAsinh, oAcosh, oAtanh, oCot, oSec, oCsc, oRad, oDeg,
        oMin, oMax, oClamp, oMix, oMap, oRange, oFold, oWrap, oCurve, oSteps, oInside,
        oRand, oNoise, oSine, oSaw, oTri, oSquare, oPulse, oDb, oHz, oEuclid,
        oSmooth, oHold, oCount, oToggle, oDelta, oEnv,
        // (7.6.2) a Vocabulary's: a word of its own (oOwn + its place), and its functions
        oTable, oBin, oOwn
    };

    struct Entry { const char* name; int op, args; const char* use; const char* help; const char* group; };

    // (7.6.2) a formula's own words, in place of "Inputs", "Time & Keys" and the other names.
    // `results`: names a last line may start with ("z = ..."): the result, as without one
    struct Vocabulary
    {
        std::vector<Entry> words;
        juce::StringArray results;
    };

    // everything a formula can use, as the card's list shows it (args -1: a value)
    inline const std::vector<Entry>& language()
    {
        static const std::vector<Entry> t {
            { "x", oX, -1, "x", "the X input plus its knob", "Inputs" },
            { "y", oY, -1, "y", "the Y input plus its knob", "Inputs" },
            { "z", oZ, -1, "z", "the Z input plus its knob", "Inputs" },
            { "w", oW, -1, "w", "the W input plus its knob", "Inputs" },
            { "last", oLast, -1, "last", "its own result a moment ago", "Inputs" },

            { "time", oTime, -1, "time", "seconds running", "Time & Keys" },
            { "t", oNote, -1, "t", "seconds since the note began", "Time & Keys" },
            { "beat", oBeat, -1, "beat", "the song in beats: 0.0, 0.1 ... 1.0", "Time & Keys" },
            { "bpm", oBpm, -1, "bpm", "the tempo", "Time & Keys" },
            { "key", oKey, -1, "key", "the note played, 0 to 127", "Time & Keys" },
            { "vel", oVel, -1, "vel", "how hard, 0 to 1", "Time & Keys" },
            { "gate", oGate, -1, "gate", "1 while a key is down", "Time & Keys" },
            { "wheel", oWheel, -1, "wheel", "the mod wheel, 0 to 1", "Time & Keys" },
            { "bend", oBend, -1, "bend", "the pitch wheel, -1 to 1", "Time & Keys" },
            { "press", oPress, -1, "press", "aftertouch, 0 to 1", "Time & Keys" },

            { "sine", oSine, 1, "sine (p)", "a sine from 0 to 1, once around for each whole p", "Waves" },
            { "saw", oSaw, 1, "saw (p)", "rises from 0 to 1 for each whole p", "Waves" },
            { "tri", oTri, 1, "tri (p)", "up to 1 and back for each whole p", "Waves" },
            { "square", oSquare, 1, "square (p)", "1, then 0, for each whole p", "Waves" },
            { "pulse", oPulse, 2, "pulse (p, width)", "1 for the first width (0 to 1) of each whole p, then 0", "Waves" },
            { "euclid", oEuclid, 3, "euclid (step, hits, length)", "1 on the hits spread evenly over the length", "Waves" },

            { "rand", oRand, 1, "rand (n)", "a random number 0 to 1, always the same for the same n: rand (floor (beat))", "Random" },
            { "random", oRandom, -1, "random", "a new random number every time", "Random" },
            { "noise", oNoise, 1, "noise (p)", "random, gliding from one whole p to the next", "Random" },

            { "smooth", oSmooth, 2, "smooth (v, seconds)", "follows v this slowly", "Memory" },
            { "hold", oHold, 2, "hold (v, trigger)", "takes v each time the trigger rises over 0.5", "Memory" },
            { "count", oCount, 1, "count (trigger)", "how often the trigger has risen", "Memory" },
            { "toggle", oToggle, 1, "toggle (trigger)", "0, 1, 0 ... with each rise", "Memory" },
            { "delta", oDelta, 1, "delta (v)", "how much v has changed", "Memory" },
            { "env", oEnv, 3, "env (trigger, attack, decay)", "up and down again, in seconds, with each rise", "Memory" },

            { "if", oIf, 3, "if (test, a, b)", "a when the test is true, else b (also: test ? a : b)", "Decisions" },
            { "min", oMin, 2, "min (a, b)", "the smaller", "Decisions" },
            { "max", oMax, 2, "max (a, b)", "the larger", "Decisions" },
            { "inside", oInside, 3, "inside (v, low, high)", "1 when v is between the two", "Decisions" },
            { "clamp", oClamp, 3, "clamp (v, low, high)", "keeps v between the two", "Decisions" },

            { "mix", oMix, 3, "mix (a, b, amount)", "from a (0) to b (1)", "Shaping" },
            { "map", oMap, 3, "map (v, low, high)", "0 to 1 becomes low to high", "Shaping" },
            { "range", oRange, 5, "range (v, low, high, newlow, newhigh)", "from one range to another", "Shaping" },
            { "steps", oSteps, 2, "steps (v, n)", "0 to 1 in n even steps", "Shaping" },
            { "curve", oCurve, 2, "curve (v, bend)", "bends 0 to 1: bend over 0 rises early, under 0 late", "Shaping" },
            { "fold", oFold, 1, "fold (v)", "folds back into 0 to 1", "Shaping" },
            { "wrap", oWrap, 1, "wrap (v)", "starts over past 1: 0 to 1 again", "Shaping" },

            { "abs", oAbs, 1, "abs (v)", "without its sign", "Maths" },
            { "sign", oSign, 1, "sign (v)", "-1, 0 or 1", "Maths" },
            { "floor", oFloor, 1, "floor (v)", "down to a whole number", "Maths" },
            { "ceil", oCeil, 1, "ceil (v)", "up to a whole number", "Maths" },
            { "round", oRound, 1, "round (v)", "to the nearest whole number", "Maths" },
            { "int", oInt, 1, "int (v)", "without what is behind the point", "Maths" },
            { "frac", oFrac, 1, "frac (v)", "only what is behind the point", "Maths" },
            { "mod", oMod, 2, "mod (a, b)", "the rest of a / b (also: a % b)", "Maths" },
            { "div", oIntDiv, 2, "div (a, b)", "how often b fits into a", "Maths" },
            { "sqrt", oSqrt, 1, "sqrt (v)", "the square root", "Maths" },
            { "sqr", oSqr, 1, "sqr (v)", "v times v", "Maths" },
            { "pow", oPow, 2, "pow (a, b)", "a to the power of b (also: a ^ b)", "Maths" },
            { "exp", oExp, 1, "exp (v)", "e to the power of v", "Maths" },
            { "ln", oLn, 1, "ln (v)", "the natural logarithm", "Maths" },
            { "log2", oLog2, 1, "log2 (v)", "the logarithm to 2 (octaves)", "Maths" },
            { "log10", oLog10, 1, "log10 (v)", "the logarithm to 10", "Maths" },
            { "log", oLog, 2, "log (base, v)", "the logarithm to any base", "Maths" },
            { "db", oDb, 1, "db (v)", "decibels to a level: db (-6) is about 0.5", "Maths" },
            { "hz", oHz, 1, "hz (key)", "a key's frequency", "Maths" },

            { "sin", oSin, 1, "sin (v)", "the sine of an angle (2 * pi is a full turn)", "Angles" },
            { "cos", oCos, 1, "cos (v)", "the cosine", "Angles" },
            { "tan", oTan, 1, "tan (v)", "the tangent", "Angles" },
            { "asin", oAsin, 1, "asin (v)", "the angle of a sine", "Angles" },
            { "acos", oAcos, 1, "acos (v)", "the angle of a cosine", "Angles" },
            { "atan", oAtan, 1, "atan (v)", "the angle of a tangent", "Angles" },
            { "atan2", oAtan2, 2, "atan2 (y, x)", "the angle of a point", "Angles" },
            { "sinh", oSinh, 1, "sinh (v)", "hyperbolic sine", "Angles" },
            { "cosh", oCosh, 1, "cosh (v)", "hyperbolic cosine", "Angles" },
            { "tanh", oTanh, 1, "tanh (v)", "hyperbolic tangent: a soft limit at -1 and 1", "Angles" },
            { "asinh", oAsinh, 1, "asinh (v)", "the opposite of sinh", "Angles" },
            { "acosh", oAcosh, 1, "acosh (v)", "the opposite of cosh", "Angles" },
            { "atanh", oAtanh, 1, "atanh (v)", "the opposite of tanh", "Angles" },
            { "cot", oCot, 1, "cot (v)", "1 / tan", "Angles" },
            { "sec", oSec, 1, "sec (v)", "1 / cos", "Angles" },
            { "csc", oCsc, 1, "csc (v)", "1 / sin", "Angles" },
            { "rad", oRad, 1, "rad (v)", "degrees to an angle", "Angles" },
            { "deg", oDeg, 1, "deg (v)", "an angle to degrees", "Angles" },
        };
        return t;
    }

    // the operators, for the list only
    inline const std::vector<Entry>& operators()
    {
        static const std::vector<Entry> t {
            { "+", 0, 0, "a + b   a - b   a * b   a / b", "the four", "Signs" },
            { "%", 0, 0, "a % b", "the rest of a / b", "Signs" },
            { "^", 0, 0, "a ^ b", "a to the power of b", "Signs" },
            { "!", 0, 0, "a !", "a factorial: 4 ! is 24", "Signs" },
            { "<", 0, 0, "a < b   a <= b   a > b   a >= b   a = b   a <> b", "1 when it is so, else 0", "Signs" },
            { "and", 0, 0, "a and b   a or b   a xor b   not a", "tests together", "Signs" },
            { "&", 0, 0, "a & b   a | b   a shl b   a shr b", "the bits of whole numbers", "Signs" },
            { "?", 0, 0, "test ? a : b", "a when the test is true, else b", "Signs" },
            { "pi", 0, 0, "pi   e", "3.14159 and 2.71828", "Signs" },
            { "=", 0, 0, "name = formula", "on a line of its own: use the name below", "Signs" },
        };
        return t;
    }

    // other names it understands (formulas written for other controllers): not in the list
    inline const std::vector<Entry>& aliases()
    {
        static const std::vector<Entry> t {
            { "a", oX, -1, "", "", "" }, { "b", oY, -1, "", "", "" }, { "c", oZ, -1, "", "", "" }, { "d", oW, -1, "", "", "" },
            { "songtime", oBeat, -1, "", "", "" }, { "gettempo", oBpm, -1, "", "", "" }, { "tempo", oBpm, -1, "", "", "" },
            { "note", oKey, -1, "", "", "" }, { "velocity", oVel, -1, "", "", "" },
            { "seededrand", oRand, 1, "", "", "" }, { "tension", oCurve, 2, "", "", "" }, { "warp", oWrap, 1, "", "", "" },
            { "power", oPow, 2, "", "", "" }, { "trunc", oInt, 1, "", "", "" }, { "logn", oLog, 2, "", "", "" }, { "fmod", oMod, 2, "", "", "" },
            { "arcsin", oAsin, 1, "", "", "" }, { "arccos", oAcos, 1, "", "", "" }, { "arctan", oAtan, 1, "", "", "" }, { "arctan2", oAtan2, 2, "", "", "" },
            { "arcsinh", oAsinh, 1, "", "", "" }, { "arccosh", oAcosh, 1, "", "", "" }, { "arctanh", oAtanh, 1, "", "", "" },
            { "degtorad", oRad, 1, "", "", "" }, { "radtodeg", oDeg, 1, "", "", "" }, { "lerp", oMix, 3, "", "", "" }, { "limit", oClamp, 3, "", "", "" },
            { "ife", oEqual, 2, "", "", "" }, { "ifl", oLess, 2, "", "", "" }, { "ifg", oMore, 2, "", "", "" }, { "ifle", oLessEq, 2, "", "", "" }, { "ifge", oMoreEq, 2, "", "", "" },
            { "sum", oAdd, 2, "", "", "" }, { "neg", oNeg, 1, "", "", "" }, { "interval", oInside, 3, "", "", "" }, { "inter", oInside, 3, "", "", "" },
        };
        return t;
    }

    //==========================================================================
    // 0..1, the same for the same number (its 64 bits stirred: splitmix64)
    inline double seeded (double n) noexcept
    {
        if (n == 0.0) n = 0.0;      // (-0 and 0 are one number)
        juce::uint64 b = 0;
        std::memcpy (&b, &n, 8);
        b += 0x9E3779B97F4A7C15ull;
        b = (b ^ (b >> 30)) * 0xBF58476D1CE4E5B9ull;
        b = (b ^ (b >> 27)) * 0x94D049BB133111EBull;
        b ^= b >> 31;
        return (double) (b >> 11) * (1.0 / 9007199254740992.0);
    }

    class Program
    {
    public:
        // nullptr and what is wrong (and where, a character's place) when it cannot be read
        static std::shared_ptr<const Program> compile (const juce::String& text, juce::String& error, int& errorAt,
                                                       const Vocabulary* vocabulary = nullptr);

        // `phase` (7.6.2): a line "phase = ..." of the formula, left alone without one
        double run (const Inputs& in, Memory& m, double* phase = nullptr) const noexcept
        {
            double s[kStack], names[kNames] {};
            int n = 0;
            for (size_t pc = 0; pc < code.size(); ++pc)
            {
                const auto& c = code[pc];
                const auto pop = [&]() -> double { return s[--n]; };
                switch (c.op)
                {
                    case oNumber: s[n++] = c.value; break;
                    case oX: s[n++] = in.x; break;
                    case oY: s[n++] = in.y; break;
                    case oZ: s[n++] = in.z; break;
                    case oW: s[n++] = in.w; break;
                    case oTime: s[n++] = in.time; break;
                    case oNote: s[n++] = in.note; break;
                    case oBeat: s[n++] = in.beat; break;
                    case oBpm: s[n++] = in.bpm; break;
                    case oKey: s[n++] = in.key; break;
                    case oVel: s[n++] = in.velocity; break;
                    case oGate: s[n++] = in.gate; break;
                    case oWheel: s[n++] = in.wheel; break;
                    case oBend: s[n++] = in.bend; break;
                    case oPress: s[n++] = in.pressure; break;
                    case oLast: s[n++] = m.last; break;
                    case oRandom: m.seed = m.seed * 1664525u + 1013904223u; s[n++] = (double) m.seed * (1.0 / 4294967296.0); break;
                    case oName: s[n++] = names[c.arg]; break;
                    case oStore: names[c.arg] = pop(); break;

                    case oNeg: s[n - 1] = -s[n - 1]; break;
                    case oNot: s[n - 1] = truth (s[n - 1]) ? 0.0 : 1.0; break;
                    case oFactorial: s[n - 1] = factorial (s[n - 1]); break;
                    case oAdd: { const double b = pop(); s[n - 1] += b; break; }
                    case oSub: { const double b = pop(); s[n - 1] -= b; break; }
                    case oMul: { const double b = pop(); s[n - 1] *= b; break; }
                    case oDiv: { const double b = pop(); s[n - 1] = b != 0.0 ? s[n - 1] / b : 0.0; break; }
                    case oMod: { const double b = pop(); s[n - 1] = b != 0.0 ? s[n - 1] - b * std::floor (s[n - 1] / b) : 0.0; break; }
                    case oIntDiv: { const double b = pop(); s[n - 1] = b != 0.0 ? std::floor (s[n - 1] / b) : 0.0; break; }
                    case oPow: { const double b = pop(); s[n - 1] = std::pow (s[n - 1], b); break; }
                    case oLess: { const double b = pop(); s[n - 1] = s[n - 1] < b ? 1.0 : 0.0; break; }
                    case oLessEq: { const double b = pop(); s[n - 1] = s[n - 1] <= b + kSame ? 1.0 : 0.0; break; }
                    case oMore: { const double b = pop(); s[n - 1] = s[n - 1] > b ? 1.0 : 0.0; break; }
                    case oMoreEq: { const double b = pop(); s[n - 1] = s[n - 1] >= b - kSame ? 1.0 : 0.0; break; }
                    case oEqual: { const double b = pop(); s[n - 1] = std::abs (s[n - 1] - b) <= kSame ? 1.0 : 0.0; break; }
                    case oUnequal: { const double b = pop(); s[n - 1] = std::abs (s[n - 1] - b) <= kSame ? 0.0 : 1.0; break; }
                    case oAnd: { const double b = pop(); s[n - 1] = truth (s[n - 1]) && truth (b) ? 1.0 : 0.0; break; }
                    case oOr: { const double b = pop(); s[n - 1] = truth (s[n - 1]) || truth (b) ? 1.0 : 0.0; break; }
                    case oXor: { const double b = pop(); s[n - 1] = truth (s[n - 1]) != truth (b) ? 1.0 : 0.0; break; }
                    case oBitAnd: { const double b = pop(); s[n - 1] = (double) (whole (s[n - 1]) & whole (b)); break; }
                    case oBitOr: { const double b = pop(); s[n - 1] = (double) (whole (s[n - 1]) | whole (b)); break; }
                    case oShl: { const double b = pop(); s[n - 1] = (double) (juce::int64) ((juce::uint64) whole (s[n - 1]) << (whole (b) & 31)); break; }
                    case oShr: { const double b = pop(); s[n - 1] = (double) (whole (s[n - 1]) >> (whole (b) & 31)); break; }
                    case oIf: { const double b = pop(), a = pop(); s[n - 1] = truth (s[n - 1]) ? a : b; break; }

                    case oAbs: s[n - 1] = std::abs (s[n - 1]); break;
                    case oSign: s[n - 1] = s[n - 1] > 0.0 ? 1.0 : s[n - 1] < 0.0 ? -1.0 : 0.0; break;
                    case oFloor: s[n - 1] = std::floor (s[n - 1]); break;
                    case oCeil: s[n - 1] = std::ceil (s[n - 1]); break;
                    case oRound: s[n - 1] = std::floor (s[n - 1] + 0.5); break;
                    case oInt: s[n - 1] = std::trunc (s[n - 1]); break;
                    case oFrac: s[n - 1] -= std::trunc (s[n - 1]); break;
                    case oSqrt: s[n - 1] = std::sqrt (std::max (0.0, s[n - 1])); break;
                    case oSqr: s[n - 1] *= s[n - 1]; break;
                    case oExp: s[n - 1] = std::exp (std::min (s[n - 1], 60.0)); break;
                    case oLn: s[n - 1] = std::log (std::max (s[n - 1], 1.0e-30)); break;
                    case oLog2: s[n - 1] = std::log2 (std::max (s[n - 1], 1.0e-30)); break;
                    case oLog10: s[n - 1] = std::log10 (std::max (s[n - 1], 1.0e-30)); break;
                    case oLog: { const double v = pop(), base = std::log (std::max (s[n - 1], 1.0e-30)); s[n - 1] = base != 0.0 ? std::log (std::max (v, 1.0e-30)) / base : 0.0; break; }
                    case oSin: s[n - 1] = std::sin (s[n - 1]); break;
                    case oCos: s[n - 1] = std::cos (s[n - 1]); break;
                    case oTan: s[n - 1] = std::tan (s[n - 1]); break;
                    case oAsin: s[n - 1] = std::asin (juce::jlimit (-1.0, 1.0, s[n - 1])); break;
                    case oAcos: s[n - 1] = std::acos (juce::jlimit (-1.0, 1.0, s[n - 1])); break;
                    case oAtan: s[n - 1] = std::atan (s[n - 1]); break;
                    case oAtan2: { const double b = pop(); s[n - 1] = std::atan2 (s[n - 1], b); break; }
                    case oSinh: s[n - 1] = std::sinh (juce::jlimit (-60.0, 60.0, s[n - 1])); break;
                    case oCosh: s[n - 1] = std::cosh (juce::jlimit (-60.0, 60.0, s[n - 1])); break;
                    case oTanh: s[n - 1] = std::tanh (s[n - 1]); break;
                    case oAsinh: s[n - 1] = std::asinh (s[n - 1]); break;
                    case oAcosh: s[n - 1] = std::acosh (std::max (1.0, s[n - 1])); break;
                    case oAtanh: s[n - 1] = std::atanh (juce::jlimit (-0.999999999, 0.999999999, s[n - 1])); break;
                    case oCot: s[n - 1] = inverse (std::tan (s[n - 1])); break;
                    case oSec: s[n - 1] = inverse (std::cos (s[n - 1])); break;
                    case oCsc: s[n - 1] = inverse (std::sin (s[n - 1])); break;
                    case oRad: s[n - 1] *= kPi / 180.0; break;
                    case oDeg: s[n - 1] *= 180.0 / kPi; break;
                    case oMin: { const double b = pop(); s[n - 1] = std::min (s[n - 1], b); break; }
                    case oMax: { const double b = pop(); s[n - 1] = std::max (s[n - 1], b); break; }
                    case oClamp: { const double hi = pop(), lo = pop(); s[n - 1] = std::max (lo, std::min (hi, s[n - 1])); break; }
                    case oMix: { const double t = pop(), b = pop(); s[n - 1] += (b - s[n - 1]) * t; break; }
                    case oMap: { const double hi = pop(), lo = pop(); s[n - 1] = lo + (hi - lo) * s[n - 1]; break; }
                    case oRange: { const double nh = pop(), nl = pop(), hi = pop(), lo = pop(); s[n - 1] = hi != lo ? nl + (nh - nl) * (s[n - 1] - lo) / (hi - lo) : nl; break; }
                    case oFold: { double v = s[n - 1]; v -= 2.0 * std::floor (v * 0.5); s[n - 1] = v > 1.0 ? 2.0 - v : v; break; }
                    case oWrap: s[n - 1] -= std::floor (s[n - 1]); break;
                    case oCurve: { const double k = pop(); s[n - 1] = bent (s[n - 1], k); break; }
                    case oSteps: { const double k = std::max (2.0, std::floor (pop() + 0.5)); s[n - 1] = std::min (k - 1.0, std::floor (juce::jlimit (0.0, 1.0, s[n - 1]) * k)) / (k - 1.0); break; }
                    case oInside: { const double hi = pop(), lo = pop(); s[n - 1] = s[n - 1] >= std::min (lo, hi) - kSame && s[n - 1] <= std::max (lo, hi) + kSame ? 1.0 : 0.0; break; }

                    case oRand: s[n - 1] = seeded (s[n - 1]); break;
                    case oNoise: { const double p = s[n - 1], f = std::floor (p), t = p - f, a = seeded (f), b = seeded (f + 1.0); s[n - 1] = a + (b - a) * t * t * (3.0 - 2.0 * t); break; }
                    case oSine: s[n - 1] = 0.5 + 0.5 * std::sin (2.0 * kPi * s[n - 1]); break;
                    case oSaw: s[n - 1] -= std::floor (s[n - 1]); break;
                    case oTri: { const double p = s[n - 1] - std::floor (s[n - 1]); s[n - 1] = p < 0.5 ? 2.0 * p : 2.0 - 2.0 * p; break; }
                    case oSquare: s[n - 1] = s[n - 1] - std::floor (s[n - 1]) < 0.5 ? 1.0 : 0.0; break;
                    case oPulse: { const double width = pop(); s[n - 1] = s[n - 1] - std::floor (s[n - 1]) < width ? 1.0 : 0.0; break; }
                    case oDb: s[n - 1] = std::pow (10.0, std::min (s[n - 1], 60.0) / 20.0); break;
                    case oHz: s[n - 1] = 440.0 * std::exp2 ((juce::jlimit (-60.0, 200.0, s[n - 1]) - 69.0) / 12.0); break;
                    case oEuclid:
                    {
                        const double length = std::max (1.0, std::floor (pop() + 0.5)), hits = juce::jlimit (0.0, length, std::floor (pop() + 0.5));
                        double at = std::floor (s[n - 1]); at -= length * std::floor (at / length);
                        s[n - 1] = std::floor (at * hits / length) != std::floor ((at - 1.0) * hits / length) && hits > 0.0 ? 1.0 : 0.0;
                        break;
                    }

                    case oSmooth:
                    {
                        const double seconds = pop();
                        auto& k = m.slots[c.arg];
                        if (! k.used) { k.used = true; k.a = s[n - 1]; }
                        k.a += (s[n - 1] - k.a) * (seconds > 1.0e-6 ? 1.0 - std::exp (-in.seconds / seconds) : 1.0);
                        if (! std::isfinite (k.a)) k = {};
                        s[n - 1] = k.a;
                        break;
                    }
                    case oHold:
                    {
                        const double t = pop();
                        auto& k = m.slots[c.arg];
                        if (! k.used || (t > 0.5 && k.b <= 0.5)) k.a = s[n - 1];
                        k.used = true; k.b = t;
                        s[n - 1] = k.a;
                        break;
                    }
                    case oCount: case oToggle:
                    {
                        auto& k = m.slots[c.arg];
                        if (s[n - 1] > 0.5 && k.b <= 0.5) k.a = c.op == oToggle ? 1.0 - k.a : k.a + 1.0;
                        k.b = s[n - 1];
                        s[n - 1] = k.a;
                        break;
                    }
                    case oDelta:
                    {
                        auto& k = m.slots[c.arg];
                        const double v = s[n - 1];
                        s[n - 1] = k.used ? v - k.a : 0.0;
                        k.used = true; k.a = v;
                        break;
                    }
                    case oEnv:
                    {
                        const double decay = pop(), attack = pop();
                        auto& k = m.slots[c.arg];
                        if (s[n - 1] > 0.5 && k.b <= 0.5) k.used = true;        // (used: on its way up)
                        k.b = s[n - 1];
                        if (k.used) { k.a += attack > 1.0e-6 ? in.seconds / attack : 1.0; if (k.a >= 1.0) { k.a = 1.0; k.used = false; } }
                        else k.a = std::max (0.0, k.a - (decay > 1.0e-6 ? in.seconds / decay : 1.0));
                        s[n - 1] = k.a;
                        break;
                    }
                    case oTable: { const double y = pop(); s[n - 1] = in.table != nullptr ? in.table (in.source, s[n - 1], y) : 0.0; break; }
                    case oBin: s[n - 1] = in.bin != nullptr ? in.bin (in.source, s[n - 1]) : 0.0; break;
                    case oOwn: s[n++] = in.own != nullptr ? in.own[c.arg] : 0.0; break;
                    default: break;
                }
            }
            if (phase != nullptr && phaseName >= 0 && std::isfinite (names[phaseName])) *phase = names[phaseName];
            const double r = n > 0 ? s[n - 1] : 0.0;
            m.last = std::isfinite (r) ? juce::jlimit (-1.0e6, 1.0e6, r) : 0.0;
            return m.last;
        }

        // (7.6.2) whether it uses a thing at all (arg -1: whichever)
        bool uses (int op, int arg = -1) const noexcept
        {
            for (const auto& c : code) if (c.op == op && (arg < 0 || c.arg == arg)) return true;
            return false;
        }

    private:
        static constexpr double kSame = 1.0e-9;
        struct Code { int op { 0 }, arg { 0 }; double value { 0.0 }; };
        std::vector<Code> code;
        int phaseName { -1 };
        friend struct Reader;

        static bool truth (double v) noexcept { return std::abs (v) >= 0.5; }
        static juce::int64 whole (double v) noexcept { return std::isfinite (v) ? (juce::int64) std::floor (juce::jlimit (-9.0e15, 9.0e15, v) + 0.5) : 0; }
        static double inverse (double v) noexcept { return std::abs (v) > 1.0e-12 ? 1.0 / v : 0.0; }
        static double factorial (double v) noexcept
        {
            const int k = (int) juce::jlimit (0.0, 170.0, std::floor (v + 0.5));
            double r = 1.0;
            for (int i = 2; i <= k; ++i) r *= i;
            return r;
        }
        static double bent (double v, double k) noexcept
        {
            if (std::abs (k) < 1.0e-6) return v;
            const double u = std::abs (k), g = std::log (u + 1.0);
            return k < 0.0 ? (std::exp (std::min (60.0, v * g)) - 1.0) / u : (u - (std::exp (std::min (60.0, (1.0 - v) * g)) - 1.0)) / u;
        }
    };

    //==========================================================================
    struct Reader
    {
        juce::String text;
        std::vector<juce::juce_wchar> c;
        size_t at { 0 };
        juce::String error;
        int errorAt { 0 };
        std::vector<Program::Code>& code;
        juce::StringArray names;
        int memories { 0 }, depth { 0 }, deepest { 0 }, nesting { 0 };
        const Vocabulary* vocabulary { nullptr };

        // (7.6.2) what belongs to a patch that plays, not to a picture with words of its own
        static bool ofThePatch (const Entry& e) { return e.op >= oX && e.op <= oLast; }
        bool means (const juce::String& w) const
        {
            if (vocabulary != nullptr)
                for (const auto& x : vocabulary->words) if (w == x.name) return true;
            for (const auto& x : language()) if (w == x.name && (vocabulary == nullptr || ! ofThePatch (x))) return true;
            return false;
        }

        Reader (const juce::String& t, std::vector<Program::Code>& out, const Vocabulary* v = nullptr) : text (t), code (out), vocabulary (v)
        {
            for (auto p = text.getCharPointer(); ! p.isEmpty();) c.push_back (p.getAndAdvance());
            c.push_back (0);
        }

        bool fail (const juce::String& why) { if (error.isEmpty()) { error = why; errorAt = (int) std::min (at, c.size() - 1); } return false; }

        void put (int op, int effect, int arg = 0, double value = 0.0)
        {
            code.push_back ({ op, arg, value });
            depth += effect;
            deepest = std::max (deepest, depth);
        }

        // spaces and comments; a line's end counts only between lines
        void skip (bool lines)
        {
            for (;;)
            {
                if (c[at] == '/' && c[at + 1] == '/') { while (c[at] != 0 && c[at] != '\n' && c[at] != '\r') ++at; continue; }
                if (c[at] == ' ' || c[at] == '\t' || c[at] == 0xa0 || (lines && (c[at] == '\n' || c[at] == '\r' || c[at] == ';'))) { ++at; continue; }
                return;
            }
        }
        // inside brackets a formula may go over several lines
        void gap() { skip (nesting > 0); }

        static bool letter (juce::juce_wchar x) { return (x >= 'a' && x <= 'z') || (x >= 'A' && x <= 'Z') || x == '_'; }
        static bool digit (juce::juce_wchar x) { return x >= '0' && x <= '9'; }

        juce::String word() const
        {
            juce::String w;
            for (size_t i = at; letter (c[i]) || (i > at && digit (c[i])); ++i) w << c[i];
            return w.toLowerCase();
        }
        bool takeWord (const char* w)
        {
            gap();
            if (word() != w) return false;
            at += std::strlen (w);
            return true;
        }
        bool take (const char* sign)
        {
            gap();
            const size_t n = std::strlen (sign);
            for (size_t i = 0; i < n; ++i) if (c[at + i] != (juce::juce_wchar) sign[i]) return false;
            at += n;
            return true;
        }

        struct Level { Reader& r; bool ok; explicit Level (Reader& x) : r (x), ok (++x.levels < 200) {} ~Level() { --r.levels; } };
        int levels { 0 };

        bool choice()          // test ? a : b
        {
            const Level l (*this);
            if (! l.ok) return fail ("too many brackets");
            if (! either()) return false;
            if (! take ("?")) return true;
            if (! choice()) return false;
            if (! take (":")) return fail ("a ':' is missing after '?'");
            if (! choice()) return false;
            put (oIf, -2);
            return true;
        }
        bool either()
        {
            if (! both()) return false;
            for (;;)
            {
                int op;
                if (take ("||") || takeWord ("or")) op = oOr;
                else if (takeWord ("xor")) op = oXor;
                else return true;
                if (! both()) return false;
                put (op, -1);
            }
        }
        bool both()
        {
            if (! opposite()) return false;
            while (take ("&&") || takeWord ("and")) { if (! opposite()) return false; put (oAnd, -1); }
            return true;
        }
        bool opposite()
        {
            if (takeWord ("not")) { const Level l (*this); if (! l.ok) return fail ("too many signs"); if (! opposite()) return false; put (oNot, 0); return true; }
            return compare();
        }
        bool compare()
        {
            if (! bits()) return false;
            for (;;)
            {
                int op;
                if (take ("<=")) op = oLessEq;
                else if (take (">=")) op = oMoreEq;
                else if (take ("<>") || take ("!=")) op = oUnequal;
                else if (take ("==") || take ("=")) op = oEqual;
                else if (take ("<")) op = oLess;
                else if (take (">")) op = oMore;
                else return true;
                if (! bits()) return false;
                put (op, -1);
            }
        }
        bool bits()
        {
            if (! sums()) return false;
            for (;;)
            {
                int op;
                gap();
                if (c[at] == '&' && c[at + 1] != '&') { ++at; op = oBitAnd; }
                else if (c[at] == '|' && c[at + 1] != '|') { ++at; op = oBitOr; }
                else if (takeWord ("shl")) op = oShl;
                else if (takeWord ("shr")) op = oShr;
                else return true;
                if (! sums()) return false;
                put (op, -1);
            }
        }
        bool sums()
        {
            if (! products()) return false;
            for (;;)
            {
                int op;
                if (take ("+")) op = oAdd;
                else if (take ("-")) op = oSub;
                else return true;
                if (! products()) return false;
                put (op, -1);
            }
        }
        bool products()
        {
            if (! signedValue()) return false;
            for (;;)
            {
                int op;
                if (take ("*")) op = oMul;
                else if (take ("/")) op = oDiv;
                else if (take ("%")) op = oMod;
                else if (takeWord ("mod")) op = oMod;
                else if (takeWord ("div")) op = oIntDiv;
                else return true;
                if (! signedValue()) return false;
                put (op, -1);
            }
        }
        bool signedValue()
        {
            const Level l (*this);
            if (! l.ok) return fail ("too many signs");
            if (take ("-")) { if (! signedValue()) return false; put (oNeg, 0); return true; }
            if (take ("+")) return signedValue();
            return power();
        }
        bool power()
        {
            if (! value()) return false;
            for (;;) { gap(); if (c[at] == '!' && c[at + 1] != '=') { ++at; put (oFactorial, 0); } else break; }
            if (! take ("^")) return true;
            if (! signedValue()) return false;       // (2 ^ -1, and 2 ^ 3 ^ 2 from the right)
            put (oPow, -1);
            return true;
        }
        bool value()
        {
            gap();
            const auto ch = c[at];
            if (ch == 0 || ch == '\n' || ch == '\r' || ch == ';') return fail ("something is missing here");
            if (digit (ch) || (ch == '.' && digit (c[at + 1])))
            {
                juce::String n;
                while (digit (c[at]) || c[at] == '.') n << c[at++];
                if ((c[at] == 'e' || c[at] == 'E') && (digit (c[at + 1]) || ((c[at + 1] == '-' || c[at + 1] == '+') && digit (c[at + 2]))))
                {
                    n << c[at++];
                    n << c[at++];
                    while (digit (c[at])) n << c[at++];
                }
                if (n.indexOfChar ('.') != n.lastIndexOfChar ('.')) return fail ("a number with two points");
                put (oNumber, 1, 0, n.getDoubleValue());
                return true;
            }
            if (ch == '(')
            {
                ++at; ++nesting;
                const bool ok = choice() && (take (")") || fail ("a ')' is missing"));
                --nesting;
                return ok;
            }
            const auto w = word();
            if (w.isEmpty()) return fail ("'" + juce::String::charToString (ch) + "' does not belong here");
            const size_t from = at;
            at += (size_t) w.length();
            if (const int i = names.indexOf (w); i >= 0) { put (oName, 1, i); return true; }
            if (w == "pi") { put (oNumber, 1, 0, kPi); return true; }
            if (w == "e") { put (oNumber, 1, 0, std::exp (1.0)); return true; }

            const Entry* found = nullptr;
            if (vocabulary != nullptr)
                for (size_t i = 0; i < vocabulary->words.size() && found == nullptr; ++i)
                    if (w == vocabulary->words[i].name)
                    {
                        found = &vocabulary->words[i];
                        if (found->args < 0) { put (oOwn, 1, (int) i); return true; }
                    }
            bool elsewhere = false;
            for (const auto* list : { &language(), &aliases() })
                for (const auto& x : *list)
                    if (found == nullptr && w == x.name) { if (vocabulary != nullptr && ofThePatch (x)) elsewhere = true; else found = &x; }
            if (found == nullptr) { at = from; return fail ("'" + w + (elsewhere ? "' means nothing in a table" : "' is not known")); }
            const bool bracket = [this] { const size_t was = at; const bool yes = take ("("); at = was; return yes; }();
            // rand without a number (or with empty brackets) is a new one every time
            if (found->args < 0 || (found->op == oRand && ! bracket))
            {
                if (found->args < 0 && bracket) { const size_t was = at; take ("("); ++nesting; const bool empty = take (")"); --nesting; if (! empty) at = was; }
                put (found->args < 0 ? found->op : oRandom, 1);
                return true;
            }
            if (! take ("(")) return fail (w + " needs brackets: " + (*found->use != 0 ? found->use : w + " (...)"));
            ++nesting;
            if (found->op == oRand && take (")")) { --nesting; put (oRandom, 1); return true; }
            for (int k = 0; k < found->args; ++k)
            {
                if (k > 0 && ! take (",")) return fail (w + " takes " + juce::String (found->args) + " values" + (*found->use != 0 ? ": " + juce::String (found->use) : juce::String()));
                if (! choice()) return false;
            }
            if (found->op == oWrap && w == "warp") { if (take (",")) { if (! choice()) return false; put (oAdd, -1); } }
            const bool closed = take (")");
            --nesting;
            if (! closed) return fail (take (",") ? w + " takes " + juce::String (found->args) + (found->args == 1 ? " value" : " values") : juce::String ("a ')' is missing"));
            if (found->op >= oSmooth && found->op <= oEnv)
            {
                if (memories >= kMemories) return fail ("too many of smooth, hold, count, toggle, delta and env (" + juce::String (kMemories) + " at most)");
                put (found->op, 1 - found->args, memories++);
            }
            else put (found->op, 1 - found->args);
            return true;
        }

        bool read()
        {
            bool result = false;
            for (;;)
            {
                skip (true);
                if (c[at] == 0) break;
                if (result) { code.push_back ({ oStore, kNames - 1, 0.0 }); --depth; result = false; }      // (an earlier line's value: not used)
                // name = ...
                const auto w = word();
                const size_t from = at;
                int store = -1;
                if (w.isNotEmpty())
                {
                    at += (size_t) w.length();
                    skip (false);
                    if (c[at] == '=' && c[at + 1] != '=')
                    {
                        ++at;
                        const bool taken = w == "pi" || w == "e" || means (w);
                        if (vocabulary != nullptr && ! taken && vocabulary->results.contains (w)) {}     // (z = ...: the result itself)
                        else if (taken)
                        {
                            // on the last line it is a test (x = 1); above others it was meant as a name
                            size_t e = at;
                            while (c[e] != 0 && c[e] != '\n' && c[e] != '\r' && c[e] != ';') ++e;
                            while (c[e] == '\n' || c[e] == '\r' || c[e] == ';' || c[e] == ' ' || c[e] == '\t') ++e;
                            at = from;
                            if (c[e] != 0) return fail ("'" + w + "' already means something: choose another name");
                        }
                        else store = names.indexOf (w);
                        if (! taken && store < 0 && (vocabulary == nullptr || ! vocabulary->results.contains (w)))
                        {
                            if (names.size() >= kNames - 1) return fail ("too many names");
                            store = kNames;       // (known only after its own line)
                        }
                    }
                    else at = from;
                }
                if (! choice()) return false;
                skip (false);
                if (c[at] != 0 && c[at] != '\n' && c[at] != '\r' && c[at] != ';')
                    return fail (c[at] == ')' ? juce::String ("a ')' too many") : "'" + juce::String::charToString (c[at]) + "' does not belong here");
                if (store >= 0)
                {
                    if (store == kNames) { names.add (w); store = names.size() - 1; }
                    put (oStore, -1, store);
                }
                else result = true;
            }
            if (! result) return fail (code.empty() ? "write a formula" : "the last line is the result: it needs no name");
            if (deepest > kStack - 2) return fail ("too long: split it into lines with names");
            return true;
        }
    };

    inline std::shared_ptr<const Program> Program::compile (const juce::String& text, juce::String& error, int& errorAt, const Vocabulary* vocabulary)
    {
        auto p = std::make_shared<Program>();
        Reader r (text, p->code, vocabulary);
        if (r.read()) { error.clear(); p->phaseName = vocabulary != nullptr ? r.names.indexOf ("phase") : -1; return p; }
        error = r.error;
        errorAt = r.errorAt;
        return nullptr;
    }

    //==========================================================================
    // (7.6.2) An entry of the Functions list put into a formula. With something
    // selected a function goes around it: sin (selected); at the caret it comes with
    // values that play at once - clamp (x, 0, 1) - and, where it follows or comes before
    // another value, with a * between them. Afterwards its first value is selected: typing
    // replaces it, and the next function chosen goes around it.
    struct Insertion
    {
        int from { 0 }, to { 0 };               // what is replaced in the text
        juce::String text;                      // ... by this
        int selectFrom { 0 }, selectTo { 0 };   // and what is selected then
    };
    // what a card's formulas mostly run on: a value, a second one, something that counts
    // through time (or the wave), something that steps, a trigger
    struct Usual { juce::String value { "x" }, other { "y" }, runs { "beat" }, steps { "floor (beat)" }, trigger { "gate" }, key { "key" }; };

    inline Insertion insertion (const juce::String& formula, int from, int to, const Entry& e, const Usual& usual = {})
    {
        const int length = formula.length();
        from = juce::jlimit (0, length, from);
        to = juce::jlimit (from, length, to);
        // (spaces at the ends of a selection stay outside it)
        while (to > from && juce::CharacterFunctions::isWhitespace (formula[to - 1])) --to;
        while (from < to && juce::CharacterFunctions::isWhitespace (formula[from])) ++from;
        // (at the start of a line that gives something a name: behind its =)
        if (from == to)
        {
            int line = from;
            while (line > 0 && formula[line - 1] != '\n') --line;
            int k = line;
            while (formula[k] == ' ' || formula[k] == '\t') ++k;
            const int word = k;
            while (Reader::letter (formula[k]) || (k > word && Reader::digit (formula[k]))) ++k;
            if (k > word && juce::String (e.name) != "=")
            {
                while (formula[k] == ' ' || formula[k] == '\t') ++k;
                if (formula[k] == '=' && formula[k + 1] != '=' && from <= k)
                {
                    ++k;
                    while (formula[k] == ' ' || formula[k] == '\t') ++k;
                    from = to = k;
                }
            }
        }
        const auto selected = formula.substring (from, to);

        // does a value end right before, does one start right after?
        static const juce::StringArray between { "and", "or", "xor", "not", "mod", "div", "shl", "shr" };
        const auto inWord = [] (juce::juce_wchar c) { return Reader::letter (c) || Reader::digit (c); };
        int b = from;
        while (b > 0 && (formula[b - 1] == ' ' || formula[b - 1] == '\t')) --b;
        bool before = false;
        if (b > 0)
        {
            const auto c = formula[b - 1];
            before = c == ')' || c == '.' || c == '!' || inWord (c);
            if (inWord (c))
            {
                int k = b;
                while (k > 0 && inWord (formula[k - 1])) --k;
                before = ! between.contains (formula.substring (k, b).toLowerCase());
                // (the caret inside or right behind a word at a bracket: sin|(x) - not ours to split)
                if (b == from && from < length && inWord (formula[from])) while (from < length && inWord (formula[from])) { ++from; ++to; }
            }
        }
        int a = to;
        while (a < length && (formula[a] == ' ' || formula[a] == '\t')) ++a;
        bool after = false;
        if (a < length)
        {
            const auto c = formula[a];
            after = c == '(' || c == '.' || inWord (c);
            if (inWord (c))
            {
                int k = a;
                while (k < length && inWord (formula[k])) ++k;
                after = ! between.contains (formula.substring (a, k).toLowerCase());
            }
        }
        if (selected.isNotEmpty()) before = after = false;      // (what was there fitted in already)

        Insertion r;
        r.from = from; r.to = to;
        juce::String lead = before ? " * " : "", tail = after ? " * " : "";
        if (before && b < from) lead = "* ";
        if (! before && from > 0 && selected.isEmpty() && ! juce::String (" \t\n(,").containsChar (formula[from - 1])) lead = " ";
        if (after && a > to) tail = " *";

        const juce::String name (e.name);
        const auto finish = [&] (const juce::String& body, int selectAt, int selectLength)
        {
            r.text = lead + body + tail;
            r.selectFrom = r.from + lead.length() + selectAt;
            r.selectTo = r.selectFrom + selectLength;
            return r;
        };

        if (juce::String (e.group) == "Signs")
        {
            if (name == "pi") return finish (selected.isNotEmpty() ? selected + " * pi" : "pi", selected.isNotEmpty() ? selected.length() + 3 : 0, 2);
            if (name == "=")    // a line of its own, above this one
            {
                int line = from;
                while (line > 0 && formula[line - 1] != '\n') --line;
                r.from = r.to = line;
                r.text = "name = " + usual.value + "\n" + (formula.trim().isEmpty() ? "name" : "");
                r.selectFrom = line; r.selectTo = line + 4;
                return r;
            }
            // between what is selected (or comes before) and a second value
            const bool left = selected.isNotEmpty() || before;
            const auto first = selected.isNotEmpty() ? selected : before ? juce::String() : lead == " " ? " " + usual.value : usual.value;
            const juce::String space = before && b < from ? "" : left && selected.isEmpty() ? " " : "";
            lead = {};
            const bool value = ! after || selected.isNotEmpty();
            tail = value ? "" : " ";
            if (value == false && a > to) tail = {};
            if (name == "!") { const auto body = first + space + (first.isNotEmpty() ? " !" : "!"); tail = after ? " *" : ""; return finish (body, body.length(), 0); }
            if (name == "?") { const auto body = first + space + (first.isNotEmpty() ? " " : "") + "> 0.5 ? 1 : 0"; tail = after ? " * " : ""; return finish (body, body.length() - 5, 1); }
            const auto sign = first + space + (first.isNotEmpty() ? " " : "") + name + (value || a == to ? " " : "");
            if (! value) tail = {};
            const auto second = value ? (name == "^" ? juce::String ("2") : name == "+" || name == "%" || name == "&" ? (name == "+" ? usual.other : juce::String ("1")) : juce::String ("0.5")) : juce::String();
            return finish (sign + second, sign.length(), second.length());
        }

        if (e.args < 0) return finish (name, 0, name.length());       // (a value: chosen over a selection it takes its place)

        // a function: what stands in its brackets, by what the list calls it
        juce::StringArray given;
        given.addTokens (juce::String (e.use).fromFirstOccurrenceOf ("(", false, false).upToLastOccurrenceOf (")", false, false), ",", "");
        given.trim();
        const juce::String group (e.group);
        const auto standing = [&] (const juce::String& what, int place) -> juce::String
        {
            if (place == 0 && selected.isNotEmpty()) return selected;
            if (e.op == oTable) return what;      // (x and y are what they are)
            if (what == "p") return usual.runs;
            if (what == "n") return group == "Random" ? usual.steps : juce::String ("4");
            if (what == "step") return usual.steps;
            if (what == "trigger") return usual.trigger;
            if (what == "test") return usual.value + " > 0.5";
            if (what == "key") return usual.key;
            if (what == "b" || what == "y") return place == 0 ? usual.value : usual.other;
            if (what == "low" || what == "newlow") return "0";
            if (what == "high" || what == "newhigh") return "1";
            if (what == "width" || what == "amount" || what == "bend") return "0.5";
            if (what == "seconds") return "0.1";
            if (what == "attack") return "0.01";
            if (what == "decay") return "0.3";
            if (what == "hits") return "5";
            if (what == "length") return "16";
            if (what == "base") return "2";
            return usual.value;
        };
        juce::String body = name + " (";
        int firstLength = 0;
        for (int i = 0; i < given.size(); ++i)
        {
            const auto v = standing (given[i], i);
            if (i == 0) firstLength = v.length();
            body << (i > 0 ? ", " : "") << v;
        }
        body << ")";
        return finish (body, name.length() + 2, firstLength);
    }
}
