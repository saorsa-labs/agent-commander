// Does what the lines on its input say, and tells what it sees. linux_test.py talks to it.
#include "../talk_key.h"
#include "../threads.h"
#include <inttypes.h>
#include <math.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static bool looks, takes, waits, stamps;
static int64_t opened;
static int64_t samples, turns;
static double sum;
static float last;

static void look(void) {
    static uint64_t before[2] = {UINT64_MAX};
    static char names_before[600];
    uint64_t both[2];
    uint8_t hold[256], send[256];
    char names[600];
    talk_key_keys(both, 2);
    if (stamps && both[0] != before[0]) fprintf(stderr, "%lld ms: %llu\n", (long long)(now_ns() / 1000000), (unsigned long long)both[0]);
    if (memcmp(both, before, sizeof both)) printf("keys %" PRIu64 " %" PRIu64 "\n", both[0], both[1]);
    memcpy(before, both, sizeof both);
    snprintf(names, sizeof names, "names %u|%s|%s", talk_key_names(hold, sizeof hold, send, sizeof send), (char *)hold, (char *)send);
    if (strcmp(names, names_before)) puts(names);
    memcpy(names_before, names, sizeof names);
}

static void take(void) {
    static float some[65536];
    int64_t n = talk_key_take(some, 65536);
    if (n < 0) {
        uint8_t why[WHY_MOST + 1] = {0};
        talk_key_why(why, WHY_MOST);
        printf("closed %s\n", (char *)why);
        takes = false;
    }
    for (int64_t i = 0; i < n; i++) {
        // How often it goes up through zero says how high the tone is.
        turns += last <= 0 && some[i] > 0;
        last = some[i];
        sum += some[i] * some[i];
    }
    if (waits && n > 0) fprintf(stderr, "first sound after %.1f ms\n", (double)(now_ns() - opened) / 1e6), waits = false;
    samples += n > 0 ? n : 0;
}

static bool obey(char *line) {
    line[strcspn(line, "\n")] = 0;
    if (!strcmp(line, "quit")) return false;
    if (!strcmp(line, "look")) looks = true;
    if (!strcmp(line, "look away")) looks = false;
    if (!strcmp(line, "stamps")) stamps = true;
    if (!strcmp(line, "possible")) printf("possible %u\n", talk_key_possible());
    if (!strcmp(line, "only")) printf("only %u\n", talk_key_only_notices());
    if (!strncmp(line, "say ", 4)) {
        char *words = strchr(line, '|');
        // One line is one command, so here a ~ begins the next line of the words.
        for (char *at = words; (at = strchr(at, '~'));) *at = '\n';
        talk_key_notice((uint8_t *)line + 4, (size_t)(words - line - 4), (uint8_t *)words + 1, strlen(words + 1));
    }
    if (!strcmp(line, "end")) talk_key_notice_end();
    if (!strcmp(line, "open")) {
        uint8_t why[WHY_MOST + 1] = {0};
        int64_t from = now_ns();
        int32_t is = talk_key_open(why, WHY_MOST);
        printf("open %d %s\n", is > 0, is < 0 ? (char *)why : "");
        fprintf(stderr, "opened in %.1f ms\n", (double)(now_ns() - from) / 1e6);
        takes = waits = is == OPEN, opened = from;
        samples = turns = 0, sum = 0;
    }
    if (!strcmp(line, "heard")) {
        printf("heard %" PRId64 " %" PRId64 " %.4f %.3f\n", samples, turns, samples ? sqrt(sum / (double)samples) : 0, (double)talk_key_level());
        samples = turns = 0, sum = 0;
    }
    if (!strcmp(line, "close")) {
        int64_t from = now_ns();
        talk_key_close();
        takes = false;
        fprintf(stderr, "closed in %.1f ms\n", (double)(now_ns() - from) / 1e6);
        puts("shut");
    }
    return true;
}

int main(void) {
    static char line[70000];
    setvbuf(stdout, NULL, _IOLBF, 0);
    setvbuf(stdin, NULL, _IONBF, 0);
    for (;;) {
        if (looks) look();
        if (takes) take();
        if (talk_key_noticed()) puts("clicked");
        if (poll(&(struct pollfd){.fd = 0, .events = POLLIN}, 1, takes ? 5 : 20) > 0 && (!fgets(line, sizeof line, stdin) || !obey(line))) break;
    }
    talk_key_close();
    return 0;
}
