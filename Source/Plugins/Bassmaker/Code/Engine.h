#pragma once
// Aquanode Modular - Bassmaker: the sound.
//
// Two oscillators (saw or pulse, hard sync), a filter of two second-order stages of which one rings, two
// envelopes, one LFO. Written from measurements (MEASUREMENTS.md): no firmware, no samples, no tables of the
// original's. One voice, or up to eight of them.

#include "Params.h"
#include "Curves.h"
#include <atomic>
#include <cstdint>
#include <functional>
#include <vector>

namespace bassmaker
{
    //==========================================================================
    // Steps without aliasing: an edge between two samples is spread over four (the integral of a cubic B-spline)
    class EdgeLine
    {
    public:
        void clear() { for (auto& v : line) v = 0.0f; }

        // an edge of this height, `since` samples (0..1) before the current sample
        void edge (float height, float since)
        {
            const float t = curve::clamp (since, 0.0f, 1.0f), u = 1.0f - t;
            line[0] += height * (t * t * t * t * (1.0f / 24.0f));                                         // two samples back: x = t - 2
            line[1] += height * (0.5f - u * (2.0f / 3.0f) + u * u * u * (1.0f / 3.0f) - u * u * u * u * 0.125f);   // x = t - 1
            line[2] += height * (-0.5f + t * (2.0f / 3.0f) - t * t * t * (1.0f / 3.0f) + t * t * t * t * 0.125f);  // x = t
            line[3] -= height * (u * u * u * u * (1.0f / 24.0f));                                         // the next: x = t + 1
        }

        // the wave's own value at the current sample in, the finished one of two samples ago out
        float push (float value)
        {
            line[2] += value;
            const float out = line[0];
            line[0] = line[1]; line[1] = line[2]; line[2] = line[3]; line[3] = 0.0f;
            return out;
        }

    private:
        float line[4] {};
    };

    //==========================================================================
    class Oscillator
    {
    public:
        void start (float p) { phase = p; high = true; }
        void setWave (bool isPulse) { pulse = isPulse; }

        // `part` of a sample goes by; what is left of it afterwards is `rest`
        // returns how long before the sample's end the phase came round, or a negative number
        float advance (float inc, float duty, float part, float rest)
        {
            float wrapped = -1.0f;
            phase += inc * part;
            if (phase >= 1.0f)
            {
                phase -= 1.0f;
                wrapped = rest + std::min (part, phase / inc);
                if (! pulse) edges.edge (1.0f, wrapped);
                else if (! high) edges.edge (1.0f, wrapped);
                high = true;
            }
            if (high && phase >= duty)
            {
                if (pulse) edges.edge (-1.0f, rest + std::min (part, (phase - duty) / inc));
                high = false;
            }
            return wrapped;
        }

        void reset (float since)
        {
            if (! pulse) edges.edge (phase, since);
            else if (! high) edges.edge (1.0f, since);
            phase = 0.0f;
            high = true;
        }

        // (around zero: a pulse of any width without the offset the output would take out anyway)
        float output (float duty) { return edges.push (pulse ? (high ? 1.0f - duty : -duty) : 0.5f - phase); }

    private:
        EdgeLine edges;
        float phase { 0.0f };
        bool high { true }, pulse { false };
    };

    //==========================================================================
    class Envelope
    {
    public:
        void setRates (float sampleRate, float a, float d, float sustain, float r)
        {
            up = 1.0f / (sampleRate * curve::attackSeconds (a));
            down = 1.0f / (sampleRate * curve::decaySeconds (d));
            off = 1.0f / (sampleRate * curve::decaySeconds (r));
            hold = sustain;
        }
        void trigger() { stage = Stage::attack; }
        void release() { if (stage != Stage::idle) stage = Stage::release; }
        void stop() { stage = Stage::idle; now = 0.0f; }
        bool active() const { return stage != Stage::idle; }
        bool releasing() const { return stage == Stage::release; }

