// For systems where this is not done yet. It opens nothing, not even a pretend microphone.
#include "talk_key.h"
#include <string.h>

static const char NOT_YET[] = "Speaking to this app is not possible on this system yet.";

static size_t say(uint8_t *text, size_t room) {
    size_t len = sizeof NOT_YET - 1;
    if (len > room) return 0;
    memcpy(text, NOT_YET, len);
    return len;
}

uint32_t talk_key_possible(void) { return 0; }

void talk_key_keys(uint64_t *both, size_t len) {
    for (size_t i = 0; i < len; i++) both[i] = 0;
}

uint32_t talk_key_names(uint8_t *hold, uint8_t *send) {
    memcpy(hold, NOT_YET, sizeof NOT_YET);
    send[0] = 0;
    return KEYS_REFUSED;
}

int32_t talk_key_ask(uint8_t *why, size_t room) { return -(int32_t)say(why, room); }
int32_t talk_key_open(uint8_t *why, size_t room) { return -(int32_t)say(why, room); }

int64_t talk_key_take(float *samples, size_t room) {
    (void)samples, (void)room;
    return -1;
}

void talk_key_close(void) {}
size_t talk_key_why(uint8_t *text, size_t room) { return say(text, room); }
float talk_key_level(void) { return 0; }
void talk_key_pretend(uint32_t stands) { (void)stands; }
void talk_key_pretend_turn(const float *samples, size_t n) { (void)samples, (void)n; }

void talk_key_show(uint32_t look, const uint8_t *title, size_t title_len, const uint8_t *words, size_t words_len,
                   const uint8_t *hint, size_t hint_len, uint32_t dark) {
    (void)look, (void)title, (void)title_len, (void)words, (void)words_len, (void)hint, (void)hint_len, (void)dark;
}

void talk_key_hide(void) {}
uint32_t talk_key_clicked(void) { return 0; }

uint32_t talk_key_only_notices(void) { return 0; }
void talk_key_notice(const uint8_t *title, size_t title_len, const uint8_t *words, size_t words_len) {
    (void)title, (void)title_len, (void)words, (void)words_len;
}
void talk_key_notice_end(void) {}
uint32_t talk_key_noticed(void) { return 0; }

uint32_t talk_key_picture(uint32_t look, const uint8_t *title, size_t title_len, const uint8_t *words, size_t words_len,
                          const uint8_t *hint, size_t hint_len, uint32_t dark, const uint8_t *path, size_t path_len) {
    (void)look, (void)title, (void)title_len, (void)words, (void)words_len, (void)hint, (void)hint_len, (void)dark;
    (void)path, (void)path_len;
    return 0;
}
