/* SPDX-License-Identifier: AGPL-3.0-or-later
 *
 * Step counter. Each step is a push above gravity followed by a dip. Steps count
 * only after eight regular ones in a row, so that a wave or a bump doesn't.
 */
#include "brianswatch.h"

#define THRESHOLD_MG  45
#define MIN_GAP       (BW_HZ * 24 / 100)    /* 0.24 s, 250 steps a minute */
#define MAX_GAP       (BW_HZ * 3 / 2)       /* 1.5 s */
#define RUN_NEEDED    8

uint32_t bw_isqrt(uint32_t v) {
    uint32_t r = 0, bit = 1u << 30;
    while (bit > v) bit >>= 2;
    while (bit) {
        if (v >= r + bit) { v -= r + bit; r = (r >> 1) + bit; }
        else r >>= 1;
        bit >>= 2;
    }
    return r;
}

static int32_t clamp(int32_t v) { return v > 16000 ? 16000 : v < -16000 ? -16000 : v; }

int bw_steps_sample(bw_steps_t *s, int32_t ax, int32_t ay, int32_t az) {
    ax = clamp(ax); ay = clamp(ay); az = clamp(az);
    int32_t mag = (int32_t)bw_isqrt((uint32_t)(ax * ax + ay * ay + az * az));
    if (!s->primed) { s->mean_q8 = mag * 256; s->primed = 1; }
    s->mean_q8 += (mag * 256 - s->mean_q8) / 64;
    s->dynamic_mg = mag - s->mean_q8 / 256;
    s->smooth_q8 += (s->dynamic_mg * 256 - s->smooth_q8) / 3;
    int32_t v = s->smooth_q8 / 256;

    if (s->since_step < 100000) s->since_step++;
    if (s->since_step > MAX_GAP) { s->run = 0; s->cadence_period_q4 = 0; }
    if (v < -THRESHOLD_MG / 2) s->armed = 1;
    if (!s->armed || v < THRESHOLD_MG || s->since_step < MIN_GAP) return 0;

    uint32_t gap = s->since_step;
    s->armed = 0;
    s->since_step = 0;
    if (s->run == 0) { s->run = 1; return 0; }
    if (s->cadence_period_q4 == 0) {
        s->cadence_period_q4 = gap * 16;
    } else {
        uint32_t p = s->cadence_period_q4 / 16;
        uint32_t diff = gap > p ? gap - p : p - gap;
        if (s->run < RUN_NEEDED && diff * 3 > p) {   /* irregular: not walking */
            s->run = 1;
            s->cadence_period_q4 = 0;
            return 0;
        }
        s->cadence_period_q4 = (s->cadence_period_q4 * 7 + gap * 16) / 8;
    }
    if (s->run < RUN_NEEDED) {
        if (++s->run < RUN_NEEDED) return 0;
        s->steps += RUN_NEEDED;                      /* credit the ones held back */
        return RUN_NEEDED;
    }
    s->steps++;
    return 1;
}

uint16_t bw_steps_cadence(const bw_steps_t *s) {
    if (s->run < RUN_NEEDED || !s->cadence_period_q4) return 0;
    return (uint16_t)((60u * BW_HZ * 16 + s->cadence_period_q4 / 2) / s->cadence_period_q4);
}
