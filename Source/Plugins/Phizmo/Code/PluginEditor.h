#pragma once
// Aquanode Modular - Phizmo
#include <JuceHeader.h>
#include "PluginProcessor.h"

class PhizmoLookAndFeel : public juce::LookAndFeel_V4
{
public:
    PhizmoLookAndFeel();
    void drawRotarySlider(juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawLabel(juce::Graphics&, juce::Label&) override;
    juce::Font getLabelFont(juce::Label&) override;
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText(juce::Graphics&, juce::TextButton&, bool, bool) override;

    static float guiScale;
    static constexpr float kBaseTextPx = 12.0f;

    static juce::Font font(float designPx, bool bold = true)
    {
        auto o = juce::FontOptions().withHeight(juce::jmax(7.0f, designPx * guiScale));
        return juce::Font(bold ? o.withStyle("Bold") : o);
    }
    static juce::Font panelFont(bool bold = true) { return font(kBaseTextPx, bold); }

    static constexpr juce::uint32 col_accent1 = 0xffff2e93;
    static constexpr juce::uint32 col_accent2 = 0xff8a5bff;
    static constexpr juce::uint32 col_led = 0xffff3b3b;

private:
    const juce::Colour bg1{ 0xff2a0a3a };
    const juce::Colour bg2{ 0xff120a3a };
    const juce::Colour accent1{ col_accent1 };
    const juce::Colour accent2{ col_accent2 };
    const juce::Colour knobFace{ 0xff141018 };
    const juce::Colour knobRim{ 0xff45304f };
};

class PhKnob : public juce::Component
{
public:
    PhKnob(juce::AudioProcessorValueTreeState& s, juce::LookAndFeel* laf,
        const juce::String& caption, const juce::String& paramID = {},
        bool stepped = false);
    void resized() override;
    void setCaption(const juce::String& c) { label.setText(c, juce::dontSendNotification); }
    void bind(const juce::String& paramID);
    juce::Slider& getSlider() { return slider; }

private:
    juce::AudioProcessorValueTreeState& state;
    juce::Slider slider;
    juce::Label  label;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PhKnob)
};

class PhButton : public juce::TextButton
{
public:
    explicit PhButton(const juce::String& text) : juce::TextButton(text) {}
    bool ledLit = false;
    bool hasLed = true;
    void paintButton(juce::Graphics&, bool, bool) override;
};

class LCDDisplay : public juce::Component
{
public:
    void setText(const juce::String& t) { text = t; repaint(); }
    void setName(const juce::String& n) { if (n != name) { name = n; repaint(); } }
    void paint(juce::Graphics&) override;
private:
    juce::String text{ "PHZM" }, name;
};

class EvoCurveEditor : public juce::Component, private juce::Timer
{
public:
    EvoCurveEditor(PhizmoAudioProcessor& p, int oscIndex, const juce::String& titleText);
    ~EvoCurveEditor() override;
    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
private:
    void timerCallback() override { refreshEvoModeLabel(); repaint(); }
    void handleDrag(const juce::MouseEvent& e);
    int   xToPointIndex(float px) const;
    float yToVal(float py) const;
    float pointToPixelX(int idx) const;
    float pointToPixelY(float val) const;
    juce::Rectangle<float> drawArea() const;
    juce::String steppedParamID() const;
    juce::String modeParamID() const;
    void refreshEvoModeLabel();

    PhizmoAudioProcessor& proc;
    int          osc;
    juce::String title;
    int dragIndex = -1;

    PhButton btnReset{ "FLAT" };
    PhButton btnRamp{ "RAMP" };
    PhButton btnStepped{ "STEP" };

    PhButton btnEvoMode{ "EVO: NORM" };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(EvoCurveEditor)
};

