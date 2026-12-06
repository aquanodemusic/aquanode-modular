// Aquanode Modular - Additive Wavetable (7.5.0): the editor on the card - the tables A B C D, a frame's
// partials to draw (and the Region, and which table each partial plays from), the frames as a
// landscape, the waveform at Position, and the partials of the last note where they sound
#include "AdditiveWavetableModule.h"
#include "../../Shared/MetalLook.h"

using namespace aquanode;
using namespace aquanode::addwt;

namespace
{
    namespace mt = aquanode::metal;
    // (7.5.0, Aquatique's look) each table's glow on the glass: white-blue, amber, green, pink
    const juce::Colour kTableColour[kNumTables] = { mt::tint (0), mt::tint (1), mt::tint (2), mt::tint (3) };
    const char* const kTableNames[kNumTables] = { "A", "B", "C", "D" };
    constexpr float kFloorDb = -60.0f;

    inline float toDb01 (float a)   // 0 (-60 dB or silent) .. 1 (0 dB)
    {
        if (a <= 1.0e-6f) return 0.0f;
        return juce::jlimit (0.0f, 1.0f, (20.0f * std::log10 (a) - kFloorDb) / -kFloorDb);
    }

    struct SineTable
    {
        static constexpr int kSize = 2048;
        float t[kSize];
        SineTable() { for (int i = 0; i < kSize; ++i) t[i] = (float) std::sin (6.283185307179586 * i / kSize); }
    };
    const SineTable& sines() { static const SineTable s; return s; }

    juce::String noteName (float note)
    {
        static const char* const names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        const int n = juce::roundToInt (note);
        return juce::String (names[((n % 12) + 12) % 12]) + juce::String (n / 12 - 1);
    }

    class AddWtEditor final : public juce::Component, private juce::Timer
    {
    public:
        explicit AddWtEditor (AdditiveWavetableModule& m) : module (&m)
        {
            // a card just opened shows the frame Position plays (of the table being edited)
            if (! m.editFramePicked)
            {
                const int f = m.editSet().t[(size_t) juce::jlimit (0, kNumTables - 1, m.editTable)].frames;
                m.editFrame = juce::jlimit (0, f - 1, juce::roundToInt (m.getParameter ("position") * 0.01f * (float) (f - 1)));
            }
            startTimerHz (25);
        }

        void paint (juce::Graphics& g) override
        {
            auto* m = mod();
            if (m == nullptr) return;
            const auto& set = m->editSet();
            const int et = juce::jlimit (0, kNumTables - 1, m->editTable);
            const auto& table = set.t[(size_t) et];
            const int n = partialCount ((int) std::lround (m->getParameter ("partials")));
            m->editFrame = juce::jlimit (0, table.frames - 1, m->editFrame);

            // the silver plate (brushed once for this size)
            if (plate.isNull() || plate.getWidth() != getWidth() || plate.getHeight() != getHeight())
            {
                plate = juce::Image (juce::Image::ARGB, juce::jmax (1, getWidth()), juce::jmax (1, getHeight()), true);
                juce::Graphics pg (plate);
                mt::plate (pg, getLocalBounds().toFloat().reduced (1.0f), {}, 7);
            }
            g.drawImageAt (plate, 0, 0);
            g.setFont (juce::FontOptions (10.5f));
            paintChips (g, *m);
            paintFrames (g, *m, table);
            paintBars (g, *m, set, table, n);
            paintLandscape (g, *m, table, n);
            paintWave (g, *m, set, n);
            paintLive (g, *m, set);
            if (help) paintHelp (g);
        }

        void resized() override { landscape = {}; }

        //=== the mouse ====================================================================
        void mouseDown (const juce::MouseEvent& e) override
        {
            auto* m = mod();
            if (m == nullptr) return;
            const auto p = e.getPosition();
            if (help) { help = false; repaint(); return; }   // (the help: any tap closes it)
            for (int c = 0; c < kNumChips; ++c)
                if (chip (c).contains (p)) { press (*m, c); return; }
            if (frameArea().contains (p)) { pickFrame (*m, e.position.x); return; }
            if (barsArea().contains (p) || (m->editMode == 2 && assignArea().contains (p)))
            {
                dragging = true;
                lastPartial = -1;
                anchor = partialAt (*m, e.position.x);
                if (m->editMode != 1) m->beginEdit();
                dragTo (*m, e.position);
            }
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            auto* m = mod();
            if (m == nullptr) return;
            if (frameArea().contains (e.getMouseDownPosition())) { pickFrame (*m, e.position.x); return; }
            if (dragging) dragTo (*m, e.position);
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            if (auto* m = mod(); m != nullptr && dragging) m->publish();
            dragging = false;
        }

