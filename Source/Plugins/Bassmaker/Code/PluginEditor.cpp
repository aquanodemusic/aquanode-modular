// Aquanode Modular - Bassmaker: its panel
#include "PluginEditor.h"

namespace bmui
{
    using namespace bassmaker;

    juce::Font font (float height, bool bold, float spacing)
    {
        return juce::Font (juce::FontOptions {}.withHeight (height).withStyle (bold ? "Bold" : "Regular")).withExtraKerningFactor (spacing);
    }

    static juce::RangedAudioParameter& parameterOf (BassmakerProcessor& p, int param) { return *p.apvts.getParameter (info (param).id); }

    //==========================================================================
    Look::Look()
    {
        setColour (juce::PopupMenu::backgroundColourId, plate);
        setColour (juce::PopupMenu::textColourId, cream);
        setColour (juce::PopupMenu::headerTextColourId, brass);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, red);
        setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
        setColour (juce::TooltipWindow::backgroundColourId, well);
        setColour (juce::TooltipWindow::textColourId, cream);
        setColour (juce::TooltipWindow::outlineColourId, edge);
    }

    void Look::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float from, float to, juce::Slider& s)
    {
        const auto area = juce::Rectangle<int> (x, y, w, h).toFloat();
        const bool big = (bool) s.getProperties()["big"], bipolar = s.getMinimum() < 0.0;
        const float size = juce::jmin (area.getWidth(), area.getHeight()), r = size * 0.5f - (big ? 11.0f : 3.0f), track = big ? 7.0f : 4.5f;
        const auto c = area.getCentre();
        const float angle = from + pos * (to - from), zero = bipolar ? (from + to) * 0.5f : from;

        if (big)
            for (int i = 0; i <= 10; ++i)
            {
                const float a = from + (float) i * 0.1f * (to - from);
                g.setColour (i % 5 == 0 ? cream : dim.withAlpha (0.7f));
                g.drawLine ({ c.getPointOnCircumference (r + 5.0f, a), c.getPointOnCircumference (r + (i % 5 == 0 ? 11.0f : 9.0f), a) }, i % 5 == 0 ? 2.0f : 1.4f);
            }

        juce::Path ring, value;
        ring.addCentredArc (c.x, c.y, r - track * 0.5f, r - track * 0.5f, 0.0f, from, to, true);
        g.setColour (well);
        g.strokePath (ring, juce::PathStrokeType (track, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        if (std::abs (angle - zero) > 0.01f)
        {
            value.addCentredArc (c.x, c.y, r - track * 0.5f, r - track * 0.5f, 0.0f, juce::jmin (zero, angle), juce::jmax (zero, angle), true);
            g.setColour (s.isEnabled() ? red : edge);
            g.strokePath (value, juce::PathStrokeType (track, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        const float cap = r - track - (big ? 5.0f : 3.0f);
        const bool held = s.isMouseButtonDown();
        g.setColour (held ? edge.brighter (0.15f) : edge);
        g.fillEllipse (juce::Rectangle<float> (cap * 2.0f, cap * 2.0f).withCentre (c));
        g.setColour (cream.withAlpha (0.16f));
        g.drawEllipse (juce::Rectangle<float> (cap * 2.0f - 1.0f, cap * 2.0f - 1.0f).withCentre (c), 1.0f);
        g.setColour (s.isEnabled() ? cream : dim);
        g.drawLine ({ c.getPointOnCircumference (cap * 0.35f, angle), c.getPointOnCircumference (cap - 2.0f, angle) }, big ? 4.0f : 2.8f);
    }

    void Look::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
    {
        g.setColour (down ? red : over ? edge.brighter (0.15f) : edge);
        g.fillRoundedRectangle (b.getLocalBounds().toFloat(), 6.0f);
    }

    void Look::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
    {
        g.setColour (cream);
        g.setFont (font (16.0f, true));
        g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred);
    }

    //==========================================================================
    Knob::Knob (BassmakerProcessor& p, int prm, float d, bool big)
        : slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox), proc (p), param (prm), diameter (d),
          attachment (parameterOf (p, prm), slider)
    {
        slider.getProperties().set ("big", big);
        slider.setDoubleClickReturnValue (true, info (param).def);
        slider.setMouseDragSensitivity (big ? 320 : 220);
        slider.setTitle (info (param).name);
        slider.setTooltip (info (param).name);
        slider.onValueChange = [this] { repaint(); };
        watch.k = this;
        slider.addMouseListener (&watch, false);
        addAndMakeVisible (slider);
    }

    void Knob::look() { const bool now = slider.isMouseOverOrDragging(); if (now != showing) { showing = now; repaint(); } }

    void Knob::resized()
    {
        slider.setBounds (juce::Rectangle<float> (diameter, diameter).withCentre ({ (float) getWidth() * 0.5f, diameter * 0.5f }).toNearestInt());
    }

    void Knob::paint (juce::Graphics& g)
    {
        const bool value = slider.isMouseOverOrDragging();
        auto r = getLocalBounds().withTop (juce::roundToInt (diameter) + 1).withHeight (16);
        g.setColour (value ? brass : isEnabled() ? cream : dim);
        g.setFont (value ? font (14.0f, true) : font (12.0f, true, 0.04f));
        g.drawFittedText (value ? BassmakerProcessor::display (param, (float) slider.getValue()) : juce::String (info (param).label), r.expanded (4, 0), juce::Justification::centred, 1, 0.75f);
        juce::ignoreUnused (proc);
    }

    //==========================================================================
    Switch::Switch (juce::RangedAudioParameter& p, juce::StringArray l, juce::String cap, Icons ic, juce::Colour on)
        : parameter (p), labels (std::move (l)), caption (std::move (cap)), icons (ic), lit (on),
          attachment (parameter, [this] (float v) { now = juce::roundToInt (v); repaint(); })
    {
        setTitle (parameter.getName (60));
        setTooltip (parameter.getName (60));
        attachment.sendInitialUpdate();
    }

    juce::Rectangle<float> Switch::body() const
    {
        return getLocalBounds().toFloat().withTrimmedTop (caption.isEmpty() ? 0.0f : 17.0f);
    }

    void Switch::mouseDown (const juce::MouseEvent& e)
    {
        const auto b = body();
        const int n = labels.size();
        int to = juce::jlimit (0, n - 1, (int) ((e.position.x - b.getX()) / (b.getWidth() / (float) n)));
        if (n == 1) to = 1 - now;           // a single key: on and off
        attachment.setValueAsCompleteGesture ((float) to);
        if (onPick) onPick (to);
    }

    void Switch::paint (juce::Graphics& g)
    {
        if (caption.isNotEmpty())
        {
            g.setColour (dim);
            g.setFont (font (12.0f, true, 0.04f));
            g.drawText (caption, getLocalBounds().removeFromTop (14), juce::Justification::centredLeft);
        }
        const auto b = body();
        const int n = labels.size();
        g.setColour (well);
        g.fillRoundedRectangle (b, 6.0f);
        const float w = b.getWidth() / (float) n;
        for (int i = 0; i < n; ++i)
        {
            const auto cell = b.withX (b.getX() + w * (float) i).withWidth (w).reduced (2.0f);
            const bool on = n == 1 ? now > 0 : i == now;
            if (on)
            {
                g.setColour (lit);
                g.fillRoundedRectangle (cell, 4.5f);
            }
            const auto ink = on ? well : dim;
            g.setColour (ink);
            if (icons == Icons::none)
            {
                g.setFont (font (juce::jmin (n == 3 && b.getWidth() < 140.0f ? 13.0f : 15.0f, b.getHeight() * 0.55f), true));
                g.drawFittedText (labels[i], cell.toNearestInt(), juce::Justification::centred, 1, 0.8f);
                continue;
            }
            const auto d = cell.withSizeKeepingCentre (juce::jmin (26.0f, cell.getWidth() - 8.0f), juce::jmin (13.0f, cell.getHeight() - 8.0f));
            const auto at = [&d] (float x, float y) { return juce::Point<float> (d.getX() + x * d.getWidth(), d.getBottom() - y * d.getHeight()); };
            juce::Path p;
            const int kind = icons == Icons::waves ? i : 2 + i;
            const std::vector<juce::Point<float>> points =
                kind == 0 ? std::vector<juce::Point<float>> { at (0, 0), at (0, 1), at (0.5f, 0), at (0.5f, 1), at (1, 0) }
              : kind == 1 ? std::vector<juce::Point<float>> { at (0, 0), at (0, 1), at (0.45f, 1), at (0.45f, 0), at (0.9f, 0), at (0.9f, 1), at (1, 1) }
              : kind == 2 ? std::vector<juce::Point<float>> { at (0, 0.3f), at (0.25f, 0.3f), at (0.25f, 0.95f), at (0.5f, 0.95f), at (0.5f, 0.05f), at (0.75f, 0.05f), at (0.75f, 0.65f), at (1, 0.65f) }
              : kind == 3 ? std::vector<juce::Point<float>> { at (0, 0), at (0.33f, 1), at (0.67f, 0), at (1, 1) }
                          : std::vector<juce::Point<float>> { at (0, 0), at (0, 1), at (0.5f, 0), at (0.5f, 1), at (1, 0) };
            p.startNewSubPath (points.front());
            for (size_t k = 1; k < points.size(); ++k) p.lineTo (points[k]);
            g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::mitered));
        }
    }

    //==========================================================================
    Pick::Pick (BassmakerProcessor& p, int param, juce::String cap)
        : parameter (parameterOf (p, param)), caption (std::move (cap)), attachment (parameter, [this] (float) { repaint(); })
    {
        setTitle (info (param).name);
    }

    void Pick::paint (juce::Graphics& g)
    {
        auto b = getLocalBounds();
        g.setColour (dim);
        g.setFont (font (12.0f, true, 0.04f));
        g.drawText (caption, b.removeFromTop (14), juce::Justification::centredLeft);
        b.removeFromTop (3);
        g.setColour (well);
        g.fillRoundedRectangle (b.toFloat(), 6.0f);
        g.setColour (cream);
        g.setFont (font (15.0f, true));
        g.drawText (parameter.getCurrentValueAsText(), b.reduced (10, 0), juce::Justification::centredLeft);
        juce::Path arrow;
        const auto c = b.toFloat().removeFromRight (22.0f).getCentre();
        arrow.addTriangle (c.x - 5.0f, c.y - 2.5f, c.x + 5.0f, c.y - 2.5f, c.x, c.y + 4.0f);
        g.setColour (dim);
        g.fillPath (arrow);
    }

    void Pick::mouseDown (const juce::MouseEvent&)
    {
        auto* choice = dynamic_cast<juce::AudioParameterChoice*> (&parameter);
        if (choice == nullptr) return;
        juce::PopupMenu m;
        m.setLookAndFeel (&getLookAndFeel());
        for (int i = 0; i < choice->choices.size(); ++i)
            m.addItem (i + 1, choice->choices[i], true, i == choice->getIndex());
        juce::Component::SafePointer<Pick> self (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [self] (int r) { if (self != nullptr && r > 0) self->attachment.setValueAsCompleteGesture ((float) (r - 1)); });
    }

    //==========================================================================
    void Response::refresh()
    {
        const auto v = proc.values();
        if (v[pCutoff] == shown[pCutoff] && v[pResonance] == shown[pResonance] && v[pSlope] == shown[pSlope]) return;
        shown = v;
        repaint();
    }

    void Response::paint (juce::Graphics& g)
    {
        const auto b = getLocalBounds().toFloat();
        g.setColour (well);
        g.fillRoundedRectangle (b, 6.0f);
        const auto xOf = [&b] (double f) { return b.getX() + b.getWidth() * (float) (std::log (f / 25.0) / std::log (20000.0 / 25.0)); };
        const auto yOf = [&b] (double db) { return juce::jlimit (b.getY() + 2.0f, b.getBottom() - 2.0f, b.getY() + b.getHeight() * (float) ((24.0 - db) / 72.0)); };
        g.setFont (font (11.0f));
        for (const auto& [f, name] : { std::pair<double, const char*> { 100.0, "100" }, { 1000.0, "1k" }, { 10000.0, "10k" } })
        {
            g.setColour (edge.withAlpha (0.6f));
            g.drawVerticalLine (juce::roundToInt (xOf (f)), b.getY() + 4.0f, b.getBottom() - 4.0f);
            g.setColour (dim.withAlpha (0.8f));
            g.drawText (name, juce::Rectangle<float> (xOf (f) + 3.0f, b.getBottom() - 15.0f, 30.0f, 12.0f), juce::Justification::centredLeft);
        }
        const float res = shown[pResonance], x = shown[pCutoff];
        const bool steep = shown[pSlope] > 0.5f;
        const double fc = steep ? curve::cutoff24 (x) : curve::cutoff12 (x, res);
        const double d1 = juce::jmax (0.03, steep ? (double) curve::damping24 (res) + curve::dampingPerHertz * juce::jmin (fc, 9000.0) : (double) curve::damping12 (res, (float) fc)), d2 = curve::secondDamping (res);
        const auto stage = [] (double f, double c, double d) { const double r = f / c; return -10.0 * std::log10 ((1.0 - r * r) * (1.0 - r * r) + d * d * r * r); };
        juce::Path line;
        bool started = false;
        for (float px = b.getX() + 1.0f; px <= b.getRight() - 1.0f; px += 1.0f)
        {
            const double f = 25.0 * std::pow (20000.0 / 25.0, (px - b.getX()) / b.getWidth());
            const float y = yOf (stage (f, fc, d1) + (steep ? stage (f, fc * curve::secondRatio, d2) : 0.0));
            if (started) line.lineTo (px, y); else line.startNewSubPath (px, y);
            started = true;
        }
        auto fill = line;
        fill.lineTo (b.getRight() - 1.0f, b.getBottom() - 1.0f);
        fill.lineTo (b.getX() + 1.0f, b.getBottom() - 1.0f);
        fill.closeSubPath();
        g.setColour (red.withAlpha (0.22f));
        g.fillPath (fill);
        g.setColour (red);
        g.strokePath (line, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved));
        if (steep && curve::damping24 (res) < 0.0f)
        {
            g.setColour (brass);
            g.setFont (font (12.0f, true));
            g.drawText ("sings by itself", b.reduced (8.0f, 5.0f), juce::Justification::topLeft);
        }
    }

    //==========================================================================
    void Lines::refresh()
    {
        const auto v = proc.values();
        bool same = true;
        for (int i = 0; i < 4; ++i) same = same && v[(size_t) (first + i)] == shown[(size_t) (first + i)];
        if (same) return;
        shown = v;
        repaint();
    }

    void Lines::paint (juce::Graphics& g)
    {
        const auto b = getLocalBounds().toFloat();
        g.setColour (well);
        g.fillRoundedRectangle (b, 6.0f);
        const float a = shown[(size_t) first], d = shown[(size_t) (first + 1)], r = shown[(size_t) (first + 3)];
        const float s = first == pAttack1 ? curve::sustain1 (shown[(size_t) (first + 2)]) : shown[(size_t) (first + 2)];
        const auto in = b.reduced (10.0f, 8.0f);
        const float w = in.getWidth(), y1 = in.getY(), y0 = in.getBottom(), ys = y0 + (y1 - y0) * s;
        // (each stage's place is its knob's, so that a millisecond and ten seconds both have room)
        const float xa = in.getX() + w * 0.27f * a, xd = xa + w * 0.30f * d * (1.0f - s), xs = juce::jmax (xd, in.getX() + w * 0.70f), xr = xs + w * 0.30f * r * s;
        juce::Path p;
        p.startNewSubPath (in.getX(), y0); p.lineTo (xa, y1); p.lineTo (xd, ys); p.lineTo (xs, ys); p.lineTo (xr, y0);
        auto f = p; f.closeSubPath();
        g.setColour (red.withAlpha (0.2f)); g.fillPath (f);
        g.setColour (red); g.strokePath (p, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void Lamp::paint (juce::Graphics& g)
    {
        const auto b = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (well); g.fillEllipse (b);
        g.setColour (red.withAlpha (juce::jlimit (0.0f, 1.0f, 0.5f + 0.5f * level))); g.fillEllipse (b.reduced (2.0f));
    }

    void NameBox::paint (juce::Graphics& g)
    {
        const auto b = getLocalBounds();
        g.setColour (well);
        g.fillRoundedRectangle (b.toFloat(), 6.0f);
        g.setColour (cream);
        g.setFont (font (20.0f, true));
        g.drawFittedText (name + (edited ? " *" : ""), b.reduced (14, 0), juce::Justification::centredLeft, 1, 0.8f);
        const auto c = b.toFloat().removeFromRight (34.0f).getCentre();
        juce::Path arrow;
        arrow.addTriangle (c.x - 6.0f, c.y - 3.0f, c.x + 6.0f, c.y - 3.0f, c.x, c.y + 5.0f);
        g.setColour (dim);
        g.fillPath (arrow);
    }
}

using namespace bmui;
using namespace bassmaker;

//==============================================================================
namespace
{
    struct Section { int x, y, w, h; const char* title; };
    constexpr int row1 = 84, row2 = 344, high1 = 246, high2 = 242;
    constexpr Section sections[] = { { 14, row1, 232, high1, "Oscillator 1" }, { 256, row1, 372, high1, "Oscillator 2" }, { 638, row1, 108, high1, "Mix" },
                                     { 756, row1, 430, high1, "Filter" }, { 14, row2, 232, high2, "LFO" }, { 256, row2, 300, high2, "Envelope 1: loudness" },
                                     { 566, row2, 300, high2, "Envelope 2: filter, pitch, width" }, { 876, row2, 310, high2, "Playing" } };

    void bassmakerWarn (const juce::String& text)
    {
        juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::WarningIcon).withTitle ("Bassmaker").withMessage (text).withButton ("OK", 1), nullptr);
    }
    juce::String bassmakerName (const juce::URL& url)
    {
        return juce::URL::removeEscapeChars (url.toString (false)).fromLastOccurrenceOf ("/", false, false).fromLastOccurrenceOf (":", false, false).upToLastOccurrenceOf (".", false, false);
    }
    juce::File bassmakerFolder (const juce::File& last)
    {
        return last.existsAsFile() ? last.getParentDirectory() : juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
    }
}

