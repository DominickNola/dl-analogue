#include "PluginEditor.h"
#include <cmath>

namespace dl_analogue {

DLAnalogueAudioProcessorEditor::DLAnalogueAudioProcessorEditor(DLAnalogueAudioProcessor& p)
    : AudioProcessorEditor(&p), processor_(p) {
    setLookAndFeel(&lookAndFeel_);

    auto& apvts = processor_.getAPVTS();

    auto configureCombo = [this](juce::ComboBox& box, const juce::StringArray& items) {
        box.addItemList(items, 1);
        box.setJustificationType(juce::Justification::centred);
        box.setLookAndFeel(&lookAndFeel_);
        addAndMakeVisible(box);
    };

    configureCombo(modeBox_, {"VU", "VU Fast", "PPM"});
    configureCombo(lineUpBox_, {"LineUp  +4 dBu", "LineUp  0 dBu", "LineUp  +6 dBu", "LineUp  -10 dBV"});
    configureCombo(refBox_, {"Ref  -20.0 dBFS", "Ref  -18.0 dBFS", "Ref  -16.0 dBFS",
                             "Ref  -14.0 dBFS", "Ref  -12.0 dBFS", "Ref  -10.0 dBFS",
                             "Ref  -9.0 dBFS", "Ref  -8.0 dBFS", "Ref  -6.0 dBFS"});
    configureCombo(routingBox_, {"Stereo", "Mid / Side", "Mono"});

    modeAttachment_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(apvts, "meter_mode", modeBox_);
    lineUpAttachment_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(apvts, "lineup", lineUpBox_);
    refAttachment_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(apvts, "ref_dbfs", refBox_);
    routingAttachment_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(apvts, "routing", routingBox_);

    // Top bar icon buttons
    paletteButton_.setTooltip("Cycle Palette (Console Slate / Warm Tungsten / Midnight Phosphor)");
    paletteButton_.onClick = [this]() { cyclePalette(); };
    addAndMakeVisible(paletteButton_);

    collapseButton_.setTooltip("Collapse to Meters Only (double-click bezel to restore)");
    collapseButton_.onClick = [this]() { toggleCollapsed(); };
    addAndMakeVisible(collapseButton_);

    pinButton_.setTooltip("Pin Always on Top");
    pinButton_.setClickingTogglesState(false);
    pinButton_.onClick = [this]() { togglePinned(); };
    addAndMakeVisible(pinButton_);

    // Stereo analog meter windows
    auto resetAction = [this]() { processor_.getMeterEngine().requestPeakReset(); };
    auto ctxAction = [this](juce::Point<int> pos) { showContextMenu(pos); };

    leftMeter_.onClickResetPeaks = resetAction;
    leftMeter_.onRightClick = ctxAction;
    rightMeter_.onClickResetPeaks = resetAction;
    rightMeter_.onRightClick = ctxAction;
    addAndMakeVisible(leftMeter_);
    addAndMakeVisible(rightMeter_);

    // Floating hover overlay controls (used in Collapsed / Meters-Only mode)
    floatPaletteButton_.setTranslucentFloating(true);
    floatPaletteButton_.setTooltip("Cycle Palette");
    floatPaletteButton_.onClick = [this]() { cyclePalette(); };
    addChildComponent(floatPaletteButton_);

    floatExpandButton_.setTranslucentFloating(true);
    floatExpandButton_.setTooltip("Show Controls");
    floatExpandButton_.onClick = [this]() { toggleCollapsed(); };
    addChildComponent(floatExpandButton_);

    floatPinButton_.setTranslucentFloating(true);
    floatPinButton_.setTooltip("Pin Always on Top");
    floatPinButton_.onClick = [this]() { togglePinned(); };
    addChildComponent(floatPinButton_);

    // Listen to parameter changes
    apvts.addParameterListener("palette", this);
    apvts.addParameterListener("collapsed", this);
    apvts.addParameterListener("meter_mode", this);
    apvts.addParameterListener("peak_hold", this);
    apvts.addParameterListener("routing", this);

    // Initialize UI state from APVTS
    const auto initPalette = static_cast<PaletteId>(static_cast<int>(apvts.getRawParameterValue("palette")->load()));
    const bool initCollapsed = apvts.getRawParameterValue("collapsed")->load() > 0.5f;
    const auto initMode = static_cast<MeterMode>(static_cast<int>(apvts.getRawParameterValue("meter_mode")->load()));
    const auto initPeakHold = static_cast<PeakHoldMode>(static_cast<int>(apvts.getRawParameterValue("peak_hold")->load()));

    applyPalette(initPalette);
    leftMeter_.setModeLabel(initMode == MeterMode::PPM ? "PPM" : "VU");
    rightMeter_.setModeLabel(initMode == MeterMode::PPM ? "PPM" : "VU");
    leftMeter_.setShowPeakNeedle(initPeakHold != PeakHoldMode::Off);
    rightMeter_.setShowPeakNeedle(initPeakHold != PeakHoldMode::Off);

    // Resizable freely from compact pinned strip up to large studio meter bridge
    setResizable(true, true);
    setResizeLimits(320, 128, 1800, 1100);

    const int w = std::clamp(processor_.getSavedEditorWidth(), 320, 1800);
    const int h = std::clamp(processor_.getSavedEditorHeight(), 128, 1100);
    setSize(w, h);

    // Pin always starts OFF by default ("not always pinned but can be pinned")
    pinned_ = false;
    pinButton_.setToggleState(false, juce::dontSendNotification);
    floatPinButton_.setToggleState(false, juce::dontSendNotification);

    applyCollapsedState(initCollapsed, false);

    // Smooth 60 Hz UI refresh (only repaints dirty regions when needle/LED moves)
    startTimerHz(60);
}

DLAnalogueAudioProcessorEditor::~DLAnalogueAudioProcessorEditor() {
    stopTimer();
    auto& apvts = processor_.getAPVTS();
    apvts.removeParameterListener("palette", this);
    apvts.removeParameterListener("collapsed", this);
    apvts.removeParameterListener("meter_mode", this);
    apvts.removeParameterListener("peak_hold", this);
    apvts.removeParameterListener("routing", this);

    windowPin_.setPinned(this, false);
    setLookAndFeel(nullptr);
}

void DLAnalogueAudioProcessorEditor::parameterChanged(const juce::String& parameterID, float newValue) {
    juce::Component::SafePointer<DLAnalogueAudioProcessorEditor> safeThis(this);
    juce::MessageManager::callAsync([safeThis, parameterID, newValue]() {
        if (safeThis == nullptr) {
            return;
        }
        if (parameterID == "palette") {
            safeThis->applyPalette(static_cast<PaletteId>(static_cast<int>(newValue)));
        } else if (parameterID == "collapsed") {
            safeThis->applyCollapsedState(newValue > 0.5f, false);
        } else if (parameterID == "meter_mode") {
            const auto m = static_cast<MeterMode>(static_cast<int>(newValue));
            const juce::String lbl = (m == MeterMode::PPM) ? "PPM" : "VU";
            safeThis->leftMeter_.setModeLabel(lbl);
            safeThis->rightMeter_.setModeLabel(lbl);
        } else if (parameterID == "peak_hold") {
            const bool show = static_cast<PeakHoldMode>(static_cast<int>(newValue)) != PeakHoldMode::Off;
            safeThis->leftMeter_.setShowPeakNeedle(show);
            safeThis->rightMeter_.setShowPeakNeedle(show);
        } else if (parameterID == "routing") {
            safeThis->repaint();
        }
    });
}

void DLAnalogueAudioProcessorEditor::applyPalette(PaletteId id) {
    paletteId_ = id;
    lookAndFeel_.setPalette(id);
    leftMeter_.setPalette(id);
    rightMeter_.setPalette(id);
    paletteButton_.setPalette(id);
    collapseButton_.setPalette(id);
    pinButton_.setPalette(id);
    floatPaletteButton_.setPalette(id);
    floatExpandButton_.setPalette(id);
    floatPinButton_.setPalette(id);

    const auto& pal = getPalette(id);
    paletteButton_.setTooltip("Palette: " + juce::String(pal.name) + " (click to cycle)");

    modeBox_.repaint();
    lineUpBox_.repaint();
    refBox_.repaint();
    routingBox_.repaint();
    repaint();
}

void DLAnalogueAudioProcessorEditor::cyclePalette() {
    const int next = (static_cast<int>(paletteId_) + 1) % 3;
    if (auto* param = processor_.getAPVTS().getParameter("palette")) {
        param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(next)));
    }
    applyPalette(static_cast<PaletteId>(next));
}

