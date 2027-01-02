#include "../../../Platform/AudioDocument.h"
//==============================================================================
// Fruit Arranger (6.7.12) - the playlist of a song made in the patch itself.
//
// Every piano roll of the patch, with the synths it plays and everything
// after them, is a pattern of the song, numbered in the arranger's sidebar
// (its roll's card says "Arranger n" too). Pills of the patterns, of knob
// automation and of samples go on any track: tap one in the sidebar (or play
// with its piano roll, or tap a pill) to highlight it, then tap an empty spot
// to place another of it. Drag a pill to move it, its right end to make it
// longer (a pattern loops inside), tap it twice to delete it.
//
// Clean only: a piano roll's notes go to its own synths alone, and nothing of
// one pattern - no module, no sidechain, no cable - reaches another's; sound
// from outside the patterns (an oscillator of its own, the Audio In) may not
// come in either, while modulators may (an LFO, a Macro, Automation Lanes,
// even shared). The arranger checks the patch after every change of modules
// or cables; what fails is crossed out and stays silent until it is put
// right. New clean piano rolls join by themselves; Rescan also moves their
// cables into the Audio Out over to it (and places their first pill).
//
// Modulate Parameter (as Fruit DAW's Knob Record): turn any knob in the patch,
// press it, and a new track with an automation pill for that knob appears -
// draw its curve below the tracks. Load Sample: audio pills, played at their
// own speed, kept with the patch.
//
// (7.5.3) Zoom across in a much wider range and the tracks' height
// too (Y- / Y+, Alt + wheel); samples show their waveform (finer as you zoom
// in), have fade-in / fade-out handles at the top of their ends; the Slice tool
// cuts a pill in two where it is tapped, the Copy tool (or Ctrl / Alt + drag)
// drags a copy of a pill, and a pill's left end trims it too. Drag along the
// top of the ruler for a loop region (the song loops in it; Once: plays it once;
// a second tap clears it). Save Region plays the region (the song without one)
// and saves it as FLAC, 16 bit, 48 kHz, compression level 8, seamlessly looping
// (the region's last seconds play first, so their tails are in its start).
// Samples may be of any length (no longer ten minutes at most together).
//
// (7.6.1) On a level with Fruit DAW's playlist (and it with this one; what they
// share is in Modules/Shared/ClipAudio.h): the editing modes come from one list
// (Draw / Move, Select, Slice, Copy, Stretch, Fade, Level, Mute, Erase, Draw
// Curve), so does the grid; Clip has what can be done to the selected pills
// (pitch, level, stretch, fades, reverse, curve shapes ...). Record Knobs writes
// the knobs you turn while the song plays into automation, a hosted plugin's
// own knobs too. MP3s are read to their real end, sounds of hours do not fill
// the memory, and a sample shows the tempo found in it.
//
// It plays with its own Play / Stop, or with the host's transport where one
// plays. Stopped, every piano roll is its own again (its Play button works).
// Lanes In takes the patterns' sound (lined up: inside its patterns latency
// compensation is always on); Audio Out gives it on, with the samples.
// Global. In: Lanes In. Out: Audio Out (and hidden links to rolls and knobs).
//==============================================================================
#include "../../Core/ModuleCore.h"
#include "../../Shared/LookPalette.h"
#include "../../../Engine/PluginProcessor.h"
#include "../../../Platform/AndroidDocuments.h"
#include "../../../Plugins/Host/PluginCatalog.h"
#include "../../SoundGeneration/SamplesAndGrains/SamplerModule.h"
#include "PianoRollModule.h"
#include "FruitArrangerLinks.h"
#include "../../../Plugins/FruitGUI/FruitRegionFlac.h"
#include "../../../Plugins/Host/HostedPlugin.h"
#include "../../Shared/ClipAudio.h"
#include <map>
#include <set>

using namespace aquanode;
namespace clips = aquanode::clipaudio;   // (7.6.1)

namespace fruitarr
{
    constexpr int kRolls = 16, kAutos = 16, kMaxTracks = 99, kMaxActive = 128;
    constexpr double kRate = 48000.0;              // samples are kept at this rate
    enum class Kind : int { Pattern = 0, Auto = 1, Sample = 2 };

    // (7.5.3) offset: beats into its pattern or sample where the pill begins (a slice, a left trim); fades: a
    // sample pill's, in beats; curveFrom / To: the part of its automation's curve an automation pill plays
    struct Pill { Kind kind { Kind::Pattern }; int item { 1 }; int track { 0 }; double start { 0.0 }, length { 16.0 };
                  double offset { 0.0 }, fadeIn { 0.0 }, fadeOut { 0.0 }; float curveFrom { 0.0f }, curveTo { 1.0f };
                  clips::ClipSound sound {};   // (7.6.1) stretched, transposed, reversed, its level; muted
                  int uid { 0 };               // (7.6.1) this pill, while the app runs
                  float curveX (double beat) const { return curveFrom + (curveTo - curveFrom) * (float) juce::jlimit (0.0, 1.0, (beat - start) / juce::jmax (1.0e-6, length)); } };
    struct PatternItem { int number { 1 }; int rollId { -1 }; juce::String name { "Piano Roll" }; bool valid { true }; juce::String problem; double loopBeats { 16.0 }; };
    struct AutoItem { int number { 1 }; int moduleId { -1 }; int pluginParam { -1 }; /* (7.6.1) a hosted plugin's own knob */ juce::String paramId, label; std::vector<juce::Point<float>> points; bool valid { true }; juce::String problem; };
    struct SampleItem { int number { 1 }; juce::String name; int offset { 0 }, length { 0 };
                        double rate { kRate }, bpm { 0.0 };                       // (7.6.1) a long one keeps its own rate; the tempo found in it (0: none)
                        std::shared_ptr<const clips::Peaks> peaks {};
                        std::shared_ptr<const juce::AudioBuffer<float>> audio {};  // (7.6.3) its sound (offset: where it lies in a patch's one file of them)
                        int frames() const { return audio != nullptr ? juce::jmin (length, audio->getNumSamples()) : 0; }
                        double seconds() const { return (double) length / rate; } };
    struct Track { bool mute { false }; };

    // an automation curve: a spline through its points (x 0..1 across the pill, y 0..1 of the knob)
    inline float curveAt (const std::vector<juce::Point<float>>& p, float x)
    {
        if (p.empty()) return 0.5f;
        if (x <= p.front().x) return p.front().y;
        if (x >= p.back().x) return p.back().y;
        size_t i = 0;
        while (i + 2 < p.size() && p[i + 1].x < x) ++i;
        const auto& a = p[i];
        const auto& b = p[i + 1];
        const auto& a0 = i > 0 ? p[i - 1] : a;
        const auto& b1 = i + 2 < p.size() ? p[i + 2] : b;
        const float t = juce::jlimit (0.0f, 1.0f, (x - a.x) / juce::jmax (1.0e-6f, b.x - a.x)), t2 = t * t, t3 = t2 * t;
        const float v = 0.5f * (2.0f * a.y + (-a0.y + b.y) * t + (2.0f * a0.y - 5.0f * a.y + 4.0f * b.y - b1.y) * t2
                                + (-a0.y + 3.0f * a.y - 3.0f * b.y + b1.y) * t3);
        return juce::jlimit (0.0f, 1.0f, v);
    }

    // what the audio thread plays: a copy made on every change
    struct Song
    {
        std::vector<Pill> pills;                                  // valid items on unmuted tracks, by start
        std::array<double, kRolls + 1> loopBeats {};
        std::array<std::vector<juce::Point<float>>, kAutos + 1> curves;
        std::vector<SampleItem> samples;                          // by number - 1
        double endBeats { 16.0 };
        double loopFrom { 0.0 }, loopTo { 0.0 };                 // (7.5.3) the loop region (none: to <= from)
        bool hasRegion() const { return loopTo > loopFrom + 1.0e-6; }
        // (7.6.1) the automations of hosted plugins' own knobs: set here, once a block
        struct PluginKnob { std::shared_ptr<juce::AudioProcessor> plugin; juce::AudioProcessorParameter* param { nullptr }; };
        std::array<PluginKnob, kAutos + 1> pluginKnobs;
    };

    inline juce::Colour patternColour (int number) { return juce::Colour::fromHSV (std::fmod (0.47f + 0.137f * (float) number, 1.0f), 0.55f, 0.92f, 1.0f); }
    const juce::Colour kAutoColour (0xffff9f6b), kSampleColour (0xff5fd6c4), kBad (0xffff5a5a);

    // the Fruit look (6.9.1): Fruit DAW's playlist colours (Plugins/FruitGUI/FruitEditor.h)
    namespace fruitlook
    {
        const juce::Colour panel { 0xff628f88 }, toolbar { 0xff34635b }, nameBtn { 0xff8ab2b2 }, light { 0xffe1f5f3 },
                           grid { 0xff136358 }, gridAlt { 0xff12655b }, gridLine { 0xff1a6358 }, trackHead { 0xff406b61 },
                           patternList { 0xff12504d }, clipBody { 0xff1c554e }, clipHead { 0xff3c6a6a }, loopRed { 0xff955e61 },
                           mixerBg { 0xff254d45 }, selected { 0xff40f0ee }, darkText { 0xff10302c },
                           sampleBody { 0xff1d4a5c }, sampleHead { 0xff2f7f96 }, wave { 0xff9fe6f2 };
    }
}

using namespace fruitarr;

//==============================================================================
class FruitArrangerModule final : public SynthModule
{
public:
    enum P { pPlaying = 0, pLoop, pViewW, pViewH };
    static constexpr int kDefaultW = 780, kMinW = 520, kMaxW = 1800, kDefaultH = 400, kMinH = 300, kMaxH = 1200;
    static constexpr float kMinZoom = 0.2f, kMaxZoom = 2000.0f;   // (7.5.3: was 2 .. 120 pixels a beat)
    static constexpr int kMinRowH = 16, kMaxRowH = 200;

    FruitArrangerModule()
        : renderer ([this] (int pill, const clips::ClipSound& what, const clips::Rendered& r)
                    {
                        for (auto& p : pills)   // (7.6.1) a pill's treated sound is there: into it, if it still wants that one
                            if (p.uid == pill && p.sound.sameTreatment (what))
                            {
                                p.sound.own = r.audio; p.sound.ownFrom = r.from; p.sound.ownTo = r.to;
                                publish();
                                return;
                            }
                    })
    {
        for (auto& h : hand) h.store (-1.0f);
        for (auto& t : pluginTouched) t.store (false);
        tracks.resize (8);
        publish();
    }

    //=== audio =================================================================
    bool drivesKnobsAbsolutely() const override { return true; }
    bool drivesKnobsNow() const override { return playingNow.load (std::memory_order_relaxed); }
    std::atomic<double> tempoWish { 0.0 };   // (7.6.1) a sample's tempo for the patch (Clip menu)
    double takeTempoRequest() override { return tempoWish.exchange (0.0, std::memory_order_relaxed); }

    void prepare (double sr) override { SynthModule::prepare (sr); reset(); }
    void reset() override { refreshNeeded = true; jumped = true; }

    void blockStart() override
    {
        {
            const juce::SpinLock::ScopedTryLockType sl (songLock);
            if (sl.isLocked() && published != audioSong) { audioSong = published; refreshNeeded = true; }
        }
        bpm = tempoBpm > 1.0 ? tempoBpm : 120.0;
        bps = bpm / 60.0 / juce::jmax (1000.0, sampleRate);
        hostPlays = false;
        if (hostPlayHead != nullptr)
            if (auto pos = hostPlayHead->getPosition())
                if (pos->getIsPlaying())
                    if (auto ppq = pos->getPpqPosition())
                    {
                        hostPlays = true;
                        if (std::abs (*ppq - beat) > 0.05 || ! wasPlaying) { beat = juce::jmax (0.0, *ppq); refreshNeeded = jumped = true; }
                    }
        const double seek = seekRequest.exchange (-1.0, std::memory_order_acq_rel);
        if (seek >= 0.0 && ! hostPlays) { beat = seek; refreshNeeded = jumped = true; }
        playing = hostPlays || param (pPlaying) > 0.5f;
        if (playing && ! wasPlaying) refreshNeeded = jumped = true;
        wasPlaying = playing;
        playingNow.store (playing, std::memory_order_relaxed);
        drivePluginKnobs();
    }

    // (7.6.1) hosted plugins' own knobs, once a block. A hand on one comes first: it is given back once it has been
    // still for a moment (recording with Latch: when the song stops)
    void drivePluginKnobs()
    {
        if (audioSong == nullptr) return;
        const auto now = juce::Time::getMillisecondCounter();
        for (int k = 1; k <= kAutos; ++k)
        {
            const auto& knob = audioSong->pluginKnobs[(size_t) k];
            auto& s = pluginState[(size_t) k];
            bool live = false;
            float v = 0.0f;
            if (knob.param != nullptr && playing)
                for (const auto& p : audioSong->pills)
                    if (p.kind == Kind::Auto && p.item == k && beat >= p.start && beat < p.start + p.length)
                    { live = true; v = curveAt (audioSong->curves[(size_t) k], p.curveX (beat)); }
            if (! live) { s.set = -1.0f; pluginTouched[(size_t) k].store (false, std::memory_order_relaxed); continue; }
            const float is = knob.param->getValue();
            if (s.set >= 0.0f && std::abs (is - s.set) > 2.0e-4f)
            {
                s.set = is;
                s.latched = recordMode.load (std::memory_order_relaxed) == clips::recordLatch;
                s.until = now + 350;
            }
            const bool held = s.set >= 0.0f && (s.latched || (juce::int32) (s.until - now) > 0);
            pluginTouched[(size_t) k].store (held, std::memory_order_relaxed);
            if (held) continue;
            knob.param->setValue (v);
            s.set = knob.param->getValue();
            s.latched = false;
            s.until = now;
        }
    }

    void processSample (const StereoFrame* inputs, StereoFrame* outputs) override
    {
        StereoFrame mix = inputs[0];
        auto idle = [&]
        {
            for (int k = 0; k < kRolls; ++k) outputs[1 + k] = { 0.0f, 0.0f };   // (stopped: each roll is its own)
            for (int k = 0; k < kAutos; ++k) outputs[1 + kRolls + k] = { held[k], held[k] };
            outputs[0] = mix;
            uiBeat.store (beat, std::memory_order_relaxed);
        };
        if (! playing || audioSong == nullptr) { idle(); return; }
        const auto& song = *audioSong;
        // (7.5.3) Save Region: its last seconds first (their tails), then the region once, recorded
        const int cap = captureState.load (std::memory_order_acquire);
        if ((cap == 1 || cap == 2) && ! hostPlays && beat >= captureTo)
        {
            beat = captureFrom + (beat - captureTo);
            refreshNeeded = jumped = true;
            if (cap == 1) { capturePos = 0; captureState.store (2, std::memory_order_release); }
            else { finishCapture(); idle(); return; }
        }
        // (7.5.3) the loop region: looped in Loop mode, once in Once mode
        else if (cap != 1 && cap != 2 && ! hostPlays && song.hasRegion() && beat >= song.loopTo && beat - bps < song.loopTo)
        {
            if (param (pLoop) < 0.5f) { beat = song.loopFrom + (beat - song.loopTo); refreshNeeded = jumped = true; }
            else
            {
                setParameterByIndex (pPlaying, 0.0f);
                playing = wasPlaying = false;
                playingNow.store (false, std::memory_order_relaxed);
                beat = song.loopFrom;
                idle();
                return;
            }
        }
        if (! hostPlays && cap != 1 && cap != 2 && beat >= song.endBeats)
        {
            if (param (pLoop) < 0.5f) { beat = std::fmod (beat, song.endBeats); refreshNeeded = jumped = true; }
            else
            {
                setParameterByIndex (pPlaying, 0.0f);   // Once: stop at the end, back to the start
                playing = wasPlaying = false;
                playingNow.store (false, std::memory_order_relaxed);
                beat = 0.0;
                idle();
                return;
            }
        }
        const double next = beat + 2.0 * bps;   // (a piano roll hears its Song In two samples late: the link is read a sample late, the roll acts on it the next)
        if (refreshNeeded || next >= activeUntil || beat < activeFrom)
            refreshActive (song, beat);

        // to each roll: 2 + where in its pattern, or 1 for silence (0 is "stopped")
        float rollV[kRolls];
        std::fill (rollV, rollV + kRolls, 1.0f);
        for (int a = 0; a < numActive; ++a)
        {
            const auto& p = song.pills[(size_t) active[a]];
            const double end = p.start + p.length;
            if (p.kind == Kind::Pattern)
            {
                if (next >= p.start && next < end && p.item >= 1 && p.item <= kRolls)
                    rollV[p.item - 1] = 2.0f + (float) std::fmod (next - p.start + p.offset, juce::jmax (0.25, song.loopBeats[(size_t) p.item]));
            }
            else if (p.kind == Kind::Auto)
            {
                if (beat >= p.start && beat < end && p.item >= 1 && p.item <= kAutos)
                {
                    const float byHand = hand[(size_t) p.item].load (std::memory_order_relaxed);   // (7.6.1) turned right now
                    held[p.item - 1] = byHand >= 0.0f ? byHand : curveAt (song.curves[(size_t) p.item], p.curveX (beat));
                }
            }
            else if (beat >= p.start && beat < end && p.item >= 1 && p.item <= (int) song.samples.size() && song.samples[(size_t) p.item - 1].audio != nullptr)
            {
                const auto& si = song.samples[(size_t) p.item - 1];
                const double into = (beat - p.start) * 60.0 / bpm;     // seconds into the pill
                const double t = (beat - p.start + p.offset) * 60.0 / bpm;   // ... and into the sample
                const double whole = si.seconds() * p.sound.stretch;
                const int len = si.frames();
                if (t >= 0.0 && t < whole && len > 1)
                {
                    float l = 0.0f, r = 0.0f;
                    clips::sampleAt (p.sound, *si.audio, si.rate, 0, len, t, l, r);   // (7.6.1: as it is, or treated)
                    const double left = juce::jmin ((end - beat) * 60.0 / bpm, whole - t);
                    float g = p.sound.gain * (float) juce::jmin (1.0, into / 0.003, left / 0.006);   // (no clicks at either end)
                    if (p.fadeIn > 0.0 && beat - p.start < p.fadeIn) g *= (float) std::sin (juce::MathConstants<double>::halfPi * (beat - p.start) / p.fadeIn);
                    if (p.fadeOut > 0.0 && end - beat < p.fadeOut) g *= (float) std::sin (juce::MathConstants<double>::halfPi * juce::jmax (0.0, end - beat) / p.fadeOut);
                    mix[0] += l * g;
                    mix[1] += r * g;
                }
            }
        }
        for (int k = 0; k < kRolls; ++k) outputs[1 + k] = { rollV[k], rollV[k] };
        for (int k = 0; k < kAutos; ++k) outputs[1 + kRolls + k] = { held[k], held[k] };
        outputs[0] = mix;
        if (cap == 2 && captureBuffer != nullptr)
        {
            if (capturePos < captureBuffer->getNumSamples())
            {
                captureBuffer->setSample (0, capturePos, mix[0]);
                captureBuffer->setSample (1, capturePos, mix[1]);
                ++capturePos;
            }
            else finishCapture();
        }
        beat += bps;
        uiBeat.store (beat, std::memory_order_relaxed);
    }

    //=== the model (message thread) ============================================
    std::vector<PatternItem> patterns;
    std::vector<AutoItem> autos;
    std::vector<SampleItem> samples;
    std::vector<Track> tracks;
    std::vector<Pill> pills;
    juce::StringArray skipped;                 // piano rolls left out, and why
    std::set<int> laneModules;                 // everything in the clean patterns (last check)
    std::set<int> dismissed;                   // rolls taken off by hand: they rejoin with Rescan
    std::shared_ptr<const juce::AudioBuffer<float>> joinedAudio;      // (7.6.3) a patch's one file of all its samples, until their places in it are known
    AquanodeModularAudioProcessor* owner { nullptr };
    int selfId { -1 };
    int version { 0 };                         // the card redraws when this moves
    float zoom { 10.0f };                      // the card's view: pixels a beat, where it is
    double scrollBeats { 0.0 };
    int scrollTrack { 0 };
    int rowHeight { 24 };                      // (7.5.3) the tracks' height (Y- / Y+)
    double loopStart { 0.0 }, loopEnd { 0.0 }; // (7.5.3) the loop region, beats (none: end <= start)

    //=== (7.5.3) Save Region: played (its last seconds first) and recorded ===
    // 0 idle, 1 its last seconds playing, 2 recording, 3 recorded, 4 called off
    std::atomic<int> captureState { 0 };
    std::shared_ptr<juce::AudioBuffer<float>> captureBuffer;   // (7.6.1: a long one not in memory)
    double captureFrom { 0.0 }, captureTo { 0.0 }, captureRate { 48000.0 };
    int capturePos { 0 }, captured { 0 };
    bool hostIsPlaying() const { return hostPlays; }
    // (message thread) false: nothing to play
    bool startCapture (double from, double to, double warmSeconds)
    {
        const int st = captureState.load();
        if (st == 1 || st == 2 || to <= from + 1.0e-6) return false;
        const double seconds = (to - from) * 60.0 / tempo();
        captureRate = sampleRate > 0.0 ? sampleRate : 48000.0;
        captureBuffer = longaudio::make (2, (juce::int64) std::ceil (seconds * captureRate) + 64);
        if (captureBuffer == nullptr) return false;
        captureFrom = from;
        captureTo = to;
        capturePos = 0;
        captureState.store (1, std::memory_order_release);
        seek (juce::jmax (from, to - warmSeconds * tempo() / 60.0));
        setPlaying (true);
        return true;
    }
    void cancelCapture() { int st = 1; if (! captureState.compare_exchange_strong (st, 4)) { st = 2; captureState.compare_exchange_strong (st, 4); } }
    // (audio thread) the region is in: stopped, back at its start
    void finishCapture()
    {
        captured = juce::jmax (1, capturePos);   // (7.6.1: how much of it was recorded)
        captureState.store (3, std::memory_order_release);
        setParameterByIndex (pPlaying, 0.0f);
        playing = wasPlaying = false;
        playingNow.store (false, std::memory_order_relaxed);
        beat = captureFrom;
    }
    std::atomic<double> uiBeat { 0.0 };
    std::atomic<double> seekRequest { -1.0 };
    std::atomic<bool> playingNow { false };

    bool isPlayingNow() const { return playingNow.load (std::memory_order_relaxed); }
    double tempo() const { return tempoBpm > 1.0 ? tempoBpm : 120.0; }
    void setPlaying (bool on) { setParameter ("playing", on ? 1.0f : 0.0f); }
    void seek (double b) { seekRequest.store (juce::jmax (0.0, b), std::memory_order_release); uiBeat.store (juce::jmax (0.0, b)); }

    PatternItem* pattern (int n) { for (auto& p : patterns) if (p.number == n) return &p; return nullptr; }
    AutoItem* automation (int n) { for (auto& a : autos) if (a.number == n) return &a; return nullptr; }
    const SampleItem* sample (int n) const { return n >= 1 && n <= (int) samples.size() ? &samples[(size_t) n - 1] : nullptr; }