void BassmakerEditor::Panel::paint (juce::Graphics& g)
{
    g.fillAll (ground);
    for (const auto& s : sections)
    {
        const auto r = juce::Rectangle<int> (s.x, s.y, s.w, s.h).toFloat();
        g.setColour (plate);
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (edge.withAlpha (0.8f));
        g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);
        g.setColour (brass);
        g.setFont (font (15.0f, true));
        g.drawText (s.title, r.withHeight (30.0f).reduced (12.0f, 0.0f), juce::Justification::centredLeft);
    }
    // the maker's mark: one turn of a pulse
    juce::Path mark;
    mark.startNewSubPath (18.0f, 54.0f); mark.lineTo (18.0f, 30.0f); mark.lineTo (32.0f, 30.0f); mark.lineTo (32.0f, 54.0f); mark.lineTo (46.0f, 54.0f); mark.lineTo (46.0f, 30.0f);
    g.setColour (red);
    g.strokePath (mark, juce::PathStrokeType (5.0f, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));
    g.setColour (cream);
    g.setFont (font (31.0f, true, -0.01f));
    g.drawText ("Bassmaker", 58, 20, 200, 44, juce::Justification::centredLeft);
}

bmui::Knob& BassmakerEditor::knob (int param, int x, int y, int w, int h, float diameter, bool big)
{
    auto k = std::make_unique<Knob> (proc, param, diameter, big);
    auto& ref = *k;
    ref.setBounds (x, y, w, h);
    panel.addAndMakeVisible (ref);
    parts.push_back (std::move (k));
    return ref;
}

