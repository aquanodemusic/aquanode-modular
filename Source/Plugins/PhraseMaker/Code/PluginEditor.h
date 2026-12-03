#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"

namespace phrasemaker
{
    // blue ink on paper
    namespace ink
    {
        const juce::Colour paper  { 0xfff4f0e4 };
        const juce::Colour paper2 { 0xffe9e4d3 };
        const juce::Colour deep   { 0xff17306e };
        const juce::Colour blue   { 0xff2b55b8 };
        const juce::Colour wash   { 0xff6f93d8 };
        const juce::Colour faint  { 0xffb9c8e8 };
    }

    class InkLookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        InkLookAndFeel();
        void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
        void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
        void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool over, bool down) override;
        void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
        juce::Font getComboBoxFont (juce::ComboBox&) override;
        void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
        void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                               juce::Slider::SliderStyle, juce::Slider&) override;
        void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;
        juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
        juce::Font getPopupMenuFont() override;
    };

    class PhraseMakerEditor;

    // one lane: its source, its sound, and its part of the phrase
    class LaneRow : public juce::Component
    {
    public:
        LaneRow (PhraseMakerEditor& owner, int index);
        void refresh (const Lane& l);
        void resized() override;
        void paint (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent&) override;
        juce::Rectangle<int> phraseArea, shapeArea;

    private:
        PhraseMakerEditor& ed;
        const int idx;
        juce::ComboBox source;
        juce::TextButton synth, load { "LOAD" }, render { "RENDER" }, open { "OPEN" }, lock { "LOCK" }, mute { "M" }, solo { "S" };
        juce::Slider gain, pan;
        Lane shown;
        void chooseSynth();
        void chooseFile();
        std::unique_ptr<juce::FileChooser> chooser;
        friend class PhraseMakerEditor;
    };

    // a lane's synth, shown over the lanes: change it, close it, RENDER records it as it is
    class SynthPanel : public juce::Component
    {
    public:
        SynthPanel (PhraseMakerEditor& owner, int lane, std::shared_ptr<AquanodeModularAudioProcessor> synth, const juce::String& name);
        ~SynthPanel() override;
        void paint (juce::Graphics&) override;
        void resized() override;
        void dropEditor();
        const int lane;

    private:
        PhraseMakerEditor& ed;
        std::shared_ptr<AquanodeModularAudioProcessor> keep;
        std::unique_ptr<juce::AudioProcessorEditor> editor;
        juce::String title;
        juce::TextButton close { "CLOSE" }, renderB { "RENDER" };
    };

    class PhraseMakerEditor : public juce::AudioProcessorEditor, private juce::Timer
    {
    public:
        explicit PhraseMakerEditor (PhraseMakerProcessor&);
        ~PhraseMakerEditor() override;
        void paint (juce::Graphics&) override;
        void paintOverChildren (juce::Graphics&) override;
        void resized() override;

        PhraseMakerProcessor& proc;
        float animation { 0.0f };
        void openLaneSynth (int lane);
        void closeLaneSynth (bool render);

    private:
        void timerCallback() override;
        void layoutLanes();
        void makeBackdrop();

        InkLookAndFeel lnf;
        juce::Image backdrop;

        struct Labeled { juce::ComboBox box; juce::String label; std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> att; };
        struct Knob { juce::Slider slider; juce::String label; std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att; };
        std::array<Labeled, 8> combos;
        std::array<Knob, 5> knobs;
        juce::TextButton live { "LIVE GRAINS" }, synthLive { "LIVE SYNTHS" };
        juce::TextButton play { "PLAY" };
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> liveAtt, synthLiveAtt, playAtt;
        std::unique_ptr<SynthPanel> panel;
        juce::TextButton generate { "GENERATE" }, slice { "SLICE" }, alignB { "ALIGN" }, shape { "SHAPE" }, stop { "CANCEL" };
        juce::OwnedArray<LaneRow> rows;
        juce::uint32 lastChange { 0xffffffffu };
        int lastCount { -1 };
        bool wasPlaying { false }, wasBusy { false };
        juce::Rectangle<int> lanesArea, statusArea;
    };
}
