#include "FormulaWavetableModule.h"
#include "FormulaSurfaceView.h"
#include "../../Core/TapToTypeEditor.h"
#include "../../Shared/AntiAlias.h"
#include "../../../Engine/PluginProcessor.h"
#include "../../../Plugins/Host/HostedPlugin.h"
#include "../../../Plugins/Host/PluginCatalog.h"
#include "../../../Platform/AndroidDocuments.h"

using namespace aquanode;
using namespace aquanode::formulatable;
using aquanode::tablemorph::kFrame;
using aquanode::tablemorph::kMaxFrames;
using aquanode::tablemorph::Playable;

//==============================================================================
// the words of the formulas
//==============================================================================
namespace aquanode::formulatable
{
    // (their places in the lists below are their places in Inputs::own)
    enum SurfaceWord { wX, wY, wW, wV, wR, wP, wIn, wTable, wA, wB, wC, wD, wFrame, kSurfaceWords };
    enum SpectrumWord { sIn, sQ, sBin, sY, sPh, sTop, sPass, sA, sB, sC, sD, kSpectrumWords };

    const formula::Vocabulary& words (int stage)
    {
        static const formula::Vocabulary surface { {
            { "x", 0, -1, "x", "along the wave, 0 to 1 (Polar: across the disc)", "Surface" },
            { "y", 0, -1, "y", "along the table, first frame 0, last 1 (Polar: down the disc)", "Surface" },
            { "w", 0, -1, "w", "x from -1 to 1, 0 in the middle", "Surface" },
            { "v", 0, -1, "v", "y from -1 to 1, 0 in the middle", "Surface" },
            { "r", 0, -1, "r", "how far from the middle (Polar: 0 on the first frame, 1 on the last)", "Surface" },
            { "p", 0, -1, "p", "the angle around the middle, 0 to 2 pi (Polar and Tube: along the wave)", "Surface" },
            { "in", 0, -1, "in", "the loaded wavetable here (a sine without one)", "Surface" },
            { "table", formula::oTable, 2, "table (x, y)", "the loaded wavetable at any point: table (x ^ 2, y)", "Surface" },
            { "a", 0, -1, "a", "the a knob, 0 to 1", "Knobs" },
            { "b", 0, -1, "b", "the b knob", "Knobs" },
            { "c", 0, -1, "c", "the c knob", "Knobs" },
            { "d", 0, -1, "d", "the d knob", "Knobs" },
            { "frame", 0, -1, "frame", "the frame's number: 0, 1, 2 ...", "Surface" },
        }, { "z", "out" } };
        static const formula::Vocabulary spectrum { {
            { "in", 0, -1, "in", "this harmonic's level, 0 to 1", "Harmonics" },
            { "q", 0, -1, "q", "its number: 1, 2, 3 ... 1023", "Harmonics" },
            { "bin", formula::oBin, 1, "bin (n)", "the level of harmonic n: bin (q / 2) stretches them", "Harmonics" },
            { "y", 0, -1, "y", "along the table, first frame 0, last 1", "Harmonics" },
            { "ph", 0, -1, "ph", "its phase. A line phase = ... sets a new one", "Harmonics" },
            { "top", 0, -1, "top", "the loudest harmonic's level", "Harmonics" },
            { "pass", 0, -1, "pass", "which pass this is: 1, 2, 3 ...", "Harmonics" },
            { "a", 0, -1, "a", "the a knob, 0 to 1", "Knobs" },
            { "b", 0, -1, "b", "the b knob", "Knobs" },
            { "c", 0, -1, "c", "the c knob", "Knobs" },
            { "d", 0, -1, "d", "the d knob", "Knobs" },
        }, { "z", "out", "mag" } };
        static const formula::Vocabulary modify { {       // (the same words, always the table's own)
            { "x", 0, -1, "x", "along the wave, 0 to 1", "The Table" },
            { "y", 0, -1, "y", "along the table, first frame 0, last 1", "The Table" },
            { "w", 0, -1, "w", "x from -1 to 1, 0 in the middle", "The Table" },
            { "v", 0, -1, "v", "y from -1 to 1, 0 in the middle", "The Table" },
            { "r", 0, -1, "r", "the same as y", "The Table" },
            { "p", 0, -1, "p", "along the wave as an angle, 0 to 2 pi", "The Table" },
            { "in", 0, -1, "in", "the table's wave at this point, -1 to 1", "The Table" },
            { "table", formula::oTable, 2, "table (x, y)", "the table at any point: table (x ^ 2, y)", "The Table" },
            { "a", 0, -1, "a", "the a knob, 0 to 1", "Knobs" },
            { "b", 0, -1, "b", "the b knob", "Knobs" },
            { "c", 0, -1, "c", "the c knob", "Knobs" },
            { "d", 0, -1, "d", "the d knob", "Knobs" },
            { "frame", 0, -1, "frame", "the frame's number: 0, 1, 2 ...", "The Table" },
        }, { "z", "out" } };
        return stage == Spectrum ? spectrum : stage == Modify ? modify : surface;
    }

    //==========================================================================
    // the table
    //==========================================================================
    namespace
    {
        constexpr int kBins = kFrame / 2;

        // the loaded table, read between its points: x goes around, y stays inside
        struct Input
        {
            const float* d { nullptr };
            int frames { 0 };
            static double read (const void* self, double x, double y) noexcept
            {
                const auto& t = *static_cast<const Input*> (self);
                if (! std::isfinite (x) || ! std::isfinite (y)) return 0.0;
                x -= std::floor (x);
                if (t.frames <= 0) return std::sin (2.0 * formula::kPi * x);
                const double px = x * kFrame, py = juce::jlimit (0.0, 1.0, y) * (t.frames - 1);
                const int i0 = (int) px & (kFrame - 1), i1 = (i0 + 1) & (kFrame - 1);
                const int f0 = juce::jlimit (0, t.frames - 1, (int) py), f1 = juce::jmin (t.frames - 1, f0 + 1);
                const double fx = px - std::floor (px), fy = py - f0;
                const float* a = t.d + (size_t) f0 * kFrame;
                const float* b = t.d + (size_t) f1 * kFrame;
                return (a[i0] + (a[i1] - a[i0]) * fx) * (1.0 - fy) + (b[i0] + (b[i1] - b[i0]) * fx) * fy;
            }
        };

        // the harmonics' levels, read between them
        struct Levels
        {
            const double* d { nullptr };
            static double read (const void* self, double n) noexcept
            {
                const auto& t = *static_cast<const Levels*> (self);
                if (! (n >= 0.0) || n >= kBins - 1) return 0.0;
                const int i = (int) n;
                return t.d[i] + (t.d[i + 1] - t.d[i]) * (n - i);
            }
        };

        float peakOf (const float* f) noexcept
        {
            float p = 0.0f;
            for (int i = 0; i < kFrame; ++i) p = juce::jmax (p, std::abs (f[i]));
            return p;
        }
    }

    namespace
    {
        // where a point of a wave lies on the surface (own: a Vocabulary's words). t: 0 to 1 along the
        // wave, turnX / turnY its cosine and sine, along: 0 to 1 through the table
        inline void place (double* own, int coordinates, double t, double turnX, double turnY, double along, int frames, bool angles) noexcept
        {
            if (coordinates == Cartesian)
            {
                own[wX] = t; own[wY] = along;
                own[wW] = 2.0 * t - 1.0; own[wV] = 2.0 * along - 1.0;
                if (angles)
                {
                    own[wR] = std::sqrt (own[wW] * own[wW] + own[wV] * own[wV]);
                    const double a = std::atan2 (own[wV], own[wW]);
                    own[wP] = a < 0.0 ? a + 2.0 * formula::kPi : a;
                }
            }
            else
            {
                const double ring = coordinates == Polar ? (along * (frames - 1) + 1.0) / frames : 1.0;     // (a ring of no size has no wave)
                own[wR] = coordinates == Polar ? ring : along;
                own[wP] = 2.0 * formula::kPi * t;
                own[wW] = ring * turnX; own[wV] = ring * turnY;
                own[wX] = coordinates == Polar ? 0.5 + 0.5 * own[wW] : t;
                own[wY] = coordinates == Polar ? 0.5 + 0.5 * own[wV] : along;
            }
        }
        // ... and where it lies in the table, for Modify
        inline void placeInTable (double* own, double t, double along) noexcept
        {
            own[wX] = t; own[wY] = along;
            own[wW] = 2.0 * t - 1.0; own[wV] = 2.0 * along - 1.0;
            own[wR] = along; own[wP] = 2.0 * formula::kPi * t;
        }
        void knobsInto (double* own, const double* knobs) noexcept { own[wA] = knobs[0]; own[wB] = knobs[1]; own[wC] = knobs[2]; own[wD] = knobs[3]; }

        // every frame around its middle, and how far it goes from there. A tube's radius has no middle
        Measure measure (std::vector<float>& z, int frames, bool radius, bool wholeTable)
        {
            Measure m;
            m.middle.assign ((size_t) frames, 0.0f);
            m.height.assign ((size_t) frames, 0.0f);
            for (int f = 0; f < frames; ++f)
            {
                float* d = z.data() + (size_t) f * kFrame;
                if (! radius)
                {
                    double sum = 0.0;
                    for (int i = 0; i < kFrame; ++i) sum += d[i];
                    const float mean = (float) (sum / kFrame);
                    for (int i = 0; i < kFrame; ++i) d[i] -= mean;
                    m.middle[(size_t) f] = mean;
                }
                m.height[(size_t) f] = peakOf (d);
            }
            const float top = *std::max_element (m.height.begin(), m.height.end());
            const float nothing = juce::jmax (1.0e-9f, top * 1.0e-5f);
            for (auto& h : m.height) h = h <= nothing ? 0.0f : wholeTable ? top : h;
            return m;
        }
    }

