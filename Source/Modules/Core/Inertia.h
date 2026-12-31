#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <cmath>

// (7.6.1) Inertia: what the Inertia module does to every other module's knobs.
//
// A knob the player moves is not read where it stands but where a heavy one would have got to: its
// movement is taken down as a path (where it went, and how long it took) and played back slower, its
// corners rounded off. A quick turn stays the quicker one, a slow turn becomes a slow glide, a turn
// there and back goes there and back. The knob on the screen, the patch and the DAW keep the
// player's own value; only the sound lags.
namespace aquanode::inertia
{
    struct Settings
    {
        bool on { false }, modulated { false };
        float time { 1.0f };        // seconds
        float smooth { 0.5f };      // 0..1
    };

    // what the module's picture shows (audio thread writes, message thread reads)
    struct Shown
    {
        std::atomic<float> hand { 0.5f }, knob { 0.5f };     // the last knob moved: the hand's place, the sound's
        std::atomic<int> gliding { 0 };
    };

    constexpr int kManyAtOnce = 10;      // more knobs than hands can turn: a preset or a morph, taken at once

    // The knobs under way. Audio thread only, no allocation; positions are 0..1 of a knob's travel.
    template <int kKnobs, int kPoints>
    class GliderOf
    {
    public:

        void prepare (double rate) { sampleRate = rate > 0.0 ? rate : 48000.0; clear(); }
        void clear() { for (auto& g : glides) g.owner = nullptr; numActive = 0; }
        bool active() const { return numActive > 0; }
        int size() const { return numActive; }

        // the knob went from `from` (where it stood at the last look) to `to`; at: where the sound has it now.
        // sinceLook: seconds since the last look at the knobs. false: no room, take the value at once
        bool moved (void* owner, int index, float at, float to, float sinceLook)
        {
            Glide* g = nullptr;
            Glide* room = nullptr;
            for (auto& x : glides)
            {
                if (x.owner == owner && x.index == index) { g = &x; break; }
                if (x.owner == nullptr && room == nullptr) room = &x;
            }
            if (g == nullptr)
            {
                if (room == nullptr) return false;
                g = room;
                g->owner = owner; g->index = index;
                g->head = g->count = 0;
                g->from = g->at = g->y1 = g->y2 = g->last = at;
                g->done = g->queued = 0.0f;
                g->still = 1.0f;
                ++numActive;
            }
            const float distance = std::abs (to - g->last);
            // how long this part of the turn took: since the last one, a rest counting for little
            const float took = juce::jmax (juce::jmin (g->still + sinceLook, 0.12f), distance * 0.2f);
            g->still = 0.0f;
            const bool full = g->count >= kPoints;
            if (g->count > 1)
            {
                auto& p = g->points[(size_t) ((g->head + g->count - 1) % kPoints)];
                const float before = g->points[(size_t) ((g->head + g->count - 2) % kPoints)].to;
                const bool sameWay = (p.to - before) * (to - p.to) >= 0.0f;
                if (full || (sameWay && p.seconds < 0.012f))
                {
                    p.to = to; p.seconds += took;
                    g->queued += took; g->last = to;
                    newest = g;
                    return true;
                }
            }
            g->points[(size_t) ((g->head + g->count) % kPoints)] = { to, took };
            ++g->count;
            g->queued += took; g->last = to;
            newest = g;
            return true;
        }

        // `samples` go by. put (owner, index, position, done) for each knob under way; done: it has arrived
        template <typename Put>
        void advance (int samples, const Settings& s, Put&& put)
        {
            if (numActive == 0) return;
            const float dt = (float) (samples / sampleRate);
            const float time = juce::jmax (0.0f, s.time);
            const float slowest = 1.0f / (1.0f + 2.0f * time);          // played back this much slower
            const float furthest = 0.02f + 1.5f * time;                 // ... unless it falls too far behind
            const float round = juce::jlimit (0.0f, 1.0f, s.smooth) * (0.012f + 0.13f * time);
            const float follow = dt / (round + dt);
            for (auto& g : glides)
            {
                if (g.owner == nullptr) continue;
                g.still += dt;
                float left = dt * juce::jmin (4.0f, juce::jmax (slowest, g.queued / furthest));
                while (left > 0.0f && g.count > 0)
                {
                    const auto& p = g.points[(size_t) g.head];
                    const float rest = p.seconds - g.done;
                    if (left < rest)
                    {
                        g.done += left; g.queued -= left;
                        g.at = g.from + (p.to - g.from) * (g.done / p.seconds);
                        left = 0.0f;
                        break;
                    }
                    left -= rest; g.queued -= rest;
                    g.from = g.at = p.to;
                    g.done = 0.0f;
                    g.head = (g.head + 1) % kPoints;
                    --g.count;
                }
                if (g.count == 0) g.queued = 0.0f;
                g.y1 += (g.at - g.y1) * follow;
                g.y2 += (g.y1 - g.y2) * follow;
                const bool done = g.count == 0 && std::abs (g.y2 - g.at) < 1.0e-5f && std::abs (g.y1 - g.at) < 1.0e-5f;
                put (g.owner, g.index, done ? g.at : g.y2, done);
                if (&g == newest) { shownHand = g.last; shownKnob = g.y2; }
                if (done) { g.owner = nullptr; --numActive; }
            }
        }

        void drop (const void* owner, int index)
        {
            for (auto& g : glides)
                if (g.owner == owner && g.index == index) { g.owner = nullptr; --numActive; return; }
        }

        // the knobs of a module that is gone
        template <typename Keep>
        void forget (Keep&& keep)
        {
            for (auto& g : glides)
                if (g.owner != nullptr && ! keep (g.owner)) { g.owner = nullptr; --numActive; }
        }

        float shownHand { 0.5f }, shownKnob { 0.5f };

    private:
        struct Point { float to { 0.0f }, seconds { 0.0f }; };
        struct Glide
        {
            void* owner { nullptr };
            int index { 0 }, head { 0 }, count { 0 };
            float from { 0.0f }, at { 0.0f }, y1 { 0.0f }, y2 { 0.0f }, last { 0.0f };
            float done { 0.0f }, queued { 0.0f }, still { 1.0f };
            std::array<Point, (size_t) kPoints> points {};
        };
        std::array<Glide, (size_t) kKnobs> glides {};
        Glide* newest { nullptr };
        int numActive { 0 };
        double sampleRate { 48000.0 };
    };

    using Glider = GliderOf<96, 192>;           // the patch's
    using SmallGlider = GliderOf<24, 96>;       // a hosted plugin's

    // A cable's value on its way to a knob (Modulated Knobs on): the same weight, for something that never stops moving
    struct CableLag
    {
        float y1 { 0.0f }, y2 { 0.0f };
        juce::uint64 note { ~(juce::uint64) 0 };        // the note it belongs to: a new one starts where the cable stands
        juce::int64 at { -1 };

        float next (float x, juce::uint64 noteNow, juce::int64 now, float tauSamples) noexcept
        {
            if (at < 0 || note != noteNow || now - at > (juce::int64) 48000) { y1 = y2 = x; note = noteNow; at = now; return x; }
            const float n = (float) (now - at);
            at = now;
            const float a = n / (tauSamples + n);
            y1 += (x - y1) * a;
            y2 += (y1 - y2) * a;
            return y2;
        }
    };
}
