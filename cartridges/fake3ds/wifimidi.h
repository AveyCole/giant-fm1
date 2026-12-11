/* Giant FM-1: no Wi-Fi MIDI in VR (the FM13DS shell's wifimidi.c is 3DS sockets): nothing comes in, nothing goes out. */
#pragma once
#include <stdint.h>
static inline void wm_send_any(uint8_t s, uint8_t a, uint8_t b) { (void)s; (void)a; (void)b; }
static inline int wm_poll(uint8_t m[3]) { (void)m; return 0; }
