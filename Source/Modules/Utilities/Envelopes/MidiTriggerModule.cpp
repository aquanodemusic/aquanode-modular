#include "MidiTriggerModule.h"

using namespace aquanode;

namespace
{
    struct BeatLength { const char* name; double beats; };
    constexpr BeatLength kBeats[] = {
        { "1/32", 0.125 }, { "1/16 T", 1.0 / 6.0 }, { "1/16", 0.25 }, { "1/8 T", 1.0 / 3.0 }, { "1/16 .", 0.375 }, { "1/8", 0.5 },
        { "1/4 T", 2.0 / 3.0 }, { "1/8 .", 0.75 }, { "1/4", 1.0 }, { "1/4 .", 1.5 }, { "1/2", 2.0 }, { "1 bar", 4.0 }, { "2 bars", 8.0 },
        { "4 bars", 16.0 }, { "8 bars", 32.0 } };
    constexpr int kDrawSteps[] = { 0, 4, 8, 16, 32 };

    const juce::Colour kLine { 0xffffb35c };
}

//==============================================================================
MidiTriggerModule::MidiTriggerModule() { setShape (0); }

const juce::StringArray& MidiTriggerModule::beatNames()
{
    static const auto names = [] { juce::StringArray n; for (const auto& b : kBeats) n.add (b.name); return n; }();
    return names;
}
double MidiTriggerModule::beatsOf (int choice) { return kBeats[juce::jlimit (0, (int) std::size (kBeats) - 1, choice)].beats; }

double MidiTriggerModule::lengthSeconds() const
{
    return param (pTime) > 0.5f ? beatsOf ((int) std::lround (param (pBeats))) * 60.0 / juce::jmax (1.0, tempoBpm)
                                : juce::jmax (0.001, param (pLength) * 0.001);
}

//==============================================================================
void MidiTriggerModule::reset()
{
    for (int v = 0; v < kMaxVoices; ++v) voiceReset (v);
    keysDown.fill (false);
    newest = nullptr;
    uiPhase.store (-1.0f, std::memory_order_relaxed);
}

void MidiTriggerModule::voiceReset (int v) { lanes[(size_t) v] = {}; }

void MidiTriggerModule::start (Lane& l)
{
    l.phase = 0.0;
    l.direction = 1;
    l.running = l.held = true;
    newest = &l;
}

void MidiTriggerModule::letGo (Lane& l)
{
    l.held = false;
    if (param (pKeyUp) > 0.5f) l.running = false;       // (Stops: to where the curve ends)
}

void MidiTriggerModule::voiceNoteOn (int v, int, bool)
{
    if (perNote()) { start (lanes[(size_t) v]); return; }
    keysDown[(size_t) v] = true;
    start (lanes[0]);
}

void MidiTriggerModule::voiceNoteOff (int v)
{
    if (perNote()) { letGo (lanes[(size_t) v]); return; }
    keysDown[(size_t) v] = false;
    if (std::none_of (keysDown.begin(), keysDown.end(), [] (bool down) { return down; })) letGo (lanes[0]);
}

void MidiTriggerModule::voiceVelocity (int v, float velocity01) { lanes[perNote() ? (size_t) v : 0].velocity = velocity01; }

// a note's own curve is heard to its end
double MidiTriggerModule::voiceTailSeconds() const
{
    return perNote() && param (pKeyUp) < 0.5f ? lengthSeconds() + 0.01 : 0.01 + param (pSmooth) * 0.003;
}

void MidiTriggerModule::blockStart()
{
    uiPhase.store (newest != nullptr && newest->running ? (float) newest->phase : -1.0f, std::memory_order_relaxed);
    if (newest != nullptr) uiLevel.store (newest->level, std::memory_order_relaxed);
    else uiLevel.store (pointAt (kPoints - 1), std::memory_order_relaxed);
}

float MidiTriggerModule::readAt (double phase) const
{
    const double pos = juce::jlimit (0.0, 1.0, phase) * (kPoints - 1);
    const int i = juce::jmin (kPoints - 2, (int) pos);
    const float a = table[(size_t) i].load (std::memory_order_relaxed), b = table[(size_t) i + 1].load (std::memory_order_relaxed);
    return a + (b - a) * (float) (pos - i);
}

