//==============================================================================
// Formula Control (7.6.1) - a line of maths as a control signal: four inputs x,
// y, z and w (each with its knob added), the song's time, the note played, and
// some eighty functions from sin to rand (Modules/Shared/Formula.h). The
// formula is typed on the card and saved in the patch; the Functions list shows
// what there is. A formula that cannot be read leaves the last good one playing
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
        d.description = "Type a formula of x, y, z and w and use the result as a control signal. The Functions list shows everything it understands.";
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
    int extraContentHeight() const override { return 208; }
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
            editor.onTextChange = [this] { if (auto* mod = module()) { mod->setFormula (editor.getText()); help.clear(); showState(); } };
            m.onTextLoaded = [safe = juce::Component::SafePointer<FormulaPanel> (this)]
            {
                if (safe != nullptr)
                    if (auto* mod = safe->module())
                    {
                        if (safe->editor.getText() != mod->text) safe->editor.setText (mod->text, false);
                        safe->showState();
                    }
            };
            addAndMakeVisible (editor);
            addAndMakeVisible (scope);

            list.setTextWhenNothingSelected ("Functions");
            list.setTooltip ("What a formula can use. Choose one to read what it does.");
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
                if (juce::isPositiveAndBelow (i, (int) all.size())) { help = juce::String (all[(size_t) i]->use) + ": " + all[(size_t) i]->help; showState(); }
                list.setSelectedId (0, juce::dontSendNotification);
            };
            addAndMakeVisible (list);
            state.setFont (juce::Font (juce::FontOptions (12.0f)));
            state.setMinimumHorizontalScale (0.7f);
            state.setInterceptsMouseClicks (false, false);
            addAndMakeVisible (state);
            showState();
        }
        ~FormulaPanel() override { if (auto* mod = module()) mod->onTextLoaded = nullptr; }

        void resized() override
        {
            auto r = getLocalBounds().reduced (4, 2);
            auto top = r.removeFromTop (24);
            list.setBounds (top.removeFromLeft (116));
            state.setBounds (top.withTrimmedLeft (6));
            r.removeFromTop (4);
            scope.setBounds (r.removeFromBottom (72));
            r.removeFromBottom (4);
            editor.setBounds (r);
        }

    private:
        FormulaModule* module() const { return dynamic_cast<FormulaModule*> (weak.get()); }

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
        juce::ComboBox list;
        juce::Label state;
        FormulaScope scope;
        juce::String help;
        std::vector<const formula::Entry*> all;
    };
}

std::unique_ptr<juce::Component> FormulaModule::createExtraContentComponent() { return std::make_unique<FormulaPanel> (*this); }

AQUANODE_REGISTER_MODULE (FormulaModule, FormulaModule::descriptor)
