#include "../../Platform/AudioDocument.h"
// Aquanode Modular - Fruit DAW
#include "FruitEditor.h"
#include "../../Editor/Sidebar.h"
#include "../Host/PluginCatalog.h"
#include "../Host/RandomPresetSources.h"
#include <map>
#include "../../Platform/AndroidDocuments.h"
#include "FruitRegionFlac.h"

using namespace fruitui;
namespace clips = aquanode::clipaudio;   // (7.6.1)

namespace
{
    juce::Font font (float h, bool bold = false) { return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain)); }
    juce::String two (int n) { return juce::String (n).paddedLeft ('0', 2); }
    const char* kNoteNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

    juce::PopupMenu groupedMenu (const std::vector<FruitProcessor::Choice>& list, std::vector<aquanode::ModuleSection> sections,
                                 std::function<bool (const FruitProcessor::Choice&)> take)
    {
        juce::PopupMenu menu;
        juce::StringArray order;
        for (auto sec : sections)
            order.addArray (sidebar_groups::groupNames (sec));
        std::map<juce::String, juce::PopupMenu> groups;
        juce::StringArray seen;
        for (int i = 0; i < (int) list.size(); ++i)
        {
            const auto& c = list[(size_t) i];
            if (! take (c)) continue;
            juce::String g = "More";
            if (auto* r = aquanode::ModuleFactory::instance().find (c.typeId))
                g = c.typeId == "fx.externalplugin" ? juce::String ("VST3") : sidebar_groups::groupOf (r->descriptor);
            groups[g].addItem (i + 1, c.name);
            seen.addIfNotAlreadyThere (g);
        }
        for (const auto& g : order)
            if (seen.contains (g)) { menu.addSubMenu (g, groups[g]); seen.removeString (g); }
        for (const auto& g : seen)
            menu.addSubMenu (g, groups[g]);
        return menu;
    }

    juce::PopupMenu choiceMenu (const std::vector<FruitProcessor::Choice>& list, bool effects)
    {
        juce::PopupMenu plugins, menu;
        for (int i = 0; i < (int) list.size(); ++i)
            if (list[(size_t) i].plugin) plugins.addItem (i + 1, list[(size_t) i].name);
        using S = aquanode::ModuleSection;
        auto isFilter = [] (const FruitProcessor::Choice& c)
        {
            if (auto* r = aquanode::ModuleFactory::instance().find (c.typeId)) return r->descriptor.section == aquanode::ModuleSection::Filter;
            return false;
        };
        if (effects)
        {
            menu.addSubMenu ("Effects", groupedMenu (list, { S::Effect, S::Utility }, [&] (const FruitProcessor::Choice& c) { return ! c.plugin && ! isFilter (c); }));
            menu.addSubMenu ("Filters", groupedMenu (list, { S::Filter }, [&] (const FruitProcessor::Choice& c) { return ! c.plugin && isFilter (c); }));
            menu.addSubMenu ("Effect Plugins", plugins);
        }
        else
        {
            menu.addSubMenu ("Sound Generation", groupedMenu (list, { S::Oscillator, S::Utility }, [] (const FruitProcessor::Choice& c) { return ! c.plugin; }));
            menu.addSubMenu ("Synth Plugins", plugins);
        }
        return menu;
    }
}

void fruitui::raised (juce::Graphics& g, juce::Rectangle<float> r, float corner, juce::Colour base, float amount)
{
    if (r.getWidth() < 2 || r.getHeight() < 2) return;
    g.setGradientFill (juce::ColourGradient (base.brighter (0.16f * amount), 0, r.getY(), base.darker (0.14f * amount), 0, r.getBottom(), false));
    g.fillRoundedRectangle (r, corner);
    g.setColour (juce::Colours::white.withAlpha (0.20f * amount));
    g.fillRect (juce::Rectangle<float> (r.getX() + corner, r.getY() + 0.5f, r.getWidth() - 2 * corner, 1.0f));
    g.setColour (juce::Colours::black.withAlpha (0.22f * amount));
    g.fillRect (juce::Rectangle<float> (r.getX() + corner, r.getBottom() - 1.0f, r.getWidth() - 2 * corner, 1.0f));
}

void fruitui::sunken (juce::Graphics& g, juce::Rectangle<float> r, float corner, juce::Colour base, float amount)
{
    if (r.getWidth() < 2 || r.getHeight() < 2) return;
    g.setGradientFill (juce::ColourGradient (base.darker (0.22f * amount), 0, r.getY(), base.brighter (0.05f * amount), 0, r.getBottom(), false));
    g.fillRoundedRectangle (r, corner);
    g.setColour (juce::Colours::black.withAlpha (0.28f * amount));
    g.fillRect (juce::Rectangle<float> (r.getX() + corner, r.getY() + 0.5f, r.getWidth() - 2 * corner, 1.0f));
    g.setColour (juce::Colours::white.withAlpha (0.10f * amount));
    g.fillRect (juce::Rectangle<float> (r.getX() + corner, r.getBottom() - 1.0f, r.getWidth() - 2 * corner, 1.0f));
}

void Window::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.25f));
    g.fillRoundedRectangle (r.translated (0, 2), 4.0f);
    g.setGradientFill (juce::ColourGradient (panel.brighter (0.05f), 0, r.getY(), panel.darker (0.07f), 0, r.getBottom(), false));
    g.fillRoundedRectangle (r, 4.0f);
    auto t = titleArea().toFloat();
    g.setGradientFill (juce::ColourGradient (titleBar.brighter (0.14f), 0, t.getY(), titleBar.darker (0.10f), 0, t.getBottom(), false));
    g.fillRoundedRectangle (t, 4.0f);
    g.fillRect (t.withTrimmedTop (6));
    g.setColour (juce::Colours::white.withAlpha (0.14f));
    g.fillRect (juce::Rectangle<float> (t.getX() + 4, t.getY() + 0.5f, t.getWidth() - 8, 1.0f));
    g.setColour (juce::Colours::black.withAlpha (0.30f));
    g.fillRect (juce::Rectangle<float> (t.getX(), t.getBottom() - 1.0f, t.getWidth(), 1.0f));

    g.setColour (light.withAlpha (0.85f));
    juce::Path tri;
    tri.addTriangle (10, 10, 10, 20, 17, 15);
    g.fillPath (tri);
    g.setFont (font (15.0f));
    g.drawText (title, titleArea().withTrimmedLeft (26), juce::Justification::centredLeft);
    if (paintTitleExtras) paintTitleExtras (g, titleArea());
}

void NumberBox::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    if (caption.isNotEmpty())
    {
        g.setColour (light.withAlpha (0.8f));
        g.setFont (font (13.0f));
        const float cw = juce::GlyphArrangement::getStringWidth (font (13.0f), caption) + 6;
        g.drawText (caption, r.removeFromLeft (cw), juce::Justification::centredLeft);
    }
    sunken (g, r, 3.0f, juce::Colour (0xff1d4640));
    g.setColour (stepOn.withAlpha (0.6f));
    g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
    g.setColour (light);
    g.setFont (font (15.0f, true));
    g.drawText (two (value), r.withTrimmedRight (14), juce::Justification::centred);

    juce::Path up, dn;
    const float ax = r.getRight() - 9, cy = r.getCentreY();
    up.addTriangle (ax - 4, cy - 2, ax + 4, cy - 2, ax, cy - 7);
    dn.addTriangle (ax - 4, cy + 2, ax + 4, cy + 2, ax, cy + 7);
    g.setColour (stepOn);
    g.fillPath (up);
    g.fillPath (dn);
}

void NumberBox::mouseDown (const juce::MouseEvent&) { startValue = value; dragged = false; }

void NumberBox::mouseDrag (const juce::MouseEvent& e)
{
    const int d = -e.getDistanceFromDragStartY() / 6;
    if (! dragged && std::abs (e.getDistanceFromDragStartY()) < 4) return;
    dragged = true;
    set (startValue + d, true);
}

void NumberBox::mouseUp (const juce::MouseEvent& e)
{
    if (dragged) return;

    const bool lower = e.position.y > getHeight() * 0.5f && e.position.x > getWidth() - 16;
    set (value + (lower ? -1 : 1), true);
}

void Button::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    const bool on = getToggleState();
    const auto base = on ? (getButtonText() == "Rec" ? juce::Colour (0xffe05560) : stepOn) : (down ? nameBtn.brighter (0.2f) : over ? nameBtn.brighter (0.08f) : nameBtn.darker (0.25f));
    if (down) sunken (g, r, 3.0f, base, 0.8f); else raised (g, r, 3.0f, base);
    g.setColour (on ? darkText : darkText.brighter (0.15f));
    g.setFont (font (14.0f));
    g.drawText (getButtonText(), r, juce::Justification::centred);
}

FruitSlotCard::FruitSlotCard (FruitProcessor& p, int id, const juce::String& t)
    : proc (p), moduleId (id), title (t)
{
    auto* inst = proc.getEngine().getInstance (moduleId);
    if (inst != nullptr)
    {
        const auto& params = inst->descriptor().params;
        const bool isPluginCard = dynamic_cast<aquanode::plugins::HostedPluginModule*> (inst->dsp.get()) != nullptr;
        if (! isPluginCard)
            for (int i = 0; i < (int) params.size(); ++i)
            {
                const auto& ps = params[(size_t) i];
                if (ps.hidden) continue;
                auto c = std::make_unique<Control>();
                c->index = i;
                if (ps.visibleWhenParamId.isNotEmpty())
                    for (int j = 0; j < (int) params.size(); ++j)
                        if (params[(size_t) j].id == ps.visibleWhenParamId) { c->visIndex = j; c->visEquals = ps.visibleWhenEquals; c->visFrom = ps.visibleFromMin; break; }
                c->label = std::make_unique<juce::Label> (juce::String(), ps.label);
                c->label->setJustificationType (juce::Justification::centred);
                c->label->setFont (font (12.0f));
                c->label->setColour (juce::Label::textColourId, light);
                addAndMakeVisible (*c->label);
                const float v = inst->dsp->getParameterBase (i);
                if ((ps.type == aquanode::ParamType::Combo || ps.type == aquanode::ParamType::RotarySteppedList) && ! ps.choices.isEmpty())
                {
                    c->combo = std::make_unique<juce::ComboBox>();
                    for (int k = 0; k < ps.choices.size(); ++k) c->combo->addItem (ps.choices[k], k + 1);
                    c->combo->setSelectedItemIndex (juce::jlimit (0, ps.choices.size() - 1, juce::roundToInt (v - ps.minValue)), juce::dontSendNotification);
                    // (7.6.1) all three by the knob's id, as the patch's own cards do: some modules prepare for the new value
                    c->combo->onChange = [this, id = ps.id, ctrl = c.get(), lo = ps.minValue]
                    {
                        if (auto* m = proc.moduleFor (moduleId))
                            m->setParameter (id, lo + (float) ctrl->combo->getSelectedItemIndex());
                    };
                    addAndMakeVisible (*c->combo);
                }
                else if (ps.type == aquanode::ParamType::Button)
                {
                    c->toggle = std::make_unique<juce::ToggleButton>();
                    c->toggle->setToggleState (v > 0.5f, juce::dontSendNotification);
                    c->toggle->onClick = [this, id = ps.id, ctrl = c.get()]
                    {
                        if (auto* m = proc.moduleFor (moduleId)) m->setParameter (id, ctrl->toggle->getToggleState() ? 1.0f : 0.0f);
                    };
                    addAndMakeVisible (*c->toggle);
                }
                else
                {
                    c->slider = std::make_unique<juce::Slider> (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow);
                    c->slider->setRange (ps.minValue, ps.maxValue, ps.interval);
                    if (ps.logarithmic && ps.minValue > 0.0f)
                        c->slider->setSkewFactorFromMidPoint (std::sqrt (ps.minValue * ps.maxValue));
                    c->slider->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 64, 14);
                    c->slider->setTextValueSuffix (ps.unitSuffix.isNotEmpty() ? " " + ps.unitSuffix : juce::String());
                    c->slider->setNumDecimalPlacesToDisplay (ps.maxValue - ps.minValue > 50.0f ? 0 : 2);
                    c->slider->setColour (juce::Slider::rotarySliderFillColourId, stepOn);
                    c->slider->setColour (juce::Slider::textBoxTextColourId, light);
                    c->slider->setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
                    c->slider->setValue (v, juce::dontSendNotification);
                    c->slider->onValueChange = [this, id = ps.id, ctrl = c.get()]
                    {
                        if (auto* m = proc.moduleFor (moduleId)) m->setParameter (id, (float) ctrl->slider->getValue());
                    };
                    addAndMakeVisible (*c->slider);
                }
                controls.push_back (std::move (c));
            }

        content = inst->dsp->createExtraContentComponent();
        if (content != nullptr)
        {
            contentW = juce::jmax (inst->dsp->preferredModuleWidth(), 300);
            contentH = juce::jmax (inst->dsp->extraContentHeight(), 80);
            addAndMakeVisible (*content);

            if (auto* opener = dynamic_cast<aquanode::plugins::PluginStatesOpener*> (content.get()))
                opener->openPluginStates = [this] (const std::vector<std::pair<juce::String, juce::MemoryBlock>>& what)
                {
                    if (onOpenPlugins) onOpenPlugins (what);
                };
            if (auto* lender = dynamic_cast<aquanode::plugins::PluginEditorLender*> (content.get()))
                lender->requestOpenInPlugin = [this] { if (onOpenInPlugin) onOpenInPlugin(); };
        }
    }
    knobRows = ((int) controls.size() + kCols - 1) / kCols;
    updateShown();
    closeButton.onClick = [this] { if (onClose) onClose(); };
    addAndMakeVisible (closeButton);

    const int w = juce::jmax (kCols * kKnob + 20, contentW + 12, 320);
    const int h = kTitleH + knobRows * kKnobH + (content != nullptr ? contentH + 10 : 0) + 12;
    setSize (w, h);
    startTimerHz (10);
}

FruitSlotCard::~FruitSlotCard() = default;

bool FruitSlotCard::updateShown()
{

    auto* m = proc.moduleFor (moduleId);
    if (m == nullptr) return false;
    bool changed = false;
    for (auto& c : controls)
    {
        const bool show = c->visIndex < 0 || (c->visFrom ? juce::roundToInt (m->getParameterBase (c->visIndex)) >= juce::roundToInt (c->visEquals)
                                                             : juce::roundToInt (m->getParameterBase (c->visIndex)) == juce::roundToInt (c->visEquals));
        if (show == c->shown) continue;
        c->shown = show;
        changed = true;
        for (auto* comp : std::initializer_list<juce::Component*> { c->label.get(), c->slider.get(), c->combo.get(), c->toggle.get() })
            if (comp != nullptr) comp->setVisible (show);
    }
    return changed;
}

void FruitSlotCard::timerCallback()
{

    auto* m = proc.moduleFor (moduleId);
    auto* inst = proc.getEngine().getInstance (moduleId);
    if (m == nullptr || inst == nullptr) return;
    const auto& params = inst->descriptor().params;
    for (auto& c : controls)
    {
        const float v = m->getParameterBase (c->index);
        if (c->slider != nullptr && ! c->slider->isMouseButtonDown() && std::abs (c->slider->getValue() - v) > 1.0e-6)
            c->slider->setValue (v, juce::dontSendNotification);
        if (c->combo != nullptr && ! c->combo->isPopupActive())
        {
            const auto& ps = params[(size_t) c->index];
            const int k = juce::jlimit (0, juce::jmax (0, c->combo->getNumItems() - 1), juce::roundToInt (v - ps.minValue));
            if (c->combo->getSelectedItemIndex() != k) c->combo->setSelectedItemIndex (k, juce::dontSendNotification);
        }
        if (c->toggle != nullptr && c->toggle->getToggleState() != (v > 0.5f))
            c->toggle->setToggleState (v > 0.5f, juce::dontSendNotification);
    }
    if (updateShown()) resized();
}

void FruitSlotCard::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.fillRoundedRectangle (r.translated (2, 3), 5.0f);
    g.setColour (panel.darker (0.15f));
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (titleBar);
    g.fillRoundedRectangle (r.withHeight ((float) kTitleH), 5.0f);
    g.setColour (light);
    g.setFont (font (14.0f, true));
    g.drawText (title, getLocalBounds().withHeight (kTitleH).withTrimmedLeft (10).withTrimmedRight (36), juce::Justification::centredLeft);
    g.setColour (stepOn.withAlpha (0.6f));
    g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.0f);
}

void FruitSlotCard::resized()
{
    closeButton.setBounds (getWidth() - 30, 3, 26, 22);
    int k = 0;
    for (auto& c : controls)
    {
        if (! c->shown) continue;
        const int col = k % kCols, row = k / kCols;
        auto cell = juce::Rectangle<int> (10 + col * kKnob, kTitleH + 4 + row * kKnobH, kKnob, kKnobH - 12);
        c->label->setBounds (cell.removeFromTop (16));
        if (c->slider) c->slider->setBounds (cell.reduced (2, 0));
        if (c->combo) c->combo->setBounds (cell.withSizeKeepingCentre (kKnob - 6, 24));
        if (c->toggle) c->toggle->setBounds (cell.withSizeKeepingCentre (28, 28));
        ++k;
    }
    if (content != nullptr)
        content->setBounds (6, kTitleH + knobRows * kKnobH + 6, getWidth() - 12, contentH);
}

void FruitSlotCard::mouseDown (const juce::MouseEvent& e) { toFront (true); if (e.y < kTitleH) dragger.startDraggingComponent (this, e); }
void FruitSlotCard::mouseDrag (const juce::MouseEvent& e) { if (e.getMouseDownY() < kTitleH) dragger.dragComponent (this, e, nullptr); }

