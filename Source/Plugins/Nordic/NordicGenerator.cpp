//==============================================================================
// Nordic - Preset Generator: two places for a sound, A and B. A sound comes from the shelf
// or is made (NordicPresets.h); Mutate bears eight children of the one that is lit; Morph
// goes from A to B: knob by knob on one player where both are the same instrument, else
// from one player to the other. Each player is a Canvas nobody sees; Open In Canvas shows it.
//==============================================================================
#include "NordicCanvas.h"
#include "NordicLook.h"
#include "NordicSound.h"
#include "NordicTools.h"
#include "../Host/PluginCatalog.h"
#include "../../Editor/PatchCanvas.h"

#include <cstring>

using namespace aquanode;

namespace nordic
{
namespace
{
class Generator final : public juce::AudioProcessor, private juce::Timer
{
public:
    Generator() : AudioProcessor (BusesProperties().withOutput ("Out", juce::AudioChannelSet::stereo(), true))
    {
        for (auto& p : places) p.player = std::make_unique<CanvasProcessor>();
        startTimerHz (30);
    }
    ~Generator() override { stopTimer(); }

    struct Place
    {
        std::unique_ptr<CanvasProcessor> player;
        juce::String name, kind, patch;         // (patch: as it was made, for the state and to put it back)
        int build { -1 };
        Sound sound;                            // the settings it stands at (without what Morph and the dials do)
        std::array<Sound, 8> children;
        int child { -1 };                       // which of them it is, -1: the mother
        Sound mother;
        bool filled() const { return patch.isNotEmpty(); }
    };
    Place places[2];
    int lit { 0 };                              // where the next sound goes
    int kind { 0 }, shelf { -1 };

    // what the card's knobs say (audio thread writes, the timer reads)
    std::atomic<float> morph { 0.0f }, dials[4] { 64.0f, 64.0f, 64.0f, 64.0f }, chance { 45.0f }, range { 32.0f };
    std::atomic<int> rolls { 0 }, steps { 0 };
    // ... and what the window asks of the card's Morph knob (-1: nothing)
    std::atomic<float> morphAsked { -1.0f };
    std::atomic<juce::uint32> changed { 0 }, knobTurned { 0 };       // (knobTurned: the card did as asked)
    std::function<void (std::function<void (AquanodeModularAudioProcessor&, int)>)> editPatch;       // (the patch around the card)

    bool alike() const { return places[0].filled() && places[1].filled() && places[0].build == places[1].build; }

    //---- message thread
    void take (MadeSound s, int where)
    {
        auto& p = places[where];
        if (s.patch == nullptr) return;
        const auto xml = s.patch->toString (juce::XmlElement::TextFormat().singleLine().withoutHeader());
        s.kind = juce::jlimit (0, presetKinds().size() - 1, s.kind);
        p.kind = presetKinds()[s.kind];
        p.name = s.name;
        p.build = s.build;
        if (! p.player->take (std::move (s))) return;
        p.patch = xml;
        p.sound = p.mother = capture (*p.player, Keeps::Nordic);
        for (auto& c : p.children) c = {};
        p.child = -1;
        turned[where] = {};
        lastMix = -1.0f;
        said();
    }
    // what was just asked for by hand is what is heard
    void hear (int where) { if (places[0].filled() && places[1].filled()) morphAsked.store (where == 0 ? 0.0f : 100.0f); }
    void generate (bool byHand = true)          // (made and listened to beside everything else: a moment later it is there)
    {
        if (making) return;
        making = true;
        said();
        const int where = lit;
        kitchen->cook (std::make_shared<Audition> (kind, (juce::uint32) juce::Random::getSystemRandom().nextInt (0x7ffffff0) + 1u), here, [this, where, byHand] (Audition& a)
        {
            making = false;
            shelf = -1;
            take (std::move (a.sound), where);
            if (byHand) hear (where);
        });
    }
    void fromShelf (int i) { shelf = i; take (shelfSound (i), lit); hear (lit); }
    bool making { false };

