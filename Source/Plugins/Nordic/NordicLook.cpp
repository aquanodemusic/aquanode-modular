#include "NordicLook.h"

namespace nordic
{
namespace
{
const juce::Colour snow { 0xfff4f6f6 }, frost { 0xffdde3e6 }, ink { 0xff20292e }, slate { 0xff34434a }, readout { 0xfff0f6f4 },
                   screenTop { 0xff0f5a5b }, screenLow { 0xff083a3f }, trace { 0xff8dffb4 };

class NordicLookAndFeel : public juce::LookAndFeel_V4
{
public:
    NordicLookAndFeel()
    {
        setColour (juce::Slider::textBoxTextColourId, readout);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId, slate);
        setColour (juce::PopupMenu::backgroundColourId, slate);
        setColour (juce::PopupMenu::textColourId, readout);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff17817c));
        setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
        setColour (juce::ComboBox::textColourId, readout);
        setColour (juce::Label::textColourId, readout);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float pos, float from, float to, juce::Slider& slider) override
    {
        const auto area = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (4.0f);
        const float outer = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f, arc = outer - 1.5f, cap = outer - 5.5f;
        const auto c = area.getCentre();
        const float angle = from + pos * (to - from);
        const auto band = slider.findColour (juce::Slider::rotarySliderFillColourId);

        juce::Path track, value;
        track.addCentredArc (c.x, c.y, arc, arc, 0.0f, from, to, true);
        g.setColour (ink.withAlpha (0.14f));
        g.strokePath (track, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        value.addCentredArc (c.x, c.y, arc, arc, 0.0f, from, angle, true);
        g.setColour (band.withAlpha (slider.isEnabled() ? 1.0f : 0.4f));
        g.strokePath (value, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        g.setColour (ink.withAlpha (0.22f));
        g.fillEllipse (c.x - cap, c.y - cap + 1.4f, cap * 2.0f, cap * 2.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colours::white, c.x, c.y - cap, juce::Colour (0xffc6ced2), c.x, c.y + cap, false));
        g.fillEllipse (c.x - cap, c.y - cap, cap * 2.0f, cap * 2.0f);
        g.setColour (ink.withAlpha (0.55f));
        g.drawEllipse (c.x - cap, c.y - cap, cap * 2.0f, cap * 2.0f, 1.0f);
        g.setColour (ink);
        const float s = std::sin (angle), k = -std::cos (angle);
        g.drawLine (c.x + s * cap * 0.15f, c.y + k * cap * 0.15f, c.x + s * cap * 0.92f, c.y + k * cap * 0.92f, 2.0f);
    }

    juce::Label* createSliderTextBox (juce::Slider& slider) override
    {
        auto* l = LookAndFeel_V4::createSliderTextBox (slider);
        l->setFont (juce::Font (juce::FontOptions (11.0f)));
        l->setColour (juce::Label::textColourId, readout);
        l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
        l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
        l->setColour (juce::TextEditor::textColourId, readout);
        l->setColour (juce::TextEditor::backgroundColourId, slate);
        l->setColour (juce::TextEditor::highlightColourId, juce::Colour (0xff17817c));
        l->setColour (juce::TextEditor::highlightedTextColourId, juce::Colours::white);
        return l;
    }

    void drawLabel (juce::Graphics& g, juce::Label& label) override
    {
        if (dynamic_cast<juce::Slider*> (label.getParentComponent()) != nullptr)
        {
            g.setColour (slate);
            g.fillRoundedRectangle (label.getLocalBounds().toFloat().reduced (0.5f, 1.0f), 3.0f);
            if (! label.isBeingEdited())
            {
                g.setColour (readout.withAlpha (label.isEnabled() ? 1.0f : 0.5f));
                g.setFont (label.getFont());
                g.drawFittedText (label.getText(), label.getLocalBounds().reduced (2, 0), juce::Justification::centred, 1, 0.8f);
            }
            return;
        }
        LookAndFeel_V4::drawLabel (g, label);
    }

    void drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box) override
    {
        const auto r = juce::Rectangle<int> (width, height).toFloat().reduced (1.0f);
        g.setColour (slate);
        g.fillRoundedRectangle (r, 3.5f);
        g.setColour (box.findColour (juce::Slider::rotarySliderFillColourId, true).withAlpha (0.9f));
        g.fillRect (r.withTrimmedTop (r.getHeight() - 2.0f).reduced (4.0f, 0.0f));
        if (width < 56) return;
        const float cx = r.getRight() - 8.0f, cy = r.getCentreY();
        juce::Path p;
        p.addTriangle (cx - 3.5f, cy - 1.8f, cx + 3.5f, cy - 1.8f, cx, cy + 2.6f);
        g.setColour (readout.withAlpha (0.7f));
        g.fillPath (p);
    }

    juce::Font getComboBoxFont (juce::ComboBox&) override { return juce::Font (juce::FontOptions (11.5f)); }
    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        const bool narrow = box.getWidth() < 56;
        label.setBounds (narrow ? 1 : 5, 0, box.getWidth() - (narrow ? 2 : 19), box.getHeight() - 1);
        label.setFont (getComboBoxFont (box));
        label.setJustificationType (narrow ? juce::Justification::centred : juce::Justification::centredLeft);
        label.setMinimumHorizontalScale (0.75f);
    }
};
} // namespace