void DLAnalogueAudioProcessorEditor::toggleCollapsed() {
    const bool next = !collapsed_;
    if (auto* param = processor_.getAPVTS().getParameter("collapsed")) {
        param->setValueNotifyingHost(next ? 1.0f : 0.0f);
    }
    applyCollapsedState(next, true);
}

void DLAnalogueAudioProcessorEditor::applyCollapsedState(bool collapsed, bool adjustWindowHeight) {
    collapsed_ = collapsed;

    const bool showOuter = !collapsed_;
    modeBox_.setVisible(showOuter);
    lineUpBox_.setVisible(showOuter);
    refBox_.setVisible(showOuter);
    routingBox_.setVisible(showOuter);
    paletteButton_.setVisible(showOuter);
    collapseButton_.setVisible(showOuter);
    pinButton_.setVisible(showOuter);

    updateHoverControlsVisibility();

    if (adjustWindowHeight) {
        const int curW = getWidth();
        const int curH = getHeight();
        if (collapsed_) {
            // Trim outer chrome height while keeping the dual meters generously proportioned
            const int targetH = std::clamp(static_cast<int>(std::round(curH * 0.62f)), 128, 820);
            setSize(curW, targetH);
        } else {
            const int targetH = std::clamp(static_cast<int>(std::round(curH / 0.62f)), 240, 1100);
            setSize(curW, targetH);
        }
    } else {
        resized();
    }
    repaint();
}

