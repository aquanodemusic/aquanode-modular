//==============================================================================
// Paulstretch Sampler (7.6.1) - a region of a sample, stretched to many times
// its length and played on the keys (PaulCore.h).
//
// The stretch is worked out in the background, many times faster than it
// plays; what is ready can be played while the rest is still coming. A knob
// that changes the stretch starts a new one, and the notes sounding go over to
// it in the same place once it has got there. Loop: the region is read round
// and round, so the stretched sound joins up with itself without a seam.
//
// C4 plays it as it is, the other keys faster or slower and higher or lower.
//==============================================================================
#include "../../Core/ModuleCore.h"
#include "../../Shared/LongAudio.h"
#include "../../Shared/LookPalette.h"
#include "../../Shared/PaulCore.h"
#include "../../../Platform/AndroidDocuments.h"
#include "SamplerModule.h"

using namespace aquanode;

namespace
{
    // what a stretch is made from
    struct PaulPlan
    {
        std::shared_ptr<const juce::AudioBuffer<float>> source;
        double rate { 44100.0 };
        float start { 0.0f }, end { 1.0f }, stretch { 8.0f }, hits { 0.0f };
        int log { 14 };
        bool loop { true };
        paul::Shape shape;

        bool same (const PaulPlan& o) const
        {
            const auto& a = shape; const auto& b = o.shape;
            return source == o.source && rate == o.rate && start == o.start && end == o.end && stretch == o.stretch && hits == o.hits && log == o.log && loop == o.loop
                && a.pitch == b.pitch && a.octaveDown == b.octaveDown && a.octaveUp == b.octaveUp && a.spread == b.spread && a.tonal == b.tonal
                && a.lowHz == b.lowHz && a.highHz == b.highHz && a.width == b.width && a.smooth == b.smooth;
        }
    };

    // a stretch, finished or on its way. It ends half a window after `length`: the tail, which in a loop lies over the beginning
    struct PaulTake
    {
        std::shared_ptr<juce::AudioBuffer<float>> audio;
        double rate { 44100.0 };
        int hop { 0 };
        std::atomic<juce::int64> ready { 0 }, length { 0 };
        std::atomic<bool> done { false };
        bool loop { true }, cut { false };      // cut: longer than the most it keeps
    };

   #if JUCE_WASM
    constexpr double kMostSeconds = 90.0;
   #elif JUCE_ANDROID
    constexpr double kMostSeconds = 300.0;
   #else
    constexpr double kMostSeconds = 720.0;
   #endif
}

class PaulstretchSamplerModule final : public SynthModule, private juce::Thread
{
public:
    enum P { pVolume, pLoad, pStart, pEnd, pPlay, pStretch, pWindow, pHits, pSmooth, pPitch, pDown, pUp, pSpread, pTonal, pLow, pHigh, pWidth,
             pAttack, pRelease, pVoices, pGlide, pSave, pFormat, pTrim };
    static constexpr int kSmallest = 10, kLargest = 17;

