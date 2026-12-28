// The switch of the camera, and the guard that closes it when nothing else does. The camera itself is in camera_mac.m.
#include "camera.h"
#include <dispatch/dispatch.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#ifndef STILL_MS
#define STILL_MS 8000
#endif

// Of 60 pictures a second every other one is taken, and of 30 all.
enum { KBIT = 1500, FPS = 30, LEAST_MS = 28, PATIENCE_MS = 2000, LOOK_MS = 100 };

const char STILL_ASKING_CAMERA[] = "The system is still asking whether this app may use the camera.";
const char CAMERA_NOT_ALLOWED[] = "The system does not let this app use the camera.";
static const char NOBODY_LOOKED[] = "Nothing asked for pictures for 2 seconds, so the camera was closed.";
static const char NO_PICTURES[] = "The camera stopped answering, so it was closed.";
static const char NOT_FIT[] = "The pictures of this camera cannot be sent.";
static const char NO_GUARD[] = "The guard of the camera could not be started.";

// The door is for starting and stopping, the desk for what the pictures touch. Whoever needs both takes the door first.
static struct {
    pthread_mutex_t door, desk;
    dispatch_semaphore_t work;

    // What somebody wants, or 0. It is set by opening and cleared by closing. Nothing starts without it, and only
    // pictures that were taken for it are let in.
    _Atomic uint32_t wish;
    _Atomic int64_t asked, seen;
    _Atomic bool want_key;
    _Atomic(const char *) why, broken;

    // Of the door.
    const Camera *device;
    uint32_t running;

    // Of the desk. All of it is of one wish.
    uint32_t of;
    int32_t encoder;
    size_t w, h;
    int64_t last;
    CVPixelBufferRef newest;
} box = {.door = PTHREAD_MUTEX_INITIALIZER, .desk = PTHREAD_MUTEX_INITIALIZER, .why = ""};

static const Camera pretend_camera;

// Goes on while the computer sleeps, so that nothing outlives a sleep.
static int64_t now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC_RAW, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

// Pictures.

// The encoder is made for the first picture, because only that says how large they are.
static bool encoder_for(CVPixelBufferRef picture) {
    size_t w = CVPixelBufferGetWidth(picture), h = CVPixelBufferGetHeight(picture);
    if (box.encoder > 0 && w == box.w && h == box.h) return true;
    picture_box_close_encoder(box.encoder);
    box.encoder = picture_box_open_encoder((uint32_t)w, (uint32_t)h, FPS, KBIT);
    box.w = w, box.h = h;
    return box.encoder > 0;
}

void camera_frame(uint32_t ticket, CVPixelBufferRef picture) {
    pthread_mutex_lock(&box.desk);
    // Looked at behind the desk, so that nothing comes in after stop_locked has cleared it.
    if (ticket && atomic_load(&box.wish) == ticket) {
        int64_t now = now_ms();
        atomic_store(&box.seen, now);
        if (now - box.last >= LEAST_MS) {
            box.last = now;
            box.of = ticket;
            if (encoder_for(picture)) {
                engine_encode(box.encoder, picture, (uint64_t)now, atomic_exchange(&box.want_key, false));
                if (box.newest) CVPixelBufferRelease(box.newest);
                box.newest = CVPixelBufferRetain(picture);
            } else atomic_store(&box.broken, NOT_FIT);
        }
    }
    pthread_mutex_unlock(&box.desk);
}

// Starting and stopping. All that end in _locked need the door.

// Whatever it was started for is not wished any more.
static void stop_locked(void) {
    if (!box.running) return;
    box.device->stop();
    // Nothing that was seen is kept, neither made nor half made.
    pthread_mutex_lock(&box.desk);
    picture_box_close_encoder(box.encoder);
    box.encoder = 0;
    box.of = 0;
    box.last = 0;
    if (box.newest) CVPixelBufferRelease(box.newest);
    box.newest = NULL;
    pthread_mutex_unlock(&box.desk);
    box.running = 0;
}

