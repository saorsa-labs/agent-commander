// Two ways to the keys. On X11 any program may see them. A Wayland desktop looks after them itself, and tells only of the
// shortcuts that the person allowed. The way of reading the devices themselves would need a right to read all that is typed
// anywhere, for every program of that person, so it is not here.
#include "bus_linux.h"
#include "linux.h"
#include <stdlib.h>

static bool says(const char *name) {
    const char *is = getenv(name);
    return is && *is;
}

bool talk_key_wayland(void) {
    const char *type = getenv("XDG_SESSION_TYPE");
    return says("WAYLAND_DISPLAY") || (type && !strcmp(type, "wayland"));
}

uint32_t talk_key_possible(void) {
    if (!talk_key_pulse_there()) return 0;
    // Whether the desktop has shortcuts for apps is only known when it is asked. Then talk_key_names tells.
    if (talk_key_wayland()) return talk_key_bus() && talk_key_bus_there();
    return says("DISPLAY") && talk_key_x11_there();
}

void talk_key_keys(uint64_t *both, size_t len) {
    if (len < 2) return;
    both[0] = both[1] = 0;
    if (talk_key_wayland()) talk_key_portal_keys(both);
    else if (says("DISPLAY")) talk_key_x11_keys(both);
}

uint32_t talk_key_names(uint8_t *hold, size_t hold_room, uint8_t *send, size_t send_room) {
    if (hold_room < KEYS_NAME_ROOM || send_room < KEYS_NAME_ROOM) return KEYS_UNKNOWN;
    *hold = *send = 0;
    if (talk_key_wayland()) return talk_key_portal_names((char *)hold, (char *)send);
    if (says("DISPLAY")) return talk_key_x11_names((char *)hold, (char *)send);
    put((char *)hold, "There is no desktop here.");
    return KEYS_REFUSED;
}
