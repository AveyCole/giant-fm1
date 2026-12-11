/* felucca-3ds-kit: default glue -- SLOOP-family firmwares (song, trk[],
 * panel.btn/enc/dir, the ui / layer / drum-page model). From the reference
 * SLOOP 3DS port (frontend.inc), including its map of the display as a touch
 * screen (swapped mode), which reads SLOOP's own screen dispatch.
 *
 * A fork with a different data model copies this to its port folder as
 * port_glue.inc, adapts it, and sets FEL_GLUE := port_glue.inc.
 *
 * SPDX-License-Identifier: GPL-3.0-only
 * Derived from the SLOOP 3DS port, GPL-3.0-only.
 */
int fel_panel_btn(int label) { return (label < 0 || label >= NB) ? -1 : panel.btn[label]; }
int fel_enc_role(int role) { return (role < 0 || role >= NE) ? -1 : panel.enc[role]; }
int fel_enc_dir(int role) { return (role < 0 || role >= NE) ? 1 : panel.dir[role]; }
void fel_set_master(uint16_t q12) { song.master_q12 = q12 > 4096u ? 4096u : q12; }
void fel_set_batt(int raw) { if (raw > 0) song.batt_raw = raw; }
int fel_sel_track(void) { return (int)song.sel; }
int fel_track_color(void) { return (int)(song.sel & 3u); }

/* everything in RAM to the flash image (the FM-1 saves on idle; a 3DS can be closed at any moment) */
void fel_save_now(void)
{
    fel_lock();
#if FELUCCA_ARRANGER
    persist_flush_now();
#endif
    if (flash_ok) {
        proj_capture(&autosave_buf);
        if (autosave_buf.sum != autosave_hash && st_save(OBJ_AUTOSAVE, &autosave_buf, sizeof autosave_buf) == 0)
            autosave_hash = autosave_buf.sum;
    }
    fel_unlock();
}

/* ---- the display as a touch screen: what SLOOP is showing, from its own
 * screen dispatch (ui_draw.c ui_draw) and drawing geometry (240 x 240):
 *   pages   header 0..20 | columns 20..78 = KNOB 1..4 | graph 78..202 (2 x 2 big values) | foot 202..240
 *   layers  title 0..40 | 4 x 4 tiles at 40 + 36 r, 2 + 60 c = white keys 1..16 (FX: black keys above) | dials 184..240
 *   TRACKS  rows at 40 + 36 i = tracks 1..4 | dials
 *   DRUMS   GRID: 16 step columns = the keys | KIT / SOUND: 4 x 4 pads = keys | dials
 *   SONG    4 x 4 tiles = keys;  MENU: drag = SELECT;  visualiser: tap = HOME */
enum { SCR_PAGE, SCR_LAYER, SCR_REC, SCR_SONG, SCR_MENU, SCR_VIS, SCR_TRACKS, SCR_DRUM };
static const uint8_t FEL_WHITE_NOTE[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
static int fel_dz_screen;

static int scr_now(void)
{
    if (!ui.menu && (ui.layer != LY_PLAY || ui.hold_kind)) return SCR_LAYER;
    if ((rec_wait || ft_on) && !ui.menu && !on_song_page()) return SCR_REC;
    if (!ui.menu && on_song_page()) return SCR_SONG;
    if (ui.menu) return SCR_MENU;
    if (vis_shown()) return SCR_VIS;
    if (!ui.home && cur_page()->scope == SC_TRK) return SCR_TRACKS;
    if (on_drum_page()) return SCR_DRUM;
    return SCR_PAGE;
}
static int tile_key(int lx, int ly)
{
    int r = (ly - 40) / 36, c = (lx - 2) / 60;
    if (ly < 40 || r > 3 || lx < 0 || c > 3) return -1;
    return FEL_WHITE_NOTE[r * 4 + c];
}
static int punch_key_at(int lx, int ly)
{
    int r = (ly - 40) / 36, j;
    if (ly < 40 || r > 3) return -1;
    if ((ly - 40) % 36 < 18)
        for (j = 0; j < (int)(PUNCH_NFX - 16u); j++) {
            int w = punch_key(PUNCH_BLACK[j] - 1u), x;
            if (w / 4 != r) continue;
            x = w % 4 < 3 ? 60 * (w % 4 + 1) - PT_BW / 2 : 238 - PT_BW;
            if (lx >= x && lx < x + PT_BW) return PUNCH_BLACK[j];
        }
    return tile_key(lx, ly);
}
static int page_big_values(void)
{
    int c;
    for (c = 0; c < 4; c++)
        if (ui.big_l[c][0]) return 1;
    return 0;
}

int fel_display_zone(int lx, int ly, int *arg)
{
    int col = lx < 0 ? 0 : lx >= 240 ? 3 : lx / 60, k;
    fel_dz_screen = scr_now();
    switch (fel_dz_screen) {
    case SCR_VIS: *arg = FB_HOME; return FEL_DZ_BTN;
    case SCR_MENU: *arg = ly >= 184 ? FK_K1 + col : FK_SELECT; return FEL_DZ_KNOB;
    case SCR_PAGE:
        if (ly < 20) *arg = lx < 120 ? FK_SELECT : FK_ALGO;
        else if (ly < 78) *arg = FK_K1 + col;
        else if (ly < 202) *arg = page_big_values() ? FK_K1 + (lx >= 120) + 2 * (ly >= 140) : FK_K1 + col;
        else *arg = lx < 150 ? FK_PRESETS : FK_SELECT;
        return FEL_DZ_KNOB;
    default: break;
    }
    if (ly >= 184) { *arg = FK_K1 + col; return FEL_DZ_KNOB; }
    if (ly < 40) {
        *arg = fel_dz_screen == SCR_DRUM ? (lx < 190 ? FK_PRESETS : FK_SELECT) :
               fel_dz_screen == SCR_TRACKS ? FK_ALGO : FK_SELECT;
        return FEL_DZ_KNOB;
    }
    switch (fel_dz_screen) {
    case SCR_TRACKS: *arg = (ly - 40) / 36; return FEL_DZ_TRACK;
    case SCR_DRUM:
    case SCR_LAYER:
    case SCR_SONG:
        k = fel_display_key(lx, ly);
        if (k >= 0) { *arg = k; return FEL_DZ_KEY; }
        return FEL_DZ_NONE;
    default: *arg = FK_SELECT; return FEL_DZ_KNOB;   /* REC: what it shows is turned with SELECT */
    }
}

int fel_display_key(int lx, int ly)
{
    if (fel_dz_screen == SCR_DRUM && drum_page == 0) {   /* GRID: the keys are the steps */
        int s = lx * 16 / 240;
        return FEL_WHITE_NOTE[s < 0 ? 0 : s > 15 ? 15 : s];
    }
    if (fel_dz_screen == SCR_LAYER && ui.layer == LY_FX)
        return punch_key_at(lx, ly);
    return tile_key(lx, ly);
}
