#pragma once
// Aquanode Modular - AlphaBeta
#include <JuceHeader.h>
#include <cmath>

namespace Pal {
    inline const juce::Colour greyRef{ 0xFFCDD2DA }, blueRef{ 0xFF3AB0FF };
    inline juce::Colour greyTint = greyRef, blueTint = blueRef;
    inline int version = 0;

    inline float relMap(float c, float r, float p) {
        if (p <= r) return r > 1.0e-4f ? c * p / r : c;
        return r < 0.9999f ? c + (1.0f - c) * (p - r) / (1.0f - r) : c;
    }
    inline juce::Colour map(juce::Colour c, juce::Colour ref, juce::Colour tint, bool keepBrightness) {
        if (tint == ref) return c;
        float h, s, v, rh, rs, rv, th, ts, tv;
        c.getHSB(h, s, v); ref.getHSB(rh, rs, rv); tint.getHSB(th, ts, tv);
        h += th - rh; h -= std::floor(h);
        s = juce::jlimit(0.0f, 1.0f, relMap(s, rs, ts));
        if (!keepBrightness) v = juce::jlimit(0.0f, 1.0f, relMap(v, rv, tv));
        return juce::Colour::fromHSV(h, s, v, c.getFloatAlpha());
    }
    inline juce::Colour g (juce::uint32 argb) { return map(juce::Colour(argb), greyRef, greyTint, false); }
    inline juce::Colour gt(juce::uint32 argb) { return map(juce::Colour(argb), greyRef, greyTint, true);  }
    inline juce::Colour b (juce::uint32 argb) { return map(juce::Colour(argb), blueRef, blueTint, false); }

    inline juce::Colour bg, bgDark, cell, knobTop, knobMid, knobBot, knobRim, track,
                        blue, blueDark, blueMid, blueBright, blueGlow,
                        text, textDim, textBright, titleBg, titleLine, sepBg;

    inline void apply() {
        bg = g(0xFFCDD2DA); bgDark = g(0xFFB8BDC8); cell = g(0xFFB0B5C0);
        knobTop = g(0xFFD8DCE6); knobMid = g(0xFF9EA5B2); knobBot = g(0xFF5E6570);
        knobRim = g(0xFF3A3E4A); track = g(0xFF454A56);

        blue = b(0xFF3AB0FF); blueDark = b(0xFF1A70CC); blueMid = b(0xFF55C4FF);
        blueBright = b(0xFFAAEAFF); blueGlow = b(0x443AB0FF);

        text = gt(0xFF1E2230); textDim = gt(0xFF606A7A); textBright = gt(0xFF8DAABB);

        titleBg = gt(0xFF141820); titleLine = b(0xFF1A78CC);

        sepBg = g(0xFFC5CAD5);
        ++version;
    }
    inline void setTheme(juce::Colour grey, juce::Colour blueTintIn) {
        greyTint = grey; blueTint = blueTintIn; apply();
    }
    inline const bool initialised = (apply(), true);
}