        // `arrived`: what follows the envelope is up there too - it turns round only then
        float next (bool arrived = true)
        {
            switch (stage)
            {
                case Stage::attack:  now = std::min (1.0f, now + up); if (now >= 1.0f && arrived) stage = Stage::sustain; break;
                case Stage::sustain: if (now > hold) now = std::max (hold, now - down); else if (now < hold) now = std::min (hold, now + down); break;
                case Stage::release: now -= off; if (now <= 0.0f) { now = 0.0f; stage = Stage::idle; } break;
                case Stage::idle:    break;
            }
            return now;
        }
        float value() const { return now; }

    private:
        enum class Stage { idle, attack, sustain, release } stage { Stage::idle };
        float now { 0.0f }, up { 0.01f }, down { 0.01f }, off { 0.01f }, hold { 1.0f };
    };

    //==========================================================================
    // One second-order low-pass (trapezoidal state variable). `limit` holds its swing back when it rings by itself.
    // What damps it comes round through a capacitor: far down nothing holds the filter back, and the lowest notes of a
    // nearly closed filter swell. `slow` is how fast that capacitor lets go.
    struct Stage2
    {
        float s1 { 0.0f }, s2 { 0.0f }, band { 0.0f }, still { 0.0f };
        void clear() { s1 = s2 = band = still = 0.0f; }
        float run (float in, float g, float damping, float limit, float slow = 0.0f)
        {
            const float d = damping + limit * std::min (band * band, 4.0f);
            band = (s1 + g * (in - s2 + d * still)) / (1.0f + g * (g + d));
            still += slow * (band - still);
            const float low = s2 + g * band;
            s1 = 2.0f * band - s1;
            s2 = 2.0f * low - s2;
            return low;
        }
    };

    //==========================================================================
    class Engine
    {
    public:
        static constexpr int maxVoices = 8, controlEvery = 16;

        std::function<double (double)> noteToHz;        // the app's tuning; empty: equal temperament
        std::atomic<bool> mpe { false };
        float wander { 1.0f };                          // 0: oscillators that do not drift (measuring)

        // for the panel
        std::atomic<int> soundingVoices { 0 };
        std::atomic<float> lfoShown { 0.0f };

        void prepare (double rate)
        {
            hostRate = (float) rate;
            over = rate < 80000.0 ? 2 : 1;
            sampleRate = hostRate * (float) over;
            for (int i = 0; i <= tableSize; ++i)
            {
                ampTable[(size_t) i] = curve::amplifier ((float) i / (float) tableSize);
            }
            // half-band, 47 taps (Kaiser): 0.5 in the middle, every other tap nothing
            const auto bessel = [] (double x) { double sum = 1.0, term = 1.0; for (int k = 1; k < 30; ++k) { term *= x * x / (4.0 * k * k); sum += term; } return sum; };
            double sum = 0.0;
            for (int i = 0; i < halfTaps; ++i)
            {
                const double n = 2.0 * i + 1.0, r = n / 24.0;
                half[(size_t) i] = (float) (std::sin (n * pi * 0.5) / (n * pi) * bessel (7.5 * std::sqrt (std::max (0.0, 1.0 - r * r))) / bessel (7.5));
                sum += 2.0 * half[(size_t) i];
            }
            for (auto& h : half) h *= (float) (0.5 / sum);
            const float w = std::tan ((float) pi * std::min (toneHz, 0.45f * sampleRate) / sampleRate);
            toneG = w;
            highPass = std::exp (-2.0f * (float) pi * curve::couplingHz / hostRate);
            slowG = 1.0f - std::exp (-2.0f * (float) pi * curve::couplingHz / sampleRate);
            ampUp = 1.0f / (sampleRate * curve::amplifierRise); ampDown = 1.0f / (sampleRate * curve::amplifierFall);
            reset();
        }

