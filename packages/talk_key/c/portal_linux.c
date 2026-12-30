// What has to be said to the desktop's portal for the two shortcuts, in the thread of keys_portal.c.
#include "bus_linux.h"
#include "portal.h"
#include "threads.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static const char DESKTOP[] = "org.freedesktop.portal.Desktop", ROOM[] = "/org/freedesktop/portal/desktop";
static const char SHORTCUTS[] = "org.freedesktop.portal.GlobalShortcuts", PROPERTIES[] = "org.freedesktop.DBus.Properties";
static const char KDE_KEYS[] = "org.kde.kglobalaccel", KDE_FACE[] = "org.kde.KGlobalAccel";

static const char NO_BUS[] = "This desktop cannot be asked for keys.";
static const char NO_PORTAL[] = "This desktop gives apps no shortcuts yet. GNOME does from version 48, and KDE and Hyprland do too.";
static const char WHO[] = "The desktop could not find out which app this is, so it gives it no keys.";
// GNOME answers a no in the same way as something that went wrong, so there is one sentence for both.
static const char NOT_GIVEN[] = "The desktop gave this app no keys. Switch this off and on again to be asked once more.";
static const char NO_KEYS[] = "There are no keys for this yet. Choose some for MootStone in the settings of your desktop, under the shortcuts for the keyboard.";
static const char NO_KEYS_HYPRLAND[] = "There are no keys for this yet. Bind some to " APP_ID ":talk and " APP_ID ":send in the configuration of Hyprland.";

enum { CALL_MS = 5000, FIRST_MS = 25000, ANSWER_MS = 10000, LOOK_MS = 1000, FIND_TRIES = 10, DISMISSED = 1 };
// A question on the screen may stay there for long. KDE keeps shortcuts without keys when nobody waits for the answer.
static const int64_t QUESTION_NS = 1800 * (int64_t)1000000000;
// Ending the session would lose what the desktop does not store, so it stays a while longer than the looks.
static const int64_t STAY_NS = 30 * (int64_t)1000000000;

// Only for the thread.
typedef struct { const Bus *bus; DBusConnection *on; char session[256]; bool lost; unsigned calls; } Live;

static bool hyprland(void) { return getenv("HYPRLAND_INSTANCE_SIGNATURE"); }

static bool kde(void) {
    const char *desktop = getenv("XDG_CURRENT_DESKTOP");
    return desktop && strstr(desktop, "KDE");
}

// `list` is an array of names with what belongs to each. True when `talk` is in it.
static bool learn_names(const Bus *bus, DBusMessageIter list) {
    char names[BOTH][NAME_MOST] = {"", ""};
    bool talk = false;
    DBusMessageIter one, in, trigger;
    if (bus->message_iter_get_arg_type(&list) != ARRAY) return false;
    for (bus->message_iter_recurse(&list, &one); bus->message_iter_get_arg_type(&one) == STRUCT; bus->message_iter_next(&one)) {
        bus->message_iter_recurse(&one, &in);
        const char *id = talk_key_word(&in);
        for (int i = 0; i < BOTH; i++) {
            if (strcmp(id, talk_key_shortcuts[i].id)) continue;
            talk |= i == TALK;
            if (bus->message_iter_next(&in) && talk_key_find(in, "trigger_description", &trigger)) talk_key_portal_readable(names[i], talk_key_word(&trigger));
            break;
        }
    }
    if (!talk) return false;
    if (*names[TALK]) talk_key_portal_tell(KEYS_READY, names[TALK], names[SEND]);
    else if (hyprland()) talk_key_portal_tell(KEYS_REFUSED, NO_KEYS_HYPRLAND, "");
    else talk_key_portal_tell(KEYS_REFUSED, NO_KEYS, "");
    return true;
}

static void hear(Live *l, DBusMessage *m) {
    const Bus *bus = l->bus;
    DBusMessageIter at;
    const char *path = bus->message_get_path(m);
    if (bus->message_is_signal(m, "org.freedesktop.DBus.Local", "Disconnected")) l->lost = true;
    if (bus->message_is_signal(m, "org.freedesktop.portal.Session", "Closed")) l->lost |= path && !strcmp(path, l->session);
    if (!bus->message_iter_init(m, &at)) return;
    if (bus->message_is_signal(m, "org.freedesktop.DBus", "NameOwnerChanged")) {
        // The name, who had it, and who has it now. When somebody had it, the session went with them.
        if (!strcmp(talk_key_word(&at), DESKTOP) && bus->message_iter_next(&at) && *talk_key_word(&at)) l->lost = true;
        return;
    }
    if (!*l->session || strcmp(talk_key_word(&at), l->session) || !bus->message_iter_next(&at)) return;
    if (bus->message_is_signal(m, SHORTCUTS, "Activated")) talk_key_portal_moved(talk_key_word(&at), true);
    if (bus->message_is_signal(m, SHORTCUTS, "Deactivated")) talk_key_portal_moved(talk_key_word(&at), false);
    if (bus->message_is_signal(m, SHORTCUTS, "ShortcutsChanged")) learn_names(bus, at);
}

