//==============================================================================
// Formula Control (7.6.1) - a line of maths as a control signal: four inputs x,
// y, z and w (each with its knob added), the song's time, the note played, and
// some eighty functions from sin to rand (Modules/Shared/Formula.h). The
// formula is typed on the card and saved in the patch; the Functions list shows
// what there is and puts it in at the caret (7.6.2), around what is selected; Presets
// has shapes to start from, Random makes up new ones (7.6.2). A formula that cannot be read leaves the last good one playing
// and says what is wrong and where.
//
// Flexible: with something per voice coming in every note works it out for
// itself (t starts with each note), otherwise there is one for the whole patch.
// Every sixteenth sample, gliding from one result to the next, or - Audio Rate -
// every sample.
//==============================================================================
#include "../../Core/ModuleCore.h"
#include "../../Shared/Formula.h"
#include "../../Shared/LookPalette.h"

using namespace aquanode;

class FormulaModule final : public SynthModule
{
public:
    enum P { pX, pY, pZ, pW, pRange, pRate };
    static constexpr int kEvery = 16;
    static const char* firstFormula() { return "0.5 + 0.5 * sin (2 * pi * beat / 4)"; }

    static ModuleDescriptor descriptor()
    {
        ModuleDescriptor d;
        d.typeId = "util.formula";
        d.displayName = "Formula Control";
        d.description = "Type a formula of x, y, z and w and use the result as a control signal. The Functions list shows everything it understands: choose one and it goes in at the caret, or around what is selected. Presets has shapes to start from, Random makes up a new one.";
        d.section = ModuleSection::Utility;
        d.sidebarOrder = 25;
        d.searchKeywords = "formula controller math maths expression function equation script code xyz sin rand random lfo automation control";
        d.sockets = { modIn ("xIn", "x"), modIn ("yIn", "y"), modIn ("zIn", "z"), modIn ("wIn", "w"),
                      modOut ("out", "Out"), audioOut ("audioOut", "Audio Out") };
        d.params = {
            makeRotary ("x", "x", -1.0f, 1.0f, 0.0f, 0),
            makeRotary ("y", "y", -1.0f, 1.0f, 0.0f, 0),
            makeRotary ("z", "z", -1.0f, 1.0f, 0.0f, 0),
            makeRotary ("w", "w", -1.0f, 1.0f, 0.0f, 0),
            makeCombo  ("range", "Output", { "0 to 1", "-1 to 1", "Free" }, 0, 0, 2).noMod(),
            makeCombo  ("rate", "Rate", { "Control", "Audio" }, 0, 0, 2).noMod()
        };
        return d;
    }

    FormulaModule() { setFormula (firstFormula()); }

    VoiceMode voiceMode() const override { return VoiceMode::Flexible; }

    //=== the formula (message thread) =========================================
    void setFormula (const juce::String& t)
    {
        text = t;
        juce::String wrong;
        int at = 0;
        auto next = formula::Program::compile (t, wrong, at);
        problem = wrong;
        problemAt = at;
        if (next == nullptr) return;
        std::shared_ptr<const formula::Program> old;        // (let go here, not on the audio thread)
        {
            const juce::SpinLock::ScopedLockType sl (lock);
            old = std::exchange (waiting, std::move (next));
            changed = true;
        }
        std::lock_guard<std::mutex> g (keepLock);
        kept.push_back (std::move (old));
        kept.erase (std::remove_if (kept.begin(), kept.end(), [] (const auto& p) { return p == nullptr || p.use_count() == 1; }), kept.end());
    }
    juce::String text, problem;
    int problemAt { 0 };
    std::function<void()> onTextLoaded;

    juce::String saveCustomState() const override { return "formula1:" + text; }
    void loadCustomState (const juce::String& s) override
    {
        setFormula (s.startsWith ("formula1:") ? s.substring (9) : s);
        if (onTextLoaded) onTextLoaded();
    }

    std::unique_ptr<juce::Component> createExtraContentComponent() override;
    int extraContentHeight() const override { return 228; }
    int preferredModuleWidth() const override { return 470; }

    std::atomic<float> shownOut { 0.0f }, shownIn[4] {};
    std::atomic<juce::uint32> shownTick { 0 };