    Made make (const Recipe& q)
    {
        const int frames = juce::jlimit (1, kMaxFrames, q.frames);
        auto table = std::make_shared<std::vector<float>> ((size_t) frames * kFrame, 0.0f);
        auto sound = std::make_shared<Sound>();
        sound->recipe = q;
        sound->recipe.frames = frames;
        if (q.surface != nullptr)
        {
            sound->angles = q.surface->uses (formula::oOwn, wR) || q.surface->uses (formula::oOwn, wP);
            sound->readsInput = q.surface->uses (formula::oOwn, wIn);
        }

        static const auto turns = []
        {
            std::vector<std::pair<double, double>> t ((size_t) kFrame);
            for (int i = 0; i < kFrame; ++i) { const double a = 2.0 * formula::kPi * i / kFrame; t[(size_t) i] = { std::cos (a), std::sin (a) }; }
            return t;
        }();
        formula::Memory memory;
        const auto alongOf = [frames] (int f) { return frames > 1 ? (double) f / (frames - 1) : 0.0; };

        //=== the surface
        Input input;
        if (q.input != nullptr) { input.d = q.input->data(); input.frames = (int) (q.input->size() / (size_t) kFrame); }
        double own[kSurfaceWords] {};
        formula::Inputs in;
        in.own = own;
        in.source = &input;
        in.table = &Input::read;
        in.seconds = 1.0 / kFrame;
        for (int f = 0; f < frames && q.surface != nullptr; ++f)
        {
            float* out = table->data() + (size_t) f * kFrame;
            memory.clear();
            memory.seed = 0x2545F491u ^ ((juce::uint32) f * 0x9E3779B9u);      // (the same table every time)
            knobsInto (own, q.knobs);
            own[wFrame] = f;
            for (int i = 0; i < kFrame; ++i)
            {
                const double t = (double) i / kFrame;
                place (own, q.coordinates, t, turns[(size_t) i].first, turns[(size_t) i].second, alongOf (f), frames, true);
                own[wIn] = Input::read (&input, t, alongOf (f));
                out[i] = (float) q.surface->run (in, memory);
            }
        }

        //=== ... made into another one
        if (q.modify != nullptr)
        {
            sound->first = measure (*table, frames, q.coordinates == Tube, q.wholeTable);
            for (int f = 0; f < frames; ++f)
            {
                float* d = table->data() + (size_t) f * kFrame;
                const float h = sound->first.height[(size_t) f], g = h > 0.0f ? 1.0f / h : 0.0f;
                for (int i = 0; i < kFrame; ++i) d[i] *= g;
            }
            const auto source = table;
            sound->surface = source;
            table = std::make_shared<std::vector<float>> (source->size(), 0.0f);
            Input from { source->data(), frames };
            in.source = &from;
            for (int f = 0; f < frames; ++f)
            {
                const float* wave = source->data() + (size_t) f * kFrame;
                float* out = table->data() + (size_t) f * kFrame;
                memory.clear();
                memory.seed = 0x1b873593u ^ ((juce::uint32) f * 0x9E3779B9u);
                knobsInto (own, q.knobs);
                own[wFrame] = f;
                for (int i = 0; i < kFrame; ++i)
                {
                    placeInTable (own, (double) i / kFrame, alongOf (f));
                    own[wIn] = wave[i];
                    out[i] = (float) q.modify->run (in, memory);
                }
            }
        }

        std::vector<float> radius;
        if (q.coordinates == Tube)      // the curve's shadow
        {
            radius = *table;
            for (size_t k = 0; k < table->size(); ++k) (*table)[k] *= (float) turns[k % (size_t) kFrame].first;
        }
        sound->last = measure (*table, frames, false, q.wholeTable);
        const auto& means = sound->last.middle;
        std::vector<float> peaks ((size_t) frames);
        for (int f = 0; f < frames; ++f) peaks[(size_t) f] = sound->last.height[(size_t) f] > 0.0f ? peakOf (table->data() + (size_t) f * kFrame) : 0.0f;
        //=== the harmonics
        juce::dsp::FFT fft (11);
        std::vector<float> bins ((size_t) (2 * kFrame));
        std::vector<double> level ((size_t) kBins + 1), angle ((size_t) kBins + 1), next ((size_t) kBins + 1);
        const auto picture = std::make_shared<Picture>();
        constexpr int cols = Picture::kColumns;
        const int rows = juce::jlimit (2, 56, frames);
        picture->rows = rows;
        picture->wave.assign ((size_t) (rows * cols), 0.0f);
        picture->spectrum.assign ((size_t) (rows * cols), 0.0f);
        const auto frameOfRow = [&] (int row) { return juce::roundToInt ((double) row * (frames - 1) / (rows - 1)); };
        int row = 0;
        for (int f = 0; f < frames; ++f)
        {
            float* wave = table->data() + (size_t) f * kFrame;
            const float peak = peaks[(size_t) f];
            const double along = frames > 1 ? (double) f / (frames - 1) : 0.0;
            const double passes = q.spectrum != nullptr ? juce::jmax (0.0, q.passes) * (q.growing ? along : 1.0) : 0.0;
            const bool shown = row < rows && frameOfRow (row) == f;
            if (peak <= 0.0f)      // (a flat one: its height, and no harmonics)
            {
                for (; row < rows && frameOfRow (row) == f; ++row)
                    for (int c = 0; c < cols; ++c)
                        picture->wave[(size_t) (row * cols + c)] = q.coordinates == Tube ? radius[(size_t) (f * kFrame + c * kFrame / cols)] : means[(size_t) f];
                continue;
            }
            if (passes > 1.0e-4 || shown)
            {
                std::fill (bins.begin(), bins.end(), 0.0f);
                for (int i = 0; i < kFrame; ++i) bins[(size_t) i] = wave[i] / peak;
                fft.performRealOnlyForwardTransform (bins.data(), true);
                for (int k = 1; k < kBins; ++k)
                {
                    const double re = bins[(size_t) (2 * k)], im = bins[(size_t) (2 * k + 1)];
                    level[(size_t) k] = std::sqrt (re * re + im * im) * 2.0 / kFrame;
                    angle[(size_t) k] = std::atan2 (im, re);
                }
                level[0] = level[(size_t) kBins] = 0.0;
            }
            if (passes > 1.0e-4)
            {
                double mine[kSpectrumWords] {};
                mine[sA] = q.knobs[0]; mine[sB] = q.knobs[1]; mine[sC] = q.knobs[2]; mine[sD] = q.knobs[3];
                mine[sY] = along;
                Levels levels { level.data() };
                formula::Inputs h;
                h.own = mine;
                h.source = &levels;
                h.bin = &Levels::read;
                h.seconds = 1.0 / kBins;
                for (int pass = 1; pass <= (int) std::ceil (passes - 1.0e-4); ++pass)
                {
                    const double amount = juce::jlimit (0.0, 1.0, passes - (pass - 1));
                    mine[sPass] = pass;
                    mine[sTop] = *std::max_element (level.begin(), level.end());
                    memory.clear();
                    memory.seed = 0x6d2b79f5u ^ ((juce::uint32) (f * 64 + pass) * 0x9E3779B9u);
                    for (int k = 1; k < kBins; ++k)
                    {
                        mine[sIn] = level[(size_t) k];
                        mine[sQ] = k;
                        mine[sPh] = angle[(size_t) k];
                        double turned = angle[(size_t) k];
                        const double made = juce::jlimit (0.0, 16.0, q.spectrum->run (h, memory, &turned));
                        next[(size_t) k] = level[(size_t) k] + (made - level[(size_t) k]) * amount;
                        angle[(size_t) k] += (turned - angle[(size_t) k]) * amount;
                    }
                    std::copy (next.begin() + 1, next.begin() + kBins, level.begin() + 1);
                }
                std::fill (bins.begin(), bins.end(), 0.0f);
                for (int k = 1; k < kBins; ++k)
                {
                    const float re = (float) (level[(size_t) k] * std::cos (angle[(size_t) k])), im = (float) (level[(size_t) k] * std::sin (angle[(size_t) k]));
                    bins[(size_t) (2 * k)] = re; bins[(size_t) (2 * k + 1)] = im;
                    bins[(size_t) (2 * (kFrame - k))] = re; bins[(size_t) (2 * (kFrame - k) + 1)] = -im;
                }
                fft.performRealOnlyInverseTransform (bins.data());
                const float now = peakOf (bins.data());
                const float gain = now > 1.0e-9f ? peak / now : 0.0f;      // (the surface keeps its height)
                for (int i = 0; i < kFrame; ++i) wave[i] = bins[(size_t) i] * gain;
            }
            for (; row < rows && frameOfRow (row) == f; ++row)
            {
                float* w = picture->wave.data() + (size_t) (row * cols);
                float* s = picture->spectrum.data() + (size_t) (row * cols);
                const double top = juce::jmax (1.0e-9, *std::max_element (level.begin(), level.end()));
                const Levels shownLevels { level.data() };
                for (int c = 0; c < cols; ++c)
                {
                    const int at = c * kFrame / cols;
                    w[c] = q.coordinates == Tube ? radius[(size_t) (f * kFrame + at)] : wave[at] + means[(size_t) f];
                    // harmonics 1 to 512, every octave as wide as the next
                    const double from = std::exp2 (9.0 * c / cols), to = std::exp2 (9.0 * (c + 1) / cols);
                    double m = Levels::read (&shownLevels, from);
                    for (int k = (int) std::ceil (from); k <= (int) to && k < kBins; ++k) m = juce::jmax (m, level[(size_t) k]);
                    s[c] = (float) juce::jlimit (0.0, 1.0, 1.0 + std::log10 (juce::jmax (1.0e-9, m / top)) / 3.2);      // (64 dB)
                }
            }
        }

        //=== the levels: what is heard, and what is drawn
        for (int f = 0; f < frames; ++f)
        {
            float* wave = table->data() + (size_t) f * kFrame;
            const float h = sound->last.height[(size_t) f], g = h > 0.0f ? 0.95f / h : 0.0f;
            for (int i = 0; i < kFrame; ++i) wave[i] *= g;
        }
        if (q.coordinates == Tube)
        {
            float top = 1.0e-6f;
            for (float s : picture->wave) top = juce::jmax (top, std::abs (s));
            for (float& s : picture->wave) s /= top;
        }
        else
        {
            const auto [lo, hi] = std::minmax_element (picture->wave.begin(), picture->wave.end());
            const float low = *lo, span = *hi - *lo;
            for (float& s : picture->wave) s = span > 1.0e-7f ? 2.0f * (s - low) / span - 1.0f : 0.0f;
        }
        return { table, picture, sound };
    }

    //==========================================================================
    // the presets
    //==========================================================================
    static const char* const kCarve = "min ((in * (2 + (q / 192) ^ 0.5)) ^ 2 * 2, 1 - (q / 512) ^ 0.5)";

