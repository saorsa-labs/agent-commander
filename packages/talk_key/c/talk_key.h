// What Blood calls. There is one microphone and one mark in a program.
#pragma once
#include <stddef.h>
#include <stdint.h>

// 0 where nothing here can work. Looks only at what is there, and starts nothing.
uint32_t talk_key_possible(void);

// The keys, from one worker. It asks for no permission. macOS is only looked at. Windows and Linux tell of every key as it
// goes down, and of that nothing is kept but what stands here: which one it was is forgotten at once.
//
// The first look begins it. When nobody has looked for 2 seconds it ends, and nothing is told any more.
enum {
    KEY_ONE = 1,     // Command, or Ctrl
    KEY_WRONG = 2,   // Shift, and any other that is held with others but is neither of ours
    KEY_TWO = 4,     // Option, or the left Alt. The right one is KEY_WRONG, because it types letters on many keyboards
    KEY_SECRET = 16, // the system keeps typing secret, or a mouse button is held
    KEY_SEND = 32,   // what stands for pressing both twice is held, where the desktop looks after the keys
};
// First which of these are held, then how many ordinary keys and mouse buttons a person pressed so far.
void talk_key_keys(uint64_t *both, size_t len);

// How the keys are called here. Never waits.
enum { KEYS_UNKNOWN, KEYS_READY, KEYS_REFUSED, KEYS_NAME_ROOM = 256 };
// KEYS_READY: `hold` is what to hold, such as "Command and Option", and `send` what sends, or empty where both are pressed twice.
// KEYS_REFUSED: `hold` says why. KEYS_UNKNOWN: the desktop is still asking the person, or was not asked yet.
// Both end with a zero, and nothing is written where there is less room than KEYS_NAME_ROOM.
uint32_t talk_key_names(uint8_t *hold, size_t hold_room, uint8_t *send, size_t send_room);

// The microphone, from a worker. Only talk_key_why and talk_key_level never wait for anything.

// Both return OPEN or ASKING, or else less than 0: the length of the sentence in `why` that says why not, negated.
// There has to be room for 256.
enum { OPEN = 1, ASKING = 2, WHY_MOST = 256 };
// Settles whether the microphone may be used, and never opens it. Only this lets the system ask the person.
int32_t talk_key_ask(uint8_t *why, size_t room);
// Never makes the system ask. When it is open already it closes first, and what was not taken is gone.
int32_t talk_key_open(uint8_t *why, size_t room);
// How many samples it wrote, 0 when there are none yet, -1 when it is closed. 16000 in a second, one channel.
int64_t talk_key_take(float *samples, size_t room);
void talk_key_close(void);
size_t talk_key_why(uint8_t *text, size_t room);
// From 0 to 1, in steps that the ear takes for even.
float talk_key_level(void);

// How the permission of a pretend microphone stands.
enum { NEVER_ASKED, STILL_ASKED, ALLOWED, REFUSED };
// From now on, and for as long as the program runs, the microphone is a pretend one. There is no way back.
void talk_key_pretend(uint32_t stands);
// One turn of the audio thread of a pretend microphone. Does nothing to a real one.
void talk_key_pretend_turn(const float *samples, size_t n);

// The mark. Only for the main thread; from any other these three do nothing.

enum { LOOK_LISTENING, LOOK_WRITING, LOOK_WORDS, LOOK_ANSWER, LOOK_TROUBLE, LOOKS };

void talk_key_show(uint32_t look, const uint8_t *title, size_t title_len, const uint8_t *words, size_t words_len,
                   const uint8_t *hint, size_t hint_len, uint32_t dark);
void talk_key_hide(void);
// 1 once after somebody clicked it.
uint32_t talk_key_clicked(void);
// Where no window may stand over the others without taking the keyboard, the system's own notices do instead. Only for the
// main thread, as the mark is. Both texts are plain, whatever is in them.
// 1 on such a desktop.
uint32_t talk_key_only_notices(void);
// In the place of the one before.
void talk_key_notice(const uint8_t *title, size_t title_len, const uint8_t *words, size_t words_len);
void talk_key_notice_end(void);
// 1 once after somebody clicked it.
uint32_t talk_key_noticed(void);
// From any thread. Draws the same into a PNG, two pixels for each point, and shows nothing. 1 when the file was written.
uint32_t talk_key_picture(uint32_t look, const uint8_t *title, size_t title_len, const uint8_t *words, size_t words_len,
                          const uint8_t *hint, size_t hint_len, uint32_t dark, const uint8_t *path, size_t path_len);
