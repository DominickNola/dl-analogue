#import "PlatformPin.h"
#import <Cocoa/Cocoa.h>

namespace dl_analogue {

PlatformWindowPin::~PlatformWindowPin() {
    if (pinned_ && trackedWindow_ != nullptr && hasSavedState_) {
        NSWindow* win = (__bridge NSWindow*)trackedWindow_;
        if (win != nil) {
            [win setLevel:static_cast<NSWindowLevel>(savedLevel_)];
            [win setHidesOnDeactivate:savedHidesOnDeactivate_ ? YES : NO];
            [win setCollectionBehavior:static_cast<NSWindowCollectionBehavior>(savedCollectionBehavior_)];
        }
    }
    trackedWindow_ = nullptr;
    pinned_ = false;
}

void PlatformWindowPin::setPinned(juce::Component* editorComponent, bool shouldPin) {
    pinned_ = shouldPin;
    if (editorComponent == nullptr) {
        return;
    }

    if (auto* topLevel = editorComponent->getTopLevelComponent()) {
        topLevel->setAlwaysOnTop(shouldPin);
    }

    auto* peer = editorComponent->getPeer();
    if (peer == nullptr) {
        return;
    }

    NSView* view = (__bridge NSView*)peer->getNativeHandle();
    if (view == nil) {
        return;
    }

    NSWindow* win = [view window];
    if (win == nil) {
        return;
    }

    if (shouldPin) {
        if (!hasSavedState_ || trackedWindow_ != (__bridge void*)win) {
            trackedWindow_ = (__bridge void*)win;
            savedLevel_ = static_cast<long>([win level]);
            savedHidesOnDeactivate_ = ([win hidesOnDeactivate] == YES);
            savedCollectionBehavior_ = static_cast<unsigned long>([win collectionBehavior]);
            hasSavedState_ = true;
        }
        [win setLevel:NSFloatingWindowLevel];
        [win setHidesOnDeactivate:NO];
        NSWindowCollectionBehavior behavior = [win collectionBehavior];
        behavior |= NSWindowCollectionBehaviorMoveToActiveSpace;
        behavior |= NSWindowCollectionBehaviorFullScreenAuxiliary;
        [win setCollectionBehavior:behavior];
        [win orderFrontRegardless];
    } else {
        if (hasSavedState_ && trackedWindow_ == (__bridge void*)win) {
            [win setLevel:static_cast<NSWindowLevel>(savedLevel_)];
            [win setHidesOnDeactivate:savedHidesOnDeactivate_ ? YES : NO];
            [win setCollectionBehavior:static_cast<NSWindowCollectionBehavior>(savedCollectionBehavior_)];
            hasSavedState_ = false;
        } else {
            [win setLevel:NSNormalWindowLevel];
        }
        trackedWindow_ = nullptr;
    }
}

} // namespace dl_analogue