    static ModuleDescriptor descriptor()
    {
        ModuleDescriptor d;
        d.typeId = "osc.paulstretch";
        d.displayName = "Paulstretch Sampler";
        d.description = "Load a sample, drag the region, and play it stretched to many times its length: slow, blurred clouds of sound over the whole "
                        "keyboard, C4 as it is. New settings are worked out while you play. Trim Selection keeps only the region.";
        d.section = ModuleSection::Oscillator;
        d.sidebarOrder = 3;
        d.listedAfter = "osc.sampler";
        d.searchKeywords = "paulstretch paul stretch time extreme ambient drone pad slow sampler texture smear spectral";
        d.sockets = { modIn ("envIn", "Env In"), midiIn ("addMidiIn", "Add MIDI In"), audioOut ("audioOut", "Audio Out") };
        d.params = {
            makeRotary ("volume", "Volume", 0.0f, 1.0f, 0.8f, 1),
            makeButton ("loadSample", "Load Sample", 0, 2),
            makeRotary ("start", "Start", 0.0f, 1.0f, 0.0f, 1).noMod(),
            makeRotary ("end", "End", 0.0f, 1.0f, 1.0f, 1).noMod(),
            makeCombo  ("play", "Play", { "Loop", "Once" }, 0, 0, 2).noMod(),
            makeRotary ("stretch", "Stretch", 0.25f, 1000.0f, 8.0f, 1, "x", true).noMod(),
            makeCombo  ("window", "Window", { "20 ms", "40 ms", "85 ms", "170 ms", "340 ms", "680 ms", "1.4 s", "2.7 s" }, 4, 0, 2).noMod(),
            makeRotary ("hits", "Keep Hits", 0.0f, 100.0f, 0.0f, 1, "%").noMod(),
            makeRotary ("smooth", "Smooth", 0.0f, 100.0f, 0.0f, 1, "%").noMod(),

            makeRotary ("pitch", "Pitch", -24.0f, 24.0f, 0.0f, 2, "st").noMod(),
            makeRotary ("down", "Octave Down", 0.0f, 100.0f, 0.0f, 2, "%").noMod(),
            makeRotary ("up", "Octave Up", 0.0f, 100.0f, 0.0f, 2, "%").noMod(),
            makeRotary ("spread", "Spread", 0.0f, 100.0f, 0.0f, 2, "%").noMod(),
            makeRotary ("tonal", "Noise / Tone", -100.0f, 100.0f, 0.0f, 2, "%").noMod(),
            makeRotary ("low", "Low Cut", 20.0f, 4000.0f, 20.0f, 3, "Hz", true).noMod(),
            makeRotary ("high", "High Cut", 200.0f, 20000.0f, 20000.0f, 3, "Hz", true).noMod(),
            makeRotary ("width", "Width", 0.0f, 100.0f, 100.0f, 3, "%").noMod(),

            makeRotary ("attack", "Attack", 0.0f, 10000.0f, 60.0f, 3, "ms"),
            makeRotary ("release", "Release", 5.0f, 20000.0f, 900.0f, 3, "ms", true),
            makeRotary ("voices", "Voices", 1.0f, (float) kMaxVoices, 8.0f, 4, {}, false, 1.0f).noMod(),
            makeRotary ("glide", "Glide", 0.0f, 1000.0f, 0.0f, 4, "ms").visibleWhen ("voices", 1.0f),
            makeButton ("saveSound", "Save Sound", 4, 2),
            makeCombo  ("saveFormat", "Format", { "FLAC", "WAV" }, 0, 4, 2).noMod(),
            makeButton ("trimSample", "Trim Selection", 0, 2)      // (7.6.3)
        };
        return d;
    }

    PaulstretchSamplerModule() : juce::Thread ("Paulstretch") {}
    ~PaulstretchSamplerModule() override
    {
        signalThreadShouldExit();
        notify();
        stopThread (6000);
    }

    //=== the sample ===========================================================
    bool usesLoadedSample() const override { return true; }
    double maxSampleSeconds() const override
    {
       #if JUCE_WASM
        return 1200.0;
       #else
        return 0.0;              // (7.6.3: of any length, as in Fruit DAW)
       #endif
    }
    // (7.6.3) the region is all that is kept of the sample
    void trimSelection()
    {
        const auto s = getLoadedSample();
        if (s == nullptr || s->getNumSamples() < 2) return;
        const double last = s->getNumSamples() - 1.0;
        const double a = juce::jmin (getParameterBase (pStart), getParameterBase (pEnd)), b = juce::jmax (getParameterBase (pStart), getParameterBase (pEnd));
        trimLoadedSample ((juce::int64) (a * last), (juce::int64) std::ceil (b * last) + 1, [this] { setParameter ("start", 0.0f); setParameter ("end", 1.0f); });
    }
    void uiButtonClicked (const juce::String& id) override
    {
        if (id == "loadSample") openSampleChooser();
        else if (id == "saveSound") saveSound();
        else if (id == "trimSample") trimSelection();
    }
    juce::StringArray soundPlaces() const override { return { juce::String() }; }
    juce::String takeSound (int, std::shared_ptr<juce::AudioBuffer<float>> audio, double rate, const juce::String&) override
    {
        if (audio == nullptr || audio->getNumSamples() < 2) return "there is no sound in it";
        setLoadedSample (std::move (audio), rate);
        noteSampleSource ({}, nullptr);
        setParameter ("start", 0.0f);
        setParameter ("end", 1.0f);
        return {};
    }

