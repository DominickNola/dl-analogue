#pragma once

#include "MeterPalettes.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace dl_analogue {

class ConsoleLookAndFeel : public juce::LookAndFeel_V4 {
public:
    void setPalette(PaletteId id) {
        paletteId_ = id;
        const auto& p = getPalette(id);
        setColour(juce::PopupMenu::backgroundColourId, p.topBarBg.brighter(0.08f));
        setColour(juce::PopupMenu::textColourId, p.pillText);
        setColour(juce::PopupMenu::highlightedBackgroundColourId, p.pillBgHover);
        setColour(juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
    }

    void drawComboBox(juce::Graphics& g, int width, int height, bool isButtonDown,
                      int /*buttonX*/, int /*buttonY*/, int /*buttonW*/, int /*buttonH*/,
                      juce::ComboBox& box) override {
        const auto& p = getPalette(paletteId_);
        const auto bounds = juce::Rectangle<float>(0.5f, 0.5f, width - 1.0f, height - 1.0f);
        const float radius = std::min(5.0f, height * 0.2f);

        auto bg = (isButtonDown || box.isMouseOver()) ? p.pillBgHover : p.pillBg;
        juce::ColourGradient grad(bg.brighter(0.07f), 0.0f, 0.0f,
                                  bg.darker(0.10f), 0.0f, static_cast<float>(height), false);
        g.setGradientFill(grad);
        g.fillRoundedRectangle(bounds, radius);

        g.setColour(p.pillBorder.withAlpha(0.75f));
        g.drawRoundedRectangle(bounds, radius, 1.0f);

        // Subtle SSL-style bottom-right corner caret triangle
        const float triSize = std::clamp(height * 0.22f, 4.5f, 7.0f);
        const float pad = std::clamp(height * 0.16f, 3.5f, 6.0f);
        juce::Path caret;
        caret.addTriangle(width - pad - triSize, height - pad,
                          width - pad, height - pad,
                          width - pad, height - pad - triSize);
        g.setColour(p.pillText.withAlpha(0.65f));
        g.fillPath(caret);
    }

    juce::Font getComboBoxFont(juce::ComboBox& box) override {
        const float fontSize = std::clamp(box.getHeight() * 0.48f, 10.5f, 16.0f);
        return juce::Font(juce::FontOptions(fontSize, juce::Font::plain));
    }

    void positionComboBoxText(juce::ComboBox& box, juce::Label& label) override {
        const auto& p = getPalette(paletteId_);
        label.setBounds(6, 1, box.getWidth() - 16, box.getHeight() - 2);
        label.setJustificationType(juce::Justification::centred);
        label.setColour(juce::Label::textColourId, p.pillText);
        label.setFont(getComboBoxFont(box));
    }

    void drawPopupMenuBackground(juce::Graphics& g, int width, int height) override {
        const auto& p = getPalette(paletteId_);
        g.fillAll(p.topBarBg.brighter(0.06f));
        g.setColour(p.pillBorder);
        g.drawRect(0, 0, width, height, 1);
    }

private:
    PaletteId paletteId_ = PaletteId::ConsoleSlate;
};

/**
 * Crisp vector icon toggle button for the top bar (Palette, Collapse, Pin).
 */
class ConsoleIconButton : public juce::Button {
public:
    enum class IconKind { Palette, Collapse, Expand, Pin };

