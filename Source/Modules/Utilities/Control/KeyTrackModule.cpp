#include "KeyTrackModule.h"

static aquanode::ModuleDescriptor keyTrackDescriptor()
{
    using namespace aquanode;
    ModuleDescriptor d;
    d.typeId = "util.keytrack";
    d.displayName = "KeyTrack";
    d.description =
        "Outputs each voice's pitch as a modulation signal, scaled so that into a filter's Mod In "
        "at 100% Mod Depth you get exact one-octave-per-octave keyboard tracking. The same "
        "semitones/60 scaling that Step Seq's Pitch Out and Pluck, Modal Drum and Comb Filter's "
        "Pitch In use. Into modules that run once for all voices (an effect after the synths are "
        "mixed) it gives one key instead - Source: the last played, the lowest or the highest held - "
        "gliding to the next over Glide. Mode Mono gives that one gliding key to every voice too (a filter "
        "per voice that slides from note to note). Patch notes into its Midi In (an Arp, a Piano Roll) and it follows "
        "those instead: each voice they play its own note, elsewhere the newest of them (or the lowest / highest "
        "held). Many modules also have Key Track built in, with a Midi In, Key Mode and Key Glide of their own.";
    d.section = ModuleSection::Utility;
    d.sidebarOrder = 5;
    d.sockets = { modOut ("modOut", "Mod Out"), keyMidiIn() };   // (7.5.1: Midi In - the notes patched there)
    d.params = { makeRotary ("center", "Center", 0.0f, 127.0f, 60.0f, 0, {}, false, 1.0f),
                 // (7.5.0) the one key it gives where it runs once for all the voices
                 makeCombo ("source", "Source", { "Last Key", "Lowest Key", "Highest Key" }, 0, 0, 2).noMod(),
                 makeRotary ("glide", "Glide", 0.0f, 2000.0f, 0.0f, 0, "ms"),
                 // (7.5.2) Mode Poly: each voice its own note (after the mix: Source's key, gliding);
                 // Mono: every voice the one key Source picks, gliding over Glide
                 makeSteppedList ("keyMode", "Mode", { "Poly", "Mono" }, 0, 0).noMod() };
    return d;
}

AQUANODE_REGISTER_MODULE (KeyTrackModule, keyTrackDescriptor)