struct FruitEditor::Rack : public Window
{
    struct Rows : public juce::Component
    {
        FruitEditor& ed;
        explicit Rows (FruitEditor& e) : ed (e) {}
        static constexpr int kRowH = 32;
        void paint (juce::Graphics& g) override
        {
            const auto& p = ed.proc;
            const int keys = p.song.patterns[(size_t) ed.currentPattern].slot;
            const auto clip = g.getClipBounds();
            for (int s = 1; s < fruit::kSlots; ++s)
            {
                auto r = juce::Rectangle<int> (0, (s - 1) * kRowH, getWidth(), kRowH);
                if (! r.intersects (clip)) continue;
                const auto& slot = p.slots[(size_t) s];
                const bool sel = s == keys;

                g.setColour (sel ? stepOn : stepOff);
                g.fillEllipse ((float) r.getX() + 8, (float) r.getCentreY() - 4, 8, 8);
                auto num = juce::Rectangle<int> (r.getX() + 22, r.getY() + 4, 34, kRowH - 8);
                raised (g, num.toFloat(), 3.0f, titleBar.interpolatedWith (panel, 0.2f));
                g.setColour (light);
                g.setFont (font (14.0f));
                g.drawText (two (s), num, juce::Justification::centred);
                auto name = juce::Rectangle<int> (r.getX() + 62, r.getY() + 3, getWidth() - 72, kRowH - 6);
                const bool open = std::any_of (ed.cards.begin(), ed.cards.end(), [&slot] (const auto& c) { return c->getModuleId() == slot.synthId && slot.synthId >= 0; });
                if (slot.synthId >= 0) raised (g, name.toFloat(), 3.0f, open ? nameBtn.brighter (0.25f) : nameBtn);
                else sunken (g, name.toFloat(), 3.0f, panel.interpolatedWith (nameBtn, 0.25f), 0.6f);
                if (sel)
                {
                    g.setColour (stepOn);
                    g.drawRoundedRectangle (name.toFloat().reduced (0.5f), 3.0f, 1.5f);
                }
                g.setColour (slot.synthId >= 0 ? darkText : light.withAlpha (0.5f));
                g.setFont (font (14.0f));
                g.drawText (slot.synthId >= 0 ? slot.name : juce::String ("(empty - tap to load a synth)"), name.reduced (8, 0), juce::Justification::centredLeft);
            }
        }
        void mouseUp (const juce::MouseEvent& e) override
        {
            if (e.mouseWasDraggedSinceMouseDown()) return;
            const int s = juce::jlimit (1, fruit::kSlots - 1, e.y / kRowH + 1);
            auto& p = ed.proc;
            auto& slot = p.slots[(size_t) s];
            if (e.x < 60)
            {
                p.song.patterns[(size_t) ed.currentPattern].slot = s;
                p.keysSlot.store (s);
                p.songChanged();
                ed.refreshAll();
                return;
            }
            auto choose = [this, s]
            {
                auto list = FruitProcessor::synthChoices();
                choiceMenu (list, false).showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(),
                    [this, s, list] (int r)
                    {
                        if (r <= 0) return;
                        ed.closeCards (ed.proc.slots[(size_t) s].synthId);
                        ed.proc.loadSynth (s, list[(size_t) r - 1].typeId);
                        ed.refreshAll();
                    });
            };
            if (slot.synthId < 0) { choose(); return; }
            if (e.mods.isPopupMenu())
            {
                juce::PopupMenu m;
                m.addItem (1, "Open / Close");
                m.addItem (2, "Replace...");
                m.addItem (3, "Remove");
                m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [this, s, choose] (int r)
                {
                    auto& sl = ed.proc.slots[(size_t) s];
                    if (r == 1) ed.openCard (sl.synthId, two (s) + "  " + sl.name);
                    if (r == 2) choose();
                    if (r == 3) { ed.closeCards (sl.synthId); ed.proc.clearSlot (s); ed.refreshAll(); }
                });
                return;
            }
            ed.openCard (slot.synthId, two (s) + "  " + slot.name);
            repaint();
        }
    };

    explicit Rack (FruitEditor& e) : rows (e)
    {
        title = "Channel rack";
        viewport.setViewedComponent (&rows, false);
        viewport.setScrollBarsShown (true, false);
        viewport.setScrollBarThickness (10);
        addAndMakeVisible (viewport);
    }
    void resized() override
    {
        viewport.setBounds (body().reduced (6, 6));
        rows.setSize (viewport.getWidth() - viewport.getScrollBarThickness(), Rows::kRowH * (fruit::kSlots - 1));
    }
    Rows rows;
    juce::Viewport viewport;
};

struct FruitEditor::Roll : public Window
{
    struct Grid : public juce::Component
    {
        FruitEditor& ed;
        explicit Grid (FruitEditor& e) : ed (e) {}
        static constexpr int kKeysW = 46;
        float rowH = 12.0f, pxPerBeat = 60.0f;
        float topPitch = 84.0f;
        double scrollBeats = 0.0;
        double snap = 0.25, lastLength = 0.25;
        int dragNote = -1, dragMode = 0;
        double grabBeat = 0, grabStart = 0, grabLength = 0;
        int grabPitch = 0, grabNotePitch = 0;

        fruit::Pattern& pat() { return ed.proc.song.patterns[(size_t) ed.currentPattern]; }
        float yOf (int pitch) const { return (topPitch - (float) pitch) * rowH; }
        int pitchAt (float y) const { return juce::jlimit (0, 127, (int) std::ceil (topPitch - y / rowH)); }
        float xOf (double beat) const { return (float) kKeysW + (float) ((beat - scrollBeats) * pxPerBeat); }
        double beatAt (float x) const { return juce::jmax (0.0, (x - kKeysW) / pxPerBeat + scrollBeats); }
        double snapped (double b) const { return std::floor (b / snap + 1.0e-6) * snap; }

        int noteAt (juce::Point<float> p)
        {
            auto& notes = pat().notes;
            for (int i = (int) notes.size(); --i >= 0;)
            {
                const auto& n = notes[(size_t) i];
                juce::Rectangle<float> r (xOf (n.start), yOf (n.pitch), (float) (n.length * pxPerBeat), rowH);
                if (r.expanded (0, 1).contains (p)) return i;
            }
            return -1;
        }

        void paint (juce::Graphics& g) override
        {
            auto& p = pat();
            g.fillAll (grid);
            const int lo = pitchAt ((float) getHeight()), hi = pitchAt (0);
            for (int pitch = lo; pitch <= hi; ++pitch)
            {
                const bool black = juce::String (kNoteNames[pitch % 12]).contains ("#");
                g.setColour (black ? grid.darker (0.18f) : gridAlt);
                g.fillRect (juce::Rectangle<float> ((float) kKeysW, yOf (pitch), (float) getWidth(), rowH));
                g.setColour (gridLine.darker (0.2f));
                g.drawHorizontalLine ((int) yOf (pitch), (float) kKeysW, (float) getWidth());
            }

            const double endBeat = beatAt ((float) getWidth());
            for (double b = std::floor (scrollBeats); b <= endBeat; b += 0.25)
            {
                const bool bar = std::fmod (b, 4.0) < 1.0e-6, beat = std::fmod (b, 1.0) < 1.0e-6;
                g.setColour (bar ? light.withAlpha (0.35f) : beat ? gridLine.brighter (0.4f) : gridLine.brighter (0.1f));
                g.drawVerticalLine ((int) xOf (b), 0.0f, (float) getHeight());
            }

            const float endX = xOf (p.lengthBeats);
            if (endX < getWidth())
            {
                g.setColour (juce::Colours::black.withAlpha (0.28f));
                g.fillRect (juce::Rectangle<float> (endX, 0, (float) getWidth() - endX, (float) getHeight()));
            }

            for (const auto& n : p.notes)
            {
                juce::Rectangle<float> r (xOf (n.start), yOf (n.pitch), (float) (n.length * pxPerBeat), rowH);
                if (r.getRight() < kKeysW || r.getX() > getWidth()) continue;
                g.setColour (stepOn.withAlpha (0.55f + 0.45f * n.velocity));
                g.fillRoundedRectangle (r.reduced (0.5f, 1.0f), 2.5f);
                g.setColour (darkText.withAlpha (0.7f));
                g.drawRoundedRectangle (r.reduced (0.5f, 1.0f), 2.5f, 1.0f);
                if (r.getWidth() > 26 && rowH >= 11)
                {
                    g.setFont (font (10.0f));
                    g.drawText (juce::String (kNoteNames[n.pitch % 12]) + juce::String (n.pitch / 12 - 1), r.reduced (3, 0), juce::Justification::centredLeft);
                }
            }

            if (ed.proc.getMode() == FruitProcessor::Mode::pattern && ed.proc.playingPattern.load() == ed.currentPattern)
            {
                g.setColour (light);
                const float x = xOf (ed.proc.getPosition());
                g.drawLine (x, 0, x, (float) getHeight(), 1.5f);
            }

            for (int pitch = lo; pitch <= hi; ++pitch)
            {
                const bool black = juce::String (kNoteNames[pitch % 12]).contains ("#");
                juce::Rectangle<float> k (0, yOf (pitch), (float) kKeysW, rowH);
                g.setColour (black ? juce::Colour (0xff1d2b2a) : faderCap);
                g.fillRect (k.reduced (0, 0.5f));
                if (pitch % 12 == 0)
                {
                    g.setColour (darkText);
                    g.setFont (font (10.0f));
                    g.drawText ("C" + juce::String (pitch / 12 - 1), k.reduced (3, 0), juce::Justification::centredRight);
                }
            }
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.x < kKeysW) return;
            auto& notes = pat().notes;
            const int hit = noteAt (e.position);
            if (hit >= 0 && (e.mods.isPopupMenu() || e.getNumberOfClicks() >= 2))
            {
                notes.erase (notes.begin() + hit);
                ed.proc.songChanged();
                dragNote = -1;
                repaint();
                return;
            }
            if (e.mods.isPopupMenu()) return;
            if (hit >= 0)
            {
                dragNote = hit;
                const auto& n = notes[(size_t) hit];
                dragMode = (e.position.x > xOf (n.start + n.length) - 7) ? 2 : 1;
            }
            else
            {
                fruit::Note n;
                n.start = snapped (beatAt (e.position.x));
                n.pitch = pitchAt (e.position.y);
                n.length = lastLength;
                notes.push_back (n);
                dragNote = (int) notes.size() - 1;
                dragMode = 1;
                ed.proc.songChanged();
            }
            const auto& n = notes[(size_t) dragNote];
            grabBeat = beatAt (e.position.x);
            grabStart = n.start;
            grabLength = n.length;
            grabPitch = pitchAt (e.position.y);
            grabNotePitch = n.pitch;
            repaint();
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            auto& notes = pat().notes;
            if (dragNote < 0 || dragNote >= (int) notes.size()) return;
            auto& n = notes[(size_t) dragNote];
            const double d = beatAt (e.position.x) - grabBeat;
            if (dragMode == 2)
                n.length = juce::jmax (snap, std::round ((grabLength + d) / snap) * snap);
            else
            {
                n.start = juce::jmax (0.0, std::round ((grabStart + d) / snap) * snap);
                n.pitch = juce::jlimit (0, 127, grabNotePitch + pitchAt (e.position.y) - grabPitch);
            }
            lastLength = n.length;
            ed.proc.songChanged();
            repaint();
        }

        void mouseUp (const juce::MouseEvent&) override { dragNote = -1; }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            if (e.mods.isCommandDown())
                pxPerBeat = juce::jlimit (12.0f, 240.0f, pxPerBeat * (w.deltaY > 0 ? 1.15f : 0.87f));
            else if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
                scrollBeats = juce::jmax (0.0, scrollBeats - (w.deltaX != 0 ? w.deltaX : w.deltaY) * 8.0);
            else
                topPitch = juce::jlimit ((float) (getHeight() / rowH), 127.0f, topPitch + w.deltaY * 10.0f);
            repaint();
        }

        void mouseDragOnKeys (float dy) { topPitch = juce::jlimit ((float) (getHeight() / rowH), 127.0f, topPitch + dy / rowH); repaint(); }
    };

    explicit Roll (FruitEditor& e) : ed (e), gridView (e)
    {
        title = "Piano roll";
        slotBox.caption = "Synth";
        patternBox.caption = "Pattern";
        slotBox.onChange = [this] (int v)
        {
            ed.proc.song.patterns[(size_t) ed.currentPattern].slot = v;
            ed.proc.keysSlot.store (v);
            ed.proc.songChanged();
            ed.refreshAll();
        };
        patternBox.onChange = [this] (int v) { ed.patternSelected (v); };
        play.setClickingTogglesState (false);
        play.onClick = [this]
        {
            if (ed.proc.getMode() == FruitProcessor::Mode::pattern) { ed.proc.stop(); ed.proc.recording.store (false); }
            else ed.proc.playPattern (ed.currentPattern);
        };
        record.setClickingTogglesState (false);
        record.setTooltip ("Record: plays the pattern in a loop, and what you play on the keys or a MIDI keyboard goes into it (on the 1/16 grid)");
        record.onClick = [this]
        {
            const bool on = ! ed.proc.recording.load();
            ed.proc.recording.store (on);
            if (on && ed.proc.getMode() != FruitProcessor::Mode::pattern) ed.proc.playPattern (ed.currentPattern);
        };
        for (auto b : { 1, 2, 4, 8, 16 }) length.addItem (juce::String (b) + (b == 1 ? " bar" : " bars"), b);
        length.onChange = [this]
        {
            ed.proc.song.patterns[(size_t) ed.currentPattern].lengthBeats = 4.0 * length.getSelectedId();
            ed.proc.songChanged();
            ed.refreshAll();
        };
        const std::pair<const char*, double> snaps[] = { { "Snap 1 beat", 1.0 }, { "Snap 1/2 beat", 0.5 }, { "Snap 1/4 beat", 0.25 },
                                                         { "Snap 1/8 beat", 0.125 }, { "Snap 1/3 beat", 1.0 / 3.0 } };
        for (int i = 0; i < 5; ++i) snap.addItem (snaps[i].first, i + 1);
        snap.setSelectedId (3, juce::dontSendNotification);
        snap.onChange = [this, snaps] { gridView.snap = snaps[snap.getSelectedId() - 1].second; gridView.lastLength = juce::jmax (gridView.lastLength, gridView.snap); };
        clear.onClick = [this]
        {
            ed.proc.song.patterns[(size_t) ed.currentPattern].notes.clear();
            ed.proc.songChanged();
            gridView.repaint();
        };
        for (auto* c : std::initializer_list<juce::Component*> { &slotBox, &patternBox, &play, &record, &length, &snap, &clear, &gridView })
            addAndMakeVisible (c);
        for (auto* c : { &length, &snap })
        {
            c->setColour (juce::ComboBox::backgroundColourId, nameBtn.darker (0.25f));
            c->setColour (juce::ComboBox::textColourId, darkText);
            c->setColour (juce::ComboBox::arrowColourId, darkText);
            c->setColour (juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
        }
    }
    void refresh()
    {
        const auto& p = ed.proc.song.patterns[(size_t) ed.currentPattern];
        slotBox.set (p.slot, false);
        patternBox.set (ed.currentPattern, false);
        length.setSelectedId (juce::jlimit (1, 16, (int) std::round (p.lengthBeats / 4.0)), juce::dontSendNotification);
        play.setToggleState (ed.proc.getMode() == FruitProcessor::Mode::pattern, juce::dontSendNotification);
        gridView.repaint();
    }
    void resized() override
    {
        auto b = body().reduced (6, 4);
        auto bar = b.removeFromTop (30);
        slotBox.setBounds (bar.removeFromLeft (110).reduced (0, 2));
        bar.removeFromLeft (10);
        patternBox.setBounds (bar.removeFromLeft (128).reduced (0, 2));
        bar.removeFromLeft (10);
        play.setBounds (bar.removeFromLeft (58).reduced (0, 2));
        bar.removeFromLeft (4);
        record.setBounds (bar.removeFromLeft (46).reduced (0, 2));
        bar.removeFromLeft (8);
        length.setBounds (bar.removeFromLeft (92).reduced (0, 3));
        bar.removeFromLeft (6);
        snap.setBounds (bar.removeFromLeft (124).reduced (0, 3));
        clear.setBounds (bar.removeFromRight (60).reduced (0, 2));
        b.removeFromTop (4);
        gridView.setBounds (b);
    }
    FruitEditor& ed;
    NumberBox slotBox, patternBox;
    Button play { "Play" }, record { "Rec" }, clear { "Clear" };
    juce::ComboBox length, snap;
    Grid gridView;
};

struct FruitEditor::Playlist : public Window
{
    struct Grid : public juce::Component
    {
        FruitEditor& ed;
        explicit Grid (FruitEditor& e) : ed (e) {}
        // (7.6.1) the ruler: the loop region along its top, below it the bars - a tap there sets where Play begins
        static constexpr int kHeadW = 82, kRulerH = 34, kStripeH = 15;
        float trackH = 34.0f, pxPerBeat = 12.0f;
        double scrollBeats = 0.0;
        float scrollY = 0.0f;
        double snap = 0.0;                        // (7.6.1) the grid: beats a step, 0 with the zoom, below 0 off (clipaudio::snapChoices)
        // (7.5.3) the zoom's range, both ways
        static constexpr float kMinPx = 0.2f, kMaxPx = 2000.0f, kMinTrackH = 18.0f, kMaxTrackH = 200.0f;
        int tool = clips::toolDraw;               // (7.6.1) the chooser's (clipaudio::Tool)

        enum { none, moveClip, trimLeft, trimRight, moveAuto, autoLeft, autoRight, drawAuto, loopNew, loopMove, loopLeft, loopRight,
               fadeInDrag, fadeOutDrag, pan, seekDrag, moveMany, boxSelect, sliceDrag, paintMute, paintErase, levelDrag, stretchLeft, stretchRight };
        int mode = none, index = -1;
        double grabBeat = 0, grabStart = 0, grabLength = 0, grabOffset = 0, grabFade = 0, grabFadeOut = 0;
        int grabTrack = 0;
        std::vector<juce::Point<float>> grabPoints;
        fruit::Clip grabClip;
        float lastDrawX = -1.0f;
        bool copyMade = false, draggedSinceDown = false;   // (a copy left where it was is taken back)
        juce::Point<float> downPos, dragPos;
        double downScrollBeats = 0.0;
        float downScrollY = 0.0f;

        // (7.6.1) the selection, by the clips' and automations' uid; what Undo goes back to
        std::set<int> sel, painted;
        struct Grabbed { int uid; double start; int track; };
        std::vector<Grabbed> grabbed;
        bool paintTo = false;
        std::shared_ptr<const fruit::Song> before;

