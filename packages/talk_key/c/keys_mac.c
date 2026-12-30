// Which keys are held, by looking and not by listening: no event tap and no monitor, so macOS has nothing to ask for.
#include "talk_key.h"
#include <ApplicationServices/ApplicationServices.h>
#include <Carbon/Carbon.h>
#include <pthread.h>
#include <string.h>

void talk_key_keys(uint64_t *both, size_t len) {
    static const CGEventType pressed[] = {kCGEventKeyDown, kCGEventLeftMouseDown, kCGEventRightMouseDown, kCGEventOtherMouseDown};
    // Apple does not say that this one may be asked from two threads at once.
    static pthread_mutex_t one = PTHREAD_MUTEX_INITIALIZER;
    if (len < 2) return;
    // Another program can keep a key from the session, so the keyboard itself is asked as well.
    CGEventFlags f = CGEventSourceFlagsState(kCGEventSourceStateCombinedSessionState) | CGEventSourceFlagsState(kCGEventSourceStateHIDSystemState);
    pthread_mutex_lock(&one);
    uint64_t secret = IsSecureEventInputEnabled() ? KEY_SECRET : 0;
    pthread_mutex_unlock(&one);
    // Whoever drags something and holds keys with it means that, and the press was before anything is counted here.
    for (uint32_t b = kCGMouseButtonLeft; b <= kCGMouseButtonCenter; b++)
        if (CGEventSourceButtonState(kCGEventSourceStateCombinedSessionState, b)) secret = KEY_SECRET;
    both[0] = (f & kCGEventFlagMaskCommand ? KEY_ONE : 0) | (f & kCGEventFlagMaskAlternate ? KEY_TWO : 0) |
              (f & (kCGEventFlagMaskShift | kCGEventFlagMaskControl) ? KEY_WRONG : 0) | secret;
    // Only what a person pressed. Dictation programs press a key of their own when Option goes down, so that no menu opens.
    both[1] = 0;
    for (size_t i = 0; i < sizeof pressed / sizeof *pressed; i++)
        both[1] += CGEventSourceCounterForEventType(kCGEventSourceStateHIDSystemState, pressed[i]);
}

uint32_t talk_key_names(uint8_t *hold, size_t hold_room, uint8_t *send, size_t send_room) {
    if (hold_room < KEYS_NAME_ROOM || send_room < KEYS_NAME_ROOM) return KEYS_UNKNOWN;
    static const char KEYS[] = "Command and Option";
    memcpy(hold, KEYS, sizeof KEYS);
    send[0] = 0;
    return KEYS_READY;
}
