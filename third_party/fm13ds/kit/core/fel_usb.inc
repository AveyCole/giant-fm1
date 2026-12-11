/* felucca-3ds-kit, 3DS USB: no USB-device mode exists for 3DS homebrew, so the firmware's
 * usb.c (1,363 lines of JieLi SIE register code) is replaced by this stub.
 * It keeps exactly what the rest of the firmware reads: the USB state struct
 * the UI shows (always "not connected"), the MIDI input ring seq.c drains
 * (fed by Wi-Fi MIDI, shell/wifimidi.c, in usb_poll) and the MIDI-out sink (to Wi-Fi MIDI). Editor protocol, CDC console,
 * UAC audio input and OTA are all deferred (see README). */
static struct {
    uint8_t up, config, pend_addr, has_pend_addr, e0_tx, e0_zlp;
    const uint8_t *e0_src;
    uint16_t e0_left;
    uint32_t resets, setups, rx_pkts, tx_pkts, sof_seen, timeouts, no_sof;
    uint32_t suspends, max_gap, retries, frame_stalls;
    uint16_t frame, frame_same;
    uint8_t detached;
    volatile uint8_t suspended;
    uint8_t last_setup[8];
    uint8_t sysex[16];
    uint8_t sx_len, sx_on;
    volatile uint8_t uboot_req;
    volatile uint8_t ota_req;
    uint8_t rx_pend;
    uint32_t rx_held, rx_bad;
} usb;
static uint8_t usb_rate_mode;
static int usb_rate_now(void) { return usb_rate_mode; }
static int usb_cdc_now(void) { return 0; }
#define MQ 64u
static uint32_t midi_in_q[MQ], midi_out_q[MQ];
static volatile uint32_t mi_w, mi_r, mo_w, mo_r;
static volatile uint8_t midi_in_lost;
static uint8_t usb_cdc_on;
#include "wifimidi.h"
static void midi_out_event(uint32_t pkt)        /* a USB-MIDI packet: CIN | status << 8 | d1 << 16 | d2 << 24 */
{
    (void)midi_out_q; (void)mo_w; (void)mo_r;
    wm_send_any((uint8_t)(pkt >> 8), (uint8_t)(pkt >> 16), (uint8_t)(pkt >> 24));   /* (the firmware's ISR or its loop) */
}
static void usb_start(void) {}
static void usb_poll(void)                       /* Wi-Fi MIDI in -> the ring the firmware drains (one producer: here) */
{
    uint8_t m[3];
    uint32_t k;
    for (k = 0; k < 32u && mi_w - mi_r < MQ && wm_poll(m); k++) {
        uint32_t cin = m[0] >= 0xF8u ? 0xFu : (uint32_t)(m[0] >> 4);
        midi_in_q[mi_w % MQ] = cin | (uint32_t)m[0] << 8 | (uint32_t)m[1] << 16 | (uint32_t)m[2] << 24;
        mi_w++;
    }
}
static void usb_retry(uint32_t now_ms) { (void)now_ms; }
static void usb_detach(void) {}