    const std::vector<Preset>& presets()
    {
        static const std::vector<Preset> t {
            //--- lines
            { "Folded Sine", "Cartesian", Cartesian, 0.4f, 0.5f, 0.5f, 0.5f,
              "sin ((1 + (4 + 12 * a) * y) * sin (2 * pi * x))", "", "", 0, false, "" },
            { "Sine to Saw", "Cartesian", Cartesian, 1.0f, 0.5f, 0.5f, 0.5f,
              "k = 0.98 * y * a\natan2 (k * sin (2 * pi * x), 1 - k * cos (2 * pi * x))", "", "", 0, false, "" },
            { "Pulse Width", "Cartesian", Cartesian, 0.6f, 0.5f, 0.5f, 0.5f,
              "// a is how steep the edges are\ntanh ((4 + 80 * a) * (tri (x) - 0.5 - 0.47 * y))", "", "", 0, false, "" },
            { "Two Operators", "Cartesian", Cartesian, 0.3f, 0.5f, 0.5f, 0.5f,
              "ratio = 1 + round (7 * a)\ndeep = 10 * b * y\nsin (2 * pi * x + deep * sin (2 * pi * ratio * x))", "", "", 0, false, "" },
            { "Sync Sweep", "Cartesian", Cartesian, 0.5f, 0.5f, 0.5f, 0.5f,
              "s = 1 + (1 + 10 * a) * y\n(1 - x ^ 8) * (2 * frac (x * s) - 1)", "", "", 0, false, "" },
            { "Formant Sweep", "Cartesian", Cartesian, 0.5f, 0.5f, 0.5f, 0.5f,
              "window = 0.5 - 0.5 * cos (2 * pi * x)\nwindow * sin (2 * pi * x * (1 + 40 * a * y))", "", "", 0, false, "" },
            { "Talking Reeds", "Cartesian", Cartesian, 0.5f, 0.5f, 0.5f, 0.5f,
              "t = 2 * pi * x\nexp (-10 * a * x) * (sin (t * (3 + 3 * y)) + 0.6 * sin (t * (16 - 9 * y)) + 0.3 * sin (t * 27))", "", "", 0, false, "" },
            { "Bit Stairs", "Cartesian", Cartesian, 0.5f, 0.5f, 0.5f, 0.5f,
              "n = 1 + 30 * (1 - y) ^ 3\nround (sin (2 * pi * x) * n) / n", "", "", 0, false, "" },
            { "Moire", "Cartesian", Cartesian, 0.5f, 0.5f, 0.5f, 0.5f,
              "sin (2 * pi * (5 * x + 3 * y)) * cos (2 * pi * (3 * x - 4 * y)) + a * sin (2 * pi * 11 * x * y)", "", "", 0, false, "" },
            { "Interference", "Cartesian", Cartesian, 0.45f, 0.5f, 0.5f, 0.5f,
              "// rings from the middle of the sheet, and from a corner\nsin ((6 + 50 * a) * r) + b * sin ((6 + 50 * a) * sqrt (x ^ 2 + y ^ 2))", "", "", 0, false, "" },
            { "Noise Valley", "Cartesian", Cartesian, 0.45f, 0.5f, 0.5f, 0.5f,
              "row = floor (y * 6)\nup = y * 6 - row\nup = up * up * (3 - 2 * up)\ns = (4 + 40 * a) * x\n(mix (noise (s + 100 * row), noise (s + 100 * row + 100), up) - 0.5) * (1 - w ^ 8)", "", "", 0, false, "" },
            { "Logistic", "Cartesian", Cartesian, 0.5f, 0.5f, 0.5f, 0.5f,
              "// k * s * (1 - s), six times: a sine that falls apart\nk = 2.6 + 1.4 * y\ns = 0.5 + 0.49 * sin (2 * pi * x)\ns = k * s * (1 - s)\ns = k * s * (1 - s)\ns = k * s * (1 - s)\ns = k * s * (1 - s)\ns = k * s * (1 - s)\nk * s * (1 - s)", "", "", 0, false, "" },
            //--- rings
            { "Two Stones in a Pond", "Polar", Polar, 0.4f, 0.5f, 0.5f, 0.5f,
              "k = 8 + 50 * a\none = sqrt ((w - 0.5) ^ 2 + v ^ 2)\ntwo = sqrt ((w + 0.3) ^ 2 + (v - 0.4) ^ 2)\nsin (k * one) + sin (k * two)", "", "", 0, false, "" },
            { "Cradle", "Polar", Polar, 0.4f, 0.5f, 0.5f, 0.5f,
              "sin ((3 + 20 * a) * w + 1) * cos ((3 + 14 * b) * v)", "", "", 0, false, "" },
            { "Spiral", "Polar", Polar, 0.35f, 0.5f, 0.5f, 0.5f,
              "arms = round (1 + 6 * a)\nsin (arms * p + 14 * b * r + 6 * r * sin (p))", "", "", 0, false, "" },
            { "Drumhead", "Polar", Polar, 0.35f, 0.4f, 0.3f, 0.5f,
              "// two ways a skin can swing at once\nn = round (1 + 6 * a)\nsin (pi * r * round (1 + 5 * b)) * cos (n * p) + c * sin (2 * pi * r) * cos (2 * n * p + 9 * r)", "", "", 0, false, "" },
            { "Chessboard", "Polar", Polar, 0.4f, 0.5f, 0.5f, 0.5f,
              "tanh (12 * b * sin ((4 + 16 * a) * w) * sin ((4 + 16 * a) * v + 0.5))", "", "", 0, false, "" },
            { "Island", "Polar", Polar, 0.35f, 0.3f, 0.5f, 0.5f,
              "// z * z + c, four times\nca = -1.2 + 1.2 * a\ncb = 0.8 * b\ns = 1.2 * w\nt = 1.2 * v\nu = s * s - t * t + ca\nt = 2 * s * t + cb\ns = u * u - t * t + ca\nt = 2 * u * t + cb\nu = s * s - t * t + ca\nt = 2 * s * t + cb\ntanh (ln (0.05 + u * u + t * t))", "", "", 0, false, "" },
            { "Crater", "Polar", Polar, 0.4f, 0.5f, 0.5f, 0.5f,
              "rim = exp (-30 * (r - 0.6) ^ 2) * (1 + 0.5 * sin (round (3 + 14 * a) * p))\nrim + 0.5 * b * sin (5 * w + 2) * sin (9 * v)", "", "", 0, false, "" },
            //--- tubes
            { "Polygon", "Tube", Tube, 0.5f, 0.0f, 0.5f, 0.5f,
              "// three corners, four, five ... and every shape between\nn = 3 + 9 * y * 2 * a\nk = 2 * pi / n\ncos (pi / n) / cos (mod (p + b, k) - pi / n)", "", "", 0, false, "" },
            { "Flower", "Tube", Tube, 0.4f, 0.5f, 0.5f, 0.5f,
              "petals = round (2 + 10 * a)\n1 + (0.1 + 1.4 * b * y) * sin (petals * p + 3 * y)", "", "", 0, false, "" },
            { "Superformula", "Tube", Tube, 0.4f, 0.3f, 0.5f, 0.5f,
              "m = round (2 + 10 * a)\none = abs (cos (m * p / 4))\ntwo = abs (sin (m * p / 4))\nbend = 1 + 9 * y\n(one ^ bend + two ^ bend) ^ (-1 / (1 + 6 * b))", "", "", 0, false, "" },
            { "Gear", "Tube", Tube, 0.4f, 0.5f, 0.5f, 0.5f,
              "teeth = round (4 + 20 * a)\n1 + 0.6 * b * y * tanh (8 * sin (teeth * p))", "", "", 0, false, "" },
            { "Turning Square", "Tube", Tube, 0.5f, 0.5f, 0.5f, 0.5f,
              "t = p + 3 * a * y\n1 / max (abs (cos (t)), abs (sin (t)))", "", "", 0, false, "" },
            { "Snail", "Tube", Tube, 0.5f, 0.5f, 0.5f, 0.5f,
              "// Pascal's limacon: a circle that folds into itself\n1 + 5 * a * y * cos (p) + b * sin (3 * p) * y", "", "", 0, false, "" },
            //--- carved: the second formula at work
            { "Carved Noise", "Carved by the Spectrum", Cartesian, 0.6f, 0.5f, 0.5f, 0.5f,
              "// a wave of noise, its loudest harmonics brought out pass by pass\ntri (x) - 0.5 + a * (noise (x * 150) - 0.5) * (1 - w ^ 8)", "", kCarve, 5.0f, true, "" },
            { "Carved Growl", "Carved by the Spectrum", Cartesian, 0.5f, 0.6f, 0.5f, 0.5f,
              "t = 2 * pi * x\ntanh (3 * sin (t + 6 * b * sin (2 * t) + 3 * sin (5 * t + 2 * pi * y)) + 2 * a * sin (11 * t + 9 * y))", "", kCarve, 3.0f, true, "" },
            { "Carved Pond", "Carved by the Spectrum", Polar, 0.7f, 0.5f, 0.5f, 0.5f,
              "k = 10 + 60 * a\nsin (k * sqrt ((w - 0.5) ^ 2 + v ^ 2)) + sin (k * sqrt ((w + 0.3) ^ 2 + (v - 0.4) ^ 2))", "", kCarve, 2.0f, false, "" },
            { "Comb", "Carved by the Spectrum", Cartesian, 0.4f, 0.5f, 0.5f, 0.5f,
              "2 * x - 1", "", "in * (0.5 + 0.5 * cos (q * (0.1 + 2 * a * y))) ^ 2", 1.0f, false, "" },
            { "Vowels from a Saw", "Carved by the Spectrum", Cartesian, 0.5f, 0.5f, 0.5f, 0.5f,
              "2 * x - 1", "", "one = 3 + 9 * y\ntwo = 24 - 12 * y\nin * (0.05 + 3 * exp (-((q - one) / 2) ^ 2) + 2 * exp (-((q - two) / 4) ^ 2))", 1.0f, false, "" },
            { "Stretched Strings", "Carved by the Spectrum", Cartesian, 0.5f, 0.5f, 0.5f, 0.5f,
              "2 * x - 1", "", "bin (q / (1 + 3 * a * y))", 1.0f, false, "" },
            //--- one's own table (or a built-in one) taken on by the other formulas
            { "The Table As It Is", "With a Loaded Table", Cartesian, 0.5f, 0.5f, 0.5f, 0.5f, "in", "", "", 0, false, "Vowels" },
            { "Table, Bent", "With a Loaded Table", Cartesian, 0.5f, 0.5f, 0.5f, 0.5f, "in",
              "// its waves squeezed towards one side\ntable (x ^ (1 + 6 * a * y), y)", "", 0, false, "Vowels" },
            { "Table, Folded", "With a Loaded Table", Cartesian, 0.5f, 0.5f, 0.5f, 0.5f, "in", "sin ((1 + 12 * a * y) * in)", "", 0, false, "Vowels" },
            { "Table, Carved", "With a Loaded Table", Cartesian, 0.5f, 0.5f, 0.5f, 0.5f, "in", "", kCarve, 3.0f, false, "Vowels" },
            { "Table in Rings", "With a Loaded Table", Polar, 0.5f, 0.5f, 0.5f, 0.5f, "table (x, y)", "", "", 0, false, "Vowels" },
            { "Table as a Pipe", "With a Loaded Table", Tube, 0.5f, 0.5f, 0.5f, 0.5f, "1 + 1.5 * a * in", "", "", 0, false, "Vowels" },
        };
        return t;
    }

    const std::vector<Pattern>& patterns (int stage)
    {
        static const std::vector<Pattern> modify {
            { "As It Is", "in" },
            { "Fold", "sin ((1 + 12 * a * y) * in)" },
            { "Drive", "tanh ((1 + 30 * a) * in)" },
            { "Bend the Waves", "table (x ^ (1 + 6 * a * y), y)" },
            { "Wobble the Waves", "table (x + 0.2 * a * sin (2 * pi * (2 * x + y)), y)" },
            { "Sync", "table (x * (1 + 8 * a * y), y)" },
            { "Mirror", "table (abs (w), y)" },
            { "Window", "in * (0.5 - 0.5 * cos (2 * pi * x))" },
            { "Ring with a Sine", "in * sin (2 * pi * x * round (1 + 15 * a))" },
            { "An Octave and a Fifth", "in + a * table (2 * x, y) + b * table (3 * x, y)" },
            { "Bit Stairs", "n = 1 + 30 * (1 - a) ^ 2\nround (in * n) / n" },
            { "Sample and Hold", "n = round (4 + 60 * a)\ntable (floor (x * n) / n, y)" },
            { "Rectify", "mix (in, 2 * abs (in) - 1, a)" },
            { "Other Way Round", "table (x, 1 - y)" },
            { "Frames in Any Order", "table (x, rand (floor (y * 16)))" },
            { "Blend Neighbours", "(in + table (x, y - 0.2 * a) + table (x, y + 0.2 * a)) / 3" },
            { "Twist through the Table", "table (x, y + a * sin (2 * pi * x))" },
            { "Grain", "in + a * (noise (x * 180 + 300 * y) - 0.5) * (1 - w ^ 8)" },
            { "Soften", "smooth (in, 0.06 * a)" },
        };
        if (stage == Modify) return modify;
        static const std::vector<Pattern> t {
            { "Carve (the loud ones stay)", kCarve },
            { "As It Is", "in" },
            { "Only Above a Level", "in > 0.3 * a * top ? in : 0" },
            { "All Alike", "in > 0.0001 ? in ^ (1 - 0.9 * a) : 0" },
            { "Every n-th", "mod (q - 1, 2 + round (6 * a)) = 0 ? in : 0.05 * in" },
            { "Comb", "in * (0.5 + 0.5 * cos (q * (0.1 + 2 * a * y)))" },
            { "Two Formants", "one = 3 + 9 * y\ntwo = 24 - 12 * y\nin * (0.05 + 3 * exp (-((q - one) / 2) ^ 2) + 2 * exp (-((q - two) / 4) ^ 2))" },
            { "Low-Pass Sweep", "in / (1 + (q / (1 + 200 * (1 - y) ^ 2)) ^ 4)" },
            { "High-Pass Sweep", "in / (1 + ((1 + 100 * y ^ 2) / q) ^ 4)" },
            { "Brighter", "in * q ^ (1.2 * a)" },
            { "Stretch", "bin (q / (1 + 3 * a * y))" },
            { "Shift Up", "n = 40 * a * y\nq > n ? bin (q - n) : 0" },
            { "Upside Down", "bin (round (16 + 100 * a) - q)" },
            { "Dust", "in * (rand (q + 1000 * floor (y * 8)) > a ? 1 : 0.02)" },
            { "Blur", "smooth (in, 0.02 * a)" },
            { "Phases Scattered", "phase = ph + 2 * pi * y * rand (q)\nin" },
            { "Phases Bent", "// the high harmonics fall behind: a chirp\nphase = ph - 0.02 * a * y * q ^ 2\nin" },
        };
        return t;
    }