void MidiTriggerModule::run (Lane& l, const StereoFrame* in, StereoFrame* out)
{
    // Trig In: up is a key down, down is a key up
    const float gate = in[0][0];
    if (gate > 0.5f && l.gate <= 0.5f) { start (l); l.velocity = 1.0f; }
    else if (gate <= 0.5f && l.gate > 0.5f) letGo (l);
    l.gate = gate;

    float now;
    if (l.running)
    {
        now = readAt (l.phase);
        l.phase += l.direction / (lengthSeconds() * sampleRate);
        const int play = (int) std::lround (param (pPlay));
        if (l.phase >= 1.0)
        {
            // round again while the key is held; let go, this pass was the last
            if (play == loop && l.held) l.phase -= std::floor (l.phase);
            else if (play == pingPong && l.held) { l.phase = juce::jmax (0.0, 2.0 - l.phase); l.direction = -1; }
            else { l.phase = 1.0; l.running = false; }
        }
        else if (l.phase < 0.0) { l.phase = juce::jmin (1.0, -l.phase); l.direction = 1; }
    }
    else now = readAt (1.0);

    // Smooth: no clicks where a new key cuts the curve short
    const float k = smoothMemo (param (pSmooth), [this] (float ms) { return ms < 0.02f ? 1.0f : 1.0f - std::exp (-3000.0f / (ms * (float) sampleRate)); });
    l.level = l.fresh ? now : l.level + k * (now - l.level);
    l.fresh = false;

    const float v = l.level * (1.0f - param (pVelocity) * 0.01f * (1.0f - l.velocity)) * param (pAmount) * 0.01f;
    out[0] = { v, v };
}

//==============================================================================
// ready-made curves, to start from
const juce::StringArray& MidiTriggerModule::shapeNames()
{
    static const juce::StringArray n { "Decay", "Pluck", "Ramp Down", "Ramp Up", "Attack, Decay", "Swell", "Hump", "Dip", "Double Hit", "Wobble",
                                       "Fading Wobble", "Speeding Wobble", "Steps Down", "Steps Up", "Trill", "Random Steps", "Random Curve" };
    return n;
}

void MidiTriggerModule::setShape (int shape)
{
    auto& r = juce::Random::getSystemRandom();
    std::array<float, 9> dice {};
    for (auto& d : dice) d = r.nextFloat();
    dice.back() = 0.0f;                                  // (the random ones end at rest too)
    constexpr float twoPi = juce::MathConstants<float>::twoPi;
    for (int i = 0; i < kPoints; ++i)
    {
        const float x = (float) i / (float) (kPoints - 1), fade = 1.0f - x;
        float y = 0.0f;
        switch (shape)
        {
            case 0:  y = (std::exp (-4.0f * x) - std::exp (-4.0f)) / (1.0f - std::exp (-4.0f)); break;
            case 1:  y = (std::exp (-14.0f * x) - std::exp (-14.0f)) / (1.0f - std::exp (-14.0f)); break;
            case 2:  y = fade; break;
            case 3:  y = x; break;
            case 4:  y = x < 0.15f ? x / 0.15f : std::pow ((1.0f - x) / 0.85f, 2.2f); break;
            case 5:  y = x < 0.75f ? std::pow (x / 0.75f, 2.5f) : (1.0f - x) / 0.25f; break;
            case 6:  y = 0.5f - 0.5f * std::cos (twoPi * x); break;
            case 7:  y = 0.5f + 0.5f * std::cos (twoPi * x); break;
            case 8:  y = x < 0.3f ? std::pow (1.0f - x / 0.3f, 2.0f) : std::pow ((1.0f - x) / 0.7f, 2.0f); break;
            case 9:  y = 0.5f - 0.5f * std::cos (twoPi * 4.0f * x); break;
            case 10: y = (0.5f - 0.5f * std::cos (twoPi * 6.0f * x)) * fade; break;
            case 11: y = (0.5f - 0.5f * std::cos (twoPi * 8.0f * x * x)); break;
            case 12: y = std::floor (fade * 8.0f) / 7.0f; break;
            case 13: y = x >= 1.0f ? 1.0f : std::floor (x * 8.0f) / 7.0f; break;
            case 14: y = (int) (x * 16.0f) % 2 == 0 && x < 1.0f ? 1.0f : 0.0f; break;
            case 15: y = dice[(size_t) juce::jmin (8, (int) (x * 8.0f))]; break;
            default:
            {
                const float p = x * 8.0f;
                const int a = juce::jmin (7, (int) p);
                const float t = p - (float) a, s = t * t * (3.0f - 2.0f * t);
                y = dice[(size_t) a] + (dice[(size_t) a + 1] - dice[(size_t) a]) * s;
            }
        }
        setPointAt (i, y);
    }
}

