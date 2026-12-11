/* felucca-3ds-kit: the interface between the 3DS shell (shell/fel_shell.c,
 * the reference SLOOP 3DS frontend generalised) and the firmware side (the
 * generated unity file). The shell never sees firmware internals.
 *
 * Implemented by: core/fel_core.inc   (flash, display, input, LEDs, lock, the
 *                                      generic display-touch map)
 *                 the boot file       (fel_init, fel_frame, fel_splash_done,
 *                                      fel_render_audio)
 *                 the glue file       (panel tables, master, battery, save,
 *                                      optionally the firmware's own touch map)
 *                 shell               (fel_trace)
 */
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* the FM-1 panel's button labels (every Felucca fork keeps this order) */
enum { FB_FX, FB_SEL, FB_ENV, FB_LFO, FB_EDIT, FB_GLO, FB_HOME, FB_SAVE, FB_ARP, FB_SEQ,
       FB_PLAY, FB_REC, FB_OCTDN, FB_OCTUP, FB_N };
/* encoder roles, as panel.c: SELECT ALGORITHM PRESETS KNOB1..4 */
enum { FE_SELECT, FE_ALGO, FE_PRESET, FE_K1, FE_K2, FE_K3, FE_K4, FE_N };
/* the shell's knobs (the 7 encoders + the MASTER pot) */
enum { FK_SELECT, FK_ALGO, FK_PRESETS, FK_K1, FK_K2, FK_K3, FK_K4, FK_MASTER, FK_N };
/* what a touch on the display (swapped mode) works */
enum { FEL_DZ_NONE, FEL_DZ_KNOB, FEL_DZ_KEY, FEL_DZ_TRACK, FEL_DZ_BTN };

void fel_trace(const char *msg);           /* shell: <FEL_SD_DIR>/boot.log */

/* boot file */
void fel_init(void);                       /* power-on, in the fork's fm1_main order */
void fel_frame(void);                      /* one main-loop pass (~60 Hz) */
void fel_splash_done(void);                /* after the logo's moment: clear, force a redraw */
void fel_render_audio(int16_t *pcm, uint32_t frames);   /* FS stereo s16, frames % 32 == 0 */

/* core */
int fel_sample_rate(void);
void fel_flash_sync(void);                 /* dirty 4 KiB sectors -> SD */
const uint16_t *fel_display_fb(void);      /* 240 x 240, FM-1 wire order (byte-swapped RGB565) */
int fel_display_take_dirty(void);
void fel_set_input(uint32_t buttons, uint32_t notes);   /* matrix button bits, note bits */
void fel_enc_add(int enc, int steps);      /* matrix encoder id */
int fel_led(int id);                       /* matrix key id: 2 lit, 1 dim / backlight, 0 off */
int fel_display_zone(int lx, int ly, int *arg);   /* FEL_DZ_*; lx, ly in LCD pixels */
int fel_display_key(int lx, int ly);       /* a held FEL_DZ_KEY touch sliding: note bit, or -1 */

/* glue */
int fel_panel_btn(int label);              /* matrix button id of FB_* label */
int fel_enc_role(int role);                /* matrix encoder id of FE_* role */
int fel_enc_dir(int role);                 /* +1 / -1: clockwise is + */
void fel_set_master(uint16_t q12);         /* 0..4096 */
void fel_set_batt(int raw);                /* the FM-1 battery divider reading (~520..600) */
int fel_sel_track(void);                   /* the selected track / layer */
int fel_track_color(void);                 /* 0..3: the key-LED colour (SLOOP's track colours) */
void fel_save_now(void);                   /* everything in RAM to the flash image (quit) */

extern volatile uint32_t fel_quit_req;
#ifdef __cplusplus
}
#endif
