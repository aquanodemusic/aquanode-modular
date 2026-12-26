#include "PluginEditor.h"

namespace phrasemaker
{
    namespace
    {
        constexpr int kWidth = 1180, kHeight = 780;

        juce::Font serif (float size, bool italic = true)
        {
            return juce::Font (juce::FontOptions (juce::Font::getDefaultSerifFontName(), size, italic ? juce::Font::italic : juce::Font::plain));
        }
        juce::Font sans (float size, bool bold = false)
        {
            return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
        }

        // a soft ink stroke: a few widening, fading passes
        void inkStroke (juce::Graphics& g, const juce::Path& p, juce::Colour c, float width)
        {
            for (int k = 3; k >= 0; --k)
            {
                g.setColour (c.withMultipliedAlpha (k == 0 ? 1.0f : 0.12f));
                g.strokePath (p, juce::PathStrokeType (width + (float) k * 2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
        }

        // a blot of ink that bleeds out into the paper
        void inkBlot (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c)
        {
            juce::ColourGradient grad (c, r.getCentreX(), r.getCentreY(), c.withAlpha (0.0f),
                                       r.getCentreX() + r.getWidth() * 0.6f, r.getCentreY() + r.getHeight() * 0.6f, true);
            g.setGradientFill (grad);
            g.fillEllipse (r.expanded (r.getWidth() * 0.15f, r.getHeight() * 0.15f));
        }
    }

    //==========================================================================
    InkLookAndFeel::InkLookAndFeel()
    {
        setColour (juce::ComboBox::textColourId, ink::deep);
        setColour (juce::ComboBox::arrowColourId, ink::blue);
        setColour (juce::PopupMenu::backgroundColourId, ink::paper);
        setColour (juce::PopupMenu::textColourId, ink::deep);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, ink::faint);
        setColour (juce::PopupMenu::highlightedTextColourId, ink::deep);
        setColour (juce::PopupMenu::headerTextColourId, ink::blue);
        setColour (juce::TextButton::textColourOffId, ink::deep);
        setColour (juce::TextButton::textColourOnId, ink::paper);
        setColour (juce::ToggleButton::textColourId, ink::deep);
        setColour (juce::Label::textColourId, ink::deep);
        setColour (juce::TooltipWindow::backgroundColourId, ink::paper);
        setColour (juce::TooltipWindow::textColourId, ink::deep);
        setColour (juce::TooltipWindow::outlineColourId, ink::blue);
    }

    void InkLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
    {
        auto r = b.getLocalBounds().toFloat().reduced (1.0f);
        const bool on = b.getToggleState();
        const bool big = b.getProperties().getWithDefault ("big", false);
        if (big && on)
        {
            // playing: ink still spreading under the button
            inkBlot (g, r.expanded (4.0f, 2.0f), ink::wash.withAlpha (0.55f));
            juce::ColourGradient grad (ink::deep, r.getX(), r.getY(), ink::blue, r.getRight(), r.getBottom(), false);
            g.setGradientFill (grad);
            g.fillRoundedRectangle (r, r.getHeight() * 0.42f);
        }
        else if (on || big)
        {
            juce::ColourGradient grad (ink::blue.withAlpha (big ? 0.95f : 0.85f), r.getX(), r.getY(),
                                       ink::deep, r.getRight(), r.getBottom(), false);
            g.setGradientFill (grad);
            g.fillRoundedRectangle (r, r.getHeight() * 0.42f);
        }
        else
        {
            g.setColour (ink::paper.withAlpha (0.65f));
            g.fillRoundedRectangle (r, r.getHeight() * 0.42f);
        }
        if (over || down)
        {
            g.setColour (ink::wash.withAlpha (down ? 0.35f : 0.18f));
            g.fillRoundedRectangle (r, r.getHeight() * 0.42f);
        }
        juce::Path p;
        p.addRoundedRectangle (r, r.getHeight() * 0.42f);
        g.setColour (ink::deep.withAlpha (b.isEnabled() ? 0.8f : 0.3f));
        g.strokePath (p, juce::PathStrokeType (1.1f));
    }

    void InkLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
    {
        const bool light = b.getToggleState() || (bool) b.getProperties().getWithDefault ("big", false);
        g.setColour ((light ? ink::paper : ink::deep).withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.4f));
        g.setFont (getTextButtonFont (b, b.getHeight()));
        g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (3, 0), juce::Justification::centred, 1, 0.7f);
    }

    juce::Font InkLookAndFeel::getTextButtonFont (juce::TextButton& b, int h)
    {
        if ((bool) b.getProperties().getWithDefault ("big", false)) return sans (juce::jmin (16.0f, h * 0.48f), true);
        return sans (juce::jmin (11.5f, h * 0.55f), true);
    }

