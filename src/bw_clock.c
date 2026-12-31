/* SPDX-License-Identifier: AGPL-3.0-or-later */
#include "brianswatch.h"

void bw_datetime(uint32_t unix_s, int32_t tz_minutes, bw_datetime_t *out) {
    int64_t t = (int64_t)unix_s + (int64_t)tz_minutes * 60;
    int64_t days = t / 86400, rem = t % 86400;
    if (rem < 0) { rem += 86400; days--; }
    out->hour    = (uint8_t)(rem / 3600);
    out->minute  = (uint8_t)(rem / 60 % 60);
    out->second  = (uint8_t)(rem % 60);
    out->weekday = (uint8_t)(((days % 7) + 11) % 7);   /* 1970-01-01 was a Thursday */

    /* Days to a calendar date, counting years from March so that the leap day is last. */
    int64_t z   = days + 719468;                       /* days since 0000-03-01 */
    int64_t era = z / 146097;
    int64_t doe = z % 146097;
    int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    int64_t mp  = (5 * doy + 2) / 153;
    out->day   = (uint8_t)(doy - (153 * mp + 2) / 5 + 1);
    out->month = (uint8_t)(mp < 10 ? mp + 3 : mp - 9);
    out->year  = (int32_t)(yoe + era * 400 + (out->month <= 2));
}

static void two(char *p, unsigned v) {
    p[0] = (char)('0' + v / 10 % 10);
    p[1] = (char)('0' + v % 10);
}

void bw_format_time(const bw_datetime_t *t, char out[6]) {
    two(out, t->hour);
    out[2] = ':';
    two(out + 3, t->minute);
    out[5] = '\0';
}

void bw_format_date(const bw_datetime_t *t, char out[11]) {
    static const char wd[] = "SUNMONTUEWEDTHUFRISAT";
    static const char mo[] = "JANFEBMARAPRMAYJUNJULAUGSEPOCTNOVDEC";
    for (int i = 0; i < 3; i++) {
        out[i]     = wd[t->weekday * 3 + i];
        out[4 + i] = mo[(t->month - 1) * 3 + i];
    }
    out[3] = out[7] = ' ';
    two(out + 8, t->day);
    out[10] = '\0';
}