    private:
        AdditiveWavetableModule* mod() const { return dynamic_cast<AdditiveWavetableModule*> (module.get()); }

        //=== the layout ===================================================================
        // (7.5.0) Presets | the tables | what a drag on the partials does | making a table | help
        enum Chip { cPresets = 0, cA, cB, cC, cD, cDraw, cRegion, cAssign, cRoll, cBuiltIn, cTools, cHelp, kNumChips };
        juce::Rectangle<int> chip (int c) const
        {
            static const int widths[kNumChips] = { 62, 28, 28, 28, 28, 46, 54, 54, 44, 46, 50, 26 };
            int x = 6;
            for (int i = 0; i < c; ++i) x += widths[i] + (i == cPresets || i == cD || i == cAssign || i == cTools ? 10 : 2);
            return { x, 6, widths[c], 20 };
        }
        static int tableOfChip (int c) { return c - cA; }
        juce::Rectangle<int> frameArea() const { return { 6, 30, getWidth() - 12, 14 }; }
        juce::Rectangle<int> barsArea() const { return { 6, 48, getWidth() - 12, 140 }; }
        juce::Rectangle<int> assignArea() const { return { 6, 191, getWidth() - 12, 8 }; }
        juce::Rectangle<int> lowerArea() const { return { 6, 204, getWidth() - 12, juce::jmax (40, getHeight() - 210) }; }
        juce::Rectangle<int> landscapeArea() const { auto r = lowerArea(); return r.removeFromLeft ((int) (r.getWidth() * 0.55f)).withTrimmedRight (4); }
        juce::Rectangle<int> waveArea() const { auto r = lowerArea(); r.removeFromLeft ((int) (r.getWidth() * 0.55f)); return r.removeFromTop (r.getHeight() / 2 - 2); }
        juce::Rectangle<int> liveArea() const { auto r = lowerArea(); r.removeFromLeft ((int) (r.getWidth() * 0.55f)); return r.removeFromBottom (r.getHeight() / 2 - 2); }

        int partialAt (AdditiveWavetableModule& m, float x) const
        {
            const int n = partialCount ((int) std::lround (m.getParameter ("partials")));
            const auto r = barsArea().toFloat();
            return juce::jlimit (0, n - 1, (int) ((x - r.getX()) * (float) n / juce::jmax (1.0f, r.getWidth())));
        }

        //=== the chips ====================================================================
        void paintChips (juce::Graphics& g, AdditiveWavetableModule& m)
        {
            const juce::String labels[kNumChips] = { "Presets", "A", "B", "C", "D", "Draw", "Region", "Assign", "New",
                                                     "Load", "Tools", "?" };
            for (int c = 0; c < kNumChips; ++c)
            {
                bool lit = false;
                juce::Colour colour = mt::accent;
                const bool isTable = c >= cA && c <= cD;
                if (isTable) { lit = m.editTable == tableOfChip (c); colour = kTableColour[tableOfChip (c)]; }
                else if (c >= cDraw && c <= cAssign) lit = m.editMode == c - cDraw;
                else if (c == cHelp) lit = help;
                mt::button (g, chip (c).toFloat(), labels[c], lit, false, false, true, colour, 11.0f);
                if (isTable && ! lit)
                {
                    const auto r = chip (c).toFloat();
                    g.setColour (kTableColour[tableOfChip (c)].withAlpha (0.9f));
                    g.fillRect (r.getX() + 5.0f, r.getBottom() - 4.0f, r.getWidth() - 10.0f, 1.5f);
                }
            }
            // the preset (or table A's name) beside the chips, while there is room
            const int x0 = chip (kNumChips - 1).getRight() + 8;
            if (getWidth() - 8 - x0 > 30)
                mt::engraved (g, m.currentPreset, juce::Rectangle<int> (x0, 6, getWidth() - 8 - x0, 20).toFloat(),
                              juce::Justification::centredRight, 10.0f);
        }

        void press (AdditiveWavetableModule& m, int c)
        {
            if (c >= cA && c <= cD)
            {
                const int t = tableOfChip (c);
                m.editTable = t;
                m.editFrame = juce::jlimit (0, m.editSet().t[(size_t) t].frames - 1, m.editFrame);
                landscape = {};
            }
            else if (c >= cDraw && c <= cAssign) m.editMode = c - cDraw;
            else if (c == cPresets) presetsMenu (m);
            else if (c == cRoll) rollMenu (m);
            else if (c == cBuiltIn) builtInMenu (m);
            else if (c == cTools) toolsMenu (m);
            else if (c == cHelp) help = ! help;
            repaint();
        }

        juce::PopupMenu::Options menuAt (int c)
        {
            return juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (chip (c)));
        }

