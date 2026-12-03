#pragma once
// Aquanode Modular - AlphaBeta
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "CrtMatrix.h"

#include "Theme.h"

class AlphaLAF : public juce::LookAndFeel_V4 {
public:
    AlphaLAF();
    void refreshColours();

    void drawRotarySlider(juce::Graphics&, int x, int y, int w, int h,
        float pos, float startA, float endA, juce::Slider&) override;

    void drawComboBox(juce::Graphics&, int w, int h, bool down,
        int bx, int by, int bw, int bh, juce::ComboBox&) override;

    void positionComboBoxText(juce::ComboBox&, juce::Label&) override;

    juce::Font getComboBoxFont(juce::ComboBox&)   override;
    juce::Font getLabelFont(juce::Label&)       override;
    void       drawLabel(juce::Graphics&, juce::Label&) override;

    void fillTextEditorBackground(juce::Graphics&, int, int, juce::TextEditor&) override;

    void drawPopupMenuBackground(juce::Graphics&, int, int) override;
    void drawPopupMenuItem(juce::Graphics&, const juce::Rectangle<int>&,
        bool, bool, bool, bool, bool, const juce::String&,
        const juce::String&, const juce::Drawable*, const juce::Colour*) override;

    void drawButtonBackground(juce::Graphics&, juce::Button&,
        const juce::Colour&, bool, bool) override;
    void drawButtonText(juce::Graphics&, juce::TextButton&, bool, bool) override;
};

class LKnob : public juce::Component {
public:
    juce::Slider slider;
    const juce::String labelText;

    explicit LKnob(const juce::String& lab);
    void resized() override;
    void paint(juce::Graphics& g) override;
};

class WtSlot : public juce::Component, private juce::Timer {
public:
    juce::Slider slider;
    std::function<juce::String()> getName;
    std::function<void(int)> onLoad;
    std::function<void()> onClear;

    explicit WtSlot(const juce::String& title);
    ~WtSlot() override { stopTimer(); }
    void resized() override;
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void refresh() { timerCallback(); }
    void refreshColours();

private:
    juce::String title, shownName;
    juce::Rectangle<int> strip, titleArea;
    void timerCallback() override;
};

class EngineSwitch : public juce::Component, public juce::SettableTooltipClient {
public:
    EngineSwitch(juce::RangedAudioParameter& p, std::function<void(int)> onChange);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    int getValue() const { return value; }
private:
    juce::ParameterAttachment att;
    std::function<void(int)> changed;
    int value = 0;
};

class OrigPanel : public juce::Component {
public:
    OrigPanel(AlphaBetaAudioProcessor& p, int gridW, const int* colWidths, int numCols);
    ~OrigPanel() override;
    void paint(juce::Graphics&) override;
    void resized() override;

    juce::String randomize(juce::Random& rng, int mode);
    static juce::String randomizeState(AlphaBetaAudioProcessor& p, juce::Random& rng, int mode);
    static juce::StringArray randomModeNames();
    CrtMatrix& matrix() { return crt; }
    void loadBankPreset(int index);

    static AlphaOrig::Patch blendPatches(AlphaOrig::Patch A, const AlphaOrig::Patch& B, juce::Random& rng);
    void clearPresetSelection() { presetBox.setSelectedId(0, juce::dontSendNotification); }

private:
    AlphaBetaAudioProcessor& proc;
    const int gridW;
    std::vector<int> cw;
    CrtMatrix crt;

    juce::ComboBox wave[2][2], range[2][2], fType, glideMode, voices, lfoWave, lfoSync;
    LKnob mix1{ "O1 Mix" }, mix2{ "O2 Mix" }, balance{ "Balance" }, detune{ "Detune" }, spread{ "Spread" }, drive{ "Drive" };
    LKnob cutoff{ "Cutoff" }, reso{ "Resonance" }, envDepth{ "Env Depth" };
    LKnob fA{ "Flt Attack" }, fD{ "Flt Decay" }, fS{ "Flt Sustain" }, fF{ "Flt Fade" }, fR{ "Flt Release" };
    LKnob aA{ "Amp Attack" }, aD{ "Amp Decay" }, aS{ "Amp Sustain" }, aF{ "Amp Fade" }, aR{ "Amp Release" };
    LKnob vol{ "Volume" }, vel{ "Velocity" }, glideTime{ "Glide Time" }, glideBend{ "Glide Bend" };
    LKnob chWet{ "Chorus Wet" }, chTime{ "Chorus Time" }, chRate{ "Chorus Rate" };
    LKnob lfoRate{ "Rate" }, lfoAtt{ "Attack" };
    juce::Rectangle<int> lfoBox, infoBox, infoText;
    juce::ComboBox presetBox;
    juce::TextButton prevBtn{ "<" }, nextBtn{ ">" };

    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> sAtt;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>> cAtt;

    juce::Rectangle<int> cell(int col, int row) const;
    juce::Rectangle<int> comboBounds(int col, int row) const;
    void placeCB(juce::ComboBox&, int col, int row);
    void drawComboLabel(juce::Graphics&, const juce::ComboBox&, const juce::String&) const;
};

class AlphaBetaAudioProcessorEditor : public juce::AudioProcessorEditor {
public:
    explicit AlphaBetaAudioProcessorEditor(AlphaBetaAudioProcessor&);
    ~AlphaBetaAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;

private:
    AlphaBetaAudioProcessor& proc;
    AlphaLAF laf;