const Spec* specFor (const aquanode::ModuleDescriptor& d)
{
    if (! isNordic (d)) return nullptr;
    const auto id = d.typeId.fromLastOccurrenceOf (".", false, false);
    for (const auto& s : specs())
        if (id == s.id) return &s;
    return nullptr;
}

juce::LookAndFeel& lookAndFeel()
{
    static NordicLookAndFeel look;
    return look;
}

juce::Colour textColour() { return ink; }

void FlatButton::paintButton (juce::Graphics& g, bool, bool down)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    const bool on = getToggleState();
    g.setColour (on ? band : snow.darker (down ? 0.18f : 0.04f));
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (ink.withAlpha (0.45f));
    g.drawRoundedRectangle (r, 4.0f, 1.0f);
    g.setColour (on ? juce::Colours::white : ink.withAlpha (isEnabled() ? 1.0f : 0.4f));
    g.setFont (juce::Font (juce::FontOptions (11.5f, on ? juce::Font::bold : juce::Font::plain)));
    g.drawFittedText (getButtonText(), getLocalBounds().reduced (2).withTrimmedRight (list ? 12 : 0), juce::Justification::centred, 1, 0.75f);
    if (struck) g.drawLine (r.getX() + 5.0f, r.getCentreY(), r.getRight() - 5.0f, r.getCentreY(), 1.2f);
    if (list)
    {
        juce::Path p;
        const float x = r.getRight() - 10.0f, y = r.getCentreY();
        p.addTriangle (x - 3.5f, y - 1.8f, x + 3.5f, y - 1.8f, x, y + 2.6f);
        g.fillPath (p);
    }
}

char jackKind (const Spec& s, const juce::String& id)
{
    const bool in = id.startsWith ("in"), out = id.startsWith ("out");
    if (! in && ! out) return 'm';
    const auto n = (size_t) id.retainCharacters ("0123456789").getIntValue();
    const auto& list = in ? s.ins : s.outs;
    return n < list.size() ? list[n].kind : 'm';
}

void paintCard (juce::Graphics& g, juce::Rectangle<float> card, float headerBottom, juce::Colour band)
{
    g.setGradientFill (juce::ColourGradient (snow, 0.0f, card.getY(), frost, 0.0f, card.getBottom(), false));
    g.fillRoundedRectangle (card, 7.0f);

    juce::Graphics::ScopedSaveState ss (g);
    juce::Path clip;
    clip.addRoundedRectangle (card, 7.0f);
    g.reduceClipRegion (clip);

    // the contour lines of a hill, very faint, from the lower right corner
    g.setColour (band.withAlpha (0.085f));
    const auto far = card.getBottomRight();
    for (int i = 1; i <= 7; ++i)
    {
        juce::Path hill;
        const float r = 16.0f + 21.0f * (float) i;
        for (int k = 0; k <= 40; ++k)
        {
            const float a = juce::MathConstants<float>::pi * (1.0f + 0.5f * (float) k / 40.0f);
            const float w = r * (1.0f + 0.10f * std::sin (a * 5.0f + (float) i * 0.7f) + 0.05f * std::sin (a * 11.0f + (float) i));
            const juce::Point<float> p { far.x + 8.0f + std::cos (a) * w * 1.25f, far.y + 8.0f + std::sin (a) * w * 0.8f };
            if (k == 0) hill.startNewSubPath (p); else hill.lineTo (p);
        }
        g.strokePath (hill, juce::PathStrokeType (1.2f));
    }

    // the band that says what kind of module it is
    g.setColour (band);
    g.fillRect (card.withHeight (5.0f));
    g.setColour (band.withAlpha (0.07f));
    g.fillRect (card.withTop (card.getY() + 5.0f).withBottom (headerBottom));
    g.setColour (ink.withAlpha (0.28f));
    g.drawRoundedRectangle (card.reduced (0.5f), 6.5f, 1.0f);
}