        // (7.5.0) the presets, by category: the tables, the assignment and the knobs together
        void presetsMenu (AdditiveWavetableModule& m)
        {
            juce::PopupMenu menu;
            menu.addSectionHeader ("Presets - the tables and the knobs (Undo in Tools brings the tables back)");
            juce::StringArray cats;
            for (int i = 0; i < AdditiveWavetableModule::numPresets(); ++i)
                cats.addIfNotAlreadyThere (AdditiveWavetableModule::presetCategory (i));
            for (const auto& cat : cats)
            {
                juce::PopupMenu sub;
                for (int i = 0; i < AdditiveWavetableModule::numPresets(); ++i)
                    if (AdditiveWavetableModule::presetCategory (i) == cat)
                        sub.addItem (1 + i, AdditiveWavetableModule::presetName (i), true, m.currentPreset == AdditiveWavetableModule::presetName (i));
                menu.addSubMenu (cat, sub);
            }
            juce::Component::SafePointer<AddWtEditor> self (this);
            menu.showMenuAsync (menuAt (cPresets), [self] (int r)
            {
                if (self == nullptr || r <= 0) return;
                if (auto* mm = self->mod())
                {
                    mm->applyPreset (r - 1);
                    self->landscape = {};
                    self->repaint();
                }
            });
        }

        void rollMenu (AdditiveWavetableModule& m)
        {
            juce::PopupMenu menu;
            const bool bass = m.styleSet == 1;
            menu.addSectionHeader ("A new table in " + juce::String (kTableNames[m.editTable]) + " - a new one of the kind each time"
                                   + (bass ? juce::String (" (the Bass set)") : juce::String()));
            menu.addItem (1, "Any kind");
            menu.addSeparator();
            const auto names = styleNames (bass);
            for (int i = 0; i < names.size(); ++i)
                menu.addItem (100 + i, names[i]);
            menu.addSeparator();
            menu.addItem (2, bass ? "Show the Sounds (pads, keys, sweeps ...)" : "Show the Bass set (growls, reeses, wobbles ...)");
            juce::Component::SafePointer<AddWtEditor> self (this);
            menu.showMenuAsync (menuAt (cRoll), [self] (int r)
            {
                if (self == nullptr || r <= 0) return;
                auto* mm = self->mod();
                if (mm == nullptr) return;
                if (r == 2) mm->styleSet = 1 - mm->styleSet;
                else mm->roll (r == 1 ? -1 : r - 100);
                self->landscape = {};
                self->repaint();
            });
        }

        void builtInMenu (AdditiveWavetableModule& m)
        {
            // (7.5.0) a table from a synth that makes wavetables, or from a file: every frame measured
            // by the FFT, its harmonics laid on the partials (as many as Partials is set to)
            juce::PopupMenu menu;
            menu.addSectionHeader ("Into Table " + juce::String (kTableNames[m.editTable]) + " - from a synth");
            addSynthTablesMenu (menu, 1);
            menu.addSeparator();
            menu.addSectionHeader ("From a file");
            menu.addItem (9001, "A Wavetable File (frames of 2048)...");
            menu.addItem (9002, "A Sound, Resynthesized (its pitch found)...");
            menu.addItem (9003, "A Wavetable File, Its Shape as the Spectrum...");
            juce::Component::SafePointer<AddWtEditor> self (this);
            menu.showMenuAsync (menuAt (cBuiltIn), [self] (int r)
            {
                if (self == nullptr || r <= 0) return;
                auto* mm = self->mod();
                if (mm == nullptr) return;
                if (r >= 9001)
                {
                    const int frames = mm->editSet().t[(size_t) mm->editTable].frames;
                    juce::WeakReference<SynthModule> weak (mm);
                    auto done = [weak, self] (Table t)
                    {
                        if (auto* m2 = dynamic_cast<AdditiveWavetableModule*> (weak.get()))
                        {
                            m2->loadTable (std::move (t));
                            if (self != nullptr) { self->landscape = {}; self->repaint(); }
                        }
                    };
                    if (r == 9003) chooseShape (partialCount ((int) std::lround (mm->getParameter ("partials"))), done);
                    else           chooseAudio (r == 9001, frames > 2 ? frames : 32, done);
                    return;
                }
                Table t;
                if (tableFromSynthMenu (r, 1, t, (juce::uint32) juce::Random::getSystemRandom().nextInt (1 << 30)))
                {
                    mm->loadTable (std::move (t));
                    self->landscape = {};
                    self->repaint();
                }
            });
        }