    std::unique_ptr<juce::Component> createExtraContentComponent() override;
    int extraContentHeight() const override { return 124; }
    int preferredModuleWidth() const override { return 520; }

    // for the picture (message thread)
    std::shared_ptr<PaulTake> newest() const { const juce::SpinLock::ScopedLockType sl (takeLock); return offered; }
    std::array<std::atomic<float>, (size_t) kMaxVoices> shownPlace {};     // 0..1 of the stretch; under 0: not sounding

    //=== the audio thread =====================================================
    VoiceMode voiceMode() const override { return VoiceMode::PerVoice; }
    double voiceTailSeconds() const override { return isInputConnected (0) ? 0.02 : 0.001 * getParameterBase (pRelease) * 1.1 + 0.02; }

    void prepare (double sr) override
    {
        SynthModule::prepare (sr);
        reset();
        if (! isThreadRunning()) startThread (juce::Thread::Priority::low);
    }
    void reset() override { for (int v = 0; v < kMaxVoices; ++v) voiceReset (v); }
    void voiceReset (int v) override
    {
        auto& s = voices[(size_t) v];
        s.now.reset(); s.then.reset();
        s.level = 0.0f; s.gate = false; s.over = 0.0f; s.at = s.thenAt = 0.0; s.ended = true;
        velocity[(size_t) v] = 1.0f;
        pool.resetVoice (v); glide.resetVoice (v);
        shownPlace[(size_t) v].store (-1.0f, std::memory_order_relaxed);
    }
    void blockStart() override
    {
        const juce::SpinLock::ScopedTryLockType sl (takeLock);
        if (sl.isLocked() && playing != offered) playing = offered;        // (the background holds on to the old one until nobody plays it)
    }
    void voiceNoteOn (int v, int note, bool) override
    {
        pool.noteOn (v, voiceLimit());
        glide.noteOn (v, (float) note, isMonoVoice());
        auto& s = voices[(size_t) v];
        s.now = playing; s.then.reset();
        s.at = 0.0; s.over = 0.0f; s.gate = true; s.ended = false; s.level = 0.0f;
    }
    void voiceVelocity (int v, float x) override { velocity[(size_t) v] = x; }
    void voiceNoteOff (int v) override { pool.noteOff (v, voiceLimit()); voices[(size_t) v].gate = false; }

    void processVoiceSample (int v, const StereoFrame* in, StereoFrame* out) override
    {
        out[0] = { 0.0f, 0.0f };
        const float choke = pool.nextGain (v, sampleRate);
        auto& s = voices[(size_t) v];
        if (pool.isSilent (v)) { shownPlace[(size_t) v].store (-1.0f, std::memory_order_relaxed); return; }
        const double speed = midiNoteToHz ((double) (glide.next (v, glideMillis(), isMonoVoice(), ! pool.isMuted (v), sampleRate) + pitchBendSemitones())) / 261.6255653005986;

        // a newer stretch: over to it, in the same place, as soon as it has got there
        if (s.now == nullptr) { if (playing == nullptr) return; s.now = playing; s.at = 0.0; s.ended = false; }
        else if (s.now != playing && playing != nullptr && s.then == nullptr)
        {
            const double was = (double) s.now->length.load (std::memory_order_relaxed), will = (double) playing->length.load (std::memory_order_relaxed);
            const double there = was > 0.0 ? s.at / was * will : 0.0;
            if (playing->done.load (std::memory_order_acquire) || (double) playing->ready.load (std::memory_order_acquire) > there + 0.25 * playing->rate)
            {
                s.then = playing; s.thenAt = there; s.over = 0.0f; s.ended = false;
            }
        }

        float l = 0.0f, r = 0.0f;
        bool going = play (*s.now, s.at, speed, l, r);
        if (s.then != nullptr)
        {
            float l2 = 0.0f, r2 = 0.0f;
            going = play (*s.then, s.thenAt, speed, l2, r2);
            s.over = juce::jmin (1.0f, s.over + (float) (1.0 / (0.08 * sampleRate)));
            const float a = std::cos (s.over * juce::MathConstants<float>::halfPi), b = std::sin (s.over * juce::MathConstants<float>::halfPi);
            l = l * a + l2 * b; r = r * a + r2 * b;
            if (s.over >= 1.0f) { s.now = s.then; s.at = s.thenAt; s.then.reset(); }
        }
        s.ended = ! going;

        float gain;
        if (isInputConnected (0)) gain = in[0][0];
        else
        {
            const float up = 1.0f / juce::jmax (1.0f, 0.001f * param (pAttack) * (float) sampleRate);
            if (s.gate) s.level = juce::jmin (1.0f, s.level + up);
            else s.level *= std::exp (-6.9f / (0.001f * juce::jmax (5.0f, param (pRelease)) * (float) sampleRate));
            gain = s.level * s.level * (3.0f - 2.0f * s.level);
        }
        gain *= choke * velocity[(size_t) v] * param (pVolume);
        out[0] = { l * gain, r * gain };
        const double length = juce::jmax (1.0, (double) s.now->length.load (std::memory_order_relaxed));
        shownPlace[(size_t) v].store (s.ended || gain < 1.0e-5f ? -1.0f : (float) std::fmod (s.at / length, 1.0), std::memory_order_relaxed);
    }

private:
    struct Voice
    {
        std::shared_ptr<PaulTake> now, then;
        double at { 0.0 }, thenAt { 0.0 };
        float level { 0.0f }, over { 0.0f };
        bool gate { false }, ended { true };
    };