bmui::Switch& BassmakerEditor::toggle (int param, juce::StringArray labels, juce::String caption, int x, int y, int w, int h, Switch::Icons icons, juce::Colour lit)
{
    auto s = std::make_unique<Switch> (*proc.apvts.getParameter (info (param).id), std::move (labels), std::move (caption), icons, lit);
    auto& ref = *s;
    ref.setBounds (x, y, w, h);
    panel.addAndMakeVisible (ref);
    parts.push_back (std::move (s));
    return ref;
}

BassmakerEditor::BassmakerEditor (BassmakerProcessor& p)
    : AudioProcessorEditor (p), proc (p), response (p), lines1 (p, pAttack1), lines2 (p, pAttack2), arp (p)
{
    const float scale = proc.uiScale;       // (before resized() has a say)
    setLookAndFeel (&look);
    tips.setLookAndFeel (&look);
    addAndMakeVisible (panel);
    panel.setSize (W, H);

    //=== the top line =========================================================
    previous.setBounds (268, 20, 38, 44); nameBox.setBounds (312, 20, 270, 44); next.setBounds (588, 20, 38, 44);
    rollButton.setBounds (638, 20, 62, 44); loadButton.setBounds (706, 20, 62, 44); saveButton.setBounds (774, 20, 62, 44);
    for (auto* c : std::initializer_list<juce::Component*> { &previous, &next, &rollButton, &loadButton, &saveButton, &nameBox }) panel.addAndMakeVisible (c);
    previous.onClick = [this] { step (-1); };
    next.onClick = [this] { step (1); };
    nameBox.onOpen = [this] { openList(); };
    rollButton.onClick = [this] { openRoll(); };
    loadButton.onClick = [this] { load(); };
    saveButton.onClick = [this] { save(); };
    rollButton.setTooltip ("Makes a new sound out of its own ones");
    toggle (pPoly, { "Mono", "Poly" }, {}, 862, 20, 150, 44, Switch::Icons::none, brass);
    voices = &knob (pVoices, 1024, 12, 76, 64, 44.0f);
    knob (pVolume, 1110, 12, 76, 64, 44.0f);

    //=== oscillator 1 =========================================================
    const auto waves = Switch::Icons::waves;
    toggle (pOsc1Wave, { "Saw", "Pulse" }, "WAVE", 26, row1 + 34, 88, 47, waves);
    toggle (pOsc1PwSource, { "Hand", "Env 2", "LFO" }, "PWM BY", 120, row1 + 34, 118, 47);
    knob (pOsc1Pw, 22, row1 + 122, 72, 96, 68.0f);
    knob (pOsc1Env, 94, row1 + 122, 72, 96, 68.0f);
    knob (pOsc1Lfo, 166, row1 + 122, 72, 96, 68.0f);

    //=== oscillator 2 =========================================================
    toggle (pOsc2Wave, { "Saw", "Pulse" }, "WAVE", 268, row1 + 34, 88, 47, waves);
    toggle (pOsc2Range, { "16'", "8'", "4'", "2'" }, "RANGE", 364, row1 + 34, 132, 47);
    toggle (pOsc2PwSource, { "Hand", "Env 2", "LFO" }, "PWM BY", 502, row1 + 34, 118, 47);
    int x = 262;
    for (int prm : { pOsc2Semi, pOsc2Detune, pOsc2Pw, pOsc2Env, pOsc2Lfo }) { knob (prm, x, row1 + 122, 72, 96, 68.0f); x += 72; }

    //=== mix ==================================================================
    knob (pMix, 648, row1 + 40, 88, 100, 74.0f);
    toggle (pSync, { "On" }, "2 SYNCS TO 1", 650, row1 + 166, 84, 47);

    //=== filter ===============================================================
    knob (pCutoff, 762, row1 + 42, 166, 178, 154.0f, true);
    response.setBounds (934, row1 + 38, 240, 82);
    panel.addAndMakeVisible (response);
    x = 932;
    for (int prm : { pResonance, pFilterEnv, pFilterLfo }) { knob (prm, x, row1 + 138, 82, 90, 66.0f); x += 82; }
    toggle (pSlope, { "12 dB", "24 dB" }, {}, 1054, row1 + 6, 120, 26);

    //=== LFO ==================================================================
    toggle (pLfoShape, { "Random", "Triangle", "Saw" }, "SHAPE", 26, row2 + 34, 116, 47, Switch::Icons::shapes);
    {
        auto c = std::make_unique<Pick> (proc, pLfoSync, "CLOCK");
        c->setBounds (150, row2 + 34, 84, 47);
        clock = c.get();
        panel.addAndMakeVisible (*c);
        parts.push_back (std::move (c));
    }
    speed = &knob (pLfoSpeed, 38, row2 + 112, 84, 100, 72.0f);
    knob (pLfoDelay, 138, row2 + 112, 84, 100, 72.0f);
    lfoLamp.setBounds (218, row2 + 9, 14, 14);
    panel.addAndMakeVisible (lfoLamp);

    //=== envelopes ============================================================
    for (int e = 0; e < 2; ++e)
    {
        const int left = e == 0 ? 256 : 566;
        auto& l = e == 0 ? lines1 : lines2;
        l.setBounds (left + 12, row2 + 34, 276, 84);
        panel.addAndMakeVisible (l);
        x = left + 5;
        for (int k = 0; k < 5; ++k) { knob ((e == 0 ? pAttack1 : pAttack2) + k, x, row2 + 138, 58, 80, 52.0f); x += 58; }
    }

    //=== playing ==============================================================
    toggle (pTrigger, { "Autoglide", "Single", "Multi" }, "TRIGGER", 888, row2 + 34, 286, 47);
    x = 888;
    for (int prm : { pPortamento, pBendRange, pTune }) { knob (prm, x, row2 + 92, 95, 68, 50.0f); x += 95; }
    x = 884;
    for (int prm : { pWheelPitch, pWheelFilter, pPressPitch, pPressFilter }) { knob (prm, x, row2 + 168, 73, 66, 48.0f); x += 74; }

    //=== the arpeggiator ======================================================
    arp.setBounds (14, 596, 1172, 226);
    panel.addAndMakeVisible (arp);

    setResizable (true, true);
    setResizeLimits (W / 2, H / 2, W * 2, H * 2);
    getConstrainer()->setFixedAspectRatio ((double) W / H);
    setSize (juce::roundToInt ((float) W * scale), juce::roundToInt ((float) H * scale));
    timerCallback();
    startTimerHz (30);
}

