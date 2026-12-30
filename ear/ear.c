// Turns speech into text for MootStone, with the engine of Hex. It opens no microphone, no file but its model, and no
// connection: sound comes in on its input, text goes out on its output, and it ends when its input does.
//
// In come parts of one letter, a length in four bytes (the smallest first) and as many bytes:
//   B  somebody begins to speak, with a number in four bytes
//   S  sound: 16,000 samples a second, one channel, 32-bit floats
//   E  they have finished
//   X  forget it
// Out come lines:
//   ready
//   part NUMBER what has been heard so far
//   said NUMBER all of it
//   bad NUMBER why
//   old, when this processor cannot do it, and nothing else
#include "../packages/talk_key/c/threads.h"
#include "transcribe.h"
#include "transcribe/parakeet.h"
#include <math.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#define read _read
#define strdup _strdup
#else
#include <unistd.h>
#endif
#ifdef __linux__
#include <sys/auxv.h>
#endif

enum { RATE = 16000, MOST = 140 * RATE, PART_MOST = 1 << 20, STEP = RATE / 5 };

// One thread reads, so that whoever writes never waits for the engine. The other listens.
static Lock desk = LOCK_OPEN;
static Bell came = BELL_STILL;
static float sound[MOST];
static size_t got;
static uint32_t turn;
static bool speaking;
static atomic_bool finished;
// The one that is not wanted any more, so that a long look at it stops. Of one that has finished, only the end is wanted.
static atomic_bool dropped, partly;

static bool in(void *to, size_t n) {
    for (size_t at = 0; at < n;) {
        long r = read(0, (char *)to + at, (unsigned)(n - at));
        if (r <= 0) return false;
        at += (size_t)r;
    }
    return true;
}

static void wipe(float *of, size_t *count) {
    memset(of, 0, *count * sizeof *of);
    *count = 0;
}

static void forget(void) {
    wipe(sound, &got);
    speaking = false;
    atomic_store(&finished, false);
}

static void reads(void) {
    static float piece[PART_MOST / sizeof(float)];
    for (;;) {
        unsigned char head[5];
        if (!in(head, sizeof head)) break;
        uint32_t n = head[1] | (uint32_t)head[2] << 8 | (uint32_t)head[3] << 16 | (uint32_t)head[4] << 24;
        if (n > sizeof piece || n % sizeof(float) || !in(piece, n)) break;
        lock(&desk);
        if (head[0] == 'B' && n == sizeof turn) {
            atomic_store(&dropped, true);
            forget();
            memcpy(&turn, piece, sizeof turn);
            speaking = true;
        } else if (head[0] == 'S' && speaking && !finished) {
            size_t count = n / sizeof(float), room = MOST - got;
            if (count > room) count = room;
            for (size_t i = 0; i < count; i++) sound[got + i] = isfinite(piece[i]) ? fminf(1, fmaxf(-1, piece[i])) : 0;
            got += count;
        } else if (head[0] == 'E' && speaking) {
            atomic_store(&finished, true);
        } else if (head[0] == 'X') {
            atomic_store(&dropped, true);
            forget();
        }
        ring(&came);
        unlock(&desk);
    }
    // Nobody is there any more. The engine may be busy, and there is nothing to put away.
    _exit(0);
}

// One line, whatever is in the text.
static void out(const char *what, uint32_t number, const char *text) {
    printf("%s %u ", what, number);
    for (const char *c = text ? text : ""; *c; c++) putchar((unsigned char)*c < ' ' || *c == 127 ? ' ' : *c);
    putchar('\n');
    fflush(stdout);
}

static bool unwanted(void *unused) {
    (void)unused;
    return atomic_load(&dropped) || (atomic_load(&partly) && atomic_load(&finished));
}

// scripts/ear.sh makes the engine for the processors that most computers have. It would crash on the others.
static bool too_weak(void) {
#if defined(_WIN32) && defined(_M_X64)
    return !IsProcessorFeaturePresent(PF_AVX2_INSTRUCTIONS_AVAILABLE);
#elif defined(__x86_64__)
    return !__builtin_cpu_supports("avx2") || !__builtin_cpu_supports("fma") || !__builtin_cpu_supports("bmi2");
#elif defined(__linux__) && defined(__aarch64__)
    unsigned long can = getauxval(AT_HWCAP);
    return !(can & HWCAP_ASIMDDP) || !(can & HWCAP_ASIMDHP);
#else
    return false;
#endif
}

// What it looks at for one more piece of a sentence: this much from before, the piece, and as much after it.
enum { LEFT_MS = 5600, STEP_MS = 400, STEPS_MOST_MS = 1600 };

