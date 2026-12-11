/* SPDX-License-Identifier: GPL-3.0-only
 * Boot, audio ISR and main loop adapted from Felucca's main.c / audio.c, Copyright (C) 2026
 * Leo Kuroshita (@kurogedelic), Hugelton Instruments. */
/* FoMni on the FM-1 (from X0X's): boot (WDT first, boot-loop guard, guards), LCD, input (TIMER5
 * 5 kHz: fm1_input.h FM1_INPUT_HZ), audio (ALNK0), USB; then the main loop: UI at ~60 frames/s, input polled in between. */
extern uint32_t _data_start[], _data_end[], _data_load[], _bss_start[], _bss_end[];
extern uint32_t _spare_start[], _spare_end[];
extern uint32_t _pool_start[], _pool_end[], _rt_start[], _rt_end[], _rt_load[];

/* --------------------------------------------------------------- audio --- */
/* Felucca's 256-frame halves (5.8 ms): FoMni's render is light, and a strum wants the short latency */
#define HALF_FRAMES 256u                    /* I2S half buffer: 5.8 ms at 44.1 kHz */
#define HALF_WORDS (HALF_FRAMES * 2u)
#define FS 44100u
#define REND_FRAMES 256u                    /* dr_render's frames per call */
#if FELUCCA_UAC
_Static_assert(REND_FRAMES == UA_HALF, "usb.c sizes the USB audio ring band for this block");
#endif
static int32_t abuf[2u * HALF_WORDS] __attribute__((aligned(4)));

#define DBG_MAGIC 0x44424731u                       /* "DBG1": read with `fm1t memr` */
struct om_dbg {
    uint32_t magic, halves, max_us, nested, in_audio, late, timer_irqs, ui_frames;
    uint32_t last_us, cpu_q8, boots, stage;
    uint32_t crash_seen;                            /* the crash count already reported at a boot */
} om_dbg __attribute__((section(".noinit")));
static uint8_t safe_mode;                           /* two failed boots: no audio, USB on (safe_main) */

/* how well the main loop keeps up beside the audio (query 0x78, tools/fm1_cpu.py): it turns the knobs and keys into
 * settings (ui_input_only, ui_frame) and draws the screen in the time the audio leaves, so under load nothing is
 * skipped but everything comes later. Its passes and the screen's frames counted, and the longest gap between two of
 * each: since power-on, and since the last query (cleared by it) */
static struct {
    uint32_t passes, pass_t, pass_max_us, pass_win_us, frames, frame_max_ms, frame_win_ms;
} ui_rate;

#if OM_CPU2
/* THE SECOND CORE (felucca-bsp's fm1_cpu1.h): started at power-on; its job is the strings (dsp/drone_strings.c), handed
 * over at each block's start while they're on (dr_st_job_on) and waited for in dr_render (dr_st_wait), before the
 * effects. Its tests run only when a debug query asks (tools/fm1_cpu.py --cores), never in normal use, in place of
 * the strings' job for those blocks:
 * - the soak (0x79 1): each audio block a job that keeps CPU1 busy ~2 ms (the strings' share), summing a 256 B table
 *   CPU0 wrote (a misread counts a bad sum) and writing a pattern CPU0 checks after its wait (the cores see each
 *   other's writes: a bad echo); 0x79 0 stops it;
 * - the failures, one job each (0x79 2 a misread: the check word spoiled; 3 late: the job runs 7 ms; 4 a fault: the
 *   job calls through a bad pointer; 5 the strings' output spoiled, a NaN, which st_mix's check catches): CPU1 is
 *   retired, the audio plays on, and it stays retired until power-off.
 * A misread, a fault, a late job or a bad output retires CPU1 (FM1_CPU1_FALLBACK: one core until power-off) and is
 * counted; the strings then stop and their page says "Not on this FM-1" (dr_st_avail). */
#define C2_WORDS 64u
#define C2_ECHO 16u
#define C2_BUSY_US 2000u
enum { C2_IDLE, C2_SOAK, C2_MISREAD, C2_LATE, C2_FAULT, C2_NAN };
static uint32_t c2_table[C2_WORDS];
static uint32_t c2_sum;                             /* the table's, as CPU0 made it */
static struct {                                     /* the job's (CPU1 writes, CPU0 reads after the wait) */
    volatile uint32_t passes, bad, last_us, max_us;
    volatile uint32_t echo[C2_ECHO];
    volatile uint32_t st_done, st_t;                /* OM_PL_EARLY: the strings' part of this job done (its number), and
                                                     * when (fm1_ticks): the engines' part is timed from there */
} c2_job __attribute__((aligned(32)));
static struct {                                     /* CPU0's */
    uint32_t two, off_ms, wait_max_us, rails_boot, bad_echo, seed;
    uint32_t blk_wait_us, wait_last_us, wait_q8;    /* this block's waits for CPU1 so far, the last block's, and their
                                                     * share of a block smoothed as the load (x256): 0x77 */
    volatile uint32_t mode;                         /* the debug query's (C2_*): the next blocks' test */
    uint32_t both, both_seq;                        /* OM_PL_EARLY: this block's job has the engines' part after the
                                                     * strings' (their wait is for st_done, not the job); its number */
} c2;

static uint32_t c2_table_sum(void)
{
    uint32_t i, s = 0;
    for (i = 0; i < C2_WORDS; i++)
        s = (s << 1 | s >> 31) ^ c2_table[i];
    return s;
}

static void c2_work(uint32_t arg)                   /* on CPU1, from the flash, as a real job is */
{
    uint32_t t0 = fm1_ticks(), n = 0, us, i, busy = arg == C2_LATE ? 7000u : C2_BUSY_US;
    if (arg == C2_FAULT)
        ((void (*)(void))(uintptr_t)0x00000004u)(); /* a call outside any code: CPU1 faults */
    do {
        if (c2_table_sum() != c2_sum)
            c2_job.bad++;
        n++;
        us = (fm1_ticks() - t0) / FM1_TICKS_PER_US;
    } while (us < busy);
    for (i = 0; i < C2_ECHO; i++)                   /* the echo: CPU0 reads it after its wait */
        c2_job.echo[i] = c2.seed * 2654435761u + i;
    c2_job.passes += n;
    c2_job.last_us = us;
    if (us > c2_job.max_us)
        c2_job.max_us = us;
}