BassmakerEditor::~BassmakerEditor()
{
    stopTimer();
    tips.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void BassmakerEditor::paint (juce::Graphics& g) { g.fillAll (ground); }

void BassmakerEditor::resized()
{
    const float s = juce::jmin ((float) getWidth() / (float) W, (float) getHeight() / (float) H);
    panel.setTransform (juce::AffineTransform::scale (s));
    proc.uiScale = s;
}

void BassmakerEditor::timerCallback()
{
    nameBox.set (proc.presetName, proc.isEdited());
    response.refresh();
    lines1.refresh();
    lines2.refresh();
    lfoLamp.set (proc.engine.lfoShown.load());
    arp.refresh();
    const auto v = proc.values();
    const bool poly = v[pPoly] > 0.5f, clocked = v[pLfoSync] > 0.5f;
    if (voices->isEnabled() != poly) { voices->setEnabled (poly); voices->setAlpha (poly ? 1.0f : 0.45f); }
    if (speed->isEnabled() == clocked) { speed->setEnabled (! clocked); speed->setAlpha (clocked ? 0.45f : 1.0f); }
}

//==============================================================================
// the arpeggiator
namespace
{
    // the lanes' colours: note, octave, accent, slide, time
    const juce::Colour laneColours[] = { brass, juce::Colour (0xff6fb9d8), red, juce::Colour (0xff6fd09a), cream };
    const char* laneNames[] = { "NOTE", "OCT", "ACC", "SLIDE", "TIME" };
    const char* arpNotes[13] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B", "C" };
}

float BassmakerArp::get (int i) const { const auto* q = proc.apvts.getParameter (BassmakerProcessor::arpId (i)); return q->convertFrom0to1 (q->getValue()); }

void BassmakerArp::set (int i, float v)
{
    auto* q = proc.apvts.getParameter (BassmakerProcessor::arpId (i));
    q->setValueNotifyingHost (q->convertTo0to1 (v));
}

BassmakerArp::BassmakerArp (BassmakerProcessor& p) : proc (p), shown (p.arpPattern())
{
    const auto add = [this] (int param, juce::StringArray labels, juce::Colour lit) -> Switch&
    {
        auto s = std::make_unique<Switch> (*proc.apvts.getParameter (BassmakerProcessor::arpId (param)), std::move (labels), juce::String(), Switch::Icons::none, lit);
        auto& ref = *s;
        addAndMakeVisible (ref);
        switches.push_back (std::move (s));
        return ref;
    };
    // switched on, it plays; Stop holds it until Run, or a Piano Roll's Play All
    add (0, { "Off", "On" }, brass).onPick = [this] (int on) { if (on > 0) proc.arpRunning.store (true); };
    add (3, { "Own", "Patch" }, cream);
    for (auto* b : { &run, &random, &clear, &style }) addAndMakeVisible (*b);
    run.onClick = [this] { proc.arpRunning.store (! proc.arpRunning.load()); refresh(); };
    clear.onClick = [this] { Acid303Pattern empty; for (auto& s : empty.steps) s.time = 2; edit (empty); };
    random.onClick = [this]
    {
        juce::Random r;
        const int kind = juce::roundToInt (get (6));
        if (Acid303Pattern::isLongStyle (kind)) set (1, (float) Acid303Pattern::kMaxBars);      // the long lines are four bars
        edit (Acid303Pattern::hook (r, proc.arpBars(), kind));
    };
    style.onClick = [this]
    {
        static const char* what[] = { "Any of the next three", "Arp: a pentatonic arpeggio", "Oct: octave steps", "Acid: an acid line", "Drift: a flowing loop that wanders, 4 bars",
                                      "Bloom: a few long notes that grow, 4 bars", "Tide: a rolling wave, 4 bars" };
        juce::PopupMenu m;
        m.setLookAndFeel (&getLookAndFeel());
        m.addSectionHeader ("What Random makes");
        for (int i = 0; i < Acid303Pattern::kNumHookStyles; ++i) m.addItem (i + 1, what[i], true, i == juce::roundToInt (get (6)));
        juce::Component::SafePointer<BassmakerArp> self (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&style), [self] (int r) { if (self != nullptr && r > 0) { self->set (6, (float) (r - 1)); self->refresh(); } });
    };
}

