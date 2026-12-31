// For systems where this is not done yet.
#include "desktop.h"

int32_t desktop_held(float *out, size_t len) {
    (void)out, (void)len;
    return -1;
}

uint32_t desktop_bring(uint32_t pid, const uint8_t *part, size_t len) {
    (void)pid, (void)part, (void)len;
    return 0;
}

#ifndef _WIN32
void desktop_come(void) {}
#endif

uint32_t desktop_seen(void) {
    return 1;
}

uint32_t desktop_down(void) {
    return 0;
}

uint32_t desktop_tell(const uint8_t *title, size_t title_len, const uint8_t *words, size_t words_len) {
    (void)title, (void)title_len, (void)words, (void)words_len;
    return 0;
}

uint64_t desktop_woke(void) {
    return 0;
}

void desktop_attend(uint32_t on) {
    (void)on;
}
