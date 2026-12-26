#include "NordicCanvas.h"
#include "NordicLook.h"
#include "NordicTools.h"
#include "../Host/PluginCatalog.h"
#include "../Host/RandomPresetSources.h"
#include "../../Editor/EditorShared.h"
#include "../../Editor/ModuleCard.h"
#include "../../Editor/PatchCanvas.h"
#include "../../Platform/AndroidDocuments.h"

#include <cstring>
#include <limits>

using namespace aquanode;

namespace nordic
{
//==============================================================================
// The patch
//==============================================================================
namespace
{
// a knob of the sound as a plugin's parameter: read off the modules, and turned there
struct CanvasKnob final : juce::AudioProcessorParameter
{
    CanvasKnob (CanvasProcessor& p, int w) : owner (p), which (w) {}
    float getValue() const override { return owner.knob (which); }
    void setValue (float v) override { owner.turn (which, v); }
    float getDefaultValue() const override { return 0.5f; }
    juce::String getName (int most) const override
    {
        static const char* const names[CanvasProcessor::kKnobs] = { "Filter Cutoff", "Filter Resonance", "Attack", "Release", "Bright", "Length", "LFO Mod Depth", "Reverb Mix" };
        return juce::String (names[which]).substring (0, most);
    }
    juce::String getLabel() const override { return {}; }
    float getValueForText (const juce::String& t) const override { return juce::jlimit (0.0f, 1.0f, t.getFloatValue()); }
    CanvasProcessor& owner;
    const int which;
};

// (module, knob) of one of the eight; the module's number, or -1
std::pair<int, int> placeOf (const CanvasProcessor& c, int which)
{
    std::pair<int, int> at { -1, 0 };
    for (const int id : c.getModuleIds())
    {
        const auto* i = c.getInstance (id);
        const auto* s = i != nullptr ? specFor (i->descriptor()) : nullptr;
        if (s == nullptr) continue;
        if (which < 2 && at.first < 0 && s->group == Group::Filter)
            for (int k = 0; k < (int) s->knobs.size(); ++k) if (std::strcmp (s->knobs[(size_t) k].label, which == 0 ? "Freq" : "Res") == 0) { at = { id, k }; break; }
        if ((which == 2 || which == 3) && s->type == 20 && ((int) i->dsp->getParameterBase (6)) == 1) at = { id, which == 2 ? 1 : 4 };       // (the last one: the amplifier's)
        if (which >= 4 && s->type == 1004) at = { id, 8 + which - 4 };
    }
    return at;
}
} // namespace

float CanvasProcessor::knob (int which) const
{
    const auto [id, k] = placeOf (*this, which);
    const auto* i = id >= 0 ? getInstance (id) : nullptr;
    return i != nullptr ? juce::jlimit (0.0f, 1.0f, i->dsp->getParameterBase (k) / 127.0f) : 0.5f;
}

void CanvasProcessor::turn (int which, float value)
{
    const auto [id, k] = placeOf (*this, which);
    if (auto* i = id >= 0 ? getInstance (id) : nullptr) i->dsp->setParameter ("p" + juce::String (k), 127.0f * juce::jlimit (0.0f, 1.0f, value));
}

int CanvasProcessor::getNumPrograms() { return (int) presetShelf().size(); }
const juce::String CanvasProcessor::getProgramName (int i) { return i >= 0 && i < (int) presetShelf().size() ? presetShelf()[(size_t) i].name : juce::String(); }
void CanvasProcessor::setCurrentProgram (int i)
{
    if (i < 0 || i >= (int) presetShelf().size()) return;
    program = i;
    take (shelfSound (i));
}

CanvasProcessor::CanvasProcessor()
{
    for (int i = 0; i < kKnobs; ++i) addParameter (new CanvasKnob (*this, i));
    nestingLevel = juce::jmin (kMaxNestingLevel, creatingLevel() + 1);
    startPatch();
    startTimerHz (6);
}

void CanvasProcessor::startPatch()
{
    generatePatch ([this] (AquanodeModularAudioProcessor& p) -> juce::String
    {
        const int osc = p.addModule ("plugin.nordic.oscb", { 40, 40 }), flt = p.addModule ("plugin.nordic.fltnord", { 340, 40 }),
                  env = p.addModule ("plugin.nordic.envadsr", { 640, 40 }), out = p.addModule ("plugin.nordic.out2", { 940, 40 });
        p.addCable (osc, "out0", flt, "in0");
        p.addCable (flt, "out0", env, "in0");
        p.addCable (env, "out0", flt, "in1");
        p.addCable (env, "out1", out, "in0");
        p.addCable (env, "out1", out, "in1");
        auto set = [&p] (int id, const char* knob, float v) { if (auto* i = p.getInstance (id)) i->dsp->setParameter (knob, v); };
        set (flt, "p0", 62); set (flt, "p1", 34); set (flt, "p4", 24); set (env, "p4", 46); set (env, "p3", 90);
        juce::ignoreUnused (this);
        return "New Patch";
    });
    kindShown.clear();
    tidy();
}

int CanvasProcessor::hiddenOut() const
{
    for (const int id : getModuleIds())
        if (const auto* i = getInstance (id); i != nullptr && i->descriptor().typeId == "io.audioOut") return id;
    return -1;
}

int CanvasProcessor::hiddenIn() const
{
    for (const int id : getModuleIds())
        if (const auto* i = getInstance (id); i != nullptr && i->descriptor().typeId == "io.audioIn") return id;
    return -1;
}

bool CanvasProcessor::tidy()
{
    bool changed = false;
    // nothing but Nordic modules (and the one way out nobody sees)
    int out = -1, outside = -1;
    for (const int id : getModuleIds())
    {
        const auto* i = getInstance (id);
        if (i == nullptr) continue;
        const auto& type = i->descriptor().typeId;
        if (type == "io.audioOut" && out < 0) { out = id; continue; }
        if (type == "io.audioIn" && outside < 0) { outside = id; continue; }
        if (! type.startsWith ("plugin.nordic.") || type == "plugin.nordic.canvas" || type == "plugin.nordic.presets") { removeModule (id); changed = true; }
    }
    if (out < 0) { out = addModule ("io.audioOut", { 40, 40 }); changed = true; }

    struct Way { int from; juce::String out; int to; juce::String in; bool operator== (const Way& o) const { return from == o.from && out == o.out && to == o.to && in == o.in; } };
    std::vector<Way> want;
    struct Port { int id, type, choice; };
    std::vector<Port> outs, ins;
    for (const int id : getModuleIds())
        if (const auto* i = getInstance (id); i != nullptr)
        {
            const auto* s = specFor (i->descriptor());
            if (s == nullptr) continue;
            const Port port { id, s->type, s->knobs.empty() ? 0 : juce::roundToInt (i->dsp->getParameterBase (0)) };
            if (s->type == 4 || s->type == 3) outs.push_back (port);
            if (s->type == 127 || s->type == 170 || s->type == 171) ins.push_back (port);
        }
    for (const auto& o : outs)
    {
        if (goesOut (o.type, o.choice)) want.push_back ({ o.id, "out0", out, "audioIn" });
        for (const auto& way : sendsTo (o.type, o.choice))
            for (const auto& in : ins)
                for (const auto& ear : hearsFrom (in.type, in.choice))
                    if (ear.lane == way.lane) want.push_back ({ o.id, "out" + juce::String (way.jack), in.id, "in" + juce::String (ear.jack) });
    }
    // ... and in from outside: the card's Audio In
    for (const auto& in : ins)
        if (const int jack = outsideJack (in.type, in.choice); jack >= 0)
        {
            if (outside < 0) { outside = addModule ("io.audioIn", { 40, 40 }); changed = true; }
            want.push_back ({ outside, "audioOut", in.id, "in" + juce::String (jack) });
        }
    for (int c = (int) getCables().size() - 1; c >= 0; --c)
    {
        const auto cable = getCables()[(size_t) c];
        const bool fromOut = std::any_of (outs.begin(), outs.end(), [&] (const auto& o) { return o.id == cable.fromModule; });
        if (! fromOut && cable.toModule != out && cable.fromModule != outside) continue;
        const Way w { cable.fromModule, cable.fromSocket, cable.toModule, cable.toSocket };
        if (const auto it = std::find (want.begin(), want.end(), w); it != want.end()) { want.erase (it); continue; }
        removeCable (c);
        changed = true;
    }
    for (const auto& w : want) changed = addCable (w.from, w.out, w.to, w.in) || changed;
    return changed;
}

bool CanvasProcessor::put (const juce::XmlElement& patch, const juce::String& name)
{
    rolledSeed = 0;
    here = std::make_shared<int> (0);
    cooking = false;
    const auto text = patch.toString();
    juce::MemoryInputStream in (text.toRawUTF8(), text.getNumBytesAsUTF8(), false);
    if (! importPatchFromStream (in, name)) return false;
    uiFitOnOpen = true;
    tidy();
    return true;
}

bool CanvasProcessor::open (const juce::MemoryBlock& file, const juce::String& name, juce::String& problem)
{
    kindShown.clear();
    if (isPatchFile (file))
    {
        auto& report = lastReport();
        report.clear();
        const auto xml = toAquanodePatch (file, report, problem);
        return xml != nullptr && put (*xml, name);
    }
    juce::MemoryInputStream in (file, false);
    if (! importPatchFromStream (in, name)) { problem = "it is not a .pch2 patch"; return false; }
    lastReport().clear();
    uiFitOnOpen = true;
    tidy();
    return true;
}

bool CanvasProcessor::preset (int bank, int sound)
{
    const auto& all = presetBanks();
    if (bank < 0 || bank >= (int) all.size() || sound < 0 || sound >= (int) all[(size_t) bank].sounds.size()) return false;
    const auto& s = all[(size_t) bank].sounds[(size_t) sound];
    juce::String problem;
    if (s.file == nullptr ? ! take (shelfSound (sound)) : ! open (s.file(), s.name, problem)) return false;
    shownBank = bank;
    shownSound = sound;
    return true;
}

bool CanvasProcessor::take (MadeSound sound)
{
    if (sound.patch == nullptr || ! put (*sound.patch, sound.name)) return false;
    kindShown = presetKinds()[sound.kind];
    return true;
}

juce::String CanvasProcessor::roll (int kind, juce::uint32 seed)
{
    auto sound = sketchSound (kind, seed);
    const auto name = sound.name;
    if (! take (std::move (sound))) return {};
    rolledKind = kind;
    rolledSeed = juce::jmax ((juce::uint32) 1, seed);
    rolledAt = juce::Time::getMillisecondCounter();
    return name;
}

void CanvasProcessor::settle()
{
    if (rolledSeed == 0) return;
    Audition a (rolledKind, rolledSeed);
    do a.listen(); while (! a.done());
    levelFrom (a);
}

void CanvasProcessor::levelFrom (Audition& a)
{
    if (! a.first()) { take (std::move (a.sound)); return; }     // (the sketch said nothing: it is another sound)
    rolledSeed = 0;
    cooking = false;
    here = std::make_shared<int> (0);
    // the same modules: only what the level is made of
    for (auto* e : a.sound.patch->getChildByName ("Modules")->getChildIterator())
    {
        const auto type = e->getStringAttribute ("type");
        auto* i = getInstance (e->getIntAttribute ("id"));
        if (i == nullptr || i->descriptor().typeId != type) continue;
        if (type == "plugin.nordic.levamp" || type == "io.audioOut" || type == "plugin.nordic.out2")
            for (auto* p : e->getChildWithTagNameIterator ("Param"))
                for (const auto& d : i->descriptor().params)
                    if (d.id == p->getStringAttribute ("id"))
                    {
                        const auto text = p->getStringAttribute ("value");
                        const int choice = d.choices.indexOf (text);
                        i->dsp->setParameter (d.id, choice >= 0 ? (float) choice : text.getFloatValue());
                    }
        if (type == "plugin.nordic.variations")
            if (auto* state = e->getChildByName ("CustomState")) i->dsp->loadCustomState (state->getAllSubText());
    }
}

void CanvasProcessor::timerCallback()
{
    tidy();
    if (rolledSeed == 0 || cooking || juce::Time::getMillisecondCounter() - rolledAt < 120) return;       // (somebody may be going through many of them)
    cooking = true;
    kitchen->cook (std::make_shared<Audition> (rolledKind, rolledSeed), here, [this] (Audition& a) { levelFrom (a); });
}

// its state: an Aquanode's, with the card's size before it
void CanvasProcessor::getStateInformation (juce::MemoryBlock& data)
{
    settle();
    juce::MemoryBlock patch;
    AquanodeModularAudioProcessor::getStateInformation (patch);
    juce::MemoryOutputStream out (data, false);
    out.write ("NORDICC1", 8);
    out.writeInt (width);
    out.writeInt (height);
    out.writeString (patchName);
    out.writeString (kindShown);
    out.writeBool (green);
    out.writeString (cloth.toString());
    out.write (patch.getData(), patch.getSize());
}

void CanvasProcessor::setStateInformation (const void* data, int size)
{
    if (size < 18 || std::memcmp (data, "NORDICC1", 8) != 0) { AquanodeModularAudioProcessor::setStateInformation (data, size); return; }
    juce::MemoryInputStream in (static_cast<const char*> (data) + 8, (size_t) size - 8, false);
    width = juce::jlimit (430, 2400, in.readInt());
    height = juce::jlimit (320, 1700, in.readInt());
    const auto name = in.readString(), kind = in.readString();
    green = in.readBool();
    cloth = Backcloth::from (in.readString());
    const auto at = (size_t) in.getPosition() + 8;
    AquanodeModularAudioProcessor::setStateInformation (static_cast<const char*> (data) + at, size - (int) at);
    patchName = name;
    kindShown = kind;
}

//==============================================================================
// The background Aquanode had
//==============================================================================
Backcloth Backcloth::now()
{
    const auto& t = themeColours();
    Backcloth c;
    c.on = true;
    c.glass = t.glass;
    c.grid = t.showGrid;
    c.leaves = t.glass && t.fallingLeaves;
    c.plain = t.colour[ThemeColours::Background];
    std::copy (std::begin (t.glassCol), std::end (t.glassCol), c.palette.begin());
    return c;
}
juce::String Backcloth::toString() const
{
    if (! on) return {};
    juce::String s;
    s << (glass ? "g" : "p") << (grid ? "+" : "-") << (leaves ? "l" : "-") << " " << plain.toString();
    if (glass) for (const auto& c : palette) s << " " << c.toString();
    return s;
}
Backcloth Backcloth::from (const juce::String& text)
{
    Backcloth c;
    const auto words = juce::StringArray::fromTokens (text, " ", {});
    if (words.size() < 2) return c;
    c.on = true;
    c.glass = words[0].startsWithChar ('g') && words.size() == 2 + (int) c.palette.size();
    c.grid = words[0].containsChar ('+');
    c.leaves = c.glass && words[0].containsChar ('l');
    c.plain = juce::Colour::fromString (words[1]).withAlpha (1.0f);
    if (c.glass) for (size_t i = 0; i < c.palette.size(); ++i) c.palette[i] = juce::Colour::fromString (words[2 + (int) i]);
    return c;
}

//==============================================================================
// The card
//==============================================================================
namespace
{
const juce::Colour kSheet { 0xff2b383e }, kDots { 0xff40515a }, kPanel { 0xffe4eaec };

// the Glass look's drawing in the colours it had then (it reads the app's: lent to it for the moment, message thread)
struct Lent
{
    explicit Lent (const Backcloth& c) { swap (c.palette); }
    ~Lent() { std::copy (kept.begin(), kept.end(), std::begin (themeColours().glassCol)); }
    void swap (const std::array<juce::Colour, ThemeColours::NumSlots>& p)
    {
        auto& t = themeColours();
        std::copy (std::begin (t.glassCol), std::end (t.glassCol), kept.begin());
        std::copy (p.begin(), p.end(), std::begin (t.glassCol));
    }
    std::array<juce::Colour, ThemeColours::NumSlots> kept;
};

// the modules' sheet: flat and dark, with a fine grid of dots - or as Aquanode's patch area was (Aquanode Background Mode)
class Sheet final : public PatchCanvas, private juce::Timer
{
public:
    explicit Sheet (CanvasProcessor& p) : PatchCanvas (p), canvas (p) {}
    ~Sheet() override { stopTimer(); }
    // everything in sight, however small that has to be
    void fitAll()
    {
        fitToContent();
        juce::Rectangle<int> world;
        for (auto* c : getChildren())
            if (auto* m = dynamic_cast<ModuleComponent*> (c)) world = world.isEmpty() ? m->getBounds() : world.getUnion (m->getBounds());
        if (world.isEmpty()) return;
        const float z = juce::jmin ((float) (getWidth() - 24) / (float) world.getWidth(), (float) (getHeight() - 56) / (float) world.getHeight());
        if (z < getZoom()) setZoom (z, { 0.5f * (float) getWidth(), 46.0f });
    }
    void newCloth() { jungle = {}; leaves.leaves.clear(); leaves.area = {}; repaint(); }

