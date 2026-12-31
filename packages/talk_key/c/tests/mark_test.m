// Tests of the mark without showing it: the window is made and looked at, and never put on the screen. The clicks are
// handed to the view and not to the system.
#include "../mark_mac.m"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(yes) ((yes) ? (void)0 : (fprintf(stderr, "line %d: %s\n", __LINE__, #yes), exit(1)))
#define TEXT(s) (const uint8_t *)(s), strlen(s)

// So that the microphone is not needed here.
float talk_key_level(void) { return 0.5f; }

static TalkKeySheet *sheet_of(uint32_t look, NSString *words, Wishes wishes) {
    return [[TalkKeySheet alloc] initWithLook:look title:@"Title" words:words hint:@"Hint" dark:false wishes:wishes];
}

static NSString *plain(const char *text, size_t most, bool keep_end) { return talk_key_plain(TEXT(text), most, keep_end); }

static void window(void) {
    NSPanel *mark = talk_key_panel();
    CHECK(!mark.visible && !mark.canBecomeKeyWindow && !mark.canBecomeMainWindow && !mark.hidesOnDeactivate);
    CHECK(mark.styleMask & NSWindowStyleMaskNonactivatingPanel);
    CHECK(mark.level > NSFloatingWindowLevel && mark.alphaValue == 0 && !mark.opaque);
    CHECK(mark.collectionBehavior & NSWindowCollectionBehaviorCanJoinAllSpaces);
    CHECK(mark.collectionBehavior & NSWindowCollectionBehaviorFullScreenAuxiliary);
    CHECK([view acceptsFirstMouse:nil] && [mark.contentView hitTest:NSMakePoint(5, 5)] == view);
}

static NSEvent *click_at(NSPoint at) {
    return [NSEvent mouseEventWithType:NSEventTypeLeftMouseUp location:at modifierFlags:0 timestamp:0 windowNumber:0
                               context:nil eventNumber:0 clickCount:1 pressure:0];
}

static void clicks(void) {
    CHECK(!talk_key_clicked());
    [view mouseUp:click_at(NSMakePoint(5, 5))];
    CHECK(talk_key_clicked() && !talk_key_clicked());
    // Somebody pressed on it, and let go elsewhere.
    [view mouseUp:click_at(NSMakePoint(500, 5))];
    CHECK(!talk_key_clicked());
    CHECK([view accessibilityPerformPress] && talk_key_clicked());
}

// The window draws what the picture shows.
static void same_drawing(void) {
    TalkKeySheet *sheet = sheet_of(LOOK_WORDS, @"What is new today?", (Wishes){false, false, false});
    [panel setFrame:(NSRect){NSZeroPoint, sheet.size} display:NO];
    view.sheet = sheet;
    CHECK([view.accessibilityLabel isEqualToString:@"Title: What is new today?"] && [view.accessibilityHelp isEqualToString:@"Hint"]);
    int w = (int)sheet.size.width, h = (int)sheet.size.height;
    NSBitmapImageRep *drawn[2];
    for (int i = 0; i < 2; i++) {
        drawn[i] = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:w pixelsHigh:h bitsPerSample:8 samplesPerPixel:4
                                                             hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace
                                                          bytesPerRow:w * 4 bitsPerPixel:32];
        memset(drawn[i].bitmapData, 0, (size_t)(w * h * 4));
        NSGraphicsContext *on = [NSGraphicsContext graphicsContextWithBitmapImageRep:drawn[i]];
        if (i) [sheet drawIn:on.CGContext at:(Moment){0}];
        else [view displayRectIgnoringOpacity:view.bounds inContext:on];
        [on flushGraphics];
    }
    long apart = 0, ink = 0;
    for (int i = 0; i < w * h * 4; i++) {
        apart += abs(drawn[0].bitmapData[i] - drawn[1].bitmapData[i]);
        ink += drawn[0].bitmapData[i] < 100;
    }
    CHECK(ink > 1000 && apart / (w * h * 4) < 2);
    // The corners are clear, so what is behind them can be seen.
    CHECK(drawn[0].bitmapData[3] == 0);
    view.sheet = nil;
}