        void reset()
        {
            for (int i = 0; i < maxVoices; ++i)
            {
                auto& v = voices[(size_t) i];
                v = Voice {};
                const float p = random01();
                v.osc1.start (p); v.osc2.start (p);         // together, so that the first notes are full ones
                v.drift1 = v.driftTo1 = random11(); v.drift2 = v.driftTo2 = random11();
            }
            held.clear(); held.reserve (128);
            sustained = false;
            for (auto& c : channels) c = {};
            tone.clear(); hpIn = hpOut = hp2In = hp2Out = 0.0f; delayPos = 0;
            delay.fill (0.0f);
            lfoPhase = 0.0; lfoValue = 0.0f; lfoHeld = random11();
            untilControl = 0; lastNote = 48.0f; clock = 0;
            soundingVoices.store (0);
        }

        // the knobs: before the notes and the sound of a block
        void set (const Values& values)
        {
            P = values;
            if (isPoly() != wasPoly) { wasPoly = isPoly(); allNotesOff(); }
        }

        //=== notes ============================================================
        void noteOn (int channel, int note, float velocity)
        {
            if (velocity <= 0.0f) { noteOff (channel, note); return; }
            for (auto& v : voices) v.slides = false;
            const bool legato = std::any_of (held.begin(), held.end(), [] (const Held& h) { return h.down; });
            held.erase (std::remove_if (held.begin(), held.end(), [&] (const Held& h) { return h.note == note && h.channel == channel; }), held.end());
            held.push_back ({ channel, note, velocity, true });
            const int trigger = choice (pTrigger);
            const bool glide = trigger != trigAutoglide || legato;
            if (isPoly())
                start (pick (channel, note), channel, note, velocity, true, glide);
            else
                start (voices[0], channel, note, velocity, trigger == trigMulti || ! legato || ! voices[0].env1.active(), glide);
        }

        //=== the arpeggiator's line (Arp.h) ===================================
        bool playsPoly() const { return isPoly(); }

        void lineOn (int note, bool accent, bool slide)
        {
            const float velocity = accent ? 1.0f : 0.71f;
            held.clear();
            held.push_back ({ 1, note, velocity, true });
            auto& v = isPoly() ? pick (1, note) : voices[0];
            v.slides = slide;
            start (v, 1, note, velocity, ! slide, slide || choice (pTrigger) != trigAutoglide);
            if (! slide)
            {
                v.accent = accent ? 1.0f : 0.0f;
                if (accent) v.gain1 *= 1.33f;           // (louder and brighter, wherever the velocity knobs stand)
            }
        }

        void lineOff (int note)
        {
            held.clear();
            for (auto& v : voices)
                if (v.note == note) { v.env1.release(); v.env2.release(); v.note = -1; }
        }

        void noteOff (int channel, int note)
        {
            for (auto& h : held)
                if (h.note == note && h.channel == channel)
                    h.down = false;
            if (sustained)
                return;
            dropLifted();
        }

        void sustainPedal (bool down)
        {
            sustained = down;
            if (! down) dropLifted();
        }

        void allNotesOff() { held.clear(); sustained = false; for (auto& v : voices) { v.env1.release(); v.env2.release(); v.note = -1; } }
        void allSoundOff() { held.clear(); sustained = false; for (auto& v : voices) { v.env1.stop(); v.env2.stop(); v.note = -1; } }

        // channel 1..16; bend -1..1, the others 0..1
        void bend (int channel, float v)     { channels[(size_t) channel].bend = v; }
        void pressure (int channel, float v) { channels[(size_t) channel].pressure = v; }
        void slide (int channel, float v)    { channels[(size_t) channel].slide = v; }
        void wheel (float v)                 { wheelTo = v; }

