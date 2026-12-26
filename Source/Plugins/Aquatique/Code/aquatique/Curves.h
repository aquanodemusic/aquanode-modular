#pragma once
// Aquanode Modular - Aquatique

#include <array>
#include <cmath>
#include <cstdint>
#include <algorithm>
#include <functional>
#include <vector>

namespace aquatique::curves
{
struct Bp { float u, v; };

struct Curve
{
    std::vector<Bp> pts;
    const char* name { "" };
    const Bp* p { nullptr };
    int n { 0 };
};

namespace detail
{
    constexpr float kTwoPi = 6.2831853f;

    inline float hash01 (uint32_t k, uint32_t seed)
    {
        uint32_t v = k * 2654435761u ^ (seed * 40503u + 0x9e3779b9u);
        v ^= v >> 13; v *= 0x5bd1e995u; v ^= v >> 15;
        return (float) (v & 0xffff) / 65535.0f;
    }

    inline std::vector<Bp> sampled (const std::function<float (float)>& f, int n = 64)
    {
        std::vector<Bp> v;
        v.reserve ((size_t) n + 1);
        for (int i = 0; i <= n; ++i) { const float u = (float) i / (float) n; v.push_back ({ u, f (u) }); }
        return v;
    }

    inline std::vector<Bp> steps (const std::vector<float>& levels)
    {
        std::vector<Bp> v;
        const int n = (int) levels.size();
        const float edge = 0.002f;
        for (int i = 0; i < n; ++i)
        {
            const float a = (float) i / (float) n, b = (float) (i + 1) / (float) n;
            v.push_back ({ i == 0 ? 0.0f : a + edge, levels[(size_t) i] });
            v.push_back ({ b, levels[(size_t) i] });
        }
        return v;
    }

    inline void finish (Curve& c) { c.p = c.pts.data(); c.n = (int) c.pts.size(); }

    struct LfoSet
    {
        std::array<Curve, 31> c;
        LfoSet()
        {
            int i = 0;
            auto add = [&] (const char* name, std::vector<Bp> pts) { c[(size_t) i].name = name; c[(size_t) i].pts = std::move (pts); ++i; };

            add ("Drop A", sampled ([] (float u) { return 1.0f - 2.0f * std::pow (u, 0.5f); }));
            add ("Drop B", sampled ([] (float u) { return 1.0f - 2.0f * std::pow (u, 2.0f); }));
            add ("Drop C", sampled ([] (float u) { return u < 0.6f ? 1.0f - 2.0f * (u / 0.6f) : -1.0f + 0.5f * (u - 0.6f) / 0.4f; }));
            add ("Drop D", sampled ([] (float u) { return 2.0f * std::exp (-5.0f * u) - 1.0f; }));
            add ("Drop E", sampled ([] (float u) { return std::cos (3.14159265f * u) * (1.0f - 0.3f * std::sin (kTwoPi * 3.0f * u)); }));

            const int counts[4] = { 4, 6, 8, 16 };
            const char* stepNames[4] = { "Dice Steps 4", "Dice Steps 6", "Dice Steps 8", "Dice Steps 16" };
            for (int k = 0; k < 4; ++k)
            {
                std::vector<float> lv;
                for (int s = 0; s < counts[k]; ++s) lv.push_back (2.0f * hash01 ((uint32_t) s, (uint32_t) (k + 11)) - 1.0f);
                add (stepNames[k], steps (lv));
            }

            const float bendPow[9] = { 0.35f, 0.5f, 0.7f, 1.4f, 2.0f, 3.0f, 0.5f, 2.0f, 4.0f };
            const char* bendNames[9] = { "Bend 1", "Bend 2", "Bend 3", "Bend 4", "Bend 5", "Bend 6", "Bend 7", "Bend 8", "Bend 9" };
            for (int k = 0; k < 9; ++k)
            {
                const float pw = bendPow[k];
                const bool twice = k >= 6;
                add (bendNames[k], sampled ([pw, twice] (float u)
                {
                    const float w = std::pow (u, pw);
                    return twice ? std::sin (kTwoPi * w) * std::cos (3.14159265f * u * 0.5f) : std::sin (kTwoPi * w);
                }));
            }
            add ("Noise", { { 0.0f, 0.0f }, { 1.0f, 0.0f } });
            add ("Exp Fall x2", sampled ([] (float u) { const float x = std::fmod (2.0f * u, 1.0f); return 2.0f * std::exp (-4.0f * x) - 1.0f; }, 128));
            add ("Exp Fall x4", sampled ([] (float u) { const float x = std::fmod (4.0f * u, 1.0f); return 2.0f * std::exp (-4.0f * x) - 1.0f; }, 128));
            add ("Shuffle Fall", sampled ([] (float u)
            {
                const float x = u < 0.6f ? u / 0.6f : (u - 0.6f) / 0.4f;
                return 2.0f * std::exp (-4.0f * x) - 1.0f;
            }, 128));
            add ("Three Ramps", sampled ([] (float u) { const float x = std::fmod (3.0f * u, 1.0f); return 2.0f * x - 1.0f; }, 96));
            add ("Pulse (uni)", { { 0.0f, 1.0f }, { 0.25f, 1.0f }, { 0.252f, 0.0f }, { 1.0f, 0.0f } });
            add ("Vibrato", sampled ([] (float u) { return std::sin (kTwoPi * u) * 0.8f + 0.2f * std::sin (kTwoPi * 2.0f * u); }));
            add ("Vibrato Duo", sampled ([] (float u) { return 0.6f * std::sin (kTwoPi * u) + 0.4f * std::sin (kTwoPi * 3.0f * u); }));
            add ("Flat", { { 0.0f, 1.0f }, { 1.0f, 1.0f } });
            add ("Ramp Up (uni)", { { 0.0f, 0.0f }, { 0.75f, 1.0f }, { 1.0f, 0.0f } });
            add ("Sine (uni)", sampled ([] (float u) { return 0.5f - 0.5f * std::cos (kTwoPi * u); }));
            add ("Triangle (uni)", { { 0.0f, 0.0f }, { 0.5f, 1.0f }, { 1.0f, 0.0f } });
            add ("Gable", sampled ([] (float u) { return std::pow (std::sin (3.14159265f * u), 0.6f); }));
            for (auto& x : c) finish (x);
        }
    };