    void paint (juce::Graphics& g) override
    {
        if (canvas.cloth.on) { paintCloth (g, canvas.cloth); return; }
        g.fillAll (kSheet);
        float step = 40.0f * getZoom();
        while (step < 18.0f) step *= 2.0f;
        const auto pan = getPanOffset();
        const auto clip = g.getClipBounds().toFloat();
        const float x0 = (float) pan.x + std::floor ((clip.getX() - (float) pan.x) / step) * step, y0 = (float) pan.y + std::floor ((clip.getY() - (float) pan.y) / step) * step;
        g.setColour (kDots);
        for (float y = y0; y < clip.getBottom() + 2.0f; y += step)
            for (float x = x0; x < clip.getRight() + 2.0f; x += step)
                g.fillRect (x - 0.8f, y - 0.8f, 1.6f, 1.6f);
    }

private:
    void paintCloth (juce::Graphics& g, const Backcloth& c)
    {
        if (c.glass)
        {
            const Lent lent (c);
            if (jungle.getWidth() != getWidth() || jungle.getHeight() != getHeight())
            {
                jungle = juce::Image (juce::Image::RGB, juce::jmax (1, getWidth()), juce::jmax (1, getHeight()), false);
                juce::Graphics ig (jungle);
                glass::paintJungle (ig, jungle.getBounds().toFloat());
            }
            g.drawImageAt (jungle, 0, 0);
            if (c.leaves && themeColours().fallingLeaves)
            {
                leaves.layout (getLocalBounds().toFloat());
                if (! isTimerRunning()) { last = seconds(); startTimerHz (20); }
                leaves.paint (g, seconds());
            }
        }
        else g.fillAll (c.plain);
        if (! c.grid) return;
        g.setColour (c.glass ? juce::Colours::white.withAlpha (0.13f)
                             : c.plain.getPerceivedBrightness() > 0.55f ? c.plain.darker (0.12f) : c.plain.interpolatedWith (juce::Colour (0xffb0a080), 0.09f));
        // the same small crosses
        const float fine = (float) layout::gridSpacing * getZoom(), arm = juce::jlimit (2.0f, 3.0f, 3.0f * getZoom());
        float step = fine;
        while (step < (float) layout::gridSpacing * 0.75f) step *= 2.0f;
        const auto pan = getPanOffset();
        const auto clip = g.getClipBounds().toFloat().expanded (4.0f);
        const float x0 = (float) pan.x + std::floor ((clip.getX() - (float) pan.x) / step) * step, y0 = (float) pan.y + std::floor ((clip.getY() - (float) pan.y) / step) * step;
        for (float y = y0; y < clip.getBottom(); y += step)
            for (float x = x0; x < clip.getRight(); x += step)
            {
                g.fillRect (x - arm, y - 0.5f, 2.0f * arm, 1.0f);
                g.fillRect (x - 0.5f, y - arm, 1.0f, 2.0f * arm);
            }
    }
    static double seconds() { return juce::Time::getMillisecondCounterHiRes() * 0.001; }
    void timerCallback() override
    {
        if (! canvas.cloth.on || ! canvas.cloth.leaves || ! themeColours().fallingLeaves || ! isShowing()) { stopTimer(); return; }      // (painting starts them again)
        const double t = seconds();
        const float dt = (float) juce::jlimit (0.0, 0.25, t - last);
        last = t;
        leaves.step (t, dt, [this] (juce::Rectangle<int> box) { repaint (box); });
    }