        void toolsMenu (AdditiveWavetableModule& m)
        {
            juce::PopupMenu menu;
            menu.addSectionHeader ("Table " + juce::String (kTableNames[m.editTable]));
            menu.addItem (500, "Undo the Last Change", m.canUndo());
            menu.addSeparator();
            for (int t = 0; t < toolNumTools; ++t)
            {
                menu.addItem (1 + t, toolName (t));
                if (t == toolRandomizeRegion || t == toolNormalize) menu.addSeparator();
            }
            juce::PopupMenu frames, copyTo, assign;
            for (int f : { 1, 2, 4, 8, 16, 32, 64 })
                frames.addItem (200 + f, juce::String (f) + (f == 1 ? " frame" : " frames"), true, m.editSet().t[(size_t) m.editTable].frames == f);
            for (int t = 0; t < kNumTables; ++t)
                if (t != m.editTable) copyTo.addItem (300 + t, "Table " + juce::String (kTableNames[t]));
            const juce::String me (kTableNames[m.editTable]);
            assign.addItem (400, "All on " + me);
            assign.addItem (401, "Odd on A, Even on B");
            assign.addItem (402, "The Region on " + me);
            assign.addItem (403, "Below / In / Above the Region: A / B / C");
            assign.addItem (404, "A B C D in Turn");
            assign.addItem (405, "Octave Bands: A B C D Upward");
            menu.addSeparator();
            menu.addSubMenu ("Frames", frames);
            menu.addSubMenu ("Copy the Table to", copyTo);
            menu.addSubMenu ("Assign the Partials", assign);
            juce::Component::SafePointer<AddWtEditor> self (this);
            menu.showMenuAsync (menuAt (cTools), [self] (int r)
            {
                if (self == nullptr || r <= 0) return;
                auto* mm = self->mod();
                if (mm == nullptr) return;
                if (r == 500) mm->undo();
                else if (r >= 400) mm->assignPreset (r - 400);
                else if (r >= 300) mm->copyTable (mm->editTable, r - 300);
                else if (r >= 200) mm->setFrames (r - 200);
                else mm->applyTool (r - 1);
                self->landscape = {};
                self->repaint();
            });
        }

        //=== the frames ===================================================================
        void paintFrames (juce::Graphics& g, AdditiveWavetableModule& m, const Table& table)
        {
            const auto r = frameArea().toFloat();
            mt::crtGlass (g, r, 2.5f);
            const int f = table.frames;
            const auto in = r.reduced (3.0f, 3.0f);
            const float w = in.getWidth() / (float) f;
            for (int i = 0; i < f; ++i)
            {
                const auto c = juce::Rectangle<float> (in.getX() + i * w, in.getY(), w, in.getHeight()).reduced (w > 6.0f ? 0.8f : 0.2f, 0.0f);
                g.setColour (i == m.editFrame ? kTableColour[m.editTable].withAlpha (0.9f) : mt::phosphor.withAlpha (0.16f));
                g.fillRect (c);
            }
            // where Position (and this table's offset) plays
            const float pos = juce::jlimit (0.0f, 1.0f, (m.getParameter ("position") + positionOffset (m)) * 0.01f);
            const float x = in.getX() + (f > 1 ? (pos * (f - 1) + 0.5f) * w : in.getWidth() * 0.5f);
            g.setColour (mt::accent.withAlpha (0.4f));
            g.fillRoundedRectangle (juce::Rectangle<float> (x - 3.5f, r.getY() + 1.0f, 7.0f, r.getHeight() - 2.0f), 2.0f);
            g.setColour (mt::phosphor);
            g.fillRoundedRectangle (juce::Rectangle<float> (x - 1.5f, r.getY() + 1.5f, 3.0f, r.getHeight() - 3.0f), 1.5f);
        }

        float positionOffset (AdditiveWavetableModule& m) const
        {
            static const char* const ids[kNumTables] = { nullptr, "posB", "posC", "posD" };
            return m.editTable == 0 ? 0.0f : m.getParameter (ids[m.editTable]);
        }

        void pickFrame (AdditiveWavetableModule& m, float x)
        {
            const int f = m.editSet().t[(size_t) m.editTable].frames;
            m.editFrame = juce::jlimit (0, f - 1, (int) (x * (float) f / juce::jmax (1.0f, (float) getWidth())));
            m.editFramePicked = true;
            repaint();
        }

