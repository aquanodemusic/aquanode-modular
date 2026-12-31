#pragma once
// (7.6.1) The bands of the vocoders' Quality "High" (the Vocoder module, Vocode and its patch version).
//
//   - Every band is two to five band passes in a row, each as much wider as it takes for the whole to be as wide as
//     asked: neighbours meet at -3 dB and fall off steeply on both sides. Every other band is turned round, so that
//     neighbours add up where they meet instead of cancelling (the sum of all bands is even within half a dB).
//   - The voice's level in a band is not its rectified wave, which trembles with every swing, but the length of the
//     pair of the band's signal and the same a quarter of a wave later: for a steady tone a steady number. Its power
//     is averaged over a few milliseconds, so the pulses of the voice do not rattle in the upper bands either, and
//     a hiss counts as much as it is heard next to them; then Attack and Release.
//   - The level becomes the carrier's gain as it is: nothing rounds it off.
//
// Four bands at a time; the levels every fourth sample, the gains on a line in between.
#include <algorithm>
#include <array>
#include <cmath>
#if defined (_MSC_VER) && ! defined (__clang__) && defined (_M_X64)
 #include <xmmintrin.h>
#endif

namespace aquanode
{
namespace fours
{
   #if defined (__GNUC__) || defined (__clang__)
    typedef float V __attribute__ ((vector_size (16)));
    inline V all (float x) { return V { x, x, x, x }; }
   #elif defined (_M_X64)
    struct V { __m128 v; };
    inline V all (float x) { return { _mm_set1_ps (x) }; }
    inline V operator+ (V a, V b) { return { _mm_add_ps (a.v, b.v) }; }
    inline V operator- (V a, V b) { return { _mm_sub_ps (a.v, b.v) }; }
    inline V operator* (V a, V b) { return { _mm_mul_ps (a.v, b.v) }; }
    inline V& operator+= (V& a, V b) { a = a + b; return a; }
   #else
    struct V { float v[4]; };
    inline V all (float x) { return { { x, x, x, x } }; }
    inline V operator+ (V a, V b) { for (int i = 0; i < 4; ++i) a.v[i] += b.v[i]; return a; }
    inline V operator- (V a, V b) { for (int i = 0; i < 4; ++i) a.v[i] -= b.v[i]; return a; }
    inline V operator* (V a, V b) { for (int i = 0; i < 4; ++i) a.v[i] *= b.v[i]; return a; }
    inline V& operator+= (V& a, V b) { a = a + b; return a; }
   #endif
    inline float* lanes (V& v) { return reinterpret_cast<float*> (&v); }
}

class VocoderBands
{
public:
    static constexpr int kMostBands = 256, kMostStages = 5, kStep = 4;

    void reset()
    {
        for (auto& g : groups)
        {
            for (auto& chain : g.s1) for (auto& s : chain) s = fours::all (0.0f);
            for (auto& chain : g.s2) for (auto& s : chain) s = fours::all (0.0f);
            g.now = g.step = fours::all (0.0f);
        }
        power1.fill (0.0f); power2.fill (0.0f); level.fill (0.0f);
        count = 0;
    }

    // how many bands, and how many band passes each is made of
    void setShape (int newBands, int newStages, double newRate)
    {
        newBands = std::clamp (newBands, 1, kMostBands);
        newStages = std::clamp (newStages, 1, kMostStages);
        if (newBands == bands && newStages == stages && newRate == rate) return;
        if (newStages != stages || newRate != rate || newBands != bands) edges.fill ({ 0.0, 0.0 });
        bands = newBands; stages = newStages; rate = newRate;
        attackMs = releaseMs = -1.0f;
        reset();
    }
    int numBands() const { return bands; }

    // band i reaches from low to high (Hz, its -3 dB points)
    void setBand (int i, double low, double high)
    {
        auto& e = edges[(size_t) i];
        if (e.first == low && e.second == high) return;
        e = { low, high };
        constexpr double pi = 3.14159265358979323846;
        auto& g = groups[(size_t) (i / 4)];
        const int l = i & 3;
        const double most = 0.47 * rate, centre = std::sqrt (low * high);
        audible[(size_t) i] = centre < 0.46 * rate;
        const double t1 = std::tan (pi * std::min (low, 0.45 * rate) / rate), t2 = std::tan (pi * std::min (high, most) / rate);
        const double w = std::sqrt (t1 * t2), k = std::max (1.0e-4, (t2 - t1) / w / std::sqrt (std::exp2 (1.0 / stages) - 1.0));
        const double a1 = 1.0 / (1.0 + w * (w + k)), a2 = w * a1, a3 = w * a2;
        fours::lanes (g.a1)[l] = (float) a1; fours::lanes (g.a2)[l] = (float) a2;
        fours::lanes (g.a3)[l] = (float) a3; fours::lanes (g.k)[l] = (float) k;
        period[(size_t) i] = (float) (1.0 / centre);
        timesDue = true;
    }
    // what the voice's level in band i is multiplied by on its way to the carrier
    void setGain (int i, float g) { gain[(size_t) i] = audible[(size_t) i] ? ((i & 1) != 0 ? -g : g) : 0.0f; }

