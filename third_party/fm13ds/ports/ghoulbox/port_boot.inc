/* GHOULBOX 3DS port: boot file. GHOULBOX's fm1_main (main.c) without the hardware: no ADC, USB, UART, OTA, timers
 * or IRQs; one core. Felucca 1.2's session autosave is restored at power-on and polled each frame as on the FM-1
 * (autosave_boot / autosave_poll); its settings save is queued and flushed while stopped (settings_poll).
 * SPDX-License-Identifier: GPL-3.0-only */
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
    master_boot();
    audio_init();
    autosave_boot(1);               /* the last session's music (no crash history on a 3DS: a clean boot) */
    fel_trace("fel init done");
}

void fel_splash_done(void)
{
    kb_boot_hold = 0;
    lcd_fill(0, 0, 240, 240, T_BG);
    scrn.idle = fm1_ms;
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
    settings_poll();
    autosave_poll();
    ui_leds();
    ui_draw();
}

/* the FM-1's audio interrupt, as the shell's thread: as kit/core/fel_boot.inc */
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

/* the crash screen in GHOULBOX's own font and theme (the kit's uses SLOOP's FONT_S / C_WHITE): FEL_PORT_FAULT */
static void fm1_fault(const fm1_crash_t *c)
{
    char b[12];
    uint32_t i;
    lcd_fill(0, 0, 240, 240, RGB(160, 0, 0));
    draw_text_box(0, 8, 240, &AF_M, FEL_TITLE " CRASH", RGB(255, 255, 255), 1);
    for (i = 0; i < 8u; i++)
        b[i] = "0123456789ABCDEF"[(c->pc >> (28u - 4u * i)) & 15u];
    b[8] = 0;
    draw_text_box(10, 40, 220, &AF_M, b, RGB(255, 255, 255), 0);
    fel_quit_req = 1;
}
