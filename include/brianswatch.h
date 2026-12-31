/* SPDX-License-Identifier: AGPL-3.0-or-later
 *
 * BriansWatch device layer: turns raw sensor samples into what the watch shows.
 *
 * Integer-only C with no library calls, because BriansSoftwareWatchOS runs it on
 * bare metal. All state is in bw_device_t; nothing is allocated.
 *
 * Not a medical device. The heart rate comes from an optical pulse sensor, which
 * can count beats but cannot judge heart rhythm.
 */
#ifndef BRIANSWATCH_H
#define BRIANSWATCH_H

#include <stdint.h>
#include "bw_board.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BW_HZ          50   /* accelerometer and optical sample rate */
#define BW_HR_WINDOW   400  /* 8 s of samples */
#define BW_HR_TAPS     6    /* delayed copies of the arm motion to subtract */
#define BW_HR_MIN_BPM  38
#define BW_HR_MAX_BPM  205

/* ---- Clock ---------------------------------------------------------------- */
typedef struct {
    int32_t year;
    uint8_t month, day;          /* 1..12, 1..31 */
    uint8_t weekday;             /* 0 = Sunday */
    uint8_t hour, minute, second;
} bw_datetime_t;

void bw_datetime(uint32_t unix_s, int32_t tz_minutes, bw_datetime_t *out);
void bw_format_time(const bw_datetime_t *t, char out[6]);   /* "03:32" */
void bw_format_date(const bw_datetime_t *t, char out[11]);  /* "THU DEC 31" */

/* ---- Heart rate ------------------------------------------------------------ */
typedef enum {
    BW_HR_WARMING_UP = 0,   /* window not full yet */
    BW_HR_OK,
    BW_HR_OFF_WRIST,
    BW_HR_WEAK,             /* no clear beat */
    BW_HR_MOTION            /* the rhythm found matches the arm swing */
} bw_hr_status_t;

typedef struct {                                     /* removes slow drift */
    int32_t  v[BW_HZ];                               /* the last second */
    int64_t  sum;
    uint32_t head, filled;
} bw_baseline_t;

typedef struct {
    int32_t  ppg[BW_HR_WINDOW], acc[BW_HR_WINDOW];   /* filtered */
    int32_t  clean[BW_HR_WINDOW], tap[BW_HR_TAPS][BW_HR_WINDOW];   /* working space */
    bw_baseline_t base[2];
    int32_t  sm[4];                                  /* smoothing taps */
    uint32_t head, filled;
    uint16_t hist[3];
    uint8_t  nhist, age_s, on_wrist;
    uint8_t  status;
    uint16_t bpm;                                    /* 0 = nothing to show */
} bw_hr_t;

/* ---- Steps ----------------------------------------------------------------- */
typedef struct {
    int32_t  mean_q8, smooth_q8;
    uint32_t since_step, cadence_period_q4;
    uint8_t  armed, run, primed;
    uint32_t steps;          /* since local midnight */
    int32_t  dynamic_mg;     /* last sample, gravity removed */
} bw_steps_t;

/* ---- Activity rings --------------------------------------------------------- */
typedef struct {
    uint16_t weight_kg, height_cm;
    uint16_t goal_kcal, goal_exercise_min, goal_stand_hours;
} bw_profile_t;

typedef struct {
    uint32_t move_cal;       /* calories; 1000 = 1 kcal */
    uint32_t minute_start_steps;
    uint16_t exercise_min;
    uint32_t stand_mask;     /* bit h set: moved during local hour h */
} bw_rings_t;

/* ---- Power ------------------------------------------------------------------ */
typedef enum { BW_PM_ACTIVE = 0, BW_PM_AMBIENT, BW_PM_SLEEP, BW_PM_OFF_WRIST, BW_PM_SHUTDOWN } bw_pmode_t;