    void setTimes (float attack, float release)
    {
        if (attack == attackMs && release == releaseMs && ! timesDue) return;
        attackMs = attack; releaseMs = release; timesDue = false;
        const double perSecond = rate / kStep;
        const auto pole = [perSecond] (double seconds) { return (float) (1.0 - std::exp (-1.0 / std::max (0.5, seconds * perSecond))); };
        up = pole (attack * 0.001);
        down = pole (release * 0.001);
        for (int i = 0; i < bands; ++i)
        {
            const double wave = period[(size_t) i];
            average[(size_t) i] = pole (std::max (std::clamp (0.0005 * attack, 0.0005, 0.004), std::min (0.006, 0.15 * wave)));
        }
    }

    // the voice (mono) and the carrier in, the vocoded carrier out
    void process (float voice, float carrierL, float carrierR, float& outL, float& outR)
    {
        using namespace fours;
        const int numGroups = (bands + 3) / 4;
        if (count == 0) levels();
        count = (count + 1) % kStep;
        const V in[3] = { all (voice), all (carrierL), all (carrierR) };
        V sumL = all (0.0f), sumR = all (0.0f);
        for (int n = 0; n < numGroups; ++n)
        {
            auto& g = groups[(size_t) n];
            V out[3];
            for (int c = 0; c < 3; ++c)
            {
                V x = in[c];
                for (int s = 0; s < stages; ++s)
                {
                    V& s1 = g.s1[(size_t) c][(size_t) s];
                    V& s2 = g.s2[(size_t) c][(size_t) s];
                    const V v3 = x - s2, v1 = g.a1 * s1 + g.a2 * v3, v2 = s2 + g.a2 * s1 + g.a3 * v3;
                    s1 = v1 + v1 - s1;
                    s2 = v2 + v2 - s2;
                    x = g.k * v1;
                    if (c == 0 && s == stages - 1) { g.now1 = v1; g.now2 = v2; }
                }
                out[c] = x;
            }
            g.now += g.step;
            sumL += out[1] * g.now;
            sumR += out[2] * g.now;
        }
        const float *l = lanes (sumL), *r = lanes (sumR);
        outL = l[0] + l[1] + l[2] + l[3];
        outR = r[0] + r[1] + r[2] + r[3];
    }

    // the voice's level in band i as it is now
    float levelOf (int i) const { return level[(size_t) i]; }

private:
    struct Group
    {
        fours::V a1, a2, a3, k, now, step, now1, now2;
        std::array<std::array<fours::V, kMostStages>, 3> s1, s2;    // the voice, the carrier's left and right
    };

    void levels()
    {
        for (int i = 0; i < bands; ++i)
        {
            const size_t n = (size_t) i;
            auto& g = groups[n / 4];
            const int l = i & 3;
            const float a = fours::lanes (g.now1)[l], b = fours::lanes (g.now2)[l];
            power1[n] += (a * a + b * b - power1[n]) * average[n];
            power2[n] += (power1[n] - power2[n]) * average[n];
            const float x = fours::lanes (g.k)[l] * std::sqrt (power2[n] + 1.0e-24f);
            level[n] += (x - level[n]) * (x > level[n] ? up : down);
            fours::lanes (g.step)[l] = (level[n] * gain[n] - fours::lanes (g.now)[l]) * (1.0f / kStep);
        }
    }

    std::array<Group, kMostBands / 4> groups {};
    std::array<float, kMostBands> gain {}, power1 {}, power2 {}, level {}, period {}, average {};
    std::array<bool, kMostBands> audible {};
    std::array<std::pair<double, double>, kMostBands> edges {};
    double rate { 48000.0 };
    float up { 1.0f }, down { 1.0f }, attackMs { -1.0f }, releaseMs { -1.0f };
    int bands { 1 }, stages { 2 }, count { 0 };
    bool timesDue { true };
};
}
