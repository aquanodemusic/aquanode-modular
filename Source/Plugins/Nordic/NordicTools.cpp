#include "NordicTools.h"
#include "NordicLook.h"
#include "../../Engine/PluginProcessor.h"

using namespace aquanode;

//==============================================================================
// What the three have in common
//==============================================================================
void NordicPatchCard::put (const nordic::Sound& s)
{
    bool l = false;
    if (patch == nullptr || ! nordic::apply (*patch, s, &l)) return;
    if (l) lists.store (true);
    moved.fetch_add (1);
}

void NordicPatchCard::go (const nordic::Sound& s, double seconds)
{
    if (patch == nullptr || s.empty()) return;
    length = 0.0;
    if (seconds < 0.05) { put (s); return; }
    from = nordic::capture (*patch, nordic::Keeps::All);
    to = s;
    length = seconds;
    since = juce::Time::getMillisecondCounterHiRes();
}

bool NordicPatchCard::rose (int input)
{
    const auto n = (juce::uint32) counter.rises[input].load (std::memory_order_relaxed);
    const bool r = n != risen[input];
    risen[input] = n;
    return r && heardRises;
}

float NordicPatchCard::knobNow (int i) const { return running ? counter.knob[i].load (std::memory_order_relaxed) : getParameterBase (i); }

void NordicPatchCard::timerCallback()
{
    if (patch == nullptr) return;
    const auto n = (juce::uint32) counter.ran.load (std::memory_order_relaxed);
    running = n != ran;
    ran = n;
    cables = wiredNow.load();
    if (length > 0.0)
    {
        const double t = (juce::Time::getMillisecondCounterHiRes() - since) / (1000.0 * length);
        if (t >= 1.0) { length = 0.0; put (to); }
        else put (nordic::between ({ { &from, (float) (1.0 - t) }, { &to, (float) t } }));
    }
    if (tick++ % 15 == 0)
    {
        // whether a cable plays it: then what it moves is playing, not editing
        played = cables != 0;
        for (const auto& c : patch->getParamCables())
            if (const auto* inst = patch->getInstance (c.toModule); inst != nullptr && inst->dsp.get() == static_cast<SynthModule*> (this)) played = true;
    }
    look();
    heardRises = true;
}

namespace
{
constexpr float kRound = 4.0f;

template <class Module> Module* cardIn (const AquanodeModularAudioProcessor* patch)
{
    if (patch != nullptr)
        for (const int id : patch->getModuleIds())
            if (const auto* inst = patch->getInstance (id))
                if (auto* m = dynamic_cast<Module*> (inst->dsp.get())) return m;
    return nullptr;
}

// a sound's place: dark like a readout, its face in it
void paintPad (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& name, const std::vector<nordic::Bar>& face, bool lit, bool filled, juce::Colour band)
{
    g.setColour (lit ? juce::Colour (0xff0f5a5b) : juce::Colour (0xff34434a).withAlpha (filled ? 1.0f : 0.45f));
    g.fillRoundedRectangle (r, kRound);
    if (filled) nordic::paintFace (g, r.reduced (5.0f, 4.0f).withTrimmedTop (r.getHeight() * 0.34f), face, lit ? 1.0f : 0.62f);
    if (lit) { g.setColour (band.brighter (0.5f)); g.drawRoundedRectangle (r.reduced (0.8f), kRound, 1.8f); }
    g.setColour (juce::Colour (0xfff0f6f4).withAlpha (filled ? 1.0f : 0.55f));
    g.setFont (juce::Font (juce::FontOptions (12.0f, juce::Font::bold)));
    g.drawText (name, r.reduced (6.0f, 3.0f), juce::Justification::topLeft);
}

using nordic::FlatButton;

// what every one of their views does: the other cards follow, its own is drawn again
template <class Module> class PatchView : public juce::Component, public ExtraContentParamListener, private juce::Timer
{
public:
    explicit PatchView (Module& m) : weak (&m), raw (&m), seenMoved (m.moved.load()) { startTimerHz (30); }

protected:
    Module* mod() const { return weak.get() != nullptr ? raw : nullptr; }
    virtual void refresh() {}
    void knobsMoved() { if (paramValuesChangedByContent) paramValuesChangedByContent(); }

private:
    void timerCallback() override
    {
        auto* m = mod();
        if (m == nullptr) return;
        if (const auto n = m->moved.load(); n != seenMoved)
        {
            seenMoved = n;
            const bool relayout = m->lists.exchange (false);
            if (patchValuesChangedByContent) patchValuesChangedByContent (relayout);
        }
        if (const auto n = m->changed.load(); n != seenChanged || ++idle > 20)
        {
            seenChanged = n;
            idle = 0;
            refresh();
            repaint();
        }
    }
    juce::WeakReference<SynthModule> weak;
    Module* raw;
    juce::uint32 seenMoved, seenChanged { ~0u };
    int idle { 0 };
};
} // namespace