    //=== the audio thread =====================================================
    void prepare (double sr) override { SynthModule::prepare (sr); reset(); }
    void reset() override { for (auto& l : lanes) l = {}; running = 0.0; freeBeat = 0.0; }
    void voiceReset (int v) override { lanes[(size_t) v] = {}; }
    void voiceNoteOn (int v, int, bool) override
    {
        auto& l = lanes[(size_t) v];
        l.memory.clear();
        l.age = 0.0; l.until = 0; l.fresh = true; l.gate = true;
        l.memory.seed ^= (juce::uint32) juce::Random::getSystemRandom().nextInt();
    }
    void voiceNoteOff (int v) override { lanes[(size_t) v].gate = false; }

    void blockStart() override
    {
        {
            const juce::SpinLock::ScopedTryLockType sl (lock);
            if (sl.isLocked() && changed)
            {
                program = waiting;      // (the old one lives on in `kept`)
                changed = false;
                for (auto& l : lanes) { l.memory.clear(); l.until = 0; }
            }
        }
        if (hostPlayHead != nullptr)
            if (const auto pos = hostPlayHead->getPosition(); pos.hasValue() && pos->getIsPlaying())
                if (const auto ppq = pos->getPpqPosition()) freeBeat = *ppq;      // (the song's place, while it plays)
        lastLane = -1;
        shownTick.fetch_add (1, std::memory_order_relaxed);
    }

    void processSample (const StereoFrame* in, StereoFrame* out) override { step(); run (kMaxVoices, -1, in, out); }
    void processVoiceSample (int v, const StereoFrame* in, StereoFrame* out) override
    {
        if (v <= lastLane || lastLane < 0) step();
        lastLane = v;
        run (v, v, in, out);
    }

private:
    struct Lane
    {
        formula::Memory memory;
        double age { 0.0 };
        int until { 0 };
        float now { 0.0f }, inc { 0.0f };
        bool fresh { true }, gate { false };
    };

    void step()
    {
        const double dt = 1.0 / sampleRate;
        running += dt;
        freeBeat += dt * tempoBpm / 60.0;
    }

    void run (int lane, int v, const StereoFrame* in, StereoFrame* out)
    {
        auto& l = lanes[(size_t) lane];
        const bool audio = param (pRate) > 0.5f;
        if (--l.until <= 0)
        {
            const int every = audio ? 1 : kEvery;
            l.until = every;
            formula::Inputs q;
            q.x = param (pX) + in[0][0]; q.y = param (pY) + in[1][0]; q.z = param (pZ) + in[2][0]; q.w = param (pW) + in[3][0];
            q.time = running; q.note = l.age; q.beat = freeBeat; q.bpm = tempoBpm;
            q.key = laneKey (v, 0); q.velocity = laneVelocity (v);
            if (midiControls != nullptr)
            {
                q.gate = v >= 0 ? (l.gate ? 1.0 : 0.0) : midiControls->heldCount > 0 ? 1.0 : 0.0;
                q.wheel = midiControls->modWheel;
                q.bend = midiControls->bend;
                q.pressure = juce::jmax (midiControls->aftertouch, mpeVoicePressure (v));
            }
            q.seconds = every / sampleRate;
            float r = program != nullptr ? (float) program->run (q, l.memory) : 0.0f;
            const int range = (int) (param (pRange) + 0.5f);
            r = range == 0 ? juce::jlimit (0.0f, 1.0f, r) : range == 1 ? juce::jlimit (-1.0f, 1.0f, r) : juce::jlimit (-100.0f, 100.0f, r);
            if (l.fresh || audio) { l.now = r; l.inc = 0.0f; l.fresh = false; }
            else l.inc = (r - l.now) / (float) every;
            shownOut.store (r, std::memory_order_relaxed);
            shownIn[0].store ((float) q.x, std::memory_order_relaxed); shownIn[1].store ((float) q.y, std::memory_order_relaxed);
            shownIn[2].store ((float) q.z, std::memory_order_relaxed); shownIn[3].store ((float) q.w, std::memory_order_relaxed);
        }
        l.now += l.inc;
        l.age += 1.0 / sampleRate;
        out[0] = { l.now, l.now };
        out[1] = { l.now, l.now };
    }

    juce::SpinLock lock;
    std::shared_ptr<const formula::Program> waiting, program;
    bool changed { false };
    std::mutex keepLock;
    std::vector<std::shared_ptr<const formula::Program>> kept;
    std::array<Lane, (size_t) kMaxVoices + 1> lanes {};
    double running { 0.0 }, freeBeat { 0.0 };
    int lastLane { -1 };
};

