#pragma once
// Aquanode Modular - Bassmaker: its own sounds.
//
// Made for this instrument, knob by knob, in the spirit of a mid-1990s bass module: none of them is a copy of a
// stored sound of the original's. What is not named stands at its default (Params.h).

#include "Params.h"
#include <utility>
#include <vector>

namespace bassmaker
{
    struct Patch
    {
        const char* name;
        const char* group;
        std::vector<std::pair<int, float>> set;

        Values values() const
        {
            auto v = defaults();
            for (const auto& s : set) v[(size_t) s.first] = s.second;
            return v;
        }
    };

    inline const std::vector<Patch>& factory()
    {
        constexpr float on = 1.0f;
        static const std::vector<Patch> list {
            //=== Bass =========================================================
            { "First Light", "Bass", { { pOsc2Detune, 0.22f }, { pCutoff, 0.38f }, { pResonance, 0.3f }, { pFilterEnv, 0.3f }, { pDecay2, 0.6f }, { pSustain2, 0.15f },
                { pVelocity2, 0.3f }, { pVolume, 0.83f } } },
            { "Low Tide", "Bass", { { pOsc2Range, 0 }, { pMix, 0.6f }, { pCutoff, 0.34f }, { pResonance, 0.2f }, { pFilterEnv, 0.24f }, { pDecay2, 0.62f }, { pSustain2, 0.1f },
                { pDecay1, 0.72f }, { pSustain1, 0.7f }, { pVolume, 0.88f } } },
            { "Brick Sub", "Bass", { { pOsc1Wave, 1 }, { pOsc2Wave, 1 }, { pOsc2Range, 0 }, { pOsc2Detune, 0.12f }, { pMix, 0.55f }, { pCutoff, 0.3f }, { pResonance, 0.1f },
                { pFilterEnv, 0.2f }, { pDecay2, 0.42f }, { pSustain2, 0 }, { pRelease1, 0.25f }, { pVolume, 0.64f } } },
            { "Rubber Stamp", "Bass", { { pOsc1Wave, 1 }, { pOsc2Wave, 1 }, { pOsc2Detune, 0.16f }, { pOsc1Pw, 0.5f }, { pCutoff, 0.28f }, { pResonance, 0.55f }, { pFilterEnv, 0.42f },
                { pDecay2, 0.47f }, { pSustain2, 0 }, { pDecay1, 0.56f }, { pSustain1, 0.45f }, { pVelocity2, 0.35f }, { pVolume, 0.80f } } },
            { "Loading Bay", "Bass", { { pOsc2Detune, 0.42f }, { pCutoff, 0.44f }, { pResonance, 0.42f }, { pFilterEnv, 0.26f }, { pDecay2, 0.66f }, { pSustain2, 0.25f }, { pRelease1, 0.45f }, { pVolume, 0.91f } } },
            { "Night Bus", "Bass", { { pOsc1Wave, 1 }, { pOsc2Wave, 1 }, { pOsc1PwSource, pwLfo }, { pOsc2PwSource, pwLfo }, { pOsc1Pw, 0.8f }, { pOsc2Pw, -0.65f }, { pLfoSpeed, 0.33f },
                { pOsc2Detune, 0.14f }, { pCutoff, 0.4f }, { pResonance, 0.15f }, { pFilterEnv, 0.2f }, { pDecay2, 0.58f }, { pSustain2, 0.2f }, { pVolume, 0.58f } } },
            { "Slow Engine", "Bass", { { pOsc2Range, 0 }, { pOsc2Detune, 0.3f }, { pCutoff, 0.27f }, { pResonance, 0.4f }, { pFilterEnv, 0.42f }, { pAttack2, 0.2f }, { pDecay2, 0.78f },
                { pSustain2, 0.05f }, { pDecay1, 0.85f }, { pSustain1, 0.8f }, { pRelease1, 0.5f }, { pTrigger, trigSingle }, { pVolume, 0.86f } } },
            { "Plastic Tap", "Bass", { { pOsc1Wave, 1 }, { pMix, 0.3f }, { pOsc1Pw, 1.0f }, { pCutoff, 0.35f }, { pResonance, 0.35f }, { pFilterEnv, 0.34f }, { pDecay2, 0.38f },
                { pSustain2, 0 }, { pDecay1, 0.55f }, { pSustain1, 0.1f }, { pRelease1, 0.3f }, { pVelocity1, 0.35f }, { pVolume, 0.95f } } },
            { "Hollow Log", "Bass", { { pOsc1Wave, 1 }, { pOsc2Wave, 1 }, { pOsc2Range, 2 }, { pMix, 0.33f }, { pCutoff, 0.33f }, { pResonance, 0.05f }, { pFilterEnv, 0.12f },
                { pDecay2, 0.5f }, { pSustain2, 0 }, { pDecay1, 0.75f }, { pSustain1, 0.5f }, { pVolume, 0.54f } } },
            { "Fifth Floor", "Bass", { { pOsc2Semi, 7 }, { pMix, 0.42f }, { pOsc2Detune, 0.1f }, { pCutoff, 0.4f }, { pResonance, 0.3f }, { pFilterEnv, 0.28f }, { pDecay2, 0.55f }, { pSustain2, 0.1f }, { pVolume, 0.82f } } },
            { "Walking Shoes", "Bass", { { pOsc1Wave, 1 }, { pMix, 0.4f }, { pOsc2Detune, 0.08f }, { pCutoff, 0.31f }, { pResonance, 0.18f }, { pFilterEnv, 0.33f }, { pDecay2, 0.52f }, { pSustain2, 0 },
                { pDecay1, 0.71f }, { pSustain1, 0.12f }, { pRelease1, 0.32f }, { pVelocity1, 0.45f }, { pVelocity2, 0.6f }, { pVolume, 0.62f } } },
            { "Concrete", "Bass", { { pSlope, slope12 }, { pOsc2Detune, 0.28f }, { pCutoff, 0.12f }, { pResonance, 0.25f }, { pFilterEnv, 0.2f }, { pDecay2, 0.5f }, { pSustain2, 0.1f }, { pVolume, 0.76f } } },
            { "Basement", "Bass", { { pOsc1Wave, 1 }, { pOsc2Wave, 1 }, { pOsc2Range, 0 }, { pMix, 0.7f }, { pCutoff, 0.2f }, { pResonance, 0.2f }, { pFilterEnv, 0.06f }, { pDecay2, 0.3f },
                { pSustain2, 0 }, { pRelease1, 0.4f }, { pVelocity1, 0.1f }, { pVolume, 0.67f } } },
            { "Gravel Lorry", "Bass", { { pSync, on }, { pMix, 0.72f }, { pOsc2Semi, 4 }, { pOsc2Env, 0.45f }, { pCutoff, 0.46f }, { pResonance, 0.35f }, { pFilterEnv, 0.22f }, { pDecay2, 0.64f }, { pSustain2, 0.1f }, { pVolume, 0.85f } } },
            { "Dub Plate", "Bass", { { pOsc2Wave, 1 }, { pOsc2Range, 0 }, { pMix, 0.62f }, { pCutoff, 0.23f }, { pResonance, 0.5f }, { pFilterEnv, 0.2f }, { pDecay2, 0.7f }, { pSustain2, 0 },
                { pTrigger, trigAutoglide }, { pPortamento, 0.32f }, { pRelease1, 0.42f }, { pVolume, 0.83f } } },

            //=== Acid =========================================================
            { "Silver Line", "Acid", { { pMix, 0 }, { pCutoff, 0.3f }, { pResonance, 0.78f }, { pFilterEnv, 0.38f }, { pDecay2, 0.52f }, { pSustain2, 0 }, { pDecay1, 0.75f }, { pSustain1, 0.6f },
                { pRelease1, 0.15f }, { pTrigger, trigAutoglide }, { pPortamento, 0.3f }, { pVelocity1, 0.35f }, { pVelocity2, 0.6f }, { pVolume, 0.58f } } },
            { "Square Line", "Acid", { { pMix, 0 }, { pOsc1Wave, 1 }, { pCutoff, 0.27f }, { pResonance, 0.8f }, { pFilterEnv, 0.36f }, { pDecay2, 0.48f }, { pSustain2, 0 }, { pSustain1, 0.6f },
                { pRelease1, 0.15f }, { pTrigger, trigAutoglide }, { pPortamento, 0.3f }, { pVelocity1, 0.35f }, { pVelocity2, 0.6f }, { pVolume, 0.57f } } },
            { "Wet Tarmac", "Acid", { { pSlope, slope12 }, { pMix, 0 }, { pCutoff, 0.02f }, { pResonance, 0.95f }, { pFilterEnv, 0.55f }, { pDecay2, 0.56f }, { pSustain2, 0 }, { pRelease1, 0.2f },
                { pTrigger, trigAutoglide }, { pPortamento, 0.28f }, { pVelocity2, 0.5f }, { pVolume, 1.00f } } },
            { "Boiling Over", "Acid", { { pMix, 0.3f }, { pOsc2Detune, 0.2f }, { pCutoff, 0.32f }, { pResonance, 0.87f }, { pFilterEnv, 0.44f }, { pDecay2, 0.6f }, { pSustain2, 0 }, { pRelease1, 0.2f },
                { pTrigger, trigAutoglide }, { pPortamento, 0.3f }, { pVolume, 0.36f } } },
            { "Loose Screws", "Acid", { { pMix, 0.15f }, { pCutoff, 0.4f }, { pResonance, 0.76f }, { pFilterEnv, 0.2f }, { pFilterLfo, 0.29f }, { pLfoShape, lfoRandom }, { pLfoSync, 4 },
                { pDecay2, 0.4f }, { pSustain2, 0 }, { pRelease1, 0.2f }, { pVolume, 0.57f } } },

            //=== Lead =========================================================
            { "Plain Speaking", "Lead", { { pOsc2Detune, 0.32f }, { pCutoff, 0.6f }, { pResonance, 0.25f }, { pFilterEnv, 0.1f }, { pLfoSpeed, 0.61f }, { pLfoDelay, 0.55f }, { pOsc1Lfo, 0.1f }, { pOsc2Lfo, 0.1f },
                { pPortamento, 0.22f }, { pTrigger, trigSingle }, { pVolume, 0.79f } } },
            { "Glide Path", "Lead", { { pOsc1Wave, 1 }, { pOsc2Wave, 1 }, { pOsc2Range, 2 }, { pMix, 0.4f }, { pOsc2Detune, 0.2f }, { pCutoff, 0.5f }, { pResonance, 0.38f }, { pFilterEnv, 0.2f }, { pDecay2, 0.65f },
                { pPortamento, 0.5f }, { pTrigger, trigSingle }, { pRelease1, 0.5f }, { pVolume, 0.68f } } },
            { "Sync Tongue", "Lead", { { pSync, on }, { pMix, 1 }, { pOsc2Semi, 3 }, { pOsc2Env, 1 }, { pDecay2, 0.72f }, { pSustain2, 0.05f }, { pCutoff, 0.72f }, { pResonance, 0.15f }, { pFilterEnv, 0.05f }, { pVolume, 0.69f } } },
            { "Paper Saw", "Lead", { { pSync, on }, { pMix, 0.85f }, { pOsc2Semi, 7 }, { pOsc2Lfo, 0.75f }, { pLfoSpeed, 0.28f }, { pCutoff, 0.68f }, { pResonance, 0.2f }, { pFilterEnv, 0.1f }, { pVolume, 0.73f } } },
            { "Brass Hinge", "Lead", { { pOsc2Detune, 0.24f }, { pCutoff, 0.34f }, { pResonance, 0.18f }, { pFilterEnv, 0.42f }, { pAttack2, 0.48f }, { pDecay2, 0.7f }, { pSustain2, 0.55f }, { pAttack1, 0.3f },
                { pRelease1, 0.42f }, { pVelocity2, 0.4f }, { pVolume, 0.73f } } },
            { "Tin Whistle", "Lead", { { pMix, 0.1f }, { pOsc1Wave, 1 }, { pCutoff, 0.44f }, { pResonance, 1 }, { pFilterEnv, 0 }, { pLfoSpeed, 0.6f }, { pLfoDelay, 0.5f }, { pFilterLfo, 0.05f }, { pAttack1, 0.35f },
                { pRelease1, 0.45f }, { pPortamento, 0.3f }, { pTrigger, trigSingle }, { pVolume, 0.33f } } },
            { "Narrow Street", "Lead", { { pSlope, slope12 }, { pOsc1Wave, 1 }, { pOsc2Wave, 1 }, { pOsc1Pw, 1 }, { pOsc2Pw, -1 }, { pOsc2Range, 2 }, { pOsc2Detune, 0.2f }, { pCutoff, 0.35f }, { pResonance, 0.45f },
                { pFilterEnv, 0.25f }, { pVolume, 0.68f } } },

            //=== Zap ==========================================================
            { "Kick Start", "Zap", { { pMix, 0.5f }, { pOsc1Wave, 1 }, { pOsc2Wave, 1 }, { pOsc1Env, 1 }, { pOsc2Env, 1 }, { pCutoff, 0.02f }, { pResonance, 0.82f }, { pFilterEnv, 0.62f }, { pDecay2, 0.43f }, { pSustain2, 0 },
                { pDecay1, 0.62f }, { pSustain1, 0 }, { pRelease1, 0.55f }, { pVelocity1, 0.4f }, { pVolume, 0.50f } } },
            { "Zap Gun", "Zap", { { pMix, 0.2f }, { pCutoff, 0.05f }, { pResonance, 1 }, { pFilterEnv, 1 }, { pDecay2, 0.5f }, { pSustain2, 0 }, { pDecay1, 0.56f }, { pSustain1, 0 }, { pRelease1, 0.5f }, { pVolume, 0.64f } } },
            { "Low Tom", "Zap", { { pOsc1Wave, 1 }, { pOsc2Wave, 1 }, { pOsc1Env, 1 }, { pOsc2Env, 1 }, { pOsc2Semi, 5 }, { pCutoff, 0.24f }, { pResonance, 0.5f }, { pFilterEnv, 0.3f }, { pDecay2, 0.47f }, { pSustain2, 0 },
                { pDecay1, 0.62f }, { pSustain1, 0 }, { pRelease1, 0.58f }, { pVelocity1, 0.5f }, { pVolume, 0.82f } } },
            { "Tick Tock", "Zap", { { pOsc1Wave, 1 }, { pOsc2Range, 3 }, { pOsc2Semi, 6 }, { pCutoff, 0.5f }, { pResonance, 0.7f }, { pFilterEnv, 0.5f }, { pDecay2, 0.24f }, { pSustain2, 0 }, { pDecay1, 0.36f },
                { pSustain1, 0 }, { pRelease1, 0.3f }, { pVolume, 0.92f } } },

            //=== Moving =======================================================
            { "Wobble Board", "Moving", { { pOsc2Range, 0 }, { pOsc2Detune, 0.2f }, { pCutoff, 0.42f }, { pResonance, 0.5f }, { pFilterEnv, 0 }, { pFilterLfo, 0.34f }, { pLfoSync, 7 }, { pSustain1, 1 }, { pVolume, 0.75f } } },
            { "Pendulum", "Moving", { { pOsc1Wave, 1 }, { pOsc2Range, 0 }, { pCutoff, 0.4f }, { pResonance, 0.68f }, { pFilterEnv, 0 }, { pFilterLfo, 0.39f }, { pLfoSync, 13 }, { pSustain1, 1 }, { pVolume, 0.46f } } },
            { "Number Station", "Moving", { { pMix, 0.3f }, { pOsc2Range, 2 }, { pCutoff, 0.45f }, { pResonance, 0.74f }, { pFilterEnv, 0 }, { pFilterLfo, 0.43f }, { pLfoShape, lfoRandom }, { pLfoSync, 4 }, { pSustain1, 1 }, { pVolume, 0.41f } } },
            { "Falling Tiles", "Moving", { { pOsc2Detune, 0.25f }, { pCutoff, 0.4f }, { pResonance, 0.45f }, { pFilterEnv, 0 }, { pFilterLfo, 0.37f }, { pLfoShape, lfoSaw }, { pLfoSync, 4 }, { pSustain1, 1 }, { pVolume, 0.67f } } },
            { "Fog Lift", "Moving", { { pOsc2Detune, 0.36f }, { pOsc2Range, 0 }, { pCutoff, 0.24f }, { pResonance, 0.5f }, { pFilterEnv, 0.4f }, { pAttack2, 0.86f }, { pDecay2, 0.9f }, { pSustain2, 0.4f }, { pAttack1, 0.42f },
                { pRelease1, 0.65f }, { pSustain1, 1 }, { pVolume, 0.72f } } },

            //=== Poly =========================================================
            { "Room for Eight", "Poly", { { pPoly, on }, { pOsc2Detune, 0.3f }, { pCutoff, 0.46f }, { pResonance, 0.15f }, { pFilterEnv, 0.18f }, { pDecay2, 0.68f }, { pSustain2, 0.35f }, { pRelease1, 0.55f }, { pRelease2, 0.55f }, { pVolume, 0.52f } } },
            { "Soft Machinery", "Poly", { { pPoly, on }, { pOsc1Wave, 1 }, { pOsc1PwSource, pwLfo }, { pOsc1Pw, 0.9f }, { pLfoSpeed, 0.3f }, { pOsc2Detune, 0.34f }, { pCutoff, 0.44f }, { pResonance, 0.1f },
                { pFilterEnv, 0.14f }, { pAttack2, 0.66f }, { pDecay2, 0.85f }, { pSustain2, 0.6f }, { pAttack1, 0.6f }, { pRelease1, 0.7f }, { pRelease2, 0.72f }, { pSustain1, 0.95f }, { pVolume, 0.33f } } },
            { "Tape Brass", "Poly", { { pPoly, on }, { pOsc2Detune, 0.26f }, { pCutoff, 0.36f }, { pResonance, 0.12f }, { pFilterEnv, 0.32f }, { pAttack2, 0.45f }, { pDecay2, 0.72f }, { pSustain2, 0.55f }, { pAttack1, 0.32f },
                { pRelease1, 0.45f }, { pRelease2, 0.45f }, { pVelocity2, 0.45f }, { pVolume, 0.50f } } },
            { "Stab Wound Up", "Poly", { { pPoly, on }, { pOsc2Detune, 0.3f }, { pOsc2Wave, 1 }, { pCutoff, 0.4f }, { pResonance, 0.4f }, { pFilterEnv, 0.36f }, { pDecay2, 0.5f }, { pSustain2, 0 }, { pDecay1, 0.62f }, { pSustain1, 0 },
                { pRelease1, 0.5f }, { pVelocity2, 0.4f }, { pVolume, 0.68f } } },
            { "Echo Chord", "Poly", { { pPoly, on }, { pMix, 0.45f }, { pOsc2Semi, 7 }, { pSlope, slope12 }, { pCutoff, 0.0f }, { pResonance, 0.6f }, { pFilterEnv, 0.32f }, { pDecay2, 0.55f }, { pSustain2, 0 }, { pDecay1, 0.66f },
                { pSustain1, 0 }, { pRelease1, 0.62f }, { pVolume, 0.87f } } },
            { "Clockwork Keys", "Poly", { { pPoly, on }, { pOsc1Wave, 1 }, { pOsc2Wave, 1 }, { pOsc1Pw, 0.7f }, { pOsc2Range, 2 }, { pMix, 0.38f }, { pOsc2Detune, 0.12f }, { pCutoff, 0.42f }, { pResonance, 0.2f }, { pFilterEnv, 0.26f },
                { pDecay2, 0.6f }, { pSustain2, 0 }, { pDecay1, 0.78f }, { pSustain1, 0.12f }, { pRelease1, 0.5f }, { pVelocity1, 0.5f }, { pVelocity2, 0.5f }, { pVolume, 0.50f } } },
        };
        return list;
    }
}
