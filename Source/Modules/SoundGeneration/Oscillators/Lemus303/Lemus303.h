#pragma once

#include "Lemus303Units.h"
#include "Lemus303Voice.h"

// (7.6.1) The 303 module's circuit engine: Lemus's model of the TB-303's voice board (the sound engine of
// ro-mono-303), played without the ROM. Its Unit is whose parts and trims it has: Factory as the service notes
// have them, the others fitted to a real instrument each. (Aquanode's own; the rest of this folder is Lemus's.)
namespace aquanode::acid303
{
    // the units it offers, in the order of the module's Unit list
    inline constexpr tb303::Unit kUnits[] = { tb303::Unit::Factory, tb303::Unit::AcidvoiceRe303, tb303::Unit::DinSync, tb303::Unit::KaiTracid };
    // a unit's parts and trims, as SERVICE's UNIT row sets them. Works things out: not on the audio thread
    tb303::Calibration calibrationOf (tb303::Unit);

    class CircuitVoice
    {
    public:
        // allocates, and settles the circuit (a tenth of a second's work): not on the audio thread
        CircuitVoice (double sampleRate, const tb303::Calibration&);

        void setUnit (const tb303::Calibration&, float ringSemitones);
        void noteOn (double note, bool accent, bool slide);
        void noteOff();
        void setKnobs (const tb303::Controls& c) { voice.setControls (c); }
        bool isGateOn() const { return lines.gate; }
        bool isAsleep() const { return asleep; }
        float next (double fmOctaves);
        int latency() const { return (int) (voice.latencySamples() + 0.5); }

    private:
        tb303::Voice voice;
        tb303::CpuLines lines;
        unsigned triggers { 0 };
        bool asleep { true };
        int quiet { 0 }, hold { 1 };
        float loudest { 0.0f };
        tb303::Voice::Probe before;
    };
}