    CanvasProcessor& canvas;
    juce::Image jungle;
    glass::Leaves leaves;
    double last { 0.0 };
};

class CanvasEditor final : public juce::AudioProcessorEditor, private juce::Timer, private juce::ChangeListener
{
public:
    explicit CanvasEditor (CanvasProcessor& p) : AudioProcessorEditor (p), canvas (p), sheet (p)
    {
        setLookAndFeel (&nordic::lookAndFeel());
        sheet.showsCard = [this] (int id) { return id != canvas.hiddenOut() && id != canvas.hiddenIn(); };
        sheet.onViewChanged = [] {};
        addAndMakeVisible (sheet);
        for (auto* b : { &add, &shelf, &back, &next, &load, &store, &blank, &remove, &undo, &redo, &fit, &cloth }) addAndMakeVisible (*b);
        cloth.setTooltip ("The background Aquanode Modular has now - its colour, or its Glass picture - behind the modules here too. It stays as it is until this is switched off and on again");
        cloth.onClick = [this]
        {
            canvas.cloth = canvas.cloth.on ? Backcloth() : Backcloth::now();
            sheet.newCloth();
            refresh();
        };
        add.list = true;
        add.setToggleState (true, juce::dontSendNotification);
        add.setTooltip ("A Nordic module from the list, put in the middle");
        load.setTooltip ("Opens a .pch2 patch file");
        store.setTooltip ("Saves the patch as a .pch2 file: modules, cables, the eight variations, the morph dials");
        blank.setTooltip ("A new, small patch");
        remove.setTooltip ("Deletes the selected module");
        fit.setTooltip ("Shows the whole patch");
        add.onClick = [this] { showModules(); };
        load.onClick = [this] { openFile(); };
        store.onClick = [this] { saveFile(); };
        blank.onClick = [this] { canvas.shownSound = -1; canvas.startPatch(); seen(); };
        shelf.list = true;
        shelf.setTooltip ("Finished sounds, by kind");
        back.setTooltip ("The sound before this one");
        next.setTooltip ("The sound after this one");
        shelf.onClick = [this] { showPresets(); };
        back.onClick = [this] { step (-1); };
        next.onClick = [this] { step (1); };
        remove.onClick = [this]
        {
            for (const int id : sheet.getSelection()) canvas.removeModule (id);
            canvas.tidy();
            sheet.rebuild();
        };
        undo.onClick = [this] { keepView = true; if (canvas.undoPatch()) { canvas.tidy(); sheet.rebuild(); } };
        redo.onClick = [this] { keepView = true; if (canvas.redoPatch()) { canvas.tidy(); sheet.rebuild(); } };
        fit.onClick = [this] { sheet.fitAll(); };
        for (int i = 0; i < 8; ++i)
        {
            auto* b = pads.add (new FlatButton (juce::String (i + 1)));
            b->setTooltip ("Variation " + juce::String (i + 1));
            b->onClick = [this, i] { if (auto* v = variations()) { v->choose (i); sheet.refreshAllModuleValues(); refresh(); } };
            addAndMakeVisible (b);
        }
        canvas.addChangeListener (this);
        sheet.rebuild();
        corner = std::make_unique<juce::ResizableCornerComponent> (this, &limits);
        addAndMakeVisible (*corner);
        limits.setSizeLimits (430, 320, 2400, 1700);
        setSize (juce::jlimit (430, 2400, canvas.width), juce::jlimit (320, 1700, canvas.height));
        startTimerHz (5);
        wear();
        refresh();
        juce::Component::SafePointer<CanvasEditor> safe (this);
        juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->sheet.fitAll(); });
    }