namespace
{
    //==========================================================================
    // (7.6.2) shapes to start from: all run with the song's beat (or by themselves), all
    // between 0 and 1, whatever the four knobs say
    struct Shape { const char* name; const char* group; const char* text; };
    const std::vector<Shape>& shapes()
    {
        static const std::vector<Shape> t {
            { "Sine", "Smooth", "0.5 + 0.5 * sin (2 * pi * beat / 4)" },
            { "Rubber Band", "Smooth", "// a sine whose speed is pulled by another one\nsine (beat / 2 + 1.2 * sine (beat / 8))" },
            { "Beating", "Smooth", "// two sines drifting apart and together\n0.5 + 0.25 * sin (2 * pi * beat) + 0.25 * sin (2 * pi * beat * 1.125)" },
            { "Ocean", "Smooth", "swell = sine (time / 7)\nwaves = noise (time * 0.9) * 0.7 + noise (time * 2.3 + 40) * 0.3\nwaves * (0.35 + 0.65 * swell)" },
            { "Ripples", "Smooth", "// faster and higher through every bar\np = frac (beat / 4)\n0.5 + 0.5 * p * sin (2 * pi * 9 * p ^ 2)" },
            { "Struck Bell", "Smooth", "p = frac (beat / 4)\n0.5 + 0.5 * exp (-4 * p) * sin (2 * pi * 8 * p)" },

            { "Shark Fin", "Shapes", "p = frac (beat / 2)\np < 0.6 ? (1 - exp (-6 * p)) / 0.973 : exp (-14 * (p - 0.6))" },
            { "Bouncing Ball", "Shapes", "p = frac (beat / 4)\nabs (cos (3 * pi * p / (1.2 - p))) * (1 - p) ^ 1.5" },
            { "Folded Sine", "Shapes", "// turns back at the edges, more and more\nfold (0.5 + (0.5 + 1.5 * tri (beat / 16)) * sin (2 * pi * beat / 4))" },
            { "Mountains", "Shapes", "// a triangle with smaller ones on it, and smaller ones on those\np = beat / 8\n0.5 * tri (p) + 0.26 * tri (3 * p + 0.2) + 0.15 * tri (7 * p) + 0.09 * tri (17 * p)" },
            { "Saw into Sine", "Shapes", "mix (saw (beat), sine (beat), tri (beat / 16))" },
            { "Heartbeat", "Shapes", "p = frac (beat / 2)\nexp (-((p - 0.12) * 22) ^ 2) + 0.55 * exp (-((p - 0.34) * 16) ^ 2)" },

            { "Pump", "Rhythm", "// ducks on every beat, as a side chain does\n1 - exp (-7 * frac (beat))" },
            { "Euclid Plucks", "Rhythm", "hit = euclid (floor (beat * 4), 5, 16)\nenv (hit, 0.005, 0.25) ^ 2" },
            { "Three over Four", "Rhythm", "max ((1 - frac (beat * 3 / 4)) ^ 4, 0.6 * (1 - frac (beat)) ^ 4)" },
            { "Ratchet", "Rhythm", "// every beat split into one to four\nn = 1 + floor (4 * rand (floor (beat)))\n(1 - frac (beat * n)) ^ 2" },
            { "Stutter", "Rhythm", "// a gate that hurries in the last beat of a bar\nspeed = beat % 4 < 3 ? 1 : 4\npulse (beat * speed, 0.5) * (1 - 0.6 * frac (beat))" },
            { "Dotted", "Rhythm", "p = frac (beat * 4 / 3)\ncurve (1 - p, -12) * (beat % 4 < 2 ? 1 : 0.55)" },

            { "Sample and Hold", "Random", "rand (floor (beat * 2))" },
            { "Lazy Steps", "Random", "// seven heights, each one reached a little late\nsmooth (steps (rand (floor (beat)), 7), 0.08)" },
            { "Sixteen Steps", "Random", "// the same sixteen, a few of them new every four bars\nstep = floor (beat * 2) % 16\nlater = floor (beat / 16)\nrand (step + 32) < 0.7 ? rand (step) : rand (step + 100 * later)" },
            { "Wandering", "Random", "0.65 * noise (beat / 2) + 0.35 * noise (beat * 3 + 50)" },
            { "Candle", "Random", "// flickers, and now and then nearly goes out\nflicker = smooth (rand (floor (time * 12)), 0.04)\nflicker * (0.25 + 0.75 * sqrt (noise (time * 1.5 + 3)))" },
            { "Chaos", "Random", "// each step from the one before: v * (1 - v)\nv = clamp (last, 0.08, 0.97)\nhold (3.93 * v * (1 - v), pulse (beat * 2, 0.5))" },
        };
        return t;
    }