        float xOf (double beat) const { return (float) kHeadW + (float) ((beat - scrollBeats) * pxPerBeat); }
        double beatAt (float x) const { return juce::jmax (0.0, (x - kHeadW) / pxPerBeat + scrollBeats); }
        float yOf (int track) const { return (float) kRulerH + (float) (track - 1) * trackH - scrollY; }
        int trackAt (float y) const { return juce::jlimit (1, fruit::kSlots - 1, (int) std::floor ((y - kRulerH + scrollY) / trackH) + 1); }
        juce::Rectangle<float> muteBox (int track) const { return { (float) kHeadW - 22.0f, yOf (track) + trackH * 0.5f - 8.0f, 18.0f, 16.0f }; }
        double snapNow() const
        {
            if (snap < 0.0) return clips::kSnapOff;
            if (snap > 0.0) return snap;
            // (7.5.3) Auto steps with the zoom: a bar zoomed far out, finer steps zoomed in
            if (pxPerBeat * 4.0f < 12.0f) return 4.0 * std::pow (2.0, std::ceil (std::log2 (12.0 / (pxPerBeat * 4.0))));
            double s = 1.0;
            while (s * pxPerBeat >= 48.0 && s > 1.0 / 64.0) s *= 0.25;
            return s;
        }
        double least() const { return juce::jmax (snapNow(), 1.0 / 64.0); }   // (the shortest a drag makes a clip)
        double snapped (double b) const { const double s = snapNow(); return std::round (b / s) * s; }
        float maxScrollY() const { return juce::jmax (0.0f, trackH * (fruit::kSlots - 1) - (float) getHeight() + kRulerH); }

        // the zoom, about the middle of the view
        void zoomX (float factor)
        {
            const float mid = (float) kHeadW + (float) (getWidth() - kHeadW) * 0.5f;
            const double at = (mid - kHeadW) / pxPerBeat + scrollBeats;
            pxPerBeat = juce::jlimit (kMinPx, kMaxPx, pxPerBeat * factor);
            scrollBeats = juce::jmax (0.0, at - (mid - kHeadW) / pxPerBeat);
            repaint();
        }
        void zoomY (float factor)
        {
            const float mid = (float) getHeight() * 0.5f;
            const float at = (mid - kRulerH + scrollY) / trackH;
            trackH = juce::jlimit (kMinTrackH, kMaxTrackH, trackH * factor);
            scrollY = juce::jlimit (0.0f, maxScrollY(), at * trackH - (mid - kRulerH));
            repaint();
        }

        // a clip's fades within its length (after it is cut or trimmed)
        static void fitFades (fruit::Clip& c)
        {
            c.fadeIn = juce::jlimit (0.0, c.length, c.fadeIn);
            c.fadeOut = juce::jlimit (0.0, c.length, c.fadeOut);
            if (c.fadeIn + c.fadeOut > c.length) { const double k = c.length / (c.fadeIn + c.fadeOut); c.fadeIn *= k; c.fadeOut *= k; }
        }
        // a piece of an automation clip, its curve kept
        static fruit::AutoClip autoPart (const fruit::AutoClip& a, double ns, double nl)
        {
            fruit::AutoClip p = a;
            p.uid = 0;
            p.start = ns; p.length = nl; p.points.clear();
            const int n = juce::jlimit (2, 256, (int) (nl * 4.0) + 1);
            std::vector<float> xs;
            for (int k = 0; k < n; ++k) xs.push_back ((float) k / (float) (n - 1));
            for (const auto& q : a.points)   // (7.6.1: and its own points, so that a recorded curve stays as it is)
                if (const double x = (a.start + q.x * a.length - ns) / nl; x > 0.0 && x < 1.0) xs.push_back ((float) x);
            std::sort (xs.begin(), xs.end());
            float last = -1.0f;
            for (float x : xs)
            {
                if (x - last < 1.0e-5f) continue;
                last = x;
                const float ox = (float) juce::jlimit (0.0, 1.0, (ns + x * nl - a.start) / juce::jmax (1.0e-9, a.length));
                p.points.push_back ({ x, a.valueAt (ox) });
            }
            return p;
        }
        // Slice: the clip cut in two at this beat (false: not inside it)
        bool sliceAt (int kind, int i, double cut)
        {
            auto& song = ed.proc.song;
            if (kind == 1)
            {
                const auto c = song.clips[(size_t) i];
                if (cut <= c.start + 1.0e-6 || cut >= c.start + c.length - 1.0e-6) return false;
                auto left = c, right = c;
                right.uid = 0;
                left.length = cut - c.start;
                left.fadeOut = 0.0;
                right.start = cut;
                right.length = c.start + c.length - cut;
                right.offset = c.offset + (cut - c.start);
                right.fadeIn = 0.0;
                fitFades (left); fitFades (right);
                song.clips[(size_t) i] = left;
                song.clips.push_back (right);
                return true;
            }
            if (kind == 2)
            {
                const auto a = song.autos[(size_t) i];
                if (cut <= a.start + 1.0e-6 || cut >= a.start + a.length - 1.0e-6) return false;
                song.autos[(size_t) i] = autoPart (a, a.start, cut - a.start);
                song.autos.push_back (autoPart (a, cut, a.start + a.length - cut));
                return true;
            }
            return false;
        }

        juce::Rectangle<float> clipRect (int track, double start, double length) const
        { return { xOf (start), yOf (track) + 1.0f, (float) (length * pxPerBeat), trackH - 2.0f }; }
        bool trackMuted (int t) const { return ed.proc.song.trackMute[(size_t) juce::jlimit (0, fruit::kSlots - 1, t)]; }

        void paint (juce::Graphics& g) override
        {
            auto& song = ed.proc.song;
            g.fillAll (grid);

            for (int t = 1; t < fruit::kSlots; ++t)
            {
                const float y = yOf (t);
                if (y + trackH < kRulerH || y > getHeight()) continue;
                g.setColour (t % 2 == 0 ? grid : gridAlt);
                g.fillRect (juce::Rectangle<float> ((float) kHeadW, y, (float) getWidth(), trackH));
                g.setColour (gridLine.darker (0.25f));
                g.drawHorizontalLine ((int) y, (float) kHeadW, (float) getWidth());
            }
            const double endBeat = beatAt ((float) getWidth());
            // (7.5.3) lines as far apart as the zoom allows: beats (and the grid's finer steps zoomed in),
            // or bars (every few bars zoomed far out)
            double fine = snapNow();
            if (fine < 1.0 / 64.0) fine = 1.0;
            while (fine * pxPerBeat < 4.0) fine *= 2.0;
            const double lineStep = pxPerBeat >= 4.0f ? juce::jmin (1.0, fine) : juce::jmax (4.0, fine);
            const double barEvery = lineStep > 4.0 ? lineStep : 4.0;
            for (double b = std::floor (scrollBeats / lineStep) * lineStep; b <= endBeat; b += lineStep)
            {
                const bool bar = std::abs (std::remainder (b, barEvery)) < 1.0e-6;
                const bool beat = std::abs (std::remainder (b, 1.0)) < 1.0e-6;
                g.setColour (bar ? gridLine.brighter (0.5f) : beat ? gridLine.brighter (0.12f) : gridLine.brighter (0.04f));
                g.drawVerticalLine ((int) xOf (b), (float) kRulerH, (float) getHeight());
            }

            for (const auto& c : song.clips)
            {
                auto r = clipRect (c.track, c.start, c.length);
                if (r.getRight() < kHeadW || r.getX() > getWidth() || r.getBottom() < kRulerH || r.getY() > getHeight()) continue;
                const bool off = c.sound.mute || trackMuted (c.track);
                if (c.sample > 0) paintSampleClip (g, c, r);
                else
                {
                    g.setColour (clipBody);
                    g.fillRect (r);
                    g.setColour (clipHead);
                    g.fillRect (r.withHeight (12.0f));
                    g.setColour (light);
                    g.setFont (font (11.0f));
                    g.drawText ("Pattern " + juce::String (c.pattern), r.withHeight (12.0f).reduced (4, 0), juce::Justification::centredLeft);
                    const auto& pat = song.patterns[(size_t) juce::jlimit (1, fruit::kSlots - 1, c.pattern)];
                    if (! pat.notes.empty())
                    {
                        int lo = 127, hi = 0;
                        for (const auto& n : pat.notes) { lo = juce::jmin (lo, n.pitch); hi = juce::jmax (hi, n.pitch); }
                        const float span = (float) juce::jmax (1, hi - lo);
                        auto body = r.withTrimmedTop (14.0f).reduced (1, 2);
                        g.setColour (light.withAlpha (0.8f));
                        const double L = juce::jmax (0.25, pat.lengthBeats);
                        for (const auto& n : pat.notes)
                            for (double base = -std::fmod (c.offset, L); base < c.length; base += L)
                            {
                                const double s = base + n.start;
                                if (s + n.length < 0.0 || s >= c.length) continue;
                                const double a = juce::jmax (0.0, s), z = juce::jmin (c.length, s + n.length);
                                const float y = body.getBottom() - ((float) (n.pitch - lo) / span) * (body.getHeight() - 2.0f) - 2.0f;
                                g.fillRect (juce::Rectangle<float> (r.getX() + (float) (a * pxPerBeat), y, juce::jmax (1.0f, (float) ((z - a) * pxPerBeat)), 2.0f));
                            }
                    }
                    g.setColour (darkText.withAlpha (0.8f));
                    g.drawRect (r, 1.0f);
                }
                paintState (g, r, off, sel.count (c.uid) > 0);
            }

            for (const auto& a : song.autos)
            {
                auto r = clipRect (a.track, a.start, a.length);
                if (r.getRight() < kHeadW || r.getX() > getWidth() || r.getBottom() < kRulerH || r.getY() > getHeight()) continue;
                g.setColour (loopRed.darker (0.45f).withAlpha (0.92f));
                g.fillRect (r);
                g.setColour (loopRed);
                g.fillRect (r.withHeight (12.0f));
                g.setColour (light);
                g.setFont (font (11.0f));
                g.drawText (a.label, r.withHeight (12.0f).reduced (4, 0), juce::Justification::centredLeft);
                auto body = r.withTrimmedTop (13.0f).reduced (1, 2);
                juce::Path curve;
                const float px0 = juce::jmax (0.0f, (float) kHeadW - body.getX()), px1 = juce::jmin (body.getWidth(), (float) getWidth() - body.getX());
                for (float px = px0; px <= px1; px += 2.0f)
                {
                    const float y = body.getBottom() - a.valueAt (px / juce::jmax (1.0f, body.getWidth())) * body.getHeight();
                    if (px == px0) curve.startNewSubPath (body.getX() + px, y); else curve.lineTo (body.getX() + px, y);
                }
                g.setColour (light);
                g.strokePath (curve, juce::PathStrokeType (1.5f));
                if ((float) a.points.size() * 7.0f < body.getWidth() || a.points.size() <= 40)
                    for (const auto& pt : a.points)
                        g.fillEllipse (juce::Rectangle<float> (5, 5).withCentre ({ body.getX() + pt.x * body.getWidth(), body.getBottom() - pt.y * body.getHeight() }));
                paintState (g, r, a.mute || trackMuted (a.track), sel.count (a.uid) > 0);
            }
            if (mode == boxSelect && draggedSinceDown)
            {
                const juce::Rectangle<float> box (downPos, dragPos);
                g.setColour (selected.withAlpha (0.15f));
                g.fillRect (box);
                g.setColour (selected);
                g.drawRect (box, 1.0f);
            }
            if (mode == sliceDrag && draggedSinceDown)
            {
                g.setColour (loopRed.brighter (0.6f));
                g.drawLine (juce::Line<float> (downPos, dragPos), 1.8f);
            }

            g.setColour (toolbar);
            g.fillRect (0, 0, getWidth(), kRulerH);

            {
                double from = 0.0, to = 0.0;
                song.loopRange (from, to);
                const bool set = song.loopEnd > song.loopStart + 0.01;
                const float x0 = juce::jmax ((float) kHeadW, xOf (from)), x1 = juce::jmax (x0, xOf (to));
                auto stripe = juce::Rectangle<float> (x0, 2.0f, x1 - x0, (float) kStripeH - 4.0f);
                if (set) raised (g, stripe, 2.0f, loopRed.brighter (0.15f)); else { g.setColour (loopRed.withAlpha (0.55f)); g.fillRect (stripe); }
                if (set && stripe.getWidth() > 10.0f)
                {
                    g.setColour (light.withAlpha (0.8f));
                    g.fillRect (stripe.withWidth (2.0f)); g.fillRect (stripe.withLeft (stripe.getRight() - 2.0f));
                }
            }
            g.setColour (light.withAlpha (0.8f));
            g.setFont (font (11.0f));
            {
                double labelEvery = 4.0;   // (bars, or every few bars where they come close)
                while (labelEvery * pxPerBeat < 34.0) labelEvery *= 2.0;
                for (double b = std::ceil (scrollBeats / labelEvery) * labelEvery; b <= endBeat; b += labelEvery)
                    g.drawText (juce::String ((int) (b / 4.0) + 1), juce::Rectangle<float> (xOf (b) + 2, (float) kStripeH + 2.0f, 40, 14), juce::Justification::centredLeft);
            }
            // where Play begins
            if (const double mark = ed.proc.getStartMark(); mark >= 0.0 && xOf (mark) >= (float) kHeadW - 1.0f)
            {
                const float x = xOf (mark);
                juce::Path tri;
                tri.addTriangle (x - 5.0f, (float) kRulerH - 10.0f, x + 5.0f, (float) kRulerH - 10.0f, x, (float) kRulerH - 1.0f);
                g.setColour (stepOn);
                g.fillPath (tri);
                g.setColour (stepOn.withAlpha (0.35f));
                g.drawVerticalLine ((int) x, (float) kRulerH, (float) getHeight());
            }
            if (ed.proc.getMode() == FruitProcessor::Mode::song)
            {
                const float x = xOf (ed.proc.getPosition());
                if (x >= (float) kHeadW)
                {
                    g.setColour (ed.proc.recordsNow() ? juce::Colour (0xffff6a5a) : light);
                    g.drawLine (x, 0, x, (float) getHeight(), 1.5f);
                }
            }

            for (int t = 1; t < fruit::kSlots; ++t)
            {
                const float y = yOf (t);
                if (y + trackH < kRulerH || y > getHeight()) continue;
                auto r = juce::Rectangle<float> (0, juce::jmax ((float) kRulerH, y), (float) kHeadW, trackH);
                g.setColour (t == ed.selectedTrack ? trackHead.brighter (0.25f) : trackHead);
                g.fillRect (r.reduced (0, 0.5f));
                g.setColour (light.withAlpha (trackMuted (t) ? 0.4f : 0.85f));
                g.setFont (font (13.0f));
                g.drawText ("Track " + juce::String (t), r.reduced (4, 0).withTrimmedRight (20.0f), juce::Justification::centredLeft);
                if (const auto m = muteBox (t); m.getY() >= (float) kRulerH)   // (7.6.1) M: the track muted
                {
                    if (trackMuted (t)) raised (g, m, 3.0f, loopRed.brighter (0.1f)); else sunken (g, m, 3.0f, juce::Colour (0xff1d3c38), 0.8f);
                    g.setColour (light.withAlpha (trackMuted (t) ? 1.0f : 0.5f));
                    g.setFont (font (11.0f, true));
                    g.drawText ("M", m, juce::Justification::centred);
                }
            }
            g.setColour (toolbar);
            g.fillRect (0, 0, kHeadW, kRulerH);
        }

        // (7.6.1) a muted clip dimmed, a selected one framed
        void paintState (juce::Graphics& g, juce::Rectangle<float> r, bool off, bool chosen)
        {
            if (off) { g.setColour (grid.withAlpha (0.62f)); g.fillRect (r); }
            if (chosen) { g.setColour (selected); g.drawRect (r, 1.8f); }
        }

        std::map<const juce::AudioBuffer<float>*, std::shared_ptr<const clips::Peaks>> peakCache;
        const clips::Peaks& peaksFor (const fruit::Sample& smp)
        {
            if (smp.peaks != nullptr) return *smp.peaks;
            auto& p = peakCache[smp.audio.get()];
            if (p == nullptr) p = clips::Peaks::of (*smp.audio, 0, smp.audio->getNumSamples());
            return *p;
        }
        double sampleBeats (const fruit::Sample& smp) const { return smp.beats (ed.proc.currentBpm()); }
        // the whole length of a clip's sample as the clip plays it (7.6.1: stretched)
        double soundBeats (const fruit::Clip& c) const
        {
            const auto& samples = ed.proc.song.samples;
            return c.sample > 0 && c.sample <= (int) samples.size() ? sampleBeats (samples[(size_t) c.sample - 1]) * c.sound.stretch : c.length;
        }

