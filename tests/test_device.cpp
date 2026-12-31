// SPDX-License-Identifier: AGPL-3.0-or-later
// Uses its own CHECK because assert() is compiled out of Release builds.
#include "brianswatch.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <initializer_list>

static int checks = 0, failures = 0;
#define CHECK(c) do { checks++; if (!(c)) { failures++; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static const bw_profile_t kPerson = {70, 175, 600, 30, 12};
static const uint32_t kT0 = 1798704000;  // Thu 2026-12-31 08:00 UTC

struct Rig {
    bw_device_t d{};
    bw_synth_t s{};
    uint32_t t = kT0;
    explicit Rig(uint32_t seed = 1, uint8_t battery = 100, int tz = 0) {
        bw_init(&d, &kPerson, t, tz, battery);
        bw_synth_init(&s, seed);
    }
    void run(int seconds) {
        for (int i = 0; i < seconds; i++) {
            for (int k = 0; k < BW_HZ; k++) { bw_synth_next(&s); bw_sample(&d, s.ax, s.ay, s.az, s.ppg); }
            bw_second(&d, ++t);
        }
    }
    bw_snapshot_t snap() const { bw_snapshot_t o; bw_snapshot(&d, &o); return o; }
};

static void clock_matches_libc() {
    for (int64_t t = 0; t < 4294967295LL; t += 86400LL * 9 + 12345) {
        time_t tt = (time_t)t; struct tm g; gmtime_r(&tt, &g);
        bw_datetime_t b; bw_datetime((uint32_t)t, 0, &b);
        if (b.year != g.tm_year + 1900 || b.month != g.tm_mon + 1 || b.day != g.tm_mday ||
            b.weekday != g.tm_wday || b.hour != g.tm_hour || b.minute != g.tm_min || b.second != g.tm_sec) {
            CHECK(!"clock differs from libc"); return;
        }
    }
    bw_datetime_t b; char tm[6], dt[11];
    bw_datetime(1798716720, -480, &b);           // 2026-12-31 11:32 UTC, Los Angeles
    bw_format_time(&b, tm); bw_format_date(&b, dt);
    CHECK(!std::strcmp(tm, "03:32")); CHECK(!std::strcmp(dt, "THU DEC 31"));
    bw_datetime(0, -60, &b);
    CHECK(b.year == 1969 && b.month == 12 && b.day == 31 && b.hour == 23 && b.weekday == 3);
}

static void heart_rate_at_rest() {
    int worst = 0;
    for (int bpm = 40; bpm <= 200; bpm++)
        for (uint32_t seed = 1; seed <= 5; seed++) {
            Rig r(seed); r.s.bpm = (uint16_t)bpm; r.run(14);
            int err = std::abs((int)r.snap().bpm - bpm);
            if (err > worst) worst = err;
            if (err > 3 && seed == 1 && bpm % 10 == 0) std::printf("  bpm %d seed %u read %u\n", bpm, seed, r.snap().bpm);
        }
    std::printf("  resting heart rate 40-200: worst error %d bpm\n", worst);
    CHECK(worst <= 3);
}

static void heart_rate_noise_never_lies() {
    // As noise rises, the reading may vanish but must not be wrong.
    int shown = 0, wrong = 0, total = 0;
    for (int noise = 200; noise <= 3000; noise += 200)
        for (int bpm = 50; bpm <= 180; bpm += 10)
            for (uint32_t seed = 1; seed <= 3; seed++) {
                Rig r(seed); r.s.bpm = (uint16_t)bpm; r.s.noise = (uint16_t)noise; r.run(14);
                int got = r.snap().bpm; total++;
                if (got) { shown++; if (std::abs(got - bpm) > 5) { wrong++; std::printf("  noise %d bpm %d read %d\n", noise, bpm, got); } }
            }
    std::printf("  noise sweep: %d of %d shown, %d wrong by more than 5\n", shown, total, wrong);
    CHECK(wrong == 0); CHECK(shown > total / 4);
}

static void heart_rate_ignores_arm_swing() {
    int shown = 0, wrong = 0, total = 0;
    for (int cad = 90; cad <= 180; cad += 10)
        for (int bpm = 70; bpm <= 170; bpm += 7)
            for (int leak : {200, 600, 1500, 3000}) {
                Rig r(3); r.s.bpm = (uint16_t)bpm; r.s.cadence = (uint16_t)cad; r.s.motion_leak = (uint16_t)leak;
                r.run(16);
                int got = r.snap().bpm; total++;
                if (got) { shown++; if (std::abs(got - bpm) > 5) { wrong++; if (wrong < 6) std::printf("  cad %d bpm %d leak %d read %d\n", cad, bpm, leak, got); } }
            }
    std::printf("  walking sweep: %d of %d shown, %d wrong by more than 5\n", shown, total, wrong);
    CHECK(wrong == 0); CHECK(shown > total / 2);
}

