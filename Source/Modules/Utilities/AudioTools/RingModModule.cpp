#include "RingModModule.h"

static aquanode::ModuleDescriptor ringModDescriptor()
{
    using namespace aquanode;
    ModuleDescriptor d;
    d.typeId = "util.ringmod";
    d.displayName = "Ring Mod";
    d.description =
        "Multiplies In A by In B, with Depth blending from clean A to full ring modulation "
        "(classic AM in between). In B reads as silence when unpatched. Flexible: two per-voice "
        "oscillators ring-modulate per note. Carrier Sine puts a sine of its own in place of In B, at Carrier Hz, "
        "and Key Track moves it with the keys (100 % with 261.6 Hz: the note played).";
    d.section = ModuleSection::Utility;
    d.sidebarOrder = 9;
    d.sockets = {
        audioIn ("inA", "In A"),
        audioIn ("inB", "In B"),
        audioOut ("audioOut", "Audio Out")
    };
    d.params = {
        makeRotary ("depth", "Depth", 0.0f, 100.0f, 100.0f, 0, "%"),
        makeRotary ("level", "Level", 0.0f, 2.0f, 1.0f, 0),
        // (7.5.0) a sine of its own in place of In B, which can follow the keys
        makeCombo  ("carrier", "Carrier", { "In B", "Sine" }, 0, 1, 2).noMod(),
        makeRotary ("carrierHz", "Carrier Hz", 1.0f, 8000.0f, 261.63f, 1, "Hz", true).visibleWhen ("carrier", 1.0f)
    };
    addKeyTrackParams (d.params, 2, false);   // (7.5.0)
    return d;
}

AQUANODE_REGISTER_MODULE (RingModModule, ringModDescriptor)