        void paintSampleClip (juce::Graphics& g, const fruit::Clip& c, juce::Rectangle<float> r)
        {
            const auto& song = ed.proc.song;
            const bool ok = c.sample <= (int) song.samples.size();
            const auto body = juce::Colour (0xff1d4a5c), head = juce::Colour (0xff2f7f96);
            g.setColour (c.sample == ed.proc.view.sample ? body.brighter (0.12f) : body);
            g.fillRect (r);
            g.setColour (head);
            g.fillRect (r.withHeight (12.0f));
            g.setColour (light);
            g.setFont (font (11.0f));

            auto top = r.withHeight (12.0f).withLeft (juce::jmax (r.getX(), (float) kHeadW)).withRight (juce::jmin (r.getRight(), (float) getWidth())).reduced (4, 0);
            if (ok)
            {
                const auto& smp = song.samples[(size_t) c.sample - 1];

                const auto did = clips::treatmentText (c.sound);   // (7.6.1)
                const auto bpm = did.isNotEmpty() ? did : smp.bpm > 0.0 ? juce::String (smp.bpm, 1) + " BPM" + (smp.stretch ? " > song" : "") : juce::String ("no tempo found");
                const float bw = juce::jmin (top.getWidth() * 0.6f, juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), bpm) + 4.0f);
                if (top.getWidth() > 90.0f) g.drawText (bpm, top.removeFromRight (bw), juce::Justification::centredRight);
                g.drawText ("Sample " + juce::String (c.sample) + "  " + smp.name, top, juce::Justification::centredLeft, true);
                if (smp.audio != nullptr)
                {
                    const auto& pk = peaksFor (smp);
                    auto wave = r.withTrimmedTop (13.0f).reduced (0, 1);
                    // (as it is drawn: the sample itself, at the speed Stretch to the song's tempo gives it)
                    const double secondsPerBeat = 60.0 / (smp.stretch && smp.bpm > 0.0 ? smp.bpm : ed.proc.currentBpm());
                    const float mid = wave.getCentreY(), half = wave.getHeight() * 0.5f;
                    g.setColour (juce::Colour (0xff9fe6f2));
                    const float x0 = juce::jmax (r.getX(), (float) kHeadW), x1 = juce::jmin (r.getRight(), (float) getWidth());
                    const int total = smp.audio->getNumSamples();
                    for (float x = std::floor (x0); x < x1; x += 1.0f)
                    {
                        const double t = ((x - r.getX()) / pxPerBeat + c.offset) * secondsPerBeat;
                        float lo = 0.0f, hi = 0.0f;
                        if (! clips::waveRange (c.sound, *smp.audio, pk, smp.rate, 0, total, t, t + secondsPerBeat / pxPerBeat, lo, hi)) continue;
                        g.fillRect (juce::Rectangle<float> (x, mid - hi * half, 1.0f, juce::jmax (1.0f, (hi - lo) * half)));
                    }
                    paintFades (g, c, r, wave);
                }
            }
            else g.drawText ("Sample " + juce::String (c.sample), top, juce::Justification::centredLeft);
            g.setColour (darkText.withAlpha (0.8f));
            g.drawRect (r, 1.0f);
        }

        // (7.5.3) a sample clip's fades: shaded over its waveform, the gain's curve, a handle each in its header
        void paintFades (juce::Graphics& g, const fruit::Clip& c, juce::Rectangle<float> r, juce::Rectangle<float> wave)
        {
            auto gainAt = [&c] (double b)   // (b: beats into the clip)
            {
                double v = 1.0;
                if (c.fadeIn > 0.0 && b < c.fadeIn) v *= std::sin (juce::MathConstants<double>::halfPi * b / c.fadeIn);
                if (c.fadeOut > 0.0 && c.length - b < c.fadeOut) v *= std::sin (juce::MathConstants<double>::halfPi * juce::jmax (0.0, c.length - b) / c.fadeOut);
                return (float) v;
            };
            for (int side = 0; side < 2; ++side)
            {
                const double len = side == 0 ? c.fadeIn : c.fadeOut;
                if (len <= 0.0) continue;
                const double b0 = side == 0 ? 0.0 : c.length - len, b1 = side == 0 ? len : c.length;
                juce::Path shade, line;
                shade.startNewSubPath (r.getX() + (float) (b0 * pxPerBeat), wave.getY());
                const int steps = juce::jlimit (4, 200, (int) (len * pxPerBeat / 3.0));
                for (int k = 0; k <= steps; ++k)
                {
                    const double b = b0 + (b1 - b0) * k / steps;
                    const juce::Point<float> pt (r.getX() + (float) (b * pxPerBeat), wave.getBottom() - gainAt (b) * wave.getHeight());
                    shade.lineTo (pt);
                    if (k == 0) line.startNewSubPath (pt); else line.lineTo (pt);
                }
                shade.lineTo (r.getX() + (float) (b1 * pxPerBeat), wave.getY());
                shade.closeSubPath();
                g.setColour (juce::Colours::black.withAlpha (0.35f));
                g.fillPath (shade);
                g.setColour (light.withAlpha (0.9f));
                g.strokePath (line, juce::PathStrokeType (1.2f));
            }
            // the handles (drag them along the header)
            g.setColour (light);
            const float hx0 = r.getX() + (float) (c.fadeIn * pxPerBeat), hx1 = r.getRight() - (float) (c.fadeOut * pxPerBeat);
            g.fillRect (juce::Rectangle<float> (juce::jlimit (r.getX(), r.getRight() - 6.0f, hx0 - 3.0f), r.getY() + 2.0f, 6.0f, 8.0f));
            g.fillRect (juce::Rectangle<float> (juce::jlimit (r.getX(), r.getRight() - 6.0f, hx1 - 3.0f), r.getY() + 2.0f, 6.0f, 8.0f));
        }

        //=== (7.6.1) what the Clip menu does, to the selection or the clip it was opened on ===
        std::vector<fruit::Clip*> chosenClips()
        {
            std::vector<fruit::Clip*> v;
            for (auto& c : ed.proc.song.clips) if (sel.count (c.uid) > 0) v.push_back (&c);
            return v;
        }
        std::vector<fruit::AutoClip*> chosenAutos()
        {
            std::vector<fruit::AutoClip*> v;
            for (auto& a : ed.proc.song.autos) if (sel.count (a.uid) > 0) v.push_back (&a);
            return v;
        }
        void edited (const std::shared_ptr<const fruit::Song>& was, int filledPattern = 0) { ed.proc.songChanged(); ed.proc.commitEdit (was, filledPattern); ed.refreshAll(); }

        // a sample clip at another speed: its length, its place in the sample and its fades follow
        static void setStretch (fruit::Clip& c, double to)
        {
            to = juce::jlimit (0.05, 20.0, to);
            const double k = to / c.sound.stretch;
            c.sound.stretch = to;
            c.length *= k; c.offset *= k; c.fadeIn *= k; c.fadeOut *= k;
            c.sound.dropOwn();
        }
        void eraseChosen()
        {
            auto& song = ed.proc.song;
            const auto was = ed.proc.snapshot();
            song.clips.erase (std::remove_if (song.clips.begin(), song.clips.end(), [this] (const fruit::Clip& c) { return sel.count (c.uid) > 0; }), song.clips.end());
            song.autos.erase (std::remove_if (song.autos.begin(), song.autos.end(), [this] (const fruit::AutoClip& a) { return sel.count (a.uid) > 0; }), song.autos.end());
            sel.clear();
            edited (was);
        }
        void duplicateChosen()
        {
            auto& song = ed.proc.song;
            const auto was = ed.proc.snapshot();
            double from = 1.0e15, to = 0.0;
            for (auto* c : chosenClips()) { from = juce::jmin (from, c->start); to = juce::jmax (to, c->start + c->length); }
            for (auto* a : chosenAutos()) { from = juce::jmin (from, a->start); to = juce::jmax (to, a->start + a->length); }
            if (to <= from) return;
            const double by = juce::jmax (0.25, std::ceil ((to - from) / juce::jmax (0.25, snapNow()) - 1.0e-6) * juce::jmax (0.25, snapNow()));
            std::vector<fruit::Clip> cs;
            std::vector<fruit::AutoClip> as;
            for (auto* c : chosenClips()) { auto n = *c; n.uid = FruitProcessor::newUid(); n.start += by; cs.push_back (n); }
            for (auto* a : chosenAutos()) { auto n = *a; n.uid = FruitProcessor::newUid(); n.start += by; as.push_back (n); }
            sel.clear();
            for (auto& c : cs) { sel.insert (c.uid); song.clips.push_back (c); }
            for (auto& a : as) { sel.insert (a.uid); song.autos.push_back (a); }
            edited (was);
        }

        void clipMenu()
        {
            auto& song = ed.proc.song;
            const auto cs = chosenClips();
            const auto as = chosenAutos();
            juce::PopupMenu m;
            if (cs.empty() && as.empty())
            {
                m.addItem (1, "Select everything", ! song.clips.empty() || ! song.autos.empty());
                m.addItem (2, "Select everything on Track " + juce::String (ed.selectedTrack));
                m.addSeparator();
                m.addItem (-1, "Tap a clip first (Draw / Move), or drag a box over some (Select)", false);
            }
            else
            {
                std::vector<const fruit::Clip*> snd;
                for (auto* c : cs) if (c->sample > 0) snd.push_back (c);
                const bool single = cs.size() + as.size() == 1;
                bool allMuted = true;
                for (auto* c : cs) allMuted = allMuted && c->sound.mute;
                for (auto* a : as) allMuted = allMuted && a->mute;
                m.addSectionHeader (single ? juce::String (cs.empty() ? as[0]->label : cs[0]->sample > 0 ? "Sample " + juce::String (cs[0]->sample) : "Pattern " + juce::String (cs[0]->pattern))
                                           : juce::String ((int) (cs.size() + as.size())) + " clips");
                m.addItem (10, "Duplicate right after");
                m.addItem (11, allMuted ? "Unmute" : "Mute");
                m.addItem (12, "Slice at the playhead");
                m.addItem (13, "Delete");
                if (single && ! cs.empty() && cs[0]->sample <= 0) m.addItem (14, "Make its pattern a new one (a copy)");
                if (! snd.empty())
                {
                    m.addSeparator();
                    const auto& f = snd[0]->sound;
                    juce::PopupMenu pitch, level, speed, fades;
                    for (int st : { 12, 7, 5, 4, 3, 2, 1, 0, -1, -2, -3, -4, -5, -7, -12, -24 })
                        pitch.addItem (100 + st, st == 0 ? juce::String ("As it is") : (st > 0 ? "+" : "") + juce::String (st) + " semitones", true, juce::roundToInt (f.semitones) == st);
                    m.addSubMenu ("Pitch", pitch);
                    for (int db : { 6, 3, 0, -3, -6, -9, -12, -18, -24 })
                        level.addItem (200 + db, (db > 0 ? "+" : "") + juce::String (db) + " dB", true, juce::roundToInt (juce::Decibels::gainToDecibels (f.gain)) == db);
                    level.addSeparator();
                    level.addItem (240, "Normalize");
                    m.addSubMenu ("Level", level);
                    speed.addItem (300, "As it is", true, std::abs (f.stretch - 1.0) < 1.0e-6);
                    speed.addItem (301, "Twice as long");
                    speed.addItem (302, "Half as long");
                    speed.addItem (303, "To whole bars");
                    speed.addItem (304, "To the song's tempo", snd[0]->sample <= (int) song.samples.size() && song.samples[(size_t) snd[0]->sample - 1].bpm > 0.0);
                    speed.addSeparator();
                    speed.addItem (305, "Tape: the pitch follows the length", true, f.tape);
                    m.addSubMenu ("Stretch", speed);
                    fades.addItem (320, "None");
                    fades.addItem (321, "Short, both ends");
                    fades.addItem (322, "Crossfade where clips on a track overlap");
                    m.addSubMenu ("Fades", fades);
                    m.addItem (306, "Reverse", true, f.reverse);
                    // (7.6.3) a clip of its own piece of the sound: the rest is not kept in the patch
                    m.addItem (330, "Trim Left: drop the sound before it");
                    m.addItem (331, "Trim Right: drop the sound after it");
                    if (single) { m.addSeparator(); addSampleItems (m, cs[0]->sample); }
                }
                if (! as.empty())
                {
                    m.addSeparator();
                    juce::PopupMenu shape;
                    shape.addItem (400, "Upside down");
                    shape.addItem (401, "Backwards");
                    shape.addSeparator();
                    shape.addItem (402, "Flat");
                    shape.addItem (403, "Ramp up");
                    shape.addItem (404, "Ramp down");
                    shape.addItem (405, "A wave a bar");
                    shape.addItem (406, "A wave a beat");
                    m.addSubMenu ("Curve", shape);
                }
            }
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(),
                             [safe = juce::Component::SafePointer<Grid> (this)] (int r) { if (safe != nullptr && r > 0) safe->clipMenuChosen (r); });
        }

        // a sample's own part of the menu: the mixer insert it plays through, its tempo
        void addSampleItems (juce::PopupMenu& m, int number)
        {
            auto& song = ed.proc.song;
            if (number < 1 || number > (int) song.samples.size()) return;
            const auto& smp = song.samples[(size_t) number - 1];
            const int cur = smp.insert;
            juce::PopupMenu to, all;
            to.addItem (1000, "00  Master", true, cur == 0);
            for (int t = 1; t < fruit::kSlots; ++t)
                if (ed.proc.slots[(size_t) t].synthId >= 0 || ed.proc.inserts[(size_t) t].exists())
                    to.addItem (1000 + t, two (t) + "  " + ed.proc.insertName (t), true, cur == t);
            for (int d = 0; d < 10; ++d)
            {
                juce::PopupMenu tens;
                for (int t = juce::jmax (1, d * 10); t < juce::jmin (fruit::kSlots, d * 10 + 10); ++t) tens.addItem (1000 + t, two (t) + "  " + ed.proc.insertName (t), true, cur == t);
                all.addSubMenu (two (juce::jmax (1, d * 10)) + " - " + two (juce::jmin (fruit::kSlots - 1, d * 10 + 9)), tens);
            }
            to.addSubMenu ("Any insert", all);
            m.addSubMenu ("Plays through mixer insert " + two (cur), to);
            m.addItem (510, smp.bpm > 0.0 ? "Set the song's tempo to " + juce::String (smp.bpm, 1) + " BPM" : juce::String ("Set the song's tempo to this"), smp.bpm > 0.0);
            m.addItem (511, "Stretch the sample to the song's tempo", smp.bpm > 0.0, smp.stretch);
            m.addItem (512, "Its tempo is half of that", smp.bpm >= 40.0);
            m.addItem (513, "Its tempo is double that", smp.bpm > 0.0 && smp.bpm <= 400.0);
            m.addItem (514, "Remove Sample " + juce::String (number) + " (all its clips)");
        }

        void clipMenuChosen (int r)
        {
            auto& song = ed.proc.song;
            const auto was = ed.proc.snapshot();
            if (r == 1 || r == 2)
            {
                sel.clear();
                for (const auto& c : song.clips) if (r == 1 || c.track == ed.selectedTrack) sel.insert (c.uid);
                for (const auto& a : song.autos) if (r == 1 || a.track == ed.selectedTrack) sel.insert (a.uid);
                repaint();
                return;
            }
            const auto cs = chosenClips();
            const auto as = chosenAutos();
            if (cs.empty() && as.empty()) return;
            if (r == 330 || r == 331)
            {
                std::vector<int> uids;
                for (auto* c : cs) if (c->sample > 0) uids.push_back (c->uid);
                ed.proc.trimClips (std::move (uids), r == 330, [safe = juce::Component::SafePointer<Grid> (this)] { if (safe != nullptr) safe->ed.refreshAll(); });
                return;
            }
            int filled = 0;   // (the pattern Make Unique copies into)
            if (r == 10) { duplicateChosen(); return; }
            if (r == 13) { eraseChosen(); return; }
            if (r == 11)
            {
                bool allMuted = true;
                for (auto* c : cs) allMuted = allMuted && c->sound.mute;
                for (auto* a : as) allMuted = allMuted && a->mute;
                for (auto* c : cs) c->sound.mute = ! allMuted;
                for (auto* a : as) a->mute = ! allMuted;
            }
            else if (r == 12)
            {
                const double at = ed.proc.getMode() == FruitProcessor::Mode::song ? ed.proc.getPosition() : juce::jmax (0.0, ed.proc.getStartMark());
                std::vector<std::pair<int, int>> cut;
                for (int i = 0; i < (int) song.clips.size(); ++i) if (sel.count (song.clips[(size_t) i].uid) > 0) cut.push_back ({ 1, i });
                for (int i = 0; i < (int) song.autos.size(); ++i) if (sel.count (song.autos[(size_t) i].uid) > 0) cut.push_back ({ 2, i });
                for (const auto& [kind, i] : cut) sliceAt (kind, i, snapped (at));
            }
            else if (r == 14)
            {
                for (int p = 1; p < fruit::kSlots; ++p)
                {
                    bool used = ! song.patterns[(size_t) p].notes.empty();
                    for (const auto& c : song.clips) used = used || (c.sample <= 0 && c.pattern == p);
                    if (used) continue;
                    song.patterns[(size_t) p] = song.patterns[(size_t) juce::jlimit (1, fruit::kSlots - 1, cs[0]->pattern)];
                    filled = p;
                    cs[0]->pattern = p;
                    ed.currentPattern = p;
                    break;
                }
            }
            else if (r >= 1000 || (r >= 510 && r <= 514))
            {
                const int number = cs.empty() ? 0 : cs[0]->sample;
                if (number < 1 || number > (int) song.samples.size()) return;
                const auto& sm = song.samples[(size_t) number - 1];
                if (r >= 1000) ed.proc.setSampleInsert (number, r - 1000);
                if (r == 510) ed.proc.setSongTempo (sm.bpm);
                if (r == 511) ed.proc.setSampleStretch (number, ! sm.stretch);
                if (r == 512) ed.proc.setSampleBpm (number, sm.bpm * 0.5);
                if (r == 513) ed.proc.setSampleBpm (number, sm.bpm * 2.0);
                if (r == 514) { sel.clear(); ed.proc.removeSample (number); }
                ed.proc.commitEdit (was);
                ed.refreshAll();
                return;
            }
            else if (r >= 400 && r <= 406)
            {
                for (auto* a : as)
                {
                    auto& p = a->points;
                    if (r == 400) for (auto& q : p) q.y = 1.0f - q.y;
                    if (r == 401) { for (auto& q : p) q.x = 1.0f - q.x; std::reverse (p.begin(), p.end()); }
                    if (r == 402) { const float v = a->valueAt (0.0f); p = { { 0.0f, v }, { 1.0f, v } }; }
                    if (r == 403) p = { { 0.0f, 0.0f }, { 1.0f, 1.0f } };
                    if (r == 404) p = { { 0.0f, 1.0f }, { 1.0f, 0.0f } };
                    if (r == 405 || r == 406)
                    {
                        const int waves = juce::jlimit (1, 256, (int) std::round (a->length / (r == 405 ? 4.0 : 1.0)));
                        p.clear();
                        for (int k = 0; k <= waves * 8; ++k)
                            p.push_back ({ (float) k / (float) (waves * 8), 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) k / 8.0f) });
                    }
                }
            }
            else
            {
                bool reversed = false, taped = false, first = true;
                for (auto* c : cs)
                {
                    if (c->sample < 1 || c->sample > (int) song.samples.size()) continue;
                    auto& s = c->sound;
                    const auto& smp = song.samples[(size_t) c->sample - 1];
                    if (first) { reversed = s.reverse; taped = s.tape; first = false; }
                    if (r >= 76 && r <= 112) { s.semitones = (float) (r - 100); s.dropOwn(); }
                    if (r >= 176 && r <= 206) s.gain = juce::Decibels::decibelsToGain ((float) (r - 200));
                    if (r == 240 && smp.audio != nullptr)
                    {
                        // its loudest sample at full level
                        const double spb = 60.0 / (smp.stretch && smp.bpm > 0.0 ? smp.bpm : ed.proc.currentBpm());
                        auto plain = s;
                        plain.gain = 1.0f;
                        float lo = 0.0f, hi = 0.0f;
                        if (clips::waveRange (plain, *smp.audio, peaksFor (smp), smp.rate, 0, smp.audio->getNumSamples(), c->offset * spb, (c->offset + c->length) * spb, lo, hi))
                            if (const float peak = juce::jmax (-lo, hi); peak > 1.0e-4f) s.gain = juce::jmin (4.0f, 0.98f / peak);
                    }
                    if (r == 300) setStretch (*c, 1.0);
                    if (r == 301) setStretch (*c, s.stretch * 2.0);
                    if (r == 302) setStretch (*c, s.stretch * 0.5);
                    if (r == 303) setStretch (*c, s.stretch * juce::jmax (4.0, std::round (c->length / 4.0) * 4.0) / c->length);
                    if (r == 304 && smp.bpm > 0.0 && ! smp.stretch) setStretch (*c, smp.bpm / ed.proc.currentBpm());
                    if (r == 305) { s.tape = ! taped; s.dropOwn(); }
                    if (r == 306) { c->offset = juce::jmax (0.0, soundBeats (*c) - c->offset - c->length); s.reverse = ! reversed; s.dropOwn(); }
                    if (r == 320) c->fadeIn = c->fadeOut = 0.0;
                    if (r == 321) { c->fadeIn = c->fadeOut = juce::jmin (0.25, c->length * 0.25); }
                    if (r == 322)
                        for (const auto& o : song.clips)
                            if (o.uid != c->uid && o.track == c->track && o.sample > 0)
                            {
                                if (o.start > c->start && o.start < c->start + c->length) c->fadeOut = c->start + c->length - o.start;
                                if (o.start < c->start && o.start + o.length > c->start) c->fadeIn = juce::jmin (c->length, o.start + o.length - c->start);
                            }
                    fitFades (*c);
                }
            }
            edited (was, filled);
        }

        std::pair<int, int> hitTest (juce::Point<float> p)
        {
            auto& song = ed.proc.song;
            for (int i = (int) song.autos.size(); --i >= 0;)
                if (clipRect (song.autos[(size_t) i].track, song.autos[(size_t) i].start, song.autos[(size_t) i].length).contains (p)) return { 2, i };
            for (int i = (int) song.clips.size(); --i >= 0;)
                if (clipRect (song.clips[(size_t) i].track, song.clips[(size_t) i].start, song.clips[(size_t) i].length).contains (p)) return { 1, i };
            return { 0, -1 };
        }
        int uidOf (int kind, int i) const { return kind == 1 ? ed.proc.song.clips[(size_t) i].uid : kind == 2 ? ed.proc.song.autos[(size_t) i].uid : 0; }
        void show (const fruit::Clip& c)   // (a clip touched: its track, its sample or pattern)
        {
            ed.selectedTrack = c.track;
            if (c.sample > 0) ed.proc.view.sample = c.sample;
            else if (c.pattern != ed.currentPattern || ed.proc.view.sample != 0) ed.patternSelected (c.pattern);
        }
        void grabMany()
        {
            grabbed.clear();
            for (const auto& c : ed.proc.song.clips) if (sel.count (c.uid) > 0) grabbed.push_back ({ c.uid, c.start, c.track });
            for (const auto& a : ed.proc.song.autos) if (sel.count (a.uid) > 0) grabbed.push_back ({ a.uid, a.start, a.track });
            mode = moveMany;
        }
        // Mute and Erase go over every clip the finger passes, each once
        void paintOver (juce::Point<float> p)
        {
            const auto [kind, i] = hitTest (p);
            if (kind == 0 || p.x < (float) kHeadW || p.y < (float) kRulerH) return;
            auto& song = ed.proc.song;
            const int uid = uidOf (kind, i);
            if (painted.count (uid) > 0) return;
            if (mode == paintErase)
            {
                sel.erase (uid);
                if (kind == 1) song.clips.erase (song.clips.begin() + i); else song.autos.erase (song.autos.begin() + i);
            }
            else
            {
                bool& mute = kind == 1 ? song.clips[(size_t) i].sound.mute : song.autos[(size_t) i].mute;
                if (painted.empty()) paintTo = ! mute;
                mute = paintTo;
            }
            painted.insert (uid);
            ed.proc.songChanged();
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            auto& song = ed.proc.song;
            before = ed.proc.snapshot();
            downPos = dragPos = e.position;
            draggedSinceDown = false;
            copyMade = false;
            painted.clear();
            if (e.y < kRulerH)
            {

                if (e.x < kHeadW) return;
                if (e.y >= kStripeH)   // (7.6.1) the bars: Play from there
                {
                    if (e.getNumberOfClicks() >= 2) { ed.proc.clearStartMark(); mode = none; }
                    else { ed.proc.seekSong (snapped (beatAt (e.position.x))); mode = seekDrag; }
                    repaint();
                    return;
                }
                if (e.getNumberOfClicks() >= 2) { song.loopStart = song.loopEnd = 0.0; ed.proc.songChanged(); mode = none; repaint(); return; }
                grabBeat = beatAt (e.position.x);
                const bool set = song.loopEnd > song.loopStart + 0.01;
                const float x0 = xOf (song.loopStart), x1 = xOf (song.loopEnd);
                if (set && std::abs (e.position.x - x0) < 9.0f) mode = loopLeft;
                else if (set && std::abs (e.position.x - x1) < 9.0f) mode = loopRight;
                else if (set && e.position.x > x0 && e.position.x < x1) mode = loopMove;
                else mode = loopNew;
                grabStart = song.loopStart; grabLength = song.loopEnd - song.loopStart;
                return;
            }
            if (e.x < kHeadW)
            {
                const int t = trackAt (e.position.y);
                if (muteBox (t).expanded (4.0f, 4.0f).contains (e.position))   // (7.6.1) M
                {
                    song.trackMute[(size_t) t] = ! song.trackMute[(size_t) t];
                    ed.proc.songChanged();
                    mode = none;
                    repaint();
                    return;
                }
                // (7.5.3) a drag on the track names moves the view, both ways (a tap picks the track)
                ed.selectedTrack = t;
                mode = pan;
                downScrollBeats = scrollBeats;
                downScrollY = scrollY;
                repaint();
                return;
            }
            const auto [kind, i] = hitTest (e.position);
            // (7.6.1) a long press, or a right-click on a sample: the Clip menu
            if (kind != 0 && e.mods.isPopupMenu() && (e.source.isTouch() || (kind == 1 && song.clips[(size_t) i].sample > 0) || sel.size() > 1))
            {
                if (const int uid = uidOf (kind, i); sel.count (uid) == 0) sel = { uid };
                if (kind == 1 && song.clips[(size_t) i].sample > 0) ed.proc.view.sample = song.clips[(size_t) i].sample;
                clipMenu();
                mode = none;
                repaint();
                return;
            }
            if (kind != 0 && (e.mods.isPopupMenu() || (e.getNumberOfClicks() >= 2 && (tool == clips::toolDraw || tool == clips::toolSelect || tool == clips::toolCopy))))
            {
                sel.erase (uidOf (kind, i));
                if (kind == 1) song.clips.erase (song.clips.begin() + i);
                else song.autos.erase (song.autos.begin() + i);
                ed.proc.songChanged();
                mode = none;
                repaint();
                return;
            }
            if (e.mods.isPopupMenu()) return;
            grabBeat = beatAt (e.position.x);

            // (7.6.1) the tools that work the same on every clip
            if (tool == clips::toolSlice) { mode = sliceDrag; return; }
            if (tool == clips::toolMute || tool == clips::toolErase)
            {
                mode = tool == clips::toolMute ? paintMute : paintErase;
                paintOver (e.position);
                repaint();
                return;
            }
            if (tool == clips::toolSelect)
            {
                if (kind != 0)
                {
                    if (const int uid = uidOf (kind, i); sel.count (uid) == 0) { if (! e.mods.isShiftDown()) sel.clear(); sel.insert (uid); }
                    index = i;
                    grabStart = kind == 1 ? song.clips[(size_t) i].start : song.autos[(size_t) i].start;
                    grabTrack = kind == 1 ? song.clips[(size_t) i].track : song.autos[(size_t) i].track;
                    grabMany();
                }
                else { if (! e.mods.isShiftDown()) sel.clear(); mode = boxSelect; }
                repaint();
                return;
            }
            if (tool == clips::toolCurve)
            {
                if (kind != 2) { mode = none; return; }
                auto& a = song.autos[(size_t) i];
                index = i;
                mode = drawAuto;
                ed.selectedTrack = a.track;
                sel = { a.uid };
                lastDrawX = -1.0f;
                mouseDrag (e);
                return;
            }
            if (tool == clips::toolFade || tool == clips::toolLevel || tool == clips::toolStretch)
            {
                mode = none;
                if (kind == 0) return;
                sel = { uidOf (kind, i) };
                index = i;
                if (kind == 1)
                {
                    const auto& c = song.clips[(size_t) i];
                    const bool leftHalf = beatAt (e.position.x) < c.start + c.length * 0.5;
                    grabClip = c;
                    grabStart = c.start; grabLength = c.length; grabOffset = c.offset; grabTrack = c.track;
                    show (c);
                    if (tool == clips::toolStretch) mode = c.sample > 0 ? (leftHalf ? stretchLeft : stretchRight) : (leftHalf ? trimLeft : trimRight);
                    else if (c.sample <= 0) mode = none;
                    else if (tool == clips::toolLevel) mode = levelDrag;
                    else { mode = leftHalf ? fadeInDrag : fadeOutDrag; grabFade = -1.0; mouseDrag (e); }
                }
                else if (tool == clips::toolStretch)
                {
                    // an automation: its curve is stretched with it
                    const auto& a = song.autos[(size_t) i];
                    grabStart = a.start; grabLength = a.length; grabTrack = a.track;
                    mode = beatAt (e.position.x) < a.start + a.length * 0.5 ? stretchLeft : stretchRight;
                    index = -1 - i;
                }
                repaint();
                return;
            }

            // (7.5.3) Copy (or Ctrl / Alt + drag): the drag takes a copy of the clip along (7.6.1: or of the whole selection)
            const bool copying = kind != 0 && (tool == clips::toolCopy || e.mods.isCtrlDown() || e.mods.isAltDown());
            const bool many = kind != 0 && sel.size() > 1 && sel.count (uidOf (kind, i)) > 0;
            if (copying || many)
            {
                grabStart = kind == 1 ? song.clips[(size_t) i].start : song.autos[(size_t) i].start;
                grabTrack = kind == 1 ? song.clips[(size_t) i].track : song.autos[(size_t) i].track;
                if (! many) sel = { uidOf (kind, i) };
                if (kind == 1) show (song.clips[(size_t) i]);
                if (copying)
                {
                    std::vector<fruit::Clip> cs;
                    std::vector<fruit::AutoClip> as;
                    for (auto* c : chosenClips()) { cs.push_back (*c); cs.back().uid = FruitProcessor::newUid(); }
                    for (auto* a : chosenAutos()) { as.push_back (*a); as.back().uid = FruitProcessor::newUid(); }
                    sel.clear();
                    for (auto& c : cs) { sel.insert (c.uid); song.clips.push_back (c); }
                    for (auto& a : as) { sel.insert (a.uid); song.autos.push_back (a); }
                    copyMade = true;
                    ed.proc.songChanged();
                }
                grabMany();
                repaint();
                return;
            }
            if (kind == 1)
            {
                auto& c = song.clips[(size_t) i];
                const auto r = clipRect (c.track, c.start, c.length);
                index = i;
                sel = { c.uid };
                // (7.6.1: a finger gets wider ends, where the clip has the room)
                const float grip = juce::jmin (e.source.isTouch() ? 14.0f : 7.0f, r.getWidth() * 0.25f);
                mode = e.position.x < r.getX() + grip ? trimLeft : e.position.x > r.getRight() - grip ? trimRight : moveClip;
                // (7.5.3) a sample clip's fade handles, in its header
                if (c.sample > 0 && e.position.y < r.getY() + 13.0f)
                {
                    const float hx0 = r.getX() + (float) (c.fadeIn * pxPerBeat), hx1 = r.getRight() - (float) (c.fadeOut * pxPerBeat);
                    const float d0 = std::abs (e.position.x - hx0), d1 = std::abs (e.position.x - hx1);
                    if (juce::jmin (d0, d1) < 9.0f)
                    {
                        mode = d0 <= d1 && ! (d0 == d1 && e.position.x > r.getCentreX()) ? fadeInDrag : fadeOutDrag;
                        grabFade = mode == fadeInDrag ? c.fadeIn : c.fadeOut;
                    }
                }
                grabStart = c.start; grabLength = c.length; grabOffset = c.offset; grabTrack = c.track;
                show (c);
            }
            else if (kind == 2)
            {
                auto& a = song.autos[(size_t) i];
                const auto r = clipRect (a.track, a.start, a.length);
                index = i;
                sel = { a.uid };
                mode = e.position.x < r.getX() + 7 ? autoLeft : e.position.x > r.getRight() - 7 ? autoRight
                     : e.position.y < r.getY() + 13 ? moveAuto : drawAuto;
                grabStart = a.start; grabLength = a.length; grabTrack = a.track; grabPoints = a.points;
                ed.selectedTrack = a.track;
                lastDrawX = -1.0f;
                if (mode == drawAuto) mouseDrag (e);
            }
            else if (tool == clips::toolDraw)
            {

                fruit::Clip c;
                c.track = trackAt (e.position.y);
                c.start = std::floor (grabBeat / snapNow()) * snapNow();
                c.pattern = ed.currentPattern;
                c.length = song.patterns[(size_t) c.pattern].lengthBeats;
                c.uid = FruitProcessor::newUid();
                if (const int sn = ed.proc.view.sample; sn > 0 && sn <= (int) song.samples.size())
                {
                    c.sample = sn;
                    c.pattern = 0;
                    c.length = juce::jmax (0.25, sampleBeats (song.samples[(size_t) sn - 1]));
                }
                song.clips.push_back (c);
                sel = { c.uid };
                index = (int) song.clips.size() - 1;
                mode = moveClip;
                grabStart = c.start; grabLength = c.length; grabOffset = 0; grabTrack = c.track;
                ed.selectedTrack = c.track;
                ed.proc.songChanged();
            }
            repaint();
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            auto& song = ed.proc.song;
            dragPos = e.position;
            if (e.position.getDistanceFrom (downPos) > 6.0f) draggedSinceDown = true;
            if (mode == pan)
            {
                if (! draggedSinceDown) return;
                scrollBeats = juce::jmax (0.0, downScrollBeats - (e.position.x - downPos.x) / pxPerBeat);
                scrollY = juce::jlimit (0.0f, maxScrollY(), downScrollY - (e.position.y - downPos.y));
                repaint();
                return;
            }
            if (mode == seekDrag) { ed.proc.seekSong (snapped (beatAt (e.position.x))); repaint(); return; }
            if (mode == sliceDrag) { repaint(); return; }
            if (mode == paintMute || mode == paintErase) { paintOver (e.position); repaint(); return; }
            const double d = beatAt (e.position.x) - grabBeat;
            if (mode == boxSelect)
            {
                const juce::Rectangle<float> box (downPos, dragPos);
                sel.clear();
                for (const auto& c : song.clips) if (clipRect (c.track, c.start, c.length).intersects (box)) sel.insert (c.uid);
                for (const auto& a : song.autos) if (clipRect (a.track, a.start, a.length).intersects (box)) sel.insert (a.uid);
                repaint();
                return;
            }
            if (mode == moveMany)
            {
                if (! draggedSinceDown) return;
                double by = snapped (grabStart + d) - grabStart;
                int byTracks = trackAt (e.position.y) - trackAt (downPos.y);
                for (const auto& q : grabbed)
                {
                    by = juce::jmax (by, -q.start);
                    byTracks = juce::jlimit (1 - q.track, fruit::kSlots - 1 - q.track, byTracks);
                }
                for (const auto& q : grabbed)
                {
                    for (auto& c : song.clips) if (c.uid == q.uid) { c.start = q.start + by; c.track = q.track + byTracks; }
                    for (auto& a : song.autos) if (a.uid == q.uid) { a.start = q.start + by; a.track = q.track + byTracks; }
                }
                ed.proc.songChanged();
                repaint();
                return;
            }
            if (mode == levelDrag)
            {
                if (index < 0 || index >= (int) song.clips.size()) return;
                auto& s = song.clips[(size_t) index].sound;
                const float db = juce::jlimit (-60.0f, 12.0f, juce::Decibels::gainToDecibels (juce::jmax (0.001f, grabClip.sound.gain), -60.0f) - (e.position.y - downPos.y) * 0.2f);
                s.gain = db <= -59.9f ? 0.0f : std::abs (db) < 0.3f ? 1.0f : juce::Decibels::decibelsToGain (db);
                ed.proc.songChanged();
                repaint();
                return;
            }
            if (mode == stretchLeft || mode == stretchRight)
            {
                const bool isAuto = index < 0;
                const int i = isAuto ? -1 - index : index;
                if (i >= (int) (isAuto ? song.autos.size() : song.clips.size())) return;
                double ns = grabStart, nl = grabLength;
                if (mode == stretchRight) nl = juce::jmax (least(), snapped (grabStart + grabLength + d) - grabStart);
                else { ns = juce::jlimit (0.0, grabStart + grabLength - least(), snapped (grabStart + d)); nl = grabStart + grabLength - ns; }
                if (isAuto) { song.autos[(size_t) i].start = ns; song.autos[(size_t) i].length = nl; }
                else
                {
                    auto& c = song.clips[(size_t) i];
                    const auto uid = c.uid;
                    c = grabClip;
                    c.uid = uid;
                    if (draggedSinceDown)
                    {
                        setStretch (c, grabClip.sound.stretch * nl / grabLength);
                        if (mode == stretchLeft) c.start = grabStart + grabLength - c.length;
                    }
                }
                ed.proc.songChanged();
                repaint();
                return;
            }
            if (mode == fadeInDrag || mode == fadeOutDrag)
            {
                if (index < 0 || index >= (int) song.clips.size()) return;
                auto& c = song.clips[(size_t) index];
                if (grabFade < 0.0)   // (7.6.1) the Fade tool: right to where the finger is
                {
                    const double at = beatAt (e.position.x);
                    if (mode == fadeInDrag) c.fadeIn = juce::jlimit (0.0, juce::jmax (0.0, c.length - c.fadeOut), at - c.start);
                    else c.fadeOut = juce::jlimit (0.0, juce::jmax (0.0, c.length - c.fadeIn), c.start + c.length - at);
                }
                else
                {
                    const double moveBy = (e.position.x - downPos.x) / pxPerBeat;
                    if (mode == fadeInDrag) c.fadeIn = juce::jlimit (0.0, juce::jmax (0.0, c.length - c.fadeOut), grabFade + moveBy);
                    else c.fadeOut = juce::jlimit (0.0, juce::jmax (0.0, c.length - c.fadeIn), grabFade - moveBy);
                }
                ed.proc.songChanged();
                repaint();
                return;
            }
            if (mode == loopNew || mode == loopMove || mode == loopLeft || mode == loopRight)
            {
                const double bar = juce::jmax (snapNow(), 1.0);
                auto q = [bar] (double b) { return std::round (b / bar) * bar; };
                if (mode == loopNew)
                {
                    const double a = q (grabBeat), b = q (beatAt (e.position.x));
                    if (std::abs (b - a) >= bar) { song.loopStart = juce::jmin (a, b); song.loopEnd = juce::jmax (a, b); }
                }
                else if (mode == loopMove) { song.loopStart = juce::jmax (0.0, q (grabStart + d)); song.loopEnd = song.loopStart + grabLength; }
                else if (mode == loopLeft) song.loopStart = juce::jlimit (0.0, grabStart + grabLength - bar, q (grabStart + d));
                else song.loopEnd = juce::jmax (grabStart + bar, q (grabStart + grabLength + d));
                ed.proc.songChanged();
                repaint();
                return;
            }
            if (mode == moveClip || mode == trimLeft || mode == trimRight)
            {
                if (index < 0 || index >= (int) song.clips.size()) return;
                auto& c = song.clips[(size_t) index];
                if (mode == moveClip)
                {
                    c.start = juce::jmax (0.0, snapped (grabStart + d));
                    c.track = trackAt (e.position.y);
                }
                else if (mode == trimLeft)
                {
                    // (7.6.1: the start goes to the grid; a sample's cannot come before its beginning)
                    const double lowest = juce::jmax (0.0, c.sample > 0 ? grabStart - grabOffset : 0.0);
                    const double nd = juce::jlimit (lowest, juce::jmax (lowest, grabStart + grabLength - least()), snapped (grabStart + d)) - grabStart;
                    c.start = grabStart + nd;
                    c.length = grabLength - nd;
                    c.offset = grabOffset + nd;
                    if (c.sample <= 0 && c.offset < 0.0)   // (a pattern widened to the left: it begins earlier in its loop)
                    {
                        const double L = juce::jmax (0.25, song.patterns[(size_t) juce::jlimit (1, fruit::kSlots - 1, c.pattern)].lengthBeats);
                        c.offset += std::ceil (-c.offset / L) * L;
                    }
                }
                else
                    c.length = juce::jmax (least(), snapped (grabStart + grabLength + d) - grabStart);
                if (c.sample > 0 && c.sample <= (int) song.samples.size())
                    c.length = juce::jmin (c.length, juce::jmax (0.25, soundBeats (c) - c.offset));
                fitFades (c);
                ed.proc.songChanged();
            }
            else if (mode == moveAuto || mode == autoLeft || mode == autoRight)
            {
                if (index < 0 || index >= (int) song.autos.size()) return;
                auto& a = song.autos[(size_t) index];
                if (mode == moveAuto)
                {
                    a.start = juce::jmax (0.0, snapped (grabStart + d));
                    a.track = trackAt (e.position.y);
                }
                else
                {

                    double ns = grabStart, nl = grabLength;
                    if (mode == autoLeft) { ns = juce::jlimit (0.0, grabStart + grabLength - least(), snapped (grabStart + d)); nl = grabStart + grabLength - ns; }
                    else nl = juce::jmax (least(), snapped (grabStart + grabLength + d) - grabStart);
                    fruit::AutoClip old = a;
                    old.start = grabStart; old.length = grabLength; old.points = grabPoints;
                    const auto part = autoPart (old, ns, nl);
                    a.start = ns; a.length = nl; a.points = part.points;
                }
                ed.proc.songChanged();
            }
            else if (mode == drawAuto)
            {

                if (index < 0 || index >= (int) song.autos.size()) return;
                auto& a = song.autos[(size_t) index];
                auto body = clipRect (a.track, a.start, a.length).withTrimmedTop (13.0f).reduced (1, 2);
                const float x = juce::jlimit (0.0f, 1.0f, (e.position.x - body.getX()) / juce::jmax (1.0f, body.getWidth()));
                const float y = juce::jlimit (0.0f, 1.0f, (body.getBottom() - e.position.y) / juce::jmax (1.0f, body.getHeight()));
                const float x0 = lastDrawX < 0 ? x : juce::jmin (x, lastDrawX), x1 = lastDrawX < 0 ? x : juce::jmax (x, lastDrawX);
                const float gap = 0.5f / juce::jmax (1.0f, body.getWidth() / 6.0f);
                a.points.erase (std::remove_if (a.points.begin(), a.points.end(),
                                                [x0, x1, gap] (const juce::Point<float>& p) { return p.x >= x0 - gap && p.x <= x1 + gap; }),
                                a.points.end());
                a.points.push_back ({ x, y });
                std::sort (a.points.begin(), a.points.end(), [] (const auto& p, const auto& q) { return p.x < q.x; });
                if (a.points.front().x > 0.0f) a.points.insert (a.points.begin(), { 0.0f, a.points.front().y });
                if (a.points.back().x < 1.0f) a.points.push_back ({ 1.0f, a.points.back().y });
                lastDrawX = x;
                ed.proc.songChanged();
            }
            repaint();
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            auto& song = ed.proc.song;
            if (mode == sliceDrag)
            {
                // (7.5.3) a tap cuts the clip there, on the grid's step (7.6.1: a drag every clip the line crosses)
                bool cut = false;
                if (! draggedSinceDown)
                {
                    const auto [kind, i] = hitTest (downPos);
                    if (kind != 0) cut = sliceAt (kind, i, snapped (beatAt (downPos.x)));
                }
                else
                {
                    const juce::Line<float> line (downPos, e.position);
                    auto crossed = [&] (int track, double start, double length) -> double
                    {
                        const auto r = clipRect (track, start, length);
                        const float y = r.getCentreY(), y0 = juce::jmin (line.getStartY(), line.getEndY()), y1 = juce::jmax (line.getStartY(), line.getEndY());
                        if (r.getBottom() < y0 || r.getY() > y1) return -1.0;
                        const float dy = line.getEndY() - line.getStartY();
                        const float k = std::abs (dy) < 1.0f ? 0.0f : juce::jlimit (0.0f, 1.0f, (y - line.getStartY()) / dy);
                        const float x = line.getStartX() + (line.getEndX() - line.getStartX()) * k;
                        return x > r.getX() && x < r.getRight() ? snapped (beatAt (x)) : -1.0;
                    };
                    for (int i = 0, n = (int) song.clips.size(); i < n; ++i)
                    {
                        const auto c = song.clips[(size_t) i];
                        if (const double at = crossed (c.track, c.start, c.length); at >= 0.0) cut = sliceAt (1, i, at) || cut;
                    }
                    for (int i = 0, n = (int) song.autos.size(); i < n; ++i)
                    {
                        const auto a = song.autos[(size_t) i];
                        if (const double at = crossed (a.track, a.start, a.length); at >= 0.0) cut = sliceAt (2, i, at) || cut;
                    }
                }
                if (cut) ed.proc.songChanged();
            }
            // (7.5.3) a copy that was not dragged away is taken back
            if (copyMade && ! draggedSinceDown)
            {
                song.clips.erase (std::remove_if (song.clips.begin(), song.clips.end(), [this] (const fruit::Clip& c) { return sel.count (c.uid) > 0; }), song.clips.end());
                song.autos.erase (std::remove_if (song.autos.begin(), song.autos.end(), [this] (const fruit::AutoClip& a) { return sel.count (a.uid) > 0; }), song.autos.end());
                sel.clear();
                ed.proc.songChanged();
            }
            else if (before != nullptr)
                ed.proc.commitEdit (before);
            // (7.6.1) a tap on one of several selected clips picks it out
            if (mode == moveMany && ! draggedSinceDown && ! copyMade && tool != clips::toolSelect)
            {
                const auto [kind, i] = hitTest (e.position);
                if (kind != 0) sel = { uidOf (kind, i) };
            }
            before = nullptr;
            copyMade = false;
            mode = none; index = -1;
            repaint();
            ed.refreshAll();
        }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            // (7.5.3) Ctrl / Cmd: the zoom across (wider range), Alt: the tracks' height; scrolling by pixels
            if (e.mods.isCommandDown())
                zoomX (w.deltaY > 0 ? 1.15f : 0.87f);
            else if (e.mods.isAltDown())
                zoomY (w.deltaY > 0 ? 1.12f : 0.89f);
            else if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
                scrollBeats = juce::jmax (0.0, scrollBeats - (w.deltaX != 0 ? w.deltaX : w.deltaY) * 480.0 / pxPerBeat);
            else
                scrollY = juce::jlimit (0.0f, maxScrollY(), scrollY - w.deltaY * 150.0f);
            repaint();
        }
    };

    explicit Playlist (FruitEditor& e) : ed (e), gridView (e)
    {
        title = "Playlist - Arrangement";
        play.setTooltip ("Play / Stop the song, from its start, its loop region (the red stripe on the ruler) or where you tapped the ruler's bars (tap twice to clear that)");
        play.onClick = [this]
        {
            if (ed.proc.getMode() == FruitProcessor::Mode::song) ed.proc.stop();
            else ed.proc.playSong();
        };
        loop.setTooltip ("Loop the song (or its loop region), or play it Once");
        loop.onClick = [this] { ed.proc.song.once = ! ed.proc.song.once; ed.proc.songChanged(); refresh(); };
        knobRecord.setTooltip ("New Knob Clip: turn a knob on any synth or effect, then press this - a clip that moves that knob "
                               "appears on the selected track at the playhead (or the start); draw its curve with a finger");
        knobRecord.onClick = [this]
        {
            const auto was = ed.proc.snapshot();
            ed.proc.scanForTurnedKnobs();
            const double at = ed.proc.getMode() == FruitProcessor::Mode::song ? std::floor (ed.proc.getPosition() / 4.0) * 4.0 : std::floor (juce::jmax (0.0, ed.proc.getStartMark()) / 4.0) * 4.0;
            ed.proc.addKnobRecordClip (ed.selectedTrack, at);
            ed.proc.commitEdit (was);
            gridView.repaint();
        };
        // (7.6.1) knobs recorded as they are turned
        for (const char* n : { "Record Knobs: Off", "Record Knobs: Touch", "Record Knobs: Latch" }) recordBox.addItem (n, recordBox.getNumItems() + 1);
        recordBox.setTooltip ("Play the song and turn any knob of its synths and effects: its moves become an automation clip. Touch writes while a knob "
                              "moves, Latch from its first move until the song stops. In a clip of that knob they replace what was there");
        recordBox.onChange = [this] { ed.proc.knobRecord.store (recordBox.getSelectedId() - 1); };
        loadSample.setTooltip ("Load Sample: an audio file of any length (wav, aiff, flac, ogg, mp3) as a clip on the first empty track, at its own speed. Drag it, cut it at its ends, "
                               "tap empty space for another clip of it. Its header shows the tempo found in it; Clip has its pitch, level, stretch "
                               "and the mixer insert it plays through (00, the master, at first)");
        loadSample.onClick = [this]
        {
            chooser = std::make_unique<juce::FileChooser> ("Load Sample", juce::File(), aqp::android::pickerPatterns ("*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3"));

            const juce::Component::SafePointer<Playlist> safe (this);
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                [safe] (const juce::FileChooser& fc)
                {
                    if (safe == nullptr) return;
                    const auto url = fc.getURLResult();
                    if (url.isEmpty()) return;
                    // (a desktop URL is escaped: "My%20Loop.wav")
                    juce::String name = url.isLocalFile() ? url.getLocalFile().getFileName() : juce::URL::removeEscapeChars (url.getFileName());
                   #if JUCE_ANDROID
                    if (auto doc = juce::AndroidDocument::fromDocument (url); doc.hasValue())
                        name = doc.getInfo().getName();
                   #endif
                    if (name.containsChar ('.')) name = name.upToLastOccurrenceOf (".", false, false);
                    const auto path = url.isLocalFile() ? url.getLocalFile().getFullPathName() : juce::String();
                    // (7.6.1) read, measured and packed off the message thread: a file may be hours long
                    ++safe->loading;
                    safe->refresh();
                    juce::Thread::launch ([safe, url, name, path]
                    {
                        auto smp = std::make_shared<fruit::Sample>();
                        juce::String problem;
                        const bool ok = aquanode::audiofile::read (url, [&] (std::unique_ptr<juce::InputStream> in)
                        {
                            *smp = FruitProcessor::prepareSample (std::move (in), name, problem);
                            return smp->audio != nullptr;
                        });
                        if (! ok && problem.isEmpty()) problem = "it could not be opened";
                        smp->path = path;
                        juce::MessageManager::callAsync ([safe, smp, problem]
                        {
                            if (safe == nullptr) return;
                            safe->loading = juce::jmax (0, safe->loading - 1);
                            const auto was = safe->ed.proc.snapshot();
                            if (smp->audio == nullptr || safe->ed.proc.addPrepared (*smp) == 0)
                                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Fruit DAW",
                                    "That file could not be loaded: " + (problem.isNotEmpty() ? problem : juce::String ("the song has 99 samples already")) + ".");
                            safe->ed.proc.commitEdit (was);
                            safe->ed.refreshAll();
                        });
                    });
                });
        };
        saveRegion.setTooltip ("Save Region as FLAC (16 bit, 48 kHz, compression level 8): the loop region (the red stripe on the ruler - drag "
                               "along it to make one, tap it twice to clear it; the whole song without one) as an audio file that loops "
                               "seamlessly - reverb and echo tails of its end are in its start. Press again to call it off");
        saveRegion.onClick = [this]
        {
            if (region != nullptr) { region->stop.store (true); return; }   // (called off)
            juce::String problem;
            auto made = ed.proc.beginRegionRender (fruitflac::kRate, problem);
            if (made == nullptr)
            {
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Fruit DAW", problem);
                return;
            }
            // (7.6.1) played through in the background, however long it is
            region = std::shared_ptr<FruitProcessor::RegionRender> (std::move (made));
            const juce::Component::SafePointer<Playlist> safe (this);
            juce::Thread::launch ([safe, r = region]() mutable
            {
                auto mb = std::make_shared<juce::MemoryBlock>();
                const bool ok = r->run();
                if (ok) *mb = fruitflac::encode (*r->audio);
                juce::MessageManager::callAsync ([safe, r = std::move (r), mb, ok]() mutable
                {
                    if (safe != nullptr) safe->region = nullptr;
                    r = nullptr;   // (the second player goes here, on the message thread)
                    if (safe == nullptr || ! ok) return;
                    safe->refresh();
                    safe->saveAs (mb);
                });
            });
        };
        // (7.5.3) the zoom across in a wider range, the tracks' height too
        zoomIn.onClick = [this] { gridView.zoomX (1.4f); };
        zoomOut.onClick = [this] { gridView.zoomX (1.0f / 1.4f); };
        tallerTracks.onClick = [this] { gridView.zoomY (1.3f); };
        lowerTracks.onClick = [this] { gridView.zoomY (1.0f / 1.3f); };
        zoomIn.setTooltip ("Zoom in across (Ctrl + wheel)");
        zoomOut.setTooltip ("Zoom out across (Ctrl + wheel)");
        tallerTracks.setTooltip ("Taller tracks (Alt + wheel)");
        lowerTracks.setTooltip ("Lower tracks (Alt + wheel)");
        // (7.6.1) the editing modes and the grid, each from a list; Slice and Copy are among them
        for (int i = 0; i < clips::numTools; ++i) toolBox.addItem (clips::toolNames()[i], i + 1);
        toolBox.setSelectedId (1, juce::dontSendNotification);
        toolBox.onChange = [this]
        {
            gridView.tool = juce::jmax (0, toolBox.getSelectedId() - 1);
            toolBox.setTooltip (clips::toolHelp (gridView.tool));
            repaint();
        };
        toolBox.setTooltip (clips::toolHelp (0));
        paintTitleExtras = [this] (juce::Graphics& g, juce::Rectangle<int> r)
        {
            g.setColour (light.withAlpha (0.75f));
            g.setFont (font (11.0f));
            const auto text = gridView.sel.size() > 1 ? juce::String ((int) gridView.sel.size()) + " clips selected" : ed.proc.rendersClips() ? juce::String ("Stretching ...") : clips::toolHelp (gridView.tool);
            g.drawText (text, r.withTrimmedLeft (190).reduced (8, 0), juce::Justification::centredRight, true);
        };
        for (const auto& s : clips::snapChoices()) snapBox.addItem (s.name, snapBox.getNumItems() + 1);
        snapBox.setSelectedId (1, juce::dontSendNotification);
        snapBox.setTooltip ("The grid clips snap to (Auto follows the zoom)");
        snapBox.onChange = [this] { gridView.snap = clips::snapChoices()[(size_t) juce::jmax (0, snapBox.getSelectedId() - 1)].beats; gridView.repaint(); };
        clipButton.setTooltip ("Clip: what can be done to the selected clips - pitch, level, stretch, fades, reverse, curve shapes, mute, duplicate, delete");
        clipButton.onClick = [this] { gridView.clipMenu(); };
        undoButton.setTooltip ("Undo the last edit of the playlist");
        redoButton.setTooltip ("Redo");
        undoButton.onClick = [this] { ed.proc.undo (false); ed.refreshAll(); };
        redoButton.onClick = [this] { ed.proc.undo (true); ed.refreshAll(); };
        for (auto* c : std::initializer_list<juce::Component*> { &play, &loop, &loadSample, &saveRegion, &recordBox, &knobRecord, &zoomIn, &zoomOut, &patternList, &gridView,
                                                                 &toolBox, &snapBox, &clipButton, &undoButton, &redoButton, &tallerTracks, &lowerTracks })
            addAndMakeVisible (c);
        for (auto* c : { &toolBox, &snapBox, &recordBox })
        {
            c->setColour (juce::ComboBox::backgroundColourId, nameBtn.darker (0.25f));
            c->setColour (juce::ComboBox::textColourId, darkText);
            c->setColour (juce::ComboBox::arrowColourId, darkText);
            c->setColour (juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
        }
        patternList.ed = &ed;
    }

    void saveAs (std::shared_ptr<juce::MemoryBlock> mb)
    {
        chooser = std::make_unique<juce::FileChooser> ("Save Region as FLAC",
            juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Fruit DAW region.flac"), "*.flac");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
            [mb] (const juce::FileChooser& fc)
            {
                const auto destination = fc.getURLResult();
                if (destination.isEmpty()) return;
                const auto problem = mb->getSize() > 0 ? aqp::files::writeDocument (destination, mb->getData(), mb->getSize()) : juce::String ("it could not be encoded");
                if (problem.isNotEmpty())
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Fruit DAW", "Could not save the region: " + problem + ".");
            });
    }

    struct PatternList : public juce::Component
    {
        FruitEditor* ed = nullptr;
        float scroll = 0;
        void paint (juce::Graphics& g) override
        {
            g.fillAll (fruitui::patternList);
            g.setFont (font (13.0f));

            const int ns = (int) ed->proc.song.samples.size();
            for (int row = 0; row < ns + fruit::kSlots - 1; ++row)
            {
                auto r = juce::Rectangle<float> (0, (float) row * 22.0f - scroll, (float) getWidth(), 22.0f);
                if (r.getBottom() < 0 || r.getY() > getHeight()) continue;
                if (row < ns)
                {
                    const auto& smp = ed->proc.song.samples[(size_t) row];
                    if (row + 1 == ed->proc.view.sample) { g.setColour (juce::Colour (0xff2f7f96).withAlpha (0.55f)); g.fillRect (r); }
                    g.setColour (juce::Colour (0xff9fe6f2));
                    auto t = r.reduced (8, 0);
                    g.setFont (font (11.0f));
                    if (smp.bpm > 0.0) g.drawText (juce::String (juce::roundToInt (smp.bpm)), t.removeFromRight (26.0f), juce::Justification::centredRight);
                    g.setFont (font (13.0f));
                    g.drawText ("Sample " + juce::String (row + 1), t, juce::Justification::centredLeft, true);
                    continue;
                }
                const int p = row - ns + 1;
                const bool used = ! ed->proc.song.patterns[(size_t) p].notes.empty();
                if (p == ed->currentPattern && ed->proc.view.sample == 0) { g.setColour (stepOn.withAlpha (0.3f)); g.fillRect (r); }
                g.setColour (used ? light : light.withAlpha (0.35f));
                g.drawText ("Pattern " + juce::String (p), r.reduced (8, 0), juce::Justification::centredLeft);
            }
        }
        void mouseUp (const juce::MouseEvent& e) override
        {
            if (e.mouseWasDraggedSinceMouseDown()) return;
            const int ns = (int) ed->proc.song.samples.size();
            const int row = (int) ((e.position.y + scroll) / 22.0f);
            if (row < ns) { ed->proc.view.sample = row + 1; ed->refreshAll(); }
            else ed->patternSelected (juce::jlimit (1, fruit::kSlots - 1, row - ns + 1));
        }
        void mouseDrag (const juce::MouseEvent& e) override { scroll = juce::jlimit (0.0f, 22.0f * 99 - getHeight(), scroll - (float) e.getDistanceFromDragStartY() * 0.1f); repaint(); }
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
        { scroll = juce::jlimit (0.0f, juce::jmax (0.0f, 22.0f * 99 - getHeight()), scroll - w.deltaY * 120.0f); repaint(); }
    };

    void refresh()
    {
        play.setToggleState (ed.proc.getMode() == FruitProcessor::Mode::song, juce::dontSendNotification);
        play.setButtonText (ed.proc.getMode() == FruitProcessor::Mode::song ? "Stop" : "Play Song");
        loop.setButtonText (ed.proc.song.once ? "Once" : "Loop");
        recordBox.setSelectedId (ed.proc.knobRecord.load() + 1, juce::dontSendNotification);
        recordBox.setColour (juce::ComboBox::backgroundColourId, ed.proc.knobRecord.load() != 0 ? loopRed.brighter (0.35f) : nameBtn.darker (0.25f));
        loadSample.setButtonText (loading > 0 ? "Loading ..." : "Load Sample");
        saveRegion.setButtonText (region != nullptr ? "Saving " + juce::String (juce::roundToInt (region->progress.load() * 100.0f)) + " %" : juce::String ("Save Region"));
        undoButton.setEnabled (ed.proc.canUndo (false));
        redoButton.setEnabled (ed.proc.canUndo (true));
        knobRecord.setButtonText (ed.proc.lastKnob.moduleId >= 0 ? "New Clip: " + ed.proc.lastKnob.label : juce::String ("New Knob Clip"));
        patternList.repaint();
        gridView.repaint();
        repaint (titleArea());
    }
    void resized() override
    {
        // (7.6.1) two rows: the song and its sounds, then the tools
        auto b = body().reduced (6, 4);
        auto bar = b.removeFromTop (28);
        auto put = [] (juce::Rectangle<int>& row, juce::Component& c, int w) { c.setBounds (row.removeFromLeft (w).reduced (0, 1)); row.removeFromLeft (4); };
        put (bar, play, 82);
        put (bar, loop, 50);
        put (bar, loadSample, 92);
        put (bar, saveRegion, 92);
        put (bar, recordBox, 158);
        knobRecord.setBounds (bar.reduced (0, 1));
        b.removeFromTop (2);
        auto row = b.removeFromTop (28);
        put (row, toolBox, 118);
        put (row, snapBox, 100);
        put (row, clipButton, 64);
        put (row, undoButton, 50);
        put (row, redoButton, 50);
        lowerTracks.setBounds (row.removeFromRight (30).reduced (0, 1));
        row.removeFromRight (4);
        tallerTracks.setBounds (row.removeFromRight (30).reduced (0, 1));
        row.removeFromRight (8);
        zoomOut.setBounds (row.removeFromRight (30).reduced (0, 1));
        row.removeFromRight (4);
        zoomIn.setBounds (row.removeFromRight (30).reduced (0, 1));
        b.removeFromTop (4);
        patternList.setBounds (b.removeFromLeft (112));
        b.removeFromLeft (4);
        gridView.setBounds (b);
    }
    FruitEditor& ed;
    Button play { "Play Song" }, loop { "Loop" }, loadSample { "Load Sample" }, saveRegion { "Save Region" }, knobRecord { "New Knob Clip" }, zoomIn { "+" }, zoomOut { "-" };
    Button tallerTracks { "Y+" }, lowerTracks { "Y-" };   // (7.5.3)
    Button clipButton { "Clip ..." }, undoButton { "Undo" }, redoButton { "Redo" };   // (7.6.1)
    juce::ComboBox toolBox, snapBox, recordBox;
    std::unique_ptr<juce::FileChooser> chooser;
    std::shared_ptr<FruitProcessor::RegionRender> region;
    int loading = 0;
    PatternList patternList;
    Grid gridView;
};

