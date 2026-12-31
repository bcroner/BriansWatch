/* SPDX-License-Identifier: AGPL-3.0-or-later */
#include "brianswatch.h"

#define DEBOUNCE_MS   20
#define POWER_HOLD_MS 3000

char bw_input_poll(bw_input_t *in, uint8_t ab, uint8_t buttons, uint16_t ms) {
    /* Change in crown position for [old ab][new ab]. Impossible jumps count as zero,
     * so a bouncing contact cancels itself out. */
    static const int8_t turn[16] = {0, 1, -1, 0, -1, 0, 0, 1, 1, 0, 0, -1, 0, -1, 1, 0};
    static const char press_key[2] = {'\r', ' '};
    char key = BW_KEY_NONE;

    ab &= 3;
    if (!in->primed) { in->ab = ab; in->primed = 1; }
    in->quarter = (int8_t)(in->quarter + turn[in->ab * 4 + ab]);
    in->ab = ab;
    if (in->quarter >= 4)       { in->quarter = 0; key = 'w'; }   /* one click = 4 changes */
    else if (in->quarter <= -4) { in->quarter = 0; key = 's'; }

    for (int i = 0; i < 2; i++) {
        uint8_t down = (buttons >> i) & 1;
        if (down != in->btn[i].raw) { in->btn[i].raw = down; in->btn[i].ms_same = 0; }
        else if (in->btn[i].ms_same < 60000) in->btn[i].ms_same = (uint16_t)(in->btn[i].ms_same + ms);

        if (in->btn[i].ms_same >= DEBOUNCE_MS && in->btn[i].stable != down) {
            in->btn[i].stable = down;
            /* Act on release, so that a long hold isn't also a press. */
            if (!down && !in->btn[i].fired) key = press_key[i];
            in->btn[i].fired = 0;
            in->btn[i].ms_held = 0;
        } else if (in->btn[i].stable && down && in->btn[i].ms_held < 60000) {
            in->btn[i].ms_held = (uint16_t)(in->btn[i].ms_held + ms);
            if (i == 1 && !in->btn[i].fired && in->btn[i].ms_held >= POWER_HOLD_MS) {
                in->btn[i].fired = 1;
                key = BW_KEY_POWER;
            }
        }
    }
    return key;
}
