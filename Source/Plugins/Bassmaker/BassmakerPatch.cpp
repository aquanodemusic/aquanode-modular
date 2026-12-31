//==============================================================================
// Bassmaker - Patch version (7.6.1)
//
//   Arpeggiator --> Keys --(Pitch, Voice)--+--> Oscillators --> Filter --> Amplifier --> Output
//                                          |         ^            ^
//                                          +--> LFO -+------------+
//                                          +--> Envelope 2 -------+
//
// The same circuit as the panel's (Code/Engine.h, Code/Curves.h), cut where its own sections meet: the
// oscillators and the filter run twice as fast as the patch inside, as there. Keys decides what a note
// does - a voice of its own (Poly), or the one line that goes on (mono: the triggering, the glide) - and
// tells the others over its Voice Out: with it cabled they hand the sounding voice's state (phases,
// filter, envelopes) on to the next note. Without it they play every note on a voice of its own.
//
// Where the patch differs: the oscillators of a new note start with it instead of having run before, and
// the pitch bend of MPE fingers is the patch's.
//==============================================================================
#include "PluginBassmakerConfig.h"

namespace aqp_bassmaker
{
    #include "Code/PluginProcessor.h"
}

#include "../Host/PatchKit.h"

using namespace aquanode;
using namespace aquanode::plugins;

namespace
{
    namespace bm = aqp_bassmaker::bassmaker;
    namespace curve = aqp_bassmaker::bassmaker::curve;

    const juce::String kPlugin { "bassmaker" };
    constexpr float pi = 3.14159265358979f;
    constexpr int kControl = 16;

    ModuleDescriptor base (const char* id, const char* kind, ModuleSection section, int order)
    {
        ModuleDescriptor d;
        d.typeId = "plugin." + kPlugin + "." + id;
        d.displayName = kit::moduleName (kPlugin, kind);
        d.section = section;
        d.accent = kit::accentOf (kPlugin);
        d.sidebarOrder = 400 + order;
        return d;
    }

    // a knob of the panel's, under its own id
    ParamSpec knob (int p, int row, const char* label = nullptr)
    {
        const auto& i = bm::info (p);
        const juce::String name (label != nullptr ? label : i.label);
        switch (i.kind)
        {
            case bm::Kind::choice:
            {
                const auto choices = juce::StringArray::fromTokens (juce::CharPointer_UTF8 (i.choices), "|", "");
                return makeCombo (i.id, name, choices, (int) i.def, row, 2);
            }
            case bm::Kind::toggle:  return makeCombo (i.id, name, { "Off", "On" }, (int) i.def, row, 1);
            case bm::Kind::integer: return makeRotary (i.id, name, i.lo, i.hi, i.def, row, {}, false, 1.0f);
            default:                return makeRotary (i.id, name, i.lo, i.hi, i.def, row);
        }
    }

    //==========================================================================
    // What Keys tells the others about a voice, packed into one cable. A new number (serial) is a new event:
    // from: the voice whose state goes on in this one (none: its own); trigger: the envelopes start.
    struct VoiceWord
    {
        static constexpr int kNone = 31;
        int serial { 0 }, from { kNone };
        bool gate { false }, trigger { false }, accent { false }, silent { false }, choke { false };

        float pack() const
        {
            const int w = (serial << 10) | (from << 5) | (gate ? 16 : 0) | (trigger ? 8 : 0) | (accent ? 4 : 0) | (silent ? 2 : 0) | (choke ? 1 : 0);
            return (float) w * (1.0f / 131072.0f);
        }
        static VoiceWord unpack (float x)
        {
            const int w = juce::jlimit (0, 131071, (int) std::lround (x * 131072.0f));
            VoiceWord v;
            v.serial = w >> 10; v.from = (w >> 5) & 31;
            v.gate = (w & 16) != 0; v.trigger = (w & 8) != 0; v.accent = (w & 4) != 0; v.silent = (w & 2) != 0; v.choke = (w & 1) != 0;
            return v;
        }
    };

    // A module of the voice: State is what goes from one note to the next in a line. Voice In is its input 0.
    template <typename State>
    class VoiceModule : public SynthModule
    {
    public:
        VoiceMode voiceMode() const override { return VoiceMode::PerVoice; }
        void reset() override
        {
            for (auto& s : state) s = {};
            seen.fill (0); mine.fill ({});
            note.fill (60); velocity.fill (0.8f);
        }
        void prepare (double sr) override { SynthModule::prepare (sr); reset(); }
        void voiceReset (int v) override { state[(size_t) v] = {}; seen[(size_t) v] = 0; mine[(size_t) v] = {}; }
        void voiceNoteOn (int v, int n, bool) override
        {
            note[(size_t) v] = n;
            auto& m = mine[(size_t) v];
            m.gate = m.trigger = true;
            m.serial = (m.serial + 1) & 127;
        }
        void voiceVelocity (int v, float x) override { velocity[(size_t) v] = x; }
        void voiceNoteOff (int v) override { mine[(size_t) v].gate = false; }

    protected:
        struct Heard { VoiceWord word; bool isNew { false }; };

        Heard hear (int v, float cable)
        {
            Heard h;
            if (isInputConnected (0))
            {
                h.word = VoiceWord::unpack (cable);
                if (h.word.serial == 0) { h.word.silent = true; return h; }
                if (h.word.serial != seen[(size_t) v])
                {
                    seen[(size_t) v] = h.word.serial;
                    h.isNew = true;
                    if (h.word.from < kMaxVoices && h.word.from != v) state[(size_t) v] = state[(size_t) h.word.from];
                }
                return h;
            }
            h.word = mine[(size_t) v];
            h.isNew = h.word.trigger;
            mine[(size_t) v].trigger = false;
            return h;
        }

        float wheel() const { return midiControls != nullptr ? midiControls->modWheel : 0.0f; }
        float pressure (int v) const { return midiControls != nullptr ? juce::jmax (midiControls->aftertouch, mpeVoicePressure (v)) : 0.0f; }

        std::array<State, (size_t) kMaxVoices> state {};
        std::array<int, (size_t) kMaxVoices> seen {}, note {};
        std::array<float, (size_t) kMaxVoices> velocity {};
        std::array<VoiceWord, (size_t) kMaxVoices> mine {};
    };

    //==========================================================================
    // Twice as fast and back: a half-band filter (Engine.h's, 47 taps)
    struct HalfBand
    {
        static constexpr int kTaps = 12;
        std::array<float, (size_t) kTaps> h {};
        HalfBand()
        {
            const auto bessel = [] (double x) { double sum = 1.0, term = 1.0; for (int k = 1; k < 30; ++k) { term *= x * x / (4.0 * k * k); sum += term; } return sum; };
            double sum = 0.0;
            for (int i = 0; i < kTaps; ++i)
            {
                const double n = 2.0 * i + 1.0, r = n / 24.0, p = 3.14159265358979323846;
                h[(size_t) i] = (float) (std::sin (n * p * 0.5) / (n * p) * bessel (7.5 * std::sqrt (std::max (0.0, 1.0 - r * r))) / bessel (7.5));
                sum += 2.0 * h[(size_t) i];
            }
            for (auto& x : h) x *= (float) (0.5 / sum);
        }
    };
    const HalfBand& halfBand() { static const HalfBand h; return h; }