//==============================================================================
// the curve as numbers, 0..1000
juce::String MidiTriggerModule::saveCustomState() const
{
    juce::String s ("curve");
    for (int i = 0; i < kPoints; ++i) s << ' ' << juce::roundToInt (pointAt (i) * 1000.0f);
    return s;
}

void MidiTriggerModule::loadCustomState (const juce::String& state)
{
    const auto t = juce::StringArray::fromTokens (state, " ", {});
    if (t.size() < 3 || t[0] != "curve") return;
    const int n = t.size() - 1;
    for (int i = 0; i < kPoints; ++i)
    {
        const double pos = (double) i * (n - 1) / (kPoints - 1);
        const int a = (int) pos, b = juce::jmin (n - 1, a + 1);
        const double va = t[a + 1].getDoubleValue(), vb = t[b + 1].getDoubleValue();
        setPointAt (i, (float) ((va + (vb - va) * (pos - a)) / 1000.0));
    }
    touched = true;
}

//==============================================================================
// the picture: draw in it
class MidiTriggerView final : public juce::Component, private juce::Timer
{
public:
    explicit MidiTriggerView (MidiTriggerModule& m) : module (&m)
    {
        const auto add = [this] (juce::TextButton& b, const juce::String& tip, std::function<void()> f)
        {
            b.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff2c2a33));
            b.setColour (juce::TextButton::textColourOffId, juce::Colours::white.withAlpha (0.85f));
            b.setTooltip (tip);
            b.onClick = std::move (f);
            addAndMakeVisible (b);
        };
        add (shapes, "Ready-made curves to start from", [this] { showShapes(); });
        add (round, "Rounds the curve off; press it again for more", [this] { change ([] (std::vector<float>& c)
        {
            const auto was = c;
            const int n = (int) c.size(), reach = n / 64;
            for (int i = 0; i < n; ++i)
            {
                float sum = 0.0f;
                for (int k = -reach; k <= reach; ++k) sum += was[(size_t) juce::jlimit (0, n - 1, i + k)];
                c[(size_t) i] = sum / (float) (2 * reach + 1);
            }
        }); });
        add (flip, "Upside down", [this] { change ([] (std::vector<float>& c) { for (auto& y : c) y = 1.0f - y; }); });
        add (reverse, "Back to front", [this] { change ([] (std::vector<float>& c) { std::reverse (c.begin(), c.end()); }); });
        startTimerHz (30);
    }

    void resized() override
    {
        auto row = getLocalBounds().removeFromBottom (24).withTrimmedTop (3);
        const int w = (row.getWidth() - 12) / 4;
        for (auto* b : { &shapes, &round, &flip, &reverse }) { b->setBounds (row.removeFromLeft (w)); row.removeFromLeft (4); }
    }

    void paint (juce::Graphics& g) override
    {
        auto* m = mod();
        if (m == nullptr) return;
        const auto box = area();
        g.setColour (juce::Colour (0xff15131a));
        g.fillRoundedRectangle (box, 4.0f);

        // quarters, or the steps it is drawn in
        const int steps = stepsNow(), lines = steps > 0 ? steps : 4;
        for (int i = 1; i < lines; ++i)
        {
            g.setColour (juce::Colours::white.withAlpha (i * 4 % lines == 0 ? 0.13f : 0.06f));
            g.fillRect (box.getX() + box.getWidth() * (float) i / (float) lines, box.getY(), 1.0f, box.getHeight());
        }
        g.setColour (juce::Colours::white.withAlpha (0.10f));
        g.fillRect (box.getX(), box.getCentreY(), box.getWidth(), 1.0f);

        juce::Path line;
        const int w = juce::jmax (2, (int) box.getWidth());
        for (int x = 0; x < w; ++x)
        {
            const float y = yOf (m->pointAt (juce::roundToInt ((float) x / (float) (w - 1) * (float) (MidiTriggerModule::kPoints - 1))));
            if (x == 0) line.startNewSubPath (box.getX(), y); else line.lineTo (box.getX() + (float) x, y);
        }
        juce::Path fill (line);
        fill.lineTo (box.getX() + (float) (w - 1), box.getBottom());
        fill.lineTo (box.getX(), box.getBottom());
        fill.closeSubPath();
        g.setColour (kLine.withAlpha (0.16f));
        g.fillPath (fill);
        g.setColour (kLine);
        g.strokePath (line, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // where it is
        const float phase = m->shownPhase();
        const float x = box.getX() + box.getWidth() * (phase < 0.0f ? 1.0f : phase), y = yOf (m->shownLevel());
        if (phase >= 0.0f)
        {
            g.setColour (juce::Colours::white.withAlpha (0.35f));
            g.fillRect (x - 0.5f, box.getY(), 1.0f, box.getHeight());
        }
        g.setColour (juce::Colours::white.withAlpha (phase >= 0.0f ? 0.95f : 0.4f));
        g.fillEllipse (juce::jlimit (box.getX(), box.getRight() - 7.0f, x - 3.5f), y - 3.5f, 7.0f, 7.0f);

        g.setColour (juce::Colours::white.withAlpha (0.5f));
        g.setFont (juce::Font (juce::FontOptions (10.0f)));
        const double s = m->lengthSeconds();
        g.drawText (s < 1.0 ? juce::String (juce::roundToInt (s * 1000.0)) + " ms" : juce::String (s, 2) + " s",
                    box.reduced (6.0f, 4.0f), juce::Justification::topRight);
        if (! m->touched) g.drawText ("draw here, then press a key", box.reduced (6.0f, 4.0f), juce::Justification::topLeft);

        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.drawRoundedRectangle (box.reduced (0.5f), 4.0f, 1.0f);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        drawing = ! e.mods.isPopupMenu() && area().expanded (0.0f, 2.0f).contains (e.position);
        if (! drawing) return;
        if (auto* m = mod()) m->touched = true;
        last = at (e.position);
        draw (last, last);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! drawing) return;
        const auto now = at (e.position);
        draw (last, now);
        last = now;
    }
    void mouseUp (const juce::MouseEvent&) override { drawing = false; }
    void mouseMove (const juce::MouseEvent& e) override { setMouseCursor (area().contains (e.position) ? juce::MouseCursor::CrosshairCursor : juce::MouseCursor::NormalCursor); }