        //=== sound ============================================================
        // beatsPerSecond: the tempo; beat: where the song is, or negative when nothing runs
        void render (float* out, int count, double beatsPerSecond, double beat)
        {
            beatsPerSec = beatsPerSecond;
            songBeat = beat;
            for (int i = 0; i < count; ++i)
            {
                if (untilControl <= 0) { control(); untilControl = controlEvery; }
                --untilControl;
                float sum = 0.0f;
                for (int o = 0; o < over; ++o)
                {
                    float x = 0.0f;
                    for (auto& v : voices)
                        if (v.env1.active())
                            x += sample (v);
                    x = tone.run (x, toneG, toneDamping, 0.0f);
                    if (over == 2) { delay[(size_t) delayPos] = delay[(size_t) (delayPos + delaySize)] = x; delayPos = (delayPos + 1) % delaySize; }
                    sum = x;
                }
                if (over == 2)
                {
                    // the oldest sample is at delayPos; the middle one 23 behind the newest
                    const float* d = delay.data() + delayPos + (delaySize - 1) - 23;
                    sum = 0.5f * d[0];
                    for (int k = 0; k < halfTaps; ++k)
                        sum += half[(size_t) k] * (d[2 * k + 1] + d[-(2 * k + 1)]);
                }
                hpOut = highPass * (hpOut + sum - hpIn);
                hpIn = sum;
                // (the 24 dB filter has a second coupling capacitor)
                hp2Out = highPass * (hp2Out + hpOut - hp2In);
                hp2In = hpOut;
                gainNow += (gainTo - gainNow) * 0.002f;
                out[i] = soft ((steepNow ? hp2Out : hpOut) * gainNow);
            }
        }

    private:
        static constexpr double pi = 3.14159265358979323846;
        static constexpr int tableSize = 512, halfTaps = 12, delaySize = 48;
        static constexpr float toneHz = 13500.0f, toneDamping = 1.42f;

        struct Held { int channel, note; float velocity; bool down; };
        struct Channel { float bend { 0.0f }, pressure { 0.0f }, slide { 0.5f }; };

        struct Voice
        {
            int channel { 1 }, note { -1 };
            uint64_t age { 0 };
            Oscillator osc1, osc2;
            Envelope env1, env2;
            Stage2 ring, second;
            float velocity { 1.0f }, gain1 { 1.0f }, scale2 { 1.0f }, amp { 0.0f };
            float target { 48.0f }, pitch { 48.0f };                // glides from one to the other
            float inc1 { 0.0f }, inc2 { 0.0f }, inc1Step { 0.0f }, inc2Step { 0.0f };
            float g { 0.0f }, gStep { 0.0f }, gb { 0.0f }, gbStep { 0.0f };
            float damping { 1.0f }, dampingStep { 0.0f }, in { 1.0f }, inStep { 0.0f };
            float duty1 { 0.5f }, duty2 { 0.5f }, duty1Step { 0.0f }, duty2Step { 0.0f };
            float bendNow { 0.0f }, pressNow { 0.0f }, slideNow { 0.5f };
            float drift1 { 0.0f }, drift2 { 0.0f }, driftTo1 { 0.0f }, driftTo2 { 0.0f };
            float lfoAge { 0.0f };
            float accent { 0.0f };
            bool fresh { true }, slides { false };
        };

        //=== the notes held ===================================================
        void dropLifted()
        {
            if (isPoly())
            {
                for (auto& v : voices)
                    if (v.note >= 0 && std::none_of (held.begin(), held.end(), [&] (const Held& h) { return h.down && h.note == v.note && h.channel == v.channel; }))
                    { v.env1.release(); v.env2.release(); v.note = -1; }
                held.erase (std::remove_if (held.begin(), held.end(), [] (const Held& h) { return ! h.down; }), held.end());
                return;
            }
            held.erase (std::remove_if (held.begin(), held.end(), [] (const Held& h) { return ! h.down; }), held.end());
            auto& v = voices[0];
            if (held.empty()) { v.env1.release(); v.env2.release(); v.note = -1; return; }
            const auto& last = held.back();
            if (v.note == last.note && v.channel == last.channel) return;
            start (v, last.channel, last.note, last.velocity, choice (pTrigger) == trigMulti, true);   // back to the one still down
        }

