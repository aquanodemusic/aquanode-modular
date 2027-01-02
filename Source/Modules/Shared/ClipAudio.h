#pragma once
//==============================================================================
// ClipAudio (7.6.1) - what the Fruit DAW's playlist and the Fruit Arranger share
//
//   Tool, toolNames    the editing modes of their tool chooser
//   snapChoices        the grid chooser (Auto follows the zoom)
//   ClipSound          what is done to one clip's sound: stretched (pitch kept,
//                      or as tape), transposed, reversed, its level, muted
//   sampleAt           one stereo frame of a clip, treated or not
//   ClipRenderer       makes a clip's treated sound off the message thread. Until
//                      it is there the clip plays as tape at its new length
//   detectBpm          the tempo of a loop (from Fruit DAW)
//   KnobTake           a knob being recorded, thinned into an automation curve
//==============================================================================
#include <JuceHeader.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <functional>
#include <memory>
#include <vector>
#include "LongAudio.h"
#include "../../Plugins/AudioStretcher/Code/Rubberband/rubberband/RubberBandStretcher.h"

namespace aquanode::clipaudio
{
    //=== the choosers ===========================================================
    enum Tool { toolDraw = 0, toolSelect, toolSlice, toolCopy, toolStretch, toolFade, toolLevel, toolMute, toolErase, toolCurve, numTools };
    inline const juce::StringArray& toolNames()
    {
        static const juce::StringArray n { "Draw / Move", "Select", "Slice", "Copy", "Stretch", "Fade", "Level", "Mute", "Erase", "Draw Curve" };
        return n;
    }
    inline juce::String toolHelp (int tool)
    {
        switch (tool)
        {
            case toolDraw:    return "Tap an empty spot to place a clip, drag one to move it, drag its ends to shorten or widen it";
            case toolSelect:  return "Drag a box over clips to select them, then drag one of them to move them all (Clip has more for the selection)";
            case toolSlice:   return "Tap a clip to cut it in two there, or drag across tracks to cut all of them at once";
            case toolCopy:    return "Drag a clip to take a copy of it along";
            case toolStretch: return "Drag a sample's end: its sound is stretched to the new length (Clip > Tape lets its pitch follow)";
            case toolFade:    return "Drag from a sample's left half for its fade-in, from its right half for its fade-out";
            case toolLevel:   return "Drag up or down on a sample for its level";
            case toolMute:    return "Tap or drag over clips to mute them, again to hear them";
            case toolErase:   return "Tap or drag over clips to delete them";
            case toolCurve:   return "Draw an automation's curve right on its clip";
            default:          return {};
        }
    }
    // the grid: its beats a step; 0: Auto (with the zoom), below 0: off
    struct SnapChoice { const char* name; double beats; };
    inline const std::vector<SnapChoice>& snapChoices()
    {
        static const std::vector<SnapChoice> s { { "Snap: Auto", 0.0 }, { "4 Bars", 16.0 }, { "Bar", 4.0 }, { "1/2", 2.0 }, { "Beat", 1.0 }, { "1/8", 0.5 },
                                                 { "1/16", 0.25 }, { "1/32", 0.125 }, { "1/4 T", 2.0 / 3.0 }, { "1/8 T", 1.0 / 3.0 }, { "1/16 T", 1.0 / 6.0 }, { "Off", -1.0 } };
        return s;
    }
    constexpr double kSnapOff = 1.0 / 960.0;   // (the grid with Snap Off)
    enum RecordMode { recordOff = 0, recordTouch, recordLatch };

    //=== one clip's sound =======================================================
    struct ClipSound
    {
        double stretch { 1.0 };          // its length against the sample's (2: twice as long)
        float semitones { 0.0f };
        float gain { 1.0f };
        bool reverse { false }, tape { false }, mute { false };

        // the treated sound, from ownFrom to ownTo (seconds of the whole treated sample)
        std::shared_ptr<const juce::AudioBuffer<float>> own;
        double ownFrom { 0.0 }, ownTo { 0.0 };