static void heart_rate_off_wrist() {
    Rig r; r.run(15); CHECK(r.snap().bpm != 0);
    r.s.worn = 0; r.run(2);
    CHECK(r.snap().bpm == 0); CHECK(r.snap().hr_status == BW_HR_OFF_WRIST);
    r.s.worn = 1; r.run(3); CHECK(r.snap().bpm == 0);     // must warm up again
    r.run(12); CHECK(std::abs((int)r.snap().bpm - 70) <= 2);
    // A strong pulse that turns into noise goes blank instead of freezing.
    r.s.noise = 20000; r.run(30); CHECK(r.snap().bpm == 0);
}

static void steps_are_counted() {
    for (int cad = 60; cad <= 190; cad += 10) {
        Rig r((uint32_t)cad); r.s.cadence = (uint16_t)cad; r.run(300);
        int want = cad * 5, got = (int)r.snap().steps;
        if (std::abs(got - want) * 100 > want * 2) std::printf("  cadence %d: %d steps, want %d\n", cad, got, want);
        CHECK(std::abs(got - want) * 100 <= want * 2);
        CHECK(std::abs((int)r.snap().cadence - cad) <= 4);
    }
    Rig still; still.run(600); CHECK(still.snap().steps == 0);
    // Four waves of the arm are not a walk.
    Rig w; w.run(5); w.s.cadence = 90; w.run(3); w.s.cadence = 0; w.run(5); CHECK(w.snap().steps == 0);
    // Random jolts are not a walk.
    bw_steps_t s{}; uint32_t x = 7;
    for (int i = 0; i < 50 * 600; i++) { x = x * 1664525u + 1013904223u; bw_steps_sample(&s, 0, 0, (x >> 16) % 97 == 0 ? 2500 : 1000); }
    std::printf("  ten minutes of random jolts: %u steps\n", s.steps);
    CHECK(s.steps < 60);
    // Extreme input must not overflow.
    bw_steps_sample(&s, INT32_MAX, INT32_MIN, INT32_MAX);
    for (uint32_t v : {0u, 1u, 15u, 16u, 17u, 768000000u, 4294967295u}) {
        uint64_t q = bw_isqrt(v); CHECK(q * q <= v && (q + 1) * (q + 1) > v);
    }
}

static void rings_fill_and_reset() {
    Rig r; r.s.cadence = 110; r.run(20 * 60);
    auto a = r.snap();
    CHECK(a.exercise_min >= 19 && a.exercise_min <= 20);
    CHECK(a.stand_hours == 1);
    // 2200 steps x 0.7245 m x 70 kg x 0.5 cal = 55.8 kcal
    CHECK(a.move_kcal >= 53 && a.move_kcal <= 57);
    r.s.cadence = 50; int before = a.exercise_min; r.run(180);
    CHECK(r.snap().exercise_min <= before + 1);           // slow walking isn't exercise
    r.s.cadence = 0;
    r.t = kT0 + 86400 - 28800 - 2; r.run(1);              // 23:59:59
    CHECK(r.snap().steps > 0);
    r.run(2); auto b = r.snap();
    CHECK(b.steps == 0 && b.move_kcal == 0 && b.exercise_min == 0 && b.stand_hours == 0);
    // Local midnight, not UTC midnight.
    Rig la(1, 100, -480); la.s.cadence = 110; la.run(60); la.s.cadence = 0;
    la.t = kT0 + 86400 - 28800; la.run(2); CHECK(la.snap().steps > 0);
}

