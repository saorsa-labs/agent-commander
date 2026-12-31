#import "sheet.h"
#import <AppKit/AppKit.h>
#import <CoreText/CoreText.h>
#import <ImageIO/ImageIO.h>
#include <math.h>

enum { LINES_MOST = 4 };

static const CGFloat WIDE = 460, SIDE = 24, TOP = 17, BOTTOM = 17, CORNER = 18;
static const CGFloat HEAD = 16, GAP = 9, LINE = 25, WATER = 40;

typedef struct {
    uint32_t top, sheet, ink, muted, accent, heather, edge, strong_edge, glow, warm_glow;
} Colours;

// From packages/x0x_base/palette.blood: surface, bg, ink, muted, accent, heather, line and line_ui. A dark glow on a light
// sheet looks like a stain, so there the two lights glow in the colours that they have in the dark.
static const Colours LIGHT = {0xFCFBF8, 0xF7F4EE, 0x213034, 0x415358, 0x256265, 0x8C4E51, 0xD5CFC4, 0x68787A, 0x5FB3B0, 0xD98F82};
static const Colours DARK = {0x233337, 0x1D2B2E, 0xF2F1EC, 0xC4D2D3, 0x8ECAC8, 0xE3B2A8, 0x405A5F, 0x7D979A, 0x8ECAC8, 0xE3B2A8};

static CGColorRef colour(uint32_t rgb, CGFloat alpha) CF_RETURNS_RETAINED {
    return CGColorCreateSRGB((rgb >> 16 & 255) / 255.0, (rgb >> 8 & 255) / 255.0, (rgb & 255) / 255.0, alpha);
}

static void fill(CGContextRef to, uint32_t rgb, CGFloat alpha) {
    CGColorRef c = colour(rgb, alpha);
    CGContextSetFillColorWithColor(to, c);
    CGColorRelease(c);
}

static CGGradientRef gradient(uint32_t rgb, const CGFloat *alphas, const CGFloat *places, size_t n) CF_RETURNS_RETAINED {
    NSMutableArray *all = [NSMutableArray arrayWithCapacity:n];
    for (size_t i = 0; i < n; i++) [all addObject:CFBridgingRelease(colour(rgb, alphas[i]))];
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGGradientRef made = CGGradientCreateWithColors(space, (__bridge CFArrayRef)all, places);
    CGColorSpaceRelease(space);
    return made;
}

// Text.

static bool turns_text(unichar c) {
    return c == 0x061C || c == 0x200E || c == 0x200F || (c >= 0x202A && c <= 0x202E) || (c >= 0x2066 && c <= 0x2069) || c == 0xFEFF;
}

NSString *talk_key_plain(const uint8_t *text, size_t len, size_t most, bool keep_end) {
    NSString *all = len ? [[NSString alloc] initWithBytes:text length:len encoding:NSUTF8StringEncoding] : nil;
    if (!all.length) return @"";
    if (all.length > most) {
        NSUInteger at = keep_end ? all.length - most : most;
        at = [all rangeOfComposedCharacterSequenceAtIndex:at].location;
        all = keep_end ? [all substringFromIndex:at] : [all substringToIndex:at];
    }
    NSCharacterSet *spaces = NSCharacterSet.whitespaceAndNewlineCharacterSet;
    // A space comes only after something that was left out, so this is enough.
    NSMutableData *room = [NSMutableData dataWithLength:all.length * sizeof(unichar)];
    unichar *out = room.mutableBytes;
    NSUInteger n = 0;
    bool space = false;
    for (NSUInteger i = 0; i < all.length; i++) {
        unichar c = [all characterAtIndex:i];
        if (turns_text(c)) continue;
        if ([spaces characterIsMember:c] || c < 32 || (c >= 127 && c < 160)) {
            space = true;
            continue;
        }
        if (space && n) out[n++] = ' ';
        space = false;
        out[n++] = c;
    }
    return [NSString stringWithCharacters:out length:n];
}

// The first letter decides, as it does for any paragraph.
static bool from_right(NSString *text) {
    NSCharacterSet *letters = NSCharacterSet.letterCharacterSet;
    for (NSUInteger i = 0; i < text.length; i++) {
        unichar c = [text characterAtIndex:i];
        if ((c >= 0x0590 && c <= 0x08FF) || (c >= 0xFB1D && c <= 0xFDFF) || (c >= 0xFE70 && c <= 0xFEFC)) return true;
        if ([letters characterIsMember:c]) return false;
    }
    return false;
}