private:
    MidiTriggerModule* mod() const { return dynamic_cast<MidiTriggerModule*> (module.get()); }
    juce::Rectangle<float> area() const { return getLocalBounds().toFloat().withTrimmedBottom (26.0f); }
    float yOf (float v) const { const auto b = area().reduced (0.0f, 5.0f); return b.getBottom() - v * b.getHeight(); }
    int stepsNow() const { auto* m = mod(); return m != nullptr ? kDrawSteps[juce::jlimit (0, 4, (int) std::lround (m->getParameterBase (MidiTriggerModule::pDraw)))] : 0; }

    // a place in the picture: x in points, y 0..1
    juce::Point<float> at (juce::Point<float> p) const
    {
        const auto b = area().reduced (0.0f, 5.0f);
        return { juce::jlimit (0.0f, 1.0f, (p.x - b.getX()) / juce::jmax (1.0f, b.getWidth())) * (float) (MidiTriggerModule::kPoints - 1),
                 juce::jlimit (0.0f, 1.0f, (b.getBottom() - p.y) / juce::jmax (1.0f, b.getHeight())) };
    }

    // everything between the last place and this one
    void draw (juce::Point<float> a, juce::Point<float> b)
    {
        auto* m = mod();
        if (m == nullptr) return;
        static constexpr int n = MidiTriggerModule::kPoints;
        const float newest = b.y;
        if (a.x > b.x) std::swap (a, b);
        const auto level = [&] (float x) { return b.x - a.x < 0.5f ? newest : a.y + (b.y - a.y) * juce::jlimit (0.0f, 1.0f, (x - a.x) / (b.x - a.x)); };
        if (const int steps = stepsNow(); steps > 0)
        {
            const auto stepOf = [steps] (float x) { return juce::jlimit (0, steps - 1, (int) (x * (float) steps / (float) n)); };
            for (int s = stepOf (a.x); s <= stepOf (b.x); ++s)
            {
                const float y = level (((float) s + 0.5f) * (float) n / (float) steps);
                for (int i = s * n / steps; i < (s + 1) * n / steps; ++i) m->setPointAt (i, y);
            }
        }
        else
        {
            if (b.x - a.x < 0.5f) m->setPointAt (juce::roundToInt (b.x), newest);
            for (int i = (int) std::ceil (a.x); i <= (int) std::floor (b.x); ++i) m->setPointAt (i, level ((float) i));
        }
        repaint();
    }

    void change (const std::function<void (std::vector<float>&)>& how)
    {
        auto* m = mod();
        if (m == nullptr) return;
        std::vector<float> c ((size_t) MidiTriggerModule::kPoints);
        for (size_t i = 0; i < c.size(); ++i) c[i] = m->pointAt ((int) i);
        how (c);
        m->touched = true;
        for (size_t i = 0; i < c.size(); ++i) m->setPointAt ((int) i, c[i]);
        repaint();
    }

    void showShapes()
    {
        juce::PopupMenu menu;
        for (int i = 0; i < MidiTriggerModule::shapeNames().size(); ++i) menu.addItem (i + 1, MidiTriggerModule::shapeNames()[i]);
        juce::Component::SafePointer<MidiTriggerView> safe (this);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&shapes), [safe] (int r)
        {
            if (safe == nullptr || r <= 0) return;
            if (auto* m = safe->mod()) { m->setShape (r - 1); m->touched = true; }
            safe->repaint();
        });
    }

    void timerCallback() override
    {
        auto* m = mod();
        if (m == nullptr || ! isShowing()) return;
        juce::uint64 h = 1469598103934665603ull;
        const auto mix = [&h] (float v) { juce::uint32 b; std::memcpy (&b, &v, sizeof b); h = (h ^ b) * 1099511628211ull; };
        for (int i = 0; i < MidiTriggerModule::kPoints; ++i) mix (m->pointAt (i));
        mix (m->shownPhase()); mix (m->shownLevel()); mix ((float) m->lengthSeconds()); mix ((float) stepsNow());
        if (h == seen) return;
        seen = h;
        repaint();
    }

    juce::WeakReference<SynthModule> module;
    juce::TextButton shapes { "Shapes" }, round { "Smooth It" }, flip { "Flip" }, reverse { "Reverse" };
    juce::Point<float> last;
    bool drawing { false };
    juce::uint64 seen { 0 };
};