//==============================================================================
// Variations
//==============================================================================
nordic::Sound NordicVariationsModule::at (int n) const
{
    if (n == now && ! adrift && ! travelling() && patch != nullptr) return nordic::capture (*patch, keeps());
    return sounds[(size_t) juce::jlimit (0, 7, n)];
}

void NordicVariationsModule::choose (int n)
{
    if (patch == nullptr || n < 0 || n > 7) return;
    if (! adrift && ! travelling()) sounds[(size_t) now] = nordic::capture (*patch, keeps());        // (what was turned belongs to the one that was lit)
    if (sounds[(size_t) n].empty()) sounds[(size_t) n] = nordic::capture (*patch, keeps());
    now = n;
    adrift = false;
    asked = n;
    if (! wiredIn (0)) setParameter ("p0", (float) n);
    const float g = getParameterBase (1);
    go (sounds[(size_t) n], g < 0.5f ? 0.0 : 0.001 * (double) nordic::envMillis (g));
    pulse ((float) n / 7.0f);
    if (played) { std::vector<const nordic::Sound*> all; for (const auto& s : sounds) if (! s.empty()) all.push_back (&s); moves = nordic::differing (all); }
    said();
}

void NordicVariationsModule::copyTo (int n)
{
    if (patch == nullptr || n < 0 || n > 7) return;
    sounds[(size_t) n] = nordic::capture (*patch, keeps());
    said();
}

void NordicVariationsModule::keep (int n, nordic::Sound s)
{
    if (n < 0 || n > 7 || s.empty()) return;
    sounds[(size_t) n] = std::move (s);
    if (n == now) { adrift = false; go (sounds[(size_t) n]); }
    said();
}

void NordicVariationsModule::varyRest()
{
    if (patch == nullptr) return;
    const auto here = nordic::capture (*patch, keeps());
    juce::Random r;
    nordic::Breeding how;
    for (int i = 0; i < 8; ++i)
        if (i != now) { how.chance = 0.2f + 0.04f * (float) i; how.range = 0.16f + 0.05f * (float) i; sounds[(size_t) i] = nordic::mutated (here, how, r); }
    said();
}

void NordicVariationsModule::letGo()
{
    if (adrift || patch == nullptr) return;
    if (! travelling()) sounds[(size_t) now] = nordic::capture (*patch, keeps());
    stopTravelling();
    adrift = true;
    said();
}

void NordicVariationsModule::look()
{
    int want = -1;
    if (rose (1)) want = (now + 1) % 8;
    if (wiredIn (0))
    {
        const int n = juce::jlimit (0, 7, juce::roundToInt (counter.seen[0].load() * 7.0f));
        if (n != selected) { selected = n; want = n; }
    }
    else
    {
        selected = -1;
        if (const int n = juce::jlimit (0, 7, juce::roundToInt (knobNow (0))); n != asked) { asked = n; want = n; }
    }
    if (want >= 0 && (want != now || adrift)) choose (want);
}

