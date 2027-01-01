#import "PlatformPin.h"
#import <Cocoa/Cocoa.h>

namespace dl_analogue {

PlatformWindowPin::~PlatformWindowPin() {
    restoreAndRelease();
}

void PlatformWindowPin::restoreAndRelease() noexcept {
    if (trackedWindow_ != nullptr) {
        // We hold a +1 retain on the window, so it is always safe to touch here
        // even if the host has already closed it.
        NSWindow* win = (__bridge NSWindow*)trackedWindow_;
        [win setLevel:static_cast<NSWindowLevel>(savedLevel_)];
        [win setHidesOnDeactivate:savedHidesOnDeactivate_ ? YES : NO];
        [win setCollectionBehavior:static_cast<NSWindowCollectionBehavior>(savedCollectionBehavior_)];
        CFRelease(static_cast<CFTypeRef>(trackedWindow_));
        trackedWindow_ = nullptr;
    }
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

    auto* peer = editorComponent->getPeer();
    if (peer == nullptr || topLevel == nullptr) {
        return false;
    }

    NSView* view = (__bridge NSView*)peer->getNativeHandle();
    NSWindow* win = (view != nil) ? [view window] : nil;
    if (win == nil) {
        return false;
    }

    // Refuse when the host embeds the editor inside a larger (main) window.
    const NSSize content = [[win contentView] frame].size;
    if (!isDedicatedHostWindow(static_cast<int>(content.width), static_cast<int>(content.height),
                               topLevel->getWidth(), topLevel->getHeight())) {
        return false;
    }

    trackedWindow_ = const_cast<void*>(CFRetain((__bridge CFTypeRef)win));
    savedLevel_ = static_cast<long>([win level]);
    savedHidesOnDeactivate_ = ([win hidesOnDeactivate] == YES);
    savedCollectionBehavior_ = static_cast<unsigned long>([win collectionBehavior]);

    [win setLevel:NSFloatingWindowLevel];
    [win setHidesOnDeactivate:NO];
    NSWindowCollectionBehavior behavior = [win collectionBehavior];
    behavior |= NSWindowCollectionBehaviorMoveToActiveSpace;
    behavior |= NSWindowCollectionBehaviorFullScreenAuxiliary;
    [win setCollectionBehavior:behavior];
    [win orderFrontRegardless];

    pinned_ = true;
    return true;
}

} // namespace dl_analogue