class WavetableDisplay : public juce::Component,
    private juce::Timer,
    public juce::FileDragAndDropTarget
{
public:
    WavetableDisplay(PhizmoAudioProcessor& p, int slot, const juce::String& label);
    ~WavetableDisplay() override;
    void paint(juce::Graphics& g) override;
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void fileDragEnter(const juce::StringArray& files, int x, int y) override;
    void fileDragExit(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;
    std::function<int()> getCycleSize;
    void setSlot(int s) { slotIndex = s; repaint(); }
    int  getSlot() const { return slotIndex; }
private:
    void timerCallback() override { repaint(); }
    PhizmoAudioProcessor& proc;
    int          slotIndex;
    juce::String slotLabel;
    bool         dragOver = false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(WavetableDisplay)
};

struct SectionPanel : public juce::Component
{
    juce::String title;
    explicit SectionPanel(const juce::String& t) : title(t) {}
    void paint(juce::Graphics&) override;
};

class PhizmoAudioProcessorEditor : public juce::AudioProcessorEditor,
    private juce::Timer,
    public juce::FileDragAndDropTarget
{
public:
    PhizmoAudioProcessorEditor(PhizmoAudioProcessor&);
    ~PhizmoAudioProcessorEditor() override;
    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

    void mouseUp(const juce::MouseEvent& e) override;
    void mouseMove(const juce::MouseEvent& e) override;

private:
    void timerCallback() override;

    juce::Rectangle<int> logoArea() const;
    juce::Rectangle<int> randomBadgeArea() const;
    void showRandomPresetMenu();

    void selectSound(int snd);
    void selectOsc(int osc);
    void selectEG(int eg);
    void refreshLeds();
    void updateOctaveButton();

    void refreshSoundButtons();

    void loadFactoryWavetable(int slot);
    void loadFactoryWavetableFromChooser(int slot);

    void addGenerateMenuItems(juce::PopupMenu& menu, int slot);
    bool handleGenerateMenuResult(int result, int slot);
    void showGenerateStatus(const juce::String& text);
    juce::String lastGenerateStatus;
    void exportSlotAsWavClicked(int slot);
    void loadPresetFromFile(const juce::File& src);
    void savePresetClicked();
    void loadPresetClicked();
    void loadPresetFromChooser();
    void stepPreset(int direction);
    void showLoadedPreset();
    void rollWave(int slot);
    void tapTempo();

    std::unique_ptr<PhKnob> makeKnob(const juce::String& cap, const juce::String& id, bool stepped = false);
    std::unique_ptr<PhButton> makeButton(const juce::String& txt, bool toggle = false);
    std::unique_ptr<PhButton> makeActionButton(const juce::String& txt);

    PhizmoAudioProcessor& audioProcessor;
    PhizmoLookAndFeel laf;

    int currentOsc = 0;
    int currentEG = 2;

    LCDDisplay lcd;

    SectionPanel secRev{ "GLOBAL REVERB" };
    SectionPanel secVolume{ "GLOBAL" }, secPreset{ "PRESET" },
        secSound{ "EDIT / ON  VOICE" },
        secNoise{ "VOICE NOISE" }, secKbd{ "GLOBAL KEYBOARD" },
        secOsc{ "EDIT / ON  OSC" }, secPitch{ "OSC PITCH" }, secGlide{ "GLIDE" },
        secEnv{ "OSC ENVELOPE" }, secAmp{ "OSC AMPLITUDE" },
        secTempo{ "TEMPO" }, secArp{ "GLOBAL ARPEGGIATOR" }, secFx{ "GLOBAL EFFECTS" },
        secWave{ "OSC WAVE" }, secFilter{ "VOICE FILTER" }, secMod{ "OSC MODULATION (LFO)" },
        secTwEnv{ "TRANSWAVE ENV" },
        secRT{ "REALTIME  CONTROL" }, secEvo{ "TRANSWAVES" };

    std::unique_ptr<PhKnob> kVolume;

    std::unique_ptr<PhButton> bLoad, bSave;
    std::unique_ptr<aquanode::plugins::PresetIconButton> bPrev, bNext, bDiceA, bDiceB;

    std::unique_ptr<PhButton> bSoundEdit[4], bSoundOn[4];

    std::unique_ptr<PhButton> bOscOn1, bOscOn2;
    std::unique_ptr<PhKnob> kSoundLow, kSoundHigh, kSoundLevel;

    std::unique_ptr<PhKnob> kVelCurve, kBendRange;

    std::unique_ptr<PhButton> bOsc1, bOsc2;

    std::unique_ptr<PhKnob> kTune, kFine, kPitchMod, kPitchAmt;
    std::unique_ptr<PhButton> bPitchModSel, bWaveModSel, bFiltModSel;

    std::unique_ptr<PhButton> bMono;
    std::unique_ptr<PhKnob> kGlide;

    std::unique_ptr<PhButton> bEgSelect, bEgMode;
    std::unique_ptr<PhKnob> kAttack, kDecay, kSustain, kRelease, kEnvVel;

    std::unique_ptr<PhKnob> kLevel, kPan;

    std::unique_ptr<PhKnob> kWaveMod, kWaveAmt;

    std::unique_ptr<PhButton> bFilterType;
    std::unique_ptr<PhKnob> kCutoff, kReso, kFiltMod, kFiltAmt, kFiltKbd;

    std::unique_ptr<PhButton> bModSelect;
    std::unique_ptr<PhKnob> kLfoShape, kLfoSpeed, kLfoSync;
    std::unique_ptr<PhKnob> kNoiseRate, kNoiseSync;
    std::unique_ptr<PhKnob> kNoise;
    std::unique_ptr<PhKnob> kNoiseFreq, kNoiseQ, kNoiseType;
    std::unique_ptr<PhKnob> kEvoLFORate, kEvoLFODepth;

    std::unique_ptr<PhButton> bFxSelect, bFxBusSelect;
    std::unique_ptr<PhKnob> kFxAlgo, kFxVariation, kFxMix;
    std::unique_ptr<PhKnob> kRevVariation, kRevAmount;

    std::unique_ptr<PhButton> bArpOn, bArpLatch;
    std::unique_ptr<PhKnob> kArpRange, kArpMode, kArpRate;

    std::unique_ptr<PhButton> bTap;
    std::unique_ptr<PhKnob> kTempo;

    std::unique_ptr<PhKnob> kF, kI, kZ, kM, kO;
    std::unique_ptr<PhKnob> kODest;

    std::unique_ptr<EvoCurveEditor> evoA, evoB;
    std::unique_ptr<WavetableDisplay> wtA, wtB;
    std::unique_ptr<PhButton> bLoadA, bLoadB;
    std::unique_ptr<PhKnob> kEvoTime, kScanStyle, kOscMix, kSpread;

    std::unique_ptr<PhKnob> kEvoOffA, kEvoOffB, kEvoSlewA, kEvoSlewB;

    std::unique_ptr<PhKnob> kFiltEnvAmt, kDetune, kKeytrack;
    std::unique_ptr<PhKnob> kTwAmt, kTwAtt, kTwDec, kTwToFilt, kTwVel;
    std::unique_ptr<PhKnob> kFrameSnap, kGrit, kJumpProb, kRingMod, kStWidth;
    std::unique_ptr<PhKnob> kUniDet, kPosLFORate, kPosLFODep;

    std::unique_ptr<PhButton> bOctave, bVelFrame;

    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> buttonAtts;

    std::unique_ptr<juce::FileChooser> fileChooser;
    double lastTapTime = 0.0;

    bool editorReady = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PhizmoAudioProcessorEditor)
};