    ~CanvasEditor() override
    {
        if (card != nullptr) card->removeMouseListener (&onCard);
        canvas.removeChangeListener (this);
        setLookAndFeel (nullptr);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        auto bar = r.removeFromTop (kBar).reduced (6, 5);
        const bool narrow = getWidth() < 640;
        auto place = [&bar] (juce::Component& c, int w) { c.setBounds (bar.removeFromLeft (w)); bar.removeFromLeft (4); };
        place (add, narrow ? 80 : 104);
        place (shelf, narrow ? 60 : 72);
        back.setVisible (! narrow);
        next.setVisible (! narrow);
        if (! narrow) { place (back, 24); place (next, 24); }
        place (load, narrow ? 36 : 46);
        place (store, narrow ? 36 : 46);
        place (blank, narrow ? 34 : 42);
        bar.removeFromLeft (narrow ? 0 : 6);
        place (remove, narrow ? 42 : 52);
        place (undo, narrow ? 36 : 44);
        redo.setVisible (! narrow);
        if (! narrow) place (redo, 44);
        place (fit, 32);
        bar.removeFromLeft (narrow ? 0 : 6);
        name = bar;
        auto low = r.removeFromBottom (kPads);
        low.removeFromRight (20);
        const int w = juce::jmin (40, (low.getWidth() - 150) / 8);
        words = low.removeFromLeft (juce::jmax (84, low.getWidth() - 8 * w - 6));
        for (auto* p : pads) p->setBounds (low.removeFromLeft (w).reduced (2, 4));
        cloth.setBounds (words.removeFromLeft (juce::jmin (172, words.getWidth() - 4)).withTrimmedLeft (6).reduced (0, 4));
        words = words.withTrimmedRight (8);
        sheet.setBounds (r);
        if (corner != nullptr) corner->setBounds (getWidth() - 18, getHeight() - 18, 18, 18);
        canvas.width = getWidth();                      // (as big when it is opened again)
        canvas.height = getHeight();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (kPanel);
        g.setColour (canvas.band());
        g.fillRect (0, 0, getWidth(), 3);
        if (held > 0.15f)                                // (somebody is on to something)
        {
            canvas.green = ! canvas.green;
            g.setColour (canvas.band());
            canvas.green = ! canvas.green;
            g.fillRect (0.0f, 0.0f, (float) getWidth() * held, 3.0f);
        }
        g.setColour (textColour());
        g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
        g.drawFittedText (canvas.patchName, name, juce::Justification::centredRight, 1, 0.7f);
        g.setFont (juce::Font (juce::FontOptions (11.5f)));
        g.setColour (textColour().withAlpha (0.75f));
        if (words.getWidth() > 56) g.drawText (variations() != nullptr ? "Variations" : "One sound", words, juce::Justification::centredRight);
    }