void DLAnalogueAudioProcessorEditor::togglePinned() {
    pinned_ = !pinned_;
    pinButton_.setToggleState(pinned_, juce::dontSendNotification);
    floatPinButton_.setToggleState(pinned_, juce::dontSendNotification);
    windowPin_.setPinned(this, pinned_);
    repaint();
}

void DLAnalogueAudioProcessorEditor::updateHoverControlsVisibility() {
    const bool showFloating = collapsed_ && mouseInside_;
    floatPaletteButton_.setVisible(showFloating);
    floatExpandButton_.setVisible(showFloating);
    floatPinButton_.setVisible(showFloating);
    if (showFloating) {
        floatPaletteButton_.toFront(false);
        floatExpandButton_.toFront(false);
        floatPinButton_.toFront(false);
    }
}

void DLAnalogueAudioProcessorEditor::mouseEnter(const juce::MouseEvent&) {
    mouseInside_ = true;
    updateHoverControlsVisibility();
}

void DLAnalogueAudioProcessorEditor::mouseMove(const juce::MouseEvent&) {
    if (!mouseInside_) {
        mouseInside_ = true;
        updateHoverControlsVisibility();
    }
}

void DLAnalogueAudioProcessorEditor::mouseExit(const juce::MouseEvent& e) {
    if (!getLocalBounds().contains(e.getPosition())) {
        mouseInside_ = false;
        updateHoverControlsVisibility();
    }
}

void DLAnalogueAudioProcessorEditor::mouseDown(const juce::MouseEvent& e) {
    if (e.mods.isRightButtonDown() || e.mods.isCtrlDown()) {
        showContextMenu(e.getScreenPosition());
        return;
    }
    if (!collapsed_ && (leftMaxHitArea_.contains(e.getPosition()) || rightMaxHitArea_.contains(e.getPosition()))) {
        processor_.getMeterEngine().requestPeakReset();
    }
}

void DLAnalogueAudioProcessorEditor::mouseDoubleClick(const juce::MouseEvent& e) {
    // Double-click outer bezel to toggle collapse/expand quickly
    if (!leftMeter_.getBounds().contains(e.getPosition()) &&
        !rightMeter_.getBounds().contains(e.getPosition())) {
        toggleCollapsed();
    }
}

