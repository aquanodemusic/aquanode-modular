// Aquanode Modular - Phizmo
// (7.6.4) PhizmOsc's presets on Phizmo: one sound with the same two waves, curves and envelopes, and the nearest Phizmo has to
// the rest - its insert's chorus and its own reverb stand in for PhizmOsc's, the levels are matched. The same short text as
// PhizmoPresetBank.inl.
namespace phizmo_from_osc
{
    struct Preset { const char* name; const char* text; };
    const Preset kPresets[] =
    {
        { "Bell Pad",
          "fxAlgo=9 fxMix=.65 fxVariation=.85 gain=.4723 posLFORate=.42 revAmount=.7 revVariation=6 velCurve=2 velToFrame=1;0:0-127 w=5,-1 ampVelAmt=1 attack=.20"
          "3 attack2=.293 bitCrush=11.29 decay=4.835 decay2=4.549 evoLFODepth=.076 evoLFORate=3.47 evoSlew=0 evoSlewB=0 evoTime=5.922 evoTimeB=5.922 filterAtt=1."
          "813 filterDec=2.807 filterEnvAmt=-1 filterFreq=7782.8907 filterLFODep=.978 filterQ=1.01 filterRel=.162 filterSus=.267 filtModAmtA=-.3 filtModAmtB=-.3 "
          "filtModSrcA=8 filtModSrcB=8 glide=2.268 grit=.045 jumpProb=.539 lfoSpeed=.42 octaveA=-1 oscMix=.4025 pitchEnvAmt=8.5 pitchEnvDec=.273 posLFODepth=.075"
          " release=7.544 release2=1.857 ringMod=.135 scanStyle=1 scanStyleB=1 spread=34.6 stereoPhase=.232 stereoWidth=.035 sustain=.798 sustain2=.368 uniDetune"
          "=.1 A=af53649642043e7af1225de25e34b4ca3672656aaf08f980bd60b4bde05a1547b630ab476ac3e3e38f16b8052229be66 B=4977e4c6535424a9c853a7b7961cfe4f1ac253c32678d"
          "51962f9267c9c7a3c74af851be33cf21296f4ff82793ad543c1" },
        { "Deep Digital Bubbles",
          "evoPhaseCarry=1 fxAlgo=9 fxMix=.3 fxVariation=.2 gain=.6464 revAmount=0 revVariation=0 velCurve=2 velToFrame=1;0:0-127 w=16,12 ampVelAmt=1 attack=2.37"
          "7 bitCrush=4 evoSlew=0 evoSlewB=0 evoTime=33.097 filterAtt=1.931 filterDec=1.69 filterEnvAmt=.698 filterFreq=2569.5 filterQ=1.91 filterRel=3.689 filte"
          "rSus=.55 lfoSpeed=.5 octaveA=-1 octaveB=-2 oscMix=.72 release=3.389 spread=14.6 stereoPhase=.454 stereoWidth=.734 uniDetune=17.4 A=20036410a5eb7ebac8c"
          "146dd000191922b78c59a9b85a90a9beb22c2cb7866e60056455062d7a50c91a63233d305a000 B=00008310a62d7be9beb64c9bd64eaf000000000a599647a574f0003eb8c8a6e09c2b08"
          "9bb789be50a42d46e61481469b" },
        { "Deep Dital Rumbles",
          "evoPhaseCarry=1 fxAlgo=9 fxMix=.3 fxVariation=.2 gain=.4977 revAmount=.05 revVariation=2 velCurve=2 velToFrame=1;0:0-127 w=16,12 ampVelAmt=1 attack=2."
          "377 bitCrush=4 evoSlew=0 evoSlewB=0 evoTime=19.672 filterAtt=1.931 filterDec=1.69 filterEnvAmt=.698 filterFreq=949.7 filterQ=1.6 filterRel=3.689 filte"
          "rSus=.55 grit=.41 lfoSpeed=.5 octaveA=-1 octaveB=-2 oscMix=.687 release=3.389 spread=14.6 stereoPhase=.454 stereoWidth=.734 uniDetune=17.4 A=20036410a"
          "5eb7ebac8c146dd000191922b78c59a9b85a90a9beb22c2cb7866e60056455062d7a50c91a63233d305a000 B=00008310a62d7be9beb64c9bd64eaf000000000a599647a574f0003eb8c8"
          "a6e09c2b089bb789be50a42d46e61481469b" },
        { "Poly Swarm",
          "evoPhaseCarry=1 fxAlgo=9 fxMix=.5 fxVariation=.2 gain=.6238 revAmount=0 revVariation=0 velCurve=2;0:0-127 w=20,19 ampVelAmt=1 evoSlew=0 evoSlewB=0 fil"
          "terFreq=11396.9263 filterLFODep=.358 filterQ=3.29 filtModAmtA=-.3 filtModAmtB=-.3 filtModSrcA=8 filtModSrcB=8 glide=.028 lfoSpeed=.5 octaveA=-1 oscMix"
          "=.6197 spread=13 stereoPhase=.192 uniDetune=18.2 A=00010a1791eb26e2dd3234c84dd6dda6ebebd0969b4872dd28728730a44174f937a9bb64bd2bebba5b0aa419648148f5 B="
          "0002141be1a61a61a61a61641371371641eb2f655090abd2e41fa5ffffebcdc82d5915374f55375646148418dd6f56dd" },
        { "Rez Squelch",
          "fxAlgo=9 fxMix=0 fxVariation=0 gain=.9359 revAmount=.12 revVariation=0 velCurve=2;0:0-127 w=20,24 ampVelAmt=1 attack2=.001 decay2=.46 evoSlew=0 evoSle"
          "wB=0 filtModAmtA=.5 filtModAmtB=.5 filtModSrcA=1 filtModSrcB=1 frameInterp=0 levelA=.4 levelB=.4 lfoSpeed=.5 release2=2.467 ringMod=.1211 sustain=0 su"
          "stain2=0 A=000d2252205a06f0b00c91371911d322d2b03233eb4414b05375be6416c87a58148dd9bea87b78c2ccdcd91e9bf63fff B=09c1642c945a6f5ac8e9bfffffffffffffffffff"
          "ffffff4fbeb9646f55644413792b022d1be1641230dd09c06f000000" },
    };
}
