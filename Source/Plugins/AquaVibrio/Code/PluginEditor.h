#pragma once
// Aquanode Modular - Aqua Vibrio

#include <JuceHeader.h>
#include "AquaVibrioParameters.h"
#include "AquaVibrioRelevance.h"
#include "AquaVibrioLookAndFeel.h"
#include "AquaVibrioPanelLayout.h"
#include "AquaVibrioFactory.h"
#include "PluginProcessor.h"
#include "AquaVibrioNoteLockView.h"
#include "AquaVibrioLabels.h"

namespace aquavibrio
{

class ParamControl : public juce::Component
{
public:
    ParamControl (juce::AudioProcessorValueTreeState& state, const ParamInfo& info, juce::Colour tint,
                  NoteLayerManager* noteLayers = nullptr)
        : paramInfo (info), apvts (state), layerManager (noteLayers),
          paramIndex (layers::indexOf (info.id)), isGlobal (layers::isGlobal (info.id))
    {
        const auto label = panelLabel (info.id);
        caption.setText (label.isNotEmpty() ? label : shortLabel (info), juce::dontSendNotification);
        caption.setJustificationType (juce::Justification::centred);
        caption.setColour (juce::Label::textColourId, Theme::textLabel);
        caption.setFont (juce::Font (juce::FontOptions (10.5f)));
        caption.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (caption);

        if (info.scale != ValueScale::Enum && info.minValue == 0 && info.maxValue == 1)
        {

            toggle = std::make_unique<juce::TextButton>();
            toggle->setClickingTogglesState (true);
            toggle->setTooltip (info.displayName);
            toggle->onStateChange = [this] { toggle->setButtonText (toggle->getToggleState() ? "On" : "Off"); };
            addAndMakeVisible (*toggle);
            toggleAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
                state, info.id, *toggle);
            toggle->setButtonText (toggle->getToggleState() ? "On" : "Off");
        }
        else if (info.scale == ValueScale::Enum)
        {
            combo = std::make_unique<juce::ComboBox>();
            auto choices = choicesFor (info.choiceList);
            const int wanted = info.maxValue - info.minValue + 1;
            while (choices.size() > wanted) choices.remove (choices.size() - 1);
            combo->addItemList (choices, 1);
            combo->setTooltip (info.displayName);
            addAndMakeVisible (*combo);
            comboAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
                state, info.id, *combo);
        }
        else
        {
            slider = std::make_unique<juce::Slider> (juce::Slider::RotaryHorizontalVerticalDrag,
                                                     juce::Slider::TextBoxBelow);

            slider->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 14);
            slider->setColour (juce::Slider::rotarySliderFillColourId, tint);
            slider->getProperties().set ("bipolar",
                info.scale == ValueScale::Bipolar || info.scale == ValueScale::BipolarPercent);
            slider->setTooltip (info.displayName);
            addAndMakeVisible (*slider);
            sliderAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
                state, info.id, *slider);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds();
        caption.setBounds (r.removeFromTop (13));

        if (toggle != nullptr)
            toggle->setBounds (r.withSizeKeepingCentre (juce::jmin (54, r.getWidth() - 8), 22).translated (0, -4));
        else if (combo != nullptr)
            combo->setBounds (r.removeFromTop (juce::jmin (22, r.getHeight())).reduced (2, 1));
        else
        {
            slider->setTextBoxStyle (juce::Slider::TextBoxBelow, false, juce::jmax (46, r.getWidth()), 14);
            slider->setBounds (r);
        }
    }

    bool isWide() const { return combo != nullptr; }

    void refreshActive()
    {
        const bool selecting = layerManager != nullptr && layerManager->hasSelection();
        const bool locked = selecting && isGlobal;
        const bool changed = selecting && ! locked && layerManager->isChangedInSelection (paramIndex);

        if (changed != changedInSelection)
        {
            changedInSelection = changed;
            repaint();
        }

        auto reason = inactiveReason (paramInfo.id, [this] (const char* otherId)
        {
            auto* v = apvts.getRawParameterValue (otherId);
            return v != nullptr ? juce::roundToInt (v->load()) : 0;
        });

        if (locked)
            reason = "global - it always follows the whole patch, so it is locked while notes are selected";

        if (reason == lastReason && locked == lastLocked)
            return;
        lastReason = reason;
        lastLocked = locked;

        setAlpha (reason.isEmpty() ? 1.0f : 0.38f);
        if (slider != nullptr) slider->setEnabled (! locked);
        if (combo != nullptr)  combo->setEnabled (! locked);
        if (toggle != nullptr) toggle->setEnabled (! locked);

        const juce::String tip = reason.isEmpty() ? juce::String (paramInfo.displayName)
                                                  : juce::String (paramInfo.displayName) + "\n(inactive: " + reason + ")";
        if (slider != nullptr) slider->setTooltip (tip);
        if (combo != nullptr)  combo->setTooltip (tip);
        if (toggle != nullptr) toggle->setTooltip (tip);
    }

    void paintOverChildren (juce::Graphics& g) override
    {
        if (! changedInSelection)
            return;

        g.setColour (Theme::accentGlow.withAlpha (0.85f));
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1.5f), 5.0f, 1.4f);
    }