    struct Down
    {
        static constexpr int kSize = 48;
        std::array<float, (size_t) kSize * 2> line {};
        int at { 0 };
        void push (float x) { line[(size_t) at] = line[(size_t) (at + kSize)] = x; at = (at + 1) % kSize; }
        float read (const HalfBand& f) const
        {
            const float* d = line.data() + at + (kSize - 1) - 23;
            float sum = 0.5f * d[0];
            for (int k = 0; k < HalfBand::kTaps; ++k) sum += f.h[(size_t) k] * (d[2 * k + 1] + d[-(2 * k + 1)]);
            return sum;
        }
    };

    struct Up
    {
        static constexpr int kSize = 24;
        std::array<float, (size_t) kSize * 2> line {};
        int at { 0 };
        void push (float x, const HalfBand& f, float& first, float& second)
        {
            line[(size_t) at] = line[(size_t) (at + kSize)] = x;
            at = (at + 1) % kSize;
            const float* newest = line.data() + at + kSize - 1;
            float sum = 0.0f;
            for (int k = 0; k < HalfBand::kTaps; ++k) sum += f.h[(size_t) k] * (newest[-(11 - k)] + newest[-(12 + k)]);
            first = 2.0f * sum;
            second = newest[-11];
        }
    };

    inline float choiceOf (float v) { return std::floor (v + 0.5f); }
}

//==============================================================================
// Bassmaker - Arpeggiator: the 303's patterns, as on the panel. Off it hands the keys on as they are.
// Its Line Out says, a moment before each note, what the step wants: 1/4 an accent, 1/2 a slide, both 3/4.
//==============================================================================
class BassmakerArpModule final : public SynthModule, public Acid303GridHost
{
public:
    enum P { pOn, pBars, pTempo, pSync, pRunning, pTranspose, pSwing, pHookStyle };
    static constexpr int kLowC = 36;

    static ModuleDescriptor descriptor()
    {
        auto d = base ("arp", "Arpeggiator", ModuleSection::Utility, 0);
        d.description = "Bassmaker's arpeggiator: the 303's grid of notes, octaves, accents and slides. A key played while it runs moves the "
                        "line there; Off, the keys pass through.";
        d.sockets = { midiIn ("midiIn", "MIDI In"), midiOut ("midiOut", "MIDI Out"), modOut ("lineOut", "Line Out"), tempoIn() };
        d.params = {
            makeCombo  ("on", "Arpeggiator", { "Off", "On" }, 1, 0, 2).noMod(),
            makeRotary ("bars", "Bars", 1.0f, (float) Acid303Pattern::kMaxBars, 1.0f, 9, {}, false, 1.0f).hide().noMod(),
            makeRotary ("tempo", "Tempo", 20.0f, 300.0f, 126.0f, 9, {}, false, 0.5f).hide().noMod(),
            makeCombo  ("sync", "Clock", { "Own Tempo", "Host Tempo" }, 0, 9, 2).hide().noMod(),
            makeRotary ("running", "Running", 0.0f, 1.0f, 1.0f, 9, {}, false, 1.0f).hide().noMod(),
            makeRotary ("transpose", "Key", -24.0f, 12.0f, 0.0f, 9, {}, false, 1.0f).hide().noMod(),
            makeRotary ("swing", "Swing", 0.0f, 100.0f, 0.0f, 0, "%"),
            makeRotary ("hookStyle", "Style", 0.0f, (float) (Acid303Pattern::kNumHookStyles - 1), 0.0f, 9, {}, false, 1.0f).hide().noMod()
        };
        return d;
    }

    BassmakerArpModule() = default;

    //=== the grid (message thread) ============================================
    SynthModule& gridModule() override { return *this; }
    const Acid303Pattern& getPattern() const override { return pattern; }
    void setPattern (const Acid303Pattern& p) override
    {
        pattern = p;
        {
            const juce::SpinLock::ScopedLockType sl (patternLock);
            pending = p;
        }
        patternVersion.fetch_add (1, std::memory_order_release);
        editCounter.fetch_add (1, std::memory_order_relaxed);
    }
    int numBars() const override { return juce::jlimit (1, (int) Acid303Pattern::kMaxBars, (int) std::lround (getParameter ("bars"))); }
    bool isRunning() const override { return getParameter ("running") > 0.5f; }
    void setRunning (bool r) override { setParameter ("running", r ? 1.0f : 0.0f); }
    int getPlayStep() const override { return shownStep.load (std::memory_order_relaxed); }
    double getEffectiveBpm() const override { return shownBpm.load (std::memory_order_relaxed); }
    bool isHostTempoAvailable() const override { return shownHost.load (std::memory_order_relaxed); }
    int getEditCounter() const override { return editCounter.load (std::memory_order_relaxed); }
    int lowestKey() const override { return -24; }

    std::unique_ptr<juce::Component> createExtraContentComponent() override { return makeAcid303Grid (*this); }
    int extraContentHeight() const override { return 206; }
    int preferredModuleWidth() const override { return 640; }
    juce::String saveCustomState() const override { return pattern.toString(); }
    void loadCustomState (const juce::String& s) override { if (Acid303Pattern p; Acid303Pattern::fromString (s, p)) setPattern (p); }

    //=== the notes ============================================================
    VoiceMode voiceMode() const override { return VoiceMode::Global; }
    bool midiSourceReplacesInput() const override { return true; }
    bool isMidiNoteDriver() const override { return true; }
    bool runsWithoutListeners() const override { return true; }
    bool isMidiProcessor() const override { return true; }
    bool acceptsMpeEvents() const override { return true; }

    void reset() override { stop(); offNote = -1; root = kLowC; line = 0.0f; wait = 0; running = false; }
    void midiAllNotesOff() override { if (! plays()) root = kLowC; }

    void blockStart() override
    {
        const auto v = patternVersion.load (std::memory_order_acquire);
        if (v != seenVersion)
        {
            const juce::SpinLock::ScopedTryLockType sl (patternLock);
            if (sl.isLocked()) { played = pending; seenVersion = v; }
        }
        if (! rollKnown) { lastRoll = hostTransport.rollCommand; rollKnown = true; }
        else if (hostTransport.rollCommand != lastRoll)
        {
            lastRoll = hostTransport.rollCommand;
            setParameterByIndex (pRunning, hostTransport.rollCommandPlays ? 1.0f : 0.0f);
            restart = true;
        }
    }

    int processMidiEvent (const MidiDriverEvent& in, MidiDriverEvent* out, int maxOut) override
    {
        if (plays())
        {
            if (in.isOn && ! in.isExpression) root = in.note;       // the line moves there
            if (in.isOn || in.isExpression) return 0;
            // (a key pressed before it started is still let go)
        }
        if (maxOut <= 0) return 0;
        out[0] = in;
        return 1;
    }