    //==========================================================================
    // Roll: a formula from a few patterns, with numbers and wrappings by chance
    //==========================================================================
    juce::String roll (int stage, int coordinates, juce::Random& random)
    {
        const auto whole = [&] (int lo, int hi) { return juce::String (random.nextInt ({ lo, hi + 1 })); };
        const auto number = [&] (double lo, double hi) { return juce::String (lo + (hi - lo) * random.nextDouble(), 2); };
        const auto any = [&] (std::initializer_list<juce::String> from) { return *(from.begin() + random.nextInt ((int) from.size())); };
        if (stage == Spectrum)
        {
            const auto source = any ({ "in", "in", "bin (q / (1 + " + number (0.2, 3.0) + " * y))", "bin (q * (1 + " + number (0.2, 2.0) + " * y))",
                                       "max (in, bin (q / " + whole (2, 5) + "))" });
            const auto shape = any ({ "(0.5 + 0.5 * cos (q * " + number (0.05, 1.5) + " * (1 + y)))",
                                      "(mod (q, " + whole (2, 7) + ") < 1.5 ? 1 : y)",
                                      "exp (-((log2 (q) - " + number (1.0, 6.0) + " - " + number (-2.0, 2.0) + " * y) * " + number (0.6, 2.0) + ") ^ 2)",
                                      "(rand (floor (q / " + whole (1, 9) + ") + 100 * floor (y * " + whole (1, 8) + ")) > a ? 1 : 0.03)",
                                      "q ^ (" + number (-0.8, 0.9) + " * y)" });
            return random.nextInt (4) == 0 ? "min ((" + source + " * (" + number (1.5, 3.0) + " + (q / 192) ^ 0.5)) ^ 2 * 2, 1 - (q / 512) ^ 0.5)"
                                           : source + " * " + shape;
        }
        if (stage == Modify)
        {
            const auto moved = any ({ "x + " + number (0.02, 0.3) + " * sin (2 * pi * (" + whole (1, 5) + " * x + y))", "x ^ (1 + " + number (0.5, 6.0) + " * y)",
                                      "x * (1 + " + number (0.5, 7.0) + " * y)", "abs (w) * " + number (0.5, 2.0), "floor (x * " + whole (5, 60) + ") / " + whole (5, 60) });
            const auto where = any ({ "y", "y", "1 - y", "y + " + number (0.1, 0.5) + " * sin (2 * pi * x)", "rand (floor (y * " + whole (4, 16) + "))" });
            const auto read = "table (" + moved + ", " + where + ")";
            switch (random.nextInt (5))
            {
                case 0: return "sin ((1 + " + number (1.0, 12.0) + " * y) * " + read + ")";
                case 1: return "mix (in, " + read + ", a)";
                case 2: return "tanh (" + number (1.5, 8.0) + " * (in " + any ({ "+", "-", "*" }) + " " + read + "))";
                case 3: return read + " * (0.5 + 0.5 * cos (2 * pi * " + whole (1, 7) + " * x * y))";
                default: return read;
            }
        }
        const auto wrap = [&] (const juce::String& s)
        {
            switch (random.nextInt (6))
            {
                case 0: return "sin (" + number (1.0, 5.0) + " * (" + s + "))";
                case 1: return "tanh (" + number (1.5, 6.0) + " * (" + s + "))";
                case 2: return "n = 1 + " + whole (2, 20) + " * (1 - y)\nround (n * (" + s + ")) / n";
                case 3: return "2 * fold (0.5 + " + number (0.5, 2.5) + " * (" + s + ")) - 1";
                default: return s;
            }
        };
        if (coordinates == Polar)
        {
            const auto wave = [&] (const juce::String& k)
            {
                return any ({ "sin (" + k + " * sqrt ((w - " + number (-0.7, 0.7) + ") ^ 2 + (v - " + number (-0.7, 0.7) + ") ^ 2))",
                              "sin (" + number (2.0, 12.0) + " * w + " + number (-8.0, 8.0) + " * v)",
                              "sin (" + whole (1, 7) + " * p + " + number (2.0, 16.0) + " * r)",
                              "cos (" + number (3.0, 14.0) + " * w * v + " + number (0.0, 3.0) + ")" });
            };
            return wrap (wave ("(" + number (4.0, 14.0) + " + " + whole (10, 50) + " * a)") + any ({ " + ", " * ", " - " }) + wave (number (5.0, 30.0)));
        }
        if (coordinates == Tube)
            return any ({ "1 + " + number (0.3, 1.6) + " * y * sin (" + whole (2, 11) + " * p) + b * " + any ({ "cos", "sin" }) + " (" + whole (2, 23) + " * p + " + number (1.0, 7.0) + " * y)",
                          "1 + tanh (" + number (1.0, 8.0) + " * sin (" + whole (2, 9) + " * p + " + number (0.0, 6.0) + " * y)) * " + number (0.2, 0.9) + " * y",
                          "n = " + whole (3, 7) + " + " + number (1.0, 9.0) + " * a * y\nk = 2 * pi / n\n1 / cos (mod (p, k) - pi / n) + b * y * sin (" + whole (3, 17) + " * p)",
                          "abs (cos (" + whole (1, 5) + " * p / 2)) ^ (" + number (0.3, 1.5) + " + " + number (1.0, 6.0) + " * y) + " + number (0.1, 0.9) });
        const auto line = [&]
        {
            return any ({ "sin (2 * pi * x * " + whole (1, 4) + " + " + number (1.0, 9.0) + " * y * sin (2 * pi * x * " + whole (1, 9) + "))",
                          "sin (2 * pi * (" + whole (1, 6) + " * x + " + whole (1, 4) + " * y))",
                          "exp (-" + number (1.0, 9.0) + " * x) * sin (2 * pi * x * (" + whole (1, 6) + " + " + number (2.0, 24.0) + " * y))",
                          "(2 * frac (x * (1 + " + number (1.0, 7.0) + " * y)) - 1)",
                          "(noise (" + whole (6, 60) + " * x + " + number (0.5, 9.0) + " * y) - 0.5) * (1 - w ^ 8)" });
        };
        return wrap ("sin (2 * pi * x) + " + number (0.3, 1.0) + " * " + line() + any ({ " + a * ", " - b * ", " + y * " }) + line());
    }
}

//==============================================================================
// the module
//==============================================================================
ModuleDescriptor FormulaWavetableModule::descriptor()
{
    ModuleDescriptor d;
    d.typeId = "osc.formulawavetable";
    d.displayName = "Formula Wavetable";
    d.description =
        "A wavetable written as a formula: a surface z over x and y, in 3D (drag to turn it). Cartesian reads it line by line (x "
        "along the wave, y from the first frame to the last), Polar in rings around its middle, Tube plays the shadow of a curve "
        "with that radius. Modify is a second formula that makes another table of it, or of one you Load or pick (in: its wave, "
        "table (x, y): any point). Spectrum works on the harmonics, as often as Passes says (in: a harmonic's level, q: its "
        "number). a, b, c and d are knobs for all three. Compute: the finished Table, or Live, for every sample. Save writes a WAV, "
        "Send to puts it into another module or plugin that takes tables (Vita, Wavetable Morph ...).";
    d.section = ModuleSection::Oscillator;
    d.sidebarOrder = 16;
    d.searchKeywords = "formula wavetable maths math equation function surface 3d terrain polar cartesian spectral carve parser generator heightmap modify manipulate wavetable live";
    d.sockets = {
        modIn ("fmIn", "FM In"),
        modIn ("envIn", "Env In"),
        midiIn ("addMidiIn", "Add MIDI In"),
        audioOut ("audioOut", "Audio Out")
    };
    d.params = {
        makeRotary ("volume", "Volume", 0.0f, 1.0f, 0.8f, 0),
        makeRotary ("position", "Position", 0.0f, 100.0f, 0.0f, 0, "%"),
        makeRotary ("a", "a", 0.0f, 1.0f, 0.4f, 0),
        makeRotary ("b", "b", 0.0f, 1.0f, 0.5f, 0),
        makeRotary ("c", "c", 0.0f, 1.0f, 0.5f, 0),
        makeRotary ("d", "d", 0.0f, 1.0f, 0.5f, 0),
        makeCombo ("scan", "Scan", { "Off", "Once", "Loop", "Ping-Pong" }, 0, 1, 2).noMod(),
        makeRotary ("rate", "Scan Rate", 0.02f, 20.0f, 0.25f, 1, "Hz", true),
        makeRotary ("passes", "Passes", 0.0f, 12.0f, 0.0f, 1),
        makeCombo ("grow", "Passes On", { "All Frames", "More Along y" }, 0, 1, 2).noMod(),
        makeRotary ("voices", "Voices", 1.0f, (float) kMaxVoices, (float) kMaxVoices, 1, {}, false, 1.0f).noMod(),
        makeRotary ("glide", "Glide", 0.0f, 1000.0f, 0.0f, 1, "ms").visibleWhen ("voices", 1.0f),
        makeCombo ("compute", "Compute", { "Table", "Live", "Live, 1/2 interpolated", "Live, 1/4 interpolated", "Live, twice a sample" }, 0, 2, 2).noMod(),
        makeCombo ("frames", "Frames", { "1", "16", "32", "64", "128", "256" }, 3, 2, 1).noMod(),
        makeCombo ("level", "Level", { "Each Frame", "Whole Table" }, 0, 2, 2).noMod(),
        makeRotary ("unison", "Unison", 1.0f, (float) kMaxUnison, 1.0f, 2, {}, false, 1.0f).noMod(),
        makeRotary ("detune", "Detune", 0.0f, 50.0f, 12.0f, 2, "ct"),
        makeRotary ("width", "Width", 0.0f, 100.0f, 70.0f, 2, "%"),
        makeCombo ("coordinates", "Coordinates", { "Cartesian", "Polar", "Tube" }, 0, 2, 2).noMod().hide(),
        makeButton ("load", "Load", 3, 1),
        makeButton ("builtIn", "Built-in", 3, 1),
        makeButton ("save", "Save", 3, 1),
        makeButton ("sendTo", "Send to", 3, 1)
    };
    return d;
}

FormulaWavetableModule::FormulaWavetableModule()
{
    const auto& first = presets().front();
    presetName = first.name;
    setFormula (Surface, first.surface);
    setFormula (Modify, "in");
    setFormula (Spectrum, kCarve);
    startTimerHz (20);
}

FormulaWavetableModule::~FormulaWavetableModule() { stopTimer(); }