        Voice& pick (int channel, int note)
        {
            const int n = (int) (P[pVoices] + 0.5f);
            Voice* best = nullptr;
            const int limit = std::max (2, std::min (n, maxVoices));
            for (int i = 0; i < limit; ++i)
                if (voices[(size_t) i].note == note && voices[(size_t) i].channel == channel) return voices[(size_t) i];
            for (int i = 0; i < limit; ++i)
                if (! voices[(size_t) i].env1.active() && (best == nullptr || voices[(size_t) i].age < best->age)) best = &voices[(size_t) i];
            if (best != nullptr) return *best;
            for (int i = 0; i < limit; ++i)
                if (voices[(size_t) i].env1.releasing() && (best == nullptr || voices[(size_t) i].env1.value() < best->env1.value())) best = &voices[(size_t) i];
            if (best != nullptr) return *best;
            for (int i = 0; i < limit; ++i)
                if (best == nullptr || voices[(size_t) i].age < best->age) best = &voices[(size_t) i];
            return *best;
        }

        void start (Voice& v, int channel, int note, float velocity, bool trigger, bool glide)
        {
            const bool slides = glide && (v.slides || curve::glideTau (P[pPortamento]) > 0.0f);
            v.channel = channel; v.note = note; v.age = ++clock;
            v.target = (float) note;
            if (! slides) v.pitch = v.target;
            else if (isPoly()) v.pitch = lastNote;
            lastNote = (float) note;
            if (! trigger)
                return;
            v.accent = 0.0f;
            v.velocity = velocity;
            const float soft = 1.0f - velocity;
            v.gain1 = std::pow (10.0f, -curve::velocityDb * P[pVelocity1] * std::pow (soft, 1.05f) / 20.0f);
            v.scale2 = 1.0f - 0.51f * P[pVelocity2] * soft;
            const bool silent = ! v.env1.active();
            if (silent) { v.ring.clear(); v.second.clear(); v.amp = 0.0f; v.fresh = true; }
            v.env1.trigger(); v.env2.trigger();
            v.lfoAge = 0.0f;
            const auto& c = channels[(size_t) channel];
            if (silent || isPoly()) { v.bendNow = c.bend; v.pressNow = c.pressure; v.slideNow = c.slide; }
            untilControl = 0;
        }