private:

    static juce::String shortLabel (const ParamInfo& info)
    {
        juce::String s (info.name);

        for (auto prefix : { "Osc1 ", "Osc2 ", "Osc3 ", "Osc ", "LFO1 ", "LFO2 ", "LFO3 ",
                             "Filter1 ", "Filter2 ", "Filter ", "Arp ", "Arpeggiator/",
                             "Delay ", "Reverb ", "Chorus ", "Phaser ", "Vocoder ",
                             "Distortion ", "Input ", "Eq ", "EQ " })
            if (s.startsWith (prefix))
                s = s.fromFirstOccurrenceOf (prefix, false, false);

        s = s.fromLastOccurrenceOf ("/", false, false);
        s = s.replace ("Envelope", "Env").replace ("Amount", "Amt")
             .replace ("Velocity", "Vel").replace ("Keyfollow", "Key Fol")
             .replace ("Destination", "Dest").replace ("Assign", "Asgn");

        return s;
    }

    const ParamInfo& paramInfo;
    juce::AudioProcessorValueTreeState& apvts;
    NoteLayerManager* layerManager { nullptr };
    int paramIndex { -1 };
    bool isGlobal { false };
    bool changedInSelection { false }, lastLocked { false };
    juce::String lastReason { "?" };
    juce::Label caption;
    std::unique_ptr<juce::Slider> slider;
    std::unique_ptr<juce::ComboBox> combo;
    std::unique_ptr<juce::TextButton> toggle;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> toggleAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sliderAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> comboAttachment;
};

