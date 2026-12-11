/* SPDX-License-Identifier: GPL-3.0-only */
/* X0X for 3DS: the device behind a small API (x0_core.c), as JIANT's core gives it (the same 3DS frontend). */
#pragma once
#include <stddef.h>
#include <stdint.h>

#define X0_RATE 44100u
#define X0_IMAGE_SIZE 0x20000u                 /* the saved objects, packed (x0_flash) */
/* the FM-1's buttons by their printed labels (bit b; firmware/src/app/plat.h B_*) */
enum x0_button {
    X0_B_FX, X0_B_SCL, X0_B_ENV, X0_B_LFO, X0_B_EDIT, X0_B_GLO, X0_B_HOME, X0_B_SAVE,
    X0_B_ARP, X0_B_SEQ, X0_B_PLAY, X0_B_REC, X0_B_OCTDN, X0_B_OCTUP, X0_NBUTTONS
};
/* the encoders by role (plat.h EN_*) */
enum x0_encoder { X0_E_SELECT, X0_E_ALGO, X0_E_PRESET, X0_E_K1, X0_E_K2, X0_E_K3, X0_E_K4, X0_NENCODERS };

int x0_boot(uint32_t seed, int skip_splash);
void x0_render(float *l, float *r, uint32_t n);
void x0_buttons(uint32_t held);
void x0_keys(uint32_t held);
void x0_encoder(enum x0_encoder role, int32_t steps);
void x0_master(uint32_t level);               /* 0..1023 (the frontend's MASTER) */
const uint16_t *x0_screen(void);              /* 240 x 240 RGB565, the panel's byte order */
uint32_t x0_screen_draws(void);
uint32_t x0_led_buttons(void), x0_led_keys(void);
/* what X0X saves (its objects: settings, sound, patterns, panel, song, motion), packed into one image */
int x0_flash_restore(const uint8_t *image, size_t size);
const uint8_t *x0_flash(size_t *size);
uint32_t x0_flash_writes(void);
int x0_autosave_now(void);