    // plays a formula through without a sound: does something happen between 0 and 1, all the way along,
    // and is it more than one wave over and over (its peaks, or its valleys, at different heights)?
    bool isLively (const juce::String& text)
    {
        juce::String wrong;
        int at = 0;
        const auto program = formula::Program::compile (text, wrong, at);
        if (program == nullptr) return false;
        formula::Memory memory;
        formula::Inputs in;
        constexpr int kParts = 4, kEach = 400;
        in.seconds = 0.01;      // (sixteen seconds, thirty-two beats)
        float lowest = 1.0f, highest = 0.0f, before = 0.0f;
        int outside = 0, edge = 0, turns = 0, direction = 0;
        struct Spread
        {
            double sum { 0.0 }, squares { 0.0 };
            int n { 0 };
            void add (double v) { sum += v; squares += v * v; ++n; }
            double get() const { return n > 1 ? std::sqrt (juce::jmax (0.0, squares / n - (sum / n) * (sum / n))) : 0.0; }
        } peaks, valleys;
        for (int part = 0; part < kParts; ++part)
        {
            float lo = 1.0e9f, hi = -1.0e9f;
            for (int i = 0; i < kEach; ++i)
            {
                in.time = in.note = (part * kEach + i) * in.seconds;
                in.beat = in.time * 2.0;
                const float raw = (float) program->run (in, memory), v = juce::jlimit (0.0f, 1.0f, raw);
                if (raw < -0.03f || raw > 1.03f) ++outside;
                if (v < 0.015f || v > 0.985f) ++edge;
                lo = juce::jmin (lo, v); hi = juce::jmax (hi, v);
                const int now = v > before + 0.004f ? 1 : v < before - 0.004f ? -1 : 0;
                if (now != 0) { if (direction != 0 && now != direction) { ++turns; (direction > 0 ? peaks : valleys).add (before); } direction = now; }
                before = v;
            }
            if (hi - lo < 0.25f) return false;       // (a quarter of the time nearly nothing)
            lowest = juce::jmin (lowest, lo); highest = juce::jmax (highest, hi);
        }
        const int all = kParts * kEach;
        return highest - lowest > 0.6f && outside < all / 12 && edge < all * 6 / 10 && turns >= 6 && turns < 260 && juce::jmax (peaks.get(), valleys.get()) > 0.11;
    }

