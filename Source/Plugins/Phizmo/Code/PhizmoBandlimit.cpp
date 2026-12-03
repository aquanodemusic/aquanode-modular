// Aquanode Modular - Phizmo
#include "PluginProcessor.h"
#include <array>
#include <algorithm>
#include <cmath>
#include <vector>
#include <memory>
#include <mutex>

namespace
{

    constexpr int kMipCount   = 10;
    constexpr int kBaseLength = 2048;
    constexpr int kBaseHarms  = 1024;

    int mipLength (int m) { return juce::jmax (64, kBaseLength >> m); }
    int mipHarms  (int m) { return juce::jmax (1,  kBaseHarms  >> m); }

    using Levels = std::vector<std::array<std::vector<float>, kMipCount>>;
    struct CachedPyramid
    {
        std::vector<std::vector<float>> frames;
        int cycleSamples = 0;
        std::shared_ptr<const Levels> levels;
    };
    std::mutex pyramidMutex;
    std::vector<CachedPyramid> pyramidCache;
    constexpr size_t kCachedPyramids = 8;

    std::shared_ptr<const Levels> findPyramid (const std::vector<std::vector<float>>& frames, int cycleSamples)
    {
        const std::lock_guard<std::mutex> lock (pyramidMutex);
        for (auto it = pyramidCache.begin(); it != pyramidCache.end(); ++it)
            if (it->cycleSamples == cycleSamples && it->frames == frames)
            {
                auto found = *it;
                pyramidCache.erase (it);
                pyramidCache.push_back (found);
                return found.levels;
            }
        return nullptr;
    }

    Levels buildLevels (const std::vector<std::vector<float>>& frames, int cycleSamples)
    {
        const int numFrames = (int) frames.size();
        Levels built ((size_t) numFrames);

        juce::dsp::FFT fft (11);
        std::vector<float> work ((size_t) (2 * kBaseLength));
        std::vector<float> spec ((size_t) (2 * kBaseLength));

        for (int f = 0; f < numFrames; ++f)
        {

            std::fill (work.begin(), work.end(), 0.0f);
            const auto& src = frames[(size_t) f];
            for (int i = 0; i < kBaseLength; ++i)
            {
                const double p = (double) i * cycleSamples / (double) kBaseLength;
                const int i0 = (int) p % cycleSamples;
                const int i1 = (i0 + 1) % cycleSamples;
                const float fr = (float) (p - std::floor (p));
                work[(size_t) i] = src[(size_t) i0] * (1.0f - fr) + src[(size_t) i1] * fr;
            }

            fft.performRealOnlyForwardTransform (work.data());

            for (int m = 0; m < kMipCount; ++m)
            {
                const int H = juce::jmin (mipHarms (m), kBaseLength / 2 - 1);
                const int len = mipLength (m);

                std::fill (spec.begin(), spec.end(), 0.0f);
                for (int h = 1; h <= H; ++h)
                {
                    const float re = work[(size_t) (2 * h)];
                    const float im = work[(size_t) (2 * h) + 1];
                    spec[(size_t) (2 * h)]     = re;
                    spec[(size_t) (2 * h) + 1] = im;
                    const int mirror = kBaseLength - h;
                    spec[(size_t) (2 * mirror)]     =  re;
                    spec[(size_t) (2 * mirror) + 1] = -im;
                }

                fft.performRealOnlyInverseTransform (spec.data());

                const int stride = kBaseLength / len;
                auto& level = built[(size_t) f][(size_t) m];
                level.resize ((size_t) len + 1);
                for (int i = 0; i < len; ++i)
                    level[(size_t) i] = spec[(size_t) (i * stride)];
                level[(size_t) len] = level[0];
            }
        }

        return built;
    }

    void keepPyramid (const std::vector<std::vector<float>>& frames, int cycleSamples, std::shared_ptr<const Levels> levels)
    {
        const std::lock_guard<std::mutex> lock (pyramidMutex);
        pyramidCache.push_back ({ frames, cycleSamples, std::move (levels) });
        if (pyramidCache.size() > kCachedPyramids)
            pyramidCache.erase (pyramidCache.begin());
    }
}