    void mutate (bool wild)
    {
        auto& p = places[lit];
        if (! p.filled()) return;
        p.mother = p.sound;
        Breeding how;
        how.chance = chance.load() / 127.0f * (wild ? 1.6f : 1.0f);
        how.range = juce::jmin (1.0f, range.load() / 127.0f * (wild ? 2.4f : 1.0f));
        how.pitches = wild ? Pitches::Musical : Pitches::Keep;
        how.locked[Mix] = ! wild;
        juce::Random r;
        for (auto& c : p.children) c = wild ? randomised (p.mother, how, r) : mutated (p.mother, how, r);
        choose (0);
    }
    void choose (int child)                     // -1: back to the mother
    {
        auto& p = places[lit];
        const auto& s = child < 0 ? p.mother : p.children[(size_t) child];
        if (s.empty()) return;
        p.sound = s;
        p.child = child;
        lastMix = -1.0f;
        turned[lit] = {};
        said();
    }
    void light (int where)
    {
        lit = where;
        hear (where);
        said();
    }
    // its state for a Canvas: what is heard now
    juce::MemoryBlock heard()
    {
        const float m = morph.load();
        const int which = alike() ? 0 : ! places[1].filled() ? 0 : ! places[0].filled() ? 1 : m >= 0.5f ? 1 : 0;
        juce::MemoryBlock mb;
        places[which].player->patchName = alike() && m > 0.02f && m < 0.98f ? places[0].name + " to " + places[1].name : alike() && m >= 0.5f ? places[1].name : places[which].name;
        places[which].player->getStateInformation (mb);
        return mb;
    }
    void said() { changed.fetch_add (1); }

    //=== AudioProcessor =======================================================
    const juce::String getName() const override { return "Nordic Preset Generator"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 21.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;

    void prepareToPlay (double sr, int block) override
    {
        for (auto& p : places) { p.player->setPlayConfigDetails (0, 2, sr, block); p.player->prepareToPlay (sr, block); }
        other.setSize (2, block, false, true, false);
        gains[0] = 1.0f; gains[1] = 0.0f;
        smooth = (float) (1.0 - std::exp (-1.0 / (0.01 * sr)));
    }
    void releaseResources() override { for (auto& p : places) p.player->releaseResources(); }
    bool isBusesLayoutSupported (const BusesLayout& l) const override { return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo(); }

    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& midi) override
    {
        const int n = juce::jmin (b.getNumSamples(), other.getNumSamples());
        for (auto& p : places) p.player->setPlayHead (getPlayHead());
        // who is heard: one player (it goes from A to B itself), or both, one fading into the other
        const int way = mode.load (std::memory_order_relaxed);
        const float m = juce::jlimit (0.0f, 1.0f, morph.load (std::memory_order_relaxed)), half = juce::MathConstants<float>::halfPi;
        const float want[2] = { way == 2 ? std::cos (half * m) : way == 1 ? 0.0f : 1.0f, way == 2 ? std::sin (half * m) : way == 1 ? 1.0f : 0.0f };
        keys = midi;
        juce::AudioBuffer<float> one (b.getArrayOfWritePointers(), 2, n), two (other.getArrayOfWritePointers(), 2, n);
        one.clear();
        two.clear();
        juce::MidiBuffer again (keys);
        const bool runs[2] = { want[0] > 0.0f || gains[0] > 1.0e-4f, want[1] > 0.0f || gains[1] > 1.0e-4f };
        if (runs[0]) places[0].player->processBlock (one, midi);
        if (runs[1]) places[1].player->processBlock (two, again);
        for (int i = 0; i < n; ++i)
        {
            for (int k = 0; k < 2; ++k) gains[k] += smooth * (want[k] - gains[k]);
            for (int c = 0; c < 2; ++c) one.setSample (c, i, one.getSample (c, i) * gains[0] + two.getSample (c, i) * gains[1]);
        }
        midi.clear();
    }