void BassmakerArp::resized()
{
    constexpr int y = 8, h = 32;
    switches[0]->setBounds (124, y, 104, h);
    run.setBounds (236, y, 62, h);
    // (the bars' four keys are drawn, 306 to 440)
    tempoArea = { 504, y, 116, h };
    switches[1]->setBounds (626, y, 112, h);
    keyArea = { 746, y, 92, h };
    swingArea = { 844, y, 110, h };
    style.setBounds (962, y, 62, h);
    random.setBounds (1028, y, 74, h);
    clear.setBounds (1106, y, 56, h);
    gridArea = getLocalBounds().withTrimmedTop (48).reduced (10, 0).withTrimmedBottom (10);
}

void BassmakerArp::refresh()
{
    const int step = proc.arp.shownStep.load (std::memory_order_relaxed);
    if (proc.arpEdits() != seen && dragging == Drag::none) { shown = proc.arpPattern(); seen = proc.arpEdits(); shownState = {}; }
    juce::String now;
    for (int i = 0; i < 7; ++i) now << juce::String (get (i), 2) << ' ';
    now << (proc.arpRunning.load() ? "r" : "s") << juce::String (proc.arpTempo(), 1);
    if (now == shownState && step == shownStep) return;
    if (now != shownState)
    {
        shownState = now;
        const bool on = proc.arpOn();
        run.setButtonText (proc.arpRunning.load() ? "Stop" : "Run");
        run.setEnabled (on);
        run.setAlpha (on ? 1.0f : 0.45f);
        const auto name = juce::String (Acid303Pattern::hookStyleName (juce::roundToInt (get (6))));
        style.setButtonText (name.substring (0, 1) + name.substring (1).toLowerCase());
    }
    shownStep = step;
    repaint();
}

