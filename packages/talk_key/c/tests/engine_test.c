// Tests of the engine with made-up sound. This program is built without device_mac.m: what it calls the real device is the
// thread below, so it cannot reach a microphone.
#include "../engine.c"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(yes) ((yes) ? (void)0 : (fprintf(stderr, "line %d: %s\n", __LINE__, #yes), exit(1)))

static uint64_t dice(uint64_t *seed) {
    *seed ^= *seed << 13, *seed ^= *seed >> 7, *seed ^= *seed << 17;
    return *seed;
}

static bool why_is(const char *part) {
    char text[WHY_MOST + 1] = {0};
    talk_key_why((uint8_t *)text, WHY_MOST);
    return *part ? strstr(text, part) != NULL : !*text;
}

static int32_t open_it(void) {
    uint8_t why[WHY_MOST];
    return talk_key_open(why, sizeof why);
}

static int32_t ask(void) {
    uint8_t why[WHY_MOST];
    return talk_key_ask(why, sizeof why);
}

// How many samples of the ring are not zero.
static size_t left_behind(void) {
    size_t n = 0;
    lock(&box.desk);
    for (size_t i = 0; i < RING; i++) n += box.ring[i] != 0;
    unlock(&box.desk);
    return n;
}

static bool wait_closed(int ms) {
    for (; ms > 0 && atomic_load(&box.session); ms -= 10) rest_ms(10);
    // The session ends just before the sound is wiped.
    lock(&box.door);
    unlock(&box.door);
    return !atomic_load(&box.session);
}

// The stand-in for the real device.

static _Atomic(const char *) permission, refuses;
static _Atomic uint32_t ticket;
static _Atomic int running, playing, begun, entered, health, asked, refusals, silent, allowed_takes_ms, start_takes_ms;

// Threads here end by themselves, so whoever waits for one looks at what it counts down last.
static void wait_for(_Atomic int *left) {
    while (atomic_load(left)) rest_ms(1);
}

static void audio_thread(void) {
    uint64_t seed = 7;
    static float in[4096];
    for (int i = 0; i < 4096; i++) in[i] = 0.3f;
    while (atomic_load(&running)) {
        if (!atomic_load(&silent)) talk_key_engine_record(atomic_load(&ticket), in, 1 + dice(&seed) % 4096);
        rest_ms(1);
    }
    atomic_store(&playing, 0);
}

static const char *fake_allowed(bool may_ask) {
    if (may_ask) atomic_fetch_add(&asked, 1);
    atomic_store(&entered, 1);
    rest_ms((uint32_t)atomic_load(&allowed_takes_ms));
    return atomic_load(&permission);
}

static const char *fake_start(uint32_t t) {
    const char *no = atomic_load(&refuses);
    if (no) return no;
    if (atomic_load(&refusals) > 0 && atomic_fetch_sub(&refusals, 1) > 0) return talk_key_not_started;
    atomic_store(&entered, 2);
    rest_ms((uint32_t)atomic_load(&start_takes_ms));
    atomic_store(&ticket, t);
    atomic_fetch_add(&begun, 1);
    atomic_store(&running, 1);
    atomic_store(&playing, 1);
    CHECK(apart(audio_thread));
    return NULL;
}

static void fake_stop(void) {
    if (atomic_exchange(&running, 0)) wait_for(&playing);
}

static Health fake_check(const char **why) {
    *why = "It gave up.";
    return (Health)atomic_exchange(&health, ALL_WELL);
}

const Device talk_key_real_device = {fake_allowed, fake_start, fake_stop, fake_check};

// The tests.

static void order(void) {
    talk_key_pretend(ALLOWED);
    uint64_t seed = 5;
    for (int round = 0; round < 40; round++) {
        CHECK(open_it() == OPEN && why_is(""));
        uint32_t said = 0, heard = 0;
        static float in[9000], out[9000];
        for (int turn = 0; turn < 400; turn++) {
            size_t n = dice(&seed) % 9000;
            for (size_t i = 0; i < n; i++) in[i] = (float)(++said % 65521 + 1) / 65536;
            talk_key_pretend_turn(in, n);
            for (;;) {
                size_t room = 1 + dice(&seed) % 9000;
                int64_t got = talk_key_take(out, room);
                CHECK(got >= 0 && got <= (int64_t)room);
                for (int64_t i = 0; i < got; i++) CHECK(out[i] == (float)(++heard % 65521 + 1) / 65536);
                if (!got || dice(&seed) % 4 == 0) break;
            }
        }
        // What was taken is gone from here too.
        CHECK(left_behind() == said - heard);
        talk_key_close();
        CHECK(!left_behind() && talk_key_take(out, 1) == -1 && talk_key_level() == 0);
    }
}

