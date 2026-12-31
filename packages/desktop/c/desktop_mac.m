#include "desktop.h"
#import <AppKit/AppKit.h>
#import <UserNotifications/UserNotifications.h>
#include <sys/sysctl.h>
#include <sys/time.h>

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

void desktop_come(void) {
    if (!NSThread.isMainThread) return;
    @autoreleasepool {
        for (NSWindow *window in NSApp.windows) if (window.isMiniaturized) [window deminiaturize:nil];
        [NSRunningApplication.currentApplication activateWithOptions:NSApplicationActivateAllWindows];
    }
}

uint32_t desktop_seen(void) {
    if (!NSThread.isMainThread) return 1;
    @autoreleasepool {
        // The mark that stands over other apps is no window to look at.
        for (NSWindow *window in NSApp.windows) if (window.canBecomeMainWindow && window.occlusionState & NSWindowOcclusionStateVisible) return 1;
        return 0;
    }
}

uint32_t desktop_down(void) {
    @autoreleasepool {
        NSEventModifierFlags f = NSEvent.modifierFlags;
        return ((f & NSEventModifierFlagCommand) ? 1u : 0u) | ((f & NSEventModifierFlagShift) ? 2u : 0u) | ((f & NSEventModifierFlagOption) ? 4u : 0u) | ((f & NSEventModifierFlagControl) ? 8u : 0u);
    }
}

uint32_t desktop_tell(const uint8_t *title, size_t title_len, const uint8_t *words, size_t words_len) {
    @autoreleasepool {
        // Outside of an app the centre does not exist, and asking for it ends the program.
        NSBundle *app = NSBundle.mainBundle;
        if (!app.bundleIdentifier || ![app.bundlePath.pathExtension isEqualToString:@"app"]) return 0;
        UNMutableNotificationContent *what = [UNMutableNotificationContent new];
        NSString *head = [[NSString alloc] initWithBytes:title length:title_len encoding:NSUTF8StringEncoding];
        NSString *body = [[NSString alloc] initWithBytes:words length:words_len encoding:NSUTF8StringEncoding];
        if (!head || !body) return 0;
        what.title = head;
        what.body = body;
        UNUserNotificationCenter *centre = UNUserNotificationCenter.currentNotificationCenter;
        // Provisional: macOS asks nothing, and shows it without a banner until the person wants more of them.
        [centre requestAuthorizationWithOptions:UNAuthorizationOptionAlert | UNAuthorizationOptionProvisional
                              completionHandler:^(BOOL granted, NSError *error) {
            (void)error;
            if (!granted) return;
            [centre addNotificationRequest:[UNNotificationRequest requestWithIdentifier:@"watch" content:what trigger:nil] withCompletionHandler:nil];
        }];
        return 1;
    }
}

uint64_t desktop_woke(void) {
    const char *names[] = {"kern.waketime", "kern.boottime"};
    for (int i = 0; i < 2; i++) {
        struct timeval at = {0, 0};
        size_t len = sizeof at;
        if (sysctlbyname(names[i], &at, &len, NULL, 0) == 0 && at.tv_sec > 0) return (uint64_t)at.tv_sec;
    }
    return 0;
}

void desktop_attend(uint32_t on) {
    static id<NSObject> held = nil;
    @autoreleasepool {
        if (on && !held) {
            id<NSObject> now = [NSProcessInfo.processInfo beginActivityWithOptions:NSActivityUserInitiatedAllowingIdleSystemSleep reason:@"An app keeps watch"];
#if __has_feature(objc_arc)
            held = now;
#else
            held = [now retain];
#endif
        } else if (!on && held) {
            [NSProcessInfo.processInfo endActivity:held];
#if !__has_feature(objc_arc)
            [held release];
#endif
            held = nil;
        }
    }
}