struct FruitEditor::Mixer : public Window
{
    struct Strips : public juce::Component
    {
        FruitEditor& ed;
        explicit Strips (FruitEditor& e) : ed (e) {}
        static constexpr int kStripW = 46;
        float scroll = 0;
        int dragInsert = -1, dragKind = 0;
        float grabValue = 0;
        int grabTarget = 0;
        juce::Rectangle<float> stripRect (int i) const { return { (float) (i * kStripW) - scroll, 0.0f, (float) kStripW - 2.0f, (float) getHeight() }; }
        juce::Rectangle<float> faderArea (int i) const { auto r = stripRect (i); return { r.getCentreX() - 6, r.getY() + 112, 12, r.getHeight() - 112 - 74 }; }

        juce::Rectangle<float> panArea (int i) const { auto r = stripRect (i); return { r.getX() + 4, r.getBottom() - 66, r.getWidth() - 8, 12 }; }
        juce::Rectangle<float> invertArea (int i) const { auto r = stripRect (i); return { r.getCentreX() - 12, r.getBottom() - 49, 24, 17 }; }
        juce::Rectangle<float> latencyArea (int i) const { auto r = stripRect (i); return { r.getX() + 1, r.getBottom() - 29, r.getWidth() - 2, 25 }; }
        int insertAt (float x) const { return juce::jlimit (0, fruit::kSlots - 1, (int) ((x + scroll) / kStripW)); }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (mixerBg);
            for (int i = 0; i < fruit::kSlots; ++i)
            {
                auto r = stripRect (i);
                if (r.getRight() < 0 || r.getX() > getWidth()) continue;
                const bool sel = i == ed.selectedInsert;
                {
                    const auto base = sel ? strip.brighter (0.22f) : strip;
                    g.setGradientFill (juce::ColourGradient (base.brighter (0.10f), r.getX(), 0, base.darker (0.12f), r.getRight(), 0, false));
                    g.fillRect (r);
                    g.setColour (juce::Colours::white.withAlpha (0.07f));
                    g.fillRect (r.withWidth (1.0f));
                }
                g.setColour (light);
                g.setFont (font (13.0f, true));
                g.drawText (i == 0 ? juce::String ("M") : juce::String (i), r.withHeight (20), juce::Justification::centred);

                {
                    juce::Graphics::ScopedSaveState ss (g);
                    g.addTransform (juce::AffineTransform::rotation (-juce::MathConstants<float>::halfPi, r.getCentreX(), r.getY() + 66));
                    g.setColour (ed.proc.inserts[(size_t) i].exists() || i == 0 ? light.withAlpha (0.85f) : light.withAlpha (0.35f));
                    g.setFont (font (12.0f));
                    g.drawText (ed.proc.insertName (i), juce::Rectangle<float> (r.getCentreX() - 44, r.getY() + 58, 88, 16), juce::Justification::centred);
                }

                const float lvl = juce::jlimit (0.0f, 1.0f, std::sqrt (ed.proc.meterLevel (i)));
                auto meter = juce::Rectangle<float> (r.getX() + 4, r.getY() + 112, 5, faderArea (i).getHeight());
                g.setColour (juce::Colours::black.withAlpha (0.4f));
                g.fillRect (meter);
                g.setColour (lvl > 0.97f ? loopRed.brighter (0.4f) : stepOn);
                g.fillRect (meter.withTrimmedTop (meter.getHeight() * (1.0f - lvl)));

                auto fa = faderArea (i);
                g.setColour (juce::Colours::black.withAlpha (0.45f));
                g.fillRoundedRectangle (fa.withSizeKeepingCentre (4, fa.getHeight()), 2.0f);
                g.setColour (juce::Colours::white.withAlpha (0.08f));
                g.fillRect (juce::Rectangle<float> (fa.getCentreX() + 2, fa.getY(), 1, fa.getHeight()));
                const float v = juce::jlimit (0.0f, 1.0f, ed.proc.getVolume (i) / 1.25f);
                const float cy = fa.getBottom() - v * fa.getHeight();
                g.setColour (juce::Colours::black.withAlpha (0.30f));
                g.fillRoundedRectangle (juce::Rectangle<float> (r.getCentreX() - 13, cy - 4, 26, 13), 2.0f);
                raised (g, juce::Rectangle<float> (r.getCentreX() - 13, cy - 7, 26, 13), 2.0f, sel ? selected : faderCap, 1.3f);
                g.setColour (darkText.withAlpha (0.6f));
                g.drawHorizontalLine ((int) cy, r.getCentreX() - 10, r.getCentreX() + 10);

                {
                    auto pa = panArea (i);
                    sunken (g, pa, 3.0f, juce::Colour (0xff1d3c38), 0.8f);
                    const float pan = ed.proc.getPan (i);
                    const float mid = pa.getCentreX(), half = pa.getWidth() * 0.5f - 2.0f;
                    const float x = mid + pan * half;
                    if (std::abs (pan) > 0.005f)
                    {
                        g.setColour (stepOn.withAlpha (0.85f));
                        g.fillRect (juce::Rectangle<float> (juce::jmin (mid, x), pa.getY() + 3, std::abs (x - mid), pa.getHeight() - 6));
                    }
                    g.setColour (light.withAlpha (0.35f));
                    g.fillRect (juce::Rectangle<float> (mid - 0.5f, pa.getY() + 2, 1.0f, pa.getHeight() - 4));
                    raised (g, juce::Rectangle<float> (x - 3, pa.getY() + 1, 6, pa.getHeight() - 2), 1.5f, faderCap, 1.0f);
                }

                {
                    auto ia = invertArea (i);
                    const bool inv = ed.proc.isInverted (i);
                    if (inv) raised (g, ia, 3.0f, loopRed.brighter (0.1f)); else sunken (g, ia, 3.0f, juce::Colour (0xff1d3c38), 0.8f);
                    g.setColour (inv ? light : light.withAlpha (0.55f));
                    g.setFont (font (12.0f, true));
                    g.drawText (juce::String::fromUTF8 ("\xc3\x98"), ia, juce::Justification::centred);
                }

                {
                    const int lat = ed.proc.insertLatency (i);
                    auto la = latencyArea (i);
                    g.setColour (lat > 0 ? light.withAlpha (0.9f) : light.withAlpha (0.4f));
                    g.setFont (font (10.0f, true));
                    g.drawText (juce::String (lat), la.removeFromTop (12), juce::Justification::centred);
                    g.setFont (font (9.0f));
                    const double sr = ed.proc.getSampleRate() > 0.0 ? ed.proc.getSampleRate() : 48000.0;
                    g.drawText (lat > 0 ? juce::String (lat * 1000.0 / sr, lat * 1000.0 / sr < 10.0 ? 2 : 1) + " ms" : juce::String ("smp"),
                                la, juce::Justification::centred);
                }
            }
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            const int i = insertAt (e.position.x);
            ed.selectedInsert = i;
            dragKind = 0;
            if (faderArea (i).expanded (14, 8).contains (e.position)) { dragKind = 1; grabValue = ed.proc.getVolume (i); }
            else if (panArea (i).expanded (2, 4).contains (e.position)) { dragKind = 3; grabValue = ed.proc.getPan (i); }
            else if (invertArea (i).expanded (2, 2).contains (e.position)) { ed.proc.setInverted (i, ! ed.proc.isInverted (i)); dragKind = 4; }
            dragInsert = i;
            if (auto* m = findParentComponentOfClass<Mixer>()) m->refresh();
        }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (dragInsert < 0) return;
            if (dragKind == 1)
            {
                const float h = faderArea (dragInsert).getHeight();
                ed.proc.setVolume (dragInsert, juce::jlimit (0.0f, 1.25f, grabValue - (float) e.getDistanceFromDragStartY() / h * 1.25f));
            }
            else if (dragKind == 3)
            {

                const float d = (float) (e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY()) / (float) (kStripW * 2);
                ed.proc.setPan (dragInsert, juce::jlimit (-1.0f, 1.0f, grabValue + d));
            }
            else if (dragKind == 4) {}
            else
                scroll = juce::jlimit (0.0f, juce::jmax (0.0f, (float) (kStripW * fruit::kSlots - getWidth())), scroll - (float) e.getDistanceFromDragStartX() * 0.15f);
            repaint();
        }
        void mouseUp (const juce::MouseEvent&) override
        {
            dragInsert = -1;
            repaint();
        }
        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            const int i = insertAt (e.position.x);
            if (faderArea (i).expanded (14, 8).contains (e.position)) { ed.proc.setVolume (i, 0.8f); repaint(); }
            else if (panArea (i).expanded (2, 4).contains (e.position)) { ed.proc.setPan (i, 0.0f); repaint(); }
        }
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
        {
            scroll = juce::jlimit (0.0f, juce::jmax (0.0f, (float) (kStripW * fruit::kSlots - getWidth())),
                                   scroll - (std::abs (w.deltaX) > std::abs (w.deltaY) ? w.deltaX : w.deltaY) * 200.0f);
            repaint();
        }
    };

    struct Slots : public juce::Component
    {
        FruitEditor& ed;
        explicit Slots (FruitEditor& e) : ed (e) {}
        static constexpr int kHead = 30, kFxH = 28, kSendH = 32, kSendsTop = fruit::kFxPerInsert * kFxH + 28, kNumW = 50;
        static constexpr int kContentH = kSendsTop + fruit::kSends * kSendH + 122;
        float scroll = 0;
        int dragKind = 0, dragSend = -1, grabTarget = 0;
        int previewTarget = -2;

        bool canTarget (int t) const
        {
            const int i = ed.selectedInsert;
            if (t < 0) return true;
            if (t == i || ed.proc.wouldLoop (i, t)) return false;
            for (int j = 0; j < fruit::kSends; ++j)
                if (j != dragSend && ed.proc.inserts[(size_t) i].sends[(size_t) j].target == t) return false;
            return true;
        }
        float grabScroll = 0;
        float maxScroll() const { return (float) juce::jmax (0, kContentH - (getHeight() - kHead)); }
        juce::Rectangle<float> fxRow (int k) const { return { 6, (float) (kHead + k * kFxH) - scroll, (float) getWidth() - 18, (float) kFxH - 3 }; }
        juce::Rectangle<float> sendRow (int k) const { return { 6, (float) (kHead + kSendsTop + k * kSendH) - scroll, (float) getWidth() - 18, (float) kSendH - 4 }; }
        juce::Rectangle<float> sendNum (int k) const { return sendRow (k).withWidth ((float) kNumW); }
        juce::Rectangle<float> sendBar (int k) const { return sendRow (k).withTrimmedLeft ((float) kNumW + 6); }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (slotPanel);
            const int i = ed.selectedInsert;
            const auto& in = ed.proc.inserts[(size_t) i];
            {
                juce::Graphics::ScopedSaveState ss (g);
                g.reduceClipRegion (0, kHead, getWidth(), getHeight() - kHead);
                for (int k = 0; k < fruit::kFxPerInsert; ++k)
                {
                    auto r = fxRow (k);
                    const int id = in.exists() ? in.fx[(size_t) k] : -1;
                    auto* inst = ed.proc.getEngine().getInstance (id);
                    if (inst != nullptr) raised (g, r, 3.0f, nameBtn.darker (0.1f));
                    else sunken (g, r, 3.0f, slotPanel.darker (0.14f), 0.6f);

                    g.setColour (inst != nullptr ? stepOn : dimText.withAlpha (0.6f));
                    g.fillEllipse (r.getRight() - 16, r.getCentreY() - 5, 10, 10);
                    g.setColour (juce::Colours::white.withAlpha (inst != nullptr ? 0.5f : 0.15f));
                    g.fillEllipse (r.getRight() - 14, r.getCentreY() - 4, 4, 3);
                    g.setColour (inst != nullptr ? darkText : dimText);
                    g.setFont (font (13.0f));
                    g.drawText (inst != nullptr ? inst->descriptor().displayName : "Slot " + juce::String (k + 1), r.reduced (10, 0), juce::Justification::centredLeft);
                }
                auto head = juce::Rectangle<float> (8, (float) (kHead + kSendsTop - 22) - scroll, (float) getWidth() - 20, 18);
                g.setColour (light);
                g.setFont (font (13.0f, true));
                g.drawText (i == 0 ? juce::String ("The master goes to the output") : juce::String ("Sends  (to track, level)"), head, juce::Justification::centredLeft);
                if (i > 0)
                    for (int k = 0; k < fruit::kSends; ++k)
                    {
                        auto sd = in.sends[(size_t) k];
                        const bool previewing = k == dragSend && dragKind == 1 && previewTarget > -2;
                        if (previewing) sd.target = previewTarget;
                        const bool used = sd.target >= 0;
                        auto nr = sendNum (k);
                        sunken (g, nr, 3.0f, used ? (sd.target == 0 ? juce::Colour (0xff1d4640) : loopRed.darker (0.15f)) : slotPanel.darker (0.2f), 0.8f);
                        g.setColour (previewing && ! canTarget (sd.target) ? light.withAlpha (0.35f) : used ? light : light.withAlpha (0.4f));
                        g.setFont (font (14.0f, true));
                        g.drawText (used ? two (sd.target) : juce::String ("--"), nr, juce::Justification::centred);
                        if (previewing)
                        {
                            g.setColour (selected);
                            g.drawRoundedRectangle (nr.reduced (0.5f), 3.0f, 1.5f);
                        }
                        auto br = sendBar (k);
                        sunken (g, br, 3.0f, slotPanel.darker (0.28f), 0.8f);
                        if (used)
                        {
                            auto fill = br.reduced (2.0f).withWidth (juce::jmax (0.0f, (br.getWidth() - 4.0f) * sd.level));
                            if (fill.getWidth() >= 2.0f) raised (g, fill, 2.0f, stepOn.withMultipliedBrightness (0.85f));
                            g.setColour (sd.level > 0.55f ? darkText : light);
                            g.setFont (font (12.0f));
                            g.drawText (sd.target == 0 ? "Master  " + juce::String (juce::roundToInt (sd.level * 100.0f)) + " %"
                                                       : ed.proc.insertName (sd.target) + "  " + (sd.level <= 0.0f ? juce::String ("sidechain only")
                                                                                                                     : juce::String (juce::roundToInt (sd.level * 100.0f)) + " %"),
                                        br.reduced (8, 0), juce::Justification::centredLeft);
                        }
                        else
                        {
                            g.setColour (dimText);
                            g.setFont (font (12.0f));
                            g.drawText ("Send " + juce::String (k + 1), br.reduced (8, 0), juce::Justification::centredLeft);
                        }
                    }
                g.setColour (light.withAlpha (0.75f));
                g.setFont (font (11.0f));
                if (i > 0)
                    g.drawFittedText (juce::String::fromUTF8 ("Tap a number to choose where this track goes (or drag it), drag the bar for how much. The track's effects with a second input "
                                      "(Sidechain Comp, Vocoder ...) always hear a send in full: at 0 % it is a sidechain only.\n"
                                      "Under each fader: its pan (drag; double-tap centres it), \xc3\x98 to invert its polarity (red while on), and the "
                                      "latency its effects add (samples, then ms)."),
                                      juce::Rectangle<int> (8, kHead + kSendsTop + fruit::kSends * kSendH + 4 - (int) scroll, getWidth() - 22, 112), juce::Justification::topLeft, 9);
            }

            g.setColour (slotPanel);
            g.fillRect (0, 0, getWidth(), kHead);
            g.setColour (light);
            g.setFont (font (14.0f, true));
            g.drawText (i == 0 ? juce::String ("Master") : "Insert " + two (i) + "  " + ed.proc.insertName (i), juce::Rectangle<int> (0, 0, getWidth(), 26).reduced (8, 0), juce::Justification::centredLeft);
            if (maxScroll() > 0)
            {
                const float viewH = (float) (getHeight() - kHead), th = viewH * viewH / kContentH;
                g.setColour (juce::Colours::black.withAlpha (0.25f));
                g.fillRoundedRectangle ((float) getWidth() - 8, (float) kHead, 5, viewH, 2.5f);
                g.setColour (light.withAlpha (0.7f));
                g.fillRoundedRectangle ((float) getWidth() - 8, (float) kHead + (viewH - th) * scroll / maxScroll(), 5, th, 2.5f);
            }
        }
        void resized() override { scroll = juce::jlimit (0.0f, maxScroll(), scroll); }
        int sendAt (juce::Point<float> p, bool& onNumber) const
        {
            if (ed.selectedInsert <= 0 || p.y < kHead) return -1;
            for (int k = 0; k < fruit::kSends; ++k)
                if (sendRow (k).contains (p)) { onNumber = sendNum (k).expanded (3, 0).contains (p); return k; }
            return -1;
        }
        void setLevelFrom (int k, float x)
        {
            auto br = sendBar (k);
            ed.proc.setSendLevel (ed.selectedInsert, k, juce::jlimit (0.0f, 1.0f, (x - br.getX() - 2.0f) / juce::jmax (1.0f, br.getWidth() - 4.0f)));
            repaint();
        }
        void mouseDown (const juce::MouseEvent& e) override
        {
            bool num = false;
            dragSend = sendAt (e.position, num);
            grabScroll = scroll;
            dragKind = 3;
            if (dragSend >= 0)
            {
                const auto& sd = ed.proc.inserts[(size_t) ed.selectedInsert].sends[(size_t) dragSend];
                if (num) { dragKind = 1; grabTarget = sd.target; }
                else if (sd.target >= 0) dragKind = 2;
            }
        }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (! e.mouseWasDraggedSinceMouseDown()) return;
            if (dragKind == 1)
            {

                previewTarget = juce::jlimit (-1, fruit::kSlots - 1, grabTarget - e.getDistanceFromDragStartY() / 7);
                repaint();
            }
            else if (dragKind == 2) setLevelFrom (dragSend, e.position.x);
            else { scroll = juce::jlimit (0.0f, maxScroll(), grabScroll - (float) e.getDistanceFromDragStartY()); repaint(); }
        }
        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            bool num = false;
            const int k = sendAt (e.position, num);
            if (k >= 0 && ! num) { ed.proc.setSendLevel (ed.selectedInsert, k, 1.0f); repaint(); }
        }
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
        {
            scroll = juce::jlimit (0.0f, maxScroll(), scroll - w.deltaY * 220.0f);
            repaint();
        }
        void chooseTarget (int k)
        {
            const int i = ed.selectedInsert;
            juce::PopupMenu m, all;
            m.addItem (9, "None");
            m.addItem (10, "00  Master");
            m.addSeparator();
            for (int t = 1; t < fruit::kSlots; ++t)
                if (t != i && ed.proc.slots[(size_t) t].synthId >= 0)
                    m.addItem (10 + t, two (t) + "  " + ed.proc.insertName (t), ! ed.proc.wouldLoop (i, t));
            for (int d = 0; d < 10; ++d)
            {
                juce::PopupMenu tens;
                for (int t = juce::jmax (1, d * 10); t < juce::jmin (fruit::kSlots, d * 10 + 10); ++t)
                    tens.addItem (10 + t, two (t) + "  " + ed.proc.insertName (t), t != i && ! ed.proc.wouldLoop (i, t));
                all.addSubMenu (two (juce::jmax (1, d * 10)) + " - " + two (juce::jmin (fruit::kSlots - 1, d * 10 + 9)), tens);
            }
            m.addSubMenu ("Any track", all);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(),
                [safe = juce::Component::SafePointer<Slots> (this), i, k] (int r)
                {
                    if (safe == nullptr || r <= 0) return;
                    if (! safe->ed.proc.setSendTarget (i, k, r - 10))
                        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Fruit DAW",
                            "That track is already one of this insert's sends, or it leads back here.");
                    safe->ed.refreshAll();
                });
        }
        void mouseUp (const juce::MouseEvent& e) override
        {
            const int kind = dragKind;
            dragKind = 0;
            const int landed = previewTarget;
            previewTarget = -2;
            if (e.mouseWasDraggedSinceMouseDown())
            {

                if (kind == 1 && landed > -2 && dragSend >= 0
                    && landed != ed.proc.inserts[(size_t) ed.selectedInsert].sends[(size_t) dragSend].target && canTarget (landed))
                    ed.proc.setSendTarget (ed.selectedInsert, dragSend, landed);
                ed.refreshAll();
                return;
            }
            const int i = ed.selectedInsert;
            if (kind == 1) { if (e.mods.isPopupMenu()) { ed.proc.setSendTarget (i, dragSend, -1); repaint(); } else chooseTarget (dragSend); return; }
            if (kind == 2) { setLevelFrom (dragSend, e.position.x); return; }
            if (dragSend >= 0) { chooseTarget (dragSend); return; }
            const int k = (int) ((e.position.y - kHead + scroll) / kFxH);
            if (e.position.y < kHead || k < 0 || k >= fruit::kFxPerInsert) return;
            const int id = ed.proc.inserts[(size_t) i].exists() ? ed.proc.inserts[(size_t) i].fx[(size_t) k] : -1;
            auto choose = [this, i, k]
            {
                auto list = FruitProcessor::effectChoices();
                choiceMenu (list, true).showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(),
                    [this, i, k, list] (int r)
                    {
                        if (r <= 0) return;
                        ed.closeCards (ed.proc.inserts[(size_t) i].fx[(size_t) k]);
                        ed.proc.loadEffect (i, k, list[(size_t) r - 1].typeId);
                        ed.refreshAll();
                    });
            };
            if (id < 0 || ed.proc.getEngine().getInstance (id) == nullptr) { choose(); return; }
            const auto name = ed.proc.getEngine().getInstance (id)->descriptor().displayName;
            if (e.mods.isPopupMenu())
            {
                juce::PopupMenu m;
                m.addItem (1, "Open / Close");
                m.addItem (2, "Replace...");
                m.addItem (3, "Remove");
                m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [this, i, k, id, name, choose] (int r)
                {
                    if (r == 1) ed.openCard (id, (i == 0 ? juce::String ("Master") : "Insert " + two (i)) + "  " + name);
                    if (r == 2) choose();
                    if (r == 3) { ed.closeCards (id); ed.proc.clearEffect (i, k); ed.refreshAll(); }
                });
                return;
            }
            ed.openCard (id, (i == 0 ? juce::String ("Master") : "Insert " + two (i)) + "  " + name);
        }
    };

    explicit Mixer (FruitEditor& e) : ed (e), strips (e), slots (e)
    {
        title = "Mixer";
        addAndMakeVisible (strips);
        addAndMakeVisible (slots);
    }
    void refresh()
    {
        title = "Mixer - " + (ed.selectedInsert == 0 ? juce::String ("Master") : "Insert " + juce::String (ed.selectedInsert));
        repaint();
        strips.repaint();
        slots.repaint();
    }
    void resized() override
    {
        auto b = body().reduced (6, 6);
        slots.setBounds (b.removeFromRight (juce::jmin (250, b.getWidth() / 3)));
        b.removeFromRight (6);
        strips.setBounds (b);
    }
    FruitEditor& ed;
    Strips strips;
    Slots slots;
};

