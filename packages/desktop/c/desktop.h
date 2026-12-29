#pragma once
#include <stddef.h>
#include <stdint.h>

// The keys that are down: 1 Command, 2 Shift, 4 Option, 8 Control. -1 where this cannot be known, or while none of the
// app's windows has the keyboard; `out` is not written then.
//
// `out` is where the pointer is in that window, as a part of its width and of its height from the top left, and how many
// seconds ago any other key went down.
//
// Only for the thread that draws. It asks for no permission and sees no key by name.
int32_t desktop_held(float *out, size_t len);

// Brings the app with this number to the front, when it is still running and `part` is in the path of its program.
// 1 when it is, and 0 when there is no such app or where this cannot be done.
uint32_t desktop_bring(uint32_t pid, const uint8_t *part, size_t len);

// 1 when some part of one of the app's windows can be seen, or where this cannot be known, and 0 when none can.
//
// Only for the thread that draws.
uint32_t desktop_seen(void);

// Which of the keys that go with others are down now, as in desktop_held, with or without a window. 0 where this
// cannot be known. It asks for no permission.
uint32_t desktop_down(void);
