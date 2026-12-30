#include "engine.h"
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <string.h>
#include <time.h>

#ifndef LONGEST_MS
#define LONGEST_MS 130000
#endif

// Four seconds, which is twice as long as anybody may stay away.
enum { RING = 65536, TRIES = 3, STALLS_MOST = 2 };
static const int64_t PATIENCE_NS = 2000000000;
static const int64_t STILL_LOUD_NS = 300000000;
static const int64_t LONGEST_NS = (int64_t)LONGEST_MS * 1000000;

const char talk_key_still_asking[] = "The system is still asking whether this app may use the microphone.";
const char talk_key_not_asked[] = "Nobody has said yet that this app may use the microphone.";
const char talk_key_not_allowed[] = "The system does not let this app use the microphone.";
const char talk_key_not_started[] = "The microphone could not be started.";
static const char NOBODY_TOOK[] = "Nothing asked for sound for 2 seconds, so the microphone was closed.";
static const char TOO_LONG[] = "It listened for more than 2 minutes, so the microphone was closed.";
static const char CLOSED_EARLY[] = "It was closed before it was open.";
static const char NO_KEEPER[] = "The guard of the microphone could not be started.";

static const Device pretend_device;

static struct {
    // The door is for opening and closing, the desk for the sound. Whoever needs both takes the door first.
    // The desk is only ever held for a copy, so the audio thread may take it too: more buffers wait behind the one it has.
    pthread_mutex_t door, desk;
    pthread_cond_t opened;
    bool kept;
    const Device *device;
    uint32_t tickets;
    int stalls;
    int64_t since;

    _Atomic bool pretend;
    _Atomic uint32_t attempt, session, gate;
    _Atomic int64_t asked, heard;
    _Atomic(const char *) why;
    _Atomic float loud;

    // `start` is the oldest sample. Whatever is not between it and `start + count` is zero.
    size_t start, count;
    float ring[RING];
} box = {.door = PTHREAD_MUTEX_INITIALIZER, .desk = PTHREAD_MUTEX_INITIALIZER, .opened = PTHREAD_COND_INITIALIZER, .why = ""};

// Goes on while the computer sleeps, so that nothing outlives a sleep.
static int64_t now_ns(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC_RAW, &t);
    return (int64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}

static void rest_ms(long ms) { nanosleep(&(struct timespec){0, ms * 1000000}, NULL); }

static size_t least(size_t a, size_t b) { return a < b ? a : b; }

static float tame(float x) { return x > 1 ? 1 : x < -1 ? -1 : x == x ? x : 0; }

// The sound. All that end in _held need the desk.

// The oldest `n` leave, into `to` if there is one, and nothing of them stays.
static void leave_held(float *to, size_t n) {
    size_t first = least(n, RING - box.start);
    if (to) {
        memcpy(to, box.ring + box.start, first * sizeof(float));
        memcpy(to + first, box.ring, (n - first) * sizeof(float));
    }
    memset(box.ring + box.start, 0, first * sizeof(float));
    memset(box.ring, 0, (n - first) * sizeof(float));
    box.start = (box.start + n) % RING;
    box.count -= n;
}

// Up at once, down within about a sixth of a second.
static void loudness_held(const float *samples, size_t n) {
    float sum = 0;
    for (size_t i = 0; i < n; i++) sum += tame(samples[i]) * tame(samples[i]);
    float loud = sqrtf(sum / (float)n), fall = 1 - (float)n / (RATE / 6);
    float before = atomic_load_explicit(&box.loud, memory_order_relaxed) * (fall > 0 ? fall : 0);
    atomic_store_explicit(&box.loud, loud > before ? loud : before, memory_order_relaxed);
    atomic_store_explicit(&box.heard, now_ns(), memory_order_relaxed);
}

bool talk_key_engine_wants(uint32_t ticket) { return ticket && atomic_load(&box.gate) == ticket; }