juce::Rectangle<float> BassmakerArp::laneRect (int lane) const
{
    const auto g = gridArea.toFloat();
    constexpr float low = 24.0f, gap = 4.0f;
    const float tall = g.getHeight() - 4.0f * low - gap;
    return lane == 0 ? g.withHeight (tall) : g.withY (g.getY() + tall + gap + low * (float) (lane - 1)).withHeight (low);
}

juce::Rectangle<float> BassmakerArp::slot (int lane, int step) const
{
    const auto row = laneRect (lane);
    const float w = (row.getWidth() - (float) labelWidth) / (float) steps();
    return { row.getX() + (float) labelWidth + (float) step * w + 1.0f, row.getY() + 1.0f, juce::jmax (1.0f, w - 2.0f), row.getHeight() - 2.0f };
}

int BassmakerArp::stepAt (float x) const
{
    const float left = (float) (gridArea.getX() + labelWidth), w = (float) (gridArea.getWidth() - labelWidth) / (float) steps();
    return juce::jlimit (0, steps() - 1, (int) std::floor ((x - left) / w));
}

bool BassmakerArp::cellAt (juce::Point<float> p, int& lane, int& step) const
{
    if (! gridArea.toFloat().contains (p) || p.x < (float) (gridArea.getX() + labelWidth)) return false;
    for (lane = 0; lane < lanes; ++lane)
        if (laneRect (lane).contains (p)) { step = stepAt (p.x); return true; }
    return false;
}

void BassmakerArp::noteFrom (Acid303Step& s, float y) const
{
    const auto r = laneRect (0);
    s.note = (int8_t) juce::jlimit (0, 12, juce::roundToInt ((r.getBottom() - y - r.getHeight() * 0.1f) / (r.getHeight() * 0.8f) * 12.0f));
    if (s.time == 2) s.time = 0;        // a note drawn on a rest plays
}

void BassmakerArp::field (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& caption, const juce::String& value, juce::Colour c) const
{
    g.setColour (well);
    g.fillRoundedRectangle (r.toFloat(), 6.0f);
    auto t = r.reduced (9, 0);
    if (caption.isNotEmpty())
    {
        g.setColour (dim);
        g.setFont (font (12.0f, true, 0.04f));
        g.drawText (caption, t, juce::Justification::centredLeft);
    }
    g.setColour (c);
    g.setFont (font (15.0f, true));
    g.drawText (value, t, caption.isEmpty() ? juce::Justification::centred : juce::Justification::centredRight);
}