    int midiDriverAdvanceEvents (double sr, MidiDriverEvent* events, int maxEvents) override
    {
        int n = 0;
        const auto send = [&] (int note, float velocity, bool on) { if (note >= 0 && n < maxEvents) events[n++] = { note, velocity, on }; };
        const bool host = hostTransport.hasBpm && hostTransport.bpm > 0.0;
        const double bpm = juce::jlimit (10.0, 999.0, tempoFromLane() ? tempoBpm : param (pSync) > 0.5f && host ? hostTransport.bpm : param (pSync) > 0.5f ? tempoBpm : (double) param (pTempo));
        shownBpm.store (bpm, std::memory_order_relaxed);
        shownHost.store (host, std::memory_order_relaxed);

        if (restart || ! plays())
        {
            if (running) { send (sounding, 0.0f, false); send (offNote, 0.0f, false); stop(); offNote = -1; }
            if (! plays()) root = kLowC;
            restart = false;
            if (! plays() || n > 0) return n;
        }
        if (! running)
        {
            running = true; slid = false; position = 0.0; step = 0;
            begin (send);
            return n;
        }
        // a note goes out two samples after what it wants went to Line Out
        if (wait > 0 && --wait == 0)
        {
            send (nextNote, nextVelocity, true);
            if (offNote >= 0 && offNote != nextNote) send (offNote, 0.0f, false);       // (a slide: the last one let go after)
            offNote = -1;
            sounding = nextNote;
        }
        position += 1.0;
        const double sw = 0.5 * juce::jlimit (0.0, 1.0, (double) param (pSwing) * 0.01);
        const double length = 60.0 / bpm / 4.0 * sr * (step % 2 == 1 ? 1.0 - sw : 1.0 + sw);
        if (position >= length)
        {
            position -= length;
            step = (step + 1) % count();
            begin (send);
        }
        else if (! gateDone && position >= 0.5 * length)
        {
            gateDone = true;
            send (sounding, 0.0f, false);
            sounding = -1;
            slid = false;
        }
        return n;
    }

    void processSample (const StereoFrame*, StereoFrame* out) override { out[0] = { 0.0f, 0.0f }; out[1] = { line, line }; }

private:
    bool plays() const { return param (pOn) > 0.5f && param (pRunning) > 0.5f; }
    int count() const { return juce::jlimit (1, (int) Acid303Pattern::kMaxBars, (int) std::lround (param (pBars))) * Acid303Pattern::kStepsPerBar; }
    void stop() { running = false; sounding = -1; wait = 0; step = -1; slid = false; gateDone = true; shownStep.store (-1, std::memory_order_relaxed); }

    template <typename Send>
    void begin (Send&& send)
    {
        if (step >= count()) step = 0;
        shownStep.store (step, std::memory_order_relaxed);
        const auto& now = played.steps[(size_t) step];
        const auto& next = played.steps[(size_t) ((step + 1) % count())];
        if (now.time == 2 || (now.time == 1 && sounding < 0))
        {
            send (sounding, 0.0f, false);
            sounding = -1;
            slid = false;
            gateDone = true;
            return;
        }
        if (now.time == 0)
        {
            const bool slide = slid && sounding >= 0;
            nextNote = juce::jlimit (0, 127, root + now.note + 12 * now.octave + (int) std::lround (param (pTranspose)));
            nextVelocity = now.accent ? 1.0f : 0.71f;
            if (slide) offNote = sounding;
            else { send (sounding, 0.0f, false); sounding = -1; }
            line = (now.accent ? 0.25f : 0.0f) + (slide ? 0.5f : 0.0f);
            wait = 2;
        }
        gateDone = now.slide || next.time == 1;
        slid = now.slide;
    }

    Acid303Pattern pattern { Acid303Pattern::classic() }, pending { Acid303Pattern::classic() }, played { Acid303Pattern::classic() };
    juce::SpinLock patternLock;
    std::atomic<juce::uint32> patternVersion { 1 };
    juce::uint32 seenVersion { 0 }, lastRoll { 0 };
    std::atomic<int> editCounter { 0 }, shownStep { -1 };
    std::atomic<double> shownBpm { 126.0 };
    std::atomic<bool> shownHost { false };
    bool rollKnown { false }, restart { false }, running { false }, gateDone { true }, slid { false };
    int step { -1 }, sounding { -1 }, offNote { -1 }, nextNote { 60 }, wait { 0 }, root { kLowC };
    float nextVelocity { 0.71f }, line { 0.0f };
    double position { 0.0 };
};
AQUANODE_REGISTER_MODULE (BassmakerArpModule, BassmakerArpModule::descriptor)

//==============================================================================
// Bassmaker - Keys
//==============================================================================
class BassmakerKeysModule final : public SynthModule
{
public:
    enum P { pPoly, pPolyVoices, pTrigger, pPorta, pBend };

    static ModuleDescriptor descriptor()
    {
        auto d = base ("keys", "Keys", ModuleSection::Utility, 1);
        d.description = "What a key does in Bassmaker: one line (its triggering and glide) or up to eight voices. Voice Out goes into the "
                        "Voice In of the others, Pitch Out into their Pitch In, the Arpeggiator's Line Out into Line In.";
        d.sockets = { midiIn ("midiIn", "MIDI In"), modIn ("lineIn", "Line In"), modOut ("pitchOut", "Pitch Out"), modOut ("voiceOut", "Voice Out") };
        d.params = {
            knob (bm::pPoly, 0, "Poly").noMod(),
            makeRotary ("polyVoices", "Voices", 2.0f, 8.0f, 8.0f, 0, {}, false, 1.0f).noMod().visibleWhen ("poly", 1.0f),
            knob (bm::pTrigger, 0, "Trigger").noMod(),
            knob (bm::pPortamento, 0, "Glide"),
            knob (bm::pBendRange, 0, "Bend")
        };
        return d;
    }

    VoiceMode voiceMode() const override { return VoiceMode::PerVoice; }
    void prepare (double sr) override { SynthModule::prepare (sr); reset(); }
    void reset() override
    {
        for (auto& v : voices) v = {};
        numWaiting = 0; numHeld = 0; line = -1; lastNote = 48.0f; pool.resetAll();
    }
    void voiceReset (int v) override
    {
        const int serial = voices[(size_t) v].word.serial;
        voices[(size_t) v] = {};
        voices[(size_t) v].last = serial;
        if (line == v) line = -1;
        drop (v);
        pool.resetVoice (v);
    }

    void voiceNoteOn (int v, int note, bool) override { wait ({ v, note, true }); pool.noteOn (v, polyLimit()); }
    void voiceNoteOff (int v) override { wait ({ v, 0, false }); pool.noteOff (v, polyLimit()); }

