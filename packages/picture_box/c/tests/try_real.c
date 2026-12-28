// For a person at the computer: opens the real camera for 5 seconds, and says what it gave.
// Pictures stay in memory. Nothing starts without the argument, and no other test uses this program.
#include "../picture_box.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

enum { ROOM = 1 << 20 };

static double seconds(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

static void say_why(void) {
    char why[256] = {0};
    picture_box_camera_why((uint8_t *)why, sizeof why - 1);
    printf("%s\n", *why ? why : "No reason given.");
}

int main(int argc, char **argv) {
    if (argc != 2 || strcmp(argv[1], "--open-my-camera")) {
        fprintf(stderr, "Say --open-my-camera if you want that.\n");
        return 2;
    }
    static uint8_t bytes[ROOM];
    PictureBoxEncoded about;
    PictureBoxSize size = {0};
    int n = 0;
    size_t all = 0;
    if (!picture_box_can() || !picture_box_camera_here()) {
        printf("There is no camera, or this computer cannot make video.\n");
        return 1;
    }
    double clicked = seconds(), first = 0;
    picture_box_camera_open(0);
    while (!first || seconds() < first + 5) {
        int32_t any = picture_box_camera_next(&about, 0);
        if (any < 0) {
            say_why();
            return 1;
        }
        if (any && picture_box_camera_take(bytes, sizeof bytes)) {
            if (!first) first = seconds();
            n++, all += about.len;
        }
        picture_box_camera_mirror(&size);
        printf("\r%4d pictures", n);
        fflush(stdout);
        usleep(4000);
    }
    memset(bytes, 0, sizeof bytes);
    printf("\n%u x %u, %.1f a second, %zu kbit/s. The first came after %.1f s, with the time that macOS asked you.\n", size.w, size.h, n / 5.0, all * 8 / 5000,
           first - clicked);
    printf("Now nobody asks for pictures any more. The green light has to go out within about 3 seconds:\n");
    sleep(4);
    say_why();
    printf("Now it opens again. Lock the screen, or let the computer sleep, within 20 seconds. Then unlock it and read on.\n");
    picture_box_camera_open(0);
    double from = seconds();
    while (picture_box_camera_next(&about, 0) >= 0 && seconds() < from + 20) {
        picture_box_camera_take(bytes, sizeof bytes);
        usleep(4000);
    }
    say_why();
    picture_box_camera_close();
    printf("It is closed, and the light has to be out.\n");
    return 0;
}