static NSAttributedString *dressed(NSString *text, NSFont *font, bool right) {
    CTWritingDirection way = right ? kCTWritingDirectionRightToLeft : kCTWritingDirectionLeftToRight;
    CTParagraphStyleSetting setting = {kCTParagraphStyleSpecifierBaseWritingDirection, sizeof way, &way};
    CTParagraphStyleRef style = CTParagraphStyleCreate(&setting, 1);
    // The colour is the one that the drawing has at that moment.
    NSDictionary *how = @{(id)kCTFontAttributeName : font, (id)kCTParagraphStyleAttributeName : (__bridge id)style,
                          (id)kCTForegroundColorFromContextAttributeName : @YES};
    CFRelease(style);
    return [[NSAttributedString alloc] initWithString:text attributes:how];
}

static id line_of(NSString *text, NSFont *font, bool right) {
    return CFBridgingRelease(CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)dressed(text, font, right)));
}

static CGFloat width_of(id line) { return CTLineGetTypographicBounds((__bridge CTLineRef)line, NULL, NULL, NULL); }

static NSString *trimmed(NSString *text) { return [text stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceCharacterSet]; }

// One line with "…" where the rest was. Whole words go until it fits. A line that is one long word loses letters.
static id cut_line(NSString *text, NSFont *font, bool right, CGFloat room, bool cut_start) {
    NSString *left = trimmed(text);
    for (;;) {
        id line = line_of(cut_start ? [@"…" stringByAppendingString:left] : [left stringByAppendingString:@"…"], font, right);
        if (width_of(line) <= room) return line;
        NSRange space = [left rangeOfString:@" " options:cut_start ? 0 : NSBackwardsSearch];
        if (space.location == NSNotFound) {
            id dots = line_of(@"…", font, right);
            CTLineRef cut = CTLineCreateTruncatedLine((__bridge CTLineRef)line_of(left, font, right), room - width_of(dots),
                                                      cut_start ? kCTLineTruncationStart : kCTLineTruncationEnd, (__bridge CTLineRef)dots);
            return cut ? CFBridgingRelease(cut) : dots;
        }
        left = trimmed(cut_start ? [left substringFromIndex:space.location] : [left substringToIndex:space.location]);
    }
}

// Lines are broken from the very start, also when that is cut: so they stay as they are while more is said.
static NSArray *lines_of(NSString *text, NSFont *font, bool right, CGFloat room, bool cut_start) {
    NSMutableArray<NSString *> *parts = [NSMutableArray array];
    NSAttributedString *all = dressed(text, font, right);
    CTTypesetterRef setter = CTTypesetterCreateWithAttributedString((__bridge CFAttributedStringRef)all);
    for (CFIndex at = 0, end = (CFIndex)text.length; setter && at < end;) {
        CFIndex n = CTTypesetterSuggestLineBreak(setter, at, room);
        if (n < 1) n = 1;
        [parts addObject:[text substringWithRange:NSMakeRange((NSUInteger)at, (NSUInteger)n)]];
        at += n;
    }
    if (setter) CFRelease(setter);
    NSUInteger over = parts.count > LINES_MOST ? parts.count - LINES_MOST : 0, first = cut_start ? over : 0;
    NSMutableArray *lines = [NSMutableArray array];
    for (NSUInteger i = first; i < parts.count && i < first + LINES_MOST; i++) {
        bool cut = over && i == (cut_start ? first : LINES_MOST - 1);
        [lines addObject:cut ? cut_line(parts[i], font, right, room, cut_start) : line_of(trimmed(parts[i]), font, right)];
    }
    return lines;
}

static void draw_line(CGContextRef to, id line, CGFloat x, CGFloat y) {
    CGContextSetTextPosition(to, x, y);
    CTLineDraw((__bridge CTLineRef)line, to);
}

@implementation TalkKeySheet {
    Wishes wishes;
    NSArray *lines;
    id head, tail;
    bool right, below;
}