    double songEnd() const
    {
        double e = 0.0;
        for (const auto& p : pills) e = juce::jmax (e, p.start + p.length);
        return juce::jmax (16.0, std::ceil (e / 4.0 - 1.0e-9) * 4.0);
    }
    bool hasPills (Kind k, int item) const
    {
        for (const auto& p : pills) if (p.kind == k && p.item == item) return true;
        return false;
    }
    bool itemValid (Kind k, int item) const
    {
        if (k == Kind::Pattern) { for (const auto& p : patterns) if (p.number == item) return p.valid; return false; }
        if (k == Kind::Auto)    { for (const auto& a : autos) if (a.number == item) return a.valid; return false; }
        return item >= 1 && item <= (int) samples.size();
    }
    // a new pill's length: the pattern's loop, the automation's last pill, the sample's own
    double defaultLength (Kind k, int item) const
    {
        if (k == Kind::Pattern) { for (const auto& p : patterns) if (p.number == item) return juce::jmax (1.0, p.loopBeats); return 16.0; }
        if (k == Kind::Auto) { double len = 16.0; for (const auto& p : pills) if (p.kind == k && p.item == item) len = p.length; return len; }
        if (const auto* s = sample (item)) return juce::jmax (1.0, std::ceil (s->seconds() * tempo() / 60.0));
        return 16.0;
    }
    void growTracks()
    {
        int used = 0;
        for (const auto& p : pills) used = juce::jmax (used, p.track + 1);
        const int want = juce::jlimit (8, kMaxTracks, juce::jmax (used + 2, (int) patterns.size() + (int) autos.size() + 2));
        if ((int) tracks.size() < want) tracks.resize ((size_t) want);
    }
    int firstEmptyTrack() const
    {
        for (int t = 0; t < kMaxTracks; ++t)
        {
            bool used = false;
            for (const auto& p : pills) used = used || p.track == t;
            if (! used) return t;
        }
        return 0;
    }
    int placePill (Kind k, int item, int track, double start, double length = -1.0)
    {
        Pill p;
        p.kind = k; p.item = item;
        p.track = juce::jlimit (0, kMaxTracks - 1, track);
        p.start = juce::jmax (0.0, start);
        p.length = length > 0.0 ? length : defaultLength (k, item);
        if (k == Kind::Auto)   // (7.6.1: the part of the curve its last pill plays)
            for (const auto& o : pills) if (o.kind == k && o.item == item) { p.curveFrom = o.curveFrom; p.curveTo = o.curveTo; }
        p.uid = newUid();
        pills.push_back (p);
        growTracks();
        publish();
        return (int) pills.size() - 1;
    }
    void removePill (int index)
    {
        if (index < 0 || index >= (int) pills.size()) return;
        pills.erase (pills.begin() + index);
        publish();
    }
    // (7.5.3) a pill's fades within its length
    static void fitFades (Pill& p)
    {
        p.fadeIn = juce::jlimit (0.0, p.length, p.fadeIn);
        p.fadeOut = juce::jlimit (0.0, p.length, p.fadeOut);
        if (p.fadeIn + p.fadeOut > p.length) { const double k = p.length / (p.fadeIn + p.fadeOut); p.fadeIn *= k; p.fadeOut *= k; }
    }
    // (7.5.3) Slice: the pill cut in two at this beat (false: not inside it); the right part is the last pill
    bool slicePill (int index, double cut)
    {
        if (index < 0 || index >= (int) pills.size()) return false;
        const Pill p = pills[(size_t) index];
        if (cut <= p.start + 1.0e-6 || cut >= p.start + p.length - 1.0e-6) return false;
        Pill left = p, right = p;
        const double d = cut - p.start;
        left.length = d;
        left.fadeOut = 0.0;
        right.uid = 0;
        right.start = cut;
        right.length = p.length - d;
        right.offset = p.offset + d;
        right.fadeIn = 0.0;
        const float mid = p.curveFrom + (p.curveTo - p.curveFrom) * (float) (d / p.length);
        left.curveTo = mid;
        right.curveFrom = mid;
        fitFades (left);
        fitFades (right);
        pills[(size_t) index] = left;
        pills.push_back (right);
        publish();
        return true;
    }
    // an item off the arranger, with its pills (a piano roll stays off until Rescan)
    void removeItem (Kind k, int item)
    {
        pills.erase (std::remove_if (pills.begin(), pills.end(), [&] (const Pill& p) { return p.kind == k && p.item == item; }), pills.end());
        if (k == Kind::Pattern)
        {
            for (auto it = patterns.begin(); it != patterns.end(); ++it)
                if (it->number == item) { dismissed.insert (it->rollId); patterns.erase (it); break; }
        }
        else if (k == Kind::Auto)
            autos.erase (std::remove_if (autos.begin(), autos.end(), [&] (const AutoItem& a) { return a.number == item; }), autos.end());
        else if (sample (item) != nullptr)
        {
            samples.erase (samples.begin() + (item - 1));
            for (int i = 0; i < (int) samples.size(); ++i) samples[(size_t) i].number = i + 1;
            for (auto& p : pills) if (p.kind == Kind::Sample && p.item > item) --p.item;
        }
        publish();
    }

    // (7.6.1) a knob of the patch: a module's own (param), or one of the plugin it hosts (plugin)
    struct Knob { int module { -1 }; int param { -1 }; int plugin { -1 }; juce::String label {};
                  bool operator< (const Knob& o) const { return std::tie (module, param, plugin) < std::tie (o.module, o.param, o.plugin); } };
    static juce::AudioProcessor* hostedIn (ModuleInstance* inst)
    {
        auto* h = inst != nullptr ? dynamic_cast<plugins::HostedPluginModule*> (inst->dsp.get()) : nullptr;
        return h != nullptr ? h->getPlugin() : nullptr;
    }
    // where it stands, 0..1 as its automation draws it
    float knobValue01 (const Knob& k) const
    {
        auto* inst = owner != nullptr ? owner->getInstance (k.module) : nullptr;
        if (inst == nullptr) return 0.5f;
        if (k.plugin >= 0)
        {
            auto* pl = hostedIn (inst);
            return pl != nullptr && k.plugin < pl->getParameters().size() ? juce::jlimit (0.0f, 1.0f, pl->getParameters()[k.plugin]->getValue()) : 0.5f;
        }
        if (k.param < 0 || k.param >= (int) inst->descriptor().params.size()) return 0.5f;
        const auto& spec = inst->descriptor().params[(size_t) k.param];
        return juce::jlimit (0.0f, 1.0f, (inst->dsp->getParameterBase (k.param) - spec.minValue) / juce::jmax (1.0e-9f, spec.maxValue - spec.minValue));
    }
    bool isKnobOf (const AutoItem& a, const Knob& k) const
    {
        if (a.moduleId != k.module || a.pluginParam != k.plugin) return false;
        if (k.plugin >= 0) return true;
        auto* inst = owner != nullptr ? owner->getInstance (k.module) : nullptr;
        return inst != nullptr && k.param >= 0 && k.param < (int) inst->descriptor().params.size() && inst->descriptor().params[(size_t) k.param].id == a.paramId;
    }
    AutoItem* automationOf (const Knob& k) { for (auto& a : autos) if (isKnobOf (a, k)) return &a; return nullptr; }
    // a lane for this knob, without a pill yet (nullptr: all 16 in use)
    AutoItem* newAutomation (const Knob& k)
    {
        auto* inst = owner != nullptr ? owner->getInstance (k.module) : nullptr;
        if (inst == nullptr) return nullptr;
        if (k.plugin >= 0) { auto* pl = hostedIn (inst); if (pl == nullptr || k.plugin >= pl->getParameters().size()) return nullptr; }
        else if (k.param < 0 || k.param >= (int) inst->descriptor().params.size()) return nullptr;
        int n = 0;
        for (int t = 1; t <= kAutos && n == 0; ++t) if (automation (t) == nullptr) n = t;
        if (n == 0) return nullptr;
        AutoItem a;
        a.number = n; a.moduleId = k.module; a.pluginParam = k.plugin; a.label = k.label;
        if (k.plugin < 0) a.paramId = inst->descriptor().params[(size_t) k.param].id;
        const float v = knobValue01 (k);
        a.points = { { 0.0f, v }, { 1.0f, v } };
        autos.push_back (a);
        std::sort (autos.begin(), autos.end(), [] (const AutoItem& x, const AutoItem& y) { return x.number < y.number; });
        return automation (n);
    }

    // Modulate Parameter: a knob of the patch on an automation lane of its own (false: all 16 in use)
    bool addAutomation (const Knob& k, double at)
    {
        auto* a = newAutomation (k);
        if (a == nullptr) return false;
        placePill (Kind::Auto, a->number, firstEmptyTrack(), std::floor (at / 4.0) * 4.0, 16.0);
        return true;
    }
    bool addAutomation (int moduleId, int paramIndex, const juce::String& label, double at) { return addAutomation (Knob { moduleId, paramIndex, -1, label }, at); }

    //=== (7.6.1) Record Knobs ==================================================
    // Touch writes while a knob moves, Latch from its first move until the song stops; into the pill that plays the
    // knob there, else a new one. `turned`: the knobs moved since the last call (the card's timer) and where they are
    std::atomic<int> recordMode { clips::recordOff };
    struct Turned { Knob knob; float value; };
    juce::String recordProblem;                // (all lanes in use: told once by the card)
    bool recordsNow() const { return ! takes.empty(); }
    void recordKnobs (const std::vector<Turned>& turned)
    {
        const int how = recordMode.load();
        const auto now = juce::Time::getMillisecondCounter();
        const bool rolling = isPlayingNow();
        // a hand on an automated knob is heard at once, recording or not
        for (const auto& t : turned)
            if (auto* a = automationOf (t.knob); a != nullptr && t.knob.plugin < 0 && rolling)
            {
                hand[(size_t) a->number].store (t.value);
                handUntil[(size_t) a->number] = how == clips::recordLatch ? 0 : now + 350;
                if (handUntil[(size_t) a->number] == 0 && how != clips::recordLatch) handUntil[(size_t) a->number] = 1;
            }
        for (int k = 1; k <= kAutos; ++k)
            if (hand[(size_t) k].load() >= 0.0f && (! rolling || (handUntil[(size_t) k] != 0 && (juce::int32) (now - handUntil[(size_t) k]) >= 0)))
                hand[(size_t) k].store (-1.0f);

        auto finishAll = [this]
        {
            const auto done = std::move (takes);
            takes.clear();
            for (const auto& [knob, take] : done) finishTake (knob, take);
        };
        if (how == clips::recordOff || ! rolling) { if (! takes.empty()) finishAll(); recordedTo = 0.0; return; }
        const double pos = uiBeat.load();
        if (pos < recordedTo - 1.0e-6 && ! takes.empty()) finishAll();   // (the song looped, or was set back)
        recordedTo = pos;
        for (const auto& t : turned)
        {
            auto& take = takes[t.knob];
            take.add (pos, (double) t.value);
            take.movedAt = now;
        }
        std::vector<std::pair<Knob, clips::KnobTake>> done;
        for (auto& [knob, take] : takes)
        {
            if (take.movedAt == now) continue;
            if (how == clips::recordLatch) take.add (pos, take.points.back().y);
            else if (now - take.movedAt > 350) done.push_back ({ knob, take });
        }
        for (const auto& [knob, take] : done) { takes.erase (knob); finishTake (knob, take); }
    }

    void finishTake (const Knob& knob, clips::KnobTake take)
    {
        if (take.points.empty() || owner == nullptr || owner->getInstance (knob.module) == nullptr) return;
        if (take.last - take.from < 0.02) take.add (take.from + 0.05, take.points.back().y);
        const double from = std::floor (take.from), to = juce::jmax (from + 1.0, std::ceil (take.last - 1.0e-6));
        const float first = (float) take.points.front().y;
        auto* a = automationOf (knob);
        const bool fresh = a == nullptr;
        if (fresh) a = newAutomation (knob);
        if (a == nullptr) { recordProblem = "All 16 automation lanes are in use, so " + knob.label + " was not recorded."; return; }
        const int item = a->number;
        auto freeAt = [this, from, to] (int track)
        {
            for (const auto& p : pills) if (p.track == track && p.start < to && p.start + p.length > from) return false;
            return true;
        };
        int at = -1, track = -1;
        for (int i = 0; i < (int) pills.size(); ++i)
        {
            const auto& p = pills[(size_t) i];
            if (p.kind != Kind::Auto || p.item != item) continue;
            if (at < 0 && ! p.sound.mute && take.from < p.start + p.length && take.last > p.start) at = i;
            if (track < 0 && freeAt (p.track)) track = p.track;
        }
        // the item's curve moved into a longer one: from x0 on, k of its length
        auto refit = [this, a, item] (double x0, double k)
        {
            for (auto& q : a->points) q.x = (float) (x0 + q.x * k);
            for (auto& p : pills)
                if (p.kind == Kind::Auto && p.item == item) { p.curveFrom = (float) (x0 + p.curveFrom * k); p.curveTo = (float) (x0 + p.curveTo * k); }
        };
        if (fresh)
        {
            a->points = clips::written ({}, [first] (float) { return first; }, from, to - from, take);
            placePill (Kind::Auto, item, firstEmptyTrack(), from, to - from);
            return;
        }
        if (at >= 0)
        {
            // the beats the whole curve lies on as this pill plays it, made to cover the take
            auto& p = pills[(size_t) at];
            const double total = p.length / juce::jmax (1.0e-4, (double) (p.curveTo - p.curveFrom)), begin = p.start - p.curveFrom * total;
            const double nb = juce::jmin (begin, from), ne = juce::jmax (begin + total, to);
            if (nb < begin || ne > begin + total) refit ((begin - nb) / (ne - nb), total / (ne - nb));
            const double ps = juce::jmin (p.start, from), pe = juce::jmax (p.start + p.length, to);
            p.start = ps;
            p.length = pe - ps;
            p.curveFrom = (float) juce::jlimit (0.0, 1.0, (ps - nb) / (ne - nb));
            p.curveTo = (float) juce::jlimit (0.0, 1.0, (pe - nb) / (ne - nb));
            const auto old = a->points;
            a->points = clips::written (old, [&old] (float x) { return curveAt (old, x); }, nb, ne - nb, take);
            publish();
            return;
        }
        // elsewhere in the song: a new part at the end of its curve, with a pill of its own
        double covers = 16.0;
        for (const auto& p : pills)
            if (p.kind == Kind::Auto && p.item == item) covers = p.length / juce::jmax (1.0e-4, (double) (p.curveTo - p.curveFrom));
        const bool used = hasPills (Kind::Auto, item);
        const double k = used ? covers / (covers + to - from) : 0.0;
        const auto part = clips::written ({}, [first] (float) { return first; }, from, to - from, take);
        if (used) refit (0.0, k); else a->points.clear();
        for (const auto& q : part) a->points.push_back ({ (float) (k + q.x * (1.0 - k)), q.y });
        const int i = placePill (Kind::Auto, item, track >= 0 ? track : firstEmptyTrack(), from, to - from);
        pills[(size_t) i].curveFrom = (float) k;
        pills[(size_t) i].curveTo = 1.0f;
        publish();
    }

    // Load Sample: a sound as a sample item (7.5.3: of any length. 7.6.1: a long one keeps its own rate, and is not in
    // the memory. 7.6.3: each stays a sound of its own)
    bool addSample (const juce::String& name, std::shared_ptr<const juce::AudioBuffer<float>> audio, double rate = kRate, double bpm_ = 0.0,
                    std::shared_ptr<const clips::Peaks> peaks = nullptr)
    {
        if (audio == nullptr || audio->getNumSamples() < 2) return false;
        SampleItem s;
        s.number = (int) samples.size() + 1;
        s.name = name.isNotEmpty() ? name : "Sample " + juce::String (s.number);
        s.length = audio->getNumSamples();
        s.audio = std::move (audio);
        s.rate = rate;
        s.bpm = bpm_;
        s.peaks = std::move (peaks);
        samples.push_back (s);
        publish();
        return true;
    }

    // (7.6.3) Trim Left / Trim Right: each of these pills gets a sample of its own, without what is before its start (after
    // its end); other pills keep the whole one, which goes once no pill has it. In the background
    std::shared_ptr<int> trimming { std::make_shared<int> (0) };
    void trimPills (std::vector<int> uids, bool left, std::function<void()> then = {})
    {
        if (uids.empty()) { if (then) then(); return; }
        const int uid = uids.back();
        uids.pop_back();
        const auto at = [this] (int id) -> Pill* { for (auto& p : pills) if (p.uid == id) return &p; return nullptr; };
        const auto* p = at (uid);
        const auto* s = p != nullptr && p->kind == Kind::Sample ? sample (p->item) : nullptr;
        juce::int64 from = 0, to = 0;
        const double spb = 60.0 / tempo();
        if (s == nullptr || s->audio == nullptr || ! clips::trimmedPart (p->sound, s->rate, s->frames(), p->offset * spb, (p->offset + p->length) * spb, left, from, to))
        {
            trimPills (std::move (uids), left, then);
            return;
        }
        const double gone = (double) (p->sound.reverse ? s->frames() - to : from) / s->rate * p->sound.stretch / spb;     // (in beats)
        auto peaks = std::make_shared<std::shared_ptr<const clips::Peaks>>();
        longaudio::loadInBackground ("the trimmed sample",
            [audio = s->audio, from, to, rate = s->rate, peaks] (const std::function<bool (double)>& keepGoing)
            {
                longaudio::Sound sound;
                sound.problem = "there is not enough free storage";
                sound.rate = rate;
                sound.audio = longaudio::partOf (*audio, from, to - from, keepGoing);
                if (sound.audio == nullptr) return sound;
                longaudio::packLater (*sound.audio, rate);
                *peaks = clips::Peaks::of (*sound.audio, 0, sound.audio->getNumSamples());
                return sound;
            },
            trimming, [this, at, uid, was = s->audio, peaks, gone, uids, left, then] (longaudio::Sound sound)
            {
                auto* q = at (uid);
                const auto* old = q != nullptr && q->kind == Kind::Sample ? sample (q->item) : nullptr;
                if (sound.audio == nullptr)
                    juce::NativeMessageBox::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Fruit Arranger", "The sample could not be trimmed: " + sound.problem + ".");
                else if (old != nullptr && old->audio == was)
                {
                    SampleItem n = *old;
                    const int item = q->item;
                    n.number = (int) samples.size() + 1;
                    n.length = sound.audio->getNumSamples();
                    n.audio = sound.audio;
                    n.peaks = *peaks;
                    q->offset = juce::jmax (0.0, q->offset - gone);
                    q->item = n.number;
                    q->sound.dropOwn();
                    samples.push_back (n);
                    if (! hasPills (Kind::Sample, item)) removeItem (Kind::Sample, item); else publish();
                    markSampleChanged();
                }
                trimPills (uids, left, then);
            });
    }

    // (7.6.1) the pills whose treated sound is missing, or no longer covers them, given to the renderer
    static int newUid() { static std::atomic<int> n { 0 }; return ++n; }
    bool rendersClips() const { return renderer.busy(); }
    void renderClips()
    {
        const double spb = 60.0 / tempo();
        for (auto& p : pills)
        {
            if (p.uid == 0) p.uid = newUid();
            const auto* s = p.kind == Kind::Sample ? sample (p.item) : nullptr;
            if (s == nullptr) continue;
            auto& snd = p.sound;
            if (! snd.treated()) { snd.dropOwn(); continue; }
            if (s->audio == nullptr) continue;
            const double whole = s->seconds() * snd.stretch;
            const double t0 = juce::jlimit (0.0, whole, p.offset * spb), t1 = juce::jlimit (t0, whole, (p.offset + p.length) * spb);
            if (t1 - t0 < 0.01 || (snd.own != nullptr && snd.ownFrom <= t0 + 0.002 && snd.ownTo >= t1 - 0.02)) continue;
            clips::ClipRenderer::Job j;
            j.clip = p.uid;
            j.source = s->audio;
            j.rate = s->rate;
            j.from = 0;
            j.length = s->frames();
            j.what = snd;
            j.what.dropOwn();
            j.t0 = t0;
            j.t1 = t1;
            renderer.add (std::move (j));
        }
    }

    // the audio thread's copy, made anew (message thread)
    void publish()
    {
        renderClips();   // (7.6.1)
        auto song = std::make_shared<Song>();
        for (const auto& a : autos)
            if (a.pluginParam >= 0 && a.valid && owner != nullptr && a.number >= 1 && a.number <= kAutos)
                if (auto* inst = owner->getInstance (a.moduleId))
                    if (auto* h = dynamic_cast<plugins::HostedPluginModule*> (inst->dsp.get()))
                        if (auto pl = h->sharePlugin(); pl != nullptr && a.pluginParam < pl->getParameters().size())
                            song->pluginKnobs[(size_t) a.number] = { pl, pl->getParameters()[a.pluginParam] };
        for (const auto& p : patterns) song->loopBeats[(size_t) juce::jlimit (0, kRolls, p.number)] = p.loopBeats;
        for (const auto& a : autos) song->curves[(size_t) juce::jlimit (0, kAutos, a.number)] = a.points;
        song->samples = samples;
        for (const auto& p : pills)
        {
            if (p.track >= 0 && p.track < (int) tracks.size() && tracks[(size_t) p.track].mute) continue;
            if (! itemValid (p.kind, p.item) || p.sound.mute) continue;
            song->pills.push_back (p);
        }
        std::stable_sort (song->pills.begin(), song->pills.end(), [] (const Pill& a, const Pill& b) { return a.start < b.start; });
        // A selected tail can extend past the last clip. Do not wrap at
        // the earlier song boundary while playing or capturing that tail.
        song->endBeats = loopEnd > loopStart ? juce::jmax (songEnd(), loopEnd) : songEnd();
        song->loopFrom = loopStart;
        song->loopTo = loopEnd;
        std::shared_ptr<const Song> old;
        {
            const juce::SpinLock::ScopedLockType sl (songLock);
            old = published;
            published = song;
        }
        if (old != nullptr) retired.push_back (old);
        // (freed here, never on the audio thread: only once the audio thread has let go)
        retired.erase (std::remove_if (retired.begin(), retired.end(), [] (const std::shared_ptr<const Song>& s) { return s.use_count() == 1; }),
                       retired.end());
        ++version;
        // an automation that got its first playing pill, or lost its last: its knob linked anew
        if (! inSync && owner != nullptr && playableAutos() != linkedAutos)
            owner->routingChanged();
    }