//==============================================================================
void FormulaWavetableModule::setFormula (int stage, const juce::String& t)
{
    text[stage] = t;
    int at = 0;
    if (auto next = formula::Program::compile (t, wrong[stage], at, &words (stage)))
    {
        program[stage] = std::move (next);
        needsBuild = true;
    }
    wrongAt[stage] = at;
    stateChanged();
}

void FormulaWavetableModule::applyPreset (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) presets().size())) return;
    const auto& p = presets()[(size_t) index];
    setParameter ("coordinates", (float) p.coordinates);
    setParameter ("a", p.a); setParameter ("b", p.b); setParameter ("c", p.c); setParameter ("d", p.d);
    setParameter ("passes", p.passes);
    setParameter ("grow", p.growing ? 1.0f : 0.0f);
    // (a table of one's own stays; a preset that wants one brings one where there is none)
    if (*p.table != 0 && input == nullptr)
        if (int group = 0, k = 0; tablemorph::findBuiltIn (p.table, group, k) || tablemorph::findBuiltIn ("Basic Shapes", group, k))
            setBuiltInInput (group, k, 1);
    setFormula (Surface, p.surface);
    setFormula (Modify, *p.modify != 0 ? p.modify : "in");
    setFormula (Spectrum, *p.spectrum != 0 ? p.spectrum : kCarve);     // (waiting for Passes)
    presetName = p.name;
    stateChanged();
    if (onTextLoaded) onTextLoaded();
}

//==============================================================================
void FormulaWavetableModule::setInput (std::vector<float> frames, const juce::String& name)
{
    if (frames.size() < (size_t) kFrame) return;
    frames.resize (juce::jmin ((size_t) kMaxFrames, frames.size() / (size_t) kFrame) * (size_t) kFrame);
    input = std::make_shared<const std::vector<float>> (std::move (frames));
    inName = name;
    inGroup = -1; inIndex = 0; inSeed = 0;
    needsBuild = true;
    // a surface that does not look at it becomes the table itself, for Modify and Spectrum to work on
    if (program[Surface] == nullptr || ! (program[Surface]->uses (formula::oTable) || program[Surface]->uses (formula::oOwn, wIn)))
    {
        setFormula (Surface, "in");
        setParameter ("coordinates", (float) Cartesian);
        presetName = name;
    }
    stateChanged();
    if (onTextLoaded) onTextLoaded();
}

void FormulaWavetableModule::setBuiltInInput (int group, int index, juce::uint32 seed)
{
    juce::String name;
    auto frames = tablemorph::builtIn (group, index, seed, name);
    if (frames.empty()) return;
    setInput (std::move (frames), name);
    inGroup = group; inIndex = index; inSeed = seed;
    stateChanged();
}

void FormulaWavetableModule::clearInput()
{
    input = nullptr;
    inName = {};
    inGroup = -1;
    needsBuild = true;
    stateChanged();
}

Recipe FormulaWavetableModule::recipe() const
{
    static constexpr int counts[6] = { 1, 16, 32, 64, 128, 256 };
    const auto k = knobsNow();
    Recipe q;
    q.surface = program[Surface];
    q.modify = text[Modify].trim() == "in" ? nullptr : program[Modify];
    q.spectrum = program[Spectrum];
    for (int i = 0; i < 4; ++i) q.knobs[i] = k[(size_t) i];
    q.passes = k[4];
    q.growing = k[5] > 0.5f;
    q.frames = counts[juce::jlimit (0, 5, juce::roundToInt (k[6]))];
    q.wholeTable = k[7] > 0.5f;
    q.coordinates = juce::jlimit (0, 2, juce::roundToInt (k[8]));
    q.input = input;
    q.live = juce::roundToInt (k[9]) != cTable && q.passes < 1.0e-3;
    return q;
}

// what the table hangs on: a, b, c, d and Passes as the notes have them, with what cables and the
// Inertia module make of them, while there is sound - else as the knobs stand
bool FormulaWavetableModule::hears() const { return juce::Time::getMillisecondCounterHiRes() - blocksAt < 300.0; }

std::array<float, 10> FormulaWavetableModule::knobsNow() const
{
    std::array<float, 10> now {};
    static const char* const ids[10] = { "a", "b", "c", "d", "passes", "grow", "frames", "level", "coordinates", "compute" };
    const bool playing_ = hears();
    for (size_t i = 0; i < now.size(); ++i)
        now[i] = i < heard.size() && playing_ ? heard[i].load (std::memory_order_relaxed) : getParameter (ids[i]);
    return now;
}

namespace
{
    Made makeAll (const Recipe& q)
    {
        auto next = make (q);
        if (! q.live) next.sound->table = tablemorph::playable (*next.frames);
        return next;
    }
}

void FormulaWavetableModule::rebuildNow()
{
    needsBuild = false;
    ++wanted;
    seen = knobsNow();
    install (makeAll (recipe()));
}

void FormulaWavetableModule::requestBuild()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (building || now - builtAt < 2.0 * buildTook)
        return;      // (the timer asks again)
    needsBuild = false;
    building = true;
    const int gen = ++wanted;
    auto q = std::make_shared<Recipe> (recipe());
    juce::WeakReference<SynthModule> weak (this);
    juce::Thread::launch ([q, gen, weak]
    {
        const double began = juce::Time::getMillisecondCounterHiRes();
        auto next = std::make_shared<Made> (makeAll (*q));
        const double took = juce::Time::getMillisecondCounterHiRes() - began;
        juce::MessageManager::callAsync ([weak, next, gen, took]
        {
            auto* self = dynamic_cast<FormulaWavetableModule*> (weak.get());
            if (self == nullptr) return;
            self->building = false;
            self->buildTook = juce::jmin (400.0, took);
            self->builtAt = juce::Time::getMillisecondCounterHiRes();
            if (gen == self->wanted)      // (a patch loaded meanwhile has its own already)
                self->install (std::move (*next));
        });
    });
}

void FormulaWavetableModule::install (Made next)
{
    made = std::move (next);
    ++shownCount;
    // (kept here until nothing else has it: the audio thread may still be playing it)
    const auto keep = [this] (const std::shared_ptr<const Sound>& t)
    {
        if (t != nullptr && std::find (retired.begin(), retired.end(), t) == retired.end()) retired.push_back (t);
    };
    keep (ready);
    ready = made.sound;
    const juce::SpinLock::ScopedLockType sl (swapLock);
    keep (pending);
    pending = ready;
    pendingSwap = true;
}

void FormulaWavetableModule::timerCallback()
{
    if (const auto b = blocks.load (std::memory_order_relaxed); b != blocksSeen)
    {
        blocksSeen = b;
        blocksAt = juce::Time::getMillisecondCounterHiRes();
    }
    if (const auto now = knobsNow(); now != seen) { seen = now; needsBuild = true; }
    if (needsBuild) requestBuild();
    retired.erase (std::remove_if (retired.begin(), retired.end(), [] (const auto& t) { return t == nullptr || t.use_count() <= 1; }), retired.end());
}

//==============================================================================
// the state: the two formulas, and the loaded table (a built-in one by what makes it)
void FormulaWavetableModule::stateChanged()
{
    juce::XmlElement root ("FWTABLE");
    root.setAttribute ("preset", presetName);
    root.setAttribute ("surface", text[Surface]);
    root.setAttribute ("modify", text[Modify]);
    root.setAttribute ("spectrum", text[Spectrum]);
    if (input != nullptr)
    {
        auto* e = root.createNewChildElement ("TABLE");
        e->setAttribute ("name", inName);
        if (inGroup >= 0)
        {
            e->setAttribute ("group", inGroup);
            e->setAttribute ("index", inIndex);
            e->setAttribute ("seed", (int) inSeed);
        }
        else
            e->addTextElement (tablemorph::encodeFrames (*input));
    }
    savedText = root.toString (juce::XmlElement::TextFormat().singleLine().withoutHeader());
}

void FormulaWavetableModule::loadCustomState (const juce::String& state)
{
    const auto xml = juce::parseXML (state);
    if (xml == nullptr || ! xml->hasTagName ("FWTABLE"))
        return;      // (nothing stored: as a new one)
    input = nullptr;
    inName = {};
    inGroup = -1;
    setFormula (Surface, xml->getStringAttribute ("surface"));
    setFormula (Modify, xml->getStringAttribute ("modify", "in"));
    setFormula (Spectrum, xml->getStringAttribute ("spectrum"));
    if (auto* e = xml->getChildByName ("TABLE"))
    {
        // (the surface as it was saved, whether it looks at the table or not)
        const auto coordinates = getParameter ("coordinates");
        if (e->hasAttribute ("group"))
            setBuiltInInput (e->getIntAttribute ("group"), e->getIntAttribute ("index"), (juce::uint32) e->getIntAttribute ("seed"));
        else
            setInput (tablemorph::decodeFrames (e->getAllSubText().trim()), e->getStringAttribute ("name"));
        setFormula (Surface, xml->getStringAttribute ("surface"));
        setParameter ("coordinates", coordinates);
    }
    presetName = xml->getStringAttribute ("preset");
    savedText = state;
    blocksAt = -1.0e9;      // (the knobs as the patch has them, not as the last notes had)
    rebuildNow();           // (at once: a render of the patch plays it from the start)
    if (onTextLoaded) onTextLoaded();
}

