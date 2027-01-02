#pragma once
//==============================================================================
// HistoryWatch (7.6.3) - when an edit has ended, and on which card it was
//
// Until now the patch was compared with the last undo step four times a second,
// for as long as the app was open. Now an edit says so itself: the mouse (or a
// finger) goes up, the wheel rests, a key was pressed, a text field is left, a
// sound has finished loading. A moment later - a menu's choice comes after the
// click that made it - the patch is looked at once (ProcessorHistory.cpp).
// Nothing happens in between.
//==============================================================================
#include "../Engine/PluginProcessor.h"
#include "../Modules/Shared/LongAudio.h"
#include "ModuleCard.h"

class HistoryWatch final : private juce::MouseListener,
                           private juce::KeyListener,
                           private juce::FocusChangeListener,
                           private juce::ChangeListener,
                           private juce::Timer
{
public:
    // looked: after every look, whether there is a new step
    HistoryWatch (AquanodeModularAudioProcessor& patch, juce::Component& editorToWatch, std::function<void (bool)> looked)
        : processor (patch), editor (editorToWatch), whenLooked (std::move (looked))
    {
        juce::Desktop::getInstance().addGlobalMouseListener (this);
        juce::Desktop::getInstance().addFocusChangeListener (this);
        editor.addKeyListener (this);
        aquanode::longaudio::loaded().addChangeListener (this);
        processor.addChangeListener (this);
        soon (50);
    }
    ~HistoryWatch() override
    {
        stopTimer();
        processor.removeChangeListener (this);
        aquanode::longaudio::loaded().removeChangeListener (this);
        editor.removeKeyListener (this);
        juce::Desktop::getInstance().removeFocusChangeListener (this);
        juce::Desktop::getInstance().removeGlobalMouseListener (this);
    }

    // something else may have edited the patch: looked at in that many milliseconds
    void soon (int milliseconds) { startTimer (juce::jmax (1, milliseconds)); due = true; }
    int cardTouched() const { return lastCard; }         // (-1: none yet)

private:
    // the card a component belongs to: on it, or its plugin's own window; -1: none
    int cardOf (juce::Component* c) const
    {
        const bool inside = c != nullptr && (c == &editor || editor.isParentOf (c));
        int plugins = -1;
        for (auto* p = c; p != nullptr && p != &editor; p = p->getParentComponent())
        {
            if (inside)
                if (auto* card = dynamic_cast<ModuleComponent*> (p); card != nullptr && &card->getProcessor() == &processor) return card->getInstanceId();
            if (auto* window = dynamic_cast<juce::AudioProcessorEditor*> (p))
                for (const int id : processor.getModuleIds())
                    if (auto* inst = processor.getInstance (id); inst != nullptr && inst->dsp->hostedPlugin() == &window->processor) plugins = id;
        }
        return plugins;
    }
    void touch (const juce::MouseEvent& e)
    {
        const int card = cardOf (e.originalComponent);
        if (card >= 0) { processor.historyTouch (card); lastCard = card; }
        // a menu or a dialog: what it does is done to the card that opened it
        else if (e.originalComponent != nullptr && ! editor.isParentOf (e.originalComponent)) processor.historyTouchLast();
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        // (what came in since the last look is a step of its own, not a part of what begins now)
        if (due || juce::Time::getMillisecondCounter() - lastLook > 300) look (true);
        touch (e);
    }
    void mouseUp (const juce::MouseEvent& e) override { touch (e); soon (120); }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails&) override { touch (e); soon (600); }
    void mouseMagnify (const juce::MouseEvent& e, float) override { touch (e); soon (600); }
    using juce::KeyListener::keyPressed;
    bool keyPressed (const juce::KeyPress&, juce::Component*) override { soon (600); return false; }
    void globalFocusChanged (juce::Component*) override { soon (250); }
    void changeListenerCallback (juce::ChangeBroadcaster* who) override
    {
        if (who != &processor) processor.historyTouchLast();
        soon (40);
    }
    void timerCallback() override
    {
        if (juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown() || ! processor.historySettled()) { startTimer (100); return; }
        stopTimer();
        look (false);
    }
    void look (bool mouseDown)
    {
        due = false;
        stopTimer();
        lastLook = juce::Time::getMillisecondCounter();
        const bool step = processor.commitHistory (mouseDown);
        if (whenLooked) whenLooked (step);
    }

    AquanodeModularAudioProcessor& processor;
    juce::Component& editor;
    std::function<void (bool)> whenLooked;
    bool due { false };
    int lastCard { -1 };
    juce::uint32 lastLook { 0 };
};
