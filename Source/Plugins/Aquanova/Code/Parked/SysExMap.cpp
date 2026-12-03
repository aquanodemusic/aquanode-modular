// Aquanode Modular - Aquanova
#include "../SysEx.h"
#include "../Parameters.h"

namespace aquanova {
namespace SysExMap {

static constexpr int kOscBase   = 4;
static constexpr int kOscStride = 34;

static const Entry kEntries[] =
{

    { P::Osc1Semitone,      1, kOscBase + 1 },
    { P::Osc1Octave,        1, kOscBase + 2 },
    { P::Osc1FineTune,      1, kOscBase + 5 },
    { P::Osc1Soften,        1, kOscBase + 7 },
    { P::Osc1MixLevel,      1, kOscBase + 15 },

    { P::Osc1Semitone  + P::OscStride, 1, kOscBase + kOscStride + 1 },
    { P::Osc1Octave    + P::OscStride, 1, kOscBase + kOscStride + 2 },
    { P::Osc1FineTune  + P::OscStride, 1, kOscBase + kOscStride + 5 },
    { P::Osc1Soften    + P::OscStride, 1, kOscBase + kOscStride + 7 },
    { P::Osc1MixLevel  + P::OscStride, 1, kOscBase + kOscStride + 15 },

    { P::Osc1Semitone  + 2 * P::OscStride, 1, kOscBase + 2 * kOscStride + 1 },
    { P::Osc1Octave    + 2 * P::OscStride, 1, kOscBase + 2 * kOscStride + 2 },
    { P::Osc1FineTune  + 2 * P::OscStride, 1, kOscBase + 2 * kOscStride + 5 },
    { P::Osc1Soften    + 2 * P::OscStride, 1, kOscBase + 2 * kOscStride + 7 },
    { P::Osc1MixLevel  + 2 * P::OscStride, 1, kOscBase + 2 * kOscStride + 15 }
};

const Entry* entries()  { return kEntries; }
int numEntries()        { return (int) (sizeof (kEntries) / sizeof (kEntries[0])); }

}
}