class StepGrid : public juce::Component,
                 public juce::SettableTooltipClient,
                 private juce::Timer
{
public:
    explicit StepGrid (juce::AudioProcessorValueTreeState& s, NoteLayerManager* noteLayers = nullptr)
        : state (s), layerManager (noteLayers)
    {
        startTimerHz (20);
        setTooltip ();
    }

    bool isLocked() const { return layerManager != nullptr && layerManager->hasSelection(); }

    void paint (juce::Graphics& g) override
    {

        const bool dim = isLocked() || valueOf ("ArpMode", 0) == 0;
        if (dim)
            g.beginTransparencyLayer (0.38f);
        paintGrid (g);
        if (dim)
            g.endTransparencyLayer();
    }

    void paintGrid (juce::Graphics& g)
    {
        auto r = getLocalBounds().reduced (1);
        const float stepW = (float) r.getWidth() / 32.0f;
        const int length = valueOf ("ArpeggiatorUserpatternlength", 15) + 1;

        for (int i = 0; i < 32; ++i)
        {
            const auto cell = juce::Rectangle<float> (r.getX() + stepW * (float) i, (float) r.getY(),
                                                      stepW - 1.0f, (float) r.getHeight());

            const bool beyondEnd = i >= length;
            const bool on = valueOf (id (i, "Bitfield"), 0) > 0;
            const float velocity = (float) valueOf (id (i, "Velocity"), 100) / 127.0f;
            const float noteLength = (float) valueOf (id (i, "Length"), 64) / 127.0f;

            g.setColour (Theme::trackEmpty.withAlpha (beyondEnd ? 0.35f : 1.0f));
            g.fillRect (cell);

            if (on && ! beyondEnd)
            {
                auto bar = cell.withTrimmedTop (cell.getHeight() * (1.0f - velocity));
                bar = bar.withWidth (juce::jmax (2.0f, bar.getWidth() * (0.25f + noteLength * 0.75f)));

                g.setGradientFill ({ Theme::accentGlow, 0.0f, bar.getY(),
                                     Theme::accent, 0.0f, bar.getBottom(), false });
                g.fillRect (bar);
            }

            if (i % 4 == 0)
            {
                g.setColour (Theme::textDim.withAlpha (0.5f));
                g.fillRect (cell.getX(), (float) r.getY(), 1.0f, 3.0f);
            }
        }

        g.setColour (Theme::panelEdge);
        g.drawRect (getLocalBounds(), 1);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (isLocked())
            return;

        const int step = stepAt (e.x);

        if (e.mods.isShiftDown())
        {
            setLengthFromY (step, e.y);
            return;
        }

        turningOn = valueOf (id (step, "Bitfield"), 0) == 0;
        setValue (id (step, "Bitfield"), turningOn ? 1 : 0);

        if (turningOn)
            setVelocityFromY (step, e.y);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (isLocked())
            return;

        const int step = stepAt (e.x);

        if (e.mods.isShiftDown())
        {
            setLengthFromY (step, e.y);
            return;
        }
        setValue (id (step, "Bitfield"), turningOn ? 1 : 0);

        if (turningOn)
            setVelocityFromY (step, e.y);
    }

private:
    void timerCallback() override { repaint(); }

    void setTooltip()
    {
        juce::SettableTooltipClient::setTooltip ("User pattern (Arp Pattern 0): click to toggle a step, "
                                                 "drag up or down for velocity. Shift-drag up or down sets "
                                                 "the step's note length (the bar's width).");
    }

    static juce::String id (int step, const char* what)
    {
        return "Step" + juce::String (step + 1) + what;
    }

    int stepAt (int x) const
    {
        return juce::jlimit (0, 31, (int) ((float) x / (float) juce::jmax (1, getWidth()) * 32.0f));
    }

    int valueOf (const juce::String& paramId, int fallback) const
    {
        if (auto* v = state.getRawParameterValue (paramId))
            return juce::roundToInt (v->load());
        return fallback;
    }

    void setValue (const juce::String& paramId, int value)
    {
        if (auto* p = state.getParameter (paramId))
        {
            const auto range = p->getNormalisableRange();
            p->setValueNotifyingHost (range.convertTo0to1 ((float) value));
        }
    }

    void setLengthFromY (int step, int y)
    {
        const float v = 1.0f - juce::jlimit (0.0f, 1.0f, (float) y / (float) juce::jmax (1, getHeight()));
        setValue (id (step, "Length"), juce::roundToInt (v * 127.0f));
    }

    void setVelocityFromY (int step, int y)
    {
        const float v = 1.0f - juce::jlimit (0.0f, 1.0f, (float) y / (float) juce::jmax (1, getHeight()));
        setValue (id (step, "Velocity"), juce::roundToInt (v * 127.0f));
    }

    juce::AudioProcessorValueTreeState& state;
    NoteLayerManager* layerManager { nullptr };
    bool turningOn { true };
};