void PhizmoAudioProcessor::buildMips (int slot)
{
    if (slot < 0 || slot >= NUM_SOUNDS * 2) return;

    mips[slot].ready.store(false);

    std::vector<std::vector<float>> frames;
    int cycleSamples = 0;
    {
        juce::ScopedLock sl (wt[slot].lock);
        if (! wt[slot].loaded || wt[slot].frames.empty()) { clearMips (slot); return; }
        frames = wt[slot].frames;
        cycleSamples = wt[slot].cycleSamples;
    }

    const int numFrames = (int) frames.size();
    if (auto cached = findPyramid (frames, cycleSamples))
    {
        std::shared_ptr<const Levels> previous;
        {
            const juce::SpinLock::ScopedLockType sl (mips[slot].swapLock);
            previous = std::move (mips[slot].levels);
            mips[slot].levels = std::move (cached);
            mips[slot].numFrames = numFrames;
        }
        mips[slot].ready.store (true);
        return;
    }
    auto shared = std::make_shared<const Levels> (buildLevels (frames, cycleSamples));
    keepPyramid (frames, cycleSamples, shared);
    std::shared_ptr<const Levels> previous;
    {
        const juce::SpinLock::ScopedLockType sl (mips[slot].swapLock);
        previous = std::move (mips[slot].levels);
        mips[slot].levels = std::move (shared);
        mips[slot].numFrames = numFrames;
    }
    mips[slot].ready.store (true);
}

void PhizmoAudioProcessor::clearMips (int slot)
{
    if (slot < 0 || slot >= NUM_SOUNDS * 2) return;
    mips[slot].ready.store (false);
    std::shared_ptr<const Levels> previous;
    const juce::SpinLock::ScopedLockType sl (mips[slot].swapLock);
    previous = std::move (mips[slot].levels);
    mips[slot].numFrames = 0;
}

bool PhizmoAudioProcessor::sampleFrameMip (int slot, float fi, double ph, double freqHz,
                                           float& out) const
{
    const auto& ms = mips[slot];
    if (! ms.ready.load()) return false;

    const juce::SpinLock::ScopedTryLockType sl (ms.swapLock);
    if (! sl.isLocked() || ms.numFrames <= 0 || ms.levels == nullptr) return false;

    const double allowed = (currentSampleRate * 0.5) / juce::jmax (1.0, freqHz);
    int m = kMipCount - 1;
    for (int i = 0; i < kMipCount; ++i)
        if ((double) mipHarms (i) <= allowed) { m = i; break; }

    const int i0 = juce::jlimit (0, ms.numFrames - 1, (int) fi);
    const int i1 = juce::jlimit (0, ms.numFrames - 1, i0 + 1);
    const float blend = fi - (float) i0;

    const auto& a = (*ms.levels)[(size_t) i0][(size_t) m];
    const auto& b = (*ms.levels)[(size_t) i1][(size_t) m];
    if (a.empty() || b.empty()) return false;

    const int len = (int) a.size() - 1;
    const double pos = juce::jlimit (0.0, 0.999999, ph) * len;
    const int s0 = (int) pos;
    const float fr = (float) (pos - s0);

    const float va = a[(size_t) s0] + fr * (a[(size_t) (s0 + 1)] - a[(size_t) s0]);
    const float vb = b[(size_t) s0] + fr * (b[(size_t) (s0 + 1)] - b[(size_t) s0]);
    out = va + blend * (vb - va);
    return true;
}

std::shared_ptr<const PhizmoAudioProcessor::PyramidLevels>
PhizmoAudioProcessor::pyramidFor (const std::vector<std::vector<float>>& frames, int cycleSamples)
{
    static_assert (std::is_same<PyramidLevels, Levels>::value, "PyramidLevels must be MipSet's levels");
    if (frames.empty() || cycleSamples <= 0)
        return nullptr;
    if (auto cached = findPyramid (frames, cycleSamples))
        return cached;
    auto shared = std::make_shared<const Levels> (buildLevels (frames, cycleSamples));
    keepPyramid (frames, cycleSamples, shared);
    return shared;
}

bool PhizmoAudioProcessor::readPyramid (const PyramidLevels& levels, float fi, double ph, double freqHz,
                                        double sampleRate, float& out)
{
    const int numFrames = (int) levels.size();
    if (numFrames <= 0 || freqHz <= 0.0)
        return false;
    const double allowed = (sampleRate * 0.5) / juce::jmax (1.0, freqHz);
    int m = kMipCount - 1;
    for (int i = 0; i < kMipCount; ++i)
        if ((double) mipHarms (i) <= allowed) { m = i; break; }

    const int i0 = juce::jlimit (0, numFrames - 1, (int) fi);
    const int i1 = juce::jlimit (0, numFrames - 1, i0 + 1);
    const float blend = fi - (float) i0;
    const auto& a = levels[(size_t) i0][(size_t) m];
    const auto& b = levels[(size_t) i1][(size_t) m];
    if (a.empty() || b.empty()) return false;

    const int len = (int) a.size() - 1;
    const double pos = juce::jlimit (0.0, 0.999999, ph) * len;
    const int s0 = (int) pos;
    const float fr = (float) (pos - s0);
    const float va = a[(size_t) s0] + fr * (a[(size_t) (s0 + 1)] - a[(size_t) s0]);
    const float vb = b[(size_t) s0] + fr * (b[(size_t) (s0 + 1)] - b[(size_t) s0]);
    out = va + blend * (vb - va);
    return true;
}