    // Random: two waves from a few kinds, put together in one of a few ways - and looked at before it is given out
    juce::String rollShape (juce::Random& random)
    {
        const auto whole = [&] (int lo, int hi) { return juce::String (random.nextInt ({ lo, hi + 1 })); };
        const auto number = [&] (double lo, double hi, int places = 2) { return juce::String (lo + (hi - lo) * random.nextDouble(), places); };
        const auto any = [&] (std::initializer_list<juce::String> from) { return *(from.begin() + random.nextInt ((int) from.size())); };
        const auto pace = [&] { return any ({ "beat", "beat", "beat / 2", "beat / 2", "beat / 4", "beat * 2", "beat * 3 / 4", "beat / 3", "beat * 2 / 3" }); };
        const auto slow = [&] { return any ({ "beat / 8", "beat / 16", "beat / 12", "time / " + whole (5, 11) }); };
        const auto wave = [&]
        {
            const auto p = pace();
            return any ({ "sine (" + p + ")", "tri (" + p + ")", "sine (" + p + " + " + number (0.3, 1.8, 1) + " * sine (" + pace() + "))",
                          "(1 - saw (" + p + ")) ^ " + whole (2, 6), "saw (" + p + ")", "saw (" + p + ") ^ " + whole (2, 4), "fold (" + number (1.3, 4.0, 1) + " * sine (" + p + "))",
                          "abs (sin (pi * " + p + ")) ^ " + number (0.4, 3.0, 1), "exp (-" + whole (3, 10) + " * frac (" + p + "))",
                          "noise (" + p + " + " + whole (1, 99) + ")", "noise (" + whole (2, 4) + " * " + p + " + " + whole (1, 99) + ")", "rand (floor (" + p + " * 2) + " + whole (1, 99) + ")",
                          "euclid (floor (beat * 4), " + whole (3, 7) + ", " + any ({ "8", "16", "12" }) + ")", "curve (tri (" + p + "), " + whole (-9, 9) + ")" });
        };
        for (int tries = 0; tries < 200; ++tries)
        {
            const auto one = wave(), two = wave();
            juce::String t;
            switch (random.nextInt (10))
            {
                case 0: t = "one = " + one + "\ntwo = " + two + "\nmix (one, two, sine (" + slow() + "))"; break;
                case 1: t = one + " * (" + number (0.15, 0.5) + " + " + number (0.5, 0.85) + " * " + two + ")"; break;
                case 2: t = "max (" + one + ", " + number (0.4, 0.8) + " * " + two + ")"; break;
                case 3: t = "abs (" + one + " - " + two + ")"; break;
                case 4: t = "wrap (" + one + " + " + number (0.3, 1.0) + " * " + two + ")"; break;
                case 5: t = "steps (mix (" + one + ", " + two + ", " + number (0.25, 0.75) + "), " + whole (3, 9) + ")"; break;
                case 6: t = "smooth (" + one + " > " + two + " ? " + number (0.75, 1.0) + " : " + number (0.0, 0.25) + ", " + number (0.02, 0.15) + ")"; break;
                case 7: t = "n = 1 + floor (" + whole (2, 5) + " * " + wave() + ")\np = frac (beat * n / 2)\n" + any ({ "(1 - p) ^ " + whole (2, 4), "sin (pi * p)", "1 - exp (-6 * p)", "p * (1 - p) * 4" }); break;
                case 8: t = "p = frac (" + any ({ "beat / 4", "beat / 2", "beat / 8" }) + ")\n" + any ({ "abs (cos (" + whole (2, 5) + " * pi * p / (1.2 - p))) * (1 - p) ^ " + number (0.5, 1.8, 1),
                                                                                              "0.5 + 0.5 * (1 - p) * sin (2 * pi * " + whole (4, 14) + " * p ^ " + number (0.6, 2.0, 1) + ")",
                                                                                              "fold (" + whole (2, 6) + " * p ^ " + number (0.5, 2.5, 1) + ")" }); break;
                default: t = "fold (0.5 + " + number (0.5, 2.0) + " * (" + one + " - " + two + "))"; break;
            }
            if (isLively (t)) return t;
        }
        return shapes()[(size_t) random.nextInt ((int) shapes().size())].text;
    }

    // the last seconds of the result
    class FormulaScope final : public juce::Component, private juce::Timer
    {
    public:
        explicit FormulaScope (FormulaModule& m) : module (&m) { setInterceptsMouseClicks (false, false); startTimerHz (30); }

        void paint (juce::Graphics& g) override
        {
            auto* m = dynamic_cast<FormulaModule*> (module.get());
            const auto look = LookPalette::current (juce::Colour (0xffffc46b), ThemeColours::Utility);
            const auto r = getLocalBounds().toFloat();
            look.fillBackground (g, r);
            if (m == nullptr) return;
            const auto area = r.reduced (8.0f, 7.0f).withTrimmedRight (54.0f);
            float lo = 0.0f, hi = 1.0f;
            const int range = (int) std::lround (m->getParameter ("range"));
            if (range == 1) lo = -1.0f;
            if (range == 2) { lo = hi = values[0]; for (float v : values) { lo = juce::jmin (lo, v); hi = juce::jmax (hi, v); } if (hi - lo < 0.01f) { lo -= 0.5f; hi += 0.5f; } }
            g.setColour (look.grid.withAlpha (0.10f));
            for (float line : { lo, 0.5f * (lo + hi), hi }) { const float y = juce::jmap (line, lo, hi, area.getBottom(), area.getY()); g.fillRect (area.getX(), y - 0.5f, area.getWidth(), 1.0f); }
            juce::Path p;
            for (int i = 0; i < kSize; ++i)
            {
                const float x = area.getX() + area.getWidth() * (float) i / (float) (kSize - 1);
                const float y = juce::jmap (juce::jlimit (lo, hi, values[(size_t) ((at + i) % kSize)]), lo, hi, area.getBottom(), area.getY());
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            look.strokeGlowing (g, p, 1.7f);
            g.setColour (look.text.withAlpha (0.8f));
            g.setFont (juce::Font (juce::FontOptions (12.0f, juce::Font::bold)));
            g.drawText (juce::String (values[(size_t) ((at + kSize - 1) % kSize)], 3), r.reduced (6.0f).removeFromRight (54.0f), juce::Justification::centredRight);
        }

    private:
        static constexpr int kSize = 150;
        void timerCallback() override
        {
            auto* m = dynamic_cast<FormulaModule*> (module.get());
            if (m == nullptr) return;
            const auto tick = m->shownTick.load (std::memory_order_relaxed);
            if (tick == seen) return;       // (the audio stands still)
            seen = tick;
            values[(size_t) at] = m->shownOut.load (std::memory_order_relaxed);
            at = (at + 1) % kSize;
            repaint();
        }
        juce::WeakReference<SynthModule> module;
        std::array<float, kSize> values {};
        int at { 0 };
        juce::uint32 seen { 0 };
    };

