#pragma once
//==============================================================================
// (7.5.0) The silver-and-glass look of Aquatique's panel, for others to wear: brushed silver
// plates with engraved navy lettering on a dark chassis, CRT screens (a cyan glass with scan lines
// that the traces glow on), dark metal buttons that light up, machined knobs with a lit arc.
// Used by the Additive Wavetable's editor and Additive Keys. Header only.
//==============================================================================
#include <JuceHeader.h>

namespace aquanode::metal
{
    // Aquatique's silver and blue
    inline const juce::Colour frameHi { 0xff333f47 }, frameLo { 0xff1a2227 }, plateHi { 0xffdde5e9 }, plateLo { 0xffa4b5be },
                              chassisBg { 0xff161d22 }, line { 0xff10171b }, keyText { 0xffe2ecef }, navy { 0xff13304a },
                              textDim { 0xff3d5668 }, edge { 0xff4d6069 }, accent { 0xff3fe0f5 }, accentDeep { 0xff1593b0 },
                              crtCentre { 0xff23b4d4 }, crtEdge { 0xff0a5f78 }, phosphor { 0xfff2feff }, crtInk { 0xff04313f },
                              popup { 0xff0a4b5e };

    // the glow colours a trace can take on the glass (each table / bus its own)
    inline juce::Colour tint (int i)
    {
        static const juce::uint32 c[6] = { 0xfff2feff, 0xffffd27a, 0xffa8ff9a, 0xffffa8e0, 0xffb9b0ff, 0xff8ff3ff };
        return juce::Colour (c[(size_t) juce::jlimit (0, 5, i)]);
    }