    void getStateInformation (juce::MemoryBlock& data) override
    {
        juce::XmlElement x ("NordicGenerator");
        x.setAttribute ("lit", lit);
        x.setAttribute ("kind", kind);
        for (int i = 0; i < 2; ++i)
        {
            const auto& p = places[i];
            if (! p.filled()) continue;
            auto* e = x.createNewChildElement ("Place");
            e->setAttribute ("at", i);
            e->setAttribute ("name", p.name);
            e->setAttribute ("kind", p.kind);
            e->setAttribute ("build", p.build);
            e->setAttribute ("child", p.child);
            e->createNewChildElement ("Patch")->addTextElement (p.patch);
            p.sound.write (*e->createNewChildElement ("Sound"));
            p.mother.write (*e->createNewChildElement ("Mother"));
            for (int c = 0; c < 8; ++c) if (! p.children[(size_t) c].empty()) { auto* k = e->createNewChildElement ("Child"); k->setAttribute ("n", c); p.children[(size_t) c].write (*k); }
        }
        copyXmlToBinary (x, data);
    }
    void setStateInformation (const void* data, int size) override
    {
        const auto x = getXmlFromBinary (data, size);
        if (x == nullptr || ! x->hasTagName ("NordicGenerator")) return;
        lit = juce::jlimit (0, 1, x->getIntAttribute ("lit"));
        kind = juce::jlimit (0, presetKinds().size() - 1, x->getIntAttribute ("kind"));
        fresh = false;
        for (auto& p : places) { p.patch.clear(); p.build = -1; p.child = -1; p.name.clear(); }
        for (auto* e : x->getChildWithTagNameIterator ("Place"))
        {
            const int i = juce::jlimit (0, 1, e->getIntAttribute ("at"));
            MadeSound s;
            const auto text = e->getChildElementAllSubText ("Patch", {});
            s.patch = juce::parseXML (text);
            s.name = e->getStringAttribute ("name");
            s.kind = juce::jmax (0, presetKinds().indexOf (e->getStringAttribute ("kind").replace ("Weird", "Experimental")));     // (what it was called at first)
            s.build = e->getIntAttribute ("build", -1);
            take (std::move (s), i);
            auto& p = places[i];
            if (auto* q = e->getChildByName ("Sound")) p.sound = Sound::read (*q);
            if (auto* q = e->getChildByName ("Mother")) p.mother = Sound::read (*q);
            for (auto* q : e->getChildWithTagNameIterator ("Child")) p.children[(size_t) juce::jlimit (0, 7, q->getIntAttribute ("n"))] = Sound::read (*q);
            p.child = e->getIntAttribute ("child", -1);
        }
        said();
    }

    bool fresh { true };                        // (nothing has been chosen yet: a card just taken from the sidebar)

private:
    // the knobs follow, thirty times a second
    void timerCallback() override
    {
        if (fresh && ! places[0].filled()) { fresh = false; fromShelf (0); }
        if (const int n = rolls.load(); n != rolled) { rolled = n; generate (false); }
        if (const int n = steps.load(); n != stepped)
        {
            stepped = n;
            auto& p = places[lit];
            if (p.children[0].empty()) mutate (false); else choose ((p.child + 1) % 8);
        }
        const bool both = places[0].filled() && places[1].filled();
        mode.store (! both ? (places[1].filled() ? 1 : 0) : alike() ? 0 : 2, std::memory_order_relaxed);
        const float m = juce::jlimit (0.0f, 1.0f, morph.load());
        std::array<float, 4> now;
        for (int i = 0; i < 4; ++i) now[(size_t) i] = dials[i].load();
        const bool moved = std::abs (m - lastMix) > 0.002f;
        for (int i = 0; i < 2; ++i)
        {
            auto& p = places[i];
            if (! p.filled() || (i == 1 && alike())) continue;
            if (i == 0 && alike() ? moved : lastMix < 0.0f)
                apply (*p.player, i == 0 && alike() ? between ({ { &places[0].sound, 1.0f - m }, { &places[1].sound, m } }) : p.sound);
            else if (now == turned[i]) continue;
            // Bright, Length, Motion, Space: dials 5 to 8 of its Morph Dials card
            for (int d = 0; d < 4; ++d) p.player->turn (4 + d, now[(size_t) d] / 127.0f);
            turned[i] = now;
        }
        if (moved) lastMix = m;
    }

