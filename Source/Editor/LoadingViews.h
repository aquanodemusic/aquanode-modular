#pragma once
//==============================================================================
// LoadingViews (7.6.3) - hours of sound take their time to read and to pack
//
// LoadingPill   at the foot of the patch area while a card's sound is read in
//               the background: its name and how far it is. Nothing waits for it.
// BusyView      over the patch area while a whole patch is opened or saved,
//               with Cancel where that can be called off.
//==============================================================================
#include <JuceHeader.h>
#include "../Modules/Shared/LongAudio.h"

class LoadingPill final : public juce::Component, private juce::Timer
{
public:
    LoadingPill() { setInterceptsMouseClicks (false, false); setVisible (false); }
    // called now and then; shows and hides itself
    void look()
    {
        now = aquanode::longaudio::loading();
        const bool any = now.count > 0;
        if (any && ! isTimerRunning()) { since = juce::Time::getMillisecondCounter(); startTimerHz (12); }
        if (! any && isTimerRunning()) { stopTimer(); setVisible (false); }
    }
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (juce::Colour (0xee14181c));
        g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        {
            juce::Graphics::ScopedSaveState keep (g);
            juce::Path p;
            p.addRoundedRectangle (r, r.getHeight() * 0.5f);
            g.reduceClipRegion (p);
            g.setColour (juce::Colour (0xff1fd5c9).withAlpha (0.35f));
            g.fillRect (r.withWidth (r.getWidth() * (float) now.done));
        }
        g.setColour (juce::Colours::white.withAlpha (0.25f));
        g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.0f);
        g.setColour (juce::Colours::white);
        g.setFont (juce::Font (juce::FontOptions (13.0f)));
        g.drawFittedText ("Loading " + now.name + (now.count > 1 ? " and " + juce::String (now.count - 1) + " more" : juce::String())
                              + "   " + juce::String (juce::roundToInt (now.done * 100.0)) + " %",
                          getLocalBounds().reduced (14, 2), juce::Justification::centred, 1, 0.8f);
    }
private:
    void timerCallback() override
    {
        look();
        if (now.count == 0) return;
        // (a short one is there before anybody reads this)
        setVisible (juce::Time::getMillisecondCounter() - since > 350);
        repaint();
    }
    aquanode::longaudio::Loading now;
    juce::uint32 since { 0 };
};

class BusyView final : public juce::Component, private juce::Timer
{
public:
    // progress: 0..1; cancel: nullptr where it cannot be called off
    BusyView (const juce::String& what, std::function<double()> howFar, std::function<void()> callOff)
        : title (what), progress (std::move (howFar)), cancel (std::move (callOff))
    {
        if (cancel != nullptr)
        {
            addAndMakeVisible (button);
            button.onClick = [this] { auto c = cancel; if (c) c(); };       // (this view may be gone after it)
        }
        setWantsKeyboardFocus (false);
        startTimerHz (10);
    }
    void paint (juce::Graphics& g) override
    {
        if (juce::Time::getMillisecondCounter() - since < 250) return;      // (over in a moment: nothing flashes up)
        g.fillAll (juce::Colours::black.withAlpha (0.55f));
        const auto box = panel().toFloat();
        g.setColour (juce::Colour (0xff1b2126));
        g.fillRoundedRectangle (box, 10.0f);
        g.setColour (juce::Colours::white.withAlpha (0.18f));
        g.drawRoundedRectangle (box, 10.0f, 1.0f);
        g.setColour (juce::Colours::white);
        g.setFont (juce::Font (juce::FontOptions (15.0f)));
        g.drawFittedText (title, panel().withHeight (50).reduced (16, 4), juce::Justification::centred, 2, 0.8f);
        const auto bar = panel().withTrimmedTop (56).withHeight (10).reduced (20, 0).toFloat();
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.fillRoundedRectangle (bar, 5.0f);
        g.setColour (juce::Colour (0xff1fd5c9));
        g.fillRoundedRectangle (bar.withWidth (juce::jmax (10.0f, bar.getWidth() * (float) juce::jlimit (0.0, 1.0, shown))), 5.0f);
    }
    void resized() override { button.setBounds (panel().removeFromBottom (44).withSizeKeepingCentre (110, 28)); }
    void mouseDown (const juce::MouseEvent&) override {}                    // (the patch under it waits)
private:
    juce::Rectangle<int> panel() const { return getLocalBounds().withSizeKeepingCentre (juce::jmin (getWidth() - 20, 340), cancel != nullptr ? 124 : 86); }
    void timerCallback() override
    {
        shown = progress != nullptr ? progress() : 0.0;
        button.setAlpha (juce::Time::getMillisecondCounter() - since < 250 ? 0.0f : 1.0f);
        repaint();
    }
    juce::String title;
    std::function<double()> progress;
    std::function<void()> cancel;
    juce::TextButton button { "Cancel" };
    double shown { 0.0 };
    const juce::uint32 since { juce::Time::getMillisecondCounter() };
};
