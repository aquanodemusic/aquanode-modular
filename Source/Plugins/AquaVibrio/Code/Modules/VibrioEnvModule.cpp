// Aquanode Modular - Aqua Vibrio
#include "VibrioEnvModule.h"

namespace aquavibrio
{

using namespace aquanode;

static ModuleDescriptor vibrioEnvDescriptor()
{
    ModuleDescriptor d;
    d.typeId = "util.vibrioenv";
    d.displayName = "Vibrio Envelope";
    d.description =
        "An ADSR whose sustain is not flat. Sustain Time runs from Fall through Infinite to Rise: "
        "at the centre the sustain holds, to the left it keeps decaying while the key is held, to "
        "the right it climbs back up. Pads that bloom and plucks that keep dying away both come "
        "from that one control.";
    d.section = ModuleSection::Utility;
    d.sidebarOrder = 1;
    d.sockets = { modOut ("modOut", "Mod Out") };
    d.params = {
        makeRotary ("attack",  "Attack",  0.1f, 20000.0f, 10.0f,  0, "ms", true),
        makeRotary ("decay",   "Decay",   0.1f, 20000.0f, 100.0f, 0, "ms", true),
        makeRotary ("sustain", "Sustain", 0.0f, 1.0f, 0.7f, 0),
        makeRotary ("release", "Release", 0.1f, 20000.0f, 300.0f, 0, "ms", true),
        makeRotary ("sustainTime", "Sustain Time", -1.0f, 1.0f, 0.0f, 1)
    };
    return d;
}

}

using VibrioEnvModule = aquavibrio::VibrioEnvModule;
AQUANODE_REGISTER_MODULE (VibrioEnvModule, aquavibrio::vibrioEnvDescriptor)