juce::String NordicVariationsModule::saveCustomState() const
{
    juce::XmlElement x ("Variations");
    x.setAttribute ("now", now);
    if (adrift) x.setAttribute ("adrift", 1);
    for (int i = 0; i < 8; ++i)
        if (const auto s = i == now ? at (i) : sounds[(size_t) i]; ! s.empty())
        {
            auto* v = x.createNewChildElement ("V");
            v->setAttribute ("n", i);
            s.write (*v);
        }
    return x.toString (juce::XmlElement::TextFormat().singleLine().withoutHeader());
}

void NordicVariationsModule::loadCustomState (const juce::String& text)
{
    const auto x = juce::parseXML (text);
    if (x == nullptr || ! x->hasTagName ("Variations")) return;
    for (auto& s : sounds) s = {};
    now = asked = juce::jlimit (0, 7, x->getIntAttribute ("now"));
    adrift = x->getBoolAttribute ("adrift");
    stopTravelling();
    for (auto* v : x->getChildWithTagNameIterator ("V")) sounds[(size_t) juce::jlimit (0, 7, v->getIntAttribute ("n"))] = nordic::Sound::read (*v);
    counter.give[0].store ((float) now / 7.0f);
    said();
}

namespace
{
class VariationsView final : public PatchView<NordicVariationsModule>
{
public:
    explicit VariationsView (NordicVariationsModule& m) : PatchView (m)
    {
        for (auto* b : { &copy, &vary }) addAndMakeVisible (*b);
        copy.setTooltip ("Then tap the pad that is to have the sound you hear");
        vary.setTooltip ("The other seven pads become this sound, a little different each");
        copy.onClick = [this] { copying = ! copying; copy.setToggleState (copying, juce::dontSendNotification); repaint(); };
        vary.onClick = [this] { if (auto* p = mod()) { p->varyRest(); refresh(); repaint(); } };
        refresh();
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8, 3);
        auto low = r.removeFromBottom (26);
        copy.setBounds (low.removeFromLeft ((low.getWidth() - 6) / 2));
        vary.setBounds (low.withTrimmedLeft (6));
        r.removeFromBottom (5);
        const int w = (r.getWidth() - 15) / 4, h = (r.getHeight() - 5) / 2;
        for (int i = 0; i < 8; ++i) pads[i] = { r.getX() + (i % 4) * (w + 5), r.getY() + (i / 4) * (h + 5), w, h };
    }

    void paint (juce::Graphics& g) override
    {
        auto* m = mod();
        if (m == nullptr) return;
        for (int i = 0; i < 8; ++i)
            paintPad (g, pads[i].toFloat(), juce::String (i + 1), faces[i], i == m->current(), m->filled (i), nordic::groupColour (nordic::Group::Patch));
        if (copying)
        {
            g.setColour (nordic::groupColour (nordic::Group::Patch));
            for (const auto& p : pads) g.drawRoundedRectangle (p.toFloat().reduced (1.0f), kRound, 1.4f);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        auto* m = mod();
        for (int i = 0; i < 8; ++i)
            if (m != nullptr && pads[i].contains (e.getPosition()))
            {
                if (copying) { m->copyTo (i); copying = false; copy.setToggleState (false, juce::dontSendNotification); }
                else m->choose (i);
                refresh();
                repaint();
                knobsMoved();
            }
    }

private:
    void refresh() override
    {
        if (auto* m = mod()) for (int i = 0; i < 8; ++i) faces[i] = nordic::faceOf (m->at (i), 18);
    }
    FlatButton copy { "Copy To ..." }, vary { "Vary The Others" };
    juce::Rectangle<int> pads[8];
    std::vector<nordic::Bar> faces[8];
    bool copying { false };
};
} // namespace

std::unique_ptr<juce::Component> NordicVariationsModule::createExtraContentComponent() { return std::make_unique<VariationsView> (*this); }

//==============================================================================
// Mutator
//==============================================================================
void NordicMutatorModule::play (int i)
{
    const auto& s = who (i);
    if (patch == nullptr || s.empty()) return;
    if (auto* v = cardIn<NordicVariationsModule> (patch)) v->letGo();        // (the variation that was lit stays as it was)
    heard = i;
    go (s);
    pulse (i < 8 ? (float) i / 7.0f : 0.0f);
    said();
}