    void processVoiceSample (int v, const StereoFrame* in, StereoFrame* out) override
    {
        if (numWaiting > 0)
        {
            const int wants = isInputConnected (1) ? (int) std::lround (in[1][0] * 4.0f) : 0;     // (sockets count MIDI too: Line In is the second)
            for (int i = 0; i < numWaiting; ++i) { const auto e = waiting[(size_t) i]; if (e.on) start (e.voice, e.note, wants); else release (e.voice); }
            numWaiting = 0;
        }
        auto& s = voices[(size_t) v];
        if (--s.until <= 0)
        {
            s.until = kControl;
            const float tau = curve::glideTau (param (pPorta)), seconds = (float) (kControl / sampleRate);
            const float by = s.slides ? 1.0f - std::exp (-seconds / std::max (tau, 0.02f)) : tau > 0.0f ? 1.0f - std::exp (-seconds / tau) : 1.0f;
            s.pitchTo = s.pitch + (s.target - s.pitch) * by;
            if (std::abs (s.target - s.pitchTo) < 0.0005f) s.pitchTo = s.target;
            s.step = (s.pitchTo - s.pitch) / (float) kControl;
            const float range = param (pBend);
            const float all = midiControls != nullptr && (mpeDefaultsOffBits() & kMpeBend) == 0 ? midiControls->voiceBend[v] : 0.0f;
            const float to = (midiControls != nullptr ? midiControls->bend * range : 0.0f) + all;
            s.bend += (to - s.bend) * (s.fresh ? 1.0f : 0.35f);
            s.fresh = false;
        }
        else if (s.until == 1) s.pitch = s.pitchTo - s.step;
        s.pitch += s.step;
        const float p = (s.pitch + s.bend - 60.0f) / 12.0f;
        s.word.choke = isPoly() && pool.isMuted (v);
        const float w = s.word.pack();
        out[0] = { p, p };
        out[1] = { w, w };
    }

private:
    struct Event { int voice, note; bool on; };
    struct Voice
    {
        VoiceWord word;
        int last { 0 }, until { 0 }, note { 60 };
        float target { 60.0f }, pitch { 60.0f }, pitchTo { 60.0f }, step { 0.0f }, bend { 0.0f };
        bool slides { false }, fresh { true };
    };

    bool isPoly() const { return param (pPoly) > 0.5f; }
    int polyLimit() const { return isPoly() ? juce::jlimit (2, 8, (int) std::lround (param (pPolyVoices))) : kMaxVoices; }
    void wait (Event e) { if (numWaiting < (int) waiting.size()) waiting[(size_t) numWaiting++] = e; }
    void drop (int v)
    {
        int n = 0;
        for (int i = 0; i < numHeld; ++i) if (held[(size_t) i] != v) held[(size_t) n++] = held[(size_t) i];
        numHeld = n;
    }

    // a voice takes the line over (mono): what sounds goes on in it
    void take (int v, bool trigger, bool accent, bool glides, bool slides)
    {
        auto& s = voices[(size_t) v];
        const int from = line;
        const float tau = curve::glideTau (param (pPorta));
        if (from >= 0 && from != v)
        {
            auto& f = voices[(size_t) from];
            s.pitch = f.pitch; s.bend = f.bend; s.fresh = f.fresh;
            f.word.silent = true;
        }
        s.target = (float) s.note;
        s.slides = slides;
        if (! (slides || (glides && tau > 0.0f)) || from < 0) s.pitch = s.target;
        s.pitchTo = s.pitch; s.step = 0.0f; s.until = 0;
        next (s);
        s.word.from = from >= 0 && from != v ? from : VoiceWord::kNone;
        s.word.trigger = trigger;
        if (trigger) s.word.accent = accent;
        else if (from >= 0) s.word.accent = voices[(size_t) from].word.accent;
        s.word.gate = true;
        s.word.silent = false;
        line = v;
    }

    void next (Voice& s)
    {
        const int n = juce::jmax (s.word.serial, s.last);
        s.word.serial = n % 127 + 1;        // 1..127
        s.last = s.word.serial;
    }

    void start (int v, int note, int wants)
    {
        auto& s = voices[(size_t) v];
        s.note = note;
        const bool accent = (wants & 1) != 0, slide = (wants & 2) != 0;
        const int trigger = (int) choiceOf (param (pTrigger));
        if (isPoly())
        {
            const bool glides = trigger != bm::trigAutoglide || numHeld > 0;
            s.target = (float) note;
            s.pitch = glides && curve::glideTau (param (pPorta)) > 0.0f ? lastNote : s.target;
            s.pitchTo = s.pitch; s.step = 0.0f; s.until = 0; s.slides = false; s.fresh = true;
            next (s);
            s.word.from = VoiceWord::kNone; s.word.trigger = true; s.word.accent = accent; s.word.gate = true; s.word.silent = false;
            line = v;
        }
        else
        {
            const bool legato = numHeld > (std::find (held.begin(), held.begin() + numHeld, v) != held.begin() + numHeld ? 1 : 0);
            take (v, ! slide && (trigger == bm::trigMulti || ! legato), accent, trigger != bm::trigAutoglide || legato, slide);
        }
        lastNote = (float) note;
        drop (v);
        if (numHeld < (int) held.size()) held[(size_t) numHeld++] = v;
    }

    void release (int v)
    {
        drop (v);
        auto& s = voices[(size_t) v];
        if (! isPoly() && v == line && numHeld > 0)
        {
            const int back = held[(size_t) (numHeld - 1)];      // back to the one still down
            s.word.gate = false;
            take (back, (int) choiceOf (param (pTrigger)) == bm::trigMulti, false, true, false);
            lastNote = (float) voices[(size_t) back].note;
            return;
        }
        s.word.gate = false;
    }

    std::array<Voice, (size_t) kMaxVoices> voices {};
    std::array<Event, 64> waiting {};
    std::array<int, (size_t) kMaxVoices> held {};
    int numWaiting { 0 }, numHeld { 0 }, line { -1 };
    float lastNote { 48.0f };
    ModuleVoicePool pool;
};
AQUANODE_REGISTER_MODULE (BassmakerKeysModule, BassmakerKeysModule::descriptor)

//==============================================================================
// Bassmaker - LFO: one for all voices, each note fading it in for itself
//==============================================================================
namespace { struct BassmakerLfoState { float age { 0.0f }; }; }

class BassmakerLfoModule final : public VoiceModule<BassmakerLfoState>
{
public:
    enum P { pSpeed, pShape, pDelay, pSync };

    static ModuleDescriptor descriptor()
    {
        auto d = base ("lfo", "LFO", ModuleSection::Utility, 2);
        d.description = "Bassmaker's LFO: random, triangle or a falling saw, free or on the tempo. LFO Out comes in after the Delay with each "
                        "note, Free Out runs on (for the mod wheel's vibrato).";
        d.sockets = { modIn ("voiceIn", "Voice In"), modOut ("lfoOut", "LFO Out"), modOut ("freeOut", "Free Out"), tempoIn() };
        d.params = { knob (bm::pLfoSpeed, 0, "Speed"), knob (bm::pLfoShape, 0, "Shape"), knob (bm::pLfoDelay, 0, "Delay"), knob (bm::pLfoSync, 0, "Clock") };
        return d;
    }

    void reset() override { VoiceModule::reset(); phase = 0.0; value = 0.0f; held = random(); lastVoice = -1; until = 0; }

    void processVoiceSample (int v, const StereoFrame* in, StereoFrame* out) override
    {
        if (v <= lastVoice || lastVoice < 0) move();
        lastVoice = v;
        const auto h = hear (v, in[0][0]);
        auto& s = state[(size_t) v];
        if (h.isNew && h.word.trigger) s.age = 0.0f;
        s.age += (float) (1.0 / sampleRate);
        const float fade = delayTime <= 0.0f ? 1.0f : curve::clamp ((s.age / delayTime - 0.25f) / 0.75f, 0.0f, 1.0f);
        const float x = h.word.silent ? 0.0f : value;
        out[0] = { x * fade, x * fade };
        out[1] = { x, x };
    }

private:
    static float random() { return juce::Random::getSystemRandom().nextFloat() * 2.0f - 1.0f; }

