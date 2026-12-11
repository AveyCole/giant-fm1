/* SPDX-License-Identifier: GPL-3.0-only */
/* Melodee for 3DS: the device behind a small API (mel_core.c), as JIANT's core gives it (the same 3DS frontend). One
 * thread at a time: the audio thread renders (the device's clock runs with the audio), the UI thread swaps in
 * between under the frontend's lock. */
#pragma once
#include <stddef.h>
#include <stdint.h>

#define MEL_RATE 44100u
/* the FM-1's buttons by their printed labels (bit b of mel_buttons; firmware/src/panel.c B_NAME) */
enum mel_button {
    MEL_B_FX, MEL_B_SCL, MEL_B_ENV, MEL_B_LFO, MEL_B_EDIT, MEL_B_GLO, MEL_B_HOME, MEL_B_SAVE,
    MEL_B_ARP, MEL_B_SEQ, MEL_B_PLAY, MEL_B_REC, MEL_B_OCTDN, MEL_B_OCTUP, MEL_NBUTTONS
};
/* the encoders by role (panel.c EN_*) */
enum mel_encoder { MEL_E_SELECT, MEL_E_ALGO, MEL_E_PRESET, MEL_E_K1, MEL_E_K2, MEL_E_K3, MEL_E_K4, MEL_NENCODERS };

int mel_boot(uint32_t master);
void mel_render(float *l, float *r, uint32_t n);      /* n frames at MEL_RATE */
void mel_buttons(uint32_t held);                      /* bits by enum mel_button */
void mel_keys(uint32_t held);                         /* bit k = key k (F3 .. G5) */
void mel_encoder(enum mel_encoder role, int32_t steps);
void mel_master(uint32_t level);                      /* 0..1023 */
const uint16_t *mel_screen(void);                     /* 240 x 240 RGB565, the panel's byte order */
uint32_t mel_screen_draws(void);
uint32_t mel_led_buttons(void), mel_led_keys(void);   /* lit */
uint32_t mel_dim_buttons(void), mel_dim_keys(void);   /* the dim planes */
uint32_t mel_track(void);
int mel_flash_restore(const uint8_t *image, size_t size);
const uint8_t *mel_flash(size_t *size);
uint32_t mel_flash_writes(void);
int mel_autosave_now(void);