    class FormulaPanel final : public juce::Component
    {
    public:
        explicit FormulaPanel (FormulaModule& m) : weak (&m), scope (m)
        {
            const juce::Font mono (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 15.0f, juce::Font::plain));
            editor.setMultiLine (true, true);
            editor.setReturnKeyStartsNewLine (true);
            editor.setFont (mono);
            editor.setTextToShowWhenEmpty ("x + y * sin (time)", juce::Colours::white.withAlpha (0.35f));
            editor.setColour (juce::TextEditor::backgroundColourId, juce::Colours::black.withAlpha (0.45f));
            editor.setColour (juce::TextEditor::outlineColourId, juce::Colours::white.withAlpha (0.18f));
            editor.setColour (juce::TextEditor::focusedOutlineColourId, juce::Colour (0xffffc46b).withAlpha (0.7f));
            editor.setColour (juce::TextEditor::textColourId, juce::Colours::white);
            editor.setColour (juce::CaretComponent::caretColourId, juce::Colours::white);
            editor.setText (m.text, false);
            editor.moveCaretToEnd();        // (where a function chosen from the list goes)
            editor.onTextChange = [this] { if (auto* mod = module()) { mod->setFormula (editor.getText()); if (! std::exchange (keepHelp, false)) help.clear(); showState(); showShape(); } };
            m.onTextLoaded = [safe = juce::Component::SafePointer<FormulaPanel> (this)]
            {
                if (safe != nullptr)
                    if (auto* mod = safe->module())
                    {
                        if (safe->editor.getText() != mod->text) { safe->editor.setText (mod->text, false); safe->editor.moveCaretToEnd(); }
                        safe->showState();
                        safe->showShape();
                    }
            };
            addAndMakeVisible (editor);
            addAndMakeVisible (scope);

            list.setTextWhenNothingSelected ("Functions");
            list.setTooltip ("What a formula can use. Choose one and it goes into the formula at the caret, or around what is selected there.");
            int id = 1;
            juce::String group;
            const auto fill = [&] (const std::vector<formula::Entry>& entries)
            {
                for (const auto& e : entries)
                {
                    if (group != e.group) { group = e.group; list.addSectionHeading (group); }
                    list.addItem (juce::String (e.use) + "   -   " + e.help, id++);
                    all.push_back (&e);
                }
            };
            fill (formula::language());
            fill (formula::operators());
            list.onChange = [this]
            {
                const int i = list.getSelectedId() - 1;
                list.setSelectedId (0, juce::dontSendNotification);
                if (! juce::isPositiveAndBelow (i, (int) all.size())) return;
                const auto& e = *all[(size_t) i];
                // (7.6.2) into the formula, at the caret or around the selection (one step to undo)
                const auto chosen = editor.getHighlightedRegion();
                const bool none = chosen.isEmpty();
                const auto in = formula::insertion (editor.getText(), none ? editor.getCaretPosition() : chosen.getStart(),
                                                    none ? editor.getCaretPosition() : chosen.getEnd(), e);
                editor.setHighlightedRegion ({ in.from, in.to });
                editor.insertTextAtCaret (in.text);
                editor.setHighlightedRegion ({ in.selectFrom, in.selectTo });
                if (auto* mod = module()) mod->setFormula (editor.getText());
                help = juce::String (e.use) + ": " + e.help;
                keepHelp = true;        // (the editor tells of its change a moment later: the line stays until the next one)
                showState();
            };
            addAndMakeVisible (list);

