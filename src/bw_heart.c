/* SPDX-License-Identifier: AGPL-3.0-or-later
 *
 * Heart rate from the optical sensor. Once a second, the last 8 s are compared
 * with a delayed copy of themselves; the delay that matches best is one beat.
 * First, whatever in the optical signal follows the accelerometer is subtracted.
 * A reading is shown only when the match is strong, isn't the arm swinging, and
 * three in a row agree.
 */
#include "brianswatch.h"

#define LAG_MIN (60 * BW_HZ / BW_HR_MAX_BPM)            /* 14 samples */
#define LAG_MAX (60 * BW_HZ / BW_HR_MIN_BPM)            /* 78 samples */

#define WORN_MIN_COUNTS   20000   /* light reflected back by skin; tune on hardware */
#define PULSE_MIN_COUNTS  40      /* smallest average pulse swing worth analysing */
#define MATCH_MIN_Q10     620     /* 0.6 */
#define AGREE_BPM         8
#define SHORTEST_PERCENT  65      /* lower risks doubling a slow pulse, higher risks halving a fast one */
#define TAP_SPACING       4       /* samples; six taps cover 0.4 s */
#define USED              (BW_HR_WINDOW - (BW_HR_TAPS - 1) * TAP_SPACING)
#define MOTION_MATCH_Q10  560
#define MOTION_EXACT_Q10  900
#define MOTION_MIN_MG     40
#define HOLD_SECONDS      15      /* how long the last good reading stays up */

/* Returns the sample from half a second ago minus the average of the second around it.
 * Centring matters: against the second before it, breathing would come through stronger
 * than the pulse. */
static int32_t remove_drift(bw_baseline_t *b, int32_t x, int32_t *average) {
    if (b->filled == BW_HZ) b->sum -= b->v[b->head];
    else b->filled++;
    b->v[b->head] = x;
    b->sum += x;
    b->head = (b->head + 1) % BW_HZ;
    int32_t avg = (int32_t)(b->sum / (int64_t)b->filled);
    if (average) *average = avg;
    return b->filled < BW_HZ ? 0 : b->v[(b->head + BW_HZ / 2) % BW_HZ] - avg;
}

void bw_hr_sample(bw_hr_t *h, int32_t ppg, int32_t acc) {
    int32_t base;
    int32_t x = remove_drift(&h->base[1], remove_drift(&h->base[0], ppg, &base), 0);

    int worn = base >= WORN_MIN_COUNTS;
    if (worn != h->on_wrist) {      /* put on or taken off: start clean */
        h->on_wrist = (uint8_t)worn;
        h->filled = 0;
        h->nhist = 0;
        h->bpm = 0;
    }

    h->sm[0] = h->sm[1]; h->sm[1] = h->sm[2]; h->sm[2] = h->sm[3];
    h->sm[3] = x;   /* average of four, to quiet the noise */
    h->ppg[h->head] = (h->sm[0] + h->sm[1] + h->sm[2] + h->sm[3]) / 4;
    h->acc[h->head] = acc;
    h->head = (h->head + 1) % BW_HR_WINDOW;
    if (h->filled < BW_HR_WINDOW) h->filled++;
}

static int32_t mean_abs(const int32_t *v) {
    int64_t s = 0;
    for (int i = 0; i < USED; i++) s += v[i] < 0 ? -v[i] : v[i];
    return (int32_t)(s / USED);
}

/* Similarity of the signal with itself, delayed by lag: 1024 = identical. */
static int32_t match(const int32_t *v, uint32_t lag) {
    int64_t xy = 0, e = 0;
    for (uint32_t i = 0; i + lag < USED; i++) {
        int64_t a = v[i], b = v[i + lag];
        xy += a * b;
        e  += a * a + b * b;
    }
    return e ? (int32_t)(2048 * xy / e) : 0;
}

/* Remove from v the part that is proportional to u. */
static void subtract_part(int32_t *v, const int32_t *u) {
    int64_t uv = 0, uu = 0;
    for (int i = 0; i < USED; i++) { uv += (int64_t)u[i] * v[i]; uu += (int64_t)u[i] * u[i]; }
    if (uu < USED) return;                       /* nothing left in u */
    int64_t k_q12 = uv * 4096 / uu;
    for (int i = 0; i < USED; i++) v[i] -= (int32_t)(k_q12 * u[i] / 4096);
}