void NordicMutatorModule::breed (Kind kind)
{
    if (patch == nullptr) return;
    if (mother.empty()) mother = nordic::capture (*patch, nordic::Keeps::Nordic);
    nordic::Breeding how;
    how.chance = getParameterBase (0) / 127.0f;
    how.range = getParameterBase (1) / 127.0f;
    how.pitches = (nordic::Pitches) juce::jlimit (0, 2, (int) getParameterBase (2));
    for (int t = 0; t < nordic::kTraits; ++t) how.locked[t] = locked (t);
    if (father.empty() && (kind == Cross || kind == Between))        // (nobody chosen yet: a stranger)
    {
        auto wild = how;
        wild.chance = juce::jmax (0.5f, how.chance);
        wild.range = juce::jmax (0.6f, how.range);
        father = nordic::randomised (mother, wild, dice);
    }
    for (int i = 0; i < 8; ++i)
        children[(size_t) i] = kind == Mutate ? nordic::mutated (mother, how, dice)
                             : kind == Randomise ? nordic::randomised (mother, how, dice)
                             : kind == Cross ? nordic::crossed (mother, father, how, dice)
                             : nordic::between ({ { &mother, (float) (8 - i) / 9.0f }, { &father, (float) (i + 1) / 9.0f } });
    last = kind;
    if (played) { std::vector<const nordic::Sound*> all { &mother }; for (const auto& c : children) all.push_back (&c); moves = nordic::differing (all); }
    play (0);
}

void NordicMutatorModule::make (int parent)
{
    if (patch == nullptr) return;
    (parent == Mother ? mother : father) = nordic::capture (*patch, nordic::Keeps::Nordic);
    said();
}

bool NordicMutatorModule::hasVariations() const { return cardIn<NordicVariationsModule> (patch) != nullptr; }

bool NordicMutatorModule::toVariation (int n)
{
    auto* v = cardIn<NordicVariationsModule> (patch);
    if (v == nullptr) return false;
    v->copyTo (n);
    return true;
}

void NordicMutatorModule::look()
{
    if (rose (0)) play (heard >= 0 && heard < 8 ? (heard + 1) % 8 : 0);
    if (rose (1)) breed (last);
}

juce::String NordicMutatorModule::saveCustomState() const
{
    if (mother.empty() && father.empty() && locks == 0) return {};
    juce::XmlElement x ("Mutator");
    x.setAttribute ("heard", heard);
    x.setAttribute ("kept", locks);
    x.setAttribute ("last", (int) last);
    for (int i = 0; i < 10; ++i)
        if (const auto& s = who (i); ! s.empty())
        {
            auto* v = x.createNewChildElement ("V");
            v->setAttribute ("n", i);
            s.write (*v);
        }
    return x.toString (juce::XmlElement::TextFormat().singleLine().withoutHeader());
}

void NordicMutatorModule::loadCustomState (const juce::String& text)
{
    const auto x = juce::parseXML (text);
    mother = father = {};
    for (auto& c : children) c = {};
    heard = -1;
    locks = 0;
    if (x != nullptr && x->hasTagName ("Mutator"))
    {
        heard = juce::jlimit (-1, 9, x->getIntAttribute ("heard", -1));
        locks = x->getIntAttribute ("kept");
        last = (Kind) juce::jlimit (0, (int) kKinds - 1, x->getIntAttribute ("last"));
        for (auto* v : x->getChildWithTagNameIterator ("V"))
        {
            const int n = v->getIntAttribute ("n");
            (n == Mother ? mother : n == Father ? father : children[(size_t) juce::jlimit (0, 7, n)]) = nordic::Sound::read (*v);
        }
    }
    said();
}