    //=== the check (message thread, every graph build) ==========================
    void sync (AquanodeModularAudioProcessor& proc, int myId, FruitArrangerLinks& links, std::set<int>& claimed)
    {
        owner = &proc;
        selfId = myId;
        const auto ids = proc.getModuleIds();
        auto typeOf = [&proc] (int id) -> juce::String { auto* i = proc.getInstance (id); return i != nullptr ? i->descriptor().typeId : juce::String(); };
        auto nameOf = [&proc] (int id) -> juce::String { auto* i = proc.getInstance (id); return i != nullptr ? i->descriptor().displayName : juce::String ("?"); };

        // the patch as a graph: what each module feeds, and what feeds it (with the kind of signal)
        std::map<int, std::vector<int>> down;
        struct In { int from; SocketKind kind; };
        std::map<int, std::vector<In>> ins;
        for (const auto& c : proc.getCables())
        {
            auto* from = proc.getInstance (c.fromModule);
            if (from == nullptr || proc.getInstance (c.toModule) == nullptr) continue;
            if (c.toSocket == "keyIn") continue;   // (7.5.1: a Key Track Midi In only follows notes - no lane's region)
            const int si = from->descriptor().outputIndexOf (c.fromSocket);
            const auto kind = si >= 0 ? from->descriptor().outputs()[(size_t) si]->kind : SocketKind::Audio;
            down[c.fromModule].push_back (c.toModule);
            ins[c.toModule].push_back ({ c.fromModule, kind });
        }
        for (const auto& pc : proc.getParamCables())
        {
            if (proc.getInstance (pc.fromModule) == nullptr || proc.getInstance (pc.toModule) == nullptr) continue;
            down[pc.fromModule].push_back (pc.toModule);
            ins[pc.toModule].push_back ({ pc.fromModule, SocketKind::Modulation });
        }
        auto stops = [&] (int id) { const auto t = typeOf (id); return t == "io.audioOut" || t == "util.fruitarranger"; };

        // every piano roll's region: all it reaches, up to the Audio Out (and any arranger)
        std::vector<int> rolls;
        for (int id : ids) if (typeOf (id) == "util.pianoroll") rolls.push_back (id);
        std::map<int, std::set<int>> region;
        std::map<int, std::vector<int>> rollsOf;   // module -> the rolls whose region holds it
        for (int r : rolls)
        {
            auto& reg = region[r];
            std::vector<int> todo { r };
            while (! todo.empty())
            {
                const int at = todo.back();
                todo.pop_back();
                for (int d : down[at])
                    if (d != r && ! stops (d) && reg.insert (d).second)
                        todo.push_back (d);
            }
            for (int m : reg) rollsOf[m].push_back (r);
        }
        // (6.9.14) only the lanes whose sound goes into this arranger's Lanes In belong to it
        // (Add and Rescan first move a clean lane's cables from the Audio Out over to it)
        std::set<int> intoLanes;
        for (const auto& c : proc.getCables())
            if (c.toModule == myId && c.toSocket == "lanesIn") intoLanes.insert (c.fromModule);
        auto reachesLanes = [&] (int r)
        {
            if (adopting || intoLanes.count (r) > 0) return true;
            for (int m : region[r]) if (intoLanes.count (m) > 0) return true;
            return false;
        };
        auto rollLabel = [&] (int r) -> juce::String
        {
            for (const auto& p : patterns) if (p.rollId == r) return "Piano Roll " + juce::String (p.number);
            return "a Piano Roll";
        };
        // why a roll is not clean (empty: clean)
        auto problemOf = [&] (int r) -> juce::String
        {
            const auto& reg = region[r];
            for (int m : reg)
            {
                if (rollsOf[m].size() > 1)
                {
                    const int other = rollsOf[m][0] == r ? rollsOf[m][1] : rollsOf[m][0];
                    return "shares " + nameOf (m) + " with " + rollLabel (other);
                }
                for (const auto& in : ins[m])
                {
                    if (in.from == r || reg.count (in.from) > 0) continue;
                    if (typeOf (in.from) == "util.pianoroll") return nameOf (m) + " also gets notes from " + rollLabel (in.from);
                    if (! rollsOf[in.from].empty()) return "shares " + nameOf (m) + " with " + rollLabel (rollsOf[in.from][0]);
                    if (in.kind == SocketKind::Audio) return nameOf (in.from) + " sends sound into " + nameOf (m) + " from outside";
                    if (in.kind == SocketKind::Midi) return nameOf (in.from) + " sends notes into " + nameOf (m) + " from outside";
                }
            }
            return {};
        };

        bool changed = false;
        // new clean piano rolls join by themselves, with the lowest free number
        skipped.clear();
        for (int r : rolls)
        {
            bool bound = false;
            for (const auto& p : patterns) bound = bound || p.rollId == r;
            if (bound) continue;
            if (claimed.count (r) > 0) continue;          // (on another Fruit Arranger)
            if (! reachesLanes (r)) continue;              // (6.9.14: not this arranger's lane)
            const auto why = problemOf (r);
            if (why.isNotEmpty() || dismissed.count (r) > 0)
            {
                if (why.isNotEmpty()) skipped.add ("A Piano Roll (" + namesOf (proc, region[r], r) + ") is left out: " + why);
                continue;
            }
            int n = 0;
            for (int k = 1; k <= kRolls && n == 0; ++k) if (pattern (k) == nullptr) n = k;
            if (n == 0) { skipped.add ("A Piano Roll is left out: all 16 patterns are in use"); continue; }
            PatternItem p;
            p.number = n;
            p.rollId = r;
            patterns.push_back (p);
            changed = true;
        }
        std::sort (patterns.begin(), patterns.end(), [] (const PatternItem& a, const PatternItem& b) { return a.number < b.number; });

        laneModules.clear();
        for (auto& p : patterns)
        {
            auto* inst = proc.getInstance (p.rollId);
            auto* roll = inst != nullptr ? dynamic_cast<PianoRollModule*> (inst->dsp.get()) : nullptr;
            juce::String problem;
            const bool free = roll != nullptr && claimed.count (p.rollId) == 0 && ! reachesLanes (p.rollId);
            if (roll == nullptr) problem = "its Piano Roll was deleted";
            else if (claimed.count (p.rollId) > 0) problem = "it is on another Fruit Arranger";
            else if (free) problem = "its sound does not go into Lanes In";   // (6.9.14: it plays on its own meanwhile)
            else problem = problemOf (p.rollId);
            const bool valid = problem.isEmpty();
            const auto name = roll != nullptr ? namesOf (proc, region[p.rollId], p.rollId) : p.name;
            const double loop = roll != nullptr ? roll->loopLengthBeats() : p.loopBeats;
            if (valid != p.valid || problem != p.problem || name != p.name || loop != p.loopBeats) changed = true;
            p.valid = valid; p.problem = problem; p.name = name; p.loopBeats = loop;
            if (roll != nullptr && claimed.count (p.rollId) == 0 && ! free)
            {
                roll->arrangerNumber.store (p.number, std::memory_order_relaxed);
                links.songs.push_back ({ myId, p.number - 1, p.rollId });   // (crossed out too: silent in the song, not its own)
                claimed.insert (p.rollId);
                if (valid)
                    for (int m : region[p.rollId]) { laneModules.insert (m); links.aligned.push_back (m); }
            }
        }

        for (auto& a : autos)
        {
            auto* inst = proc.getInstance (a.moduleId);
            int index = -1;
            if (inst != nullptr)
                for (int k = 0; k < (int) inst->descriptor().params.size(); ++k)
                    if (inst->descriptor().params[(size_t) k].id == a.paramId) { index = k; break; }
            if (a.pluginParam >= 0)   // (7.6.1) a hosted plugin's own knob
            {
                auto* pl = hostedIn (inst);
                index = pl != nullptr && a.pluginParam < pl->getParameters().size() ? a.pluginParam : -1;
            }
            const juce::String problem = inst == nullptr ? "its module was deleted" : index < 0 ? "its knob is gone" : juce::String();
            if ((problem.isEmpty()) != a.valid || problem != a.problem) changed = true;
            a.valid = problem.isEmpty();
            a.problem = problem;
        }
        // (a knob is linked only while its automation has a pill that plays: else it is left to itself)
        linkedAutos = playableAutos();
        for (const auto& a : autos)
            if (a.valid && a.pluginParam < 0 && linkedAutos.count (a.number) > 0)
                for (int k = 0; k < (int) proc.getInstance (a.moduleId)->descriptor().params.size(); ++k)
                    if (proc.getInstance (a.moduleId)->descriptor().params[(size_t) k].id == a.paramId)
                    { links.knobs.push_back ({ myId, a.number - 1, a.moduleId, k }); break; }

        links.aligned.push_back (myId);
        for (int id : ids) if (typeOf (id) == "io.audioOut") links.aligned.push_back (id);
        growTracks();
        inSync = true;
        for (const auto& a : autos) changed = changed || a.pluginParam >= 0;   // (7.6.1: the plugins' knobs looked up anew)
        if (changed) publish();
        else ++version;
        inSync = false;
    }

    // the automations with a pill that plays (an unmuted track)
    std::set<int> playableAutos() const
    {
        std::set<int> s;
        for (const auto& p : pills)
            if (p.kind == Kind::Auto && ! p.sound.mute && ! (p.track >= 0 && p.track < (int) tracks.size() && tracks[(size_t) p.track].mute))
                s.insert (p.item);
        return s;
    }
    std::set<int> linkedAutos;
    bool inSync { false };
    bool adopting { false };   // (6.9.14) Add / Rescan: lanes join before they are wired to Lanes In

    // a pattern's name: the synths its roll plays
    static juce::String namesOf (AquanodeModularAudioProcessor& proc, const std::set<int>& reg, int roll)
    {
        juce::StringArray names;
        for (const auto& c : proc.getCables())
            if (c.fromModule == roll && reg.count (c.toModule) > 0)
                if (auto* i = proc.getInstance (c.toModule))
                    names.addIfNotAlreadyThere (i->descriptor().displayName);
        return names.isEmpty() ? juce::String ("nothing yet") : names.joinIntoString (" + ");
    }

    // Add (from the sidebar) and Rescan: a first pill for every pattern without
    // one, the patterns' cables into the Audio Out moved over to Lanes In, and
    // the arranger into an Audio Out
    void adopt (AquanodeModularAudioProcessor& proc)
    {
        dismissed.clear();
        adopting = true;                // (every clean piano roll on it, connected to Lanes In or not yet)
        proc.routingChanged();          // (a fresh check)
        adopting = false;
        for (const auto& p : patterns)
            if (p.valid && ! hasPills (Kind::Pattern, p.number))
                placePill (Kind::Pattern, p.number, firstEmptyTrack(), 0.0);
        const auto lanes = laneModules;
        std::vector<std::pair<int, juce::String>> moved;
        for (int i = (int) proc.getCables().size() - 1; i >= 0; --i)
        {
            const auto c = proc.getCables()[(size_t) i];
            auto* to = proc.getInstance (c.toModule);
            if (to == nullptr || to->descriptor().typeId != "io.audioOut" || lanes.count (c.fromModule) == 0) continue;
            moved.push_back ({ c.fromModule, c.fromSocket });
            proc.removeCable (i);
        }
        for (const auto& m : moved) proc.addCable (m.first, m.second, selfId, "lanesIn");
        int out = -1;
        for (int id : proc.getModuleIds())
            if (auto* i = proc.getInstance (id); i != nullptr && i->descriptor().typeId == "io.audioOut") { out = id; break; }
        if (out < 0)
        {
            auto* me = proc.getInstance (selfId);
            const auto at = me != nullptr ? me->position + juce::Point<int> (preferredModuleWidth() + 80, 0) : juce::Point<int> (900, 60);
            out = proc.addModule ("io.audioOut", at);
        }
        bool wired = false;
        for (const auto& c : proc.getCables()) wired = wired || (c.fromModule == selfId && c.toModule == out);
        if (! wired) proc.addCable (selfId, "audioOut", out, "audioIn");
        publish();
    }

    //=== saved with the patch ====================================================
    // one file of all its samples, one after the other, as ever - or, with a long one among them, a file each (7.6.3)
    bool hasAudioToSave() const override { for (const auto& s : samples) if (s.frames() > 1) return true; return false; }
    bool keepsSoundsApart() const override { for (const auto& s : samples) if (s.audio != nullptr && longaudio::isLong (*s.audio)) return true; return false; }
    std::shared_ptr<const juce::AudioBuffer<float>> getAudioToSave (double& rate) const override
    {
        rate = kRate;
        juce::int64 total = 0;
        for (const auto& s : samples) total += s.length;
        if (total < 2) return nullptr;
        if (samples.size() == 1 && samples[0].frames() == samples[0].length && samples[0].audio->getNumChannels() == 2) return samples[0].audio;
        auto all = longaudio::make (2, total);
        int at = 0;
        for (const auto& s : samples)
        {
            for (int c = 0; all != nullptr && c < 2 && s.frames() > 0; ++c) all->copyFrom (c, at, *s.audio, juce::jmin (c, s.audio->getNumChannels() - 1), 0, s.frames());
            at += s.length;
        }
        return all;
    }
    std::vector<HeldSound> holdSounds() const override
    {
        std::vector<HeldSound> all;
        if (hasAudioToSave()) for (const auto& s : samples) all.push_back ({ s.audio, s.rate });
        return all;
    }
    void giveSounds (std::vector<HeldSound> sounds) override
    {
        for (size_t i = 0; i < samples.size() && i < sounds.size(); ++i)
            if (sounds[i].audio != nullptr) { samples[i].audio = sounds[i].audio; samples[i].length = sounds[i].audio->getNumSamples(); }
        quietPublish();
    }
    void restoreSavedAudio (std::shared_ptr<juce::AudioBuffer<float>> audio, double rate) override
    {
        if (audio != nullptr && std::abs (rate - kRate) > 1.0 && audio->getNumSamples() > 1)
            audio = std::make_shared<juce::AudioBuffer<float>> (SamplerModule::resample (*audio, 0, audio->getNumSamples() - 1, rate / kRate));
        joinedAudio = audio;
        takeJoined();
        quietPublish();
    }
    // the samples' places in the one file: they stay in it
    void takeJoined()
    {
        if (joinedAudio == nullptr || samples.empty()) return;
        struct Part { std::shared_ptr<const juce::AudioBuffer<float>> all; juce::AudioBuffer<float> here; };
        for (auto& s : samples)
        {
            const int n = juce::jmin (s.length, joinedAudio->getNumSamples() - s.offset);
            if (s.audio != nullptr || n < 2) continue;
            auto part = std::make_shared<Part>();
            part->all = joinedAudio;
            float* ch[2] { const_cast<float*> (joinedAudio->getReadPointer (0, s.offset)), const_cast<float*> (joinedAudio->getReadPointer (joinedAudio->getNumChannels() > 1 ? 1 : 0, s.offset)) };
            part->here = juce::AudioBuffer<float> (ch, 2, n);
            s.audio = { part, &part->here };
        }
        joinedAudio = nullptr;
    }
    // (while a patch or an undo step is being put back: no graph build from here)
    void quietPublish() { const bool was = inSync; inSync = true; publish(); inSync = was; }

    juce::String saveCustomState() const override
    {
        juce::XmlElement x ("FruitArranger");
        x.setAttribute ("v", 1);
        x.setAttribute ("zoom", (double) zoom);
        x.setAttribute ("scroll", scrollBeats);
        x.setAttribute ("scrollTrack", scrollTrack);
        if (const int r = recordMode.load(); r != 0) x.setAttribute ("record", r);   // (7.6.1)
        if (rowHeight != 24) x.setAttribute ("rowH", rowHeight);
        if (loopEnd > loopStart) { x.setAttribute ("loopS", loopStart); x.setAttribute ("loopE", loopEnd); }
        for (const auto& p : patterns) { auto* e = x.createNewChildElement ("P"); e->setAttribute ("n", p.number); e->setAttribute ("roll", p.rollId); e->setAttribute ("name", p.name); e->setAttribute ("loop", p.loopBeats); }
        for (const auto& a : autos)
        {
            auto* e = x.createNewChildElement ("A");
            e->setAttribute ("n", a.number); e->setAttribute ("module", a.moduleId); e->setAttribute ("param", a.paramId); e->setAttribute ("label", a.label);
            juce::StringArray pts;
            for (const auto& q : a.points) pts.add (juce::String (q.x, 6) + ":" + juce::String (q.y, 4));   // (7.6.1: x finer, for recorded curves)
            if (a.pluginParam >= 0) e->setAttribute ("plugin", a.pluginParam);
            e->setAttribute ("points", pts.joinIntoString (","));
        }
        int at = 0;
        for (const auto& s : samples) { auto* e = x.createNewChildElement ("S"); e->setAttribute ("name", s.name); e->setAttribute ("offset", at); at += s.length; e->setAttribute ("length", s.length);
                                         if (s.rate != kRate) e->setAttribute ("rate", s.rate);
                                         if (s.bpm > 0.0) e->setAttribute ("bpm", s.bpm); }
        for (const auto& t : tracks) { auto* e = x.createNewChildElement ("T"); e->setAttribute ("mute", t.mute ? 1 : 0); }
        for (const auto& p : pills)
        {
            auto* e = x.createNewChildElement ("C");
            e->setAttribute ("k", (int) p.kind); e->setAttribute ("i", p.item); e->setAttribute ("t", p.track);
            e->setAttribute ("s", p.start); e->setAttribute ("l", p.length);
            if (p.offset != 0.0) e->setAttribute ("o", p.offset);
            if (p.fadeIn > 0.0) e->setAttribute ("fi", p.fadeIn);
            if (p.fadeOut > 0.0) e->setAttribute ("fo", p.fadeOut);
            if (p.curveFrom != 0.0f || p.curveTo != 1.0f) { e->setAttribute ("c0", (double) p.curveFrom); e->setAttribute ("c1", (double) p.curveTo); }
            p.sound.write (*e);   // (7.6.1)
        }
        for (int r : dismissed) x.createNewChildElement ("D")->setAttribute ("roll", r);
        return x.toString (juce::XmlElement::TextFormat().singleLine().withoutHeader());
    }
    void loadCustomState (const juce::String& state) override
    {
        auto x = juce::parseXML (state);
        if (x == nullptr || ! x->hasTagName ("FruitArranger")) return;
        patterns.clear(); autos.clear(); samples.clear(); tracks.clear(); pills.clear(); dismissed.clear();
        zoom = (float) juce::jlimit ((double) kMinZoom, (double) kMaxZoom, x->getDoubleAttribute ("zoom", 10.0));
        scrollBeats = juce::jmax (0.0, x->getDoubleAttribute ("scroll", 0.0));
        scrollTrack = juce::jmax (0, x->getIntAttribute ("scrollTrack", 0));
        rowHeight = juce::jlimit (kMinRowH, kMaxRowH, x->getIntAttribute ("rowH", 24));
        recordMode.store (juce::jlimit (0, 2, x->getIntAttribute ("record", 0)));
        takes.clear();
        loopStart = juce::jmax (0.0, x->getDoubleAttribute ("loopS", 0.0));
        loopEnd = juce::jmax (0.0, x->getDoubleAttribute ("loopE", 0.0));
        for (auto* e : x->getChildIterator())
        {
            if (e->hasTagName ("P"))
            {
                PatternItem p;
                p.number = juce::jlimit (1, kRolls, e->getIntAttribute ("n", 1));
                p.rollId = e->getIntAttribute ("roll", -1);
                p.name = e->getStringAttribute ("name", "Piano Roll");
                p.loopBeats = juce::jmax (1.0, e->getDoubleAttribute ("loop", 16.0));
                if (pattern (p.number) == nullptr) patterns.push_back (p);
            }
            else if (e->hasTagName ("A"))
            {
                AutoItem a;
                a.number = juce::jlimit (1, kAutos, e->getIntAttribute ("n", 1));
                a.moduleId = e->getIntAttribute ("module", -1);
                a.paramId = e->getStringAttribute ("param");
                a.label = e->getStringAttribute ("label");
                a.pluginParam = e->getIntAttribute ("plugin", -1);
                for (const auto& tok : juce::StringArray::fromTokens (e->getStringAttribute ("points"), ",", ""))
                    a.points.push_back ({ juce::jlimit (0.0f, 1.0f, tok.upToFirstOccurrenceOf (":", false, false).getFloatValue()),
                                          juce::jlimit (0.0f, 1.0f, tok.fromFirstOccurrenceOf (":", false, false).getFloatValue()) });
                if (a.points.empty()) a.points = { { 0.0f, 0.5f }, { 1.0f, 0.5f } };
                if (automation (a.number) == nullptr) autos.push_back (a);
            }
            else if (e->hasTagName ("S"))
            {
                SampleItem s;
                s.number = (int) samples.size() + 1;
                s.name = e->getStringAttribute ("name");
                s.offset = juce::jmax (0, e->getIntAttribute ("offset"));
                s.length = juce::jmax (0, e->getIntAttribute ("length"));
                s.rate = juce::jlimit (1000.0, 768000.0, e->getDoubleAttribute ("rate", kRate));
                s.bpm = juce::jmax (0.0, e->getDoubleAttribute ("bpm", 0.0));
                samples.push_back (s);
            }
            else if (e->hasTagName ("T")) { Track t; t.mute = e->getIntAttribute ("mute") != 0; tracks.push_back (t); }
            else if (e->hasTagName ("C"))
            {
                Pill p;
                p.kind = (Kind) juce::jlimit (0, 2, e->getIntAttribute ("k"));
                p.item = e->getIntAttribute ("i", 1);
                p.track = juce::jlimit (0, kMaxTracks - 1, e->getIntAttribute ("t"));
                p.start = juce::jmax (0.0, e->getDoubleAttribute ("s"));
                p.length = juce::jmax (1.0 / 64.0, e->getDoubleAttribute ("l", 16.0));
                p.offset = e->getDoubleAttribute ("o", 0.0);
                p.fadeIn = juce::jmax (0.0, e->getDoubleAttribute ("fi", 0.0));
                p.fadeOut = juce::jmax (0.0, e->getDoubleAttribute ("fo", 0.0));
                p.curveFrom = (float) juce::jlimit (0.0, 1.0, e->getDoubleAttribute ("c0", 0.0));
                p.curveTo = (float) juce::jlimit (0.0, 1.0, e->getDoubleAttribute ("c1", 1.0));
                p.sound.read (*e);
                pills.push_back (p);
            }
            else if (e->hasTagName ("D")) dismissed.insert (e->getIntAttribute ("roll", -1));
        }
        std::sort (patterns.begin(), patterns.end(), [] (const PatternItem& a, const PatternItem& b) { return a.number < b.number; });
        std::sort (autos.begin(), autos.end(), [] (const AutoItem& a, const AutoItem& b) { return a.number < b.number; });
        growTracks();
        takeJoined();
        quietPublish();
    }

    //=== the card ==============================================================
    std::unique_ptr<juce::Component> createExtraContentComponent() override;
    int extraContentHeight() const override { return juce::jlimit (kMinH, kMaxH, (int) std::lround (getParameter ("viewH"))); }
    int preferredModuleWidth() const override { return juce::jlimit (kMinW, kMaxW, (int) std::lround (getParameter ("viewW"))); }

