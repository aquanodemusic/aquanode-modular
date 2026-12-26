#pragma once

//==============================================================================
// (7.6.0) A long press as the right-click, for the merged plugins'
// windows on a touch screen.
//
// The plugins were written for a mouse: much of what they can do is behind a
// right-click, which a finger does not have. Two helpers, for the two kinds
// of places:
//
//   TouchHold      a component's own mouseDown / mouseDrag / mouseUp ask it
//                  first. Where a right-click would do something, a touch
//                  waits: lifted, it is the tap it always was; moved, the
//                  drag it always was; held still for holdMs, the
//                  right-click - and the rest of that touch is nothing more.
//                  So a long press on a surface that is drawn on (Vita's
//                  bars and waves, the rolls) leaves no mark of its own.
//
//   TouchHoldMenu  for stock controls (juce::Slider, juce::Button ...) whose
//                  right-click a parent listens for. The control gets the
//                  touch at once, as before; when it turns out to be a long
//                  press the control is put back as it was and the listener
//                  hears a right-click.
//
// Touch only: a mouse has its right button, and resting on a knob before a
// slow fine-tune must not open a menu. Mouse events pass untouched.
//
// A menu a long press opens has to be beside the finger: JUCE takes a finger
// lifted over a menu as choosing what is under it. See menuHere().
//==============================================================================
#include <JuceHeader.h>
#include <functional>
#include <optional>

namespace aqp
{
    namespace touch
    {
        static constexpr int holdMs = 450;   // as FSVR's

        // how far a held touch may wander and stay a long press: about 8 dp, whatever the card's scale
        inline float slop (const juce::Component& c)
        {
            return 8.0f / juce::jmax (0.1f, juce::Component::getApproximateScaleFactorForComponent (&c));
        }

        // the press `e` again, with these buttons
        inline juce::MouseEvent with (const juce::MouseEvent& e, juce::ModifierKeys mods)
        {
            return { e.source, e.position, mods, e.pressure, e.orientation, e.rotation, e.tiltX, e.tiltY,
                     e.eventComponent, e.originalComponent, e.eventTime, e.mouseDownPosition, e.mouseDownTime, 1, false };
        }

        inline juce::MouseEvent asRightClick (const juce::MouseEvent& e)
        {
            return with (e, juce::ModifierKeys (juce::ModifierKeys::rightButtonModifier));
        }

        // where the finger is while a long press is handled, on the screen and with room around it (message
        // thread); empty at any other time
        inline juce::Rectangle<int>& finger()
        {
            static juce::Rectangle<int> area;
            return area;
        }

        struct ScopedFinger
        {
            explicit ScopedFinger (const juce::MouseEvent& e)
            {
                const auto p = e.eventComponent->localPointToGlobal (e.position).roundToInt();
                finger() = juce::Rectangle<int> (p.x - 28, p.y - 24, 56, 48);
            }
            ~ScopedFinger() { finger() = {}; }
        };

        // a menu at the pointer: at the mouse, or beside the finger whose long press opens it
        inline juce::PopupMenu::Options menuHere (const juce::PopupMenu::Options& options)
        {
            return finger().isEmpty() ? options.withMousePosition() : options.withTargetScreenArea (finger());
        }

        // the same for a menu that is given its place on the screen
        inline juce::Rectangle<int> menuArea (juce::Rectangle<int> area) { return finger().isEmpty() ? area : finger(); }

        // a touch that was neither held nor moved (asked as it lifts)
        inline bool isTap (const juce::MouseEvent& e)
        {
            return e.getLengthOfMousePress() < holdMs
                && e.position.getDistanceFrom (e.mouseDownPosition) < slop (*e.eventComponent);
        }
    }

    //==============================================================================
    // In the component:
    //
    //     void mouseDown (const MouseEvent& e) { if (hold.down (e)) return;  ... }
    //     void mouseDrag (const MouseEvent& e) { if (hold.drag (e)) return;  ... }
    //     void mouseUp   (const MouseEvent& e) { if (hold.up (e))   return;  ... }
    //
    // It calls the component's own handlers again when it is clear what the touch
    // is. In a class and its base alike: only the first to ask decides.
    class TouchHold : private juce::Timer
    {
    public:
        enum class Drag
        {
            fromPress,   // a drag starts where the finger came down (drawing, moving things)
            fromHere     // ...where it is when it counts as one (knobs: the value does not jump)
        };

        // hoverFirst: the right-click is about what the pointer hovers over, so it is told first (mouseMove)
        explicit TouchHold (juce::Component& c, Drag d = Drag::fromPress, bool hoverFirst = false)
            : owner (c), dragMode (d), hover (hoverFirst) {}

        // where a right-click does something; empty: everywhere
        std::function<bool (const juce::MouseEvent&)> applies;

