#pragma once
// Aquanode Modular - Bassmaker: its arpeggiator, the 303 module's grid.
//
// The same patterns as the 303 module's (Acid303Pattern: a note, an octave, an accent, a slide and note / tie /
// rest for each step, sixteen steps a bar, one to four bars) with the same makers (ANY, ARP, OCT, ACID, DRIFT,
// BLOOM, TIDE), the same gate - the first half of a step - and the same swing. One thing is Bassmaker's own: a key
// played while it runs moves the line there.

#include "Engine.h"

namespace bassmaker
{
    struct ArpSettings
    {
        bool playing { false };
        int bars { 1 }, key { 0 };
        double bpm { 126.0 };
        float swing { 0.0f };       // 0..1; right up, a pair of sixteenths is three to one
    };

    class Arp
    {
    public:
        static constexpr int lowC = 36;

        std::atomic<int> shownStep { -1 };

        void setPattern (const Acid303Pattern& p) { pattern = p; }
        void prepare (double rate) { sampleRate = rate; step = -1; running = false; sounding = -1; root = lowC; }
        void setRoot (int note) { root = note; }
        bool isRunning() const { return running; }
        // where the line is, in beats since it started: the LFO's clock goes with it
        double beats() const { return played * settings.bpm / (60.0 * sampleRate); }

        // from the first step again, with the next block that plays
        void restart (Engine& e) { stop (e); }

        void set (const ArpSettings& s, Engine& e)
        {
            settings = s;
            if (! s.playing && running) { stop (e); root = lowC; }
            else if (s.playing && ! running)
            {
                e.allNotesOff();
                running = true;
                slid = false;
                step = 0; position = 0.0; played = 0.0;
                play (e);
            }
        }

        // samples until something happens (at least one)
        int until() const
        {
            const double len = length();
            double next = len - position;
            if (! gateDone) next = std::min (next, std::max (0.0, gate * len - position));
            return std::max (1, (int) std::ceil (next - 1.0e-6));
        }

        // that many samples have gone by
        void moved (int samples, Engine& e)
        {
            position += samples;
            played += samples;
            if (const double len = length(); position >= len - 1.0e-6)
            {
                position = std::max (0.0, position - len);
                step = (step + 1) % count();
                play (e);
            }
            else if (! gateDone && position >= gate * len - 1.0e-6)
            {
                gateDone = true;
                silence (e);
                slid = false;
            }
        }

    private:
        static constexpr double gate = 0.5;

        int count() const { return std::max (1, std::min (settings.bars, (int) Acid303Pattern::kMaxBars)) * Acid303Pattern::kStepsPerBar; }
        double length() const
        {
            const double sw = 0.5 * curve::clamp (settings.swing, 0.0f, 1.0f);
            return 60.0 / settings.bpm / 4.0 * sampleRate * (step % 2 == 1 ? 1.0 - sw : 1.0 + sw);
        }

        void silence (Engine& e)
        {
            if (sounding >= 0) e.lineOff (sounding);
            sounding = -1;
        }

        void stop (Engine& e)
        {
            silence (e);
            running = false;
            step = -1;
            shownStep.store (-1, std::memory_order_relaxed);
        }

        void play (Engine& e)
        {
            if (step >= count()) step = 0;
            shownStep.store (step, std::memory_order_relaxed);
            const auto& now = pattern.steps[(size_t) step];
            const auto& next = pattern.steps[(size_t) ((step + 1) % count())];
            if (now.time == 2 || (now.time == 1 && sounding < 0))
            {
                silence (e);
                slid = false;
                gateDone = true;
                return;
            }
            if (now.time == 0)
            {
                const int note = std::max (0, std::min (127, root + now.note + 12 * now.octave + settings.key));
                const bool slide = slid && sounding >= 0 && ! e.playsPoly();      // (Poly: every step its own voice)
                if (! slide) silence (e);
                e.lineOn (note, now.accent, slide);
                sounding = note;
            }
            gateDone = now.slide || next.time == 1;
            slid = now.slide;
        }

        Acid303Pattern pattern;
        ArpSettings settings;
        double sampleRate { 48000.0 }, position { 0.0 }, played { 0.0 };
        int step { -1 }, sounding { -1 }, root { lowC };
        bool running { false }, gateDone { true }, slid { false };
    };
}