    static ModuleDescriptor descriptor()
    {
        ModuleDescriptor d;
        d.typeId = "util.fruitarranger";
        d.displayName = "Fruit Arranger";
        d.searchKeywords = "arranger playlist song timeline tracks fruit daw piano roll automation clips samples arrange record knobs slice stretch fade mp3";
        d.description =
            "The playlist of a song made in the patch: every piano roll with the synths it plays (and all after them) is a "
            "pattern, numbered in its sidebar. Pills of patterns, knob automation and samples go on any track: highlight one "
            "(in the sidebar, by playing with its piano roll, or by tapping a pill), then tap an empty spot to place another. "
            "Drag to move, drag the right end to lengthen, tap twice to delete. Modulate Parameter: turn a knob anywhere, "
            "press it, and draw the knob's curve. Load Sample for audio pills. Only clean patterns play: nothing shared "
            "between two piano rolls' chains and no sound from outside; what fails is crossed out until it is fixed. "
            "Added from the sidebar it moves the patterns' cables into the Audio Out over to Lanes In. Inside its patterns "
            "latency compensation is always on. Own Play / Stop, or the host's transport. Zoom both ways; samples show their "
            "waveform, with fade handles at the top of their ends. The mode list has Select, Slice, Copy, Stretch, Fade, Level, Mute, "
            "Erase and Draw Curve, Clip has more for what is selected. Record Knobs writes the knobs you turn while the song plays. "
            "Drag the red ruler to select a region, move the middle or resize either edge, tap it twice to clear it; Save Region "
            "saves it as FLAC (16 bit, 48 kHz, level 8).";
        d.section = ModuleSection::Utility;
        d.sockets = { audioIn ("lanesIn", "Lanes In"), audioOut ("audioOut", "Audio Out"), tempoIn() };   // (6.9.10: tempo per lane)
        for (int k = 0; k < kRolls; ++k) d.sockets.push_back (hiddenSocket (modOut ("roll" + juce::String (k + 1), "Roll " + juce::String (k + 1))));
        for (int k = 0; k < kAutos; ++k) d.sockets.push_back (hiddenSocket (unipolarOut ("auto" + juce::String (k + 1), "Auto " + juce::String (k + 1))));
        d.params = {
            makeRotary ("playing", "Playing", 0.0f, 1.0f, 0.0f, 9, {}, false, 1.0f).hide().noMod(),
            makeCombo ("loop", "Mode", { "Loop", "Once" }, 0, 9, 2).hide().noMod(),
            makeCombo ("look", "Look", { "Aquanode", "Fruit" }, 0, 9, 2).hide().noMod(),
            makeRotary ("viewW", "Width", (float) kMinW, (float) kMaxW, (float) kDefaultW, 9, {}, false, 1.0f).hide().noMod(),
            makeRotary ("viewH", "Height", (float) kMinH, (float) kMaxH, (float) kDefaultH, 9, {}, false, 1.0f).hide().noMod() };
        return d;
    }

private:
    void refreshActive (const Song& song, double from)
    {
        numActive = 0;
        for (int i = 0; i < (int) song.pills.size() && numActive < kMaxActive; ++i)
        {
            const auto& p = song.pills[(size_t) i];
            if (p.start < from + 1.0 && p.start + p.length > from) active[numActive++] = i;
        }
        activeFrom = from;
        activeUntil = from + 1.0;
        if (jumped)
        {
            // the knobs where their automation has them here: in a pill, after one (its end), or before the first (its start)
            for (int k = 1; k <= kAutos; ++k)
            {
                const Pill* last = nullptr;
                const Pill* first = nullptr;
                for (const auto& p : song.pills)
                {
                    if (p.kind != Kind::Auto || p.item != k) continue;
                    if (first == nullptr) first = &p;
                    if (p.start <= from) last = &p;
                }
                const auto& c = song.curves[(size_t) k];
                if (last != nullptr) held[k - 1] = curveAt (c, last->curveX (from));
                else if (first != nullptr) held[k - 1] = curveAt (c, first->curveFrom);
            }
        }
        refreshNeeded = jumped = false;
    }

    // shared
    mutable juce::SpinLock songLock;
    std::shared_ptr<const Song> published;
    std::vector<std::shared_ptr<const Song>> retired;   // message thread

    // audio thread
    std::shared_ptr<const Song> audioSong;
    double beat { 0.0 }, bpm { 120.0 }, bps { 0.0 }, activeFrom { 1.0e9 }, activeUntil { -1.0 };
    bool playing { false }, wasPlaying { false }, hostPlays { false }, refreshNeeded { true }, jumped { true };
    int active[kMaxActive] {};
    int numActive { 0 };
    float held[kAutos] {};
    struct PluginState { float set { -1.0f }; bool latched { false }; juce::uint32 until { 0 }; };
    std::array<PluginState, kAutos + 1> pluginState;

public:
    std::array<std::atomic<bool>, kAutos + 1> pluginTouched;   // (7.6.1) a hand on an automated plugin knob right now

private:
    // (7.6.1) message thread (hand: read by the audio thread; below 0: nobody has it)
    std::array<std::atomic<float>, kAutos + 1> hand;
    std::array<juce::uint32, kAutos + 1> handUntil {};
    std::map<Knob, clips::KnobTake> takes;
    double recordedTo { 0.0 };
    clips::ClipRenderer renderer;
};

//==============================================================================
// the check, once per graph build, for every arranger in the patch (the first
// claims a piano roll; a second arranger crosses it out)
void fruitArrangerSync (AquanodeModularAudioProcessor& proc, FruitArrangerLinks& links)
{
    std::set<int> claimed;
    for (int id : proc.getModuleIds())
        if (auto* inst = proc.getInstance (id))
            if (auto* a = dynamic_cast<FruitArrangerModule*> (inst->dsp.get()))
                a->sync (proc, id, links, claimed);
}

// From the sidebar: the arranger with every clean piano roll on it, wired in
int fruitArrangerAddWithLanes (AquanodeModularAudioProcessor& proc, juce::Point<int> at)
{
    const int id = proc.addModule ("util.fruitarranger", at);
    if (auto* inst = proc.getInstance (id))
        if (auto* a = dynamic_cast<FruitArrangerModule*> (inst->dsp.get()))
            a->adopt (proc);
    return id;
}