    void InkLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool)
    {
        auto r = b.getLocalBounds().toFloat();
        auto box = r.removeFromLeft (r.getHeight()).reduced (4.0f);
        g.setColour (ink::paper.withAlpha (0.7f));
        g.fillEllipse (box);
        g.setColour (ink::deep.withAlpha (over ? 1.0f : 0.8f));
        g.drawEllipse (box, 1.2f);
        if (b.getToggleState()) inkBlot (g, box.reduced (2.0f), ink::blue);
        g.setColour (ink::deep);
        g.setFont (sans (12.5f, true));
        g.drawText (b.getButtonText(), r.reduced (2.0f, 0.0f), juce::Justification::centredLeft);
    }

    void InkLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
    {
        auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
        g.setColour (ink::paper.withAlpha (0.7f));
        g.fillRoundedRectangle (r, 5.0f);
        juce::Path under;
        under.startNewSubPath (r.getX() + 3, r.getBottom() - 1.5f);
        under.quadraticTo (r.getCentreX(), r.getBottom() - 0.2f, r.getRight() - 3, r.getBottom() - 2.0f);
        g.setColour (ink::deep.withAlpha (box.isEnabled() ? 0.75f : 0.3f));
        g.strokePath (under, juce::PathStrokeType (1.3f));
        juce::Path arrow;
        const float ax = (float) w - 11.0f, ay = (float) h * 0.5f;
        arrow.addTriangle (ax - 3.5f, ay - 2.0f, ax + 3.5f, ay - 2.0f, ax, ay + 2.5f);
        g.setColour (ink::blue);
        g.fillPath (arrow);
    }

    juce::Font InkLookAndFeel::getComboBoxFont (juce::ComboBox& b) { return sans (juce::jmin (13.0f, b.getHeight() * 0.6f)); }

    void InkLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
    {
        label.setBounds (3, 0, box.getWidth() - 18, box.getHeight());
        label.setFont (getComboBoxFont (box));
    }

    void InkLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                           juce::Slider::SliderStyle, juce::Slider& s)
    {
        const float cy = (float) y + (float) h * 0.5f;
        const bool centred = s.getProperties().getWithDefault ("centred", false);
        g.setColour (ink::faint);
        g.fillRoundedRectangle ((float) x, cy - 1.5f, (float) w, 3.0f, 1.5f);
        const float from = centred ? (float) x + (float) w * 0.5f : (float) x;
        juce::ColourGradient grad (ink::wash.withAlpha (0.4f), from, cy, ink::deep, pos, cy, false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (juce::jmin (from, pos), cy - 2.0f, std::abs (pos - from), 4.0f, 2.0f);
        inkBlot (g, juce::Rectangle<float> (pos - 6.0f, cy - 6.0f, 12.0f, 12.0f), ink::deep);
    }

    void InkLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
    {
        g.fillAll (ink::paper);
        juce::ColourGradient grad (ink::faint.withAlpha (0.35f), 0, 0, ink::paper.withAlpha (0.0f), 0, (float) h, false);
        g.setGradientFill (grad);
        g.fillRect (0, 0, w, h);
        g.setColour (ink::deep.withAlpha (0.6f));
        g.drawRect (0, 0, w, h, 1);
    }

    juce::Font InkLookAndFeel::getPopupMenuFont() { return sans (14.0f); }

    //==========================================================================
    LaneRow::LaneRow (PhraseMakerEditor& owner, int index) : ed (owner), idx (index)
    {
        source.addItemList (sourceNames(), 1);
        source.setTooltip ("Where the lane's sound comes from: a sample of yours, any synth of the app, one you choose, "
                           "a drum pattern on a kit, or chords from a MIDI Bloom in front of a synth");
        source.onChange = [this] { ed.proc.setLaneSource (idx, (Source) (source.getSelectedItemIndex())); };
        addAndMakeVisible (source);

        synth.setTooltip ("The synth, plugin, module or drum kit this lane renders (Any: a new one every time)");
        synth.onClick = [this] { chooseSynth(); };
        load.setTooltip ("Load a sample into this lane");
        load.onClick = [this] { chooseFile(); };
        render.setTooltip ("Render a new sound for this lane alone (a new place in the phrase too)");
        render.onClick = [this] { ed.proc.renderLane (idx); };
        open.setTooltip ("Open the synth this lane was rendered with: change it (the keys play it while it is open), "
                         "close it, and RENDER records it as it is now. LIVE SYNTHS plays it live, as you change it");
        open.onClick = [this] { ed.openLaneSynth (idx); };
        lock.setClickingTogglesState (true);
        lock.setTooltip ("Keep this lane's sound when GENERATE renders the others");
        lock.onClick = [this] { ed.proc.locks[(size_t) idx] = lock.getToggleState(); };
        mute.setClickingTogglesState (true);
        mute.onClick = [this] { ed.proc.mutes[(size_t) idx] = mute.getToggleState(); };
        solo.setClickingTogglesState (true);
        solo.onClick = [this] { ed.proc.solos[(size_t) idx] = solo.getToggleState(); };
        for (auto* b : { &synth, &load, &render, &open, &lock, &mute, &solo }) addAndMakeVisible (b);

        gain.setSliderStyle (juce::Slider::LinearHorizontal);
        gain.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        gain.setRange (0.0, 1.5);
        gain.setValue (ed.proc.gains[(size_t) idx].load(), juce::dontSendNotification);
        gain.setDoubleClickReturnValue (true, 0.8);
        gain.setTooltip ("Level");
        gain.onValueChange = [this] { ed.proc.gains[(size_t) idx] = (float) gain.getValue(); };
        pan.setSliderStyle (juce::Slider::LinearHorizontal);
        pan.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        pan.setRange (-1.0, 1.0);
        pan.setValue (ed.proc.pans[(size_t) idx].load(), juce::dontSendNotification);
        pan.setDoubleClickReturnValue (true, 0.0);
        pan.getProperties().set ("centred", true);
        pan.setTooltip ("Pan");
        pan.onValueChange = [this] { ed.proc.pans[(size_t) idx] = (float) pan.getValue(); };
        addAndMakeVisible (gain);
        addAndMakeVisible (pan);
    }

    void LaneRow::refresh (const Lane& l)
    {
        shown = l;
        source.setSelectedItemIndex ((int) l.source, juce::dontSendNotification);
        const bool sample = l.source == Source::Sample;
        synth.setButtonText (sample ? (l.name.isNotEmpty() ? l.name : juce::String ("(no sample)"))
                                    : l.synth.isEmpty() ? (l.name.isNotEmpty() ? "Any: " + l.name : juce::String ("Any"))
                                                        : choiceName (l.synth));
        synth.setEnabled (! sample);
        render.setEnabled (! sample);
        const bool has = ! sample && ed.proc.hasSynth (idx);
        open.setEnabled (has);
        const bool edited = has && ed.proc.isSynthEdited (idx);
        render.setButtonText (edited ? "RENDER*" : "RENDER");
        render.setTooltip (edited ? "Render this lane again with its opened and changed synth (a new place in the phrase too). "
                                    "Choosing another synth forgets the changes"
                                  : "Render a new sound for this lane alone (a new place in the phrase too)");
        lock.setToggleState (ed.proc.locks[(size_t) idx].load(), juce::dontSendNotification);
        mute.setToggleState (ed.proc.mutes[(size_t) idx].load(), juce::dontSendNotification);
        solo.setToggleState (ed.proc.solos[(size_t) idx].load(), juce::dontSendNotification);
        gain.setValue (ed.proc.gains[(size_t) idx].load(), juce::dontSendNotification);
        pan.setValue (ed.proc.pans[(size_t) idx].load(), juce::dontSendNotification);
        repaint();
    }

    void LaneRow::resized()
    {
        auto r = getLocalBounds().reduced (0, juce::jmax (1, (getHeight() - 22) / 2));
        r.removeFromLeft (26);   // the number
        source.setBounds (r.removeFromLeft (108).reduced (2, 0));
        synth.setBounds (r.removeFromLeft (140).reduced (2, 0));
        load.setBounds (r.removeFromLeft (44).reduced (2, 0));
        render.setBounds (r.removeFromLeft (58).reduced (2, 0));
        open.setBounds (r.removeFromLeft (44).reduced (2, 0));
        lock.setBounds (r.removeFromLeft (44).reduced (2, 0));
        mute.setBounds (r.removeFromLeft (24).reduced (2, 0));
        solo.setBounds (r.removeFromLeft (24).reduced (2, 0));
        gain.setBounds (r.removeFromLeft (62).reduced (2, 0));
        pan.setBounds (r.removeFromLeft (44).reduced (2, 0));
        shapeArea = r.removeFromRight (96).withY (0).withHeight (getHeight());
        phraseArea = r.reduced (6, 0).withY (2).withHeight (getHeight() - 4);
    }

    void LaneRow::paint (juce::Graphics& g)
    {
        auto& p = ed.proc;
        // the number, in ink
        g.setColour (ink::deep.withAlpha (0.85f));
        g.setFont (serif (juce::jmin (17.0f, getHeight() * 0.7f)));
        g.drawText (juce::String (idx + 1), 0, 0, 24, getHeight(), juce::Justification::centred);

        // the phrase: every event a stroke of ink, louder ones darker
        auto pa = phraseArea.toFloat();
        juce::ColourGradient wash (ink::faint.withAlpha (0.18f), pa.getX(), pa.getY(), ink::paper.withAlpha (0.0f), pa.getRight(), pa.getBottom(), false);
        g.setGradientFill (wash);
        g.fillRoundedRectangle (pa, 4.0f);
        const auto s = p.settings();
        const double loop = s.loopBeats();
        g.setColour (ink::faint.withAlpha (0.6f));
        for (int b = 0; b <= (int) loop; ++b)
        {
            const float x = pa.getX() + pa.getWidth() * (float) (b / loop);
            g.fillRect (x, pa.getY() + (b % 4 == 0 ? 0.0f : pa.getHeight() * 0.35f), b % 4 == 0 ? 1.2f : 0.7f,
                        b % 4 == 0 ? pa.getHeight() : pa.getHeight() * 0.3f);
        }
        const float level = p.laneLevel (idx);
        for (const auto& e : shown.events)
        {
            const float x0 = pa.getX() + pa.getWidth() * (float) (e.beat / loop);
            const float w = juce::jmax (2.0f, pa.getWidth() * (float) (e.length / loop));
            const float hh = pa.getHeight() * (0.3f + 0.6f * juce::jlimit (0.0f, 1.0f, e.gain));
            auto rr = juce::Rectangle<float> (x0, pa.getCentreY() - hh * 0.5f, juce::jmin (w, pa.getRight() - x0), hh);
            const auto& gr = e.grain < (int) shown.grains.size() ? shown.grains[(size_t) e.grain] : Grain {};
            // brighter grains a lighter blue
            const auto c = ink::deep.interpolatedWith (ink::wash, juce::jlimit (0.0f, 1.0f, gr.centroid / 6000.0f));
            juce::ColourGradient eg (c.withAlpha (0.85f), rr.getX(), rr.getCentreY(), c.withAlpha (e.reverse ? 0.9f : 0.15f), rr.getRight(), rr.getCentreY(), false);
            if (e.reverse) eg = juce::ColourGradient (c.withAlpha (0.15f), rr.getX(), rr.getCentreY(), c.withAlpha (0.85f), rr.getRight(), rr.getCentreY(), false);
            g.setGradientFill (eg);
            g.fillRoundedRectangle (rr, juce::jmin (3.0f, rr.getHeight() * 0.3f));
        }
        if (shown.audio == nullptr && shown.events.empty())
        {
            g.setColour (ink::deep.withAlpha (0.35f));
            g.setFont (serif (12.0f));
            g.drawText (shown.source == Source::Sample ? "load a sample" : "nothing rendered yet", phraseArea, juce::Justification::centred);
        }
        // where the phrase is now, and how loud the lane is there
        const double pos = p.playPosition();
        if (pos >= 0.0)
        {
            const double ph = pos - std::floor (pos / loop) * loop;
            const float x = pa.getX() + pa.getWidth() * (float) (ph / loop);
            g.setColour (ink::blue.withAlpha (0.8f));
            g.fillRect (x, pa.getY(), 1.5f, pa.getHeight());
            if (level > 0.01f) inkBlot (g, juce::Rectangle<float> (x - 6.0f, pa.getCentreY() - 6.0f, 12.0f, 12.0f), ink::wash.withAlpha (juce::jmin (0.9f, level)));
        }

        // the lane's filter or shape, handwritten
        g.setColour (ink::deep.withAlpha (shown.shape.kind == 0 ? 0.35f : 0.85f));
        g.setFont (serif (juce::jmin (13.5f, getHeight() * 0.55f)));
        g.drawFittedText (shapeNames()[shown.shape.kind], shapeArea.reduced (4, 0), juce::Justification::centredLeft, 1, 0.8f);

        // a pale rule under the row
        g.setColour (ink::faint.withAlpha (0.5f));
        g.fillRect (0.0f, (float) getHeight() - 0.8f, (float) getWidth(), 0.8f);
    }

    void LaneRow::mouseUp (const juce::MouseEvent& e)
    {
        if (shapeArea.contains (e.getPosition()))
        {
            // the shape: another one, or none
            juce::PopupMenu m;
            for (int k = 0; k < shapeNames().size(); ++k) m.addItem (k + 1, shapeNames()[k], true, k == shown.shape.kind);
            juce::Component::SafePointer<LaneRow> safe (this);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe] (int r)
            {
                if (safe != nullptr && r > 0) safe->ed.proc.setLaneShape (safe->idx, r - 1);
            });
        }
    }

    void LaneRow::chooseSynth()
    {
        juce::PopupMenu m, gens, plugs, mods, drums;
        m.addItem (1, "Any (a new one each render)");
        const auto& cs = choices();
        for (int i = 0; i < (int) cs.size(); ++i)
        {
            const auto& c = cs[(size_t) i];
            auto& sub = c.group == 0 ? gens : c.group == 1 ? plugs : c.group == 2 ? mods : drums;
            sub.addItem (100 + i, c.name, true, c.id == shown.synth);
        }
        m.addSubMenu ("Generators", gens);
        m.addSubMenu ("Plugins", plugs);
        m.addSubMenu ("Modules", mods);
        m.addSubMenu ("Drum Patterns", drums);
        juce::Component::SafePointer<LaneRow> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&synth), [safe] (int r)
        {
            if (safe == nullptr || r <= 0) return;
            const auto& all = choices();
            safe->ed.proc.setLaneSynth (safe->idx, r == 1 ? juce::String() : all[(size_t) (r - 100)].id);
        });
    }

    void LaneRow::chooseFile()
    {
        chooser = std::make_unique<juce::FileChooser> ("Load a sample into lane " + juce::String (idx + 1), juce::File(),
                                                       "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
        juce::Component::SafePointer<LaneRow> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe] (const juce::FileChooser& fc)
        {
            if (safe == nullptr) return;
            std::unique_ptr<juce::InputStream> in;
            juce::String name;
           #if JUCE_ANDROID
            if (auto doc = juce::AndroidDocument::fromDocument (fc.getURLResult()); doc.hasValue())
            {
                in = doc.createInputStream();
                name = doc.getInfo().getName();
            }
           #else
            const auto f = fc.getResult();
            if (f.existsAsFile()) { in = f.createInputStream(); name = f.getFileName(); }
           #endif
            if (in != nullptr)
                safe->ed.proc.loadLaneSample (safe->idx, std::move (in), name.upToLastOccurrenceOf (".", false, false).isNotEmpty()
                                                                           ? name.upToLastOccurrenceOf (".", false, false) : name);
        });
    }

    //==========================================================================
    PhraseMakerEditor::PhraseMakerEditor (PhraseMakerProcessor& p) : AudioProcessorEditor (p), proc (p)
    {
        setLookAndFeel (&lnf);
        const char* comboIds[] = { "lanes", "bars", "root", "scale", "focus", "align", "length", "trigger" };
        const char* comboLabels[] = { "Lanes", "Bars", "Root", "Scale", "Preset Focus", "Alignment", "Render", "Trigger" };
        const char* tips[] = {
            "How many lanes: 12, 16 or 24",
            "How long the phrase is",
            "The key the synth lanes are played in",
            "The scale every rendered note is snapped to",
            "What GENERATE reaches for: anything, mellow piano chords, only your samples, or cozy filtered sounds",
            "How the grains are laid out: equal lengths, multiples of one length, at random, on beats and offbeats, "
            "as clicks and pops, as a drum beat, or as long chords",
            "How long each synth lane is recorded for (faster than real time)",
            "Free: plays with the transport or PLAY. Keys: plays while a key is held, from the top"
        };
        for (int i = 0; i < 8; ++i)
        {
            auto& c = combos[(size_t) i];
            c.label = comboLabels[i];
            if (auto* prm = dynamic_cast<juce::AudioParameterChoice*> (proc.apvts.getParameter (comboIds[i])))
                c.box.addItemList (prm->choices, 1);
            c.box.setTooltip (tips[i]);
            addAndMakeVisible (c.box);
            c.att = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, comboIds[i], c.box);
        }
        const char* knobIds[] = { "density", "whimsy", "swing", "grain", "level" };
        const char* knobLabels[] = { "Density", "Whimsy", "Swing", "Grain Size", "Level" };
        const char* knobTips[] = { "How busy the phrase is", "How often and how far the filters and shapes wander, grains reverse and jump octaves",
                                   "Late sixteenths", "From tiny grains to long pieces of sound (Clicks & Pops keeps them tiny)", "Output level" };
        for (int i = 0; i < 5; ++i)
        {
            auto& k = knobs[(size_t) i];
            k.label = knobLabels[i];
            k.slider.setSliderStyle (juce::Slider::LinearHorizontal);
            k.slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            k.slider.setTooltip (knobTips[i]);
            addAndMakeVisible (k.slider);
            k.att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, knobIds[i], k.slider);
        }
        live.setTooltip ("Live Grains: the grains and filters are played as they go, the filters wandering anew every time round "
                         "(more CPU). Both LIVE buttons off: each lane is bounced into a loop once and played back");
        synthLive.setTooltip ("Live Synths: every lane plays its own synth, live - the phrase sends it the notes it played while it was "
                              "recorded, nothing is rendered or bounced. OPEN a lane to change its synth as it plays (much more CPU). "
                              "Sample lanes play their grains");
        for (auto* b : { &live, &synthLive })
        {
            b->setClickingTogglesState (true);
            addAndMakeVisible (b);
        }
        // one LIVE at a time: turning one on turns the other off (both may be off)
        live.onClick = [this] { if (live.getToggleState()) if (auto* p = proc.apvts.getParameter ("synthlive")) p->setValueNotifyingHost (0.0f); };
        synthLive.onClick = [this] { if (synthLive.getToggleState()) if (auto* p = proc.apvts.getParameter ("live")) p->setValueNotifyingHost (0.0f); };
        play.setClickingTogglesState (true);
        play.getProperties().set ("big", true);
        play.setTooltip ("Play the phrase at the patch's tempo. It also plays along with the patch's Play All "
                         "(or the DAW's transport), and with Trigger set to Keys while a key is held. "
                         "The card's output needs a cable to an Audio Out.");
        addAndMakeVisible (play);
        liveAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "live", live);
        synthLiveAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "synthlive", synthLive);
        playAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "play", play);

        generate.getProperties().set ("big", true);
        generate.setTooltip ("Render every lane that is not locked or a sample, cut them all into grains, and lay out a phrase");
        generate.onClick = [this] { proc.generateAll(); };
        slice.setTooltip ("New grains from the sounds the lanes hold, and a new phrase from them");
        slice.onClick = [this] { proc.reslice(); };
        alignB.setTooltip ("A new phrase from the grains there are");
        alignB.onClick = [this] { proc.realign(); };
        shape.setTooltip ("New whimsical filters and shapes for every lane");
        shape.onClick = [this] { proc.reshape(); };
        stop.setTooltip ("Cancel rendering");
        stop.onClick = [this] { proc.stopRendering(); };
        for (auto* b : { &generate, &slice, &alignB, &shape, &stop }) addAndMakeVisible (b);

        for (int i = 0; i < kMaxLanes; ++i)
            addChildComponent (rows.add (new LaneRow (*this, i)));

        setSize (kWidth, kHeight);
        timerCallback();
        startTimerHz (30);
    }

    PhraseMakerEditor::~PhraseMakerEditor()
    {
        stopTimer();
        closeLaneSynth (false);
        setLookAndFeel (nullptr);
    }

    void PhraseMakerEditor::makeBackdrop()
    {
        // paper, with pools of blue washed into it and blurred out like wet ink
        const int w = getWidth(), h = getHeight();
        if (w <= 0 || h <= 0) return;
        const int sw = juce::jmax (8, w / 4), sh = juce::jmax (8, h / 4);
        juce::Image small (juce::Image::ARGB, sw, sh, true);
        {
            juce::Graphics g (small);
            g.fillAll (ink::paper);
            juce::Random r (2718);
            for (int i = 0; i < 14; ++i)
            {
                const float cx = r.nextFloat() * sw, cy = r.nextFloat() * sh;
                const float rad = (0.12f + 0.3f * r.nextFloat()) * (float) sw;
                const auto c = (i % 3 == 0 ? ink::wash : i % 3 == 1 ? ink::faint : ink::blue).withAlpha (0.16f + 0.18f * r.nextFloat());
                juce::ColourGradient grad (c, cx, cy, c.withAlpha (0.0f), cx + rad, cy, true);
                g.setGradientFill (grad);
                g.fillEllipse (cx - rad, cy - rad * 0.7f, rad * 2.0f, rad * 1.4f);
            }
            // two pools of deep ink run in from the corners
            for (auto corner : { juce::Point<float> (0.0f, (float) sh), juce::Point<float> ((float) sw, 0.0f) })
            {
                juce::ColourGradient pool (ink::deep.withAlpha (0.35f), corner.x, corner.y, ink::deep.withAlpha (0.0f),
                                           corner.x + (float) sw * 0.28f, corner.y, true);
                g.setGradientFill (pool);
                g.fillEllipse (corner.x - (float) sw * 0.3f, corner.y - (float) sh * 0.3f, (float) sw * 0.6f, (float) sh * 0.6f);
            }
            // a deep fade across the top, where the title is
            juce::ColourGradient top (ink::blue.withAlpha (0.22f), 0, 0, ink::paper.withAlpha (0.0f), 0, (float) sh * 0.25f, false);
            g.setGradientFill (top);
            g.fillRect (0, 0, sw, sh / 4);
        }
        juce::ImageConvolutionKernel k (9);
        k.createGaussianBlur (3.5f);
        k.applyToImage (small, small, small.getBounds());
        k.applyToImage (small, small, small.getBounds());
        backdrop = juce::Image (juce::Image::RGB, w, h, true);
        juce::Graphics g (backdrop);
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (small, backdrop.getBounds().toFloat());
        // the paper's grain
        juce::Random r (99);
        for (int i = 0; i < w * h / 90; ++i)
        {
            g.setColour ((r.nextBool() ? ink::deep : ink::paper2).withAlpha (0.035f + 0.04f * r.nextFloat()));
            g.fillRect ((float) r.nextInt (w), (float) r.nextInt (h), 1.0f, 1.0f);
        }
    }

    void PhraseMakerEditor::paint (juce::Graphics& g)
    {
        if (backdrop.isNull() || backdrop.getWidth() != getWidth()) makeBackdrop();
        g.drawImageAt (backdrop, 0, 0);

        // the title, written in ink
        g.setFont (serif (36.0f));
        g.setColour (ink::deep);
        g.drawText ("Phrase Maker", 24, 8, 300, 46, juce::Justification::centredLeft);
        juce::Path stroke;
        stroke.startNewSubPath (26.0f, 52.0f);
        stroke.cubicTo (90.0f, 57.0f, 170.0f, 47.0f, 252.0f, 53.0f);
        inkStroke (g, stroke, ink::blue.withAlpha (0.8f), 1.6f);
        g.setFont (serif (13.5f));
        g.setColour (ink::blue);
        g.drawText ("grains of sound, laid out in ink", 270, 26, 260, 20, juce::Justification::centredLeft);

        // the controls' names
        g.setFont (sans (10.5f, true));
        g.setColour (ink::deep.withAlpha (0.7f));
        for (auto& c : combos)
            g.drawText (c.label.toUpperCase(), c.box.getX() + 2, c.box.getY() - 14, c.box.getWidth() + 40, 13, juce::Justification::left);
        for (auto& k : knobs)
            g.drawText (k.label.toUpperCase(), k.slider.getX() + 2, k.slider.getY() - 11, k.slider.getWidth(), 12, juce::Justification::left);

        // the status, and the lanes' paper
        g.setFont (serif (14.0f));
        g.setColour (ink::deep);
        g.drawFittedText (proc.statusText(), statusArea, juce::Justification::centredLeft, 1);
        auto la = lanesArea.toFloat().expanded (6.0f, 4.0f);
        g.setColour (ink::paper.withAlpha (0.55f));
        g.fillRoundedRectangle (la, 10.0f);
        juce::Path edge;
        edge.addRoundedRectangle (la, 10.0f);
        g.setColour (ink::deep.withAlpha (0.35f));
        g.strokePath (edge, juce::PathStrokeType (1.0f));
    }

    void PhraseMakerEditor::paintOverChildren (juce::Graphics& g)
    {
        // "this lane is rendering": the row under a rising tide of ink
        const int count = proc.laneCount();
        for (int i = 0; i < count; ++i)
        {
            const int st = proc.laneState (i);
            if (st == PhraseMakerProcessor::idle) continue;
            auto r = rows[i]->getBounds().toFloat().reduced (1.0f);
            if (st == PhraseMakerProcessor::rendering)
            {
                const float prog = proc.renderProgress();
                g.setColour (ink::paper.withAlpha (0.92f));
                g.fillRoundedRectangle (r, 6.0f);
                // the tide: a wave of ink as far as the render has come
                juce::Path tide;
                const float right = r.getX() + r.getWidth() * prog;
                tide.startNewSubPath (r.getX(), r.getBottom());
                for (float x = r.getX(); x <= right; x += 4.0f)
                {
                    const float y = r.getY() + r.getHeight() * (0.35f + 0.2f * std::sin (x * 0.035f + animation * 3.0f)
                                                                       + 0.1f * std::sin (x * 0.011f - animation * 1.7f));
                    tide.lineTo (x, y);
                }
                tide.lineTo (right, r.getBottom());
                tide.closeSubPath();
                juce::ColourGradient grad (ink::wash.withAlpha (0.25f), r.getX(), r.getY(), ink::blue.withAlpha (0.75f), right, r.getBottom(), false);
                g.setGradientFill (grad);
                g.fillPath (tide);
                inkBlot (g, juce::Rectangle<float> (right - 9.0f, r.getCentreY() - 9.0f, 18.0f, 18.0f), ink::deep.withAlpha (0.8f));
                g.setColour (ink::deep);
                g.setFont (serif (juce::jmin (15.0f, r.getHeight() * 0.62f)));
                g.drawText ("lane " + juce::String (i + 1) + " is rendering  -  " + juce::String (juce::roundToInt (prog * 100.0f)) + " %",
                            r.reduced (34.0f, 0.0f), juce::Justification::centredLeft);
            }
            else
            {
                g.setColour (ink::paper.withAlpha (0.6f));
                g.fillRoundedRectangle (r, 6.0f);
                g.setColour (ink::blue.withAlpha (0.6f + 0.3f * std::sin (animation * 4.0f + i)));
                g.setFont (serif (juce::jmin (13.0f, r.getHeight() * 0.6f)));
                g.drawText (st == PhraseMakerProcessor::queued ? "waiting to render..." : "cutting into grains...",
                            r.reduced (34.0f, 0.0f), juce::Justification::centredRight);
            }
        }
    }

    void PhraseMakerEditor::resized()
    {
        backdrop = {};
        // the buttons, top right
        auto top = juce::Rectangle<int> (getWidth() - 594, 14, 574, 40);
        play.setBounds (top.removeFromRight (112));
        top.removeFromRight (10);
        generate.setBounds (top.removeFromRight (150));
        top.removeFromRight (10);
        for (auto* b : { &stop, &shape, &alignB, &slice })
            b->setBounds (top.removeFromRight (66).reduced (3, 6));

        // the choices
        const int widths[] = { 64, 56, 58, 150, 170, 150, 74, 74 };
        int x = 24;
        for (int i = 0; i < 8; ++i)
        {
            combos[(size_t) i].box.setBounds (x, 80, widths[i], 24);
            x += widths[i] + 14;
        }
        // the macros
        x = 24;
        for (auto& k : knobs)
        {
            k.slider.setBounds (x, 124, 140, 20);
            x += 158;
        }
        live.setBounds (x, 119, 112, 28);
        synthLive.setBounds (x + 118, 119, 112, 28);
        if (panel != nullptr) panel->setBounds (getLocalBounds().withTrimmedTop (60));
        statusArea = { 24, 150, getWidth() - 48, 20 };
        lanesArea = { 18, 178, getWidth() - 36, getHeight() - 192 };
        layoutLanes();
    }

    void PhraseMakerEditor::layoutLanes()
    {
        const int count = proc.laneCount();
        lastCount = count;
        const float h = (float) lanesArea.getHeight() / (float) count;
        for (int i = 0; i < kMaxLanes; ++i)
        {
            rows[i]->setVisible (i < count);
            if (i < count)
                rows[i]->setBounds (lanesArea.getX(), lanesArea.getY() + juce::roundToInt (i * h), lanesArea.getWidth(), juce::roundToInt (h));
        }
    }

    void PhraseMakerEditor::openLaneSynth (int lane)
    {
        closeLaneSynth (false);
        auto synth = proc.openSynth (lane);
        if (synth == nullptr) return;
        const auto l = proc.lane (lane);
        panel = std::make_unique<SynthPanel> (*this, lane, std::move (synth), l.name);
        addAndMakeVisible (*panel);
        panel->setBounds (getLocalBounds().withTrimmedTop (60));
        panel->toFront (true);
    }

    void PhraseMakerEditor::closeLaneSynth (bool render)
    {
        if (panel == nullptr) return;
        const int lane = panel->lane;
        panel->dropEditor();          // the editor goes before its synth may
        panel = nullptr;
        proc.closeSynth (lane);       // its settings back into the lane
        if (render) proc.renderLane (lane);
    }

    //==========================================================================
    SynthPanel::SynthPanel (PhraseMakerEditor& owner, int laneIndex, std::shared_ptr<AquanodeModularAudioProcessor> synth, const juce::String& name)
        : lane (laneIndex), ed (owner), keep (std::move (synth))
    {
        title = "Lane " + juce::String (lane + 1) + ":  " + (name.isNotEmpty() ? name : juce::String ("its synth"));
        close.setTooltip ("Close: the changes stay with the lane (RENDER records them; LIVE SYNTHS plays them)");
        close.onClick = [this] { juce::Component::SafePointer<PhraseMakerEditor> e (&ed); juce::MessageManager::callAsync ([e] { if (e != nullptr) e->closeLaneSynth (false); }); };
        renderB.setTooltip ("Close and render the lane again with the synth as it is now");
        renderB.onClick = [this] { juce::Component::SafePointer<PhraseMakerEditor> e (&ed); juce::MessageManager::callAsync ([e] { if (e != nullptr) e->closeLaneSynth (true); }); };
        renderB.getProperties().set ("big", true);
        addAndMakeVisible (close);
        addAndMakeVisible (renderB);
        if (keep != nullptr && keep->hasEditor())
        {
           #if JUCE_MAJOR_VERSION >= 9
            editor.reset (keep->createEditorAndMakeActive());
           #else
            editor.reset (keep->createEditorIfNeeded());
           #endif
            if (editor != nullptr)
            {
                editor->setLookAndFeel (&juce::LookAndFeel::getDefaultLookAndFeel());   // the app's own look, not the ink
                addAndMakeVisible (*editor);
            }
        }
    }

    SynthPanel::~SynthPanel() { dropEditor(); }

    void SynthPanel::dropEditor()
    {
        if (editor == nullptr) return;
        removeChildComponent (editor.get());
        if (keep != nullptr) keep->editorBeingDeleted (editor.get());
        editor = nullptr;
    }

    void SynthPanel::paint (juce::Graphics& g)
    {
        g.fillAll (ink::paper);
        auto head = getLocalBounds().removeFromTop (40);
        g.setColour (ink::paper2);
        g.fillRect (head);
        g.setColour (ink::blue.withAlpha (0.5f));
        g.drawHorizontalLine (head.getBottom() - 1, 0.0f, (float) getWidth());
        g.setColour (ink::deep);
        g.setFont (juce::Font (juce::FontOptions (17.0f, juce::Font::bold)));
        g.drawText (title, head.reduced (16, 0).withTrimmedRight (250), juce::Justification::centredLeft, true);
        if (editor == nullptr)
        {
            g.setFont (juce::Font (juce::FontOptions (15.0f)));
            g.drawText ("this synth has no editor to show", getLocalBounds().withTrimmedTop (40), juce::Justification::centred);
        }
    }

    void SynthPanel::resized()
    {
        auto r = getLocalBounds();
        auto head = r.removeFromTop (40).reduced (8, 5);
        close.setBounds (head.removeFromRight (84));
        head.removeFromRight (8);
        renderB.setBounds (head.removeFromRight (130));
        if (editor != nullptr) editor->setBounds (r);
    }

    //==========================================================================
    void PhraseMakerEditor::timerCallback()
    {
        animation += 1.0f / 30.0f;
        // a state loaded under the open synth closes it
        if (panel != nullptr && ! proc.isSynthOpen (panel->lane))
        {
            panel->dropEditor();
            panel = nullptr;
        }
        // PLAY shows what it does next
        const bool on = play.getToggleState();
        if (play.getButtonText() != (on ? "STOP" : "PLAY")) play.setButtonText (on ? "STOP" : "PLAY");
        if (proc.laneCount() != lastCount) layoutLanes();
        const auto c = proc.changes();
        if (c != lastChange)
        {
            lastChange = c;
            for (int i = 0; i < lastCount; ++i) rows[i]->refresh (proc.lane (i));
            repaint (statusArea);
        }
        // the play head and the meters move; the rendering lanes ripple
        const bool playing = proc.playPosition() >= 0.0;
        bool busy = false;
        for (int i = 0; i < lastCount; ++i) busy = busy || proc.laneState (i) != PhraseMakerProcessor::idle;
        if (playing || busy || wasPlaying || wasBusy)
            for (int i = 0; i < lastCount; ++i) rows[i]->repaint();
        if (busy || wasBusy) repaint (lanesArea);   // paintOverChildren draws the rendering overlays
        wasPlaying = playing;
        wasBusy = busy;
    }
}
