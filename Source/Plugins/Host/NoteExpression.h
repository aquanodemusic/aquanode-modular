#pragma once
#include <algorithm>
#include <cmath>

// (7.6.1) What a finger does to its own note (MPE), as Phizmo and PhizmOsc play it, in their windows and in their
// patch versions alike:
//   bend       semitones
//   pressure   louder (up to 4.5 dB) and brighter (up to 1.25 octaves of cutoff); none is the sound as it is
//   slide      brighter upwards and darker downwards from where the finger came down, four octaves over a key's
//              length - or, where the patch's MPE module says how far, along the transwave
// follow() hears once per little block where the finger is, tick() goes there a sample at a time.
namespace aquanode
{
struct NoteExpression
{
    double pitch { 1.0 };                                    // what the frequency is multiplied by
    float level { 1.0f }, octaves { 0.0f }, wave { 0.0f };   // the amp's factor, the cutoff's octaves, the transwave's place

    void start() { *this = {}; }
    void began (float slide) { from = slide; }    // (an arpeggiated note: where the finger on its key came down)

    // pressure and slide below 0: none sent
    void follow (double bendSemitones, float pressure, float slide, float waveDepth, int samples, double rate)
    {
        if (slide >= 0.0f && from < 0.0f) { from = slide; slideNow = slide; }
        const float press = std::max (0.0f, pressure);
        if (bendSemitones == bendNow && press == pressNow && (slide < 0.0f || (slide == slideNow && ! fresh)) && depthNow == waveDepth)
        {
            fresh = false;
            return;
        }
        const float k = fresh ? 1.0f : 1.0f - std::exp (-(float) samples / (0.006f * (float) rate));
        const auto near = [k] (auto& v, auto to) { v += (to - v) * (decltype (to)) k; if (std::abs (to - v) < 1.0e-5) v = to; };
        near (bendNow, bendSemitones);
        near (pressNow, press);
        if (slide >= 0.0f) near (slideNow, slide);
        depthNow = waveDepth;
        const bool along = waveDepth > 0.0f && from >= 0.0f;
        const double p = bendNow == 0.0 ? 1.0 : std::exp2 (bendNow / 12.0);
        const float l = 1.0f + 0.68f * pressNow, o = 1.25f * pressNow + (along || from < 0.0f ? 0.0f : 4.0f * (slideNow - from)), w = along ? (slideNow - 0.5f) * 2.0f * waveDepth : 0.0f;
        left = fresh ? 0 : std::max (1, samples);
        if (fresh) { pitch = p; level = l; octaves = o; wave = w; fresh = false; return; }
        const float per = 1.0f / (float) left;
        pitchStep = (p - pitch) * per; levelStep = (l - level) * per; octavesStep = (o - octaves) * per; waveStep = (w - wave) * per;
    }
    void tick()
    {
        if (left <= 0) return;
        --left;
        pitch += pitchStep; level += levelStep; octaves += octavesStep; wave += waveStep;
    }

private:
    double bendNow { 0.0 }, pitchStep { 0.0 };
    float pressNow { 0.0f }, slideNow { 0.5f }, from { -1.0f }, depthNow { 0.0f };
    float levelStep { 0.0f }, octavesStep { 0.0f }, waveStep { 0.0f };
    int left { 0 };
    bool fresh { true };
};
}