// Hears all that is there, and waits for more. Gives back the answer to `request` when that is among it.
static DBusMessage *turn(Live *l, const char *request) {
    DBusMessage *m;
    while (!l->lost && (m = l->bus->connection_pop_message(l->on))) {
        const char *path = l->bus->message_get_path(m);
        if (request && path && !strcmp(path, request) && l->bus->message_is_signal(m, "org.freedesktop.portal.Request", "Response")) return m;
        hear(l, m);
        l->bus->message_unref(m);
    }
    if (!l->lost && !l->bus->connection_read_write(l->on, LOOK_MS)) l->lost = true;
    return NULL;
}

// The portal answers a call with the path of a request, and later tells what became of it. Gives back its number, or less than
// 0 when there was none. `found` is what the answer has under `name`, and `kept` has to be given back.
static int64_t request(Live *l, Call *call, const char *name, int64_t patience, DBusMessageIter *found, bool *has, DBusMessage **kept) {
    const Bus *bus = l->bus;
    DBusMessageIter at;
    char path[256] = "";
    *has = false, *kept = NULL;
    DBusMessage *answer = talk_key_ask_bus(l->on, call, CALL_MS, NULL);
    if (answer && bus->message_iter_init(answer, &at)) snprintf(path, sizeof path, "%s", talk_key_word(&at));
    if (answer) bus->message_unref(answer);
    if (!*path) return -1;
    for (int64_t until = now_ns() + patience; !*kept && !l->lost && now_ns() < until && talk_key_portal_looked_within(STAY_NS);) *kept = turn(l, path);
    if (!*kept && !l->lost) {
        // Nobody waits for it any more, so the question goes from the screen.
        Call over = talk_key_call(DESKTOP, path, "org.freedesktop.portal.Request", "Close");
        talk_key_send(l->on, &over);
    }
    if (!*kept || !bus->message_iter_init(*kept, &at) || bus->message_iter_get_arg_type(&at) != UINT32) return -1;
    uint32_t code;
    bus->message_iter_get_basic(&at, &code);
    *has = bus->message_iter_next(&at) && talk_key_find(at, name, found);
    return code;
}

static void token(Live *l, DBusMessageIter *pairs, const char *name) {
    char text[64];
    const char *is = text;
    snprintf(text, sizeof text, "mootstone_%ld_%u", (long)getpid(), ++l->calls);
    talk_key_pair(pairs, name, STRING, &is);
}

static const char *create(Live *l) {
    const Bus *bus = l->bus;
    DBusMessageIter pairs, found;
    DBusMessage *kept;
    bool has;
    Call call = talk_key_call(DESKTOP, ROOM, SHORTCUTS, "CreateSession");
    bus->message_iter_open_container(&call.at, ARRAY, "{sv}", &pairs);
    token(l, &pairs, "handle_token");
    token(l, &pairs, "session_handle_token");
    bus->message_iter_close_container(&call.at, &pairs);
    int64_t code = request(l, &call, "session_handle", ANSWER_MS * (int64_t)1000000, &found, &has, &kept);
    if (!code && has) snprintf(l->session, sizeof l->session, "%s", talk_key_word(&found));
    if (kept) bus->message_unref(kept);
    return *l->session ? NULL : NOT_GIVEN;
}

// KDE stores a shortcut before the person has answered. When the answer was no, or never came, it keeps the shortcut without
// keys and does not ask again. So one without keys is taken away first, and then KDE asks.
static void kde_forget(Live *l) {
    const Bus *bus = l->bus;
    DBusMessageIter at, names, one, in, keys;
    Call call = talk_key_call(KDE_KEYS, "/kglobalaccel", KDE_FACE, "shortcutKeys");
    bus->message_iter_open_container(&call.at, ARRAY, "s", &names);
    // It takes four names and nothing less, and looks only at the first two.
    const char *all[] = {APP_ID, talk_key_shortcuts[TALK].id, "", ""};
    for (int i = 0; i < 4; i++) bus->message_iter_append_basic(&names, STRING, &all[i]);
    bus->message_iter_close_container(&call.at, &names);
    DBusMessage *answer = talk_key_ask_bus(l->on, &call, CALL_MS, NULL);
    if (!answer) return;
    bool any = false;
    if (bus->message_iter_init(answer, &at) && bus->message_iter_get_arg_type(&at) == ARRAY)
        for (bus->message_iter_recurse(&at, &one); bus->message_iter_get_arg_type(&one) == STRUCT; bus->message_iter_next(&one)) {
            bus->message_iter_recurse(&one, &in);
            if (bus->message_iter_get_arg_type(&in) != ARRAY) continue;
            for (bus->message_iter_recurse(&in, &keys); bus->message_iter_get_arg_type(&keys) == INT32; bus->message_iter_next(&keys)) {
                int32_t key;
                bus->message_iter_get_basic(&keys, &key);
                any |= key != 0;
            }
        }
    bus->message_unref(answer);
    for (int i = 0; i < BOTH && !any; i++) {
        call = talk_key_call(KDE_KEYS, "/kglobalaccel", KDE_FACE, "unregister");
        talk_key_say(&call, APP_ID);
        talk_key_say(&call, talk_key_shortcuts[i].id);
        if ((answer = talk_key_ask_bus(l->on, &call, CALL_MS, NULL))) bus->message_unref(answer);
    }
}

