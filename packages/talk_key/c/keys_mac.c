// Which keys are held, by looking and not by listening: no event tap and no monitor, so macOS has nothing to ask for.
#include "talk_key.h"
#include <ApplicationServices/ApplicationServices.h>
#include <Carbon/Carbon.h>
#include <pthread.h>

void talk_key_keys(uint64_t *both, size_t len) {
    static const CGEventType pressed[] = {kCGEventKeyDown, kCGEventLeftMouseDown, kCGEventRightMouseDown, kCGEventOtherMouseDown};
    // Apple does not say that this one may be asked from two threads at once.
    static pthread_mutex_t one = PTHREAD_MUTEX_INITIALIZER;
    if (len < 2) return;
    // Another program can keep a key from the session, so the keyboard itself is asked as well.
    CGEventFlags f = CGEventSourceFlagsState(kCGEventSourceStateCombinedSessionState) | CGEventSourceFlagsState(kCGEventSourceStateHIDSystemState);
    pthread_mutex_lock(&one);
    uint64_t secret = IsSecureEventInputEnabled() ? 16 : 0;
    pthread_mutex_unlock(&one);
    // Whoever drags something and holds keys with it means that, and the press was before anything is counted here.
    for (uint32_t b = kCGMouseButtonLeft; b <= kCGMouseButtonCenter; b++)
        if (CGEventSourceButtonState(kCGEventSourceStateCombinedSessionState, b)) secret = 16;
    both[0] = (f & kCGEventFlagMaskCommand ? 1 : 0) | (f & kCGEventFlagMaskShift ? 2 : 0) |
              (f & kCGEventFlagMaskAlternate ? 4 : 0) | (f & kCGEventFlagMaskControl ? 8 : 0) | secret;
    // Only what a person pressed. Dictation programs press a key of their own when Option goes down, so that no menu opens.
    both[1] = 0;
    for (size_t i = 0; i < sizeof pressed / sizeof *pressed; i++)
        both[1] += CGEventSourceCounterForEventType(kCGEventSourceStateHIDSystemState, pressed[i]);
}