        bool treated() const { return std::abs (stretch - 1.0) > 1.0e-6 || std::abs (semitones) > 0.001f || reverse; }
        bool sameTreatment (const ClipSound& o) const
        {
            return std::abs (stretch - o.stretch) < 1.0e-9 && semitones == o.semitones && reverse == o.reverse && tape == o.tape;
        }
        bool plain() const { return ! treated() && gain == 1.0f && ! mute; }
        void dropOwn() { own = nullptr; ownFrom = ownTo = 0.0; }

        void write (juce::XmlElement& e) const
        {
            if (std::abs (stretch - 1.0) > 1.0e-9) e.setAttribute ("stretch", stretch);
            if (semitones != 0.0f) e.setAttribute ("st", (double) semitones);
            if (gain != 1.0f)      e.setAttribute ("gain", (double) gain);
            if (reverse)           e.setAttribute ("rev", 1);
            if (tape)              e.setAttribute ("tape", 1);
            if (mute)              e.setAttribute ("off", 1);
        }
        void read (const juce::XmlElement& e)
        {
            stretch = juce::jlimit (0.05, 20.0, e.getDoubleAttribute ("stretch", 1.0));
            semitones = (float) juce::jlimit (-36.0, 36.0, e.getDoubleAttribute ("st", 0.0));
            gain = (float) juce::jlimit (0.0, 4.0, e.getDoubleAttribute ("gain", 1.0));
            reverse = e.getIntAttribute ("rev") != 0;
            tape = e.getIntAttribute ("tape") != 0;
            mute = e.getIntAttribute ("off") != 0;
            dropOwn();
        }
    };

    // a value between four samples (Hermite)
    inline float hermite (float a, float b, float c, float d, float t) noexcept
    {
        const float c1 = 0.5f * (c - a), c2 = a - 2.5f * b + 2.0f * c - 0.5f * d, c3 = 0.5f * (d - a) + 1.5f * (b - c);
        return ((c3 * t + c2) * t + c1) * t + b;
    }
    inline float readAt (const float* d, int from, int length, double pos) noexcept
    {
        const int i = (int) pos;
        if (pos < 0.0 || i >= length - 1) return 0.0f;
        const float t = (float) (pos - i);
        const float b = d[from + i];
        if (t < 1.0e-6f) return b;
        const float c = d[from + i + 1];
        return hermite (i > 0 ? d[from + i - 1] : b, b, c, i + 2 < length ? d[from + i + 2] : c, t);
    }

    // one frame at t seconds of the (treated) sample: src[from, from + length) at that rate. Audio thread
    inline void sampleAt (const ClipSound& s, const juce::AudioBuffer<float>& src, double rate, int from, int length, double t,
                          float& left, float& right) noexcept
    {
        left = right = 0.0f;
        const juce::AudioBuffer<float>* b = &src;
        double pos;
        if (! s.treated())
            pos = t * rate;
        else if (s.own != nullptr && t >= s.ownFrom && t < s.ownTo)
        {
            b = s.own.get();
            pos = (t - s.ownFrom) * rate;
            from = 0;
            length = b->getNumSamples();
        }
        else   // (not made yet: as tape)
        {
            pos = t / s.stretch * rate;
            if (s.reverse) pos = (double) length - 1.0 - pos;
        }
        if (pos < 0.0 || pos >= (double) length - 1.0) return;
        left = readAt (b->getReadPointer (0), from, length, pos);
        right = b->getNumChannels() > 1 ? readAt (b->getReadPointer (1), from, length, pos) : left;
    }

    // (7.6.3) Trim Left / Trim Right: which frames of a sample (that many, at that rate) stay when what lies before t0 (left) or
    // after t1 of the treated sample goes - reversed, its end is the clip's left. false: there is nothing to drop
    inline bool trimmedPart (const ClipSound& s, double rate, juce::int64 length, double t0, double t1, bool left, juce::int64& from, juce::int64& to)
    {
        from = 0;
        to = length;
        // (a little more than it plays: what a stretch runs in on, what lies between two samples)
        const double frames = rate / s.stretch, room = s.treated() ? 0.3 * rate : 4.0;
        if (left != s.reverse) from = (juce::int64) std::floor ((s.reverse ? (double) length - t1 * frames : t0 * frames) - room);
        else                   to = (juce::int64) std::ceil ((s.reverse ? (double) length - t0 * frames : t1 * frames) + room);
        from = juce::jlimit ((juce::int64) 0, juce::jmax ((juce::int64) 0, length - 2), from);
        to = juce::jlimit (juce::jmin (from + 2, length), length, to);
        return from > 0 || to < length;
    }