void paintJack (juce::Graphics& g, juce::Point<float> c, float r, char kind, aquanode::SocketKind socket)
{
    const auto col = kind == 'r' ? juce::Colour (0xffd8372f) : kind == 'b' ? juce::Colour (0xff3a5fd0) : kind == 'y' ? juce::Colour (0xffe8b920) : juce::Colour (0xff18a5b5);
    juce::Path outer, hole;
    const float o = r + 1.6f, h = r * 0.52f;
    if (socket == aquanode::SocketKind::Audio)     { outer.addEllipse (c.x - o, c.y - o, 2 * o, 2 * o); }
    else if (socket == aquanode::SocketKind::Midi) { outer.addRoundedRectangle (c.x - o, c.y - o, 2 * o, 2 * o, o * 0.5f); }
    else                                           { outer.addRoundedRectangle (c.x - o, c.y - o, 2 * o, 2 * o, 2.0f); }
    hole.addEllipse (c.x - h, c.y - h, 2 * h, 2 * h);
    g.setColour (ink.withAlpha (0.25f));
    g.fillPath (outer, juce::AffineTransform::translation (0.0f, 1.2f));
    g.setGradientFill (juce::ColourGradient (col.brighter (0.25f), c.x, c.y - o, col.darker (0.15f), c.x, c.y + o, false));
    g.fillPath (outer);
    g.setColour (ink.withAlpha (0.65f));
    g.strokePath (outer, juce::PathStrokeType (1.0f));
    g.setColour (juce::Colour (0xff14191c));
    g.fillPath (hole);
}