    // fine horizontal brushing and a few scratches (the same every time for the same seed)
    inline void brushed (juce::Graphics& g, juce::Rectangle<float> f, juce::uint32 seed, float density, float strength)
    {
        juce::Random rnd ((juce::int64) seed);
        const int n = (int) (f.getHeight() * density);
        for (int i = 0; i < n; ++i)
        {
            const float y = f.getY() + rnd.nextFloat() * f.getHeight(), x = f.getX() + rnd.nextFloat() * f.getWidth() - 30.0f;
            const float len = 20.0f + rnd.nextFloat() * 180.0f;
            g.setColour ((rnd.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha ((0.02f + 0.045f * rnd.nextFloat()) * strength));
            g.fillRect (x, y, len, 1.0f);
        }
        for (int i = 0; i < 3; ++i)
        {
            const float x = f.getX() + rnd.nextFloat() * f.getWidth(), y = f.getY() + rnd.nextFloat() * f.getHeight();
            const float len = 6.0f + rnd.nextFloat() * 30.0f, an = rnd.nextFloat() * 6.28f;
            g.setColour (juce::Colours::black.withAlpha (0.09f * strength));
            g.drawLine (x, y, x + std::cos (an) * len, y + std::sin (an) * len, 0.7f);
            g.setColour (juce::Colours::white.withAlpha (0.35f * strength));
            g.drawLine (x + 0.7f, y + 0.7f, x + std::cos (an) * len + 0.7f, y + std::sin (an) * len + 0.7f, 0.6f);
        }
    }

    // the dark frame everything sits in
    inline void chassis (juce::Graphics& g, juce::Rectangle<float> r, juce::uint32 seed = 4711)
    {
        g.setGradientFill (juce::ColourGradient (frameHi, 0, r.getY(), frameLo, 0, r.getBottom(), false));
        g.fillRect (r);
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (r.toNearestInt());
        brushed (g, r, seed, 4.0f, 0.75f);
    }

    // a brushed silver plate, its title engraved at the top right
    inline void plate (juce::Graphics& g, juce::Rectangle<float> f, const juce::String& title = {}, juce::uint32 seed = 1)
    {
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillRoundedRectangle (f.expanded (0.8f).translated (0.0f, 1.2f), 5.0f);
        g.setGradientFill (juce::ColourGradient (plateHi, f.getX(), f.getY(), plateLo, f.getX(), f.getBottom(), false));
        g.fillRoundedRectangle (f, 4.0f);
        {
            juce::Graphics::ScopedSaveState ss (g);
            juce::Path clip;
            clip.addRoundedRectangle (f, 4.0f);
            g.reduceClipRegion (clip);
            brushed (g, f, seed, 2.4f, 1.0f);
            g.setColour (juce::Colours::white.withAlpha (0.75f));
            g.fillRect (f.getX(), f.getY(), f.getWidth(), 1.3f);
            g.setColour (juce::Colours::black.withAlpha (0.22f));
            g.fillRect (f.getX(), f.getBottom() - 1.5f, f.getWidth(), 1.5f);
        }
        g.setColour (edge);
        g.drawRoundedRectangle (f.reduced (0.5f), 4.0f, 1.0f);
        if (title.isNotEmpty())
        {
            g.setColour (textDim);
            g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
            g.drawText (title, f.reduced (8.0f, 4.0f), juce::Justification::topRight, true);
        }
    }

    // a CRT screen: the glass, the scan lines and the shine on its upper half
    inline void crtGlass (juce::Graphics& g, juce::Rectangle<float> r, float corner = 3.0f)
    {
        g.setColour (juce::Colour (0xff0a0f12));
        g.fillRoundedRectangle (r, corner + 1.0f);
        auto in = r.reduced (1.5f);
        g.setGradientFill (juce::ColourGradient (crtCentre, in.getCentreX(), in.getCentreY(), crtEdge, in.getX(), in.getY(), true));
        g.fillRoundedRectangle (in, corner);
        {
            juce::Graphics::ScopedSaveState ss (g);
            juce::Path clip;
            clip.addRoundedRectangle (in, corner);
            g.reduceClipRegion (clip);
            g.setColour (juce::Colours::black.withAlpha (0.16f));
            for (float y = in.getY() + 1.0f; y < in.getBottom(); y += 3.0f)
                g.fillRect (in.getX(), y, in.getWidth(), 1.0f);
            g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.10f), 0, in.getY(),
                                                     juce::Colours::transparentWhite, 0, in.getY() + in.getHeight() * 0.45f, false));
            g.fillRect (in);
        }
        g.setColour (juce::Colours::white.withAlpha (0.18f));
        g.drawLine (r.getX() + corner, r.getBottom() + 0.5f, r.getRight() - corner, r.getBottom() + 0.5f, 1.0f);
    }

    // text on the glass: a dark ink shadow and a little bloom
    inline void glowText (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, juce::Justification j,
                          juce::Colour c, float size, bool bold = false)
    {
        g.setFont (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
        g.setColour (crtInk.withAlpha (0.45f * c.getFloatAlpha()));
        for (auto d : { juce::Point<float> (0.0f, 1.0f), juce::Point<float> (0.8f, 1.2f), juce::Point<float> (-0.6f, 0.9f) })
            g.drawText (t, r.translated (d.x, d.y), j, true);
        g.setColour (c.withAlpha (0.25f * c.getFloatAlpha()));
        for (auto d : { juce::Point<float> (-1, 0), juce::Point<float> (1, 0) })
            g.drawText (t, r.translated (d.x, d.y), j, true);
        g.setColour (c);
        g.drawText (t, r, j, true);
    }

    // a trace on the glass: a soft halo under a bright line
    inline void glowPath (juce::Graphics& g, const juce::Path& p, juce::Colour c, float thick)
    {
        g.setColour (accent.withAlpha (0.25f * c.getFloatAlpha()));
        g.strokePath (p, juce::PathStrokeType (thick + 2.0f));
        g.setColour (c);
        g.strokePath (p, juce::PathStrokeType (thick));
    }

    // engraved lettering on a plate
    inline void engraved (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, juce::Justification j,
                          float size, bool bold = true, juce::Colour c = navy)
    {
        g.setFont (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
        g.setColour (juce::Colours::white.withAlpha (0.45f));
        g.drawText (t, r.translated (0.0f, 1.0f), j, true);
        g.setColour (c);
        g.drawText (t, r, j, true);
    }

    // a dark metal button, lit (on) in its colour
    inline void button (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& label, bool on,
                        bool over = false, bool down = false, bool enabled = true, juce::Colour lit = accent, float fontSize = 11.5f)
    {
        r = r.reduced (0.5f);
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillRoundedRectangle (r.translated (0.0f, 1.0f), 3.5f);
        if (on)
            g.setGradientFill (juce::ColourGradient (lit.brighter (0.5f), 0, r.getY(), lit.darker (0.55f), 0, r.getBottom(), false));
        else
            g.setGradientFill (juce::ColourGradient (juce::Colour (down ? 0xff20292f : (over ? 0xff46545e : 0xff3a4750)), 0, r.getY(),
                                                     juce::Colour (down ? 0xff161d22 : 0xff1f282e), 0, r.getBottom(), false));
        g.fillRoundedRectangle (r.withTrimmedBottom (1.0f), 3.5f);
        g.setColour (juce::Colours::white.withAlpha (on ? 0.5f : 0.14f));
        g.drawLine (r.getX() + 3.0f, r.getY() + 1.0f, r.getRight() - 3.0f, r.getY() + 1.0f, 1.0f);
        g.setColour (juce::Colour (0xff0a0f12));
        g.drawRoundedRectangle (r.withTrimmedBottom (1.0f), 3.5f, 1.0f);
        if (label.isNotEmpty())
        {
            g.setFont (juce::FontOptions (fontSize, juce::Font::bold));
            g.setColour (! enabled ? keyText.withAlpha (0.35f) : on ? navy : keyText);
            g.drawText (label, r.withTrimmedBottom (1.0f), juce::Justification::centred, true);
        }
    }

    // a machined knob with its lit arc (the knob part of a rotary slider)
    inline void knob (juce::Graphics& g, juce::Rectangle<float> area, float a0, float a1, float pos, bool bipolar, bool enabled = true,
                      juce::Colour led = accent)
    {
        const auto r = area.reduced (6.0f);
        const float rad = juce::jmin (r.getWidth(), r.getHeight()) * 0.5f;
        if (rad < 4.0f) return;
        const auto c = r.getCentre();
        const float a = a0 + pos * (a1 - a0);
        const float tr = rad - 2.0f;
        juce::Path track;
        track.addCentredArc (c.x, c.y, tr, tr, 0, a0, a1, true);
        g.setColour (juce::Colours::white.withAlpha (0.35f));
        g.strokePath (track, juce::PathStrokeType (5.6f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
        g.setColour (juce::Colour (0xff0b1114));
        g.strokePath (track, juce::PathStrokeType (4.2f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
        const float from = bipolar ? a0 + 0.5f * (a1 - a0) : a0;
        juce::Path val;
        val.addCentredArc (c.x, c.y, tr, tr, 0, juce::jmin (from, a), juce::jmax (from, a), true);
        const auto lc = enabled ? led : juce::Colour (0xff6a7a84);
        g.setColour (lc.withAlpha (0.25f));
        g.strokePath (val, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
        g.setColour (lc);
        g.strokePath (val, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));

        const float kr = rad * 0.72f;
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillEllipse (c.x - kr - 0.5f, c.y - kr + 2.0f, 2 * kr + 1.0f, 2 * kr + 1.5f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff6d7b84), c.x - kr * 0.6f, c.y - kr * 0.8f, juce::Colour (0xff141b1f),
                                                 c.x + kr * 0.7f, c.y + kr, false));
        g.fillEllipse (c.x - kr, c.y - kr, 2 * kr, 2 * kr);
        g.setColour (juce::Colour (0xff0a0f12));
        g.drawEllipse (c.x - kr, c.y - kr, 2 * kr, 2 * kr, 1.0f);
        const int notches = kr > 14.0f ? 28 : 18;
        for (int i = 0; i < notches; ++i)
        {
            const float na = a + juce::MathConstants<float>::twoPi * (float) i / (float) notches;
            const float sx = std::sin (na), cy2 = -std::cos (na);
            g.setColour (juce::Colours::white.withAlpha (0.10f + 0.16f * juce::jmax (0.0f, -(sx + cy2) * 0.7f)));
            g.drawLine (c.x + sx * kr * 0.80f, c.y + cy2 * kr * 0.80f, c.x + sx * kr * 0.97f, c.y + cy2 * kr * 0.97f, 1.0f);
        }
        const float cr = kr * 0.66f;
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff3f7f9), c.x - cr * 0.5f, c.y - cr * 0.7f, juce::Colour (0xff8b9ca5),
                                                 c.x + cr * 0.6f, c.y + cr, false));
        g.fillEllipse (c.x - cr, c.y - cr, 2 * cr, 2 * cr);
        g.setColour (juce::Colour (0xff222b30));
        g.drawEllipse (c.x - cr, c.y - cr, 2 * cr, 2 * cr, 0.8f);
        juce::Path p;
        p.addRoundedRectangle (-1.5f, -kr * 0.98f, 3.0f, kr * 0.62f, 1.2f);
        const auto tf = juce::AffineTransform::rotation (a).translated (c.x, c.y);
        g.setColour (juce::Colour (0xff0a0f12));
        g.fillPath (p, tf);
        juce::Path p2;
        p2.addRoundedRectangle (-0.7f, -kr * 0.94f, 1.4f, kr * 0.54f, 0.6f);
        g.setColour (enabled ? led : juce::Colours::lightgrey);
        g.fillPath (p2, tf);
    }

    //==========================================================================
    // the whole look for juce's own widgets: knobs, faders, menus, buttons on silver plates
    struct LookAndFeel : public juce::LookAndFeel_V4
    {
        LookAndFeel()
        {
            setColour (juce::ComboBox::backgroundColourId, crtEdge);
            setColour (juce::ComboBox::textColourId, phosphor);
            setColour (juce::ComboBox::outlineColourId, line);
            setColour (juce::ComboBox::arrowColourId, accent);
            setColour (juce::PopupMenu::backgroundColourId, popup);
            setColour (juce::PopupMenu::textColourId, phosphor);
            setColour (juce::PopupMenu::headerTextColourId, accent);
            setColour (juce::PopupMenu::highlightedBackgroundColourId, accentDeep);
            setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
            setColour (juce::Label::textColourId, navy);
            setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3a4750));
            setColour (juce::TextButton::textColourOffId, keyText);
            setColour (juce::TextButton::textColourOnId, navy);
            setColour (juce::ToggleButton::textColourId, navy);
            setColour (juce::ToggleButton::tickColourId, accent);
            setColour (juce::Slider::textBoxTextColourId, navy);
            setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
            setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
            setColour (juce::TooltipWindow::backgroundColourId, popup);
            setColour (juce::TooltipWindow::textColourId, phosphor);
            setColour (juce::TooltipWindow::outlineColourId, accentDeep);
            setColour (juce::TextEditor::backgroundColourId, crtEdge);
            setColour (juce::TextEditor::textColourId, phosphor);
            setColour (juce::TextEditor::highlightColourId, accentDeep);
            setColour (juce::BubbleComponent::backgroundColourId, popup);
            setColour (juce::BubbleComponent::outlineColourId, accentDeep);
            setColour (juce::AlertWindow::backgroundColourId, juce::Colour (0xff2a343a));
            setColour (juce::AlertWindow::textColourId, keyText);
        }

        void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
        {
            const auto range = s.getRange();
            const bool bipolar = range.getStart() < 0.0 && range.getEnd() > 0.0 && std::abs (range.getStart() + range.getEnd()) < 1.0e-6 * range.getLength();
            juce::Colour led = accent;   // (a slider's "led" property: a colour of its own)
            if (s.getProperties().contains ("led"))
                led = juce::Colour ((juce::uint32) (juce::int64) s.getProperties()["led"]);
            knob (g, juce::Rectangle<int> (x, y, w, h).toFloat(), a0, a1, pos, bipolar, s.isEnabled(), led);
        }

        void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                               juce::Slider::SliderStyle st, juce::Slider& s) override
        {
            const bool vert = st == juce::Slider::LinearVertical;
            const auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
            auto slot = vert ? juce::Rectangle<float> (r.getCentreX() - 2.5f, r.getY() - 3.0f, 5.0f, r.getHeight() + 6.0f)
                             : juce::Rectangle<float> (r.getX() - 3.0f, r.getCentreY() - 2.5f, r.getWidth() + 6.0f, 5.0f);
            g.setColour (juce::Colour (0xff0b1114));
            g.fillRoundedRectangle (slot, 2.5f);
            g.setColour (juce::Colours::white.withAlpha (0.45f));
            g.drawRoundedRectangle (slot.expanded (0.6f), 3.0f, 0.8f);
            auto cap = vert ? juce::Rectangle<float> (r.getCentreX() - 8.0f, pos - 5.0f, 16.0f, 10.0f)
                            : juce::Rectangle<float> (pos - 5.0f, r.getCentreY() - 8.0f, 10.0f, 16.0f);
            g.setColour (juce::Colours::black.withAlpha (0.4f));
            g.fillRoundedRectangle (cap.translated (0.0f, 1.5f), 2.0f);
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff66747d), cap.getX(), cap.getY(), juce::Colour (0xff171e22),
                                                     cap.getRight(), cap.getBottom(), false));
            g.fillRoundedRectangle (cap, 2.0f);
            g.setColour (juce::Colour (0xff0a0f12));
            g.drawRoundedRectangle (cap, 2.0f, 0.8f);
            g.setColour (s.isEnabled() ? accent : juce::Colours::lightgrey);
            if (vert) g.fillRect (cap.getX() + 2.0f, cap.getCentreY() - 1.0f, cap.getWidth() - 4.0f, 2.0f);
            else      g.fillRect (cap.getCentreX() - 1.0f, cap.getY() + 2.0f, 2.0f, cap.getHeight() - 4.0f);
        }

        void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
        {
            auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h);
            g.setColour (juce::Colour (0xff0a0f12));
            g.fillRoundedRectangle (r, 3.0f);
            g.setGradientFill (juce::ColourGradient (crtCentre.darker (0.25f), r.getCentreX(), r.getCentreY(), crtEdge, 0, 0, true));
            g.fillRoundedRectangle (r.reduced (1.2f), 2.5f);
            g.setColour (juce::Colours::white.withAlpha (0.16f));
            g.drawLine (2.0f, (float) h - 0.5f, (float) w - 2.0f, (float) h - 0.5f, 1.0f);
            juce::Path a;
            a.addTriangle ((float) w - 12, (float) h * 0.38f, (float) w - 4, (float) h * 0.38f, (float) w - 8, (float) h * 0.66f);
            g.setColour (box.isEnabled() ? phosphor : juce::Colour (0xff6a7a84));
            g.fillPath (a);
        }
        juce::Font getComboBoxFont (juce::ComboBox&) override { return juce::Font (juce::FontOptions (12.0f)); }

        void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
        {
            const auto lit = b.findColour (juce::TextButton::buttonOnColourId);
            button (g, b.getLocalBounds().toFloat(), {}, b.getToggleState(), over, down, b.isEnabled(),
                    lit.isTransparent() || lit == juce::Colour() ? accent : lit);
        }
        void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
        {
            g.setFont (getTextButtonFont (b, b.getHeight()));
            g.setColour (! b.isEnabled() ? keyText.withAlpha (0.35f) : b.getToggleState() ? navy : keyText);
            g.drawText (b.getButtonText(), b.getLocalBounds().toFloat().withTrimmedBottom (1.0f), juce::Justification::centred, true);
        }
        juce::Font getTextButtonFont (juce::TextButton&, int) override { return juce::Font (juce::FontOptions (11.5f, juce::Font::bold)); }
        juce::Font getLabelFont (juce::Label&) override { return juce::Font (juce::FontOptions (11.5f, juce::Font::bold)); }
    };
}