void BassmakerArp::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setColour (plate);
    g.fillRoundedRectangle (b, 8.0f);
    g.setColour (edge.withAlpha (0.8f));
    g.drawRoundedRectangle (b.reduced (0.5f), 8.0f, 1.0f);
    g.setColour (brass);
    g.setFont (font (15.0f, true));
    g.drawText ("Arpeggiator", 12, 8, 110, 32, juce::Justification::centredLeft);

    //=== the line above =======================================================
    const int bars = proc.arpBars();
    const bool host = get (3) > 0.5f, on = proc.arpOn();
    g.setColour (dim);
    g.setFont (font (12.0f, true, 0.04f));
    g.drawText ("BARS", 306, 8, 40, 32, juce::Justification::centredLeft);
    g.setColour (well);
    g.fillRoundedRectangle (346.0f, 8.0f, 150.0f, 32.0f, 6.0f);
    for (int i = 0; i < Acid303Pattern::kMaxBars; ++i)
    {
        const auto cell = juce::Rectangle<float> (346.0f + 37.5f * (float) i, 8.0f, 37.5f, 32.0f).reduced (2.0f);
        if (i + 1 == bars) { g.setColour (cream); g.fillRoundedRectangle (cell, 4.5f); }
        g.setColour (i + 1 == bars ? well : dim);
        g.setFont (font (15.0f, true));
        g.drawText (juce::String (i + 1), cell, juce::Justification::centred);
    }
    field (g, tempoArea, {}, juce::String (host ? proc.arpTempo() : (double) get (2), 1) + " BPM", host ? dim : cream);
    const int key = juce::roundToInt (get (4)), swing = juce::roundToInt (get (5));
    field (g, keyArea, "KEY", (key > 0 ? "+" : "") + juce::String (key), key == 0 ? dim : brass);
    field (g, swingArea, "SWING", juce::String (swing) + " %", swing == 0 ? dim : brass);

    //=== the lanes ============================================================
    const int n = steps();
    const float shade = on ? 1.0f : 0.5f;
    const auto grid = gridArea.toFloat();
    for (int lane = 0; lane < lanes; ++lane)
    {
        const auto row = laneRect (lane);
        g.setColour (dim);
        g.setFont (font (12.0f, true, 0.04f));
        g.drawText (laneNames[lane], row.withWidth ((float) labelWidth), juce::Justification::centredLeft);
        for (int s = 0; s < n; ++s)
        {
            g.setColour (well.interpolatedWith (laneColours[lane], (s / 4) % 2 == 0 ? 0.16f : 0.07f));
            g.fillRect (slot (lane, s));
        }
        for (int s = 0; s < n; ++s)
        {
            const auto r = slot (lane, s);
            const auto& st = shown.steps[(size_t) s];
            const float ink = shade * (st.time == 2 ? 0.3f : 1.0f);
            switch (lane)
            {
                case 0:         // a bar as tall as the pitch, its name on top
                {
                    const float v = (float) st.note / 12.0f;
                    g.setColour (laneColours[0].withAlpha (ink * (st.time == 1 ? 0.5f : 1.0f)));
                    g.fillRect (r.withTop (r.getBottom() - r.getHeight() * (0.1f + 0.72f * v)));
                    if (r.getWidth() >= 15.0f)
                    {
                        g.setColour (cream.withAlpha (juce::jmin (1.0f, ink * 0.95f)));
                        g.setFont (font (juce::jlimit (9.0f, 13.0f, r.getWidth() * 0.55f), true));
                        g.drawText (arpNotes[juce::jlimit (0, 12, (int) st.note)], r.withHeight (15.0f), juce::Justification::centred, false);
                    }
                    break;
                }
                case 1:         // up or down
                    if (st.octave != 0)
                    {
                        const auto c = r.withSizeKeepingCentre (juce::jmin (r.getWidth() * 0.7f, 18.0f), 11.0f);
                        juce::Path p;
                        if (st.octave > 0) p.addTriangle (c.getX(), c.getBottom(), c.getRight(), c.getBottom(), c.getCentreX(), c.getY());
                        else               p.addTriangle (c.getX(), c.getY(), c.getRight(), c.getY(), c.getCentreX(), c.getBottom());
                        g.setColour (laneColours[1].withAlpha (ink));
                        g.fillPath (p);
                    }
                    break;
                case 2: case 3: // a pill; a slide's reaches into the next step
                    if (lane == 2 ? st.accent : st.slide)
                    {
                        auto pill = r.reduced (juce::jmax (1.0f, r.getWidth() * 0.12f), r.getHeight() * 0.24f);
                        if (lane == 3 && s + 1 < n) pill = pill.withRight (r.getRight() + r.getWidth() * 0.5f);
                        g.setColour (laneColours[lane].withAlpha (ink));
                        g.fillRoundedRectangle (pill, juce::jmin (pill.getHeight(), pill.getWidth()) * 0.5f);
                    }
                    break;
                default:        // a dot for a note, a line on for a tie, nothing for a rest
                    g.setColour (laneColours[4].withAlpha (shade));
                    if (st.time == 0)
                    {
                        const float d = juce::jmin (r.getWidth() - 2.0f, r.getHeight() * 0.55f);
                        g.fillEllipse (juce::Rectangle<float> (d, d).withCentre (r.getCentre()));
                    }
                    else if (st.time == 1)
                        g.fillRect (r.getX() - 1.0f, r.getCentreY() - 1.5f, r.getWidth() + 2.0f, 3.0f);
                    break;
            }
        }
    }
    g.setColour (dim.withAlpha (0.7f));
    for (int i = 1; i < bars; ++i)
        g.fillRect (slot (0, i * Acid303Pattern::kStepsPerBar).getX() - 1.75f, grid.getY(), 1.5f, grid.getHeight());
    if (shownStep >= 0 && shownStep < n)
    {
        const auto c = slot (0, shownStep).withY (grid.getY()).withHeight (grid.getHeight());
        g.setColour (cream.withAlpha (0.16f));
        g.fillRect (c);
        g.setColour (cream);
        g.fillRect (c.withHeight (2.5f));
    }
}