    juce::SharedResourcePointer<Kitchen> kitchen;
    std::shared_ptr<int> here { std::make_shared<int> (0) };
    juce::AudioBuffer<float> other { 2, 512 };
    juce::MidiBuffer keys;
    float gains[2] { 1.0f, 0.0f }, smooth { 0.002f };
    std::atomic<int> mode { 0 };                // 0: the first player, 1: the second, 2: both
    float lastMix { -1.0f };
    std::array<float, 4> turned[2] {};
    int rolled { 0 }, stepped { 0 };
};

//==============================================================================
// Its window
//==============================================================================
class GeneratorEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit GeneratorEditor (Generator& p) : AudioProcessorEditor (p), g_ (p)
    {
        setLookAndFeel (&nordic::lookAndFeel());
        for (auto* b : { &kind, &shelf, &make, &mild, &wild, &mother, &canvas }) addAndMakeVisible (*b);
        kind.list = shelf.list = true;
        make.band = groupColour (Group::Patch);
        make.setToggleState (true, juce::dontSendNotification);
        kind.setTooltip ("The kind of sound Generate makes");
        shelf.setTooltip ("The finished sounds");
        make.setTooltip ("A new sound of that kind, into the place that is lit");
        mild.setTooltip ("Eight children, each a little different from the sound that is lit");
        wild.setTooltip ("Eight that go much further");
        mother.setTooltip ("Back to the sound the children come from");
        canvas.setTooltip ("What you hear as modules, on a Nordic Canvas card beside this one that takes over its cable to the output: to go on by hand, or to save as a .pch2");
        kind.onClick = [this] { chooseKind(); };
        shelf.onClick = [this] { chooseShelf(); };
        make.onClick = [this] { g_.generate(); };
        mild.onClick = [this] { g_.mutate (false); g_.hear (g_.lit); };
        wild.onClick = [this] { g_.mutate (true); g_.hear (g_.lit); };
        mother.onClick = [this] { g_.choose (-1); g_.hear (g_.lit); };
        canvas.onClick = [this]
        {
            if (g_.editPatch == nullptr) return;
            auto state = g_.heard();
            g_.editPatch ([state] (AquanodeModularAudioProcessor& patch, int id)
            {
                // the Canvas takes over the way out (two of the same at once would only be louder)
                if (plugins::openPluginsBeside (patch, id, { { "nordic.canvas", state } }).empty()) return;
                for (int c = (int) patch.getCables().size() - 1; c >= 0; --c)
                    if (patch.getCables()[(size_t) c].fromModule == id && patch.getCables()[(size_t) c].fromSocket == "audioOut") patch.removeCable (c);
            });
        };
        setSize (540, 416);
        startTimerHz (20);
        refresh();
    }
    ~GeneratorEditor() override { setLookAndFeel (nullptr); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8, 7);
        auto top = r.removeFromTop (30);
        make.setBounds (top.removeFromRight (96));
        top.removeFromRight (6);
        kind.setBounds (top.removeFromLeft ((top.getWidth() - 6) * 2 / 5));
        top.removeFromLeft (6);
        shelf.setBounds (top);
        r.removeFromTop (7);
        auto two = r.removeFromTop (112);
        const int half = (two.getWidth() - 8) / 2;
        slots[0] = two.removeFromLeft (half);
        slots[1] = two.withTrimmedLeft (8);
        r.removeFromTop (5);
        road = r.removeFromTop (30);
        r.removeFromTop (7);
        auto low = r.removeFromBottom (30);
        const int w = (low.getWidth() - 18) / 4;
        for (auto* b : { &mild, &wild, &mother, &canvas }) { b->setBounds (low.removeFromLeft (w)); low.removeFromLeft (6); }
        r.removeFromBottom (7);
        const int pw = (r.getWidth() - 15) / 4, ph = (r.getHeight() - 5) / 2;
        for (int i = 0; i < 8; ++i) pads[i] = { r.getX() + (i % 4) * (pw + 5), r.getY() + (i / 4) * (ph + 5), pw, ph };
    }

