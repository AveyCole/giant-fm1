/* Tonitor 3DS port: USB stub. Tonitor's usb.c also serves USB audio (2 or
 * 6+2 channels, GLOBAL SETUP > USB AUDIO) and setup.c reconnects it when that
 * setting changes. No USB device on a 3DS: the channel count just follows.
 * SPDX-License-Identifier: GPL-3.0-only */
#include "fel_usb.inc"
static uint8_t uac_nch = 2u;
static void usb_reconnect(uint32_t nch) { uac_nch = (uint8_t)nch; }
/* USB audio to the host (usb.c): main.c's audio ISR and TIMER5 call these. */
static void uac_render_start(void) {}
static void uac_service(void) {}
#define uac_tap(blk, n) ((void)(blk), (void)(n))
/* The installer's SysEx wire (usb.c): ota.c declares these; nothing on a 3DS calls the installer. */
static int ota_wire_send(const uint8_t *p, uint32_t n) { (void)p; (void)n; return -1; }
static int ota_frame_get(const uint8_t **p, uint32_t *n) { (void)p; (void)n; return 0; }
static void ota_frame_done(void) {}