        //=== the partials of the frame being edited =========================================
        void paintBars (juce::Graphics& g, AdditiveWavetableModule& m, const TableSet& set, const Table& table, int n)
        {
            const auto r = barsArea().toFloat();
            mt::crtGlass (g, r, 3.0f);
            // dB lines
            g.setColour (mt::phosphor.withAlpha (0.12f));
            for (int db = 12; db < 60; db += 12)
                g.drawHorizontalLine ((int) (r.getY() + r.getHeight() * db / 60.0f), r.getX(), r.getRight());

            // the Region
            const int lo = juce::jlimit (1, n, (int) std::lround (m.getParameter ("regionLo")));
            const int hi = juce::jlimit (lo, n, (int) std::lround (m.getParameter ("regionHi")));
            const float w = r.getWidth() / (float) n;
            if (lo > 1 || hi < n)
            {
                const auto reg = juce::Rectangle<float>::leftTopRightBottom (r.getX() + (lo - 1) * w, r.getY(), r.getX() + hi * w, r.getBottom());
                g.setColour (mt::phosphor.withAlpha (m.editMode == 1 ? 0.16f : 0.08f));
                g.fillRect (reg);
                g.setColour (mt::phosphor.withAlpha (0.6f));
                g.drawVerticalLine ((int) reg.getX(), r.getY(), r.getBottom());
                g.drawVerticalLine ((int) reg.getRight(), r.getY(), r.getBottom());
            }

            const float* a = table.frame (m.editFrame);
            const auto own = kTableColour[m.editTable];
            if (w >= 1.5f)
            {
                for (int i = 0; i < n; ++i)
                {
                    const float v = toDb01 (a[i]);
                    if (v <= 0.0f) continue;
                    const bool mine = set.assign[(size_t) i] == m.editTable;
                    const bool octave = (i & (i + 1)) == 0;
                    const float bh = v * (r.getHeight() - 6.0f);
                    const auto bar = juce::Rectangle<float> (r.getX() + i * w + (w > 4.0f ? 0.5f : 0.0f), r.getBottom() - bh - 3.0f,
                                                             juce::jmax (1.0f, w - (w > 4.0f ? 1.0f : 0.3f)), bh);
                    if (mine && w > 3.0f)
                    {
                        g.setColour (mt::accent.withAlpha (0.25f));
                        g.fillRect (bar.expanded (1.0f, 0.0f));
                    }
                    g.setColour ((octave ? own : own.withMultipliedBrightness (0.9f)).withAlpha (mine ? 0.95f : 0.28f));
                    g.fillRect (bar);
                }
            }
            else
            {
                // more partials than pixels: each pixel column its loudest partial
                const int cols = (int) r.getWidth();
                for (int px = 0; px < cols; ++px)
                {
                    const int i0 = px * n / cols, i1 = juce::jmax (i0 + 1, (px + 1) * n / cols);
                    float v = 0.0f;
                    bool mine = false;
                    for (int i = i0; i < i1; ++i) { v = juce::jmax (v, toDb01 (a[i])); mine = mine || set.assign[(size_t) i] == m.editTable; }
                    if (v <= 0.0f) continue;
                    g.setColour (own.withAlpha (mine ? 0.9f : 0.28f));
                    g.drawVerticalLine ((int) r.getX() + px, r.getBottom() - 3.0f - v * (r.getHeight() - 6.0f), r.getBottom() - 3.0f);
                }
            }

            // which table each partial plays from
            const auto ar = assignArea().toFloat();
            g.setColour (juce::Colour (0xff0a0f12));
            g.fillRoundedRectangle (ar.expanded (1.0f), 2.0f);
            const float aw = ar.getWidth() / (float) n;
            for (int i = 0; i < n; ++i)
            {
                g.setColour (kTableColour[set.assign[(size_t) i] & 3].withAlpha (0.85f));
                g.fillRect (ar.getX() + i * aw, ar.getY(), juce::jmax (1.0f, aw), ar.getHeight());
            }

            static const char* const modes[3] = { "draw the levels", "drag across the partials: the Region", "paint the partials onto the table" };
            mt::glowText (g, "Frame " + juce::String (m.editFrame + 1) + " / " + juce::String (table.frames) + "  -  " + modes[juce::jlimit (0, 2, m.editMode)]
                                 + ((lo > 1 || hi < n) ? "  -  Region " + juce::String (lo) + " .. " + juce::String (hi) : juce::String()),
                          r.reduced (6.0f, 3.0f), juce::Justification::topLeft, mt::phosphor.withAlpha (0.85f), 10.5f);
            mt::glowText (g, juce::String (n) + " partials", r.reduced (6.0f, 3.0f), juce::Justification::topRight, mt::phosphor.withAlpha (0.85f), 10.5f);
        }

