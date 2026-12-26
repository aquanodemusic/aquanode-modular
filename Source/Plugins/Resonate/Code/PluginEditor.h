#pragma once
// Aquanode Modular - Resonate

#include <JuceHeader.h>
#include "PluginProcessor.h"

static juce::String midiNoteToNoteName(int midiNote)
{
    const char* noteNames[] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };
    int octave = (midiNote / 12) - 1;
    int note = midiNote % 12;
    return juce::String(noteNames[note]) + juce::String(octave);
}

class AKnob : public juce::Slider
{
public:
    AKnob()
    {
        setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        setTextBoxStyle(juce::Slider::TextBoxBelow, false, 50, 18);
        setRotaryParameters(juce::MathConstants<float>::pi * 1.2f,
            juce::MathConstants<float>::pi * 2.8f, true);
    }
};

class ALabel : public juce::Label
{
public:
    ALabel(const juce::String& text = {})
    {
        setText(text, juce::dontSendNotification);
        setJustificationType(juce::Justification::centred);
    }
};

class ValueDisplay : public juce::Component
{
public:
    void setValue(const juce::String& val) { value = val; repaint(); }
    void setIsNoteDisplay(bool b) { isNoteDisplay = b; repaint(); }

    void paint(juce::Graphics& g) override
    {
        if (isNoteDisplay)
        {
            g.setColour(juce::Colours::black);
            g.setFont(12.0f);
            auto bounds = getLocalBounds();
            bounds.removeFromLeft(30);
            int lw = (int) juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), "Note: ");
            g.drawText("Note: ", bounds.removeFromLeft(lw),
                juce::Justification::centredLeft);
            g.setColour(juce::Colour(0xff00aaaa));
            g.setFont(16.0f);
            g.drawText(value, bounds, juce::Justification::centredLeft);
        }
        else
        {
            g.setColour(juce::Colour(0xff00d4ff));
            g.setFont(12.0f);
            g.drawText(value, getLocalBounds(), juce::Justification::centred);
        }
    }
private:
    juce::String value;
    bool isNoteDisplay = false;
};

class MidiNoteDisplay : public juce::Component
{
public:
    void setNote(int midiNote)
    {
        if (midiNote == note) return;
        note = midiNote;
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        if (note < 0)
            return;

        auto r = getLocalBounds().toFloat().reduced(1.0f);
        g.setColour(juce::Colour(0xff00aaaa).withAlpha(0.18f));
        g.fillRoundedRectangle(r, 3.0f);
        g.setColour(juce::Colour(0xff007e8a));
        g.setFont(11.0f);
        g.drawText("MIDI " + midiNoteToNoteName(note), getLocalBounds(),
            juce::Justification::centred);
    }

private:
    int note = -1;
};

class BrandingPanel : public juce::Component
{
public:
    void paint(juce::Graphics& g) override
    {
        g.setColour(juce::Colours::white);
        g.setFont(16.0f);
        g.drawText("aqua", 0, 0, 60, 20, juce::Justification::left);
        g.drawText("node", 0, 20, 60, 20, juce::Justification::left);
        g.drawText("reso", 42, 0, 60, 20, juce::Justification::left);
        g.drawText("nate", 42, 20, 60, 20, juce::Justification::left);
    }
};

class ResonateChannel : public juce::Component, private juce::Slider::Listener
{
public:
    ResonateChannel(ResonateAudioProcessor& proc, int index);

    void paint(juce::Graphics& g) override;
    void resized() override;
    void sliderValueChanged(juce::Slider* slider) override;

    void setPerResMode(bool active);
    bool getPerResMode() const { return perResActive; }

    void refreshMidiDisplay();

    void bindEngine(const juce::String& prefix);

    static juce::String getRomanNumeral(int num);

    static constexpr int KNOB_SIZE = 90;
    static constexpr int LABEL_H = 14;
    static constexpr int ROW_SPACING = 4;
    static constexpr int BUTTON_H = 24;

    static constexpr int PER_RES_KNOB_SIZE = 70;
    static constexpr int PER_RES_ROW_SPACING = 2;

    static constexpr int PER_RES_EXTRA_HEIGHT =
        PER_RES_ROW_SPACING + (LABEL_H + PER_RES_KNOB_SIZE)
        + PER_RES_ROW_SPACING + BUTTON_H
        + PER_RES_ROW_SPACING + (LABEL_H + PER_RES_KNOB_SIZE)
        + PER_RES_ROW_SPACING + (LABEL_H + PER_RES_KNOB_SIZE);

private:
    int  resonatorIndex;
    bool perResActive = false;
    ResonateAudioProcessor& processor;

    AKnob noteKnob;
    AKnob pitchKnob;
    AKnob fineKnob;
    AKnob gainKnob;

    AKnob              perResDecayKnob;
    AKnob              perResColorKnob;
    AKnob              perResPanKnob;
    juce::ToggleButton perResConstButton;

    ValueDisplay    noteDisplay;
    MidiNoteDisplay midiDisplay;

