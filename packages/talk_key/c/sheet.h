// The sheet that the mark shows, as a drawing. It knows nothing of windows, so a picture of it is the same drawing.
#pragma once
#include "talk_key.h"
#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>

// What the person has asked of the whole system.
typedef struct {
    bool still, plain, strong;
} Wishes;

// What moves while it is shown.
typedef struct {
    double seconds;
    // From 0 to 1: how loud it is, and how far the line has come to rest.
    float level, rest;
} Moment;

@interface TalkKeySheet : NSObject
@property(readonly) uint32_t look;
@property(readonly) bool dark;
@property(readonly) CGSize size;
// Whether it has the line that moves.
@property(readonly) bool water;
@property(readonly) NSString *title, *words, *hint;
- (instancetype)initWithLook:(uint32_t)look title:(NSString *)title words:(NSString *)words hint:(NSString *)hint dark:(bool)dark wishes:(Wishes)wishes;
- (bool)says:(uint32_t)look title:(NSString *)title words:(NSString *)words hint:(NSString *)hint dark:(bool)dark wishes:(Wishes)wishes;
// With the origin at the bottom left.
- (void)drawIn:(CGContextRef)to at:(Moment)now;
@end

// Plain text in one line: no ends of lines, no marks that turn the direction, and no more than `most`, from the end or the start.
NSString *talk_key_plain(const uint8_t *text, size_t len, size_t most, bool keep_end);
enum { SHORT_MOST = 200, WORDS_MOST = 8000 };