        //=== every sixteenth sample ===========================================
        void control()
        {
            const float seconds = (float) controlEvery / hostRate;
            moveLfo (seconds);
            wheelNow += (wheelTo - wheelNow) * 0.15f;
            // knobs under a moving hand: a few milliseconds behind it, at once when nothing sounds
            const float follow = soundingVoices.load (std::memory_order_relaxed) == 0 ? 1.0f : 0.12f;
            mixNow += (P[pMix] - mixNow) * follow;
            resNow += (P[pResonance] - resNow) * follow;
            cutoffNow += (P[pCutoff] - cutoffNow) * follow;
            filterEnvNow += (P[pFilterEnv] - filterEnvNow) * follow;
            const float mix = mixNow, res = resNow;
            level1 = std::cos ((float) pi * 0.5f * mix); level2 = std::sin ((float) pi * 0.5f * mix);
            if (level1 < 1.0e-4f) level1 = 0.0f;
            const bool steep = choice (pSlope) == slope24;
            const float ringing = curve::damping24 (res);
            secondNow = curve::secondDamping (res);
            limitNow = steep ? curve::selfLimit : 0.0f;
            const float in = curve::inputGain (res, steep);
            level1 *= in * (choice (pOsc1Wave) == waveSaw ? curve::sawLevel : curve::pulseLevel);
            level2 *= in * (choice (pOsc2Wave) == waveSaw ? curve::sawLevel : curve::pulseLevel);
            steepNow = steep;
            syncNow = P[pSync] > 0.5f;
            gainTo = 6.0f * P[pVolume] * P[pVolume];
            if (follow == 1.0f) gainNow = gainTo;

            const float tune = P[pTune], range = (float) (choice (pOsc2Range) - 1) * 12.0f;
            const float detune = curve::detuneCents (P[pOsc2Detune]) / 100.0f + range + std::floor (P[pOsc2Semi] + 0.5f);
            const float tau = curve::glideTau (P[pPortamento]);
            const float slideBy = tau > 0.0f ? 1.0f - std::exp (-seconds / tau) : 1.0f;
            const float lineSlideBy = 1.0f - std::exp (-seconds / std::max (tau, 0.02f));    // the 303's 60 ms
            const float delayTime = curve::lfoDelaySeconds (P[pLfoDelay]);
            const float dt = 1.0f / sampleRate;
            const float per = 1.0f / (float) (controlEvery * over);

            int sounding = 0;
            for (auto& v : voices)
            {
                if (! v.env1.active()) continue;
                ++sounding;
                v.env1.setRates (sampleRate, P[pAttack1], P[pDecay1], curve::sustain1 (P[pSustain1]), P[pRelease1]);
                v.env2.setRates (sampleRate, P[pAttack2], P[pDecay2], P[pSustain2], P[pRelease2]);
                v.pitch += (v.target - v.pitch) * (v.slides ? lineSlideBy : slideBy);
                if (std::abs (v.target - v.pitch) < 0.0005f) v.pitch = v.target;

                const auto& ch = channels[(size_t) v.channel];
                const auto& master = channels[1];
                v.bendNow += (ch.bend - v.bendNow) * 0.35f;
                v.pressNow += (ch.pressure - v.pressNow) * 0.12f;
                v.slideNow += (ch.slide - v.slideNow) * 0.12f;
                const bool own = mpe.load (std::memory_order_relaxed) && v.channel > 1;
                const float bendBy = own ? v.bendNow * 48.0f + master.bend * P[pBendRange] : v.bendNow * P[pBendRange];

                v.lfoAge += seconds;
                const float fade = delayTime <= 0.0f ? 1.0f : curve::clamp ((v.lfoAge / delayTime - 0.25f) / 0.75f, 0.0f, 1.0f);
                const float lfo = lfoValue * fade;
                const float env = v.env2.value() * v.scale2;
                const float vibrato = 0.6f * lfoValue * curve::clamp (wheelNow * P[pWheelPitch] + v.pressNow * P[pPressPitch], 0.0f, 2.0f) * 2.0f;

                // a thermal wander of a cent or two, each oscillator its own
                if (random01() < 0.004f) { v.driftTo1 = random11(); v.driftTo2 = random11(); }
                v.drift1 += (v.driftTo1 - v.drift1) * 0.002f;
                v.drift2 += (v.driftTo2 - v.drift2) * 0.002f;

                const float base = v.pitch + bendBy + tune + vibrato;
                const float n1 = base + P[pOsc1Env] * curve::envToPitch * env + curve::lfoToPitch (P[pOsc1Lfo]) * lfo + 0.016f + 0.012f * wander * v.drift1;
                const float n2 = base + detune + P[pOsc2Env] * curve::envToPitch * env + curve::lfoToPitch (P[pOsc2Lfo]) * lfo - 0.012f + 0.012f * wander * v.drift2;
                const float i1 = std::min (0.45f, hz (n1) * dt), i2 = std::min (0.45f, hz (n2) * dt);
                const float d1 = width (P[pOsc1Pw], choice (pOsc1PwSource), env, lfo), d2 = width (P[pOsc2Pw], choice (pOsc2PwSource), env, lfo);

                const float x = cutoffNow + curve::keyControl (v.pitch + bendBy) + (curve::envToFilter * filterEnvNow + 0.05f * v.accent) * env
                              + curve::lfoToFilter (P[pFilterLfo]) * lfo + 0.5f * (wheelNow * P[pWheelFilter] + v.pressNow * P[pPressFilter])
                              + (own ? 0.4f * (v.slideNow - 0.5f) : 0.0f);
                const float fc = steep ? curve::cutoff24 (x) : curve::cutoff12 (x, res);
                const float damping = steep ? ringing + curve::dampingPerHertz * std::min (fc, 9000.0f) : curve::damping12 (res, fc), in = 1.0f;
                const float top = 0.44f * sampleRate;
                const float g = std::tan ((float) pi * std::min (fc, top) * dt), gb = std::tan ((float) pi * std::min (fc * curve::secondRatio, top) * dt);

                v.osc1.setWave (choice (pOsc1Wave) == wavePulse); v.osc2.setWave (choice (pOsc2Wave) == wavePulse);
                if (v.fresh) { v.fresh = false; v.inc1 = i1; v.inc2 = i2; v.g = g; v.gb = gb; v.damping = damping; v.in = in; v.duty1 = d1; v.duty2 = d2; settle (v); }
                v.inc1Step = (i1 - v.inc1) * per; v.inc2Step = (i2 - v.inc2) * per;
                v.dampingStep = (damping - v.damping) * per; v.inStep = (in - v.in) * per;
                v.gStep = (g - v.g) * per; v.gbStep = (gb - v.gb) * per;
                v.duty1Step = (d1 - v.duty1) * per; v.duty2Step = (d2 - v.duty2) * per;
            }
            soundingVoices.store (sounding, std::memory_order_relaxed);
        }

