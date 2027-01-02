#pragma once

#include "../../Core/ModuleCore.h"
#include "../../Core/FilterResponse.h"

// Four single-purpose filters - Lowpass, Highpass, Notch and Bell - each one
// a module of its own, so a patch reads at a glance and every knob means
// exactly one thing.
//
// All four are built on the same TPT ("topology-preserving transform")
// state-variable core (Zavalishin / Simper). It is unconditionally stable at
// any cutoff and resonance, sweeps cleanly at audio rate, and its frequency
// response is exact up to Nyquist - which is what the older Chamberlin SVF in
// the SVF Filter module was not.
//
// Flexible lane: fed by a per-voice source (an Oscillator) it runs one filter
// per note, in a global chain (after a reverb) it runs once.
// Inputs: 0 = Audio In, 1 = Mod In (cutoff / frequency, exponential, +-5
// octaves at 100% Mod Depth). Output: 0 = Audio Out.
namespace aquanode
{

// One TPT state-variable stage. tick() returns band and low; high, notch and
// bell are combinations of those and the input.
struct TptSvf
{
    float ic1 { 0.0f }, ic2 { 0.0f };

    void reset() { ic1 = ic2 = 0.0f; }

    // g = tan(pi * fc / fs), k = 1/Q
    inline void tick (float in, float g, float k, float& band, float& low)
    {
        const float a1 = 1.0f / (1.0f + g * (g + k));
        const float a2 = g * a1;
        const float a3 = g * a2;
        const float v3 = in - ic2;
        band = a1 * ic1 + a2 * v3;
        low = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * band - ic1;
        ic2 = 2.0f * low - ic2;
    }
};

class SimpleFilterBase : public SynthModule
{
public:
    VoiceMode voiceMode() const override { return VoiceMode::Flexible; }

    void prepare (double sr) override { SynthModule::prepare (sr); reset(); }

    void reset() override
    {
        for (auto& voice : stages)
            for (auto& ch : voice)
                for (auto& st : ch)
                    st.reset();
    }

    void voiceReset (int v) override
    {
        for (auto& ch : stages[(size_t) v])
            for (auto& st : ch)
                st.reset();
    }

    void processSample (const StereoFrame* inputs, StereoFrame* outputs) override
    {
        render (0, -1, inputs, outputs);   // (the global lane: voice 0's state, the held keys for Key Track)
    }

    void processVoiceSample (int v, const StereoFrame* inputs, StereoFrame* outputs) override
    {
        render (v, v, inputs, outputs);
    }

    void render (int v, int keyVoice, const StereoFrame* inputs, StereoFrame* outputs)
    {
        const float hz = modulatedFrequency (inputs[1][0], v, keyVoice);
        const float g = tanMemo[(size_t) v] (juce::MathConstants<float>::pi * hz / (float) sampleRate,
                                             [] (float x) { return std::tan (x); });

        for (int c = 0; c < 2; ++c)
        {
            float y = filter (inputs[0][(size_t) c], g, stages[(size_t) v][(size_t) c]);
            if (! std::isfinite (y))
            {
                for (auto& st : stages[(size_t) v][(size_t) c]) st.reset();
                y = 0.0f;
            }
            outputs[0][(size_t) c] = y;
        }
    }

    // the static curve: the same stages, on the knobs as set
    int graphInputs() const override { return 1; }
    bool magnitudeResponseDb (const float* hz, float* db, int n) const override
    {
        const double fc = juce::jlimit (10.0, sampleRate * 0.49, (double) playedParam (0) * keyVelRatioFromKnobs (-1)   // (7.5.0: where Key Track has it now)
                                                  * std::exp2 (playedParameter ("modDepth") * 0.05 * playedIn (1)));   // (7.6.3: and Mod In)
        for (int i = 0; i < n; ++i)
            db[i] = response::db (shape (response::sOf (hz[i], fc, sampleRate)));
        return true;
    }

protected:
    // the response at a TPT s (see FilterResponse.h), from the knobs as set
    virtual response::C shape (response::C s) const = 0;

    // every module's first param is its frequency; Mod Depth found by its id (7.5.0: the Key Track
    // knobs come after it now), Key Track and Vel Track moving the frequency too
    float modulatedFrequency (float modIn, int v = 0, int keyVoice = -1) const
    {
        if (modDepthIndex < 0)
        {
            const auto& ps = getDescriptor().params;
            for (int i = 0; i < (int) ps.size(); ++i) if (ps[(size_t) i].id == "modDepth") modDepthIndex = i;
        }
        const float base = param (0) * keyVelRatioFromKnobs (keyVoice);
        const float depth = param (modDepthIndex) * 0.01f;
        return juce::jlimit (10.0f, (float) (sampleRate * 0.49),
                             base * powMemo[(size_t) v] (depth * modIn * 5.0f, [] (float x) { return std::pow (2.0f, x); }));
    }
    mutable int modDepthIndex { -1 };

