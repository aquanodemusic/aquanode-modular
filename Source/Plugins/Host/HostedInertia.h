#pragma once

#include <JuceHeader.h>
#include "../../Modules/Core/Inertia.h"

// (7.6.1) The Inertia module and the knobs on a hosted plugin's own panel.
//
// The panel keeps the player's value; for the length of each block the plugin reads the knob where a
// heavy one would have got to, and the player's value goes back right after (unless the hand has moved
// it on meanwhile). It works for the plugins that keep their knobs in JUCE's parameter tree, which is
// nearly all of the bundled ones; each says so in its Plugin<Name>.cpp (AQP_HEAVY_KNOBS).
namespace aquanode::plugins
{
    using KnobTreeFn = juce::AudioProcessorValueTreeState* (*) (juce::AudioProcessor&);
    bool registerKnobTree (const juce::String& id, KnobTreeFn);
    KnobTreeFn knobTreeFor (const juce::String& id);

    template <typename Processor>
    auto treeOf (Processor& p, int) -> decltype (static_cast<juce::AudioProcessorValueTreeState*> (&p.apvts)) { return &p.apvts; }
    template <typename Processor>
    auto treeOf (Processor& p, long) -> decltype (static_cast<juce::AudioProcessorValueTreeState*> (&p.parameters)) { return &p.parameters; }
    template <typename Processor>
    juce::AudioProcessorValueTreeState* treeOf (Processor&, ...) { return nullptr; }

    class HeavyKnobs : private juce::Timer
    {
    public:
        ~HeavyKnobs() override { stopTimer(); }

        // message thread, when the plugin is made
        void attach (const juce::String& id, juce::AudioProcessor& plugin)
        {
            const auto fn = knobTreeFor (id);
            tree = fn != nullptr ? fn (plugin) : nullptr;
            owner = &plugin;
            if (tree == nullptr) return;
            for (auto* p : plugin.getParameters())
                if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p); r != nullptr && ! r->isDiscrete() && ! r->isBoolean())
                    if (auto* raw = tree->getRawParameterValue (r->paramID))
                        knobs.push_back ({ r, raw });
            if (! knobs.empty() && juce::MessageManager::getInstanceWithoutCreating() != nullptr)
                startTimer (300);
        }

        // Message thread: the tree the plugin saves its sound from copies its knobs now and then, and may have
        // caught one in the middle of a block. The player's own value goes back in.
        void settle()
        {
            if (tree == nullptr || ! caught.exchange (false)) return;
            const juce::ScopedLock sl (owner->getCallbackLock());
            for (auto& k : knobs)
            {
                const float mine = k.knob->convertFrom0to1 (k.knob->getValue());
                auto kept = tree->getParameterAsValue (k.knob->paramID);
                if (std::abs ((float) kept.getValue() - mine) > 1.0e-6f * juce::jmax (1.0f, std::abs (mine))) kept.setValue (mine);
            }
        }

        bool isCaught() const { return caught.load(); }

        void prepare (double rate) { glider.prepare (rate); primed = false; }
        // audio thread: what the Inertia module wants, once a host block; nullptr: none
        void set (const inertia::Settings* s) { wanted = s != nullptr && s->on; if (wanted) settings = *s; }

        void before (int samples, double rate)
        {
            in = wanted && ! knobs.empty();
            if (! in) { if (primed) { glider.clear(); primed = false; } return; }
            int turned = 0;
            for (auto& k : knobs)
            {
                k.now = k.raw->load (std::memory_order_relaxed);
                if (! primed) k.seen = k.at = k.now;
                else if (k.now != k.seen) ++turned;
            }
            primed = true;
            if (turned > 0)
                for (size_t i = 0; i < knobs.size(); ++i)
                {
                    auto& k = knobs[i];
                    if (k.now == k.seen) continue;
                    k.seen = k.now;
                    if (turned > inertia::kManyAtOnce) glider.drop (this, (int) i);
                    if (turned > inertia::kManyAtOnce || ! glider.moved (this, (int) i, k.knob->convertTo0to1 (k.at), k.knob->convertTo0to1 (k.now), (float) (samples / rate)))
                        k.at = k.now;
                }
            glider.advance (samples, settings, [this] (void*, int i, float place, bool arrived)
            {
                auto& k = knobs[(size_t) i];
                k.at = arrived ? k.seen : k.knob->convertFrom0to1 (juce::jlimit (0.0f, 1.0f, place));
            });
            for (auto& k : knobs)
                if (k.at != k.now)
                {
                    k.raw->store (k.at, std::memory_order_relaxed);
                    caught.store (true, std::memory_order_relaxed);
                }
        }

        void after()
        {
            if (! in) return;
            for (auto& k : knobs)
                if (k.at != k.now)
                {
                    float mine = k.at;
                    k.raw->compare_exchange_strong (mine, k.now, std::memory_order_relaxed);
                }
        }

    private:
        void timerCallback() override { settle(); }

        juce::AudioProcessorValueTreeState* tree { nullptr };
        juce::AudioProcessor* owner { nullptr };
        std::atomic<bool> caught { false };
        struct Knob { juce::RangedAudioParameter* knob; std::atomic<float>* raw; float seen { 0.0f }, at { 0.0f }, now { 0.0f }; };
        std::vector<Knob> knobs;
        inertia::SmallGlider glider;
        inertia::Settings settings;
        bool wanted { false }, primed { false }, in { false };
    };
}

// in a Plugin<Name>.cpp, after AQP_DEFINE_PLUGIN
#define AQP_HEAVY_KNOBS(idString, ProcessorClass) \
    static const bool aqpHeavyKnobsRegistered = aquanode::plugins::registerKnobTree (idString, [] (juce::AudioProcessor& p) -> juce::AudioProcessorValueTreeState* \
    { \
        auto* q = dynamic_cast<ProcessorClass*> (&p); \
        return q != nullptr ? aquanode::plugins::treeOf (*q, 0) : nullptr; \
    });