static void overflow(void) {
    static float in[RING * 2 + 100], out[RING * 2 + 100];
    for (size_t i = 0; i < RING * 2 + 100; i++) in[i] = (float)(i + 1) / (RING * 4);
    size_t sizes[] = {1000, RING - 1, RING, RING + 1, RING * 2 + 100};
    for (size_t s = 0; s < sizeof sizes / sizeof *sizes; s++) {
        CHECK(open_it() == OPEN);
        size_t said = 0;
        while (said < RING * 2 + 100) {
            size_t n = least(sizes[s], RING * 2 + 100 - said);
            talk_key_pretend_turn(in + said, n);
            said += n;
        }
        CHECK(talk_key_take(out, RING * 2) == RING);
        for (size_t i = 0; i < RING; i++) CHECK(out[i] == in[said - RING + i]);
        CHECK(!left_behind() && talk_key_take(out, 10) == 0);
    }
    // Numbers that are no sound.
    float odd[] = {NAN, INFINITY, -INFINITY, 7, -7};
    talk_key_pretend_turn(odd, 5);
    CHECK(talk_key_take(out, 5) == 5 && out[0] == 0 && out[1] == 1 && out[2] == -1 && out[3] == 1 && out[4] == -1);
    CHECK(talk_key_level() > 0 && talk_key_level() <= 1);
    CHECK(talk_key_take(out, 0) == 0);
    talk_key_close();
}

static void permission_first(void) {
    static float some[10];
    talk_key_pretend(NEVER_ASKED);
    CHECK(open_it() < 0 && why_is("Nobody has said yet") && open_it() < 0);
    CHECK(ask() == ASKING && ask() == ASKING && open_it() == ASKING && talk_key_take(some, 10) == -1);
    talk_key_pretend(ALLOWED);
    CHECK(ask() == OPEN && talk_key_take(some, 10) == -1 && open_it() == OPEN && why_is(""));
    talk_key_pretend(REFUSED);
    CHECK(ask() == -(int32_t)strlen(talk_key_not_allowed));
    // It was open, and may not be opened again.
    CHECK(open_it() < 0 && why_is("does not let") && talk_key_take(some, 10) == -1);
    talk_key_pretend(ALLOWED);
}

static _Atomic int opening;
static _Atomic int32_t said;

static void open_elsewhere(void) {
    atomic_store(&said, open_it());
    atomic_store(&opening, 0);
}

// Opens on another thread, and is back when the device is being asked (1) or started (2). A busy machine takes its time.
static void open_until(int step) {
    atomic_store(&entered, 0);
    CHECK(apart(open_elsewhere));
    while (atomic_load(&entered) != step) rest_ms(1);
}

// Somebody lets go while the microphone is still opening.
static void let_go(void) {
    static float some[10];
    int before = atomic_load(&begun);
    atomic_store(&allowed_takes_ms, 200);
    atomic_store(&opening, 1);
    open_until(1);
    talk_key_close();
    wait_for(&opening);
    CHECK(atomic_load(&said) < 0 && why_is("closed before it was open") && atomic_load(&begun) == before && talk_key_take(some, 10) == -1);
    atomic_store(&allowed_takes_ms, 0);

    atomic_store(&start_takes_ms, 200);
    atomic_store(&opening, 1);
    open_until(2);
    talk_key_close();
    CHECK(!atomic_load(&running) && !left_behind());
    wait_for(&opening);
    CHECK(talk_key_take(some, 10) == -1 && !atomic_load(&running));
    atomic_store(&start_takes_ms, 0);
}

