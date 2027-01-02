#pragma once
//==============================================================================
// WireMeter (7.6.2) - what the lights in a cable show (Colours > Wire): how loud an
// output is, a hundred times a second, for the last twenty seconds - so the lights
// run at one speed down a cable of any length. The audio thread writes it while an
// editor asks for it (wireLightsWanted); the patch area lets it run down the cable
// from its source to its end, so a kick is a flash on its way, a pad a steady glow.
//==============================================================================
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace aquanode
{
struct WireMeter
{
    static constexpr int kSize = 2048;              // (a power of two)
    static constexpr double kPerSecond = 100.0;

    std::array<std::atomic<std::uint8_t>, (size_t) kSize> lights {};

    // audio thread: what has come since the last one, and how loud that was
    float squares { 0.0f }, loudness { 0.0f };
    int looked { 0 };

    void hear (float meanSquare, int samples) noexcept { squares += meanSquare * (float) samples; looked += samples; }

    // one light: the effective level of these 10 ms (the mean of the squares' root), rising at once and
    // falling a little slower (so the single swings of a bass note do not flicker)
    void put (long long tick, float gain) noexcept
    {
        const float level = looked > 0 ? std::sqrt (squares / (float) looked) * gain : 0.0f;
        squares = 0.0f;
        looked = 0;
        loudness = level > loudness * 0.86f ? level : loudness * 0.86f;
        lights[(size_t) (tick & (kSize - 1))].store ((std::uint8_t) (light (loudness) * 255.0f + 0.5f), std::memory_order_relaxed);
    }
    float at (long long tick) const noexcept { return tick < 0 ? 0.0f : (float) lights[(size_t) (tick & (kSize - 1))].load (std::memory_order_relaxed) * (1.0f / 255.0f); }

    // how bright a level is, 0 to 1, about as the ear takes it: a full-scale sine is 1, 12 dB less half as
    // bright, 24 dB less a quarter, and under -54 dB it is dark
    static float light (float level) noexcept
    {
        const float amplitude = level * 1.41421356f;
        if (! (amplitude > 0.002f)) return 0.0f;
        const float l = (std::sqrt (amplitude) - 0.0447f) / (1.0f - 0.0447f);
        return l < 1.0f ? l : 1.0f;
    }
};
}
