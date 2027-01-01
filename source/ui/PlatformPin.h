#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace dl_analogue {

/**
 * Cross-platform native always-on-top screen pinning helper.
 *
 * On macOS (Ableton Live VST3/AU & Standalone), elevates the host NSWindow to
 * NSFloatingWindowLevel and disables hidesOnDeactivate while pinned so the meters
 * remain visible over Ableton and other desktop apps, cleanly restoring the host's
 * original window flags when unpinned or destroyed.
 */
class PlatformWindowPin {
public:
    PlatformWindowPin() = default;
    ~PlatformWindowPin();

    PlatformWindowPin(const PlatformWindowPin&) = delete;
    PlatformWindowPin& operator=(const PlatformWindowPin&) = delete;

    void setPinned(juce::Component* editorComponent, bool shouldPin);
    [[nodiscard]] bool isPinned() const noexcept { return pinned_; }

private:
    bool pinned_ = false;
    void* trackedWindow_ = nullptr;
    long savedLevel_ = 0;
    bool savedHidesOnDeactivate_ = true;
    unsigned long savedCollectionBehavior_ = 0;
    bool hasSavedState_ = false;
};

} // namespace dl_analogue
