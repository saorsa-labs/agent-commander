// The mark: one small window that never takes the keyboard, and never brings the app to the front.
#import "mark.h"
#import "sheet.h"
#import <QuartzCore/QuartzCore.h>
#include <math.h>

static const NSTimeInterval FADE = 0.12;
static const CGFloat ABOVE_THE_EDGE = 30;

static bool clicked;

@interface TalkKeyPanel : NSPanel
@end

@implementation TalkKeyPanel
- (BOOL)canBecomeKeyWindow { return NO; }
- (BOOL)canBecomeMainWindow { return NO; }
@end

@interface TalkKeyView : NSView
@property(nonatomic) TalkKeySheet *sheet;
@end

@implementation TalkKeyView {
    CADisplayLink *link;
    double since, last;
    float level;
}

- (BOOL)isOpaque { return NO; }
- (BOOL)acceptsFirstMouse:(NSEvent *)event {
    (void)event;
    return YES;
}
- (BOOL)mouseDownCanMoveWindow { return NO; }
- (void)mouseDown:(NSEvent *)event { (void)event; }
- (void)mouseUp:(NSEvent *)event {
    if (NSPointInRect([self convertPoint:event.locationInWindow fromView:nil], self.bounds)) clicked = true;
}

- (void)setSheet:(TalkKeySheet *)sheet {
    // The water goes on from where it was, so it is only new when it was not there.
    if (!_sheet || _sheet.look != sheet.look) since = CACurrentMediaTime();
    _sheet = sheet;
    self.needsDisplay = YES;
}

