// Windows and Linux have no mark of their own: the card is drawn elsewhere.
#include "talk_key.h"

void talk_key_show(uint32_t look, const uint8_t *title, size_t title_len, const uint8_t *words, size_t words_len,
                   const uint8_t *hint, size_t hint_len, uint32_t dark) {
    (void)look, (void)title, (void)title_len, (void)words, (void)words_len, (void)hint, (void)hint_len, (void)dark;
}

void talk_key_hide(void) {}
uint32_t talk_key_clicked(void) { return 0; }

uint32_t talk_key_picture(uint32_t look, const uint8_t *title, size_t title_len, const uint8_t *words, size_t words_len,
                          const uint8_t *hint, size_t hint_len, uint32_t dark, const uint8_t *path, size_t path_len) {
    (void)look, (void)title, (void)title_len, (void)words, (void)words_len, (void)hint, (void)hint_len, (void)dark;
    (void)path, (void)path_len;
    return 0;
}