//==============================================================================
// the audio thread
void FormulaWavetableModule::layOutUnison()
{
    const float n = param (pUnison), detune = param (pDetune), width = param (pWidth) * 0.01f;
    if (n == lastUnison && detune == lastDetune && width == lastWidth) return;
    lastUnison = n; lastDetune = detune; lastWidth = width;
    unison = juce::jlimit (1, kMaxUnison, juce::roundToInt (n));
    for (int u = 0; u < unison; ++u)
    {
        const float pos = unison == 1 ? 0.0f : 2.0f * (float) u / (float) (unison - 1) - 1.0f;
        ratio[u] = std::exp2 (detune * pos / 1200.0f);
        const float pan = width * pos * ((u & 1) ? -1.0f : 1.0f), angle = (pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
        panL[u] = std::cos (angle) * juce::MathConstants<float>::sqrt2;
        panR[u] = std::sin (angle) * juce::MathConstants<float>::sqrt2;
    }
    unisonGain = 1.0f / std::sqrt ((float) unison);
}

void FormulaWavetableModule::blockStart()
{
    {
        const juce::SpinLock::ScopedTryLockType sl (swapLock);
        if (sl.isLocked() && pendingSwap)
        {
            before = playing;
            playing = pending;
            pendingSwap = false;
            // (from nothing, or between formulas that remember: at once)
            const auto remembers = [] (const Sound* x)
            {
                if (x == nullptr) return true;
                for (const auto* f : { x->recipe.surface.get(), x->recipe.modify.get() })
                    if (f != nullptr && x->table == nullptr)
                        for (int op = formula::oSmooth; op <= formula::oEnv; ++op) if (f->uses (op)) return true;
                return false;
            };
            const bool fades = ! remembers (before.get()) && ! remembers (playing.get());
            std::fill (std::begin (faded), std::end (faded), fades ? 0.0f : 1.0f);
        }
    }
    layOutUnison();
    if (! uiVoiceShown)      // (no note plays: the knobs as they stand)
    {
        uiPosition.store (juce::jlimit (0.0f, 1.0f, param (pPosition) * 0.01f), std::memory_order_relaxed);
        listen();
    }
    uiVoiceShown = false;
    blocks.fetch_add (1, std::memory_order_relaxed);
}

void FormulaWavetableModule::listen()
{
    for (int i = 0; i < 4; ++i) heard[(size_t) i].store (param (pA + i), std::memory_order_relaxed);
    heard[4].store (param (pPasses), std::memory_order_relaxed);
}

void FormulaWavetableModule::voiceReset (int v)
{
    pool.resetVoice (v);
    glide.resetVoice (v);
    gate.resetVoice (v);
    std::fill (std::begin (phase[v]), std::end (phase[v]), 0.0);
    scanned[v] = 0.0;
    faded[v] = 1.0f;
    startLanes (v);
}

void FormulaWavetableModule::startLanes (int v)
{
    until[v] = 0;
    between[v] = {};
    halvesAt[v] = 0;
    for (auto& h : halves[v]) std::fill (std::begin (h), std::end (h), 0.0f);
    if (lanes.size() >= (size_t) ((v + 1) * kMaxUnison))
        for (int u = 0; u < kMaxUnison; ++u)
        {
            auto& l = lanes[(size_t) (v * kMaxUnison + u)];
            l.first.clear();
            l.second.clear();
            l.first.seed ^= noise + (juce::uint32) u * 0x9E3779B9u;
        }
}

void FormulaWavetableModule::voiceNoteOn (int v, int note, bool retrigger)
{
    pool.noteOn (v, voiceLimit());
    glide.noteOn (v, (float) note, isMonoVoice());
    gate.noteOn (v);
    lead = v;
    if (retrigger) return;
    scanned[v] = 0.0;
    for (int u = 0; u < kMaxUnison; ++u)      // (the copies of a note each start somewhere else)
    {
        noise = noise * 1664525u + 1013904223u;
        phase[v][u] = u == 0 ? 0.0 : (double) noise / 4294967296.0;
    }
    startLanes (v);
}

//=== Live: the formulas for one point of the wave (phase01) and of the table (along)
float FormulaWavetableModule::live (const Sound& s, double phase01, double along, double step, const double* knobs, Lane& lane) const noexcept
{
    const auto& q = s.recipe;
    const double angle = 2.0 * formula::kPi * phase01;
    const double turnX = q.coordinates == Cartesian ? 1.0 : std::cos (angle), turnY = q.coordinates == Polar ? std::sin (angle) : q.coordinates == Tube ? std::sin (angle) : 0.0;
    const double at = along * (q.frames - 1);
    const int f0 = juce::jlimit (0, q.frames - 1, (int) at), f1 = juce::jmin (q.frames - 1, f0 + 1);
    const float mix = (float) (at - f0);
    const auto measured = [f0, f1, mix] (const std::vector<float>& m) { return m[(size_t) f0] + (m[(size_t) f1] - m[(size_t) f0]) * mix; };

    double own[kSurfaceWords];
    Input loaded;
    if (q.input != nullptr) { loaded.d = q.input->data(); loaded.frames = (int) (q.input->size() / (size_t) kFrame); }
    formula::Inputs in;
    in.own = own;
    in.source = &loaded;
    in.table = &Input::read;
    in.seconds = step;
    place (own, q.coordinates, phase01, turnX, turnY, along, q.frames, s.angles);
    knobsInto (own, knobs);
    own[wFrame] = f0;
    own[wIn] = s.readsInput ? Input::read (&loaded, phase01, along) : 0.0;
    double z = q.surface->run (in, lane.first);
    if (q.modify != nullptr)
    {
        const float h = measured (s.first.height);
        Input shape { s.surface->data(), q.frames };
        in.source = &shape;
        placeInTable (own, phase01, along);
        own[wIn] = h > 1.0e-9f ? (z - measured (s.first.middle)) / h : 0.0;
        z = q.modify->run (in, lane.second);
    }
    if (q.coordinates == Tube) z *= turnX;
    const float h = measured (s.last.height);
    return h > 1.0e-9f ? (float) juce::jlimit (-1.5, 1.5, 0.95 * (z - measured (s.last.middle)) / h) : 0.0f;
}

// a note's copies, `ahead` samples from now: from the table, or from the formulas
void FormulaWavetableModule::copiesOf (const Sound& s, int v, double at, bool around, double ahead, double freq, const double* knobs, float fm, float& l, float& r) noexcept
{
    l = r = 0.0f;
    const bool fromTable = playsTable (s);
    int level = 0, f0 = 0, f1 = 0;
    float mix = 0.0f;
    if (fromTable)
    {
        // the copy whose top harmonic stays under the top of the audio range (Anti-alias on)
        if (antiAliasOn())
        {
            const double room = 0.45 * sampleRate / juce::jmax (1.0, freq);
            while (level < Playable::kLevels - 1 && (double) Playable::harmonicsOf (level) > room)
                ++level;
        }
        const int frames = s.table->numFrames;
        if (frames <= 0) return;
        const float place = (float) at * (float) (around ? frames : frames - 1);      // (Loop: the last frame goes over into the first)
        f0 = juce::jlimit (0, frames - 1, (int) place);
        f1 = around ? (f0 + 1) % frames : juce::jmin (frames - 1, f0 + 1);
        mix = juce::jlimit (0.0f, 1.0f, place - (float) f0);
    }
    else if (s.recipe.surface == nullptr) return;
    for (int u = 0; u < unison; ++u)
    {
        const double step = freq * ratio[u] / sampleRate;
        double ph = phase[v][u] + ahead * step + (double) fm;
        ph -= std::floor (ph);
        float y;
        if (fromTable)
            y = tablemorph::readFrame (*s.table, level, f0, ph) * (1.0f - mix) + tablemorph::readFrame (*s.table, level, f1, ph) * mix;
        else
        {
            auto& lane = lanes[(size_t) (v * kMaxUnison + u)];
            // (Loop: over the last tenth of the table its end goes over into its beginning)
            const float end = around ? juce::jlimit (0.0f, 1.0f, ((float) at - 0.9f) * 10.0f) : 0.0f;
            y = live (s, ph, at, step, knobs, lane);
            if (end > 0.0f) y += (live (s, ph, 0.0, step, knobs, lane) - y) * end;
        }
        l += y * panL[u];
        r += y * panR[u];
    }
}

void FormulaWavetableModule::processVoiceSample (int v, const StereoFrame* inputs, StereoFrame* outputs)
{
    const float voiceGain = pool.nextGain (v, sampleRate);
    outputs[0] = { 0.0f, 0.0f };
    if (pool.isSilent (v))
        return;
    const double freq = midiNoteToHz ((double) (glide.next (v, glideMillis(), isMonoVoice(), ! pool.isMuted (v), sampleRate) + pitchBendSemitones()));
    for (int u = 0; u < unison; ++u)
    {
        phase[v][u] += freq * ratio[u] / sampleRate;
        phase[v][u] -= std::floor (phase[v][u]);
    }

    // where in the table: the knob, and how far Scan has come
    float at = juce::jlimit (0.0f, 1.0f, param (pPosition) * 0.01f + mpeSlideOffset (v, pPosition));
    const int scan = juce::roundToInt (param (pScan));
    bool around = false;
    if (scan != sOff)
    {
        scanned[v] += (double) param (pRate) / sampleRate;
        if (scan == sOnce) at += (1.0f - at) * (float) juce::jmin (1.0, scanned[v]);
        else
        {
            scanned[v] -= 2.0 * std::floor (scanned[v] * 0.5);
            double s = (double) at + scanned[v];
            if (scan == sLoop) { around = true; at = (float) (s - std::floor (s)); }
            else { s -= 2.0 * std::floor (s * 0.5); at = (float) (s > 1.0 ? 2.0 - s : s); }
        }
    }
    else scanned[v] = 0.0;
    if (v == lead || ! uiVoiceShown)      // (the newest note is the one the card and the table follow)
    {
        uiPosition.store (at, std::memory_order_relaxed);
        listen();
        uiVoiceShown = true;
    }

    const auto* now = playing.get();
    if (now == nullptr || lanes.empty())
        return;
    const auto* old = faded[v] < 1.0f ? before.get() : nullptr;
    const float fade = faded[v];
    if (fade < 1.0f) faded[v] = juce::jmin (1.0f, fade + (float) (1.0 / (0.030 * sampleRate)));

    const double knobs[4] = { param (pA), param (pB), param (pC), param (pD) };
    const float fm = inputs[0][0];
    const auto hear = [&] (double ahead, float& l, float& r)
    {
        copiesOf (*now, v, at, around, ahead, freq, knobs, fm, l, r);
        if (old != nullptr)
        {
            float ol, orr;
            copiesOf (*old, v, at, around, ahead, freq, knobs, fm, ol, orr);
            l = ol + (l - ol) * fade;
            r = orr + (r - orr) * fade;
        }
    };

    float l = 0.0f, r = 0.0f;
    const int compute = playsTable (*now) ? (int) cTable : juce::roundToInt (param (pCompute));
    if (compute == cEvery2 || compute == cEvery4)
    {
        // a point every second or fourth sample, the ones between on a line from it to the next
        const int every = compute == cEvery2 ? 2 : 4;
        auto& lane = between[v];
        if (until[v] <= 0 || until[v] > every)
        {
            if (until[v] == 0 && lane.fresh) hear (0.0, lane.toL, lane.toR);
            lane.fresh = false;
            lane.fromL = lane.toL; lane.fromR = lane.toR;
            hear ((double) every, lane.toL, lane.toR);
            until[v] = every;
        }
        const float t = (float) (every - until[v]) / (float) every;
        l = lane.fromL + (lane.toL - lane.fromL) * t;
        r = lane.fromR + (lane.toR - lane.fromR) * t;
        --until[v];
    }
    else if (compute == cTwice)
    {
        // two points a sample, what is over the top of the audio range taken out (a half-band low-pass)
        static const auto taps = []
        {
            std::array<float, 15> h {};
            double sum = 0.0;
            for (int i = 0; i < 15; ++i)
            {
                const double x = (i - 7) * 0.5, sinc = i == 7 ? 1.0 : std::sin (formula::kPi * x) / (formula::kPi * x);
                const double w = 0.42 + 0.5 * std::cos (formula::kPi * (i - 7) / 8.0) + 0.08 * std::cos (2.0 * formula::kPi * (i - 7) / 8.0);
                h[(size_t) i] = (float) (sinc * w);
                sum += sinc * w;
            }
            for (auto& x : h) x = (float) (x / sum);
            return h;
        }();
        for (double ahead : { -0.5, 0.0 })
        {
            float hl, hr;
            hear (ahead, hl, hr);
            halves[v][0][halvesAt[v]] = hl;
            halves[v][1][halvesAt[v]] = hr;
            halvesAt[v] = (halvesAt[v] + 1) & 15;
        }
        for (int i = 0; i < 15; ++i)
        {
            const int k = (halvesAt[v] - 1 - i) & 15;
            l += halves[v][0][k] * taps[(size_t) i];
            r += halves[v][1][k] * taps[(size_t) i];
        }
    }
    else hear (0.0, l, r);

    const float gain = gate.next (v, isInputConnected (1), inputs[1][0], sampleRate) * param (pVolume) * voiceGain * unisonGain;
    outputs[0] = { l * gain, r * gain };
}

//==============================================================================
// the buttons
void FormulaWavetableModule::uiButtonClicked (const juce::String& paramId)
{
    if (paramId == "load") loadFile();
    else if (paramId == "builtIn") showBuiltInMenu();
    else if (paramId == "save") saveResult();
    else if (paramId == "sendTo") showSendMenu();
}

void FormulaWavetableModule::loadFile()
{
    chooser = std::make_unique<juce::FileChooser> ("Load a wavetable for the formulas", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
    juce::WeakReference<SynthModule> weak (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [weak] (const juce::FileChooser& fc)
    {
        auto* self = dynamic_cast<FormulaWavetableModule*> (weak.get());
        const auto url = fc.getURLResult();
        if (self == nullptr || url.isEmpty()) return;
        juce::MemoryBlock bytes;
        if (aqp::files::readDocument (url, bytes).isNotEmpty()) return;
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (std::make_unique<juce::MemoryInputStream> (bytes, false)));
        if (reader == nullptr || reader->lengthInSamples <= 0) return;
        const int len = (int) juce::jmin ((juce::int64) (kMaxFrames * 2048), reader->lengthInSamples);
        juce::AudioBuffer<float> audio ((int) juce::jmax (1u, reader->numChannels), len);
        reader->read (&audio, 0, len, 0, true, true);
        // frames of 2048 samples, or of the largest size it is made of (anything shorter: one wave)
        int size = 2048;
        for (int s : { 2048, 1024, 512, 256 }) if (reader->lengthInSamples % s == 0) { size = s; break; }
        auto name = juce::URL::removeEscapeChars (url.getFileName()).upToLastOccurrenceOf (".", false, false);
        self->setInput (tablemorph::framesFrom (audio, size), name.isNotEmpty() ? name : juce::String ("Table"));
    });
}

void FormulaWavetableModule::showBuiltInMenu()
{
    juce::WeakReference<SynthModule> weak (this);
    tablemorph::showBuiltInMenu ([weak] (int group, int index, juce::uint32 seed)
    {
        if (auto* self = dynamic_cast<FormulaWavetableModule*> (weak.get()))
        {
            if (group < 0) self->clearInput();
            else self->setBuiltInInput (group, index, seed);
        }
    }, "None (a sine)");
}

void FormulaWavetableModule::saveResult()
{
    if (made.frames == nullptr || made.frames->empty()) return;
    const auto name = juce::File::createLegalFileName (presetName.isNotEmpty() ? presetName : juce::String ("Formula Wavetable"));
    const auto suggested = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getNonexistentChildFile (name, ".wav", false);
    chooser = std::make_unique<juce::FileChooser> ("Save the wavetable (2048-sample frames)", suggested, "*.wav");
    juce::WeakReference<SynthModule> weak (this);
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                          [weak] (const juce::FileChooser& fc)
    {
        auto* self = dynamic_cast<FormulaWavetableModule*> (weak.get());
        const auto url = fc.getURLResult();
        if (self == nullptr || url.isEmpty() || self->made.frames == nullptr) return;
        const auto wav = plugins::tableAsWav (*self->made.frames);
        const auto problem = aqp::files::writeDocument (url, wav.getData(), wav.getSize());
        if (problem.isNotEmpty())
            juce::NativeMessageBox::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Formula Wavetable", "The file could not be saved: " + problem + ".");
    });
}