void talk_key_engine_record(uint32_t ticket, const float *samples, size_t n) {
    if (!n) return;
    pthread_mutex_lock(&box.desk);
    if (talk_key_engine_wants(ticket)) {
        loudness_held(samples, n);
        // The newest words matter most, so the oldest make room.
        if (n > RING) samples += n - RING, n = RING;
        if (box.count + n > RING) leave_held(NULL, box.count + n - RING);
        size_t at = (box.start + box.count) % RING;
        for (size_t i = 0; i < n; i++) box.ring[(at + i) % RING] = tame(samples[i]);
        box.count += n;
    }
    pthread_mutex_unlock(&box.desk);
}

// Opening and closing. All that end in _locked need the door.

static void wipe(void) {
    pthread_mutex_lock(&box.desk);
    memset(box.ring, 0, sizeof box.ring);
    box.start = box.count = 0;
    atomic_store(&box.loud, 0);
    pthread_mutex_unlock(&box.desk);
}

// Nothing records after this. What was recorded stays.
static void halt_locked(void) {
    atomic_store(&box.gate, 0);
    box.device->stop();
}

static void stop_locked(void) {
    // Whoever is putting sound down has left the desk when wipe() gets it, and whoever comes later is not wanted.
    halt_locked();
    wipe();
}

static void shut_locked(const char *why) {
    if (!atomic_load(&box.session)) return;
    // Before the session ends, so that whoever sees it closed can read why.
    if (why) atomic_store(&box.why, why);
    atomic_store(&box.session, 0);
    stop_locked();
}

static const char *start_device_locked(void) {
    // A device that was only just plugged in can refuse at first.
    for (int i = 1;; i++) {
        if (!++box.tickets) ++box.tickets;
        atomic_store(&box.gate, box.tickets);
        const char *why = box.device->start(box.tickets);
        if (!why) return NULL;
        halt_locked();
        if (why != talk_key_not_started || i == TRIES) return why;
        rest_ms(100);
    }
}

// The dead man's switch. It has a thread of its own, so it works when nothing in Blood does.
static void *keep(void *unused) {
    (void)unused;
    pthread_mutex_lock(&box.door);
    for (;;) {
        while (!atomic_load(&box.session)) pthread_cond_wait(&box.opened, &box.door);
        pthread_mutex_unlock(&box.door);
        rest_ms(100);
        pthread_mutex_lock(&box.door);
        if (!atomic_load(&box.session)) continue;
        int64_t now = now_ns();
        const char *why = now - box.since > LONGEST_NS ? TOO_LONG : now - atomic_load(&box.asked) > PATIENCE_NS ? NOBODY_TOOK : NULL;
        if (why) {
            shut_locked(why);
            continue;
        }
        Health health = box.device->check(&why);
        // With a word it had stopped answering, and without one it is only another device now.
        if (health == START_AGAIN && why && ++box.stalls > STALLS_MOST) health = GIVE_UP;
        if (health == START_AGAIN) {
            // What was said before is kept.
            halt_locked();
            why = start_device_locked();
            if (why) health = GIVE_UP;
        }
        if (health == GIVE_UP) shut_locked(why);
    }
    return NULL;
}

static bool keeper_locked(void) {
    pthread_t thread;
    if (!box.kept && !pthread_create(&thread, NULL, keep, NULL)) {
        pthread_detach(thread);
        box.kept = true;
    }
    return box.kept;
}

static const char *start_locked(const Device *device) {
    if (!keeper_locked()) return NO_KEEPER;
    box.device = device;
    const char *why = start_device_locked();
    if (why) {
        wipe();
        return why;
    }
    box.stalls = 0;
    box.since = now_ns();
    atomic_store(&box.asked, box.since);
    atomic_store(&box.session, box.tickets);
    pthread_cond_signal(&box.opened);
    return NULL;
}

static const Device *device_now(void) { return atomic_load(&box.pretend) ? &pretend_device : &talk_key_real_device; }

static size_t say(const char *why, uint8_t *text, size_t room) {
    size_t len = strlen(why);
    if (len > room) return 0;
    memcpy(text, why, len);
    return len;
}

