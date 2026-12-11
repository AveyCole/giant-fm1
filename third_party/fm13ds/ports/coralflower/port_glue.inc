/* CoralFlower 3DS port: shell glue. CoralFlower keeps SLOOP's panel (panel.btn/enc/dir) and song (sel, master,
 * battery); its screens are its own, so the display as a touch screen uses the generic map (title band = SELECT /
 * ALGORITHM, four columns = KNOB 1..4). LEDs: lit, and faint / dim / dim2 / breath / mid shown as dim.
 * SPDX-License-Identifier: GPL-3.0-only */
int fel_panel_btn(int label) { return (label < 0 || label >= NB) ? -1 : panel.btn[label]; }
int fel_enc_role(int role) { return (role < 0 || role >= NE) ? -1 : panel.enc[role]; }
int fel_enc_dir(int role) { return (role < 0 || role >= NE) ? 1 : panel.dir[role]; }
void fel_set_master(uint16_t q12) { song.master_q12 = q12 > 4096u ? 4096u : q12; }
void fel_set_batt(int raw) { if (raw > 0) song.batt_raw = raw; }
int fel_sel_track(void) { return (int)song.sel; }
int fel_track_color(void) { return (int)(song.sel & 3u); }

/* SELECT + START: what CoralFlower has not written yet, now (a 3DS can be closed at any moment; the FM-1 waits for a
 * quiet moment). The same flushes its backup's LIST runs (cf_backup.c): settings, the keys' sounds, the drum
 * machine, the sequencer's objects that changed. */
void fel_save_now(void)
{
    fel_lock();
    if (flash_ok && !cr_safe && !cfs_restore_lock) {
        settings_save();
        cfps_flush();
        cfk_flush();
        dm_flush();
        if (sq_dirty)
            sq_save_write();
    }
    fel_unlock();
}

int fel_display_zone(int lx, int ly, int *arg) { return fel_generic_zone(lx, ly, arg); }
int fel_display_key(int lx, int ly) { return fel_generic_key(lx, ly); }