class RegionPanel : public juce::Component,
                    private juce::Timer,
                    private juce::ChangeListener
{
public:
    RegionPanel (juce::AudioProcessorValueTreeState& state, const RegionSlot& s, bool drawFrame = true,
                 NoteLayerManager* noteLayers = nullptr)
        : slot (s), tint (Theme::sectionTint (s.regionId)), framed (drawFrame)
    {
        if (juce::String (slot.regionId) == "arp")
        {
            stepGrid = std::make_unique<StepGrid> (state, noteLayers);
            addAndMakeVisible (*stepGrid);
        }

        for (auto* info : parametersInRegion (slot.regionId))
        {

            if (juce::String (info->name).startsWith ("Step "))
                continue;

            auto c = std::make_unique<ParamControl> (state, *info, tint, noteLayers);
            addAndMakeVisible (*c);
            controls.push_back (std::move (c));
        }

        std::stable_partition (controls.begin(), controls.end(),
                               [] (const std::unique_ptr<ParamControl>& c) { return c->isWide(); });

        refreshControls();
        startTimerHz (6);

        if (noteLayers != nullptr)
        {
            layerManager = noteLayers;
            layerManager->addChangeListener (this);
        }
    }

    ~RegionPanel() override
    {
        if (layerManager != nullptr)
            layerManager->removeChangeListener (this);
    }

    void timerCallback() override
    {
        if (isShowing())
            refreshControls();
    }

    void visibilityChanged() override
    {
        if (isVisible())
            refreshControls();
    }

    void refreshControls()
    {
        for (auto& c : controls)
            c->refreshActive();
        if (stepGrid != nullptr)
            stepGrid->repaint();
    }

    void changeListenerCallback (juce::ChangeBroadcaster*) override { refreshControls(); }

    void paint (juce::Graphics& g) override
    {

        if (framed)
            AquaVibrioLookAndFeel::drawSectionPanel (g, getLocalBounds(), slot.title, tint);
    }

    const RegionSlot& getSlot() const { return slot; }

    void resized() override
    {
        layOut (getLocalBounds().reduced (4), true);
    }

    int preferredHeightForWidth (int width)
    {
        return layOut (juce::Rectangle<int> (0, 0, juce::jmax (40, width - 8), 10000), false);
    }

    int getContentHeight() const { return contentHeight; }

private:

    int layOut (juce::Rectangle<int> r, bool apply)
    {
        const int headerHeight = framed ? Theme::headerHeight - 2 : 0;
        r.removeFromTop (headerHeight);

        const int cols = juce::jmax (1, slot.knobColumns);
        const int cellW = juce::jmax (52, r.getWidth() / cols);
        constexpr int knobH = 64, comboH = 40, rowGap = 5;

        std::vector<ParamControl*> combos, knobs;
        for (auto& c : controls)
            (c->isWide() ? combos : knobs).push_back (c.get());

        int y = r.getY();

        for (size_t i = 0; i < combos.size(); i += 2)
        {
            const bool pair = i + 1 < combos.size();
            const int w = pair ? r.getWidth() / 2 : r.getWidth();
            if (apply)
            {
                combos[i]->setBounds (r.getX(), y, w, comboH);
                if (pair)
                    combos[i + 1]->setBounds (r.getX() + w, y, r.getWidth() - w, comboH);
            }
            y += comboH;
        }

        if (! combos.empty() && ! knobs.empty())
            y += rowGap + 2;

        for (size_t i = 0; i < knobs.size(); ++i)
        {
            const int col = (int) i % cols;
            if (col == 0 && i > 0)
                y += knobH + rowGap;
            if (apply)
                knobs[i]->setBounds (r.getX() + col * cellW, y, cellW, knobH);
        }
        if (! knobs.empty())
            y += knobH;

        if (stepGrid != nullptr)
        {
            y += 8;
            if (apply)
                stepGrid->setBounds (r.getX(), y, r.getWidth(), 46);
            y += 46;
        }

        contentHeight = (y - r.getY()) + headerHeight + 12;
        return contentHeight;
    }

    RegionSlot slot;
    juce::Colour tint;
    bool framed { true };
    NoteLayerManager* layerManager { nullptr };
    std::vector<std::unique_ptr<ParamControl>> controls;
    std::unique_ptr<StepGrid> stepGrid;
    int contentHeight { 60 };
};

class GroupPanel : public juce::Component
{
public:

    GroupPanel (juce::AudioProcessorValueTreeState& state,
                const juce::String& groupName,
                const std::vector<const RegionSlot*>& members,
                bool ownSelector = true,
                NoteLayerManager* noteLayers = nullptr)
        : title (groupName), tint (Theme::sectionTint (members.front()->regionId)),
          hasOwnSelector (ownSelector)
    {
        for (auto* m : members)
        {
            auto panel = std::make_unique<RegionPanel> (state, *m, false, noteLayers);
            addChildComponent (*panel);
            selector.addItem (m->title, selector.getNumItems() + 1);
            panels.push_back (std::move (panel));
        }

        selector.setSelectedItemIndex (0, juce::dontSendNotification);
        selector.onChange = [this] { showPanel (selector.getSelectedItemIndex()); };

        if (hasOwnSelector)
            addAndMakeVisible (selector);

        showPanel (0);
    }