//==============================================================================
// The card
//==============================================================================
namespace
{
    class ArrangerView final : public juce::Component, public plugins::PatchEditRequester,
                               public aquanode::ExtraContentParamListener, private juce::Timer
    {
    public:
        explicit ArrangerView (FruitArrangerModule& m) : module (&m)
        {
            for (auto* b : { &playButton, &startButton, &loopButton, &zoomOut, &zoomIn, &lookButton, &rescanButton, &modulateButton, &loadButton,
                             &rowsDown, &rowsUp, &clipButton, &saveButton })
            {
                addAndMakeVisible (b);
                b->setColour (juce::TextButton::buttonColourId, juce::Colour (0xff22303a));
                b->setColour (juce::TextButton::textColourOffId, juce::Colours::white.withAlpha (0.88f));
            }
            playButton.setTooltip ("Play / Stop the song (with a host playing, its transport leads)");
            startButton.setTooltip ("Back to the start");
            loopButton.setTooltip ("Loop the song, or play it Once");
            rescanButton.setTooltip ("Take in new piano rolls: a first pill each, and their cables into the Audio Out moved over to Lanes In");
            modulateButton.setTooltip ("Modulate Parameter: turn a knob anywhere in the patch, then press this - an automation track for it appears; draw its curve below");
            loadButton.setTooltip ("Load a sound as a sample to place on the tracks (kept with the patch)");
            lookButton.setTooltip ("Switch the look: Aquanode's or Fruit DAW's playlist");
            lookButton.onClick = [this] { if (auto* a = arr()) { a->setParameter ("look", fruitLook() ? 0.0f : 1.0f); applyButtonLook(); repaint(); } };
            // Play from here; Stop goes back to where Play began (|< to the start)
            playButton.onClick = [this]
            {
                auto* a = arr();
                if (a == nullptr) return;
                if (a->isPlayingNow() || a->getParameter ("playing") > 0.5f) { a->setPlaying (false); a->seek (playFrom); }
                else
                {
                    playFrom = a->uiBeat.load();
                    if (a->loopEnd > a->loopStart && (playFrom < a->loopStart || playFrom >= a->loopEnd))
                    {
                        playFrom = a->loopStart;
                        a->seek (playFrom);
                    }
                    a->setPlaying (true);
                }
            };
            startButton.onClick = [this] { if (auto* a = arr()) a->seek (0.0); };
            loopButton.onClick = [this] { if (auto* a = arr()) a->setParameter ("loop", a->getParameter ("loop") > 0.5f ? 0.0f : 1.0f); };
            zoomIn.onClick = [this] { setZoom (zoomNow() * 1.4f); };
            zoomOut.onClick = [this] { setZoom (zoomNow() / 1.4f); };
            rescanButton.onClick = [this]
            {
                if (requestPatchEdit == nullptr) return;
                requestPatchEdit ([] (AquanodeModularAudioProcessor& proc, int id)
                {
                    if (auto* inst = proc.getInstance (id))
                        if (auto* a = dynamic_cast<FruitArrangerModule*> (inst->dsp.get())) a->adopt (proc);
                });
            };
            modulateButton.onClick = [this] { modulate(); };
            loadButton.onClick = [this] { loadSample(); };
            // (7.5.3) the tracks' height, the Slice and Copy tools, Save Region
            rowsDown.setTooltip ("Lower tracks (Alt + wheel)");
            rowsUp.setTooltip ("Taller tracks (Alt + wheel)");
            rowsDown.onClick = [this] { setRowHeight ((float) rowHNow() / 1.3f); };
            rowsUp.onClick = [this] { setRowHeight ((float) rowHNow() * 1.3f); };
            // (7.6.1) the editing modes, the grid and the recording of knobs, each from a list
            for (int i = 0; i < clips::numTools; ++i) toolBox.addItem (clips::toolNames()[i], i + 1);
            toolBox.setSelectedId (1, juce::dontSendNotification);
            toolBox.setTooltip (clips::toolHelp (0));
            toolBox.onChange = [this] { tool = juce::jmax (0, toolBox.getSelectedId() - 1); toolBox.setTooltip (clips::toolHelp (tool)); repaint(); };
            for (const auto& c : clips::snapChoices()) snapBox.addItem (c.name, snapBox.getNumItems() + 1);
            snapBox.setSelectedId (1, juce::dontSendNotification);
            snapBox.setTooltip ("The grid pills snap to (Auto follows the zoom)");
            snapBox.onChange = [this] { snapChoice = clips::snapChoices()[(size_t) juce::jmax (0, snapBox.getSelectedId() - 1)].beats; repaint(); };
            for (const char* n : { "Record Knobs: Off", "Record Knobs: Touch", "Record Knobs: Latch" }) recordBox.addItem (n, recordBox.getNumItems() + 1);
            recordBox.setTooltip ("Play the song and turn any knob in the patch: its moves become an automation pill. Touch writes while a knob moves, "
                                  "Latch from its first move until the song stops. In a pill of that knob they replace what was there");
            recordBox.onChange = [this] { if (auto* a = arr()) { a->recordMode.store (recordBox.getSelectedId() - 1); applyButtonLook(); } };
            clipButton.setTooltip ("Clip: what can be done to the selected pills - pitch, level, stretch, fades, reverse, curve shapes, mute, duplicate, delete");
            clipButton.onClick = [this] { clipMenu(); };
            for (auto* c : { &toolBox, &snapBox, &recordBox }) addAndMakeVisible (c);
            saveButton.setTooltip ("Save Region: the loop region (drag along the top of the ruler; the whole song without one) played and saved "
                                   "as FLAC, 16 bit, 48 kHz, compression level 8 - looping seamlessly: its last seconds play first, so their "
                                   "tails are in its start. Press again to call it off");
            saveButton.onClick = [this] { saveRegion(); };
            addAndMakeVisible (grip);
            applyButtonLook();
            startTimerHz (30);
        }

        FruitArrangerModule* arr() const { return dynamic_cast<FruitArrangerModule*> (module.get()); }
        bool fruitLook() const { auto* a = arr(); return a != nullptr && a->getParameter ("look") > 0.5f; }
        bool buttonsFruit { false };
        void applyButtonLook()
        {
            const bool f = fruitLook();
            buttonsFruit = f;
            for (auto* b : { &playButton, &startButton, &loopButton, &zoomOut, &zoomIn, &lookButton, &rescanButton, &modulateButton, &loadButton,
                             &rowsDown, &rowsUp, &clipButton, &saveButton })
            {
                b->setColour (juce::TextButton::buttonColourId, f ? fruitlook::nameBtn : juce::Colour (0xff22303a));
                b->setColour (juce::TextButton::textColourOffId, f ? fruitlook::darkText : juce::Colours::white.withAlpha (0.88f));
                if (f) { b->setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff1fd5c9)); b->setColour (juce::TextButton::textColourOnId, fruitlook::darkText); }
                else { b->removeColour (juce::TextButton::buttonOnColourId); b->removeColour (juce::TextButton::textColourOnId); }
            }
            auto* a = arr();
            const bool rec = a != nullptr && a->recordMode.load() != 0;
            for (auto* c : { &toolBox, &snapBox, &recordBox })   // (7.6.1)
            {
                const bool red = rec && c == &recordBox;
                c->setColour (juce::ComboBox::backgroundColourId, red ? juce::Colour (0xffa8433f) : f ? fruitlook::nameBtn : juce::Colour (0xff22303a));
                c->setColour (juce::ComboBox::textColourId, red ? juce::Colours::white : f ? fruitlook::darkText : juce::Colours::white.withAlpha (0.88f));
                c->setColour (juce::ComboBox::arrowColourId, f && ! red ? fruitlook::darkText : juce::Colours::white.withAlpha (0.7f));
                c->setColour (juce::ComboBox::outlineColourId, juce::Colours::white.withAlpha (f ? 0.0f : 0.14f));
            }
            lookButton.setButtonText (f ? "Aquanode" : "Fruit");
        }

        //=== layout ===============================================================
        // (7.5.3) the ruler a little taller: the loop region's stripe along its top; the tracks' height the module's
        static constexpr int toolbarH = 26, sidebarW = 156, headerW = 30, rulerH = 40, stripeH = 22, bottomH = 70, itemH = 19, toolsH = 120;
        int rowHNow() const { auto* a = arr(); return a != nullptr ? a->rowHeight : 24; }
        void setRowHeight (float h)
        {
            if (auto* a = arr())
            {
                a->rowHeight = juce::jlimit (FruitArrangerModule::kMinRowH, FruitArrangerModule::kMaxRowH, (int) std::lround (h));
                repaint();
            }
        }
        juce::Rectangle<int> sidebarArea() const { return { 0, toolbarH, sidebarW, getHeight() - toolbarH }; }
        juce::Rectangle<int> rulerArea() const   { return { sidebarW + headerW, toolbarH, getWidth() - sidebarW - headerW, rulerH }; }
        juce::Rectangle<int> headerArea() const  { return { sidebarW, toolbarH + rulerH, headerW, getHeight() - toolbarH - rulerH - bottomH }; }
        juce::Rectangle<int> trackArea() const   { return { sidebarW + headerW, toolbarH + rulerH, getWidth() - sidebarW - headerW, getHeight() - toolbarH - rulerH - bottomH }; }
        juce::Rectangle<int> bottomArea() const  { return { sidebarW, getHeight() - bottomH, getWidth() - sidebarW, bottomH }; }

        void resized() override
        {
            auto bar = getLocalBounds().removeFromTop (toolbarH).reduced (3, 2);
            auto place = [&bar] (juce::Component& c, int w) { c.setBounds (bar.removeFromLeft (w)); bar.removeFromLeft (3); };
            place (playButton, 50); place (startButton, 28); place (loopButton, 48); place (zoomOut, 24); place (zoomIn, 24);
            bar.removeFromLeft (60);   // (the position, drawn)
            rescanButton.setBounds (bar.removeFromRight (62));
            bar.removeFromRight (3);
            lookButton.setBounds (bar.removeFromRight (54));
            bar.removeFromRight (3);
            modulateButton.setBounds (bar.removeFromRight (juce::jmin (230, juce::jmax (110, bar.getWidth()))));
            auto side = sidebarArea();
            loadButton.setBounds (side.removeFromBottom (24).reduced (4, 2));
            {
                auto row = side.removeFromBottom (24).reduced (4, 2);   // (7.5.3) Y- Y+ | Save Region
                rowsDown.setBounds (row.removeFromLeft (30)); row.removeFromLeft (3);
                rowsUp.setBounds (row.removeFromLeft (30)); row.removeFromLeft (3);
                saveButton.setBounds (row);
                recordBox.setBounds (side.removeFromBottom (24).reduced (4, 2));   // (7.6.1) Record Knobs; the grid | Clip; the mode
                auto tools = side.removeFromBottom (24).reduced (4, 2);
                snapBox.setBounds (tools.removeFromLeft (tools.getWidth() * 3 / 5 - 1)); tools.removeFromLeft (3);
                clipButton.setBounds (tools);
                toolBox.setBounds (side.removeFromBottom (24).reduced (4, 2));
            }
            grip.setBounds (getWidth() - 14, getHeight() - 14, 14, 14);
        }

        //=== drawing =============================================================
        double scrollB() const { auto* a = arr(); return a != nullptr ? a->scrollBeats : 0.0; }
        int scrollT() const { auto* a = arr(); return a != nullptr ? a->scrollTrack : 0; }
        double beatAtX (float x) const { return scrollB() + (double) ((x - (float) trackArea().getX()) / zoomNow()); }
        float xAtBeat (double b) const { return (float) trackArea().getX() + (float) ((b - scrollB()) * zoomNow()); }
        int trackAtY (float y) const { return scrollT() + (int) std::floor ((y - (float) trackArea().getY()) / (float) rowHNow()); }
        float yAtTrack (int t) const { return (float) trackArea().getY() + (float) ((t - scrollT()) * rowHNow()); }
        float zoomNow() const { auto* a = arr(); return a != nullptr ? a->zoom : 10.0f; }
        void setZoom (float z)
        {
            if (auto* a = arr())
            {
                const double centre = beatAtX ((float) trackArea().getCentreX());
                a->zoom = juce::jlimit (FruitArrangerModule::kMinZoom, FruitArrangerModule::kMaxZoom, z);
                a->scrollBeats = juce::jmax (0.0, centre - (double) trackArea().getWidth() * 0.5 / a->zoom);
                repaint();
            }
        }
        // (7.5.3) finer zoomed in, coarser zoomed far out (as before between)
        double snapBeats() const
        {
            if (snapChoice < 0.0) return clips::kSnapOff;   // (7.6.1) the grid's list
            if (snapChoice > 0.0) return snapChoice;
            const float z = zoomNow();
            double s = z >= 22.0f ? 1.0 : 4.0;
            while (s * z < 10.0 && s < 1024.0) s *= 2.0;
            while (s * z >= 88.0 && s > 1.0 / 64.0) s *= 0.25;
            return s;
        }

        double snapped (double b) const { const double st = snapBeats(); return std::round (b / st) * st; }
        double least() const { return juce::jmax (snapBeats(), 1.0 / 64.0); }   // (the shortest a drag makes a pill)

        juce::Colour itemColour (Kind k, int item) const { return k == Kind::Pattern ? patternColour (item) : k == Kind::Auto ? kAutoColour : kSampleColour; }
        juce::String itemName (Kind k, int item) const
        {
            auto* a = arr();
            if (a == nullptr) return {};
            if (k == Kind::Pattern) { if (auto* p = a->pattern (item)) return juce::String (p->number) + "  " + p->name; }
            else if (k == Kind::Auto) { if (auto* au = a->automation (item)) return "A" + juce::String (au->number) + "  " + au->label; }
            else if (auto* s = a->sample (item)) return "S" + juce::String (s->number) + "  " + s->name;
            return "?";
        }

        void paint (juce::Graphics& g) override
        {
            auto* a = arr();
            if (a == nullptr) return;
            const auto look = LookPalette::current (juce::Colour (0xffffb04f), ThemeColours::Utility);
            fruit = fruitLook();
            if (fruit)
            {
                g.fillAll (fruitlook::panel);
                g.setColour (fruitlook::toolbar);
                g.fillRect (getLocalBounds().removeFromTop (toolbarH));
            }
            else
            {
                look.fillBackground (g, getLocalBounds().toFloat());
                g.setColour (juce::Colours::black.withAlpha (0.25f));
                g.fillRect (getLocalBounds().removeFromTop (toolbarH));
            }

            // the position
            {
                const double b = a->uiBeat.load (std::memory_order_relaxed);
                const int bar = (int) (b / 4.0) + 1, bt = (int) std::fmod (b, 4.0) + 1;
                g.setColour (fruit ? fruitlook::light : juce::Colours::white.withAlpha (0.8f));
                g.setFont (juce::Font (juce::FontOptions (12.0f)));
                g.drawText (juce::String (bar) + "." + juce::String (bt), juce::Rectangle<int> (zoomIn.getRight() + 4, 0, 56, toolbarH), juce::Justification::centred, false);
            }
            paintSidebar (g, *a, look);
            paintTracks (g, *a, look);
            paintBottom (g, *a, look);
        }

        bool fruit { false };   // this paint's look: Fruit DAW's playlist

        // the sidebar: patterns (numbered: the rolls' cards say the same), automation, samples
        struct Entry { Kind kind; int item; juce::Rectangle<int> r; };
        std::vector<Entry> entries;
        void paintSidebar (juce::Graphics& g, FruitArrangerModule& a, const LookPalette& look)
        {
            auto side = sidebarArea().withTrimmedBottom (toolsH).reduced (3, 3);
            if (fruit) { g.setColour (fruitlook::patternList); g.fillRect (side); g.setColour (fruitlook::darkText.withAlpha (0.6f)); g.drawRect (side, 1); }
            else
            {
                g.setColour (juce::Colours::black.withAlpha (look.skeuo ? 0.35f : 0.22f));
                g.fillRoundedRectangle (side.toFloat(), 4.0f);
            }
            entries.clear();
            g.setFont (juce::Font (juce::FontOptions (11.0f)));
            auto heading = [&] (const juce::String& text)
            {
                if (side.getHeight() < itemH) return;
                g.setColour (juce::Colours::white.withAlpha (0.45f));
                g.drawText (text, side.removeFromTop (16).reduced (5, 0), juce::Justification::bottomLeft, false);
            };
            auto entry = [&] (Kind k, int item, bool valid, const juce::String& text)
            {
                if (side.getHeight() < itemH) return;
                auto r = side.removeFromTop (itemH);
                entries.push_back ({ k, item, r });
                const bool lit = highlightKind == k && highlightItem == item;
                if (lit)
                {
                    g.setColour ((fruit ? fruitlook::selected : look.accent).withAlpha (fruit ? 0.22f : 0.28f));
                    g.fillRoundedRectangle (r.toFloat().reduced (2.0f, 1.0f), fruit ? 0.0f : 3.0f);
                }
                const auto col = itemColour (k, item);
                g.setColour (valid ? col : col.withSaturation (0.1f).withAlpha (0.6f));
                g.fillRoundedRectangle (juce::Rectangle<float> ((float) r.getX() + 5.0f, (float) r.getCentreY() - 4.5f, 9.0f, 9.0f), 2.0f);
                g.setColour ((fruit ? fruitlook::light : juce::Colours::white).withAlpha (valid ? 0.9f : 0.45f));
                const auto tr = r.withTrimmedLeft (18).withTrimmedRight (3);
                g.drawText (text, tr, juce::Justification::centredLeft, true);
                if (! valid)
                {
                    g.setColour (kBad.withAlpha (0.85f));
                    g.drawLine ((float) tr.getX(), (float) r.getCentreY(), (float) juce::jmin (tr.getRight(), tr.getX() + (int) juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), text) + 2), (float) r.getCentreY(), 1.2f);
                }
            };
            heading ("Patterns");
            for (const auto& p : a.patterns) entry (Kind::Pattern, p.number, p.valid, juce::String (p.number) + "  " + p.name);
            if (a.patterns.empty()) { g.setColour (juce::Colours::white.withAlpha (0.35f)); if (side.getHeight() >= itemH) g.drawText ("(no piano roll yet)", side.removeFromTop (itemH).reduced (6, 0), juce::Justification::centredLeft, false); }
            heading ("Automation");
            for (const auto& au : a.autos) entry (Kind::Auto, au.number, au.valid, "A" + juce::String (au.number) + "  " + au.label);
            heading ("Samples");
            for (const auto& s : a.samples) entry (Kind::Sample, s.number, true, "S" + juce::String (s.number) + "  " + s.name);
        }

        void paintTracks (juce::Graphics& g, FruitArrangerModule& a, const LookPalette& look)
        {
            const auto area = trackArea();
            const auto ruler = rulerArea();
            const auto headers = headerArea();
            const float z = zoomNow();
            const double end = a.songEnd();
            // ruler: bars
            g.setColour (fruit ? fruitlook::toolbar : juce::Colours::black.withAlpha (0.3f));
            g.fillRect (ruler.withX (sidebarArea().getRight()).withWidth (getWidth() - sidebarW));
            g.setFont (juce::Font (juce::FontOptions (10.0f)));
            if (fruit)
            {
                // Fruit: the rows first (dark green, alternating), the beats drawn over them below
                juce::Graphics::ScopedSaveState ss (g);
                g.reduceClipRegion (area);
                g.fillAll (fruitlook::grid);
                for (int t = a.scrollTrack; t < (int) a.tracks.size(); ++t)
                {
                    const float y = yAtTrack (t);
                    if (y > (float) area.getBottom()) break;
                    g.setColour (t % 2 == 0 ? fruitlook::grid : fruitlook::gridAlt);
                    g.fillRect (juce::Rectangle<float> ((float) area.getX(), y, (float) area.getWidth(), (float) rowHNow()));
                    g.setColour (fruitlook::gridLine.darker (0.25f));
                    g.fillRect ((float) area.getX(), y, (float) area.getWidth(), 1.0f);
                }
                if (z >= 6.0f)
                    for (int bt = juce::jmax (0, (int) std::floor (a.scrollBeats));; ++bt)
                    {
                        const float x = xAtBeat (bt);
                        if (x > (float) area.getRight()) break;
                        g.setColour (fruitlook::gridLine.brighter (0.12f));
                        g.fillRect (x, (float) area.getY(), 1.0f, (float) area.getHeight());
                    }
            }
            // (7.5.3) zoomed in: the grid's finer steps, faint
            if (const double st = snapBeats(); st < 1.0 && st * z >= 8.0)
            {
                juce::Graphics::ScopedSaveState ss (g);
                g.reduceClipRegion (area);
                g.setColour (fruit ? fruitlook::gridLine.brighter (0.05f) : juce::Colours::white.withAlpha (0.03f));
                for (double b = std::floor (a.scrollBeats / st) * st;; b += st)
                {
                    const float x = xAtBeat (b);
                    if (x > (float) area.getRight()) break;
                    g.fillRect (x, (float) area.getY(), 1.0f, (float) area.getHeight());
                }
            }
            int barStep = z * 4.0f >= 36.0f ? 1 : z * 4.0f >= 18.0f ? 2 : z * 4.0f >= 9.0f ? 4 : 8;
            while ((float) barStep * z * 4.0f < 36.0f) barStep *= 2;   // (7.5.3: zoomed further out)
            int lineStep = 1;                                          // (and the bars' lines no closer than 4 pixels)
            while ((float) lineStep * z * 4.0f < 4.0f) lineStep *= 2;
            {
                juce::Graphics::ScopedSaveState ss (g);
                g.reduceClipRegion (ruler.getUnion (area));
                const int firstBar = juce::jmax (0, (int) std::floor (a.scrollBeats / 4.0)) / lineStep * lineStep;
                for (int b = firstBar;; b += lineStep)
                {
                    const float x = xAtBeat (b * 4.0);
                    if (x > (float) area.getRight()) break;
                    if (fruit) g.setColour (fruitlook::gridLine.brighter (b % barStep == 0 ? 0.5f : 0.3f));
                    else g.setColour (juce::Colours::white.withAlpha (b % barStep == 0 ? 0.12f : 0.05f));
                    g.fillRect (x, (float) area.getY(), 1.0f, (float) area.getHeight());
                    if (b % barStep == 0)
                    {
                        g.setColour (fruit ? fruitlook::light.withAlpha (0.8f) : juce::Colours::white.withAlpha (0.6f));
                        g.drawText (juce::String (b + 1), juce::Rectangle<float> (x + 2.0f, (float) ruler.getY() + (float) stripeH, 40.0f, (float) (ruler.getHeight() - stripeH)), juce::Justification::centredLeft, false);
                    }
                }
                // past the song's end: dimmer
                const float ex = xAtBeat (end);
                if (ex < (float) area.getRight())
                {
                    g.setColour (juce::Colours::black.withAlpha (0.22f));
                    g.fillRect (juce::Rectangle<float> (juce::jmax ((float) area.getX(), ex), (float) area.getY(), (float) area.getRight() - juce::jmax ((float) area.getX(), ex), (float) area.getHeight()));
                }
            }
            // rows and their headers (number; M when muted)
            {
                juce::Graphics::ScopedSaveState ss (g);
                g.reduceClipRegion (area.getUnion (headers));
                for (int t = a.scrollTrack; t < (int) a.tracks.size(); ++t)
                {
                    const float y = yAtTrack (t);
                    if (y > (float) area.getBottom()) break;
                    if (! fruit)
                    {
                        g.setColour (juce::Colours::white.withAlpha (t % 2 == 0 ? 0.035f : 0.015f));
                        g.fillRect (juce::Rectangle<float> ((float) area.getX(), y, (float) area.getWidth(), (float) rowHNow()));
                    }
                    const auto hr = juce::Rectangle<float> ((float) headers.getX(), y, (float) headers.getWidth(), (float) rowHNow()).reduced (fruit ? 0.0f : 2.0f, fruit ? 0.5f : 2.0f);
                    const bool muted = a.tracks[(size_t) t].mute;
                    if (fruit) g.setColour (muted ? fruitlook::loopRed : fruitlook::trackHead);
                    else g.setColour (muted ? kBad.withAlpha (0.45f) : juce::Colours::white.withAlpha (0.08f));
                    g.fillRoundedRectangle (hr, fruit ? 0.0f : 3.0f);
                    g.setColour ((fruit ? fruitlook::light : juce::Colours::white).withAlpha (muted ? 0.9f : fruit ? 0.85f : 0.6f));
                    g.drawText (muted ? "M" : juce::String (t + 1), hr, juce::Justification::centred, false);
                }
            }
            // pills
            {
                juce::Graphics::ScopedSaveState ss (g);
                g.reduceClipRegion (area);
                for (int i = 0; i < (int) a.pills.size(); ++i)
                    paintPill (g, a, i, look);
                if (drag == Drag::Box && moved)   // (7.6.1)
                {
                    const juce::Rectangle<float> box (downAt, dragAt);
                    const auto c = fruit ? fruitlook::selected : look.accent;
                    g.setColour (c.withAlpha (0.15f));
                    g.fillRect (box);
                    g.setColour (c);
                    g.drawRect (box, 1.0f);
                }
                if (drag == Drag::Cut && moved)
                {
                    g.setColour (kBad);
                    g.drawLine (juce::Line<float> (downAt, dragAt), 1.8f);
                }
                // the playhead
                const float px = xAtBeat (a.uiBeat.load (std::memory_order_relaxed));
                if (px >= (float) area.getX() && px <= (float) area.getRight())
                {
                    if (look.glow && ! fruit) { g.setColour (look.accent.withAlpha (0.18f)); g.fillRect (px - 3.0f, (float) area.getY(), 6.0f, (float) area.getHeight()); }
                    g.setColour (a.recordsNow() ? juce::Colour (0xffff6a5a) : fruit ? fruitlook::light : juce::Colours::white.withAlpha (0.85f));
                    g.fillRect (px - 0.75f, (float) area.getY(), 1.5f, (float) area.getHeight());
                }
            }
            // (7.5.3) the loop region along the top of the ruler
            {
                juce::Graphics::ScopedSaveState ss (g);
                g.reduceClipRegion (ruler);
                const auto stripe = ruler.withHeight (stripeH).toFloat().reduced (0.0f, 1.5f);
                const auto regionRed = juce::Colour (0xffe54c56);
                g.setColour (regionRed.withAlpha (0.19f));
                g.fillRect (stripe);
                if (a.loopEnd > a.loopStart)
                {
                    const float x0 = xAtBeat (a.loopStart), x1 = xAtBeat (a.loopEnd);
                    const auto r = juce::Rectangle<float> (x0, stripe.getY(), juce::jmax (2.0f, x1 - x0), stripe.getHeight());
                    g.setColour (regionRed.withAlpha (0.90f));
                    g.fillRect (r);
                    g.setColour (juce::Colours::white.withAlpha (0.85f));
                    g.fillRect (r.withWidth (2.0f));
                    g.fillRect (r.withLeft (r.getRight() - 2.0f));
                }
                else
                {
                    g.setColour (juce::Colours::white.withAlpha (0.85f));
                    g.setFont (12.0f);
                    g.drawText ("Drag to select a region", stripe.reduced (6.0f, 0.0f), juce::Justification::centredLeft);
                }
            }
            if (a.loopEnd > a.loopStart)
            {
                juce::Graphics::ScopedSaveState ss (g);
                g.reduceClipRegion (area);
                const float x0 = xAtBeat (a.loopStart), x1 = xAtBeat (a.loopEnd);
                const auto red = juce::Colour (0xffe54c56);
                g.setColour (red.withAlpha (0.72f));
                g.drawVerticalLine (juce::roundToInt (x0), (float) area.getY(), (float) area.getBottom());
                g.drawVerticalLine (juce::roundToInt (x1), (float) area.getY(), (float) area.getBottom());
                g.setColour (red.withAlpha (0.15f));
                g.fillRect (juce::Rectangle<float> (x0, (float) area.getY(), x1 - x0, (float) area.getHeight()));
            }
            const float px = xAtBeat (a.uiBeat.load (std::memory_order_relaxed));
            if (px >= (float) ruler.getX() && px <= (float) ruler.getRight())
            {
                juce::Path tri;
                tri.addTriangle (px - 5.0f, (float) ruler.getY() + (float) stripeH, px + 5.0f, (float) ruler.getY() + (float) stripeH, px, (float) ruler.getBottom() - 4.0f);
                g.setColour (juce::Colours::white.withAlpha (0.85f));
                g.fillPath (tri);
            }
        }

        juce::Rectangle<float> pillRect (const Pill& p) const
        {
            return { xAtBeat (p.start), yAtTrack (p.track) + 2.0f, (float) (p.length * zoomNow()), (float) rowHNow() - 4.0f };
        }

        void paintPill (juce::Graphics& g, FruitArrangerModule& a, int index, const LookPalette& look)
        {
            const auto& p = a.pills[(size_t) index];
            const auto r = pillRect (p);
            if (r.getRight() < (float) trackArea().getX() || r.getX() > (float) trackArea().getRight()) return;
            if (r.getBottom() < (float) trackArea().getY() || r.getY() > (float) trackArea().getBottom()) return;
            const bool valid = a.itemValid (p.kind, p.item);
            const bool muted = p.sound.mute || (p.track < (int) a.tracks.size() && a.tracks[(size_t) p.track].mute);
            auto col = itemColour (p.kind, p.item);
            if (! valid || muted) col = col.withSaturation (0.15f).withMultipliedBrightness (0.6f);
            if (fruit)
            {
                paintFruitClip (g, a, index, r, valid, muted);
                return;
            }
            g.setColour (col.withAlpha (0.30f));
            g.fillRoundedRectangle (r, 3.0f);
            if (! look.skeuo)
            {
                g.setColour (juce::Colours::white.withAlpha (0.08f));
                g.fillRoundedRectangle (r.withHeight (r.getHeight() * 0.4f).reduced (1.0f, 1.0f), 2.0f);
            }
            // what is in it
            {
                juce::Graphics::ScopedSaveState ss (g);
                g.reduceClipRegion (r.reduced (1.0f).toNearestInt());
                const auto inner = r.reduced (2.0f, 3.0f).withTrimmedTop (8.0f);
                g.setColour (col.brighter (0.4f).withAlpha (0.9f));
                if (p.kind == Kind::Pattern) paintNotes (g, a, p, inner);
                else if (p.kind == Kind::Auto)
                {
                    if (auto* au = a.automation (p.item))
                    {
                        juce::Path path;
                        const int n = juce::jlimit (8, 2000, (int) inner.getWidth());
                        for (int i = 0; i <= n; ++i)
                        {
                            const float x = (float) i / (float) n;
                            const float y = inner.getBottom() - curveAt (au->points, p.curveFrom + (p.curveTo - p.curveFrom) * x) * inner.getHeight();
                            if (i == 0) path.startNewSubPath (inner.getX(), y); else path.lineTo (inner.getX() + x * inner.getWidth(), y);
                        }
                        g.strokePath (path, juce::PathStrokeType (1.3f));
                    }
                }
                else paintWave (g, a, p, inner);
                g.setColour (juce::Colours::white.withAlpha (valid ? 0.85f : 0.5f));
                g.setFont (juce::Font (juce::FontOptions (9.5f)));
                g.drawText (itemName (p.kind, p.item), r.reduced (4.0f, 1.0f).withHeight (10.0f), juce::Justification::topLeft, false);
            }
            const bool lit = highlightKind == p.kind && highlightItem == p.item;
            g.setColour (index == selectedPill ? juce::Colours::white : lit ? col.brighter (0.6f) : col.withAlpha (0.8f));
            g.drawRoundedRectangle (r, 3.0f, index == selectedPill ? 1.8f : lit ? 1.5f : 1.0f);
            if (! valid)
            {
                g.setColour (kBad.withAlpha (0.85f));
                g.drawLine (r.getX() + 2.0f, r.getY() + 2.0f, r.getRight() - 2.0f, r.getBottom() - 2.0f, 1.4f);
                g.drawLine (r.getX() + 2.0f, r.getBottom() - 2.0f, r.getRight() - 2.0f, r.getY() + 2.0f, 1.4f);
            }
        }

        // a clip as Fruit DAW's playlist draws it: a body, a header strip with the name, the
        // notes (or the curve, the waveform) in light, a dark edge
        void paintFruitClip (juce::Graphics& g, FruitArrangerModule& a, int index, juce::Rectangle<float> r, bool valid, bool muted)
        {
            const auto& p = a.pills[(size_t) index];
            juce::Colour body = fruitlook::clipBody, head = fruitlook::clipHead, ink = fruitlook::light;
            if (p.kind == Kind::Auto) { body = fruitlook::loopRed.darker (0.45f); head = fruitlook::loopRed; }
            else if (p.kind == Kind::Sample) { body = fruitlook::sampleBody; head = fruitlook::sampleHead; ink = fruitlook::wave; }
            if (! valid || muted) { body = body.withSaturation (0.1f); head = head.withSaturation (0.1f); }
            const bool lit = highlightKind == p.kind && highlightItem == p.item;
            g.setColour (lit ? body.brighter (0.12f) : body);
            g.fillRect (r);
            const float headH = juce::jmin (9.0f, r.getHeight() * 0.45f);
            g.setColour (head);
            g.fillRect (r.withHeight (headH));
            {
                juce::Graphics::ScopedSaveState ss (g);
                g.reduceClipRegion (r.reduced (1.0f).toNearestInt());
                const auto inner = r.withTrimmedTop (headH + 1.0f).reduced (1.0f, 1.0f);
                g.setColour ((p.kind == Kind::Sample ? ink : fruitlook::light).withAlpha (0.8f));
                if (p.kind == Kind::Pattern) paintNotes (g, a, p, inner);
                else if (p.kind == Kind::Auto)
                {
                    if (auto* au = a.automation (p.item))
                    {
                        juce::Path path;
                        const int n = juce::jlimit (8, 2000, (int) inner.getWidth());
                        for (int i = 0; i <= n; ++i)
                        {
                            const float x = (float) i / (float) n;
                            const float y = inner.getBottom() - curveAt (au->points, p.curveFrom + (p.curveTo - p.curveFrom) * x) * inner.getHeight();
                            if (i == 0) path.startNewSubPath (inner.getX(), y); else path.lineTo (inner.getX() + x * inner.getWidth(), y);
                        }
                        g.strokePath (path, juce::PathStrokeType (1.3f));
                    }
                }
                else paintWave (g, a, p, inner);
                g.setColour (fruitlook::light.withAlpha (valid ? 0.95f : 0.5f));
                g.setFont (juce::Font (juce::FontOptions (8.5f)));
                const auto name = p.kind == Kind::Pattern ? "Pattern " + itemName (p.kind, p.item) : itemName (p.kind, p.item);
                g.drawText (name, r.withHeight (headH).reduced (3.0f, 0.0f), juce::Justification::centredLeft, false);
            }
            g.setColour (isSelected (p) ? fruitlook::selected : fruitlook::darkText.withAlpha (0.8f));
            g.drawRect (r, isSelected (p) ? 1.6f : 1.0f);
            if (! valid)
            {
                g.setColour (kBad.withAlpha (0.85f));
                g.drawLine (r.getX() + 2.0f, r.getY() + 2.0f, r.getRight() - 2.0f, r.getBottom() - 2.0f, 1.4f);
                g.drawLine (r.getX() + 2.0f, r.getBottom() - 2.0f, r.getRight() - 2.0f, r.getY() + 2.0f, 1.4f);
            }
        }

        // a pattern's notes, looped across its pill
        struct NotesCache { int counter { -1 }; std::vector<PianoRollNote> notes; int lo { 60 }, hi { 72 }; };
        std::map<int, NotesCache> notesCache;   // by roll id
        PianoRollModule* rollOf (FruitArrangerModule& a, int number) const
        {
            auto* p = a.pattern (number);
            if (p == nullptr || a.owner == nullptr) return nullptr;
            auto* inst = a.owner->getInstance (p->rollId);
            return inst != nullptr ? dynamic_cast<PianoRollModule*> (inst->dsp.get()) : nullptr;
        }
        const NotesCache* notesOf (FruitArrangerModule& a, int number)
        {
            auto* roll = rollOf (a, number);
            if (roll == nullptr) return nullptr;
            auto& c = notesCache[a.pattern (number)->rollId];
            if (c.counter != roll->getEditCounter())
            {
                c.counter = roll->getEditCounter();
                c.notes = roll->getNotes();
                c.lo = 127; c.hi = 0;
                for (const auto& n : c.notes) { c.lo = juce::jmin (c.lo, n.pitch); c.hi = juce::jmax (c.hi, n.pitch); }
                if (c.lo > c.hi) { c.lo = 60; c.hi = 72; }
            }
            return &c;
        }
        void paintNotes (juce::Graphics& g, FruitArrangerModule& a, const Pill& p, juce::Rectangle<float> r)
        {
            const auto* c = notesOf (a, p.item);
            auto* item = a.pattern (p.item);
            if (c == nullptr || item == nullptr || c->notes.empty()) return;
            const double loop = juce::jmax (1.0, item->loopBeats);
            const float span = (float) juce::jmax (6, c->hi - c->lo + 1);
            const float nh = juce::jmax (1.5f, r.getHeight() / span);
            for (double off = -std::fmod (juce::jmax (0.0, p.offset), loop); off < p.length; off += loop)   // (7.5.3: from its offset)
                for (const auto& n : c->notes)
                {
                    if (n.start + off >= p.length || n.start + n.length + off <= 0.0) continue;
                    if (n.start + off < 0.0) continue;
                    const float x = r.getX() + (float) ((off + n.start) * zoomNow());
                    if (x > r.getRight()) break;
                    const float w = juce::jmax (1.5f, (float) (juce::jmin (n.length, p.length - off - n.start) * zoomNow()) - 0.5f);
                    const float y = r.getBottom() - ((float) (n.pitch - c->lo) + 1.0f) * (r.getHeight() - nh) / juce::jmax (1.0f, span - 1.0f) - nh * 0.5f;
                    g.fillRect (juce::Rectangle<float> (x, y, w, nh * 0.8f));
                }
        }
        // a sample's waveform (7.5.3: its lowest and highest, both channels, from the pill's offset; zoomed in, the
        // samples themselves) and its fades
        void paintWave (juce::Graphics& g, FruitArrangerModule& a, const Pill& p, juce::Rectangle<float> r)
        {
            if (p.item < 1 || p.item > (int) a.samples.size() || a.samples[(size_t) p.item - 1].audio == nullptr) return;
            auto& s = a.samples[(size_t) p.item - 1];
            const auto& audio = *s.audio;
            const int total = s.frames();
            if (total <= 0) return;
            if (s.peaks == nullptr) s.peaks = clips::Peaks::of (audio, 0, total);   // (7.6.1: from a patch; a loaded one brings them)
            const double secondsPerBeat = 60.0 / a.tempo();
            const float cy = r.getCentreY(), hh = r.getHeight() * 0.5f;
            const auto pill = pillRect (p);
            const auto clip = trackArea().toFloat();
            const float x0 = juce::jmax (r.getX(), clip.getX()), x1 = juce::jmin (r.getRight(), clip.getRight());
            for (float x = std::floor (x0); x < x1; x += 1.0f)
            {
                const double t = ((double) (x - pill.getX()) / zoomNow() + p.offset) * secondsPerBeat;   // (seconds into the sample as it plays)
                float lo = 0.0f, hi = 0.0f;
                if (! clips::waveRange (p.sound, audio, *s.peaks, s.rate, 0, total, t, t + secondsPerBeat / zoomNow(), lo, hi)) continue;
                g.fillRect (juce::Rectangle<float> (x, cy - hi * hh, 1.0f, juce::jmax (0.5f, (hi - lo) * hh)));
            }
            paintFades (g, p, r);
        }
        // the fades: shaded, the gain's curve over the waveform, a handle each at the top of the pill
        void paintFades (juce::Graphics& g, const Pill& p, juce::Rectangle<float> wave)
        {
            const auto pill = pillRect (p);
            const float z = zoomNow();
            auto gainAt = [&p] (double b)
            {
                double v = 1.0;
                if (p.fadeIn > 0.0 && b < p.fadeIn) v *= std::sin (juce::MathConstants<double>::halfPi * b / p.fadeIn);
                if (p.fadeOut > 0.0 && p.length - b < p.fadeOut) v *= std::sin (juce::MathConstants<double>::halfPi * juce::jmax (0.0, p.length - b) / p.fadeOut);
                return (float) v;
            };
            for (int side = 0; side < 2; ++side)
            {
                const double len = side == 0 ? p.fadeIn : p.fadeOut;
                if (len <= 0.0) continue;
                const double b0 = side == 0 ? 0.0 : p.length - len, b1 = side == 0 ? len : p.length;
                juce::Path shade, line;
                shade.startNewSubPath (pill.getX() + (float) (b0 * z), wave.getY());
                const int steps = juce::jlimit (4, 200, (int) (len * z / 3.0));
                for (int k = 0; k <= steps; ++k)
                {
                    const double b = b0 + (b1 - b0) * k / steps;
                    const juce::Point<float> pt (pill.getX() + (float) (b * z), wave.getBottom() - gainAt (b) * wave.getHeight());
                    shade.lineTo (pt);
                    if (k == 0) line.startNewSubPath (pt); else line.lineTo (pt);
                }
                shade.lineTo (pill.getX() + (float) (b1 * z), wave.getY());
                shade.closeSubPath();
                g.setColour (juce::Colours::black.withAlpha (0.35f));
                g.fillPath (shade);
                g.setColour (juce::Colours::white.withAlpha (0.85f));
                g.strokePath (line, juce::PathStrokeType (1.1f));
            }
            g.setColour (juce::Colours::white.withAlpha (0.9f));
            for (const float hx : { fadeHandleX (p, true), fadeHandleX (p, false) })
                g.fillRect (juce::Rectangle<float> (juce::jlimit (pill.getX(), pill.getRight() - 6.0f, hx - 3.0f), pill.getY() + 1.0f, 6.0f, 6.0f));
        }
        float fadeHandleX (const Pill& p, bool in) const
        {
            const auto pill = pillRect (p);
            return in ? pill.getX() + (float) (p.fadeIn * zoomNow()) : pill.getRight() - (float) (p.fadeOut * zoomNow());
        }

        // below the tracks: the highlighted item - an automation's curve to draw, a
        // pattern's notes and its state, a sample; and what the check left out
        // (7.6.1) the part of the curve shown below: the selected pill's, or all of it
        std::pair<float, float> curveWindow() const
        {
            if (auto* a = arr(); a != nullptr && selectedPill >= 0 && selectedPill < (int) a->pills.size())
                if (const auto& p = a->pills[(size_t) selectedPill]; p.kind == Kind::Auto && highlightKind == Kind::Auto && p.item == highlightItem && p.curveTo > p.curveFrom + 1.0e-5f)
                    return { p.curveFrom, p.curveTo };
            return { 0.0f, 1.0f };
        }
        juce::Rectangle<float> curveArea() const { return bottomArea().toFloat().reduced (8.0f, 6.0f).withTrimmedTop (12.0f); }
        void paintBottom (juce::Graphics& g, FruitArrangerModule& a, const LookPalette& look)
        {
            const auto b = bottomArea().toFloat().reduced (4.0f, 3.0f);
            if (fruit) { g.setColour (fruitlook::mixerBg); g.fillRect (b); }
            else
            {
                g.setColour (juce::Colours::black.withAlpha (look.skeuo ? 0.4f : 0.25f));
                g.fillRoundedRectangle (b, 4.0f);
            }
            g.setFont (juce::Font (juce::FontOptions (10.5f)));
            juce::String title, note;
            juce::Colour noteColour = juce::Colours::white.withAlpha (0.55f);
            if (highlightKind == Kind::Auto && a.automation (highlightItem) != nullptr)
            {
                auto* au = a.automation (highlightItem);
                title = "A" + juce::String (au->number) + "  " + au->label + "  -  draw its curve: tap to add a point, drag one, tap it twice to remove it";
                if (! au->valid) { note = "Crossed out: " + au->problem; noteColour = kBad; }
                const auto c = curveArea();
                g.setColour (juce::Colours::white.withAlpha (0.06f));
                g.fillRect (c);
                juce::Path path;
                const auto [w0, w1] = curveWindow();
                const int steps = juce::jlimit (300, 1200, (int) c.getWidth());
                for (int i = 0; i <= steps; ++i)
                {
                    const float x = (float) i / (float) steps, y = c.getBottom() - curveAt (au->points, w0 + (w1 - w0) * x) * c.getHeight();
                    if (i == 0) path.startNewSubPath (c.getX(), y); else path.lineTo (c.getX() + x * c.getWidth(), y);
                }
                LookPalette lp = look; lp.accent = kAutoColour;
                lp.strokeGlowing (g, path, 1.6f);
                int shown = 0;
                for (const auto& q : au->points) if (q.x >= w0 && q.x <= w1) ++shown;
                const float dot = (float) shown * 8.0f > c.getWidth() ? 4.0f : 7.0f;
                for (const auto& q : au->points)
                {
                    if (q.x < w0 - 1.0e-6f || q.x > w1 + 1.0e-6f) continue;
                    g.setColour (juce::Colours::white);
                    g.fillEllipse (juce::Rectangle<float> (dot, dot).withCentre ({ c.getX() + (q.x - w0) / (w1 - w0) * c.getWidth(), c.getBottom() - q.y * c.getHeight() }));
                }
            }
            else if (highlightKind == Kind::Pattern && a.pattern (highlightItem) != nullptr)
            {
                auto* p = a.pattern (highlightItem);
                title = "Pattern " + juce::String (p->number) + "  -  " + p->name + "  (" + juce::String (p->loopBeats / 4.0, 1).trimCharactersAtEnd (".0") + " bars; edit it in its Piano Roll)";
                if (! p->valid) { note = "Crossed out: " + p->problem; noteColour = kBad; }
                else note = "Tap an empty spot on a track to place it.";
            }
            else if (highlightKind == Kind::Sample && a.sample (highlightItem) != nullptr)
            {
                auto* s = a.sample (highlightItem);
                title = "Sample " + juce::String (s->number) + "  -  " + s->name + "  (" + juce::String (s->seconds(), 1) + " s" + (s->bpm > 0.0 ? ", " + juce::String (s->bpm, 1) + " BPM" : juce::String()) + ")";
                note = "Tap an empty spot on a track to place it. Its fades: drag the small squares at the top of a pill's ends.";
                if (selectedPill >= 0 && selectedPill < (int) a.pills.size() && a.pills[(size_t) selectedPill].kind == Kind::Sample)   // (7.6.1)
                    if (const auto did = clips::treatmentText (a.pills[(size_t) selectedPill].sound); did.isNotEmpty())
                        note = "This pill: " + did + (a.rendersClips() ? "  (being stretched ...)" : "") + ".  " + note;
            }
            else
            {
                title = "Highlight a pattern, automation or sample (sidebar, pill, or by playing with its piano roll), then tap an empty spot.";
            }
            if (tool != clips::toolDraw) { note = clips::toolNames()[tool] + ": " + clips::toolHelp (tool) + "."; noteColour = juce::Colours::white.withAlpha (0.7f); }   // (7.6.1)
            if (sel.size() > 1) title = juce::String ((int) sel.size()) + " pills selected";
            if (a.skipped.size() > 0 && (note.isEmpty() || highlightKind != Kind::Auto))
            {
                if (note.isNotEmpty()) note << "   ";
                note << a.skipped[0] << (a.skipped.size() > 1 ? " (+" + juce::String (a.skipped.size() - 1) + " more)" : juce::String());
                if (noteColour != kBad) noteColour = juce::Colour (0xffffc35a);
            }
            g.setColour (fruit ? fruitlook::light : juce::Colours::white.withAlpha (0.8f));
            g.drawText (title, b.reduced (6.0f, 2.0f).withHeight (13.0f), juce::Justification::centredLeft, true);
            if (note.isNotEmpty() && highlightKind != Kind::Auto)
            {
                g.setColour (noteColour);
                g.drawFittedText (note, b.reduced (6.0f, 2.0f).withTrimmedTop (16.0f).toNearestInt(), juce::Justification::topLeft, 3);
            }
            else if (note.isNotEmpty())
            {
                g.setColour (noteColour);
                g.drawText (note, b.reduced (6.0f, 2.0f).withTrimmedTop (b.getHeight() - 16.0f), juce::Justification::centredRight, true);
            }
        }

        //=== touch =================================================================
        enum class Drag { None, Pan, MovePill, SizePill, Seek, Curve,
                          SizeLeft, FadeIn, FadeOut, LoopNew, LoopMove, LoopLeft, LoopRight,       // (7.5.3: these seven)
                          Many, Box, Cut, Mute, Erase, Level, StretchLeft, StretchRight, PillCurve };   // (7.6.1)
        Drag drag { Drag::None };
        juce::Point<float> downAt;
        double downScroll { 0.0 }, grabOffset { 0.0 }, downStart { 0.0 }, downLength { 0.0 };
        double downPillOffset { 0.0 }, downFade { 0.0 }, downBeat { 0.0 }, downLoopStart { 0.0 }, downLoopEnd { 0.0 };
        float downCurveFrom { 0.0f };
        bool copyMade { false };
        juce::uint32 lastStripeTap { 0 };
        float lastStripeX { 0.0f };
        int downScrollTrack { 0 }, downTrack { 0 };
        bool moved { false };
        int lastTapPill { -1 }, curvePoint { -1 };
        juce::uint32 lastTapTime { 0 };
        juce::Point<float> lastCurveTap { -100.0f, -100.0f };

        int pillAt (juce::Point<float> pt) const
        {
            auto* a = arr();
            if (a == nullptr) return -1;
            for (int i = (int) a->pills.size() - 1; i >= 0; --i)
                if (pillRect (a->pills[(size_t) i]).contains (pt)) return i;
            return -1;
        }
        //=== (7.6.1) the selection, and what the Clip menu does to it ==============
        int tool { clips::toolDraw };
        double snapChoice { 0.0 };
        std::set<int> sel, painted;               // by the pills' uid; what Mute / Erase passed in this drag
        struct Grabbed { int uid; double start; int track; };
        std::vector<Grabbed> grabbed;
        bool paintTo { false };
        Pill downPill;
        juce::Point<float> dragAt;
        float lastDrawX { -1.0f };
        bool isSelected (const Pill& p) const { return sel.count (p.uid) > 0; }
        void select (int index)
        {
            auto* a = arr();
            sel.clear();
            selectedPill = a != nullptr && index >= 0 && index < (int) a->pills.size() ? index : -1;
            if (selectedPill >= 0) sel.insert (a->pills[(size_t) selectedPill].uid);
        }
        std::vector<Pill*> chosen()
        {
            std::vector<Pill*> v;
            if (auto* a = arr()) for (auto& p : a->pills) if (isSelected (p)) v.push_back (&p);
            return v;
        }
        void eraseChosen()
        {
            auto* a = arr();
            if (a == nullptr) return;
            a->pills.erase (std::remove_if (a->pills.begin(), a->pills.end(), [this] (const Pill& p) { return isSelected (p); }), a->pills.end());
            select (-1);
            a->publish();
        }
        static void setStretch (Pill& p, double to)
        {
            to = juce::jlimit (0.05, 20.0, to);
            const double k = to / p.sound.stretch;
            p.sound.stretch = to;
            p.length *= k; p.offset *= k; p.fadeIn *= k; p.fadeOut *= k;
            p.sound.dropOwn();
        }
        // the part of an automation's curve a pill plays, replaced (points 0..1 across it)
        static void setCurvePart (AutoItem& au, float c0, float c1, const std::vector<juce::Point<float>>& part)
        {
            const float w = juce::jmax (1.0e-5f, c1 - c0);
            std::vector<juce::Point<float>> out;
            for (const auto& q : au.points) if (q.x < c0) out.push_back (q);
            for (const auto& q : part) out.push_back ({ c0 + q.x * w, juce::jlimit (0.0f, 1.0f, q.y) });
            for (const auto& q : au.points) if (q.x > c1) out.push_back (q);
            au.points = std::move (out);
        }
        void clipMenu()
        {
            auto* a = arr();
            if (a == nullptr) return;
            const auto ps = chosen();
            juce::PopupMenu m;
            if (ps.empty())
            {
                m.addItem (1, "Select everything", ! a->pills.empty());
                m.addSeparator();
                m.addItem (-1, "Tap a pill first (Draw / Move), or drag a box over some (Select)", false);
            }
            else
            {
                const Pill* snd = nullptr;
                const Pill* au = nullptr;
                bool allMuted = true;
                for (auto* p : ps) { if (p->kind == Kind::Sample && snd == nullptr) snd = p; if (p->kind == Kind::Auto && au == nullptr) au = p; allMuted = allMuted && p->sound.mute; }
                m.addSectionHeader (ps.size() == 1 ? itemName (ps[0]->kind, ps[0]->item) : juce::String ((int) ps.size()) + " pills");
                m.addItem (10, "Duplicate right after");
                m.addItem (11, allMuted ? "Unmute" : "Mute");
                m.addItem (12, "Slice at the playhead");
                m.addItem (13, "Delete");
                if (snd != nullptr)
                {
                    m.addSeparator();
                    const auto& f = snd->sound;
                    const auto* smp = a->sample (snd->item);
                    juce::PopupMenu pitch, level, speed, fades;
                    for (int st : { 12, 7, 5, 4, 3, 2, 1, 0, -1, -2, -3, -4, -5, -7, -12, -24 })
                        pitch.addItem (100 + st, st == 0 ? juce::String ("As it is") : (st > 0 ? "+" : "") + juce::String (st) + " semitones", true, juce::roundToInt (f.semitones) == st);
                    m.addSubMenu ("Pitch", pitch);
                    for (int db : { 6, 3, 0, -3, -6, -9, -12, -18, -24 })
                        level.addItem (200 + db, (db > 0 ? "+" : "") + juce::String (db) + " dB", true, juce::roundToInt (juce::Decibels::gainToDecibels (f.gain)) == db);
                    level.addSeparator();
                    level.addItem (240, "Normalize");
                    m.addSubMenu ("Level", level);
                    speed.addItem (300, "As it is", true, std::abs (f.stretch - 1.0) < 1.0e-6);
                    speed.addItem (301, "Twice as long");
                    speed.addItem (302, "Half as long");
                    speed.addItem (303, "To whole bars");
                    speed.addItem (304, "To the song's tempo", smp != nullptr && smp->bpm > 0.0);
                    speed.addSeparator();
                    speed.addItem (305, "Tape: the pitch follows the length", true, f.tape);
                    m.addSubMenu ("Stretch", speed);
                    fades.addItem (320, "None");
                    fades.addItem (321, "Short, both ends");
                    fades.addItem (322, "Crossfade where pills on a track overlap");
                    m.addSubMenu ("Fades", fades);
                    m.addItem (306, "Reverse", true, f.reverse);
                    // (7.6.3) a pill of its own piece of the sound: the rest is not kept in the patch
                    m.addItem (330, "Trim Left: drop the sound before it");
                    m.addItem (331, "Trim Right: drop the sound after it");
                    if (smp != nullptr)
                    {
                        m.addSeparator();
                        m.addItem (510, smp->bpm > 0.0 ? "Set the patch's tempo to " + juce::String (smp->bpm, 1) + " BPM" : juce::String ("No tempo found in it"), smp->bpm > 0.0);
                        m.addItem (512, "Its tempo is half of that", smp->bpm >= 40.0);
                        m.addItem (513, "Its tempo is double that", smp->bpm > 0.0 && smp->bpm <= 400.0);
                    }
                }
                if (au != nullptr)
                {
                    m.addSeparator();
                    juce::PopupMenu shape;
                    shape.addItem (400, "Upside down");
                    shape.addItem (401, "Backwards");
                    shape.addSeparator();
                    shape.addItem (402, "Flat");
                    shape.addItem (403, "Ramp up");
                    shape.addItem (404, "Ramp down");
                    shape.addItem (405, "A wave a bar");
                    shape.addItem (406, "A wave a beat");
                    m.addSubMenu ("Curve", shape);
                }
            }
            juce::Component::SafePointer<ArrangerView> safe (this);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe] (int r) { if (safe != nullptr && r > 0) safe->clipMenuChosen (r); });
        }
        void clipMenuChosen (int r)
        {
            auto* a = arr();
            if (a == nullptr) return;
            if (r == 1) { sel.clear(); for (const auto& p : a->pills) sel.insert (p.uid); repaint(); return; }
            auto ps = chosen();
            if (ps.empty()) return;
            if (r == 13) { eraseChosen(); repaint(); return; }
            if (r == 330 || r == 331)
            {
                std::vector<int> uids;
                for (auto* p : ps) if (p->kind == Kind::Sample) { if (p->uid == 0) p->uid = FruitArrangerModule::newUid(); uids.push_back (p->uid); }
                juce::Component::SafePointer<ArrangerView> safe (this);
                a->trimPills (std::move (uids), r == 330, [safe] { if (safe != nullptr) safe->repaint(); });
                return;
            }
            if (r == 10)
            {
                double from = 1.0e15, to = 0.0;
                for (auto* p : ps) { from = juce::jmin (from, p->start); to = juce::jmax (to, p->start + p->length); }
                const double step = juce::jmax (0.25, snapBeats()), by = juce::jmax (0.25, std::ceil ((to - from) / step - 1.0e-6) * step);
                std::vector<Pill> made;
                for (auto* p : ps) { made.push_back (*p); made.back().uid = FruitArrangerModule::newUid(); made.back().start += by; }
                sel.clear();
                for (auto& p : made) { sel.insert (p.uid); a->pills.push_back (p); }
                selectedPill = made.size() == 1 ? (int) a->pills.size() - 1 : -1;
            }
            else if (r == 11)
            {
                bool allMuted = true;
                for (auto* p : ps) allMuted = allMuted && p->sound.mute;
                for (auto* p : ps) p->sound.mute = ! allMuted;
            }
            else if (r == 12)
            {
                const double at = snapped (a->uiBeat.load());
                std::vector<int> cut;
                for (int i = 0; i < (int) a->pills.size(); ++i) if (isSelected (a->pills[(size_t) i])) cut.push_back (i);
                for (int i : cut) a->slicePill (i, at);
            }
            else if (r == 510 || r == 512 || r == 513)
            {
                for (auto* p : ps)
                    if (p->kind == Kind::Sample && a->sample (p->item) != nullptr)
                    {
                        auto& smp = a->samples[(size_t) p->item - 1];
                        if (r == 512) smp.bpm *= 0.5;
                        else if (r == 513) smp.bpm *= 2.0;
                        else a->tempoWish.store (juce::jlimit (20.0, 999.0, smp.bpm));
                        break;
                    }
            }
            else if (r >= 400 && r <= 406)
            {
                for (auto* p : ps)
                {
                    auto* au = p->kind == Kind::Auto ? a->automation (p->item) : nullptr;
                    if (au == nullptr) continue;
                    const float c0 = p->curveFrom, c1 = p->curveTo, w = juce::jmax (1.0e-5f, c1 - c0);
                    std::vector<juce::Point<float>> part;
                    if (r <= 401)
                    {
                        part.push_back ({ 0.0f, curveAt (au->points, c0) });
                        for (const auto& q : au->points) if (q.x > c0 && q.x < c1) part.push_back ({ (q.x - c0) / w, q.y });
                        part.push_back ({ 1.0f, curveAt (au->points, c1) });
                        if (r == 400) for (auto& q : part) q.y = 1.0f - q.y;
                        else { for (auto& q : part) q.x = 1.0f - q.x; std::reverse (part.begin(), part.end()); }
                    }
                    if (r == 402) { const float v = curveAt (au->points, c0); part = { { 0.0f, v }, { 1.0f, v } }; }
                    if (r == 403) part = { { 0.0f, 0.0f }, { 1.0f, 1.0f } };
                    if (r == 404) part = { { 0.0f, 1.0f }, { 1.0f, 0.0f } };
                    if (r == 405 || r == 406)
                    {
                        const int waves = juce::jlimit (1, 256, (int) std::round (p->length / (r == 405 ? 4.0 : 1.0)));
                        for (int k = 0; k <= waves * 8; ++k)
                            part.push_back ({ (float) k / (float) (waves * 8), 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) k / 8.0f) });
                    }
                    setCurvePart (*au, c0, c1, part);
                }
            }
            else
            {
                bool reversed = false, taped = false, first = true;
                const double spb = 60.0 / a->tempo();
                for (auto* p : ps)
                {
                    const auto* smp = p->kind == Kind::Sample ? a->sample (p->item) : nullptr;
                    if (smp == nullptr) continue;
                    auto& f = p->sound;
                    if (first) { reversed = f.reverse; taped = f.tape; first = false; }
                    if (r >= 76 && r <= 112) { f.semitones = (float) (r - 100); f.dropOwn(); }
                    if (r >= 176 && r <= 206) f.gain = juce::Decibels::decibelsToGain ((float) (r - 200));
                    if (r == 240 && smp->peaks != nullptr && smp->audio != nullptr)
                    {
                        auto plain = f;
                        plain.gain = 1.0f;
                        float lo = 0.0f, hi = 0.0f;
                        if (clips::waveRange (plain, *smp->audio, *smp->peaks, smp->rate, 0, smp->frames(),
                                              p->offset * spb, (p->offset + p->length) * spb, lo, hi))
                            if (const float peak = juce::jmax (-lo, hi); peak > 1.0e-4f) f.gain = juce::jmin (4.0f, 0.98f / peak);
                    }
                    if (r == 300) setStretch (*p, 1.0);
                    if (r == 301) setStretch (*p, f.stretch * 2.0);
                    if (r == 302) setStretch (*p, f.stretch * 0.5);
                    if (r == 303 || r == 304)
                    {
                        // (a pill longer than its sample is first as long as that)
                        const double sound = smp->seconds() / spb * f.stretch - p->offset;
                        if (sound > 0.01) p->length = juce::jmin (p->length, sound);
                        if (r == 303) setStretch (*p, f.stretch * juce::jmax (4.0, std::round (p->length / 4.0) * 4.0) / p->length);
                        else if (smp->bpm > 0.0) setStretch (*p, smp->bpm / a->tempo());
                    }
                    if (r == 305) { f.tape = ! taped; f.dropOwn(); }
                    if (r == 306)
                    {
                        const double sound = smp->seconds() / spb * f.stretch;
                        p->offset = juce::jmax (0.0, sound - p->offset - juce::jmin (p->length, juce::jmax (0.0, sound - p->offset)));
                        f.reverse = ! reversed;
                        f.dropOwn();
                    }
                    if (r == 320) p->fadeIn = p->fadeOut = 0.0;
                    if (r == 321) p->fadeIn = p->fadeOut = juce::jmin (0.25, p->length * 0.25);
                    if (r == 322)
                        for (const auto& o : a->pills)
                            if (o.uid != p->uid && o.track == p->track && o.kind == Kind::Sample)
                            {
                                if (o.start > p->start && o.start < p->start + p->length) p->fadeOut = p->start + p->length - o.start;
                                if (o.start < p->start && o.start + o.length > p->start) p->fadeIn = juce::jmin (p->length, o.start + o.length - p->start);
                            }
                    FruitArrangerModule::fitFades (*p);
                }
            }
            a->growTracks();
            a->publish();
            repaint();
        }
        // Mute and Erase go over every pill the finger passes, each once
        void paintOver (juce::Point<float> pt)
        {
            auto* a = arr();
            const int i = trackArea().toFloat().contains (pt) ? pillAt (pt) : -1;
            if (a == nullptr || i < 0) return;
            auto& p = a->pills[(size_t) i];
            const int uid = p.uid;
            if (painted.count (uid) > 0) return;
            if (drag == Drag::Mute) { if (painted.empty()) paintTo = ! p.sound.mute; p.sound.mute = paintTo; }
            else { sel.erase (uid); selectedPill = -1; a->pills.erase (a->pills.begin() + i); }
            painted.insert (uid);
            a->publish();
        }
        // Draw Curve: the finger's line right on an automation pill
        void drawOnPill (juce::Point<float> pt)
        {
            auto* a = arr();
            if (a == nullptr || selectedPill < 0 || selectedPill >= (int) a->pills.size()) return;
            const auto& p = a->pills[(size_t) selectedPill];
            auto* au = p.kind == Kind::Auto ? a->automation (p.item) : nullptr;
            if (au == nullptr) return;
            const auto r = pillRect (p).reduced (1.0f, 2.0f).withTrimmedTop (8.0f);
            const float w = juce::jmax (1.0e-5f, p.curveTo - p.curveFrom);
            const float x = p.curveFrom + w * juce::jlimit (0.0f, 1.0f, (pt.x - r.getX()) / juce::jmax (1.0f, r.getWidth()));
            const float y = juce::jlimit (0.0f, 1.0f, (r.getBottom() - pt.y) / juce::jmax (1.0f, r.getHeight()));
            const float x0 = lastDrawX < 0.0f ? x : juce::jmin (x, lastDrawX), x1 = lastDrawX < 0.0f ? x : juce::jmax (x, lastDrawX);
            const float gap = w * 0.5f / juce::jmax (1.0f, r.getWidth() / 6.0f);
            au->points.erase (std::remove_if (au->points.begin(), au->points.end(), [&] (const juce::Point<float>& q) { return q.x >= x0 - gap && q.x <= x1 + gap; }), au->points.end());
            au->points.push_back ({ x, y });
            std::sort (au->points.begin(), au->points.end(), [] (const auto& q, const auto& o) { return q.x < o.x; });
            if (au->points.front().x > 0.0f) au->points.insert (au->points.begin(), { 0.0f, au->points.front().y });
            if (au->points.back().x < 1.0f) au->points.push_back ({ 1.0f, au->points.back().y });
            lastDrawX = x;
            a->publish();
        }

        void highlight (Kind k, int item) { highlightKind = k; highlightItem = item; repaint(); }

        void mouseDown (const juce::MouseEvent& e) override
        {
            auto* a = arr();
            if (a == nullptr) return;
            downAt = e.position;
            moved = false;
            drag = Drag::None;
            const auto pt = e.position;
            if (rulerArea().toFloat().contains (pt))
            {
                // (7.5.3) the top of the ruler: the loop region (drag to make, move or size it; two taps clear it)
                if (pt.y < (float) (rulerArea().getY() + stripeH))
                {
                    const auto now = juce::Time::getMillisecondCounter();
                    if (lastStripeTap != 0 && now - lastStripeTap < 380 && std::abs (pt.x - lastStripeX) < 14.0f) { a->loopStart = a->loopEnd = 0.0; a->publish(); lastStripeTap = 0; repaint(); return; }
                    lastStripeTap = now;
                    lastStripeX = pt.x;
                    downBeat = juce::jmax (0.0, beatAtX (pt.x));
                    downLoopStart = a->loopStart;
                    downLoopEnd = a->loopEnd;
                    const bool set = a->loopEnd > a->loopStart;
                    const float x0 = xAtBeat (a->loopStart), x1 = xAtBeat (a->loopEnd);
                    const float grip = juce::jlimit (2.0f, 13.0f, (x1 - x0) * 0.30f);
                    drag = set && std::abs (pt.x - x0) < grip ? Drag::LoopLeft : set && std::abs (pt.x - x1) < grip ? Drag::LoopRight
                         : set && pt.x > x0 && pt.x < x1 ? Drag::LoopMove : Drag::LoopNew;
                    return;
                }
                drag = Drag::Seek; a->seek (juce::jmax (0.0, beatAtX (pt.x))); return;
            }
            if (sidebarArea().toFloat().contains (pt))
            {
                for (const auto& en : entries)
                    if (en.r.toFloat().contains (pt))
                    {
                        const bool again = highlightKind == en.kind && highlightItem == en.item
                                        && juce::Time::getMillisecondCounter() - lastTapTime < 400;
                        lastTapTime = juce::Time::getMillisecondCounter();
                        highlight (en.kind, en.item);
                        if (again || e.mods.isPopupMenu()) itemMenu (en.kind, en.item);
                        return;
                    }
                return;
            }
            if (headerArea().toFloat().contains (pt))
            {
                const int t = trackAtY (pt.y);
                if (t >= 0 && t < (int) a->tracks.size()) { a->tracks[(size_t) t].mute = ! a->tracks[(size_t) t].mute; a->publish(); repaint(); }
                return;
            }
            if (bottomArea().toFloat().contains (pt))
            {
                if (highlightKind == Kind::Auto && a->automation (highlightItem) != nullptr && curveArea().expanded (6.0f).contains (pt)) curveDown (pt);
                return;
            }
            if (! trackArea().toFloat().contains (pt)) return;
            const int i = pillAt (pt);
            copyMade = false;
            dragAt = pt;
            painted.clear();
            // (7.6.1) a long press or a right-click on a pill: the Clip menu
            if (e.mods.isPopupMenu())
            {
                if (i < 0) return;
                if (! isSelected (a->pills[(size_t) i])) { select (i); highlight (a->pills[(size_t) i].kind, a->pills[(size_t) i].item); }
                repaint();
                clipMenu();
                return;
            }
            // (7.6.1) the tools that work the same on every pill
            if (tool == clips::toolSlice) { drag = Drag::Cut; return; }                       // (a tap cuts the pill there, a drag all it crosses)
            if (tool == clips::toolMute || tool == clips::toolErase)
            {
                drag = tool == clips::toolMute ? Drag::Mute : Drag::Erase;
                paintOver (pt);
                if (i < 0) { drag = Drag::Pan; downScroll = a->scrollBeats; downScrollTrack = a->scrollTrack; }
                repaint();
                return;
            }
            if (tool == clips::toolSelect && i < 0)
            {
                if (! e.mods.isShiftDown()) { sel.clear(); selectedPill = -1; }
                drag = Drag::Box;
                repaint();
                return;
            }
            if (i >= 0)
            {
                if (tool == clips::toolCurve || tool == clips::toolFade || tool == clips::toolLevel || tool == clips::toolStretch)
                {
                    select (i);
                    const auto& p = a->pills[(size_t) i];
                    const auto r = pillRect (p);
                    const bool leftHalf = pt.x < r.getCentreX();
                    highlight (p.kind, p.item);
                    downPill = p;
                    grabOffset = beatAtX (pt.x) - p.start;
                    downBeat = beatAtX (pt.x);
                    downStart = p.start; downLength = p.length; downTrack = p.track; downPillOffset = p.offset; downCurveFrom = p.curveFrom;
                    lastDrawX = -1.0f;
                    if (tool == clips::toolCurve) { if (p.kind == Kind::Auto) { drag = Drag::PillCurve; drawOnPill (pt); } }
                    else if (tool == clips::toolStretch)
                        drag = p.kind == Kind::Pattern ? (leftHalf ? Drag::SizeLeft : Drag::SizePill) : (leftHalf ? Drag::StretchLeft : Drag::StretchRight);
                    else if (p.kind != Kind::Sample) {}
                    else if (tool == clips::toolLevel) drag = Drag::Level;
                    else { drag = leftHalf ? Drag::FadeIn : Drag::FadeOut; downFade = -1.0; mouseDrag (e); }
                    repaint();
                    return;
                }
                // (7.5.3) Copy (or Ctrl / Alt + drag): a copy of it goes along with the drag (7.6.1: or of all that is selected)
                const bool copying = tool == clips::toolCopy || e.mods.isCtrlDown() || e.mods.isAltDown();
                if (tool == clips::toolSelect && ! isSelected (a->pills[(size_t) i])) { if (! e.mods.isShiftDown()) sel.clear(); sel.insert (a->pills[(size_t) i].uid); selectedPill = i; }
                const bool many = sel.size() > 1 && isSelected (a->pills[(size_t) i]);
                if (! many) select (i);
                downStart = a->pills[(size_t) i].start;
                downTrack = a->pills[(size_t) i].track;
                grabOffset = beatAtX (pt.x) - downStart;
                highlight (a->pills[(size_t) i].kind, a->pills[(size_t) i].item);
                if (copying)
                {
                    std::vector<Pill> made;
                    for (auto* p : chosen()) { made.push_back (*p); made.back().uid = FruitArrangerModule::newUid(); }
                    sel.clear();
                    for (auto& p : made) { sel.insert (p.uid); a->pills.push_back (p); }
                    selectedPill = made.size() == 1 ? (int) a->pills.size() - 1 : -1;
                    copyMade = true;
                }
                if (copying || many || tool == clips::toolSelect)
                {
                    grabbed.clear();
                    for (auto* p : chosen()) grabbed.push_back ({ p->uid, p->start, p->track });
                    drag = Drag::Many;
                    return;
                }
                const auto& p = a->pills[(size_t) i];
                const auto r = pillRect (p);
                const float gripW = e.source.isTouch() ? 14.0f : 10.0f;   // (7.6.1: wider for a finger)
                drag = (r.getRight() - pt.x < gripW && r.getWidth() > gripW * 2.4f) ? Drag::SizePill
                     : (pt.x - r.getX() < gripW && r.getWidth() > gripW * 2.4f) ? Drag::SizeLeft : Drag::MovePill;
                // a sample's fade handles, at the top of the pill
                if (p.kind == Kind::Sample && pt.y < r.getY() + 8.0f)
                {
                    const float d0 = std::abs (pt.x - fadeHandleX (p, true)), d1 = std::abs (pt.x - fadeHandleX (p, false));
                    if (juce::jmin (d0, d1) < 9.0f)
                    {
                        drag = d0 < d1 || (d0 == d1 && pt.x < r.getCentreX()) ? Drag::FadeIn : Drag::FadeOut;
                        downFade = drag == Drag::FadeIn ? p.fadeIn : p.fadeOut;
                    }
                }
                downPill = p;
                downLength = p.length;
                downPillOffset = p.offset;
                downCurveFrom = p.curveFrom;
                return;
            }
            select (-1);
            drag = Drag::Pan;
            downScroll = a->scrollBeats;
            downScrollTrack = a->scrollTrack;
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            auto* a = arr();
            if (a == nullptr) return;
            if (e.position.getDistanceFrom (downAt) > 6.0f) moved = true;
            dragAt = e.position;
            const double snap = snapBeats();
            switch (drag)
            {
                case Drag::Seek: a->seek (juce::jmax (0.0, beatAtX (e.position.x))); break;
                case Drag::Pan:
                    if (! moved) break;
                    a->scrollBeats = juce::jmax (0.0, downScroll - (double) ((e.position.x - downAt.x) / zoomNow()));
                    a->scrollTrack = juce::jlimit (0, juce::jmax (0, (int) a->tracks.size() - 1), downScrollTrack - (int) std::round ((e.position.y - downAt.y) / (float) rowHNow()));
                    break;
                case Drag::MovePill:
                    if (! moved || selectedPill < 0 || selectedPill >= (int) a->pills.size()) break;
                    {
                        auto& p = a->pills[(size_t) selectedPill];
                        p.start = juce::jmax (0.0, std::round ((beatAtX (e.position.x) - grabOffset) / snap) * snap);
                        p.track = juce::jlimit (0, (int) a->tracks.size() - 1, trackAtY (e.position.y));
                    }
                    break;
                case Drag::SizePill:
                    if (selectedPill < 0 || selectedPill >= (int) a->pills.size()) break;
                    {
                        auto& p = a->pills[(size_t) selectedPill];
                        if (! moved) break;
                        p.length = juce::jmax (least(), std::round ((beatAtX (e.position.x) - p.start) / snap) * snap);
                        // (7.6.1) an automation cut shorter keeps its curve as it is, and shows more of it again when widened
                        if (p.kind == Kind::Auto && downPill.curveTo > downPill.curveFrom)
                        {
                            const double perBeat = (double) (downPill.curveTo - downPill.curveFrom) / downPill.length;
                            const double end = (double) downPill.curveFrom + perBeat * p.length;
                            if (p.length <= downPill.length || end <= 1.0) p.curveTo = (float) juce::jmin (1.0, end);
                            else p.curveTo = 1.0f;   // (wider than its curve: stretched)
                        }
                        FruitArrangerModule::fitFades (p);
                    }
                    break;
                case Drag::SizeLeft:   // (7.5.3) its left end: what it plays from moves with it
                    if (selectedPill < 0 || selectedPill >= (int) a->pills.size()) break;
                    {
                        auto& p = a->pills[(size_t) selectedPill];
                        double lowest = juce::jmax (0.0, downStart - downPillOffset);
                        if (p.kind == Kind::Auto && p.curveTo > downCurveFrom)
                            lowest = juce::jmax (0.0, downStart - (double) downCurveFrom * downLength / (double) (p.curveTo - downCurveFrom));
                        const double ns = juce::jlimit (lowest, juce::jmax (lowest, downStart + downLength - least()), std::round ((beatAtX (e.position.x) - grabOffset) / snap) * snap);
                        const double d = ns - downStart;
                        p.start = ns;
                        p.length = downLength - d;
                        p.offset = downPillOffset + d;
                        if (p.kind == Kind::Auto)
                            p.curveFrom = juce::jlimit (0.0f, p.curveTo, downCurveFrom + (p.curveTo - downCurveFrom) * (float) (d / downLength));
                        FruitArrangerModule::fitFades (p);
                    }
                    break;
                case Drag::FadeIn:
                case Drag::FadeOut:
                    if (selectedPill < 0 || selectedPill >= (int) a->pills.size()) break;
                    {
                        auto& p = a->pills[(size_t) selectedPill];
                        const double by = (double) (e.position.x - downAt.x) / zoomNow();
                        if (downFade < 0.0)   // (7.6.1) the Fade tool: right to where the finger is
                        {
                            const double at = beatAtX (e.position.x);
                            if (drag == Drag::FadeIn) p.fadeIn = juce::jlimit (0.0, juce::jmax (0.0, p.length - p.fadeOut), at - p.start);
                            else p.fadeOut = juce::jlimit (0.0, juce::jmax (0.0, p.length - p.fadeIn), p.start + p.length - at);
                        }
                        else if (drag == Drag::FadeIn) p.fadeIn = juce::jlimit (0.0, juce::jmax (0.0, p.length - p.fadeOut), downFade + by);
                        else p.fadeOut = juce::jlimit (0.0, juce::jmax (0.0, p.length - p.fadeIn), downFade - by);
                        a->publish();
                    }
                    break;
                case Drag::LoopNew:
                case Drag::LoopMove:
                case Drag::LoopLeft:
                case Drag::LoopRight:
                {
                    const double b = juce::jmax (0.0, beatAtX (e.position.x));
                    if (moved) lastStripeTap = 0;
                    auto q = [snap] (double x) { return std::round (x / snap) * snap; };
                    if (drag == Drag::LoopNew)
                    {
                        const double x0 = q (downBeat), x1 = q (b);
                        if (std::abs (x1 - x0) >= snap) { a->loopStart = juce::jmin (x0, x1); a->loopEnd = juce::jmax (x0, x1); }
                    }
                    else if (drag == Drag::LoopMove)
                    {
                        const double len = downLoopEnd - downLoopStart;
                        a->loopStart = juce::jmax (0.0, q (downLoopStart + b - downBeat));
                        a->loopEnd = a->loopStart + len;
                    }
                    else if (drag == Drag::LoopLeft) a->loopStart = juce::jlimit (0.0, juce::jmax (0.0, downLoopEnd - snap), q (downLoopStart + b - downBeat));
                    else a->loopEnd = juce::jmax (downLoopStart + snap, q (downLoopEnd + b - downBeat));
                    a->publish();
                    break;
                }
                case Drag::Curve: curveDrag (e.position); break;
                //--- (7.6.1)
                case Drag::PillCurve: drawOnPill (e.position); break;
                case Drag::Cut: break;
                case Drag::Mute:
                case Drag::Erase: paintOver (e.position); break;
                case Drag::Box:
                {
                    const juce::Rectangle<float> box (downAt, dragAt);
                    sel.clear();
                    for (const auto& p : a->pills) if (pillRect (p).intersects (box)) sel.insert (p.uid);
                    break;
                }
                case Drag::Many:
                {
                    if (! moved) break;
                    double by = snapped (beatAtX (e.position.x) - grabOffset) - downStart;
                    int byTracks = trackAtY (e.position.y) - trackAtY (downAt.y);
                    for (const auto& q : grabbed) { by = juce::jmax (by, -q.start); byTracks = juce::jlimit (-q.track, (int) a->tracks.size() - 1 - q.track, byTracks); }
                    for (const auto& q : grabbed) for (auto& p : a->pills) if (p.uid == q.uid) { p.start = q.start + by; p.track = q.track + byTracks; }
                    break;
                }
                case Drag::Level:
                    if (selectedPill < 0 || selectedPill >= (int) a->pills.size()) break;
                    {
                        const float db = juce::jlimit (-60.0f, 12.0f, juce::Decibels::gainToDecibels (juce::jmax (0.001f, downPill.sound.gain), -60.0f) - (e.position.y - downAt.y) * 0.2f);
                        a->pills[(size_t) selectedPill].sound.gain = db <= -59.9f ? 0.0f : std::abs (db) < 0.3f ? 1.0f : juce::Decibels::decibelsToGain (db);
                        a->publish();
                    }
                    break;
                case Drag::StretchLeft:
                case Drag::StretchRight:
                    if (! moved || selectedPill < 0 || selectedPill >= (int) a->pills.size()) break;
                    {
                        auto& p = a->pills[(size_t) selectedPill];
                        const double end = downStart + downLength, d = beatAtX (e.position.x) - downBeat;
                        double nl = drag == Drag::StretchRight ? juce::jmax (least(), snapped (end + d) - downStart)
                                                               : end - juce::jlimit (0.0, juce::jmax (0.0, end - least()), snapped (downStart + d));
                        const int uid = p.uid;
                        p = downPill;
                        p.uid = uid;
                        if (p.kind == Kind::Sample) setStretch (p, downPill.sound.stretch * nl / downLength); else p.length = nl;
                        if (drag == Drag::StretchLeft) p.start = juce::jmax (0.0, end - p.length);
                    }
                    break;
                case Drag::None: default: break;
            }
            repaint();
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            auto* a = arr();
            if (a == nullptr) return;
            if (copyMade && ! moved)
            {
                // (7.5.3) a copy that was not dragged away is taken back
                a->pills.erase (std::remove_if (a->pills.begin(), a->pills.end(), [this] (const Pill& p) { return isSelected (p); }), a->pills.end());
                select (-1);
                copyMade = false;
                drag = Drag::None;
                a->publish();
                repaint();
                return;
            }
            copyMade = false;
            if (drag == Drag::Cut)   // (7.6.1) a tap cuts the pill there, a line every pill it crosses
            {
                if (! moved)
                {
                    if (const int i = pillAt (downAt); i >= 0 && a->slicePill (i, snapped (beatAtX (downAt.x)))) select ((int) a->pills.size() - 1);
                }
                else
                {
                    const juce::Line<float> line (downAt, e.position);
                    const float y0 = juce::jmin (line.getStartY(), line.getEndY()), y1 = juce::jmax (line.getStartY(), line.getEndY()), dy = line.getEndY() - line.getStartY();
                    for (int i = 0, n = (int) a->pills.size(); i < n; ++i)
                    {
                        const auto r = pillRect (a->pills[(size_t) i]);
                        if (r.getBottom() < y0 || r.getY() > y1) continue;
                        const float k = std::abs (dy) < 1.0f ? 0.0f : juce::jlimit (0.0f, 1.0f, (r.getCentreY() - line.getStartY()) / dy);
                        const float x = line.getStartX() + (line.getEndX() - line.getStartX()) * k;
                        if (x > r.getX() && x < r.getRight()) a->slicePill (i, snapped (beatAtX (x)));
                    }
                }
            }
            else if (drag == Drag::Box) selectedPill = -1;
            else if (drag == Drag::Many)
            {
                if (moved) { a->growTracks(); a->publish(); }
                else if (tool != clips::toolSelect) { if (const int i = pillAt (e.position); i >= 0) select (i); }   // (a tap on one of several picks it out)
            }
            else if (drag == Drag::StretchLeft || drag == Drag::StretchRight) { if (moved) { a->growTracks(); a->publish(); } }
            else if (drag == Drag::SizeLeft || drag == Drag::FadeIn || drag == Drag::FadeOut
                || drag == Drag::LoopNew || drag == Drag::LoopMove || drag == Drag::LoopLeft || drag == Drag::LoopRight)
            {
                a->publish();   // (7.5.3)
            }
            else if ((drag == Drag::MovePill || drag == Drag::SizePill) && selectedPill >= 0)
            {
                if (moved || drag == Drag::SizePill) { a->growTracks(); a->publish(); }
                else
                {
                    // a tap on a pill: twice deletes it
                    const auto now = juce::Time::getMillisecondCounter();
                    if (lastTapPill == selectedPill && now - lastTapTime < 380) { a->removePill (selectedPill); select (-1); lastTapPill = -1; }
                    else { lastTapPill = selectedPill; lastTapTime = now; }
                }
            }
            else if (drag == Drag::Pan && ! moved && (tool == clips::toolDraw || tool == clips::toolCopy) && trackArea().toFloat().contains (e.position))
            {
                // a tap on an empty spot: another of what is highlighted
                if (highlightItem > 0 && a->itemValid (highlightKind, highlightItem))
                {
                    const double snap = snapBeats();
                    const int t = trackAtY (e.position.y);
                    if (t >= 0 && t < kMaxTracks)
                        select (a->placePill (highlightKind, highlightItem, t, std::floor (juce::jmax (0.0, beatAtX (e.position.x)) / snap) * snap));
                }
            }
            else if (drag == Drag::Curve) a->publish();
            drag = Drag::None;
            repaint();
        }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            auto* a = arr();
            if (a == nullptr) return;
            if (e.mods.isCommandDown() || e.mods.isCtrlDown()) { setZoom (zoomNow() * (w.deltaY > 0 ? 1.15f : 1.0f / 1.15f)); return; }
            if (e.mods.isAltDown()) { setRowHeight ((float) rowHNow() * (w.deltaY > 0 ? 1.12f : 1.0f / 1.12f)); return; }   // (7.5.3)
            if (std::abs (w.deltaX) > std::abs (w.deltaY) || e.mods.isShiftDown())
                a->scrollBeats = juce::jmax (0.0, a->scrollBeats - (double) ((std::abs (w.deltaX) > 0.0f ? w.deltaX : w.deltaY) * 200.0f / zoomNow()));
            else
                a->scrollTrack = juce::jlimit (0, juce::jmax (0, (int) a->tracks.size() - 1), a->scrollTrack - (w.deltaY > 0 ? 1 : -1));
            repaint();
        }

        // the curve editor
        void curveDown (juce::Point<float> pt)
        {
            auto* a = arr();
            auto* au = a != nullptr ? a->automation (highlightItem) : nullptr;
            if (au == nullptr) return;
            const auto c = curveArea();
            const auto [w0, w1] = curveWindow();   // (7.6.1)
            curvePoint = -1;
            for (int i = 0; i < (int) au->points.size(); ++i)
            {
                const juce::Point<float> q (c.getX() + (au->points[(size_t) i].x - w0) / (w1 - w0) * c.getWidth(), c.getBottom() - au->points[(size_t) i].y * c.getHeight());
                if (q.getDistanceFrom (pt) < 12.0f) curvePoint = i;
            }
            const auto now = juce::Time::getMillisecondCounter();
            if (curvePoint >= 0 && pt.getDistanceFrom (lastCurveTap) < 14.0f && now - lastTapTime < 380 && au->points.size() > 2)
            {
                au->points.erase (au->points.begin() + curvePoint);     // tapped twice: away
                curvePoint = -1;
                a->publish();
                lastCurveTap = { -100.0f, -100.0f };
                return;
            }
            lastCurveTap = pt;
            lastTapTime = now;
            if (curvePoint < 0)
            {
                const juce::Point<float> v (w0 + (w1 - w0) * juce::jlimit (0.0f, 1.0f, (pt.x - c.getX()) / c.getWidth()), juce::jlimit (0.0f, 1.0f, (c.getBottom() - pt.y) / c.getHeight()));
                au->points.push_back (v);
                std::sort (au->points.begin(), au->points.end(), [] (auto x, auto y) { return x.x < y.x; });
                for (int i = 0; i < (int) au->points.size(); ++i) if (au->points[(size_t) i] == v) curvePoint = i;
            }
            drag = Drag::Curve;
            a->publish();
        }
        void curveDrag (juce::Point<float> pt)
        {
            auto* a = arr();
            auto* au = a != nullptr ? a->automation (highlightItem) : nullptr;
            if (au == nullptr || curvePoint < 0 || curvePoint >= (int) au->points.size()) return;
            const auto c = curveArea();
            const auto [w0, w1] = curveWindow();
            const float gap = 0.002f * (w1 - w0);
            float x = w0 + (w1 - w0) * juce::jlimit (0.0f, 1.0f, (pt.x - c.getX()) / c.getWidth());
            if (curvePoint > 0) x = juce::jmax (x, au->points[(size_t) curvePoint - 1].x + gap);
            if (curvePoint + 1 < (int) au->points.size()) x = juce::jmin (x, au->points[(size_t) curvePoint + 1].x - gap);
            au->points[(size_t) curvePoint] = { juce::jlimit (0.0f, 1.0f, x), juce::jlimit (0.0f, 1.0f, (c.getBottom() - pt.y) / c.getHeight()) };
            a->publish();
        }

        // an item's menu (tapped twice in the sidebar)
        void itemMenu (Kind k, int item)
        {
            auto* a = arr();
            if (a == nullptr) return;
            juce::PopupMenu m;
            m.addSectionHeader (itemName (k, item));
            if (k == Kind::Pattern) if (auto* p = a->pattern (item); p != nullptr && ! p->valid) m.addItem (-1, "Crossed out: " + p->problem, false);
            if (k == Kind::Auto) if (auto* au = a->automation (item); au != nullptr && ! au->valid) m.addItem (-1, "Crossed out: " + au->problem, false);
            m.addItem (1, k == Kind::Pattern ? "Take off the arranger (Rescan brings it back)" : "Remove, with its pills");
            juce::Component::SafePointer<ArrangerView> safe (this);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe, k, item] (int r)
            {
                if (safe == nullptr || r != 1) return;
                if (auto* aa = safe->arr())
                {
                    aa->removeItem (k, item);
                    if (safe->requestPatchEdit != nullptr) safe->requestPatchEdit ([] (AquanodeModularAudioProcessor& proc, int) { proc.routingChanged(); });
                    safe->highlightItem = 0;
                    safe->repaint();
                }
            });
        }

        //=== Modulate Parameter: the knob last turned anywhere in the patch =======
        using Knob = FruitArrangerModule::Knob;
        Knob lastKnob;
        std::map<std::pair<int, int>, float> knobSnapshot;   // (a hosted plugin's own knobs: 100000 + their index)
        std::vector<FruitArrangerModule::Turned> turned;     // (7.6.1) what the last scan found moved
        void scanKnobs()
        {
            turned.clear();
            auto* a = arr();
            if (a == nullptr || a->owner == nullptr) return;
            auto& proc = *a->owner;
            std::set<std::pair<int, juce::String>> automated;
            std::set<std::pair<int, int>> pluginAutomated;
            for (const auto& au : a->autos)
            {
                if (au.pluginParam < 0) automated.insert ({ au.moduleId, au.paramId });
                else if (! a->pluginTouched[(size_t) juce::jlimit (0, kAutos, au.number)].load (std::memory_order_relaxed)) pluginAutomated.insert ({ au.moduleId, au.pluginParam });
            }
            for (int id : proc.getModuleIds())
            {
                if (id == a->selfId) continue;
                auto* inst = proc.getInstance (id);
                if (inst == nullptr) continue;
                const auto& params = inst->descriptor().params;
                for (int k = 0; k < (int) params.size(); ++k)
                {
                    const auto& s = params[(size_t) k];
                    if (! s.modulatable || (s.hidden && ! s.hiddenCableTarget)) continue;
                    if (s.type != ParamType::Rotary && s.type != ParamType::RotarySteppedList) continue;
                    const auto key = std::make_pair (id, k);
                    const float v = inst->dsp->getParameterBase (k);
                    auto it = knobSnapshot.find (key);
                    if (it == knobSnapshot.end()) { knobSnapshot[key] = v; continue; }
                    if (std::abs (it->second - v) > 1.0e-6f)
                    {
                        it->second = v;
                        const Knob knob { id, k, -1, inst->descriptor().displayName + ": " + s.label };
                        turned.push_back ({ knob, a->knobValue01 (knob) });
                        if (automated.count ({ id, s.id }) == 0) lastKnob = knob;
                    }
                }
                // (7.6.1) the knobs of the plugin it hosts
                auto* pl = FruitArrangerModule::hostedIn (inst);
                if (pl == nullptr) continue;
                const auto& ps = pl->getParameters();
                for (int k = 0; k < juce::jmin (4096, ps.size()); ++k)
                {
                    const auto key = std::make_pair (id, 100000 + k);
                    const float v = ps[k]->getValue();
                    auto it = knobSnapshot.find (key);
                    if (it == knobSnapshot.end()) { knobSnapshot[key] = v; continue; }
                    if (std::abs (it->second - v) > 1.0e-5f)
                    {
                        it->second = v;
                        if (pluginAutomated.count ({ id, k }) > 0) continue;
                        const Knob knob { id, -1, k, inst->descriptor().displayName + ": " + ps[k]->getName (40) };
                        turned.push_back ({ knob, v });
                        if (a->automationOf (knob) == nullptr) lastKnob = knob;
                    }
                }
            }
            if (turned.size() > 24) turned.clear();   // (a preset, not a hand)
        }
        void modulate()
        {
            auto* a = arr();
            if (a == nullptr) return;
            if (lastKnob.module < 0 || a->owner == nullptr || a->owner->getInstance (lastKnob.module) == nullptr)
            {
                juce::NativeMessageBox::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Fruit Arranger",
                    "Turn a knob anywhere in the patch first, then press Modulate Parameter.");
                return;
            }
            const auto k = lastKnob;
            const double at = a->uiBeat.load();
            if (requestPatchEdit == nullptr) return;
            juce::Component::SafePointer<ArrangerView> safe (this);
            requestPatchEdit ([k, at, safe] (AquanodeModularAudioProcessor& proc, int id)
            {
                auto* inst = proc.getInstance (id);
                auto* aa = inst != nullptr ? dynamic_cast<FruitArrangerModule*> (inst->dsp.get()) : nullptr;
                if (aa == nullptr) return;
                if (! aa->addAutomation (k, at))
                {
                    juce::NativeMessageBox::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Fruit Arranger", "All 16 automation lanes are in use.");
                    return;
                }
                proc.routingChanged();   // (its link onto the knob)
                if (safe != nullptr) safe->highlight (Kind::Auto, aa->autos.empty() ? 0 : [&] { int n = 0; for (const auto& au : aa->autos) if (aa->isKnobOf (au, k)) n = au.number; return n; }());
            });
            lastKnob = {};
        }

        //=== Load Sample ===========================================================
        std::unique_ptr<juce::FileChooser> chooser;
        void loadSample()
        {
            chooser = std::make_unique<juce::FileChooser> ("Load a sample", juce::File(), aqp::android::pickerPatterns ("*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg"));
            juce::Component::SafePointer<ArrangerView> safe (this);
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe] (const juce::FileChooser& fc)
            {
                if (safe == nullptr) return;
                const auto url = fc.getURLResult();
                if (url.isEmpty()) return;
                juce::String name = url.isLocalFile() ? url.getLocalFile().getFileNameWithoutExtension() : juce::String();
               #if JUCE_ANDROID
                if (name.isEmpty())
                    if (auto doc = juce::AndroidDocument::fromDocument (url); doc.hasValue())
                        name = doc.getInfo().getName().upToLastOccurrenceOf (".", false, false);
               #endif
                if (name.isEmpty()) name = juce::URL::removeEscapeChars (url.getFileName()).upToLastOccurrenceOf (".", false, false);
                // decoded, brought to 48 kHz (a long one keeps its rate) and measured off the message thread
                auto* now = safe->arr();
                if (now == nullptr) return;
                ++safe->loading;
                juce::Thread::launch ([safe, url, name]
                {
                    auto sound = std::make_shared<longaudio::Sound>();
                    std::shared_ptr<const clips::Peaks> peaks;
                    double bpm = 0.0;
                    juce::String problem;
                    try
                    {
                        // (7.6.1: of any length, MP3s to their real end)
                        const bool ok = aquanode::audiofile::read (url, [&] (std::unique_ptr<juce::InputStream> input)
                        {
                            *sound = longaudio::read (std::move (input));
                            problem = sound->problem;
                            return sound->audio != nullptr && sound->audio->getNumSamples() > 1;
                        });
                        if (! ok && problem.isEmpty()) problem = "unreadable or unsupported audio";
                        if (ok)
                        {
                            problem = {};
                            if (std::abs (sound->rate - kRate) < 1.0) sound->rate = kRate;
                            else if (sound->audio->getNumSamples() <= longaudio::kInMemoryFrames)
                            {
                                sound->audio = std::make_shared<juce::AudioBuffer<float>> (SamplerModule::resample (*sound->audio, 0, sound->audio->getNumSamples() - 1, sound->rate / kRate));
                                sound->rate = kRate;
                            }
                            bpm = clips::detectBpm (*sound->audio, sound->rate);
                            peaks = clips::Peaks::of (*sound->audio, 0, sound->audio->getNumSamples());
                        }
                    }
                    catch (const std::bad_alloc&) { problem = "more than the memory holds"; }
                    juce::MessageManager::callAsync ([safe, sound, name, problem, bpm, peaks]
                    {
                        if (safe == nullptr) return;
                        safe->loading = juce::jmax (0, safe->loading - 1);
                        auto* a = safe->arr();
                        if (a == nullptr) return;
                        if (problem.isNotEmpty() || ! a->addSample (name, sound->audio, sound->rate, bpm, peaks))
                        {
                            juce::NativeMessageBox::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Fruit Arranger", "The file could not be loaded: " + problem + ".");
                            return;
                        }
                        safe->highlight (Kind::Sample, (int) a->samples.size());
                        a->markSampleChanged();
                    });
                });
            });
        }
        int loading { 0 };

        //=== (7.5.3) Save Region ==========================================
        int captureStalled { 0 };
        void saveRegion()
        {
            auto* a = arr();
            if (a == nullptr) return;
            const int st = a->captureState.load();
            if (st == 1 || st == 2) { a->cancelCapture(); a->setPlaying (false); return; }   // (pressed again: called off)
            if (a->hostIsPlaying())
            {
                juce::NativeMessageBox::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Fruit Arranger",
                    "Stop the host's transport first: Save Region plays the region with the arranger's own Play.");
                return;
            }
            if (a->pills.empty())
            {
                juce::NativeMessageBox::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Fruit Arranger", "There is nothing on the tracks to save yet.");
                return;
            }
            const bool region = a->loopEnd > a->loopStart;
            const double from = region ? a->loopStart : 0.0, to = region ? a->loopEnd : a->songEnd();
            if (! a->startCapture (from, to, 10.0))
                juce::NativeMessageBox::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Fruit Arranger", "The region could not be recorded (too long for the memory).");
            captureStalled = 0;
        }
        // the recording in: at 48 kHz, then where to save it
        void captureDone (FruitArrangerModule& a)
        {
            if (a.captureBuffer == nullptr || a.captureBuffer->getNumSamples() < 2) return;
            // (7.6.1) only what was recorded of it; at 48 kHz already it is not copied
            const std::shared_ptr<juce::AudioBuffer<float>> whole = a.captureBuffer;
            const int n = juce::jlimit (1, whole->getNumSamples(), a.captured);
            std::shared_ptr<juce::AudioBuffer<float>> audio { new juce::AudioBuffer<float> (whole->getArrayOfWritePointers(), whole->getNumChannels(), n), [whole] (juce::AudioBuffer<float>* b) { delete b; } };
            if (std::abs (a.captureRate - fruitflac::kRate) >= 1.0)
                audio = std::make_shared<juce::AudioBuffer<float>> (SamplerModule::resample (*audio, 0, n - 1, a.captureRate / fruitflac::kRate));
            a.captureBuffer.reset();
            chooser = std::make_unique<juce::FileChooser> ("Save Region as FLAC",
                juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Fruit Arranger region.flac"), aqp::android::pickerPatterns ("*.flac"));
            chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                [audio] (const juce::FileChooser& fc)
                {
                    const auto destination = fc.getURLResult();
                    if (destination.isEmpty()) return;
                    const juce::MemoryBlock mb = fruitflac::encode (*audio);
                    const auto problem = mb.getSize() > 0 ? aqp::files::writeDocument (destination, mb.getData(), mb.getSize()) : juce::String ("it could not be encoded");
                    if (problem.isNotEmpty())
                        juce::NativeMessageBox::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Fruit Arranger", "Could not save the region: " + problem + ".");
                });
        }

        //=== the timer =============================================================
        int tick { 0 }, seenVersion { -1 };
        std::map<int, int> seenEdits;   // roll id -> its edit counter: playing with a roll highlights its pattern
        void timerCallback() override
        {
            auto* a = arr();
            if (a == nullptr) return;
            ++tick;
            bool loopsChanged = false;
            for (auto& p : a->patterns)
                if (auto* roll = rollOf (*a, p.number))
                {
                    // its notes or its length changed: the pills follow (and the song's loop of it)
                    if (roll->loopLengthBeats() != p.loopBeats) { p.loopBeats = roll->loopLengthBeats(); loopsChanged = true; }
                    const int c = roll->getEditCounter();
                    auto it = seenEdits.find (p.rollId);
                    if (it == seenEdits.end()) seenEdits[p.rollId] = c;
                    else if (it->second != c) { it->second = c; highlight (Kind::Pattern, p.number); }
                }
            if (loopsChanged) a->publish();
            // (7.6.1) recording knobs, or one of them held by hand: looked at with every tick
            if (tick % 4 == 0 || a->recordMode.load() != 0 || a->isPlayingNow())
            {
                scanKnobs();
                a->recordKnobs (turned);
                if (a->recordProblem.isNotEmpty())
                {
                    juce::NativeMessageBox::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Fruit Arranger", a->recordProblem);
                    a->recordProblem = {};
                }
            }
            if (recordBox.getSelectedId() != a->recordMode.load() + 1) { recordBox.setSelectedId (a->recordMode.load() + 1, juce::dontSendNotification); applyButtonLook(); }
            loadButton.setButtonText (loading > 0 ? "Loading ..." : "Load Sample");
            {
                // (7.5.3) Save Region: its state on its button; stopped on the way: called off
                const int cst = a->captureState.load();
                if (cst == 1 || cst == 2)
                {
                    captureStalled = a->isPlayingNow() ? 0 : captureStalled + 1;
                    if (captureStalled > 15) a->cancelCapture();
                }
                else if (cst == 3) { a->captureState.store (0); captureDone (*a); }
                else if (cst == 4) a->captureState.store (0);
                const juce::String text = cst == 1 ? "Getting ready..." : cst == 2 ? "Recording..." : "Save Region";
                if (saveButton.getButtonText() != text) saveButton.setButtonText (text);
            }
            const bool playingNow = a->isPlayingNow();
            playButton.setButtonText (playingNow ? "Stop" : "Play");
            playButton.setToggleState (playingNow, juce::dontSendNotification);
            loopButton.setButtonText (a->getParameter ("loop") > 0.5f ? "Once" : "Loop");
            if (buttonsFruit != fruitLook()) { applyButtonLook(); repaint(); }
            const auto mod = lastKnob.module >= 0 ? "Modulate: " + lastKnob.label : juce::String ("Modulate Parameter");
            if (modulateButton.getButtonText() != mod) modulateButton.setButtonText (mod);
            // keep the playhead in view while it plays
            if (playingNow && drag == Drag::None)
            {
                const double b = a->uiBeat.load();
                const double visible = (double) trackArea().getWidth() / zoomNow();
                if (b < a->scrollBeats || b > a->scrollBeats + visible * 0.92) a->scrollBeats = juce::jmax (0.0, b - visible * 0.1);
            }
            if (playingNow || a->version != seenVersion || tick % 10 == 0) { seenVersion = a->version; repaint(); }
        }

        // the card's corner: its size (saved with the patch); measured in the
        // panel's coordinates, whose top-left stays put while the card grows
        struct Grip final : juce::Component
        {
            Grip() { setMouseCursor (juce::MouseCursor::BottomRightCornerResizeCursor); }
            void paint (juce::Graphics& g) override
            {
                g.setColour (juce::Colours::white.withAlpha (0.45f));
                for (int i = 0; i < 3; ++i) g.drawLine ((float) getWidth() - 3.0f - 4.0f * (float) i, (float) getHeight() - 2.0f, (float) getWidth() - 2.0f, (float) getHeight() - 3.0f - 4.0f * (float) i, 1.2f);
            }
            void mouseDown (const juce::MouseEvent& e) override
            {
                if (auto* p = getParentComponent()) grabOffset = getBounds().getBottomRight() - e.getEventRelativeTo (p).getPosition();
            }
            void mouseDrag (const juce::MouseEvent& e) override
            {
                auto* v = dynamic_cast<ArrangerView*> (getParentComponent());
                if (v == nullptr || v->arr() == nullptr) return;
                const auto br = e.getEventRelativeTo (v).getPosition() + grabOffset;
                const int w = juce::jlimit (FruitArrangerModule::kMinW, FruitArrangerModule::kMaxW, br.x + 20);   // (the card: the panel and 10 px a side)
                const int h = juce::jlimit (FruitArrangerModule::kMinH, FruitArrangerModule::kMaxH, br.y);
                if (w == v->arr()->preferredModuleWidth() && h == v->arr()->extraContentHeight()) return;
                v->arr()->setParameter ("viewW", (float) w);
                v->arr()->setParameter ("viewH", (float) h);
                if (v->paramsChangedByContent) v->paramsChangedByContent();
            }
            juce::Point<int> grabOffset;
        };

        juce::WeakReference<SynthModule> module;
        juce::TextButton lookButton { "Fruit" };
        juce::TextButton playButton { "Play" }, startButton { "|<" }, loopButton { "Loop" }, zoomOut { "-" }, zoomIn { "+" },
                         rescanButton { "Rescan" }, modulateButton { "Modulate Parameter" }, loadButton { "Load Sample" };
        juce::TextButton rowsDown { "Y-" }, rowsUp { "Y+" }, saveButton { "Save Region" };   // (7.5.3)
        juce::TextButton clipButton { "Clip ..." };                                        // (7.6.1)
        juce::ComboBox toolBox, snapBox, recordBox;
        Grip grip;
        double playFrom { 0.0 };
        Kind highlightKind { Kind::Pattern };
        int highlightItem { 0 }, selectedPill { -1 };
    };
}

