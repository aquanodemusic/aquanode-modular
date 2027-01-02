#pragma once
//==============================================================================
// The Formula Wavetable's surface in three dimensions (7.6.2): a sheet, a disc or a
// tube, shaded and lit in the colourway's own colours, with the wave that plays drawn
// along it. A small software renderer of its own (a height map has a few thousand
// corners: a depth buffer and smooth shading take a few milliseconds), drawn once into
// an image and again only when the table, the angle or the size changes.
//==============================================================================
#include "FormulaWavetableModule.h"
#include "../../Shared/LookPalette.h"
#include <cmath>
#include <vector>

namespace aquanode::formulatable
{
class SurfacePainter
{
public:
    enum Shape { Sheet = 0, Disc, Pipe };
    struct View { float yaw { -0.62f }, tilt { 0.66f }; };
    struct Point { float x { 0.0f }, y { 0.0f }, depth { 0.0f }; };

    // the surface's colour at a height of 0 to 1: the accent from its deep shades to a
    // light one, its neighbours on the colour wheel in between
    static juce::Colour shade (const LookPalette& look, float h)
    {
        const auto a = look.accent;
        const float hue = a.getHue(), sat = juce::jmax (0.45f, a.getSaturation());
        const juce::Colour stops[5] = { juce::Colour::fromHSV (std::fmod (hue + 1.10f, 1.0f), juce::jmin (1.0f, sat * 1.05f), 0.30f, 1.0f),
                                        juce::Colour::fromHSV (std::fmod (hue + 1.05f, 1.0f), sat, 0.56f, 1.0f),
                                        juce::Colour::fromHSV (hue, sat, 0.88f, 1.0f),
                                        juce::Colour::fromHSV (std::fmod (hue + 0.93f, 1.0f), sat * 0.72f, 1.0f, 1.0f),
                                        juce::Colour::fromHSV (std::fmod (hue + 0.86f, 1.0f), sat * 0.34f, 1.0f, 1.0f) };
        const float at = juce::jlimit (0.0f, 3.999f, h * 4.0f);
        const int i = (int) at;
        return stops[i].interpolatedWith (stops[i + 1], at - (float) i);
    }