    ConsoleIconButton(const juce::String& name, IconKind kind)
        : juce::Button(name), kind_(kind) {
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    void setIconKind(IconKind kind) {
        if (kind_ != kind) {
            kind_ = kind;
            repaint();
        }
    }

    void setPalette(PaletteId id) {
        paletteId_ = id;
        repaint();
    }

    void setTranslucentFloating(bool floating) {
        floating_ = floating;
        repaint();
    }

    void paintButton(juce::Graphics& g, bool shouldDrawButtonAsHighlighted,
                     bool shouldDrawButtonAsDown) override {
        const auto& p = getPalette(paletteId_);
        const auto bounds = getLocalBounds().toFloat().reduced(0.5f);
        const float radius = std::min(5.0f, bounds.getHeight() * 0.22f);
        const bool active = getToggleState();

        juce::Colour bg = p.pillBg;
        juce::Colour border = p.pillBorder.withAlpha(0.75f);
        juce::Colour iconCol = p.pillText;

        if (active && kind_ == IconKind::Pin) {
            bg = p.pinActiveBg;
            border = p.pinActiveBorder;
            iconCol = p.pinActiveIcon;
        } else if (shouldDrawButtonAsDown || shouldDrawButtonAsHighlighted) {
            bg = p.pillBgHover;
        }

        if (floating_) {
            bg = bg.withAlpha(shouldDrawButtonAsHighlighted ? 0.92f : 0.72f);
            border = border.withAlpha(0.85f);
        }

        g.setColour(bg);
        g.fillRoundedRectangle(bounds, radius);
        g.setColour(border);
        g.drawRoundedRectangle(bounds, radius, 1.0f);

        const auto cx = bounds.getCentreX();
        const auto cy = bounds.getCentreY();
        const float s = std::min(bounds.getWidth(), bounds.getHeight()) * 0.28f;

        if (kind_ == IconKind::Palette) {
            // Three overlapping color swatch cards representing the active palette
            const float cw = s * 0.85f;
            const float ch = s * 1.45f;
            const float angles[3] = { -0.32f, 0.0f, 0.34f };
            for (int i = 0; i < 3; ++i) {
                juce::Graphics::ScopedSaveState ss(g);
                g.addTransform(juce::AffineTransform::rotation(angles[i], cx, cy + s * 0.45f));
                juce::Rectangle<float> card(cx - cw * 0.5f, cy - ch * 0.62f, cw, ch);
                g.setColour(p.swatchDots[static_cast<size_t>(i)]);
                g.fillRoundedRectangle(card, 1.6f);
                g.setColour(juce::Colours::black.withAlpha(0.45f));
                g.drawRoundedRectangle(card, 1.6f, 0.8f);
            }
        } else if (kind_ == IconKind::Collapse || kind_ == IconKind::Expand) {
            // Minimalist frame + arrows (collapse hides outer chrome; expand restores it)
            g.setColour(iconCol.withAlpha(0.9f));
            const auto frame = juce::Rectangle<float>(cx - s * 1.05f, cy - s * 0.85f, s * 2.1f, s * 1.7f);
            g.drawRoundedRectangle(frame, 1.8f, 1.35f);

            // Top bar line inside frame
            const float barY = frame.getY() + frame.getHeight() * 0.32f;
            if (kind_ == IconKind::Collapse) {
                // Solid shaded outer chrome being tucked away + inward chevron
                g.fillRect(frame.getX(), frame.getY(), frame.getWidth(), frame.getHeight() * 0.28f);
                juce::Path chev;
                chev.startNewSubPath(cx - s * 0.42f, barY + s * 0.32f);
                chev.lineTo(cx, barY + s * 0.72f);
                chev.lineTo(cx + s * 0.42f, barY + s * 0.32f);
                g.strokePath(chev, juce::PathStrokeType(1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            } else {
                // Outward chevron to restore top bar
                juce::Path chev;
                chev.startNewSubPath(cx - s * 0.42f, cy + s * 0.22f);
                chev.lineTo(cx, cy - s * 0.24f);
                chev.lineTo(cx + s * 0.42f, cy + s * 0.22f);
                g.strokePath(chev, juce::PathStrokeType(1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
        } else if (kind_ == IconKind::Pin) {
            // Tilted classic pushpin icon (rotates upright slightly when pinned)
            juce::Graphics::ScopedSaveState ss(g);
            const float rot = active ? 0.08f : 0.62f;
            g.addTransform(juce::AffineTransform::rotation(rot, cx, cy));
            g.setColour(iconCol);

            // Pin head & body
            juce::Path pin;
            pin.addRoundedRectangle(cx - s * 0.55f, cy - s * 0.95f, s * 1.1f, s * 0.34f, 1.2f);
            pin.addRectangle(cx - s * 0.30f, cy - s * 0.65f, s * 0.60f, s * 0.62f);
            pin.addRoundedRectangle(cx - s * 0.72f, cy - s * 0.05f, s * 1.44f, s * 0.30f, 1.1f);
            g.fillPath(pin);

            // Pin needle point
            juce::Path spike;
            spike.startNewSubPath(cx, cy + s * 0.25f);
            spike.lineTo(cx, cy + s * 1.05f);
            g.strokePath(spike, juce::PathStrokeType(1.6f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
        }
    }

private:
    IconKind kind_;
    PaletteId paletteId_ = PaletteId::ConsoleSlate;
    bool floating_ = false;
};

} // namespace dl_analogue