    //=== waveforms ==============================================================
    // a sound's lowest and highest in steps of 256 samples, and of 64 of those (for hours in view)
    struct Peaks
    {
        static constexpr int kStep = 256, kMany = 64;
        std::vector<std::pair<float, float>> fine, coarse;
        static std::shared_ptr<const Peaks> of (const juce::AudioBuffer<float>& a, int from, int length)
        {
            auto p = std::make_shared<Peaks>();
            const int n = juce::jmax (0, juce::jmin (length, a.getNumSamples() - from));
            p->fine.assign ((size_t) (n / kStep + 1), { 0.0f, 0.0f });
            for (int ch = 0; ch < juce::jmin (2, a.getNumChannels()); ++ch)
            {
                const float* d = a.getReadPointer (ch) + from;
                for (int i = 0; i < n; i += kStep)
                {
                    const auto r = juce::FloatVectorOperations::findMinAndMax (d + i, juce::jmin (kStep, n - i));
                    auto& q = p->fine[(size_t) (i / kStep)];
                    q.first = juce::jmin (q.first, r.getStart());
                    q.second = juce::jmax (q.second, r.getEnd());
                }
            }
            p->coarse.assign (p->fine.size() / kMany + 1, { 0.0f, 0.0f });
            for (size_t i = 0; i < p->fine.size(); ++i)
            {
                auto& q = p->coarse[i / kMany];
                q.first = juce::jmin (q.first, p->fine[i].first);
                q.second = juce::jmax (q.second, p->fine[i].second);
            }
            return p;
        }
        std::pair<float, float> range (juce::int64 frame0, juce::int64 frame1) const
        {
            float lo = 0.0f, hi = 0.0f;
            auto f0 = (size_t) std::max<juce::int64> (0, frame0 / kStep);
            const auto f1 = std::min (fine.size(), (size_t) std::max<juce::int64> (0, frame1 / kStep) + 1);
            auto take = [&] (const std::pair<float, float>& q) { lo = juce::jmin (lo, q.first); hi = juce::jmax (hi, q.second); };
            while (f0 < f1)
            {
                if (f0 % kMany == 0 && f0 + kMany <= f1) { take (coarse[f0 / kMany]); f0 += kMany; }
                else take (fine[f0++]);
            }
            return { lo, hi };
        }
    };

    // a clip's waveform between two places of its (treated) sample, seconds: what one pixel of it shows. False: past its end
    inline bool waveRange (const ClipSound& s, const juce::AudioBuffer<float>& a, const Peaks& peaks, double rate, int from, int length,
                           double t0, double t1, float& lo, float& hi)
    {
        double p0 = t0 / s.stretch * rate, p1 = t1 / s.stretch * rate;
        if (p0 >= (double) length || p1 <= 0.0) return false;
        if (s.reverse) { const double q = (double) length - p1; p1 = (double) length - p0; p0 = q; }
        p0 = juce::jmax (0.0, p0);
        if (p1 - p0 >= (double) Peaks::kStep)
        {
            const auto r = peaks.range ((juce::int64) p0, (juce::int64) p1);
            lo = r.first * s.gain; hi = r.second * s.gain;
        }
        else
        {
            lo = 1.0e9f; hi = -1.0e9f;
            const int i0 = (int) p0, i1 = juce::jmin (length - 1, juce::jmax (i0 + 1, (int) p1));
            for (int ch = 0; ch < juce::jmin (2, a.getNumChannels()); ++ch)
                for (int i = i0; i <= i1; ++i)
                {
                    const float v = a.getSample (ch, from + i);
                    lo = juce::jmin (lo, v); hi = juce::jmax (hi, v);
                }
            if (lo > hi) lo = hi = 0.0f;
            lo *= s.gain; hi *= s.gain;
        }
        lo = juce::jlimit (-1.0f, 1.0f, lo);
        hi = juce::jlimit (-1.0f, 1.0f, hi);
        return true;
    }

