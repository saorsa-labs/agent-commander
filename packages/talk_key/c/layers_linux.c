// Whether this desktop lets a window stay above the others. It asks the way that libwayland does, but by hand, because
// that library has no limit of time, and because this is all that is needed: one question, and a list of names.
#include "linux.h"
#include "threads.h"
#include <poll.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

enum { UNKNOWN, HAS, HAS_NOT };
static const int64_t PATIENCE_NS = 500000000;

static int join(void) {
    const char *name = getenv("WAYLAND_DISPLAY"), *dir = getenv("XDG_RUNTIME_DIR");
    struct sockaddr_un to = {.sun_family = AF_UNIX};
    if (!name || !*name) name = "wayland-0";
    int len = *name == '/' ? snprintf(to.sun_path, sizeof to.sun_path, "%s", name) : dir ? snprintf(to.sun_path, sizeof to.sun_path, "%s/%s", dir, name) : -1;
    if (len <= 0 || (size_t)len >= sizeof to.sun_path) return -1;
    int door = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    if (door >= 0 && connect(door, (struct sockaddr *)&to, sizeof to)) close(door), door = -1;
    return door;
}

static int ask(int door) {
    // The display is 1. Its request 1 makes the list, which is to be 2, and its request 0 is answered to 3 after all before it.
    static const uint32_t request[] = {1, 12 << 16 | 1, 2, 1, 12 << 16 | 0, 3};
    static const char WANTED[] = "zwlr_layer_shell_v1";
    // The longest event that there can be.
    uint32_t words[1 << 14];
    size_t have = 0;
    if (send(door, request, sizeof request, MSG_NOSIGNAL) != sizeof request) return UNKNOWN;
    for (int64_t until = now_ns() + PATIENCE_NS; now_ns() < until;) {
        poll(&(struct pollfd){.fd = door, .events = POLLIN}, 1, 50);
        ssize_t got = recv(door, (char *)words + have, sizeof words - have, 0);
        if (!got) return UNKNOWN;
        if (got > 0) have += (size_t)got;
        // To whom, then the length and which event it is, then what belongs to it.
        size_t at = 0;
        while (have - at >= 8) {
            const uint32_t *event = words + at / 4;
            size_t len = event[1] >> 16;
            if (len < 8 || len % 4) return UNKNOWN;
            if (len > have - at) break;
            if (event[0] == 3) return HAS_NOT;
            // One more name: its number, the length of the name with its zero, the name.
            if (event[0] == 2 && len >= 16 + sizeof WANTED && event[3] == sizeof WANTED && !memcmp(event + 4, WANTED, sizeof WANTED)) return HAS;
            at += len;
        }
        memmove(words, (char *)words + at, have - at);
        have -= at;
    }
    return UNKNOWN;
}

uint32_t talk_key_only_notices(void) {
    static _Atomic int known;
    if (!talk_key_wayland()) return 0;
    static _Atomic int tries;
    // A desktop that does not answer is not waited for again and again.
    if (atomic_load(&known) == UNKNOWN && atomic_fetch_add(&tries, 1) < 2) {
        int door = join();
        if (door >= 0) atomic_store(&known, ask(door)), close(door);
    }
    // When nobody knows, a notice does no harm, but a window that takes the keyboard does.
    return atomic_load(&known) != HAS;
}