- (instancetype)initWithLook:(uint32_t)look title:(NSString *)title words:(NSString *)words hint:(NSString *)hint dark:(bool)dark wishes:(Wishes)how {
    if (!(self = [super init])) return nil;
    _look = look < LOOKS ? look : LOOK_TROUBLE;
    _title = title, _words = words, _hint = hint, _dark = dark, wishes = how;
    CGFloat room = WIDE - 2 * SIDE;
    NSFont *body = [NSFont systemFontOfSize:17 weight:NSFontWeightRegular];
    // What Fae says has the letters that she has in the window.
    if (_look == LOOK_ANSWER) {
        NSFontDescriptor *hers = [body.fontDescriptor fontDescriptorWithDesign:NSFontDescriptorSystemDesignSerif];
        body = (hers ? [NSFont fontWithDescriptor:hers size:17.5] : nil) ?: body;
    }
    right = from_right(words);
    _water = _look == LOOK_LISTENING || _look == LOOK_WRITING;
    lines = lines_of(words, body, right, room, _look != LOOK_ANSWER);

    NSFont *small = [NSFont systemFontOfSize:12 weight:NSFontWeightMedium], *smallest = [NSFont systemFontOfSize:11 weight:NSFontWeightRegular];
    CGFloat beside = room - 16;
    head = title.length ? line_of(title, small, from_right(title)) : nil;
    tail = hint.length ? line_of(hint, smallest, from_right(hint)) : nil;
    // The hint has a line of its own only when the first one is too full for both.
    below = tail && head && width_of(head) + width_of(tail) + 20 > beside;
    if (head && width_of(head) > beside) head = cut_line(title, small, from_right(title), beside, false);
    if (tail && width_of(tail) > (below ? room : beside)) tail = cut_line(hint, smallest, from_right(hint), below ? room : beside, false);
    // The empty line of water is as high as one line of words, so the mark does not jump when they come.
    CGFloat tall = TOP + HEAD + GAP + (CGFloat)lines.count * LINE + (_water ? WATER : 0) + (below ? GAP + 14 : 0) + (_water ? BOTTOM - 15 : BOTTOM);
    if (!lines.count && !_water) tall -= GAP;
    _size = CGSizeMake(WIDE, tall);
    return self;
}

- (bool)says:(uint32_t)look title:(NSString *)title words:(NSString *)words hint:(NSString *)hint dark:(bool)dark wishes:(Wishes)how {
    return _look == look && _dark == dark && wishes.still == how.still && wishes.plain == how.plain && wishes.strong == how.strong &&
           [_title isEqualToString:title] && [_words isEqualToString:words] && [_hint isEqualToString:hint];
}

// The fairy light.
- (void)light:(CGContextRef)to at:(CGPoint)at colour:(uint32_t)rgb halo:(uint32_t)soft glow:(CGFloat)glow {
    if (!wishes.plain) {
        CGFloat alphas[] = {0.6 * glow, 0.18 * glow, 0}, places[] = {0, 0.5, 1};
        CGGradientRef halo = gradient(soft, alphas, places, 3);
        CGContextDrawRadialGradient(to, halo, at, 0, at, 11, 0);
        CGGradientRelease(halo);
    }
    fill(to, rgb, 1);
    CGContextFillEllipseInRect(to, CGRectMake(at.x - 2.75, at.y - 2.75, 5.5, 5.5));
}

// How high the water stands above its rest, for a place from 0 to 1.
static CGFloat wave(CGFloat x, Moment now) {
    CGFloat ends = sin(M_PI * x), t = now.seconds, loud = pow(now.level, 1.4) * 17 * (1 - now.rest);
    CGFloat calm = 0.9 * (1 - now.rest);
    CGFloat swell = 0.62 * sin(x * 17 - t * 3.1) + 0.38 * sin(x * 31 + t * 4.3 + 1.1) * sin(x * 6 - t * 0.9);
    return pow(ends, 1.3) * (loud * swell + calm * sin(x * 9 - t * 1.2));
}

- (void)water:(CGContextRef)to at:(Moment)now from:(CGFloat)bottom colour:(uint32_t)rgb {
    CGFloat room = WIDE - 2 * SIDE, y = bottom + WATER / 2 + 2;
    CGMutablePathRef path = CGPathCreateMutable();
    // One that does not want things to move sees a straight line, and how loud it is by how much of it is lit.
    for (int i = 0; i <= 206; i++) {
        CGFloat x = i / 206.0, up = wishes.still ? 0 : wave(x, now);
        if (i) CGPathAddLineToPoint(path, NULL, SIDE + x * room, y + up);
        else CGPathMoveToPoint(path, NULL, SIDE, y + up);
    }
    CGPathRef line = CGPathCreateCopyByStrokingPath(path, NULL, 1.75, kCGLineCapRound, kCGLineJoinRound, 4);
    CGPathRelease(path);
    // Writing: the light goes along the line and back. Listening: it is where the voice is.
    CGFloat lit = _look == LOOK_WRITING && !wishes.still ? 0.5 - 0.36 * cos(now.seconds * 2.1) : 0.5;
    CGFloat reach = _look == LOOK_WRITING ? 0.2 : wishes.still ? 0.08 + 0.4 * now.level : 0.25;
    bool voice = _look == LOOK_LISTENING && !wishes.still;
    CGFloat dim = voice ? 0.85 : 0.25, alphas[] = {0, dim, 1, dim, 0};
    CGFloat places[] = {0, fmax(lit - reach, 0.02), lit, fmin(lit + reach, 0.98), 1};
    CGGradientRef shade = gradient(rgb, alphas, places, 5);
    CGContextSaveGState(to);
    CGContextAddPath(to, line);
    CGContextClip(to);
    CGContextDrawLinearGradient(to, shade, CGPointMake(SIDE, 0), CGPointMake(SIDE + room, 0), 0);
    CGContextRestoreGState(to);
    CGGradientRelease(shade);
    CGPathRelease(line);
}

