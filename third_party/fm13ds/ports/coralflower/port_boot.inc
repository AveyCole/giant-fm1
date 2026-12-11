/* CoralFlower 3DS port: boot file. CoralFlower's main.c stays in the build (FEL_KEEP_MAIN: its splash, crash screen,
 * master.c and boot record live there); this follows its fm1_main without the hardware (ADC, USB, UART, OTA, timers,
 * IRQs, the second core, the boot guard, UBOOT): one core, as its own one-core fallback.
 * SPDX-License-Identifier: GPL-3.0-only */

/* main.c's fm1_cstart (never run here) names the FM-1 linker's section bounds: storage so the image links */
uint32_t _data_start[1], _data_end[1], _data_load[1], _bss_start[1], _bss_end[1];
uint32_t _pool_start[1], _pool_end[1], _rt_start[1], _rt_end[1], _rt_load[1];
uint32_t _ft_start[1], _ft_end[1], _ft_load[1];

void fel_init(void)
{
    fel_core_boot();
    fel_trace("flash open");
    persist_boot();
    settings_init();
    lcd_init();
    splash();                       /* main.c: CoralFlower's power-on screen */
    dbg_boot();
    fm1_input_init();
    panel_init();
    felucca_init();                 /* main.c: the power-on sounds and patterns */
    master_boot();
    audio_init();
    fel_trace("fel init done");
}

void fel_splash_done(void)
{
    lcd_fill(0, 0, 240, 240, T_BG);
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
