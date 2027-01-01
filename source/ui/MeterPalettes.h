#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <array>

namespace dl_analogue {

enum class PaletteId : int {
    ConsoleSlate = 0,     // A: Matte charcoal console + cool-white recessed dials
    WarmTungsten = 1,     // B: Dark espresso-bronze chassis + glowing vintage amber dials
    MidnightPhosphor = 2  // C: Stealth obsidian dark-mode dials + luminous ice-white & coral
};

struct MeterPalette {
    const char* name;
    const char* shortCode;

    // Chassis & Top Bar
    juce::Colour chassisTop;
    juce::Colour chassisBottom;
    juce::Colour topBarBg;
    juce::Colour topBarDivider;
    juce::Colour screwColor;

    // Controls / Pills
    juce::Colour pillBg;
    juce::Colour pillBgHover;
    juce::Colour pillBorder;
    juce::Colour pillText;
    juce::Colour pillLabelMuted;
    juce::Colour pinActiveBg;
    juce::Colour pinActiveIcon;
    juce::Colour pinActiveBorder;

    // Recessed Bezel & Dial Face
    juce::Colour bezelOuter;
    juce::Colour bezelInnerHighlight;
    juce::Colour bezelInnerShadow;
    juce::Colour dialCenter;
    juce::Colour dialMid;
    juce::Colour dialEdge;
    float dialVignetteAlpha;
    bool isDarkDial;

    // Scale, Needles & Peak LED
    juce::Colour scaleInk;
    juce::Colour scaleSubtleInk;
    juce::Colour redZone;
    juce::Colour vuNeedle;
    juce::Colour vuNeedleHighlight;
    juce::Colour needleShadow;
    juce::Colour peakNeedle;
    juce::Colour ledUnlitCenter;
    juce::Colour ledUnlitRim;
    juce::Colour ledLitCore;
    juce::Colour ledLitGlow;

    // Channel Headers & Numeric Readouts
    juce::Colour channelLabel;
    juce::Colour currentLabel;
    juce::Colour currentValue;
    juce::Colour maxLabel;
    juce::Colour maxValue;

    // Three tiny swatch preview dots for the Palette cycle icon
    std::array<juce::Colour, 3> swatchDots;
};

inline const MeterPalette& getPalette(PaletteId id) noexcept {
    static const std::array<MeterPalette, 3> kPalettes = {{
        // A: Console Slate (SSL-inspired modern British console)
        {
            "Console Slate", "SLATE",
            juce::Colour(0xff202328), juce::Colour(0xff16181c),
            juce::Colour(0xff141619), juce::Colour(0xff2c3037),
            juce::Colour(0xff101215),

            juce::Colour(0xff343a42), juce::Colour(0xff3f4650),
            juce::Colour(0xff4c535f), juce::Colour(0xffeaedf2),
            juce::Colour(0xffaeb6c2),
            juce::Colour(0xff2c4558), juce::Colour(0xff84d8ff), juce::Colour(0xff58a9d6),

            juce::Colour(0xff0d0e10), juce::Colour(0xff3a3f46), juce::Colour(0xff090a0c),
            juce::Colour(0xfff1f1ec), juce::Colour(0xffe5e5df), juce::Colour(0xffc9c9c2),
            0.46f, false,

            juce::Colour(0xff1d1f23), juce::Colour(0xff464a52),
            juce::Colour(0xffb8242a),
            juce::Colour(0xff141619), juce::Colour(0xff4d525c),
            juce::Colour(0x40000000),
            juce::Colour(0xffd9262e),
            juce::Colour(0xff3c1215), juce::Colour(0xff170809),
            juce::Colour(0xffff3b3b), juce::Colour(0x99ff2020),

            juce::Colour(0xffd8dde4),
            juce::Colour(0xffaeb4be), juce::Colour(0xffced4de),
            juce::Colour(0xffe0686c), juce::Colour(0xffe66b6f),

            { juce::Colour(0xffe8e8e2), juce::Colour(0xff3a4048), juce::Colour(0xffc4282e) }
        },

        // B: Warm Tungsten (Vintage glowing incandescent console / tape bridge)
        {
            "Warm Tungsten", "TUNGSTEN",
            juce::Colour(0xff231e19), juce::Colour(0xff171310),
            juce::Colour(0xff15110e), juce::Colour(0xff362d25),
            juce::Colour(0xff110e0b),

            juce::Colour(0xff352d26), juce::Colour(0xff42382f),
            juce::Colour(0xff52453a), juce::Colour(0xfff6ead8),
            juce::Colour(0xffbda993),
            juce::Colour(0xff5a3d1c), juce::Colour(0xffffcc73), juce::Colour(0xffc98f3a),

            juce::Colour(0xff110e0c), juce::Colour(0xff423830), juce::Colour(0xff0b0907),
            juce::Colour(0xfffbe3a7), juce::Colour(0xfff0c878), juce::Colour(0xffc58e42),
            0.48f, false,

            juce::Colour(0xff221912), juce::Colour(0xff524030),
            juce::Colour(0xffc02a22),
            juce::Colour(0xff18120d), juce::Colour(0xff5a4838),
            juce::Colour(0x46221000),
            juce::Colour(0xffdc2e26),
            juce::Colour(0xff451812), juce::Colour(0xff1b0907),
            juce::Colour(0xffff5228), juce::Colour(0xaaff5518),

            juce::Colour(0xffefe1ca),
            juce::Colour(0xffc2b19b), juce::Colour(0xffefe0c8),
            juce::Colour(0xffe8775a), juce::Colour(0xffef7a5c),

            { juce::Colour(0xfff5d48a), juce::Colour(0xff3b3129), juce::Colour(0xffd4422a) }
        },

        // C: Midnight Phosphor (Stealth dark-mode mastering / night Ableton session)
        {
            "Midnight Phosphor", "MIDNIGHT",
            juce::Colour(0xff14171c), juce::Colour(0xff0c0e12),
            juce::Colour(0xff0b0d10), juce::Colour(0xff232832),
            juce::Colour(0xff090b0e),

            juce::Colour(0xff1e232b), juce::Colour(0xff282f3a),
            juce::Colour(0xff343d4b), juce::Colour(0xffe6f0fa),
            juce::Colour(0xff8c9cb0),
            juce::Colour(0xff143d4c), juce::Colour(0xff6ef0ff), juce::Colour(0xff38b8d6),

            juce::Colour(0xff07090b), juce::Colour(0xff2e3540), juce::Colour(0xff050608),
            juce::Colour(0xff202630), juce::Colour(0xff171b22), juce::Colour(0xff0e1116),
            0.55f, true,

            juce::Colour(0xffdcecf8), juce::Colour(0xff8299b0),
            juce::Colour(0xffff3b52),
            juce::Colour(0xfff2f7fc), juce::Colour(0xffffffff),
            juce::Colour(0x66000000),
            juce::Colour(0xffff3f58),
            juce::Colour(0xff3f1018), juce::Colour(0xff170609),
            juce::Colour(0xffff3650), juce::Colour(0xbbff2244),

            juce::Colour(0xffdfeefc),
            juce::Colour(0xff92a5b8), juce::Colour(0xffd8eefc),
            juce::Colour(0xffff5268), juce::Colour(0xffff556a),

            { juce::Colour(0xff1a2029), juce::Colour(0xff72e6ff), juce::Colour(0xffff3b52) }
        }
    }};

    const int idx = std::clamp(static_cast<int>(id), 0, static_cast<int>(kPalettes.size()) - 1);
    return kPalettes[static_cast<size_t>(idx)];
}

} // namespace dl_analogue
