#pragma once
// Aquanode Modular - Aquanova
#include <JuceHeader.h>

namespace aquanova {

struct ParamDesc
{
    int         index;
    const char* id;
    const char* label;
    int         min, max, def;
    bool        bipolar;
    bool        discrete;
    const char* valueList;
};

extern const ParamDesc kParams[];
extern const int       kNumParams;

const juce::StringArray& getValueList (const juce::String& key);

int paramSlotForIndex (int hardwareIndex);

}