void DLAnalogueAudioProcessorEditor::showContextMenu(juce::Point<int> screenPos) {
    juce::PopupMenu menu;
    menu.setLookAndFeel(&lookAndFeel_);

    auto& apvts = processor_.getAPVTS();
    const int curPeak = static_cast<int>(apvts.getRawParameterValue("peak_hold")->load());

    menu.addItem(1, "Reset Peak / Max Hold");
    menu.addSeparator();
    menu.addItem(10, "Peak Needle: Auto 2s Hold", true, curPeak == 0);
    menu.addItem(11, "Peak Needle: Infinite Hold", true, curPeak == 1);
    menu.addItem(12, "Peak Needle: Off", true, curPeak == 2);
    menu.addSeparator();
    menu.addItem(20, collapsed_ ? "Show Outer Controls" : "Collapse to Meters Only");
    menu.addItem(21, pinned_ ? "Unpin Window" : "Pin Window Always on Top", true, pinned_);

    juce::Component::SafePointer<DLAnalogueAudioProcessorEditor> safeThis(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({screenPos.x, screenPos.y, 1, 1}),
                       [safeThis](int result) {
        if (safeThis == nullptr || result == 0) {
            return;
        }
        if (result == 1) {
            safeThis->processor_.getMeterEngine().requestPeakReset();
        } else if (result >= 10 && result <= 12) {
            if (auto* param = safeThis->processor_.getAPVTS().getParameter("peak_hold")) {
                param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(result - 10)));
            }
        } else if (result == 20) {
            safeThis->toggleCollapsed();
        } else if (result == 21) {
            safeThis->togglePinned();
        }
    });
}

void DLAnalogueAudioProcessorEditor::timerCallback() {
    // Re-assert hover check cleanly even when cursor moves rapidly over child meters
    const bool insideNow = getLocalBounds().contains(getMouseXYRelative());
    if (insideNow != mouseInside_) {
        mouseInside_ = insideNow;
        updateHoverControlsVisibility();
    }

    const auto snap = processor_.getMeterEngine().readSnapshot();
    leftMeter_.updateMeterState(snap.left.needleLinear, snap.left.peakNeedleLinear, snap.left.overloadLed);
    rightMeter_.updateMeterState(snap.right.needleLinear, snap.right.peakNeedleLinear, snap.right.overloadLed);

    // Update numeric readouts at ~15 Hz (every 4th frame) when full chrome is visible
    if (!collapsed_ && (++readoutFrameCounter_ >= 4)) {
        readoutFrameCounter_ = 0;
        const auto newLCur = formatVuDb(snap.left.currentVuDb, snap.left.needleLinear > 0.01f);
        const auto newLMax = formatVuDb(snap.left.maxVuDb, snap.left.hasMax);
        const auto newRCur = formatVuDb(snap.right.currentVuDb, snap.right.needleLinear > 0.01f);
        const auto newRMax = formatVuDb(snap.right.maxVuDb, snap.right.hasMax);

        if (newLCur != leftCurrentText_ || newLMax != leftMaxText_ ||
            newRCur != rightCurrentText_ || newRMax != rightMaxText_) {
            leftCurrentText_ = newLCur;
            leftMaxText_ = newLMax;
            rightCurrentText_ = newRCur;
            rightMaxText_ = newRMax;
            repaint(leftReadoutRect_.getUnion(rightReadoutRect_));
        }
    }
}

juce::String DLAnalogueAudioProcessorEditor::formatVuDb(float db, bool hasValue) {
    if (!hasValue || db <= -39.5f) {
        return juce::String::charToString(0x2212) + juce::String::charToString(0x221E); // −∞
    }
    if (std::abs(db) < 0.05f) {
        return "0.0";
    }
    return juce::String(db, 1);
}