    // what was done to a clip, in short ("x1.50  +3 st  rev  -6 dB")
    inline juce::String treatmentText (const ClipSound& s)
    {
        juce::StringArray t;
        if (std::abs (s.stretch - 1.0) > 1.0e-6) t.add ("x" + juce::String (s.stretch, 2) + (s.tape ? " tape" : ""));
        if (std::abs (s.semitones) > 0.001f) t.add ((s.semitones > 0.0f ? "+" : "") + juce::String (juce::roundToInt (s.semitones)) + " st");
        if (s.reverse) t.add ("rev");
        if (std::abs (s.gain - 1.0f) > 0.001f) t.add (s.gain < 0.001f ? juce::String ("-inf dB") : (s.gain > 1.0f ? "+" : "") + juce::String (juce::Decibels::gainToDecibels (s.gain), 1) + " dB");
        if (s.mute) t.add ("muted");
        return t.joinIntoString ("  ");
    }

    //=== making the treated sound ===============================================
    // time (length out / length in) and pitch (frequency) by Rubber Band; nullptr: called off or nothing to do
    inline std::shared_ptr<juce::AudioBuffer<float>> stretchAudio (const juce::AudioBuffer<float>& in, double rate, double timeRatio, double pitchScale = 1.0,
                                                                   const std::function<bool()>& keepGoing = {})
    {
        using RubberBand::RubberBandStretcher;
        const int channels = in.getNumChannels(), n = in.getNumSamples();
        if (n < 16 || channels < 1 || timeRatio <= 0.0) return nullptr;
        RubberBandStretcher rb ((size_t) juce::roundToInt (rate), (size_t) channels,
                                RubberBandStretcher::OptionProcessOffline | RubberBandStretcher::OptionThreadingNever
                                  | (n / rate <= 60.0 ? RubberBandStretcher::OptionEngineFiner : RubberBandStretcher::OptionEngineFaster),
                                timeRatio, pitchScale);
        rb.setExpectedInputDuration ((size_t) n);
        std::vector<const float*> inPtr ((size_t) channels);
        for (int pos = 0; pos < n;)
        {
            if (keepGoing != nullptr && ! keepGoing()) return nullptr;
            const int chunk = juce::jlimit (1, n - pos, juce::jmax (1, (int) rb.getSamplesRequired()));
            for (int c = 0; c < channels; ++c) inPtr[(size_t) c] = in.getReadPointer (c) + pos;
            pos += chunk;
            rb.study (inPtr.data(), (size_t) chunk, pos >= n);
        }
        const auto expected = (juce::int64) std::ceil (n * timeRatio);
        auto out = longaudio::make (channels, expected);
        if (out == nullptr) return nullptr;
        juce::AudioBuffer<float> block (channels, 8192);
        int written = 0;
        auto drain = [&]
        {
            for (int avail = rb.available(); avail > 0; avail = rb.available())
            {
                const int got = (int) rb.retrieve (block.getArrayOfWritePointers(), (size_t) juce::jmin (avail, block.getNumSamples()));
                if (got <= 0) break;
                const int keep = juce::jmin (got, out->getNumSamples() - written);
                for (int c = 0; c < channels && keep > 0; ++c) out->copyFrom (c, written, block, c, 0, keep);
                written += juce::jmax (0, keep);
            }
        };
        for (int pos = 0; pos < n;)
        {
            if (keepGoing != nullptr && ! keepGoing()) return nullptr;
            const int chunk = juce::jlimit (1, n - pos, juce::jmax (256, (int) rb.getSamplesRequired()));
            for (int c = 0; c < channels; ++c) inPtr[(size_t) c] = in.getReadPointer (c) + pos;
            pos += chunk;
            rb.process (inPtr.data(), (size_t) chunk, pos >= n);
            drain();
        }
        drain();
        return out;
    }