/* Fills clean[] with the optical signal and tap[0..] with the motion, oldest first,
 * then takes the motion out: least squares, by making the taps independent in turn.
 * tap[0] is left as it was. Returns 1 if the arm is moving. */
static int remove_motion(bw_hr_t *h) {
    const uint32_t first = BW_HR_WINDOW - USED;
    for (uint32_t i = 0; i < USED; i++) {
        h->clean[i] = h->ppg[(h->head + first + i) % BW_HR_WINDOW];
        for (uint32_t k = 0; k < BW_HR_TAPS; k++)
            h->tap[k][i] = h->acc[(h->head + first + i - k * TAP_SPACING) % BW_HR_WINDOW] * 16;
    }
    if (mean_abs(h->tap[0]) < MOTION_MIN_MG * 16) return 0;
    for (int k = 0; k < BW_HR_TAPS; k++) {
        for (int j = 0; j < k; j++) subtract_part(h->tap[k], h->tap[j]);
        subtract_part(h->clean, h->tap[k]);
    }
    return 1;
}

static uint16_t median3(const uint16_t v[3]) {
    uint16_t lo = v[0] < v[1] ? v[0] : v[1], hi = v[0] < v[1] ? v[1] : v[0];
    return v[2] < lo ? lo : v[2] > hi ? hi : v[2];
}

static bw_hr_status_t analyse(bw_hr_t *h, uint16_t *bpm) {
    if (!h->on_wrist) return BW_HR_OFF_WRIST;
    if (h->filled < BW_HR_WINDOW) return BW_HR_WARMING_UP;
    int moving = remove_motion(h);
    if (mean_abs(h->clean) < PULSE_MIN_COUNTS) return BW_HR_WEAK;

    int32_t r[LAG_MAX + 2];
    int32_t best = 0;
    for (uint32_t l = LAG_MIN - 1; l <= LAG_MAX + 1; l++) r[l] = match(h->clean, l);
    for (uint32_t l = LAG_MIN; l <= LAG_MAX; l++)
        if (r[l] >= r[l - 1] && r[l] >= r[l + 1] && r[l] > best) best = r[l];
    if (best < MATCH_MIN_Q10) return BW_HR_WEAK;

    /* Two beats match as well as one, so take the shortest delay that is nearly as good. */
    uint32_t lag = LAG_MIN;
    while (!(r[lag] >= r[lag - 1] && r[lag] >= r[lag + 1] && r[lag] * 100 >= best * SHORTEST_PERCENT)) lag++;

    /* When heart and arm run at the same rate, subtracting one takes most of the other,
     * and what is left can look like a beat at the same rate or half as fast again. */
    if (moving && (match(h->tap[0], lag) >= MOTION_MATCH_Q10
                   || match(h->tap[0], lag * 3 / 2) >= MOTION_EXACT_Q10))
        return BW_HR_MOTION;

    /* Fit a parabola through the peak to get between samples. */
    int32_t den = r[lag - 1] - 2 * r[lag] + r[lag + 1];
    int32_t off_q8 = den ? 128 * (r[lag - 1] - r[lag + 1]) / den : 0;
    int32_t lag_q8 = (int32_t)lag * 256 + off_q8;
    *bpm = (uint16_t)((60 * BW_HZ * 256 + lag_q8 / 2) / lag_q8);
    return BW_HR_OK;
}

void bw_hr_second(bw_hr_t *h) {
    uint16_t bpm = 0;
    h->status = (uint8_t)analyse(h, &bpm);
    if (h->status == BW_HR_OK) {
        h->hist[0] = h->hist[1];
        h->hist[1] = h->hist[2];
        h->hist[2] = bpm;
        if (h->nhist < 3) h->nhist++;
    } else {
        h->nhist = 0;
    }

    uint16_t mid = median3(h->hist);
    int agree = h->nhist == 3;
    for (int i = 0; i < 3; i++)
        if (h->hist[i] > mid + AGREE_BPM || h->hist[i] + AGREE_BPM < mid) agree = 0;

    if (agree) {
        h->bpm = mid;
        h->age_s = 0;
    } else if (!h->on_wrist || ++h->age_s > HOLD_SECONDS) {
        h->bpm = 0;
        h->age_s = 0;
    }
}