void FormulaWavetableModule::showSendMenu()
{
    tablemorph::showSendMenu (patch, *this, "Formula Wavetable", [] (SynthModule& m, juce::String& name) -> std::shared_ptr<const std::vector<float>>
    {
        auto* self = dynamic_cast<FormulaWavetableModule*> (&m);
        if (self == nullptr) return nullptr;
        name = self->presetName.isNotEmpty() ? self->presetName : juce::String ("Formula Wavetable");
        return self->result();
    });
}

//==============================================================================
// the card
//==============================================================================
namespace
{
    const juce::Colour kAccent { 0xff4ad9ff };

    // small words side by side, one of them on
    class Switch final : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit Switch (juce::StringArray names) : items (std::move (names)) {}
        std::function<void (int)> onPick;
        int on { 0 };
        float fontSize { 12.0f };

        void paint (juce::Graphics& g) override
        {
            const auto look = LookPalette::current (kAccent, ThemeColours::Oscillator);
            const auto r = getLocalBounds().toFloat().reduced (0.5f);
            g.setColour (juce::Colours::black.withAlpha (0.42f));
            g.fillRoundedRectangle (r, 5.0f);
            const float each = r.getWidth() / (float) items.size();
            g.setFont (juce::Font (juce::FontOptions (fontSize, juce::Font::bold)));
            for (int i = 0; i < items.size(); ++i)
            {
                const auto cell = r.withX (r.getX() + each * (float) i).withWidth (each);
                if (i == on)
                {
                    g.setColour (look.accent.withAlpha (0.88f));
                    g.fillRoundedRectangle (cell.reduced (1.5f), 4.0f);
                }
                g.setColour (i == on ? juce::Colours::black.withAlpha (0.85f) : juce::Colours::white.withAlpha (0.82f));
                g.drawFittedText (items[i], cell.toNearestInt(), juce::Justification::centred, 1, 0.7f);
            }
        }
        void mouseDown (const juce::MouseEvent& e) override
        {
            const int i = juce::jlimit (0, items.size() - 1, e.x * items.size() / juce::jmax (1, getWidth()));
            if (i != on && onPick) onPick (i);
        }