std::unique_ptr<juce::Component> MidiTriggerModule::createExtraContentComponent() { return std::make_unique<MidiTriggerView> (*this); }

//==============================================================================
static ModuleDescriptor midiTriggerDescriptor()
{
    ModuleDescriptor d;
    d.typeId = "util.miditrigger";
    d.displayName = "Midi Trigger";
    d.description =
        "A modulation curve you draw, started by every key you press. Draw it with the mouse or a finger (Draw: freely or in "
        "steps), or pick one from Shapes. It plays once over its Length, in ms or in beats, then rests where it ends; Loop and "
        "Ping-Pong go round while the key is held. Key Up: the curve plays on to its end, or stops. Curves: one for all keys, "
        "which the newest key starts again, or one per note like an envelope. Trig In starts it without a key. "
        "Patch Curve Out into any knob; the cable's Bipolar switch centres it.";
    d.section = ModuleSection::Utility;
    d.sidebarOrder = 2;
    d.listedAfter = "util.curveenv";
    d.searchKeywords = "midi trigger curve envelope draw one shot key press modulation note mseg";
    d.sockets = { modIn ("trigIn", "Trig In"), midiIn ("midiIn", "MIDI In"), unipolarOut ("curveOut", "Curve Out") };
    d.params = {
        makeCombo ("time", "Time", { "ms", "Beats" }, 0, 0, 2).noMod(),
        makeRotary ("length", "Length", 5.0f, 30000.0f, 500.0f, 0, "ms", true).visibleWhen ("time", 0.0f),
        makeSteppedList ("beats", "Length", MidiTriggerModule::beatNames(), 8, 0).visibleWhen ("time", 1.0f),
        makeCombo ("play", "Play", { "Once", "Loop", "Ping-Pong" }, 0, 0, 2),
        makeCombo ("keyUp", "Key Up", { "Plays On", "Stops" }, 0, 1, 2),
        makeCombo ("curves", "Curves", { "One for All", "One per Note" }, 0, 1, 2).routing(),
        makeRotary ("amount", "Amount", -100.0f, 100.0f, 100.0f, 1, "%", false, 1.0f),
        makeRotary ("velocity", "Velocity", 0.0f, 100.0f, 0.0f, 1, "%", false, 1.0f),
        makeRotary ("smooth", "Smooth", 0.0f, 500.0f, 3.0f, 0, "ms"),
        makeCombo ("draw", "Draw", { "Freely", "4 Steps", "8 Steps", "16 Steps", "32 Steps" }, 0, 2, 2).noMod()
    };
    return d;
}

AQUANODE_REGISTER_MODULE (MidiTriggerModule, midiTriggerDescriptor)