juce::Point<int> FruitEditor::partSize (int part)
{
    switch (part)
    {
        case RackPart:     return { 640, 440 };
        case RollPart:     return { 900, 440 };
        case PlaylistPart: return { 640, 440 };
        case MixerPart:    return { 900, 440 };
        default:           return { 1600, 900 };
    }
}

juce::Component* FruitEditor::cardParent()
{

    if (part != All)
        if (auto* top = getTopLevelComponent(); top != nullptr && top != this) return top;
    return this;
}

FruitEditor::FruitEditor (FruitProcessor& p, int whichPart)
    : juce::AudioProcessorEditor (p), proc (p), part (whichPart),
      currentPattern (p.view.pattern), selectedInsert (p.view.insert), selectedTrack (p.view.track)
{
    currentPattern = proc.playingPattern.load();
    rack = std::make_unique<Rack> (*this);
    roll = std::make_unique<Roll> (*this);
    playlist = std::make_unique<Playlist> (*this);
    mixer = std::make_unique<Mixer> (*this);
    juce::Component* windows[] = { rack.get(), roll.get(), playlist.get(), mixer.get() };
    for (int i = 0; i < 4; ++i)
        if (part == All || part == i + 1) addAndMakeVisible (windows[i]); else addChildComponent (windows[i]);
    if (part == All || part == RackPart) tooltips = std::make_unique<juce::TooltipWindow> (this, 600);
    setResizable (true, true);
    if (part == All) setResizeLimits (960, 540, 3840, 2160); else setResizeLimits (420, 280, 2400, 1600);
    setSize (partSize (part).x, partSize (part).y);
    refreshAll();
    startTimerHz (30);
}

