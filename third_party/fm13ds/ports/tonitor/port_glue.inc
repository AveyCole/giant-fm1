/* Tonitor 3DS port: shell glue -- six layers (ui.sel), the panel tables in
 * ui.c (PANEL_BTN, PANEL_ENC; its encoders count + clockwise, so dir is +1),
 * MASTER into master_q12 (layers.c), the battery into batt_raw (ui.c). Its
 * knobs (fm1_enc_take) and LEDs (fm1_led_key) already go through the HAL.
 * SPDX-License-Identifier: GPL-3.0-only */
int fel_panel_btn(int label) { return (label < 0 || label >= NB) ? -1 : PANEL_BTN[label]; }
int fel_enc_role(int role) { return (role < 0 || role >= NE) ? -1 : PANEL_ENC[role]; }
int fel_enc_dir(int role) { (void)role; return 1; }
void fel_set_master(uint16_t q12) { master_q12 = q12 > 4096u ? 4096 : (int32_t)q12; }
void fel_set_batt(int raw) { if (raw > 0) batt_raw = raw; }
int fel_sel_track(void) { return (int)ui.sel; }
int fel_track_color(void) { return (int)(ui.sel & 3u); }
void fel_save_now(void) {}                       /* sessions are saved on SAVE, into the flash image */

/* Tonitor's screens differ from SLOOP's: the generic map. */
int fel_display_zone(int lx, int ly, int *arg) { return fel_generic_zone(lx, ly, arg); }
int fel_display_key(int lx, int ly) { return fel_generic_key(lx, ly); }
