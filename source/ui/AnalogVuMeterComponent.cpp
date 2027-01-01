#include "AnalogVuMeterComponent.h"
#include <cmath>

namespace dl_analogue {

namespace {
constexpr float kMinArcAngle = -0.74f; // ~ -42.4 deg from vertical (matches SSL VU sweep)
constexpr float kMaxArcAngle =  0.74f; // ~ +42.4 deg from vertical
}

AnalogVuMeterComponent::AnalogVuMeterComponent() {
    setOpaque(false);
    setBufferedToImage(false);
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

void AnalogVuMeterComponent::setPalette(PaletteId id) {
    if (paletteId_ != id) {
        paletteId_ = id;
        cacheDirty_ = true;
        repaint();
    }
}

void AnalogVuMeterComponent::setModeLabel(const juce::String& label) {
    if (modeLabel_ != label) {
        modeLabel_ = label;
        cacheDirty_ = true;
        repaint();
    }
}

void AnalogVuMeterComponent::setShowPeakNeedle(bool show) {
    if (showPeakNeedle_ != show) {
        showPeakNeedle_ = show;
        repaint();
    }
}

bool AnalogVuMeterComponent::updateMeterState(float needleLinear, float peakNeedleLinear, float overloadLed) {
    // Defensive: never let a non-finite value reach the needle angle maths
    if (!std::isfinite(needleLinear)) needleLinear = 0.0f;
    if (!std::isfinite(peakNeedleLinear)) peakNeedleLinear = 0.0f;
    if (!std::isfinite(overloadLed)) overloadLed = 0.0f;
    const bool changed = std::abs(needleLinear - needleLinear_) > 0.00025f
                      || std::abs(peakNeedleLinear - peakNeedleLinear_) > 0.00025f
                      || std::abs(overloadLed - overloadLed_) > 0.002f;
    if (changed) {
        needleLinear_ = needleLinear;
        peakNeedleLinear_ = peakNeedleLinear;
        overloadLed_ = overloadLed;
        repaint();
    }
    return changed;
}

void AnalogVuMeterComponent::resized() {
    cacheDirty_ = true;
}

void AnalogVuMeterComponent::mouseDown(const juce::MouseEvent& e) {
    if (e.mods.isRightButtonDown() || e.mods.isCtrlDown()) {
        if (onRightClick) {
            onRightClick(e.getScreenPosition());
        }
        return;
    }
    if (onClickResetPeaks) {
        onClickResetPeaks();
    }
}

AnalogVuMeterComponent::DialGeometry AnalogVuMeterComponent::computeGeometry(juce::Rectangle<float> bounds) const noexcept {
    DialGeometry g;
    g.outerRect = bounds.reduced(1.0f);
    const float bezel = std::clamp(std::min(bounds.getWidth(), bounds.getHeight()) * 0.036f, 4.0f, 11.0f);
    g.glassRect = g.outerRect.reduced(bezel);

    // Pivot sits cleanly below the bottom glass bezel, matching SSL VU meter sweep proportions
    const float w = g.glassRect.getWidth();
    const float h = g.glassRect.getHeight();
    g.pivot = { g.glassRect.getCentreX(), g.glassRect.getBottom() + h * 0.30f };

    // Choose arc radius so the -42.4..+42.4 degree arc stays well framed inside both width and height
    const float maxRadiusByWidth = (w * 0.42f) / std::sin(kMaxArcAngle);
    const float maxRadiusByHeight = h * 0.89f;
    g.arcRadius = std::min(maxRadiusByWidth, maxRadiusByHeight);
    g.needleLength = g.arcRadius * 1.15f;
    g.startAngleRad = kMinArcAngle;
    g.endAngleRad = kMaxArcAngle;

    g.ledRadius = std::clamp(std::min(w, h) * 0.032f, 3.2f, 7.5f);
    g.ledCenter = {
        g.glassRect.getRight() - g.ledRadius * 2.45f,
        g.glassRect.getY() + g.ledRadius * 2.45f
    };
    return g;
}

float AnalogVuMeterComponent::linearToAngleRad(double linearVal, const DialGeometry& geom) const noexcept {
    const double norm = AnalogMeterChannel::linearToNormalizedArc(linearVal);
    return static_cast<float>(geom.startAngleRad + norm * (geom.endAngleRad - geom.startAngleRad));
}

void AnalogVuMeterComponent::rebuildStaticFaceplateCache(float physicalScale) {
    const int w = getWidth();
    const int h = getHeight();
    if (w <= 4 || h <= 4) {
        return;
    }

    const float renderScale = std::clamp(physicalScale, 1.0f, 3.0f);

    cachedFaceplate_ = juce::Image(juce::Image::ARGB,
                                   static_cast<int>(std::ceil(w * renderScale)),
                                   static_cast<int>(std::ceil(h * renderScale)),
                                   true);
    cachedScale_ = renderScale;
    cacheDirty_ = false;

    juce::Graphics g(cachedFaceplate_);
    g.addTransform(juce::AffineTransform::scale(renderScale));

    const auto& p = getPalette(paletteId_);
    const auto geom = computeGeometry(getLocalBounds().toFloat());
    const float cornerR = std::clamp(std::min(w, h) * 0.018f, 2.0f, 5.0f);

    // 1. Outer machined recessed bezel
    g.setColour(p.bezelOuter);
    g.fillRoundedRectangle(geom.outerRect, cornerR);

    // Subtle 3D chamfered inner bevel (top darker, bottom subtle highlight like recessed hardware)
    {
        juce::ColourGradient bevelGrad(p.bezelInnerShadow, 0.0f, geom.outerRect.getY(),
                                       p.bezelInnerHighlight, 0.0f, geom.outerRect.getBottom(), false);
        g.setGradientFill(bevelGrad);
        g.drawRoundedRectangle(geom.outerRect.reduced(1.2f), cornerR, 2.0f);
    }

    // 2. Backlit dial face inside glass rect
    {
        juce::Graphics::ScopedSaveState clipState(g);
        g.reduceClipRegion(geom.glassRect.toNearestInt());

        const auto dialCentre = juce::Point<float>(geom.glassRect.getCentreX(),
                                                   geom.glassRect.getY() + geom.glassRect.getHeight() * 0.42f);
        const float glowRadius = std::max(geom.glassRect.getWidth(), geom.glassRect.getHeight()) * 0.72f;
        juce::ColourGradient dialGrad(p.dialCenter, dialCentre.x, dialCentre.y,
                                      p.dialEdge, dialCentre.x + glowRadius, dialCentre.y + glowRadius * 0.75f,
                                      true);
        dialGrad.addColour(0.55, p.dialMid);
        g.setGradientFill(dialGrad);
        g.fillRect(geom.glassRect);

        // Soft top-bulb incandescent hotspot (especially iconic on Warm Tungsten and Slate)
        const float lampRadius = geom.glassRect.getWidth() * 0.48f;
        juce::Colour lampCol = p.isDarkDial ? juce::Colour(0x1680b8ff) : juce::Colour(0x36fff8e0);
        juce::ColourGradient lampGrad(lampCol, geom.glassRect.getCentreX(), geom.glassRect.getY() + 2.0f,
                                      lampCol.withAlpha(0.0f), geom.glassRect.getCentreX(), geom.glassRect.getY() + lampRadius,
                                      true);
        g.setGradientFill(lampGrad);
        g.fillRect(geom.glassRect);

        // 3. Recessed 4-edge glass shadow vignette (sells real physical depth!)
        const float shadowTop = geom.glassRect.getHeight() * 0.14f;
        const float shadowSide = geom.glassRect.getWidth() * 0.085f;
        const float shadowBot = geom.glassRect.getHeight() * 0.11f;
        const float va = p.dialVignetteAlpha;

        g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(va), 0.0f, geom.glassRect.getY(),
                                               juce::Colours::transparentBlack, 0.0f, geom.glassRect.getY() + shadowTop, false));
        g.fillRect(geom.glassRect.withHeight(shadowTop));

        g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(va * 0.80f), 0.0f, geom.glassRect.getBottom(),
                                               juce::Colours::transparentBlack, 0.0f, geom.glassRect.getBottom() - shadowBot, false));
        g.fillRect(geom.glassRect.withTop(geom.glassRect.getBottom() - shadowBot));

        g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(va * 0.78f), geom.glassRect.getX(), 0.0f,
                                               juce::Colours::transparentBlack, geom.glassRect.getX() + shadowSide, 0.0f, false));
        g.fillRect(geom.glassRect.withWidth(shadowSide));

        g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(va * 0.78f), geom.glassRect.getRight(), 0.0f,
                                               juce::Colours::transparentBlack, geom.glassRect.getRight() - shadowSide, 0.0f, false));
        g.fillRect(geom.glassRect.withLeft(geom.glassRect.getRight() - shadowSide));

        // 4. VU Scale Arc & Red Overload Band (0 to +3 VU)
        const float strokeScale = std::clamp(geom.arcRadius / 150.0f, 0.65f, 1.8f);
        const float zeroVuAngle = linearToAngleRad(1.0, geom);
        const float plus3Angle = linearToAngleRad(AnalogMeterChannel::kPlus3VuLinear, geom);

        // Main black/light arc from -inf (0%) to 0 VU (100%)
        juce::Path mainArc;
        mainArc.addCentredArc(geom.pivot.x, geom.pivot.y, geom.arcRadius, geom.arcRadius,
                              0.0f, geom.startAngleRad, zeroVuAngle, true);
        g.setColour(p.scaleInk);
        g.strokePath(mainArc, juce::PathStrokeType(1.6f * strokeScale));

        // Thick red overload band from 0 VU to +3 VU
        const float redBandThickness = std::clamp(geom.arcRadius * 0.088f, 5.0f, 16.0f);
        const float redArcR = geom.arcRadius - redBandThickness * 0.35f;
        juce::Path redArc;
        redArc.addCentredArc(geom.pivot.x, geom.pivot.y, redArcR, redArcR,
                             0.0f, zeroVuAngle, plus3Angle, true);
        g.setColour(p.redZone);
        g.strokePath(redArc, juce::PathStrokeType(redBandThickness, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));

        // Helper to compute point on arc from angle (0 = straight up)
        auto arcPoint = [&](float angleRad, float radius) -> juce::Point<float> {
            return { geom.pivot.x + std::sin(angleRad) * radius,
                     geom.pivot.y - std::cos(angleRad) * radius };
        };

        // 5. Upper VU dB ticks & numbers (-20, 10, 7, 5, 3, 2, 1, 0, +1, +2, +3)
        struct VuMark { double db; const char* text; bool isMajor; bool isRed; };
        constexpr VuMark vuMarks[] = {
            { -20.0, "20", true,  false },
            { -10.0, "10", true,  false },
            {  -7.0, "7",  true,  false },
            {  -6.0, "",   false, false },
            {  -5.0, "5",  true,  false },
            {  -4.0, "",   false, false },
            {  -3.0, "3",  true,  false },
            {  -2.0, "2",  true,  false },
            {  -1.0, "1",  true,  false },
            {   0.0, "0",  true,  false },
            {   0.5, "",   false, true  },
            {   1.0, "1",  true,  true  },
            {   1.5, "",   false, true  },
            {   2.0, "2",  true,  true  },
            {   3.0, "3",  true,  true  }
        };

        const float numFontSize = std::clamp(geom.arcRadius * 0.115f, 8.5f, 18.0f);
        const juce::Font numFont(juce::FontOptions(numFontSize, juce::Font::plain));
        g.setFont(numFont);

        for (const auto& m : vuMarks) {
            const double lin = std::pow(10.0, m.db / 20.0);
            const float ang = linearToAngleRad(lin, geom);
            const float tickInner = geom.arcRadius;
            const float tickOuter = geom.arcRadius + (m.isMajor ? geom.arcRadius * 0.135f : geom.arcRadius * 0.072f);

            g.setColour(m.isRed ? p.redZone : p.scaleInk);
            g.drawLine(juce::Line<float>(arcPoint(ang, tickInner), arcPoint(ang, tickOuter)),
                       (m.isMajor ? 1.55f : 1.1f) * strokeScale);

            if (m.text[0] != '\0') {
                const float labelR = geom.arcRadius + geom.arcRadius * 0.225f;
                const auto pt = arcPoint(ang, labelR);
                const float boxW = numFontSize * 2.2f;
                const float boxH = numFontSize * 1.2f;
                g.drawText(m.text,
                           juce::Rectangle<float>(pt.x - boxW * 0.5f, pt.y - boxH * 0.5f, boxW, boxH),
                           juce::Justification::centred, false);
            }
        }

        // Far-left "-" and far-right "+" polarity/overload signs
        const float signFontSize = std::clamp(geom.arcRadius * 0.19f, 12.0f, 26.0f);
        g.setFont(juce::Font(juce::FontOptions(signFontSize, juce::Font::bold)));
        {
            const auto minusPos = juce::Point<float>(geom.glassRect.getX() + geom.glassRect.getWidth() * 0.085f,
                                                     geom.glassRect.getBottom() - geom.glassRect.getHeight() * 0.21f);
            g.setColour(p.scaleInk);
            g.drawText(juce::String::charToString(0x2013), // en-dash minus
                       juce::Rectangle<float>(minusPos.x - 14.0f, minusPos.y - 14.0f, 28.0f, 28.0f),
                       juce::Justification::centred, false);

            const auto plusPos = juce::Point<float>(geom.glassRect.getRight() - geom.glassRect.getWidth() * 0.085f,
                                                    geom.glassRect.getBottom() - geom.glassRect.getHeight() * 0.21f);
            g.setColour(p.redZone);
            g.drawText("+",
                       juce::Rectangle<float>(plusPos.x - 14.0f, plusPos.y - 14.0f, 28.0f, 28.0f),
                       juce::Justification::centred, false);
        }

        // 6. Lower Percentage Modulation Scale (0, 20, 40, 60, 80, 100% + intermediate dots)
        const float pctFontSize = std::clamp(geom.arcRadius * 0.072f, 6.5f, 12.0f);
        g.setFont(juce::Font(juce::FontOptions(pctFontSize, juce::Font::plain)));
        g.setColour(p.scaleSubtleInk);

        for (int pct = 0; pct <= 100; pct += 10) {
            const double lin = static_cast<double>(pct) / 100.0;
            const float ang = linearToAngleRad(lin, geom);
            const auto dotPt = arcPoint(ang, geom.arcRadius - geom.arcRadius * 0.048f);
            const float dotR = (pct % 20 == 0) ? 1.55f * strokeScale : 1.05f * strokeScale;
            g.fillEllipse(dotPt.x - dotR, dotPt.y - dotR, dotR * 2.0f, dotR * 2.0f);

            if (pct % 20 == 0) {
                const auto lblPt = arcPoint(ang, geom.arcRadius - geom.arcRadius * 0.125f);
                const float bw = pctFontSize * 2.6f;
                const float bh = pctFontSize * 1.3f;
                g.drawText(juce::String(pct),
                           juce::Rectangle<float>(lblPt.x - bw * 0.5f, lblPt.y - bh * 0.5f, bw, bh),
                           juce::Justification::centred, false);
            }
        }

        // 7. Brand & Mode Typography ("DL Analogue" + "VU" / "PPM")
        const float brandSize = std::clamp(geom.glassRect.getHeight() * 0.095f, 8.5f, 17.0f);
        g.setFont(juce::Font(juce::FontOptions(brandSize, juce::Font::bold)));
        g.setColour(p.scaleInk.withAlpha(0.88f));
        g.drawText("DL Analogue",
                   juce::Rectangle<float>(geom.glassRect.getX(),
                                          geom.glassRect.getY() + geom.glassRect.getHeight() * 0.59f,
                                          geom.glassRect.getWidth(), brandSize * 1.35f),
                   juce::Justification::centred, false);

        const float modeSize = std::clamp(geom.glassRect.getHeight() * 0.125f, 10.0f, 22.0f);
        g.setFont(juce::Font(juce::FontOptions(modeSize, juce::Font::plain)));
        g.setColour(p.scaleSubtleInk.withAlpha(0.9f));
        g.drawText(modeLabel_,
                   juce::Rectangle<float>(geom.glassRect.getX(),
                                          geom.glassRect.getY() + geom.glassRect.getHeight() * 0.72f,
                                          geom.glassRect.getWidth(), modeSize * 1.3f),
                   juce::Justification::centred, false);
    }

    // Crisp dark hairline around glass opening
    g.setColour(juce::Colours::black.withAlpha(0.75f));
    g.drawRect(geom.glassRect, 1.0f);
}