namespace
{
class MutatorView final : public PatchView<NordicMutatorModule>
{
public:
    explicit MutatorView (NordicMutatorModule& m) : PatchView (m)
    {
        static const char* const kinds[4] = { "Mutate", "Randomize", "Cross", "Between" };
        static const char* const tips[4] = { "Eight children, each a little different from the Mother", "Eight much further off", "Eight, each with some of the Mother's knobs and some of the Father's", "Eight steps on the way from the Mother to the Father" };
        for (int i = 0; i < 4; ++i)
        {
            auto* b = breeds.add (new FlatButton (kinds[i]));
            b->setTooltip (tips[i]);
            b->onClick = [this, i] { if (auto* p = mod()) { p->breed ((NordicMutatorModule::Kind) i); refresh(); repaint(); } };
            addAndMakeVisible (b);
        }
        for (auto* b : { &toMother, &toFather, &toPad }) addAndMakeVisible (*b);
        toMother.setTooltip ("What you hear becomes the Mother");
        toFather.setTooltip ("What you hear becomes the Father");
        toPad.setTooltip ("What you hear onto a pad of the Variations card");
        toMother.onClick = [this] { if (auto* p = mod()) { p->make (NordicMutatorModule::Mother); refresh(); repaint(); } };
        toFather.onClick = [this] { if (auto* p = mod()) { p->make (NordicMutatorModule::Father); refresh(); repaint(); } };
        toPad.onClick = [this]
        {
            juce::PopupMenu menu;
            menu.setLookAndFeel (&nordic::lookAndFeel());
            if (auto* p = mod(); p != nullptr && ! p->hasVariations()) menu.addItem (99, "Put a Nordic - Variations card into the patch first", false);
            else for (int i = 1; i <= 8; ++i) menu.addItem (i, "Variation " + juce::String (i));
            juce::Component::SafePointer<MutatorView> safe (this);
            menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (toPad), [safe] (int n) { if (safe != nullptr && n >= 1 && n <= 8) if (auto* p = safe->mod()) p->toVariation (n - 1); });
        };
        for (int t = 0; t < nordic::kTraits; ++t)
        {
            auto* b = traits.add (new FlatButton (nordic::traitName (t)));
            b->band = nordic::traitColour (t);
            b->setTooltip ("Lit: may change. Struck through: stays as it is");
            b->onClick = [this, t] { if (auto* p = mod()) { p->lock (t, ! p->locked (t)); refresh(); repaint(); } };
            addAndMakeVisible (b);
        }
        refresh();
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8, 3);
        auto top = r.removeFromTop (52);
        const int half = (top.getWidth() - 5) / 2;
        places[8] = top.removeFromLeft (half);
        places[9] = top.withTrimmedLeft (5);
        r.removeFromTop (5);
        row (r.removeFromTop (26), breeds);
        r.removeFromTop (5);
        const int w = (r.getWidth() - 15) / 4, h = 50;
        for (int i = 0; i < 8; ++i) places[i] = { r.getX() + (i % 4) * (w + 5), r.getY() + (i / 4) * (h + 5), w, h };
        r.removeFromTop (2 * h + 10);
        auto line = r.removeFromTop (26);
        const int third = (line.getWidth() - 10) / 3;
        toMother.setBounds (line.removeFromLeft (third));
        toFather.setBounds (line.removeFromLeft (third + 5).withTrimmedLeft (5));
        toPad.setBounds (line.withTrimmedLeft (5));
        r.removeFromTop (17);
        words = { r.getX(), r.getY() - 16, r.getWidth(), 15 };
        row (r.removeFromTop (24), traits);
    }

    void paint (juce::Graphics& g) override
    {
        auto* m = mod();
        if (m == nullptr) return;
        const auto band = nordic::groupColour (nordic::Group::Patch);
        for (int i = 0; i < 10; ++i)
            paintPad (g, places[i].toFloat(), i == 8 ? juce::String ("Mother") : i == 9 ? juce::String ("Father") : juce::String (i + 1), faces[i], i == m->playing(), ! m->who (i).empty(), band);
        g.setColour (nordic::textColour().withAlpha (0.75f));
        g.setFont (juce::Font (juce::FontOptions (10.5f)));
        g.drawText (m->who (8).empty() ? "Mutate begins with the patch as it is now" : "What may change:", words, juce::Justification::centredLeft);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        auto* m = mod();
        for (int i = 0; i < 10; ++i)
            if (m != nullptr && places[i].contains (e.getPosition()))
            {
                if (m->who (i).empty()) { if (i >= 8) m->make (i); }        // (an empty parent: the sound as it is)
                else m->play (i);
                refresh();
                repaint();
            }
    }

