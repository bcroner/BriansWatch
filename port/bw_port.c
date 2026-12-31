/* SPDX-License-Identifier: AGPL-3.0-or-later
 *
 * Runs the device layer inside BriansSoftwareWatchOS. The emulator has no sensors, so
 * they are made up here. For the real board, replace the bw_synth_* calls with drivers
 * that empty the sensors' own sample buffers, and BATTERY_PERCENT with the fuel gauge.
 */
#include "bw_port.h"
#include "uart.h"

#define SAMPLE_MS        (1000 / BW_HZ)
#define BATTERY_PERCENT  91

static bw_device_t   dev;
static bw_snapshot_t snap;
static bw_synth_t    synth;
static uint64_t      next_ms;
static uint32_t      samples;
static int           in_workout, walked_before, workout_extra;

/* A short day that repeats: 40 seconds sitting, then five minutes walking. */
static void script(uint32_t second) {
    uint32_t t = second % 340;
    synth.cadence = t < 40 ? 0 : 112;
    synth.motion_leak = 400;
    synth.bpm = (uint16_t)(t < 40 ? 68 : t < 103 ? 68 + (t - 40) : 131);
}

static void print(const char *name, uint32_t v) {
    char d[11];
    int n = 10;
    d[10] = '\0';
    do { d[--n] = (char)('0' + v % 10); v /= 10; } while (v);
    uart_puts(name);
    uart_puts(d + n);
}

/* Every ten seconds, to the terminal that started the emulator. Only for made-up
 * readings: a real wearer's health data must not be printed. */
static void report(void) {
    print("[Simulated] hr=", snap.bpm);
    print(" true=", synth.bpm);
    print(" steps=", snap.steps);
    print(" kcal=", snap.move_kcal);
    print(" exercise=", (uint32_t)bw_port_exercise_min());
    print(" battery=", snap.battery);
    print(" mode=", snap.power_mode);
    uart_puts("\n");
}

void bw_port_init(uint64_t ms, uint32_t utc, int tz_minutes) {
    static const bw_profile_t person = {70, 175, 600, 30, 12};   /* example wearer */
    bw_init(&dev, &person, utc, tz_minutes, BATTERY_PERCENT);
    bw_synth_init(&synth, 1);
    script(0);
    next_ms = ms;
    bw_snapshot(&dev, &snap);
}

int bw_port_poll(uint64_t ms, uint32_t utc, int tz_minutes) {
    int second = 0;
    if (ms > next_ms + 2000) next_ms = ms;      /* the watch was busy: skip what was missed */
    while (ms >= next_ms) {
        next_ms += SAMPLE_MS;
        bw_synth_next(&synth);
        bw_sample(&dev, synth.ax, synth.ay, synth.az, synth.ppg);
        if (++samples % BW_HZ) continue;
        script(samples / BW_HZ);
        int32_t day = dev.local_day;
        dev.tz_minutes = tz_minutes;
        bw_second(&dev, utc);
        if (dev.local_day != day) workout_extra = walked_before = 0;
        second = 1;
    }
    if (second) {
        bw_snapshot(&dev, &snap);
        if (bw_port_simulated() && samples / BW_HZ % 10 == 0) report();
    }
    return second;
}

void bw_port_touched(void) { bw_wake(&dev); bw_snapshot(&dev, &snap); }
const bw_snapshot_t *bw_port_snapshot(void) { return &snap; }
int bw_port_simulated(void) { return 1; }

int32_t bw_port_pulse(int ago) {
    return dev.hr.ppg[(dev.hr.head + 2 * BW_HR_WINDOW - 1 - (uint32_t)ago % BW_HR_WINDOW) % BW_HR_WINDOW];
}

void bw_port_workout(int in_progress) {
    if (in_progress && !in_workout) walked_before = snap.exercise_min;
    in_workout = in_progress;
}

void bw_port_finish_workout(int minutes) {
    int walked = snap.exercise_min - walked_before;
    if (minutes > walked) workout_extra += minutes - walked;
}

int bw_port_exercise_min(void) { return snap.exercise_min + workout_extra; }