        bool down (const juce::MouseEvent& e)
        {
            if (passing || ! e.source.isTouch())
                return false;
            if (state != State::idle && e.source.getIndex() != pointer)
                return false;   // a second finger
            stopTimer();
            state = State::idle;
            if (e.mods.isPopupMenu() || (applies != nullptr && ! applies (e)))
                return false;
            press.emplace (e);
            pointer = e.source.getIndex();
            state = State::waiting;
            startTimer (touch::holdMs);
            return true;
        }

        bool drag (const juce::MouseEvent& e)
        {
            if (! mine (e))
                return false;
            if (state == State::held)
                return true;
            if (state == State::waiting)
            {
                if (e.position.getDistanceFrom (press->position) < touch::slop (owner))
                    return true;
                return ! begin (dragMode == Drag::fromHere ? press->withNewPosition (e.position) : *press);
            }
            return false;
        }

        bool up (const juce::MouseEvent& e)
        {
            if (! mine (e))
                return false;
            const bool swallowed = state == State::held;
            if (state == State::waiting && ! begin (*press))   // a tap
                return true;
            state = State::idle;
            return swallowed;
        }

    private:
        enum class State { idle, waiting, passed, held };

        bool mine (const juce::MouseEvent& e) const
        {
            return ! passing && state != State::idle && e.source.isTouch() && e.source.getIndex() == pointer;
        }

        // the press, late, to the component; false: it is gone (and this with it)
        bool begin (const juce::MouseEvent& e)
        {
            stopTimer();
            state = State::passed;
            const auto copy = e;
            const juce::Component::SafePointer<juce::Component> safe (&owner);
            passing = true;
            owner.mouseDown (copy);
            if (safe == nullptr)
                return false;
            passing = false;
            return true;
        }

        void timerCallback() override
        {
            stopTimer();
            if (state != State::waiting || ! owner.isShowing() || owner.isCurrentlyBlockedByAnotherModalComponent())
                return;
            state = State::held;
            const auto e = *press;
            const touch::ScopedFinger here (e);
            const juce::Component::SafePointer<juce::Component> safe (&owner);
            passing = true;
            if (hover)
                owner.mouseMove (touch::with (e, {}));
            if (safe != nullptr)
                owner.mouseDown (touch::asRightClick (e));
            if (safe != nullptr)
                owner.mouseUp (touch::asRightClick (e));
            if (safe != nullptr)
                passing = false;
        }

        juce::Component& owner;
        const Drag dragMode;
        const bool hover;
        State state { State::idle };
        bool passing { false };
        int pointer { -1 };
        std::optional<juce::MouseEvent> press;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TouchHold)
    };

    //==============================================================================
    // In the listener (added to the controls with addMouseListener):
    //
    //     void mouseDown (const MouseEvent& e) { hold.down (e);  if (e.mods.isPopupMenu()) ... }
    //     void mouseDrag (const MouseEvent& e) { hold.drag (e); }
    //     void mouseUp   (const MouseEvent&)   { hold.up(); }
    class TouchHoldMenu : private juce::Timer
    {
    public:
        explicit TouchHoldMenu (juce::MouseListener& l) : listener (l) {}

        void down (const juce::MouseEvent& e)
        {
            up();
            if (! e.source.isTouch() || e.mods.isPopupMenu())
                return;
            if (auto* slider = dynamic_cast<juce::Slider*> (e.eventComponent))
            {
                if (! slider->isRotary())
                    return;   // a fader has jumped to the finger already: its long press stays a long press
                value = slider->getValue();
            }
            press.emplace (e);
            control = e.eventComponent;
            startTimer (touch::holdMs);
        }

        void drag (const juce::MouseEvent& e)
        {
            if (press.has_value() && control != nullptr
                && e.position.getDistanceFrom (press->position) >= touch::slop (*control))
                up();
        }

        void up() { stopTimer(); press.reset(); }

    private:
        void timerCallback() override
        {
            stopTimer();
            if (! press.has_value() || control == nullptr || ! control->isShowing()
                || control->isCurrentlyBlockedByAnotherModalComponent())
                return;
            const auto e = *press;
            press.reset();
            if (auto* slider = dynamic_cast<juce::Slider*> (control.getComponent()))
                slider->setValue (value, juce::sendNotificationSync);   // what the finger's trembling did to it
            else if (auto* button = dynamic_cast<juce::Button*> (control.getComponent()))
                button->setState (juce::Button::buttonNormal);           // lifting the finger is no click
            const touch::ScopedFinger here (e);
            listener.mouseDown (touch::asRightClick (e));
        }

        juce::MouseListener& listener;
        juce::Component::SafePointer<juce::Component> control;
        std::optional<juce::MouseEvent> press;
        double value { 0.0 };

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TouchHoldMenu)
    };
}