static void end_locked(uint32_t wish, const char *why) {
    // Before the wish ends, so that whoever sees it closed can read why.
    if (atomic_load(&box.wish) == wish) atomic_store(&box.why, why);
    atomic_compare_exchange_strong(&box.wish, &(uint32_t){wish}, 0);
    stop_locked();
}

static const char *start_locked(uint32_t wish) {
    // It may have been closed since.
    if (atomic_load(&box.wish) != wish) return NULL;
    box.running = wish;
    atomic_store(&box.broken, NULL);
    atomic_store(&box.want_key, true);
    const char *why = box.device->start(wish);
    // The time for the first picture begins when it runs.
    atomic_store(&box.seen, now_ms());
    return why;
}

static const char *look_locked(uint32_t wish) {
    if (now_ms() - atomic_load(&box.asked) > PATIENCE_MS) return NOBODY_LOOKED;
    if (box.running) {
        const char *broken = atomic_load(&box.broken);
        if (broken) return broken;
        if (now_ms() - atomic_load(&box.seen) > STILL_MS) return NO_PICTURES;
        return box.device->check();
    }
    box.device = wish % 2 ? &pretend_camera : &real_camera;
    const char *why = box.device->allowed();
    if (why == STILL_ASKING_CAMERA) return NULL;
    return why ? why : start_locked(wish);
}

// It has a thread of its own, so it works when nothing in Blood does, and nobody who opens the camera has to wait for it.
static void *guard(void *unused) {
    (void)unused;
    for (bool busy = false;;) {
        dispatch_semaphore_wait(box.work, busy ? dispatch_time(DISPATCH_TIME_NOW, LOOK_MS * (int64_t)NSEC_PER_MSEC) : DISPATCH_TIME_FOREVER);
        pthread_mutex_lock(&box.door);
        uint32_t wish = atomic_load(&box.wish);
        if (box.running != wish) stop_locked();
        const char *why = wish ? look_locked(wish) : NULL;
        if (why) end_locked(wish, why);
        busy = atomic_load(&box.wish);
        pthread_mutex_unlock(&box.door);
    }
    return NULL;
}

static bool guarded;

static void start_guard(void) {
    pthread_t thread;
    box.work = dispatch_semaphore_create(0);
    guarded = box.work && !pthread_create(&thread, NULL, guard, NULL);
    if (guarded) pthread_detach(thread);
}

// What Blood calls.

// Whether what is there is of the wish that stands. An earlier one may only just be ending. Needs the desk.
static bool ours(void) { return box.of && box.of == atomic_load(&box.wish); }

uint32_t picture_box_camera_here(void) { return camera_here(); }

void picture_box_camera_open(uint32_t pretend) {
    static pthread_once_t once = PTHREAD_ONCE_INIT;
    static _Atomic uint32_t count;
    pthread_once(&once, start_guard);
    atomic_store(&box.why, guarded ? "" : NO_GUARD);
    if (!guarded) return;
    atomic_store(&box.asked, now_ms());
    // Never 0, and odd for a pretended one.
    atomic_store(&box.wish, (atomic_fetch_add(&count, 1) % (UINT32_MAX / 2 - 1) + 1) * 2 + !!pretend);
    dispatch_semaphore_signal(box.work);
}

void camera_shut(const char *why) {
    pthread_mutex_lock(&box.door);
    uint32_t wish = atomic_load(&box.wish);
    if (wish) end_locked(wish, why);
    stop_locked();
    pthread_mutex_unlock(&box.door);
}

void picture_box_camera_close(void) {
    // At once, also while the camera is only starting and the door is taken.
    atomic_store(&box.wish, 0);
    pthread_mutex_lock(&box.door);
    stop_locked();
    pthread_mutex_unlock(&box.door);
}

