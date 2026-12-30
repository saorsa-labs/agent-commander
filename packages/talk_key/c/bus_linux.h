// The message bus of the desktop, through libdbus, which is opened at run time. Each thread that uses it has a connection of its
// own, so nothing here is shared and nobody waits for another.
#pragma once
#include <stdbool.h>
#include <stdint.h>

// What we need of <dbus/dbus.h>, so that nobody needs it to build this.
typedef struct DBusConnection DBusConnection;
typedef struct DBusMessage DBusMessage;
typedef struct { const char *name, *message; unsigned bits; void *more; } DBusError;
// The real one is 72 bytes.
typedef struct { void *room[12]; } DBusMessageIter;
enum { BUS_SESSION, BUS_SYSTEM };
enum {
    END = 0, BOOLEAN = 'b', BYTE = 'y', UINT32 = 'u', INT32 = 'i', STRING = 's', OBJECT = 'o', ARRAY = 'a', VARIANT = 'v',
    STRUCT = 'r', PAIR = 'e',
};

#define BUS_CALLS(X) \
    X(DBusConnection *, bus_get_private, (int, DBusError *)) X(void, bus_add_match, (DBusConnection *, const char *, DBusError *)) \
    X(unsigned, threads_init_default, (void)) \
    X(void, connection_set_exit_on_disconnect, (DBusConnection *, unsigned)) X(void, connection_close, (DBusConnection *)) \
    X(void, connection_unref, (DBusConnection *)) \
    X(unsigned, connection_get_unix_fd, (DBusConnection *, int *)) X(unsigned, connection_read_write, (DBusConnection *, int)) \
    X(DBusMessage *, connection_pop_message, (DBusConnection *)) X(unsigned, connection_send, (DBusConnection *, DBusMessage *, uint32_t *)) \
    X(void, connection_flush, (DBusConnection *)) \
    X(DBusMessage *, connection_send_with_reply_and_block, (DBusConnection *, DBusMessage *, int, DBusError *)) \
    X(DBusMessage *, message_new_method_call, (const char *, const char *, const char *, const char *)) \
    X(void, message_unref, (DBusMessage *)) X(void, message_set_auto_start, (DBusMessage *, unsigned)) \
    X(void, message_set_no_reply, (DBusMessage *, unsigned)) X(unsigned, message_is_signal, (DBusMessage *, const char *, const char *)) \
    X(const char *, message_get_path, (DBusMessage *)) \
    X(unsigned, message_iter_init, (DBusMessage *, DBusMessageIter *)) X(int, message_iter_get_arg_type, (DBusMessageIter *)) \
    X(void, message_iter_get_basic, (DBusMessageIter *, void *)) X(void, message_iter_recurse, (DBusMessageIter *, DBusMessageIter *)) \
    X(unsigned, message_iter_next, (DBusMessageIter *)) X(void, message_iter_init_append, (DBusMessage *, DBusMessageIter *)) \
    X(unsigned, message_iter_append_basic, (DBusMessageIter *, int, const void *)) \
    X(unsigned, message_iter_open_container, (DBusMessageIter *, int, const char *, DBusMessageIter *)) \
    X(unsigned, message_iter_close_container, (DBusMessageIter *, DBusMessageIter *)) \
    X(void, error_init, (DBusError *)) X(void, error_free, (DBusError *))
#define BUS_FIELD(back, name, takes) back(*name) takes;
typedef struct { BUS_CALLS(BUS_FIELD) } Bus;

// NULL where there is no libdbus. It is opened once.
const Bus *talk_key_bus(void);
// Whether this session has a bus. Looks only for its address, because libdbus would start one.
bool talk_key_bus_there(void);

// All below need talk_key_bus() to be there.

// NULL when nobody answers. Whoever has it ends it with talk_key_bus_leave.
DBusConnection *talk_key_bus_join(int which);
void talk_key_bus_leave(DBusConnection *on);

// Puts together a call, and then what goes with it.
typedef struct { DBusMessage *message; DBusMessageIter at; } Call;
Call talk_key_call(const char *to, const char *path, const char *face, const char *method);
void talk_key_say(Call *call, const char *text);
void talk_key_say_number(Call *call, uint32_t number);
// One pair in an open array of pairs from a word to anything. `kind` is STRING, BOOLEAN or BYTE.
void talk_key_pair(DBusMessageIter *pairs, const char *name, int kind, const void *value);
void talk_key_no_pairs(DBusMessageIter *at);
// Sends it, and waits for the answer. NULL when there is none in time, and then `no`, if there is one, begins with the name of the error.
DBusMessage *talk_key_ask_bus(DBusConnection *on, Call *call, int ms, char no[64]);
// Sends it, and nobody waits.
void talk_key_send(DBusConnection *on, Call *call);

// The word that stands there, or "".
const char *talk_key_word(DBusMessageIter *at);
// Goes to what belongs to this name, inside of its variant. `pairs` is the array.
bool talk_key_find(DBusMessageIter pairs, const char *name, DBusMessageIter *found);