// How long the pieces are, so that this computer needs less than half of its time for them. 0 when it is too slow for any.
static int piece_ms(struct transcribe_session *session, const float *silence, const struct transcribe_run_params *run) {
#ifdef __APPLE__
    // Every Mac that this runs on is fast enough.
    (void)session, (void)silence, (void)run;
    return STEP_MS;
#endif
    for (int ms = STEP_MS; ms <= STEPS_MOST_MS; ms *= 2) {
        int len = (LEFT_MS + 2 * ms) * (RATE / 1000);
        // A length takes longer the first time, when room is made for it.
        int64_t from = now_ns();
        transcribe_run(session, silence, len, run);
        if (now_ns() - from >= (int64_t)ms * 500000 && now_ns() - from < STEPS_MOST_MS * INT64_C(1000000)) {
            from = now_ns();
            transcribe_run(session, silence, len, run);
        }
        int64_t took = now_ns() - from;
        if (took < (int64_t)ms * 500000) return ms;
        // The longer ones take longer.
        if (took >= STEPS_MOST_MS * INT64_C(500000)) break;
    }
    return 0;
}

int main(int count, char **args) {
    if (count != 2) return 2;
#ifdef _WIN32
    // Else Windows would change bytes on their way in and out.
    _setmode(0, _O_BINARY);
    _setmode(1, _O_BINARY);
#endif
    if (too_weak()) {
        puts("old");
        return 1;
    }
    transcribe_log_set(NULL, NULL);
    struct transcribe_model_load_params how;
    transcribe_model_load_params_init(&how);
    struct transcribe_model *model = NULL;
    struct transcribe_session *session = NULL;
    transcribe_status status = transcribe_model_load_file(args[1], &how, &model);
    if (status == TRANSCRIBE_OK) {
        struct transcribe_session_params with;
        transcribe_session_params_init(&with);
        status = transcribe_session_init(model, &with, &session);
    }
    if (status != TRANSCRIBE_OK) {
        out("bad", 0, transcribe_status_string(status));
        // The engine takes itself down badly on a Mac when it ends in the usual way, here and below.
        _exit(1);
    }
    transcribe_set_abort_callback(session, unwanted, NULL);
    struct transcribe_run_params run;
    transcribe_run_params_init(&run);
    run.timestamps = TRANSCRIBE_TIMESTAMPS_NONE;
    static float mine[MOST];
    // The first time takes longer than all others, so it is not left to the first words.
    transcribe_run(session, mine, RATE, &run);
    int piece = piece_ms(session, mine, &run);
    if (!apart(reads)) _exit(1);
    printf("ready\n");
    fflush(stdout);

    uint32_t now = 0;
    size_t fed = 0;
    bool live = false;
    char *last = strdup("");
    for (;;) {
        lock(&desk);
        while (!speaking || (turn == now && !finished && got - fed < STEP)) {
            if (!speaking) wipe(mine, &fed);
            await(&came, &desk);
        }
        bool anew = turn != now, end = finished;
        if (anew) {
            wipe(mine, &fed);
            now = turn;
        }
        atomic_store(&dropped, false);
        size_t from = fed;
        fed = got;
        memcpy(mine + from, sound + from, (fed - from) * sizeof *mine);
        if (end) forget();
        unlock(&desk);

        if (anew) {
            transcribe_stream_reset(session);
            struct transcribe_stream_params stream;
            transcribe_stream_params_init(&stream);
            // On a fast computer the first words show after about a second.
            struct transcribe_parakeet_buffered_stream_ext steps;
            transcribe_parakeet_buffered_stream_ext_init(&steps);
            steps.left_ms = LEFT_MS;
            steps.chunk_ms = steps.right_ms = piece;
            if (transcribe_model_accepts_ext_kind(model, TRANSCRIBE_EXT_SLOT_STREAM, TRANSCRIBE_EXT_KIND_PARAKEET_BUFFERED_STREAM)) stream.family = &steps.ext;
            live = piece && transcribe_stream_begin(session, &run, &stream) == TRANSCRIBE_OK;
            free(last);
            last = strdup("");
        }
        if (end) {
            // All of it at once is heard better than piece by piece, and takes less than half a second on most computers.
            transcribe_stream_reset(session);
            status = fed ? transcribe_run(session, mine, (int)fed, &run) : TRANSCRIBE_OK;
            if (!atomic_load(&dropped)) {
                if (status == TRANSCRIBE_OK) out("said", now, fed ? transcribe_full_text(session) : "");
                else out("bad", now, transcribe_status_string(status));
            }
            wipe(mine, &fed);
            continue;
        }
        if (!live || fed == from) continue;
        struct transcribe_stream_update update;
        transcribe_stream_update_init(&update);
        atomic_store(&partly, true);
        status = transcribe_stream_feed(session, mine + from, (int)(fed - from), &update);
        atomic_store(&partly, false);
        if (status != TRANSCRIBE_OK) {
            live = false;
            continue;
        }
        struct transcribe_stream_text text;
        transcribe_stream_text_init(&text);
        if (atomic_load(&dropped) || transcribe_stream_get_text(session, &text) != TRANSCRIBE_OK || !text.full_text || !strcmp(text.full_text, last)) continue;
        free(last);
        last = strdup(text.full_text);
        out("part", now, last);
    }
}
