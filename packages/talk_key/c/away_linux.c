// Whether the screen is locked or the computer goes to sleep. It listens to those who know and asks nobody again and again.
//
// What is not noticed: lockers that tell nobody, such as i3lock, swaylock and hyprlock without anything around them. The
// computer going to sleep is noticed with those as well. Nothing holds the sleep up: what the microphone may still hear in
// that moment is wiped when the computer wakes, because the message is waiting then, and so is the clock of the engine.
#include "bus_linux.h"
#include "engine.h"
#include "linux.h"
#include "threads.h"
#include <poll.h>
#include <stdio.h>

static const char LOCKED[] = "The screen is locked, so the microphone is closed.";
static const char SLEPT[] = "The computer went to sleep, so the microphone was closed.";
static const char LOGIN[] = "org.freedesktop.login1", PROPERTIES[] = "org.freedesktop.DBus.Properties";
static const int64_t KEEP_NS = 30000000000;
enum { ANSWER_MS = 500, FIRST_MS = 500, WAKE_MS = 5000 };

static struct {
    Lock lock;
    bool running, known;
    int64_t looked;
    // `seat`: another person has the screen, or the login says that it is locked. `saver`: one of the screen savers says so.
    bool seat, saver, asleep;
} box = {.lock = LOCK_OPEN};

// Whoever has one of these names tells when it covers the screen. Nobody is started only to be asked.
static const struct { const char *name, *path; } savers[] = {
    {"org.gnome.ScreenSaver", "/org/gnome/ScreenSaver"},           {"org.freedesktop.ScreenSaver", "/org/freedesktop/ScreenSaver"},
    {"org.cinnamon.ScreenSaver", "/org/cinnamon/ScreenSaver"},     {"org.mate.ScreenSaver", "/org/mate/ScreenSaver"},
    {"org.xfce.ScreenSaver", "/org/xfce/ScreenSaver"},
};
enum { SAVERS = sizeof savers / sizeof *savers };

static const char *why_held(void) { return box.asleep ? SLEPT : box.seat || box.saver ? LOCKED : NULL; }

static void settle(bool *what, bool is) {
    lock(&box.lock);
    const char *before = why_held();
    *what = is;
    const char *now = why_held();
    unlock(&box.lock);
    // At once, and not only when somebody looks.
    if (now && !before) talk_key_engine_shut(now);
}

static bool truth(const Bus *bus, DBusMessageIter *at, bool otherwise) {
    unsigned yes = otherwise;
    if (bus->message_iter_get_arg_type(at) == BOOLEAN) bus->message_iter_get_basic(at, &yes);
    return yes;
}

// How our session stands. Where nobody knows, nothing is locked.
static void ask_login(const Bus *bus, DBusConnection *on) {
    Call call = talk_key_call(LOGIN, "/org/freedesktop/login1/session/auto", PROPERTIES, "GetAll");
    talk_key_say(&call, "org.freedesktop.login1.Session");
    DBusMessage *answer = talk_key_ask_bus(on, &call, ANSWER_MS, NULL);
    DBusMessageIter all, one;
    bool locked = false, active = true;
    if (answer && bus->message_iter_init(answer, &all)) {
        if (talk_key_find(all, "LockedHint", &one)) locked = truth(bus, &one, false);
        if (talk_key_find(all, "Active", &one)) active = truth(bus, &one, true);
    }
    if (answer) bus->message_unref(answer);
    settle(&box.seat, locked || !active);
}

static void ask_savers(const Bus *bus, DBusConnection *on) {
    bool covered = false;
    for (int i = 0; i < SAVERS && !covered; i++) {
        Call call = talk_key_call(savers[i].name, savers[i].path, savers[i].name, "GetActive");
        bus->message_set_auto_start(call.message, 0);
        DBusMessage *answer = talk_key_ask_bus(on, &call, ANSWER_MS, NULL);
        DBusMessageIter one;
        if (answer && bus->message_iter_init(answer, &one)) covered = truth(bus, &one, false);
        if (answer) bus->message_unref(answer);
    }
    settle(&box.saver, covered);
}

static void hear(const Bus *bus, DBusConnection *system, DBusConnection *session) {
    bool login = false, saver = false;
    DBusMessage *m;
    DBusMessageIter first;
    while (system && (m = bus->connection_pop_message(system))) {
        if (bus->message_is_signal(m, "org.freedesktop.login1.Manager", "PrepareForSleep") && bus->message_iter_init(m, &first))
            settle(&box.asleep, truth(bus, &first, false));
        login |= bus->message_is_signal(m, PROPERTIES, "PropertiesChanged");
        bus->message_unref(m);
    }
    while (session && (m = bus->connection_pop_message(session))) {
        for (int i = 0; i < SAVERS; i++) saver |= bus->message_is_signal(m, savers[i].name, "ActiveChanged");
        bus->message_unref(m);
    }
    // Several may tell of the same, and not all of them mean us, so the signal is only a reason to ask.
    if (login) ask_login(bus, system);
    if (saver) ask_savers(bus, session);
}

static bool wanted(void) {
    lock(&box.lock);
    bool yes = now_ns() - box.looked < KEEP_NS;
    if (!yes) box.running = box.known = box.seat = box.saver = box.asleep = false;
    unlock(&box.lock);
    return yes;
}

static void watch(void) {
    const Bus *bus = talk_key_bus();
    DBusConnection *system = bus ? talk_key_bus_join(BUS_SYSTEM) : NULL, *session = bus ? talk_key_bus_join(BUS_SESSION) : NULL;
    if (system) {
        bus->bus_add_match(system, "type='signal',sender='org.freedesktop.login1',interface='org.freedesktop.login1.Manager',member='PrepareForSleep'", NULL);
        bus->bus_add_match(system, "type='signal',sender='org.freedesktop.login1',interface='org.freedesktop.DBus.Properties',arg0='org.freedesktop.login1.Session'", NULL);
        ask_login(bus, system);
    }
    if (session) {
        for (int i = 0; i < SAVERS; i++) {
            char rule[160];
            snprintf(rule, sizeof rule, "type='signal',interface='%s',member='ActiveChanged'", savers[i].name);
            bus->bus_add_match(session, rule, NULL);
        }
        ask_savers(bus, session);
    }
    lock(&box.lock);
    box.known = true;
    unlock(&box.lock);
    while (wanted()) {
        struct pollfd at[2] = {{.fd = -1, .events = POLLIN}, {.fd = -1, .events = POLLIN}};
        if (system) bus->connection_get_unix_fd(system, &at[0].fd);
        if (session) bus->connection_get_unix_fd(session, &at[1].fd);
        poll(at, 2, WAKE_MS);
        // A bus that went away is not waited for any more.
        if (system && !bus->connection_read_write(system, 0)) talk_key_bus_leave(system), system = NULL;
        if (session && !bus->connection_read_write(session, 0)) talk_key_bus_leave(session), session = NULL;
        hear(bus, system, session);
    }
    talk_key_bus_leave(system);
    talk_key_bus_leave(session);
}

static const char *look(bool *known) {
    lock(&box.lock);
    box.looked = now_ns();
    if (!box.running) {
        box.running = apart(watch);
        // Without the thread nobody ever knows more.
        box.known = !box.running;
    }
    *known = box.known;
    const char *why = why_held();
    unlock(&box.lock);
    return why;
}

const char *talk_key_away(void) {
    bool known;
    return look(&known);
}

const char *talk_key_away_now(void) {
    bool known;
    const char *why = look(&known);
    for (int ms = 0; !known && ms < FIRST_MS; ms += 5) {
        rest_ms(5);
        why = look(&known);
    }
    return why;
}