    juce::Rectangle<int> logoArea() const;
    void showThemePicker();
    void applyTheme();

    juce::ComboBox o1WaveA, o1OctA, o1WaveB, o1OctB;
    LKnob o1Morph{ "O1 Morph" };
    LKnob o1Detune{ "O1 Detune" };

    juce::ComboBox o2WaveA, o2OctA, o2WaveB, o2OctB;
    LKnob o2Morph{ "O2 Morph" };
    LKnob o2Detune{ "O2 Detune" };

    LKnob knobMix{ "OSC Mix" };
    LKnob knobDrive{ "Drive" };
    LKnob knobFM{ "FM" };
    LKnob knobSpread{ "Width" };

    LKnob fCutoff{ "Cutoff" };
    LKnob fRes{ "Resonance" };
    juce::ComboBox fType;
    juce::ComboBox resType;
    LKnob fAtt{ "Flt Attack" };
    LKnob fDec{ "Flt Decay" };
    LKnob fSus{ "Flt Sustain" };
    LKnob fRel{ "Flt Release" };
    LKnob fFade{ "Flt Fade" };
    LKnob fDepth{ "Flt Depth" };

    LKnob aVol{ "Volume" };
    LKnob aVel{ "Velocity" };
    LKnob aAtt{ "Amp Attack" };
    LKnob aDec{ "Amp Decay" };
    LKnob aSus{ "Amp Sustain" };
    LKnob aRel{ "Amp Release" };
    LKnob aFade{ "Amp Fade" };

    LKnob hWet{ "Chorus Wet" };
    LKnob hTime{ "Chorus Time" };
    LKnob hRate{ "Chorus Rate" };
    LKnob knobGlide{ "Glide" };

    LKnob o1Pitch{ "O1 Pitch" };
    LKnob o2Pitch{ "O2 Pitch" };

    LKnob knobNoise{ "Noise" };
    LKnob knobRing{ "Ringmod" };
    LKnob knobFFM{ "Filter FM" };
    juce::ComboBox ffmSrc;
    LKnob knobBend{ "Bend Range" };
    LKnob knobUnison{ "Unison" };
    LKnob knobAnalog{ "Analog" };
    juce::ComboBox voiceMode;
    juce::TooltipWindow tooltips{ this, 700 };

    std::array<WtSlot, 4> wtSlots{ WtSlot("A"), WtSlot("B"), WtSlot("A"), WtSlot("B") };
    LKnob knobTune{ "Tune" };

    CrtMatrix crt;
    struct LfoUi {
        juce::ComboBox wave, sync, mode;
        LKnob rate{ "Rate" };
        LKnob att{ "Attack" };
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> aWave, aSync, aMode;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> aRate, aAtt;
    };
    std::array<LfoUi, Mod::NUM_LFOS> lfoUi;
    std::array<juce::Rectangle<int>, Mod::NUM_LFOS> lfoBoxes;

    juce::TextButton importBtn{ "IMPORT" };
    juce::TextButton exportBtn{ "EXPORT" };
    juce::TextButton transferBtn{ "TRANSFER" };
    int nativeCharacters = 0;
    void doRandom();
    void blendExternal();

    std::unique_ptr<EngineSwitch> engineSwitch;
    std::unique_ptr<OrigPanel> origPanel;
    std::vector<juce::Component*> nativeOnly;
    void showEngine(int engine);

    juce::TextButton randomBtn;
    juce::ComboBox randomType;

    juce::TextButton saveBtn{ "SAVE" };
    juce::TextButton loadBtn{ "LOAD" };

    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    std::unique_ptr<SA>
        att_o1m, att_o1d, att_o2m, att_o2d,
        att_mix, att_drv, att_fm, att_spr,
        att_fcut, att_fres,
        att_fatt, att_fdec, att_fsus, att_frel, att_ffad, att_fdep,
        att_avol, att_avel, att_aatt, att_adec, att_asus, att_arel, att_afad,
        att_hwet, att_htim, att_hrat, att_glide,
        att_o1pit, att_o2pit,
        att_noise, att_ring, att_ffm, att_bend,
        att_uni, att_analog, att_tune;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 4> att_wtp;
    juce::Rectangle<int> wtRowBounds(int osc, int ab) const;

    std::unique_ptr<CA>
        att_o1wa, att_o1oa, att_o1wb, att_o1ob,
        att_o2wa, att_o2oa, att_o2wb, att_o2ob,
        att_ftyp, att_rtyp, att_ffms, att_vmode;

    static constexpr int TITLE_H = 34;
    static constexpr int ROWS = 6;
    static constexpr int COLS = 10;

    static constexpr int CW[COLS] = { 95,95,95,95, 22, 95,95, 22, 95,95 };
    static constexpr int GRID_W = 804;
    static constexpr int PANEL_W = 336;

    juce::Rectangle<int> cell(int col, int row) const;
    juce::Rectangle<int> knobArea(int col, int row) const;

    juce::Rectangle<int> oscComboBounds(int col, int row) const;
    void placeOscCB(juce::ComboBox& cb, int col, int row);
    void placeCB(juce::ComboBox&, int col, int row);
    void syncAllUIFromAPVTS();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AlphaBetaAudioProcessorEditor)
};