    // resampled so that it is `speed` times as fast (its pitch follows)
    inline std::shared_ptr<juce::AudioBuffer<float>> varispeed (const juce::AudioBuffer<float>& in, double speed)
    {
        const int n = in.getNumSamples();
        const int outLen = juce::jmax (1, (int) std::floor ((double) (n - 1) / speed) + 1);
        auto out = longaudio::make (in.getNumChannels(), outLen);
        if (out == nullptr) return nullptr;
        const double cutoff = juce::jmin (1.0, 1.0 / speed) * 0.96;
        const int half = juce::jlimit (8, 256, (int) std::ceil ((speed > 1.0 ? 12.0 : 8.0) / cutoff)), width = 2 * half;
        constexpr int phases = 512;
        std::vector<float> table ((size_t) (phases + 1) * (size_t) width);
        const double pi = juce::MathConstants<double>::pi;
        for (int ph = 0; ph <= phases; ++ph)
            for (int m = 0; m < width; ++m)
            {
                const double x = (double) ph / phases + (double) (half - 1 - m), sx = x * cutoff * pi;
                const double w = std::abs (x) >= (double) half ? 0.0 : 0.5 + 0.5 * std::cos (pi * x / (double) half);
                table[(size_t) ph * (size_t) width + (size_t) m] = (float) ((std::abs (sx) < 1.0e-12 ? 1.0 : std::sin (sx) / sx) * w * cutoff);
            }
        for (int c = 0; c < in.getNumChannels(); ++c)
        {
            const float* d = in.getReadPointer (c);
            float* o = out->getWritePointer (c);
            for (int j = 0; j < outLen; ++j)
            {
                const double pos = (double) j * speed;
                const int centre = (int) pos;
                const double ph = (pos - centre) * phases;
                const int p0 = (int) ph;
                const float f = (float) (ph - p0);
                const float* k0 = table.data() + (size_t) p0 * (size_t) width;
                const float* k1 = k0 + (p0 < phases ? width : 0);
                float sum = 0.0f;
                for (int m = 0; m < width; ++m)
                {
                    const int at = centre - half + 1 + m;
                    if (at >= 0 && at < n) sum += d[at] * (k0[m] + (k1[m] - k0[m]) * f);
                }
                o[j] = sum;
            }
        }
        return out;
    }

    struct Rendered { std::shared_ptr<const juce::AudioBuffer<float>> audio; double from { 0.0 }, to { 0.0 }; };

    // the treated sound of the sample from t0 to t1 (treated seconds), with some room on both sides
    inline Rendered render (const juce::AudioBuffer<float>& src, double rate, int from, int length, const ClipSound& what, double t0, double t1,
                            const std::function<bool()>& keepGoing = {})
    {
        Rendered r;
        const double whole = (double) length / rate * what.stretch;           // the treated sample's seconds
        const double room = juce::jlimit (1.0, 20.0, (t1 - t0) * 0.5);
        r.from = juce::jlimit (0.0, whole, t0 - room);
        r.to = juce::jlimit (r.from, whole, t1 + room);
        // what of the sample that is (reversed: from its end), and a little more for the stretcher to run in on
        double s0 = r.from / what.stretch, s1 = r.to / what.stretch;
        const double sampleLen = (double) length / rate;
        if (what.reverse) { const double a = sampleLen - s1; s1 = sampleLen - s0; s0 = a; }
        const double lead = 0.25;
        const int a0 = juce::jlimit (0, length, (int) std::floor ((s0 - lead) * rate));
        const int a1 = juce::jlimit (a0, length, (int) std::ceil ((s1 + lead) * rate));
        if (a1 - a0 < 16) return {};
        juce::AudioBuffer<float> part (juce::jlimit (1, 2, src.getNumChannels()), a1 - a0);
        for (int c = 0; c < part.getNumChannels(); ++c) part.copyFrom (c, 0, src, c, from + a0, a1 - a0);
        if (what.reverse) part.reverse (0, part.getNumSamples());

        const double shift = std::pow (2.0, (double) what.semitones / 12.0);
        std::shared_ptr<juce::AudioBuffer<float>> made;
        if (what.tape)
        {
            // as tape: the length sets the pitch; a transposition on top is a pitch shift at that length
            made = std::abs (what.stretch - 1.0) > 1.0e-6 ? varispeed (part, 1.0 / what.stretch) : longaudio::copyOf (part);
            if (made != nullptr && std::abs (what.semitones) > 0.001f) made = stretchAudio (*made, rate, 1.0, shift, keepGoing);
        }
        else if (std::abs (what.stretch - 1.0) > 1.0e-6 || std::abs (what.semitones) > 0.001f)
            made = stretchAudio (part, rate, what.stretch, shift, keepGoing);
        else
            made = longaudio::copyOf (part);
        if (made == nullptr) return {};
        // where that begins in the treated sample
        const double partFrom = what.reverse ? sampleLen - (double) a1 / rate : (double) a0 / rate;
        r.from = partFrom * what.stretch;
        r.to = r.from + (double) made->getNumSamples() / rate;
        r.audio = made;
        return r;
    }