void BassmakerArp::mouseDown (const juce::MouseEvent& e)
{
    const auto at = e.position;
    dragFrom = at.y;
    dragging = Drag::none;
    if (juce::Rectangle<float> (346.0f, 8.0f, 150.0f, 32.0f).contains (at)) { set (1, 1.0f + std::floor ((at.x - 346.0f) / 37.5f)); refresh(); return; }
    if (tempoArea.toFloat().contains (at)) { if (get (3) < 0.5f) { dragging = Drag::tempo; dragValue = get (2); } return; }
    if (keyArea.toFloat().contains (at))   { dragging = Drag::key; dragValue = get (4); return; }
    if (swingArea.toFloat().contains (at)) { dragging = Drag::swing; dragValue = get (5); return; }
    int lane = 0, step = 0;
    if (! cellAt (at, lane, step)) return;
    editing = shown;
    auto& s = editing.steps[(size_t) step];
    switch (lane)
    {
        case 0:  dragging = Drag::note; noteFrom (s, at.y); break;
        case 1:  s.octave = (int8_t) (s.octave == 0 ? 1 : s.octave > 0 ? -1 : 0); break;
        case 2:  dragging = Drag::accent; paintOn = ! s.accent; s.accent = paintOn; break;
        case 3:  dragging = Drag::slide; paintOn = ! s.slide; s.slide = paintOn; break;
        default: s.time = (uint8_t) ((s.time + 1) % 3); break;
    }
    edit (editing);
}

void BassmakerArp::mouseDrag (const juce::MouseEvent& e)
{
    const float up = dragFrom - e.position.y;
    switch (dragging)
    {
        case Drag::none:  return;
        case Drag::tempo: set (2, juce::jlimit (20.0f, 300.0f, std::round ((dragValue + up * 0.5f) * 2.0f) * 0.5f)); refresh(); return;
        case Drag::key:   set (4, juce::jlimit (-24.0f, 12.0f, std::round (dragValue + up / 8.0f))); refresh(); return;
        case Drag::swing: set (5, juce::jlimit (0.0f, 100.0f, std::round (dragValue + up * 0.5f))); refresh(); return;
        case Drag::note: case Drag::accent: case Drag::slide: break;
    }
    auto& s = editing.steps[(size_t) stepAt (e.position.x)];
    if (dragging == Drag::note) noteFrom (s, e.position.y);
    else if (dragging == Drag::accent) s.accent = paintOn;
    else s.slide = paintOn;
    edit (editing);
}

//==============================================================================
void BassmakerEditor::step (int by)
{
    const int n = proc.getNumPrograms();
    proc.setCurrentProgram ((proc.getCurrentProgram() + by + n) % n);
}

void BassmakerEditor::openList()
{
    const auto& bank = factory();
    juce::PopupMenu m;
    juce::StringArray groups;
    for (const auto& f : bank) groups.addIfNotAlreadyThere (f.group);
    for (const auto& group : groups)
    {
        juce::PopupMenu sub;
        bool here = false;
        for (int i = 0; i < (int) bank.size(); ++i)
            if (group == bank[(size_t) i].group)
            {
                const bool now = proc.presetName == bank[(size_t) i].name;
                here = here || now;
                sub.addItem (i + 1, bank[(size_t) i].name, true, now);
            }
        m.addSubMenu (group, sub, true, nullptr, here);
    }
    m.addSeparator();
    m.addItem (1000, "Plain sound (every knob at its start)");
    m.setLookAndFeel (&look);
    juce::Component::SafePointer<BassmakerEditor> self (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&nameBox).withMinimumWidth (240), [self] (int r)
    {
        if (self == nullptr || r <= 0) return;
        if (r == 1000) self->proc.apply (defaults(), "Plain");
        else self->proc.setCurrentProgram (r - 1);
    });
}

void BassmakerEditor::openRoll()
{
    juce::PopupMenu m;
    m.addSectionHeader ("Make a new sound");
    const auto kinds = BassmakerProcessor::rollKinds();
    for (int i = 0; i < kinds.size(); ++i) m.addItem (i + 1, kinds[i]);
    m.setLookAndFeel (&look);
    juce::Component::SafePointer<BassmakerEditor> self (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&rollButton), [self] (int r)
    {
        if (self != nullptr && r > 0) self->proc.roll (r - 1, (juce::uint32) juce::Random::getSystemRandom().nextInt());
    });
}

void BassmakerEditor::load()
{
    chooser = std::make_unique<juce::FileChooser> ("Load a Bassmaker sound", bassmakerFolder (proc.lastFile), "*.bassmaker");
    juce::Component::SafePointer<BassmakerEditor> self (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [self] (const juce::FileChooser& fc)
    {
        const auto url = fc.getURLResult();
        if (self == nullptr || url.isEmpty()) return;
        juce::MemoryBlock data;
        juce::String problem = aqp::files::readDocument (url, data);
        if (problem.isNotEmpty()) { bassmakerWarn ("The file could not be read: " + problem); return; }
        if (! self->proc.loadPresetData (data, bassmakerName (url), problem)) { bassmakerWarn (problem); return; }
        if (url.isLocalFile()) self->proc.lastFile = url.getLocalFile();
    });
}

void BassmakerEditor::save()
{
    const auto suggestion = juce::File::createLegalFileName (proc.presetName.isEmpty() ? "Bassmaker" : proc.presetName) + ".bassmaker";
    chooser = std::make_unique<juce::FileChooser> ("Save the sound", bassmakerFolder (proc.lastFile).getChildFile (suggestion), "*.bassmaker");
    juce::Component::SafePointer<BassmakerEditor> self (this);
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting, [self] (const juce::FileChooser& fc)
    {
        auto url = fc.getURLResult();
        if (self == nullptr || url.isEmpty()) return;
        if (url.isLocalFile()) url = juce::URL (url.getLocalFile().withFileExtension ("bassmaker"));
        const auto name = bassmakerName (url);
        const auto data = self->proc.presetData (name);
        const auto problem = aqp::files::writeDocument (url, data.getData(), data.getSize());
        if (problem.isNotEmpty()) { bassmakerWarn ("The file could not be written: " + problem); return; }
        if (name.isNotEmpty()) self->proc.presetName = name;
        if (url.isLocalFile()) self->proc.lastFile = url.getLocalFile();
        self->proc.markSaved();
    });
}
