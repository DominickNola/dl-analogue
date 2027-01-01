#include "PlatformPin.h"

#if JUCE_WINDOWS
#include <windows.h>
#endif

namespace dl_analogue {

PlatformWindowPin::~PlatformWindowPin() {
    restoreAndRelease();
}

void PlatformWindowPin::restoreAndRelease() noexcept {
#if JUCE_WINDOWS
    if (trackedWindow_ != nullptr) {
        auto root = static_cast<HWND>(trackedWindow_);
        if (IsWindow(root)) {
            SetWindowPos(root, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        }
    }
#endif
    trackedWindow_ = nullptr;
    pinned_ = false;
}

bool PlatformWindowPin::setPinned(juce::Component* editorComponent, bool shouldPin) {
    if (editorComponent == nullptr) {
        restoreAndRelease();
        return false;
    }

    auto* topLevel = editorComponent->getTopLevelComponent();

    // Standalone app: our own window, so JUCE's cross-platform call is safe.
    if (juce::JUCEApplicationBase::isStandaloneApp()) {
        if (topLevel != nullptr) {
            topLevel->setAlwaysOnTop(shouldPin);
            pinned_ = shouldPin;
        }
        return pinned_;
    }

    if (!shouldPin) {
        restoreAndRelease();
        return false;
    }

    if (pinned_) {
        return true;
    }

#if JUCE_WINDOWS
    auto* peer = editorComponent->getPeer();
    if (peer == nullptr) {
        return false;
    }
    auto hwnd = static_cast<HWND>(peer->getNativeHandle());
    HWND root = (hwnd != nullptr) ? GetAncestor(hwnd, GA_ROOT) : nullptr;
    if (root == nullptr) {
        return false;
    }

    // Compare in physical pixels: the editor's own HWND vs the host's root window.
    RECT editorRect {}, rootRect {};
    if (!GetClientRect(hwnd, &editorRect) || !GetClientRect(root, &rootRect)) {
        return false;
    }
    if (!isDedicatedHostWindow(rootRect.right - rootRect.left, rootRect.bottom - rootRect.top,
                               editorRect.right - editorRect.left, editorRect.bottom - editorRect.top)) {
        return false; // Host embeds the editor in its main window: don't float the whole DAW
    }

    if (!SetWindowPos(root, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE)) {
        return false;
    }
    trackedWindow_ = root;
    pinned_ = true;
    return true;
#else
    // Linux plug-in hosts: no safe way to raise a host-owned X11 window.
    return false;
#endif
}

} // namespace dl_analogue
