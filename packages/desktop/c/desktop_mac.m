#include "desktop.h"
#import <AppKit/AppKit.h>

int32_t desktop_held(float *out, size_t len) {
    if (len < 3 || !NSThread.isMainThread) return -1;
    @autoreleasepool {
        NSWindow *window = NSApp.isActive ? NSApp.keyWindow : nil;
        NSView *view = window.contentView;
        NSSize size = view.bounds.size;
        if (!view || size.width <= 0 || size.height <= 0) return -1;
        NSPoint at = [view convertPoint:window.mouseLocationOutsideOfEventStream fromView:nil];
        out[0] = (float)(at.x / size.width);
        out[1] = (float)((view.isFlipped ? at.y : size.height - at.y) / size.height);
        out[2] = (float)CGEventSourceSecondsSinceLastEventType(kCGEventSourceStateCombinedSessionState, kCGEventKeyDown);
        NSEventModifierFlags flags = NSEvent.modifierFlags;
        return (flags & NSEventModifierFlagCommand ? 1 : 0) | (flags & NSEventModifierFlagShift ? 2 : 0) |
               (flags & NSEventModifierFlagOption ? 4 : 0) | (flags & NSEventModifierFlagControl ? 8 : 0);
    }
}

uint32_t desktop_bring(uint32_t pid, const uint8_t *part, size_t len) {
    if (pid == 0 || len == 0) return 0;
    @autoreleasepool {
        NSRunningApplication *app = [NSRunningApplication runningApplicationWithProcessIdentifier:(pid_t)pid];
        NSString *of = [[NSString alloc] initWithBytes:part length:len encoding:NSUTF8StringEncoding];
        if (!app || app.terminated || !of || ![app.executableURL.path containsString:of]) return 0;
        [app activateWithOptions:NSApplicationActivateAllWindows];
        return 1;
    }
}

uint32_t desktop_seen(void) {
    if (!NSThread.isMainThread) return 1;
    @autoreleasepool {
        for (NSWindow *window in NSApp.windows) if (window.occlusionState & NSWindowOcclusionStateVisible) return 1;
        return 0;
    }
}

uint32_t desktop_down(void) {
    @autoreleasepool {
        NSEventModifierFlags f = NSEvent.modifierFlags;
        return ((f & NSEventModifierFlagCommand) ? 1u : 0u) | ((f & NSEventModifierFlagShift) ? 2u : 0u) | ((f & NSEventModifierFlagOption) ? 4u : 0u) | ((f & NSEventModifierFlagControl) ? 8u : 0u);
    }
}