FruitEditor::~FruitEditor() { cards.clear(); }

void FruitEditor::paint (juce::Graphics& g) { g.fillAll (desk); }

void FruitEditor::resized()
{
    if (part != All)
    {
        juce::Component* windows[] = { rack.get(), roll.get(), playlist.get(), mixer.get() };
        windows[part - 1]->setBounds (getLocalBounds().reduced (4));
        return;
    }

    auto r = getLocalBounds().reduced (6);
    const int gap = 6;
    const int leftW = (r.getWidth() - gap) * 42 / 100;
    const int topH = (r.getHeight() - gap) / 2;
    auto top = r.removeFromTop (topH);
    r.removeFromTop (gap);
    rack->setBounds (top.removeFromLeft (leftW));
    top.removeFromLeft (gap);
    roll->setBounds (top);
    playlist->setBounds (r.removeFromLeft (leftW));
    r.removeFromLeft (gap);
    mixer->setBounds (r);
    if (part == All)
        for (auto& c : cards)
            c->setTopLeftPosition (juce::jlimit (0, juce::jmax (0, getWidth() - 60), c->getX()), juce::jlimit (0, juce::jmax (0, getHeight() - 40), c->getY()));
}

void FruitEditor::openCard (int moduleId, const juce::String& title)
{
    for (auto it = cards.begin(); it != cards.end(); ++it)
        if ((*it)->getModuleId() == moduleId) { cards.erase (it); rack->rows.repaint(); return; }
    if (proc.getEngine().getInstance (moduleId) == nullptr) return;
    auto card = std::make_unique<FruitSlotCard> (proc, moduleId, title);
    card->onClose = [this, moduleId] { const juce::Component::SafePointer<FruitEditor> safe (this); juce::MessageManager::callAsync ([safe, moduleId] { if (safe) safe->closeCards (moduleId); }); };

    card->onOpenPlugins = [this] (std::vector<std::pair<juce::String, juce::MemoryBlock>> what)
    {
        const juce::Component::SafePointer<FruitEditor> safe (this);
        juce::MessageManager::callAsync ([safe, what]
        {
            if (safe == nullptr) return;
            std::vector<int> lanes;
            for (const auto& [id, state] : what)
                if (const int s = safe->proc.loadPluginState (id, state); s > 0)
                    lanes.push_back (s);
            safe->refreshAll();
            for (const int s : lanes)
                if (const auto& sl = safe->proc.slots[(size_t) s]; sl.synthId >= 0)
                    safe->openCard (sl.synthId, two (s) + "  " + sl.name);
        });
    };

    card->onOpenInPlugin = [this, moduleId]
    {
        const juce::Component::SafePointer<FruitEditor> safe (this);
        juce::MessageManager::callAsync ([safe, moduleId]
        {
            if (safe == nullptr) return;
            auto& p = safe->proc;
            int lane = 0;
            for (int s = 1; s < fruit::kSlots && lane == 0; ++s)
                if (p.slots[(size_t) s].synthId == moduleId) lane = s;
            auto* holder = dynamic_cast<aquanode::plugins::randompreset::PluginPresetHolder*> (p.moduleFor (moduleId));
            auto* plugin = holder != nullptr ? holder->heldPlugin() : nullptr;
            if (lane == 0 || plugin == nullptr) return;
            const auto pluginId = holder->heldPluginId();
            juce::MemoryBlock state;
            plugin->getStateInformation (state);
            safe->closeCards (moduleId);
            if (p.loadPluginState (pluginId, state, lane) > 0)
            {
                safe->refreshAll();
                const auto& sl = p.slots[(size_t) lane];
                safe->openCard (sl.synthId, two (lane) + "  " + sl.name);
            }
        });
    };
    const int off = (int) cards.size() * 24;
    auto* parent = cardParent();
    card->setSize (juce::jmin (card->getWidth(), parent->getWidth() - 20), juce::jmin (card->getHeight(), parent->getHeight() - 20));
    card->setTopLeftPosition (juce::jmax (0, (parent->getWidth() - card->getWidth()) / 2 + off), juce::jmax (0, (parent->getHeight() - card->getHeight()) / 3 + off));
    parent->addAndMakeVisible (*card);
    cards.push_back (std::move (card));
    rack->rows.repaint();
}