    // one sample of a stretch, and on. false: it is over (or not there yet: it waits)
    bool play (const PaulTake& t, double& at, double speed, float& l, float& r) const
    {
        const auto length = t.length.load (std::memory_order_acquire), ready = t.ready.load (std::memory_order_acquire);
        const int hop = t.hop;
        if (t.audio == nullptr || length <= 0) return false;
        if (t.loop && at >= (double) (length + hop)) at -= (double) length;
        if (! t.loop && at >= (double) (length + hop - 2)) return false;
        if (! t.done.load (std::memory_order_acquire) && at + 4.0 >= (double) ready) return true;
        l = r = 0.0f;
        read (t, at, l, r);
        if (t.loop && at >= (double) length) read (t, at - (double) length, l, r);       // (the beginning under the tail)
        at += speed * t.rate / sampleRate;
        return true;
    }

    static void read (const PaulTake& t, double at, float& l, float& r)
    {
        const auto i = (juce::int64) at;
        const int n = t.audio->getNumSamples();
        const float f = (float) (at - (double) i);
        const auto cubic = [i, n, f] (const float* d)
        {
            const auto x = [d, n] (juce::int64 k) { return k >= 0 && k < n ? d[k] : 0.0f; };
            const float a = x (i - 1), b = x (i), c = x (i + 1), e = x (i + 2);
            return b + 0.5f * f * (c - a + f * (2.0f * a - 5.0f * b + 4.0f * c - e + f * (3.0f * (b - c) + e - a)));
        };
        l += cubic (t.audio->getReadPointer (0));
        r += cubic (t.audio->getReadPointer (1));
    }

    //=== the background =======================================================
    PaulPlan planNow() const
    {
        PaulPlan p;
        p.source = getLoadedSample (&p.rate);
        const auto k = [this] (int i) { return getParameterBase (i); };
        p.start = juce::jmin (k (pStart), k (pEnd)); p.end = juce::jmax (k (pStart), k (pEnd));
        p.stretch = juce::jlimit (0.25f, 1000.0f, k (pStretch));
        p.hits = k (pHits) * 0.01f;
        p.log = kSmallest + juce::jlimit (0, kLargest - kSmallest, (int) std::lround (k (pWindow)));
        p.loop = k (pPlay) < 0.5f;
        auto& s = p.shape;
        s.pitch = k (pPitch); s.octaveDown = k (pDown) * 0.01f; s.octaveUp = k (pUp) * 0.01f;
        s.spread = k (pSpread) * 0.01f; s.tonal = k (pTonal) * 0.01f;
        s.lowHz = k (pLow); s.highHz = k (pHigh); s.width = k (pWidth) * 0.01f;
        const float seconds = 4.0f * std::pow (k (pSmooth) * 0.01f, 2.0f);
        s.smooth = seconds > 0.001f ? std::exp (-(float) ((1 << (p.log - 1)) / juce::jmax (1.0, p.rate)) / seconds) : 0.0f;
        return p;
    }

