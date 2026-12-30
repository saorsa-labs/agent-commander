// Between the parts of the microphone. Whatever is not static has the name of the package in front, because everything
// that the app is made of shares one set of names.
#pragma once
#include "talk_key.h"
#include <stdbool.h>

enum { RATE = 16000 };

typedef enum { ALL_WELL, START_AGAIN, GIVE_UP } Health;

// Whatever drives talk_key_engine_record. All words are constants, so that they can be read at any time.
typedef struct {
    // NULL when it may be opened, talk_key_still_asking while the person has not decided, else why not. Never waits.
    // Only with `ask` may the system put the question.
    const char *(*allowed)(bool ask);
    // NULL when it runs, else why not.
    const char *(*start)(uint32_t ticket);
    // After this nothing records, and nothing that was recorded is left in the device. Also called after a start that failed.
    void (*stop)(void);
    // Called about ten times a second while it runs. START_AGAIN with a word means that it stopped answering.
    Health (*check)(const char **why);
} Device;

extern const char talk_key_still_asking[];
extern const char talk_key_not_asked[];
extern const char talk_key_not_allowed[];
// Only after this word is it tried again.
extern const char talk_key_not_started[];
extern const Device talk_key_real_device;

// Whether this ticket still counts. A device asks before it touches a buffer that may be gone.
bool talk_key_engine_wants(uint32_t ticket);
// What comes with a ticket that no longer counts leaves nothing behind.
void talk_key_engine_record(uint32_t ticket, const float *samples, size_t n);
void talk_key_engine_shut(const char *why);