    void mouseDown (const juce::MouseEvent& e) override { if (e.y < kBar) hold (true); }
    void mouseDrag (const juce::MouseEvent& e) override { if (e.getDistanceFromDragStart() > 12) hold (false); }
    void mouseUp (const juce::MouseEvent&) override { hold (false); }
    void parentHierarchyChanged() override
    {
        // the card's own head counts as the empty bar too (not its title: that opens the colour picker)
        auto* c = findParentComponentOfClass<ModuleComponent>();
        if (c == card.getComponent()) return;
        if (card != nullptr) card->removeMouseListener (&onCard);
        card = c;
        if (c == nullptr) return;
        c->addMouseListener (&onCard, false);
        wearOutside();
    }

private:
    static constexpr int kBar = 38, kPads = 34;

    //---- red or green: three seconds on the empty bar
    void hold (bool on)
    {
        pressed = on ? juce::Time::getMillisecondCounter() : 0;
        if (held > 0.0f) { held = 0.0f; repaint (0, 0, getWidth(), 4); }
        startTimerHz (on ? 30 : 5);
    }
    void holding()
    {
        if (pressed == 0) return;
        held = juce::jlimit (0.0f, 1.0f, (float) (juce::Time::getMillisecondCounter() - pressed) / 3000.0f);
        repaint (0, 0, getWidth(), 4);
        if (held < 1.0f) return;
        hold (false);
        canvas.green = ! canvas.green;
        wear();
        wearOutside();
        repaint();
    }
    // the card around it and its cables go along - unless it was given a colour of its own
    void wearOutside()
    {
        if (card == nullptr) return;
        auto* window = card->findParentComponentOfClass<juce::AudioProcessorEditor>();
        auto* patch = window != nullptr ? dynamic_cast<AquanodeModularAudioProcessor*> (window->getAudioProcessor()) : nullptr;
        auto* i = patch != nullptr ? patch->getInstance (card->getInstanceId()) : nullptr;
        const juce::Colour leaf { 0xff2c8f6b }, want = canvas.green ? leaf : juce::Colour();
        if (i == nullptr || i->descriptor().typeId != "plugin.nordic.canvas" || i->customColour == want || ! (i->customColour.isTransparent() || i->customColour == leaf)) return;
        i->customColour = want;
        if (auto* around = card->findParentComponentOfClass<PatchCanvas>()) around->repaint();
        card->repaint();
    }
    void wear()
    {
        add.band = canvas.band();
        cloth.band = canvas.band();
        for (auto* p : pads) p->band = canvas.band();
    }
    struct OnCard final : juce::MouseListener
    {
        explicit OnCard (CanvasEditor& o) : owner (o) {}
        void mouseDown (const juce::MouseEvent& e) override
        {
            auto* c = owner.card.getComponent();
            if (c != nullptr && e.eventComponent == c && ! c->titleArea().contains (e.getPosition()) && e.y < c->getLocalPoint (&owner, juce::Point<int>()).y) owner.hold (true);
        }
        void mouseDrag (const juce::MouseEvent& e) override { owner.mouseDrag (e); }
        void mouseUp (const juce::MouseEvent&) override { owner.hold (false); }
        CanvasEditor& owner;
    };
    NordicVariationsModule* variations() const
    {
        for (const int id : canvas.getModuleIds())
            if (const auto* i = canvas.getInstance (id))
                if (auto* v = dynamic_cast<NordicVariationsModule*> (i->dsp.get())) return v;
        return nullptr;
    }

