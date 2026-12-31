/* SPDX-License-Identifier: AGPL-3.0-or-later
 * Connects the BriansWatch device layer to BriansSoftwareWatchOS. */
#ifndef BW_PORT_H
#define BW_PORT_H
#include "brianswatch.h"

void bw_port_init(void);
int  bw_port_poll(void);                       /* 1 every fifth of a second: time to redraw */
void bw_port_touched(void);                    /* any key: light the screen */
const bw_snapshot_t *bw_port_snapshot(void);
int  bw_port_simulated(void);
int32_t bw_port_pulse(int samples_ago);        /* filtered optical signal, for the graph */
int  bw_port_listen(char *buf, int max);       /* text from the phone, UDP 5555 */
#endif