    void move()
    {
        static constexpr float beats[] = { 0.0f, 1.0f / 12, 1.0f / 8, 1.0f / 6, 1.0f / 4, 1.0f / 3, 3.0f / 8, 1.0f / 2, 2.0f / 3, 3.0f / 4,
                                           1.0f, 4.0f / 3, 3.0f / 2, 2.0f, 3.0f, 4.0f };
        if (--until <= 0)
        {
            until = kControl;
            const int sync = juce::jlimit (0, 15, (int) choiceOf (param (pSync)));
            hz = sync > 0 ? tempoBpm / 60.0 / beats[sync] : (double) curve::lfoHertz (param (pSpeed));
            delayTime = curve::lfoDelaySeconds (param (pDelay));
            shape = (int) choiceOf (param (pShape));
        }
        phase += hz / sampleRate;
        if (phase >= 1.0) { phase -= std::floor (phase); held = random(); }
        const float p = (float) phase;
        const float to = shape == bm::lfoRandom ? held : shape == bm::lfoTriangle ? (p < 0.25f ? 4.0f * p : p < 0.75f ? 2.0f - 4.0f * p : 4.0f * p - 4.0f) : 1.0f - 2.0f * p;
        value += (to - value) * 0.0424f;
    }

    double phase { 0.0 }, hz { 1.0 };
    float value { 0.0f }, held { 0.0f }, delayTime { 0.0f };
    int lastVoice { -1 }, until { 0 }, shape { 1 };
};
AQUANODE_REGISTER_MODULE (BassmakerLfoModule, BassmakerLfoModule::descriptor)

//==============================================================================
// Bassmaker - Envelope 2: filter, pitch and pulse width
//==============================================================================
namespace { struct BassmakerEnvState { bm::Envelope env; float scale { 1.0f }; int until { 0 }; }; }

class BassmakerEnvModule final : public VoiceModule<BassmakerEnvState>
{
public:
    enum P { pAttack, pDecay, pSustain, pRelease, pVelocity };

    static ModuleDescriptor descriptor()
    {
        auto d = base ("env2", "Envelope 2", ModuleSection::Utility, 3);
        d.description = "Bassmaker's second envelope, in straight lines, for the filter, the pitch and the pulse width. (Its first one sits in "
                        "the Amplifier.)";
        d.sockets = { modIn ("voiceIn", "Voice In"), modOut ("envOut", "Env Out") };
        d.params = { knob (bm::pAttack2, 0, "Attack"), knob (bm::pDecay2, 0, "Decay"), knob (bm::pSustain2, 0, "Sustain"),
                     knob (bm::pRelease2, 0, "Release"), knob (bm::pVelocity2, 0, "Vel") };
        return d;
    }

    double voiceTailSeconds() const override { return curve::decaySeconds (getParameterBase (pRelease)) + 0.02; }

    void processVoiceSample (int v, const StereoFrame* in, StereoFrame* out) override
    {
        const auto h = hear (v, in[0][0]);
        auto& s = state[(size_t) v];
        if (h.word.silent) { out[0] = { 0.0f, 0.0f }; return; }
        if (h.isNew && h.word.trigger)
        {
            s.scale = 1.0f - 0.51f * param (pVelocity) * (1.0f - velocity[(size_t) v]);
            s.env.trigger();
            s.until = 0;
        }
        if (! h.word.gate && ! s.env.releasing()) s.env.release();
        if (--s.until <= 0)
        {
            s.until = kControl;
            s.env.setRates ((float) sampleRate, param (pAttack), param (pDecay), param (pSustain), param (pRelease));
        }
        const float x = s.env.next() * s.scale;
        out[0] = { x, x };
    }
};
AQUANODE_REGISTER_MODULE (BassmakerEnvModule, BassmakerEnvModule::descriptor)

//==============================================================================
// Bassmaker - Oscillators
//==============================================================================
namespace
{
    struct BassmakerOscState
    {
        bm::Oscillator osc1, osc2;
        Down down;
        float level1 { 0.0f }, level2 { 0.0f }, inc1 { 0.0f }, inc2 { 0.0f }, inc1Step { 0.0f }, inc2Step { 0.0f }, duty1 { 0.5f }, duty2 { 0.5f }, duty1Step { 0.0f }, duty2Step { 0.0f };
        float drift1 { 0.0f }, drift2 { 0.0f }, driftTo1 { 0.0f }, driftTo2 { 0.0f }, press { 0.0f };
        int until { 0 };
        bool fresh { true };
    };
}

class BassmakerOscModule final : public VoiceModule<BassmakerOscState>
{
public:
    static constexpr float kLevel = 4.0f;       // up to where the patch's other sources stand; the Filter takes it back
    enum In { inVoice, inPitch, inEnv, inLfo, inVib };
    enum P { pWave1, pEnv1, pLfo1, pPw1, pPwBy1, pWave2, pRange2, pSemi2, pDetune2, pEnv2, pLfo2, pPw2, pPwBy2, pMix, pSync, pTune, pWheel, pPress };

    static ModuleDescriptor descriptor()
    {
        auto d = base ("osc", "Oscillators", ModuleSection::Oscillator, 4);
        d.description = "Bassmaker's two oscillators, saw or pulse, the second synced to the first if you like; pitch and pulse width follow "
                        "Env 2 and the LFO. Vib In: the LFO's Free Out, by the mod wheel and pressure.";
        d.sockets = { modIn ("voiceIn", "Voice In"), modIn ("pitchIn", "Pitch In"), modIn ("envIn", "Env 2 In"), modIn ("lfoIn", "LFO In"), modIn ("vibIn", "Vib In"),
                      audioOut ("audioOut", "Audio Out") };
        d.params = {
            knob (bm::pOsc1Wave, 0, "1 Wave"), knob (bm::pOsc1Env, 0, "1 Env 2"), knob (bm::pOsc1Lfo, 0, "1 LFO"), knob (bm::pOsc1Pw, 0, "1 Width"), knob (bm::pOsc1PwSource, 0, "1 PWM By"),
            knob (bm::pOsc2Wave, 1, "2 Wave"), knob (bm::pOsc2Range, 1, "2 Range"), knob (bm::pOsc2Semi, 1, "2 Semi"), knob (bm::pOsc2Detune, 1, "2 Detune"),
            knob (bm::pOsc2Env, 2, "2 Env 2"), knob (bm::pOsc2Lfo, 2, "2 LFO"), knob (bm::pOsc2Pw, 2, "2 Width"), knob (bm::pOsc2PwSource, 2, "2 PWM By"),
            knob (bm::pMix, 3, "Mix"), knob (bm::pSync, 3, "Sync"), knob (bm::pTune, 3, "Tune"), knob (bm::pWheelPitch, 3, "Wheel Vib"), knob (bm::pPressPitch, 3, "Press Vib")
        };
        return d;
    }

    void prepare (double sr) override { over = sr < 80000.0 ? 2 : 1; halfBand(); VoiceModule::prepare (sr); }