            // (7.6.2) shapes to start from, and new ones
            ready.setTooltip ("Shapes to start from: they take the formula's place");
            id = 1;
            group = {};
            for (const auto& x : shapes())
            {
                if (group != x.group) { group = x.group; ready.addSectionHeading (group); }
                ready.addItem (x.name, id++);
            }
            ready.onChange = [this]
            {
                const int i = ready.getSelectedId() - 1;
                ready.setSelectedId (0, juce::dontSendNotification);
                if (juce::isPositiveAndBelow (i, (int) shapes().size())) write (shapes()[(size_t) i].text);
            };
            addAndMakeVisible (ready);
            dice.setTooltip ("A new formula, by chance");
            dice.onClick = [this] { write (rollShape (juce::Random::getSystemRandom())); };
            addAndMakeVisible (dice);

            state.setFont (juce::Font (juce::FontOptions (12.0f)));
            state.setMinimumHorizontalScale (0.7f);
            state.setInterceptsMouseClicks (false, false);
            addAndMakeVisible (state);
            showState();
            showShape();
        }
        ~FormulaPanel() override { if (auto* mod = module()) mod->onTextLoaded = nullptr; }

        void resized() override
        {
            auto r = getLocalBounds().reduced (4, 2);
            auto top = r.removeFromTop (24);
            dice.setBounds (top.removeFromRight (78));
            top.removeFromRight (6);
            list.setBounds (top.removeFromLeft ((top.getWidth() - 6) / 2));
            ready.setBounds (top.withTrimmedLeft (6));
            r.removeFromTop (2);
            state.setBounds (r.removeFromTop (18));
            r.removeFromTop (2);
            scope.setBounds (r.removeFromBottom (72));
            r.removeFromBottom (4);
            editor.setBounds (r);
        }

    private:
        FormulaModule* module() const { return dynamic_cast<FormulaModule*> (weak.get()); }

        // a whole new formula (one step to undo in the editor)
        void write (const juce::String& text)
        {
            editor.setHighlightedRegion ({ 0, editor.getTotalNumChars() });
            editor.insertTextAtCaret (text);
            help.clear();
            if (auto* mod = module()) mod->setFormula (editor.getText());
            showState();
            showShape();
        }

        // the list says which of its shapes is playing, as long as it is as it was
        void showShape()
        {
            juce::String name ("Presets");
            if (auto* mod = module())
                for (const auto& x : shapes()) if (mod->text == x.text) name = x.name;
            if (ready.getTextWhenNothingSelected() != name) { ready.setTextWhenNothingSelected (name); ready.repaint(); }
        }

        void showState()
        {
            auto* mod = module();
            if (mod == nullptr) return;
            const bool bad = mod->problem.isNotEmpty();
            juce::String t = help;
            if (t.isEmpty() && bad)
            {
                // which line, once there are several
                const auto before = mod->text.substring (0, mod->problemAt);
                const int line = 1 + before.length() - before.removeCharacters ("\n").length();
                t = (mod->text.containsChar ('\n') ? "Line " + juce::String (line) + ": " : juce::String()) + mod->problem;
            }
            state.setColour (juce::Label::textColourId, help.isNotEmpty() ? juce::Colours::white.withAlpha (0.92f) : bad ? juce::Colour (0xffff8a70) : juce::Colours::white.withAlpha (0.6f));
            state.setText (t.isEmpty() ? "Playing" : t, juce::dontSendNotification);
        }

        juce::WeakReference<SynthModule> weak;
        juce::TextEditor editor;
        juce::ComboBox list, ready;
        juce::TextButton dice { "Random" };
        juce::Label state;
        FormulaScope scope;
        juce::String help;
        bool keepHelp { false };
        std::vector<const formula::Entry*> all;
    };
}

std::unique_ptr<juce::Component> FormulaModule::createExtraContentComponent() { return std::make_unique<FormulaPanel> (*this); }

AQUANODE_REGISTER_MODULE (FormulaModule, FormulaModule::descriptor)