static void texts(void) {
    CHECK([plain(" one\n\n\ttwo\r\x01 three ", 100, true) isEqualToString:@"one two three"]);
    CHECK([plain("a\u202Eb\u2066c\u200Fd\uFEFF", 100, true) isEqualToString:@"abcd"]);
    CHECK([plain("abcdef", 3, true) isEqualToString:@"def"] && [plain("abcdef", 3, false) isEqualToString:@"abc"]);
    CHECK([plain("\xff\xfe", 100, true) isEqualToString:@""] && [talk_key_plain(NULL, 0, 5, true) isEqualToString:@""]);
    // A family is one letter for the eye, and stays whole or goes.
    for (size_t most = 1; most < 12; most++) {
        NSString *family = plain("👨‍👩‍👧👨‍👩‍👧", most, true);
        CHECK(!family.length || family.length % 8 == 0);
    }
    NSMutableString *more = [NSMutableString string];
    CGFloat tall = 0;
    for (int i = 0; i < 400; i++) {
        [more appendFormat:@"word%d ", i];
        for (uint32_t look = 0; look < LOOKS; look++) {
            CGFloat now = sheet_of(look, more, (Wishes){false, false, false}).size.height;
            if (i > 60 && look == LOOK_WORDS) CHECK(now == tall);
            if (look == LOOK_WORDS) tall = now;
        }
    }
    CHECK(sheet_of(99, @"", (Wishes){true, true, true}).look == LOOK_TROUBLE);
}

// Any bytes at all, drawn in every look.
static void odd_texts(int rounds) {
    CGContextRef to = CGBitmapContextCreate(NULL, 460, 200, 8, 0, CGColorSpaceCreateDeviceRGB(), (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
    static const char *pieces[] = {"a", " ", "…", "שלום", "مرحبا", "नमस्ते", "👩‍🚀", "\u0301\u0302\u0303", "\u200D", "字", "\n", "WWWWWWWWWWWWWWWW", "<b>", "\xF0\x9F\x87", "%s%n"};
    srandom(11);
    for (int i = 0; i < rounds; i++) {
        @autoreleasepool {
            char text[2000] = "";
            for (long n = random() % 90; n > 0; n--) strcat(text, pieces[(size_t)random() % (sizeof pieces / sizeof *pieces)]);
            NSString *words = plain(text, 1 + (size_t)random() % 1500, i & 1);
            Wishes wishes = {i & 2, i & 4, i & 8};
            TalkKeySheet *sheet = [[TalkKeySheet alloc] initWithLook:(uint32_t)i % LOOKS title:plain(text, 200, false) words:words hint:words dark:i & 16 wishes:wishes];
            CHECK(sheet.size.height > 40 && sheet.size.height < 220);
            [sheet drawIn:to at:(Moment){.seconds = i, .level = (float)(i % 11) / 10, .rest = (float)(i % 7) / 6}];
        }
    }
    CGContextRelease(to);
}

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        texts();
        odd_texts(3000);
        window();
        clicks();
        same_drawing();
        // From another thread nothing happens.
        dispatch_semaphore_t done = dispatch_semaphore_create(0);
        [NSThread detachNewThreadWithBlock:^{
          clicked = true;
          talk_key_show(LOOK_WORDS, TEXT("a"), TEXT("b"), TEXT("c"), 0);
          CHECK(!talk_key_clicked());
          talk_key_hide();
          dispatch_semaphore_signal(done);
        }];
        dispatch_semaphore_wait(done, DISPATCH_TIME_FOREVER);
        CHECK(!shown && !panel.visible && !view.sheet);
        printf("mark: well\n");
    }
    return 0;
}
