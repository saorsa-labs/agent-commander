// Tests of the camera's switch and its guard. No camera: camera_mac.m is left out, and a made-up device takes its place.
#include "../camera.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define CHECK(yes) ((yes) ? (void)0 : (fprintf(stderr, "line %d: %s\n", __LINE__, #yes), exit(1)))

enum { W = 320, H = 180, ROOM = 1 << 20 };

static const char NO[] = "No.", LOCKED[] = "Locked.";

static double seconds(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

// The made-up device: a thread that gives 30 pictures a second, whether anybody still wants them or not.

static _Atomic(const char *) permission, refuses, trouble;
static _Atomic uint32_t starts, on, blind, start_ms, check_ms, allow_ms, every_us = 33000;
static _Atomic uint64_t number;
static _Atomic size_t cols = W, rows = H;
static uint32_t ticket;
static pthread_t thread;

static CVPixelBufferRef made(size_t w, size_t h, uint64_t n) {
    uint8_t *pixels = malloc(w * h * 4);
    CVPixelBufferRef picture;
    CFDictionaryRef form = engine_video_form();
    CHECK(pixels && !CVPixelBufferCreate(NULL, w, h, kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange, form, &picture));
    CFRelease(form);
    picture_box_pattern((uint32_t)w, (uint32_t)h, n, pixels, w * h * 4);
    CHECK(convert_in(pixels, (uint32_t)w, (uint32_t)h, picture));
    free(pixels);
    return picture;
}

static void *film(void *unused) {
    (void)unused;
    while (atomic_load(&on)) {
        if (!atomic_load(&blind)) {
            CVPixelBufferRef picture = made(atomic_load(&cols), atomic_load(&rows), atomic_fetch_add(&number, 1) % 4096);
            camera_frame(ticket, picture);
            CVPixelBufferRelease(picture);
        }
        usleep(atomic_load(&every_us));
    }
    return NULL;
}

bool camera_here(void) { return true; }
static const char *fake_allowed(void) {
    usleep(atomic_load(&allow_ms) * 1000);
    return atomic_load(&permission);
}

static const char *fake_start(uint32_t t) {
    atomic_fetch_add(&starts, 1);
    usleep(atomic_load(&start_ms) * 1000);
    const char *no = atomic_load(&refuses);
    if (no) return no;
    // Never two at once.
    CHECK(!atomic_exchange(&on, 1));
    ticket = t;
    CHECK(!pthread_create(&thread, NULL, film, NULL));
    return NULL;
}

static void fake_stop(void) {
    if (atomic_exchange(&on, 0)) CHECK(!pthread_join(thread, NULL));
}

static const char *fake_check(void) {
    usleep(atomic_load(&check_ms) * 1000);
    return atomic_load(&trouble);
}

const Camera real_camera = {fake_allowed, fake_start, fake_stop, fake_check};

// What the tests ask.

static bool says(const char *what) {
    char why[256] = {0};
    picture_box_camera_why((uint8_t *)why, sizeof why - 1);
    return *what ? strstr(why, what) != NULL : !*why;
}

static uint8_t bytes[ROOM];

// The next picture, or -1 when it closed, or 0 when none came in time.
static int32_t next(PictureBoxEncoded *about, double for_s, bool key) {
    for (double until = seconds() + for_s; seconds() < until; usleep(1000)) {
        int32_t any = picture_box_camera_next(about, key);
        if (any < 0) return any;
        if (any && picture_box_camera_take(bytes, about->len)) return 1;
    }
    return 0;
}

// How long until it closed by itself, while somebody goes on asking.
static double closes(double most) {
    PictureBoxEncoded about;
    double from = seconds();
    while (next(&about, 0.01, false) >= 0) CHECK(seconds() < from + most);
    return seconds() - from;
}

static void closed(void) {
    PictureBoxEncoded about;
    PictureBoxSize size;
    CHECK(!atomic_load(&on) && picture_box_camera_next(&about, 0) == -1 && !picture_box_camera_take(bytes, ROOM));
    CHECK(!picture_box_camera_mirror(&size) && !picture_box_camera_take_mirror(bytes, W * H * 4));
}

static void open_it(void) {
    PictureBoxEncoded about;
    picture_box_camera_open(0);
    CHECK(next(&about, 4, false) == 1 && about.key && says(""));
}

static void pictures(void) {
    PictureBoxEncoded about;
    PictureBoxSize size;
    int32_t d = picture_box_open_decoder();
    uint8_t *pixels = malloc(W * H * 4), *back = malloc(W * H * 4);
    closed();
    picture_box_camera_open(0);
    uint64_t before = 0;
    int32_t last = -1;
    for (int i = 0; i < 60; i++) {
        CHECK(next(&about, 4, i == 30) == 1 && about.at_ms > before && (i || about.key));
        before = about.at_ms;
        CHECK(picture_box_decode(d, bytes, about.len) == PICTURE_BOX_PICTURE && picture_box_next_picture(d, &size) && size.w == W && size.h == H);
        CHECK(picture_box_take_picture(d, pixels, W * H * 4));
        int32_t n = picture_box_pattern_number(W, H, pixels, W * H * 4);
        CHECK(n > last);
        last = n;
    }
    bool key = false;
    picture_box_camera_next(&about, 1);
    for (int i = 0; i < 10 && !key; i++) CHECK(next(&about, 4, false) == 1), key = about.key;
    CHECK(key);
    // The mirror: once, only with the right room, and the other way round.
    while (!picture_box_camera_mirror(&size)) usleep(1000);
    CHECK(size.w == W && size.h == H && !picture_box_camera_take_mirror(pixels, W * H * 4 - 4));
    atomic_store(&blind, 1);
    usleep(100000);
    CHECK(picture_box_camera_take_mirror(pixels, W * H * 4) && !picture_box_camera_mirror(&size) && !picture_box_camera_take_mirror(pixels, W * H * 4));
    for (size_t i = 0; i < W * H; i++) memcpy(back + (i / W * W + W - 1 - i % W) * 4, pixels + i * 4, 4);
    CHECK(picture_box_pattern_number(W, H, back, W * H * 4) > last);
    atomic_store(&blind, 0);
    picture_box_camera_close();
    closed();
    CHECK(says("") && atomic_load(&starts) == 1);
    picture_box_close_decoder(d);
    free(pixels), free(back);

    // Of 60 a second, half.
    atomic_store(&every_us, 15000);
    open_it();
    double from = seconds();
    int n = 0;
    while (seconds() < from + 2) n += next(&about, 0.01, false);
    CHECK(n >= 30 && n <= 72);
    atomic_store(&every_us, 33000);
    picture_box_camera_close();

    // Another size, and one that cannot be sent.
    atomic_store(&cols, 640), atomic_store(&rows, 480);
    open_it();
    atomic_store(&cols, W), atomic_store(&rows, H);
    while (!picture_box_camera_mirror(&size) || size.w != W) CHECK(next(&about, 4, false) == 1);
    atomic_store(&cols, 2560), atomic_store(&rows, 1440);
    CHECK(closes(4) < 3 && says("cannot be sent"));
    atomic_store(&cols, W), atomic_store(&rows, H);
    closed();
}

static void troubles(void) {
    PictureBoxEncoded about;
    // Not allowed: the device is not touched.
    atomic_store(&permission, CAMERA_NOT_ALLOWED);
    uint32_t had = atomic_load(&starts);
    picture_box_camera_open(0);
    CHECK(closes(2) < 1 && says("does not let") && atomic_load(&starts) == had);
    // Still asking, for longer than anybody else may be silent.
    atomic_store(&permission, STILL_ASKING_CAMERA);
    picture_box_camera_open(0);
    CHECK(!next(&about, 3, false) && atomic_load(&starts) == had);
    atomic_store(&permission, NULL);
    CHECK(next(&about, 2, false) == 1 && atomic_load(&starts) == had + 1);
    picture_box_camera_close();
    // Closed before there was an answer: it does not open when that comes.
    atomic_store(&permission, STILL_ASKING_CAMERA);
    picture_box_camera_open(0);
    CHECK(!next(&about, 0.3, false));
    picture_box_camera_close();
    atomic_store(&permission, NULL);
    usleep(400000);
    closed();
    CHECK(atomic_load(&starts) == had + 1);
    // Closed while the system says yes: it does not even start.
    atomic_store(&allow_ms, 300);
    picture_box_camera_open(0);
    usleep(100000);
    picture_box_camera_close();
    atomic_store(&allow_ms, 0);
    closed();
    CHECK(atomic_load(&starts) == had + 1);
    // Asleep while it is asked: the same.
    atomic_store(&permission, STILL_ASKING_CAMERA);
    picture_box_camera_open(0);
    CHECK(!next(&about, 0.3, false));
    camera_shut("Asleep.");
    atomic_store(&permission, NULL);
    usleep(400000);
    closed();
    CHECK(says("Asleep.") && atomic_load(&starts) == had + 1);

    // Locked while it is asked: a yes after that opens nothing.
    atomic_store(&permission, STILL_ASKING_CAMERA);
    picture_box_camera_open(0);
    CHECK(!next(&about, 0.3, false));
    atomic_store(&permission, LOCKED);
    CHECK(closes(2) < 0.5 && says("Locked."));
    atomic_store(&permission, NULL);
    usleep(400000);
    closed();
    CHECK(atomic_load(&starts) == had + 1);

    // Asleep: it is closed when camera_shut returns, says why, and stays closed.
    open_it();
    camera_shut("Asleep.");
    closed();
    usleep(400000);
    closed();
    CHECK(says("Asleep.") && atomic_load(&starts) == had + 2);
    // The next sleep does not say so of a camera that was off.
    open_it();
    picture_box_camera_close();
    camera_shut("Asleep.");
    CHECK(says(""));
    // Locked.
    open_it();
    atomic_store(&trouble, LOCKED);
    CHECK(closes(2) < 0.5 && says("Locked."));
    atomic_store(&trouble, NULL);
    usleep(300000);
    closed();
    // It does not start.
    atomic_store(&refuses, NO);
    picture_box_camera_open(0);
    CHECK(closes(2) < 1 && says("No."));
    atomic_store(&refuses, NULL);
    closed();
    // It gives nothing any more, and it never gave anything.
    open_it();
    atomic_store(&blind, 1);
    double took = closes(4);
    CHECK(took > 0.5 && took < 2 && says("stopped answering"));
    picture_box_camera_open(0);
    took = closes(4);
    CHECK(took > 0.5 && took < 2 && says("stopped answering"));
    atomic_store(&blind, 0);
    closed();
    // Nobody looks.
    open_it();
    for (double from = seconds(); atomic_load(&on); usleep(1000)) CHECK(seconds() < from + 3);
    CHECK(says("for 2 seconds"));
    closed();
    // Nobody looked, and whoever does is here before the guard, as after a sleep.
    open_it();
    atomic_store(&check_ms, 2600);
    usleep(2300000);
    CHECK(picture_box_camera_next(&about, 0) == -1 && says("for 2 seconds"));
    atomic_store(&check_ms, 0);
    closed();
    // Closing waits for a start that is on its way, and then it is closed.
    atomic_store(&start_ms, 400);
    picture_box_camera_open(0);
    usleep(100000);
    picture_box_camera_close();
    closed();
    // Off and on again meanwhile.
    picture_box_camera_open(0);
    usleep(100000);
    picture_box_camera_close();
    atomic_store(&start_ms, 0);
    open_it();
    // And open twice is open once.
    open_it();
    picture_box_camera_close();
    closed();
    // One that comes late, after it was closed, leaves nothing behind.
    CVPixelBufferRef late = made(W, H, 9);
    CFIndex holds = CFGetRetainCount(late);
    open_it();
    uint32_t old = ticket;
    // And neither does the newest one.
    atomic_store(&blind, 1);
    usleep(100000);
    camera_frame(old, late);
    CHECK(CFGetRetainCount(late) > holds);
    picture_box_camera_close();
    atomic_store(&blind, 0);
    CHECK(CFGetRetainCount(late) == holds);
    camera_frame(old, late);
    CHECK(CFGetRetainCount(late) == holds);
    CVPixelBufferRelease(late);
    // The pretended one, from outside.
    static uint8_t pixels[W * H * 4];
    picture_box_pattern(W, H, 5, pixels, sizeof pixels);
    CHECK(!picture_box_camera_pretend(W, H, pixels, sizeof pixels));
    had = atomic_load(&starts);
    picture_box_camera_open(1);
    for (double from = seconds(); !picture_box_camera_pretend(W, H, pixels, sizeof pixels); usleep(1000)) CHECK(seconds() < from + 2);
    CHECK(!picture_box_camera_pretend(W, H, pixels, sizeof pixels - 4) && !picture_box_camera_pretend(0, H, pixels, 0) && !picture_box_camera_pretend(1u << 31, 1u << 31, pixels, 0));
    CHECK(next(&about, 2, false) == 1 && about.key);
    picture_box_camera_close();
    CHECK(!picture_box_camera_pretend(W, H, pixels, sizeof pixels) && atomic_load(&starts) == had);
    closed();
}

// Everything at once, from many sides.

static _Atomic bool over;

static void *one_of_many(void *seed) {
    static _Atomic uint32_t who;
    uint32_t me = atomic_fetch_add(&who, 1) % 5;
    uint64_t dice = (uint64_t)(uintptr_t)seed;
    uint8_t *room = malloc(W * H * 4);
    PictureBoxEncoded about;
    PictureBoxSize size;
    while (!atomic_load(&over)) {
        dice ^= dice << 13, dice ^= dice >> 7, dice ^= dice << 17;
        if (me == 0) picture_box_camera_open(dice % 8 == 0);
        else if (me == 1) picture_box_camera_close();
        else if (me == 2) camera_shut("Asleep.");
        else if (me == 3 && picture_box_camera_next(&about, dice % 4 == 0) > 0 && about.len <= W * H * 4) picture_box_camera_take(room, about.len);
        else if (me == 4 && picture_box_camera_mirror(&size)) picture_box_camera_take_mirror(room, W * H * 4);
        usleep(me < 3 ? dice % 40000 : dice % 2000);
    }
    free(room);
    return NULL;
}

static void crowd(int for_s) {
    pthread_t all[8];
    atomic_store(&every_us, 3000);
    for (uintptr_t i = 0; i < 8; i++) CHECK(!pthread_create(&all[i], NULL, one_of_many, (void *)(i * 77 + 1)));
    sleep((unsigned)for_s);
    atomic_store(&over, true);
    for (int i = 0; i < 8; i++) pthread_join(all[i], NULL);
    picture_box_camera_close();
    closed();
    CHECK(atomic_load(&starts) > 10);
    // Nothing is stuck.
    open_it();
    picture_box_camera_close();
    closed();
}

int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1], "pictures")) pictures();
    else if (argc == 2 && !strcmp(argv[1], "troubles")) troubles();
    else if (argc == 3 && !strcmp(argv[1], "crowd")) crowd(atoi(argv[2]));
    else return 2;
    return 0;
}
