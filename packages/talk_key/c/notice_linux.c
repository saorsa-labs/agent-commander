// One notice of the desktop, for GNOME on Wayland. A thread of its own talks to the desktop, so nobody waits here.
#include "bus_linux.h"
#include "linux.h"
#include "threads.h"
#include <poll.h>
#include <stdio.h>
#include <sys/eventfd.h>
#include <unistd.h>

static const char NOTICES[] = "org.freedesktop.Notifications", PATH[] = "/org/freedesktop/Notifications";
static const int64_t BETWEEN_NS = 1000000000, IDLE_NS = 10000000000;
// GNOME shows nothing that is less than normal.
enum { NORMAL = 1 };
enum { TITLE_MOST = 200, WORDS_MOST = 1000, CALL_MS = 3000 };

static struct {
    Lock lock;
    bool running, clicked, wanted, changed;
    int bell;
    char title[TITLE_MOST + 1], words[WORDS_MOST + 1];
} box = {.lock = LOCK_OPEN, .bell = -1};

// Only for the thread.
static struct { const Bus *bus; DBusConnection *on; uint32_t id; bool markup; } n;

// Plain text: no marks that turn the direction, no half letters, three dots where it was cut, and ends of lines only with `lines`.
static void plain(char *to, size_t most, const uint8_t *text, size_t len, bool lines) {
    size_t out = 0;
    for (size_t i = 0; i < len;) {
        uint8_t c = text[i];
        size_t size = c < 0x80 ? 1 : c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : 2;
        if (i + size > len) break;
        uint32_t sign = size == 1 ? c : c & (0x7F >> size);
        for (size_t k = 1; k < size; k++) sign = sign << 6 | (text[i + k] & 0x3F);
        bool turns = sign == 0x200E || sign == 0x200F || sign == 0x061C || (sign >= 0x202A && sign <= 0x202E) || (sign >= 0x2066 && sign <= 0x2069);
        bool gap = (sign < 0x20 && !(lines && sign == '\n')) || (sign >= 0x7F && sign < 0xA0) || sign == 0x2028 || sign == 0x2029;
        if (!turns) {
            if (out + size > most - 3) {
                memcpy(to + out, "\u2026", 3), out += 3;
                break;
            }
            if (gap) to[out++] = ' ';
            else memcpy(to + out, text + i, size), out += size;
        }
        i += size;
    }
    to[out] = 0;
}

// Some desktops read the words as HTML, and what somebody said is none.
static void escape(char *to, const char *text) {
    for (; *text; text++) {
        const char *as = *text == '&' ? "&amp;" : *text == '<' ? "&lt;" : *text == '>' ? "&gt;" : NULL;
        if (as) to = stpcpy(to, as);
        else *to++ = *text;
    }
    *to = 0;
}

static bool can_markup(void) {
    DBusMessageIter list, one;
    bool yes = false;
    Call call = talk_key_call(NOTICES, PATH, NOTICES, "GetCapabilities");
    DBusMessage *answer = talk_key_ask_bus(n.on, &call, CALL_MS, NULL);
    if (!answer) return false;
    if (n.bus->message_iter_init(answer, &list) && n.bus->message_iter_get_arg_type(&list) == ARRAY)
        for (n.bus->message_iter_recurse(&list, &one); n.bus->message_iter_get_arg_type(&one) == STRING; n.bus->message_iter_next(&one))
            yes |= !strcmp(talk_key_word(&one), "body-markup");
    n.bus->message_unref(answer);
    return yes;
}

static void show(const char *title, const char *words) {
    static char safe[WORDS_MOST * 5 + 1];
    DBusMessageIter list;
    uint8_t urgency = NORMAL;
    uint32_t yes = 1;
    int32_t until_they_like = -1;
    const char *actions[] = {"default", "Open"}, *entry = APP_ID;
    if (n.markup) escape(safe, words);
    Call call = talk_key_call(NOTICES, PATH, NOTICES, "Notify");
    talk_key_say(&call, "MootStone");
    talk_key_say_number(&call, n.id);
    talk_key_say(&call, "");
    talk_key_say(&call, title);
    talk_key_say(&call, n.markup ? safe : words);
    n.bus->message_iter_open_container(&call.at, ARRAY, "s", &list);
    for (int i = 0; i < 2; i++) n.bus->message_iter_append_basic(&list, STRING, &actions[i]);
    n.bus->message_iter_close_container(&call.at, &list);
    n.bus->message_iter_open_container(&call.at, ARRAY, "{sv}", &list);
    // What somebody said must not stay in a list, and nobody has to hear that they were heard.
    talk_key_pair(&list, "transient", BOOLEAN, &yes);
    talk_key_pair(&list, "suppress-sound", BOOLEAN, &yes);
    talk_key_pair(&list, "urgency", BYTE, &urgency);
    talk_key_pair(&list, "desktop-entry", STRING, &entry);
    n.bus->message_iter_close_container(&call.at, &list);
    n.bus->message_iter_append_basic(&call.at, INT32, &until_they_like);
    DBusMessage *answer = talk_key_ask_bus(n.on, &call, CALL_MS, NULL);
    memset(safe, 0, sizeof safe);
    if (!answer) return;
    DBusMessageIter at;
    if (n.bus->message_iter_init(answer, &at) && n.bus->message_iter_get_arg_type(&at) == UINT32) n.bus->message_iter_get_basic(&at, &n.id);
    n.bus->message_unref(answer);
}