// Only in a program where nobody has called talk_key_pretend: this is the way that the real device goes.
static void troubles(void) {
    static float some[RING];
    atomic_store(&permission, talk_key_not_asked);
    CHECK(open_it() < 0 && !atomic_load(&asked) && !atomic_load(&begun));
    atomic_store(&permission, talk_key_still_asking);
    CHECK(ask() == ASKING && atomic_load(&asked) == 1 && open_it() == ASKING && atomic_load(&asked) == 1 && !atomic_load(&begun));
    atomic_store(&permission, NULL);
    CHECK(ask() == OPEN && !atomic_load(&begun));
    let_go();

    atomic_store(&refuses, "There is no microphone.");
    CHECK(open_it() < 0 && why_is("There is no microphone."));
    atomic_store(&refuses, NULL);

    // The device changes: what was said before stays, and it goes on.
    CHECK(open_it() == OPEN);
    rest_ms(30);
    int before = atomic_load(&begun);
    atomic_store(&health, START_AGAIN);
    for (int i = 0; i < 100 && atomic_load(&begun) == before; i++) rest_ms(10);
    CHECK(atomic_load(&begun) == before + 1);
    rest_ms(30);
    CHECK(talk_key_take(some, RING) > 0 && some[0] == 0.3f);
    // The new one refuses at first.
    before = atomic_load(&begun);
    atomic_store(&refusals, 2);
    atomic_store(&health, START_AGAIN);
    for (int i = 0; i < 100 && atomic_load(&begun) == before; i++) rest_ms(10);
    rest_ms(30);
    CHECK(atomic_load(&begun) == before + 1 && talk_key_take(some, RING) > 0 && talk_key_level() > 0.5f);
    // It stops answering: the line rests, and after the third time it is over.
    atomic_store(&silent, 1);
    rest_ms(400);
    CHECK(talk_key_level() == 0);
    atomic_store(&silent, 0);
    atomic_store(&health, START_AGAIN);
    CHECK(wait_closed(1000) && why_is("It gave up.") && !atomic_load(&running));
    // One that goes on refusing is not opened.
    atomic_store(&refusals, 3);
    CHECK(open_it() < 0 && why_is("could not be started") && !left_behind() && atomic_load(&refusals) == 0);
    // It changes, and the new one does not start.
    CHECK(open_it() == OPEN);
    atomic_store(&refuses, "There is no microphone.");
    atomic_store(&health, START_AGAIN);
    CHECK(wait_closed(1000) && why_is("There is no microphone.") && !left_behind() && !atomic_load(&running));
    atomic_store(&refuses, NULL);

    CHECK(open_it() == OPEN && why_is(""));
    atomic_store(&health, GIVE_UP);
    CHECK(wait_closed(1000) && why_is("It gave up.") && !left_behind() && !atomic_load(&running));

    // As when the computer goes to sleep.
    CHECK(open_it() == OPEN);
    rest_ms(20);
    talk_key_engine_shut("It slept.");
    CHECK(why_is("It slept.") && !left_behind() && !atomic_load(&running) && talk_key_take(some, 1) == -1);

    // Nobody takes.
    int64_t from = now_ns();
    CHECK(open_it() == OPEN && wait_closed(3000) && why_is("2 seconds") && !left_behind() && !atomic_load(&running));
    CHECK(now_ns() - from > PATIENCE_NS && now_ns() - from < PATIENCE_NS + 600000000);

    // Somebody goes on taking for too long. The real limit is LONGEST_MS as it stands in engine.c.
    from = now_ns();
    CHECK(open_it() == OPEN);
    while (talk_key_take(some, RING) >= 0) rest_ms(10);
    CHECK(wait_closed(100) && why_is("2 minutes") && !left_behind() && !atomic_load(&running));
    CHECK(now_ns() - from > LONGEST_NS && now_ns() - from < LONGEST_NS + 600000000);
}

// Many at once, on the way of the real device and with nothing in order.
static _Atomic bool enough;
static _Atomic int numbers, many;

static void one_of_many(void) {
    uint64_t seed = (uint64_t)(atomic_fetch_add(&numbers, 1) + 1) * 7919 + 1;
    static _Thread_local float some[3000];
    uint8_t text[WHY_MOST];
    while (!atomic_load(&enough)) {
        switch (dice(&seed) % 12) {
            case 0: talk_key_open(text, sizeof text); break;
            case 1: if (dice(&seed) % 3 == 0) talk_key_close(); break;
            case 2: talk_key_engine_shut("It slept."); break;
            case 3: atomic_store(&health, dice(&seed) % 3); break;
            case 4: atomic_store(&refuses, dice(&seed) % 4 ? NULL : "No."); break;
            case 5: talk_key_why(text, sizeof text); break;
            case 6: talk_key_ask(text, sizeof text); break;
            case 7: { float l = talk_key_level(); CHECK(l >= 0 && l <= 1); break; }
            default: {
                int64_t n = talk_key_take(some, 1 + dice(&seed) % 3000);
                for (int64_t i = 0; i < n; i++) CHECK(some[i] == 0.3f);
            }
        }
        if (dice(&seed) % 8 == 0) rest_ms((uint32_t)(dice(&seed) % 3));
    }
    atomic_fetch_sub(&many, 1);
}

static void crowd(int seconds) {
    atomic_store(&many, 8);
    for (int i = 0; i < 8; i++) CHECK(apart(one_of_many));
    rest_ms((uint32_t)seconds * 1000);
    atomic_store(&enough, true);
    wait_for(&many);
    talk_key_close();
    CHECK(!left_behind() && !atomic_load(&running) && atomic_load(&begun) > 20);
}

int main(int n, char **args) {
    const char *what = n > 1 ? args[1] : "";
    if (!strcmp(what, "sound")) order(), overflow(), permission_first();
    else if (!strcmp(what, "troubles")) troubles();
    else if (!strcmp(what, "crowd")) crowd(n > 2 ? atoi(args[2]) : 10);
    else return 2;
    printf("%s: well\n", what);
    return 0;
}
