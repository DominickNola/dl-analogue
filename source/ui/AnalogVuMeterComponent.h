#pragma once

#include "../dsp/AnalogMeterPhysics.h"
#include "MeterPalettes.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

namespace dl_analogue {

/**
 * High-FPS hardware-modeled analog VU/PPM meter window.
 *
 * Performance architecture:
 *   - The static beveled metal frame, backlit dial gradient, recessed glass shadow vignette,
 *     ANSI C16.5 / SSL arc scales, ticks, and "DL Analogue" markings are pre-rendered into an
 *     offscreen HiDPI juce::Image cache (rebuilt only on resize, DPI change, palette change,
 *     or mode change).
 *   - Per-frame paint() blits the cached faceplate and draws ONLY:
 *       1) Recessed top-right Peak LED (+ incandescent bloom when lit)
 *       2) Secondary thin red Peak-Hold needle
 *       3) Primary tapered VU needle + soft offset drop shadow
 */
class AnalogVuMeterComponent : public juce::Component {
public:
    AnalogVuMeterComponent();

    void setPalette(PaletteId id);
    void setModeLabel(const juce::String& label);
    void setShowPeakNeedle(bool show);

    // Returns true if visual state changed enough to warrant a repaint
    bool updateMeterState(float needleLinear, float peakNeedleLinear, float overloadLed);

    std::function<void()> onClickResetPeaks;
    std::function<void(juce::Point<int>)> onRightClick;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override;

private:
    struct DialGeometry {
        juce::Rectangle<float> outerRect;
        juce::Rectangle<float> glassRect;
        juce::Point<float> pivot;
        float arcRadius = 100.0f;
        float needleLength = 110.0f;
        float startAngleRad = -0.74f; // radians relative to straight up (0 = 12 o'clock)
        float endAngleRad = 0.74f;
        juce::Point<float> ledCenter;
        float ledRadius = 5.0f;
    };

    DialGeometry computeGeometry(juce::Rectangle<float> bounds) const noexcept;
    float linearToAngleRad(double linearVal, const DialGeometry& geom) const noexcept;
    void rebuildStaticFaceplateCache(float physicalScale);

    PaletteId paletteId_ = PaletteId::ConsoleSlate;
    juce::String modeLabel_ = "VU";
    bool showPeakNeedle_ = true;

    float needleLinear_ = 0.0f;
    float peakNeedleLinear_ = 0.0f;
    float overloadLed_ = 0.0f;

    juce::Image cachedFaceplate_;
    float cachedScale_ = 0.0f;
    bool cacheDirty_ = true;
};

} // namespace dl_analogue