    // Everything it goes on with is kept in members, and it pauses often: in the web version a thread's
    // turn ends in wait(), and the next one begins at the top
    void run() override
    {
        while (! threadShouldExit())
        {
            // let go of the takes nobody plays any more
            kept.erase (std::remove_if (kept.begin(), kept.end(), [] (const auto& t) { return t.use_count() == 1; }), kept.end());

            const auto p = planNow();
            if (p.source == nullptr || p.source->getNumSamples() < 16) { wait (120); continue; }
            if (! p.same (seen))            // moving: once the hand rests
            {
                seen = p;
                restless = 3;
                wait (50);
                continue;
            }
            if (restless > 0) { --restless; if (making == nullptr || ! p.same (plan)) { wait (50); continue; } }
            if (! p.same (plan)) begin (p);
            if (making != nullptr && ! making->done.load())
            {
               #if JUCE_WASM
                for (int i = 0; i < juce::jmax (1, (1 << 15) >> plan.log) && ! making->done.load(); ++i) step();
                wait (1);
               #else
                for (int i = 0; i < juce::jmax (1, (1 << 18) >> plan.log) && ! making->done.load(); ++i) step();
               #endif
                continue;
            }
            wait (60);
        }
    }

    void begin (const PaulPlan& p)
    {
        plan = p;
        if (engineRate != p.rate) { engineRate = p.rate; engine.prepare (p.rate, kLargest); }
        engine.setSize (p.log);
        const double total = p.source->getNumSamples();
        from = (juce::int64) (p.start * (total - 1.0));
        region = juce::jmax ((juce::int64) 16, (juce::int64) std::ceil (p.end * (total - 1.0)) + 1 - from);
        region = juce::jmin (region, (juce::int64) total - from);
        const int hop = engine.hop();
        const double wanted = (double) region * p.stretch, most = kMostSeconds * p.rate;
        auto t = std::make_shared<PaulTake>();
        t->rate = p.rate; t->hop = hop; t->loop = p.loop;
        t->cut = wanted > most;
        const auto frames = juce::jmax ((juce::int64) 1, (juce::int64) std::llround (juce::jmin (wanted, most) / hop));
        // (whole windows: the length moves by less than half a one; round the loop the region is gone through exactly once)
        advance = t->cut ? hop / (double) p.stretch : (double) region / (double) frames;
        planned = frames;
        t->length.store (frames * hop);
        t->audio = longaudio::make (2, (frames + 1) * hop);
        if (t->audio == nullptr) { making.reset(); return; }
        place = 0.0; debt = 0.0; index = 0;
        left.assign ((size_t) hop, 0.0f); right.assign ((size_t) hop, 0.0f);
        making = t;
        kept.push_back (t);             // (the one before it is there too: the last to let go of a take is never the audio thread)
        const juce::SpinLock::ScopedLockType sl (takeLock);
        offered = t;
    }

    // a window more
    void step()
    {
        const int hop = engine.hop(), n = engine.size();
        const auto& src = *plan.source;
        const float* a = src.getReadPointer (0);
        const float* b = src.getReadPointer (src.getNumChannels() > 1 ? 1 : 0);
        const bool tail = index >= planned;
        const auto begin0 = (juce::int64) std::floor (place) - n / 2;
        const bool loop = plan.loop && ! making->cut;
        const auto read = [&] (int i, float& l, float& r)
        {
            auto q = begin0 + i;
            if (loop) { q %= region; if (q < 0) q += region; }
            else if (q < 0 || q >= region) { l = r = 0.0f; return; }
            q += from;
            l = a[q]; r = b[q];
        };
        if (! tail)
        {
            engine.begin (plan.shape);
            engine.work (1 << 30, read, left.data(), right.data());
        }
        else
        {
            // the last window's second half: a frame of nothing brings it out
            auto quiet = plan.shape;
            quiet.smooth = 0.0f;
            engine.begin (quiet);
            engine.work (1 << 30, [] (int, float& l, float& r) { l = r = 0.0f; }, left.data(), right.data());
        }
        making->audio->copyFrom (0, (int) (index * hop), left.data(), hop);
        making->audio->copyFrom (1, (int) (index * hop), right.data(), hop);
        if (tail) { making->ready.store ((index + 1) * hop, std::memory_order_release); making->done.store (true, std::memory_order_release); return; }

        // on: a hit is passed at its own speed, and what that takes is saved up again after it
        double go = advance;
        if (plan.hits > 0.001f && plan.stretch > 1.0f)
        {
            const float strength = juce::jlimit (0.0f, 1.0f, (engine.onset() - (0.55f - 0.45f * plan.hits)) * 4.0f);
            if (strength > 0.0f && debt < 2.0 * hop) { const double more = strength * juce::jmax (0.0, 0.5 * hop - advance); go += more; debt += more; }
            else if (debt > 0.0) { const double pay = juce::jmin (debt, 0.6 * advance); go -= pay; debt -= pay; }
        }
        place += go;
        ++index;
        making->ready.store (index * hop, std::memory_order_release);
    }