std::unique_ptr<juce::Component> FruitArrangerModule::createExtraContentComponent()
{
    return std::make_unique<ArrangerView> (*this);
}

AQUANODE_REGISTER_MODULE (FruitArrangerModule, FruitArrangerModule::descriptor)

//==============================================================================
// for tests
static FruitArrangerModule* asArranger (SynthModule* m) { return dynamic_cast<FruitArrangerModule*> (m); }
bool fruitArrangerTestAutomate (SynthModule* m, int moduleId, const juce::String& paramId, std::vector<juce::Point<float>> pts)
{
    auto* a = asArranger (m);
    if (a == nullptr || a->owner == nullptr) return false;
    auto* inst = a->owner->getInstance (moduleId);
    if (inst == nullptr) return false;
    int idx = -1;
    for (int k = 0; k < (int) inst->descriptor().params.size(); ++k) if (inst->descriptor().params[(size_t) k].id == paramId) idx = k;
    if (! a->addAutomation (moduleId, idx, inst->descriptor().displayName + ": " + paramId, 0.0)) return false;
    a->autos.back().points = std::move (pts);
    a->publish();
    return true;
}
bool fruitArrangerTestSample (SynthModule* m, const juce::AudioBuffer<float>& audio, double atBeat, int track)
{
    auto* a = asArranger (m);
    if (a == nullptr || ! a->addSample ("test", std::make_shared<juce::AudioBuffer<float>> (audio))) return false;
    a->placePill (Kind::Sample, (int) a->samples.size(), track, atBeat);
    return true;
}
void fruitArrangerTestMute (SynthModule* m, int track, bool mute)
{
    if (auto* a = asArranger (m); a != nullptr && track >= 0 && track < (int) a->tracks.size()) { a->tracks[(size_t) track].mute = mute; a->publish(); }
}
// the pills of an item replaced by one (length 0: none)
void fruitArrangerTestPill (SynthModule* m, int kind, int item, double start, double length, int track)
{
    auto* a = asArranger (m);
    if (a == nullptr) return;
    a->pills.erase (std::remove_if (a->pills.begin(), a->pills.end(), [&] (const Pill& p) { return (int) p.kind == kind && p.item == item; }), a->pills.end());
    if (length > 0.0) a->placePill ((Kind) kind, item, track, start, length);
    else a->publish();
}
juce::String fruitArrangerTestProblems (SynthModule* m)
{
    juce::StringArray s;
    if (auto* a = asArranger (m))
    {
        for (const auto& p : a->patterns) if (! p.valid) s.add ("pattern " + juce::String (p.number) + ": " + p.problem);
        for (const auto& au : a->autos) if (! au.valid) s.add ("automation " + juce::String (au.number) + ": " + au.problem);
        s.addArray (a->skipped);
    }
    return s.isEmpty() ? juce::String ("all clean") : s.joinIntoString ("; ");
}
double fruitArrangerTestEnd (SynthModule* m) { auto* a = asArranger (m); return a != nullptr ? a->songEnd() : 0.0; }
void fruitArrangerTestSeek (SynthModule* m, double beat) { if (auto* a = asArranger (m)) a->seek (beat); }
void fruitArrangerTestAddPill (SynthModule* m, int kind, int item, double start, int track)
{
    if (auto* a = asArranger (m)) a->placePill ((Kind) kind, item, track, start);
}
// (6.9.14) the piano rolls that are its patterns (valid or crossed out)
int fruitArrangerTestPatternCount (SynthModule* m, bool validOnly)
{
    int n = 0;
    if (auto* a = asArranger (m)) for (const auto& p : a->patterns) if (! validOnly || p.valid) ++n;
    return n;
}