static void battery_and_modes() {
    Rig r(1, 100); r.run(1); CHECK(r.snap().power_mode == BW_PM_ACTIVE);
    r.run(20); CHECK(r.snap().power_mode == BW_PM_AMBIENT);
    bw_wake(&r.d); CHECK(r.snap().power_mode == BW_PM_ACTIVE);
    bw_set_asleep(&r.d, 1); r.run(20); CHECK(r.snap().power_mode == BW_PM_SLEEP);
    bw_set_asleep(&r.d, 0); r.s.worn = 0; r.run(3); CHECK(r.snap().power_mode == BW_PM_OFF_WRIST);

    // Drain in ambient without sensors running: compare with capacity / current.
    bw_device_t d; bw_init(&d, &kPerson, kT0, 0, 100); d.hr.on_wrist = 1; d.power.awake_s = 0;
    uint32_t t = kT0; int last = 101, saver_at = -1;
    while (d.power.mode != BW_PM_SHUTDOWN && t < kT0 + 2000000) {
        d.hr.on_wrist = 1; bw_second(&d, t += 1);
        CHECK(d.power.percent <= last); last = d.power.percent;
        if (d.power.saver && saver_at < 0) saver_at = d.power.percent;
    }
    double hours = (t - kT0) / 3600.0;
    double want = BW_BATTERY_MAH * 1000.0 * 0.85 / BW_UA_AMBIENT + BW_BATTERY_MAH * 1000.0 * 0.13 / BW_UA_SLEEP;
    std::printf("  ambient until shutdown: %.1f h (expected %.1f)\n", hours, want);
    CHECK(hours > want * 0.95 && hours < want * 1.05); CHECK(saver_at == BW_SAVER_PERCENT);
    bw_wake(&d); CHECK(d.power.mode == BW_PM_SHUTDOWN);

    bw_set_charger(&d, 1, 480); int p = d.power.percent;
    for (int i = 0; i < 600; i++) bw_second(&d, ++t);
    CHECK(!d.power.charge_allowed && d.power.percent <= p);   // too hot to charge
    bw_set_charger(&d, 1, -50); bw_second(&d, ++t); CHECK(!d.power.charge_allowed);  // too cold
    bw_set_charger(&d, 1, 300);
    for (int i = 0; i < 600; i++) bw_second(&d, ++t);
    CHECK(d.power.charge_allowed && d.power.percent > p && d.power.mode != BW_PM_SHUTDOWN);
    for (int i = 0; i < 5000; i++) bw_second(&d, ++t);
    CHECK(d.power.percent == 100);
    bw_second(&d, t - 100000); CHECK(d.power.percent == 100);  // clock set back
    bw_second(&d, t + 4000000); CHECK(d.power.percent == 100); // clock jumps forward
}

static void crown_and_buttons() {
    static const uint8_t up[4] = {1, 3, 2, 0};
    bw_input_t in{}; int w = 0, s = 0;
    bw_input_poll(&in, 0, 0, 1);
    for (int c = 0; c < 5; c++) for (int i = 0; i < 4; i++) w += bw_input_poll(&in, up[i], 0, 1) == 'w';
    CHECK(w == 5);
    for (int c = 0; c < 3; c++) for (int i = 2; i >= -1; i--) s += bw_input_poll(&in, i < 0 ? 0 : up[i], 0, 1) == 's';
    CHECK(s == 3);
    for (int i = 0; i < 1000; i++) CHECK(bw_input_poll(&in, (uint8_t)(i & 1), 0, 1) == 0);  // contact bounce

    auto press = [&](uint8_t b, int ms) {
        char got = 0; int n = 0;
        for (int i = 0; i < 10; i++) if (char k = bw_input_poll(&in, 1, i % 2 ? b : 0, 1)) { got = k; n++; }
        for (int i = 0; i < ms; i++) if (char k = bw_input_poll(&in, 1, b, 1)) { got = k; n++; }
        for (int i = 0; i < 60; i++) if (char k = bw_input_poll(&in, 1, 0, 1)) { got = k; n++; }
        return n == 1 ? got : n == 0 ? '0' : 'X';
    };
    CHECK(press(BW_BTN_CROWN, 100) == '\r'); CHECK(press(BW_BTN_SIDE, 100) == ' ');
    CHECK(press(BW_BTN_SIDE, 5) == '0'); CHECK(press(BW_BTN_SIDE, 3500) == BW_KEY_POWER);
}

int main() {
    struct { const char* name; void (*fn)(); } all[] = {
        {"clock", clock_matches_libc}, {"heart rate at rest", heart_rate_at_rest},
        {"heart rate with noise", heart_rate_noise_never_lies},
        {"heart rate while walking", heart_rate_ignores_arm_swing},
        {"heart rate off the wrist", heart_rate_off_wrist}, {"steps", steps_are_counted},
        {"rings", rings_fill_and_reset}, {"battery", battery_and_modes}, {"crown and buttons", crown_and_buttons}};
    for (auto& t : all) { int f = failures; std::printf("%s\n", t.name); t.fn(); std::printf("  %s\n", failures == f ? "ok" : "FAILED"); }
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