    void processVoiceSample (int v, const StereoFrame* in, StereoFrame* out) override
    {
        const auto h = hear (v, in[inVoice][0]);
        auto& s = state[(size_t) v];
        if (h.word.silent) { out[0] = { 0.0f, 0.0f }; return; }
        if (s.fresh)
        {
            // together, in the middle of the saw's fall: it starts from silence
            s.osc1.start (0.5f); s.osc2.start (0.5f);
            s.drift1 = s.driftTo1 = random(); s.drift2 = s.driftTo2 = random();
            s.until = 0;
        }
        if (h.isNew) s.until = 0;
        if (--s.until <= 0) control (v, s, in);

        float x = 0.0f;
        for (int o = 0; o < over; ++o)
        {
            s.inc1 += s.inc1Step; s.inc2 += s.inc2Step; s.duty1 += s.duty1Step; s.duty2 += s.duty2Step;
            const float round = s.osc1.advance (s.inc1, s.duty1, 1.0f, 0.0f);
            if (syncs && round >= 0.0f)
            {
                s.osc2.advance (s.inc2, s.duty2, 1.0f - round, round);
                s.osc2.reset (round);
                s.osc2.advance (s.inc2, s.duty2, round, 0.0f);
            }
            else s.osc2.advance (s.inc2, s.duty2, 1.0f, 0.0f);
            x = s.level1 * s.osc1.output (s.duty1) + s.level2 * s.osc2.output (s.duty2);
            if (over == 2) s.down.push (x);
        }
        if (over == 2) x = s.down.read (halfBand());
        x *= kLevel;
        out[0] = { x, x };
    }

private:
    float random() { seed = seed * 1664525u + 1013904223u; return (float) (seed >> 8) * (2.0f / 16777216.0f) - 1.0f; }
    static float width (float amount, int source, float env, float lfo)
    {
        return curve::clamp (curve::duty (amount * (source == bm::pwEnv2 ? env : source == bm::pwLfo ? lfo : 1.0f)), 0.04f, 0.96f);
    }

    void control (int v, BassmakerOscState& s, const StereoFrame* in)
    {
        s.until = kControl;
        const float env = in[inEnv][0], lfo = in[inLfo][0];
        s.press += (pressure (v) - s.press) * (s.fresh ? 1.0f : 0.12f);
        const float vibrato = 1.2f * in[inVib][0] * curve::clamp (wheel() * param (pWheel) + s.press * param (pPress), 0.0f, 2.0f);
        if (random() < -0.992f) { s.driftTo1 = random(); s.driftTo2 = random(); }
        s.drift1 += (s.driftTo1 - s.drift1) * 0.002f;
        s.drift2 += (s.driftTo2 - s.drift2) * 0.002f;
        const float pitch = isInputConnected (inPitch) ? 60.0f + 12.0f * in[inPitch][0] : (float) note[(size_t) v] + pitchBendSemitones();
        const float base = pitch + param (pTune) + vibrato;
        const float interval = curve::detuneCents (param (pDetune2)) / 100.0f + 12.0f * (choiceOf (param (pRange2)) - 1.0f) + choiceOf (param (pSemi2));
        const float n1 = base + param (pEnv1) * curve::envToPitch * env + curve::lfoToPitch (param (pLfo1)) * lfo + 0.016f + 0.012f * s.drift1;
        const float n2 = base + interval + param (pEnv2) * curve::envToPitch * env + curve::lfoToPitch (param (pLfo2)) * lfo - 0.012f + 0.012f * s.drift2;
        const float dt = (float) (1.0 / (sampleRate * over));
        const float i1 = std::min (0.45f, (float) midiNoteToHz ((double) n1) * dt), i2 = std::min (0.45f, (float) midiNoteToHz ((double) n2) * dt);
        const float d1 = width (param (pPw1), (int) choiceOf (param (pPwBy1)), env, lfo), d2 = width (param (pPw2), (int) choiceOf (param (pPwBy2)), env, lfo);
        const bool pulse1 = choiceOf (param (pWave1)) == (float) bm::wavePulse, pulse2 = choiceOf (param (pWave2)) == (float) bm::wavePulse;
        s.osc1.setWave (pulse1); s.osc2.setWave (pulse2);
        const float mix = param (pMix);
        s.level1 = std::cos (pi * 0.5f * mix) * (pulse1 ? curve::pulseLevel : curve::sawLevel);
        if (s.level1 < 2.0e-5f) s.level1 = 0.0f;
        s.level2 = std::sin (pi * 0.5f * mix) * (pulse2 ? curve::pulseLevel : curve::sawLevel);
        syncs = param (pSync) > 0.5f;
        if (s.fresh) { s.fresh = false; s.inc1 = i1; s.inc2 = i2; s.duty1 = d1; s.duty2 = d2; }
        const float per = 1.0f / (float) (kControl * over);
        s.inc1Step = (i1 - s.inc1) * per; s.inc2Step = (i2 - s.inc2) * per;
        s.duty1Step = (d1 - s.duty1) * per; s.duty2Step = (d2 - s.duty2) * per;
    }

    int over { 2 };
    bool syncs { false };
    juce::uint32 seed { 0x2F6E2B1u };
};
AQUANODE_REGISTER_MODULE (BassmakerOscModule, BassmakerOscModule::descriptor)

//==============================================================================
// Bassmaker - Filter
//==============================================================================
namespace
{
    struct BassmakerFilterState
    {
        bm::Stage2 ring, second;
        Up up; Down down;
        float g { 0.0f }, gStep { 0.0f }, gb { 0.0f }, gbStep { 0.0f }, damping { 1.0f }, dampingStep { 0.0f }, in { 1.0f }, inStep { 0.0f };
        float press { 0.0f }, slide { 0.5f }, limit { 0.0f }, damping2 { 1.1f };
        int until { 0 };
        bool fresh { true }, steep { true };
    };
}

class BassmakerFilterModule final : public VoiceModule<BassmakerFilterState>
{
public:
    static constexpr float kLevel = 3.0f;       // (the Amplifier's Output stands for the rest)
    enum In { inVoice, inAudio, inPitch, inEnv, inLfo };
    enum P { pCutoff, pResonance, pEnv, pLfo, pSlope, pWheel, pPress };

    static ModuleDescriptor descriptor()
    {
        auto d = base ("filter", "Filter", ModuleSection::Filter, 5);
        d.description = "Bassmaker's low-pass: two stages of which one rings, 12 or 24 dB. Env 2 and the LFO move it, it follows the keys, and "
                        "from nine tenths of Resonance on it sings by itself.";
        d.sockets = { modIn ("voiceIn", "Voice In"), audioIn ("audioIn", "Audio In"), modIn ("pitchIn", "Pitch In"), modIn ("envIn", "Env 2 In"), modIn ("lfoIn", "LFO In"),
                      audioOut ("audioOut", "Audio Out") };
        d.params = { knob (bm::pCutoff, 0, "Frequency"), knob (bm::pResonance, 0, "Resonance"), knob (bm::pFilterEnv, 0, "Env 2"), knob (bm::pFilterLfo, 0, "LFO"),
                     knob (bm::pSlope, 0, "Slope"), knob (bm::pWheelFilter, 1, "Wheel Cut"), knob (bm::pPressFilter, 1, "Press Cut") };
        return d;
    }