    juce::ComboBox& getExternalSelector() { return selector; }

    void paint (juce::Graphics& g) override
    {
        AquaVibrioLookAndFeel::drawSectionPanel (g, getLocalBounds(), title, tint);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (4);

        if (hasOwnSelector)
        {

            auto header = r.removeFromTop (Theme::headerHeight - 4).reduced (0, 1);
            selector.setBounds (header.withTrimmedLeft (juce::jmax (64, header.getWidth() / 3)));
            r.removeFromTop (4);
        }
        else
        {
            r.removeFromTop (Theme::headerHeight - 4);
        }

        for (auto& p : panels)
            p->setBounds (r);
    }

    int preferredHeightForWidth (int width)
    {
        int tallest = 0;
        for (auto& p : panels)
            tallest = juce::jmax (tallest, p->preferredHeightForWidth (width - 8));

        return tallest + Theme::headerHeight + (hasOwnSelector ? 8 : 4);
    }

    int widestColumns() const
    {
        int widest = 1;
        for (auto& p : panels)
            widest = juce::jmax (widest, p->getSlot().knobColumns);
        return widest;
    }

private:
    void showPanel (int index)
    {
        for (size_t i = 0; i < panels.size(); ++i)
            panels[i]->setVisible ((int) i == index);
    }

    juce::String title;
    juce::Colour tint;
    bool hasOwnSelector;
    juce::ComboBox selector;
    std::vector<std::unique_ptr<RegionPanel>> panels;
};

class KeyboardPanel : public juce::Component,
                      private juce::ChangeListener
{
public:
    KeyboardPanel (juce::MidiKeyboardState& state, NoteLayerManager& noteLayers)
        : layers (noteLayers), keyboard (state, noteLayers)
    {

        keyboard.setAvailableRange (0, 127);
        keyboard.setLowestVisibleKey (0);
        keyboard.setScrollButtonsVisible (false);
        keyboard.setOctaveForMiddleC (4);

        keyboard.setColour (juce::MidiKeyboardComponent::whiteNoteColourId, Theme::textBright);
        keyboard.setColour (juce::MidiKeyboardComponent::blackNoteColourId, juce::Colours::limegreen);
        keyboard.setColour (juce::MidiKeyboardComponent::keySeparatorLineColourId, Theme::panelEdge);
        keyboard.setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, Theme::accentGlow.withAlpha (0.3f));
        keyboard.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, Theme::accent);
        keyboard.setColour (juce::MidiKeyboardComponent::textLabelColourId, Theme::background);
        keyboard.setColour (juce::MidiKeyboardComponent::shadowColourId, juce::Colours::transparentBlack);

        addAndMakeVisible (keyboard);
        layers.addChangeListener (this);
    }

    ~KeyboardPanel() override
    {
        layers.removeChangeListener (this);
    }

    int getPreferredHeight() const noexcept
    {
        return kHeaderHeight + kPad + kKeyboardHeight + kPad;
    }

    void paint (juce::Graphics& g) override
    {
        AquaVibrioLookAndFeel::drawSectionPanel (g, getLocalBounds(), "Keyboard", Theme::accent);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        r.removeFromTop (kHeaderHeight);
        r = r.reduced (kPad);
        keyboard.setKeyWidth ((float) r.getWidth() / 75.0f);
        keyboard.setBounds (r);
        keyboard.setLowestVisibleKey (0);
    }

    static constexpr int kHeaderHeight   = Theme::headerHeight;
    static constexpr int kPad            = 8;
    static constexpr int kKeyboardHeight = 84;