    private:
        juce::StringArray items;
    };

    // the surface
    class SurfaceView final : public juce::Component, private juce::Timer
    {
    public:
        explicit SurfaceView (FormulaWavetableModule& m) : weak (&m) { startTimerHz (25); }
        void setSpectrum (bool on) { if (spectrum != on) { spectrum = on; stale = true; repaint(); } }
        bool showsSpectrum() const { return spectrum; }

        void paint (juce::Graphics& g) override
        {
            const auto look = LookPalette::current (kAccent, ThemeColours::Oscillator);
            look.fillBackground (g, getLocalBounds().toFloat());
            auto* m = module();
            const auto pic = m != nullptr ? m->picture() : nullptr;
            g.setFont (juce::Font (juce::FontOptions (12.0f)));
            if (pic == nullptr)
            {
                g.setColour (look.text.withAlpha (0.6f));
                g.drawText ("making it ...", getLocalBounds(), juce::Justification::centred);
                return;
            }
            const auto& heights = spectrum ? spectrumHeights : pic->wave;
            // as fine as the screen shows it (a coarse screen: twice that, and smoothed)
            const float physical = g.getInternalContext().getPhysicalPixelScaleFactor();
            float res = juce::jlimit (1.0f, 2.5f, std::ceil (2.0f * (physical < 1.6f ? physical * 2.0f : physical)) * 0.5f);
            if (turning || moving) res = juce::jmin (res, 1.25f);      // (coarser while it moves, fine once it rests)
            const auto colours = look.accent.getARGB() ^ look.bgTop.getARGB();
            if (stale || res != drawnAt || colours != drawnIn)
            {
                if (spectrum)
                {
                    spectrumHeights.resize (pic->spectrum.size());
                    std::transform (pic->spectrum.begin(), pic->spectrum.end(), spectrumHeights.begin(), [] (float s) { return 2.0f * s - 1.0f; });
                }
                const int kind = juce::roundToInt (m->getParameter ("coordinates"));
                const double began = juce::Time::getMillisecondCounterHiRes();
                painter.render (heights, pic->rows, Picture::kColumns,
                                spectrum ? SurfacePainter::Sheet : kind == Polar ? SurfacePainter::Disc : kind == Tube ? SurfacePainter::Pipe : SurfacePainter::Sheet,
                                view, juce::roundToInt ((float) getWidth() * res), juce::roundToInt ((float) getHeight() * res), look);
                drawnAt = res;
                drawnIn = colours;
                stale = false;
                drawnWhen = juce::Time::getMillisecondCounterHiRes();
                drawingTook = juce::jmin (100.0, drawnWhen - began);
            }
            {
                const juce::Graphics::ScopedSaveState keep (g);
                g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
                g.setOpacity (1.0f);      // (the look's background may have left a faint colour)
                g.drawImage (painter.image(), getLocalBounds().toFloat());
            }

            // the wave that plays
            const float pos = m->getUiPosition();
            juce::Path seen, behind;
            painter.slice (heights, pos, seen, behind);
            const auto down = juce::AffineTransform::scale (1.0f / drawnAt);
            seen.applyTransform (down);
            behind.applyTransform (down);
            const auto line = [&g] (const juce::Path& p, juce::Colour c, float width)
            {
                g.setColour (c);
                g.strokePath (p, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            };
            line (behind, juce::Colours::white.withAlpha (0.16f), 1.2f);
            line (seen, look.accent.withAlpha (0.30f), 6.0f);
            line (seen, juce::Colours::white.withAlpha (0.96f), 1.7f);

            // ... flat, in the corner
            if (const auto frames = m->result(); frames != nullptr && m->numFrames() > 0)
            {
                auto box = getLocalBounds().toFloat().reduced (6.0f).removeFromBottom (46.0f).removeFromRight (118.0f);
                g.setColour (juce::Colours::black.withAlpha (0.46f));
                g.fillRoundedRectangle (box, 5.0f);
                box = box.reduced (5.0f, 6.0f);
                const int n = m->numFrames();
                const float at = pos * (float) (n - 1);
                const int f0 = juce::jlimit (0, n - 1, (int) at), f1 = juce::jmin (n - 1, f0 + 1);
                const float* a = frames->data() + (size_t) f0 * kFrame;
                const float* b = frames->data() + (size_t) f1 * kFrame;
                const float mix = at - (float) f0;
                juce::Path p;
                const int steps = 216;
                for (int i = 0; i <= steps; ++i)
                {
                    const int k = juce::jmin (kFrame - 1, i * kFrame / steps);
                    const float y = box.getCentreY() - (a[k] + (b[k] - a[k]) * mix) * box.getHeight() * 0.5f;
                    const float x = box.getX() + box.getWidth() * (float) i / (float) steps;
                    if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
                }
                line (p, look.accent.brighter (0.25f), 1.2f);
            }
            g.setColour (look.text.withAlpha (0.62f));
            g.setFont (juce::Font (juce::FontOptions (11.0f)));
            juce::String about;
            about << m->numFrames() << (m->numFrames() == 1 ? " frame of 2048" : " frames of 2048");
            if (m->inputName().isNotEmpty()) about << "   in: " << m->inputName();
            g.drawText (about, getLocalBounds().reduced (8, 5).withTrimmedRight (126), juce::Justification::bottomLeft, true);
        }

        void resized() override { stale = true; }
        void mouseDown (const juce::MouseEvent&) override { from = view; }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            turning = true;
            view.yaw = from.yaw + (float) e.getDistanceFromDragStartX() * 0.0105f;
            view.tilt = juce::jlimit (-0.35f, 1.5707f, from.tilt + (float) e.getDistanceFromDragStartY() * 0.009f);
            stale = true;
            repaint();
        }
        void mouseUp (const juce::MouseEvent&) override { if (turning) { turning = false; stale = true; repaint(); } }
        void mouseDoubleClick (const juce::MouseEvent&) override { view = {}; stale = true; repaint(); }

    private:
        FormulaWavetableModule* module() const { return dynamic_cast<FormulaWavetableModule*> (weak.get()); }
        void timerCallback() override
        {
            auto* m = module();
            if (m == nullptr || ! isShowing()) return;
            const float pos = m->getUiPosition();
            // (a knob on its way, a cable on a: a new surface many times a second - drawn in a third of the time at most)
            const double now = juce::Time::getMillisecondCounterHiRes();
            if (const int n = m->pictureCount(); n != shown)
            {
                if (now - drawnWhen < 3.0 * drawingTook) return;
                moving = shown >= 0 && now - changedWhen < 350.0;
                changedWhen = now;
                shown = n;
                stale = true;
                repaint();
            }
            else if (moving && now - changedWhen > 350.0) { moving = false; stale = true; repaint(); }
            else if (std::abs (pos - shownPos) > 0.001f) repaint();
            shownPos = pos;
        }
        juce::WeakReference<SynthModule> weak;
        SurfacePainter painter;
        SurfacePainter::View view, from;
        std::vector<float> spectrumHeights;
        bool spectrum { false }, stale { true }, turning { false }, moving { false };
        double drawnWhen { 0.0 }, drawingTook { 0.0 }, changedWhen { -1.0e9 };
        int shown { -1 };
        float shownPos { -1.0f }, drawnAt { 0.0f };
        juce::uint32 drawnIn { 0 };
    };

    class FormulaTablePanel final : public juce::Component, public ExtraContentParamListener, private juce::Timer
    {
    public:
        explicit FormulaTablePanel (FormulaWavetableModule& m) : weak (&m), view (m)
        {
            addAndMakeVisible (view);
            coordinates.on = juce::roundToInt (m.getParameter ("coordinates"));
            coordinates.setTooltip ("How the waves run over the surface: line by line, in rings around the middle, or around a tube");
            coordinates.onPick = [this] (int i)
            {
                if (auto* mod = module()) { mod->setParameter ("coordinates", (float) i); coordinates.on = i; coordinates.repaint(); }
            };
            addAndMakeVisible (coordinates);
            shows.setTooltip ("The surface: the waves, or their harmonics (1 to 512, every octave as wide)");
            shows.onPick = [this] (int i) { shows.on = i; shows.repaint(); view.setSpectrum (i == 1); };
            addAndMakeVisible (shows);
            stages.setTooltip ("Which formula is written below: the surface itself, what makes another table of it, or what happens to its harmonics (Passes: how often)");
            stages.onPick = [this] (int i) { choose (i); };
            addAndMakeVisible (stages);

            editor.setMultiLine (true, true);
            editor.setReturnKeyStartsNewLine (true);
            editor.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 14.0f, juce::Font::plain)));
            editor.setColour (juce::TextEditor::backgroundColourId, juce::Colours::black.withAlpha (0.45f));
            editor.setColour (juce::TextEditor::outlineColourId, juce::Colours::white.withAlpha (0.18f));
            editor.setColour (juce::TextEditor::focusedOutlineColourId, kAccent.withAlpha (0.7f));
            editor.setColour (juce::TextEditor::textColourId, juce::Colours::white);
            editor.setColour (juce::CaretComponent::caretColourId, juce::Colours::white);
            editor.onTextChange = [this]
            {
                auto* mod = module();
                if (mod == nullptr || editor.getText() == mod->formulaText (stage)) { showState(); return; }
                mod->setFormula (stage, editor.getText());
                if (! std::exchange (keepHelp, false)) help.clear();
                showState();
            };
            addAndMakeVisible (editor);
            m.onTextLoaded = [safe = juce::Component::SafePointer<FormulaTablePanel> (this)] { if (safe != nullptr) safe->follow(); };

            functions.setTextWhenNothingSelected ("Functions");
            functions.setTooltip ("What the formula can use. Choose one and it goes in at the caret, or around what is selected there.");
            functions.onChange = [this] { put (functions.getSelectedId() - 1); };
            addAndMakeVisible (functions);
            patterns.setTextWhenNothingSelected ("Presets");
            patterns.setTooltip ("Surfaces to start from (with Modify or Spectrum chosen: what can be done to the table)");
            patterns.onChange = [this] { usePreset (patterns.getSelectedId() - 1); };
            addAndMakeVisible (patterns);
            dice.setTooltip ("A new formula, by chance");
            dice.onClick = [this] { rollOne(); };
            addAndMakeVisible (dice);

            state.setFont (juce::Font (juce::FontOptions (12.0f)));
            state.setMinimumHorizontalScale (0.65f);
            state.setInterceptsMouseClicks (false, false);
            addAndMakeVisible (state);
            choose (Surface);
            startTimerHz (8);
        }
        ~FormulaTablePanel() override { if (auto* mod = module()) mod->onTextLoaded = nullptr; }

        void resized() override
        {
            auto r = getLocalBounds().reduced (4, 2);
            auto words = r.removeFromBottom (84);
            r.removeFromBottom (3);
            state.setBounds (r.removeFromBottom (17));
            r.removeFromBottom (2);
            auto row = r.removeFromBottom (25);
            r.removeFromBottom (4);
            editor.setBounds (words);
            stages.setBounds (row.removeFromLeft (juce::jmin (180, row.getWidth() * 2 / 5)));
            row.removeFromLeft (5);
            dice.setBounds (row.removeFromRight (46));
            row.removeFromRight (5);
            patterns.setBounds (row.removeFromLeft ((row.getWidth() - 5) * 57 / 100));
            row.removeFromLeft (5);
            functions.setBounds (row);
            view.setBounds (r);
            auto top = r.reduced (6).removeFromTop (21);
            coordinates.setBounds (top.removeFromLeft (190));
            shows.setBounds (top.removeFromRight (136));
        }

    private:
        FormulaWavetableModule* module() const { return dynamic_cast<FormulaWavetableModule*> (weak.get()); }

        void choose (int which)
        {
            stage = which;
            stages.on = which;
            stages.repaint();
            help.clear();
            functions.clear (juce::dontSendNotification);
            all.clear();
            int id = 1;
            juce::String group;
            const auto fill = [&] (const std::vector<formula::Entry>& entries, bool ofALanguage)
            {
                for (const auto& e : entries)
                {
                    const juce::String g (e.group);
                    if (ofALanguage && (g == "Inputs" || g == "Time & Keys" || g == "Memory")) continue;      // (they belong to a patch that plays)
                    if (group != g) { group = g; functions.addSectionHeading (group); }
                    functions.addItem (juce::String (e.use) + "   -   " + e.help, id++);
                    all.push_back (&e);
                }
            };
            fill (words (stage).words, false);
            fill (formula::language(), true);
            fill (formula::operators(), false);

            patterns.clear (juce::dontSendNotification);
            id = 1;
            if (stage == Surface)
            {
                group = {};
                for (const auto& p : presets())
                {
                    if (group != p.group) { group = p.group; patterns.addSectionHeading (group); }
                    patterns.addItem (p.name, id++);
                }
            }
            else
                for (const auto& p : formulatable::patterns (stage)) patterns.addItem (p.name, id++);
            follow();
        }

        // the module's text into the editor
        void follow()
        {
            auto* mod = module();
            if (mod == nullptr) return;
            if (editor.getText() != mod->formulaText (stage)) { editor.setText (mod->formulaText (stage), false); editor.moveCaretToEnd(); }
            patterns.setTextWhenNothingSelected (stage == Surface && mod->presetName.isNotEmpty() ? mod->presetName : juce::String ("Presets"));
            patterns.repaint();
            showState();
        }

        void put (int i)
        {
            functions.setSelectedId (0, juce::dontSendNotification);
            auto* mod = module();
            if (mod == nullptr || ! juce::isPositiveAndBelow (i, (int) all.size())) return;
            const auto& e = *all[(size_t) i];
            formula::Usual usual;
            if (stage == Surface) usual = { "x", "y", "x", "floor (x * 8)", "x > 0.5", "60" };
            else if (stage == Modify) usual = { "in", "y", "x", "floor (x * 8)", "x > 0.5", "60" };
            else usual = { "in", "y", "q / 16", "q", "q > 16", "60" };
            const auto chosen = editor.getHighlightedRegion();
            const bool none = chosen.isEmpty();
            const auto in = formula::insertion (editor.getText(), none ? editor.getCaretPosition() : chosen.getStart(),
                                                none ? editor.getCaretPosition() : chosen.getEnd(), e, usual);
            editor.setHighlightedRegion ({ in.from, in.to });
            editor.insertTextAtCaret (in.text);
            editor.setHighlightedRegion ({ in.selectFrom, in.selectTo });
            mod->setFormula (stage, editor.getText());
            help = juce::String (e.use) + ": " + e.help;
            keepHelp = true;
            showState();
        }

        void usePreset (int i)
        {
            patterns.setSelectedId (0, juce::dontSendNotification);
            auto* mod = module();
            if (mod == nullptr || i < 0) return;
            help.clear();
            if (stage == Surface)
            {
                mod->applyPreset (i);
                follow();
                if (paramsChangedByContent) paramsChangedByContent();      // (the knobs)
                return;
            }
            const auto& offered = formulatable::patterns (stage);
            if (i >= (int) offered.size()) return;
            mod->setFormula (stage, offered[(size_t) i].text);
            if (stage == Spectrum && mod->getParameter ("passes") < 0.05f) mod->setParameter ("passes", 1.0f);      // (so it is heard)
            follow();
            if (paramValuesChangedByContent) paramValuesChangedByContent();
        }

        void rollOne()
        {
            auto* mod = module();
            if (mod == nullptr) return;
            mod->setFormula (stage, formulatable::roll (stage, juce::roundToInt (mod->getParameter ("coordinates")), juce::Random::getSystemRandom()));
            if (stage == Surface) mod->presetName = "Rolled";
            else if (stage == Spectrum && mod->getParameter ("passes") < 0.05f) mod->setParameter ("passes", 1.0f);
            help.clear();
            follow();
            if (paramValuesChangedByContent) paramValuesChangedByContent();
        }

        void showState()
        {
            auto* mod = module();
            if (mod == nullptr) return;
            const auto& problem = mod->problem (stage);
            const bool bad = problem.isNotEmpty();
            juce::String t = help;
            if (bad)
            {
                const auto before = mod->formulaText (stage).substring (0, mod->problemAt (stage));
                const int line = 1 + before.length() - before.removeCharacters ("\n").length();
                t = (mod->formulaText (stage).containsChar ('\n') ? "Line " + juce::String (line) + ": " : juce::String()) + problem;
            }
            else if (t.isEmpty())
                t = stage == Surface ? "z =    a height for every x and y"
                  : stage == Modify  ? "in =    the table's wave, made into another one"
                  : mod->getParameter ("passes") > 0.001f ? "in =    a new level for every harmonic q" : "turn up Passes to hear this on the harmonics";
            if (! bad && help.isEmpty() && mod->getParameter ("compute") > 0.5f && mod->getParameter ("passes") > 0.001f)
                t = "Passes need whole waves: the table plays, not Live";
            state.setColour (juce::Label::textColourId, bad ? juce::Colour (0xffff8a70) : juce::Colours::white.withAlpha (help.isNotEmpty() ? 0.95f : 0.78f));
            state.setText (t, juce::dontSendNotification);
        }

        void timerCallback() override
        {
            auto* mod = module();
            if (mod == nullptr || ! isShowing()) return;
            if (const int c = juce::roundToInt (mod->getParameter ("coordinates")); c != coordinates.on) { coordinates.on = c; coordinates.repaint(); }
            if (stage == Spectrum) showState();      // (Passes may have moved)
        }

        juce::WeakReference<SynthModule> weak;
        SurfaceView view;
        Switch coordinates { { "Cartesian", "Polar", "Tube" } }, shows { { "Waves", "Harmonics" } }, stages { { "Surface", "Modify", "Spectrum" } };
        juce::ComboBox functions, patterns;
        juce::TextButton dice { "Roll" };
        juce::Label state;
        TapToTypeEditor editor;
        juce::String help;
        bool keepHelp { false };
        int stage { Surface };
        std::vector<const formula::Entry*> all;
    };
}

std::unique_ptr<juce::Component> FormulaWavetableModule::createExtraContentComponent() { return std::make_unique<FormulaTablePanel> (*this); }

AQUANODE_REGISTER_MODULE (FormulaWavetableModule, FormulaWavetableModule::descriptor)
