// (NordicPresets.cpp) the finished sounds: kind, instrument, seed, and what is fixed in it. Their names are their kind and a number (presetShelf)
const Finished kShelf[] = {
    // ---- basses
    { Bass, Analog, 11,    "wave:2 wave2:3 beat:4 cut:44 env:46 res:22 fd:50 fs:10 drive:22 sub:104 a:0 d:66 s:86 r:16 glide:0" },
    { Bass, Analog, 12,    "wave:3 wave2:3 shape:40 pwm:30 cut:40 env:62 res:48 fd:42 fs:0 drive:12 sub:96 d:56 s:48 r:14" },
    { Bass, Folded, 13,    "fold:30 env:52 sway:14 cut:66 res:12 two:90 shape:30 d:74 s:92" },
    { Bass, Operators, 14, "ratio:1 ratio2:3 fb:36 index:66 index2:44 fd:48 fs:18 d:70 s:60" },
    { Bass, Analog, 15,   "oct:-2 wave:0 wave2:2 cut:38 env:30 res:8 sub:112 drive:40 fd:60 s:104 glide:44 r:22" },
    // ---- acid
    { Acid, AcidWay, 21,   "square:0 cut:44 res:104 env:66 bite:70 fd:52 drive:52 echo:34 busy:74 slide:30" },
    { Acid, AcidWay, 22,   "square:100 shape:20 cut:52 res:84 env:56 bite:62 fd:46 drive:30 swing:30 echo:0" },
    { Acid, AcidWay, 23,   "low:46 square:0 cut:36 res:110 env:78 bite:80 fd:60 drive:76 echo:26 accent:44" },
    // ---- leads
    { Lead, Analog, 31,    "wave:2 wave2:3 beat:3 cut:80 env:26 res:40 glide:44 drive:24 echo:34 room:24 s:108 pwm:20" },
    { Lead, Operators, 32, "ratio:0 ratio2:2 index:34 index2:26 fb:20 a:14 s:112 echo:36 room:30 chorus:40" },
    { Lead, BigSaw, 33,    "beat:18 cut:92 env:24 res:12 sway:12 a:2 s:116 r:50 echo:30 room:32" },
    { Lead, Folded, 34,    "fold:46 env:60 sway:20 cut:94 res:24 drive:0 glide:40 echo:30 rate:66" },
    { Lead, Analog, 35,    "wave:4 wave2:4 shape:44 pwm:36 spread:100 cut:74 res:62 env:40 drive:56 echo:28 glide:36" },
    // ---- pads
    { Pad, Analog, 41,     "wave:1 wave2:3 beat:5 band:0 cut:62 env:16 res:10 a:86 r:92 chorus:110 room:58 tail:100 hall:3 pwm:44" },
    { Pad, BigSaw, 42,     "beat:14 cut:62 env:34 res:16 sway:34 a:76 r:86 room:52 hall:3" },
    { Pad, Analog, 43,     "wave:4 wave2:2 cut:44 env:40 fa:94 fs:96 res:34 a:70 r:94 chorus:90 room:50 echo:24" },
    { Pad, Operators, 44,  "ratio:1 ratio2:0 index:36 index2:24 fa:84 fs:80 a:74 r:90 beat:5 chorus:104 room:54" },
    { Pad, Speaking, 45,   "rate:26 talk:70 say:50 fa:78 size:56 a:78 s:112 r:88 room:52 breath:40" },
    // ---- strings, brass
    { Strings, Analog, 51, "beat:5 cut:76 env:12 a:62 r:72 sub:20 room:40 detune:30" },
    { Strings, BigSaw, 52, "beat:10 cut:82 env:16 a:66 r:76 room:48 hall:3" },
    { Strings, Analog, 53, "oct:0 beat:8 cut:84 env:6 a:52 r:66 hiss:10 chorus:127 detune:46 room:34" },
    { Brass, Analog, 54,   "beat:3 cut:46 env:58 fa:36 fd:70 fs:70 res:10 a:18 r:32 room:32 chorus:20" },
    { Brass, BigSaw, 55,   "beat:7 cut:54 env:52 fa:44 fd:80 fs:76 a:26 r:44 res:8 room:46 hall:2 sway:10" },
    { Brass, Analog, 56,   "oct:1 wave:3 shape:30 cut:50 env:66 fa:24 fd:62 res:26 a:10 drive:18 room:20" },
    // ---- keys
    { Keys, Operators, 61, "ratio:0 ratio2:8 index:40 index2:34 fb:6 fd:66 fs:0 d:94 s:0 r:50 chorus:56 touch:64" },
    { Keys, Operators, 62, "ratio:2 ratio2:1 index:32 index2:28 fd:74 d:90 s:8 r:48 chorus:30 room:28" },
    { Keys, Analog, 63,    "wave:3 wave2:3 shape:56 cut:56 env:42 res:44 fd:56 d:78 s:10 r:36 chorus:24 drive:16" },
    { Keys, Analog, 64,   "wave:1 wave2:2 beat:4 cut:60 env:34 res:6 fd:74 d:92 s:0 r:52 sub:40 chorus:60 hiss:6 room:30" },
    // ---- plucks
    { Pluck, Analog, 71,   "wave:3 wave2:1 cut:50 env:74 res:46 fd:40 d:52 echo:42 room:36" },
    { Pluck, Plucked, 72,  "ring:112 damp:20 nail:20 spread:0 beat:4 body:60 wood:84 r:76 room:36" },
    { Pluck, Plucked, 73,  "ring:98 damp:46 nail:16 oct:0 body:44 wood:96 r:60 hand:20 chorus:20" },
    { Pluck, Operators, 74, "ratio:5 ratio2:7 index:58 index2:50 fd:42 d:60 r:56 echo:40 room:34" },
    { Pluck, Operators, 75, "ratio:4 ratio2:6 index:48 index2:30 fd:36 d:66 fb:0 echo:14 room:30 chorus:12" },
    // ---- bells
    { Bell, Operators, 81, "ratio:5 ratio2:7 inharmonic:14 index:40 index2:36 d:108 r:96 room:50 hall:3 tail:104" },
    { Bell, Operators, 82, "oct:1 ratio:8 ratio2:6 inharmonic:6 index:34 index2:30 d:98 r:86 echo:34 room:40" },
    { Bell, Ringing, 83,   "apart:13 odd:74 ring:112 shift:8 fall:6 cut:94 d:98 r:92 room:46" },
    // ---- organs
    { Organ, Drawbars, 91, "b1:96 b2:108 b3:60 b4:92 b5:20 b6:70 b7:0 b8:30 reed:0 click:14 drive:8 rate:24 whirl:10 chorus:60 room:44 hall:3" },
    { Organ, Drawbars, 92, "b1:104 b2:112 b3:104 b4:40 b5:0 b6:0 b7:0 b8:0 reed:0 click:60 drive:52 rate:70 whirl:34 chorus:80 room:20" },
    { Organ, Drawbars, 93, "b1:60 b2:110 b3:30 b4:96 b5:60 b6:80 b7:30 b8:0 reed:100 drive:20 rate:44 chorus:50" },
    // ---- voices
    { Voice, Speaking, 101, "oct:-1 rate:30 talk:54 say:70 size:52 breath:30 a:44 s:112 r:74 room:46 mono:0" },
    { Voice, Speaking, 102, "rate:44 talk:40 say:30 size:70 breath:46 beat:8 a:52 r:76 chorus:120 room:44" },
    { Voice, Speaking, 103, "rate:66 talk:96 say:60 size:60 breath:10 a:10 r:50 mono:100 glide:50 res:86 room:18" },
    // ---- drones
    { Drone, Weather, 111, "tide:40 tide2:52 cut:56 res:46 sway:34 wind:30 morph:80 room:50 hall:3" },
    { Drone, Weather, 112, "oct:-1 beat:6 cut:64 res:20 shape:60 morph:50 wind:0 pfb:90 phase:60 room:34" },
    { Drone, Weather, 113, "tide:62 tide2:70 wind:70 gust:80 cut:50 sway:56 res:30 room:56" },
    // ---- textures
    { Texture, Walk, 121,  "often:44 loops:0 step:90 range:60 fm:100 index:52 a:30 d:92 pan:88 echo:52 room:58" },
    { Texture, Walk, 122,  "often:60 oct:1 loops:100 fm:0 cut:80 a:24 d:84 pan:80 echo:46 room:60 scale:2" },
    { Texture, Ringing, 123, "apart:7 odd:66 ring:80 shift:26 fall:20 a:70 d:104 s:70 r:98 echo:44 room:58" },
    { Texture, Weather, 124, "wind:88 gust:96 cut:60 tide:50 sway:40 echo:40 room:60" },
    // ---- drums, percussion
    { DrumKit, DrumMachine, 131, "ktune:34 kdecay:58 kbend:70 kclick:50 scolor:84 hcolor:80 hfreq:84 swing:20 often:14" },
    { DrumKit, DrumMachine, 132, "ktune:30 kdecay:52 kclick:80 kdust:50 stune:70 scolor:100 sdecay:48 hdecay:24 hcolor:104 swing:44 often:26 room:14" },
    { DrumKit, DrumMachine, 133, "ktune:28 kdecay:70 kbend:84 kfall:54 stune:58 sdecay:60 scolor:76 hfreq:66 swing:0 press:4 ratio2:30 often:10" },
    { DrumKit, DrumMachine, 134, "ktune:44 kdecay:50 kbend:56 scolor:94 sdecay:44 hcolor:50 hfreq:100 swing:56 tom:70 often:32 jump:70 room:22" },
    { Percussive, Struck, 135, "size:60 ring:66 click:80 apart:7 dust:10 tube:62 tubefb:84" },
    { Percussive, Struck, 136, "size:72 ring:84 click:110 apart:19 odd:74 dust:50 tube:80 tubefb:98" },
    { Percussive, Ringing, 137, "apart:22 odd:70 ring:120 fall:90 fd:40 d:54 cut:96 echo:20" },
    // ---- sequences
    { Sequence, Walk, 141, "loops:100 fm:0 often:110 oct:-1 cut:60 env:44 res:40 d:62 echo:44 room:30 scale:0 range:50" },
    { Sequence, Walk, 142, "loops:100 fm:100 often:127 index:56 d:58 echo:48 room:34 scale:2 range:64" },
    { Sequence, Walk, 143, "loops:100 fm:100 oct:1 often:98 index:40 fd:44 d:50 echo:52 room:26 scale:3" },
    { Sequence, AcidWay, 144, "low:52 square:100 shape:50 cut:62 res:52 env:52 drive:10 echo:46 busy:84 slide:10" },
    // ---- grooves
    { Groove, GrooveWay, 151, "swing:24 cut:42 res:76 drive:34 stab:56 chords:80 line:92" },
    { Groove, GrooveWay, 152, "swing:0 cut:46 res:60 drive:20 ktune:32 kdecay:60 stab:62 scut:70 chords:88" },
    { Groove, GrooveWay, 153, "swing:60 cut:38 res:90 drive:56 stab:50 scut:58 chords:76" },
    // ---- out there
    { SpaceFx, Rocket, 161, "from:44 climb:80 up:96 shake:20 hiss:90 tone:80 cut:40 env:80 res:60 echo:44 room:52" },
    { SpaceFx, Rocket, 162, "from:70 climb:40 up:80 rate:80 faster:60 shake:66 hiss:50 tone:104 res:40 echo:58" },
    { SpaceFx, Weather, 163, "sway:100 drift:110 wind:96 gust:110 cut:58 res:70 tide:80 tide2:88 echo:44 room:64" },
    // ---- experimental
    { Experimental, Ringing, 171, "apart:-7 odd:78 ring:110 shift:60 fall:84 fd:60 s:50 cut:84 res:50 echo:36" },
    { Experimental, Folded, 172,  "fold:90 sway:70 rate:88 env:100 cut:88 two:60 mono:100 glide:46 echo:24" },
    { Experimental, Speaking, 173, "rate:96 talk:120 size:44 res:104 a:4 mono:100 echo:30 say:20" },
    { Experimental, Walk, 174,   "often:120 step:127 range:120 index:96 beat:22 oct:0 echo:40 fd:40 d:50 pan:90" },
};