    // heights: rows x columns, -1 to 1 (a pipe: its radius)
    void render (const std::vector<float>& heights, int rows, int columns, Shape newShape, View newView, int width, int height, const LookPalette& look)
    {
        shape = newShape;
        view = newView;
        w = juce::jmax (8, width);
        h = juce::jmax (8, height);
        R = rows;
        C = columns;
        frame();
        const bool closed = shape != Sheet;
        const int across = closed ? C + 1 : C;      // (around: the first column once more)
        corners.resize ((size_t) (R * across));
        flat.resize (corners.size());
        for (int r = 0; r < R; ++r)
            for (int c = 0; c < across; ++c)
            {
                const float z = heights[(size_t) (r * C + c % C)];
                auto& p = corners[(size_t) (r * across + c)];
                place (R > 1 ? (float) r / (float) (R - 1) : 0.0f, closed ? (float) c / (float) C : (float) c / (float) (C - 1), z, p.x, p.y, p.z);
                p.height = shape == Pipe ? juce::jlimit (0.0f, 1.0f, std::abs (z)) : juce::jlimit (0.0f, 1.0f, 0.5f + 0.5f * z);
                flat[(size_t) (r * across + c)] = project (p.x, p.y, p.z);
            }

        // light from above the left shoulder, and a little from wherever the eye is
        colours.resize (corners.size());
        juce::Colour ramp[65];
        for (int i = 0; i <= 64; ++i) ramp[i] = shade (look, (float) i / 64.0f);
        for (int r = 0; r < R; ++r)
            for (int c = 0; c < across; ++c)
            {
                const auto& a = corners[(size_t) (r * across + (closed ? (c + C - 1) % C : juce::jmax (0, c - 1)))];
                const auto& b = corners[(size_t) (r * across + (closed ? (c + 1) % C : juce::jmin (across - 1, c + 1)))];
                const auto& d = corners[(size_t) (juce::jmax (0, r - 1) * across + c)];
                const auto& e = corners[(size_t) (juce::jmin (R - 1, r + 1) * across + c)];
                const float ux = b.x - a.x, uy = b.y - a.y, uz = b.z - a.z, vx = e.x - d.x, vy = e.y - d.y, vz = e.z - d.z;
                float nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
                const float len = std::sqrt (nx * nx + ny * ny + nz * nz);
                if (len > 1.0e-9f) { nx /= len; ny /= len; nz /= len; }
                turn (nx, ny, nz);      // (as the eye sees it: z away from it)
                if (nz > 0.0f) { nx = -nx; ny = -ny; nz = -nz; }      // (both sides are lit)
                const float lit = juce::jmax (0.0f, nx * -0.45f + ny * 0.72f + nz * -0.53f);
                const float shine = std::pow (juce::jmax (0.0f, nx * -0.26f + ny * 0.42f + nz * -0.87f), 24.0f);
                const auto& at = flat[(size_t) (r * across + c)];
                const float nearness = 1.0f - 0.30f * juce::jlimit (0.0f, 1.0f, 0.5f + 0.5f * at.depth);
                const float body = (0.34f + 0.78f * lit) * nearness;
                const auto col = ramp[juce::jlimit (0, 64, (int) (corners[(size_t) (r * across + c)].height * 64.0f + 0.5f))];
                const float gloss = (look.skeuo ? 0.55f : 0.34f) * shine * nearness;
                colours[(size_t) (r * across + c)] = { col.getFloatRed() * body + gloss, col.getFloatGreen() * body + gloss, col.getFloatBlue() * body + gloss };
            }

        depth.assign ((size_t) (w * h), 1.0e9f);
        picture = juce::Image (juce::Image::ARGB, w, h, true);
        {
            juce::Image::BitmapData px (picture, juce::Image::BitmapData::readWrite);
            for (int r = 0; r + 1 < R; ++r)
                for (int c = 0; c + 1 < across; ++c)
                {
                    const size_t i = (size_t) (r * across + c), j = i + (size_t) across;
                    triangle (px, i, i + 1, j);
                    triangle (px, j, i + 1, j + 1);
                }
            // some of the table's waves as fine lines, so its shape reads at a glance
            const int step = juce::jmax (1, (R - 1) / 13);
            for (int r = 0; r < R; r += step)
                for (int c = 0; c + 1 < across; ++c)
                    hair (px, flat[(size_t) (r * across + c)], flat[(size_t) (r * across + c + 1)], 0.26f);
        }
    }

    const juce::Image& image() const { return picture; }

    // the wave at a place in the table (0 to 1), in the image's pixels: what is seen of it and what lies behind
    void slice (const std::vector<float>& heights, float along, juce::Path& seen, juce::Path& behind) const
    {
        if (R < 1 || C < 2 || heights.size() < (size_t) (R * C)) return;
        const float at = juce::jlimit (0.0f, 1.0f, along) * (float) (R - 1);
        const int r0 = juce::jmin (R - 1, (int) at), r1 = juce::jmin (R - 1, r0 + 1);
        const float m = at - (float) r0;
        const bool closed = shape != Sheet;
        const int n = closed ? C + 1 : C;
        bool started = false, was = false;
        juce::Point<float> last;
        for (int c = 0; c < n; ++c)
        {
            const float z = heights[(size_t) (r0 * C + c % C)] * (1.0f - m) + heights[(size_t) (r1 * C + c % C)] * m;
            float x, y, zz;
            place (along, closed ? (float) c / (float) C : (float) c / (float) (C - 1), z, x, y, zz);
            const auto p = project (x, y, zz);
            const int ix = (int) p.x, iy = (int) p.y;
            const bool visible = ix < 0 || iy < 0 || ix >= w || iy >= h || p.depth <= depth[(size_t) (iy * w + ix)] + 0.035f;
            const juce::Point<float> now (p.x, p.y);
            if (started)
            {
                auto& path = visible ? seen : behind;
                if (visible != was || path.isEmpty()) path.startNewSubPath (last);
                path.lineTo (now);
            }
            last = now;
            was = visible;
            started = true;
        }
    }

private:
    struct Corner { float x { 0.0f }, y { 0.0f }, z { 0.0f }, height { 0.0f }; };
    struct Rgb { float r { 0.0f }, g { 0.0f }, b { 0.0f }; };