int32_t picture_box_camera_next(PictureBoxEncoded *about, uint32_t key) {
    uint32_t wish = atomic_load(&box.wish);
    if (!wish) return -1;
    // In this order, and not over that of an opening that comes in between.
    int64_t before = atomic_load(&box.asked), now = now_ms();
    atomic_compare_exchange_strong(&box.asked, &before, now);
    // After a sleep this may be here before the guard is.
    if (now - before > PATIENCE_MS) {
        pthread_mutex_lock(&box.door);
        if (atomic_load(&box.wish) == wish) end_locked(wish, NOBODY_LOOKED);
        pthread_mutex_unlock(&box.door);
        return -1;
    }
    if (key) atomic_store(&box.want_key, true);
    pthread_mutex_lock(&box.desk);
    uint32_t any = ours() ? picture_box_next_encoded(box.encoder, about) : 0;
    pthread_mutex_unlock(&box.desk);
    return (int32_t)any;
}

uint32_t picture_box_camera_take(uint8_t *bytes, size_t room) {
    pthread_mutex_lock(&box.desk);
    uint32_t done = ours() ? picture_box_take_encoded(box.encoder, bytes, room) : 0;
    pthread_mutex_unlock(&box.desk);
    return done;
}

uint32_t picture_box_camera_mirror(PictureBoxSize *size) {
    pthread_mutex_lock(&box.desk);
    bool any = box.newest && ours();
    if (any) *size = (PictureBoxSize){(uint32_t)CVPixelBufferGetWidth(box.newest), (uint32_t)CVPixelBufferGetHeight(box.newest)};
    pthread_mutex_unlock(&box.desk);
    return any;
}

uint32_t picture_box_camera_take_mirror(uint8_t *pixels, size_t len) {
    pthread_mutex_lock(&box.desk);
    CVPixelBufferRef picture = box.newest;
    bool fits = picture && ours() && len == CVPixelBufferGetWidth(picture) * CVPixelBufferGetHeight(picture) * 4;
    if (fits) box.newest = NULL;
    pthread_mutex_unlock(&box.desk);
    if (!fits) return 0;
    size_t w = CVPixelBufferGetWidth(picture), h = CVPixelBufferGetHeight(picture);
    bool done = convert_out(picture, pixels);
    CVPixelBufferRelease(picture);
    // Left is left, as in a mirror. The others get it as it is.
    for (size_t y = 0; done && y < h; y++) {
        uint8_t *row = pixels + y * w * 4;
        for (size_t a = 0, b = w - 1; a < b; a++, b--) {
            uint32_t left, right;
            memcpy(&left, row + a * 4, 4);
            memcpy(&right, row + b * 4, 4);
            memcpy(row + a * 4, &right, 4);
            memcpy(row + b * 4, &left, 4);
        }
    }
    return done;
}

size_t picture_box_camera_why(uint8_t *text, size_t room) {
    const char *why = atomic_load(&box.why);
    size_t len = strlen(why);
    if (len > room) return 0;
    memcpy(text, why, len);
    return len;
}

// The pretended camera: whoever calls picture_box_camera_pretend is its thread.

static _Atomic uint32_t pretend_ticket;

static const char *pretend_well(void) { return NULL; }
static void pretend_stop(void) { atomic_store(&pretend_ticket, 0); }

static const char *pretend_start(uint32_t ticket) {
    atomic_store(&pretend_ticket, ticket);
    return NULL;
}

static const Camera pretend_camera = {pretend_well, pretend_start, pretend_stop, pretend_well};

uint32_t picture_box_camera_pretend(uint32_t w, uint32_t h, const uint8_t *pixels, size_t len) {
    uint32_t ticket = atomic_load(&pretend_ticket);
    if (!ticket || !w || !h || len / 4 / w != h || len != (size_t)w * h * 4) return 0;
    CFDictionaryRef form = engine_video_form();
    CVPixelBufferRef picture = NULL;
    bool done = !CVPixelBufferCreate(NULL, w, h, kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange, form, &picture) && convert_in(pixels, w, h, picture);
    CFRelease(form);
    if (done) camera_frame(ticket, picture);
    if (picture) CVPixelBufferRelease(picture);
    return done;
}
