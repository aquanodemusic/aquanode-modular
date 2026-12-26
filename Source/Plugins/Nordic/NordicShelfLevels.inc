// (NordicPresets.cpp) how loud each sound of the shelf is, heard once by Tools/NordicRemakes' test: amplifier knob, Audio Out, 6 dB more to the effects
const Loudness kShelfLevels[] = {
    { 106, 1.005f, false },      // Bass 01
    { 113, 1.009f, false },      // Bass 02
    { 97, 1.010f, false },      // Bass 03
    { 118, 0.995f, false },      // Bass 04
    { 89, 1.010f, false },      // Bass 05
    { 82, 0.998f, false },      // Acid 01
    { 95, 0.990f, false },      // Acid 02
    { 92, 1.010f, false },      // Acid 03
    { 99, 0.996f, false },      // Lead 01
    { 84, 0.992f, false },      // Lead 02
    { 92, 1.009f, false },      // Lead 03
    { 81, 0.996f, false },      // Lead 04
    { 94, 0.999f, false },      // Lead 05
    { 75, 0.990f, false },      // Pad 01
    { 61, 0.997f, false },      // Pad 02
    { 68, 1.005f, false },      // Pad 03
    { 70, 0.997f, false },      // Pad 04
    { 40, 0.997f, false },      // Pad 05
    { 86, 1.003f, false },      // Strings 01
    { 43, 1.007f, false },      // Strings 02
    { 97, 1.005f, false },      // Strings 03
    { 75, 1.009f, false },      // Brass 01
    { 64, 0.993f, false },      // Brass 02
    { 78, 0.996f, false },      // Brass 03
    { 90, 1.004f, false },      // Keys 01
    { 99, 1.000f, false },      // Keys 02
    { 96, 1.005f, false },      // Keys 03
    { 72, 1.001f, false },      // Keys 04
    { 124, 1.000f, false },      // Pluck 01
    { 120, 1.001f, false },      // Pluck 02
    { 127, 1.132f, false },      // Pluck 03
    { 113, 0.996f, false },      // Pluck 04
    { 101, 1.000f, false },      // Pluck 05
    { 74, 1.006f, false },      // Bell 01
    { 74, 1.007f, false },      // Bell 02
    { 127, 1.149f, true },      // Bell 03
    { 107, 0.992f, false },      // Organ 01
    { 108, 0.990f, false },      // Organ 02
    { 119, 1.009f, false },      // Organ 03
    { 64, 0.990f, false },      // Voice 01
    { 66, 0.996f, false },      // Voice 02
    { 52, 0.997f, false },      // Voice 03
    { 127, 1.241f, true },      // Drone 01
    { 127, 1.359f, false },      // Drone 02
    { 99, 0.999f, false },      // Drone 03
    { 56, 0.993f, false },      // Texture 01
    { 36, 1.005f, false },      // Texture 02
    { 54, 1.013f, false },      // Texture 03
    { 105, 1.011f, false },      // Texture 04
    { 98, 0.994f, false },      // Drum Kit 01
    { 98, 0.997f, false },      // Drum Kit 02
    { 77, 1.008f, false },      // Drum Kit 03
    { 100, 1.001f, false },      // Drum Kit 04
    { 125, 0.999f, false },      // Percussion 01
    { 109, 1.004f, false },      // Percussion 02
    { 127, 1.439f, true },      // Percussion 03
    { 76, 0.996f, false },      // Sequence 01
    { 89, 0.990f, false },      // Sequence 02
    { 112, 0.998f, false },      // Sequence 03
    { 84, 1.010f, false },      // Sequence 04
    { 114, 0.997f, false },      // Groove 01
    { 104, 0.997f, false },      // Groove 02
    { 116, 0.992f, false },      // Groove 03
    { 95, 0.989f, false },      // Space FX 01
    { 61, 0.983f, false },      // Space FX 02
    { 127, 1.262f, true },      // Space FX 03
    { 127, 1.425f, true },      // Experimental 01
    { 92, 0.990f, false },      // Experimental 02
    { 41, 1.009f, false },      // Experimental 03
    { 87, 0.992f, false },      // Experimental 04
};
