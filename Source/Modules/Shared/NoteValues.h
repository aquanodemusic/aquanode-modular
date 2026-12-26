#pragma once
// (7.5.3) Tempo-synced note values for the delays (Delay, Stereo Delay): every multiple of a 32nd
// (1/32 .. 128/32) and every multiple of a 32nd triplet (1/48 .. 192/48), up to 4/1 - so straight,
// dotted (3/16 = a dotted eighth, 3/8, 3/4 ...) and triplet values (1/12, 1/6, 1/3, 2/3 ...) are all
// there, 256 of them, in order of length. Each is shown as its smallest fraction (16/32 -> 1/2,
// 128/32 -> 4/1). Patches save a choice by its name, so the old list's 1/16, 1/8, 1/4, 1/2 and 1/1
// open exactly as they were saved.
//
// A value can be typed on the knob as a fraction ("6/32", "3/16"), or as a note with a dot or a T
// ("1/8." or "1/8d" dotted, "1/8t" triplet); the nearest value is taken.
#include "../Core/ModuleCore.h"
#include <numeric>
#include <vector>

namespace aquanode::notevalues
{
    struct List
    {
        juce::StringArray names;          // "1/48" .. "4/1"
        std::vector<int> ninetySixths;    // each one's length in 96ths of a whole note (2 .. 384)
    };

    inline const List& list()
    {
        static const List l = []
        {
            List out;
            for (int k = 1; k <= 384; ++k)
            {
                if (k % 2 != 0 && k % 3 != 0)
                    continue;   // neither a 32nd triplet (2/96) nor a 32nd (3/96) multiple
                const int g = std::gcd (k, 96);
                out.names.add (juce::String (k / g) + "/" + juce::String (96 / g));
                out.ninetySixths.push_back (k);
            }
            return out;
        }();
        return l;
    }

    inline int size() { return list().names.size(); }

    // the value's length in quarter notes (beats)
    inline double beatsOf (int index)
    {
        const auto& l = list();
        index = juce::jlimit (0, (int) l.ninetySixths.size() - 1, index);
        return (double) l.ninetySixths[(size_t) index] / 24.0;
    }

    inline int indexOf (const juce::String& name) { return list().names.indexOf (name); }

    // a typed value -> the index of the nearest value; -1 if it isn't a note value at all
    inline int parse (const juce::String& typed)
    {
        auto t = typed.trim().toLowerCase().removeCharacters (" ");
        if (! t.containsChar ('/'))
            return -1;
        double factor = 1.0;
        if (t.endsWithChar ('.') || t.endsWithChar ('d')) { factor = 1.5;       t = t.dropLastCharacters (1); }
        else if (t.endsWithChar ('t'))                    { factor = 2.0 / 3.0; t = t.dropLastCharacters (1); }
        const double num = t.upToFirstOccurrenceOf ("/", false, false).getDoubleValue();
        const double den = t.fromFirstOccurrenceOf ("/", false, false).getDoubleValue();
        if (num <= 0.0 || den <= 0.0)
            return -1;
        const double wanted = num / den * factor * 96.0;
        const auto& l = list();
        int best = 0;
        for (int i = 1; i < (int) l.ninetySixths.size(); ++i)
            if (std::abs (std::log (l.ninetySixths[(size_t) i] / wanted)) < std::abs (std::log (l.ninetySixths[(size_t) best] / wanted)))
                best = i;
        return best;
    }

    // the delay in samples for a value at a tempo; a value longer than the line holds is halved until it
    // fits (it stays on the beat grid)
    inline double delaySamples (int index, double bpm, double sampleRate, double maxSamples)
    {
        double d = (60.0 / juce::jmax (1.0, bpm)) * beatsOf (index) * sampleRate;
        while (d > maxSamples && d > 2.0)
            d *= 0.5;
        return juce::jlimit (1.0, juce::jmax (1.0, maxSamples), d);
    }

    // a knob that steps through the values (typing a fraction works too)
    inline ParamSpec makeNoteValueKnob (const juce::String& id, const juce::String& label,
                                        const juce::String& defaultName, int row = 0)
    {
        auto p = makeSteppedList (id, label, list().names, juce::jmax (0, indexOf (defaultName)), row);
        p.valueFromText = [] (const juce::String& t) -> double
        {
            const int byName = list().names.indexOf (t.trim());
            if (byName >= 0) return (double) byName;
            const int near = parse (t);
            return near >= 0 ? (double) near : t.getDoubleValue();
        };
        p.textFromValue = [] (double v)
        {
            const auto& names = list().names;
            return names[juce::jlimit (0, names.size() - 1, (int) std::round (v))];
        };
        return p;
    }
}