    // everything anew: another patch came in
    void seen()
    {
        canvas.tidy();
        sheet.rebuild();
        sheet.fitAll();
        canvas.uiFitOnOpen = false;
        refresh();
        repaint();
    }
    void changeListenerCallback (juce::ChangeBroadcaster*) override
    {
        if (keepView) { keepView = false; canvas.tidy(); sheet.rebuild(); refresh(); repaint(); }     // (an undo: the view stays)
        else seen();
    }

    void refresh()
    {
        const auto* v = variations();
        for (int i = 0; i < pads.size(); ++i)
        {
            pads[i]->setEnabled (v != nullptr);
            pads[i]->setToggleState (v != nullptr && v->current() == i, juce::dontSendNotification);
        }
        cloth.setToggleState (canvas.cloth.on, juce::dontSendNotification);
        undo.setEnabled (canvas.canUndoPatch());
        redo.setEnabled (canvas.canRedoPatch());
        remove.setEnabled (! sheet.getSelection().empty());
    }
    void timerCallback() override
    {
        holding();
        if (pressed != 0) return;
        canvas.historyTick();
        refresh();
        if (canvas.patchName != shownName) { shownName = canvas.patchName; repaint (name); }
        const auto n = (int) canvas.getModuleIds().size() * 1000 + (int) canvas.getCables().size();
        if (n != wired) { wired = n; if (canvas.tidy()) sheet.repaint(); }
    }