        float width (float amount, int source, float env, float lfo) const
        {
            const float by = source == pwEnv2 ? env : source == pwLfo ? lfo : 1.0f;
            return curve::clamp (curve::duty (amount * by), 0.04f, 0.96f);
        }

        void moveLfo (float seconds)
        {
            static constexpr float beats[] = { 0.0f, 1.0f / 12, 1.0f / 8, 1.0f / 6, 1.0f / 4, 1.0f / 3, 3.0f / 8, 1.0f / 2, 2.0f / 3, 3.0f / 4,
                                               1.0f, 4.0f / 3, 3.0f / 2, 2.0f, 3.0f, 4.0f };
            const int sync = choice (pLfoSync);
            const double before = lfoPhase;
            if (sync > 0 && songBeat >= 0.0)
            {
                songBeat += seconds * beatsPerSec;
                lfoPhase = songBeat / beats[sync];
                lfoPhase -= std::floor (lfoPhase);
                if (lfoPhase < before) nextStep();
            }
            else
            {
                lfoPhase += seconds * (sync > 0 ? beatsPerSec / beats[sync] : (double) curve::lfoHertz (P[pLfoSpeed]));
                if (lfoPhase >= 1.0) { lfoPhase -= std::floor (lfoPhase); nextStep(); }
            }
            const float p = (float) lfoPhase;
            float to = 0.0f;
            switch (choice (pLfoShape))
            {
                case lfoRandom:   to = lfoHeld; break;
                case lfoTriangle: to = p < 0.25f ? 4.0f * p : p < 0.75f ? 2.0f - 4.0f * p : 4.0f * p - 4.0f; break;
                default:          to = 1.0f - 2.0f * p; break;                                          // falls, as the original's
            }
            lfoValue += (to - lfoValue) * 0.5f;     // (its jumps take a third of a millisecond, without a click)
            lfoShown.store (lfoValue, std::memory_order_relaxed);
        }
        void nextStep() { lfoHeld = random11(); }

        // The original's oscillators and filter never stop: a key only opens the amplifier behind them. Here they sleep
        // between notes, so before a note's first sample they run as long as the filter needs to be in full swing.
        void settle (Voice& v)
        {
            v.inc1Step = v.inc2Step = v.gStep = v.gbStep = v.dampingStep = v.inStep = v.duty1Step = v.duty2Step = 0.0f;
            const int n = (int) (sampleRate * (isPoly() ? 0.010f : 0.030f));
            for (int i = 0; i < n; ++i) filtered (v);
        }

        //=== every sample =====================================================
        float sample (Voice& v)
        {
            const float x = filtered (v);
            v.env2.next();
            // the amplifier follows its envelope as fast as it can, which is not at once
            const float to = table (ampTable, v.env1.next (v.amp > 0.97f));
            v.amp = std::max (v.amp - ampDown, std::min (v.amp + ampUp, to));
            return x * v.amp * v.gain1;
        }

