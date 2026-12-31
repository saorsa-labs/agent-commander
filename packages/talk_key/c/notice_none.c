// The Mac and Windows have no notices from here: a card stands over the other apps.
#include "talk_key.h"

uint32_t talk_key_only_notices(void) { return 0; }
void talk_key_notice(const uint8_t *title, size_t title_len, const uint8_t *words, size_t words_len) {
    (void)title, (void)title_len, (void)words, (void)words_len;
}
void talk_key_notice_end(void) {}
uint32_t talk_key_noticed(void) { return 0; }