- (void)run:(bool)on {
    bool moves = on && _sheet.water;
    if (moves && !link) {
        last = CACurrentMediaTime();
        link = [self displayLinkWithTarget:self selector:@selector(turn:)];
        [link addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
    } else if (!moves && link) {
        [link invalidate];
        link = nil;
        level = 0;
    }
}

- (void)turn:(CADisplayLink *)of {
    (void)of;
    double now = CACurrentMediaTime(), gone = fmin(now - last, 0.1);
    last = now;
    // Up fast and down slowly, so that the line breathes with the voice and does not shake. While writing, it only sinks.
    float to = _sheet.look == LOOK_LISTENING ? talk_key_level() : 0;
    level += (to - level) * (float)(1 - exp(-gone / (to > level ? 0.05 : 0.22)));
    self.needsDisplay = YES;
}

- (void)drawRect:(NSRect)dirty {
    (void)dirty;
    double now = CACurrentMediaTime();
    float rest = _sheet.look == LOOK_WRITING ? (float)(1 - exp(-(now - since) / 0.35)) : 0;
    CGContextRef to = NSGraphicsContext.currentContext.CGContext;
    CGContextClearRect(to, self.bounds);
    [_sheet drawIn:to at:(Moment){.seconds = now, .level = level, .rest = rest}];
}

// For those who hear the screen: one button that says what is written on it.
- (BOOL)isAccessibilityElement { return YES; }
- (NSAccessibilityRole)accessibilityRole { return NSAccessibilityButtonRole; }
- (NSString *)accessibilityLabel { return _sheet.words.length ? [NSString stringWithFormat:@"%@: %@", _sheet.title, _sheet.words] : _sheet.title; }
- (NSString *)accessibilityHelp { return _sheet.hint; }
- (BOOL)accessibilityPerformPress {
    clicked = true;
    return YES;
}
@end

static TalkKeyPanel *panel;
static TalkKeyView *view;
static bool shown;

NSPanel *talk_key_panel(void) {
    if (panel) return panel;
    // The style has to be there from the start: set later, macOS still brings the app to the front.
    panel = [[TalkKeyPanel alloc] initWithContentRect:NSMakeRect(0, 0, 10, 10)
                                            styleMask:NSWindowStyleMaskBorderless | NSWindowStyleMaskNonactivatingPanel
                                              backing:NSBackingStoreBuffered
                                                defer:YES];
    panel.releasedWhenClosed = NO;
    panel.floatingPanel = YES;
    panel.level = NSStatusWindowLevel;
    panel.collectionBehavior = NSWindowCollectionBehaviorCanJoinAllSpaces | NSWindowCollectionBehaviorCanJoinAllApplications |
                               NSWindowCollectionBehaviorFullScreenAuxiliary | NSWindowCollectionBehaviorStationary |
                               NSWindowCollectionBehaviorIgnoresCycle;
    panel.hidesOnDeactivate = NO;
    panel.becomesKeyOnlyIfNeeded = YES;
    panel.worksWhenModal = YES;
    panel.excludedFromWindowsMenu = YES;
    panel.movable = NO;
    panel.animationBehavior = NSWindowAnimationBehaviorNone;
    panel.opaque = NO;
    panel.backgroundColor = NSColor.clearColor;
    panel.hasShadow = YES;
    panel.alphaValue = 0;
    view = [[TalkKeyView alloc] initWithFrame:NSMakeRect(0, 0, 10, 10)];
    panel.contentView = view;
    return panel;
}

static NSScreen *screen_of_pointer(void) {
    NSPoint at = NSEvent.mouseLocation;
    for (NSScreen *screen in NSScreen.screens) if (NSMouseInRect(at, screen.frame, NO)) return screen;
    return NSScreen.mainScreen ?: NSScreen.screens.firstObject;
}

static void fade(CGFloat to, void (^then)(void)) {
    [NSAnimationContext runAnimationGroup:^(NSAnimationContext *how) {
        how.duration = FADE;
        panel.animator.alphaValue = to;
    } completionHandler:then];
}

static void announce(TalkKeySheet *sheet) {
    if (sheet.water) return;
    NSString *says = view.accessibilityLabel;
    if (!says.length) return;
    NSAccessibilityPostNotificationWithUserInfo(NSApp, NSAccessibilityAnnouncementRequestedNotification,
        @{NSAccessibilityAnnouncementKey : says, NSAccessibilityPriorityKey : @(NSAccessibilityPriorityHigh)});
}

void talk_key_show(uint32_t look, const uint8_t *title, size_t title_len, const uint8_t *words, size_t words_len,
                   const uint8_t *hint, size_t hint_len, uint32_t dark) {
    if (!NSThread.isMainThread || !NSApp) return;
    @autoreleasepool {
        NSWorkspace *system = NSWorkspace.sharedWorkspace;
        Wishes wishes = {system.accessibilityDisplayShouldReduceMotion, system.accessibilityDisplayShouldReduceTransparency,
                         system.accessibilityDisplayShouldIncreaseContrast};
        if (look >= LOOKS) look = LOOK_TROUBLE;
        NSString *head = talk_key_plain(title, title_len, SHORT_MOST, false), *body = talk_key_plain(words, words_len, WORDS_MOST, look != LOOK_ANSWER),
                 *tail = talk_key_plain(hint, hint_len, SHORT_MOST, false);
        // Whoever draws may say the same again on every turn, so it is laid out only when it is new.
        if (shown && [view.sheet says:look title:head words:body hint:tail dark:dark != 0 wishes:wishes]) return;
        TalkKeySheet *sheet = [[TalkKeySheet alloc] initWithLook:look title:head words:body hint:tail dark:dark != 0 wishes:wishes];
        talk_key_panel();
        uint32_t look_before = view.sheet.look;
        NSString *before = shown ? view.accessibilityLabel : nil;
        NSRect at = panel.frame;
        if (!shown) {
            // It stays on the screen where it came up. A click that nobody asked about belongs to the one before.
            clicked = false;
            NSRect room = screen_of_pointer().visibleFrame;
            at.origin = NSMakePoint(round(NSMidX(room) - sheet.size.width / 2), round(NSMinY(room) + ABOVE_THE_EDGE));
        }
        at.size = sheet.size;
        view.sheet = sheet;
        [panel setFrame:at display:YES];
        [view run:true];
        if (!shown) {
            shown = true;
            // Unlike the other ways to the front, this one leaves the app where it is.
            [panel orderFrontRegardless];
            fade(1, nil);
        }
        // The shadow is made from what was drawn last.
        [panel invalidateShadow];
        if (look_before != sheet.look || ![before isEqualToString:view.accessibilityLabel]) announce(sheet);
    }
}

void talk_key_hide(void) {
    if (!NSThread.isMainThread || !shown) return;
    @autoreleasepool {
        shown = false;
        fade(0, ^{
          // It may have been shown again meanwhile.
          if (shown) return;
          [view run:false];
          [panel orderOut:nil];
          view.sheet = nil;
        });
    }
}

uint32_t talk_key_clicked(void) {
    if (!NSThread.isMainThread || !clicked) return 0;
    clicked = false;
    return 1;
}