    ALabel noteLabel{ "Note" };
    ALabel pitchLabel{ "Pitch" };
    ALabel fineLabel{ "Fine" };
    ALabel gainLabel{ "Gain" };
    ALabel perResDecayLabel{ "Decay" };
    ALabel perResColorLabel{ "Color" };
    ALabel perResPanLabel{ "Pan" };
    ALabel numberLabel;

    juce::ToggleButton enableButton;

    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> noteAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> pitchAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> fineAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> gainAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>  perResDecayAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>  perResColorAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>  perResPanAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>  perResConstAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>  enableAttachment;

    void updateDisplays();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ResonateChannel)
};

class ResonateAudioProcessorEditor : public juce::AudioProcessorEditor,
    private juce::Timer,
    private juce::Slider::Listener
{
public:
    ResonateAudioProcessorEditor(ResonateAudioProcessor&);
    ~ResonateAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    void timerCallback() override;
    void sliderValueChanged(juce::Slider* slider) override;

private:
    ResonateAudioProcessor& audioProcessor;

    juce::LookAndFeel_V4 ownLookAndFeel;

    juce::Component content;
    BrandingPanel   branding;

    juce::ComponentBoundsConstrainer constrainer;
    double uiScale = 1.0;

    juce::ComboBox      filterOnSelector;
    AKnob              filterFreqKnob;
    juce::ComboBox     filterTypeSelector;
    juce::ToggleButton midiEnableButton;
    ALabel filterLabel{ "Filter" };
    ALabel freqLabel{ "Frequency" };
    ALabel filterTypeLabel{ "Type" };

    juce::ComboBox engineSelector;
    ALabel engineLabel{ "Engine" };

    AKnob              smoothKnob;
    ALabel             smoothLabel{ "Smooth" };
    juce::ToggleButton expDecayButton;
    AKnob              chorusKnob, lfoRateKnob, lfoDepthKnob;
    ALabel             chorusLabel{ "Chorus" }, lfoRateLabel{ "LFO Rate" }, lfoDepthLabel{ "LFO Depth" };
    juce::ToggleButton centerButton, oversample2xButton;

    ValueDisplay freqDisplay;

    juce::ComboBox     modeSelector;
    AKnob              colorKnob;
    juce::ComboBox     perResSelector;
    AKnob              decayKnob;
    juce::ToggleButton constButton;
    juce::TextButton   savePresetButton;
    juce::TextButton   loadPresetButton;
    ALabel modeLabel{ "Shape Mode" };
    ALabel colorLabel{ "Color" };
    ALabel perResLabel{ "Res Mode" };
    ALabel decayLabel{ "Decay" };
    ALabel presetLabel{ "Preset" };
    ValueDisplay decayDisplay;
    ValueDisplay colorDisplay;

    std::unique_ptr<ResonateChannel> channels[ResonateAudioProcessor::MAX_RESONATORS];

    AKnob              widthKnob;
    AKnob              gainKnob;
    AKnob              dryWetKnob;
    juce::ToggleButton wetOnlyButton;
    ALabel widthLabel{ "Width" };
    ALabel gainLabel{ "Gain" };
    ALabel dryWetLabel{ "Dry/Wet" };
    ValueDisplay widthDisplay;
    ValueDisplay gainDisplay;
    ValueDisplay dryWetDisplay;

    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> filterAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>   filterFreqAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> filterTypeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> engineAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>   smoothAttachment, chorusAttachment,
                                                                            lfoRateAttachment, lfoDepthAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>   expDecayAttachment, centerAttachment,
                                                                            oversample2xAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> modeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>   decayAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>   constAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>   colorAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> perResAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>   midiEnableAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>   widthAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>   gainAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>   dryWetAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>   wetOnlyAttachment;

    std::unique_ptr<juce::FileChooser> fileChooser;

    bool currentPerResMode = false;

    int  currentEngine = -1;
    juce::String enginePrefix() const { return ResonateAudioProcessor::enginePrefix(currentEngine); }
    bool isCrisp() const { return currentEngine == ResonateAudioProcessor::EngineCrisp; }
    void bindEngine(int engine);
    void applyPerResMode(bool active);
    void updateGlobalEnablement();
    void layoutContent();
    void updateEditorSize();
    int  logicalHeight() const
    {
        const int base = isCrisp() ? CRISP_HEIGHT : BASE_HEIGHT;
        return currentPerResMode ? (base + PER_RES_EXTRA) : base;
    }
    int  logicalWidth() const { return isCrisp() ? CRISP_WIDTH : LOGICAL_WIDTH; }

    void showSavePresetDialog();
    void showLoadPresetDialog();
    void flashPresetMessage(const juce::String& msg);
    int  presetMessageTicks = 0;

    static constexpr int LOGICAL_WIDTH = 1168;
    static constexpr int BASE_HEIGHT = 412;

    static constexpr int CRISP_WIDTH = 1288;
    static constexpr int CRISP_HEIGHT = 456;

    static constexpr int PER_RES_EXTRA = ResonateChannel::PER_RES_EXTRA_HEIGHT;

    static constexpr double MIN_SCALE = 0.50;
    static constexpr double MAX_SCALE = 2.00;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ResonateAudioProcessorEditor)
};
