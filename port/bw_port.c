/* SPDX-License-Identifier: AGPL-3.0-or-later
 *
 * Runs the device layer inside BriansSoftwareWatchOS on the QEMU "virt" machine:
 * real time from the CPU timer and the PL031 clock, made-up sensors.
 * For the real board, replace read_rtc() and the bw_synth_* calls with drivers.
 */
#include "bw_port.h"
#include "uart.h"
#include "virtio_net.h"
#include "bs_net.h"

#ifndef BW_TZ_MINUTES
#define BW_TZ_MINUTES (-480)
#endif

static bw_device_t   dev;
static bw_snapshot_t snap;
static bw_synth_t    synth;
static uint64_t      freq, next_sample;
static uint32_t      samples;

/* The compiler may call these even in bare-metal code. */
void *memcpy(void *d, const void *s, unsigned long n) {
    volatile uint8_t *a = d; const uint8_t *b = s;
    while (n--) *a++ = *b++;
    return d;
}
void *memset(void *d, int v, unsigned long n) {
    volatile uint8_t *a = d;
    while (n--) *a++ = (uint8_t)v;
    return d;
}

static uint64_t ticks(void) {
    uint64_t v;
    __asm__ volatile("isb; mrs %0, cntpct_el0" : "=r"(v));
    return v;
}

static uint32_t read_rtc(void) { return *(volatile uint32_t *)0x09010000UL; }

/* A short day that repeats: three minutes sitting, then three walking. */
static void script(uint32_t second) {
    uint32_t t = second % 360;
    synth.cadence = t < 180 ? 0 : 112;
    synth.motion_leak = 400;
    synth.bpm = (uint16_t)(t < 180 ? 68 : t < 243 ? 68 + (t - 180) : 131);
}

void bw_port_init(void) {
    static const bw_profile_t person = {70, 175, 600, 30, 12};   /* example wearer */
    __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(freq));
    bw_init(&dev, &person, read_rtc(), BW_TZ_MINUTES, 91);
    bw_synth_init(&synth, 1);
    script(0);
    next_sample = ticks();
    bw_snapshot(&dev, &snap);

    static const bs_net_nic_ops_t nic = {virtio_net_send, virtio_net_recv, virtio_net_get_mac, uart_puts};
    bs_net_init(&nic);
    uart_puts("[BriansWatch] device layer running, SIMULATED sensors\n");
}

int bw_port_poll(void) {
    int redraw = 0;
    uint64_t now = ticks();
    if (now - next_sample > freq * 2 && now > next_sample) next_sample = now;   /* was paused */
    while (now >= next_sample) {
        next_sample += freq / BW_HZ;
        bw_synth_next(&synth);
        bw_sample(&dev, synth.ax, synth.ay, synth.az, synth.ppg);
        if (++samples % BW_HZ == 0) {
            script(samples / BW_HZ);
            bw_second(&dev, read_rtc());
        }
        if (samples % (BW_HZ / 5) == 0) redraw = 1;
    }
    if (redraw) bw_snapshot(&dev, &snap);
    return redraw;
}

void bw_port_touched(void) { bw_wake(&dev); bw_snapshot(&dev, &snap); }
const bw_snapshot_t *bw_port_snapshot(void) { return &snap; }
int bw_port_simulated(void) { return 1; }

int32_t bw_port_pulse(int ago) {
    return dev.hr.ppg[(dev.hr.head + 2 * BW_HR_WINDOW - 1 - (uint32_t)ago % BW_HR_WINDOW) % BW_HR_WINDOW];
}

int bw_port_listen(char *buf, int max) {
    uint32_t from;
    int n = bs_net_udp_recv(5555, buf, max - 1, &from);
    if (n <= 0) return 0;
    buf[n] = '\0';
    return n;
}