    // along: through the table, around: through the wave; y is up
    void place (float along, float around, float z, float& x, float& y, float& depthwards) const
    {
        constexpr float twoPi = 6.28318530718f;
        if (shape == Sheet) { x = 2.0f * around - 1.0f; y = 0.42f * z; depthwards = 1.9f * (along - 0.5f); return; }
        const float c = std::cos (twoPi * around), s = std::sin (twoPi * around);
        if (shape == Disc)
        {
            const float ring = (0.002f + 0.998f * along) * 1.08f;
            x = ring * c; y = 0.38f * z; depthwards = ring * s;
            return;
        }
        x = 2.5f * (along - 0.5f); y = 0.80f * z * c; depthwards = 0.80f * z * s;
    }

    void turn (float& x, float& y, float& z) const
    {
        const float x1 = x * cosYaw + z * sinYaw, z1 = z * cosYaw - x * sinYaw;
        const float y1 = y * cosTilt + z1 * sinTilt;
        z = z1 * cosTilt - y * sinTilt;
        x = x1; y = y1;
    }
    void eye (float x, float y, float z, float& sx, float& sy, float& d) const
    {
        turn (x, y, z);
        d = z;
        const float nearness = 1.0f / (1.0f + 0.20f * z);
        sx = x * nearness; sy = y * nearness;
    }
    Point project (float x, float y, float z) const
    {
        float sx, sy, d;
        eye (x, y, z, sx, sy, d);
        return { midX + sx * scale, midY - sy * scale, d };
    }

    // as large as its box fits at this angle
    void frame()
    {
        cosYaw = std::cos (view.yaw); sinYaw = std::sin (view.yaw);
        cosTilt = std::cos (view.tilt); sinTilt = std::sin (view.tilt);
        const float bx = shape == Pipe ? 1.25f : shape == Disc ? 1.08f : 1.0f, by = shape == Pipe ? 0.78f : 0.40f, bz = shape == Pipe ? 0.78f : shape == Disc ? 1.08f : 0.95f;
        float x0 = 1.0e9f, x1 = -1.0e9f, y0 = 1.0e9f, y1 = -1.0e9f;
        const auto reach = [&] (float x, float y, float z) { float sx, sy, d; eye (x, y, z, sx, sy, d); x0 = std::min (x0, sx); x1 = std::max (x1, sx); y0 = std::min (y0, sy); y1 = std::max (y1, sy); };
        for (int i = 0; i < 24; ++i)
        {
            const float a = 6.28318530718f * (float) i / 24.0f, c = std::cos (a), s = std::sin (a);
            for (float side : { -1.0f, 1.0f })
            {
                if (shape == Pipe) reach (side * bx, by * c, bz * s);
                else if (shape == Disc) reach (bx * c, side * by, bz * s);
                else reach ((i & 1) ? bx : -bx, side * by, (i & 2) ? bz : -bz);
            }
        }
        const float marginX = 0.03f * (float) w, marginY = 0.05f * (float) h;
        scale = std::min (((float) w - 2.0f * marginX) / (x1 - x0), ((float) h - 2.0f * marginY) / (y1 - y0));
        midX = 0.5f * (float) w - 0.5f * (x0 + x1) * scale;
        midY = 0.5f * (float) h + 0.5f * (y0 + y1) * scale;
    }