static void c2_strings(uint32_t arg)                /* on CPU1, from the flash: the strings for a block */
{
    uint32_t t0 = fm1_ticks(), us;
    dr_st_job(arg);
    us = (fm1_ticks() - t0) / FM1_TICKS_PER_US;
    c2_job.passes++;
    c2_job.last_us = us;
    if (us > c2_job.max_us)
        c2_job.max_us = us;
}

static void c2_plaits(uint32_t arg)                 /* on CPU1, from the flash: the drones' engines for a block */
{
    uint32_t t0 = fm1_ticks(), us;
    dr_pl_job(arg);
    us = (fm1_ticks() - t0) / FM1_TICKS_PER_US;
    c2_job.passes++;
    c2_job.last_us = us;
    if (us > c2_job.max_us)
        c2_job.max_us = us;
}
#if OM_PL_EARLY
static void c2_both(uint32_t arg)                   /* on CPU1, from the flash: the strings' block (bit 0), then the
                                                     * engines' (bit 1); the strings' part marked done between them */
{
    uint32_t t0 = fm1_ticks(), us;
    if (arg & 1u)
        dr_st_job(0);
    c2_job.st_t = fm1_ticks();
    fm1_cpu1_sync();                                /* (what the strings wrote, before the mark) */
    c2_job.st_done = arg >> 2;
    fm1_cpu1_sync();
    if (arg & 2u)
        dr_pl_job(0);
    us = (fm1_ticks() - t0) / FM1_TICKS_PER_US;
    c2_job.passes++;
    c2_job.last_us = us;
    if (us > c2_job.max_us)
        c2_job.max_us = us;
}
static int c2_hand_both(int st, int pl)             /* dr_render, the block's start: one job (the tests: none) */
{
    int r;
    dr_st_two = 0;
    c2.both = 0;
    if (c2.mode != C2_IDLE || !fm1_cpu1_on)
        return 0;
    c2.both_seq = (c2.both_seq + 1u) & 0x3FFFFFFFu;
    r = fm1_cpu1_run(c2_both, (c2.both_seq << 2) | (st ? 1u : 0u) | (pl ? 2u : 0u));
    dr_st_two = st && r;
    c2.both = r && pl;
    return r;
}
#endif
static int c2_pl_hand(void)                         /* mid-block, no job out: the Plaits job over (the tests: none) */
{
    return c2.mode == C2_IDLE && fm1_cpu1_on && fm1_cpu1_run(c2_plaits, 0);
}

static int c2_wait(void)                            /* dr_render's wait for the strings' job (OM_PL_EARLY: the job) */
{
    uint32_t w0 = fm1_ticks(), w;
    int r = fm1_cpu1_wait();
    w = (fm1_ticks() - w0) / FM1_TICKS_PER_US;
    if (w > c2.wait_max_us)
        c2.wait_max_us = w;
    c2.blk_wait_us += w;
    return r;
}

#if OM_PL_EARLY
static int c2_wait_st(void)                         /* the strings' wait: with the engines' part after them, only for
                                                     * theirs (st_done); a job refused, faulted or late, the job's wait */
{
    uint32_t w0, w;
    if (!c2.both)
        return c2_wait();
    w0 = fm1_ticks();
    for (;;) {
        fm1_cpu1_sync();
        if (c2_job.st_done == c2.both_seq) {
            fm1_cpu1_sync();                        /* (what the strings wrote is read after this) */
            break;
        }
        if (!fm1_cpu1_busy() || (uint32_t)(fm1_ticks() - w0) >= FM1_CPU1_TIMEOUT_US * FM1_TICKS_PER_US)
            return c2_wait();                       /* (done, or a failure: the job's wait settles it) */
    }
    w = (fm1_ticks() - w0) / FM1_TICKS_PER_US;
    if (w > c2.wait_max_us)
        c2.wait_max_us = w;
    c2.blk_wait_us += w;
    return 0;
}
#endif

#if OM_PL_EARLY
static int c2_wait_pl(void)                         /* pl_end: the job back. Its engines' part gets the same time as
                                                     * when it was a job of its own: FM1_CPU1_TIMEOUT_US (5 ms) from the
                                                     * strings' end, not from the hand-over (the stress test's second
                                                     * run, 2026-11-24: strings and engines together passed 5 ms at
                                                     * PLAY and the second core was retired as late) */
{
    fm1_cpu1_sync();
    if (c2.both && c2_job.st_done == c2.both_seq) {
        fm1_cpu1_sync();
        fm1_cpu1_t_run = c2_job.st_t;
    }
    return c2_wait();
}
#endif

#ifndef OM_BUILD_ID
#error "OM_BUILD_ID: tools/build.py gives the sources' hash"
#endif

static void c2_start(void)                          /* power-on, before the audio and the timers */
{
    uint32_t i, x = 0x12345678u;
    for (i = 0; i < C2_WORDS; i++)
        c2_table[i] = x = x * 1664525u + 1013904223u;
    c2_sum = c2_table_sum();
    fm1_cpu1_bar_build(OM_BUILD_ID);                /* the sources' hash (tools/build.py): a bar a crash set for an earlier build is lifted */
    if (!bootguard.failed && !safe_mode)            /* not after a failed start: one core */
        c2.two = fm1_cpu1_start() == 0;
#if OM_PL_EARLY
    dr_st_wait = c2_wait_st;
    dr_pl_wait = c2_wait_pl;
    dr_c2_hand = c2_hand_both;
#else
    dr_st_wait = c2_wait;
#endif
    dr_pl_hand = c2_pl_hand;
    dr_st_avail = (uint8_t)(c2.two && fm1_cpu1_on);
}

