// Between keys_portal.c, which keeps what is pressed, and portal_linux.c, which speaks with the desktop.
#pragma once
#include "linux.h"

// A shortcut that is held for longer than `most` was let go, and we were not told.
typedef struct { const char *id, *words, *keys; uint64_t bits; int64_t most; } Shortcut;
enum { TALK, SEND, BOTH };
extern const Shortcut talk_key_shortcuts[BOTH];

// From the first word to the desktop until it is over. Gives back why there are no keys, or NULL when there were some.
const char *talk_key_portal_live(void);

void talk_key_portal_tell(uint32_t stands, const char *hold, const char *send);
void talk_key_portal_moved(const char *id, bool down);
bool talk_key_portal_looked_within(int64_t ns);
// The keys as the desktop calls them, in the way that people write them.
void talk_key_portal_readable(char to[NAME_MOST], const char *said);