    void saveSound()
    {
        const auto tell = [] (const juce::String& text) { juce::NativeMessageBox::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Paulstretch Sampler", text); };
        const auto t = newest();
        if (t == nullptr) { tell ("Load a sample first."); return; }
        if (! t->done.load()) { tell ("The stretch is still being worked out: try again when the bar under the waveform is full."); return; }
        const bool flac = getParameterBase (pFormat) < 0.5f;
        const auto ext = flac ? juce::String (".flac") : juce::String (".wav");
        const auto suggested = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getNonexistentChildFile ("Paulstretch", ext, false);
        saveChooser = std::make_unique<juce::FileChooser> (flac ? "Save the stretched sound as a FLAC file" : "Save the stretched sound as a WAV file", suggested, "*" + ext);
        saveChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                                  [t, flac, tell] (const juce::FileChooser& fc)
        {
            const auto url = fc.getURLResult();
            if (url.isEmpty()) return;
            juce::Thread::launch ([t, flac, url, tell]
            {
                // a loop: its tail laid over the beginning, so the file goes round without a seam
                const int length = (int) t->length.load(), hop = t->hop;
                juce::AudioBuffer<float> audio (2, t->loop ? length : length + hop);
                for (int c = 0; c < 2; ++c)
                {
                    audio.copyFrom (c, 0, *t->audio, c, 0, audio.getNumSamples());
                    if (t->loop) audio.addFrom (c, 0, *t->audio, c, length, juce::jmin (hop, length));
                }
                auto data = std::make_shared<juce::MemoryBlock> (SamplerModule::encode (audio, t->rate, flac));
                juce::MessageManager::callAsync ([data, url, tell]
                {
                    if (data->getSize() == 0) { tell ("The file could not be made."); return; }
                    const auto problem = aqp::files::writeDocument (url, data->getData(), data->getSize());
                    if (problem.isNotEmpty()) tell ("The file could not be saved: " + problem + ".");
                });
            });
        });
    }

    std::array<Voice, (size_t) kMaxVoices> voices {};
    std::array<float, (size_t) kMaxVoices> velocity {};
    ModuleVoicePool pool;
    ModuleGlide glide;
    std::shared_ptr<PaulTake> playing;          // audio thread

    mutable juce::SpinLock takeLock;
    std::shared_ptr<PaulTake> offered;

    // the background's
    PaulPlan seen, plan;
    std::shared_ptr<PaulTake> making;
    std::vector<std::shared_ptr<PaulTake>> kept;
    paul::Frame engine;
    double engineRate { 0.0 }, place { 0.0 }, advance { 0.0 }, debt { 0.0 };
    juce::int64 from { 0 }, region { 0 }, planned { 0 }, index { 0 };
    int restless { 0 };
    std::vector<float> left, right;

    std::unique_ptr<juce::FileChooser> saveChooser;
};

namespace
{
    // the sample with its region (drag an edge, or the region itself), the notes going through it, and how far the stretch has got
    class PaulSamplePicture final : public juce::Component, public ExtraContentParamListener, private juce::Timer
    {
    public:
        explicit PaulSamplePicture (PaulstretchSamplerModule& m) : module (&m) { startTimerHz (30); }

