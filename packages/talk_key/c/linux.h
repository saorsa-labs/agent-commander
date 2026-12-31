// Between the parts for Linux.
#pragma once
#include "talk_key.h"
#include <stdbool.h>
#include <string.h>

enum { NAME_MOST = KEYS_NAME_ROOM };

// Nobody has looked at the keys for as long as this, so nothing is told any more.
static const int64_t NOBODY_NS = 2000000000;

// Whether a Wayland desktop looks after this session. X11 may be there as well, for old programs only: the keys that are
// pressed in others do not get there.
bool talk_key_wayland(void);

// Both begin with the first look, each with a thread of its own, and both answer as talk_key_keys and talk_key_names do.
bool talk_key_x11_there(void);
void talk_key_x11_keys(uint64_t both[2]);
uint32_t talk_key_x11_names(char *hold, char *send);
void talk_key_portal_keys(uint64_t both[2]);
uint32_t talk_key_portal_names(char *hold, char *send);

bool talk_key_pulse_there(void);

// Why nobody can be meant to speak at this moment: the screen is locked, or the computer sleeps. Else NULL. Never waits.
// Each call keeps it going for half a minute more.
const char *talk_key_away(void);
// The same, but the first time it waits until that is known, and no longer than half a second.
const char *talk_key_away_now(void);

// The name of this app among the desktop's.
#define APP_ID "com.saorsalabs.mootstone"
// Makes sure that the desktop finds this app under that name. False when it has to be written and cannot be.
bool talk_key_entry(void);

static inline void put(char to[NAME_MOST], const char *text) {
    size_t len = strnlen(text, NAME_MOST - 1);
    // Never the first half of a letter.
    while (text[len] && ((unsigned char)text[len] & 0xC0) == 0x80) len--;
    memcpy(to, text, len);
    to[len] = 0;
}
