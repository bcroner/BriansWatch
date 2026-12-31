/* SPDX-License-Identifier: AGPL-3.0-or-later
 *
 * Made-up sensors with a known true heart rate and step rate, for tests and for
 * running the watch in an emulator. Never link this into a watch that is worn.
 */
#include "brianswatch.h"

/* One pulse: fast rise, slower fall, and the small second bump of a real one. */
static const int16_t pulse[32] = {
       0,  180,  520,  830, 1000,  980,  870,  720,  570,  440,  350,  320,  340,  370,  370,  330,
     270,  200,  130,   70,   10,  -40,  -80, -110, -130, -140, -140, -130, -110,  -90,  -60,  -30};
static const int16_t sine[33] = {
       0,  195,  383,  556,  707,  831,  924,  981, 1000,  981,  924,  831,  707,  556,  383,  195,
       0, -195, -383, -556, -707, -831, -924, -981,-1000, -981, -924, -831, -707, -556, -383, -195, 0};

static int32_t wave(const int16_t *t, uint32_t phase) {
    uint32_t i = phase >> 27, f = (phase >> 19) & 255;
    return t[i] + ((t[(i + 1) & 31] - t[i]) * (int32_t)f) / 256;
}

static int32_t rnd(bw_synth_t *s, int32_t amp) {
    s->rng ^= s->rng << 13; s->rng ^= s->rng >> 17; s->rng ^= s->rng << 5;
    return amp ? (int32_t)(s->rng % (uint32_t)(2 * amp + 1)) - amp : 0;
}

void bw_synth_init(bw_synth_t *s, uint32_t seed) {
    *s = (bw_synth_t){0};
    s->rng = seed ? seed : 1;
    s->bpm = 70;
    s->noise = 150;
    s->worn = 1;
}

void bw_synth_next(bw_synth_t *s) {
    s->beat_q32   += (uint32_t)(((uint64_t)s->bpm << 32) / (60 * BW_HZ));
    s->step_q32   += (uint32_t)(((uint64_t)s->cadence << 32) / (60 * BW_HZ));
    s->breath_q32 += (uint32_t)(((uint64_t)15 << 32) / (60 * BW_HZ));

    /* The arm's motion has overtones, and reaches the optical sensor late and with a
     * different mix of them, so that it can't be cancelled by simple scaling. */
    int32_t swing = 0, leak = 0;
    if (s->cadence) {
        swing = wave(sine, s->step_q32) + wave(sine, s->step_q32 * 2 + (1u << 30)) * 4 / 10;
        leak  = wave(sine, s->step_q32 - (1u << 29)) + wave(sine, s->step_q32 * 2) * 6 / 10;
    }
    s->ax = rnd(s, 8);
    s->ay = 200 + rnd(s, 8);
    s->az = 980 + swing * 220 / 1000 + rnd(s, 8);
    if (!s->worn) { s->ppg = 900 + rnd(s, 60); return; }
    s->ppg = 120000 + wave(pulse, s->beat_q32) + wave(sine, s->breath_q32) * 2
             + leak * s->motion_leak / 1000 + rnd(s, s->noise);
}
