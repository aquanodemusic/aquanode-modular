#pragma once
// Aquanode Modular - Tidebreeze

#include "PluginProcessor.h"

namespace tbui
{
    struct Palette
    {

        static juce::Colour frameTop()    { return juce::Colour (0xffd5dee2); }
        static juce::Colour frameBottom() { return juce::Colour (0xff9fb2ba); }
        static juce::Colour frameLine()   { return juce::Colour (0xff60757f); }
        static juce::Colour navy()        { return juce::Colour (0xff13304a); }
        static juce::Colour cyan()        { return juce::Colour (0xff3fe0f5); }
        static juce::Colour cyanDeep()    { return juce::Colour (0xff1593b0); }

        static juce::Colour glassCentre() { return juce::Colour (0xff2bbfdd); }
        static juce::Colour glassEdge()   { return juce::Colour (0xff0b6884); }
        static juce::Colour phBright()    { return juce::Colour (0xfff2feff); }
        static juce::Colour phMid()       { return juce::Colour (0xffc4f6ff); }
        static juce::Colour phDim()       { return juce::Colour (0xff8fe3f2); }
        static juce::Colour well()        { return juce::Colour (0x34002a38); }
        static juce::Colour inset()       { return juce::Colour (0x66002430); }
    };

    class LookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        LookAndFeel();
        void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override;
        void drawComboBox (juce::Graphics&, int w, int h, bool down, int, int, int, int, juce::ComboBox&) override;
        juce::Font getComboBoxFont (juce::ComboBox&) override;
        void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
        void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
        void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
        void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool over, bool down) override;
        juce::Font getPopupMenuFont() override;
        void drawScrollbar (juce::Graphics&, juce::ScrollBar&, int x, int y, int w, int h, bool vertical, int thumbStart, int thumbSize, bool over, bool down) override;
        static juce::Font font (float size, bool bold = false);
        static juce::Font crt (float size, bool bold = false);
    };

    void glowText (juce::Graphics&, const juce::String&, juce::Rectangle<float>, juce::Justification, juce::Colour, float intensity = 1.0f);
}

class TidebreezeAudioProcessorEditor : public juce::AudioProcessorEditor,
                                       private juce::Timer
{
public:
    explicit TidebreezeAudioProcessorEditor (TidebreezeAudioProcessor&);
    ~TidebreezeAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;

    enum Page { PagePlay, PageLayer, PageMod, PageEffects, PageWaves, PagePresets, NumPages };
    void showPage (int page);
    void showOsc (int layer);
    void showEnvelope (int which);
    void showWave (int choice) { waveFocus = choice; showPage (PageWaves); }

    static constexpr int kWidth = 1100, kHeight = 620;

private:
    void timerCallback() override;
    void buildPage();
    void showProgramMenu();
    void showRandomMenu();
    void stepProgram (int delta);
    void savePreset();
    void loadPreset();
    void loadWaveFile (int slot);
    void paintBezel (juce::Graphics&, juce::Rectangle<float> glass, float radius);
    void paintGlass (juce::Graphics&, juce::Rectangle<float> glass, float radius);
    juce::Image makeTubeOverlay (juce::Rectangle<int> glass, float radius);

    juce::Rectangle<int> logoArea() const;
    juce::Rectangle<int> layerSummaryArea (int layer) const;
    static constexpr int rightX = 804, rightW = 280;
    static constexpr int navY = 161;
    juce::Rectangle<int> displayArea() const;
    juce::Rectangle<int> screenArea() const;
    juce::Rectangle<int> pageArea() const;

    TidebreezeAudioProcessor& proc;
    tbui::LookAndFeel laf;
    juce::Image displayOverlay, screenOverlay;

    std::vector<std::unique_ptr<juce::Component>> top;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> keyAttachments;
    juce::TextButton prevButton { "<" }, nextButton { ">" }, diceButton { "ROLL" }, loadButton { "LOAD" }, saveButton { "SAVE" };
    juce::TextButton tabs[NumPages];
    juce::TextButton oscTabs[2];
    int page = PagePlay, oscEdit = 0, envEdit = 0;
    int presetCategory = -1;           // (7.5.3) the PRESETS page's category (-1: the current program's)

    std::unique_ptr<juce::Component> pageComp;
    std::unique_ptr<juce::FileChooser> chooser;
    int waveFocus = 0;
    int lastArchetype = 0;
    int lastFxTypes = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TidebreezeAudioProcessorEditor)
};