void DLAnalogueAudioProcessorEditor::resized() {
    const int w = getWidth();
    const int h = getHeight();
    processor_.setSavedEditorSize(w, h);

    if (collapsed_) {
        // Pure meters-only mode: razor-thin chassis bezel around both meters
        const int pad = std::clamp(std::min(w, h) / 28, 6, 16);
        const int gap = std::clamp(w / 42, 8, 22);
        auto area = getLocalBounds().reduced(pad);
        const int meterW = (area.getWidth() - gap) / 2;

        leftMeter_.setBounds(area.getX(), area.getY(), meterW, area.getHeight());
        rightMeter_.setBounds(area.getX() + meterW + gap, area.getY(), area.getWidth() - meterW - gap, area.getHeight());

        topBarRect_ = {};
        leftHeaderRect_ = {};
        rightHeaderRect_ = {};
        leftReadoutRect_ = {};
        rightReadoutRect_ = {};

        // Discreet floating hover mini-buttons tucked into upper-right corner
        const int btnS = std::clamp(std::min(w, h) / 8, 22, 30);
        const int btnGap = 5;
        const int fx = w - pad - btnS;
        const int fy = pad + 4;
        floatPinButton_.setBounds(fx, fy, btnS, btnS);
        floatExpandButton_.setBounds(fx - btnS - btnGap, fy, btnS, btnS);
        floatPaletteButton_.setBounds(fx - 2 * (btnS + btnGap), fy, btnS, btnS);
        return;
    }

    // Full SSL-style console layout
    const int topBarH = std::clamp(static_cast<int>(h * 0.125f), 32, 54);
    topBarRect_ = { 0, 0, w, topBarH };

    const int barPadX = std::clamp(w / 55, 8, 20);
    const int barPadY = std::clamp(topBarH / 6, 5, 9);
    const int pillH = topBarH - barPadY * 2;
    const int iconBtnW = pillH;
    const int iconGap = std::clamp(w / 130, 4, 8);
    const int pillGap = std::clamp(w / 75, 6, 14);

    // Right-aligned icon buttons (Palette, Collapse, Pin)
    int rightCursor = w - barPadX;
    pinButton_.setBounds(rightCursor - iconBtnW, barPadY, iconBtnW, pillH);
    rightCursor -= (iconBtnW + iconGap);

    collapseButton_.setBounds(rightCursor - iconBtnW, barPadY, iconBtnW, pillH);
    rightCursor -= (iconBtnW + iconGap);

    paletteButton_.setBounds(rightCursor - iconBtnW, barPadY, iconBtnW, pillH);
    rightCursor -= (iconBtnW + pillGap);

    // Remaining width distributed proportionally across 4 SSL top pills
    const int pillsTotalW = std::max(160, rightCursor - barPadX - pillGap * 3);
    const int wMode = static_cast<int>(pillsTotalW * 0.18f);
    const int wLine = static_cast<int>(pillsTotalW * 0.28f);
    const int wRef  = static_cast<int>(pillsTotalW * 0.31f);
    const int wRout = pillsTotalW - wMode - wLine - wRef;

    int x = barPadX;
    modeBox_.setBounds(x, barPadY, wMode, pillH);
    x += wMode + pillGap;
    lineUpBox_.setBounds(x, barPadY, wLine, pillH);
    x += wLine + pillGap;
    refBox_.setBounds(x, barPadY, wRef, pillH);
    x += wRef + pillGap;
    routingBox_.setBounds(x, barPadY, wRout, pillH);

    // Body below top bar
    auto body = getLocalBounds().withTop(topBarH);
    const int bodyPadX = std::clamp(w / 24, 12, 38);
    const int meterGap = std::clamp(w / 16, 14, 54);
    const int headerH = std::clamp(static_cast<int>(body.getHeight() * 0.16f), 20, 48);
    const int readoutH = std::clamp(static_cast<int>(body.getHeight() * 0.23f), 34, 86);
    const int bottomPad = std::clamp(body.getHeight() / 28, 6, 18);

    const int availW = body.getWidth() - bodyPadX * 2 - meterGap;
    const int meterW = std::max(100, availW / 2);
    const int meterH = std::max(60, body.getHeight() - headerH - readoutH - bottomPad);

    const int leftX = bodyPadX;
    const int rightX = bodyPadX + meterW + meterGap;
    const int meterY = topBarH + headerH;

    leftHeaderRect_ = { leftX, topBarH, meterW, headerH };
    rightHeaderRect_ = { rightX, topBarH, meterW, headerH };

    leftMeter_.setBounds(leftX, meterY, meterW, meterH);
    rightMeter_.setBounds(rightX, meterY, meterW, meterH);

    leftReadoutRect_ = { leftX, meterY + meterH + 4, meterW, readoutH - 4 };
    rightReadoutRect_ = { rightX, meterY + meterH + 4, meterW, readoutH - 4 };

    leftMaxHitArea_ = leftReadoutRect_.withLeft(leftReadoutRect_.getCentreX());
    rightMaxHitArea_ = rightReadoutRect_.withLeft(rightReadoutRect_.getCentreX());
}

void DLAnalogueAudioProcessorEditor::drawCornerScrew(juce::Graphics& g, float cx, float cy, float r, juce::Colour baseCol) const {
    g.setColour(baseCol.darker(0.35f));
    g.fillEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f);
    g.setColour(baseCol.brighter(0.28f));
    g.drawEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f, 0.8f);
    g.setColour(juce::Colours::black.withAlpha(0.7f));
    g.drawLine(cx - r * 0.55f, cy, cx + r * 0.55f, cy, 1.0f);
    g.drawLine(cx, cy - r * 0.55f, cx, cy + r * 0.55f, 1.0f);
}