    // per voice: the last pow / tan (see Memo)
    mutable std::array<Memo, kMaxVoices> powMemo, tanMemo;

    virtual float filter (float in, float g, std::array<TptSvf, 2>& st) = 0;

    // [voice][channel][stage]
    std::array<std::array<std::array<TptSvf, 2>, 2>, kMaxVoices> stages {};
};

//==============================================================================
class LowpassModule : public SimpleFilterBase
{
public:
    enum ParamIndex { pCutoff = 0, pResonance, pSlope, pModDepth };

protected:
    float filter (float in, float g, std::array<TptSvf, 2>& st) override
    {
        const float res = param (pResonance);
        float band, low;
        if (param (pSlope) < 0.5f)
        {
            // 12 dB/oct: Butterworth at Resonance 0, ringing towards 1
            st[0].tick (in, g, 1.4142f * (1.0f - res) + 0.02f * res, band, low);
            return low;
        }
        // 24 dB/oct: two Butterworth-tuned stages, resonance on the second
        st[0].tick (in, g, 1.8478f, band, low);
        const float first = low;
        st[1].tick (first, g, 0.7654f * (1.0f - res) + 0.02f * res, band, low);
        return low;
    }

    response::C shape (response::C s) const override
    {
        const double res = getParameterBase (pResonance);
        if (getParameterBase (pSlope) < 0.5f)
            return response::svf (s, 1.4142 * (1.0 - res) + 0.02 * res).low;
        return response::svf (s, 1.8478).low * response::svf (s, 0.7654 * (1.0 - res) + 0.02 * res).low;
    }
};

class HighpassModule : public SimpleFilterBase
{
public:
    enum ParamIndex { pCutoff = 0, pResonance, pSlope, pModDepth };

protected:
    float filter (float in, float g, std::array<TptSvf, 2>& st) override
    {
        const float res = param (pResonance);
        float band, low;
        if (param (pSlope) < 0.5f)
        {
            const float k = 1.4142f * (1.0f - res) + 0.02f * res;
            st[0].tick (in, g, k, band, low);
            return in - k * band - low;
        }
        constexpr float k1 = 1.8478f;
        st[0].tick (in, g, k1, band, low);
        const float first = in - k1 * band - low;
        const float k2 = 0.7654f * (1.0f - res) + 0.02f * res;
        st[1].tick (first, g, k2, band, low);
        return first - k2 * band - low;
    }

    response::C shape (response::C s) const override
    {
        const double res = getParameterBase (pResonance);
        if (getParameterBase (pSlope) < 0.5f)
            return response::svf (s, 1.4142 * (1.0 - res) + 0.02 * res).high;
        return response::svf (s, 1.8478).high * response::svf (s, 0.7654 * (1.0 - res) + 0.02 * res).high;
    }
};

class NotchModule : public SimpleFilterBase
{
public:
    enum ParamIndex { pFreq = 0, pWidth, pModDepth };

protected:
    float filter (float in, float g, std::array<TptSvf, 2>& st) override
    {
        // Width is the notch's bandwidth in octaves; k = 1/Q
        const float bw = param (pWidth);
        const float q = 1.0f / (2.0f * std::sinh (0.34657359f * bw));   // ln2/2 * bw
        const float k = 1.0f / juce::jmax (0.05f, q);
        float band, low;
        st[0].tick (in, g, k, band, low);
        return in - k * band;    // low + high
    }

    response::C shape (response::C s) const override
    {
        const double q = 1.0 / (2.0 * std::sinh (0.34657359 * (double) getParameterBase (pWidth)));
        const double k = 1.0 / juce::jmax (0.05, q);
        const auto r = response::svf (s, k);
        return 1.0 - k * r.band;
    }
};

class BellModule : public SimpleFilterBase
{
public:
    enum ParamIndex { pFreq = 0, pGain, pQ, pModDepth };

protected:
    float filter (float in, float g, std::array<TptSvf, 2>& st) override
    {
        // Simper's bell: boost/cut of Gain dB around Freq, width set by Q
        const float A = gainMemo (param (pGain) / 40.0f, [] (float x) { return std::pow (10.0f, x); });
        const float k = 1.0f / (juce::jmax (0.05f, param (pQ)) * A);
        float band, low;
        st[0].tick (in, g, k, band, low);
        return in + k * (A * A - 1.0f) * band;
    }

    response::C shape (response::C s) const override
    {
        const double A = std::pow (10.0, (double) getParameterBase (pGain) / 40.0);
        const double k = 1.0 / (juce::jmax (0.05, (double) getParameterBase (pQ)) * A);
        return 1.0 + k * (A * A - 1.0) * response::svf (s, k).band;
    }

    Memo gainMemo;   // the Gain knob's level (see Memo)
};

} // namespace aquanode
