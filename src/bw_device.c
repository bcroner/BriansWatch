/* SPDX-License-Identifier: AGPL-3.0-or-later */
#include "brianswatch.h"

#define FULL_UAS          ((int64_t)BW_BATTERY_MAH * 1000 * 3600)
#define SCREEN_ON_S       15
#define EXERCISE_CADENCE  100    /* steps in a minute that count as exercise */
#define RUNNING_CADENCE   140
#define STAND_STEPS       40     /* steps in a minute that count as having moved */

void bw_init(bw_device_t *d, const bw_profile_t *p, uint32_t unix_s, int32_t tz_minutes,
             uint8_t percent) {
    uint8_t *b = (uint8_t *)d;
    for (uint32_t i = 0; i < sizeof *d; i++) b[i] = 0;
    d->profile = *p;
    d->unix_s = unix_s;
    d->tz_minutes = tz_minutes;
    d->local_day = (int32_t)(((int64_t)unix_s + (int64_t)tz_minutes * 60) / 86400);
    if (percent > 100) percent = 100;
    d->power.charge_uas = FULL_UAS * percent / 100;
    d->power.percent = percent;
    d->power.case_decic = 300;
    d->power.awake_s = SCREEN_ON_S;
}

void bw_sample(bw_device_t *d, int32_t ax, int32_t ay, int32_t az, int32_t ppg) {
    int added = bw_steps_sample(&d->steps, ax, ay, az);
    if (added) {
        /* Net cost of walking: 0.5 calorie per kg per metre; running costs twice that
         * (ACSM walking and running equations). Stride is 0.414 x height. */
        uint32_t stride_mm = (uint32_t)d->profile.height_cm * 414 / 100;
        uint32_t cal = d->profile.weight_kg * stride_mm / 2000;
        if (bw_steps_cadence(&d->steps) >= RUNNING_CADENCE) cal *= 2;
        d->rings.move_cal += cal * (uint32_t)added;
    }
    bw_hr_sample(&d->hr, ppg, d->steps.dynamic_mg);
}

static void rings_minute(bw_device_t *d, uint32_t hour) {
    uint32_t n = d->steps.steps - d->rings.minute_start_steps;
    d->rings.minute_start_steps = d->steps.steps;
    if (n >= EXERCISE_CADENCE) d->rings.exercise_min++;
    if (n >= STAND_STEPS) d->rings.stand_mask |= 1u << hour;
}

static void power_second(bw_device_t *d, uint32_t seconds) {
    static const int32_t draw[] = {BW_UA_ACTIVE, BW_UA_AMBIENT, BW_UA_SLEEP, BW_UA_OFF_WRIST, 0};
    bw_power_t *p = &d->power;

    p->too_hot = p->case_decic >= BW_HOT_CASE_DECIC;
    p->charge_allowed = p->charging && !p->too_hot
                        && p->case_decic >= BW_CHARGE_MIN_DECIC && p->case_decic <= BW_CHARGE_MAX_DECIC;
    p->charge_uas -= (int64_t)draw[p->mode] * seconds;
    if (p->charge_allowed) p->charge_uas += (int64_t)BW_BATTERY_MAH * 1000 * seconds;  /* 1C */
    if (p->charge_uas < 0) p->charge_uas = 0;
    if (p->charge_uas > FULL_UAS) p->charge_uas = FULL_UAS;
    p->percent = (uint8_t)((p->charge_uas * 100 + FULL_UAS / 2) / FULL_UAS);

    /* Leave each low state a little above where it was entered, so it can't flicker. */
    if (p->percent <= BW_SAVER_PERCENT) p->saver = 1;
    else if (p->percent > BW_SAVER_PERCENT + 5) p->saver = 0;

    p->awake_s = p->awake_s > seconds ? (uint16_t)(p->awake_s - seconds) : 0;

    if (p->mode == BW_PM_SHUTDOWN && !(p->charge_allowed && p->percent > BW_SHUTDOWN_PERCENT + 1)) return;
    if (p->percent <= BW_SHUTDOWN_PERCENT && !p->charge_allowed) p->mode = BW_PM_SHUTDOWN;
    else if (p->awake_s && !p->too_hot) p->mode = BW_PM_ACTIVE;
    else if (!d->hr.on_wrist)           p->mode = BW_PM_OFF_WRIST;
    else if (p->asleep || p->saver || p->too_hot) p->mode = BW_PM_SLEEP;   /* screen off */
    else                                p->mode = BW_PM_AMBIENT;
}

void bw_second(bw_device_t *d, uint32_t unix_s) {
    /* The clock can be set back or jump. Charge it as at most a minute of battery use. */
    uint32_t dt = unix_s > d->unix_s ? unix_s - d->unix_s : 0;
    if (dt > 60) dt = 60;
    uint32_t old_minute = d->unix_s / 60;
    bw_datetime_t before;
    bw_datetime(d->unix_s, d->tz_minutes, &before);
    d->unix_s = unix_s;

    bw_hr_second(&d->hr);
    if (unix_s / 60 != old_minute) rings_minute(d, before.hour);
    int32_t day = (int32_t)(((int64_t)unix_s + (int64_t)d->tz_minutes * 60) / 86400);
    if (day != d->local_day) {
        d->local_day = day;
        d->steps.steps = 0;
        d->rings = (bw_rings_t){0, 0, 0, 0};
    }
    power_second(d, dt);
}

void bw_wake(bw_device_t *d) {
    if (d->power.mode == BW_PM_SHUTDOWN || d->power.too_hot) return;
    d->power.awake_s = SCREEN_ON_S;
    d->power.mode = BW_PM_ACTIVE;
}

void bw_set_asleep(bw_device_t *d, int asleep) { d->power.asleep = asleep != 0; }

void bw_set_charger(bw_device_t *d, int plugged, int16_t case_decic) {
    d->power.charging = plugged != 0;
    d->power.case_decic = case_decic;
}

void bw_snapshot(const bw_device_t *d, bw_snapshot_t *o) {
    bw_datetime(d->unix_s, d->tz_minutes, &o->now);
    o->bpm = d->hr.bpm;
    o->hr_status = d->hr.status;
    o->steps = d->steps.steps;
    o->cadence = bw_steps_cadence(&d->steps);
    o->move_kcal = (uint16_t)(d->rings.move_cal / 1000);
    o->goal_kcal = d->profile.goal_kcal;
    o->exercise_min = d->rings.exercise_min;
    o->goal_exercise_min = d->profile.goal_exercise_min;
    o->stand_hours = 0;
    for (uint32_t m = d->rings.stand_mask; m; m &= m - 1) o->stand_hours++;
    o->goal_stand_hours = d->profile.goal_stand_hours;
    o->battery = d->power.percent;
    o->power_mode = d->power.mode;
    o->saver = d->power.saver;
    o->charging = d->power.charge_allowed;
    o->too_hot = d->power.too_hot;
}
