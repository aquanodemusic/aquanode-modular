#pragma once
#include "ModuleCore.h"

namespace aquanode
{
// (7.6.1) Which modules an MPE note source (the MPE Piano Roll's MPE Out) may feed: the list of ModuleCore.h and the
// ones that learned it since. New ones go here - only the three files that ask are compiled again, and not everything.
inline bool playsMpe (const juce::String& typeId)
{
    static const juce::StringArray more { "plugin.bassmaker", "plugin.bassmaker.keys", "plugin.phizmo.sound",
                                          "plugin.phizmosc", "plugin.phizmosc.osc" };
    return typeAcceptsMpe (typeId) || more.contains (typeId);
}
}