private:
    static void row (juce::Rectangle<int> r, juce::OwnedArray<FlatButton>& list)
    {
        const int n = list.size(), w = (r.getWidth() - 3 * (n - 1)) / n;
        for (auto* b : list) b->setBounds (r.removeFromLeft (w + 3).withTrimmedRight (3));
    }
    void refresh() override
    {
        auto* m = mod();
        if (m == nullptr) return;
        for (int i = 0; i < 10; ++i) faces[i] = nordic::faceOf (m->who (i), i >= 8 ? 40 : 20);
        for (int t = 0; t < traits.size(); ++t) { traits[t]->setToggleState (! m->locked (t), juce::dontSendNotification); traits[t]->struck = m->locked (t); traits[t]->repaint(); }
    }
    juce::OwnedArray<FlatButton> breeds, traits;
    FlatButton toMother { "Make Mother" }, toFather { "Make Father" }, toPad { "To Variation ..." };
    juce::Rectangle<int> places[10], words;
    std::vector<nordic::Bar> faces[10];
};
} // namespace

std::unique_ptr<juce::Component> NordicMutatorModule::createExtraContentComponent() { return std::make_unique<MutatorView> (*this); }

//==============================================================================
// Morph Pad
//==============================================================================
NordicVariationsModule* NordicMorphPadModule::variations() const { return cardIn<NordicVariationsModule> (patch); }

bool NordicMorphPadModule::isSettled() const
{
    return patch == nullptr || played || variations() == nullptr || done.x < 0.0f
        || (std::abs (juce::jlimit (0.0f, 1.0f, getParameterBase (0) / 127.0f) - done.x) < 0.004f && std::abs (juce::jlimit (0.0f, 1.0f, getParameterBase (1) / 127.0f) - done.y) < 0.004f);
}

void NordicMorphPadModule::look()
{
    auto at = [this] (int i) { return juce::jlimit (0.0f, 1.0f, knobNow (i) / 127.0f + (wiredIn (i) ? counter.seen[i].load() : 0.0f)); };
    const juce::Point<float> p { at (0), at (1) };
    if (p.getDistanceFrom (shown) > 0.001f) { shown = p; said(); }
    int c = 0;
    for (int i = 0; i < 4; ++i) c = c * 8 + corner (i);
    if (done.x < 0.0f) { done = p; corners = c; return; }          // (what was loaded is what plays: nothing moves for it)
    if (p.getDistanceFrom (done) < 0.002f && (c == corners || p.isOrigin())) { corners = c; return; }
    auto* v = variations();
    done = p;
    corners = c;
    if (v == nullptr) return;
    v->letGo();
    const nordic::Sound s[4] { v->at (corner (0)), v->at (corner (1)), v->at (corner (2)), v->at (corner (3)) };
    if (played) moves = nordic::differing ({ &s[0], &s[1], &s[2], &s[3] });
    const auto mix = nordic::between ({ { &s[0], (1.0f - p.x) * (1.0f - p.y) }, { &s[1], p.x * (1.0f - p.y) }, { &s[2], (1.0f - p.x) * p.y }, { &s[3], p.x * p.y } });
    if (! mix.empty()) go (mix);
}

namespace
{
class MorphPadView final : public PatchView<NordicMorphPadModule>
{
public:
    explicit MorphPadView (NordicMorphPadModule& m) : PatchView (m) { refresh(); }