    void paint (juce::Graphics& g) override
    {
        const auto band = groupColour (Group::Patch);
        g.fillAll (juce::Colour (0xffe4eaec));
        g.setColour (band);
        g.fillRect (0, 0, getWidth(), 3);
        for (int i = 0; i < 2; ++i)
        {
            const auto& p = g_.places[i];
            const auto r = slots[i].toFloat();
            const bool lit = g_.lit == i;
            g.setColour (lit ? juce::Colour (0xff0f5a5b) : juce::Colour (0xff34434a));
            g.fillRoundedRectangle (r, 6.0f);
            if (p.filled()) paintFace (g, r.reduced (10.0f, 8.0f).withTrimmedTop (48.0f), faces[i], lit ? 1.0f : 0.6f);
            if (lit) { g.setColour (band.brighter (0.5f)); g.drawRoundedRectangle (r.reduced (1.0f), 6.0f, 2.0f); }
            auto words = slots[i].reduced (12, 8);
            g.setColour (juce::Colour (0xfff0f6f4));
            g.setFont (juce::Font (juce::FontOptions (22.0f, juce::Font::bold)));
            g.drawText (i == 0 ? "A" : "B", words.removeFromLeft (24), juce::Justification::topLeft);
            g.setFont (juce::Font (juce::FontOptions (15.0f, juce::Font::bold)));
            g.drawFittedText (p.filled() ? p.name : juce::String (lit ? "Generate, or take one off the shelf" : "Empty: tap, then Generate"), words.removeFromTop (20), juce::Justification::centredLeft, 1, 0.75f);
            g.setFont (juce::Font (juce::FontOptions (12.0f)));
            g.setColour (juce::Colour (0xfff0f6f4).withAlpha (0.7f));
            if (p.filled()) g.drawText (p.kind + (p.child >= 0 ? ", child " + juce::String (p.child + 1) : juce::String()), words.removeFromTop (16), juce::Justification::centredLeft);
        }
        // the way from A to B
        const bool both = g_.places[0].filled() && g_.places[1].filled();
        const auto way = road.toFloat().reduced (12.0f, 0.0f);
        const float y = way.getY() + 9.0f, x = way.getX() + way.getWidth() * juce::jlimit (0.0f, 1.0f, g_.morph.load());
        g.setColour (textColour().withAlpha (both ? 0.35f : 0.15f));
        g.fillRoundedRectangle (way.getX(), y - 2.0f, way.getWidth(), 4.0f, 2.0f);
        if (both)
        {
            g.setColour (band);
            g.fillRoundedRectangle (way.getX(), y - 2.0f, x - way.getX(), 4.0f, 2.0f);
            g.setColour (juce::Colours::white);
            g.fillEllipse (juce::Rectangle<float> (16.0f, 16.0f).withCentre ({ x, y }));
            g.setColour (textColour());
            g.drawEllipse (juce::Rectangle<float> (16.0f, 16.0f).withCentre ({ x, y }), 1.6f);
        }
        g.setFont (juce::Font (juce::FontOptions (11.0f)));
        g.setColour (textColour().withAlpha (0.75f));
        g.drawText (! both ? "Fill A and B, then Morph goes from one to the other" : g_.alike() ? "Morph: the same instrument, knob by knob" : "Morph: two instruments, one fades into the other", road.withTrimmedTop (17), juce::Justification::centred);
        const auto& p = g_.places[g_.lit];
        for (int i = 0; i < 8; ++i)
        {
            const auto r = pads[i].toFloat();
            const bool full = ! p.children[(size_t) i].empty(), lit = p.child == i;
            g.setColour (lit ? juce::Colour (0xff0f5a5b) : juce::Colour (0xff34434a).withAlpha (full ? 1.0f : 0.35f));
            g.fillRoundedRectangle (r, 4.0f);
            if (full) paintFace (g, r.reduced (6.0f, 5.0f).withTrimmedTop (14.0f), small[i], lit ? 1.0f : 0.62f);
            if (lit) { g.setColour (band.brighter (0.5f)); g.drawRoundedRectangle (r.reduced (0.8f), 4.0f, 1.8f); }
            g.setColour (juce::Colour (0xfff0f6f4).withAlpha (full ? 1.0f : 0.5f));
            g.setFont (juce::Font (juce::FontOptions (12.0f, juce::Font::bold)));
            g.drawText (juce::String (i + 1), r.reduced (7.0f, 4.0f), juce::Justification::topLeft);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        for (int i = 0; i < 2; ++i) if (slots[i].contains (e.getPosition())) g_.light (i);
        for (int i = 0; i < 8; ++i) if (pads[i].contains (e.getPosition()) && ! g_.places[g_.lit].children[(size_t) i].empty()) { g_.choose (i); g_.hear (g_.lit); }
        sliding = road.contains (e.getPosition());
        mouseDrag (e);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (sliding && g_.places[0].filled() && g_.places[1].filled())
            g_.morphAsked.store (100.0f * juce::jlimit (0.0f, 1.0f, (float) (e.x - road.getX() - 12) / (float) juce::jmax (1, road.getWidth() - 24)));
    }
    void mouseUp (const juce::MouseEvent&) override { sliding = false; }

private:
    void timerCallback() override
    {
        // the card's Morph knob goes along when it is turned from here
        if (const auto n = g_.knobTurned.load(); n != turned)
        {
            turned = n;
            if (auto* patch = findParentComponentOfClass<PatchCanvas>()) patch->refreshAllControlValues();
        }
        if (const float m = g_.morph.load(); std::abs (m - shownMorph) > 0.002f) { shownMorph = m; repaint (road); }
        if (const auto n = g_.changed.load(); n != seen) { seen = n; refresh(); repaint(); }
    }
    void refresh()
    {
        kind.setButtonText (presetKinds()[g_.kind]);
        shelf.setButtonText (g_.shelf >= 0 ? presetShelf()[(size_t) g_.shelf].name : juce::String ("Shelf"));
        for (int i = 0; i < 2; ++i) faces[i] = faceOf (g_.places[i].sound, 44);
        for (int i = 0; i < 8; ++i) small[i] = faceOf (g_.places[g_.lit].children[(size_t) i], 22);
        make.setButtonText (g_.making ? "Making..." : "Generate");
        make.setEnabled (! g_.making);
        const bool full = g_.places[g_.lit].filled();
        mild.setEnabled (full);
        wild.setEnabled (full);
        mother.setEnabled (full && g_.places[g_.lit].child >= 0);
        canvas.setEnabled (g_.places[0].filled() || g_.places[1].filled());
        for (auto* b : { &kind, &shelf, &make }) b->repaint();
    }
    void chooseKind()
    {
        juce::PopupMenu m;
        m.setLookAndFeel (&nordic::lookAndFeel());
        for (int i = 0; i < presetKinds().size(); ++i) m.addItem (i + 1, presetKinds()[i], true, i == g_.kind);
        juce::Component::SafePointer<GeneratorEditor> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (kind), [safe] (int id) { if (safe != nullptr && id > 0) { safe->g_.kind = id - 1; safe->g_.said(); } });
    }
    void chooseShelf()
    {
        juce::PopupMenu m;
        m.setLookAndFeel (&nordic::lookAndFeel());
        const auto& all = presetShelf();
        for (int k = 1; k < presetKinds().size(); ++k)
        {
            juce::PopupMenu sub;
            for (int i = 0; i < (int) all.size(); ++i) if (all[(size_t) i].kind == k) sub.addItem (i + 1, all[(size_t) i].name, true, i == g_.shelf);
            if (sub.getNumItems() > 0) m.addSubMenu (presetKinds()[k], sub);
        }
        juce::Component::SafePointer<GeneratorEditor> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (shelf), [safe] (int id) { if (safe != nullptr && id > 0) safe->g_.fromShelf (id - 1); });
    }

    Generator& g_;
    FlatButton kind { "Anything" }, shelf { "Shelf" }, make { "Generate" }, mild { "Mutate" }, wild { "Mutate Far" }, mother { "Back To Mother" }, canvas { "Open In Canvas" };
    juce::Rectangle<int> slots[2], pads[8], road;
    std::vector<Bar> faces[2], small[8];
    juce::uint32 seen { ~0u };
    bool sliding { false };
    juce::uint32 turned { 0 };
    float shownMorph { 0.0f };
};

