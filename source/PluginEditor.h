#pragma once

#include "PluginProcessor.h"
#include "ui/AnalogVuMeterComponent.h"
#include "ui/ConsoleLookAndFeel.h"
#include "ui/PlatformPin.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace dl_analogue {

class DLAnalogueAudioProcessorEditor : public juce::AudioProcessorEditor,
                                       private juce::Timer {
public:
    explicit DLAnalogueAudioProcessorEditor(DLAnalogueAudioProcessor& processor);
    ~DLAnalogueAudioProcessorEditor() override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;
    void mouseEnter(const juce::MouseEvent& e) override;
    void mouseExit(const juce::MouseEvent& e) override;
    void mouseMove(const juce::MouseEvent& e) override;

private:
    void timerCallback() override;
    void pollParameterAndStateChanges();
    void applyMeterModeLabel(int modeIndex);
    void applyPeakHoldVisibility(int peakHoldIndex);

    void applyPalette(PaletteId id);
    void applyCollapsedState(bool collapsed, bool adjustWindowHeight);
    void cyclePalette();
    void toggleCollapsed();
    void togglePinned();
    void showContextMenu(juce::Point<int> screenPos);
    void updateHoverControlsVisibility();

    static juce::String formatVuDb(float db, bool hasValue);
    void drawCornerScrew(juce::Graphics& g, float cx, float cy, float r, juce::Colour baseCol) const;

    DLAnalogueAudioProcessor& processor_;
    ConsoleLookAndFeel lookAndFeel_;
    PlatformWindowPin windowPin_;

    // Top console utility bar controls
    juce::ComboBox modeBox_;
    juce::ComboBox lineUpBox_;
    juce::ComboBox refBox_;
    juce::ComboBox routingBox_;

    ConsoleIconButton paletteButton_{"Palette", ConsoleIconButton::IconKind::Palette};
    ConsoleIconButton collapseButton_{"Meters Only", ConsoleIconButton::IconKind::Collapse};
    ConsoleIconButton pinButton_{"Pin On Top", ConsoleIconButton::IconKind::Pin};

    // Floating hover overlay buttons visible only in Collapsed (Meters-Only) mode on mouse hover
    ConsoleIconButton floatPaletteButton_{"Palette", ConsoleIconButton::IconKind::Palette};
    ConsoleIconButton floatExpandButton_{"Show Controls", ConsoleIconButton::IconKind::Expand};
    ConsoleIconButton floatPinButton_{"Pin On Top", ConsoleIconButton::IconKind::Pin};

    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> modeAttachment_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> lineUpAttachment_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> refAttachment_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> routingAttachment_;

    // Stereo analog meters
    AnalogVuMeterComponent leftMeter_;
    AnalogVuMeterComponent rightMeter_;

    // Clickable reset areas for bottom max readouts
    juce::Rectangle<int> leftMaxHitArea_;
    juce::Rectangle<int> rightMaxHitArea_;

    // Cached layout rectangles for paint()
    juce::Rectangle<int> topBarRect_;
    juce::Rectangle<int> leftHeaderRect_;
    juce::Rectangle<int> rightHeaderRect_;
    juce::Rectangle<int> leftReadoutRect_;
    juce::Rectangle<int> rightReadoutRect_;

    // Smoothed numeric readout state (updated ~18 Hz for crisp, non-jittery digits)
    PaletteId paletteId_ = PaletteId::ConsoleSlate;
    bool collapsed_ = false;
    bool pinned_ = false;
    bool mouseInside_ = false;
    int readoutFrameCounter_ = 0;

    // Last-seen values, polled on the message thread by the 60 Hz timer.
    // (No APVTS listeners: those can fire on the audio thread during automation.)
    int lastMeterMode_ = -1;
    int lastPeakHold_ = -1;
    int lastRouting_ = -1;

    juce::String leftCurrentText_{"-inf"};
    juce::String leftMaxText_{"---"};
    juce::String rightCurrentText_{"-inf"};
    juce::String rightMaxText_{"---"};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DLAnalogueAudioProcessorEditor)
};

} // namespace dl_analogue
