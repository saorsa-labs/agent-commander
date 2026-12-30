#include "bus_linux.h"
#include "threads.h"
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static Bus bus;

const Bus *talk_key_bus(void) {
    static Lock one = LOCK_OPEN;
    static int stands;
    lock(&one);
    if (!stands) {
        void *lib = dlopen("libdbus-1.so.3", RTLD_NOW | RTLD_LOCAL);
        stands = lib ? 1 : -1;
#define FIND(back, name, takes) \
    if (lib && !(*(void **)&bus.name = dlsym(lib, "dbus_" #name))) stands = -1;
        BUS_CALLS(FIND)
        if (stands > 0 && !bus.threads_init_default()) stands = -1;
    }
    unlock(&one);
    return stands > 0 ? &bus : NULL;
}

bool talk_key_bus_there(void) {
    const char *address = getenv("DBUS_SESSION_BUS_ADDRESS"), *dir = getenv("XDG_RUNTIME_DIR");
    if (address && *address) return true;
    char path[256];
    int len = dir ? snprintf(path, sizeof path, "%s/bus", dir) : 0;
    return len > 0 && len < (int)sizeof path && !access(path, R_OK | W_OK);
}

DBusConnection *talk_key_bus_join(int which) {
    if (which == BUS_SESSION && !talk_key_bus_there()) return NULL;
    DBusConnection *on = bus.bus_get_private(which, NULL);
    // Without this the whole program ends when the bus does.
    if (on) bus.connection_set_exit_on_disconnect(on, 0);
    return on;
}

void talk_key_bus_leave(DBusConnection *on) {
    if (!on) return;
    bus.connection_close(on);
    bus.connection_unref(on);
}

Call talk_key_call(const char *to, const char *path, const char *face, const char *method) {
    Call call = {.message = bus.message_new_method_call(to, path, face, method)};
    // Only when there is no memory left.
    if (!call.message) abort();
    bus.message_iter_init_append(call.message, &call.at);
    return call;
}

void talk_key_say(Call *call, const char *text) { bus.message_iter_append_basic(&call->at, STRING, &text); }
void talk_key_say_number(Call *call, uint32_t number) { bus.message_iter_append_basic(&call->at, UINT32, &number); }

void talk_key_pair(DBusMessageIter *pairs, const char *name, int kind, const void *value) {
    DBusMessageIter pair, any;
    char what[2] = {(char)kind, 0};
    bus.message_iter_open_container(pairs, PAIR, NULL, &pair);
    bus.message_iter_append_basic(&pair, STRING, &name);
    bus.message_iter_open_container(&pair, VARIANT, what, &any);
    bus.message_iter_append_basic(&any, kind, value);
    bus.message_iter_close_container(&pair, &any);
    bus.message_iter_close_container(pairs, &pair);
}

void talk_key_no_pairs(DBusMessageIter *at) {
    DBusMessageIter pairs;
    bus.message_iter_open_container(at, ARRAY, "{sv}", &pairs);
    bus.message_iter_close_container(at, &pairs);
}

DBusMessage *talk_key_ask_bus(DBusConnection *on, Call *call, int ms, char no[64]) {
    DBusError error;
    bus.error_init(&error);
    DBusMessage *answer = bus.connection_send_with_reply_and_block(on, call->message, ms, &error);
    bus.message_unref(call->message);
    if (no) snprintf(no, 64, "%s", error.name ? error.name : "");
    bus.error_free(&error);
    return answer;
}

void talk_key_send(DBusConnection *on, Call *call) {
    bus.message_set_no_reply(call->message, 1);
    bus.connection_send(on, call->message, NULL);
    bus.connection_flush(on);
    bus.message_unref(call->message);
}

const char *talk_key_word(DBusMessageIter *at) {
    const char *word = "";
    int kind = bus.message_iter_get_arg_type(at);
    if (kind == STRING || kind == OBJECT) bus.message_iter_get_basic(at, &word);
    return word;
}

bool talk_key_find(DBusMessageIter pairs, const char *name, DBusMessageIter *found) {
    DBusMessageIter at, pair;
    if (bus.message_iter_get_arg_type(&pairs) != ARRAY) return false;
    for (bus.message_iter_recurse(&pairs, &at); bus.message_iter_get_arg_type(&at) == PAIR; bus.message_iter_next(&at)) {
        bus.message_iter_recurse(&at, &pair);
        if (strcmp(talk_key_word(&pair), name)) continue;
        if (!bus.message_iter_next(&pair) || bus.message_iter_get_arg_type(&pair) != VARIANT) return false;
        bus.message_iter_recurse(&pair, found);
        return true;
    }
    return false;
}
