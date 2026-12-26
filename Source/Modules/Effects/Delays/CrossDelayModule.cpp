#include "CrossDelayModule.h"

using namespace aquanode;

static ModuleDescriptor crossDelayDescriptor()
{
    ModuleDescriptor d;
    d.typeId = "fx.crossdelay";
    d.displayName = "Stereo Delay";
    d.description =
        "A stereo / cross delay: separate left and right times and "
        "bipolar feedback; Cross mode sends each repeat to the other side. High and Low Damp "
        "shape the repeats, Spread narrows them. Sync on Tempo sets the times as note values from "
        "1/48 to 4/1 - straight, dotted (3/16 is a dotted eighth) and triplets (1/12, 1/6, 2/3) - at "
        "the patch's tempo or Tempo In. At 100 % wet it is a send effect - feed it from "
        "a Volume used as the send level and mix its output back in.";
    d.section = ModuleSection::Effect;
    d.family = ModuleFamily::Vintage;
    d.sidebarOrder = 42;
    d.sockets = {
        audioIn  ("audioIn",  "Audio In"),
        audioOut ("audioOut", "Audio Out"),
        tempoIn()   // (7.5.3: for Sync on Tempo)
    };
    d.params = {
        makeRotary ("timeL",     "L Time",     1.0f, 2700.0f, 375.0f, 0, "ms", true).visibleWhen ("sync", 0.0f),
        makeRotary ("timeR",     "R Time",     1.0f, 2700.0f, 500.0f, 0, "ms", true).visibleWhen ("sync", 0.0f),
        makeRotary ("feedbackL", "L Feedback", -100.0f, 100.0f, 30.0f, 1, "%"),
        makeRotary ("feedbackR", "R Feedback", -100.0f, 100.0f, 30.0f, 1, "%"),
        makeCombo  ("mode",      "Mode", { "Stereo", "Cross" }, 0, 1, 2),
        makeRotary ("highDamp",  "High Damp",  1000.0f, 20000.0f, 8000.0f, 2, "Hz", true),
        makeRotary ("lowDamp",   "Low Damp",   20.0f, 1000.0f, 20.0f, 2, "Hz", true),
        makeRotary ("spread",    "Spread",     0.0f, 100.0f, 100.0f, 2, "%"),
        makeRotary ("dryWet",    "Dry/Wet",    0.0f, 100.0f, 30.0f, 3, "%"),
        // (7.5.3) tempo sync; Free is what the patches saved before open with. The note values'
        // defaults are the ms ones at 120 BPM (375 ms = 3/16, a dotted eighth; 500 ms = 1/4)
        makeCombo  ("sync",      "Sync", { "Free", "Tempo" }, 0, 3, 2).whenMissing (0.0f),
        notevalues::makeNoteValueKnob ("noteL", "L Time", "3/16", 0).visibleWhen ("sync", 1.0f),
        notevalues::makeNoteValueKnob ("noteR", "R Time", "1/4", 0).visibleWhen ("sync", 1.0f)
    };
    return d;
}

AQUANODE_REGISTER_MODULE (CrossDelayModule, crossDelayDescriptor)
