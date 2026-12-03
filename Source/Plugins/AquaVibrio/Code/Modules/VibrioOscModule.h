#pragma once
// Aquanode Modular - Aqua Vibrio

#include <JuceHeader.h>
#include "../EmbeddedModules/ModuleCore.h"

namespace aquavibrio
{

class VibrioWaveTable
{
public:
    static constexpr int kNumWaves = 64;
    static constexpr int kTableSize = 1024;
    static constexpr int kNumMips = 8;

    static const VibrioWaveTable& instance()
    {
        static VibrioWaveTable table;
        return table;
    }

    float read (int wave, double phase01, double frequencyHz, double sampleRate) const
    {
        return readMip (wave, phase01, mipFor (frequencyHz, sampleRate));
    }

    float readMip (int wave, double phase01, int mip) const
    {
        const auto* data = tables[(size_t) juce::jlimit (0, kNumWaves - 1, wave)][(size_t) mip].data();

        const double pos = phase01 * kTableSize;
        const int i0 = (int) pos & (kTableSize - 1);
        const int i1 = (i0 + 1) & (kTableSize - 1);
        const float frac = (float) (pos - std::floor (pos));

        return data[i0] * (1.0f - frac) + data[i1] * frac;
    }

    static int mipFor (double frequencyHz, double sampleRate)
    {
        const double nyquist = sampleRate * 0.5;
        const double maxHarmonics = nyquist / juce::jmax (1.0, frequencyHz);

        for (int m = 0; m < kNumMips; ++m)
            if ((double) harmonicsAtMip (m) <= maxHarmonics)
                return m;

        return kNumMips - 1;
    }

    static int harmonicsAtMip (int mip) { return 256 >> mip; }

    explicit VibrioWaveTable (const std::vector<std::vector<float>>& cycles, bool perWaveLevels = true)
    {
        float commonPeak = 0.0f;
        for (int w = 0; w < kNumWaves; ++w)
        {
            const int k = w - 2;
            if (k < 0 || k >= (int) cycles.size() || cycles[(size_t) k].size() < 16)
            {
                for (int m = 0; m < kNumMips; ++m)
                    build (w, m);
                continue;
            }
            commonPeak = juce::jmax (commonPeak, buildFromCycle (w, cycles[(size_t) k], perWaveLevels));
        }

        if (! perWaveLevels && commonPeak > 0.0f)
            for (int w = 2; w < kNumWaves && w - 2 < (int) cycles.size(); ++w)
                for (auto& t : tables[(size_t) w])
                    for (auto& s : t)
                        s /= commonPeak;
    }

    VibrioWaveTable (const VibrioWaveTable& base, int wave, const std::vector<float>& cycle)
        : tables (base.tables)
    {
        if (wave >= 0 && wave < kNumWaves && cycle.size() >= 16)
            buildFromCycle (wave, cycle, true);
    }

private:

    float buildFromCycle (int w, const std::vector<float>& c, bool normalise)
    {
        const int n = (int) c.size();
        std::array<double, 257> re {}, im {};
        for (int h = 1; h <= 256 && h < n / 2; ++h)
        {
            double sr = 0.0, si = 0.0;
            for (int i = 0; i < n; ++i)
            {
                const double ph = juce::MathConstants<double>::twoPi * (double) h * (double) i / (double) n;
                sr += (double) c[(size_t) i] * std::cos (ph);
                si += (double) c[(size_t) i] * std::sin (ph);
            }
            re[(size_t) h] = sr; im[(size_t) h] = si;
        }

        float peak = 0.0f;
        for (int m = 0; m < kNumMips; ++m)
        {
            auto& t = tables[(size_t) w][(size_t) m];
            const int maxH = juce::jmin (256, harmonicsAtMip (m));
            for (int i = 0; i < kTableSize; ++i)
            {
                double sum = 0.0;
                const double ph = juce::MathConstants<double>::twoPi * (double) i / (double) kTableSize;
                for (int h = 1; h <= maxH; ++h)
                    sum += re[(size_t) h] * std::cos (ph * h) + im[(size_t) h] * std::sin (ph * h);
                t[(size_t) i] = (float) sum;
                if (m == 0) peak = juce::jmax (peak, (float) std::abs (sum));
            }
        }

        if (normalise && peak > 0.0f)
            for (auto& t : tables[(size_t) w])
                for (auto& s : t)
                    s /= peak;
        return peak;
    }

    VibrioWaveTable()
    {
        for (int w = 0; w < kNumWaves; ++w)
            for (int m = 0; m < kNumMips; ++m)
                build (w, m);
    }

    static float harmonicAmplitude (int wave, int harmonic)
    {
        if (harmonic < 1)
            return 0.0f;

        if (wave == 0)
            return harmonic == 1 ? 1.0f : 0.0f;

        if (wave == 1)
            return harmonic % 2 == 1
                     ? 1.0f / (float) (harmonic * harmonic) * ((harmonic % 4 == 1) ? 1.0f : -1.0f)
                     : 0.0f;

        const float w = (float) (wave - 2) / (float) (kNumWaves - 3);
        const float n = (float) harmonic;

        const float tilt = std::pow (n, -(2.2f - 1.7f * w));

        const float oddOnly = harmonic % 2 == 1 ? 1.0f : w * w;

        const float comb = 0.55f + 0.45f * std::cos (n * (0.6f + 2.4f * w));

        return tilt * oddOnly * comb;
    }

