#pragma once
// Aquanode Modular - Bassmaker: its panel

#include <JuceHeader.h>
#include "PluginProcessor.h"

namespace bmui
{
    // bottle-green enamel, cream lettering, vermilion for what is turned up
    inline const juce::Colour ground { 0xff102a25 }, plate { 0xff17392f }, edge { 0xff27564a }, well { 0xff0a1c18 },
                              cream { 0xfff4ead3 }, dim { 0xff9bb8aa }, red { 0xfff2552c }, brass { 0xffe3b34f };
    juce::Font font (float height, bool bold = false, float spacing = 0.0f);

    class Look : public juce::LookAndFeel_V4
    {
    public:
        Look();
        void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
        void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
        void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
        juce::Font getPopupMenuFont() override { return font (17.0f); }
    };

    // a knob; its caption shows the value while it is held or pointed at
    class Knob : public juce::Component
    {
    public:
        Knob (BassmakerProcessor&, int param, float diameter, bool big = false);
        void paint (juce::Graphics&) override;
        void resized() override;
        juce::Slider slider;

    private:
        void look();
        BassmakerProcessor& proc;
        const int param;
        const float diameter;
        juce::SliderParameterAttachment attachment;
        bool showing { false };
        struct Watch : juce::MouseListener { Knob* k { nullptr };
            void mouseEnter (const juce::MouseEvent&) override { k->look(); } void mouseExit (const juce::MouseEvent&) override { k->look(); }
            void mouseDown (const juce::MouseEvent&) override { k->look(); } void mouseUp (const juce::MouseEvent&) override { k->look(); } } watch;
    };

    // a switch with every position in sight; the waves as drawings
    class Switch : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        enum class Icons { none, waves, shapes };
        Switch (juce::RangedAudioParameter&, juce::StringArray labels, juce::String caption = {}, Icons icons = Icons::none, juce::Colour lit = cream);
        std::function<void (int)> onPick;
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;

    private:
        juce::Rectangle<float> body() const;
        juce::RangedAudioParameter& parameter;
        juce::StringArray labels;
        juce::String caption;
        Icons icons;
        juce::Colour lit;
        int now { 0 };
        juce::ParameterAttachment attachment;
    };

    // one of many: a box that opens a list
    class Pick : public juce::Component
    {
    public:
        Pick (BassmakerProcessor&, int param, juce::String caption);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;

    private:
        juce::RangedAudioParameter& parameter;
        juce::String caption;
        juce::ParameterAttachment attachment;
    };

    // the filter as it stands, for C3
    class Response : public juce::Component
    {
    public:
        explicit Response (BassmakerProcessor& p) : proc (p) { setInterceptsMouseClicks (false, false); }
        void paint (juce::Graphics&) override;
        void refresh();
    private:
        BassmakerProcessor& proc;
        bassmaker::Values shown {};
    };

    // an envelope's lines
    class Lines : public juce::Component
    {
    public:
        Lines (BassmakerProcessor& p, int firstParam) : proc (p), first (firstParam) { setInterceptsMouseClicks (false, false); }
        void paint (juce::Graphics&) override;
        void refresh();
    private:
        BassmakerProcessor& proc;
        const int first;
        bassmaker::Values shown {};
    };

    class Lamp : public juce::Component
    {
    public:
        Lamp() { setInterceptsMouseClicks (false, false); }
        void set (float v) { if (std::abs (v - level) > 0.03f) { level = v; repaint(); } }
        void paint (juce::Graphics&) override;
    private:
        float level { 0.0f };
    };

    // where the sound's name is: tap for the list
    class NameBox : public juce::Component
    {
    public:
        std::function<void()> onOpen;
        void set (const juce::String& n, bool isEdited) { if (n != name || isEdited != edited) { name = n; edited = isEdited; repaint(); } }
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override { if (onOpen) onOpen(); }
    private:
        juce::String name;
        bool edited { false };
    };
}

// The arpeggiator below the panel: the 303 module's grid - a lane each for the note, the octave, the accent, the
// slide and the step's time
class BassmakerArp : public juce::Component
{
public:
    explicit BassmakerArp (BassmakerProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { dragging = Drag::none; }
    void refresh();

private:
    static constexpr int lanes = 5, labelWidth = 52;
    enum class Drag { none, note, accent, slide, tempo, key, swing };

    float get (int i) const;
    void set (int i, float v);
    int steps() const { return proc.arpBars() * Acid303Pattern::kStepsPerBar; }
    void edit (const Acid303Pattern& p) { proc.setArpPattern (p); shown = p; seen = proc.arpEdits(); repaint(); }
    juce::Rectangle<float> laneRect (int lane) const;
    juce::Rectangle<float> slot (int lane, int step) const;
    bool cellAt (juce::Point<float>, int& lane, int& step) const;
    int stepAt (float x) const;
    void noteFrom (Acid303Step&, float y) const;
    void field (juce::Graphics&, juce::Rectangle<int>, const juce::String& caption, const juce::String& value, juce::Colour) const;

    BassmakerProcessor& proc;
    std::vector<std::unique_ptr<juce::Component>> switches;
    juce::TextButton run { "Run" }, random { "Random" }, clear { "Clear" }, style { "Any" };
    Acid303Pattern shown, editing;
    int seen { -1 }, shownStep { -2 };
    juce::String shownState;
    juce::Rectangle<int> tempoArea, keyArea, swingArea, gridArea;
    Drag dragging { Drag::none };
    float dragFrom { 0.0f }, dragValue { 0.0f };
    bool paintOn { false };
};

class BassmakerEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit BassmakerEditor (BassmakerProcessor&);
    ~BassmakerEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    static constexpr int W = 1200, H = 836;

    struct Panel : juce::Component { void paint (juce::Graphics&) override; } panel;

    void timerCallback() override;
    void step (int by);
    void openList();
    void openRoll();
    void load();
    void save();
    bmui::Knob& knob (int param, int x, int y, int w, int h, float diameter, bool big = false);
    bmui::Switch& toggle (int param, juce::StringArray labels, juce::String caption, int x, int y, int w, int h, bmui::Switch::Icons = bmui::Switch::Icons::none, juce::Colour = bmui::cream);

    BassmakerProcessor& proc;
    bmui::Look look;
    std::vector<std::unique_ptr<juce::Component>> parts;
    bmui::NameBox nameBox;
    bmui::Response response;
    bmui::Lines lines1, lines2;
    bmui::Lamp lfoLamp;
    BassmakerArp arp;
    juce::TextButton previous { "<" }, next { ">" }, loadButton { "Load" }, saveButton { "Save" }, rollButton { "New" };
    bmui::Pick* clock { nullptr };
    bmui::Knob* speed { nullptr };
    bmui::Knob* voices { nullptr };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::TooltipWindow tips { this, 900 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BassmakerEditor)
};
