#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace dl_analogue {

/**
 * Cross-platform native always-on-top screen pinning helper.
 *
 * Standalone: uses JUCE's own Component::setAlwaysOnTop on the app window.
 *
 * Plug-in (VST3/AU): JUCE's setAlwaysOnTop is NOT used, because inside a host
 * wrapper it can detach the editor from the host's window on some platforms.
 * Instead the native host window is raised (macOS NSFloatingWindowLevel /
 * Windows HWND_TOPMOST) ONLY when that window is dedicated to this editor.
 * If the host embeds the editor in its main window (docked plug-in panes),
 * pinning is refused, otherwise the entire DAW would become always-on-top.
 * The host window's original flags are restored on unpin or destruction.
 */
class PlatformWindowPin {
public:
    PlatformWindowPin() = default;
    ~PlatformWindowPin();

    PlatformWindowPin(const PlatformWindowPin&) = delete;
    PlatformWindowPin& operator=(const PlatformWindowPin&) = delete;

    /** Requests a pin state. Returns the state actually in effect afterwards. */
    bool setPinned(juce::Component* editorComponent, bool shouldPin);
    [[nodiscard]] bool isPinned() const noexcept { return pinned_; }

    /**
     * True when a host window of the given size plausibly hosts only the editor
     * (allowing for a host title bar / plug-in header strip).
     */
    [[nodiscard]] static bool isDedicatedHostWindow(int windowW, int windowH, int editorW, int editorH) noexcept {
        constexpr int kMaxExtraWidth = 120;
        constexpr int kMaxExtraHeight = 200;
        return editorW > 0 && editorH > 0
            && windowW <= editorW + kMaxExtraWidth
            && windowH <= editorH + kMaxExtraHeight;
    }

private:
    void restoreAndRelease() noexcept;

    bool pinned_ = false;
    void* trackedWindow_ = nullptr; // macOS: retained NSWindow*. Windows: HWND.
    long savedLevel_ = 0;
    bool savedHidesOnDeactivate_ = true;
    unsigned long savedCollectionBehavior_ = 0;
};

} // namespace dl_analogue