    void build (int wave, int mip)
    {
        auto& table = tables[(size_t) wave][(size_t) mip];
        table.fill (0.0f);

        const int maxHarmonic = harmonicsAtMip (mip);
        float peak = 0.0f;

        for (int i = 0; i < kTableSize; ++i)
        {
            const double phase = juce::MathConstants<double>::twoPi * (double) i / (double) kTableSize;
            float sum = 0.0f;

            for (int h = 1; h <= maxHarmonic; ++h)
            {
                const float amp = harmonicAmplitude (wave, h);

                if (amp != 0.0f)
                    sum += amp * (float) std::sin (phase * h);
            }

            table[(size_t) i] = sum;
            peak = juce::jmax (peak, std::abs (sum));
        }

        if (peak > 0.0f)
            for (auto& s : table)
                s /= peak;
    }

    std::array<std::array<std::array<float, kTableSize>, kNumMips>, kNumWaves> tables {};
};

class VibrioOscModule : public aquanode::SynthModule
{
public:
    static constexpr int kMaxUnison = 9;

    aquanode::VoiceMode voiceMode() const override { return aquanode::VoiceMode::PerVoice; }

    void prepare (double newSampleRate) override
    {
        aquanode::SynthModule::prepare (newSampleRate);
        VibrioWaveTable::instance();
        reset();

        for (auto& voice : mips)
            for (auto& m : voice)
                m.clear();
    }

    void reset() override
    {
        phaseSeed = seedBase;
        rng.setSeed (0x5eed);
    }

    void processVoiceSample (int voice, const aquanode::StereoFrame* inputs,
                             aquanode::StereoFrame* outputs) override;

    void voiceNoteOn (int voice, int note, bool retrigger) override;
    void voiceVelocity (int voice, float velocity01) override { vel[(size_t) voice] = velocity01; }
    void voiceNoteOff (int voice) override;
    void voiceReset (int voice) override;
    double voiceTailSeconds() const override { return 0.02; }

private:
    float renderPartial (float wave, double phase, float shape, float pulseWidth,
                         float formant, double frequency, int mip, float waveGain, float pulseGain);

    std::atomic<const VibrioWaveTable*> table { &VibrioWaveTable::instance() };

public:

    void setWaveTable (const VibrioWaveTable* t) { table.store (t != nullptr ? t : &VibrioWaveTable::instance()); }

    void setPhaseSeed (juce::uint32 seed) { seedBase = phaseSeed = seed; }

    void setMorphGains (float wave, float pulse) { waveGain = wave; pulseGain = pulse; }

    void setNarrowestPulse (float width) { narrowestPulse = juce::jlimit (0.0f, 0.5f, width); }

    void setThroughZeroFm (bool on) { throughZero = on; }

    void setBandLimitedSync (bool on) { bandLimitedSync = on; }

    void setSyncResetPhase (double p) { syncResetPhase = p - std::floor (p); }

    void setInstantGate (bool on) { instantGate = on; }

    double partialPhase (int voice) const { return phase[voice][0]; }

    void setPartialCents (int voice, int partial, float cents) { partialCents[voice][partial] = cents; }
    void setSyncPhase (int voice, double p) { syncPhase[voice] = p - std::floor (p); }

private:
    aquanode::ModuleVoicePool pool;
    aquanode::ModuleGlide glide;

    double phase [aquanode::kMaxVoices][kMaxUnison] {};
    float  drift [aquanode::kMaxVoices][kMaxUnison] {};
    double driftCount [aquanode::kMaxVoices][kMaxUnison] {};
    double syncPhase [aquanode::kMaxVoices] {};
    double freqHz [aquanode::kMaxVoices] {};

    aquanode::Memo<float, double> noteHz [aquanode::kMaxVoices];
    aquanode::Memo<double, double> centsRatio [aquanode::kMaxVoices][kMaxUnison];
    aquanode::Memo<float, std::pair<float, float>> panGains [aquanode::kMaxVoices][kMaxUnison];
    aquanode::Memo<double, int> mips [aquanode::kMaxVoices][kMaxUnison];
    float  gateLvl [aquanode::kMaxVoices] {};
    bool   gateOn [aquanode::kMaxVoices] {};
    float  vel [aquanode::kMaxVoices] {};
    bool   lastSyncHigh [aquanode::kMaxVoices] {};

    juce::Random rng;
    float waveGain { 1.0f }, pulseGain { 1.0f }, narrowestPulse { 0.02f };
    bool throughZero { false };
    bool bandLimitedSync { false }, instantGate { false };
    double syncResetPhase { 0.0 };
    float held [aquanode::kMaxVoices][kMaxUnison] {};
    float partialCents [aquanode::kMaxVoices][kMaxUnison] {};

    float naiveValue (float wave, double p, float shape, float pulseWidth,
                      float formant, int mip, float waveGain, float pulseGain) const;
    float renderBandLimited (int voice, int partial, double freq, bool reset, double sinceWrap,
                             float wave, float shape, float pulseWidth, float formant,
                             float waveGainNow, float pulseGainNow);
    juce::uint32 phaseSeed { 0x2545F491u };
    juce::uint32 seedBase { 0x2545F491u };

    int pVolume { -1 }, pRatio { -1 }, pMode { -1 }, pWave { -1 }, pShape { -1 },
        pPulseWidth { -1 }, pUnison { -1 }, pDetune { -1 }, pSpread { -1 }, pPanMode { -1 },
        pDrift { -1 }, pSync { -1 }, pSyncRatio { -1 }, pFormant { -1 }, pSyncOut { -1 },
        pInitPhase { -1 }, pSyncEnv { -1 };

    void resolveIndices();
    bool indicesResolved { false };
};

}
