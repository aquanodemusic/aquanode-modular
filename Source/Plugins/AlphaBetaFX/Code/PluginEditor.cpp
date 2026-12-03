// Aquanode Modular - AlphaBetaFX
#include "PluginEditor.h"

FXAlphaLAF::FXAlphaLAF() {
    setColour(juce::ComboBox::backgroundColourId, FXPal::bg);
    setColour(juce::ComboBox::textColourId, FXPal::text);
    setColour(juce::ComboBox::arrowColourId, FXPal::blue);
    setColour(juce::ComboBox::outlineColourId, FXPal::track);
    setColour(juce::ComboBox::focusedOutlineColourId, FXPal::blue);
    setColour(juce::PopupMenu::backgroundColourId, juce::Colour(0xFF1C2030));
    setColour(juce::PopupMenu::textColourId, juce::Colour(0xFFCDD2DA));
    setColour(juce::PopupMenu::highlightedBackgroundColourId, FXPal::blueDark);
    setColour(juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
}

void FXAlphaLAF::drawRotarySlider(juce::Graphics& g,
    int x, int y, int width, int height,
    float sliderPos, float startAngle, float endAngle,
    juce::Slider& )
{
    auto bounds = juce::Rectangle<float>((float)x, (float)y,
        (float)width, (float)(height - 13)).reduced(8.0f);
    float radius = juce::jmin(bounds.getWidth(), bounds.getHeight()) * 0.5f;
    float cx = bounds.getCentreX();
    float cy = bounds.getCentreY();
    float angle = startAngle + sliderPos * (endAngle - startAngle);

    g.setColour(juce::Colour(0x50000000));
    g.fillEllipse(cx - radius + 1.5f, cy - radius + 2.5f, radius * 2.0f, radius * 2.0f);

    juce::ColourGradient body(
        FXPal::knobTop, cx - radius * 0.4f, cy - radius * 0.5f,
        FXPal::knobBot, cx + radius * 0.5f, cy + radius * 0.6f, false);
    body.addColour(0.45, juce::Colour(0xFFB0B8C4));
    body.addColour(0.70, juce::Colour(0xFF747D8A));
    g.setGradientFill(body);
    g.fillEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);

    g.setColour(juce::Colours::white.withAlpha(0.18f));
    g.fillEllipse(cx - radius * 0.7f, cy - radius * 0.75f, radius * 0.9f, radius * 0.65f);

    g.setColour(FXPal::knobRim);
    g.drawEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f, 1.4f);

    float arcR = radius + 4.0f;
    {
        juce::Path tr;
        tr.addCentredArc(cx, cy, arcR, arcR, 0.0f, startAngle, endAngle, true);
        g.setColour(FXPal::track);
        g.strokePath(tr, juce::PathStrokeType(3.8f,
            juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    if (sliderPos > 0.001f) {
        juce::Path va;
        va.addCentredArc(cx, cy, arcR, arcR, 0.0f, startAngle, angle, true);
        juce::ColourGradient arcG(
            FXPal::blueDark, cx - arcR, cy,
            FXPal::blueBright, cx + arcR, cy, false);
        arcG.addColour(0.4, FXPal::blue);
        arcG.addColour(0.75, FXPal::blueMid);
        g.setGradientFill(arcG);
        g.strokePath(va, juce::PathStrokeType(3.8f,
            juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        float dotX = cx + std::sin(angle) * arcR;
        float dotY = cy - std::cos(angle) * arcR;
        g.setColour(FXPal::blueBright);
        g.fillEllipse(dotX - 2.8f, dotY - 2.8f, 5.6f, 5.6f);
        g.setColour(FXPal::blueGlow);
        g.fillEllipse(dotX - 5.5f, dotY - 5.5f, 11.0f, 11.0f);
    }

    {
        float sinA = std::sin(angle), cosA = std::cos(angle);
        float li = radius * 0.25f, lo = radius * 0.80f;
        g.setColour(juce::Colours::white.withAlpha(0.90f));
        g.drawLine(cx + sinA * li, cy - cosA * li, cx + sinA * lo, cy - cosA * lo, 2.0f);
    }

    g.setColour(FXPal::blue);
    g.fillEllipse(cx - 2.2f, cy - 2.2f, 4.4f, 4.4f);
}

void FXAlphaLAF::drawComboBox(juce::Graphics& g, int width, int height,
    bool isDown, int, int, int, int, juce::ComboBox& box)
{
    auto r = juce::Rectangle<float>(0.5f, 0.5f,
        (float)width - 1.0f, (float)height - 1.0f);
    juce::ColourGradient bg(
        isDown ? juce::Colour(0xFFC8CDDA) : juce::Colour(0xFFD6DAE4), 0.f, 0.f,
        isDown ? juce::Colour(0xFFB8BDC8) : juce::Colour(0xFFC0C5D0), 0.f, (float)height,
        false);
    g.setGradientFill(bg);
    g.fillRoundedRectangle(r, 4.0f);
    bool active = box.isPopupActive();
    g.setColour(active ? FXPal::blue : juce::Colour(0xFF7A8090));
    g.drawRoundedRectangle(r, 4.0f, active ? 1.8f : 1.1f);
    float ax = (float)width - 13.0f;
    float ay = (float)height * 0.5f;
    juce::Path arr;
    arr.addTriangle(ax - 4.0f, ay - 2.5f, ax + 4.0f, ay - 2.5f, ax, ay + 3.5f);
    g.setColour(active ? FXPal::blueBright : FXPal::blue);
    g.fillPath(arr);
}

void FXAlphaLAF::positionComboBoxText(juce::ComboBox& box, juce::Label& label) {
    label.setBounds(5, 0, box.getWidth() - 24, box.getHeight());
    label.setJustificationType(juce::Justification::centredLeft);
}

juce::Font FXAlphaLAF::getComboBoxFont(juce::ComboBox&) {
    return juce::Font(juce::Font::getDefaultMonospacedFontName(), 10.5f, juce::Font::plain);
}
juce::Font FXAlphaLAF::getLabelFont(juce::Label&) {
    return juce::Font(juce::Font::getDefaultMonospacedFontName(), 10.0f, juce::Font::plain);
}
void FXAlphaLAF::drawLabel(juce::Graphics& g, juce::Label& label) {
    g.setFont(getLabelFont(label));
    g.setColour(FXPal::textDim);
    g.drawText(label.getText(), label.getLocalBounds(),
        label.getJustificationType(), true);
}
void FXAlphaLAF::fillTextEditorBackground(juce::Graphics& g, int w, int h, juce::TextEditor&) {
    g.setColour(FXPal::bg);
    g.fillRect(0, 0, w, h);
}

void FXAlphaLAF::drawPopupMenuBackground(juce::Graphics& g, int w, int h) {
    g.setColour(juce::Colour(0xFF1C2030));
    g.fillRoundedRectangle(0.f, 0.f, (float)w, (float)h, 6.0f);
    g.setColour(FXPal::blueDark.withAlpha(0.5f));
    g.drawRoundedRectangle(0.5f, 0.5f, (float)w - 1.f, (float)h - 1.f, 6.0f, 1.0f);
}

void FXAlphaLAF::drawPopupMenuItem(juce::Graphics& g,
    const juce::Rectangle<int>& area,
    bool , bool isActive, bool isHighlighted,
    bool , bool ,
    const juce::String& text,
    const juce::String& ,
    const juce::Drawable* ,
    const juce::Colour* )
{
    if (isHighlighted && isActive) {
        g.setColour(FXPal::blueDark.withAlpha(0.7f));
        g.fillRoundedRectangle(area.toFloat().reduced(2.f, 1.f), 3.f);
    }
    g.setFont(juce::Font(juce::Font::getDefaultMonospacedFontName(), 11.0f, juce::Font::plain));
    g.setColour(isActive ? juce::Colour(0xFFCDD2DA) : juce::Colour(0xFF505A6A));
    g.drawText(text, area.reduced(10, 0), juce::Justification::centredLeft, true);
}

void FXAlphaLAF::drawButtonBackground(juce::Graphics& g,
    juce::Button& btn, const juce::Colour&,
    bool isHighlighted, bool isDown)
{
    auto r = btn.getLocalBounds().toFloat().reduced(1.0f);
    juce::ColourGradient body(
        isDown ? FXPal::blueDark : (isHighlighted ? FXPal::blue : juce::Colour(0xFF3A4050)),
        r.getX(), r.getY(),
        isDown ? FXPal::blue.darker(0.3f) : (isHighlighted ? FXPal::blueMid : juce::Colour(0xFF252A38)),
        r.getX(), r.getBottom(), false);
    g.setGradientFill(body);
    g.fillRoundedRectangle(r, 5.0f);
    g.setColour(isHighlighted || isDown ? FXPal::blue : FXPal::blueDark.withAlpha(0.8f));
    g.drawRoundedRectangle(r, 5.0f, isDown ? 2.0f : 1.3f);
}

void FXAlphaLAF::drawButtonText(juce::Graphics& g, juce::TextButton& btn, bool, bool) {
    g.setFont(juce::Font(juce::Font::getDefaultMonospacedFontName(), 10.5f, juce::Font::plain));
    g.setColour(FXPal::blueBright);
    g.drawText(btn.getButtonText(), btn.getLocalBounds(), juce::Justification::centred, true);
}

void FXAlphaLAF::drawToggleButton(juce::Graphics& g, juce::ToggleButton& btn,
    bool isHighlighted, bool )
{
    bool on = btn.getToggleState();
    bool isMidi = (btn.getName() == "midi");

    juce::Colour accentOn = isMidi ? FXPal::blue : FXPal::envOn;
    juce::Colour accentGlow = isMidi ? FXPal::blueGlow : FXPal::envOnGlow;
    juce::String labelOn = isMidi ? "MIDI" : "ENV  ON";
    juce::String labelOff = isMidi ? "AUTO" : "ENV  OFF";

    auto r = btn.getLocalBounds().toFloat().reduced(2.0f);
    float cr = r.getHeight() * 0.5f;

    if (on) {
        juce::ColourGradient bg(
            accentOn.darker(0.1f), r.getX(), r.getY(),
            accentOn.darker(0.4f), r.getX(), r.getBottom(), false);
        g.setGradientFill(bg);
    }
    else {
        juce::ColourGradient bg(
            juce::Colour(0xFF3A4050), r.getX(), r.getY(),
            juce::Colour(0xFF252A38), r.getX(), r.getBottom(), false);
        g.setGradientFill(bg);
    }
    g.fillRoundedRectangle(r, cr);

    g.setColour(on
        ? accentOn.withAlpha(isHighlighted ? 1.0f : 0.8f)
        : juce::Colour(0xFF555F70).withAlpha(isHighlighted ? 0.9f : 0.6f));
    g.drawRoundedRectangle(r, cr, on ? 1.5f : 1.0f);

    float dotR = r.getHeight() * 0.28f;
    float dotY = r.getCentreY();
    float dotX = on ? r.getRight() - dotR - 5.0f : r.getX() + dotR + 5.0f;
    g.setColour(on ? accentOn.brighter(0.5f) : juce::Colour(0xFF505A6A));
    g.fillEllipse(dotX - dotR, dotY - dotR, dotR * 2.0f, dotR * 2.0f);

    if (on) {
        g.setColour(accentGlow);
        g.fillEllipse(dotX - dotR * 2.2f, dotY - dotR * 2.2f, dotR * 4.4f, dotR * 4.4f);
    }

    juce::String label = on ? labelOn : labelOff;
    float textX = on ? r.getX() + 8.0f : r.getX() + 14.0f;
    float textW = r.getWidth() - 18.0f;
    g.setFont(juce::Font(juce::Font::getDefaultMonospacedFontName(), 9.5f, juce::Font::bold));
    g.setColour(on ? juce::Colours::white.withAlpha(0.92f)
        : juce::Colour(0xFF7A8494));
    g.drawText(label,
        juce::Rectangle<float>(textX, r.getY(), textW, r.getHeight()),
        juce::Justification::centredLeft, false);
}

FXLKnob::FXLKnob(const juce::String& lab) : labelText(lab) {
    slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
    addAndMakeVisible(slider);
}

void FXLKnob::resized() {
    slider.setBounds(getLocalBounds());
}

void FXLKnob::paint(juce::Graphics& g) {
    g.setFont(juce::Font(juce::Font::getDefaultMonospacedFontName(), 9.5f, juce::Font::plain));
    g.setColour(FXPal::textDim);
    g.drawText(labelText,
        juce::Rectangle<int>(0, getHeight() - 13, getWidth(), 13),
        juce::Justification::centred, false);
}

FXModeSwitch::FXModeSwitch(juce::RangedAudioParameter& p, std::function<void(int)> onChange)
    : att(p, [this](float v) {
          value = juce::roundToInt(v);
          repaint();
          if (changed) changed(value);
      }),
      changed(std::move(onChange))
{
    setTooltip("NATIVE: the AlphaBeta drive, filters and chorus.  CLASSIC: the drive, filters and chorus "
               "of the synth's CLASSIC engine.");
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
    att.sendInitialUpdate();
}

void FXModeSwitch::paint(juce::Graphics& g) {
    auto r = getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(juce::Colour(0xFF0B0E14));
    g.fillRoundedRectangle(r, 5.0f);
    const char* labels[2] = { "NATIVE", "CLASSIC" };
    for (int i = 0; i < 2; ++i) {
        auto seg = r.withWidth(r.getWidth() * 0.5f).translated(r.getWidth() * 0.5f * (float)i, 0.0f).reduced(2.0f);
        const bool on = value == i;
        if (on) {
            juce::ColourGradient body(FXPal::blue, seg.getX(), seg.getY(), FXPal::blueDark, seg.getX(), seg.getBottom(), false);
            g.setGradientFill(body);
            g.fillRoundedRectangle(seg, 4.0f);
        }
        g.setFont(juce::Font(juce::Font::getDefaultMonospacedFontName(), 10.0f, juce::Font::bold));
        g.setColour(on ? juce::Colours::white : FXPal::textBright.withAlpha(0.7f));
        g.drawText(labels[i], seg, juce::Justification::centred, false);
    }
    g.setColour(FXPal::blueDark.withAlpha(0.9f));
    g.drawRoundedRectangle(r, 5.0f, 1.2f);
}

void FXModeSwitch::mouseDown(const juce::MouseEvent& e) {
    const int v = e.x < getWidth() / 2 ? 0 : 1;
    if (v != value) att.setValueAsCompleteGesture((float)v);
}

AlphaBetaFXAudioProcessorEditor::AlphaBetaFXAudioProcessorEditor(
    AlphaBetaFXAudioProcessor& p)
    : AudioProcessorEditor(&p), proc(p)
{
    setLookAndFeel(&laf);

    addAndMakeVisible(knobDrive);
    addAndMakeVisible(fCutoff);
    addAndMakeVisible(fRes);
    addAndMakeVisible(hWet);
    addAndMakeVisible(hTime);
    addAndMakeVisible(hRate);
    addChildComponent(hTimeO);
    addChildComponent(hRateO);
    addAndMakeVisible(envAtk);
    addAndMakeVisible(envDcy);
    addAndMakeVisible(envSus);
    addAndMakeVisible(envRel);
    addAndMakeVisible(envAmt);
    addAndMakeVisible(envRtg);

    fType.addItem("LP12", 1);
    fType.addItem("LP24", 2);
    fType.addItem("LP24+", 3);
    fType.addItem("BP", 4);
    fType.addItem("HP", 5);
    addAndMakeVisible(fType);

    resType.addItem("Quadratic", 1);
    resType.addItem("Cubic", 2);
    addAndMakeVisible(resType);

    envToggle.setButtonText("ENV");
    addAndMakeVisible(envToggle);

    midiToggle.setName("midi");
    midiToggle.setButtonText("MIDI");

    auto& apvts = proc.apvts;
    att_drv = std::make_unique<SA>(apvts, FXPID::DRV, knobDrive.slider);
    att_fcut = std::make_unique<SA>(apvts, FXPID::FCUT, fCutoff.slider);
    att_fres = std::make_unique<SA>(apvts, FXPID::FRES, fRes.slider);
    att_hwet = std::make_unique<SA>(apvts, FXPID::HWET, hWet.slider);
    att_htim = std::make_unique<SA>(apvts, FXPID::HTIM, hTime.slider);
    att_hrat = std::make_unique<SA>(apvts, FXPID::HRAT, hRate.slider);
    att_eatk = std::make_unique<SA>(apvts, FXPID::EATK, envAtk.slider);
    att_edcy = std::make_unique<SA>(apvts, FXPID::EDCY, envDcy.slider);
    att_esus = std::make_unique<SA>(apvts, FXPID::ESUS, envSus.slider);
    att_erel = std::make_unique<SA>(apvts, FXPID::EREL, envRel.slider);
    att_eamt = std::make_unique<SA>(apvts, FXPID::EAMT, envAmt.slider);
    att_ertg = std::make_unique<SA>(apvts, FXPID::ERTG, envRtg.slider);
    att_ftyp = std::make_unique<CA>(apvts, FXPID::FTYP, fType);
    att_rtyp = std::make_unique<CA>(apvts, FXPID::RTYP, resType);
    att_eon = std::make_unique<BA>(apvts, FXPID::EON, envToggle);
    att_emid = std::make_unique<BA>(apvts, FXPID::EMID, midiToggle);
    att_ohtim = std::make_unique<SA>(apvts, FXPID::OHTIM, hTimeO.slider);
    att_ohrat = std::make_unique<SA>(apvts, FXPID::OHRAT, hRateO.slider);

    if (auto* mp = apvts.getParameter(FXPID::MODE)) {
        modeSwitch = std::make_unique<FXModeSwitch>(*mp, [this](int m) { showMode(m); });
        addAndMakeVisible(*modeSwitch);
    }

    int totalW = 0;
    for (int c : CW) totalW += c;
    setSize(totalW, TITLE_H + LABEL_H + NROWS * 95);
}

void AlphaBetaFXAudioProcessorEditor::showMode(int mode) {
    originalMode = mode == 1;
    hTime.setVisible(!originalMode);
    hRate.setVisible(!originalMode);
    hTimeO.setVisible(originalMode);
    hRateO.setVisible(originalMode);
    resType.setEnabled(!originalMode);
    resType.setAlpha(originalMode ? 0.35f : 1.0f);
    resType.setTooltip(originalMode ? "Native mode only: the classic filter has its own resonance law" : "");
    fType.setTooltip(originalMode ? "Classic mode: Chamberlin SVF; LP24+ is an alternative 24 dB low-pass" : "");
    repaint();
}

AlphaBetaFXAudioProcessorEditor::~AlphaBetaFXAudioProcessorEditor() {
    setLookAndFeel(nullptr);
}

juce::Rectangle<int>
AlphaBetaFXAudioProcessorEditor::cell(int col, int row) const {
    int x = 0;
    for (int c = 0; c < col; ++c) x += CW[c];
    const int top = TITLE_H + LABEL_H;
    int rowH = (getHeight() - top) / NROWS;
    return { x, top + row * rowH, CW[col], rowH };
}

void AlphaBetaFXAudioProcessorEditor::placeCB(juce::ComboBox& cb, int col, int row) {
    auto r = cell(col, row);
    cb.setBounds(r.withSizeKeepingCentre(r.getWidth() - 8, 22));
}

void AlphaBetaFXAudioProcessorEditor::resized()
{

    knobDrive.setBounds(cell(0, 0));
    fCutoff.setBounds(cell(2, 0));
    fRes.setBounds(cell(3, 0));
    hWet.setBounds(cell(5, 0));
    hTime.setBounds(cell(6, 0));
    hRate.setBounds(cell(7, 0));
    hTimeO.setBounds(cell(6, 0));
    hRateO.setBounds(cell(7, 0));
    envAtk.setBounds(cell(9, 0));
    envDcy.setBounds(cell(10, 0));
    envSus.setBounds(cell(11, 0));
    envRel.setBounds(cell(12, 0));
    envAmt.setBounds(cell(13, 0));
    envRtg.setBounds(cell(14, 0));

    placeCB(fType, 2, 1);
    placeCB(resType, 3, 1);

    const int pillW = 90, pillH = 26, pillGap = 12;
    auto envSectionLeft = cell(9, 1);
    auto envSectionRight = cell(14, 1);
    int  envSectionX = envSectionLeft.getX();
    int  envSectionW = envSectionRight.getRight() - envSectionX;
    int  rowMidY = envSectionLeft.getCentreY();
    int  totalPillsW = pillW * 2 + pillGap;
    int  pillStartX = envSectionX + (envSectionW - totalPillsW) / 2;

    envToggle.setBounds(pillStartX, rowMidY - pillH / 2, pillW, pillH);
    midiToggle.setBounds(pillStartX + pillW + pillGap, rowMidY - pillH / 2, pillW, pillH);

    if (modeSwitch != nullptr) modeSwitch->setBounds(140, (TITLE_H - 22) / 2, 156, 22);
}

void AlphaBetaFXAudioProcessorEditor::paint(juce::Graphics& g)
{
    const int W = getWidth();
    const int H = getHeight();

    g.setColour(FXPal::bg);
    g.fillRect(0, TITLE_H, W, H - TITLE_H);

    int x1 = CW[0];
    int x4 = CW[0] + CW[1] + CW[2] + CW[3];
    int x8 = x4 + CW[4] + CW[5] + CW[6] + CW[7];

    g.setColour(FXPal::sepBg);
    g.fillRect(x1, TITLE_H, CW[1], H - TITLE_H);
    g.fillRect(x4, TITLE_H, CW[4], H - TITLE_H);
    g.fillRect(x8, TITLE_H, CW[8], H - TITLE_H);

    g.setColour(FXPal::blueDark.withAlpha(0.25f));
    g.fillRect(x1, TITLE_H, 1, H - TITLE_H);
    g.fillRect(x1 + CW[1] - 1, TITLE_H, 1, H - TITLE_H);
    g.fillRect(x4, TITLE_H, 1, H - TITLE_H);
    g.fillRect(x4 + CW[4] - 1, TITLE_H, 1, H - TITLE_H);
    g.fillRect(x8, TITLE_H, 1, H - TITLE_H);
    g.fillRect(x8 + CW[8] - 1, TITLE_H, 1, H - TITLE_H);

    int envSectionX = x8 + CW[8];
    int envSectionW = W - envSectionX;

    g.setColour(FXPal::envOn.withAlpha(0.045f));
    g.fillRect(envSectionX, TITLE_H, envSectionW, H - TITLE_H);

    g.setFont(juce::Font(juce::Font::getDefaultMonospacedFontName(), 9.5f, juce::Font::bold));
    g.setColour(FXPal::textDim);

    g.drawText("DRIVE",
        juce::Rectangle<int>(0, TITLE_H + 3, CW[0], 12),
        juce::Justification::centred, false);

    g.drawText(originalMode ? "FILTER  (CLASSIC)" : "FILTER",
        juce::Rectangle<int>(x1 + CW[1], TITLE_H + 3, CW[2] + CW[3], 12),
        juce::Justification::centred, false);

    g.drawText(originalMode ? "CHORUS  (CLASSIC)" : "CHORUS",
        juce::Rectangle<int>(x4 + CW[4], TITLE_H + 3, CW[5] + CW[6] + CW[7], 12),
        juce::Justification::centred, false);

    g.setColour(FXPal::envOn.darker(0.9f));
    g.drawText("FILTER ENVELOPE",
        juce::Rectangle<int>(envSectionX, TITLE_H + 3, envSectionW, 12),
        juce::Justification::centred, false);

    g.setColour(FXPal::titleBg);
    g.fillRect(0, 0, W, TITLE_H);

    juce::ColourGradient titleLine(
        FXPal::blue.withAlpha(0.9f), 0.f, (float)TITLE_H,
        FXPal::blueBright.withAlpha(0.5f), (float)W, (float)TITLE_H, false);
    g.setGradientFill(titleLine);
    g.fillRect(0, TITLE_H - 2, W, 2);

    g.setFont(juce::Font(juce::Font::getDefaultMonospacedFontName(), 15.0f, juce::Font::bold));
    g.setColour(FXPal::blue);
    g.drawText("ALPHA", juce::Rectangle<int>(10, 0, 72, TITLE_H), juce::Justification::centredLeft);
    g.setColour(FXPal::blueBright);
    g.drawText("BETA", juce::Rectangle<int>(57, 0, 55, TITLE_H), juce::Justification::centredLeft);
    g.setColour(FXPal::blue.withAlpha(0.7f));
    g.drawText("FX", juce::Rectangle<int>(101, 0, 32, TITLE_H), juce::Justification::centredLeft);

    g.setFont(juce::Font(juce::Font::getDefaultMonospacedFontName(), 8.5f, juce::Font::plain));
    g.setColour(FXPal::textBright.withAlpha(0.6f));
    g.drawText(originalMode ? "Stereo Drive + Filter + Chorus  |  Filter Envelope  |  classic engine"
                            : "Stereo Drive + Filter + Chorus  |  Filter Envelope",
        juce::Rectangle<int>(310, 0, W - 320, TITLE_H), juce::Justification::centredLeft);
}