static const char *bind(Live *l) {
    const Bus *bus = l->bus;
    DBusMessageIter list, one, pairs, found;
    DBusMessage *kept;
    bool has;
    if (kde()) kde_forget(l);
    Call call = talk_key_call(DESKTOP, ROOM, SHORTCUTS, "BindShortcuts");
    const char *session = l->session;
    bus->message_iter_append_basic(&call.at, OBJECT, &session);
    bus->message_iter_open_container(&call.at, ARRAY, "(sa{sv})", &list);
    for (int i = 0; i < BOTH; i++) {
        bus->message_iter_open_container(&list, STRUCT, NULL, &one);
        bus->message_iter_append_basic(&one, STRING, &talk_key_shortcuts[i].id);
        bus->message_iter_open_container(&one, ARRAY, "{sv}", &pairs);
        talk_key_pair(&pairs, "description", STRING, &talk_key_shortcuts[i].words);
        talk_key_pair(&pairs, "preferred_trigger", STRING, &talk_key_shortcuts[i].keys);
        bus->message_iter_close_container(&one, &pairs);
        bus->message_iter_close_container(&list, &one);
    }
    bus->message_iter_close_container(&call.at, &list);
    talk_key_say(&call, "");
    bus->message_iter_open_container(&call.at, ARRAY, "{sv}", &pairs);
    token(l, &pairs, "handle_token");
    bus->message_iter_close_container(&call.at, &pairs);
    int64_t code = request(l, &call, "shortcuts", QUESTION_NS, &found, &has, &kept);
    // GNOME 48.0 gives the keys and still says that it failed, so what counts is whether they are in the answer.
    bool talk = has && code != DISMISSED && learn_names(bus, found);
    if (kept) bus->message_unref(kept);
    return talk ? NULL : NOT_GIVEN;
}

// Has to come before anything else that is asked of the portal. Older ones do not have it, and find out by themselves.
static const char *introduce(Live *l) {
    char no[64] = "";
    bool written = talk_key_entry();
    // An entry that is new is only seen after a moment.
    for (int i = 0; i < FIND_TRIES; i++) {
        Call call = talk_key_call(DESKTOP, ROOM, "org.freedesktop.host.portal.Registry", "Register");
        talk_key_say(&call, APP_ID);
        talk_key_no_pairs(&call.at);
        // It may have to be started for this.
        DBusMessage *answer = talk_key_ask_bus(l->on, &call, FIRST_MS, no);
        if (answer) l->bus->message_unref(answer);
        if (answer || strstr(no, ".Error.Unknown")) break;
        if (strstr(no, "ServiceUnknown") || strstr(no, ".Spawn.") || strstr(no, "NoReply")) return NO_PORTAL;
        if (i == FIND_TRIES - 1 || !written) return WHO;
        rest_ms(300);
    }
    Call call = talk_key_call(DESKTOP, ROOM, PROPERTIES, "Get");
    talk_key_say(&call, SHORTCUTS);
    talk_key_say(&call, "version");
    DBusMessage *answer = talk_key_ask_bus(l->on, &call, CALL_MS, NULL);
    if (!answer) return NO_PORTAL;
    l->bus->message_unref(answer);
    return NULL;
}

static const char *live(Live *l) {
    const Bus *bus = l->bus;
    if (!bus || !(l->on = talk_key_bus_join(BUS_SESSION))) return NO_BUS;
    bus->bus_add_match(l->on, "type='signal',sender='org.freedesktop.portal.Desktop',path_namespace='/org/freedesktop/portal/desktop'", NULL);
    bus->bus_add_match(l->on, "type='signal',sender='org.freedesktop.DBus',member='NameOwnerChanged',arg0='org.freedesktop.portal.Desktop'", NULL);
    const char *no = introduce(l);
    if (!no) no = create(l);
    if (!no) no = bind(l);
    // One that went away in the middle has refused nothing.
    if (no) return l->lost ? NULL : no;
    while (!l->lost && talk_key_portal_looked_within(STAY_NS)) turn(l, NULL);
    if (!l->lost) {
        Call call = talk_key_call(DESKTOP, l->session, "org.freedesktop.portal.Session", "Close");
        talk_key_send(l->on, &call);
    }
    return NULL;
}

const char *talk_key_portal_live(void) {
    Live l = {.bus = talk_key_bus()};
    const char *no = live(&l);
    if (l.on) talk_key_bus_leave(l.on);
    return no;
}