static void take_away(void) {
    if (!n.id) return;
    Call call = talk_key_call(NOTICES, PATH, NOTICES, "CloseNotification");
    talk_key_say_number(&call, n.id);
    talk_key_send(n.on, &call);
    n.id = 0;
}

static void hear(void) {
    DBusMessage *m;
    DBusMessageIter at;
    while ((m = n.bus->connection_pop_message(n.on))) {
        uint32_t id = 0;
        if (n.bus->message_iter_init(m, &at) && n.bus->message_iter_get_arg_type(&at) == UINT32) n.bus->message_iter_get_basic(&at, &id);
        if (id && id == n.id && n.bus->message_is_signal(m, NOTICES, "ActionInvoked") && n.bus->message_iter_next(&at) && !strcmp(talk_key_word(&at), "default")) {
            lock(&box.lock);
            box.clicked = true;
            unlock(&box.lock);
        }
        // Then the next one is a new one.
        if (id && id == n.id && n.bus->message_is_signal(m, NOTICES, "NotificationClosed")) n.id = 0;
        n.bus->message_unref(m);
    }
}

static void run(void) {
    static char title[TITLE_MOST + 1], words[WORDS_MOST + 1];
    n.bus = talk_key_bus(), n.id = 0;
    n.on = n.bus ? talk_key_bus_join(BUS_SESSION) : NULL;
    if (n.on) {
        n.bus->bus_add_match(n.on, "type='signal',sender='org.freedesktop.Notifications',interface='org.freedesktop.Notifications'", NULL);
        n.markup = can_markup();
    }
    int64_t shown = 0, busy = now_ns();
    for (bool alive = n.on != NULL;;) {
        lock(&box.lock);
        int64_t now = now_ns();
        bool end = !box.wanted && box.changed, next = box.wanted && box.changed && now - shown >= BETWEEN_NS;
        if (end || next) box.changed = false, busy = now;
        if (next) memcpy(title, box.title, sizeof title), memcpy(words, box.words, sizeof words);
        bool over = !alive || (!box.wanted && !box.changed && now - busy > IDLE_NS);
        int wait = box.wanted && box.changed ? (int)((BETWEEN_NS - (now - shown)) / 1000000) + 1 : 5000;
        // The next one has a connection of its own as soon as this one says that it is gone.
        DBusConnection *on = n.on;
        if (over) box.running = false;
        unlock(&box.lock);
        if (over) {
            talk_key_bus_leave(on);
            return;
        }
        if (end) take_away();
        if (next) {
            show(title, words);
            memset(title, 0, sizeof title), memset(words, 0, sizeof words);
            shown = now_ns();
        }
        if (end || next) continue;
        struct pollfd at[2] = {{.fd = box.bell, .events = POLLIN}, {.fd = -1, .events = POLLIN}};
        n.bus->connection_get_unix_fd(n.on, &at[1].fd);
        poll(at, 2, wait);
        uint64_t rings;
        if (at[0].revents && read(box.bell, &rings, sizeof rings) < 0) rest_ms(10);
        alive = n.bus->connection_read_write(n.on, 0);
        hear();
    }
}

static void order_held(bool wanted) {
    uint64_t once = 1;
    box.wanted = wanted, box.changed = true;
    if (box.bell < 0) box.bell = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    if (box.bell < 0) return;
    if (!box.running) box.running = apart(run);
    else if (write(box.bell, &once, sizeof once) < 0) return;
}

void talk_key_notice(const uint8_t *title, size_t title_len, const uint8_t *words, size_t words_len) {
    char t[TITLE_MOST + 1], w[WORDS_MOST + 1];
    plain(t, TITLE_MOST, title, title_len, false);
    plain(w, WORDS_MOST, words, words_len, true);
    lock(&box.lock);
    if (!box.wanted || strcmp(t, box.title) || strcmp(w, box.words)) {
        memcpy(box.title, t, sizeof t), memcpy(box.words, w, sizeof w);
        order_held(true);
    }
    unlock(&box.lock);
}

void talk_key_notice_end(void) {
    lock(&box.lock);
    if (box.wanted) {
        memset(box.title, 0, sizeof box.title), memset(box.words, 0, sizeof box.words);
        order_held(false);
    }
    unlock(&box.lock);
}

uint32_t talk_key_noticed(void) {
    lock(&box.lock);
    bool yes = box.clicked;
    box.clicked = false;
    unlock(&box.lock);
    return yes;
}