        void dragTo (AdditiveWavetableModule& m, juce::Point<float> pos)
        {
            const int i = partialAt (m, pos.x);
            if (m.editMode == 1)
            {
                // the Region: from where the drag began to here
                m.setParameter ("regionLo", (float) (juce::jmin (anchor, i) + 1));
                m.setParameter ("regionHi", (float) (juce::jmax (anchor, i) + 1));
                repaint();
                return;
            }
            if (m.editMode == 2)
            {
                m.setAssign (lastPartial < 0 ? i : lastPartial, i, m.editTable);
                lastPartial = i;
                repaint();
                return;
            }
            // Draw: the level in dB from the top (0 dB) down to -60; the last few pixels: silent
            const auto r = barsArea().toFloat();
            const float y01 = juce::jlimit (0.0f, 1.0f, 1.0f - (pos.y - r.getY()) / juce::jmax (1.0f, r.getHeight() - 2.0f));
            const float level = y01 < 0.03f ? 0.0f : std::pow (10.0f, (kFloorDb + y01 * -kFloorDb) / 20.0f);
            if (lastPartial < 0 || lastPartial == i)
                m.setLevel (m.editTable, m.editFrame, i, level);
            else
            {
                // the partials a fast drag skipped, filled in on a line
                const int a = juce::jmin (lastPartial, i), b = juce::jmax (lastPartial, i);
                const float la = lastPartial < i ? lastLevel01 : y01, lb = lastPartial < i ? y01 : lastLevel01;
                for (int k = a; k <= b; ++k)
                {
                    const float t = (float) (k - a) / (float) juce::jmax (1, b - a);
                    const float v = la + (lb - la) * t;
                    m.setLevel (m.editTable, m.editFrame, k, v < 0.03f ? 0.0f : std::pow (10.0f, (kFloorDb + v * -kFloorDb) / 20.0f));
                }
            }
            lastPartial = i;
            lastLevel01 = y01;
            landscape = {};
            repaint();
        }

        //=== the frames as a landscape (the table being edited) ===============================
        void paintLandscape (juce::Graphics& g, AdditiveWavetableModule& m, const Table& table, int n)
        {
            const auto area = landscapeArea();
            const int ver = m.version.load();
            if (landscape.isNull() || landscape.getWidth() != area.getWidth() || landscape.getHeight() != area.getHeight()
                || ver != drawnVersion || n != drawnPartials || m.editTable != drawnTable || m.editFrame != drawnFrame)
            {
                landscape = juce::Image (juce::Image::ARGB, juce::jmax (1, area.getWidth()), juce::jmax (1, area.getHeight()), true);
                juce::Graphics lg (landscape);
                renderLandscape (lg, m, table, n, landscape.getBounds().toFloat());
                drawnVersion = ver; drawnPartials = n; drawnTable = m.editTable; drawnFrame = m.editFrame;
            }
            g.drawImageAt (landscape, area.getX(), area.getY());

            // Position, on top: the frame it plays now (between two, a line between them)
            const float pos = juce::jlimit (0.0f, 1.0f, (m.getParameter ("position") + positionOffset (m)) * 0.01f);
            auto path = framePath (table, n, pos * (float) (table.frames - 1), area.toFloat(), true);
            mt::glowPath (g, path, mt::phosphor, 1.8f);
            mt::glowText (g, table.name + "  -  " + juce::String (table.frames) + " frames", area.toFloat().reduced (6.0f, 3.0f),
                          juce::Justification::topLeft, kTableColour[m.editTable].withAlpha (0.9f), 10.0f);
        }

        // a frame (fractional: the two around it in a line) as a line over the partials, on a log scale
        juce::Path framePath (const Table& table, int n, float frameX, juce::Rectangle<float> box, bool open) const
        {
            const int f = table.frames;
            const float depth = f > 1 ? frameX / (float) (f - 1) : 0.0f;
            const float dx = box.getWidth() * 0.22f, dy = box.getHeight() * 0.55f;
            // (as Aquatique stacks them: the first frame in front, low on the left, the last at the back)
            const float x0 = box.getX() + 3.0f + dx * depth, base = box.getBottom() - 4.0f - dy * depth;
            const float w = box.getWidth() - dx - 6.0f, h = box.getHeight() - dy - 6.0f;
            const int i0 = juce::jlimit (0, f - 1, (int) frameX), i1 = juce::jmin (f - 1, i0 + 1);
            const float fr = frameX - (float) i0;
            const float *a = table.frame (i0), *b = table.frame (i1);
            const float logN = std::log2 ((float) juce::jmax (2, n));
            auto level = [&] (int hh) { return toDb01 (a[hh - 1] + (b[hh - 1] - a[hh - 1]) * fr); };
            auto xOf = [&] (int hh) { return x0 + std::log2 ((float) hh) / logN * w; };
            juce::Path p;
            p.startNewSubPath (x0, base);
            // the low partials one point each (on the log scale they stand apart), then - where they
            // crowd closer than two pixels - the loudest of each two-pixel step
            int hh = 1;
            for (; hh <= n && (hh == n || xOf (hh + 1) - xOf (hh) >= 2.0f); ++hh)
                p.lineTo (xOf (hh), base - level (hh) * h);
            float x = hh <= n ? xOf (hh) : x0 + w;
            while (hh <= n)
            {
                float v = 0.0f;
                const float until = x + 2.0f;
                while (hh <= n && xOf (hh) < until) v = juce::jmax (v, level (hh++));
                p.lineTo (x, base - v * h);
                x = until;
            }
            p.lineTo (x0 + w, base);
            if (! open) p.closeSubPath();
            return p;
        }

