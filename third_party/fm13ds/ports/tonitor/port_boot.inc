/* Tonitor 3DS port: boot, main-loop pass and audio render. Tonitor's main.c
 * stays in the build (FEL_KEEP_MAIN: it holds the flash/session glue the rest
 * uses); this follows its fm1_main minus the hardware (watchdog, supplies,
 * CPU1, TIMER5, UBOOT, installer handshake) and its fm1_alnk0_irq accounting,
 * in the shape of the reference SLOOP 3DS port.
 * SPDX-License-Identifier: GPL-3.0-only */

/* main.c's fm1_cstart (never run here) names the FM-1 linker's section
 * bounds; give them storage so the image links. */
uint32_t _data_start[1], _data_end[1], _data_load[1], _bss_start[1], _bss_end[1];
uint32_t _pool_start[1], _pool_end[1], _rt_start[1], _rt_end[1], _rt_load[1];
uint32_t _ft_start[1], _ft_end[1], _ft_load[1];

void fel_init(void)
{
    fel_core_boot();
    fel_trace("flash open");
    flash_ok = FL_JEDEC_OK(fl_jedec_ram());     /* the SD image answers as a known part */
    ses_scan(flash_ok);
    vo_init();
    setup_load();
    lcd_init();
    FEL_SPLASH();
    fm1_input_init();
    layers_init();
    ui_init();
    sounds_init();
    scale_draw();
    lx_post();
    /* CPU1: never started (hal3ds/fm1_multicore.h) -- Tonitor's one-core mode */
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
    uint32_t l, quiet;
    fel_tick_ms();
    fm1_input_tick();
    ui_input();
    setup_poll();
    midi_poll();
    ui_leds();
    ui_draw();
    reader_tick();
    /* nothing sounding, no key down, no loop going: the sessions' flash may be
     * tidied a sector (main.c's rule) */
    quiet = !ui.keys && !ui.save_down && !rx.on;
    for (l = 0; l < NLAYER && quiet; l++)
        quiet = !layer_sounding(l) && !loop[l].play && loop[l].rec != LR_REC && !bl.run[l] && !bb.run[l];
    ses_idle((int)quiet);
}

void fel_render_audio(int16_t *pcm, uint32_t frames)
{
    static int32_t blk[2u * CTL];
    uint32_t b, i, us, pc, budget = frames * 1000000u / FS;
    u64 t0 = svcGetSystemTick();
    fel_lock();
    dbg.in_audio = 1;
    for (b = 0; b < frames; b += CTL) {
        mix_block(blk);                               /* the Q15 mix (main.c shifts it for the DAC after) */
        for (i = 0; i < 2u * CTL; i++) {
            int32_t v = blk[i];
            pcm[b * 2u + i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
        }
    }
    dbg.in_audio = 0;
    dbg.halves++;
    fel_unlock();
    us = (uint32_t)((svcGetSystemTick() - t0) / (SYSCLOCK_ARM11 / 1000000u));
    pc = us * 100u / (budget ? budget : 1u);
    dbg.over = (uint8_t)(dbg.over << 1 | (pc > 90u));
    if (pc >= 100u)
        shed_req = 2;                                 /* late: something goes (layers.c) */
    else if ((dbg.over & 3u) == 3u && !shed_req)
        shed_req = 1;                                 /* two near the edge in a row: a tail goes */
    load_pct = (uint8_t)(pc > 255u ? 255u : pc);
    if (load_pct > load_pk) load_pk = load_pct;
    dbg.cpu_q8 = (dbg.cpu_q8 * 15u + (us * 256u) / (budget ? budget : 1u)) / 16u;
    if (us > dbg.max_us) dbg.max_us = us;
    dbg.last_us = us;
}
