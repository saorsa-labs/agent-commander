#include "mix.h"
#include <math.h>
#include <string.h>

static uint32_t slower(const Mix *mix) { return mix->rate < RATE ? mix->rate : RATE; }

bool talk_key_mix_begin(Mix *mix, uint32_t rate, uint32_t channels) {
    if (rate < MIX_RATE_LEAST || rate > MIX_RATE_MOST || !channels || channels > MIX_CHANNELS_MOST) return false;
    memset(mix, 0, sizeof *mix);
    mix->rate = rate, mix->channels = channels;
    // A sinc under a Hann window. It lets through what is below half of the slower rate, so that nothing higher folds down
    // into the voice.
    const double pi = 3.14159265358979323846;
    mix->filter[0] = 1;
    for (int i = 1; i < MIX_CROSSINGS * MIX_FINENESS; i++) {
        double x = pi * i / MIX_FINENESS;
        mix->filter[i] = (float)(sin(x) / x * (0.5 + 0.5 * cos(x / MIX_CROSSINGS)));
    }
    return true;
}

// The sample at the moment that lies `whole + part / RATE` samples of the microphone after its first.
static float at(const Mix *mix, uint64_t whole, uint32_t part, uint32_t reach) {
    // How far one sample of the microphone goes in the filter.
    float step = (float)slower(mix) / (float)mix->rate, sum = 0;
    for (uint64_t i = whole > reach ? whole - reach : 0; i <= whole + reach; i++) {
        float away = ((float)((int64_t)(i - whole)) - (float)part / RATE) * step * MIX_FINENESS;
        if (away < 0) away = -away;
        if (away >= MIX_CROSSINGS * MIX_FINENESS) continue;
        size_t k = (size_t)away;
        float between = away - (float)k;
        sum += mix->past[i % MIX_PAST] * (mix->filter[k] * (1 - between) + mix->filter[k + 1] * between);
    }
    return sum * step;
}

size_t talk_key_mix_turn(Mix *mix, const float *in, size_t frames, float *out) {
    uint32_t reach = MIX_CROSSINGS * mix->rate / slower(mix) + 1;
    size_t n = 0;
    for (size_t f = 0; f < frames; f++, in += mix->channels) {
        float sum = 0;
        for (uint32_t c = 0; c < mix->channels; c++) sum += in[c];
        mix->past[mix->heard++ % MIX_PAST] = sum / (float)mix->channels;
        // Counted in whole numbers, so that it never drifts.
        for (;;) {
            uint64_t due = mix->made * mix->rate;
            if (due / RATE + reach >= mix->heard) break;
            out[n++] = at(mix, due / RATE, (uint32_t)(due % RATE), reach);
            mix->made++;
        }
    }
    return n;
}