        void renderLandscape (juce::Graphics& g, AdditiveWavetableModule& m, const Table& table, int n, juce::Rectangle<float> box)
        {
            mt::crtGlass (g, box, 3.0f);
            const auto col = kTableColour[m.editTable];
            const int f = table.frames;
            // back to front: the last frame at the back
            for (int i = f - 1; i >= 0; --i)
            {
                auto p = framePath (table, n, (float) i, box, false);
                // each frame hides the ones behind it (the glass's own colour under its line)
                const float depth = f > 1 ? (float) i / (float) (f - 1) : 0.0f;
                g.setColour (mt::crtEdge.interpolatedWith (mt::crtCentre, 0.55f - 0.35f * depth).withAlpha (0.92f));
                g.fillPath (p);
                const bool edited = i == m.editFrame;
                if (edited) mt::glowPath (g, p, col, 1.5f);
                else
                {
                    g.setColour (col.withAlpha (0.3f + 0.5f * (1.0f - depth)));
                    g.strokePath (p, juce::PathStrokeType (0.9f));
                }
            }
        }

        //=== the waveform at Position (what plays: each partial from its own table) ==========
        void paintWave (juce::Graphics& g, AdditiveWavetableModule& m, const TableSet& set, int n)
        {
            const auto r = waveArea().toFloat();
            mt::crtGlass (g, r, 3.0f);
            static const char* const offIds[kNumTables] = { nullptr, "posB", "posC", "posD" };
            const float pos = m.getParameter ("position") * 0.01f;
            float amp[kMaxPartials];
            for (int t = 0; t < kNumTables; ++t)
            {
                const auto& tb = set.t[(size_t) t];
                const float x = juce::jlimit (0.0f, 1.0f, pos + (t == 0 ? 0.0f : m.getParameter (offIds[t]) * 0.01f)) * (float) (tb.frames - 1);
                const int i0 = (int) x, i1 = juce::jmin (tb.frames - 1, i0 + 1);
                const float fr = x - (float) i0;
                const float *a = tb.frame (i0), *b = tb.frame (i1);
                for (int i = 0; i < n; ++i)
                    if ((set.assign[(size_t) i] & 3) == t) amp[i] = a[i] + (b[i] - a[i]) * fr;
            }
            const int phaseMode = (int) std::lround (m.getParameter ("phase"));
            constexpr int kPoints = 160;
            float y[kPoints] {};
            const auto& st = sines().t;
            for (int i = 0; i < n; ++i)
            {
                if (amp[i] <= 1.0e-5f) continue;
                const int h = i + 1;
                const int ph = phaseMode == 1 ? (int) ((double) h * h / (double) n * 1024.0) & 2047 : 0;   // (Spread: Newman's)
                for (int k = 0; k < kPoints; ++k)
                    y[k] += amp[i] * st[(ph + (int) ((juce::int64) h * k * 2048 / kPoints)) & 2047];
            }
            float peak = 1.0e-4f;
            for (float v : y) peak = juce::jmax (peak, std::abs (v));
            juce::Path p;
            for (int k = 0; k < kPoints; ++k)
            {
                const float px = r.getX() + 5.0f + (r.getWidth() - 10.0f) * k / (kPoints - 1.0f);
                const float py = r.getCentreY() - y[k] / peak * (r.getHeight() * 0.42f);
                if (k == 0) p.startNewSubPath (px, py); else p.lineTo (px, py);
            }
            g.setColour (mt::phosphor.withAlpha (0.14f));
            g.drawHorizontalLine ((int) r.getCentreY(), r.getX() + 3.0f, r.getRight() - 3.0f);
            mt::glowPath (g, p, mt::phosphor, 1.3f);
        }