void FruitEditor::closeCards (int moduleId)
{
    cards.erase (std::remove_if (cards.begin(), cards.end(), [moduleId] (const auto& c) { return c->getModuleId() == moduleId; }), cards.end());
    rack->rows.repaint();
}

void FruitEditor::patternSelected (int p)
{
    currentPattern = juce::jlimit (1, fruit::kSlots - 1, p);
    proc.view.sample = 0;
    proc.keysSlot.store (proc.song.patterns[(size_t) currentPattern].slot);
    if (proc.getMode() == FruitProcessor::Mode::pattern) proc.playPattern (currentPattern);
    else proc.playingPattern.store (currentPattern);
    refreshAll();
}

void FruitEditor::refreshAll()
{
    shownVersion = proc.uiVersion.load();
    shownView = proc.view.sample * 1000000 + currentPattern * 10000 + selectedInsert * 100 + selectedTrack;
    roll->refresh();
    playlist->refresh();
    mixer->refresh();
    rack->rows.repaint();
}

void FruitEditor::timerCallback()
{

    if (shownVersion != proc.uiVersion.load() || shownView != proc.view.sample * 1000000 + currentPattern * 10000 + selectedInsert * 100 + selectedTrack)
        refreshAll();
    if (part == All || part == RollPart)
    {
        proc.collectRecorded();
        roll->record.setToggleState (proc.recording.load(), juce::dontSendNotification);
    }
    const auto mode = proc.getMode();
    roll->play.setToggleState (mode == FruitProcessor::Mode::pattern, juce::dontSendNotification);
    playlist->play.setToggleState (mode == FruitProcessor::Mode::song, juce::dontSendNotification);
    if (mode == FruitProcessor::Mode::pattern) roll->gridView.repaint();
    if (mode == FruitProcessor::Mode::song) playlist->gridView.repaint();
    mixer->strips.repaint();
    if (part == All || part == PlaylistPart)
    {

        const double bpm = proc.currentBpm();
        if (std::abs (bpm - tempoSeen) > 0.005) { tempoSeen = bpm; tempoStill = 0; }
        else if (++tempoStill == 15 && proc.updateStretches()) refreshAll();
    }
    if ((part == All || part == PlaylistPart) && ++scanTick >= 10)
    {
        scanTick = 0;
        const auto before = proc.lastKnob.label;
        if (proc.knobRecord.load() == 0) proc.scanForTurnedKnobs();
        if (proc.lastKnob.label != before || playlist->region != nullptr) playlist->refresh();
    }
    // (7.6.1) recording knobs: looked at with every tick
    if ((part == All || part == PlaylistPart) && (proc.knobRecord.load() != 0 || proc.recordsNow()))
    {
        const auto before = proc.lastKnob.label;
        proc.recordKnobs();
        if (proc.lastKnob.label != before) playlist->refresh();
    }
}
