//==============================================================================
// Inertia (7.6.1) - weight for every knob in the patch. While it is there, the
// sound follows a turned knob the way something heavy would: the movement is
// taken down and played back slower, its corners rounded, a quick turn staying
// quicker than a slow one (Modules/Core/Inertia.h). The knob on the screen, the
// saved patch and the DAW keep the player's own value.
//
// It has no cables: one of it works on all the other modules, and on the knobs
// of the plugin panels in the patch. Modulated Knobs: what comes in through a
// knob's cables (LFOs, envelopes, MIDI Learn, Curve CV) lags as well.
//==============================================================================
#include "../../Core/ModuleCore.h"
#include "../../Shared/LookPalette.h"

using namespace aquanode;

class InertiaModule final : public SynthModule
{
public:
    enum P { pOn, pTime, pSmooth, pModulated };

    static ModuleDescriptor descriptor()
    {
        ModuleDescriptor d;
        d.typeId = "util.inertia";
        d.displayName = "Inertia";
        d.description = "Gives every knob in the patch weight: the sound glides after your hand, and a fast turn stays faster than a "
                        "slow one. Modulated Knobs: cables lag too. No cables needed.";
        d.section = ModuleSection::Utility;
        d.searchKeywords = "inertia slew lag glide smooth knob weight heavy slow time stretch global tweak morph automation";
        d.sidebarOrder = 24;
        d.params = {
            makeCombo  ("on", "Inertia", { "Off", "On" }, 1, 0, 1).noMod(),
            makeRotary ("time", "Time Slew", 0.0f, 20.0f, 1.0f, 0, "s", false, 0.01f).noMod(),
            makeRotary ("smooth", "Smooth", 0.0f, 100.0f, 50.0f, 0, "%", false, 1.0f).noMod(),
            makeCombo  ("modulated", "Modulated Knobs", { "Off", "On" }, 0, 0, 2).noMod()
        };
        return d;
    }

    VoiceMode voiceMode() const override { return VoiceMode::Global; }

    void blockStart() override
    {
        const float t = param (pTime);
        settings.on = param (pOn) > 0.5f && t > 0.004f;
        settings.time = t;
        settings.smooth = param (pSmooth) * 0.01f;
        settings.modulated = param (pModulated) > 0.5f;
    }

    const inertia::Settings* inertiaSettings() override { return &settings; }
    void inertiaShown (float hand, float knob, int gliding) override
    {
        shown.hand.store (hand, std::memory_order_relaxed);
        shown.knob.store (knob, std::memory_order_relaxed);
        shown.gliding.store (gliding, std::memory_order_relaxed);
    }

    std::unique_ptr<juce::Component> createExtraContentComponent() override;
    int extraContentHeight() const override { return 92; }
    int preferredModuleWidth() const override { return 380; }

    inertia::Shown shown;

private:
    inertia::Settings settings;
};

namespace
{
    // the last few seconds of the knob turned last: the hand's way, and the sound's after it
    class InertiaTrace final : public juce::Component, private juce::Timer
    {
    public:
        explicit InertiaTrace (InertiaModule& m) : module (&m)
        {
            hand.fill (0.5f); knob.fill (0.5f);
            setInterceptsMouseClicks (false, false);
            startTimerHz (30);
        }

        void paint (juce::Graphics& g) override
        {
            const auto look = LookPalette::current (juce::Colour (0xff8dd8ff), ThemeColours::Utility);
            const auto r = getLocalBounds().toFloat().reduced (3.0f);
            look.fillBackground (g, r);
            const auto area = r.reduced (8.0f, 9.0f);
            g.setColour (look.grid.withAlpha (0.07f));
            for (int i = 0; i <= 4; ++i) g.fillRect (area.getX(), area.getY() + area.getHeight() * (float) i / 4.0f - 0.5f, area.getWidth(), 1.0f);
            const auto line = [&] (const std::array<float, kSize>& v)
            {
                juce::Path p;
                for (int i = 0; i < kSize; ++i)
                {
                    const float x = area.getX() + area.getWidth() * (float) i / (float) (kSize - 1);
                    const float y = area.getBottom() - area.getHeight() * juce::jlimit (0.0f, 1.0f, v[(size_t) ((at + i) % kSize)]);
                    if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
                }
                return p;
            };
            g.setColour (look.text.withAlpha (0.35f));
            g.strokePath (line (hand), juce::PathStrokeType (1.2f));
            look.strokeGlowing (g, line (knob), 1.8f);
            g.setFont (juce::Font (juce::FontOptions (10.5f)));
            g.setColour (look.text.withAlpha (0.55f));
            const auto* m = mod();
            const int n = m != nullptr ? m->shown.gliding.load (std::memory_order_relaxed) : 0;
            g.drawText (n == 0 ? juce::String ("turn any knob") : n == 1 ? juce::String ("1 knob gliding") : juce::String (n) + " knobs gliding",
                        r.reduced (8.0f, 4.0f), juce::Justification::topRight);
        }

    private:
        static constexpr int kSize = 180;
        InertiaModule* mod() const { return dynamic_cast<InertiaModule*> (module.get()); }

        void timerCallback() override
        {
            auto* m = mod();
            if (m == nullptr) return;
            const float h = m->shown.hand.load (std::memory_order_relaxed), k = m->shown.knob.load (std::memory_order_relaxed);
            const int n = m->shown.gliding.load (std::memory_order_relaxed);
            // still for the length of the picture: nothing to draw
            still = (n == 0 && lastShown == 0) ? juce::jmin (still + 1, kSize + 1) : 0;
            lastShown = n;
            if (still > kSize) return;
            hand[(size_t) at] = h; knob[(size_t) at] = k;
            at = (at + 1) % kSize;
            repaint();
        }

        juce::WeakReference<SynthModule> module;
        std::array<float, kSize> hand {}, knob {};
        int at { 0 }, still { 0 }, lastShown { 0 };
    };
}

std::unique_ptr<juce::Component> InertiaModule::createExtraContentComponent() { return std::make_unique<InertiaTrace> (*this); }

AQUANODE_REGISTER_MODULE (InertiaModule, InertiaModule::descriptor)