- (void)drawIn:(CGContextRef)to at:(Moment)now {
    const Colours *c = _dark ? &DARK : &LIGHT;
    CGRect all = {CGPointZero, _size};
    CGContextSaveGState(to);
    CGPathRef sheet = CGPathCreateWithRoundedRect(all, CORNER, CORNER, NULL);
    CGContextAddPath(to, sheet);
    CGContextClip(to);
    CGPathRelease(sheet);
    fill(to, c->sheet, 1);
    CGContextFillRect(to, all);
    CGFloat alphas[] = {1, 0}, places[] = {0, 1};
    CGGradientRef dawn = gradient(c->top, alphas, places, 2);
    CGContextDrawLinearGradient(to, dawn, CGPointMake(0, _size.height), CGPointZero, 0);
    CGGradientRelease(dawn);

    CGPathRef edge = CGPathCreateWithRoundedRect(CGRectInset(all, 0.5, 0.5), CORNER - 0.5, CORNER - 0.5, NULL);
    CGColorRef rim = colour(wishes.strong ? c->strong_edge : c->edge, 1);
    CGContextSetStrokeColorWithColor(to, rim);
    CGContextSetLineWidth(to, 1);
    CGContextAddPath(to, edge);
    CGContextStrokePath(to);
    CGColorRelease(rim);
    CGPathRelease(edge);

    uint32_t light = _look == LOOK_TROUBLE ? c->heather : c->accent;
    CGFloat y = _size.height - TOP - HEAD + 4;
    [self light:to at:CGPointMake(SIDE + 3, y + 4.25) colour:light halo:_look == LOOK_TROUBLE ? c->warm_glow : c->glow glow:_look == LOOK_LISTENING && !wishes.still ? 0.7 + 0.6 * now.level : 1];
    CGContextSetTextMatrix(to, CGAffineTransformIdentity);
    fill(to, c->muted, 1);
    if (head) draw_line(to, head, SIDE + 16, y);
    fill(to, c->muted, 0.85);
    if (tail && !below) draw_line(to, tail, WIDE - SIDE - width_of(tail), y);
    if (tail && below) draw_line(to, tail, SIDE, BOTTOM);
    y = _size.height - TOP - HEAD - GAP;
    fill(to, c->ink, 1);
    for (id line in lines) {
        draw_line(to, line, right ? WIDE - SIDE - width_of(line) : SIDE, y - 18);
        y -= LINE;
    }
    if (_water) [self water:to at:now from:y - WATER colour:c->accent];
    CGContextRestoreGState(to);
}
@end

uint32_t talk_key_picture(uint32_t look, const uint8_t *title, size_t title_len, const uint8_t *words, size_t words_len,
                          const uint8_t *hint, size_t hint_len, uint32_t dark, const uint8_t *path, size_t path_len) {
    if (!path_len) return 0;
    @autoreleasepool {
        TalkKeySheet *sheet = [[TalkKeySheet alloc] initWithLook:look
                                                           title:talk_key_plain(title, title_len, SHORT_MOST, false)
                                                           words:talk_key_plain(words, words_len, WORDS_MOST, look != LOOK_ANSWER)
                                                            hint:talk_key_plain(hint, hint_len, SHORT_MOST, false)
                                                            dark:dark != 0
                                                          wishes:(Wishes){false, false, false}];
        size_t w = (size_t)sheet.size.width * 2, h = (size_t)sheet.size.height * 2;
        CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        CGContextRef to = CGBitmapContextCreate(NULL, w, h, 8, 0, space, (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
        CGColorSpaceRelease(space);
        if (!to) return 0;
        CGContextScaleCTM(to, 2, 2);
        [sheet drawIn:to at:(Moment){.seconds = 1.05, .level = 0.68f, .rest = look == LOOK_WRITING ? 0.86f : 0}];
        CGImageRef image = CGBitmapContextCreateImage(to);
        CGContextRelease(to);
        CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, path, (CFIndex)path_len, false);
        CGImageDestinationRef file = url ? CGImageDestinationCreateWithURL(url, CFSTR("public.png"), 1, NULL) : NULL;
        bool done = false;
        if (file && image) {
            CGImageDestinationAddImage(file, image, NULL);
            done = CGImageDestinationFinalize(file);
        }
        if (file) CFRelease(file);
        if (url) CFRelease(url);
        CGImageRelease(image);
        return done;
    }
}