    // One worker for a whole card: the newest wish for a clip counts. Everything but the work itself is on the message thread
    class ClipRenderer final : private juce::Thread
    {
    public:
        struct Job
        {
            int clip { 0 };                                            // whose it is (the clip's uid)
            std::shared_ptr<const juce::AudioBuffer<float>> source;
            double rate { 48000.0 };
            int from { 0 }, length { 0 };
            ClipSound what;
            double t0 { 0.0 }, t1 { 0.0 };
        };
        using Done = std::function<void (int clip, const ClipSound& what, const Rendered&)>;

        explicit ClipRenderer (Done d) : juce::Thread ("Clip stretch"), done (std::move (d)), alive (std::make_shared<bool> (true)) {}
        ~ClipRenderer() override
        {
            *alive = false;
            signalThreadShouldExit();
            notify();
            stopThread (4000);
        }
        void add (Job j)
        {
            {
                const juce::ScopedLock sl (lock);
                jobs.erase (std::remove_if (jobs.begin(), jobs.end(), [&j] (const Job& o) { return o.clip == j.clip; }), jobs.end());
                if (current == j.clip) dropCurrent = true;
                jobs.push_back (std::move (j));
            }
            working.store (true);
            if (! isThreadRunning()) startThread (juce::Thread::Priority::low);
            notify();
        }
        bool busy() const { return working.load(); }

    private:
        void run() override
        {
            while (! threadShouldExit())
            {
                Job j;
                {
                    const juce::ScopedLock sl (lock);
                    if (! jobs.empty()) { j = std::move (jobs.front()); jobs.erase (jobs.begin()); }
                    current = j.clip;
                    dropCurrent = false;
                }
                working.store (j.source != nullptr);
                if (j.source == nullptr) { wait (-1); continue; }
                const auto r = render (*j.source, j.rate, j.from, j.length, j.what, j.t0, j.t1, [this] { return ! threadShouldExit() && ! dropCurrent.load(); });
                if (r.audio == nullptr || dropCurrent.load() || threadShouldExit()) continue;
                j.source = nullptr;
                juce::MessageManager::callAsync ([ok = std::weak_ptr<bool> (alive), this, clip = j.clip, what = j.what, r]
                {
                    if (const auto a = ok.lock(); a != nullptr && *a) done (clip, what, r);
                });
            }
        }
        Done done;
        std::shared_ptr<bool> alive;
        juce::CriticalSection lock;
        std::vector<Job> jobs;
        int current { 0 };
        std::atomic<bool> dropCurrent { false }, working { false };
    };