    void paint (juce::Graphics& g) override
    {
        auto* m = mod();
        if (m == nullptr) return;
        const auto r = area();
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff0f5a5b), r.getX(), r.getY(), juce::Colour (0xff083a3f), r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle (r, 5.0f);
        if (m->variations() == nullptr)
        {
            g.setColour (juce::Colour (0xfff0f6f4));
            g.setFont (juce::Font (juce::FontOptions (12.0f)));
            g.drawFittedText ("Put a Nordic - Variations card into the patch:\nits pads are the corners here", r.toNearestInt().reduced (20), juce::Justification::centred, 3);
            return;
        }
        const auto p = m->position();
        const float weight[4] = { (1.0f - p.x) * (1.0f - p.y), p.x * (1.0f - p.y), (1.0f - p.x) * p.y, p.x * p.y };
        for (int i = 0; i < 4; ++i)
        {
            const juce::Rectangle<float> c { i % 2 == 0 ? r.getX() + 8.0f : r.getRight() - 74.0f, i < 2 ? r.getY() + 8.0f : r.getBottom() - 44.0f, 66.0f, 36.0f };
            nordic::paintFace (g, c.withTrimmedTop (12.0f), faces[i], 0.25f + 0.75f * weight[i]);
            g.setColour (juce::Colour (0xfff0f6f4).withAlpha (0.45f + 0.55f * weight[i]));
            g.setFont (juce::Font (juce::FontOptions (12.0f, juce::Font::bold)));
            g.drawText (juce::String (m->corner (i) + 1), c, i % 2 == 0 ? juce::Justification::topLeft : juce::Justification::topRight);
        }
        const juce::Point<float> dot { r.getX() + 12.0f + p.x * (r.getWidth() - 24.0f), r.getY() + 12.0f + p.y * (r.getHeight() - 24.0f) };
        g.setColour (juce::Colour (0xff8dffb4).withAlpha (0.22f));
        g.drawHorizontalLine ((int) dot.y, r.getX(), r.getRight());
        g.drawVerticalLine ((int) dot.x, r.getY(), r.getBottom());
        g.fillEllipse (juce::Rectangle<float> (30.0f, 30.0f).withCentre (dot));
        g.setColour (juce::Colour (0xff8dffb4));
        g.fillEllipse (juce::Rectangle<float> (15.0f, 15.0f).withCentre (dot));
    }

    void mouseDown (const juce::MouseEvent& e) override { mouseDrag (e); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        auto* m = mod();
        if (m == nullptr) return;
        const auto r = area();
        m->setParameter ("p0", 127.0f * juce::jlimit (0.0f, 1.0f, (e.position.x - r.getX() - 12.0f) / juce::jmax (1.0f, r.getWidth() - 24.0f)));
        m->setParameter ("p1", 127.0f * juce::jlimit (0.0f, 1.0f, (e.position.y - r.getY() - 12.0f) / juce::jmax (1.0f, r.getHeight() - 24.0f)));
        knobsMoved();
    }

private:
    juce::Rectangle<float> area() const { return getLocalBounds().toFloat().reduced (8.0f, 4.0f); }
    void refresh() override
    {
        auto* m = mod();
        auto* v = m != nullptr ? m->variations() : nullptr;
        if (v != nullptr) for (int i = 0; i < 4; ++i) faces[i] = nordic::faceOf (v->at (m->corner (i)), 16);
    }
    std::vector<nordic::Bar> faces[4];
};
} // namespace

std::unique_ptr<juce::Component> NordicMorphPadModule::createExtraContentComponent() { return std::make_unique<MorphPadView> (*this); }

//==============================================================================
static ModuleDescriptor NordicVariationsDescriptor() { return NordicModule::describe (1001); }
static ModuleDescriptor NordicMutatorDescriptor()    { return NordicModule::describe (1002); }
static ModuleDescriptor NordicMorphPadDescriptor()   { return NordicModule::describe (1003); }
AQUANODE_REGISTER_MODULE (NordicVariationsModule, NordicVariationsDescriptor)
AQUANODE_REGISTER_MODULE (NordicMutatorModule, NordicMutatorDescriptor)
AQUANODE_REGISTER_MODULE (NordicMorphPadModule, NordicMorphPadDescriptor)