juce::AudioProcessorEditor* Generator::createEditor() { return new GeneratorEditor (*this); }

const plugins::HostedSpec& generatorSpec()
{
    static const plugins::HostedSpec s = [] { auto x = plugins::baseSpec ("nordic.presets"); x.create = []() -> juce::AudioProcessor* { return new Generator(); }; x.defaultWidth = 540; x.defaultHeight = 416; return x; }();
    return s;
}
const bool generatorCreator = plugins::registerCreate ("nordic.presets", []() -> juce::AudioProcessor* { return new Generator(); });
const bool generatorEdits = plugins::registerPatchEditBinder ("nordic.presets", [] (juce::AudioProcessor& p, plugins::PatchEditFn request)
{
    if (auto* g = dynamic_cast<Generator*> (&p)) g->editPatch = std::move (request);
});
} // namespace
} // namespace nordic

//==============================================================================
// The card: the window, and knobs that take cables
//==============================================================================
class NordicPresetGeneratorModule final : public plugins::HostedPluginModule, private juce::Timer
{
public:
    NordicPresetGeneratorModule() : HostedPluginModule (nordic::generatorSpec()) { startTimerHz (30); }
    ~NordicPresetGeneratorModule() override { stopTimer(); }

    static ModuleDescriptor describe()
    {
        auto d = plugins::makeHostedDescriptor (nordic::generatorSpec());
        d.listedInSidebar = true;
        d.searchKeywords = "nordic modular preset generator random mutate morph genetic sounds";
        d.sockets.push_back (modIn ("roll", "Roll"));
        d.sockets.push_back (modIn ("next", "Next Child"));
        d.params.push_back (makeRotary ("morph", "Morph", 0.0f, 100.0f, 0.0f, 0, "%"));
        static const char* const names[4][2] = { { "bright", "Bright" }, { "length", "Length" }, { "motion", "Motion" }, { "space", "Space" } };
        for (const auto& n : names) d.params.push_back (makeRotary (n[0], n[1], -100.0f, 100.0f, 0.0f, 0, "%"));
        d.params.push_back (makeRotary ("chance", "Chance", 0.0f, 100.0f, 35.0f, 0, "%"));
        d.params.push_back (makeRotary ("range", "Range", 0.0f, 100.0f, 25.0f, 0, "%"));
        return d;
    }

