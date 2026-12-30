// The microphone, through libpulse, which PulseAudio and PipeWire both answer. It is opened at run time. Every opening has a
// connection of its own, and closing ends that, so the server cannot go on recording for us.
#include "engine.h"
#include "linux.h"
#include "threads.h"
#include <dlfcn.h>
#include <stdatomic.h>
#include <sys/time.h>

// What we need of <pulse/pulseaudio.h>, so that nobody needs it to build this. Of what the server tells, only the beginning.
typedef struct PulseLoop PulseLoop;
typedef struct PulseContext PulseContext;
typedef struct PulseStream PulseStream;
typedef struct { int format; uint32_t rate; uint8_t channels; } PulseSpec;
typedef struct { uint32_t longest, target, before, least, fragment; } PulseBuffer;
typedef struct { const char *user, *host, *version, *server; PulseSpec spec; const char *sink, *source; } PulseServer;
typedef struct {
    const char *name; uint32_t number; const char *words; PulseSpec spec;
    struct { uint8_t channels; int32_t each[32]; } map;
    uint32_t module;
    struct { uint8_t channels; uint32_t each[32]; } loud;
    int mute; uint32_t monitor_of;
} PulseSource;
typedef void (*OnContext)(PulseContext *, void *);
typedef void (*OnStream)(PulseStream *, void *);
typedef void (*OnSound)(PulseStream *, size_t, void *);
typedef void (*OnTime)(void *, void *, const struct timeval *, void *);
typedef void (*OnSource)(PulseContext *, const PulseSource *, int, void *);
typedef void (*OnServer)(PulseContext *, const PulseServer *, void *);
enum { FLOAT32 = 5, CONTEXT_READY = 4, STREAM_READY = 2, ADJUST_LATENCY = 0x2000 };
static const uint32_t NOTHING = UINT32_MAX;

#define PULSE_CALLS(X) \
    X(PulseLoop *, threaded_mainloop_new, (void)) X(void, threaded_mainloop_free, (PulseLoop *)) X(int, threaded_mainloop_start, (PulseLoop *)) \
    X(void, threaded_mainloop_stop, (PulseLoop *)) X(void, threaded_mainloop_lock, (PulseLoop *)) X(void, threaded_mainloop_unlock, (PulseLoop *)) \
    X(void, threaded_mainloop_wait, (PulseLoop *)) X(void, threaded_mainloop_signal, (PulseLoop *, int)) X(void *, threaded_mainloop_get_api, (PulseLoop *)) \
    X(PulseContext *, context_new, (void *, const char *)) X(void, context_set_state_callback, (PulseContext *, OnContext, void *)) \
    X(int, context_get_state, (PulseContext *)) X(int, context_connect, (PulseContext *, const char *, int, void *)) \
    X(void, context_disconnect, (PulseContext *)) X(void, context_unref, (PulseContext *)) \
    X(void *, context_rttime_new, (PulseContext *, uint64_t, OnTime, void *)) X(uint64_t, rtclock_now, (void)) \
    X(void *, context_get_source_info_by_name, (PulseContext *, const char *, OnSource, void *)) \
    X(void *, context_get_server_info, (PulseContext *, OnServer, void *)) X(void, operation_unref, (void *)) \
    X(PulseStream *, stream_new, (PulseContext *, const char *, const PulseSpec *, const void *)) X(void, stream_unref, (PulseStream *)) \
    X(void, stream_set_state_callback, (PulseStream *, OnStream, void *)) X(void, stream_set_read_callback, (PulseStream *, OnSound, void *)) \
    X(int, stream_get_state, (PulseStream *)) X(int, stream_connect_record, (PulseStream *, const char *, const PulseBuffer *, int)) \
    X(int, stream_disconnect, (PulseStream *)) X(int, stream_peek, (PulseStream *, const void **, size_t *)) X(int, stream_drop, (PulseStream *))
#define FIELD(back, name, takes) back(*name) takes;
static struct { PULSE_CALLS(FIELD) } pa;

