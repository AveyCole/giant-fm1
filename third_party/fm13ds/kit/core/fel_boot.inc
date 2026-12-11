/* felucca-3ds-kit: default boot file -- SLOOP-family firmwares. Power-on,
 * main-loop pass and audio render as the reference SLOOP 3DS port does them
 * (Sloop3DS/source/frontend.inc: main, port_felucca_init, port_render).
 *
 * A fork whose fm1_main differs ships its own boot file (FEL_BOOT, see
 * ports/hortator, ports/tonitor) defining the same four functions.
 *
 * SPDX-License-Identifier: GPL-3.0-only
 * Derived from the SLOOP 3DS port, GPL-3.0-only.
 */
void fel_init(void)
{
    fel_core_boot();
    fel_trace("flash open");
    persist_boot();
    settings_init();
    lcd_init();
    FEL_SPLASH();
    felucca_dbg.magic = DBG_MAGIC;
    felucca_dbg.boots++;
    fm1_input_init();
    panel_init();
    felucca_init();                 /* the fork's own power-on state (cut from its main.c) */
    fel_trace("fel init done");
}

void fel_splash_done(void)
{
    lcd_fill(0, 0, 240, 240, C_BLACK);
    ui.force = 1;
}

void fel_frame(void)
{
    usb_poll();                                   /* Wi-Fi MIDI in -> the firmware's ring (the FM-1's TIMER5 did this) */
    fel_tick_ms();
    fm1_input_tick();
    felucca_dbg.ui_frames++;
    felucca_dbg.page = ui.page;
    felucca_dbg.home = ui.home;
    ui_input();
    ui_leds();
    ui_draw();
    autosave_tick();
#if FELUCCA_ARRANGER
    sections_flush();
#endif
}

/* The FM-1's audio interrupt, as a thread (the shell's): the firmware's own
 * audio_block per CTL block (mix, the visualiser's scope), taken back from its
 * 24-bit DAC scaling to the Q15 mix as s16, under the render lock. Load and
 * overload shedding as audio.c (two blocks over 85 %: a voice goes). */
void fel_render_audio(int16_t *pcm, uint32_t frames)
{
    static int32_t blk[2u * CTL];
    static uint8_t over;
    uint32_t b, i, us, budget = frames * 1000000u / FS;
    u64 t0 = svcGetSystemTick();
    fel_lock();
    felucca_dbg.in_audio = 1;
    if (shed_req) {
        shed_req = 0;
        shed_voice();
    }
    for (b = 0; b < frames; b += CTL) {
        audio_block(blk, CTL);
        for (i = 0; i < 2u * CTL; i++) {
            int32_t v = blk[i] >> OUT_SHIFT;
            pcm[b * 2u + i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
        }
    }
    felucca_dbg.in_audio = 0;
    felucca_dbg.halves++;
    fel_unlock();
    us = (uint32_t)((svcGetSystemTick() - t0) / (SYSCLOCK_ARM11 / 1000000u));
    over = (uint8_t)(over << 1 | (us * 100u > budget * 85u));
    if ((over & 3u) == 3u)
        shed_req = 1;
    song.cpu_q8 = (song.cpu_q8 * 15u + (us * 256u) / (budget ? budget : 1u)) / 16u;
    felucca_dbg.last_us = us;
    if (us > felucca_dbg.max_us) felucca_dbg.max_us = us;
}