void paintScreen (juce::Graphics& g, juce::Rectangle<float> r, const std::vector<std::vector<float>>& lines, Screen kind, juce::Colour)
{
    g.setGradientFill (juce::ColourGradient (screenTop, 0.0f, r.getY(), screenLow, 0.0f, r.getBottom(), false));
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (ink.withAlpha (0.6f));
    g.drawRoundedRectangle (r, 5.0f, 1.2f);

    const auto in = r.reduced (6.0f, 6.0f);
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    if (kind == Screen::Wave || kind == Screen::Curve) g.fillRect (in.getX(), in.getCentreY() - 0.5f, in.getWidth(), 1.0f);
    if (kind == Screen::Curve) g.fillRect (in.getCentreX() - 0.5f, in.getY(), 1.0f, in.getHeight());
    if (kind == Screen::Response)
    {
        for (float f : { 100.0f, 1000.0f, 10000.0f })
            g.fillRect (in.getX() + in.getWidth() * std::log10 (f / 20.0f) / 3.0f, in.getY(), 1.0f, in.getHeight());
        g.fillRect (in.getX(), in.getCentreY() - in.getHeight() * 0.5f * (15.0f / 33.0f), in.getWidth(), 1.0f);     // 0 dB
    }

    for (size_t l = 0; l < lines.size(); ++l)
    {
        const auto& y = lines[l];
        if (y.size() < 2) continue;
        juce::Path p;
        for (size_t i = 0; i < y.size(); ++i)
        {
            const juce::Point<float> at { in.getX() + in.getWidth() * (float) i / (float) (y.size() - 1), in.getCentreY() - in.getHeight() * 0.5f * y[i] };
            if (i == 0) p.startNewSubPath (at); else p.lineTo (at);
        }
        const auto col = l == 0 ? trace : l == 1 ? juce::Colour (0xffffd479) : juce::Colour (0xff8fd0ff);
        if (l == 0 && (kind == Screen::Response || kind == Screen::Envelope))
        {
            auto body = p;
            body.lineTo (in.getBottomRight());
            body.lineTo (in.getBottomLeft());
            body.closeSubPath();
            g.setColour (col.withAlpha (0.16f));
            g.fillPath (body);
        }
        g.setColour (col.withAlpha (0.18f));
        g.strokePath (p, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (col);
        g.strokePath (p, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
}

//==============================================================================
juce::Rectangle<float> stepsRow (juce::Rectangle<float> r, bool values, int row)
{
    const auto in = r.reduced (5.0f, 5.0f);
    if (! values) { const float h = in.getHeight() * 0.5f; return in.withHeight (h).translated (0.0f, row == 0 ? 0.0f : h).reduced (0.0f, 2.0f); }
    return row == 0 ? in.withTrimmedBottom (26.0f) : in.withTop (in.getBottom() - 21.0f);
}

void paintSteps (juce::Graphics& g, juce::Rectangle<float> r, const StepsView& v, juce::Colour)
{
    g.setGradientFill (juce::ColourGradient (screenTop, 0.0f, r.getY(), screenLow, 0.0f, r.getBottom(), false));
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (ink.withAlpha (0.6f));
    g.drawRoundedRectangle (r, 5.0f, 1.2f);
    const auto bars = stepsRow (r, v.values, 0);
    const float w = bars.getWidth() / 16.0f;
    const juce::Colour amber { 0xffffd479 };
    for (int b = 0; b < 4; ++b)          // the beats
        if (b % 2 == 0) { g.setColour (juce::Colours::white.withAlpha (0.045f)); g.fillRect (bars.getX() + w * 4.0f * (float) b, r.getY() + 2.0f, w * 4.0f, r.getHeight() - 4.0f); }
    if (v.values && v.centred) { g.setColour (juce::Colours::white.withAlpha (0.16f)); g.fillRect (bars.getX(), bars.getY() + bars.getHeight() * (63.0f / 127.0f) - 0.5f, bars.getWidth(), 1.0f); }
    for (int i = 0; i < 16; ++i)
    {
        const float x = bars.getX() + w * (float) i, dim = i < v.length ? 1.0f : 0.28f;
        const bool now = v.at == i;
        if (now) { g.setColour (juce::Colours::white.withAlpha (0.12f)); g.fillRoundedRectangle (x + 0.5f, r.getY() + 3.0f, w - 1.0f, r.getHeight() - 6.0f, 2.0f); }
        if (v.values)
        {
            const float zero = v.centred ? bars.getBottom() - bars.getHeight() * (64.0f / 127.0f) : bars.getBottom(), top = bars.getBottom() - bars.getHeight() * v.value[i];
            const auto bar = juce::Rectangle<float>::leftTopRightBottom (x + 2.0f, juce::jmin (top, zero), x + w - 2.0f, juce::jmax (top, zero));
            g.setColour (trace.withAlpha (0.30f * dim));
            g.fillRect (bar);
            g.setColour ((now ? juce::Colours::white : trace).withAlpha (dim));
            g.fillRect (x + 2.0f, top - 1.0f, w - 4.0f, 2.2f);
        }
        for (int row = v.values ? 1 : 0; row < 2; ++row)
        {
            const auto cell = stepsRow (r, v.values, row).withX (x).withWidth (w);
            const auto pad = cell.reduced (2.0f, 2.0f).withSizeKeepingCentre (juce::jmin (w - 4.0f, 16.0f), juce::jmin (cell.getHeight() - 4.0f, 18.0f));
            if (v.on[row][i])
            {
                g.setColour (amber.withAlpha (0.20f * dim)); g.fillRoundedRectangle (pad.expanded (1.5f), 4.0f);
                g.setColour ((now ? juce::Colours::white : amber).withAlpha (dim)); g.fillRoundedRectangle (pad, 3.0f);
            }
            else { g.setColour (juce::Colours::white.withAlpha (0.28f * dim)); g.drawRoundedRectangle (pad.reduced (0.5f), 3.0f, 1.0f); }
        }
    }
}

//==============================================================================
namespace
{
constexpr int whites[7] = { 0, 2, 4, 5, 7, 9, 11 };
juce::Rectangle<float> keyBounds (juce::Rectangle<float> r, int key)
{
    const float w = r.getWidth() / 7.0f;
    for (int i = 0; i < 7; ++i) if (whites[i] == key) return { r.getX() + w * (float) i, r.getY(), w, r.getHeight() };
    const int left = key == 1 ? 0 : key == 3 ? 1 : key == 6 ? 3 : key == 8 ? 4 : 5;
    return { r.getX() + w * ((float) left + 0.68f), r.getY(), w * 0.64f, r.getHeight() * 0.6f };
}
}

int keyAt (juce::Rectangle<float> r, juce::Point<float> p)
{
    for (int key : { 1, 3, 6, 8, 10 }) if (keyBounds (r, key).contains (p)) return key;
    for (int key : whites) if (keyBounds (r, key).contains (p)) return key;
    return -1;
}

void paintKeys (juce::Graphics& g, juce::Rectangle<float> r, int lit)
{
    const juce::Colour lamp { 0xff17817c };
    g.setColour (slate);
    g.fillRoundedRectangle (r.expanded (2.0f), 4.0f);
    for (int key : whites)
    {
        const auto b = keyBounds (r, key).reduced (1.0f, 0.5f);
        g.setColour (snow); g.fillRoundedRectangle (b, 2.5f);
        if (((lit >> key) & 1) != 0) { g.setColour (lamp); g.fillRoundedRectangle (b.withTop (b.getBottom() - 20.0f).reduced (4.0f, 4.0f), 3.0f); }
    }
    for (int key : { 1, 3, 6, 8, 10 })
    {
        const auto b = keyBounds (r, key);
        g.setColour (ink); g.fillRoundedRectangle (b, 2.0f);
        if (((lit >> key) & 1) != 0) { g.setColour (juce::Colour (0xff4fd0c4)); g.fillRoundedRectangle (b.withTop (b.getBottom() - 16.0f).reduced (4.0f, 3.5f), 2.5f); }
    }
}
} // namespace nordic