static int32_t answer(const char *no, uint8_t *why, size_t room) {
    return !no ? OPEN : no == talk_key_still_asking ? ASKING : -(int32_t)say(no, why, room);
}

int32_t talk_key_ask(uint8_t *why, size_t room) { return answer(device_now()->allowed(true), why, room); }

int32_t talk_key_open(uint8_t *why, size_t room) {
    const Device *device = device_now();
    uint32_t attempt = atomic_fetch_add(&box.attempt, 1) + 1;
    const char *no = device->allowed(false);
    pthread_mutex_lock(&box.door);
    // Somebody let go, or opened it again, while this one was on its way.
    bool late = atomic_load(&box.attempt) != attempt;
    if (late) {
        no = CLOSED_EARLY;
    } else {
        shut_locked(NULL);
        if (!no) no = start_locked(device);
    }
    if (!atomic_load(&box.session)) atomic_store(&box.why, no);
    else if (!late) atomic_store(&box.why, "");
    pthread_mutex_unlock(&box.door);
    return answer(no, why, room);
}

void talk_key_engine_shut(const char *why) {
    pthread_mutex_lock(&box.door);
    shut_locked(why);
    pthread_mutex_unlock(&box.door);
}

void talk_key_close(void) {
    atomic_fetch_add(&box.attempt, 1);
    talk_key_engine_shut(NULL);
}

int64_t talk_key_take(float *samples, size_t room) {
    uint32_t session = atomic_load(&box.session);
    if (!session) return -1;
    int64_t now = now_ns();
    // After a sleep this may be here before the keeper is.
    if (now - atomic_exchange(&box.asked, now) > PATIENCE_NS) {
        pthread_mutex_lock(&box.door);
        if (atomic_load(&box.session) == session) shut_locked(NOBODY_TOOK);
        pthread_mutex_unlock(&box.door);
        return -1;
    }
    pthread_mutex_lock(&box.desk);
    bool open = atomic_load(&box.session) == session;
    size_t n = open ? least(room, box.count) : 0;
    if (n) leave_held(samples, n);
    pthread_mutex_unlock(&box.desk);
    return open ? (int64_t)n : -1;
}

// Ears hear steps of dB, so that is what moves the line. 60 dB below full is nothing.
float talk_key_level(void) {
    // When nothing comes any more, the last of it does not go on.
    float loud = now_ns() - atomic_load(&box.heard) < STILL_LOUD_NS ? atomic_load(&box.loud) : 0;
    float share = loud > 0 ? 1 + log10f(loud) / 3 : 0;
    return share < 0 ? 0 : share > 1 ? 1 : share;
}

size_t talk_key_why(uint8_t *text, size_t room) { return say(atomic_load(&box.why), text, room); }

uint32_t talk_key_possible(void) { return 1; }

// The pretend device: whoever calls talk_key_pretend_turn is its audio thread.

static _Atomic uint32_t pretend_ticket, pretend_stands;

static const char *pretend_allowed(bool ask) {
    // As the system does: the first time that somebody asks, it puts the question.
    uint32_t never = NEVER_ASKED;
    if (ask) atomic_compare_exchange_strong(&pretend_stands, &never, STILL_ASKED);
    switch (atomic_load(&pretend_stands)) {
        case NEVER_ASKED: return talk_key_not_asked;
        case STILL_ASKED: return talk_key_still_asking;
        case ALLOWED: return NULL;
        default: return talk_key_not_allowed;
    }
}

static const char *pretend_start(uint32_t ticket) {
    atomic_store(&pretend_ticket, ticket);
    return NULL;
}

static void pretend_stop(void) { atomic_store(&pretend_ticket, 0); }

static Health pretend_check(const char **why) {
    (void)why;
    return ALL_WELL;
}

static const Device pretend_device = {pretend_allowed, pretend_start, pretend_stop, pretend_check};

void talk_key_pretend(uint32_t stands) {
    atomic_store(&pretend_stands, stands);
    atomic_store(&box.pretend, true);
}

void talk_key_pretend_turn(const float *samples, size_t n) { talk_key_engine_record(atomic_load(&pretend_ticket), samples, n); }