    //=== the tempo of a loop ====================================================
    inline double detectBpm (const juce::AudioBuffer<float>& audio, double rate, int from = 0, int length = -1)
    {
        const int whole = length < 0 ? audio.getNumSamples() - from : juce::jmin (length, audio.getNumSamples() - from);
        const int n = juce::jmin (whole, (int) (rate * 90.0));
        const int hop = juce::jmax (1, (int) std::round (rate / 200.0));
        const int frames = n / hop;
        if (frames < 400) return 0.0;
        const double fps = rate / hop;
        std::vector<float> onset ((size_t) frames, 0.0f);
        const float cut[4] = { 150.0f, 600.0f, 2500.0f, 20000.0f };
        float lp[4] = {}, prev[4] = {};
        float coef[4];
        for (int k = 0; k < 4; ++k) coef[k] = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * juce::jmin (cut[k], (float) rate * 0.45f) / (float) rate);
        const int chans = audio.getNumChannels();
        for (int fr = 0; fr < frames; ++fr)
        {
            float e[4] = {};
            for (int i = fr * hop; i < (fr + 1) * hop; ++i)
            {
                float x = 0.0f;
                for (int c = 0; c < chans; ++c) x += audio.getSample (c, from + i);
                float below = 0.0f;
                for (int k = 0; k < 4; ++k)
                {
                    lp[k] += coef[k] * (x - lp[k]);
                    const float band = lp[k] - below;
                    below = lp[k];
                    e[k] += band * band;
                }
            }
            float rise = 0.0f;
            for (int k = 0; k < 4; ++k)
            {
                const float loud = std::sqrt (std::sqrt (e[k] / hop));
                rise += juce::jmax (0.0f, loud - prev[k]);
                prev[k] = loud;
            }
            onset[(size_t) fr] = rise;
        }
        double mean = 0.0;
        for (float v : onset) mean += v;
        mean /= frames;
        double energy = 0.0;
        for (auto& v : onset) { v -= (float) mean; energy += (double) v * v; }
        if (energy < 1.0e-6) return 0.0;
        auto corr = [&onset, frames] (double lag)
        {
            const int l0 = (int) lag; const float f = (float) (lag - l0);
            double sum = 0.0;
            for (int i = 0; i + l0 + 1 < frames; ++i) sum += (double) onset[(size_t) i] * (onset[(size_t) (i + l0)] * (1.0f - f) + onset[(size_t) (i + l0 + 1)] * f);
            return sum / juce::jmax (1, frames - l0 - 1);
        };
        auto comb = [&corr, fps] (double bpm)
        {
            const double lag = fps * 60.0 / bpm;
            double sum = 0.0;
            for (int k = 1; k <= 8; ++k) sum += corr (k * lag);
            return sum / 8.0;
        };
        double best = 0.0, bestBpm = 0.0;
        for (double bpm = 60.0; bpm <= 200.0; bpm += 0.5)
        {
            const double score = comb (bpm) * std::exp (-0.5 * std::pow (std::log2 (bpm / 120.0) / 0.9, 2.0));
            if (score > best) { best = score; bestBpm = bpm; }
        }
        if (bestBpm <= 0.0 || best < 0.15 * energy / frames) return 0.0;
        double fine = bestBpm, fineScore = -1.0e9;
        for (double bpm = bestBpm - 0.5; bpm <= bestBpm + 0.5; bpm += 0.05)
        {
            const double score = comb (bpm);
            if (score > fineScore) { fineScore = score; fine = bpm; }
        }
        return std::round (fine * 10.0) / 10.0;
    }

    //=== recording a knob =======================================================
    // Points (beat, 0..1) as the knob moved; closed into a curve once it rests (Touch) or the song stops (Latch)
    struct KnobTake
    {
        std::vector<juce::Point<double>> points;
        double from { 0.0 }, last { 0.0 };        // beats
        juce::uint32 movedAt { 0 };               // ms

        void add (double beat, double value)
        {
            if (points.empty()) from = beat;
            last = beat;
            // (while it rests, one point at the end of the rest is enough)
            const auto n = points.size();
            if (n >= 2 && std::abs (points[n - 1].y - value) < 1.0e-6 && std::abs (points[n - 2].y - value) < 1.0e-6) points.back().x = beat;
            else if (n > 0 && points.back().x >= beat) points.back().y = value;
            else points.push_back ({ beat, value });
        }
    };

    // the points that matter (Ramer-Douglas-Peucker): none further from the line than tolerance
    inline std::vector<juce::Point<double>> thinned (const std::vector<juce::Point<double>>& p, double tolerance = 0.006)
    {
        if (p.size() < 3) return p;
        std::vector<char> keep (p.size(), 0);
        keep.front() = keep.back() = 1;
        std::vector<std::pair<size_t, size_t>> todo { { 0, p.size() - 1 } };
        while (! todo.empty())
        {
            const auto [a, b] = todo.back();
            todo.pop_back();
            double worst = tolerance;
            size_t at = 0;
            const double w = juce::jmax (1.0e-9, p[b].x - p[a].x);
            for (size_t i = a + 1; i < b; ++i)
            {
                const double y = p[a].y + (p[b].y - p[a].y) * (p[i].x - p[a].x) / w;
                if (std::abs (y - p[i].y) > worst) { worst = std::abs (y - p[i].y); at = i; }
            }
            if (at > 0) { keep[at] = 1; todo.push_back ({ a, at }); todo.push_back ({ at, b }); }
        }
        // the curves play as splines through their points: where the spline would swing away from
        // what was recorded, the points in between stay too
        for (int round = 0; round < 6; ++round)
        {
            std::vector<size_t> k;
            for (size_t i = 0; i < p.size(); ++i) if (keep[i]) k.push_back (i);
            bool more = false;
            for (size_t s = 0; s + 1 < k.size(); ++s)
            {
                const auto &a = p[k[s]], &b = p[k[s + 1]], &a0 = s > 0 ? p[k[s - 1]] : a, &b1 = s + 2 < k.size() ? p[k[s + 2]] : b;
                double worst = tolerance * 2.0;
                size_t at = 0;
                for (size_t i = k[s] + 1; i < k[s + 1]; ++i)
                {
                    const double t = (p[i].x - a.x) / juce::jmax (1.0e-9, b.x - a.x), t2 = t * t, t3 = t2 * t;
                    const double v = 0.5 * (2.0 * a.y + (b.y - a0.y) * t + (2.0 * a0.y - 5.0 * a.y + 4.0 * b.y - b1.y) * t2
                                            + (-a0.y + 3.0 * a.y - 3.0 * b.y + b1.y) * t3);
                    if (std::abs (v - p[i].y) > worst) { worst = std::abs (v - p[i].y); at = i; }
                }
                if (at > 0) { keep[at] = 1; more = true; }
            }
            if (! more) break;
        }
        std::vector<juce::Point<double>> out;
        for (size_t i = 0; i < p.size(); ++i) if (keep[i]) out.push_back (p[i]);
        return out;
    }

    // A take written into a curve whose points run 0..1 over [start, start + length): what the take
    // covers is replaced, the rest stays. Both sides of the take keep the value they had there.
    template <typename ValueAt>
    std::vector<juce::Point<float>> written (const std::vector<juce::Point<float>>& old, ValueAt valueAt, double start, double length, const KnobTake& take)
    {
        const auto pts = thinned (take.points);
        const double a = juce::jlimit (0.0, 1.0, (take.from - start) / length), b = juce::jlimit (a, 1.0, (take.last - start) / length);
        const double edge = juce::jmin (0.002, 0.01 / juce::jmax (0.01, length));
        std::vector<juce::Point<float>> out;
        for (const auto& q : old) if (q.x < a - edge) out.push_back (q);
        if (a > edge) out.push_back ({ (float) (a - edge), valueAt ((float) (a - edge)) });
        for (const auto& q : pts)
            if (const double x = (q.x - start) / length; x >= -1.0e-9 && x <= 1.0 + 1.0e-9)
                out.push_back ({ (float) juce::jlimit (0.0, 1.0, x), (float) juce::jlimit (0.0, 1.0, q.y) });
        if (b < 1.0 - edge) out.push_back ({ (float) (b + edge), valueAt ((float) (b + edge)) });
        for (const auto& q : old) if (q.x > b + edge) out.push_back (q);
        std::stable_sort (out.begin(), out.end(), [] (const auto& x, const auto& y) { return x.x < y.x; });
        if (out.empty()) out = { { 0.0f, 0.5f } };
        if (out.front().x > 0.0f) out.insert (out.begin(), { 0.0f, out.front().y });
        if (out.back().x < 1.0f) out.push_back ({ 1.0f, out.back().y });
        return out;
    }
}