    VoiceMode voiceMode() const override { return VoiceMode::Flexible; }
    void prepare (double sr) override
    {
        over = sr < 80000.0 ? 2 : 1;
        halfBand();
        slowG = 1.0f - std::exp (-2.0f * pi * curve::couplingHz / (float) (sr * over));
        VoiceModule::prepare (sr);
    }

    void processSample (const StereoFrame* in, StereoFrame* out) override { run (0, state[0], in, out, false); }

    void processVoiceSample (int v, const StereoFrame* in, StereoFrame* out) override
    {
        const auto h = hear (v, in[inVoice][0]);
        auto& s = state[(size_t) v];
        if (h.word.silent) { out[0] = { 0.0f, 0.0f }; return; }
        if (h.isNew) s.until = 0;
        run (v, s, in, out, h.word.accent);
    }

private:
    void run (int v, BassmakerFilterState& s, const StereoFrame* in, StereoFrame* out, bool accent)
    {
        if (--s.until <= 0) control (v, s, in, accent);
        const float x = 0.5f * (in[inAudio][0] + in[inAudio][1]) * (1.0f / BassmakerOscModule::kLevel);
        float a = x, b = x, y = 0.0f;
        if (over == 2) s.up.push (x, halfBand(), a, b);
        for (int o = 0; o < over; ++o)
        {
            s.g += s.gStep; s.gb += s.gbStep; s.damping += s.dampingStep; s.in += s.inStep;
            // (the smallest noise, so that a filter that sings by itself has something to start from)
            seed = seed * 1664525u + 1013904223u;
            float z = (o == 0 ? a : b) * s.in + 1.0e-6f * ((float) (seed >> 8) * (2.0f / 16777216.0f) - 1.0f);
            z = s.ring.run (z, s.g, s.damping, s.limit, s.steep ? slowG : 0.0f);
            if (s.steep) z = s.second.run (bent (z), s.gb, s.damping2, 0.0f, slowG);
            else z = -z;
            y = z;
            if (over == 2) s.down.push (z);
        }
        if (over == 2) y = s.down.read (halfBand());
        y *= kLevel;
        out[0] = { y, y };
    }

    static float bent (float x)
    {
        const float u = curve::clamp (x * (1.0f / curve::stageLimit), -3.0f, 3.0f), q = u * u;
        return curve::stageLimit * u * (27.0f + q) / (27.0f + 9.0f * q);
    }

    void control (int v, BassmakerFilterState& s, const StereoFrame* in, bool accent)
    {
        s.until = kControl;
        const float env = in[inEnv][0], lfo = in[inLfo][0];
        s.press += (pressure (v) - s.press) * (s.fresh ? 1.0f : 0.12f);
        const float pitch = isInputConnected (inPitch) ? 60.0f + 12.0f * in[inPitch][0] : (float) note[(size_t) v] + pitchBendSemitones();
        const float res = param (pResonance);
        float slideBy = 0.0f;
        if (midiControls != nullptr && midiControls->voiceSlideSet[v] && ! mpeSlideDefaultOff())
        {
            s.slide += (midiControls->voiceSlide[v] - s.slide) * 0.12f;
            slideBy = 0.4f * (s.slide - 0.5f);
        }
        const float x = param (pCutoff) + curve::keyControl (pitch) + (curve::envToFilter * param (pEnv) + (accent ? 0.05f : 0.0f)) * env
                      + curve::lfoToFilter (param (pLfo)) * lfo + 0.5f * (wheel() * param (pWheel) + s.press * param (pPress)) + slideBy;
        s.steep = choiceOf (param (pSlope)) == (float) bm::slope24;
        const float fc = s.steep ? curve::cutoff24 (x) : curve::cutoff12 (x, res);
        const float d = s.steep ? curve::damping24 (res) + curve::dampingPerHertz * std::min (fc, 9000.0f) : curve::damping12 (res, fc);
        const float rate = (float) (sampleRate * over), top = 0.44f * rate;
        const float g = std::tan (pi * std::min (fc, top) / rate), gb = std::tan (pi * std::min (fc * curve::secondRatio, top) / rate), input = curve::inputGain (res, s.steep);
        s.damping2 = curve::secondDamping (res);
        s.limit = s.steep ? curve::selfLimit : 0.0f;
        if (s.fresh) { s.fresh = false; s.g = g; s.gb = gb; s.damping = d; s.in = input; }
        const float per = 1.0f / (float) (kControl * over);
        s.gStep = (g - s.g) * per; s.gbStep = (gb - s.gb) * per; s.dampingStep = (d - s.damping) * per; s.inStep = (input - s.in) * per;
    }

    int over { 2 };
    float slowG { 0.0f };
    juce::uint32 seed { 0x5A17u };
};
AQUANODE_REGISTER_MODULE (BassmakerFilterModule, BassmakerFilterModule::descriptor)

//==============================================================================
// Bassmaker - Amplifier: envelope 1 and what it opens
//==============================================================================
namespace { struct BassmakerAmpState { bm::Envelope env; float amp { 0.0f }, gain { 1.0f }, choke { 1.0f }; int until { 0 }; }; }

class BassmakerAmpModule final : public VoiceModule<BassmakerAmpState>
{
public:
    enum P { pAttack, pDecay, pSustain, pRelease, pVelocity };

    static ModuleDescriptor descriptor()
    {
        auto d = base ("amp", "Amplifier", ModuleSection::Effect, 6);
        d.description = "Bassmaker's amplifier with its envelope 1: straight lines turned into decibels, never quite at once.";
        d.sockets = { modIn ("voiceIn", "Voice In"), audioIn ("audioIn", "Audio In"), audioOut ("audioOut", "Audio Out") };
        d.params = { knob (bm::pAttack1, 0, "Attack"), knob (bm::pDecay1, 0, "Decay"), knob (bm::pSustain1, 0, "Sustain"),
                     knob (bm::pRelease1, 0, "Release"), knob (bm::pVelocity1, 0, "Vel") };
        return d;
    }

    double voiceTailSeconds() const override { return curve::decaySeconds (getParameterBase (pRelease)) + 0.03; }

    void processVoiceSample (int v, const StereoFrame* in, StereoFrame* out) override
    {
        const auto h = hear (v, in[0][0]);
        auto& s = state[(size_t) v];
        if (h.word.silent) { out[0] = { 0.0f, 0.0f }; return; }
        if (h.isNew && h.word.trigger)
        {
            s.gain = std::pow (10.0f, -curve::velocityDb * param (pVelocity) * std::pow (1.0f - velocity[(size_t) v], 1.05f) / 20.0f);
            if (h.word.accent) s.gain *= 1.33f;         // (louder and brighter, wherever the velocity knobs stand)
            if (! s.env.active()) s.amp = 0.0f;
            s.env.trigger();
            s.choke = 1.0f;
            s.until = 0;
        }
        if (! h.word.gate && ! s.env.releasing()) s.env.release();
        if (--s.until <= 0)
        {
            s.until = kControl;
            s.env.setRates ((float) sampleRate, param (pAttack), param (pDecay), curve::sustain1 (param (pSustain)), param (pRelease));
        }
        const float to = curve::amplifier (s.env.next (s.amp > 0.97f));
        const float up = 1.0f / ((float) sampleRate * curve::amplifierRise), down = 1.0f / ((float) sampleRate * curve::amplifierFall);
        s.amp = std::max (s.amp - down, std::min (s.amp + up, to));
        const float step = 1.0f / (0.004f * (float) sampleRate);
        s.choke = h.word.choke ? std::max (0.0f, s.choke - step) : std::min (1.0f, s.choke + step);
        const float g = s.amp * s.gain * s.choke;
        out[0] = { in[1][0] * g, in[1][1] * g };
    }
};
AQUANODE_REGISTER_MODULE (BassmakerAmpModule, BassmakerAmpModule::descriptor)

