// Tests of the converter with made-up tones. It knows nothing of microphones.
#include "../mix.c"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(yes) ((yes) ? (void)0 : (fprintf(stderr, "line %d: %s\n", __LINE__, #yes), exit(1)))

enum { MOST_CHANNELS = 4, SECONDS = 1 };

static float in[MIX_RATE_MOST * SECONDS * MOST_CHANNELS], out[RATE * SECONDS + 64], again[RATE * SECONDS + 64];
static Mix mix;

static void tone(uint32_t rate, uint32_t channels, double hertz) {
    for (size_t i = 0; i < (size_t)rate * SECONDS; i++)
        for (uint32_t c = 0; c < channels; c++) in[i * channels + c] = (float)(0.5 * sin(6.283185307179586 * hertz * (double)i / rate));
}

static size_t turns(uint32_t rate, uint32_t channels, size_t slice, float *to) {
    size_t n = 0;
    CHECK(talk_key_mix_begin(&mix, rate, channels));
    for (size_t i = 0; i < rate * SECONDS; i += slice) {
        size_t frames = rate * SECONDS - i < slice ? rate * SECONDS - i : slice;
        size_t got = talk_key_mix_turn(&mix, in + i * channels, frames, to + n);
        CHECK(got <= MIX_MOST(frames));
        n += got;
    }
    return n;
}

// How far it is from the same tone made at our rate, at worst, away from the ends.
static double off(size_t n, double hertz) {
    double worst = 0;
    for (size_t i = 100; i + 100 < n; i++) worst = fmax(worst, fabs(out[i] - 0.5 * sin(6.283185307179586 * hertz * (double)i / RATE)));
    return worst;
}

static double loudest(size_t n) {
    double most = 0;
    for (size_t i = 100; i + 100 < n; i++) most = fmax(most, fabs(out[i]));
    return most;
}

int main(void) {
    static const uint32_t rates[] = {8000, 11025, 16000, 22050, 32000, 44100, 48000, 96000, 192000, 384000};
    for (size_t r = 0; r < sizeof rates / sizeof *rates; r++) {
        uint32_t rate = rates[r], channels = 1 + (uint32_t)r % MOST_CHANNELS;
        // The voice comes through, at the right time and as loud as it was.
        double voices[] = {100, 440, 1000, 3000};
        for (size_t v = 0; v < 4; v++) {
            tone(rate, channels, voices[v]);
            size_t n = turns(rate, channels, 256 / channels, out);
            CHECK(n <= RATE * SECONDS && n + 20 > RATE * SECONDS);
            if (off(n, voices[v]) > 0.01) fprintf(stderr, "%u to 16000, %g Hz: off by %g\n", rate, voices[v], off(n, voices[v]));
            CHECK(off(n, voices[v]) <= 0.01);
            // It does not matter how it is cut up.
            CHECK(turns(rate, channels, 77, again) == n && !memcmp(out, again, n * sizeof(float)));
        }
        // What is too high for our rate does not come back as something low.
        if (rate < 32000) continue;
        tone(rate, channels, 10500);
        size_t n = turns(rate, channels, 256, out);
        if (loudest(n) > 0.01) fprintf(stderr, "%u to 16000: too high a tone is left at %g\n", rate, loudest(n));
        CHECK(loudest(n) <= 0.01);
    }
    // One channel that is silent halves it.
    tone(48000, 2, 440);
    for (size_t i = 0; i < 48000; i++) in[i * 2 + 1] = 0;
    CHECK(fabs(loudest(turns(48000, 2, 256, out)) - 0.25) < 0.01);
    CHECK(!talk_key_mix_begin(&mix, 7999, 1) && !talk_key_mix_begin(&mix, 384001, 1));
    CHECK(!talk_key_mix_begin(&mix, 48000, 0) && !talk_key_mix_begin(&mix, 48000, MIX_CHANNELS_MOST + 1));
    puts("mix: well");
    return 0;
}