void AnalogVuMeterComponent::paint(juce::Graphics& g) {
    if (getWidth() <= 4 || getHeight() <= 4) {
        return;
    }

    // Physical pixel scale straight from the render context. Never dereference
    // Displays::getDisplayForRect(): it returns nullptr during display
    // reconfiguration, sleep/wake or when the window is off-screen.
    float currentScale = g.getInternalContext().getPhysicalPixelScaleFactor();
    if (!std::isfinite(currentScale) || currentScale <= 0.0f) {
        currentScale = 1.0f;
    }
    const float clampedScale = std::clamp(currentScale, 1.0f, 3.0f);
    if (cacheDirty_ || cachedFaceplate_.isNull() || std::abs(clampedScale - cachedScale_) > 0.05f) {
        rebuildStaticFaceplateCache(clampedScale);
    }

    // 1. Blit pre-rendered HiDPI static faceplate (near-zero CPU)
    g.drawImage(cachedFaceplate_, getLocalBounds().toFloat(),
                juce::RectanglePlacement::stretchToFit, false);

    const auto& p = getPalette(paletteId_);
    const auto geom = computeGeometry(getLocalBounds().toFloat());

    // Clip all dynamic elements cleanly to the recessed glass aperture
    juce::Graphics::ScopedSaveState clipState(g);
    g.reduceClipRegion(geom.glassRect.toNearestInt());

    // 2. Top-Right Recessed Peak / Overload LED
    {
        const auto c = geom.ledCenter;
        const float r = geom.ledRadius;

        // Recessed chrome/dark bezel ring
        g.setColour(p.ledUnlitRim);
        g.fillEllipse(c.x - r * 1.25f, c.y - r * 1.25f, r * 2.5f, r * 2.5f);

        // Unlit dark ruby glass jewel
        juce::ColourGradient jewelGrad(p.ledUnlitCenter.brighter(0.25f), c.x - r * 0.35f, c.y - r * 0.35f,
                                       p.ledUnlitRim, c.x + r, c.y + r, true);
        g.setGradientFill(jewelGrad);
        g.fillEllipse(c.x - r, c.y - r, r * 2.0f, r * 2.0f);

        // Active incandescent overload bloom
        if (overloadLed_ > 0.01f) {
            const float intensity = std::clamp(overloadLed_, 0.0f, 1.0f);
            const float haloR = r * (2.6f + 1.4f * intensity);
            juce::ColourGradient bloom(p.ledLitGlow.withAlpha(0.75f * intensity), c.x, c.y,
                                       p.ledLitGlow.withAlpha(0.0f), c.x + haloR, c.y, true);
            g.setGradientFill(bloom);
            g.fillEllipse(c.x - haloR, c.y - haloR, haloR * 2.0f, haloR * 2.0f);

            juce::ColourGradient litCore(juce::Colours::white.interpolatedWith(p.ledLitCore, 0.35f).withAlpha(intensity),
                                         c.x - r * 0.25f, c.y - r * 0.25f,
                                         p.ledLitCore.withAlpha(intensity), c.x + r, c.y + r, true);
            g.setGradientFill(litCore);
            g.fillEllipse(c.x - r * 0.95f, c.y - r * 0.95f, r * 1.9f, r * 1.9f);
        }

        // Tiny curved glass specular highlight on LED dome
        g.setColour(juce::Colours::white.withAlpha(0.32f));
        g.fillEllipse(c.x - r * 0.45f, c.y - r * 0.52f, r * 0.42f, r * 0.30f);
    }

    auto drawTaperedNeedle = [&](float angleRad, float baseHalfW, float tipHalfW, float length,
                                 juce::Colour colour, juce::Point<float> offset) {
        const float sinA = std::sin(angleRad);
        const float cosA = std::cos(angleRad);
        const float px = geom.pivot.x + offset.x;
        const float py = geom.pivot.y + offset.y;

        // Perpendicular unit vector
        const float nx = cosA;
        const float ny = sinA;

        // Start slightly above pivot (still below bottom glass edge) to tip
        const float startR = length * 0.16f;
        const float bx = px + sinA * startR;
        const float by = py - cosA * startR;
        const float tx = px + sinA * length;
        const float ty = py - cosA * length;

        juce::Path poly;
        poly.startNewSubPath(bx - nx * baseHalfW, by - ny * baseHalfW);
        poly.lineTo(tx - nx * tipHalfW, ty - ny * tipHalfW);
        poly.lineTo(tx + nx * tipHalfW, ty + ny * tipHalfW);
        poly.lineTo(bx + nx * baseHalfW, by + ny * baseHalfW);
        poly.closeSubPath();

        g.setColour(colour);
        g.fillPath(poly);
    };

    const float needleScale = std::clamp(geom.arcRadius / 150.0f, 0.65f, 1.85f);

    // 3. Secondary thin red Peak-Hold needle (SSL dual-needle signature!)
    if (showPeakNeedle_ && peakNeedleLinear_ > 0.005f) {
        const float peakAngle = linearToAngleRad(peakNeedleLinear_, geom);
        drawTaperedNeedle(peakAngle, 1.25f * needleScale, 0.55f * needleScale,
                          geom.needleLength * 0.99f, p.needleShadow.withAlpha(0.22f),
                          { 2.0f * needleScale, 2.2f * needleScale });
        drawTaperedNeedle(peakAngle, 1.20f * needleScale, 0.55f * needleScale,
                          geom.needleLength * 0.99f, p.peakNeedle, { 0.0f, 0.0f });
    }

    // 4. Primary tapered VU needle + realistic soft drop shadow on dial face
    {
        const float vuAngle = linearToAngleRad(needleLinear_, geom);
        const float baseW = 2.35f * needleScale;
        const float tipW = 0.72f * needleScale;

        // Cast shadow offset down-right onto dial face (gives immediate 3D physical depth)
        drawTaperedNeedle(vuAngle, baseW * 1.15f, tipW * 1.25f,
                          geom.needleLength, p.needleShadow,
                          { 3.0f * needleScale, 3.2f * needleScale });

        // Solid needle body
        drawTaperedNeedle(vuAngle, baseW, tipW,
                          geom.needleLength, p.vuNeedle, { 0.0f, 0.0f });

        // Subtle metallic edge highlight along needle spine
        drawTaperedNeedle(vuAngle, baseW * 0.25f, tipW * 0.25f,
                          geom.needleLength * 0.96f, p.vuNeedleHighlight.withAlpha(0.32f),
                          { -0.45f * needleScale, 0.0f });
    }

    // Subtle glass sheen diagonal across top-left corner
    {
        juce::ColourGradient sheen(juce::Colours::white.withAlpha(p.isDarkDial ? 0.045f : 0.09f),
                                   geom.glassRect.getX(), geom.glassRect.getY(),
                                   juce::Colours::transparentWhite,
                                   geom.glassRect.getX() + geom.glassRect.getWidth() * 0.45f,
                                   geom.glassRect.getY() + geom.glassRect.getHeight() * 0.55f,
                                   false);
        g.setGradientFill(sheen);
        g.fillRect(geom.glassRect);
    }
}

} // namespace dl_analogue