static int c2_hand_over(void)                       /* the audio block's start: 1 a test job, 2 the strings', 0 none */
{
    const uint32_t m = c2.mode;
    if (m == C2_IDLE || m == C2_NAN || !fm1_cpu1_on) {
        if (m == C2_NAN) {                          /* the strings' output spoiled once (if they're on) */
            dr_st_poison = 1;
            c2.mode = C2_IDLE;
        }
#if OM_PL_EARLY
        return 0;                                   /* (dr_render hands over the strings' and the engines' job) */
#else
        dr_st_two = dr_st_job_on() && fm1_cpu1_run(c2_strings, 0);
        return dr_st_two ? 2 : 0;
#endif
    }
    if (m != C2_SOAK)
        c2.mode = C2_IDLE;                          /* a failure is tried once */
    c2.seed++;
    if (m == C2_MISREAD)                            /* the check word spoiled by the bit the units that misread get
                                                     * wrong (0x00200000): CPU1 refuses the job, CPU0 retires it */
        return fm1_cpu1_run_x(c2_work, C2_SOAK, 0x00200000u);
    return fm1_cpu1_run(c2_work, m);
}

static void c2_collect(void)                        /* after the drones: wait for it, check its echo */
{
    uint32_t w0 = fm1_ticks(), w, i;
    if (fm1_cpu1_wait() == 0)
        for (i = 0; i < C2_ECHO; i++)
            if (c2_job.echo[i] != c2.seed * 2654435761u + i)
                c2.bad_echo++;
    w = (fm1_ticks() - w0) / FM1_TICKS_PER_US;
    if (w > c2.wait_max_us)
        c2.wait_max_us = w;
}
#endif

static void render_block(int32_t *o)                /* ALNK0: one half, measured */
{
    uint32_t t0 = fm1_ticks(), us, budget = HALF_FRAMES * 1000000u / FS;
#if OM_CPU2
    int on2;
    c2.blk_wait_us = 0;
    on2 = c2_hand_over();
#endif
    om_dbg.in_audio = 1;
#if FELUCCA_UAC
    uac_render_start();
#endif
    {
        uint32_t k;
        for (k = 0; k < HALF_FRAMES; k += REND_FRAMES) {
#if FELUCCA_UAC
            const int rec = uac_tap_start();        /* the USB audio input: the full sound, before the speaker's low
                                                     * cut (ledger 194), else the same master output */
            dr_rec_sink = rec ? uac_frame : 0;
#endif
            dr_render(o + 2u * k, REND_FRAMES, master_q12);
#if FELUCCA_UAC
            if (rec && !dr_rec_took())
                uac_frames(o + 2u * k, REND_FRAMES);
#endif
        }
    }
#if OM_CPU2
    if (on2 == 1)
        c2_collect();
    if (dr_st_failed && fm1_cpu1_on) {              /* the strings' output failed its check: a misread in the data */
        dr_st_failed = 0;
        fm1_cpu1_retire(FM1_CPU1_MISREAD);
    }
    if (fm1_cpu1_outstanding())                     /* the backstop: no job outlives this interrupt (CPU1's jobs run
                                                     * from the flash, which the main loop may turn off); a refused or
                                                     * faulted one retires CPU1 here, so the flash isn't held */
        fm1_cpu1_wait();
    if (c2.two && fm1_cpu1_gave_up && !c2.off_ms)
        c2.off_ms = fm1_ms | 1u;                    /* when it was retired */
    dr_st_avail = fm1_cpu1_on;                      /* (retired: the strings' page says so) */
#endif
    us = (fm1_ticks() - t0) / FM1_TICKS_PER_US;
    {                                               /* the load over ~16 blocks, kept at x65536: at x256 the
                                                     * division by 16 rounded down every block, so the reading
                                                     * stuck up to 15/256 (~6 points) under the blocks' own */
        static uint32_t cpu_acc;
        cpu_acc = cpu_acc - (cpu_acc >> 4) + (us * 4096u) / budget;
        om_dbg.cpu_q8 = (cpu_acc + 128u) >> 8;
    }
#if OM_CPU2
    {                                               /* the part of it spent waiting for CPU1 (ledger 104: the load
                                                     * alone can't tell CPU0's own work from the wait) */
        static uint32_t wait_acc;
        c2.wait_last_us = c2.blk_wait_us;
        wait_acc = wait_acc - (wait_acc >> 4) + (c2.blk_wait_us * 4096u) / budget;
        c2.wait_q8 = (wait_acc + 128u) >> 8;
    }
#endif
    audio_cpu_pct = (om_dbg.cpu_q8 * 100u) >> 8;
    om_dbg.halves++;
    om_dbg.last_us = us;
    if (us > om_dbg.max_us)
        om_dbg.max_us = us;
    om_dbg.in_audio = 0;
}

#if OM_AUDIO_AHEAD
#include "audio_commit.c"                           /* the block rendered last time, copied in while its half is free */
#endif

/* THE AUDIO, A BLOCK AHEAD (OM_AUDIO_AHEAD, fm1-base's audio_ahead: Charles Vestal, 2026-11-08 / 11-27; the heavy sound
 * of 2026-12-10 dropped blocks at scene changes, its blocks ~96 % of their time and the change's 10-13 % over): each
 * half plays the block rendered the time before, then the next is rendered aside. A render may run past its half: the
 * next half is then pending as this returns and is served at once, so a run of slow blocks plays whole while its
 * lateness stays under a block (the main loop waits meanwhile). A half missed anyway is dropped with the next, so the
 * main loop gets its time. One block (5.8 ms) more between a move and the sound; the samples the same. */
