// Makes what a microphone gives by itself, any number of channels at any rate, into what the ear wants: one channel at RATE.
#pragma once
#include "engine.h"

enum {
    MIX_RATE_LEAST = 8000,
    MIX_RATE_MOST = 384000,
    MIX_CHANNELS_MOST = 64,
    MIX_CROSSINGS = 8,  // how far the filter reaches to each side, in samples of the slower rate
    MIX_FINENESS = 256, // steps of the filter between two of them
    MIX_PAST = 512,     // a power of two, and more than the filter reaches at the highest rate
};

typedef struct {
    uint32_t rate, channels;
    uint64_t heard, made;
    float past[MIX_PAST];
    float filter[MIX_CROSSINGS * MIX_FINENESS + 2];
} Mix;

// False for a format that it cannot take.
bool talk_key_mix_begin(Mix *mix, uint32_t rate, uint32_t channels);
// Takes `frames` of `channels` numbers each, and says how many samples it wrote. Never more than MIX_MOST(frames).
size_t talk_key_mix_turn(Mix *mix, const float *in, size_t frames, float *out);
#define MIX_MOST(frames) ((frames) * RATE / MIX_RATE_LEAST + 1)
