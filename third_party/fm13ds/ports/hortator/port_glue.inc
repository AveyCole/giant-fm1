/* Hortator 3DS port: shell glue for Hortator's data model -- 8 drum tracks
 * (trk[NTRK], song.sel), panel.btn/enc/dir as SLOOP's, and an LED matrix it
 * drives directly, either fm1_led[] or (led_dim_on) the led_dim.c layers:
 * bits 0..7 full, 8..15 mid, 16..23 glow, 24..31 breath, per column.
 * (FEL_PORT_LEDS is set in the Makefile: it must precede kit/core/fel_core.inc.)
 * SPDX-License-Identifier: GPL-3.0-only */
int fel_panel_btn(int label) { return (label < 0 || label >= NB) ? -1 : panel.btn[label]; }
int fel_enc_role(int role) { return (role < 0 || role >= NE) ? -1 : panel.enc[role]; }
int fel_enc_dir(int role) { return (role < 0 || role >= NE) ? 1 : panel.dir[role]; }
void fel_set_master(uint16_t q12) { song.master_q12 = q12 > 4096u ? 4096u : q12; }
void fel_set_batt(int raw) { if (raw > 0) song.batt_raw = raw; }
int fel_sel_track(void) { return (int)song.sel; }
int fel_track_color(void) { return (int)(song.sel & 3u); }
void fel_save_now(void) { fel_lock(); settings_save(); fel_unlock(); }

/* Hortator's screens differ from SLOOP's: the generic map (title band =
 * SELECT / ALGORITHM, four columns = KNOB 1..4). */
int fel_display_zone(int lx, int ly, int *arg) { return fel_generic_zone(lx, ly, arg); }
int fel_display_key(int lx, int ly) { return fel_generic_key(lx, ly); }

int fel_led(int id)
{
    uint32_t r, c, l;
    for (r = 1; r < 5u; r++)
        for (c = 0; c < FM1_NCOL; c++)
            if (FM1_KEYMAP[r][c] == id) {
                if (!led_dim_on)
                    return (fm1_led[c] >> r) & 1u ? 2 : 0;
                l = led_lay[c];
                if ((l >> r) & 1u) return 2;                                  /* full */
                if (((l >> 8 | l >> 16 | l >> 24) >> r) & 1u) return 1;       /* mid / glow / breath */
                return 0;
            }
    return 0;
}
