/* Skiff 3DS port: shell glue. Skiff keeps SLOOP's panel (panel.btn/enc/dir) and song (sel, master, battery);
 * its screens are its own (Felucca 1.2's anti-aliased UI), so the display as a touch screen uses the generic map
 * (title band = SELECT / ALGORITHM, four columns = KNOB 1..4). LEDs: fm1_led / fm1_led_dim / breath / mid, as the
 * kit reads them.
 * SPDX-License-Identifier: GPL-3.0-only */
int fel_panel_btn(int label) { return (label < 0 || label >= NB) ? -1 : panel.btn[label]; }
int fel_enc_role(int role) { return (role < 0 || role >= NE) ? -1 : panel.enc[role]; }
int fel_enc_dir(int role) { return (role < 0 || role >= NE) ? 1 : panel.dir[role]; }
void fel_set_master(uint16_t q12) { song.master_q12 = q12 > 4096u ? 4096u : q12; }
void fel_set_batt(int raw) { if (raw > 0) song.batt_raw = raw; }
int fel_sel_track(void) { return (int)song.sel; }
int fel_track_color(void) { return (int)(song.sel & 3u); }

/* SELECT + START: the settings and the music to the flash image now (a 3DS can be closed at any moment; the FM-1
 * would wait for an idle moment) */
void fel_save_now(void)
{
    fel_lock();
    settings_save();
#if FELUCCA_FLASH
    if (flash_ok) {
        project_capture(&proj_scratch);
        proj_wire_gen++;
        if (proj_pack2(&proj_wire, &proj_scratch, PROJ_SKF))   /* as Skiff's autosave (project.c autosave_poll) */
            st_save(OBJ_AUTOSAVE, &proj_wire, PROJ_SKF->size);
    }
#endif
    fel_unlock();
}

int fel_display_zone(int lx, int ly, int *arg) { return fel_generic_zone(lx, ly, arg); }
int fel_display_key(int lx, int ly) { return fel_generic_key(lx, ly); }