    struct PerfSet
    {
        std::array<Curve, 16> c;
        PerfSet()
        {
            int i = 0;
            auto add = [&] (const char* name, std::vector<Bp> pts) { c[(size_t) i].name = name; c[(size_t) i].pts = std::move (pts); ++i; };
            auto rise = [] (const std::function<float (float)>& f) { auto v = sampled (f, 32); v.back().u = 0.998f; v.push_back ({ 1.0f, f (0.0f) }); return v; };
            add ("Rise", rise ([] (float u) { return u; }));
            add ("Fall", rise ([] (float u) { return 1.0f - u; }));
            add ("Rise Steep", rise ([] (float u) { return u * u * u; }));
            add ("Fall Steep", rise ([] (float u) { return (1.0f - u) * (1.0f - u) * (1.0f - u); }));
            add ("Rise Soft", rise ([] (float u) { return 1.0f - (1.0f - u) * (1.0f - u); }));
            add ("Fall Soft", rise ([] (float u) { return 1.0f - u * u; }));
            add ("Rise Half-Sine", rise ([] (float u) { return std::sin (1.5707963f * u); }));
            add ("Fall Half-Sine", rise ([] (float u) { return std::cos (1.5707963f * u); }));
            add ("Hold", { { 0.0f, 1.0f }, { 1.0f, 1.0f } });
            add ("Rounded Hold", sampled ([] (float u) { return std::min (1.0f, 6.0f * std::sin (3.14159265f * u)); }, 48));
            add ("Peak", { { 0.0f, 0.0f }, { 0.5f, 1.0f }, { 1.0f, 0.0f } });
            add ("Arch", sampled ([] (float u) { return std::sin (3.14159265f * u); }, 48));
            const int reps[4] = { 2, 3, 4, 6 };
            const char* repNames[4] = { "Fall x2", "Fall x3", "Fall x4", "Fall x6" };
            for (int k = 0; k < 4; ++k)
            {
                const int n = reps[k];
                std::vector<Bp> v;
                for (int r = 0; r < n; ++r)
                {
                    const float a = (float) r / (float) n, b = (float) (r + 1) / (float) n;
                    for (int j = 0; j <= 8; ++j)
                    {
                        const float x = (float) j / 8.0f;
                        v.push_back ({ a + (b - a) * x * (r + 1 == n && j == 8 ? 0.998f : 0.995f), (1.0f - x) * (1.0f - x) });
                    }
                }
                v.push_back ({ 1.0f, 1.0f });
                add (repNames[k], std::move (v));
            }
            for (auto& x : c) finish (x);
        }
    };

