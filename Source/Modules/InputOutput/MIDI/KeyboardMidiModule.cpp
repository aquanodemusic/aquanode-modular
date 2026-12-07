#include "KeyboardMidiModule.h"

static aquanode::ModuleDescriptor keyboardMidiDescriptor()
{
    using namespace aquanode;
    ModuleDescriptor d;
    d.typeId = "io.keyboardmidi";
    d.displayName = "Keyboard MIDI";
    d.description =
        "The notes you play - DAW track, controller or on-screen keys - as a cable, out of its MIDI Out. "
        "Into a module's Key Track Midi In it makes that module follow your keys while others follow an "
        "Arp or a Piano Roll; into the drums and Droplets every key becomes a hit. Generators hear the "
        "keyboard anyway. Like Discard MIDI it replaces the raw keyboard for whatever it feeds.";
    d.searchKeywords = "midi out keyboard keys played notes cable key track midi in";
    d.section = ModuleSection::InputOutput;
    d.sidebarOrder = 5;
    // (6.9.10 hid it: every generator with a MIDI In hears the played keys while nothing is patched
    // into it. 7.5.1 lists it again, for the Key Track Midi Ins.)
    d.sockets = {
        midiOut ("midiOut", "MIDI Out")
    };
    return d;
}

AQUANODE_REGISTER_MODULE (KeyboardMidiModule, keyboardMidiDescriptor)
