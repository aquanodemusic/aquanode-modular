#pragma once
// Aquanode Modular - PhizmOsc
#include <JuceHeader.h>
#include "PluginProcessor.h"

class PhizmOscLookAndFeel : public juce::LookAndFeel_V4
{
public:
    PhizmOscLookAndFeel();
    void drawRotarySlider(juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawLabel(juce::Graphics&, juce::Label&) override;
    juce::Font getLabelFont(juce::Label&) override;
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText(juce::Graphics&, juce::TextButton&, bool, bool) override;

    static constexpr juce::uint32 col_accent1 = 0xffff6ec7;
    static constexpr juce::uint32 col_accent2 = 0xff6ec6ff;

private:
    const juce::Colour bg1{ 0xff1a0a2e };
    const juce::Colour bg2{ 0xff0d1f4f };
    const juce::Colour accent1{ col_accent1 };
    const juce::Colour accent2{ col_accent2 };
    const juce::Colour knobFace{ 0xff2a1a4a };
    const juce::Colour knobRim{ 0xff9940c8 };
};

class PhizmOscKnob : public juce::Component
{
public:
    PhizmOscKnob(const juce::String& label,
        juce::AudioProcessorValueTreeState& apvts,
        const juce::String& paramID,
        PhizmOscLookAndFeel& laf);
    ~PhizmOscKnob() override = default;
    void resized() override;

private:
    juce::Slider slider;
    juce::Label  label;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PhizmOscKnob)
};

class EvoCurveEditor : public juce::Component, private juce::Timer
{
public:
    EvoCurveEditor(TranswaveAudioProcessor& p, int oscIndex, const juce::String& titleText);
    ~EvoCurveEditor() override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;

private:
    void timerCallback() override { repaint(); }
    void handleDrag(const juce::MouseEvent& e);
    int   xToPointIndex(float px) const;
    float yToVal(float py) const;
    float pointToPixelX(int idx) const;
    float pointToPixelY(float val) const;
    juce::Rectangle<float> drawArea() const;
    juce::String steppedParamID() const;

    TranswaveAudioProcessor& proc;
    int          osc;
    juce::String title;
    int dragIndex = -1;

    juce::TextButton btnReset{ "FLAT" };
    juce::TextButton btnRamp{ "RAMP" };
    juce::TextButton btnStepped{ "STEP" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(EvoCurveEditor)
};

class WavetableDisplay : public juce::Component,
    private juce::Timer,
    public juce::FileDragAndDropTarget
{
public:
    WavetableDisplay(TranswaveAudioProcessor& p, int slot, const juce::String& label);
    ~WavetableDisplay() override;
    void paint(juce::Graphics& g) override;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void fileDragEnter(const juce::StringArray& files, int x, int y) override;
    void fileDragExit(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

    std::function<int()> getCycleSize;

private:
    void timerCallback() override { repaint(); }
    TranswaveAudioProcessor& proc;
    int          slotIndex;
    juce::String slotLabel;
    bool         dragOver = false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(WavetableDisplay)
};

class TranswaveAudioProcessorEditor : public juce::AudioProcessorEditor,
    private juce::Timer,
    public juce::FileDragAndDropTarget
{
public:
    TranswaveAudioProcessorEditor(TranswaveAudioProcessor&);
    ~TranswaveAudioProcessorEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

private:
    void timerCallback() override;

    void loadWavetableClicked(int slot);
    void loadWavetableFromChooser(int slot);
    void addGenerateMenuItems(juce::PopupMenu& menu, int slot);
    bool handleGenerateMenuResult(int result, int slot);
    void exportSlotAsWavClicked(int slot);
    void refreshSlotName(int slot);
    int  cycleSizeForSlot(int slot) const;
    void savePresetClicked();
    void loadPresetClicked();
    void stepPreset(int direction);
    void rollWave(int slot);
    void openPresetFileChooser();
    void setSampleFolderClicked();
    void loadPresetFromFile(const juce::File& src);
    void refreshUIAfterPresetLoad();

    TranswaveAudioProcessor& audioProcessor;
    PhizmOscLookAndFeel laf;

    PhizmOscKnob knobGain;

    PhizmOscKnob knobEvoTime, knobEvoLFORate, knobEvoLFODepth;
    PhizmOscKnob knobPosLFORate, knobPosLFODepth;

    PhizmOscKnob knobDetune, knobPitchLFO, knobPitchLFORate;
    PhizmOscKnob knobPitchEnvAmt, knobPitchEnvAtt, knobPitchEnvDec;

    PhizmOscKnob knobTwAtt, knobTwDec, knobTwSus, knobTwRel, knobTwAmt, knobTwVelAmt;
    juce::Label  sectionTWEnv;

    PhizmOscKnob knobFrameSnap, knobTwToFilter, knobEvoBPhaseOff,
        knobKeytrack, knobEvoTimeB, knobEvoRestart;
    juce::Label  sectionMisc;

    PhizmOscKnob knobAttack, knobDecay, knobSustain, knobRelease;
    PhizmOscKnob knobBitCrush, knobGrit;
    PhizmOscKnob knobScanStyle, knobScanJump;

    PhizmOscKnob knobFilterFreq, knobFilterRes;
    PhizmOscKnob knobFilterAtt, knobFilterDec, knobFilterSus, knobFilterRel;
    PhizmOscKnob knobFilterEnvAmt, knobFilterLFODep;

    PhizmOscKnob knobAttack2, knobDecay2, knobSustain2, knobRelease2;
    PhizmOscKnob knobOctaveA, knobOctaveB;
    PhizmOscKnob knobGlide, knobMono;

    PhizmOscKnob knobSpread, knobStereoWidth, knobUniDetune, knobStereoPhase;
    PhizmOscKnob knobOscMix;
    PhizmOscKnob knobChorusRate, knobChorusDepth;
    PhizmOscKnob knobRingMod;
    PhizmOscKnob knobReverbSize, knobReverbDamp, knobReverbWet;
    PhizmOscKnob knobNoise;

    EvoCurveEditor evoCurveEditorA, evoCurveEditorB;

    juce::Label sectionWT, sectionEvo, sectionPitch;
    juce::Label sectionADSR, sectionGrit, sectionScan, sectionFilter;
    juce::Label sectionOsc2, sectionOctave, sectionGlide, sectionFilterEnv;
    juce::Label sectionStereo, sectionFX;

    WavetableDisplay wtDisplayA, wtDisplayB;

    juce::TextButton loadButtonA;
    juce::Label      filenameLabelA, cycleSizeLabelA;
    juce::TextEditor cycleSizeEditorA;

    juce::TextButton loadButtonB;
    juce::Label      filenameLabelB, cycleSizeLabelB;
    juce::TextEditor cycleSizeEditorB;

    juce::Slider smoothSliderA, smoothSliderB;
    juce::Label  smoothLabelA, smoothLabelB;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> smoothAttachA, smoothAttachB;

    juce::TextButton savePresetButton, loadPresetButton;
    std::unique_ptr<aquanode::plugins::PresetIconButton> previousPreset, nextPreset, diceA, diceB;
    juce::Label      presetNameLabel, infoLabel;

    juce::TextButton toggleFrameInterp{ "INTERP" };
    juce::TextButton toggleFilterPerVoice{ "PV FILT" };
    juce::TextButton toggleVelToFrame{ "VEL>FRM" };
    juce::TextButton toggleEvoPhaseCarry{ "EVO CARRY" };
    juce::TextButton toggleSampleFolder{ "SET DIR" };

    std::unique_ptr<juce::FileChooser> fileChooser;

    bool editorReady = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TranswaveAudioProcessorEditor)
};