// 20 ms, which is also how late the last word can be. Without it the server may collect for seconds.
enum { SLICE = RATE / 50, LOOK_EVERY = 5, STILL_FOR = 30, PATIENCE_US = 2000000 };

static const char NO_PULSE[] = "This system has no PulseAudio or PipeWire, so there is no microphone.";
static const char NO_MICROPHONE[] = "There is no microphone.";
static const char NO_ANSWER[] = "The microphone stopped answering, so it was closed.";
static const char NO_SERVER[] = "The sound system of this computer does not answer.";

static PulseLoop *loop;
static PulseContext *context;
static PulseStream *stream;
static _Atomic uint32_t counts, beats;
static uint32_t last_beat;
static int looks, still;
// Changed only by the thread of the loop, or with its lock.
static bool late, asked, found, monitor, asking;
static char usual[NAME_MOST];
// Read without it.
static _Atomic bool gone, another;

static bool load(void) {
    static Lock one = LOCK_OPEN;
    static int stands;
    lock(&one);
    if (!stands) {
        void *lib = dlopen("libpulse.so.0", RTLD_NOW | RTLD_LOCAL);
        stands = lib ? 1 : -1;
#define FIND(back, name, takes) \
    if (lib && !(*(void **)&pa.name = dlsym(lib, "pa_" #name))) stands = -1;
        PULSE_CALLS(FIND)
    }
    unlock(&one);
    return stands > 0;
}

bool talk_key_pulse_there(void) { return load(); }

// Linux does not ask whether an app may use the microphone.
static const char *allowed(bool ask) {
    (void)ask;
    return NULL;
}

// All these are called by the thread of the loop.

static void context_moved(PulseContext *c, void *unused) {
    (void)unused;
    if (pa.context_get_state(c) > CONTEXT_READY) atomic_store(&gone, true);
    pa.threaded_mainloop_signal(loop, 0);
}

static void stream_moved(PulseStream *s, void *unused) {
    (void)unused;
    if (pa.stream_get_state(s) > STREAM_READY) atomic_store(&gone, true);
    pa.threaded_mainloop_signal(loop, 0);
}

static void time_is_up(void *api, void *event, const struct timeval *at, void *unused) {
    (void)api, (void)event, (void)at, (void)unused;
    late = true;
    pa.threaded_mainloop_signal(loop, 0);
}

static void source_told(PulseContext *c, const PulseSource *source, int end, void *unused) {
    (void)c, (void)unused;
    if (source && !end) {
        found = true, monitor = source->monitor_of != NOTHING;
        put(usual, source->name);
    }
    if (end) asked = true;
    pa.threaded_mainloop_signal(loop, 0);
}

static void server_told(PulseContext *c, const PulseServer *server, void *unused) {
    (void)c, (void)unused;
    asking = false;
    if (server && server->source && strncmp(server->source, usual, NAME_MOST - 1)) atomic_store(&another, true);
}

static void sound(PulseStream *s, size_t unused_len, void *unused) {
    (void)unused_len, (void)unused;
    static const float silence[SLICE];
    const void *data;
    size_t len;
    uint32_t ticket = atomic_load(&counts);
    while (!pa.stream_peek(s, &data, &len) && len) {
        atomic_fetch_add_explicit(&beats, 1, memory_order_relaxed);
        size_t n = len / sizeof(float);
        if (data) talk_key_engine_record(ticket, data, n);
        // A hole: the server had nothing for this while.
        else for (size_t part; n; n -= part) talk_key_engine_record(ticket, silence, part = n < SLICE ? n : SLICE);
        pa.stream_drop(s);
    }
}

// Starting and stopping.

static bool ready(void) { return pa.context_get_state(context) == CONTEXT_READY; }
static bool told(void) { return asked; }
static bool runs(void) { return pa.stream_get_state(stream) == STREAM_READY; }

// NULL when it came to this in time.
static const char *wait_held(bool (*done)(void)) {
    while (!done()) {
        if (atomic_load(&gone)) return talk_key_not_started;
        if (late) return NO_SERVER;
        pa.threaded_mainloop_wait(loop);
    }
    return NULL;
}

static const char *open_held(void) {
    static const PulseSpec spec = {FLOAT32, RATE, 1};
    static const PulseBuffer buffer = {UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX, SLICE * sizeof(float)};
    if (!(context = pa.context_new(pa.threaded_mainloop_get_api(loop), "MootStone"))) return talk_key_not_started;
    pa.context_set_state_callback(context, context_moved, NULL);
    pa.context_rttime_new(context, pa.rtclock_now() + PATIENCE_US, time_is_up, NULL);
    if (pa.context_connect(context, NULL, 0, NULL) < 0) return talk_key_not_started;
    const char *why = wait_held(ready);
    if (why) return why;
    void *question = pa.context_get_source_info_by_name(context, "@DEFAULT_SOURCE@", source_told, NULL);
    if (!question) return talk_key_not_started;
    pa.operation_unref(question);
    if ((why = wait_held(told))) return why;
    // Where there is no microphone, the server offers what the speakers play instead.
    if (!found || monitor) return NO_MICROPHONE;
    if (!(stream = pa.stream_new(context, "Talking to Fae", &spec, NULL))) return talk_key_not_started;
    pa.stream_set_state_callback(stream, stream_moved, NULL);
    pa.stream_set_read_callback(stream, sound, NULL);
    if (pa.stream_connect_record(stream, NULL, &buffer, ADJUST_LATENCY) < 0) return talk_key_not_started;
    return wait_held(runs);
}

static const char *start(uint32_t ticket) {
    const char *why = talk_key_away_now();
    if (why) return why;
    if (!load()) return NO_PULSE;
    late = asked = found = monitor = asking = false;
    atomic_store(&gone, false), atomic_store(&another, false);
    last_beat = atomic_load(&beats);
    looks = still = 0;
    atomic_store(&counts, ticket);
    if (!(loop = pa.threaded_mainloop_new()) || pa.threaded_mainloop_start(loop) < 0) return talk_key_not_started;
    pa.threaded_mainloop_lock(loop);
    why = open_held();
    pa.threaded_mainloop_unlock(loop);
    return why;
}

static void stop(void) {
    atomic_store(&counts, 0);
    if (!loop) return;
    pa.threaded_mainloop_lock(loop);
    if (stream) {
        pa.stream_set_read_callback(stream, NULL, NULL);
        pa.stream_set_state_callback(stream, NULL, NULL);
        pa.stream_disconnect(stream);
        pa.stream_unref(stream);
    }
    if (context) {
        pa.context_set_state_callback(context, NULL, NULL);
        // This closes the way to the server, so it ends the recording there even when it did not hear the word before.
        pa.context_disconnect(context);
        pa.context_unref(context);
    }
    pa.threaded_mainloop_unlock(loop);
    // It waits for the thread. The buffers of the sound go with the loop.
    pa.threaded_mainloop_stop(loop);
    pa.threaded_mainloop_free(loop);
    stream = NULL, context = NULL, loop = NULL;
}

static Health check(const char **why) {
    // Each time, because it is only a look, and because this is what keeps it going.
    if ((*why = talk_key_away())) return GIVE_UP;
    uint32_t beat = atomic_load(&beats);
    bool silent = beat == last_beat && ++still > STILL_FOR;
    if (beat != last_beat) last_beat = beat, still = 0;
    if (silent || atomic_load(&gone)) {
        *why = NO_ANSWER;
        return START_AGAIN;
    }
    // Somebody put on a headset, or took it off. Newer servers take us along, but then to the sound of the speakers as well.
    if (atomic_load(&another)) return START_AGAIN;
    if (++looks % LOOK_EVERY) return ALL_WELL;
    pa.threaded_mainloop_lock(loop);
    void *question = asking ? NULL : pa.context_get_server_info(context, server_told, NULL);
    if (question) asking = true, pa.operation_unref(question);
    pa.threaded_mainloop_unlock(loop);
    return ALL_WELL;
}

const Device talk_key_real_device = {allowed, start, stop, check};