private:

    struct LayerKeyboard : public juce::MidiKeyboardComponent
    {
        LayerKeyboard (juce::MidiKeyboardState& s, NoteLayerManager& m)
            : juce::MidiKeyboardComponent (s, horizontalKeyboard), manager (m) {}

        void drawWhiteNote (int note, juce::Graphics& g, juce::Rectangle<float> area, bool isDown, bool isOver,
                            juce::Colour lineColour, juce::Colour textColour) override
        {
            juce::MidiKeyboardComponent::drawWhiteNote (note, g, area, isDown, isOver, lineColour, textColour);
            stripe (note, g, area.reduced (2.0f, 0.0f).removeFromBottom (5.0f));
        }

        void drawBlackNote (int note, juce::Graphics& g, juce::Rectangle<float> area, bool isDown, bool isOver,
                            juce::Colour fill) override
        {
            juce::MidiKeyboardComponent::drawBlackNote (note, g, area, isDown, isOver, fill);
            stripe (note, g, area.reduced (1.5f, 0.0f).removeFromBottom (5.0f));
        }

        void stripe (int note, juce::Graphics& g, juce::Rectangle<float> r)
        {
            if (manager.isSelected (note))
                g.setColour (Theme::accent);
            else if (const int number = manager.numberForNote (note); number > 0)
                g.setColour (layerColour (number));
            else
                return;
            g.fillRect (r);
        }

        NoteLayerManager& manager;
    };

    void changeListenerCallback (juce::ChangeBroadcaster*) override { keyboard.repaint(); }

    NoteLayerManager& layers;
    LayerKeyboard keyboard;
};

class AquaVibrioEditor : public juce::AudioProcessorEditor,
                         private juce::ChangeListener
{
public:
    explicit AquaVibrioEditor (AquaVibrioProcessor& p);
    ~AquaVibrioEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

    void showNoteLock (bool show) { noteLockButton.setToggleState (show, juce::sendNotificationSync); }

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void refreshMutationButtons();
    Mutator::Strength currentStrength() const
    {
        return (Mutator::Strength) juce::jlimit (0, 2, strengthBox.getSelectedItemIndex());
    }

    void loadBankFile();
    void savePatchFile();
    void refreshPatchListAfter (const juce::File& file);
    void refreshPatchList();

    AquaVibrioProcessor& processor;
    AquaVibrioLookAndFeel lookAndFeel;

    juce::Label title;
    juce::Label patchName;
    juce::ComboBox patchList;

    juce::ComboBox factoryList;

    juce::TextButton engineButton;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> engineAttachment;
    void updateEngineButton();

    juce::TextButton wavesButton { "Waves" };
    void chooseWaveFolder();
    void updateWavesButton();

    juce::TextButton loadButton { "Load" };
    juce::TextButton saveButton { "Save" };
    juce::TextButton prevButton { "<" };
    juce::TextButton nextButton { ">" };

    juce::ComboBox characterBox;
    juce::TextButton randomButton { "Randomise" };
    juce::Random rng;
    void randomise();

    juce::TextButton mutateButton { "Mutate" };
    juce::ComboBox strengthBox;
    juce::ArrowButton historyBack { "back", 0.5f, Theme::accent }, historyForward { "forward", 0.0f, Theme::accent };

    juce::TextButton noteLockButton { "Note Lock" };
    std::unique_ptr<NoteLockStrip> noteLockStrip;

    juce::Label masterLabel;
    juce::Slider masterKnob;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> masterAttachment;

    struct Card
    {
        std::unique_ptr<juce::Component> component;
        int span { 3 };
        std::function<int (int)> preferredHeight;
    };

    std::vector<Card> cards;
    std::unique_ptr<KeyboardPanel> keyboardPanel;

    juce::Viewport viewport;
    juce::Component canvasHolder;
    juce::Component canvas;
    static constexpr int kCanvasWidth = 1180;

    struct HeaderStrip : public juce::Component
    {
        void setRules (std::vector<int> x) { rules = std::move (x); repaint(); }
        void paint (juce::Graphics& g) override
        {
            g.setColour (Theme::comboBorder.withAlpha (0.55f));
            for (int x : rules)
                g.fillRect ((float) x, 10.0f, 1.0f, (float) getHeight() - 20.0f);
        }
        std::vector<int> rules;
    };

    HeaderStrip headerControls;
    static constexpr int kHeaderDesignWidth = 1720;
    static constexpr int kHeaderHeight = 46;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::TooltipWindow tooltips { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AquaVibrioEditor)
};

}