    void prepare (double sr) override
    {
        HostedPluginModule::prepare (sr);
        static const char* const ids[7] = { "morph", "bright", "length", "motion", "space", "chance", "range" };
        for (int i = 0; i < 7; ++i) at[i] = paramIndex (ids[i]);
        inRoll = getDescriptor().inputIndexOf ("roll");
        inNext = getDescriptor().inputIndexOf ("next");
    }
    void blockStart() override
    {
        HostedPluginModule::blockStart();
        if (auto* g = generator(); g != nullptr && at[0] >= 0)
        {
            g->morph.store (juce::jlimit (0.0f, 1.0f, param (at[0]) * 0.01f), std::memory_order_relaxed);
            for (int i = 0; i < 4; ++i) g->dials[i].store (juce::jlimit (0.0f, 127.0f, 63.5f + 0.635f * param (at[1 + i])), std::memory_order_relaxed);
            g->chance.store (1.27f * param (at[5]), std::memory_order_relaxed);
            g->range.store (1.27f * param (at[6]), std::memory_order_relaxed);
        }
    }
    void processSample (const StereoFrame* in, StereoFrame* out) override
    {
        auto rose = [&] (int socket, float& last) { if (socket < 0) return false; const float x = in[socket][0]; const bool r = x > 0.5f && last <= 0.5f; last = x; return r; };
        if (rose (inRoll, lastRoll)) if (auto* g = generator()) g->rolls.fetch_add (1);
        if (rose (inNext, lastNext)) if (auto* g = generator()) g->steps.fetch_add (1);
        HostedPluginModule::processSample (in, out);
    }

private:
    nordic::Generator* generator() const { return static_cast<nordic::Generator*> (getPlugin()); }
    // the window moved Morph: the knob goes there
    void timerCallback() override
    {
        if (auto* g = generator())
            if (const float x = g->morphAsked.exchange (-1.0f); x >= 0.0f) { setParameter ("morph", x); if (at[0] < 0) g->morph.store (0.01f * x); g->knobTurned.fetch_add (1); }
    }
    int at[7] { -1, -1, -1, -1, -1, -1, -1 }, inRoll { -1 }, inNext { -1 };
    float lastRoll { 0.0f }, lastNext { 0.0f };
};
static ModuleDescriptor nordicPresetGeneratorDescriptor() { return NordicPresetGeneratorModule::describe(); }
AQUANODE_REGISTER_MODULE (NordicPresetGeneratorModule, nordicPresetGeneratorDescriptor)