    struct EnvSet
    {
        std::array<Curve, 22> c;
        EnvSet()
        {
            int i = 0;
            auto add = [&] (const char* name, std::vector<Bp> pts) { c[(size_t) i].name = name; c[(size_t) i].pts = std::move (pts); ++i; };

            auto walk = [] (uint32_t seed, float amount, int bumps)
            {
                return sampled ([seed, amount, bumps] (float u)
                {
                    float w = 0.0f;
                    for (int k = 1; k <= bumps; ++k)
                        w += (hash01 ((uint32_t) k, seed) - 0.5f) * std::sin (3.14159265f * (float) k * u) / (float) k;
                    return std::clamp (u + amount * w, 0.0f, 1.0f);
                }, 96);
            };
            add ("Linear", { { 0.0f, 0.0f }, { 1.0f, 1.0f } });
            add ("S-Curve", sampled ([] (float u) { return 0.5f - 0.5f * std::cos (3.14159265f * u); }));
            add ("Wild 1", walk (101u, 2.2f, 24));
            add ("Wild 2", walk (202u, 2.6f, 32));
            add ("Contour 1", walk (11u, 1.2f, 6));
            add ("Contour 2", walk (12u, 1.4f, 8));
            add ("Contour 3", walk (13u, 1.0f, 10));
            add ("Contour 4", walk (14u, 1.3f, 5));
            add ("Contour 5", walk (15u, 1.6f, 12));
            add ("Contour 6", walk (16u, 1.1f, 7));
            {
                std::vector<float> lv;
                for (int s = 0; s < 6; ++s) lv.push_back ((float) s / 5.0f);
                auto v = steps (lv); v.back().v = 1.0f;
                add ("Stairs", std::move (v));
            }
            const float turns[3] = { 1.5f, 2.5f, 3.5f };
            const char* zig[3] = { "Zigzag 1.5", "Zigzag 2.5", "Zigzag 3.5" };
            const char* wav[3] = { "Wave 1.5", "Wave 2.5", "Wave 3.5" };
            for (int k = 0; k < 3; ++k)
            {
                const float t = turns[k];
                add (zig[k], sampled ([t] (float u)
                {
                    const float x = std::fmod (t * u, 1.0f);
                    const float tri = x < 0.5f ? 2.0f * x : 2.0f - 2.0f * x;
                    return std::clamp (0.6f * u + 0.4f * tri * (u < 0.999f ? 1.0f : 2.5f), 0.0f, 1.0f);
                }, 96));
            }
            for (int k = 0; k < 3; ++k)
            {
                const float t = turns[k];
                add (wav[k], sampled ([t] (float u) { return std::clamp (u + 0.25f * std::sin (kTwoPi * t * u) * std::sin (3.14159265f * u), 0.0f, 1.0f); }, 96));
            }
            add ("Exp x2", sampled ([] (float u) { return (1.0f - std::exp (-2.0f * u)) / (1.0f - std::exp (-2.0f)); }));
            add ("Exp x4", sampled ([] (float u) { return (1.0f - std::exp (-4.0f * u)) / (1.0f - std::exp (-4.0f)); }));

            add ("Peak Exp x2", sampled ([] (float u) { return u < 0.15f ? u / 0.15f : 1.0f - 0.5f * std::sin (3.14159265f * (u - 0.15f) / 0.85f); }));
            add ("Peak Exp x4", sampled ([] (float u) { return u < 0.1f ? u / 0.1f : 1.0f - 0.8f * std::pow (std::sin (3.14159265f * (u - 0.1f) / 0.9f), 0.5f); }));
            add ("Switch", { { 0.0f, 0.0f }, { 0.5f, 0.0f }, { 0.502f, 1.0f }, { 1.0f, 1.0f } });
            for (auto& x : c) finish (x);
        }
    };
}

inline const std::array<Curve, 31>& lfoSet()  { static const detail::LfoSet s; return s.c; }
inline const std::array<Curve, 16>& perfSet() { static const detail::PerfSet s; return s.c; }
inline const std::array<Curve, 22>& envSet()  { static const detail::EnvSet s; return s.c; }

inline float evalBp (const Curve& c, float u)
{
    u -= std::floor (u);
    const Bp* p = c.p; int lo = 0, hi = c.n - 1;
    while (hi - lo > 1) { const int m = (lo + hi) / 2; if (p[m].u <= u) lo = m; else hi = m; }
    const float d = p[hi].u - p[lo].u;
    return d <= 0.0f ? p[hi].v : p[lo].v + (p[hi].v - p[lo].v) * (u - p[lo].u) / d;
}
inline float valueNoise (float u, uint32_t seed)
{
    const float x = (u - std::floor (u)) * 256.0f; const int i = (int) x; const float f = x - (float) i;
    auto h = [seed] (int k) { uint32_t v = (uint32_t) (k & 255) * 2654435761u ^ seed * 40503u; v ^= v >> 13; v *= 0x5bd1e995u; v ^= v >> 15; return (float) (v & 0xffff) / 32767.5f - 1.0f; };
    return h (i) + (h (i + 1) - h (i)) * f;
}

inline float lfo (int shape, float u, uint32_t seed = 0x51u)
{
    u -= std::floor (u);
    switch (shape)
    {
        case 0: return std::sin (6.2831853f * u);
        case 1: return 1.0f - 2.0f * u;
        case 2: return u < 0.5f ? 1.0f : -1.0f;
        case 3: return u < 0.5f ? 4.0f * u - 1.0f : 3.0f - 4.0f * u;
        default: break;
    }
    const int t = std::clamp (shape - 4, 0, 30);
    if (t == 18) return valueNoise (u, seed);
    return evalBp (lfoSet()[(size_t) t], u);
}

inline float perf (int shape, float u) { return evalBp (perfSet()[(size_t) std::clamp (shape, 0, 15)], u); }

inline float env (int shape, float u)
{
    const auto& c = envSet()[(size_t) std::clamp (shape, 0, 21)];
    u = std::clamp (u, 0.0f, 1.0f);
    const Bp* p = c.p; int i = 0;
    while (i < c.n - 2 && p[i + 1].u < u) ++i;
    const float d = p[i + 1].u - p[i].u;
    return d <= 0.0f ? p[i + 1].v : p[i].v + (p[i + 1].v - p[i].v) * (u - p[i].u) / d;
}
}
