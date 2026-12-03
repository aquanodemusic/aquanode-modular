#pragma once
// Aquanode Modular - AM-20

#include "PresetIO.h"
#include <initializer_list>
#include <cstring>

namespace am20::factory
{

constexpr float Tri = 0.0f, Saw1 = 1.0f / 3.0f, Pulse = 2.0f / 3.0f, Noise = 1.0f;
constexpr float Saw2 = 0.0f, Square = 1.0f / 3.0f, Pulse10 = 2.0f / 3.0f, Ring = 1.0f;
constexpr float S32 = 0.0f, S16 = 1.0f / 3.0f, S8 = 2.0f / 3.0f, S4 = 1.0f;
constexpr float V16 = 0.0f, V8 = 1.0f / 3.0f, V4 = 2.0f / 3.0f, V2 = 1.0f;
inline float semis (float st) { return 0.5f + st / 24.0f; }
inline float voices (int n) { return (float) (n - 1) / 31.0f; }
inline float unison (int n) { return (float) (n - 1) / 15.0f; }
inline float amount (float a) { return 0.5f + a / 10.0f; }

struct Set { int p; float v; };
struct Patch { int out, in; };

inline Preset make (const char* name, std::initializer_list<Set> sets, std::initializer_list<Patch> patches = {})
{
    Preset p; p.name = name;
    for (auto& s : sets) p.values[s.p] = s.v;
    for (auto& c : patches) p.cables.push_back ({ c.out, c.in });
    return p;
}

struct Sound { const char* name; float v[NumParams]; int c[17][2]; };
inline const std::vector<Sound>& sounds()
{
    static const std::vector<Sound> s {
        { "Glass Fog",
          { 0.666667f, 0.713564f, 0.333333f, 0.0f, 0.333333f, 1.0f, 0.333333f, 0.5f, 0.54256f, 0.37071f, 0.0f, 0.0f,
            0.502677f, 0.298138f, 0.0f, 0.82f, 0.652788f, 0.67552f, 0.1035f, 0.710339f, 0.0f, 0.58564f, 0.0f, 0.237764f,
            0.491096f, 0.0f, 0.367808f, 0.6468f, 0.85f, 0.51193f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f,
            1.0f, 0.0f, 0.225806f, 0.0666667f, 0.3f, 0.5f, 0.5f, 0.166667f, 0.12005f, 0.5f, 1.0f, 0.0f,
            0.777778f, 0.933333f, 0.142857f, 0.357143f, 0.5f, 0.5f, 0.75f, 0.75f, 0.4f, 0.5f, 0.5f, 0.5f,
            0.55f, 0.5f },
          { { 19, 9 }, { 6, 4 }, { 23, 2 } } },
        { "Kelp Forest",
          { 0.0f, 0.509324f, 0.333333f, 0.0f, 0.333333f, 0.708333f, 0.333333f, 0.5f, 0.872392f, 0.635254f, 0.0f, 0.0f,
            0.294003f, 0.50761f, 0.81f, 0.0f, 0.398848f, 0.3169f, 0.243f, 0.317487f, 0.495f, 0.18f, 0.0f, 0.00676901f,
            0.168088f, 0.0f, 0.374192f, 0.35068f, 0.85f, 0.59362f, 0.25f, 0.0f, 1.0f, 0.0f, 0.0f, 0.53f,
            1.0f, 0.0f, 0.225806f, 0.0f, 0.265f, 1.0f, 0.5f, 0.166667f, 0.07465f, 0.5f, 1.0f, 0.0f,
            0.111111f, 0.533333f, 0.0714286f, 0.142857f, 0.5f, 0.5f, 0.5f, 0.5f, 0.71f, 0.5f, 0.5f, 0.62f,
            0.62f, 0.5f },
          { { 23, 13 }, { 6, 4 } } },
        { "Twenty Lanterns",
          { 0.666667f, 0.518671f, 0.333333f, 0.0f, 0.333333f, 0.291667f, 0.333333f, 0.5f, 0.890176f, 0.633798f, 0.045f, 0.0f,
            0.38408f, 0.474298f, 0.0f, 0.0f, 0.416883f, 0.50342f, 0.0f, 0.274797f, 0.5f, 0.5166f, 0.0f, 0.0245588f,
            0.152716f, 0.0f, 0.162024f, 0.4068f, 0.753964f, 0.6541f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.56f,
            1.0f, 1.0f, 0.354839f, 0.0f, 0.3f, 1.0f, 0.5f, 0.166667f, 0.0946f, 0.5f, 0.0f, 0.0f,
            0.0f, 1.0f, 0.142857f, 0.0714286f, 0.5f, 0.5f, 0.75f, 0.745f, 0.5f, 0.5f, 0.5f, 0.5f,
            0.53f, 0.5f },
          { { 22, 5 }, { 1, 12 }, { 10, 13 } } },
        { "Brass Splinter",
          { 0.0f, 0.477561f, 0.666667f, 0.0f, 0.333333f, 0.625f, 0.666667f, 0.5f, 0.839152f, 0.620918f, 0.0f, 0.015f,
            0.504013f, 0.433507f, 0.0f, 0.0f, 0.82f, 0.2f, 0.25f, 0.425492f, 0.505f, 0.19176f, 0.0f, 0.109611f,
            0.465644f, 0.0f, 0.0f, 0.43528f, 0.631324f, 0.14398f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f,
            1.0f, 0.0f, 0.225806f, 0.0f, 0.335f, 0.54f, 0.5f, 0.166667f, 0.10085f, 0.5f, 0.0f, 0.0f,
            0.0f, 1.0f, 0.0714286f, 0.357143f, 0.5f, 0.5f, 0.65f, 0.535f, 0.9f, 0.5f, 0.5f, 0.5f,
            0.5f, 0.5f },
          { { 22, 5 } } },
        { "Morse Ripple",
          { 0.666667f, 0.656393f, 0.333333f, 0.0f, 0.333333f, 0.916667f, 0.333333f, 0.5f, 0.954232f, 0.76f, 0.0f, 0.0f,
            0.518545f, 0.501936f, 0.0f, 0.805f, 0.190693f, 0.2f, 0.2835f, 0.772808f, 0.405f, 0.6192f, 0.0f, 0.0511144f,
            0.533684f, 0.0f, 0.0f, 0.60956f, 1.0f, 0.51676f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f,
            1.0f, 0.0f, 0.225806f, 0.0666667f, 0.375f, 1.0f, 0.5f, 0.166667f, 0.09175f, 0.5f, 1.0f, 1.0f,
            0.777778f, 1.0f, 0.0714286f, 0.357143f, 0.5f, 0.5f, 0.545f, 0.5f, 0.605f, 0.5f, 0.5f, 0.54f,
            0.5f, 0.5f },
          { { 6, 9 }, { 16, 0 } } },
        { "Spring Whistle",
          { 0.0f, 0.349706f, 0.666667f, 0.1776f, 0.333333f, 0.502917f, 0.666667f, 0.5f, 0.810952f, 0.674522f, 0.0f, 0.0f,
            0.518367f, 0.31009f, 0.41f, 0.0f, 0.446222f, 0.41422f, 0.0f, 0.398613f, 0.74f, 0.39288f, 0.0f, 0.0953917f,
            0.156412f, 0.0f, 0.012504f, 0.64504f, 0.3f, 0.10258f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f,
            0.0f, 0.0f, 0.0f, 0.0f, 0.3f, 0.0f, 0.5f, 0.166667f, 0.05975f, 0.5f, 1.0f, 1.0f,
            0.333333f, 1.0f, 0.142857f, 0.357143f, 0.5f, 0.79f, 0.84f, 0.75f, 0.425f, 0.5f, 0.5f, 0.595f,
            0.655f, 0.5f },
          { { 1, 17 } } },
        { "Copper Saw",
          { 0.666667f, 0.799025f, 0.333333f, 0.0f, 1.0f, 0.0f, 0.333333f, 0.5f, 1.0f, 0.76f, 0.49f, 1.0f,
            0.328485f, 0.347856f, 0.4f, 0.0f, 0.63664f, 0.26216f, 0.1485f, 0.619494f, 0.5f, 0.38456f, 0.0f, 0.327263f,
            0.511256f, 0.0f, 0.01596f, 0.76936f, 0.656664f, 0.64027f, 0.5f, 0.615f, 0.615f, 1.0f, 0.0f, 0.83f,
            0.0f, 0.0f, 0.0322581f, 0.0f, 1.0f, 0.42f, 0.5f, 0.166667f, 0.09585f, 0.5f, 0.0f, 0.0f,
            0.0f, 1.0f, 0.0714286f, 0.357143f, 0.5f, 0.5f, 0.5f, 0.5f, 0.765f, 0.5f, 0.5f, 0.64f,
            0.5f, 0.5f },
          { { 30, 25 }, { 20, 0 }, { 23, 2 } } },
        { "Heron Glide",
          { 0.0f, 0.267078f, 0.333333f, 0.15f, 0.333333f, 1.0f, 0.333333f, 0.5f, 0.691696f, 0.480941f, 0.0f, 1.0f,
            0.1398f, 0.6f, 0.0f, 0.0f, 0.392343f, 0.64148f, 0.25f, 0.756302f, 0.5f, 0.53028f, 0.0f, 0.282975f,
            0.85f, 0.0f, 0.24096f, 0.74532f, 0.644932f, 0.24028f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f,
            1.0f, 1.0f, 0.16129f, 0.0f, 0.3f, 0.0f, 0.5f, 0.166667f, 0.07905f, 0.5f, 0.0f, 0.0f,
            0.0f, 1.0f, 0.0714286f, 0.357143f, 0.5f, 0.5f, 0.5f, 0.5f, 0.64f, 0.5f, 0.5f, 0.5f,
            0.5f, 0.5f },
          { { 6, 4 } } },
        { "Flint Spark",
          { 0.666667f, 0.319464f, 0.666667f, 0.0f, 0.333333f, 0.666667f, 0.666667f, 0.5f, 0.4f, 0.76f, 0.0f, 0.0f,
            0.37524f, 0.259478f, 0.0f, 0.425f, 0.34352f, 0.4253f, 0.0f, 0.838738f, 0.5f, 0.53728f, 0.0f, 0.0684701f,
            0.157028f, 0.0f, 0.417912f, 0.62036f, 0.928796f, 0.1f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f,
            0.0f, 0.0f, 0.0f, 0.0f, 0.235f, 0.5f, 0.5f, 0.166667f, 0.0871f, 0.5f, 0.0f, 0.0f,
            0.0f, 0.8f, 0.142857f, 0.357143f, 0.5f, 0.5f, 0.75f, 0.75f, 0.5f, 0.5f, 0.5f, 0.5f,
            0.5f, 0.5f },
          { { 10, 13 } } },
        { "Tide Glide A",
          { 0.333333f, 0.408504f, 0.666667f, 0.27498f, 1.0f, 0.791667f, 0.666667f, 0.5f, 0.909904f, 0.76f, 0.0f, 0.665f,
            0.501148f, 0.324518f, 0.9f, 0.0f, 0.430403f, 0.3704f, 0.276f, 0.213056f, 0.0f, 0.52212f, 0.0f, 0.00762403f,
            0.392564f, 0.0f, 0.13632f, 0.15f, 0.3f, 0.18301f, 0.935f, 0.0f, 1.0f, 0.0f, 0.0f, 0.74f,
            0.0f, 0.0f, 0.0322581f, 0.0666667f, 0.28f, 1.0f, 0.5f, 0.166667f, 0.0602f, 0.5f, 1.0f, 1.0f,
            0.555556f, 1.0f, 0.0714286f, 0.357143f, 0.5f, 0.5f, 0.5f, 0.5f, 0.725f, 0.5f, 0.5f, 0.5f,
            0.5f, 0.5f },
          { { 19, 12 }, { 6, 4 }, { 22, 5 } } },
        { "Tide Glide B",
          { 0.666667f, 0.604037f, 0.333333f, 0.40684f, 0.333333f, 1.0f, 0.333333f, 0.5f, 0.830032f, 0.586019f, 0.0f, 0.0f,
            0.351482f, 0.423206f, 1.0f, 0.83f, 0.490998f, 0.3417f, 0.2985f, 0.303315f, 0.0f, 0.39024f, 0.0f, 0.473724f,
            0.15f, 0.0f, 0.022344f, 0.48428f, 0.527136f, 0.56794f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.605f,
            1.0f, 1.0f, 0.0967742f, 0.0666667f, 0.315f, 1.0f, 0.5f, 0.166667f, 0.0936f, 0.5f, 1.0f, 1.0f,
            0.555556f, 1.0f, 0.0714286f, 0.357143f, 0.5f, 0.5f, 0.53f, 0.53f, 0.8f, 0.5f, 0.5f, 0.57f,
            0.49f, 0.5f },
          { { 6, 26 }, { 23, 2 }, { 16, 0 } } },
        { "Brine Bass",
          { 0.0f, 0.587292f, 0.666667f, 0.10468f, 0.333333f, 0.708333f, 0.666667f, 0.5f, 0.4f, 0.76f, 0.0f, 0.0f,
            0.131f, 0.59135f, 0.0f, 0.0f, 0.514985f, 0.35776f, 0.358f, 0.667787f, 0.5f, 0.3498f, 0.0f, 0.0542359f,
            0.15f, 0.0f, 0.0f, 0.55032f, 0.90172f, 0.1f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f,
            0.0f, 0.0f, 0.0f, 0.0f, 0.3f, 0.0f, 0.5f, 0.166667f, 0.055f, 0.5f, 0.0f, 0.0f,
            0.0f, 1.0f, 0.0714286f, 0.142857f, 0.5f, 0.5f, 0.5f, 0.64f, 0.5f, 0.5f, 0.5f, 0.5f,
            0.73f, 0.5f },
          { { 1, 17 } } },
        { "Knuckle Bass",
          { 0.666667f, 0.415722f, 0.666667f, 0.0f, 0.333333f, 0.291667f, 0.666667f, 0.5f, 0.4f, 0.76f, 0.0f, 1.0f,
            0.12f, 0.6f, 0.0f, 0.0f, 0.78796f, 0.2093f, 0.0f, 0.739056f, 0.5f, 0.6346f, 0.0f, 0.00353665f,
            0.167024f, 0.0f, 0.010464f, 0.85f, 0.3f, 0.1f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f,
            0.0f, 0.0f, 0.0f, 0.0f, 0.3f, 0.535f, 0.5f, 0.166667f, 0.1477f, 0.5f, 0.0f, 0.0f,
            0.0f, 1.0f, 0.0714286f, 0.357143f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f,
            0.5f, 0.5f },
          { { 10, 5 }, { 29, 9 }, { 23, 2 } } },
        { "Undertow Swell",
          { 0.333333f, 0.305933f, 0.666667f, 0.0f, 0.333333f, 0.625f, 0.666667f, 0.5f, 0.4f, 0.76f, 0.0f, 0.0f,
            0.14228f, 0.6f, 0.0f, 0.0f, 0.434213f, 0.65404f, 0.0f, 0.521364f, 1.0f, 0.36896f, 0.0f, 0.168904f,
            0.299156f, 0.0f, 0.0f, 0.64052f, 0.3f, 0.23398f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f,
            0.0f, 0.0f, 0.0f, 0.0f, 0.3f, 0.0f, 0.5f, 0.166667f, 0.1264f, 0.5f, 0.0f, 0.0f,
            0.0f, 1.0f, 0.142857f, 0.357143f, 0.5f, 0.5f, 0.5f, 0.71f, 0.375f, 0.5f, 0.5f, 0.715f,
            0.635f, 0.5f },
          { { 6, 4 } } },
        { "Ten Candles",
          { 0.333333f, 0.65848f, 0.333333f, 0.0f, 0.0f, 0.916667f, 0.333333f, 0.5f, 0.567736f, 0.374294f, 0.0f, 0.0f,
            0.27745f, 0.366557f, 0.67f, 0.0f, 0.393845f, 0.69752f, 0.0f, 0.211358f, 0.69f, 0.18f, 0.0f, 0.337571f,
            0.550512f, 0.0f, 0.154728f, 0.54332f, 0.528984f, 0.31303f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f,
            1.0f, 0.0f, 0.290323f, 0.0666667f, 0.3f, 1.0f, 0.5f, 0.166667f, 0.1387f, 0.5f, 1.0f, 0.0f,
            0.0f, 1.0f, 0.0714286f, 0.214286f, 0.5f, 0.5f, 0.56f, 0.47f, 0.5f, 0.5f, 0.5f, 0.46f,
            0.53f, 0.5f },
          { { 6, 2 }, { 10, 13 } } },
        { "Pebble Tone",
          { 0.0f, 0.368861f, 0.333333f, 0.22754f, 0.0f, 0.502917f, 0.333333f, 0.5f, 1.0f, 0.76f, 0.0f, 0.0f,
            0.12f, 0.44736f, 0.385f, 0.0f, 0.598592f, 0.39784f, 0.25f, 0.328096f, 0.5f, 0.65092f, 0.315f, 0.075131f,
            0.428936f, 0.0f, 0.0f, 0.42536f, 1.0f, 0.31891f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.96f,
            1.0f, 0.0f, 0.225806f, 0.0666667f, 0.3f, 1.0f, 0.5f, 1.0f, 0.51f, 0.5f, 0.0f, 0.0f,
            0.0f, 0.533333f, 0.0714286f, 0.214286f, 0.5f, 0.5f, 0.85f, 0.76f, 0.495f, 0.5f, 0.5f, 0.5f,
            0.5f, 0.5f },
          { { 27, 2 }, { 23, 12 }, { 22, 5 } } },
        { "Vaporizing Pad",
          { 0.333333f, 0.0f, 0.666667f, 0.0f, 0.0f, 0.791667f, 0.333333f, 0.5f, 0.265f, 0.255f, 0.0f, 0.0f,
            0.648438f, 0.61f, 0.0f, 0.82f, 0.492188f, 0.465f, 0.345f, 0.0f, 1.0f, 0.41f, 0.0f, 0.36f,
            0.525f, 0.0f, 0.28f, 0.5f, 1.0f, 0.525f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f,
            1.0f, 0.0f, 0.225806f, 0.0666667f, 0.3f, 0.5f, 0.5f, 0.166667f, 0.05f, 0.5f, 1.0f, 0.0f,
            0.777778f, 0.933333f, 0.142857f, 0.357143f, 0.5f, 0.5f, 0.75f, 0.75f, 0.4f, 0.5f, 0.5f, 0.5f,
            0.55f, 0.5f },
          { { 19, 2 }, { 6, 4 } } },
    };
    return s;
}

inline std::vector<Preset> presets()
{

    const std::initializer_list<Patch> wheelVibrato { { jMgTri, jMvcaIn }, { jWheel, jMvcaCtl }, { jMvcaOut, jTotal } };
    std::vector<Preset> v;
    v.push_back (make ("Init", {}));
    const Sound* kept = nullptr;
    for (auto& snd : sounds())
    {
        if (std::strcmp (snd.name, "Vaporizing Pad") == 0) { kept = &snd; continue; }
        Preset p; p.name = snd.name;
        for (int i = 0; i < NumParams; ++i) p.values[i] = snd.v[i];
        for (auto& c : snd.c) if (c[0] != c[1]) p.cables.push_back ({ c[0], c[1] });
        v.push_back (p);
    }
    v.push_back (make ("Fat Mono Bass", { { Assign, 0 }, { VCO1Wave, Saw1 }, { VCO1Scale, S16 }, { VCO2Wave, Square }, { VCO2Scale, V16 }, { VCO2Tune, semis (0.08f) },
                                          { VCO1Level, 0.95f }, { VCO2Level, 0.8f }, { HPFCut, 0.12f }, { LPFCut, 0.33f }, { LPFPeak, 0.5f }, { LPFEG2, 0.72f },
                                          { EG2Attack, 0.0f }, { EG2Decay, 0.38f }, { EG2Sustain, 0.3f }, { EG2Release, 0.15f }, { Porta, 0.0f } }));
    v.push_back (make ("Acid Squelch", { { Assign, 0 }, { VCO1Wave, Saw1 }, { VCO1Scale, S16 }, { VCO1Level, 1.0f }, { LPFCut, 0.28f }, { LPFPeak, 0.74f },
                                         { LPFEG2, 0.82f }, { HPFCut, 0.1f }, { EG2Decay, 0.32f }, { EG2Sustain, 0.0f }, { EG2Release, 0.12f },
                                         { Porta, 0.45f }, { ExtSrc1, 1.0f / 14.0f }, { Ext1LPF, amount (0.8f) } }));
    v.push_back (make ("Screaming Lead", { { Assign, 0 }, { VCO1Wave, Saw1 }, { VCO1Scale, S8 }, { VCO2Wave, Square }, { VCO2Scale, V8 }, { VCO2Tune, semis (0.12f) },
                                           { VCO1Level, 0.9f }, { VCO2Level, 0.75f }, { HPFCut, 0.32f }, { HPFPeak, 0.68f }, { LPFCut, 0.56f }, { LPFPeak, 0.66f },
                                           { LPFEG2, 0.45f }, { EG2Attack, 0.05f }, { EG2Decay, 0.5f }, { EG2Sustain, 0.7f }, { EG2Release, 0.25f },
                                           { Porta, 0.32f }, { PitchMG, 0.25f }, { MGFreq, 0.28f }, { MGWave, 0.5f } }, wheelVibrato));
    v.push_back (make ("Ring Bell", { { VCO1Level, 0.0f }, { VCO1Wave, Pulse }, { VCO2Wave, Ring }, { VCO2Tune, semis (5.4f) }, { VCO2Level, 0.9f },
                                      { HPFCut, 0.25f }, { LPFCut, 0.78f }, { LPFPeak, 0.2f }, { EG2Attack, 0.0f }, { EG2Decay, 0.62f }, { EG2Sustain, 0.0f },
                                      { EG2Release, 0.58f } }));
    v.push_back (make ("Analog Strings", { { PolyVoices, voices (8) }, { UnisonVoices, unison (2) }, { UnisonDetune, 0.22f }, { UnisonSpread, 0.7f },
                                           { VCO1Wave, Saw1 }, { VCO2Wave, Saw2 }, { VCO2Scale, V8 }, { VCO2Tune, semis (0.1f) }, { VCO1Level, 0.8f }, { VCO2Level, 0.8f },
                                           { HPFCut, 0.3f }, { LPFCut, 0.56f }, { LPFPeak, 0.12f }, { LPFEG2, 0.2f },
                                           { EG2Attack, 0.45f }, { EG2Decay, 0.5f }, { EG2Sustain, 0.85f }, { EG2Release, 0.56f },
                                           { PitchMG, 0.04f }, { MGFreq, 0.27f }, { Analog, 0.3f } }));
    v.push_back (make ("Slow Sweep Pad", { { PolyVoices, voices (8) }, { VCO1Wave, Pulse }, { VCO1PW, 0.35f }, { VCO2Wave, Saw2 }, { VCO2Scale, V8 }, { VCO2Tune, semis (-0.08f) },
                                           { VCO1Level, 0.85f }, { VCO2Level, 0.7f }, { LPFCut, 0.46f }, { LPFPeak, 0.58f }, { LPFMG, 0.38f },
                                           { MGFreq, 0.012f }, { MGWave, 0.5f }, { EG2Attack, 0.58f }, { EG2Decay, 0.6f }, { EG2Sustain, 0.9f }, { EG2Release, 0.62f } }));
    v.push_back (make ("S&H Bleeps", { { Assign, 0 }, { VCO1Level, 0.0f }, { LPFCut, 0.46f }, { LPFPeak, 0.84f }, { LPFEG2, 0.55f },
                                       { MGFreq, 0.3f }, { MGWave, 0.5f }, { EG2Sustain, 1.0f }, { EG2Release, 0.35f } },
                                     { { jPink, jShIn }, { jMgRect, jShClock }, { jShOut, jLpCut } }));
    v.push_back (make ("Noise Snare", { { VCO1Wave, Noise }, { VCO1Level, 1.0f }, { VCO2Wave, Square }, { VCO2Scale, V4 }, { VCO2Level, 0.35f },
                                        { HPFCut, 0.42f }, { HPFPeak, 0.35f }, { LPFCut, 0.74f }, { EG2Decay, 0.3f }, { EG2Sustain, 0.0f }, { EG2Release, 0.3f } }));
    v.push_back (make ("Wobble Bass", { { Assign, 0 }, { VCO1Wave, Saw1 }, { VCO1Scale, S16 }, { VCO2Wave, Square }, { VCO2Scale, V16 }, { VCO1Level, 0.9f }, { VCO2Level, 0.9f },
                                        { LPFCut, 0.3f }, { LPFPeak, 0.62f }, { LPFMG, 0.55f }, { MGWave, 0.5f }, { MGTempoSync, 1.0f }, { MGBaseNote, 5.0f / 9.0f },
                                        { MGTimes, 1.0f }, { MGKeySync, 1.0f }, { EG2Sustain, 1.0f }, { EG2Release, 0.1f } }));
    v.push_back (make ("Laser Zap", { { Assign, 0 }, { VCO1Wave, Pulse }, { VCO1PW, 0.2f }, { VCO1Level, 1.0f }, { PitchEG1, 0.6f }, { EG1Attack, 0.33f },
                                      { LPFCut, 0.7f }, { LPFPeak, 0.4f }, { EG2Decay, 0.45f }, { EG2Sustain, 0.0f }, { EG2Release, 0.4f } },
                                    { { jEg1Rev, jFreq } }));
    v.push_back (make ("Brass Section", { { PolyVoices, voices (8) }, { VCO1Wave, Saw1 }, { VCO2Wave, Saw2 }, { VCO2Scale, V8 }, { VCO2Tune, semis (0.07f) },
                                          { VCO1Level, 0.85f }, { VCO2Level, 0.8f }, { HPFCut, 0.22f }, { LPFCut, 0.4f }, { LPFPeak, 0.3f }, { LPFEG2, 0.52f },
                                          { EG2Attack, 0.22f }, { EG2Decay, 0.45f }, { EG2Sustain, 0.62f }, { EG2Release, 0.33f },
                                          { ExtSrc1, 1.0f / 14.0f }, { Ext1LPF, amount (0.6f) }, { Ext1Amp, amount (1.5f) } }));
    v.push_back (make ("Combo Organ", { { PolyVoices, voices (8) }, { VCO1Wave, Pulse }, { VCO1PW, 0.0f }, { VCO2Wave, Square }, { VCO2Scale, V4 },
                                        { VCO1Level, 0.8f }, { VCO2Level, 0.55f }, { LPFCut, 0.72f }, { LPFPeak, 0.1f }, { HPFCut, 0.2f },
                                        { EG2Attack, 0.02f }, { EG2Decay, 0.5f }, { EG2Sustain, 1.0f }, { EG2Release, 0.12f } }, wheelVibrato));
    v.push_back (make ("Analog Kick", { { Assign, 0 }, { VCO1Wave, Tri }, { VCO1Scale, S16 }, { VCO1Level, 1.0f }, { PitchEG1, 0.62f }, { EG1Attack, 0.25f },
                                        { LPFCut, 0.55f }, { EG2Decay, 0.42f }, { EG2Sustain, 0.0f }, { EG2Release, 0.38f } },
                                      { { jEg1Rev, jFreq } }));
    v.push_back (make ("Resonant Pluck", { { PolyVoices, voices (8) }, { VCO1Wave, Saw1 }, { VCO2Wave, Pulse10 }, { VCO2Scale, V8 }, { VCO1Level, 0.85f }, { VCO2Level, 0.6f },
                                           { HPFCut, 0.42f }, { HPFPeak, 0.72f }, { HPFEG2, 0.55f }, { LPFCut, 0.62f }, { LPFPeak, 0.35f },
                                           { EG2Decay, 0.42f }, { EG2Sustain, 0.0f }, { EG2Release, 0.4f } }));
    v.push_back (make ("Hollow Tones", { { PolyVoices, voices (6) }, { VCO1Wave, Tri }, { VCO2Wave, Pulse10 }, { VCO2Scale, V4 }, { VCO2Tune, semis (7.0f) },
                                              { VCO1Level, 0.9f }, { VCO2Level, 0.45f }, { LPFCut, 0.6f }, { LPFPeak, 0.55f }, { LPFEG2, 0.4f },
                                              { EG2Attack, 0.1f }, { EG2Decay, 0.55f }, { EG2Sustain, 0.5f }, { EG2Release, 0.5f }, { PitchMG, 0.05f }, { MGFreq, 0.3f } }));
    v.push_back (make ("Feedback Growl", { { Assign, 0 }, { VCO1Wave, Saw1 }, { VCO1Scale, S16 }, { VCO1Level, 0.8f }, { LPFCut, 0.42f }, { LPFPeak, 0.45f }, { LPFEG2, 0.5f },
                                           { ESPLevel, 0.45f }, { ESPLowCut, 0.15f }, { ESPHighCut, 0.55f }, { EG2Decay, 0.5f }, { EG2Sustain, 0.6f }, { EG2Release, 0.2f } },
                                         { { jSigOut, jEspIn }, { jEspBpf, jExtSig } }));

    if (kept != nullptr)
    {
        Preset p; p.name = kept->name;
        for (int i = 0; i < NumParams; ++i) p.values[i] = kept->v[i];
        for (auto& c : kept->c) if (c[0] != c[1]) p.cables.push_back ({ c[0], c[1] });
        v.push_back (p);
    }
    return v;
}
}