void fm1_alnk0_irq(void)                            /* via isr_alnk0 (hal/fm1_isr.S) */
{
    uint8_t p = fm1_audio_pending();
    fm1_audio_ack_aux(p);
    if (p & FM1_AUDIO_HALF) {
        uint32_t half = fm1_audio_free_half();
#if OM_AUDIO_AHEAD
        uint32_t ok;
        fm1_audio_ack_half();
        ok = audio_commit(half);                    /* the block rendered last time */
        render_block(aside);                        /* the next */
        if (!ok && (fm1_audio_pending() & FM1_AUDIO_HALF))
            fm1_audio_ack_half();                   /* (a half missed anyway: the next dropped too, for the main loop) */
        if (!ok) {
#else
        render_block(&abuf[half * HALF_WORDS]);
        fm1_audio_ack_half();
        if (fm1_audio_free_half() != half) {
#endif
            om_dbg.late++;                         /* the DMA moved on while we rendered */
            audio_xruns++;
        }
    }
}
extern void isr_alnk0(void);

static void audio_init(void)
{
    uint32_t i;
    for (i = 0; i < 2u * HALF_WORDS; i++)
        abuf[i] = 0;
    fm1_audio_init(abuf, HALF_WORDS, isr_alnk0, 3);
}

static void audio_silence(void)                     /* IRQs off (flash erase): the DMA would loop stale audio */
{
    uint32_t i;
    for (i = 0; i < sizeof abuf / sizeof abuf[0]; i++)
        abuf[i] = 0;
}

/* ------------------------------------------------------------ timer --- */
static uint8_t usb_due;
void fm1_timer5_irq(void)
{
    static uint32_t sub;
    fm1_timer5_ack();
    om_dbg.timer_irqs++;
    if (om_dbg.in_audio)
        om_dbg.nested++;
    fm1_input_tick();
    /* 2 kHz: all USB SIE traffic lives here. This ISR now nests into the audio render (so the key
     * matrix keeps its rhythm, below); USB shares the MIDI queues with the audio ISR, so a poll that
     * falls inside the render waits for the first tick outside it, as it did before the nesting. */
    if (sub % (FM1_INPUT_HZ / 2000u) == 0u) {     /* (every 5th tick at 10 kHz, every 2nd at 5: 2.5 kHz) */
        usb_due = 1;
#if FELUCCA_UAC
        /* the USB audio stream cannot wait for the render (one packet per 1 ms frame, a render takes
         * up to ~11.6 ms): it runs nested too. It touches only EP4 (INDEX is set on every access) and
         * the consumer side of its ring, and usb_poll never runs nested, so the two never interleave */
        if (om_dbg.in_audio)
            uac_service();
#endif
    }
    if (usb_due && !om_dbg.in_audio) {
        usb_due = 0;
        usb_poll();
#if OM_TRS
        uart_midi_poll();                           /* the TRS jack: same context, same queue */
#endif
    }
    if (++sub == 10u)
        sub = 0;
    {
        static uint32_t last, acc, uacc;
        uint32_t now = fm1_ticks();
        acc += now - last;
        uacc += now - last;
        last = now;
        fm1_us += uacc / FM1_TICKS_PER_US;      /* the microseconds, from the same ticks (MQ_NOW_US) */
        uacc %= FM1_TICKS_PER_US;
        fm1_us_t = now - uacc;
        while (acc >= 1000u * FM1_TICKS_PER_US) {
            acc -= 1000u * FM1_TICKS_PER_US;
            fm1_ms++;
        }
    }
}
extern void isr_timer5(void);

/* ------------------------------------------------------------- boot --- */
#define BOOTGUARD_MAGIC 0x42475244u
struct bootguard_s bootguard __attribute__((section(".noinit")));   /* declared in main.c (ota_commit) */

static void hexs(char *b, uint32_t v)
{
    uint32_t i;
    for (i = 0; i < 8u; i++)
        b[i] = "0123456789ABCDEF"[(v >> (28u - 4u * i)) & 15u];
    b[8] = 0;
}

static void fm1_fault(const fm1_crash_t *c)
{
    char b[12];
    uint32_t t0;
    fm1_audio_stop();
    lcd_fill(0, 0, 240, 240, RGB(160, 0, 0));
    draw_text_box(0, 8, 240, &FONT_S, "CRASH", C_WHITE, 1);
    hexs(b, c->vec);
    draw_text_box(10, 40, 220, &FONT_S, b, C_WHITE, 0);
    hexs(b, c->pc);
    draw_text_box(10, 60, 220, &FONT_S, b, C_WHITE, 0);
    hexs(b, c->emu);
    draw_text_box(10, 84, 220, &FONT_S, b, C_WHITE, 0);
    hexs(b, c->dbg);
    draw_text_box(10, 102, 220, &FONT_S, b, C_WHITE, 0);
    hexs(b, c->rets);
    draw_text_box(10, 120, 220, &FONT_S, b, C_WHITE, 0);
    t0 = fm1_ticks();
    while ((uint32_t)(fm1_ticks() - t0) < 4000u * 1000u * FM1_TICKS_PER_US)
        ;
    fm1_reboot();
}

static void enter_uboot(const char *why)
{
    fm1_audio_stop();
    lcd_fill(0, 0, 240, 240, C_BLACK);
    draw_text_box(0, 110, 240, &FONT_S, why, C_WHITE, 1);
    fm1_delay_ms(20);
    usb_detach();
    fm1_delay_ms(30);
    bootguard.pending = 0;                          /* intentional reset: not a failed boot */
    fm1_enter_uboot();
}

/* SAFE MODE: it crashed (or hung) twice while starting. Nothing that makes sound runs: no audio,
 * no engine, no UI; USB is on, so the web installer (FoMni, or the stock firmware) and M-UPGRADE can
 * reach it. PLAY tries again. The chip's own update mode stays the last resort (fm1_cstart). */
static void safe_main(void)
{
    char b[24];
    uint32_t t0, play;
    lcd_fill(0, 0, 240, 240, C_BLACK);
    draw_text_box(0, 18, 240, &FONT_B, "SAFE MODE", C_HI, 1);
    draw_text_box(0, 52, 240, &FONT_S, "IT CRASHED TWICE", C_WHITE, 1);
    draw_text_box(0, 72, 240, &FONT_S, "WHILE STARTING.", C_WHITE, 1);
    draw_text_box(0, 102, 240, &FONT_S, "NO SOUND. USB IS ON:", C_WHITE, 1);
    draw_text_box(0, 122, 240, &FONT_S, "REINSTALL FROM THE", C_WHITE, 1);
    draw_text_box(0, 142, 240, &FONT_S, "WEB INSTALLER.", C_WHITE, 1);
    draw_text_box(0, 172, 240, &FONT_S, "PLAY: TRY AGAIN", C_HI, 1);
    if (fm1_crash.magic == FM1_CRASH_MAGIC) {
        b[0] = 'P';
        b[1] = 'C';
        b[2] = ' ';
        hexs(b + 3, fm1_crash.pc);
        draw_text_box(0, 208, 240, &FONT_S, b, C_GRAY, 1);
    }
    fm1_input_init();
    panel_init();
    usb_start();
    fm1_timer5_start(isr_timer5, 1);
    fm1_guard_lock_top();
    fm1_irq_enable_all();
    play = 1u << panel.btn[B_PLAY];
    t0 = fm1_ms;
    for (;;) {
        fm1_wdt_feed();
        usb_retry(fm1_ms);
        if (bootguard.pending && fm1_ms - t0 > 10000u)
            bootguard.pending = 0;                  /* safe mode itself is up: not another failed boot */
        if ((fm1_in.buttons & play) && fm1_ms - t0 > 500u) {
            bootguard.failed = 0;                   /* try again, from scratch */
            bootguard.pending = 0;
            draw_text_box(0, 172, 240, &FONT_S, "STARTING...", C_HI, 1);
            usb_detach();
            fm1_delay_ms(30);
            fm1_reboot();
        }
        ota_service();
        if (usb.ota_req) {
            usb.ota_req = 0;
            ota_session();                          /* an install commits and resets; else back here (whatever
                                                     * the flash: ota.c checks every write, commits only on success) */
        }
        if (usb.uboot_req)
            enter_uboot("UBOOT (USB)");
    }
}

/* the update handshake, and the audio's load for tools/fm1_cpu.py: cmd 0x7E (an empty M-UPGRADE-framed
 * message) answers eight words: the smoothed load (x256), the longest render and its budget (us), late
 * halves, halves, timer IRQs nested in the render, boots, the last render (us). Read-only.
 * BACKUP / RESTORE (v0.2, tools/fm1_install.py --backup / --restore, and before every install): the stored
 * objects (the sound and bank A, the panel calibration, banks B and C) as they are on the flash.
 *   0x70 [obj, off lo, off hi]           -> 0x70 [obj, off lo, off hi, len lo, len hi, up to 24 bytes]
 *                                           (off 0 reads the object afresh; len 0: none stored)
 *   0x71 [obj, off lo, off hi, bytes...] -> 0x71 [obj, off lo, off hi, 0 ok / 1 refused]   (into a buffer)
 *   0x72 [obj, len lo, len hi]           -> 0x72 [obj, 0 written / 1 refused]   (the buffer to the flash)
 *   0x73 []                              -> restart (the restored objects load as at power-on)
 * THE SAFE RESTORE (v0.3, Evan 2026-10-30; storage.c): 0x72 writes an object at once, so a cut between two left a
 * mix. Now each object goes through 0x71 into the buffer, then is staged (nothing changes yet), then the FM-1 asks:
 *   0x74 [obj, len lo, len hi, crc32 LE x4] -> 0x74 [obj, 0 staged / 1 refused / 2 CRC wrong / 3 flash]
 *                                           (the buffer's first len bytes, checked against the file's CRC-32, into
 *                                           the object's spare copy without its header, read back: fm1-base's
 *                                           rs_stage, restore_core.c; len 0: the backup hasn't it, it's emptied;
 *                                           from the first, saves wait)
 *   0x75 [mask]                          -> 0x75 [0xFF asking], then, answered: 0x75 [0 restored / 1 no / 2 failed]
 *                                           (mask: every object of the backup, all staged; RESTORE FROM USB? on the
 *                                           screen, SEL yes, HOME no, a minute without either no; yes, fm1-base's
 *                                           rs_commit: the set changes whole or not at all; then it restarts)
 * A restore staged and not asked for in a minute is dropped (the saves go on). */
#define bk_buf bu_buf                                /* one object's buffer: the restore core's (restore_core.c) */
static int bk_n;
static uint32_t rx_staged, rx_t, rx_restart;       /* the restore: the objects staged (bu_objs' order), when (ms); the
                                                    * restart due */
static uint8_t rx_asking;
static void rx_drop(void)                           /* nothing restored: the staged copies stay headerless (unseen) */
{
    rx_staged = 0;
    rx_asking = 0;
    st_hold = 0;
}
static int rx_index(uint32_t obj)                   /* obj's place in the journal record, -1 none */
{
    uint32_t i;
    for (i = 0; i < BU_NOBJ; i++)
        if (bu_obj(i) == obj)
            return (int)i;
    return -1;
}
static void rx_run(void)                            /* the main loop: the answer, the minute, the restart */
{
    if (rx_restart && fm1_ms >= rx_restart) {
        bootguard.pending = 0;                      /* intentional restart (a restore just after an install, inside
                                                     * the first 30 s, had counted as a failed start: one core) */
        fm1_reboot();
    } else if (rx_asking) {
        int a = ui_restore_answer();
        if (a) {
            uint8_t r = 1;
            if (a == 1) {
                int rc = rs_commit();               /* fm1-base's: the record, the headers, the record erased */
                r = rc ? 2 : 0;
                ui_restore_said(!rc);
            } else {
                ui_restore_said(-1);
            }
            ota_send_msg(0x75, &r, 1u);
            if (!r || r == 2) {
                rx_asking = 0;
                rx_restart = fm1_ms + 2500u;        /* restored (or the headers half there: the record finishes them
                                                     * at power-on: RS_E_COMMIT), then the flash's sound loads; saves
                                                     * wait */
            } else {
                rx_drop();
            }
        }
    } else if (rx_staged && fm1_ms - rx_t > 60000u) {
        rx_drop();
    }
}
static void backup_cmd(uint32_t cmd, const uint8_t *b, uint32_t n)
{
    uint8_t r[29];
    uint32_t obj = n ? b[0] : 0xFFu, off = n >= 3u ? b[1] | (uint32_t)b[2] << 8 : 0u, k;
    r[0] = (uint8_t)obj;
    r[1] = (uint8_t)off;
    r[2] = (uint8_t)(off >> 8);
    if (cmd == 0x70u && n >= 3u && obj < OBJ_NOBJ) {
        if (off == 0u)
            bk_n = plat_store_load(obj, bk_buf, sizeof bk_buf);
        r[3] = (uint8_t)(bk_n > 0 ? bk_n : 0);
        r[4] = (uint8_t)((bk_n > 0 ? bk_n : 0) >> 8);
        for (k = 0; k < 24u && (int)(off + k) < bk_n; k++)
            r[5 + k] = bk_buf[off + k];
        ota_send_msg(0x70, r, 5u + k);
    } else if (cmd == 0x71u && n >= 3u) {
        int ok = obj < OBJ_NOBJ && off + (n - 3u) <= sizeof bk_buf;
        for (k = 0; ok && k < n - 3u; k++)
            bk_buf[off + k] = b[3 + k];
        r[3] = (uint8_t)!ok;
        ota_send_msg(0x71, r, 4u);
    } else if (cmd == 0x72u && n >= 3u) {
        int ok = obj < OBJ_NOBJ && off >= 8u && off <= sizeof bk_buf && plat_store_save(obj, bk_buf, off) == 0;
        r[1] = (uint8_t)!ok;
        ota_send_msg(0x72, r, 2u);
    } else if (cmd == 0x74u && n >= 7u) {         /* stage the buffer as obj (fm1-base's rs_stage) */
        uint32_t len = off, crc = b[3] | (uint32_t)b[4] << 8 | (uint32_t)b[5] << 16 | (uint32_t)b[6] << 24;
        int i = rx_index(obj);
        uint8_t code = 0;
        if (i < 0 || len > sizeof bk_buf || rx_asking || rx_restart)
            code = 1;
        else if (bu_crc(0, bk_buf, len) != crc)
            code = 2;
        if (!code) {
            rs_ent_t *e = &rs_rec.e[i];
            if (!rx_staged)
                st_hold = 1;                        /* a restore begins: no saves (they'd take the staged copies) */
            e->obj = (uint16_t)obj;
            e->len = len;
            e->crc = crc;
            if (rs_stage(e))
                code = 3;
            else
                rx_staged |= 1u << i;
            rx_t = fm1_ms;
        }
        r[1] = code;
        ota_send_msg(0x74, r, 2u);
    } else if (cmd == 0x75u && n >= 1u) {          /* ask: every object staged (a backup's missing one as empty) */
        uint8_t code = 0xFFu;
        uint32_t i, mask = 0;
        for (i = 0; i < BU_NOBJ; i++)
            mask |= 1u << bu_obj(i);
        if (rx_staged != (1u << BU_NOBJ) - 1u || b[0] != mask || rx_asking || rx_restart)
            code = 2;
        ota_send_msg(0x75, &code, 1u);
        if (code == 0xFFu) {
            rx_asking = 1;
            ui_restore_ask();
        }
    } else if (cmd == 0x73u) {
        fm1_delay_ms(50);                           /* the reply to the last commit out first */
        bootguard.pending = 0;                      /* intentional restart: not a failed start */
        fm1_reboot();
    }
}

#if !OM_CPU2
#define FM1_CPU1_USTACK_BYTES 0u           /* (no second core: query 0x76 says 0) */
#endif
/* CPU0's stacks marked at power-on, so query 0x76 reads how deep each has gone (app.ld sizes them from the build's
 * static worst, tools/stack_depth.py: this is the device's word on it). The main stack below this frame, less a
 * 256-byte gap; the interrupt stack whole (nothing runs on it before the interrupts are on). stack_mark must stay a
 * leaf (no calls, its own frame inside the gap): it writes the marks below its caller's frame, so a call from here
 * would mark over its own stack. The depth 0x76 reads is a lower bound: a frame that reserves space it never writes
 * leaves its marks, and so does a word that happens to hold the mark. */
extern char _ustack_top[];       /* (the others: fm1_guard.h) */
#define STACK_MARK 0x5AC3A55Cu
static void stack_mark(uint32_t *top)
{
    uint32_t *p;
    for (p = (uint32_t *)(uintptr_t)_ustack_lo; p < top - 64; p++)
        *p = STACK_MARK;
    for (p = (uint32_t *)(uintptr_t)_sstack_lo; p < (uint32_t *)(uintptr_t)_sstack_top; p++)
        *p = STACK_MARK;
}

static uint32_t stack_used(const char *lo, const char *top)   /* bytes from the top to the deepest unmarked word */
{
    const uint32_t *p = (const uint32_t *)(uintptr_t)lo, *t = (const uint32_t *)(uintptr_t)top;
    while (p < t && *p == STACK_MARK)
        p++;
    return (uint32_t)((t - p) * 4);
}


static void dbg_service(void)
{
    uint32_t d = ota_take();
    if (d >= 7u && ota_dec[2] >= 0x70 && ota_dec[2] <= 0x75) {
        backup_cmd(ota_dec[2], ota_dec + 6, d - 7u);
    } else if (d == 7u && ota_dec[2] == 0x11) {
        ota_reply_identity();
    } else if (d == 7u && ota_dec[2] == 0x7C) {     /* the MIDI clock in (v0.3, step 3): ui_clock_stats */
        uint32_t w[8];
        uint8_t b[32];
        uint32_t i;
        ui_clock_stats(w);
        for (i = 0; i < 32u; i++)
            b[i] = (uint8_t)(w[i / 4u] >> (8u * (i % 4u)));
        ota_send_msg(0x7C, b, sizeof b);
    } else if (d == 7u && ota_dec[2] == 0x7E) {
        const uint32_t w[8] = {om_dbg.cpu_q8, om_dbg.max_us, HALF_FRAMES * 1000000u / FS, om_dbg.late,
                               om_dbg.halves, om_dbg.nested, om_dbg.boots, om_dbg.last_us};
        uint8_t b[32];
        uint32_t i;
        for (i = 0; i < 32u; i++)
            b[i] = (uint8_t)(w[i / 4u] >> (8u * (i % 4u)));
        ota_send_msg(0x7E, b, sizeof b);
    } else if (d == 7u && ota_dec[2] == 0x78) {     /* the main loop beside the audio (ui_rate): the screen's frames,
                                                     * the loop's passes, their longest gaps since power-on and since the
                                                     * last query (those two cleared), the time (ms) */
        const uint32_t w[8] = {ui_rate.frames, ui_rate.passes, ui_rate.frame_max_ms, ui_rate.frame_win_ms,
                               ui_rate.pass_max_us, ui_rate.pass_win_us, fm1_ms, 0};
        uint8_t b[32];
        uint32_t i;
        ui_rate.frame_win_ms = ui_rate.pass_win_us = 0;
        for (i = 0; i < 32u; i++)
            b[i] = (uint8_t)(w[i / 4u] >> (8u * (i % 4u)));
        ota_send_msg(0x78, b, sizeof b);
    } else if (d == 7u && ota_dec[2] == 0x76) {     /* the stacks, for tools/fm1_cpu.py --cores: CPU0's main and
                                                     * interrupt stacks, how deep each has gone since power-on and its
                                                     * size; the second core's jobs' stack size (its depth: 0x7A) */
        const uint32_t w[8] = {stack_used(_ustack_lo, _ustack_top), (uint32_t)(_ustack_top - _ustack_lo),
                               stack_used(_sstack_lo, _sstack_top), (uint32_t)(_sstack_top - _sstack_lo),
                               FM1_CPU1_USTACK_BYTES, 0, 0, 0};
        uint8_t b[32];
        uint32_t i;
        for (i = 0; i < 32u; i++)
            b[i] = (uint8_t)(w[i / 4u] >> (8u * (i % 4u)));
        ota_send_msg(0x76, b, sizeof b);
    }
#if OM_CPU2
    else if (d == 8u && ota_dec[2] == 0x79) {       /* the second core's tests (above): 0 off, 1 the soak, 2-5 a failure */
        if (ota_dec[6] <= C2_NAN)
            c2.mode = ota_dec[6];
        ota_send_msg(0x79, ota_dec + 6, 1u);
    } else if (d == 7u && ota_dec[2] == 0x77) {     /* the first core's wait for CPU1, for tools/fm1_cpu.py: its
                                                     * smoothed share (x256), the last block's and the longest (us),
                                                     * the load at the same moment (x256) */
        const uint32_t w[8] = {c2.wait_q8, c2.wait_last_us, c2.wait_max_us, om_dbg.cpu_q8, 0, 0, 0, 0};
        uint8_t b[32];
        uint32_t i;
        for (i = 0; i < 32u; i++)
            b[i] = (uint8_t)(w[i / 4u] >> (8u * (i % 4u)));
        ota_send_msg(0x77, b, sizeof b);
    } else if (d == 7u && (ota_dec[2] == 0x7B || ota_dec[2] == 0x7A)) {   /* its report: 0x7B and 0x7A, 8 words each */
        uint32_t w[8], i;
        uint8_t b[32];
        if (ota_dec[2] == 0x7B) {
            uint32_t f = irq_save();
            fm1_cpu1_check();                       /* (a misread or fault while idle: retired now, so reported) */
            irq_restore(f);
            w[0] = c2.two, w[1] = fm1_cpu1_on, w[2] = fm1_cpu1_gave_up, w[3] = fm1_cpu1_mb.jobs;
            w[4] = fm1_cpu1_mb.rejected, w[5] = fm1_cpu1_fault.count, w[6] = c2_job.bad, w[7] = c2.off_ms;
        } else {
            w[0] = c2_job.max_us, w[1] = c2_job.last_us, w[2] = c2_job.passes, w[3] = c2.wait_max_us | fl_refused << 16;
            w[4] = c2.two ? fm1_cpu1_stack_used() : 0u, w[5] = c2.rails_boot | c2.bad_echo << 16;
            w[6] = fm1_vdc14() << 8 | fm1_sysvdd(), w[7] = fm1_ms;
        }
        for (i = 0; i < 32u; i++)
            b[i] = (uint8_t)(w[i / 4u] >> (8u * (i % 4u)));
        ota_send_msg(ota_dec[2], b, sizeof b);
    }
#endif
}

/* black from power-on until the UI's own animation, which fades in from black (FoMni's splash was here) */
static void splash(void)
{
    lcd_fill(0, 0, 240, 240, C_BLACK);
    lcd_sync();
}

static void fm1_main(void)
{
    int32_t knob = 512 * 16;
    uint32_t last_frame = 0;
    {
        uint32_t f = irq_save();
        flash_ok = (uint8_t)fl_id_ok(FL_FAR(fl_jedec_ram)());   /* a known 1 MiB part, else RAM only */
        irq_restore(f);
        if (flash_ok) {
            rs_boot();                              /* a restore's commit cut short by a power loss: finished (before
                                                     * the cleanup, as fm1-base's) */
            ota_boot_cleanup();
        }
    }

    lcd_init();
    palette_set(1);
    splash();
    if (om_dbg.magic != DBG_MAGIC) {
        memset(&om_dbg, 0, sizeof om_dbg);
        om_dbg.magic = DBG_MAGIC;
    }
    if (safe_mode)
        safe_main();                                /* never returns */
    if (fm1_crash.magic == FM1_CRASH_MAGIC && fm1_crash.count != om_dbg.crash_seen) {
        char b[16];                                 /* a crash since the last boot: say so, a moment */
        om_dbg.crash_seen = fm1_crash.count;
        b[0] = 'P';
        b[1] = 'C';
        b[2] = ' ';
        hexs(b + 3, fm1_crash.pc);
        draw_text_box(0, 176, 240, &FONT_S, "RESTARTED AFTER A CRASH", RGB(255, 80, 60), 1);
        draw_text_box(0, 196, 240, &FONT_S, b, C_GRAY, 1);
        fm1_wdt_feed();
        fm1_delay_ms(2500);
        fm1_wdt_feed();
    }
    om_dbg.boots++;
    om_dbg.max_us = 0;
    fm1_input_init();
    fm1_adc_init();
    panel_init();
    led_pos_init();
    plat_pressure_init();                           /* the scan tick owns the converter from here */
    dr_init();
    project_load();                                 /* defaults when nothing (or another format) is saved */
    project_apply();
#if OM_CPU2
    c2_start();
#else
    dr_st_avail = 0;                                /* one core: no strings (CPU0 can't run them as well) */
#endif
    audio_init();
    usb_start();
#if OM_TRS
    uart_midi_init();                               /* before TIMER5: it read-modify-writes port H too */
#endif
    /* above ALNK0 (3): the key / encoder / LED matrix is scanned one column per tick and must keep
     * its rhythm through a render (X0X's finding: below the audio, turns lost steps and LEDs flickered) */
    fm1_timer5_start(isr_timer5, 4);
    fm1_guard_lock_top();
    fm1_irq_enable_all();
    fm1_delay_ms(30);
    if ((fm1_in.buttons & 3u) == 3u)
        panel_setup();                              /* OCT- + OCT+ held at power-on */
    fm1_delay_ms(400);
    ui_init();

    for (;;) {
        fm1_wdt_feed();
        {
            uint32_t now = fm1_ticks(), g = (now - ui_rate.pass_t) / FM1_TICKS_PER_US;
            if (ui_rate.passes) {
                if (g > ui_rate.pass_max_us)
                    ui_rate.pass_max_us = g;
                if (g > ui_rate.pass_win_us)
                    ui_rate.pass_win_us = g;
            }
            ui_rate.pass_t = now;
            ui_rate.passes++;
        }
        usb_retry(fm1_ms);
        if (fm1_ms > 30000u && bootguard.pending) {     /* a crash or hang in the first 30 s counts */
            bootguard.pending = 0;
            bootguard.failed = 0;
        }
        {
            int32_t a = fm1_an.master;              /* sampled by the scan tick (it owns the converter) */
            {
                uint32_t k10;
                knob += (a * 16 - knob) / 8;
                k10 = (uint32_t)(knob / 16);
                /* a volume (square law) over the first 4/5 of the turn up to the engine's clean top (3277),
                 * then the drive in a straight line to 4096: the overdrive starts at 4/5 of the travel, as
                 * the README says (a square all the way put it at ~90 %). web/emu/index.html does the same. */
                master_q12 = k10 < 819u ? 3277u * k10 * k10 / (819u * 819u) : 3277u + (k10 - 819u) * 819u / 204u;
            }
        }
        plat_pressure_poll();
        {   /* OCT- + OCT+ held 5 s: update mode (Felucca's, unchanged) */
            static uint32_t t0, shown;
            uint32_t both = (1u << panel.btn[B_OCTDN]) | (1u << panel.btn[B_OCTUP]);
            if ((fm1_in.buttons & both) != both) {
                if (shown)
                    ui_say("UPDATE MODE", "CANCELLED");
                shown = 0;
                t0 = fm1_ms;
            } else if (fm1_ms - t0 > 2000u && fm1_ms - t0 <= 5000u) {
                uint32_t left = (5000u - (fm1_ms - t0) + 999u) / 1000u;
                if (left != shown) {
                    char d[4] = {(char)('0' + left), '.', '.', 0};
                    ui_say("UPDATE MODE IN", d);
                    shown = left;
                }
            } else if (fm1_ms - t0 > 5000u) {
                enter_uboot("UBOOT");
            }
        }
        {   /* a screen reader's SysEx (announce.c), before the updater and the backup look */
            const uint8_t *p;
            uint32_t n;
            if (ota_frame_get(&p, &n) && ann_frame(p, n, fm1_ms))
                ota_frame_done();
        }
        dbg_service();                              /* M-UPGRADE handshake, the load (other SysEx is dropped) */
        rx_run();
        if (usb.ota_req) {
            usb.ota_req = 0;
            dr_play(0);
            dr_panic();
            ota_session();                          /* returns only if nothing was committed; an unknown flash
                                                     * too, so an FM-1 can always leave (ota.c checks every write) */
            ui_init();
        }
        if (usb.uboot_req)
            enter_uboot("UBOOT (USB)");
#if OM_CDC
        cdc_task();
#endif
        if (fm1_ms - last_frame >= 16u) {           /* ~60 frames/s at most; input in between */
            if (ui_rate.frames++) {                 /* (om_dbg's count lives on through a soft restart) */
                uint32_t g = fm1_ms - last_frame;
                if (g > ui_rate.frame_max_ms)
                    ui_rate.frame_max_ms = g;
                if (g > ui_rate.frame_win_ms)
                    ui_rate.frame_win_ms = g;
            }
            last_frame = fm1_ms;
            om_dbg.ui_frames++;
            ui_frame();
        } else {
            ui_input_only();
        }
    }
}

void fm1_cstart(void)
{
    uint32_t *s, *d, p3, src, wdt, rails, tries;
    volatile uint32_t here = 0;
    stack_mark((uint32_t *)(uintptr_t)&here);
    fm1_cpu1_stop();                                /* a reset that left the second core running: held first */
    fm1_time_init();
    fm1_reset_reason();
    p3 = fm1_boot.p3_rst;
    src = fm1_boot.rst_src;
    wdt = fm1_boot.wdt_con;
    fm1_wdt_arm(0x0D);
    rails = fm1_vdc14() << 8 | fm1_sysvdd();        /* as the boot loader left them */
    for (tries = 0; OM_RAILS && tries < 3u && !(fm1_vdc14() == 7u && fm1_sysvdd() == 15u); tries++) {
        fm1_vdc14_raise(7);                         /* M-VAVE's own supplies, before anything loads them: 1.60 V, */
        fm1_sysvdd_raise(15);                       /* then 1.38 V (fm1_sys.h; fm1-base, X0X 1.0.9 and Saadet do the same) */
    }
    if (bootguard.magic != BOOTGUARD_MAGIC) {
        bootguard.magic = BOOTGUARD_MAGIC;
        bootguard.failed = 0;
        bootguard.pending = 0;
    }
    if (bootguard.pending)
        bootguard.failed++;
    bootguard.pending = 1;
    if (bootguard.failed >= 4u) {                   /* safe mode failed too: the chip's own update mode */
        bootguard.failed = 0;
        bootguard.pending = 0;
        fm1_enter_uboot();
    }
    p3 |= (bootguard.failed >= 2u) << 8;            /* two failed boots: safe mode (kept past the .bss clear) */
    fm1_irq_init();
    for (d = _bss_start; d < _bss_end; d++)
        *d = 0;
    for (d = _spare_start; d < _spare_end; d++)     /* (NOINIT's spare room: zeroed as .bss, the records kept) */
        *d = 0;
    for (d = _pool_start; d < _pool_end; d++)
        *d = 0;
    for (s = _data_load, d = _data_start; d < _data_end; s++, d++)
        *d = *s;
    for (s = _rt_load, d = _rt_start; d < _rt_end; s++, d++)
        *d = *s;
    fm1_mailbox_clear();
    fm1_guard_enable(FM1_GUARD_STACK | FM1_GUARD_WRITE | FM1_GUARD_BUS | FM1_GUARD_PC);
    safe_mode = (uint8_t)(p3 >> 8);
    fm1_boot.p3_rst = (uint8_t)p3;
    fm1_boot.rst_src = src;
    fm1_boot.wdt_con = (uint8_t)wdt;
#if OM_CPU2
    c2.rails_boot = rails;                          /* (after the .bss clear) */
#else
    (void)rails;
#endif
    fm1_main();
    for (;;)
        ;
}