    //---- the finished sounds: a bank's by kind, or one after the other
    void showPresets()
    {
        juce::PopupMenu menu;
        menu.setLookAndFeel (&nordic::lookAndFeel());
        const auto& banks = presetBanks();
        for (int b = 0; b < (int) banks.size(); ++b)
        {
            juce::PopupMenu whole, group;
            juce::String last;
            const auto& sounds = banks[(size_t) b].sounds;
            for (int i = 0; i <= (int) sounds.size(); ++i)
            {
                if (group.getNumItems() > 0 && (i == (int) sounds.size() || sounds[(size_t) i].group != last))
                {
                    (banks.size() > 1 ? whole : menu).addSubMenu (last, group);
                    group.clear();
                }
                if (i == (int) sounds.size()) break;
                last = sounds[(size_t) i].group;
                group.addItem (1 + b * 10000 + i, sounds[(size_t) i].name, true, b == canvas.shownBank && i == canvas.shownSound);
            }
            if (banks.size() > 1) menu.addSubMenu (banks[(size_t) b].name, whole);
        }
        juce::Component::SafePointer<CanvasEditor> safe (this);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (shelf), [safe] (int id)
        {
            if (safe != nullptr && id > 0 && safe->canvas.preset ((id - 1) / 10000, (id - 1) % 10000)) safe->seen();
        });
    }
    void step (int by)
    {
        const int n = (int) presetBanks()[(size_t) canvas.shownBank].sounds.size();
        const int to = canvas.shownSound < 0 ? (by > 0 ? 0 : n - 1) : (canvas.shownSound + by + n) % n;
        if (canvas.preset (canvas.shownBank, to)) seen();
    }

    //---- the list of modules, by kind
    void showModules()
    {
        static constexpr Group order[] = { Group::Osc, Group::Filter, Group::Env, Group::Lfo, Group::Mixer, Group::Level, Group::Shaper, Group::Effect, Group::Delay, Group::Seq, Group::Random, Group::Note, Group::Logic, Group::Switch, Group::InOut, Group::Patch };
        juce::PopupMenu menu;
        menu.setLookAndFeel (&nordic::lookAndFeel());
        for (const auto group : order)
        {
            juce::PopupMenu sub;
            std::vector<std::pair<juce::String, int>> list;
            for (size_t i = 0; i < specs().size(); ++i)
                if (const auto& s = specs()[i]; s.group == group && s.type < 1005) list.push_back ({ s.title, (int) i + 1 });
            std::sort (list.begin(), list.end());
            for (const auto& [title, id] : list) sub.addItem (id, title);
            menu.addSubMenu (groupTitle (group), sub);
        }
        juce::Component::SafePointer<CanvasEditor> safe (this);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (add), [safe] (int id)
        {
            if (safe == nullptr || id < 1 || id > (int) specs().size()) return;
            const auto& s = specs()[(size_t) id - 1];
            const auto middle = safe->sheet.screenToWorld ({ 0.5f * (float) safe->sheet.getWidth(), 0.4f * (float) safe->sheet.getHeight() });
            const int made = safe->canvas.addModule ("plugin.nordic." + juce::String (s.id), { juce::roundToInt (middle.x) - 130, juce::roundToInt (middle.y) - 80 });
            safe->canvas.tidy();
            safe->sheet.rebuild();
            safe->sheet.selectModule (made);
            safe->refresh();
        });
    }

    static void tell (juce::MessageBoxIconType icon, const juce::String& title, const juce::String& text) { juce::AlertWindow::showMessageBoxAsync (icon, title, text); }

    //---- .pch2 in
    void openFile()
    {
       #if JUCE_ANDROID
        const juce::String patterns { "*" };             // (Android knows .pch2 by no type at all: the contents decide)
       #else
        const juce::String patterns { "*.pch2;*.aqua" };
       #endif
        chooser = std::make_unique<juce::FileChooser> ("Open a .pch2 patch", juce::File(), patterns);
        juce::Component::SafePointer<CanvasEditor> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe] (const juce::FileChooser& fc)
        {
            const auto url = fc.getURLResult();
            if (safe == nullptr || url.isEmpty()) return;
            juce::MemoryBlock data;
            auto problem = aqp::files::readDocument (url, data);
            auto title = nameOf (url);
            if (problem.isEmpty() && safe->canvas.open (data, title, problem))
            {
                safe->canvas.shownSound = -1;
                safe->seen();
                if (! lastReport().isEmpty()) tell (juce::MessageBoxIconType::InfoIcon, title, lastReport().joinIntoString ("\n"));
                return;
            }
            tell (juce::MessageBoxIconType::WarningIcon, "Nordic Canvas", "Could not open " + (title.isNotEmpty() ? title : juce::String ("the file")) + ": " + problem + ".");
        });
    }

    static juce::String nameOf (const juce::URL& url)
    {
        juce::String n;
       #if JUCE_ANDROID
        if (auto doc = juce::AndroidDocument::fromDocument (url); doc.hasValue()) n = doc.getInfo().getName();
       #endif
        if (n.isEmpty()) n = url.isLocalFile() ? url.getLocalFile().getFileName() : juce::URL::removeEscapeChars (url.toString (false)).fromLastOccurrenceOf ("/", false, false).fromLastOccurrenceOf (":", false, false);
        for (const auto* ext : { ".pch2", ".aqua" }) if (n.endsWithIgnoreCase (ext)) n = n.dropLastCharacters ((int) std::strlen (ext));
        return n;
    }

    //---- ... and out
    void saveFile()
    {
        juce::MemoryBlock data;
        juce::StringArray left;
        juce::String problem;
        canvas.tidy();
        if (! canvas.save (data, left, problem)) { tell (juce::MessageBoxIconType::WarningIcon, "Nordic Canvas", "This cannot be a .pch2 file: " + problem + "."); return; }
        auto base = juce::File::createLegalFileName (canvas.patchName.trim());
        if (base.isEmpty()) base = "Nordic Patch";
        chooser = std::make_unique<juce::FileChooser> ("Save as .pch2", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (base + ".pch2"), "*.pch2");
        juce::Component::SafePointer<CanvasEditor> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting, [safe, data, left] (const juce::FileChooser& fc)
        {
            auto url = fc.getURLResult();
            if (safe == nullptr || url.isEmpty()) return;
            if (url.isLocalFile() && ! url.getLocalFile().hasFileExtension ("pch2")) url = juce::URL (url.getLocalFile().withFileExtension ("pch2"));
            const auto wrong = aqp::files::writeDocument (url, data.getData(), data.getSize());
           #if JUCE_ANDROID
            if (wrong.isEmpty())
                if (auto doc = juce::AndroidDocument::fromDocument (url); doc.hasValue())
                    if (const auto n = doc.getInfo().getName(); n.isNotEmpty() && ! n.endsWithIgnoreCase (".pch2")) doc.renameTo (n + ".pch2");
           #endif
            if (wrong.isNotEmpty()) { tell (juce::MessageBoxIconType::WarningIcon, "Nordic Canvas", "The patch could not be saved: " + wrong + "."); return; }
            if (const auto n = nameOf (url); n.isNotEmpty()) { safe->canvas.patchName = n; safe->repaint(); }
            if (! left.isEmpty()) tell (juce::MessageBoxIconType::InfoIcon, "Saved, without:", left.joinIntoString ("\n"));
        });
    }

    CanvasProcessor& canvas;
    Sheet sheet;
    FlatButton add { "Add Module" }, shelf { "Presets" }, back { "<" }, next { ">" }, load { "Load" }, store { "Save" }, blank { "New" }, remove { "Delete" }, undo { "Undo" }, redo { "Redo" }, fit { "Fit" }, cloth { "Aquanode Background Mode" };
    OnCard onCard { *this };
    juce::Component::SafePointer<ModuleComponent> card;
    juce::uint32 pressed { 0 };
    float held { 0.0f };
    juce::OwnedArray<FlatButton> pads;
    juce::Rectangle<int> name, words;
    juce::ComponentBoundsConstrainer limits;
    std::unique_ptr<juce::ResizableCornerComponent> corner;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String shownName;
    int wired { -1 };
    bool keepView { false };
};
} // namespace

