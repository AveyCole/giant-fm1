/* 3DS HAL: audio out. The firmware's ALNK0 ISR never runs here: the shell's
 * audio pump thread calls mix_block directly (fel_render_audio) and feeds
 * NDSP at 44100 Hz. These are no-ops so audio.c still compiles. */
#pragma once
#include <stdint.h>
#define FM1_AUDIO_HALF 1u
static inline void fm1_audio_init(int32_t *buf, uint32_t half_words, void (*isr)(void), uint32_t prio)
{ (void)buf; (void)half_words; (void)isr; (void)prio; }
static inline uint32_t fm1_audio_pending(void) { return 0; }
static inline void fm1_audio_ack_aux(uint32_t p) { (void)p; }
static inline uint32_t fm1_audio_free_half(void) { return 0; }
static inline void fm1_audio_ack_half(void) {}
static inline void fm1_audio_stop(void) {}
