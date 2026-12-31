#include "Lemus303.h"

#include <algorithm>
#include <cmath>

namespace aquanode::acid303
{
tb303::Calibration calibrationOf (tb303::Unit u)
{
    namespace tr = tb303::trims;
    const auto& def = tb303::unitDef (u);
    auto c = tb303::unitCalibration (tb303::kLatestModel);
    tb303::applyUnitParts (u, tb303::kLatestModel, c);
    c.vcfRingHz = 1000.0 / def.ringMs;                       // TM3
    tr::Trims t;
    t.tm5 = std::abs (def.octave - 2.0) < 1.0e-9 ? tr::tm5Nominal() : tr::tm5For (def.octave);
    if (def.tuneCents != 0.0 || t.tm5 != tr::tm5Nominal()) t.tm4 = tr::tm4For (def.tuneCents, t.tm5);
    c.vcoScale = tr::vcoScale (t);
    c.tuneCents = tr::tuneCents (t);
    // VR3's law: the one with which CUT OFF, right up, reaches the unit's top (on the factory's parts, as SERVICE reads it)
    auto f = tb303::unitCalibration (tb303::kLatestModel);
    f.vcfRingHz = 500.0;
    double lo = std::log (0.003), hi = std::log (0.6);        // (the more of the track at mid turn, the lower the top)
    const auto top = [&f] (double x) { f.cutoffTaperMid = std::exp (x); return tb303::fullCutOffHz (f); };
    const bool falls = top (lo) > top (hi);
    for (int i = 0; i < 40; ++i)
    {
        const double m = 0.5 * (lo + hi);
        if ((top (m) > def.fullCutOffHz) == falls) lo = m; else hi = m;
    }
    c.cutoffTaperMid = std::exp (0.5 * (lo + hi));
    return c;
}

CircuitVoice::CircuitVoice (double sampleRate, const tb303::Calibration& c)
{
    voice.setCalibration (c);
    voice.prepare (sampleRate);
    hold = (int) (0.1 * sampleRate);
}

void CircuitVoice::setUnit (const tb303::Calibration& c, float ringSemitones)
{
    auto x = c;
    x.vcfRingHz *= std::exp2 (ringSemitones / 12.0);
    voice.setCalibration (x);
}

void CircuitVoice::noteOn (double note, bool accent, bool slide)
{
    // (the DAC and the CV after it reach from C0 up; under that the pitch would leave the converter's range)
    lines.note = std::clamp (note, 12.0, 108.0);
    lines.accent = accent;
    lines.slide = slide && lines.gate;
    if (! lines.slide) ++triggers;
    lines.gate = true;
    voice.setLines (lines, triggers);
    asleep = false;
    quiet = 0;
}

void CircuitVoice::noteOff()
{
    if (! lines.gate) return;
    lines.gate = false;
    voice.setLines (lines, triggers);
}

float CircuitVoice::next (double fmOctaves)
{
    if (asleep) return 0.0f;
    const float x = voice.next (fmOctaves);
    // asleep once a tenth of a second has been silent with everything in it at rest (as ro-mono-303 does):
    // waking goes on from there
    loudest = std::max (loudest, std::abs (x));
    if (lines.gate) { quiet = 0; loudest = 0.0f; }
    else if (++quiet >= hold)
    {
        const auto p = voice.probe();
        const bool megMoves = std::abs (p.meg - before.meg) > 1.0e-4 && std::max (p.meg, before.meg) >= 0.25;
        if (loudest <= 1.0e-6f && ! megMoves && std::abs (p.accentSweep - before.accentSweep) <= 1.0e-4 && std::abs (p.veg - before.veg) <= 1.0e-9) asleep = true;
        before = p;
        quiet = 0;
        loudest = 0.0f;
    }
    if (! std::isfinite (x))
    {
        // (never yet seen: the circuit's solvers let go; silence, and the note over)
        asleep = true;
        lines.gate = false;
        return 0.0f;
    }
    return x;
}
}
