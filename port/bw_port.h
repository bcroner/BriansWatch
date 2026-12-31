/* SPDX-License-Identifier: AGPL-3.0-or-later
 * Connects the BriansWatch device layer to BriansSoftwareWatchOS. */
#ifndef BW_PORT_H
#define BW_PORT_H
#include "brianswatch.h"

void bw_port_init(uint64_t ms, uint32_t utc, int tz_minutes);
/* Call often. Takes the sensor samples that are due; returns 1 once a second. */
int  bw_port_poll(uint64_t ms, uint32_t utc, int tz_minutes);
void bw_port_touched(void);                    /* a key, message or alarm: light the screen */
const bw_snapshot_t *bw_port_snapshot(void);
int  bw_port_simulated(void);
int32_t bw_port_pulse(int samples_ago);        /* filtered optical signal, for the graph */

/* Exercise minutes: brisk walking counts by itself, a workout adds the minutes that
 * walking didn't already count. */
void bw_port_workout(int in_progress);         /* call often */
void bw_port_finish_workout(int minutes);
int  bw_port_exercise_min(void);
#endif
