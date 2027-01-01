#include "PlatformPin.h"

#if JUCE_WINDOWS
#include <windows.h>
#endif

namespace dl_analogue {

PlatformWindowPin::~PlatformWindowPin() = default;

void PlatformWindowPin::setPinned(juce::Component* editorComponent, bool shouldPin) {
    pinned_ = shouldPin;
    if (editorComponent == nullptr) {
        return;
    }

    if (auto* topLevel = editorComponent->getTopLevelComponent()) {
        topLevel->setAlwaysOnTop(shouldPin);
    }

#if JUCE_WINDOWS
    if (auto* peer = editorComponent->getPeer()) {
        if (auto* hwnd = static_cast<HWND>(peer->getNativeHandle())) {
            HWND root = GetAncestor(hwnd, GA_ROOT);
            if (root != nullptr) {
                SetWindowPos(root,
                             shouldPin ? HWND_TOPMOST : HWND_NOTOPMOST,
                             0, 0, 0, 0,
                             SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            }
        }
    }
#endif
}

} // namespace dl_analogue
