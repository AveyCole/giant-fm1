/* Hortator 3DS port: boot, main-loop pass and audio render, following
 * Hortator's own main.c fm1_main (no second core, no autosave / sections; the
 * HortatoR logo via FEL_SPLASH = draw_boot_title) and its audio.c accounting
 * (song.cpu_q8 with its remainder, drum_shed through shed_voice), in the shape
 * of the reference SLOOP 3DS port.
 * SPDX-License-Identifier: GPL-3.0-only */

/* felucca.c renames main.c's TIMER5 handler to fm1_timer5_irq_main and wraps
 * it (MIDI clock out, USB audio). No TIMER5 on a 3DS and main.c is not
 * compiled: the wrapped handler is empty, the wrapper is never called. */
void fm1_timer5_irq_main(void) {}

void fel_init(void)
{
    fel_core_boot();
    fel_trace("flash open");
    persist_boot();
    settings_init();
    lcd_init();
    FEL_SPLASH();
    if (felucca_dbg.magic != DBG_MAGIC) {
        memset(&felucca_dbg, 0, sizeof felucca_dbg);
        felucca_dbg.magic = DBG_MAGIC;
    }
    felucca_dbg.boots++;
    felucca_dbg.in_audio = 0;
    fm1_input_init();
    panel_init();
    felucca_init();                 /* Hortator: drum_boot_init(), the kit and empty patterns */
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
}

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
        audio_block(blk, CTL);                       /* mix, scope, then x 2^OUT_SHIFT for the DAC */
        for (i = 0; i < 2u * CTL; i++) {
            int32_t v = blk[i] >> OUT_SHIFT;          /* back to the Q15 mix */
            pcm[b * 2u + i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
        }
    }
    audio_halves++;
    felucca_dbg.in_audio = 0;
    felucca_dbg.halves++;
    fel_unlock();
    us = (uint32_t)((svcGetSystemTick() - t0) / (SYSCLOCK_ARM11 / 1000000u));
    if (us > audio_max_us) audio_max_us = us;
    over = (uint8_t)(over << 1 | (us * 100u > budget * 85u));
    if ((over & 3u) == 3u) shed_req = 1;
    {
        uint32_t load = song.cpu_q8 * 15u + (us * 256u) / (budget ? budget : 1u) + song.cpu_rem;
        song.cpu_q8 = load / 16u;
        song.cpu_rem = load % 16u;
    }
    felucca_dbg.last_us = us;
    if (us > felucca_dbg.max_us) felucca_dbg.max_us = us;
    felucca_dbg.cpu_q8 = song.cpu_q8;
}