juce::AudioProcessorEditor* CanvasProcessor::createEditor() { return new CanvasEditor (*this); }

//==============================================================================
// Its modules in the patch around it: the card's Patch button
//==============================================================================
namespace
{
plugins::PatchPorts spread (AquanodeModularAudioProcessor& patch, juce::AudioProcessor& original, juce::Point<int> origin)
{
    plugins::PatchPorts ports;
    auto* c = dynamic_cast<CanvasProcessor*> (&original);
    if (c == nullptr) return ports;
    c->tidy();
    const int hidden = c->hiddenOut(), hiddenIn = c->hiddenIn();
    juce::Point<int> corner { std::numeric_limits<int>::max(), std::numeric_limits<int>::max() };
    for (const int id : c->getModuleIds())
        if (const auto* i = c->getInstance (id); i != nullptr && id != hidden && id != hiddenIn) corner = { juce::jmin (corner.x, i->position.x), juce::jmin (corner.y, i->position.y) };
    std::map<int, int> now;
    for (const int id : c->getModuleIds())
    {
        const auto* from = c->getInstance (id);
        if (from == nullptr || id == hidden || id == hiddenIn) continue;
        const int made = patch.addModule (from->descriptor().typeId, origin + from->position - corner);
        auto* to = patch.getInstance (made);
        if (to == nullptr) continue;
        now[id] = made;
        for (const auto& p : from->descriptor().params) to->dsp->setParameter (p.id, from->dsp->getParameter (p.id));
    }
    // what Variations and the Mutator keep names modules by their number: the new ones
    for (const auto& [was, is] : now)
        if (auto text = c->getInstance (was)->dsp->saveCustomState(); text.isNotEmpty())
            patch.getInstance (is)->dsp->loadCustomState (renumbered (text, now));
    for (const auto& w : c->getCables())
    {
        const auto a = now.find (w.fromModule), b = now.find (w.toModule);
        if (w.fromModule == hiddenIn && b != now.end()) ports.audioIn.push_back ({ b->second, w.toSocket });
        if (a == now.end()) continue;
        if (w.toModule == hidden) ports.audioOut.push_back ({ a->second, w.fromSocket });
        else if (b != now.end()) patch.addCable (a->second, w.fromSocket, b->second, w.toSocket);
    }
    for (const auto& w : c->getParamCables())
    {
        const auto a = now.find (w.fromModule), b = now.find (w.toModule);
        if (a == now.end() || b == now.end() || ! patch.addParamCable (a->second, w.fromSocket, b->second, w.paramId, w.depth)) continue;
        patch.setParamCableBipolar ((int) patch.getParamCables().size() - 1, w.bipolar);
    }
    ports.name = c->patchName;
    patch.routingChanged();
    return ports;
}

juce::AudioProcessor* createCanvas() { return new CanvasProcessor(); }

const plugins::HostedSpec& canvasSpec()
{
    static const plugins::HostedSpec s = [] { auto x = plugins::baseSpec ("nordic.canvas"); x.create = [] { return createCanvas(); }; return x; }();
    return s;
}
const bool canvasCreator = plugins::registerCreate ("nordic.canvas", [] { return createCanvas(); });
const bool canvasPatch = plugins::registerPatchVersion ("nordic.canvas", spread, [] (juce::AudioProcessor& p, const juce::File& f)
{
    juce::MemoryBlock data;
    juce::String problem;
    auto* c = dynamic_cast<CanvasProcessor*> (&p);
    return c != nullptr && f.loadFileAsData (data) && c->open (data, f.getFileNameWithoutExtension(), problem);
});

// Random Plugin Preset and the Random Preset Cloud: a new sound of the generator's, in a Canvas
const bool canvasRandom = plugins::randompreset::registerSource ([]
{
    plugins::randompreset::Source s;
    s.pluginId = "nordic.canvas";
    s.name = "Nordic";
    s.lists = [] { plugins::randompreset::Lists l; l.kinds = presetKinds(); return l; };
    s.roll = [] (juce::AudioProcessor& p, int kind, int, int, juce::uint32 seed) -> juce::String
    {
        auto* c = dynamic_cast<CanvasProcessor*> (&p);
        if (c == nullptr) return {};
        return c->roll (kind, seed);
    };
    s.presetExtension = "pch2";
    s.presetData = [] (juce::AudioProcessor& p, const juce::String&, juce::MemoryBlock& out)
    {
        juce::StringArray left;
        juce::String problem;
        auto* c = dynamic_cast<CanvasProcessor*> (&p);
        return c != nullptr && c->save (out, left, problem);
    };
    return s;
}());
} // namespace
} // namespace nordic

class NordicCanvasModule final : public plugins::HostedPluginModule
{
public:
    NordicCanvasModule() : HostedPluginModule (nordic::canvasSpec()) {}
};
static ModuleDescriptor nordicCanvasDescriptor()
{
    auto d = plugins::makeHostedDescriptor (nordic::canvasSpec());
    d.searchKeywords = "nordic modular pch2 patch canvas open save load";
    return d;
}
AQUANODE_REGISTER_MODULE (NordicCanvasModule, nordicCanvasDescriptor)