    static juce::uint8 byte (float v) { return (juce::uint8) juce::jlimit (0, 255, (int) (v * 255.0f + 0.5f)); }

    void triangle (juce::Image::BitmapData& px, size_t i0, size_t i1, size_t i2)
    {
        const auto& a = flat[i0]; const auto& b = flat[i1]; const auto& c = flat[i2];
        const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        if (std::abs (area) < 1.0e-6f) return;
        const int x0 = juce::jmax (0, (int) std::floor (std::min ({ a.x, b.x, c.x }) - 0.5f)), x1 = juce::jmin (w - 1, (int) std::ceil (std::max ({ a.x, b.x, c.x }) - 0.5f));
        const int y0 = juce::jmax (0, (int) std::floor (std::min ({ a.y, b.y, c.y }) - 0.5f)), y1 = juce::jmin (h - 1, (int) std::ceil (std::max ({ a.y, b.y, c.y }) - 0.5f));
        const float inv = 1.0f / area;
        const auto& ca = colours[i0]; const auto& cb = colours[i1]; const auto& cc = colours[i2];
        for (int y = y0; y <= y1; ++y)
        {
            const float py = (float) y + 0.5f;
            for (int x = x0; x <= x1; ++x)
            {
                const float pxx = (float) x + 0.5f;
                const float wb = ((pxx - a.x) * (c.y - a.y) - (py - a.y) * (c.x - a.x)) * inv;
                const float wc = ((b.x - a.x) * (py - a.y) - (b.y - a.y) * (pxx - a.x)) * inv;
                const float wa = 1.0f - wb - wc;
                if (wa < -1.0e-4f || wb < -1.0e-4f || wc < -1.0e-4f) continue;
                const float d = wa * a.depth + wb * b.depth + wc * c.depth;
                float& z = depth[(size_t) (y * w + x)];
                if (d >= z) continue;
                z = d;
                reinterpret_cast<juce::PixelARGB*> (px.getPixelPointer (x, y))->setARGB (255, byte (wa * ca.r + wb * cb.r + wc * cc.r),
                                                                                              byte (wa * ca.g + wb * cb.g + wc * cc.g),
                                                                                              byte (wa * ca.b + wb * cb.b + wc * cc.b));
            }
        }
    }

    // a fine light line over the surface, where it is not behind it
    void hair (juce::Image::BitmapData& px, Point a, Point b, float strength)
    {
        const int n = juce::jmax (1, (int) std::ceil (std::max (std::abs (b.x - a.x), std::abs (b.y - a.y))));
        if (n > 4000) return;
        for (int i = 0; i < n; ++i)
        {
            const float t = (float) i / (float) n;
            const int x = (int) (a.x + (b.x - a.x) * t), y = (int) (a.y + (b.y - a.y) * t);
            if (x < 0 || y < 0 || x >= w || y >= h) continue;
            const float d = a.depth + (b.depth - a.depth) * t;
            if (d > depth[(size_t) (y * w + x)] + 0.02f) continue;
            auto* p = reinterpret_cast<juce::PixelARGB*> (px.getPixelPointer (x, y));
            if (p->getAlpha() == 0) continue;
            const auto up = [strength] (juce::uint8 v) { return (juce::uint8) ((float) v + (255.0f - (float) v) * strength); };
            p->setARGB (255, up (p->getRed()), up (p->getGreen()), up (p->getBlue()));
        }
    }

    Shape shape { Sheet };
    View view;
    int w { 8 }, h { 8 }, R { 0 }, C { 0 };
    float cosYaw { 1.0f }, sinYaw { 0.0f }, cosTilt { 1.0f }, sinTilt { 0.0f }, scale { 1.0f }, midX { 0.0f }, midY { 0.0f };
    std::vector<Corner> corners;
    std::vector<Point> flat;
    std::vector<Rgb> colours;
    std::vector<float> depth;
    juce::Image picture;
};
} // namespace aquanode::formulatable