        //=== the partials of the last note, where they sound ==================================
        void paintLive (juce::Graphics& g, AdditiveWavetableModule& m, const TableSet& set)
        {
            const auto r = liveArea().toFloat();
            mt::crtGlass (g, r, 3.0f);
            const double lo = std::log (20.0), hi = std::log (20000.0);
            auto xOf = [&] (double hz) { return r.getX() + 4.0f + (float) ((std::log (hz) - lo) / (hi - lo)) * (r.getWidth() - 8.0f); };
            const int count = juce::jlimit (0, kMaxPartials, m.snapCount.load (std::memory_order_relaxed));
            int sounding = 0;
            for (int i = 0; i < count; ++i)
            {
                const float a = m.snapAmp[(size_t) i].load (std::memory_order_relaxed);
                const float hz = m.snapHz[(size_t) i].load (std::memory_order_relaxed);
                if (a <= 1.0e-5f || hz < 20.0f || hz > 20000.0f) continue;
                ++sounding;
                const float v = toDb01 (a);
                g.setColour (kTableColour[set.assign[(size_t) i] & 3].withAlpha (0.45f + 0.55f * v));
                g.drawVerticalLine ((int) xOf (hz), r.getBottom() - 3.0f - v * (r.getHeight() - 15.0f), r.getBottom() - 3.0f);
            }
            const double nyq = m.currentSampleRate() * 0.5;
            if (nyq < 20000.0)
            {
                g.setColour (mt::phosphor.withAlpha (0.4f));
                g.drawVerticalLine ((int) xOf (nyq), r.getY() + 2.0f, r.getBottom() - 2.0f);
            }
            mt::glowText (g, noteName (m.lastNote.load()) + "  " + juce::String (sounding) + " sounding", r.reduced (6.0f, 2.0f),
                          juce::Justification::topLeft, mt::phosphor.withAlpha (0.85f), 9.5f);
        }

        //=== the help (the ? chip): every part named where it is ==============================
        void paintHelp (juce::Graphics& g)
        {
            g.setColour (juce::Colours::black.withAlpha (0.72f));
            g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), 7.0f);
            auto label = [&g] (juce::Rectangle<int> area, const juce::String& title, const juce::String& text)
            {
                const auto r = area.toFloat().reduced (1.0f);
                g.setColour (mt::accent.withAlpha (0.9f));
                g.drawRoundedRectangle (r, 4.0f, 1.2f);
                auto t = r.reduced (6.0f, 3.0f);
                g.setColour (mt::accent);
                g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
                g.drawFittedText (title, t.removeFromTop (14.0f).toNearestInt(), juce::Justification::topLeft, 1);
                g.setColour (juce::Colours::white.withAlpha (0.92f));
                g.setFont (juce::FontOptions (10.5f));
                g.drawFittedText (text, t.toNearestInt(), juce::Justification::topLeft, juce::jmax (1, (int) (t.getHeight() / 11.5f)), 0.85f);
            };
            const int w = getWidth() - 12;
            const int third = w / 3;
            // the chips, in three groups
            label ({ 6, 2, third - 2, 66 }, "Presets  /  A B C D",
                   "Presets: whole sounds (the tables and the knobs).  A B C D: the table you see and change here.");
            label ({ 6 + third, 2, third - 2, 66 }, "Draw  /  Region  /  Assign",
                   "What a drag on the bars does. Draw: paints levels. Region: picks the partials for the Region knobs. Assign: gives them to a table.");
            label ({ 6 + 2 * third, 2, w - 2 * third, 66 }, "New  /  Load  /  Tools",
                   "New: a fresh table of a kind (sounds or the bass set).  Load: from a synth, a wavetable or a sound.  Tools: change, copy, undo.");
            label ({ 6, 71, w, 40 }, "The frames (the strip at the top)",
                   "Tap one to see and draw it. Position moves through them, gliding every partial from frame to frame.");
            label ({ 6, 114, w, 84 }, "The partials (the bars)",
                   "Partial 1 (the note) at the left, up to the Partials count at the right; the height is its level. "
                   "The shaded span is the Region. The thin coloured line under the bars shows which table (A B C D) each partial plays from.");
            label (landscapeArea(), "All the frames", "The first frame in front, the last at the back.");
            label (waveArea(), "The wave", "The sound at Position, one cycle.");
            label (liveArea(), "What you hear", "The last note's partials where they sound (Hz), after the Region's changes.");
        }

        void timerCallback() override
        {
            if (auto* m = mod()) m->flushIfDirty();
            repaint();
        }

        juce::WeakReference<SynthModule> module;
        juce::Image landscape, plate;
        int drawnVersion { -1 }, drawnPartials { -1 }, drawnTable { -1 }, drawnFrame { -1 };
        bool dragging { false }, help { false };
        int anchor { 0 }, lastPartial { -1 };
        float lastLevel01 { 0.0f };
    };
}

std::unique_ptr<juce::Component> AdditiveWavetableModule::createExtraContentComponent()
{
    return std::make_unique<AddWtEditor> (*this);
}