//==============================================================================
// Bassmaker - Output: what stands behind the voices
//==============================================================================
class BassmakerOutputModule final : public SynthModule
{
public:
    enum P { pVolume, pCoupling };

    static ModuleDescriptor descriptor()
    {
        auto d = base ("output", "Output", ModuleSection::Effect, 7);
        d.description = "Bassmaker's output: a rounded top, the coupling capacitors that keep the lowest lows out (two with the 24 dB filter), the "
                        "volume and a soft ceiling.";
        d.sockets = { audioIn ("audioIn", "Audio In"), audioOut ("audioOut", "Audio Out") };
        d.params = { knob (bm::pVolume, 0, "Volume"), makeCombo ("coupling", "Coupling", { "One", "Two" }, 1, 0, 2) };
        return d;
    }

    VoiceMode voiceMode() const override { return VoiceMode::Global; }
    void prepare (double sr) override
    {
        SynthModule::prepare (sr);
        toneG = std::tan (pi * std::min (13500.0f, 0.42f * (float) sr) / (float) sr);
        highPass = std::exp (-2.0f * pi * curve::couplingHz / (float) sr);
        reset();
    }
    void reset() override { for (auto& c : ch) c = {}; gain = -1.0f; two = -1.0f; }

    void processSample (const StereoFrame* in, StereoFrame* out) override
    {
        const float volume = param (pVolume), to = 6.0f / BassmakerFilterModule::kLevel * volume * volume, both = param (pCoupling) > 0.5f ? 1.0f : 0.0f;
        gain = gain < 0.0f ? to : gain + (to - gain) * 0.002f;
        two = two < 0.0f ? both : two + (both - two) * 0.002f;
        for (size_t i = 0; i < 2; ++i)
        {
            auto& c = ch[i];
            const float x = c.tone.run (in[0][i], toneG, 1.42f, 0.0f);
            c.out1 = highPass * (c.out1 + x - c.in1); c.in1 = x;
            c.out2 = highPass * (c.out2 + c.out1 - c.in2); c.in2 = c.out1;
            out[0][i] = soft ((c.out1 + (c.out2 - c.out1) * two) * gain);
        }
    }

private:
    static float soft (float x)
    {
        const float a = std::abs (x);
        if (a <= 0.7f) return x;
        const float y = 0.7f + 0.3f * std::tanh ((a - 0.7f) / 0.3f);
        return x < 0.0f ? -y : y;
    }
    struct Channel { bm::Stage2 tone; float in1 { 0.0f }, out1 { 0.0f }, in2 { 0.0f }, out2 { 0.0f }; };
    std::array<Channel, 2> ch {};
    float toneG { 1.0f }, highPass { 0.997f }, gain { -1.0f }, two { -1.0f };
};
AQUANODE_REGISTER_MODULE (BassmakerOutputModule, BassmakerOutputModule::descriptor)

//==============================================================================
namespace aquanode::plugins::bassmakerpatch
{
    PatchPorts buildPatch (AquanodeModularAudioProcessor& patch, juce::AudioProcessor& original, juce::Point<int> origin)
    {
        kit::Builder b { patch, origin };
        const int arp    = b.add ("plugin.bassmaker.arp", 0, 0);
        const int keys   = b.add ("plugin.bassmaker.keys", 0, 380);
        const int lfo    = b.add ("plugin.bassmaker.lfo", 0, 580);
        const int env    = b.add ("plugin.bassmaker.env2", 0, 780);
        const int osc    = b.add ("plugin.bassmaker.osc", 700, 0);
        const int filter = b.add ("plugin.bassmaker.filter", 700, 520);
        const int amp    = b.add ("plugin.bassmaker.amp", 1260, 0);
        const int output = b.add ("plugin.bassmaker.output", 1260, 200);

        for (int m : { keys, lfo, env, osc, filter, amp, output }) b.copy (m, original);     // the ids are the panel's
        b.set (keys, "polyVoices", kit::param (original, "voices", 8.0f));
        b.set (output, "coupling", kit::param (original, "slope", 1.0f) > 0.5f ? 1.0f : 0.0f);

        b.set (arp, "on",        kit::param (original, "arp_on", 0.0f));
        b.set (arp, "bars",      kit::param (original, "arp_bars", 1.0f));
        b.set (arp, "tempo",     kit::param (original, "arp_tempo", 126.0f));
        b.set (arp, "sync",      kit::param (original, "arp_host", 0.0f));
        b.set (arp, "transpose", kit::param (original, "arp_key", 0.0f));
        b.set (arp, "swing",     kit::param (original, "arp_swing", 0.0f));
        b.set (arp, "hookStyle", kit::param (original, "arp_style", 0.0f));
        if (auto* p = dynamic_cast<aqp_bassmaker::BassmakerProcessor*> (&original))
        {
            b.setCustomState (arp, p->arpPattern().toString());
            b.set (arp, "running", p->arpRunning.load() ? 1.0f : 0.0f);
        }

        b.cable (arp, "midiOut", keys, "midiIn");
        b.cable (arp, "lineOut", keys, "lineIn");
        for (int m : { lfo, env, osc, filter, amp }) b.cable (keys, "voiceOut", m, "voiceIn");
        for (int m : { osc, filter }) b.cable (keys, "pitchOut", m, "pitchIn");
        for (int m : { osc, filter }) { b.cable (env, "envOut", m, "envIn"); b.cable (lfo, "lfoOut", m, "lfoIn"); }
        b.cable (lfo, "freeOut", osc, "vibIn");
        b.cable (osc, "audioOut", filter, "audioIn");
        b.cable (filter, "audioOut", amp, "audioIn");
        b.cable (amp, "audioOut", output, "audioIn");

        PatchPorts ports;
        ports.name = "Bassmaker";
        ports.audioOut = { { output, "audioOut" } };
        ports.midiIn = { { arp, "midiIn" } };
        return ports;
    }

    static bool loadPreset (juce::AudioProcessor& original, const juce::File& file)
    {
        auto* p = dynamic_cast<aqp_bassmaker::BassmakerProcessor*> (&original);
        juce::MemoryBlock data;
        juce::String error;
        return p != nullptr && file.loadFileAsData (data) && p->loadPresetData (data, file.getFileNameWithoutExtension(), error);
    }

    static const bool registered = registerPatchVersion (kPlugin, buildPatch, loadPreset);
}