typedef struct {
    int64_t  charge_uas;     /* microamp-seconds left */
    uint16_t awake_s;        /* seconds until the screen dims */
    int16_t  case_decic;     /* case temperature, 0.1 C */
    uint8_t  mode, percent, charging, charge_allowed, saver, too_hot, asleep;
} bw_power_t;

/* ---- Crown and buttons -------------------------------------------------------- */
typedef struct {
    uint8_t  ab, primed;
    int8_t   quarter;
    struct { uint8_t raw, stable, fired; uint16_t ms_same, ms_held; } btn[2];
} bw_input_t;

enum { BW_BTN_CROWN = 1, BW_BTN_SIDE = 2 };
#define BW_KEY_NONE   0
#define BW_KEY_POWER  'P'    /* side button held 3 s; not a WatchOS key */

/* Call every millisecond or slower. ab = the two crown contacts (bits 0 and 1).
 * Returns a BriansSoftwareWatchOS key: 'w' crown up, 's' crown down,
 * '\r' crown press, ' ' side button; or BW_KEY_POWER or BW_KEY_NONE. */
char bw_input_poll(bw_input_t *in, uint8_t ab, uint8_t buttons, uint16_t elapsed_ms);

/* ---- The whole watch ------------------------------------------------------------ */
typedef struct {
    bw_profile_t profile;
    bw_hr_t      hr;
    bw_steps_t   steps;
    bw_rings_t   rings;
    bw_power_t   power;
    uint32_t     unix_s;
    int32_t      tz_minutes;
    int32_t      local_day;
} bw_device_t;

typedef struct {
    bw_datetime_t now;
    uint16_t bpm;                 /* 0 = show dashes */
    uint8_t  hr_status;
    uint32_t steps;
    uint16_t cadence;             /* steps per minute, 0 when still */
    uint16_t move_kcal, goal_kcal;
    uint16_t exercise_min, goal_exercise_min;
    uint16_t stand_hours, goal_stand_hours;
    uint8_t  battery, power_mode, saver, charging, too_hot;
} bw_snapshot_t;

/* The profile has no safe default: weight and height change the calorie figure. */
void bw_init(bw_device_t *d, const bw_profile_t *p, uint32_t unix_s, int32_t tz_minutes,
             uint8_t battery_percent);
/* One 50 Hz sample: accelerometer in milli-g, optical sensor in raw counts. */
void bw_sample(bw_device_t *d, int32_t ax_mg, int32_t ay_mg, int32_t az_mg, int32_t ppg);
/* Once per second, with the time from the real-time clock. */
void bw_second(bw_device_t *d, uint32_t unix_s);
/* The person touched the screen, crown or button, or raised their wrist. */
void bw_wake(bw_device_t *d);
void bw_set_asleep(bw_device_t *d, int asleep);
void bw_set_charger(bw_device_t *d, int plugged, int16_t case_decic);
void bw_snapshot(const bw_device_t *d, bw_snapshot_t *out);

/* ---- Parts, exposed for testing ---- */
void bw_hr_sample(bw_hr_t *h, int32_t ppg, int32_t acc_dynamic_mg);
void bw_hr_second(bw_hr_t *h);
int  bw_steps_sample(bw_steps_t *s, int32_t ax, int32_t ay, int32_t az); /* steps added */
uint16_t bw_steps_cadence(const bw_steps_t *s);
uint32_t bw_isqrt(uint32_t v);

/* ---- Synthetic sensors, for tests and for the emulator ---- */
typedef struct {
    uint32_t beat_q32, step_q32, breath_q32, rng;
    uint16_t bpm, cadence;        /* the true values */
    uint16_t noise;               /* optical noise, counts */
    uint16_t motion_leak;         /* optical counts caused by arm swing */
    uint8_t  worn;
    int32_t  ax, ay, az, ppg;     /* latest sample */
} bw_synth_t;

void bw_synth_init(bw_synth_t *s, uint32_t seed);
void bw_synth_next(bw_synth_t *s);

#ifdef __cplusplus
}
#endif
#endif