        float filtered (Voice& v)
        {
            v.damping += v.dampingStep; v.in += v.inStep;
            v.inc1 += v.inc1Step; v.inc2 += v.inc2Step; v.g += v.gStep; v.gb += v.gbStep; v.duty1 += v.duty1Step; v.duty2 += v.duty2Step;
            const float round = v.osc1.advance (v.inc1, v.duty1, 1.0f, 0.0f);
            if (syncNow && round >= 0.0f)
            {
                v.osc2.advance (v.inc2, v.duty2, 1.0f - round, round);
                v.osc2.reset (round);
                v.osc2.advance (v.inc2, v.duty2, round, 0.0f);
            }
            else
                v.osc2.advance (v.inc2, v.duty2, 1.0f, 0.0f);

            // (the smallest noise, so that a filter that sings by itself has something to start from)
            float x = v.in * (level1 * v.osc1.output (v.duty1) + level2 * v.osc2.output (v.duty2)) + 1.0e-6f * random11();
            x = v.ring.run (x, v.g, v.damping, limitNow, steepNow ? slowG : 0.0f);
            if (steepNow) x = v.second.run (bent (x), v.gb, secondNow, 0.0f, slowG);
            else x = -x;
            return x;
        }

        static float table (const std::array<float, tableSize + 1>& t, float x)
        {
            const float p = x * (float) tableSize;
            const int i = std::min (tableSize - 1, (int) p);
            return t[(size_t) i] + (p - (float) i) * (t[(size_t) i + 1] - t[(size_t) i]);
        }

        // between the stages: a loud ring leaves the first one with its tops pressed flat
        static float bent (float x)
        {
            const float u = curve::clamp (x * (1.0f / curve::stageLimit), -3.0f, 3.0f), q = u * u;
            return curve::stageLimit * u * (27.0f + q) / (27.0f + 9.0f * q);
        }

        // full until 0.7, then rounded off below 1: chords stay out of the converter's way
        static float soft (float x)
        {
            const float a = std::abs (x);
            if (a <= 0.7f) return x;
            const float over1 = (a - 0.7f) / 0.3f, y = 0.7f + 0.3f * std::tanh (over1);
            return x < 0.0f ? -y : y;
        }

        float hz (float note) const { return noteToHz ? (float) noteToHz ((double) note) : 440.0f * std::exp2 ((note - 69.0f) / 12.0f); }
        int choice (int p) const { return (int) (P[(size_t) p] + 0.5f); }
        bool isPoly() const { return P[pPoly] > 0.5f; }

        float random01() { seed = seed * 1664525u + 1013904223u; return (float) (seed >> 8) * (1.0f / 16777216.0f); }
        float random11() { return 2.0f * random01() - 1.0f; }

        Values P = defaults();
        std::array<Voice, (size_t) maxVoices> voices;
        std::vector<Held> held;
        std::array<Channel, 17> channels;
        bool sustained { false }, wasPoly { false };
        uint64_t clock { 0 };
        uint32_t seed { 0x2F6E2B1u };
        float lastNote { 48.0f };

        float hostRate { 48000.0f }, sampleRate { 96000.0f };
        int over { 2 }, untilControl { 0 };
        std::array<float, tableSize + 1> ampTable {};
        std::array<float, (size_t) halfTaps> half {};
        std::array<float, (size_t) delaySize * 2> delay {};
        int delayPos { 0 };
        Stage2 tone;
        float ampUp { 0.001f }, ampDown { 0.003f }, slowG { 0.0f };
        float toneG { 0.5f }, highPass { 0.997f }, hpIn { 0.0f }, hpOut { 0.0f }, hp2In { 0.0f }, hp2Out { 0.0f };

        float level1 { 0.0f }, level2 { 0.0f }, limitNow { 0.0f }, secondNow { 1.1f }, gainNow { 1.0f }, gainTo { 1.0f }, mixNow { 0.5f }, resNow { 0.0f }, cutoffNow { 0.5f }, filterEnvNow { 0.0f };
        bool steepNow { true }, syncNow { false };
        double lfoPhase { 0.0 }, beatsPerSec { 2.0 }, songBeat { -1.0 };
        float lfoValue { 0.0f }, lfoHeld { 0.0f }, wheelNow { 0.0f }, wheelTo { 0.0f };
    };
}