        void paint (juce::Graphics& g) override
        {
            auto* m = mod();
            const auto look = LookPalette::current (juce::Colour (0xffc7a2ff), ThemeColours::Oscillator);
            const auto full = getLocalBounds().toFloat().reduced (2.0f);
            look.fillBackground (g, full);
            if (m == nullptr) return;
            const auto r = wave();
            if (sample == nullptr || sample->getNumSamples() < 2)
            {
                g.setColour (look.text.withAlpha (0.6f));
                g.setFont (juce::Font (juce::FontOptions (12.5f)));
                g.drawText ("Load a sample, or drop one here", full, juce::Justification::centred);
                return;
            }
            const float a = r.getX() + r.getWidth() * lo(), b = r.getX() + r.getWidth() * hi();
            g.setColour (look.accent.withAlpha (0.16f));
            g.fillRect (juce::Rectangle<float>::leftTopRightBottom (a, r.getY(), b, r.getBottom()));
            for (int i = 0; i < (int) peaks.size(); ++i)
            {
                const float x = r.getX() + 2.0f * (float) i, h = juce::jmax (1.0f, peaks[(size_t) i] * r.getHeight());
                g.setColour (x >= a && x <= b ? look.accent : look.text.withAlpha (0.28f));
                g.fillRect (x, r.getCentreY() - 0.5f * h, 1.4f, h);
            }
            g.setColour (look.accent.brighter (0.4f));
            for (float x : { a, b }) { g.fillRect (x - 0.75f, r.getY(), 1.5f, r.getHeight()); g.fillRoundedRectangle (juce::Rectangle<float> (8.0f, 12.0f).withCentre ({ x, r.getCentreY() }), 2.5f); }
            g.setColour (juce::Colours::white.withAlpha (0.85f));
            for (const auto& p : m->shownPlace)
                if (const float v = p.load (std::memory_order_relaxed); v >= 0.0f) g.fillRect (a + (b - a) * v - 0.5f, r.getY(), 1.2f, r.getHeight());

            // how far it is, and what it becomes
            const auto t = m->newest();
            auto foot = full.withTop (r.getBottom() + 3.0f).reduced (8.0f, 0.0f);
            if (t != nullptr)
            {
                const double length = (double) t->length.load() / t->rate;
                const float done = t->done.load() ? 1.0f : (float) juce::jlimit (0.0, 1.0, (double) t->ready.load() / juce::jmax (1.0, (double) t->length.load()));
                auto bar = foot.removeFromTop (3.0f);
                g.setColour (look.grid.withAlpha (0.12f)); g.fillRoundedRectangle (bar, 1.5f);
                g.setColour (look.accent); g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * done), 1.5f);
                g.setColour (look.text.withAlpha (0.75f));
                g.setFont (juce::Font (juce::FontOptions (11.0f)));
                const double region = (hi() - lo()) * (double) sample->getNumSamples() / rate;
                g.drawText (time (region) + "  >  " + time (length) + (t->cut ? "  (its first " + time (length) + ": the longest kept)" : juce::String())
                                + (done < 1.0f ? "   " + juce::String (juce::roundToInt (done * 100.0f)) + " %" : juce::String()),
                            foot, juce::Justification::centredLeft);
            }
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            auto* m = mod();
            if (m == nullptr || sample == nullptr) return;
            const float x = place (e.position.x), a = lo(), b = hi(), reach = 12.0f / juce::jmax (1.0f, wave().getWidth());
            low = a; high = b; pressed = x;
            const float da = std::abs (x - a), db = std::abs (x - b);
            drag = da <= db && da < reach ? 1 : db < reach ? 2 : x > a && x < b && b - a < 0.995f ? 3 : 4;
            mouseDrag (e);
        }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            auto* m = mod();
            if (m == nullptr || drag == 0) return;
            const float x = juce::jlimit (0.0f, 1.0f, place (e.position.x)), least = 0.002f;
            float a = low, b = high;
            if (drag == 1) a = juce::jmin (x, high - least);
            else if (drag == 2) b = juce::jmax (x, low + least);
            else if (drag == 3) { const float d = juce::jlimit (-low, 1.0f - high, x - pressed); a = low + d; b = high + d; }
            else if (e.mouseWasDraggedSinceMouseDown()) { a = juce::jmin (pressed, x); b = juce::jmax (pressed, x, a + least); }      // (a new region)
            else return;
            m->setParameter ("start", juce::jlimit (0.0f, 1.0f, a));
            m->setParameter ("end", juce::jlimit (0.0f, 1.0f, b));
            if (paramValuesChangedByContent) paramValuesChangedByContent();
            repaint();
        }
        void mouseUp (const juce::MouseEvent&) override { drag = 0; }
        void mouseDoubleClick (const juce::MouseEvent&) override
        {
            if (auto* m = mod()) { m->setParameter ("start", 0.0f); m->setParameter ("end", 1.0f); if (paramValuesChangedByContent) paramValuesChangedByContent(); repaint(); }
        }
        void resized() override { counter = -1; }

    private:
        PaulstretchSamplerModule* mod() const { return dynamic_cast<PaulstretchSamplerModule*> (module.get()); }
        juce::Rectangle<float> wave() const { return getLocalBounds().toFloat().reduced (10.0f, 6.0f).withTrimmedBottom (18.0f); }
        float place (float x) const { const auto r = wave(); return (x - r.getX()) / juce::jmax (1.0f, r.getWidth()); }
        float lo() const { auto* m = mod(); return m != nullptr ? juce::jmin (m->getParameter ("start"), m->getParameter ("end")) : 0.0f; }
        float hi() const { auto* m = mod(); return m != nullptr ? juce::jmax (m->getParameter ("start"), m->getParameter ("end")) : 1.0f; }
        static juce::String time (double s)
        {
            if (s < 60.0) return juce::String (s, s < 10.0 ? 2 : 1) + " s";
            const int whole = (int) std::floor (s + 0.5);
            if (whole >= 3600) return longaudio::lengthText (s);
            return juce::String (whole / 60) + ":" + juce::String (whole % 60).paddedLeft ('0', 2);
        }

        void timerCallback() override
        {
            auto* m = mod();
            if (m == nullptr) return;
            bool draw = false;
            if (const int c = m->getSampleChangeCounter(); c != counter)
            {
                counter = c;
                sample = m->getLoadedSample (&rate);
                peaks.clear();
                if (sample != nullptr && sample->getNumSamples() > 1)
                {
                    const int columns = juce::jmax (1, (int) wave().getWidth() / 2), n = sample->getNumSamples();
                    peaks.resize ((size_t) columns);
                    const float* d = sample->getReadPointer (0);
                    for (int i = 0; i < columns; ++i)
                    {
                        // (a long file: looked at in steps - a picture, not a measurement)
                        const auto a = (juce::int64) n * i / columns, b = juce::jmax (a + 1, (juce::int64) n * (i + 1) / columns), by = juce::jmax ((juce::int64) 1, (b - a) / 400);
                        float p = 0.0f;
                        for (auto k = a; k < b; k += by) p = juce::jmax (p, std::abs (d[k]));
                        peaks[(size_t) i] = std::sqrt (juce::jmin (1.0f, p));
                    }
                }
                draw = true;
            }
            const auto t = m->newest();
            const auto ready = t != nullptr ? t->ready.load() : (juce::int64) -1;
            float sum = lo() * 3.0f + hi() * 7.0f;
            for (const auto& p : m->shownPlace) sum += p.load (std::memory_order_relaxed);
            if (ready != seenReady || t.get() != seenTake || sum != seenSum) { seenReady = ready; seenTake = t.get(); seenSum = sum; draw = true; }
            if (draw) repaint();
        }

        juce::WeakReference<SynthModule> module;
        std::shared_ptr<const juce::AudioBuffer<float>> sample;
        std::vector<float> peaks;
        double rate { 44100.0 };
        int counter { -1 }, drag { 0 };
        float low { 0.0f }, high { 1.0f }, pressed { 0.0f }, seenSum { 0.0f };
        juce::int64 seenReady { -2 };
        const void* seenTake { nullptr };
    };
}

std::unique_ptr<juce::Component> PaulstretchSamplerModule::createExtraContentComponent() { return std::make_unique<PaulSamplePicture> (*this); }

AQUANODE_REGISTER_MODULE (PaulstretchSamplerModule, PaulstretchSamplerModule::descriptor)