void DLAnalogueAudioProcessorEditor::paint(juce::Graphics& g) {
    const auto& p = getPalette(paletteId_);
    const auto bounds = getLocalBounds().toFloat();

    // Brushed/matte console chassis background gradient
    juce::ColourGradient chassisGrad(p.chassisTop, 0.0f, 0.0f,
                                     p.chassisBottom, 0.0f, bounds.getBottom(), false);
    g.setGradientFill(chassisGrad);
    g.fillRect(bounds);

    if (collapsed_) {
        // Slim outer anodized frame border in collapsed meters-only mode
        g.setColour(p.topBarDivider.withAlpha(0.7f));
        g.drawRect(bounds.reduced(0.5f), 1.0f);
        return;
    }

    // Top control bar recessed tray
    g.setColour(p.topBarBg);
    g.fillRect(topBarRect_);
    g.setColour(p.topBarDivider);
    g.drawHorizontalLine(topBarRect_.getBottom() - 1, 0.0f, bounds.getWidth());

    // Subtle console corner Phillips screws
    const float screwR = std::clamp(bounds.getWidth() * 0.0065f, 3.5f, 6.0f);
    const float screwInset = screwR * 2.6f;
    drawCornerScrew(g, screwInset, topBarRect_.getBottom() + screwInset, screwR, p.screwColor);
    drawCornerScrew(g, bounds.getWidth() - screwInset, topBarRect_.getBottom() + screwInset, screwR, p.screwColor);
    drawCornerScrew(g, screwInset, bounds.getHeight() - screwInset, screwR, p.screwColor);
    drawCornerScrew(g, bounds.getWidth() - screwInset, bounds.getHeight() - screwInset, screwR, p.screwColor);

    // Channel Labels (L/R, M/S, or L+R/L+R)
    const auto routing = static_cast<ChannelRouting>(
        static_cast<int>(processor_.getAPVTS().getRawParameterValue("routing")->load()));
    const juce::String leftLbl  = (routing == ChannelRouting::MidSide) ? "M" : (routing == ChannelRouting::MonoSum ? "L+R" : "L");
    const juce::String rightLbl = (routing == ChannelRouting::MidSide) ? "S" : (routing == ChannelRouting::MonoSum ? "L+R" : "R");

    const float chFontSize = std::clamp(leftHeaderRect_.getHeight() * 0.56f, 12.0f, 24.0f);
    g.setFont(juce::Font(juce::FontOptions(chFontSize, juce::Font::bold)));
    g.setColour(p.channelLabel);
    g.drawText(leftLbl, leftHeaderRect_, juce::Justification::centred, false);
    g.drawText(rightLbl, rightHeaderRect_, juce::Justification::centred, false);

    // Bottom SSL-style "current" and "max" numeric readouts
    auto drawReadoutPair = [&](juce::Rectangle<int> area, const juce::String& curVal, const juce::String& maxVal) {
        const auto leftHalf = area.withWidth(area.getWidth() / 2);
        const auto rightHalf = area.withLeft(area.getCentreX());

        const float lblH = area.getHeight() * 0.36f;
        const float lblFont = std::clamp(lblH * 0.70f, 9.5f, 16.0f);
        const float valFont = std::clamp((area.getHeight() - lblH) * 0.72f, 13.0f, 30.0f);

        g.setFont(juce::Font(juce::FontOptions(lblFont, juce::Font::plain)));
        g.setColour(p.currentLabel);
        g.drawText("current", leftHalf.withHeight(static_cast<int>(lblH)), juce::Justification::centredBottom, false);

        g.setColour(p.maxLabel);
        g.drawText("max", rightHalf.withHeight(static_cast<int>(lblH)), juce::Justification::centredBottom, false);

        g.setFont(juce::Font(juce::FontOptions(valFont, juce::Font::bold)));
        g.setColour(p.currentValue);
        g.drawText(curVal, leftHalf.withTop(leftHalf.getY() + static_cast<int>(lblH)), juce::Justification::centredTop, false);

        g.setColour(p.maxValue);
        g.drawText(maxVal, rightHalf.withTop(rightHalf.getY() + static_cast<int>(lblH)), juce::Justification::centredTop, false);
    };

    drawReadoutPair(leftReadoutRect_, leftCurrentText_, leftMaxText_);
    drawReadoutPair(rightReadoutRect_, rightCurrentText_, rightMaxText_);
}

} // namespace dl_analogue
