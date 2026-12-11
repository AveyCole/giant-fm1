/* Giant FM-1: what each open-source firmware's library exports. Each firmware is built on its own, from its own
 * browser emulator (its sources against a simulated FM-1), into lib<name>.so; fw_open.c loads it as a cartridge.
 * Buttons by the FM-1's labels (FX SCL ENV LFO EDIT GLO HOME SAVE ARP SEQ PLAY REC OCT- OCT+ = bits 0..13), keys
 * F3..G5 (bits 0..26), encoders by role (0 SELECT, 1 ALGORITHM, 2 PRESETS, 3..6 KNOB 1-4). */
#pragma once
#include <stdint.h>
#define CART_API __attribute__((visibility("default"), used))
CART_API int cart_rate(void);                          /* its sample rate */
CART_API void cart_boot(const char *saveFile);         /* power on (its flash from saveFile, if there) */
CART_API void cart_save(const char *saveFile);         /* its flash to saveFile */
CART_API void cart_render(int16_t *out, int frames);   /* interleaved stereo; the device runs to make it */
CART_API void cart_buttons(uint32_t labels);
CART_API void cart_keys(uint32_t mask);
CART_API void cart_enc(int role, int n);
CART_API void cart_master(uint32_t v);                 /* 0..1023 */
CART_API const uint16_t *cart_screen(void);            /* 240 x 240 RGB565, high byte first */
CART_API uint32_t cart_lit_buttons(void);              /* bit 14: PLAY green */
CART_API uint32_t cart_lit_keys(void);
CART_API uint32_t cart_dim_buttons(void);
CART_API uint32_t cart_dim_keys(void);
/* optional: a firmware that reads velocity says so by having this; called just before the key's bit goes down
 * in cart_keys (vel 1..127). Without it, the game makes the volume follow the strikes instead. */
CART_API void cart_key_vel(int key, int vel);
