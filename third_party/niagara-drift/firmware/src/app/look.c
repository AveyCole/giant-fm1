/* SPDX-License-Identifier: GPL-3.0-only */
/* 0.3's new look ("Signal light", the screen spec in ~/niagara-drift-notes and the Figma boards): the header, the
 * picture's frame (the banner, the tip, the SEL tag) and the values row, the same on every page that has moved to
 * it; the pages move one PR at a time (LK_PAGE). Sizes as Evan judged them on the FM-1 (2026-11-01): the page's name
 * 22 bold, knob names 20 (18, 17 when long), values 26 / 21, the banner 19, small words 16-18, everything on its
 * line's baseline. Part of ui.c's unity build (included after the pictures and the values row it replaces) */

/* the bands: the header, the picture, the values row (the values row's place is the same on every page) */
#define LK_BAR_H 28
#define LK_VAL_Y 152
#define LK_VAL_H 88
#define LK_PIC_Y LK_BAR_H
#define LK_PIC_H (LK_VAL_Y - LK_BAR_H)
_Static_assert(240u * LK_PIC_H <= CV_MAX && 240u * LK_VAL_H <= CV_MAX && 240u * LK_BAR_H <= CV_MAX,
               "every band fits the canvas (gfx.c's CV_MAX)");

/* the palette (the spec's tokens; RGB565 on the FM-1, rechecked for contrast after rounding) */
#define LK_BG RGB(7, 6, 11)                  /* the ground */
#define LK_LABEL RGB(143, 138, 156)          /* names, sources: 6.0:1 */
#define LK_WHITE RGB(255, 255, 255)          /* values */
#define LK_INK RGB(242, 238, 248)
#define LK_RULE RGB(30, 28, 38)
#define LK_UNLIT RGB(90, 86, 107)            /* an unlit meter step, as a ring: 3.0:1 */
#define LK_BAND RGB(22, 20, 29)              /* the banner's band, a step above the ground */
#define LK_CORAL RGB(255, 143, 115)          /* the SWELL badge */
#define LK_FX RGB(120, 173, 255)              /* the FX blue (the Delay board's left echoes): freeze */
#define LK_SWELL RGB(255, 169, 146)          /* the Swell page's selected knob: its outline and name */
#define LK_GOLD RGB(255, 208, 74)            /* scenes, Presets, blends, tips */
#define LK_VIOLET RGB(201, 166, 255)         /* the LFO */
#define LK_NEUTRAL RGB(232, 228, 240)        /* the global keys, the system */
#define LK_RED RGB(255, 42, 31)              /* the one caution red */
#define LK_G DR_NGROUPS                       /* a global knob's "drone": the neutral */
static const uint16_t LK_DRONE[DR_NGROUPS + 1] = {RGB(255, 154, 31), RGB(31, 200, 255), RGB(232, 228, 240)};   /* one
                                                                                  * amber, one cyan, the neutral */
static const uint32_t LK_RAMP[DR_NGROUPS + 1][2] = {{0xFF8A1Fu, 0xFFF4D6u}, {0x6F8CFFu, 0xE8FFFBu},
                                                    {0x9A95ABu, 0xE8E4F0u}};
#define LK_PINK 0xFF93D7u                    /* Tone's pink noise (pink, not red: red is caution) */

/* the fonts' roles */
#define LK_F_PAGE FONT_H22                   /* the page's name */
#define LK_F_HALF FONT_T18                   /* its "1/2" */
#define LK_F_TAG FONT_Q17                    /* badges, the sound's key, PLAY's state */
#define LK_F_SOUND FONT_T18                  /* a Preset's name */
#define LK_F_DRONE FONT_T22                  /* I, II */
#define LK_F_SMALL FONT_T18                  /* the interval, a SEL tag's job, the tip's "once" */
#define LK_F_SEL FONT_XS                     /* the word SEL in its box */
#define LK_F_MSG FONT_S                      /* the banner, 19 */
#define LK_B_(f) f##_BASE
#define LK_B(f) LK_B_(f)                     /* a font's baseline from the top of its cell */


static uint16_t lk_mix(uint32_t a, uint32_t b, float t)   /* 0xRRGGBB a -> b */
{
    int r = (int)((float)(a >> 16) + ((float)(b >> 16) - (float)(a >> 16)) * t);
    int g = (int)((float)(a >> 8 & 255u) + ((float)(b >> 8 & 255u) - (float)(a >> 8 & 255u)) * t);
    int bl = (int)((float)(a & 255u) + ((float)(b & 255u) - (float)(a & 255u)) * t);
    return RGB(r, g, bl);
}
static uint16_t lk_ramp(int g, float t) { return lk_mix(LK_RAMP[g][0], LK_RAMP[g][1], t); }
static uint32_t lk_ramp888(int g, float t)   /* the same, 0xRRGGBB (to dim it) */
{
    const uint32_t a = LK_RAMP[g][0], b = LK_RAMP[g][1];
    uint32_t c = 0;
    int sh;
    for (sh = 16; sh >= 0; sh -= 8)
        c |= (uint32_t)((float)(a >> sh & 255u) + ((float)(b >> sh & 255u) - (float)(a >> sh & 255u)) * t) << sh;
    return c;
}

/* a message's color, by who said it (the callers still pass the old palette's): gold the scenes and saves, amber
 * and cyan the drones, violet the LFO and the gestures, the neutral the rest */
static uint16_t lk_msg_col(uint16_t c)
{
    if (c == K_DRONE[0])
        return LK_DRONE[0];
    if (c == K_DRONE[1])
        return LK_DRONE[1];
    if (c == K_LFO || c == RGB(183, 145, 255))
        return LK_VIOLET;
    if (c == K_GOLD)
        return LK_GOLD;
    return LK_NEUTRAL;
}

static int32_t lk_ktext(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t c);
static int32_t lk_ktext_w(const felucca_font_t *f, const char *s);

/* ------------------------------------------------------------ header --- */
/* a page's name in capitals, its number dropped when the header shows its "1/2" ("Setup 1": SETUP) */
static void lk_page_name(int v, char *name)
{
    int i, b;
    for (i = 0; VIEW_NAME[v][i] && i < 19; i++) {
        char c = VIEW_NAME[v][i];
        name[i] = (char)(c >= 'a' && c <= 'z' ? c - 32 : c);
    }
    name[i] = 0;
    for (b = 0; b < (int)NPAGE_BTN; b++)
        if (pg_of(b, v) >= 0 && PAGE_BTN[b].n > 1 && i > 2 &&
            name[i - 2] == ' ' && name[i - 1] == '1' + pg_of(b, v))
            name[i - 2] = 0;
}

/* the sound at the right: the scene it came from (bank << 4 | key; -1 none), and whether a hand has moved it since
 * (the spec: "1.5 changed"). A bank picked (SEL + D5-G5) leaves the sound as it was: not a change */
static int16_t lk_at = -1;
static uint8_t lk_chg;
static int8_t lk_prev = -1;
static uint8_t lk_prev_bank, lk_begun;
#ifdef OM_HOST
void lk_host_reboot(void) { lk_at = -1; lk_chg = 0; lk_prev = -1; lk_begun = 0; }   /* the host's reboot: as at power-on */
#endif
static void lk_sound_at(void)
{
    if (!lk_begun) {                           /* after a power-off: where it was (the project keeps it), so the
                                                * header still says "P5 changed" (an unmoved one: ui_init) */
        lk_begun = 1;
        lk_prev_bank = proj.bank;
        if (proj.snd_at) {
            lk_at = (int16_t)(proj.snd_at - 1u);
            lk_chg = proj.snd_chg ? 1u : 0u;
        }
    }
    if (ui.scene_at >= 0 && ui.morph < 0 && ui.press < 0) {   /* there (a glide on its way names where it's from) */
        lk_at = (int16_t)(proj.bank << 4 | ui.scene_at);
        lk_chg = 0;
    } else if (ui.scene_at < 0 && lk_prev >= 0 && proj.bank == lk_prev_bank && lk_at >= 0) {
        lk_chg = 1;
    }
    lk_prev = ui.scene_at;
    lk_prev_bank = proj.bank;
    proj.snd_at = lk_at >= 0 ? (uint8_t)(lk_at + 1) : 0u;   /* (saved with the sound's next save) */
    proj.snd_chg = lk_chg;
}

/* the gesture to show: the one last pressed of those held or moving, or arrived under 2 s ago (-1 none). A latched
 * one that has arrived isn't shown: its key's light says it, and how far (Evan, 2026-11-25: "they are wasting space
 * because the lights are already on the keys") */
#define LK_GEST_HOLD_MS 2000u                /* (Evan, 2026-11-25: 1.5 s too short to see it latch) */
static int lk_gesture(void)
{
    int g, best = -1;
    const uint32_t now = plat_ms();
    for (g = 0; g < DR_NGEST; g++)
        if (((ui.g_held >> g & 1u) || (ui.g_amt[g] > 0.005f && now - ui.g_mv_t[g] < LK_GEST_HOLD_MS)) &&
            (best < 0 || (int32_t)(ui.g_t0[g] - ui.g_t0[best]) > 0))
            best = g;
    return best;
}
#define LK_TRACK RGB(119, 114, 138)          /* the glide's line, before it fills */
/* a badge's width; a gesture's with its % takes the room of "100%" whatever the number, so nothing after it moves;
 * small: a size down before its % gives way (Evan, 2026-11-28): 1 15 px, 2 13 px (the rule for a value too wide; 13
 * alone was "too small" on PITCH MOVES where 15 fits) */
#define LK_F_TAG_S(n) ((n) >= 2 ? &FONT_U2 : &FONT_XS)
static int32_t lk_badge_w(int pct, int small, const char *s)
{
    const felucca_font_t *f = small ? LK_F_TAG_S(small) : &LK_F_TAG;
    int32_t w = text_w(f, s);
    if (pct) {
        const char *p = s;
        int32_t wn = 0;
        while (*p && *p != ' ')
            p++;
        wn = text_w(f, p);
        w += text_w(f, " 100%") - wn;
    }
    return w;
}

/* a scene on its way (tapped, a blend held, gliding back): the scene it's going to (-2: back to a sound of the
 * player's own; -1 none), its bank, and the line's fill. Shown at least LK_GLIDE_MIN, as a subtitle is (Evan,
 * 2026-11-07: at a short Scene time it flashed by): the line then fills slower than the sound gets there */
#define LK_GLIDE_MIN 1500u
static struct {
    uint32_t t0, ms, real;
    float x0;                                  /* a blend let go: how far in it was (its line empties from there) */
    int8_t on, to, back;
    uint8_t bank;
} lk_gl;
#define LK_GAP(rx) ((rx) < 232 ? LK_BAR_GAP : 0)   /* nothing at the right: the badges may run to the margin (8,
                                                * as the left's; Evan, 2026-11-28: STUTTER's % small beside an empty right) */
#define LK_BAR_GAP 11                         /* the header: the least room between its left and right (11, not 12: "1.1
                                                * changed" beside DRONES and [PLAY], 2026-11-13) */
static int lk_glide(uint32_t now, float *line, int *bank)
{
    if (ui.press >= 0) {                       /* a scene key held: the blend follows the finger */
        lk_gl.on = 0;
        *line = ui.press_x;
        *bank = proj.bank;
        return ui.press;
    }
    if (ui.morph >= 0 && (!lk_gl.on || lk_gl.t0 != ui.morph_t0)) {   /* a glide begun */
        lk_gl.on = 1;
        lk_gl.t0 = ui.morph_t0;
        lk_gl.real = ui.morph_ms;
        lk_gl.ms = ui.morph_ms > LK_GLIDE_MIN ? ui.morph_ms : LK_GLIDE_MIN;
        lk_gl.to = (int8_t)(ui.morph == VISIT_BACK ? (ui.scene_at >= 0 ? ui.scene_at : -2) : ui.morph);
        lk_gl.bank = proj.bank;
        /* a scene key let go part way: the sound goes back, so the line it filled empties, still naming that scene
         * (Evan, 2026-11-08: filling a new line to "→ 1.5" looked as if the change went on) */
        lk_gl.back = (int8_t)(ui.morph == VISIT_BACK && ui.visit <= -2 && -2 - ui.visit < NPLAY);
        if (lk_gl.back) {
            lk_gl.to = (int8_t)(-2 - ui.visit);
            lk_gl.x0 = ui.press_x;
        }
    }
    if (lk_gl.on) {
        const uint32_t el = now - lk_gl.t0;
        if (ui.morph < 0 && (el < lk_gl.real || el >= lk_gl.ms ||
                             (lk_gl.to >= 0 && !lk_gl.back && ui.scene_at != lk_gl.to)))
            lk_gl.on = 0;                      /* stopped by a hand, or shown long enough */
        else {
            const float f = el >= lk_gl.ms ? 1.0f : (float)el / (float)lk_gl.ms;
            *line = lk_gl.back ? lk_gl.x0 * (1.0f - f) : f;
            *bank = lk_gl.bank;
            return lk_gl.to;
        }
    }
    if (ui.visit >= 0 && now - ui.visit_t >= HOLD_MS) {   /* the emulator's held key: there, until let go */
        *line = 1.0f;
        *bank = proj.bank;
        return ui.visit;
    }
    return -1;
}

/* left to right the page's name, its "1/2" (or PEEK), what's running (REC or LOOP, a gesture held or moving, II OUT;
 * not SWELL since 0.4: ARP's light pulses with it, Evan 2026-11-25); at the
 * right PLAY's state, then the sound: its key, and a Preset's name only with room for both ("changed" once a hand has
 * moved it); on its way to a scene, where to, in gold ("→ P3 EERIE"); peeking, where letting go goes ("let go:
 * DRONES"). A glide or a fade fills a gold line under it. When it's full, what gives way, in order: PLAY's state to its
 * short form ("PLAY", as before), the "1/2", "changed", (SWELL, before 0.4), the Preset's name (Evan, 2026-11-10: the name stays, so
 * the player sees which Preset is playing), the key (Evan, 2026-11-01), then a gesture's %, PLAY's state;
 * the page's name never */
static void lk_bar(void)
{
    const uint32_t now = plat_ms();
    uint32_t rec_s = ui.loop == L_REC ? (now - ui.loop_t0) / 1000u : 0u;
    int i, drop, gest, glide, gbank = 0, gest_pct = -1;
    const int peek = ui.hold_btn >= 0 && !ui.hold_cycle && (ui.hold_turned || now - ui.hold_t >= HOLD_MS);
    float line = -1.0f;                      /* the line under the header, 0..1 (a glide's or the fade's), or none */
    uint32_t h;
    char name[20], half[6] = "", rec[12] = "REC ", gname[20], key[10] = "", back[28] = "let go: ";
    const char *badge[6], *sound = 0, *state, *st_short, *chg = 0, *sw = 0, *sw_short = 0;
    uint16_t bcol[6], st_col = LK_LABEL, name_col = LK_WHITE, key_col = LK_LABEL, sw_col = LK_LABEL;
    int nb = 0, swell = -1, gb = -1, lpb = -1, glen = 0, gtrim = 0, gsmall = 0, show_half, show_chg, show_name;
    int sw_full = 1;                           /* the Swell's state in full ("off · tap [ARP]"), else "on" / "off" */
    lk_sound_at();
    gest = lk_gesture();
    glide = lk_glide(now, &line, &gbank);
    if (glide == -1 && (ui.playing ? fade_q() < 20 : fade_q() > 0)) {   /* PLAY's fade in or out, as it runs */
        line = ui.playing ? dr_fade : 1.0f - dr_fade;
    }
    if (gest >= 0)
        gest_pct = (int)(ui.g_amt[gest] * 100.0f + 0.5f);   /* held or moving: how far, in % (Evan, 2026-11-07:
                                                              * the number says more than four cells did) */
    h = hash(hash(2166136261u ^ rec_s ^ (ui.view == V_PULSE ? (uint32_t)ui_clock_bpm() << 20 : 0u),
                  0x4C42u | ui.view << 16 | ui.playing << 21 | ui.loop << 22 | (uint32_t)proj.par[P_PULSE] << 24 |
                      (uint32_t)(proj.par[P_II_OUT] & 1) << 25 | (uint32_t)peek << 26 | (uint32_t)lk_chg << 27 |
                      (uint32_t)(proj.par[P_II_OUT] >> 1 & 1) << 28),
             (uint32_t)fade_q() | (uint32_t)(glide + 2) << 8 | (uint32_t)(uint8_t)lk_at << 16 |
                 (uint32_t)proj.bank << 24 | (uint32_t)(ui.view == V_PULSE && dr_ext_spb > 0.0f) << 28 |
                 (uint32_t)((ui.view == V_FX || ui.view == V_FX2) && proj.par[P_DLY_REPEATS] > 85) << 29 |
                 (uint32_t)((ui.view == V_FX || ui.view == V_FX2) && proj.par[P_REV_LEN] >= 100) << 30);
    h = hash(hash(h, (uint32_t)(gest + 1) | (uint32_t)ui.hold_from << 8 |
                         (uint32_t)(line < 0.0f ? 0xFFFu : (uint32_t)(line * 224.0f)) << 12),
             (uint32_t)(gest_pct + 1));
    if (h == ui.sig[0])
        return;
    ui.sig[0] = h;
    lk_page_name(ui.view, name);
    for (i = 0; i < (int)NPAGE_BTN; i++)       /* which of its button's pages: "1/2" */
        if (on_pages(i) && PAGE_BTN[i].n > 1) {
            half[0] = (char)('1' + pg_of(i, ui.view));
            half[1] = '/';
            half[2] = (char)('0' + PAGE_BTN[i].n);
            half[3] = 0;
        }
    if (ui.loop != L_IDLE) {                   /* "REC 1:05" (white: REC is never red), or LOOP */
        char *q = rec + 4;
        itoa_u(rec_s / 60u, q);
        while (*q)
            q++;
        *q++ = ':';
        *q++ = (char)('0' + rec_s % 60u / 10u);
        *q++ = (char)('0' + rec_s % 10u);
        *q = 0;
        if (ui.loop != L_REC)
            lpb = nb;                          /* LOOP can give way to a gesture; REC never */
        badge[nb] = ui.loop == L_REC ? rec : "LOOP";
        bcol[nb++] = LK_WHITE;
    }
    if (gest >= 0) {                           /* "WASH 40%" (gold: the spec); latched and there: none */
        char *q = scopy(gname, GESTURE[gest]);
        glen = (int)(q - gname);
        *q++ = ' ';
        itoa_u((uint32_t)gest_pct, q);
        while (*q)
            q++;
        scopy(q, "%");
        gb = nb;
        badge[nb] = gname;
        bcol[nb++] = LK_GOLD;
    }
    if ((ui.view == V_FX || ui.view == V_FX2) && proj.par[P_REV_LEN] >= 100) {   /* Inf: the tail holds (the spec;
                                                                                * both FX pages draw the reverb) */
        badge[nb] = "freeze";
        bcol[nb++] = LK_FX;
    }
    if ((ui.view == V_FX || ui.view == V_FX2) && proj.par[P_DLY_REPEATS] > 85) {   /* the echoes stop shrinking */
        badge[nb] = "runaway";
        bcol[nb++] = LK_RED;
    }
    if (proj.par[P_II_OUT] && nb < 6) {            /* a drone out on its own (both: one badge) */
        badge[nb] = proj.par[P_II_OUT] == 3 ? "I+II OUT" : proj.par[P_II_OUT] == 2 ? "I OUT" : "II OUT";
        bcol[nb++] = LK_DRONE[proj.par[P_II_OUT] == 1];
    }
    state = !ui.playing ? (fade_q() > 0 ? "FADING OUT" : "[PLAY] to start") : fade_q() < 20 ? "FADING IN" : 0;
    st_short = !ui.playing && fade_q() == 0 ? "[PLAY]" : "FADING";
    if (lk_at >= 0) {
        scene_name(key, lk_at >> 4, lk_at & 15);
        sound = BANK_IS_PRESETS(lk_at >> 4) && !lk_chg
                    ? preset_name((lk_at & 15) + (lk_at >> 4 == BANK_PRESETS2 ? NPLAY : 0)) : 0;
        if (lk_chg)
            chg = "changed";
    }
    if (glide != -1) {                         /* on its way: where to, in the sound's place, gold ("→ P3 EERIE",
                                                * "→ 1.5", "→ back"; Evan, 2026-11-07: one place, no banner) */
        char *q = scopy(key, "\\ ");
        if (glide == -2)
            scopy(q, "back");
        else
            scene_name(q, gbank, glide);
        sound = BANK_IS_PRESETS(gbank) && glide >= 0 ? preset_name(glide + (gbank == BANK_PRESETS2 ? NPLAY : 0)) : 0;
        chg = 0;
        key_col = LK_GOLD;
    }
    if (ui.view == V_PULSE) {                  /* SWELL in its coral, whether it's on beside it (in the "1/2"'s place);
                                                * the right as every page's: PLAY's state, the sound (Evan, 2026-11-28:
                                                * stopped it didn't say [PLAY], nor the Preset or "changed") */
        static char bpm[20];
        if (proj.par[P_PULSE] && dr_ext_spb > 0.0f) {
            char *q = scopy(bpm, "on \xC2\xB7 ");
            itoa_u((uint32_t)ui_clock_bpm(), q);
            while (*q)
                q++;
            scopy(q, " bpm");
        }
        sw = !proj.par[P_PULSE] ? "off \xC2\xB7 tap [ARP]" : dr_ext_spb > 0.0f ? bpm : "on";
        sw_short = proj.par[P_PULSE] ? "on" : "off";
        sw_col = proj.par[P_PULSE] ? LK_SWELL : LK_LABEL;
        name_col = LK_CORAL;
    }
    if (peek) {                                /* a page button held: where letting go goes, in the sound's place */
        lk_page_name(ui.hold_from, back + 8);
        state = back;
        st_short = back + 8;
        st_col = LK_LABEL;
        sound = 0;
        chg = 0;
        key[0] = 0;
    }
    for (drop = 0; drop < 12; drop++) {        /* 0 all; 1 PLAY's state short; 2 no 1/2; 3 no "changed";
                                                * 4 no SWELL; 5 no name; 6 no key (or "→ P3"); 7, 8 the gesture a size
                                                * down, then another, its % kept (Evan, 2026-11-28: STUTTER's % didn't
                                                * fit beside PITCH MOVES); 9 the gesture by its name alone, held
                                                * ("CHORD"); 10 no LOOP while a gesture shows (Evan, 2026-11-18: on
                                                * PITCH MOVES it had hidden the gesture); 11 no PLAY's state (a peek
                                                * keeps where it goes) */
        const char *st = !state || (drop >= 11 && !peek) ? 0 : drop >= 1 ? st_short : state;
        int32_t x = 8 + text_w(&LK_F_PAGE, name), rx = 232, gap = 0;
        if ((drop == 7 || drop == 8) && gb >= 0)   /* the gesture a size down (15 px, then 13), with its % */
            gsmall = drop - 6;
        if (drop == 9 && gb >= 0) {          /* the gesture by its name alone: held or moving with no
                                              * room for its % (Evan, 2026-11-15: on PITCH MOVES, SUB · DRIVE
                                              * "CHORD 38%" didn't fit and nothing showed) */
            gname[glen] = 0;
            gtrim = 1;
            gsmall = 0;
        }
        if (peek)
            x += 6 + text_w(&LK_F_SEL, "PEEK") + 6;
        else if (half[0] && drop < 2)
            x += 4 + text_w(&LK_F_HALF, half);
        if (sw && !peek)                     /* the Swell's state in full until "changed" has gone (its tempo
                                              * on a clock says more on its page; the clock recipe's screens) */
            x += 8 + lk_ktext_w(&LK_F_TAG, drop < 4 ? sw : sw_short);
        for (i = 0; i < nb; i++)
            if (!(i == swell && drop >= 4) && !(i == lpb && gb >= 0 && drop >= 10))
                x += 12 + lk_badge_w(i == gb && gest_pct >= 0 && !gtrim, i == gb ? gsmall : 0, badge[i]);
        if (st) {
            rx -= lk_ktext_w(&LK_F_TAG, st);
            gap = 10;
        }
        if (sound && drop < 5) {
            rx -= gap + text_w(&LK_F_SOUND, sound);
            gap = 6;
        }
        if (chg && drop < 3) {
            rx -= gap + text_w(&LK_F_TAG, chg);
            gap = 6;
        }
        if (key[0] && drop < 6)
            rx -= gap + text_w(&LK_F_TAG, key);
        if (rx >= x + LK_GAP(rx))
            break;
    }
    show_half = drop < 2;
    sw_full = drop < 4;
    show_chg = drop < 3;
    show_name = drop < 5;
    if (state)
        state = drop >= 11 && !peek ? 0 : drop >= 1 ? st_short : state;
    {                                          /* what gave way comes back where it fits again (SWELL gone, the
                                                * "1/2" has room): the gesture's % (a size down, then its own size;
                                                * Evan, 2026-11-28: the "2/2" had come back where the % fitted),
                                                * "changed", then the "1/2", then the sound's name */
        int32_t x = 8 + text_w(&LK_F_PAGE, name) + (peek ? 12 + text_w(&LK_F_SEL, "PEEK") : 0), rx = 232, gap = 0;
        for (i = 0; i < nb; i++)
            if (!(i == swell && drop >= 4) && !(i == lpb && gb >= 0 && drop >= 10))
                x += 12 + lk_badge_w(i == gb && gest_pct >= 0 && !gtrim, i == gb ? gsmall : 0, badge[i]);
        if (half[0] && !peek && drop < 2)
            x += 4 + text_w(&LK_F_HALF, half);
        if (sw && !peek)
            x += 8 + lk_ktext_w(&LK_F_TAG, sw_full ? sw : sw_short);
        if (state) {
            rx -= lk_ktext_w(&LK_F_TAG, state);
            gap = 10;
        }
        if (sound && show_name) {
            rx -= gap + text_w(&LK_F_SOUND, sound);
            gap = 6;
        }
        if (chg && show_chg) {
            rx -= gap + text_w(&LK_F_TAG, chg);
            gap = 6;
        }
        if (key[0] && drop < 6) {
            rx -= gap + text_w(&LK_F_TAG, key);
            gap = 6;
        }
        if (gb >= 0 && gest_pct >= 0 && (gtrim || gsmall)) {
            const int32_t x0 = x - lk_badge_w(!gtrim, gsmall, gname);   /* x without the gesture's badge */
            if (gtrim) {                       /* its % back, two sizes down */
                gname[glen] = ' ';
                if (rx >= x0 + lk_badge_w(1, 2, gname) + LK_GAP(rx)) {
                    gtrim = 0;
                    gsmall = 2;
                } else
                    gname[glen] = 0;
            }
            while (!gtrim && gsmall && rx >= x0 + lk_badge_w(1, gsmall - 1, gname) + LK_GAP(rx))
                gsmall--;                      /* and up a size at a time, to its own */
            x = x0 + lk_badge_w(!gtrim, gsmall, gname);
        }
        if (sw && !peek && !sw_full &&
            rx >= x - lk_ktext_w(&LK_F_TAG, sw_short) + lk_ktext_w(&LK_F_TAG, sw) + LK_GAP(rx)) {
            sw_full = 1;                       /* the Swell's state in full again */
            x += lk_ktext_w(&LK_F_TAG, sw) - lk_ktext_w(&LK_F_TAG, sw_short);
        }
        if (chg && !show_chg && rx - 6 - text_w(&LK_F_TAG, chg) >= x + LK_BAR_GAP) {
            show_chg = 1;
            rx -= 6 + text_w(&LK_F_TAG, chg);
        }
        if (half[0] && !peek && !show_half && rx >= x + 4 + text_w(&LK_F_HALF, half) + LK_GAP(rx)) {
            show_half = 1;
            x += 4 + text_w(&LK_F_HALF, half);
        }
        if (sound && !show_name && rx - 6 - text_w(&LK_F_SOUND, sound) >= x + LK_BAR_GAP)
            show_name = 1;
    }
    cv_begin(240, LK_BAR_H, LK_BG);
    {
        const int32_t bl = (LK_BAR_H - (int32_t)LK_F_PAGE.h) / 2 + LK_B(LK_F_PAGE);   /* the header's baseline */
        int32_t x, rx = 232, gap = 0;
        if (state) {                           /* the right first: the badges stop short of it */
            rx -= lk_ktext_w(&LK_F_TAG, state);
            lk_ktext(rx, bl - LK_B(LK_F_TAG), &LK_F_TAG, state, st_col);
            gap = 10;
        }
        if (sound && show_name) {
            rx -= gap + text_w(&LK_F_SOUND, sound);
            cv_text(rx, bl - LK_B(LK_F_SOUND), &LK_F_SOUND, sound, LK_WHITE);
            gap = 6;
        }
        if (chg && show_chg) {
            rx -= gap + text_w(&LK_F_TAG, chg);
            cv_text(rx, bl - LK_B(LK_F_TAG), &LK_F_TAG, chg, LK_LABEL);
            gap = 6;
        }
        if (key[0] && drop < 6) {
            rx -= gap + text_w(&LK_F_TAG, key);
            cv_text(rx, bl - LK_B(LK_F_TAG), &LK_F_TAG, key, key_col);
        }
        x = cv_text(8, bl - LK_B(LK_F_PAGE), &LK_F_PAGE, name, name_col);
        if (peek) {                            /* PEEK in a white box (the board) */
            const int32_t w = text_w(&LK_F_SEL, "PEEK") + 6, th = (int32_t)LK_F_SEL.h + 1, ty = bl - LK_B(LK_F_SEL) - 1;
            cv_round(x + 6, ty, w, th, 2, LK_INK);
            cv_round(x + 7, ty + 1, w - 2, th - 2, 2, LK_BG);
            cv_text(x + 9, ty + 1, &LK_F_SEL, "PEEK", LK_INK);
            x += 6 + w;
        } else if (half[0] && show_half) {
            x = cv_text(x + 4, bl - LK_B(LK_F_HALF), &LK_F_HALF, half, lk_mix(0x07060Bu, 0xFFFFFFu, 0.6f));
        }
        if (sw && !peek) {                     /* the Swell's state beside its name */
            const char *t = sw_full ? sw : sw_short;
            lk_ktext(x + 8, bl - LK_B(LK_F_TAG), &LK_F_TAG, t, sw_col);
            x += 8 + lk_ktext_w(&LK_F_TAG, t);
        }
        for (i = 0; i < nb; i++) {             /* the badges, as many as fit (still too many: the last go) */
            const int sm = i == gb ? gsmall : 0;
            const int32_t w = lk_badge_w(i == gb && gest_pct >= 0 && !gtrim, sm, badge[i]);
            if ((i == swell && drop >= 4) || (i == lpb && gb >= 0 && drop >= 10))
                continue;
            if (x + 12 + w > rx - LK_GAP(rx))  /* the layout's own gap (it was 12 here: a badge the layout kept by
                                                * a pixel, TICK beside "P2 EMBERS", went missing; Evan 2026-11-15) */
                break;
            cv_text(x + 12, bl - (sm >= 2 ? LK_B(FONT_U2) : sm ? LK_B(FONT_XS) : LK_B(LK_F_TAG)), sm ? LK_F_TAG_S(sm) : &LK_F_TAG, badge[i], bcol[i]);
            x += 12 + w;
        }
        if (line >= 0.0f) {                    /* the glide's or the fade's line, filling in gold (the board) */
            const int32_t w = (int32_t)(line * 224.0f + 0.5f);
            cv_rect(8, LK_BAR_H - 4, 224, 1, LK_TRACK);
            if (w > 0)
                cv_rect(8, LK_BAR_H - 4, w, 1, LK_GOLD);
        }
    }
    cv_blit(0, 0);
}

/* ------------------------------------------- the picture's frame: overlays --- */
/* the banner (a message): a dark band, a bar and the key word (up to the first space) in who said it's color, the
 * rest white; the tip: outlined in gold, a filled TIP tag, "once" at the right (Evan, 2026-11-01: banner B) */
#define LK_BANNER_PAD 8                 /* past a banner's words */
static void lk_banner(void)
{
    const int32_t bh = (int32_t)LK_F_MSG.h + 6, ty = 3 + (bh - (int32_t)LK_F_MSG.h) / 2;
    uint16_t c = ui.msg_tip ? LK_GOLD : lk_msg_col(ui.msg_col);
    char kw[24];
    const char *rest = ui.msg[0];
    int32_t x, n = 0;
    /* each banner only as wide as its words and a little padding, so the picture shows past it (Evan, 2026-11-03) */
    if (ui.msg_tip) {
        const int32_t tw = text_w(&LK_F_SEL, "TIP") + 8, ow = text_w(&LK_F_SMALL, "once");
        int32_t end = 13 + tw + 6 + lk_ktext_w(&LK_F_MSG, ui.msg[0]), w;
        const int once = end + 8 + ow + LK_BANNER_PAD <= 232;
        if (once)
            end += 8 + ow;
        w = end + LK_BANNER_PAD - 8 > 224 ? 224 : end + LK_BANNER_PAD - 8;
        cv_round(8, 3, w, bh, 3, c);
        cv_round(9, 4, w - 2, bh - 2, 3, LK_BG);
        cv_round(13, 6, tw, bh - 6, 2, c);
        cv_text(17, 3 + (bh - (int32_t)LK_F_SEL.h) / 2, &LK_F_SEL, "TIP", LK_BG);
        lk_ktext(13 + tw + 6, ty, &LK_F_MSG, ui.msg[0], c);
        if (once)
            cv_text(end - ow, ty + LK_B(LK_F_MSG) - LK_B(LK_F_SMALL), &LK_F_SMALL, "once", LK_LABEL);
        return;
    }
    while (*rest && *rest != ' ' && *rest != '[' && n < 23)
        kw[n++] = *rest++;
    kw[n] = 0;
    {
        int32_t end = 20 + text_w(&LK_F_MSG, kw) + lk_ktext_w(&LK_F_MSG, rest);
        if (ui.msg[1][0])
            end += 5 + lk_ktext_w(&LK_F_MSG, ui.msg[1]);
        cv_round(8, 3, end + LK_BANNER_PAD - 8 > 224 ? 224 : end + LK_BANNER_PAD - 8, bh, 3, LK_BAND);
    }
    cv_rect(11, 6, 3, bh - 6, c);
    x = cv_text(20, ty, &LK_F_MSG, kw, c);
    if (*rest)
        x = lk_ktext(x, ty, &LK_F_MSG, rest, LK_INK);
    if (ui.msg[1][0])
        lk_ktext(x + 5, ty, &LK_F_MSG, ui.msg[1], LK_INK);
}

/* a knob's second job with SEL, on the rule above its name (Evan, 2026-11-01): "SEL" outlined in its box and the job
 * after it, centered on the knob's column; SEL held, the box fills. Drawn last in the picture, on a dark patch */
static void lk_sel_tag_at(int32_t x, const char *job, int held);
static void lk_text(int p, int v, char *t);
/* OSC'S SEL TAGS (row 128, Evan 2026-11-27: "the engine sel down above the first knob and the parameter's over the
 * second"): each over its knob, SEL's box above its job, the engine's ("eng") at its half's left over KNOB 1 / 3, the
 * Harmonics' ("chord 70") at its right over KNOB 2 / 4, squeezed as the cards' names when too wide beside "eng"
 * ("scatter 100"); a patch each, so Width's "needs sqr" beside them stays whole */
#define LK_OSC_TAG_UP ((int32_t)LK_F_SEL.h + 3)   /* the picture's room given to the boxes' line */
static void lk_sel_col(int col, const char *job, int held, int32_t lo, int32_t hi)
{
    const int32_t tw = text_w(&LK_F_SEL, "SEL") + 6, th = (int32_t)LK_F_SEL.h + 1;
    const int32_t jy = LK_PIC_H - (int32_t)LK_F_SMALL.h - 1, by = jy - th - 1;
    int32_t jw, jx, bx;
    cv_track = (col & 1) && text_w(&LK_F_SMALL, job) > hi - lo - 2 - text_w(&LK_F_SMALL, "eng") - 5 ? -1 : 0;
    jw = text_w(&LK_F_SMALL, job);
    if (!(col & 1)) {                  /* the engine's: the half's left, its box over it */
        jx = lo + 2;
        bx = jw > tw ? jx + (jw - tw) / 2 : jx;
    } else {                           /* the Harmonics': the half's right, its box on the knob's column */
        jx = hi - jw;
        bx = 8 + 56 * col + 28 - tw / 2;
    }
    if (jx < lo)
        jx = lo;
    cv_rect(bx - 3, by - 2, tw + 6, th + 3, LK_BG);
    if (jw)
        cv_rect(jx - 3, by + th + 1, jw + 6, LK_PIC_H - by - th - 1, LK_BG);
    cv_round(bx, by, tw, th, 2, held ? LK_INK : LK_LABEL);
    if (!held)
        cv_round(bx + 1, by + 1, tw - 2, th - 2, 2, LK_BG);
    cv_text(bx + 3, by + 1, &LK_F_SEL, "SEL", held ? LK_BG : LK_LABEL);
    cv_text(jx, jy, &LK_F_SMALL, job, LK_INK);
    cv_track = 0;
}
static void lk_sel_tag(int col, const char *job, int held)
{
    const int32_t w = text_w(&LK_F_SEL, "SEL") + 9 + text_w(&LK_F_SMALL, job);
    lk_sel_tag_at(8 + 56 * col + 28 - w / 2, job, held);
}
static void lk_sel_tag_at(int32_t x, const char *job, int held)   /* ... from x (Noise: each half's left edge) */
{
    const int32_t tw = text_w(&LK_F_SEL, "SEL") + 6, w = tw + 3 + text_w(&LK_F_SMALL, job);
    const int32_t th = (int32_t)LK_F_SEL.h + 1, ty = LK_PIC_H - th - 1;
    if (x < 8)
        x = 8;
    if (x + w > 232)
        x = 232 - w;
    cv_rect(x - 3, ty - 2, w + 6, LK_PIC_H - ty + 2, LK_BG);
    cv_round(x, ty, tw, th, 2, held ? LK_INK : LK_LABEL);
    if (!held)
        cv_round(x + 1, ty + 1, tw - 2, th - 2, 2, LK_BG);
    cv_text(x + 3, ty + 1, &LK_F_SEL, "SEL", held ? LK_BG : LK_LABEL);
    cv_text(x + tw + 3, ty + LK_B(LK_F_SEL) + 1 - LK_B(LK_F_SMALL), &LK_F_SMALL, job, LK_INK);
}

/* a key named by its note in a box, as the SEL tag's ("F#5"), never its number (Evan, 2026-11-02: the spec's rule
 * 18), its text on the baseline base; returns where it ends */
static const char *const LK_BKEY[11] = {"F#3", "G#3", "A#3", "C#4", "D#4", "F#4", "G#4", "A#4", "C#5", "D#5", "F#5"};
static int32_t lk_key(int32_t x, int32_t base, const char *key)
{
    const int32_t w = text_w(&LK_F_SEL, key) + 6, th = (int32_t)LK_F_SEL.h + 1, ty = base - LK_B(LK_F_SEL) - 1;
    cv_round(x, ty, w, th, 2, LK_LABEL);
    cv_round(x + 1, ty + 1, w - 2, th - 2, 2, LK_BG);
    cv_text(x + 3, ty + 1, &LK_F_SEL, key, LK_INK);
    return x + w;
}

/* text with its buttons and keys in boxes (the spec's rule 19, Evan 2026-11-02): "turn on [SEL] + [PLAY]" draws SEL
 * and PLAY as lk_key's boxes; returns where it ends (draw 0: only measures) */
static int32_t lk_fbase(const felucca_font_t *f)
{
    return f == &FONT_S ? FONT_S_BASE : f == &FONT_B ? FONT_B_BASE : f == &FONT_T18 ? FONT_T18_BASE
         : f == &FONT_Q17 ? FONT_Q17_BASE : f == &FONT_T20 ? FONT_T20_BASE : f == &FONT_N2 ? FONT_N2_BASE
         : f == &FONT_N1 ? FONT_N1_BASE : FONT_U1_BASE;
}
static int32_t lk_ktext_(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t c, int draw)
{
    char seg[24];
    int n;
    while (*s) {
        const int box = *s == '[';
        if (box)
            s++;
        for (n = 0; *s && n < 23 && (box ? *s != ']' : *s != '['); )
            seg[n++] = *s++;
        seg[n] = 0;
        if (box && *s == ']')
            s++;
        if (box) {
            const int32_t w = text_w(&LK_F_SEL, seg) + 6;
            if (draw)
                lk_key(x + 1, y + lk_fbase(f), seg);
            x += w + 2;
        } else {
            x = draw ? cv_text(x, y, f, seg, c) : x + text_w(f, seg);
        }
    }
    return x;
}
static int32_t lk_ktext(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t c)
{
    return lk_ktext_(x, y, f, s, c, 1);
}
static int32_t lk_ktext_w(const felucca_font_t *f, const char *s) { return lk_ktext_(0, 0, f, s, 0, 0); }

/* why a knob does nothing heard ("needs sqr"), gray on the rule above its name, in its drone's half (Evan,
 * 2026-11-02: clear of the meters; its value and meter gray too) */
static void lk_why_tag(int col, const char *why)
{
    const int osc = OM_PLAITS && ui.view == V_OSC && plat_ms() >= ui.msg_until;   /* (on Osc a line up, at the
                                        * half's right: beside the engine's SEL, row 128; squeezed a pixel a letter
                                        * where it would touch it: drone II's half is narrower. A banner hides the
                                        * SEL boxes, so the note keeps its own line then) */
    const int32_t cx = 8 + 56 * col + 28;
    const int32_t ty = LK_PIC_H - (int32_t)LK_F_SMALL.h - 1 - (osc ? (int32_t)LK_F_SEL.h + 2 : 0);
    const int32_t lo = col < 2 ? 8 : 122, hi = (col < 2 ? 118 : 232) + osc;
    int32_t w, x;
    cv_track = osc && hi - lk_ktext_w(&LK_F_SMALL, why) < (col < 2 ? 8 : 128) + 2 + text_w(&LK_F_SEL, "SEL") + 11
             ? -1 : 0;
    w = lk_ktext_w(&LK_F_SMALL, why);
    x = osc ? hi - w : cx - w / 2;
    if (x + w > hi)
        x = hi - w;
    if (x < lo)
        x = lo;
    cv_rect(x - 3, ty, w + 6, LK_PIC_H - ty, LK_BG);
    lk_ktext(x, ty, &LK_F_SMALL, why, LK_LABEL);   /* a key in [ ] boxed: "needs [F#3]" */
    cv_track = 0;
}

/* an up or down arrow, 2 px, its foot on the baseline (the fonts have none) */
static void lk_arrow(int32_t x, int32_t base, int32_t h, int up, uint16_t c)
{
    const int32_t tip = up ? base - h : base, d = up ? 4 : -4, e = up ? 1 : -1;
    cv_rect(x + 3, base - h, 2, h + 1, c);
    cv_line(x + 3, tip, x, tip + d, c);
    cv_line(x + 4, tip, x + 7, tip + d, c);
    cv_line(x + 3, tip + e, x, tip + d + e, c);
    cv_line(x + 4, tip + e, x + 7, tip + d + e, c);
}

/* the two-drone pages: drone I's half and drone II's, their names at the top */
static void lk_halves(void)
{
    cv_rect(120, 4, 1, LK_PIC_H - 8, LK_RULE);
    cv_text(10, 2, &LK_F_DRONE, "I", LK_DRONE[0]);
    cv_text(130, 2, &LK_F_DRONE, "II", LK_DRONE[1]);
}

/* a line of points, 2 px thick, y given at every 2 px from x0 */
static void lk_plot(int32_t x0, const int16_t *y, int n, uint16_t c)
{
    int i;
    for (i = 1; i < n; i++) {
        cv_line(x0 + 2 * (i - 1), y[i - 1], x0 + 2 * i, y[i], c);
        cv_line(x0 + 2 * (i - 1), y[i - 1] + 1, x0 + 2 * i, y[i] + 1, c);
    }
}

/* a still shape as a bundle of six strands (the Figma boards' look): the light one in front, each deeper one further
 * back by (dx, dy), with a gap between them so it reads as strands, not a band (Evan, 2026-11-02: "the Figma looks
 * great"). The shapes on Osc and Sub · Drive don't move with the music, so the spread is fixed */
#define LK_BDX 0                             /* Osc and Drones: each strand straight down, 4 px (Evan, 2026-11-02:
                                              * Osc as Drones; it was 2 px right too) */
#define LK_BDY 4
#define LK_SDX 0                             /* Sub · Drive's lanes are small: 3 px down */
#define LK_SDY 3
static void lk_bundle_n(int32_t x0, const int16_t *y, int n, int g, int dx, int dy, int ns, float bright)
{                                              /* ns strands over the whole ramp, at bright of its light (0..1) */
    int j, i;
    for (j = 0; j < ns; j++) {                 /* the deepest, furthest back, first */
        const int32_t ox = x0 + dx * (ns - 1 - j), oy = dy * (ns - 1 - j);
        const float t = (float)j / (float)(ns - 1);
        const uint16_t c = bright < 1.0f ? lk_mix(0x07060Bu, lk_ramp888(g, t), bright) : lk_ramp(g, t);
        for (i = 1; i < n; i++) {
            if (j < ns - 1 && !dx && (y[i] - y[i - 1] > 3 * dy || y[i - 1] - y[i] > 3 * dy))
                continue;                      /* a jump (a saw's, a square's): the front strand's alone, or stacked
                                                * straight down they'd fill it in as a solid bar (Evan, 2026-11-02) */
            cv_line(ox + 2 * (i - 1), y[i - 1] + oy, ox + 2 * i, y[i] + oy, c);
            cv_line(ox + 2 * (i - 1), y[i - 1] + oy + 1, ox + 2 * i, y[i] + oy + 1, c);
        }
    }
}
static void lk_bundle(int32_t x0, const int16_t *y, int n, int g, int dx, int dy)
{
    lk_bundle_n(x0, y, n, g, dx, dy, 6, 1.0f);
}

/* A DRONE OUT OR SILENT, ON EVERY PAGE (Evan, 2026-11-26, ledger 121: "as Drones does"): its picture dims and closes
 * up as the level heard falls, as Drones' curves do (lk_heard), and out or silent it is one thin gray line keeping its
 * shape, so a busy sound shows which drone is playing */
static int lk_heard(int g, float *bright, float *close);
static uint16_t lk_ramp_br(int g, float t, float br)   /* a drone's color at br of its light */
{
    return br < 1.0f ? lk_mix(0x07060Bu, lk_ramp888(g, t), br) : lk_ramp(g, t);
}
static void lk_thin(int32_t x0, const int16_t *y, int n)   /* the silent line: 1 px, gray, 2 px a point */
{
    int i;
    for (i = 1; i < n; i++)
        cv_line(x0 + 2 * (i - 1), y[i - 1], x0 + 2 * i, y[i], LK_UNLIT);
}
static void lk_bundle_heard(int32_t x0, const int16_t *y, int n, int g, int dx, int dy)
{
    float br, cl;
    if (!lk_heard(g, &br, &cl))
        lk_thin(x0, y, n);
    else
        lk_bundle_n(x0, y, n, g, dx, (int)((float)dy * cl + 0.5f), 6, br);
}

/* --------------------------------- Pitch's picture (Drones 1's until v0.3) --- */
/* the note of the Tuning nearest v (cents): where Partner and Shift count from (dr_tun_over, dr_shift_semi) */
static int lk_tun_note(int t, int v)
{
    const int r = DR_TUN_MOVES(t) ? proj.par[DR_GP(0, GP_PITCH)] : 900;
    return dr_grid_at(t, dr_grid_k(t, v, r), r);
}
/* drone II's interval from drone I, by the nearest semitone: "5th", "m10", "2 8ve 4th"; on another Tuning in its own
 * terms when both are on its notes (dr_tun_name: "11\19", "7/4"; ledger 3a). No cents (Pitch's value shows them);
 * which way is an arrow (Evan, 2026-11-01) */
static void lk_interval(char *t, int c)
{
    static const char *const N[12] = {"unison", "m2", "M2", "m3", "M3", "4th", "tritone", "5th", "m6", "M6", "m7", "M7"};
    static const char *const N8[12] = {"8ve", "m9", "9th", "m10", "10th", "11th", "aug 11th", "12th", "m13", "13th",
                                       "m14", "14th"};
    int a = c < 0 ? -c : c, st = (a + 50) / 100, oct = st / 12, s = st % 12;
    char o[4];
    if (oct < 2) {
        scopy(t, oct ? N8[s] : N[s]);
        return;
    }
    itoa_u((uint32_t)oct, o);                  /* "2 8ves", "2 8ve 5th", "2 8ve TT" (to fit one line) */
    scopy(scopy(scopy(t, o), s ? " 8ve " : " 8ves"), s == 6 ? "TT" : s ? N[s] : "");
}

/* each drone's last six pictures, drawn as its strands, 2 px: still, they lie on one line; moving (Drift, detune,
 * an LFO on pitch or X-Wave), they fan out. Each wave scaled to its own loudness (fast up, slow down) so a quiet
 * drone isn't flat (Drones shows the levels); between the names' line and the values row */
#define LK_STRANDS 6
static int8_t lk_hist[DR_NGROUPS][LK_STRANDS][DR_SCOPE_N];
static float lk_peak[DR_NGROUPS];

/* a drone's level as heard: dr_level (so a gesture's or a scene's level moves count) through PLAY's fade, since the
 * engine stops measuring when it stops (the level stayed where it was: Evan, 2026-11-10, Drones' curves stayed lit
 * after a stop) */
static float lk_level(int g)
{
    return dr_level[g] * dr_fade;
}

/* how a drone's strands follow the level heard (lk_level), as Sub · Drive's lanes do (Evan, 2026-11-02): over
 * -48..0 dB, dimming toward silence with most of the change near it, closing up below about -34 dB; silent (under
 * -48 dB) or stopped: one thin gray line, as at power-up. Returns 0 when silent */
static int lk_heard(int g, float *bright, float *close)
{
    const float l = lk_level(g), db = l > 1e-4f ? 6.0206f * fm_log2f(l) : -99.0f;
    const float lf = fm_clampf((db + 48.0f) / 48.0f, 0.0f, 1.0f), d = 1.0f - lf;
    *bright = 0.35f + 0.65f * (1.0f - d * d * d);
    *close = fm_minf(1.0f, lf / 0.3f);
    return lf > 0.0f;
}

static float lk_cut_hist[DR_NGROUPS][LK_STRANDS];
static void lk_curve(int g, int32_t x0, int32_t top, int32_t bot);

static void lk_pitch_lanes(void);
static void lk_pic_drones1(void)
{
    const int32_t top = 2 + (int32_t)LK_F_DRONE.h + 2, bot = LK_PIC_H - 2, half = (bot - top) / 2;
    static uint32_t drawn;
    const uint32_t now = plat_ms();
    const int back = now - drawn > 200u;     /* back after a while away: every strand from now (as lk_curve) */
    int g, j, i;
    drawn = now;
    for (g = 0; g < DR_NGROUPS; g++) {         /* each drone's last six captures, smoothed, scaled to its peak */
        float m = 0.0f, k;
        for (i = 0; i < DR_SCOPE_N; i++)
            m = fm_maxf(m, fm_fabsf(dr_scope[g][i]));
        lk_peak[g] = m > lk_peak[g] || back ? m : lk_peak[g] + (m - lk_peak[g]) * 0.03f;
        k = (float)half / fm_maxf(lk_peak[g], 0.05f);
        for (j = 0; j < LK_STRANDS - 1; j++)
            for (i = 0; i < DR_SCOPE_N; i++)
                lk_hist[g][j][i] = lk_hist[g][j + 1][i];
        for (i = 0; i < DR_SCOPE_N; i++) {     /* smoothed as draw_scope's (raw captures jump) */
            sc_disp[g][i] += back ? dr_scope[g][i] - sc_disp[g][i] : (dr_scope[g][i] - sc_disp[g][i]) * 0.45f;
            lk_hist[g][LK_STRANDS - 1][i] = (int8_t)fm_clampf(sc_disp[g][i] * k, (float)-half, (float)half);
            if (back)
                for (j = 0; j < LK_STRANDS - 1; j++)
                    lk_hist[g][j][i] = lk_hist[g][LK_STRANDS - 1][i];
        }
    }
    lk_pitch_lanes();
    for (i = 0; i < 4; i += 2)                 /* a pitch knob turning: its fine tuning, SEL's job, and how far
                                                * it has the knob off the Tuning's notes ("fine +3"; Evan,
                                                * 2026-11-07: on the other Tunings the note's own cents hid it) */
        if (lit(i)) {
            const int p = knob_param(i), off = p >= 0 ? proj.tun_off[tun_i(p)] : 0;
            char t[12], *q = scopy(t, "fine ");
            if (off)
                *q++ = off > 0 ? '+' : '-';
            itoa_u((uint32_t)(off < 0 ? -off : off), q);
            lk_sel_tag(i, t, (int)(ui.btn >> B_SEL & 1u));
        }
}

/* -------------------------------- Drones' picture (Drones 2's until v0.3) --- */
/* each drone's filter curve (its resonance's peak growing) as six strands, the last six pictures' cutoffs (an LFO or
 * Drift on it fans them), in place at any level, closing up and dimming toward silence (Evan, 2026-11-02); its
 * level in dB under it */

/* one drone's filter curve, five strands of the last pictures' cutoffs, closing up and dimming toward silence; silent,
 * one thin gray line where it was (Drones, and Pitch while a Reso knob turns) */
static void lk_curve(int g, int32_t x0, int32_t top, int32_t bot)
{
    const int32_t h = bot - top;
    static uint32_t drawn[DR_NGROUPS];
    const uint32_t now = plat_ms();
    float br, cl;
    int j, i;
    for (j = 0; j < LK_STRANDS - 1; j++)        /* back after a while away (another page): all its strands from now,
                                                 * or they'd come in from where it was last drawn, a frame each (Evan,
                                                 * 2026-11-10: tracers) */
        lk_cut_hist[g][j] = now - drawn[g] > 200u ? dr_cut[g] : lk_cut_hist[g][j + 1];
    lk_cut_hist[g][LK_STRANDS - 1] = dr_cut[g];
    drawn[g] = now;
    if (!lk_heard(g, &br, &cl)) {              /* silent: the curve as one thin gray line, where it was */
        int32_t py = 0, yy;
        for (i = 0; i <= 50; i++) {
            const float d = filt_db(g, lk_cut_hist[g][LK_STRANDS - 1], 100.0f * (float)i / 50.0f);
            yy = bot - LK_BDY - (int32_t)((fm_clampf(d, -36.0f, 18.0f) + 36.0f) / 54.0f * (float)(h - 5 * LK_BDY));
            if (i)
                cv_line(x0 + 2 * (i - 1), py, x0 + 2 * i, yy, LK_UNLIT);
            py = yy;
        }
        return;
    }
    for (j = 1; j < LK_STRANDS; j++) {         /* five (Evan, 2026-11-02: one fewer, the same ramp), closing up and
                                                * dimming near silence: the oldest first, deep; the newest last, light */
        int16_t y[51];
        const int32_t oy = (int32_t)((float)(LK_BDY * j) * cl + (float)LK_BDY * (1.0f - cl) + 0.5f);
        for (i = 0; i <= 50; i++) {
            const float d = filt_db(g, lk_cut_hist[g][j], 100.0f * (float)i / 50.0f);
            y[i] = (int16_t)(bot - oy - (int32_t)((fm_clampf(d, -36.0f, 18.0f) + 36.0f) / 54.0f *
                                                  (float)(h - 5 * LK_BDY)));   /* in place at any level (Evan,
                                                                                 * 2026-11-02: it sank as it got quiet) */
        }
        lk_plot(x0, y, 51, lk_mix(0x07060Bu, lk_ramp888(g, (float)(j - 1) / (float)(LK_STRANDS - 2)), br));
    }
}

static int lk_drone_pitch(int g)               /* a drone's pitch knob as set (drone II with the link: I's plus the gap) */
{
    const int c1 = proj.par[DR_GP(0, GP_PITCH)];
    return g == 0 ? c1 : proj.par[P_PLINK] ? c1 + proj.par[P_PLINK_OFF] : proj.par[DR_GP(1, GP_PITCH)];
}

static void lk_pic_drones2(void)
{
    const int32_t top = 2 + (int32_t)LK_F_DRONE.h + 4, bot = LK_PIC_H - (int32_t)LK_F_SMALL.h - 6;
    int g;
    lk_halves();
    for (g = 0; g < DR_NGROUPS; g++) {         /* the filter's mode beside the drone's name, and its key (Evan,
                                                * 2026-11-02: the curve shows it, the key says where), as Sub · Drive;
                                                * at the half's right its note, small, read-only (Evan, 2026-11-08: so
                                                * the main page says where the drones are) */
        static const char *const MODE[3] = {"LP", "BP", "HP"};
        const int32_t base = 2 + LK_B(LK_F_DRONE), x1 = (g ? 130 : 10) + text_w(&LK_F_DRONE, g ? "II" : "I") + 6;
        const int m = gpar(g, GP_MODE);
        char t[16], *q;
        const int32_t ke = lk_key(cv_text(x1, base - LK_B(LK_F_SMALL), &LK_F_SMALL, MODE[(unsigned)m < 3u ? m : 0],
                                          LK_DRONE[g]) + 5, base, LK_BKEY[g ? 7 : 2]);
        const felucca_font_t *f;
        dr_param_text(DR_GP(g, GP_PITCH), lk_drone_pitch(g), t);
        for (q = t; *q && *q != ' '; q++)      /* the note; its cents are the Pitch page's */
            ;
        *q = 0;
        f = (g ? 230 : 112) - text_w(&LK_F_SMALL, t) >= ke + 4 ? &LK_F_SMALL : &FONT_U2;   /* too wide for the key
                                                * box beside it ("F#5", "2.7Hz"): the units' size (Evan's rule) */
        cv_text((g ? 230 : 112) - text_w(f, t), base - (f == &FONT_U2 ? LK_B(FONT_U2) : LK_B(LK_F_SMALL)), f, t,
                LK_DRONE[g]);
    }
    for (g = 0; g < DR_NGROUPS; g++) {
        const int32_t x0 = g ? 130 : 10;
        const float l = lk_level(g), db = l > 1e-4f ? 6.0206f * fm_log2f(l) : -99.0f;
        char t[12];
        lk_curve(g, x0, top, bot);
        if (db > -60.0f) {                     /* "-10 dB" */
            char *q = t;
            *q++ = '-';
            itoa_u((uint32_t)(int)(-db + 0.5f), q);
            while (*q)
                q++;
            scopy(q, " dB");
            if (db > -0.5f)
                scopy(t, "0 dB");
        } else {
            scopy(t, ui.playing ? "silent" : "stopped");
        }
        cv_text(x0 + 2, LK_PIC_H - (int32_t)LK_F_SMALL.h - 2, &LK_F_SMALL, t, LK_DRONE[g]);
    }
}

/* ----------------------------------------------------- Osc's picture --- */
/* each drone's wave, one 2 px line in its color (Evan, 2026-11-02: strands are for what moves; here they read as a
 * lo-fi band): X-Wave morphs it sine, triangle, saw, square; Width changes it only near square, as it does the sound.
 * About a third of the picture's height: lower than before, not filling it (Evan, 2026-11-02) */
static const char *lk_unheard(int p);
static const felucca_font_t *lk_name_font(const char *s);

/* each drone's last wave heard, scaled to its peak (Osc's engines), kept on every page: a drone that goes out or
 * silent away from Osc still shows there what it was, thin and gray (121), not the capture gone flat; flat once
 * another engine is picked while it's out (its wave can't be known until it's heard) */
static int8_t lk_osc_wave[DR_NGROUPS][51];  /* -127..127, as lk_hist (bytes, not floats: 102 B) */
static int8_t lk_osc_eng[DR_NGROUPS] = {-1, -1};
static void lk_osc_keep(void)
{
    int g, i;
    for (g = 0; g < DR_NGROUPS; g++) {
        float br, cl, m = 1e-3f;
        const int en = proj.par[P_PL_ENG_0 + g];
        if (!lk_heard(g, &br, &cl) || cl < 1.0f) {   /* kept from clearly heard (over ~-34 dB): a fading tail's
                                                      * capture is mostly the engine winding down */
            if (en != lk_osc_eng[g])
                for (i = 0; i <= 50; i++)
                    lk_osc_wave[g][i] = 0;
            continue;
        }
        lk_osc_eng[g] = (int8_t)en;
        for (i = 0; i < DR_SCOPE_N; i++)
            m = fm_maxf(m, fm_fabsf(dr_scope[g][i]));
        for (i = 0; i <= 50; i++)
            lk_osc_wave[g][i] = (int8_t)fm_clampf(dr_scope[g][i * (DR_SCOPE_N - 1) / 50] / m * 127.0f, -127.0f, 127.0f);
    }
}

#define LK_OSC_RUN 2000.0f                   /* ms a cycle: Wave's shape running along */
static void lk_pic_osc(void)
{
    const int32_t top = 2 + (int32_t)LK_F_DRONE.h + 4,
                  half = (LK_PIC_H - top - 16 - LK_OSC_TAG_UP) / 2;   /* the waves centered between the engine's
                                                * name and the SEL boxes (Evan, 2026-11-27): 7 px up, 11 px either
                                                * side */
    int g, i;
    lk_halves();
    for (g = 0; g < DR_NGROUPS; g++) {
        const int32_t x0 = g ? 130 : 10;
        const float x = xw_now(g);             /* as heard: an LFO on X-Wave changes the shape (Evan, 2026-11-08) */
        const float pw = pw_of(g);
        int16_t y[51];
#if OM_PLAITS
        {   /* THE ENGINE (0.4, Figma 510:2): named beside the drone's numeral, in its color (a long name a size down,
             * then squeezed, as the cards' names); its SEL box, after it until row 128 (2026-11-27), is over KNOB 1 / 3
             * now (lk_sel_col): a box up here named no knob (Evan: "doesn't tell you which knob") */
            const int sh = pl_shown(g), en = proj.par[P_PL_ENG_0 + g];
            const char *nm = DR_ENG_NAME[sh];
            /* the room is the half's: SEL's box is off the name since #141, so every name one size (Evan,
             * 2026-11-28: "Wavetable" had been the one drawn smaller) */
            const int32_t nx = x0 + (g ? 20 : 14), rx = g ? 238 : 118;
            const int32_t room = rx - nx - 5;
            const felucca_font_t *nf = text_w(&LK_F_SMALL, nm) <= room ? &LK_F_SMALL : &FONT_Q17;
            cv_track = 0;                      /* squeezed a pixel a letter (text_w counts the squeeze); on drone II's
                                                * half, narrower by its numeral, two if still too wide ("Wavetable") */
            if (text_w(nf, nm) > room) {
                cv_track = -1;
                if (g && text_w(nf, nm) > room)
                    cv_track = -2;
            }
            cv_text(nx, 2 + LK_B(LK_F_DRONE) - lk_fbase(nf), nf, nm, LK_DRONE[g]);
            cv_track = 0;
            if (en > PL_OURS && en < PL_NENG) {   /* an engine: its wave as heard (the capture Pitch reads: two
                                                   * cycles), as a bundle as X-Wave's; out or silent, the last wave
                                                   * heard, thin and gray (the capture goes flat) */
                for (i = 0; i <= 50; i++)
                    y[i] = (int16_t)(top + half - 5 * LK_BDY / 2 - 7 - (int32_t)((float)lk_osc_wave[g][i] * (1.0f / 127.0f) * (float)half * 0.4f));
                lk_bundle_heard(x0, y, 51 - 5 * LK_BDX / 2, g, LK_BDX, LK_BDY);
                continue;
            }
        }
#endif
        {   /* Wave: its shape as Wave and Width set it, running along a cycle every LK_OSC_RUN ms while heard, so
             * it lives as the engines' captures do (Evan, 2026-11-27: "it's not consistent to have wave stationary
             * and the other engines move"); still while out or silent, as their last capture is */
            static float run[DR_NGROUPS];
            static uint32_t last[DR_NGROUPS];
            float br, cl;
            const uint32_t now = plat_ms(), dt = now - last[g];
            last[g] = now;
            if (lk_heard(g, &br, &cl) && dt < 200u) {
                run[g] += (float)dt * (1.0f / LK_OSC_RUN);
                run[g] -= (float)(int)run[g];
            }
            {   /* RIGID (ledger 152, Evan 2026-11-30: "vertical ... black and white lines on the wave form as it moves
                 * ... a little staticy"): sampled anywhere along the cycle, each frame put the saw's drop and the
                 * slopes' 1 px steps somewhere new, and the back strands' drops came and went. Sampled at the same
                 * 25 points a cycle every frame, the shape is the same; it moves whole pixels (the half's ends a
                 * pixel in and out), so nothing in it changes but its place */
                const int32_t px = (int32_t)(run[g] * 50.0f), k = px >> 1;
                for (i = 0; i <= 50; i++)
                    y[i] = (int16_t)(top + half - 5 * LK_BDY / 2 - 7
                                     - (int32_t)(xwave_atf(x, pw, (float)((i + k) % 25) * (1.0f / 25.0f)) * (float)half * 0.4f));
                lk_bundle_heard(x0 + 1 - (px & 1), y, 51 - 5 * LK_BDX / 2, g, LK_BDX, LK_BDY);
            }
        }
    }
    for (i = 0; i < 4; i++) {                  /* Width without a square in the wave: why, above it */
        const int p = knob_param(i);
        const char *why = p < 0 || (ui.btn >> B_SEL & 1u) ? 0 : lk_unheard(p);
        if (why)
            lk_why_tag(i, why);
    }
}

/* ------------------------------------------------ Sub · Drive's picture --- */
/* two lanes a drone, like two mixer channels: "osc" the oscillators' wave, "sub" the sub's (the wave SEL + Osc/Sub
 * picks), each as large as its share of the equal-power crossfade (the engine's sqrt(1 - mix), sqrt(mix)), then the
 * drive's soft clip as the engine's (drv = 0.5 * 2^(drive / 20), tanh(drv x) / tanh(drv)): the peaks stay, the shape
 * fattens. One line a lane, 2 px across its edges too (Evan, 2026-11-02: the drawings are small) */
static float lk_sub_at(int w, float ph)        /* the sub's waves: Square, Sine, Triangle, Saw */
{
    switch (w) {
    case 1: return fm_sin_turns(ph);
    case 2: return ph < 0.5f ? 4.0f * ph - 1.0f : 3.0f - 4.0f * ph;
    case 3: return 1.0f - 2.0f * ph;
    default: return ph < 0.5f ? 1.0f : -1.0f;
    }
}

/* Sub · Drive's strands (Evan, 2026-11-02): as many as the drive is fat, 4 at Drive 0 to 6 from 60 (Evan: from 3 the drive outweighed the crossfade), gliding (the
 * next one fades in, the colors slide along the ramp, so it always spans the whole ramp); 3 px apart, closing up
 * into one line as the lane's share (v0) nears 0, so nothing jumps on the way to the thin "off" line */
static void lk_drive_bundle(int32_t x0, const int16_t *y, int n, int g, float drive, float v0, float bright)
{
    const float nf = 4.0f + 2.0f * fm_clampf(drive / 60.0f, 0.0f, 1.0f), sp = 3.0f * fm_minf(1.0f, v0 / 0.15f);
    const int nn = (int)(nf + 0.999f);
    int j, i;
    for (j = nn - 1; j >= 0; j--) {            /* the deepest, furthest down, first; the light one in front */
        const float t = 1.0f - (float)j / (nf - 1.0f), a = j + 1 <= (int)nf ? 1.0f : nf - (float)(int)nf;
        const int32_t oy = (int32_t)((float)j * sp - (nf - 1.0f) * sp * 0.5f + 0.5f);
        const uint16_t c = lk_mix(0x07060Bu, lk_ramp888(g, fm_clampf(t, 0.0f, 1.0f)), bright * a);
        for (i = 1; i < n; i++) {
            cv_line(x0 + 2 * (i - 1), y[i - 1] + oy, x0 + 2 * i, y[i] + oy, c);
            cv_line(x0 + 2 * (i - 1), y[i - 1] + oy + 1, x0 + 2 * i, y[i] + oy + 1, c);
        }
    }
}

static void lk_pic_source(void)
{
    const int32_t top = 2 + (int32_t)LK_F_DRONE.h + 2, bot = LK_PIC_H - (int32_t)LK_F_SEL.h - 6;   /* over the tags */
    const int32_t lane = (bot - top) / 2, amp = lane / 4;   /* half its lane (Evan, 2026-11-02) */
    int g, i, k;
    lk_halves();
    for (g = 0; g < DR_NGROUPS; g++) {         /* the sub's octave beside the drone's name, and its key (Evan,
                                                * 2026-11-02: players didn't know what it was or where) */
        const int32_t base = 2 + LK_B(LK_F_DRONE), x1 = (g ? 130 : 10) + text_w(&LK_F_DRONE, g ? "II" : "I") + 6;
        char t[12];
        dr_param_text(DR_GP(g, GP_SUBOCT), gpar(g, GP_SUBOCT), t);
        lk_key(cv_text(x1, base - LK_B(LK_F_SMALL), &LK_F_SMALL, t, LK_DRONE[g]) + 5, base, LK_BKEY[g ? 6 : 1]);
    }
    for (g = 0; g < DR_NGROUPS; g++) {
        const int32_t x0 = g ? 130 : 10;
        const float mix = (float)gpar(g, GP_MIX) * 0.01f, drv = 0.5f * fm_exp2f((float)gpar(g, GP_DRIVE) * 0.05f);
        const float share[2] = {fm_sqrtf(1.0f - mix), fm_sqrtf(mix)}, td = fm_tanhf(drv);
        const float x = xw_now(g);             /* the osc lane as heard (an LFO on X-Wave); the sub's own wave */
        const int sw = proj.par[g ? P_SUBW_1 : P_SUBW_0];
        const float pw = pw_of(g);
        float br, cl;
        const int heard = lk_heard(g, &br, &cl);   /* the drone out or silent: each lane one thin gray line */
        for (k = 0; k < 2; k++) {              /* osc above, sub below */
            const int32_t yc = top + lane * k + lane / 2;
            cv_text(x0, yc - (int32_t)LK_F_TAG.h / 2, &LK_F_TAG, k ? "sub" : "osc", LK_LABEL);
            {   /* the wave after its lane's name, dimming toward its share's 0, most of the change near it; at 0 one
                 * thin dim line, plainly off (Evan, 2026-11-02) */
                const float v0 = k ? mix : 1.0f - mix, d = 1.0f - v0;
                int16_t y[37];
                for (i = 0; i <= 36; i++) {
                    float ph = 2.0f * (float)i / 36.0f, v;
                    ph -= (float)(int)ph;
                    v = share[k] * (k ? lk_sub_at(sw, ph) : xwave_atf(x, pw, ph));
                    y[i] = (int16_t)(yc - (int32_t)(fm_tanhf(drv * v) / td * (float)amp));
                }
                if (v0 < 0.005f)
                    cv_rect(x0 + 28, yc, 72, 1, LK_UNLIT);
                else if (!heard)
                    lk_thin(x0 + 28, y, 37);
                else                           /* the strands close up as the drone's level falls, as its share's */
                    lk_drive_bundle(x0 + 28, y, 37, g, (float)gpar(g, GP_DRIVE), fm_minf(v0, 0.15f * cl),
                                    (0.35f + 0.65f * (1.0f - d * d * d)) * br);
            }
        }
    }
    for (i = 0; i < 4; i += 2) {               /* each Osc/Sub knob's second job: the sub's wave */
        char t[16];
        const int ps = sel_job(ui.view, i), held = (int)(ui.btn >> B_SEL & 1u);
        if (held) {                            /* SEL held: the job it returns to, "mix 40" */
            char *q = scopy(t, "mix ");
            itoa_u((uint32_t)proj.par[knob_own(i)], q);
        } else {
            dr_param_text(ps, proj.par[ps], t);
        }
        lk_sel_tag(i, t, held);
    }
}

/* ---------------------------------------------------- Life's pictures --- */
static uint32_t lk_rnd(uint32_t x);

/* four drawings, one above each knob, each filling its column, all moving; a global page, so the neutral ramp
 * (Character's harmonics are the drones', in theirs) */
static void lk_box(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)   /* an outline, 1 px */
{
    cv_rect(x, y, w, 1, c);
    cv_rect(x, y + h - 1, w, 1, c);
    cv_rect(x, y, 1, h, c);
    cv_rect(x + w - 1, y, 1, h, c);
}

/* FEEDBACK: rings feeding on themselves, one a 20 (up to five), each shaped by one cycle of drone I's sound as it is
 * now, breathing with the loop's share of the sound (dr_fb); the outer ones fainter. From 70, where it sings, they
 * stop fading and spread to the column's edge, the outer ring a thin red one rippling calmly (six bumps) */
static void lk_life_fb(int32_t cx, int32_t cy)
{
    const int fb = proj.par[P_FEEDBACK], n = (fb + 10) / 20, sing = fb >= 70;
    const float t = (float)plat_ms() * 0.001f, br = 0.8f + 0.2f * fm_clampf(dr_fb, 0.0f, 1.0f);
    const float rmax = sing ? 26.0f : 10.0f + 14.0f * (float)fb / 70.0f;
    float m = 0.05f, w[33];
    int k, j;
    for (j = 0; j < DR_SCOPE_N / 2; j++)
        m = fm_maxf(m, fm_fabsf(dr_scope[0][j]));
    for (j = 0; j <= 32; j++)                  /* one cycle of drone I (the scope spans about two) */
        w[j] = dr_scope[0][(j % 32) * (DR_SCOPE_N / 2) / 32] / m;
    if (!n) {                                  /* off: a small still ring */
        int16_t px = 0, py = 0;
        for (j = 0; j <= 16; j++) {
            const int16_t x = (int16_t)(cx + (int32_t)(3.0f * fm_cosf(0.3926991f * (float)j)));
            const int16_t y = (int16_t)(cy + (int32_t)(3.0f * fm_sinf(0.3926991f * (float)j)));
            if (j)
                cv_line(px, py, x, y, LK_UNLIT);
            px = x;
            py = y;
        }
        return;
    }
    for (k = 1; k <= n; k++) {
        const int red = sing && k == n;
        const float r0 = rmax * br * (float)k / (float)n;
        const uint16_t c = red ? LK_RED : lk_ramp(LK_G, sing ? 1.0f : 1.0f - 0.7f * (float)(k - 1) / (float)n);
        int32_t px = 0, py = 0;
        for (j = 0; j <= 32; j++) {
            const float a = 0.19634954f * (float)j;
            const float r = r0 * (1.0f + 0.14f * w[j]) + (red ? 1.6f * fm_sinf(6.0f * a + 1.5f * t) : 0.0f);
            const int32_t x = cx + (int32_t)(r * fm_cosf(a)), y = cy + (int32_t)(r * fm_sinf(a));
            if (j) {
                cv_line(px, py, x, y, c);
                if (!red)                      /* 2 px, the red ring 1 (thin) */
                    cv_line(px, py + 1, x, y + 1, c);
            }
            px = x;
            py = y;
        }
    }
}

/* a soft pixel: c at a share a (0..1) of its brightness, the brighter of it and what's there kept (on the black
 * ground that is the edge of a line drawn smooth) */
static void lk_soft_px(int32_t x, int32_t y, uint16_t c, float a)
{
    uint32_t i, o, r, g, b;
    y += cv_oy;
    if ((uint32_t)x >= cv_w || y < cv_y0 || y >= cv_y1)
        return;
    i = (uint32_t)y * cv_w + (uint32_t)x;
    o = swap16(cv_px[i]);
    r = (uint32_t)((float)(c >> 11) * a);
    g = (uint32_t)((float)(c >> 5 & 63u) * a);
    b = (uint32_t)((float)(c & 31u) * a);
    if (r < (o >> 11)) r = o >> 11;
    if (g < (o >> 5 & 63u)) g = o >> 5 & 63u;
    if (b < (o & 31u)) b = o & 31u;
    cv_px[i] = swap16((uint16_t)(r << 11 | g << 5 | b));
}

/* a 1 px smooth line, mostly upright (each row split between the two pixels it crosses) */
static void lk_soft_vline(float x0, int32_t y0, float x1, int32_t y1, uint16_t c)
{
    const int32_t n = y1 > y0 ? y1 - y0 : y0 - y1, sy = y1 > y0 ? 1 : -1;
    int32_t k;
    for (k = 0; k <= n; k++) {
        const float x = x0 + (x1 - x0) * (n ? (float)k / (float)n : 0.0f), f = x - fm_floorf(x);
        lk_soft_px((int32_t)fm_floorf(x), y0 + sy * k, c, 1.0f - f);
        lk_soft_px((int32_t)fm_floorf(x) + 1, y0 + sy * k, c, f);
    }
}

/* DRIFT: a flame, nine smooth 1 px strands from one root, opening toward the tip (widest two-thirds up, up to 3.5 px
 * apart) and swaying as one bundle, a little apart in phase, more toward the tip; the ones behind dimmer. The opening
 * and the sway grow evenly with Drift (Evan, 2026-11-02: an even spread from 1 to 100); the motion from the clock
 * (never a rhythm). At 0 one still line */
static void lk_life_drift(int32_t cx, int32_t top, int32_t bot)
{
    const float d = (float)proj.par[P_DRIFT] * 0.01f, t = (float)plat_ms() * 0.001f, spin = t * (0.25f + 0.5f * d);
    const int ns = d > 0.0f ? 9 : 1;
    int j, i;
    for (j = 0; j < ns; j++) {
        const float o = ns > 1 ? (float)j - 4.0f : 0.0f;
        float px = 0.0f;
        int32_t py = 0;
        for (i = 0; i <= 24; i++) {
            const float h = (float)i / 24.0f, a = 0.6981317f * (float)j + 3.0f * h + spin;
            const float sw = 0.6f * fm_sinf(t * 0.53f + 0.35f * (float)j + 4.0f * h) +
                             0.4f * fm_sinf(t * 0.29f + 0.6f * (float)j + 6.5f * h);
            const float x = (float)cx + (0.15f + 0.85f * d) * o * 0.55f * (3.0f + 7.0f * fm_sinf(2.8f * h)) * h +
                            d * sw * 14.0f * h * fm_sqrtf(h);
            const int32_t y = bot - (int32_t)((float)(bot - top) * h);
            if (i)
                lk_soft_vline(px, py, x, y, lk_ramp(LK_G, ns > 1 ? 0.6f + 0.4f * fm_sinf(a) * h : 1.0f));
            px = x;
            py = y;
        }
    }
}

/* AGE: drone I's saw worn as heard (Age's 20 s wear-in, never the knob): its corners round off as the highs go, six
 * strands bending with the wow and fraying with the flutter (both drawn larger than heard, to be seen), hiss specks
 * coming in, dimming as it darkens. Sharp, bright and single at 0 */
static void lk_life_age(int32_t x0, int32_t cy, int32_t top, int32_t bot)
{
    float ph;
    const float a = dr_age_now(&ph), k = 1.0f - 0.75f * a, tw = 6.2831853f * ph;
    const int ns = a > 0.01f ? 6 : 1;
    int j, i;
    for (j = 0; j < ns; j++) {
        const float fl = a * (0.7f * fm_sinf(tw * 5.7f + 1.3f * (float)j) +
                              0.3f * fm_sinf(tw * 8.9f + 2.9f * (float)j));
        const uint16_t c = lk_ramp(LK_G, (1.0f - 0.7f * a) * (ns > 1 ? 0.4f + 0.6f * (float)j / 5.0f : 1.0f));
        float r = 0.0f;
        int32_t px = 0, py = 0;
        for (i = -10; i <= 26; i++) {
            const float x = (float)i / 13.0f;
            float u = x + a * (0.24f / 14.0f * (float)AGE_WOW) * fm_sinf(tw * 0.21f + 0.9f * x) + 0.06f * fl, sv;
            u -= (float)(int)(u + 8.0f) - 8.0f;
            sv = 1.0f - 2.0f * u;
            r += (sv - r) * k;
            if (i >= 0) {
                const int32_t xx = x0 + 2 * i, yy = cy - (int32_t)(r * 20.0f + 3.0f * fl);
                if (i) {
                    cv_line(px, py, xx, yy, c);
                    cv_line(px, py + 1, xx, yy + 1, c);
                }
                px = xx;
                py = yy;
            }
        }
    }
    for (i = 0; i < (int)(a * 30.0f); i++) {   /* hiss */
        const uint32_t hv = lk_rnd((uint32_t)i * 0x9E3779B9u ^ ui.frame / SCOPE_EVERY * 0x85EBCA6Bu);
        cv_rect(x0 + (int32_t)(hv % 52u), top + (int32_t)((hv >> 8) % (uint32_t)(bot - top)), 1, 1, LK_LABEL);
    }
}

/* Character's saw at x (cycles), bowed as its asym bends it (the DC out, as the engine's) */
static float lk_chr_saw(float x, float chr)
{
    float u = x - fm_floorf(x), sv = 1.0f - 2.0f * u;
    return sv + 1.4f * CHR_ASYM * chr * (0.6666667f - sv * sv);
}

/* CHARACTER: ruler to hand (Evan, 2026-11-02). Each drone's wave, two cycles running: a crisp thin line at 0; at 100
 * drawn by hand, thick and soft, its corners round and the stroke trembling with the jitter. Drone I's stroke filled,
 * glowing (its ramp's pale end at the core, amber at the edges); drone II's outlined, in its own ramp */
static void lk_life_char(int32_t x0, int32_t cy, int32_t top, int32_t bot)
{
    const float chr = (float)proj.par[P_CHAR] * 0.01f, k = 1.0f - 0.8f * chr, t = (float)plat_ms() * 0.001f;
    const float amp = (float)(bot - top) * 0.36f;
    int g, i, j;
    for (g = 0; g < DR_NGROUPS; g++) {
        float r = 0.0f, br, cl;
        int32_t py = 0, pw = 2;
        const int heard = lk_heard(g, &br, &cl);   /* out or silent: one thin gray line (121) */
        for (i = -14; i < 52; i++) {
            const float x = (float)i / 26.0f + t * (0.3f + 0.1f * (float)g) + 0.37f * (float)g;
            const uint32_t hv = lk_rnd((uint32_t)(i + 64) * 0x9E3779B9u ^ (uint32_t)g ^
                                       ui.frame / SCOPE_EVERY * 0x85EBCA6Bu);
            const float tr = chr * 1.5f * ((float)(hv & 255u) / 127.5f - 1.0f);
            const int32_t w = 2 + (int32_t)(chr * (6.0f + (float)((hv >> 8) & 1u)));   /* 2 px at 0, 8-9 at 100 */
            r += (lk_chr_saw(x, chr) - r) * k;
            if (i >= 0) {
                const int32_t xx = x0 + i, yy = cy - (int32_t)(r * amp + tr);
                if (!heard) {
                    if (i)
                        cv_line(xx - 1, py, xx, yy, LK_UNLIT);
                } else if (g == 0) {
                    for (j = 0; j < w; j++) {  /* the core pale, the edges amber */
                        const float e = fm_fabsf((float)j - 0.5f * (float)(w - 1)) / (0.5f * (float)w);
                        if (i)
                            cv_line(xx - 1, py - pw / 2 + j * pw / w, xx, yy - w / 2 + j, lk_ramp_br(0, 1.0f - e, br));
                    }
                } else if (i) {
                    if (w < 4) {               /* thin: one line */
                        cv_line(xx - 1, py, xx, yy, lk_ramp_br(1, 0.75f, br));
                        cv_line(xx - 1, py + 1, xx, yy + 1, lk_ramp_br(1, 0.75f, br));
                    } else {                   /* thick: its stroke's two edges */
                        cv_line(xx - 1, py - pw / 2, xx, yy - w / 2, lk_ramp_br(1, 0.6f, br));
                        cv_line(xx - 1, py + pw / 2, xx, yy + w / 2, lk_ramp_br(1, 0.6f, br));
                    }
                }
                py = yy;
                pw = w;
            }
        }
    }
}

static void lk_pic_life(void)
{
    const int32_t top = 6, bot = LK_PIC_H - 6, cy = (top + bot) / 2;
    lk_life_fb(8 + 28, cy);
    lk_life_drift(64 + 28, top, bot);
    lk_life_char(120 + 2, cy, top, bot);
    lk_life_age(176 + 2, cy, top, bot);
}

/* ------------------------------------------------------ Tone's picture --- */
static uint32_t lk_rnd(uint32_t x)            /* a well-mixed hash (the snow, the hiss) */
{
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    return x ^ x >> 16;
}

/* THE NOISE PAGES (0.4; Figma 523:2, its pictures from the engine's formulas): each half a pitch axis, the drone's note
 * -1 oct at its left to +5 oct at its right, 18 px an octave; up the level, each source's own range (Filtered 36 dB,
 * Particle 24, white-pink 36) under its peak. Filtered: stmlib's SVF (Filter low-pass .. band-pass .. high-pass, Reso
 * its q) on the noise's note (the octave over the drone), times the held sample's envelope (Clock); Particle: its drops'
 * band-pass around the note, spread by Scatter (48 Scatter^2 semitones), narrowed by Ring, under Particle's low-pass on
 * the note; white-pink flat .. -3 dB an octave (Color), not tuned. Specks inside: snow, each changing once in seven
 * pictures (no buffer: from a hash); Particle's drops anew each picture, as many as Density gives; Clock's held samples
 * long specks */
#define LK_NZ_N 55                           /* the curve's points, 2 px apart: 108 px */
#define LK_NZ_OCT 21.6f                      /* -1 .. +4 oct (Evan, 2026-11-26, ledger 125: at -1 .. +5 the noise sat
                                              * in a few px; the noise's note goes to +3) */
#define LK_NZ_RQ 20.0f                       /* Filtered: the shape at the engine's q up to this Reso (q 2) */
#define LK_NZ_RES 0.35f                      /* and the resonance past it a peak, this share of the height at Reso
                                              * 100, the shape under it the rest (at the engine's q, from Reso 75 it was
                                              * a 1 px needle and Filter and Clock changed nothing seen) */
static float lk_rndf(uint32_t x) { return (float)(lk_rnd(x) & 0xFFFFu) * (1.0f / 65535.0f); }
static float lk_bp2(float f, float q)        /* a band-pass's |H|^2 at f (fc 1), its peak 1 */
{
    const float a = 1.0f - f * f, b = f / q;
    return b * b / (a * a + b * b);
}
static float lk_lp2(float f, float q)        /* a low-pass's |H|^2 */
{
    const float a = 1.0f - f * f, b = f / q;
    return 1.0f / (a * a + b * b);
}
#if OM_PLAITS
/* the source's shape (|H|^2, not yet normalised) at p octaves over drone g's note; Particle's average over its drops */
static float lk_nz_raw(int g, int src, float p)
{
    const float oct = (float)proj.par[P_NZ_OCT_0 + g], fo = fm_exp2f(p - oct);
    if (src == DR_NZ_FILTERED) {
        /* the shape at the engine's q up to Reso LK_NZ_RQ; past it the q stays and the rest is drawn as a peak (lk_nz_half) */
        const float q = 0.5f * fm_exp2f(fm_minf((float)proj.par[P_NZ_RESO_0 + g], LK_NZ_RQ) * 0.1f);
        const float m = (float)proj.par[P_NZ_FILT_0 + g] * 0.01f;
        const float hg = fm_minf(1.0f - 2.0f * m, 0.0f), bg = 1.0f - 2.0f * fm_fabsf(m - 0.5f), lg = fm_maxf(1.0f - 2.0f * m, 0.0f);
        const float re = lg - hg * fo * fo, im = bg * fo;   /* (lg LP + bg BP + hg HP) over the SVF's d, BP s / d */
        const float x = 3.1415927f * fm_exp2f((dr_pitch[g] + 12.0f * p - 1.28f * nz_now(P_NZ_CLOCK_0 + g, dr_nz_clock[g])) * (1.0f / 12.0f));
        const float a = 1.0f - fo * fo, b = fo / q;
        return (re * re + im * im) / (a * a + b * b) / (1.0f + x * x * (1.0f / 3.0f));   /* the held sample's envelope */
    } else {
        const float q = 0.5f + fm_exp2f(0.1f * (float)proj.par[P_NZ_RING_0 + g]);
        const float sc = (float)proj.par[P_NZ_SCAT_0 + g] * 0.01f, spread = 4.0f * sc * sc;   /* octaves */
        float acc = 0.0f;
        int k;
        for (k = 0; k < 9; k++)
            acc += lk_bp2(fm_exp2f(p - oct - spread * ((float)k * 0.25f - 1.0f)), q);
        return acc * (1.0f / 9.0f) * lk_lp2(fo, 0.5f);
    }
}
#endif
/* the curve of drone g's half: y[] from its level in dB (db[] over LK_NZ_N points, 0 the top), range rng, top..floor
 * scaled by lv (0..1) */
static void lk_nz_y(const float *db, int16_t *y, float rng, int32_t top, int32_t floor, float lv)
{
    int i;
    for (i = 0; i < LK_NZ_N; i++)
        y[i] = (int16_t)(floor - (int32_t)((float)(floor - top) * lv * fm_clampf((db[i] + rng) / rng, 0.0f, 1.0f) + 0.5f));
}
/* the specks under a curve: a 3 px grid, each lit by chance (prob), pink as often as pink says (0..1), w px long */
static void lk_nz_specks(int g, int32_t x0, const int16_t *y, int32_t floor, float prob, float pink, int32_t w,
                         uint32_t when_div, uint32_t salt, float br)
{
    const uint32_t pic = ui.frame / SCOPE_EVERY;
    const uint16_t gray = lk_mix(0x07060Bu, 0x9C9A9Cu, br), rose = lk_mix(0x07060Bu, 0x9C5984u, br);
    const uint32_t lim = (uint32_t)(fm_clampf(prob, 0.0f, 1.0f) * 65535.0f), pk = (uint32_t)(fm_clampf(pink, 0.0f, 1.0f) * 65535.0f);
    int32_t gx, gy;
    for (gx = x0 + 1; gx <= x0 + 104 - w; gx += 3) {
        const int32_t top = y[(gx + 1 - x0) / 2 < LK_NZ_N ? (gx + 1 - x0) / 2 : LK_NZ_N - 1];
        for (gy = floor - 3; gy >= top + 2; gy -= 3) {
            const uint32_t id = (uint32_t)gx | (uint32_t)gy << 8 | (uint32_t)g << 16 | salt << 20;
            const uint32_t when = when_div > 1 ? (pic + lk_rnd(id) % when_div) / when_div : pic;
            const uint32_t hv = lk_rnd(id * 0x9E3779B9u ^ when * 0x85EBCA6Bu);
            if ((hv & 0xFFFFu) < lim)
                cv_rect(gx, gy, w, 2, (hv >> 16) < pk ? rose : gray);
        }
    }
}
/* a half's noise: Noise's (setup 0: as loud as it is, its source's main setting) or Noise setup's (setup 1: the
 * shape on the pitch line, Particle as its drops); both as tall as the level heard (Evan, 2026-11-28: setup's had
 * stood at full height, much taller than Noise's at a low level); setup's at Noise 0 gray at Noise 100's height, so
 * its settings still show */
static void lk_nz_half(int g, int setup)
{
    const int32_t x0 = g ? 126 : 9, top = 28, floor = setup ? 86 : 100;
    const int nv = gpar(g, GP_NOISE), cv = gpar(g, GP_NCOLOR);
    float lv = 1.0f, br, cl;                   /* lv: the height, 0..1 (below) */
    /* out or silent, or its noise at 0 (Noise setup: Evan, 2026-11-28, as the other pages gray a silent part): the
     * edge alone, thin and gray */
    const int heard = lk_heard(g, &br, &cl) && nv > 0;
    uint16_t edge = heard ? lk_ramp_br(g, 0.85f, br) : LK_UNLIT;
    float db[LK_NZ_N];
    int16_t y[LK_NZ_N];
    int i;
#if OM_PLAITS
    const int src = proj.par[P_NZ_SRC_0 + g];
#else
    const int src = 0;
#endif
    if (!setup && nv <= 0)
        return;
    {   /* the height (both pages): the level heard, twice as tall for each 10 dB, over the knob's whole turn (half at
         * 100, full at 200, 3 % at 1); for ours what the drone's filter takes off counts (its peak through it), the
         * Mutable noises are after the filter since 0.4 (Evan, 2026-11-28) */
        float mx = 0.0f, n;
        if (src == DR_NZ_OURS) {
            mx = -99.0f;
            for (i = 0; i < LK_NZ_N; i++) {
                const float pm = dr_pitch[g] + 12.0f * ((float)(2 * i) / LK_NZ_OCT - 1.0f);
                mx = fm_maxf(mx, -3.0f * (float)cv * 0.01f * ((float)(2 * i) / LK_NZ_OCT) - 4.0f +
                                     filt_db(g, dr_cut[g], (pm - 15.486f) * (100.0f / (12.0f * 9.8138f))));
            }
            mx = fm_minf(mx + 4.0f, 0.0f);     /* (ours peaks at -4 dB unfiltered: that is full) */
        }
        n = (float)(nv < 200 ? nv : 200) * 0.005f * fm_powf(fm_exp2f(mx * 0.16609640f), 0.60206f);
        lv = nv > 0 ? 0.03f + 0.97f * n : 0.515f;
        if (!setup) {                          /* brightness with the level, never so dim it reads as out (121) */
            const float a = fm_powf((float)(nv < 100 ? nv : 100) * 0.01f * fm_exp2f(mx * 0.16609640f), 0.60206f);
            br *= 0.65f + 0.35f * a;
            if (heard)
                edge = lk_ramp_br(g, 0.85f, br);
        }
    }
    if (src == DR_NZ_OURS) {                  /* white .. pink, not tuned */
        for (i = 0; i < LK_NZ_N; i++)
            db[i] = -3.0f * (float)cv * 0.01f * ((float)(2 * i) / LK_NZ_OCT) - 4.0f;
    }
#if OM_PLAITS
    else if (src == DR_NZ_PARTICLE && setup) { /* the drops themselves: seven, each its own pitch and loudness, each
                                                * lasting seven pictures, staggered */
        const float q = 0.5f + fm_exp2f(0.1f * (float)proj.par[P_NZ_RING_0 + g]), oct = (float)proj.par[P_NZ_OCT_0 + g];
        const float sc = (float)proj.par[P_NZ_SCAT_0 + g] * 0.01f, spread = 4.0f * sc * sc;
        const uint32_t pic = ui.frame / SCOPE_EVERY;
        int d;
        for (d = 0; d < 7; d++) {
            const uint32_t life = (pic + (uint32_t)d) / 7u, seed = (uint32_t)g << 8 | (uint32_t)d | life << 12;
            const float pd = fm_clampf(oct + spread * (2.0f * lk_rndf(seed) - 1.0f), -0.8f, 3.8f);   /* a drop past
                                                * the axis at its edge, so Scatter 100 keeps them in view */
            const float amp = 0.45f + 0.55f * lk_rndf(seed ^ 0x5A5Au);
            int a = -1, b = -1;
            for (i = 0; i < LK_NZ_N; i++) {
                const float p = (float)(2 * i) / LK_NZ_OCT - 1.0f;
                db[i] = 3.0103f * fm_log2f(fm_maxf(lk_bp2(fm_exp2f(p - pd), q) * amp * amp * lk_lp2(fm_exp2f(p - oct), 0.5f), 1e-9f));
            }
            lk_nz_y(db, y, 24.0f, top, floor, lv);
            {                                  /* its peak, always (Ring 100's needle is narrower than 2 px) */
                const int32_t xd = x0 + (int32_t)((pd + 1.0f) * LK_NZ_OCT + 0.5f);
                const float pdb = 3.0103f * fm_log2f(fm_maxf(amp * amp * lk_lp2(fm_exp2f(pd - oct), 0.5f), 1e-9f));
                const int32_t yp = floor - (int32_t)((float)(floor - top) * lv * fm_clampf((pdb + 24.0f) / 24.0f, 0.0f, 1.0f) + 0.5f);
                if (xd >= x0 && xd <= x0 + 108 && yp < floor)
                    cv_line(xd, floor, xd, yp, edge);
            }
            for (i = 0; i < LK_NZ_N; i++)      /* its visible part, its ends down to the floor */
                if (y[i] < floor) {
                    if (a < 0)
                        a = i;
                    b = i;
                }
            if (a < 0)
                continue;
            if (heard)
                lk_nz_specks(g, x0, y, floor, 0.14f, 0.0f, 2, 1, (uint32_t)d + 1u, 1.0f);
            cv_line(x0 + 2 * a - 2, floor, x0 + 2 * a, y[a], edge);
            for (i = a + 1; i <= b; i++)       /* 1 px: strands that would blend (the spec) */
                cv_line(x0 + 2 * (i - 1), y[i - 1], x0 + 2 * i, y[i], edge);
            cv_line(x0 + 2 * b, y[b], x0 + 2 * b + 2, floor, edge);
        }
        return;
    } else {                                  /* Filtered, or Particle's drops on average */
        float top_raw = 1e-12f;
        for (i = 0; i < LK_NZ_N; i++) {
            db[i] = lk_nz_raw(g, src, (float)(2 * i) / LK_NZ_OCT - 1.0f);
            top_raw = fm_maxf(top_raw, db[i]);
        }
        for (i = 0; i < LK_NZ_N; i++)
            db[i] = 3.0103f * fm_log2f(fm_maxf(db[i] / top_raw, 1e-9f));
    }
#endif
    if (!setup && src == DR_NZ_OURS) {        /* Noise, ours: its shape as heard, through the drone's filter, to its
                                                * own peak (the height above) */
        float mx = -99.0f;
        for (i = 0; i < LK_NZ_N; i++) {
            const float pm = dr_pitch[g] + 12.0f * ((float)(2 * i) / LK_NZ_OCT - 1.0f);
            db[i] += filt_db(g, dr_cut[g], (pm - 15.486f) * (100.0f / (12.0f * 9.8138f)));   /* 20 Hz .. 18 kHz: 0..100 */
            mx = fm_maxf(mx, db[i]);
        }
        for (i = 0; i < LK_NZ_N; i++)
            db[i] -= mx;
    }
#if OM_PLAITS
    {
        const float rr = src == DR_NZ_FILTERED ? fm_maxf((float)proj.par[P_NZ_RESO_0 + g] - LK_NZ_RQ, 0.0f) /
                                                     (100.0f - LK_NZ_RQ) : 0.0f;
        lk_nz_y(db, y, src == DR_NZ_PARTICLE ? 24.0f : 36.0f, top, floor, lv * (1.0f - LK_NZ_RES * rr));
        if (rr > 0.0f) {                       /* the resonance: a peak at the noise's note, growing evenly with Reso */
            const float ic = ((float)proj.par[P_NZ_OCT_0 + g] + 1.0f) * LK_NZ_OCT * 0.5f, bs = 3.0f - 1.5f * rr;
            for (i = 0; i < LK_NZ_N; i++) {
                const float u = ((float)i - ic) / bs;
                if (u > -3.0f && u < 3.0f)
                    y[i] = (int16_t)(y[i] - (int32_t)((float)(floor - top) * lv * LK_NZ_RES * rr *
                                                      fm_exp2f(-1.442695f * u * u) + 0.5f));
            }
        }
    }
#else
    lk_nz_y(db, y, 36.0f, top, floor, lv);
#endif
    {
        float prob = 0.42f, pink = src == DR_NZ_OURS ? (float)cv * 0.01f : src == DR_NZ_FILTERED ? 0.3f : 0.0f;
        int32_t w = 2;
        uint32_t div = 7u;
#if OM_PLAITS
        if (src == DR_NZ_PARTICLE) {          /* Density: drops a second 2^(9.93 D), as many specks, anew each picture */
            prob = 0.04f + 0.81f * (9.926f * nz_now(P_NZ_DENS_0 + g, dr_nz_dens[g]) * 0.01f - 1.0f) / 8.9f;
            div = 1u;
        } else if (src == DR_NZ_FILTERED && setup) {   /* Clock: held samples, longer as it falls under the note */
            const float clk = 1.28f * nz_now(P_NZ_CLOCK_0 + g, dr_nz_clock[g]), note = dr_pitch[g] + 12.0f * (float)proj.par[P_NZ_OCT_0 + g];
            w = clk >= note + 12.0f ? 2 : clk >= note - 12.0f ? 5 : 8;
        }
#endif
        if (heard)
            lk_nz_specks(g, x0, y, floor, fm_clampf(prob, 0.04f, 0.85f), pink, w, div, 0u, br);
    }
    if (heard)
        lk_plot(x0, y, LK_NZ_N, edge);
    else
        lk_thin(x0, y, LK_NZ_N);
}
static void lk_pic_tone(void)
{
    int g;
    lk_halves();
    for (g = 0; g < DR_NGROUPS; g++)
        lk_nz_half(g, 0);
}
/* Noise setup: the pitch line under each half, marked note, +1, +2, +3 oct (Evan's pick, 2026-11-24) */
static void lk_pic_noise2(void)
{
    static const char *const MARK[4] = {"note", "+1", "+2", "+3"};
    int g, k;
    lk_halves();
    for (g = 0; g < DR_NGROUPS; g++) {
        const int32_t x0 = g ? 126 : 9;
        lk_nz_half(g, 1);
        cv_rect(x0, 86, 108, 1, LK_UNLIT);
        for (k = 0; k < 4; k++)
            text_c(x0 + (int32_t)(LK_NZ_OCT * (float)(k + 1)) - (k ? 0 : 2), 89, &FONT_U2, MARK[k], LK_LABEL);   /* 13, as the board's 11-13 */
    }
}

/* ---------------------------------------------------- Partner's picture --- */
/* a Lissajous knot a drone (the spec, Evan 2026-10-31): x the oscillator, y its partner; the interval's nearest small
 * ratio p:q sets the knot (unison 1:1, 5th 3:2, octave 2:1, Oct+5 3:1) and the beating rolls it, at q·f2 − p·f1 (a
 * just interval with no Detune stands still). Six strands, the knot just before now, fanned wider the faster it
 * rolls (at most a 14th of a beat). On / off and its key beside the drone's name (Evan, 2026-11-02) */
static float lk_knot_th[DR_NGROUPS];
static uint32_t lk_knot_ms;

static void lk_ratio(float r, int *p, int *q)      /* the nearest p/q to r, q 1..4 */
{
    float best = 1e9f;
    int a, b;
    *p = *q = 1;
    for (b = 1; b <= 4; b++) {
        a = (int)(r * (float)b + 0.5f);
        if (a >= 1 && fm_fabsf((float)a / (float)b - r) < best - 1e-4f) {
            best = fm_fabsf((float)a / (float)b - r);
            *p = a;
            *q = b;
        }
    }
}

static void lk_pic_partner(void)
{
    const int32_t top = 2 + (int32_t)LK_F_DRONE.h + 2, bot = LK_PIC_H - (int32_t)LK_F_SMALL.h - 4;
    const int32_t ry = (bot - top) / 2 - 1, cy = top + (bot - top) / 2;
    const uint32_t now = plat_ms();
    const float dt = fm_minf((float)(now - lk_knot_ms) * 0.001f, 0.2f);
    int g, j, i;
    lk_knot_ms = now;
    lk_halves();
    for (g = 0; g < DR_NGROUPS; g++) {
        const int32_t x0 = g ? 130 : 10, cx = x0 + 50, base = 2 + LK_B(LK_F_DRONE);
        const int on = gpar(g, GP_PARTNER) != 0, iv = gpar(g, GP_INTERVAL);
        const float semi = dr_partner_semi(g, iv);   /* as heard: on a Tuning, the Tuning's interval */
        const float r = fm_exp2f((semi + (float)gpar(g, GP_DETUNE) * 0.003f) / 12.0f);
        const float f1 = 8.1757989f * fm_exp2f(dr_pitch[g] / 12.0f);
        float beat, fan, br, cl;
        int p, q, n;
        const int lit = on && lk_heard(g, &br, &cl);   /* on, but the drone out or silent: its knot thin and gray */
        char t[16], *s;
        lk_ratio(fm_exp2f(semi / 12.0f), &p, &q);
        beat = (float)q * f1 * r - (float)p * f1;     /* beats a second, signed */
        lk_knot_th[g] += 6.2831853f * beat / (float)q * dt;
        lk_knot_th[g] -= 6.2831853f * fm_floorf(lk_knot_th[g] * 0.15915494f);
        fan = 6.2831853f / (float)q * fm_minf(fm_fabsf(beat) * 0.12f, 1.0f / 14.0f) / (float)(LK_STRANDS - 1);
        if (beat < 0.0f)
            fan = -fan;
        lk_key(cv_text((g ? 130 : 10) + text_w(&LK_F_DRONE, g ? "II" : "I") + 6, base - LK_B(LK_F_SMALL),
                       &LK_F_SMALL, on ? "on" : "off", on ? LK_DRONE[g] : LK_LABEL) + 5, base, LK_BKEY[g ? 5 : 0]);
        n = 36 * (p > q ? p : q);
        if (n > 144)
            n = 144;
        for (j = lit ? 0 : LK_STRANDS - 1; j < LK_STRANDS; j++) {   /* the oldest first, deep; now last, light */
            const float th = lk_knot_th[g] - fan * (float)(LK_STRANDS - 1 - j);
            const uint16_t c = lit ? lk_ramp_br(g, (float)j / (float)(LK_STRANDS - 1), br) : LK_UNLIT;
            int32_t px = 0, py = 0;
            for (i = 0; i <= n; i++) {
                const float sv = (float)q * (float)i / (float)n;
                const int32_t x = cx + (int32_t)(fm_sinf(6.2831853f * sv) * 48.0f);
                const int32_t y = cy - (int32_t)(fm_sinf(6.2831853f * sv * (float)p / (float)q + th) * (float)ry);
                if (i)                         /* 1 px, as the boards (Evan, 2026-11-02: 2 px blended them) */
                    cv_line(px, py, x, y, c);
                px = x;
                py = y;
            }
        }
        if (!on) {                             /* off: what Detune needs, where its beats would be (Evan, 2026-11-08);
                                                * Detune's value gray */
            lk_ktext(x0, LK_PIC_H - (int32_t)LK_F_SMALL.h - 1, &LK_F_SMALL, g ? "needs [F#4]" : "needs [F#3]", LK_LABEL);
            continue;
        } else if (fm_fabsf(beat) < 0.05f) {
            scopy(t, "still");
        } else {
            s = scopy(t, "beats ");
            if (fm_fabsf(beat) < 9.95f)
                s = dec1(fm_fabsf(beat), s);
            else
                itoa_u((uint32_t)(fm_fabsf(beat) + 0.5f), s);
            while (*s)
                s++;
            scopy(s, "/s");
        }
        cv_text(x0, LK_PIC_H - (int32_t)LK_F_SMALL.h - 1, &LK_F_SMALL, t, lit ? LK_DRONE[g] : LK_LABEL);
    }
}

/* ------------------------------------------------ Pitch moves' picture --- */
/* one pitch scale, 3.5 px a semitone (the spec: 7 on the boards), drone I's root the home. Left, Shift as a range:
 * the fifths above and below, a tick a semitone, the move as a box from home and how far the gesture has come in it
 * filled. Right, drone II's pitch over the last four Wander jumps, ending at now on the right edge, on the scale's
 * rungs (named from drone I's root); drone II's note now at the top right */
#define LK_WN 54                             /* the trail's points, 2 px apart */
static float lk_wtrail[LK_WN], lk_wlo = -10.0f, lk_wpx = 3.5f;
static float lk_woc;                         /* whole octaves left out of the trail, when the drones are far apart */
static uint32_t lk_wtrail_ms;

static void lk_note(float m, char *t)        /* a MIDI note, its nearest name: "C3" */
{
    static const char *const NN[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    const int k = (int)fm_floorf(m + 0.5f), o = (k < 0 ? k - 11 : k) / 12;
    char *q = scopy(t, NN[(k % 12 + 12) % 12]);
    if (o - 1 < 0)
        *q++ = '-';
    itoa_u((uint32_t)(o - 1 < 0 ? 1 - o : o - 1), q);
}

static const char *lk_rung(float s)          /* a rung's name from drone I's root, or none */
{
    static const struct { int8_t st; const char *n; } R[] = {{-12, "-8ve"}, {-7, "-5th"}, {-5, "-4th"}, {0, "root"},
        {5, "+4th"}, {7, "+5th"}, {12, "+8ve"}, {17, "8ve+4"}, {19, "8ve+5"}, {24, "2 8ves"}};
    unsigned i;
    for (i = 0; i < sizeof R / sizeof R[0]; i++)
        if (fm_fabsf(s - (float)R[i].st) < 0.3f)
            return R[i].n;
    return 0;
}

static const char *lk_rung_at(float s)       /* a rung's name: close, by its distance (as 0.4); far apart (whole
                                              * octaves left out), by the note alone, true in any octave: root, 4th,
                                              * 5th (Evan, 2026-12-10: the folded names, without their octaves) */
{
    int k;
    if (lk_woc == 0.0f)
        return lk_rung(s);
    k = ((int)fm_floorf(s + lk_woc + 0.5f) % 12 + 12) % 12;
    return fm_fabsf(s + lk_woc - fm_floorf(s + lk_woc + 0.5f)) >= 0.3f ? 0 : k == 0 ? "root" : k == 5 ? "4th" : k == 7 ? "5th" : 0;
}

static void lk_pic_moves(void)
{
    const int32_t top = (int32_t)LK_F_SMALL.h + 6, bot = LK_PIC_H - 4;
    float px, span;
    const int mv = proj.par[P_SHIFT_MOVE] - DR_SHIFT_MID, in = ui.g_amt[DR_G_SHIFT] > 0.0f || proj.par[P_GL_0 + DR_G_SHIFT];
    const uint32_t now = plat_ms();
    float lo, hi = -99.0f, mn = 99.0f, wgap = 25.0f, deg[8];
    int i, o, k, nd;
    int32_t y, ly = -99;
    char t[12];
    {   /* the trail: drone II from drone I's root, sampled so LK_WN points hold four jumps */
        if (proj.par[P_WANDER] > 0) {
            const float a = (float)(proj.par[P_WANDER] - 1) * (1.0f / 99.0f);
            wgap = 0.5f * (25.0f * fm_exp2f(-5.643856f * a) + 30.0f * fm_exp2f(-3.906891f * a));   /* wander_gap's */
        }
        if (now - lk_wtrail_ms >= (uint32_t)(4.0f * wgap * 1000.0f / (float)LK_WN)) {
            lk_wtrail_ms = now;
            for (i = 0; i < LK_WN - 1; i++)
                lk_wtrail[i] = lk_wtrail[i + 1];
        }
        lk_wtrail[LK_WN - 1] = dr_pitch[1] + dr_mac_pitch(1) - dr_pitch[0] - dr_mac_pitch(0);   /* with Wander;
                                                                                * Shift moves both: it cancels */
        for (i = 0; i < LK_WN - 1; i++)          /* a point three octaves or more from now is from before a pitch knob
                                                  * moved the drones apart or together (Wander reaches an octave each
                                                  * way): gone, so the scale fits where drone II is now (Evan,
                                                  * 2026-12-10: the drones put back together, the scale stayed squeezed) */
            if (fm_fabsf(lk_wtrail[i] - lk_wtrail[LK_WN - 1]) >= 36.0f)
                lk_wtrail[i] = lk_wtrail[LK_WN - 1];
        for (i = 0; i < LK_WN; i++) {
            hi = fm_maxf(hi, lk_wtrail[i]);
            mn = fm_minf(mn, lk_wtrail[i]);
        }
        /* drones far apart (Evan, 2026-12-10: drone I at 2 Hz, drone II seven octaves up, its Wander working since
         * 0.4.1): past the rungs' -2 .. +3 octaves the trail drops whole octaves, so the picture keeps its size
         * around drone II (Shift's fifths had squeezed together, the rungs ended under the trail); kept while the
         * trail fits, so it doesn't flip as Wander moves; 0 whenever the drones are within the rungs, as before */
        if (mn >= -24.0f && hi <= 36.0f)
            lk_woc = 0.0f;
        else if (mn - lk_woc < -24.0f || hi - lk_woc > 36.0f)
            lk_woc = 12.0f * fm_floorf((mn + hi) * (0.5f / 12.0f) + 0.5f);
        hi -= lk_woc;
        mn -= lk_woc;
        lo = fm_minf(mn - 1.5f, -10.0f);        /* Shift's fifths with their names always in, the trail too: */
        hi = fm_maxf(hi + 1.5f, 9.0f);           /* 3.5 px a semitone, closer when it must */
        px = fm_minf(3.5f, (float)(bot - top) / (hi - lo));
        lk_wpx += (px - lk_wpx) * 0.25f;
        px = lk_wpx;
        span = (float)(bot - top) / px;
        if (hi > lo + span)
            lo = hi - span;
        lk_wlo += (lo - lk_wlo) * 0.25f;
        lo = lk_wlo;
    }
#define LK_SY(s) (bot - (int32_t)(((s) - lo) * px + 0.5f))
    cv_text(8, 1, &LK_F_SMALL, "Shift", in ? LK_WHITE : LK_LABEL);   /* "Shift [E5]": the gesture's key */
    lk_key(8 + text_w(&LK_F_SMALL, "Shift") + 5, 1 + LK_B(LK_F_SMALL), "E5");
    lk_note(dr_pitch[1] + dr_mac_pitch(1) + dr_wander_to() - dr_wander(), t);   /* where Wander is going, not the
                                                                                     * notes it glides through (Evan) */
    {   /* the note's name, then a quarter note at the right edge, so it stays put (Evan, 2026-11-02) */
        const int32_t nb = 1 + LK_B(LK_F_SMALL), nx = 226;
        cv_text(nx - 4 - text_w(&LK_F_SMALL, t), 1, &LK_F_SMALL, t, LK_DRONE[1]);
        cv_round(nx - 1, nb - 4, 6, 5, 2, LK_LABEL);
        cv_rect(nx + 3, nb - 14, 2, 12, LK_LABEL);
    }
    /* Shift: the fifths, home, a tick a semitone */
    for (k = -7; k <= 7; k++) {
        y = LK_SY((float)k);
        if (k == 0 || k == 7 || k == -7)
            cv_rect(8, y, 26, 1, k ? LK_LABEL : LK_INK);
        else
            cv_rect(8, y, k == 5 || k == -5 ? 7 : 4, 1, LK_UNLIT);
    }
    cv_text(37, LK_SY(7.0f) - LK_B(LK_F_SMALL) / 2 - 1, &LK_F_SMALL, "+5th", LK_LABEL);
    cv_text(37, LK_SY(0.0f) - LK_B(LK_F_SMALL) / 2 - 1, &LK_F_SMALL, "home", LK_INK);
    cv_text(37, LK_SY(-7.0f) - LK_B(LK_F_SMALL) / 2 - 1, &LK_F_SMALL, "-5th", LK_LABEL);
    if (mv) {                                  /* the move, six 1 px strands from home in the neutral ramp (the
                                                * board's); dim to the move, full as far as the gesture has come */
        const int32_t y0 = LK_SY(0.0f), y1 = LK_SY((float)mv * 0.01f);
        const float at = fm_clampf(dr_gest_pitch(0) * 100.0f / (float)mv, 0.0f, 1.0f);
        const int32_t yf = y0 + (int32_t)((float)(y1 - y0) * at);
        for (k = 0; k < LK_STRANDS; k++) {
            const uint16_t c = lk_mix(0xA29EAEu, 0xEFE6FFu, (float)k / (float)(LK_STRANDS - 1));
            const int32_t x = 15 + 2 * k;
            cv_rect(x, y1 < y0 ? y1 : y0, 1, (y1 < y0 ? y0 - y1 : y1 - y0) + 1, lk_mix(0x07060Bu, 0xA29EAEu, 0.45f));
            if (yf != y0)
                cv_rect(x, yf < y0 ? yf : y0, 1, (yf < y0 ? y0 - yf : yf - y0) + 1, c);
        }
        cv_rect(8, y0, 26, 1, LK_INK);         /* home in front of them (Evan) */
    }
    /* Wander: the scale's rungs, a dotted line each, named from drone I's root where there's room */
    nd = dr_wander_degs(deg);
    for (o = -2; o <= 3; o++)
        for (i = 0; i < nd; i++) {
            const float s = deg[i] + 12.0f * (float)o;
            const char *nm = lk_rung_at(s);
            if (s < lo - 0.2f || s > lo + span + 0.2f)
                continue;
            y = LK_SY(s);
            for (k = 80; k < 190; k += 4)
                cv_rect(k, y, 2, 1, LK_UNLIT);
            if (nm && (nm[1] == '4' || nm[0] == '4') && lo + span > s + 2.0f && s - 2.0f > lo &&
                ((int)(s + 120.5f) % 12 == 5 || (int)(s + 120.5f) % 12 == 7))
                for (k = 0; k < nd; k++)       /* a fourth gives way to a fifth two semitones off */
                    if (fm_fabsf(fm_fabsf(deg[k] + 12.0f * (float)o - s) - 2.0f) < 0.3f && lk_rung_at(deg[k] + 12.0f * (float)o))
                        nm = 0;
            if (nm && (ly < -90 || ly - y >= (int32_t)LK_F_SMALL.h - 6 || y - ly >= (int32_t)LK_F_SMALL.h - 6) &&
                y - LK_B(LK_F_SMALL) / 2 - 1 >= top - 2) {
                cv_text(232 - text_w(&LK_F_SMALL, nm), y - LK_B(LK_F_SMALL) / 2 - 1, &LK_F_SMALL, nm, LK_LABEL);
                ly = y;
            }
        }
    {   /* drone II's trail, six 1 px strands 2 px apart (Evan, 2026-11-02: a pixel apart they blended), the light
         * one on top */
        for (k = LK_STRANDS - 1; k >= 0; k--) {
            const uint16_t c = lk_ramp(1, 1.0f - (float)k / (float)(LK_STRANDS - 1));
            for (i = 1; i < LK_WN; i++)
                cv_line(80 + 2 * (i - 1), LK_SY(lk_wtrail[i - 1] - lk_woc) + 2 * k, 80 + 2 * i,
                        LK_SY(lk_wtrail[i] - lk_woc) + 2 * k, c);
        }
    }
#undef LK_SY
}

/* ------------------------------------------------- the LFO pages' parts --- */
static void lk_swing(char *q, float x, const char *unit);
static const uint32_t LK_LFO_TINT[2] = {0xA98BFFu, 0xFF5FD2u};   /* LFO I lilac (OCT-), LFO II pink (OCT+) */

/* a horizontal arrow, 2 px (the fonts have none) */
static void lk_harrow(int32_t x, int32_t y, int32_t w, int right, uint16_t c)
{
    const int32_t tip = right ? x + w : x, d = right ? -4 : 4;
    cv_rect(x, y, w + 1, 2, c);
    cv_line(tip, y, tip + d, y - 4, c);
    cv_line(tip, y + 1, tip + d, y + 5, c);
}

/* one cycle of a wave across w, as the engine plays it (random: this cycle's phases), y in -amp..amp; and the x of
 * the phase now on it */
/* the LFO's phase at n even steps of time across one cycle, as Speed bends the clock (a bit of the cycle takes
 * 2^(-rm * Source)): always forward, from its start to its end (stepping by speed overran it and wrapped, and the dot
 * stuck at the end at negative Speed; Evan, 2026-11-03). Mods and LFO sends draw the waves on it, so both show the
 * LFO as it runs (Evan, 2026-11-03); 0 at Speed 0, the plain cycle */
static const float *lk_lfo_phs(float *phs, int n)
{
    const int w1 = proj.par[P_LFO_W1], w2 = proj.par[P_LFO_W2], src = proj.par[P_LFO_RMOD_SRC];
    const float rm = (float)proj.par[P_LFO_RMOD] * 0.03f;
    float tm[64];
    int i, j;
    if (rm == 0.0f)
        return 0;
    tm[0] = 0.0f;
    for (i = 0; i < n - 1; i++) {
        const float ph = ((float)i + 0.5f) / (float)(n - 1);
        const float v0 = dr_lfo_wave(0, w1, ph), v1 = dr_lfo_wave(1, w2, ph);
        const float s = src == DR_LFO_BOTH ? fm_clampf(v0 + v1, -1.0f, 1.0f) : src == DR_LFO_II ? v1 : v0;
        tm[i + 1] = tm[i] + fm_exp2f(-rm * s);
    }
    for (i = 0, j = 0; i < n; i++) {
        const float tt = tm[n - 1] * (float)i / (float)(n - 1);
        while (j < n - 2 && tm[j + 1] < tt)
            j++;
        phs[i] = fm_minf(((float)j + (tt - tm[j]) / fm_maxf(tm[j + 1] - tm[j], 1e-6f)) / (float)(n - 1), 0.9999f);
    }
    return phs;
}

static void lk_lfo_line(int tap, int32_t x0, int32_t yc, int32_t amp, int n, const float *phs, int lit)
{
    const int sh = proj.par[tap ? P_LFO_W2 : P_LFO_W1];
    const float r0 = sh == DR_LFO_RANDOM ? 1.0f : 0.0f, ph = dr_lfo_ph;
    int16_t y[64];
    int i, at = 0;
    for (i = 0; i < n; i++) {
        const float p = phs ? phs[i] : 0.9999f * (float)i / (float)(n - 1);
        y[i] = (int16_t)(yc - (int32_t)(dr_lfo_wave(tap, sh, r0 + p) * (float)amp));
        if (p <= ph)
            at = i;
    }
    if (!sh) {
        lk_plot(x0, y, n, LK_UNLIT);
        return;
    }
    lk_plot(x0, y, n, lk_mix(0x07060Bu, LK_LFO_TINT[tap], lit ? 0.7f : 0.45f));
    if (at > 0)                                /* brighter just behind the dot */
        lk_plot(x0 + 2 * (at > 6 ? at - 6 : 0), y + (at > 6 ? at - 6 : 0), (at > 6 ? 6 : at) + 1,
                lk_mix(0x07060Bu, LK_LFO_TINT[tap], 1.0f));
    cv_round(x0 + 2 * at - 3, y[at] - 3, 7, 7, 3, LK_WHITE);
}

static int lk_wave_on(int route, int w)        /* a route (DR_LFO_*) takes wave w, and it isn't Off */
{
    return (route == w + 1 || route == DR_LFO_BOTH) && proj.par[w ? P_LFO_W2 : P_LFO_W1] != 0;
}

/* -------------------------------------------------- LFO sends' picture --- */
/* the wiring as sentences (Evan's board, 2026-11-04, "routing try 2"): each drone its two sends, each a route from its
 * key's LFO to its key's target: "[F#3] LFO II -> [G#3] wave", "[A#3] LFO I+II -> [C#4] reso", the keys where they
 * sit (SW_LFO), the LFO in its tint (I+II white), a route at depth 0 (or fed by an Off wave, or Movement 0) all gray.
 * Above them the two LFOs on one line, short-named, each a little cycle with its dot (bent by Speed, as on Mods), the
 * rate at the right; under the routes the SEL row: the Swell lock's state at the left, the noise sends' SEL at the right
 * (0.4). Words at 18 as every page, the arrow 12 px to fit */
static const char *const LK_LFO_SHORT[2][DR_LFO_NSHAPES] = {
    {"Off", "Tri", "Sqr", "Saw", "Round", "2x Tri", "2x Exp", "4x Pat", "Rnd", "AND 3", "OR 3"},
    {"Off", "Tri 90", "Sqr 90", "Exp", "Log tri", "2x Saw", "2x Pat", "4x Exp", "Rnd", "AND 5", "OR 5"}};
static void lk_pic_lfo(void)
{
    static const int32_t RY[4] = {21, 41, 63, 83};    /* the routes' tops: drone I's two, a gap, drone II's (under
                                                       * the LFOs' line; the SEL row under them, 0.4) */
    const int clock = dr_ext_spb > 0.0f, lock = proj.par[P_LFO_LOCK] != 0;
    const int32_t lb = LK_B(LK_F_SMALL), by = 0;    /* the LFOs' line, at the top */
    int w, d;
    char t[24], *q;
    float phs[28];
    const float *ph = lk_lfo_phs(phs, 28);      /* the waves bent as Speed bends the clock, as on Mods */
    for (d = 0; d < 4; d++) {
        const int g = d / 2, osc = d % 2 == 0;
        const int route = gpar(g, osc ? GP_OLFO : GP_FLFO), depth = gpar(g, osc ? GP_OLFO_DEPTH : GP_FLFO_DEPTH);
        float br, cl;
        const int dh = lk_heard(g, &br, &cl);  /* the drone out or silent: its rows gray */
        const int heard = dh && depth && proj.par[P_MOVE] && (lk_wave_on(route, 0) || lk_wave_on(route, 1));
        const int32_t ny = RY[d], base = ny + lb;
        const uint16_t lc = !heard ? LK_LABEL : route == DR_LFO_BOTH ? LK_INK
                          : lk_mix(0x07060Bu, LK_LFO_TINT[route == DR_LFO_II], 1.0f);
        const int32_t ay = ny + (int32_t)LK_F_SMALL.h / 2;   /* columns, as the board: the LFO, the arrow, the target */
        const int32_t xl = lk_key(38, base, LK_BKEY[g * 5 + (osc ? 0 : 2)]) + 3;
        const int32_t xa = xl + text_w(&LK_F_SMALL, "LFO I+II") + 3;   /* the widest LFO sets the arrow's column */
        cv_text(xl, ny, &LK_F_SMALL, route == DR_LFO_BOTH ? "LFO I+II" : route == DR_LFO_II ? "LFO II" : "LFO I", lc);
        cv_rect(xa, ay, 9, 1, lc);             /* a thin arrow, its head 3 px */
        cv_line(xa + 6, ay - 3, xa + 9, ay, lc);
        cv_line(xa + 6, ay + 3, xa + 9, ay, lc);
        const int32_t x = lk_key(xa + 12, base, LK_BKEY[g * 5 + (osc ? 1 : 3)]) + 3;
        cv_text(x, ny, &LK_F_SMALL, osc ? (gpar(g, GP_OLFO_DEST) == DR_TO_XWAVE ? xw_dest(g, 0) : "pitch")
                                        : (gpar(g, GP_FLFO_DEST) == DR_TO_RESO ? "reso" : "cutoff"),
                heard ? LK_INK : LK_LABEL);
        if (!osc) {                            /* the drone's name and its bus, beside its two routes */
            const int32_t y0 = RY[d - 1] + 3, y1 = ny + (int32_t)LK_F_SMALL.h - 3;
            cv_text(8, (y0 + y1) / 2 - (int32_t)LK_F_SMALL.h / 2, &LK_F_SMALL, g ? "d II" : "d I",
                    dh ? LK_DRONE[g] : LK_LABEL);
            cv_rect(33, y0, 1, y1 - y0, dh ? LK_DRONE[g] : LK_UNLIT);
        }
    }
    {   /* the LFOs on one line (0.4, Evan 2026-11-29: room for the noise sends' SEL row; two rows before, I over II, with
         * the rate and the Swell lock at the right): "I Tri ~   II Rnd ~", each name in a column as wide as its widest
         * ("2x Exp", "Log tri"), the waves sharing the rest, so nothing moves when a wave changes */
        int32_t mw[2] = {0, 0}, x0 = 8, wl;
        int k;
        for (w = 0; w < 2; w++)
            for (k = 0; k < DR_LFO_NSHAPES; k++)
                if (text_w(&LK_F_SMALL, LK_LFO_SHORT[w][k]) > mw[w])
                    mw[w] = text_w(&LK_F_SMALL, LK_LFO_SHORT[w][k]);
        wl = (232 - 8 - (text_w(&LK_F_SMALL, "I") + 3 + mw[0] + 4) - (text_w(&LK_F_SMALL, "II") + 3 + mw[1] + 4) - 14) / 2;
        wl = wl > 54 ? 54 : wl;
        for (w = 0; w < 2; w++) {
            const int sh = proj.par[w ? P_LFO_W2 : P_LFO_W1];
            const int32_t y = by, xn = x0 + text_w(&LK_F_SMALL, w ? "II" : "I") + 3;
            cv_text(x0, y, &LK_F_SMALL, w ? "II" : "I", lk_mix(0x07060Bu, LK_LFO_TINT[w], 1.0f));
            cv_text(xn, y, &LK_F_SMALL, LK_LFO_SHORT[w][(unsigned)sh < DR_LFO_NSHAPES ? sh : 0], sh ? LK_INK : LK_LABEL);
            lk_lfo_line(w, xn + mw[w] + 4, y + (int32_t)LK_F_SMALL.h / 2, 6, (int)(wl / 2), ph, 1);
            x0 = xn + mw[w] + 4 + wl + 14;
        }
    }
    {   /* the SEL row (0.4, Evan 2026-11-29): the rate at its left ("rate 26s", "cycle 4 bars"; Movement at 0, why every
         * route is gray, in its place: Evan, 2026-11-04), the noise sends' SEL at its right (SEL held, KNOB 2 / 4's cards
         * say Noise). D#4's Swell lock isn't shown since ("not super important to know"; its banner says it) */
        const int32_t ry = LK_PIC_H - (int32_t)LK_F_SMALL.h - 1;
        (void)lock;
        if (!proj.par[P_MOVE])
            cv_text(8, ry, &LK_F_SMALL, "mvmt 0%", LK_VIOLET);
        else {
            q = scopy(t, clock ? "cycle " : "rate ");
            dr_param_text(clock ? P_LFO_DIV : P_LFO_RATE, proj.par[clock ? P_LFO_DIV : P_LFO_RATE], q);
            cv_text(8, ry, &LK_F_SMALL, t, LK_INK);
        }
#if OM_PLAITS
        {
            const int held = (int)(ui.btn >> B_SEL & 1u);
            const int32_t w2 = text_w(&LK_F_SEL, "SEL") + 9 + text_w(&LK_F_SMALL, "noise");
            lk_sel_tag_at(232 - w2, "noise", held);
        }
#endif
    }
}

/* ------------------------------------------------------- Mods' picture --- */
/* two bands (the spec, 2026-10-31). The LFO band: the clock (SELECT's time in a pill) branching to LFO I and II, each
 * a cycle warped as the engine warps the clock (a bit of it takes 2^(-rm · source)), one dot on both; on the
 * right Speed mod's row ("LFO speed", linked from its Source, a loop arrow back into the clock) and Delay mod's
 * ("delay time", from key 10's LFO). The cross-mod band: what it does and its key ("CROSS-MOD  I moves II's cutoff
 * [F#5]"; Evan, 2026-11-02), then drone I, the amount, drone II, gray when off */
static void lk_pic_mods(void)
{
    const int w1 = proj.par[P_LFO_W1], w2 = proj.par[P_LFO_W2], src = proj.par[P_LFO_RMOD_SRC], rmd = proj.par[P_LFO_RMOD];
    const int xm = proj.par[P_XMOD], amt = proj.par[P_XMOD_AMT];
    float phs[60];
    int32_t wy[2], x;
    int i, w;
    char t[24];
    const float *ph = lk_lfo_phs(phs, 60);
    {   /* the clock */
        dr_param_text(dr_ext_spb > 0.0f ? P_LFO_DIV : P_LFO_RATE, proj.par[dr_ext_spb > 0.0f ? P_LFO_DIV : P_LFO_RATE], t);
        x = text_w(&LK_F_TAG, t) + 8;
        cv_round(4, 22, x, (int32_t)LK_F_TAG.h + 2, 6, LK_LABEL);
        cv_round(5, 23, x - 2, (int32_t)LK_F_TAG.h, 5, LK_BG);
        cv_text(8, 23, &LK_F_TAG, t, LK_INK);
        x += 4;
    }
    for (w = 0; w < 2; w++) {                  /* "I · Triangle", its warped cycle */
        const int sh = w ? w2 : w1;
        const int32_t ny = w * 30, xn = x + 10;
        /* the LFO by its number alone, in its tint (gray when Off): its wave's name is OCT's, on LFO sends; here the
         * room goes to SPEED's title (Evan, 2026-11-28: "this page should be clearer") */
        cv_text(xn, ny, &LK_F_SMALL, w ? "II" : "I", sh ? lk_mix(0x07060Bu, LK_LFO_TINT[w], 1.0f) : LK_LABEL);
        wy[w] = ny + (int32_t)LK_F_SMALL.h + 2;
        cv_line(x, 29, xn - 2, wy[w], LK_LABEL);      /* the clock branching to both */
        lk_lfo_line(w, xn, wy[w], 4, 60, ph, 1);
    }
    {   /* the row: Speed mod from its Source (the delay's LFO on FX LFO since 0.4) */
        const int sp_on = rmd && proj.par[P_MOVE] && (lk_wave_on(src, 0) || lk_wave_on(src, 1));
        int32_t top = 61;
        {   /* its title at the right, as cross-mod's below ("SPEED  from II", "SPEED  off": the waves are named I, II beside it; Evan, 2026-11-28: the
             * page's two things named, KNOB 1-2 this, KNOB 4 cross-mod) */
            const char *does = !rmd ? "off" : src == DR_LFO_BOTH ? "from I+II" : src == DR_LFO_II ? "from II" : "from I";
            const int32_t hb = LK_B(FONT_B), wd = text_w(&LK_F_TAG, does), xt = 232 - wd - 4 - text_w(&FONT_U1, "SPEED");
            cv_text(xt, hb - LK_B(FONT_U1), &FONT_U1, "SPEED", rmd ? LK_INK : LK_LABEL);
            cv_text(232 - wd, hb - LK_B(LK_F_TAG), &LK_F_TAG, does, LK_LABEL);
        }
        for (w = 0; w < 2; w++) {
            if (src == w + 1 || src == DR_LFO_BOTH) {   /* Speed: the Source wave straight back into the clock */
                cv_rect(x + 130, wy[w], 233 - x - 130, 1, sp_on && lk_wave_on(src, w) ? lk_mix(0x07060Bu, LK_LFO_TINT[w], 0.85f)
                                                                                   : LK_UNLIT);
                if (wy[w] < top)
                    top = wy[w];
            }
        }
        {   /* round the right edge and under the waves, up into the clock */
            const uint16_t c = sp_on ? LK_LABEL : LK_UNLIT;
            cv_rect(232, top, 1, 62 - top, c);
            cv_rect(14, 61, 219, 1, c);
            cv_rect(14, 23 + (int32_t)LK_F_TAG.h + 2, 1, 61 - 23 - (int32_t)LK_F_TAG.h - 2, c);
            cv_line(14, 25 + (int32_t)LK_F_TAG.h, 11, 28 + (int32_t)LK_F_TAG.h, c);
            cv_line(14, 25 + (int32_t)LK_F_TAG.h, 17, 28 + (int32_t)LK_F_TAG.h, c);
        }
    }
    cv_rect(8, 66, 224, 1, LK_RULE);
    {   /* cross-mod: what it does, its key */
        static const char *const DOES[4] = {"off", "I moves II's cutoff", "bend each other", "Snarl"};
        const int on = xm > 0 && amt > 0;
        float br, cl;
        const int h0 = lk_heard(0, &br, &cl), h1 = lk_heard(1, &br, &cl);   /* a drone out or silent: gray */
        const uint16_t ci = on && h0 ? LK_DRONE[0] : LK_LABEL, cii = on && h1 ? LK_DRONE[1] : LK_LABEL;
        int16_t y[34];
        int g;
        const int32_t hb = 69 + LK_B(FONT_B);
        /* the one line in smaller type (at 18 it doesn't fit; Evan, 2026-11-03); the drones' names at 18 */
        x = cv_text(8, hb - LK_B(FONT_U1), &FONT_U1, "CROSS-MOD", xm ? LK_INK : LK_LABEL);
        x = cv_text(x + 4, hb - LK_B(LK_F_TAG), &LK_F_TAG, DOES[(unsigned)xm < 4u ? xm : 0], LK_LABEL);
        lk_key(x + 4, hb, LK_BKEY[10]);
        cv_text(8, 89, &LK_F_SMALL, "drone I", ci);
        {
            const char *n2 = xm == DR_XMOD_CUT ? "drone II cutoff" : "drone II";
            cv_text(232 - text_w(&LK_F_SMALL, n2), 89, &LK_F_SMALL, n2, cii);   /* over its sound, at the right */
        }
        for (g = 0; g < 2; g++) {              /* each drone's sound now, small, scaled to its own peak */
            float m = 0.05f;
            for (i = 0; i < DR_SCOPE_N; i++)
                m = fm_maxf(m, fm_fabsf(dr_scope[g][i]));
            for (i = 0; i < 34; i++)
                y[i] = (int16_t)(116 - (int32_t)(dr_scope[g][i * DR_SCOPE_N / 34] / m * 5.0f));
            lk_plot(g ? 166 : 8, y, g ? 34 : 30, g ? cii : ci);
        }
        if (xm >= DR_XMOD_FM) {                /* drone I to drone II, both ways when both are bent; no amount bar,
                                                * X-mod's value says it (Evan, 2026-11-02) */
            lk_harrow(70, 110, 88, 1, ci);
            lk_harrow(70, 119, 88, 0, cii);
        } else if (xm) {                       /* off: no arrow (Evan, 2026-11-03) */
            lk_harrow(70, 115, 88, 1, ci);
        }
    }
}

/* FX LFO (0.4, ledger 30; a test build's picture, Figma after Evan's feel): the clock and the two waves as on Mods; under
 * them D#5 and the LFO it sends ("[D#5] LFO I": the key picks LFO I, II or both, Evan 2026-11-28: the key alone "doesn't
 * have any meaning"); from the tapped wave(s) a bracket to each effect, in a column at the right, lit with its depth.
 * The whole centred between the header and the knobs' names */
static void lk_pic_fxlfo(void)
{
    static const char *const TGT[4] = {"dly time", "repeats", "rev mix", "damp"};   /* as its knobs, short enough that the
                                                                              * bracket has room (Evan, 2026-11-28) */
    const int P4[4] = {P_DLY_LFO_DEPTH, P_FXL_REPEATS, P_FXL_REVMIX, P_FXL_REVTONE};
    const int w1 = proj.par[P_LFO_W1], w2 = proj.par[P_LFO_W2], dl = proj.par[P_DLY_LFO];
    const int32_t rows = 3 * 22 + (int32_t)LK_F_SMALL.h, dy = (LK_PIC_H - rows) / 2;   /* the column's height, centred */
    float phs[37];
    int32_t wy[2], x;
    int w, k, any = 0;
    char t[24];
    const float *ph = lk_lfo_phs(phs, 37);
    {   /* the clock */
        dr_param_text(dr_ext_spb > 0.0f ? P_LFO_DIV : P_LFO_RATE, proj.par[dr_ext_spb > 0.0f ? P_LFO_DIV : P_LFO_RATE], t);
        x = text_w(&LK_F_TAG, t) + 8;
        cv_round(4, dy + 18, x, (int32_t)LK_F_TAG.h + 2, 6, LK_LABEL);
        cv_round(5, dy + 19, x - 2, (int32_t)LK_F_TAG.h, 5, LK_BG);
        cv_text(8, dy + 19, &LK_F_TAG, t, LK_INK);
        x += 4;
    }
    for (w = 0; w < 2; w++) {                  /* "I · Triangle", its warped cycle */
        const int sh = w ? w2 : w1;
        const int32_t ny = dy + w * 26, xn = x + 10;
        const int32_t xe = cv_text(xn, ny, &LK_F_SMALL, w ? "II" : "I", lk_mix(0x07060Bu, LK_LFO_TINT[w], 1.0f));
        dr_param_text(w ? P_LFO_W2 : P_LFO_W1, sh, t);
        cv_text(xe + 5, ny, &LK_F_SMALL, t, sh ? LK_INK : LK_LABEL);
        wy[w] = ny + (int32_t)LK_F_SMALL.h + 2;
        cv_line(x, dy + 25, xn - 2, wy[w], LK_LABEL);
        lk_lfo_line(w, xn, wy[w], 4, 37, ph, 1);
    }
    for (k = 0; k < 4; k++)
        any |= proj.par[P4[k]] && proj.par[P_MOVE] && (lk_wave_on(dl, 0) || lk_wave_on(dl, 1));
    {   /* "[D#5] LFO I": the key and the LFO it sends to the effects, in the LFO's tint (white for both) */
        const int32_t base = dy + rows - (int32_t)LK_F_SMALL.h + LK_B(LK_F_SMALL);
        const uint16_t lc = !any ? LK_LABEL : dl == DR_LFO_BOTH ? LK_INK : lk_mix(0x07060Bu, LK_LFO_TINT[dl == DR_LFO_II], 1.0f);
        const int32_t xl = lk_key(8, base, LK_BKEY[9]) + 4;
        cv_text(xl, base - LK_B(LK_F_SMALL), &LK_F_SMALL, dl == DR_LFO_BOTH ? "LFO I+II" : dl == DR_LFO_II ? "LFO II" : "LFO I", lc);
    }
    {   /* the effects in a column, their left edges in line (the longest ending at the page's right, 232); from the
         * tapped wave(s) a bracket: a level line to a short upright, and from it a level line to each effect, top to
         * bottom, none crossing (Evan, 2026-11-28: "the lines should be from top to bottom"); each lit with its depth */
        int32_t lx = 232, bx, top = 999, bot = -1;
        for (k = 0; k < 4; k++)
            if (232 - (int32_t)text_w(&LK_F_SMALL, TGT[k]) < lx)
                lx = 232 - (int32_t)text_w(&LK_F_SMALL, TGT[k]);
        bx = x + 92 < lx - 14 ? x + 92 : lx - 14;   /* the upright never into the words */
        for (k = 0; k < 4; k++) {
            const int on = proj.par[P4[k]] && proj.par[P_MOVE] && (lk_wave_on(dl, 0) || lk_wave_on(dl, 1));
            const int32_t ty = dy + k * 22, my = ty + (int32_t)LK_F_SMALL.h / 2;
            cv_text(lx, ty, &LK_F_SMALL, TGT[k], on ? LK_INK : LK_LABEL);
            cv_rect(bx, my, lx - 4 - bx, 1, on ? LK_LABEL : LK_UNLIT);
            if (my < top)
                top = my;
            if (my > bot)
                bot = my;
        }
        for (w = 0; w < 2; w++)
            if (dl == w + 1 || dl == DR_LFO_BOTH) {
                const uint16_t c = any && lk_wave_on(dl, w) ? lk_mix(0x07060Bu, LK_LFO_TINT[w], 0.85f) : LK_UNLIT;
                cv_rect(x + 86, wy[w], bx - x - 86, 1, c);
                if (wy[w] < top)
                    top = wy[w];
                if (wy[w] > bot)
                    bot = wy[w];
            }
        cv_rect(bx, top, 1, bot - top + 1, any ? LK_LABEL : LK_UNLIT);
    }
}


/* ---------------------------------------------------- Setup 1's picture --- */
/* a row per time (the board, GLO 130:1852; the spec, 2026-11-01): its title, the knob's word bold ("Time to fade in /
 * out on PLAY"), and a symbol across the row ending where its knob is: the knob's whole range is the row (Evan,
 * 2026-11-07: turned all the way, it reaches the end), so the change takes the row's first part and the rest is its
 * new setting. Fade one thick line up from silence (the board's); Morph and Scene a crossfade, a out as b comes in (he
 * liked Morph's better than Scene's straight lines). The knob being turned marks its time with a dot where the change
 * ends; on a MIDI clock Scene's knob is its bars */
static float lk_ease(float u) { u = fm_clampf(u, 0.0f, 1.0f); return u * u * (3.0f - 2.0f * u); }
static void lk_pic_setup1(void)
{
    static const char *const PRE[3] = {"Time to ", "Time to ", "Time to switch "},
                             *const BOLD[3] = {"fade", "morph", "scenes"},
                             *const POST[3] = {" in / out on [PLAY]", " keys and LFOs", ""};   /* PLAY in its box (rule 19) */
    const float frac[3] = {(float)proj.par[P_FADE] * 0.01f, (float)proj.par[P_MORPH] * 0.01f,
                           dr_ext_spb > 0.0f ? (float)proj.par[P_SCENE_BARS] / (float)(DR_NBARS - 1)
                                             : (float)proj.par[P_SCENE_T] * 0.01f};
    int r, i, s, k;
    for (r = 0; r < 3; r++) {                  /* the change starts 6 px in, so the shortest time is a jump, not a flat
                                                * line (the review, 2026-11-17); no "a" / "b": gray going, white coming */
        const int32_t base = 16 + 40 * r, top = base + 7, bot = base + 21, x0 = 12, xs = x0 + 6;
        const int32_t xe = xs + (int32_t)(fm_clampf(frac[r], 0.0f, 1.0f) * 202.0f + 0.5f);
        int16_t y[105];
        int32_t x = 12;                        /* words at 18, the knob's in bold (19: the one bold near it); the
                                                * longest, morph's, 215 px */
        x = cv_text(x, base - LK_B(LK_F_SMALL), &LK_F_SMALL, PRE[r], LK_LABEL);
        x = cv_text(x, base - LK_B(FONT_B), &FONT_B, BOLD[r], LK_INK);
        lk_ktext(x, base - LK_B(LK_F_SMALL), &LK_F_SMALL, POST[r], LK_LABEL);
        for (s = r ? 0 : 1; s < 2; s++) {     /* s 0: the old going out; 1: the new coming in (Fade's rise) */
            const int extra = (r ? 0 : 1) + (lit(r) ? 1 : 0);   /* Fade 3 px, the knob being turned 1 more */
            for (i = 0; i <= 104; i++) {
                const int32_t xi = x0 + 2 * i;
                const float u = xi < xs ? 0.0f : xi >= xe ? 1.0f : lk_ease((float)(xi - xs) / (float)(xe > xs ? xe - xs : 1));
                y[i] = (int16_t)(s ? bot - (int32_t)((float)(bot - top) * u + 0.5f) : top + (int32_t)((float)(bot - top) * u + 0.5f));
            }
            lk_plot(x0, y, 105, s ? LK_WHITE : LK_UNLIT);
            for (k = 0; k < extra; k++) {
                for (i = 0; i <= 104; i++)
                    y[i] = (int16_t)(y[i] + (s ? 1 : -1));   /* thicker away from the other line */
                lk_plot(x0, y, 105, s ? LK_WHITE : LK_UNLIT);
            }
        }
        if (lit(r))                            /* the knob's time: where the change ends */
            cv_round(xe - 3, top - 3 + (r ? 0 : 1), 7, 7, 3, LK_WHITE);
    }
}

/* ---------------------------------------------------- Setup 2's picture --- */
/* the board (GLO 130:1913; every Tuning's ring 301:17): Tuning and Tune as one ring over KNOB 1-2, an octave clockwise,
 * a tick a note (dr_tun_c), Tune turning it away from the fixed notch at the top (440), A named on its tick; the
 * Tuning's 1/1 named on its (LMY on C, Harrison and Partch on G, Harmonics on A; Just and Shruti on drone I, the ring
 * turned to put it at the top); inside, its notes and its 1/1. No drones or interval: the page sets the tuning (Evan,
 * 2026-11-07; Pitch shows the interval). Stereo: the two drones' waves upright, L and R as far apart as it
 * puts them. Pressure: what a press gives, light .. firm, and the key pressed now on it */
#define LK_RING RGB(119, 114, 138)
static void lk_circle(int32_t cx, int32_t cy, int32_t r, uint16_t c)   /* 1 px, the midpoint way */
{
    int32_t x = r, y = 0, e = 1 - r;
    while (x >= y) {
        cv_rect(cx + x, cy + y, 1, 1, c); cv_rect(cx - x, cy + y, 1, 1, c);
        cv_rect(cx + x, cy - y, 1, 1, c); cv_rect(cx - x, cy - y, 1, 1, c);
        cv_rect(cx + y, cy + x, 1, 1, c); cv_rect(cx - y, cy + x, 1, 1, c);
        cv_rect(cx + y, cy - x, 1, 1, c); cv_rect(cx - y, cy - x, 1, 1, c);
        y++;
        if (e < 0) {
            e += 2 * y + 1;
        } else {
            x--;
            e += 2 * (y - x) + 1;
        }
    }
}
static void lk_polar(int32_t cx, int32_t cy, float c, float r, int32_t *x, int32_t *y)   /* c cents clockwise from the
                                                                                         * top */
{
    const float a = c * (6.2831853f / 1200.0f);
    *x = cx + (int32_t)(r * fm_sinf(a) + (fm_sinf(a) < 0.0f ? -0.5f : 0.5f));
    *y = cy - (int32_t)(r * fm_cosf(a) + (fm_cosf(a) < 0.0f ? -0.5f : 0.5f));
}
static void lk_spoke(int32_t cx, int32_t cy, float c, float r0, float r1, int w, uint16_t col)
{
    int32_t x0, y0, x1, y1;
    lk_polar(cx, cy, c, r0, &x0, &y0);
    lk_polar(cx, cy, c, r1, &x1, &y1);
    cv_line(x0, y0, x1, y1, col);
    if (w > 1) {                               /* 2 px: beside it, across the spoke */
        const int up = fm_fabsf(fm_sinf(c * (6.2831853f / 1200.0f))) < 0.7f;
        cv_line(x0 + !up, y0 + up, x1 + !up, y1 + up, col);
    }
}
static const char *const LK_NOTE12[12] = {"A", "Bb", "B", "C", "C#", "D", "Eb", "E", "F", "F#", "G", "G#"};
static void lk_pic_setup2(void)
{
    const int t = (unsigned)proj.par[P_TUNING] < DR_NTUNING ? proj.par[P_TUNING] : DR_TUN_12;
    const int n = dr_tun_n(t), moves = DR_TUN_MOVES(t), pure = t >= DR_TUN_JUST;
    const float tc = 1200.0f * fm_log2f(1.0f + (float)proj.par[P_TUNE] * (1.0f / 4400.0f));
    const int32_t cx = 56, cy = 66, R = 38;     /* the ring, its ticks out to R + 9, A off them: centered in the left of
                                                * the picture, clear of the header;
                                                * the picture's height, the interval gone (Evan, 2026-11-07: this page
                                                * sets the tuning; the drones' interval is on Pitch) */
    int g, i, k;
    char tx[24];
    {   /* the ring, its notes, A, the 1/1 */
        lk_circle(cx, cy, R, LK_RING);
        if (!moves) {                          /* the fixed notch: A at 440 */
            cv_rect(cx - 2, cy - R - 13, 5, 1, LK_LABEL);   /* a small triangle, point down, over the top */
            cv_rect(cx - 1, cy - R - 12, 3, 1, LK_LABEL);
            cv_rect(cx, cy - R - 11, 1, 1, LK_LABEL);
        }
        {   /* its notes, a tick each; the 1/1's longer and white (Evan, 2026-11-07: the tick marked, not a label
             * squeezed beside it; inside, "1/1 on C" names it) */
            const int one = t == DR_TUN_LMY ? 294 : t == DR_TUN_HARRISON || t == DR_TUN_PARTCH ? 996 : 0;
            for (k = 0; k < n; k++) {
                const float c = (float)dr_tun_c(t, k) + (moves ? 0.0f : tc);
                if (pure && dr_tun_c(t, k) == one)
                    lk_spoke(cx, cy, c, (float)R + 2.0f, (float)R + 11.0f, 2, LK_WHITE);
                else
                    lk_spoke(cx, cy, c, (float)R + 3.0f, (float)R + (n > 24 ? 6.0f : 8.0f), 1, LK_NEUTRAL);
            }
        }
        if (!moves) {                          /* A on its tick */
            int32_t ax, ay;
            lk_polar(cx, cy, tc, (float)R + 20.0f, &ax, &ay);   /* straight out past its tick and the notch, with
                                                * room round it (Evan, 2026-11-07) */
            text_c(ax, ay - LK_B(LK_F_SMALL) + 6, &LK_F_SMALL, "A", LK_WHITE);
        }
        {   /* inside: its notes, its 1/1 */
            const int one = t == DR_TUN_LMY ? 294 : t == DR_TUN_HARRISON || t == DR_TUN_PARTCH ? 996 : 0;
            itoa_u((uint32_t)n, tx);
            scopy(tx + (n >= 10 ? 2 : 1), " notes");
            text_c(cx, pure ? cy - 16 : cy - 9, &LK_F_SMALL, tx, LK_WHITE);
            if (pure) {
                char *q = scopy(tx, "1/1 on ");
                scopy(q, moves ? "I" : t == DR_TUN_HARM ? "A" : LK_NOTE12[(one + 50) / 100 % 12]);
                text_c(cx, cy + 1, &LK_F_TAG, tx, LK_LABEL);
            }
        }
    }
    {   /* STEREO: each drone's wave upright, as far apart as it puts them */
        const float wid = (float)proj.par[P_WIDTH] * 0.01f;
        for (g = 0; g < 2; g++) {
            const int32_t xc = 138 + (g ? 1 : -1) * (int32_t)(2.0f + 15.0f * wid + 0.5f);
            const float ph = (float)(plat_ms() % 4000u) * (1.0f / 4000.0f) + 0.5f * (float)g;
            int16_t xs[38];
            int s;
            float br, cl;
            const int heard = lk_heard(g, &br, &cl);   /* out or silent: the front strand, thin and gray */
            for (i = 0; i < 38; i++)           /* a smooth wave down the picture, slowly running (the board's) */
                xs[i] = (int16_t)(xc + (int32_t)(5.0f * fm_sinf(6.2831853f * ((float)i / 18.5f + ph)) + 0.5f));
            for (s = heard ? 0 : 2; s < 3; s++) {   /* three strands, the light one in front */
                const uint16_t c = heard ? lk_ramp_br(g, (float)s / 2.0f, br) : LK_UNLIT;
                const int32_t o = 3 * (2 - s);
                for (i = 1; i < 38; i++) {
                    cv_line(xs[i - 1] + o, 22 + 2 * (i - 1), xs[i] + o, 22 + 2 * i, c);
                    if (heard)
                        cv_line(xs[i - 1] + o + 1, 22 + 2 * (i - 1), xs[i] + o + 1, 22 + 2 * i, c);
                }
            }
            text_c(138 + (g ? 1 : -1) * (int32_t)(8.0f + 9.0f * wid + 0.5f) + 3, 98, &LK_F_TAG, g ? "R" : "L",
                   LK_LABEL);                 /* under them, apart even at mono */
        }
    }
    {   /* PRESSURE: light .. firm, the key pressed now on it */
        int16_t y[28];
        int best = -1, raw = 0, s;
        for (i = 0; i < NSCENES; i++) {
            const int pr = plat_pressure(WHITE_K[i]);
            if (pr > raw + 2) {
                raw = pr;
                best = i;
            }
        }
        for (i = 0; i < 28; i++)
            y[i] = (int16_t)(96 - (int32_t)(press_curve((float)i / 27.0f) * 72.0f + 0.5f));
        for (s = 0; s < 3; s++) {              /* three strands 3 px apart down, the light one in front at 2 px, the
                                                * two behind 1 px (on a slope 2 px ones blend into a band) */
            const uint16_t c = s == 2 ? LK_WHITE : lk_ramp(LK_G, 0.3f + 0.35f * (float)s);
            const int32_t o = 3 * (2 - s);
            if (s == 2) {
                lk_plot(176, y, 28, c);
                continue;
            }
            for (i = 1; i < 28; i++)
                cv_line(176 + 2 * (i - 1), y[i - 1] + o, 176 + 2 * i, y[i] + o, c);
        }
        if (best >= 0) {                       /* "[A3] 62%": the key by its note, what its press gives */
            static const char *const W[7] = {"F", "G", "A", "B", "C", "D", "E"};
            const float x = (float)raw * (1.0f / 127.0f), v = press_curve(x);
            char *z = scopy(tx, "[");
            z = scopy(z, W[best % 7]);
            itoa_u((uint32_t)(3 + (best + 4) / 7), z);
            while (*z)
                z++;
            z = scopy(z, "] ");
            itoa_u((uint32_t)(v * 100.0f + 0.5f), z);
            while (*z)
                z++;
            scopy(z, "%");
            lk_ktext(232 - lk_ktext_w(&LK_F_SMALL, tx), 0, &LK_F_SMALL, tx, LK_WHITE);
            cv_round(176 + (int32_t)(x * 54.0f) - 3, 96 - (int32_t)(v * 72.0f) - 3, 7, 7, 3, LK_WHITE);
        }
        cv_text(168, 98, &LK_F_TAG, "light", LK_LABEL);
        cv_text(232 - text_w(&LK_F_TAG, "firm"), 98, &LK_F_TAG, "firm", LK_LABEL);
    }
}


/* ------------------------------------------------------ MIDI's picture --- */
/* the board (GLO 3/3, 546:61; Evan 2026-11-25: a setup page, still, "no one will be looking at a setup screen to play
 * it"), a drawing over its knobs: over KNOB 1-2 the 16 channels as numbers, 4 a row, the ones listened to lit (Split's
 * one white, Multi's two in the drones' colors; Off none); over KNOB 3 the split, drone I's side amber, II's teal, the
 * split note a white tick (gray unless Split); over KNOB 4 the clock, two bars of beats, each bar's first tall, white on
 * Sync, gray off. Small words under each, as Setup 2's */
static void lk_pic_midi(void)
{
    const int mode = proj.par[P_MIDI_MODE], c = proj.par[P_MIDI_CH] - 1, split = mode == DR_MIDI_SPLIT;
    const int c0 = mode == DR_MIDI_MULTI && c > 14 ? 14 : c;
    const uint16_t tk = proj.par[P_CLK_SYNC] ? LK_WHITE : LK_RING;
    int i;
    for (i = 0; i < 16; i++) {                 /* the channels, centers 26 apart from 25, baselines 19 apart from 26 */
        char t[4];
        uint16_t col = LK_RING;
        if (split && i == c)
            col = LK_WHITE;
        else if (mode == DR_MIDI_MULTI && (i == c0 || i == c0 + 1))
            col = LK_DRONE[i - c0];
        itoa_u((uint32_t)(i + 1), t);
        text_c(25 + 26 * (i % 4), 26 + 19 * (i / 4) - LK_B(LK_F_SMALL), &LK_F_SMALL, t, col);
    }
    text_c(64, 107 - LK_B(LK_F_SMALL), &LK_F_SMALL, "channels", LK_LABEL);
    cv_rect(125, 59, 21, 2, split ? LK_DRONE[0] : LK_RING);   /* the split: I's side, II's, the note between */
    cv_rect(150, 59, 21, 2, split ? LK_DRONE[1] : LK_RING);
    cv_rect(147, 48, 2, 24, split ? LK_WHITE : LK_RING);
    text_c(135, 47 - LK_B(LK_F_SMALL), &LK_F_SMALL, "I", split ? LK_DRONE[0] : LK_RING);
    text_c(160, 47 - LK_B(LK_F_SMALL), &LK_F_SMALL, "II", split ? LK_DRONE[1] : LK_RING);
    text_c(148, 107 - LK_B(LK_F_SMALL), &LK_F_SMALL, "split", LK_LABEL);
    for (i = 0; i < 8; i++) {                  /* the beats: 2 px, a bar's first 32 tall, the rest 16, on y 60 */
        const int32_t h = i % 4 ? 16 : 32;
        cv_rect(183 + 6 * i, 60 - h / 2, 2, h, tk);
    }
    cv_text(183, 107 - LK_B(LK_F_SMALL), &LK_F_SMALL, "clock", LK_LABEL);
}
/* ------------------------------------------------------ the Swell's picture --- */
/* two bars of the Swell, four breaths, as the engine shapes them (dr_pulse_wave: the first longer with Swing), the level
 * down the picture in dB (the top full, the bottom -30 dB or silence: the dip is the Depth). Five 2 px strands in the
 * Swell's coral ramp: the breath just before and after the dot, meeting at the dot and fanning out with distance from
 * it, the fan 0.045 / (1 + 2.2 Hz) of a bar (wide when slow, nearly one line when fast, so it doesn't blur); a white dot
 * where the Swell is now. Off: one gray line, still, no dot (the spec, 2026-10-31; the board, ARP 262:4) */
#define LK_SW_N 109                            /* 2 px a point: x 12 .. 228, two bars (54 px a breath) */
#define LK_SW_S 5                              /* strands, 2 px as on every page (Evan, 2026-11-07: they were 1 px,
                                                * thinner and rougher than the rest; five, as Drones) */
static int16_t lk_swell_y(float ph, int32_t top, int32_t h)
{
    const float g = fm_maxf(dr_pulse_wave(ph), 1e-4f), db = fm_log2f(g) * 6.0206f;
    return (int16_t)(top + (int32_t)(fm_clampf(-db * (1.0f / 30.0f), 0.0f, 1.0f) * (float)h + 0.5f));
}
static void lk_pic_swell(void)
{
    const int on = proj.par[P_PULSE] != 0;
    static float last;                         /* two bars across (Evan, 2026-11-07): which one the dot is in, the
                                                * screen's own count, flipped as the phase starts over */
    static int bar;
    const float ph = dr_pulse_ph, fan = 0.09f / (1.0f + 2.2f * dr_pulse_hz(-1));   /* in phase: a bar is 2 */
    float dot;
    const int32_t x0 = 12, h = 100;
    int32_t top, lo = 9999, hi = -9999;
    int16_t y[LK_SW_N];
    int s, i;
    for (i = 0; i < LK_SW_N; i++) {            /* centered up and down (Evan, 2026-11-07: it sat at the top): the
                                                * breaths' highest and lowest, the middle of the picture between */
        const int32_t yi = lk_swell_y(4.0f * (float)i / (float)(LK_SW_N - 1), 0, h);
        lo = yi < lo ? yi : lo;
        hi = yi > hi ? yi : hi;
    }
    top = LK_PIC_H / 2 - (lo + hi) / 2;
    if (ph < last - 1.0f)
        bar ^= 1;
    last = ph;
    dot = ph + 2.0f * (float)bar;
    for (s = on ? 0 : LK_SW_S - 1; s < LK_SW_S; s++) {   /* the coral one at the back, the cream one in front */
        const float o = ((float)s - 0.5f * (LK_SW_S - 1)) * (2.0f / (LK_SW_S - 1));
        const uint16_t c = on ? lk_mix(0xFF8F73u, 0xFFF0E6u, (float)s / (float)(LK_SW_S - 1)) : LK_UNLIT;
        for (i = 0; i < LK_SW_N; i++) {
            const float p = 4.0f * (float)i / (float)(LK_SW_N - 1);
            y[i] = lk_swell_y(on ? p + o * fan * fm_fabsf(p - dot) * 0.5f : p, top, h);
        }
        lk_plot(x0, y, LK_SW_N, c);
    }
    if (on) {
        const int32_t px = x0 + (int32_t)(dot * 0.5f * (float)(LK_SW_N - 1) + 0.5f), py = lk_swell_y(dot, top, h);
        cv_round(px - 3, py - 3, 7, 7, 3, LK_INK);
    }
}

static uint32_t lk_mix888(uint32_t a, uint32_t b, float t)   /* 0xRRGGBB a -> b, as 0xRRGGBB */
{
    uint32_t c = 0;
    int sh;
    for (sh = 16; sh >= 0; sh -= 8)
        c |= (uint32_t)((float)(a >> sh & 255u) + ((float)(b >> sh & 255u) - (float)(a >> sh & 255u)) * t) << sh;
    return c;
}

/* an ellipse's ring, 1 px a line, w lines thick (out from rx, ry): all of it, or its upper (half 1) or lower (2) half */
static void lk_ring(int32_t cx, int32_t cy, float rx, float ry, int half, int w, uint16_t c)
{
    static const float CS[25] = {1.0f, 0.9659f, 0.8660f, 0.7071f, 0.5f, 0.2588f, 0.0f, -0.2588f, -0.5f, -0.7071f,
                                 -0.8660f, -0.9659f, -1.0f, -0.9659f, -0.8660f, -0.7071f, -0.5f, -0.2588f, 0.0f, 0.2588f,
                                 0.5f, 0.7071f, 0.8660f, 0.9659f, 1.0f};
    const int i0 = half == 2 ? 12 : 0, i1 = half == 1 ? 12 : 24;
    int i, k;
    for (k = 0; k < w; k++) {
        const float ax = rx + (float)k, ay = ry + (float)k;
        for (i = i0; i < i1; i++) {             /* 15 degrees a step: sin is cos a quarter later */
            const float s0 = CS[(i + 18) % 24], s1 = CS[(i + 19) % 24];
            cv_line(cx + (int32_t)(CS[i] * ax + (CS[i] < 0.0f ? -0.5f : 0.5f)),
                    cy - (int32_t)(s0 * ay + (s0 < 0.0f ? -0.5f : 0.5f)),
                    cx + (int32_t)(CS[i + 1] * ax + (CS[i + 1] < 0.0f ? -0.5f : 0.5f)),
                    cy - (int32_t)(s1 * ay + (s1 < 0.0f ? -0.5f : 0.5f)), c);
        }
    }
}

/* a whole ring, 2 px, tilted 10 degrees one way (tilt 1, counterclockwise) or the other (-1), or upright (0: as lk_ring)
 * (the Reverb's Chorus hall, its rings tilting in turn: the spec) */
static void lk_ring_tilt(int32_t cx, int32_t cy, float rx, float ry, int tilt, uint16_t c)
{
    static const float CS[25] = {1.0f, 0.9659f, 0.8660f, 0.7071f, 0.5f, 0.2588f, 0.0f, -0.2588f, -0.5f, -0.7071f,
                                 -0.8660f, -0.9659f, -1.0f, -0.9659f, -0.8660f, -0.7071f, -0.5f, -0.2588f, 0.0f, 0.2588f,
                                 0.5f, 0.7071f, 0.8660f, 0.9659f, 1.0f};
    const float tc = 0.9848f, ts = 0.1736f * (float)tilt;   /* cos, sin of 10 degrees */
    int i, k;
    if (!tilt) {
        lk_ring(cx, cy, rx, ry, 0, 2, c);
        return;
    }
    for (k = 0; k < 2; k++) {
        const float ax = rx + (float)k, ay = ry + (float)k;
        for (i = 0; i < 24; i++) {
            const float x0 = CS[i] * ax, y0 = CS[(i + 18) % 24] * ay, x1 = CS[i + 1] * ax, y1 = CS[(i + 19) % 24] * ay;
            const float u0 = x0 * tc - y0 * ts, v0 = x0 * ts + y0 * tc, u1 = x1 * tc - y1 * ts, v1 = x1 * ts + y1 * tc;
            cv_line(cx + (int32_t)(u0 + (u0 < 0.0f ? -0.5f : 0.5f)), cy - (int32_t)(v0 + (v0 < 0.0f ? -0.5f : 0.5f)),
                    cx + (int32_t)(u1 + (u1 < 0.0f ? -0.5f : 0.5f)), cy - (int32_t)(v1 + (v1 < 0.0f ? -0.5f : 0.5f)), c);
        }
    }
}

/* ------------------------------------------------ Space's and Details' picture --- */
/* FX's two pages share one picture in two halves, DELAY in the FX blue and REVERB in the rings' pale cyan (Evan,
 * 2026-11-08), each the old full page's drawing in its half: the Delay's and the Reverb's as before (the spec,
 * 2026-10-31; the boards FX 266:4, 268:2), their axes and widths halved */
#define LK_REV_C RGB(201, 246, 255)          /* REVERB's name: the rings' newest */

/* the echoes as ripples out from the sound (a full ring, white) on a time axis that opens out near it (x 24 +
 * 29 ln(1 + t / 0.1 s): 2 s at x 112, so short and long times both read); each repeat a half-ring as big as it's still
 * loud (40 sqrt(wet fb^k), an eighth as wide), the left channel's opening up in the FX blue and the right's down in aqua,
 * each dimmer as it ages, drawn while over -26 dB; Drive thickens the lines. Wide: the right at 0.75 of the time;
 * Ping-pong: odd repeats left, even right; Grain jittered, Self stretching (as the engine). Past Repeats 85 they stop
 * shrinking: runaway, in the header, the repeats past the third drawn thinner and dimmer */
static float lk_dly_x(float ms) { return 27.0f + 29.0f * fm_logf(1.0f + ms * 0.01f); }   /* 2 s at x 115 */
static void lk_pic_delay(void)
{
    const int ty = (unsigned)proj.par[P_DLY_TYPE] < DR_NDLY ? proj.par[P_DLY_TYPE] : DR_DLY_TAPE;
    const float ms = dr_ext_spb > 0.0f && dr_dly_ms > 0.0f ? dr_dly_ms
                                                          : 70.0f * fm_exp2f((float)proj.par[P_DLY_TIME] * 0.026845f);
    const float fb = fm_minf((float)proj.par[P_DLY_REPEATS] * 0.0115f, 1.0f), mix = (float)proj.par[P_DLY_MIX] * 0.01f;
    const float wet = mix > 0.0f ? 0.25f + 0.75f * mix : 0.0f;
    const int w = (int)(2.0f + (float)proj.par[P_DLY_DRIVE] * 0.015f + 0.5f);   /* 2 px as every page, 3 from Drive 34,
                                                                                  * 4 at 100 (Evan, 2026-11-07) */
    const int32_t mid = 68;
    const int run = proj.par[P_DLY_REPEATS] > 85;   /* as the header's "runaway" */
    static const uint32_t C[2][2] = {{0xB4D9FFu, 0x1F6BFFu}, {0xB8FFF0u, 0x3CBFAFu}};   /* new, old: L blue, R aqua */
    int side, k;
    cv_text(2, 26, &LK_F_SMALL, "L", LK_LABEL);
    cv_text(2, 92, &LK_F_SMALL, "R", LK_LABEL);
    lk_ring(26, mid, 4.0f, 40.0f, 0, w, LK_INK);   /* the sound, clear of L / R (Evan, 2026-11-17) */
    for (side = 0; side < 2; side++) {
        float a = 1.0f;
        const float step = ms * (side && ty == 1 ? 0.75f : 1.0f);
        for (k = 1; k < 40; k++) {
            const int heard = ty != 2 || (k & 1) != side;   /* ping-pong: odd repeats on the left, even on the right */
            const float t = step * (float)k;
            const float x = lk_dly_x(t) + 0.5f * (float)echo_shift(ty, k);
            float hgt, age, late;
            a *= fb;
            hgt = 40.0f * fm_sqrtf(wet * a);
            if (x > 115.0f || wet * a < 0.0025f)   /* off the axis, or under -26 dB */
                break;
            if (!heard)
                continue;
            age = fm_minf((float)(k - 1) * 0.1f, 1.0f);
            late = run && k > 3 ? fm_minf((float)(k - 3) * 0.125f, 1.0f) : 0.0f;   /* runaway: past the first
                                                                                   * three, thinner and dimmer */
            lk_ring((int32_t)(x + 0.5f), side ? mid + 1 : mid, hgt * 0.125f, hgt, side ? 2 : 1, late > 0.0f ? w / 2 : w,
                    lk_mix(0x07060Bu, lk_mix888(C[side][0], C[side][1], age), 1.0f - 0.4f * age - 0.35f * late));
        }
    }
    /* the axis's length (2 s) isn't written on the screen: it read as the delay's Time (the 0.4 QA; Evan, 2026-12-01:
     * "take them off"); the manual's Space page says it */
}

/* the tail as rings on a time axis that opens out near the start (x 136 + 25.5 ln(1 + t / 1 s): 40 s at the half's
 * right), above what goes in: a ring at 0 and then each 1.75 times later, each as tall as the tail
 * is then (its dB falling in a line to -60 at the Length), none once it has died away, the first as tall as the mix
 * (6 + 20 mix px); as wide as the room (Room narrow, Cathedral wide); new ones pale, older ones the FX blue, drained
 * toward gray by Damp; 2 px. Inf: all one height, "freeze" in the header. At the left what goes in (Into), lit when
 * the reverb hears it */
static void lk_pic_reverb(void)
{
    static const float WIDE[DR_NREV] = {0.16f, 0.24f, 0.324f, 0.27f, 0.30f};   /* Room, Hall, Cathedral, Chorus hall, Shimmer */
    const int ty = (unsigned)proj.par[P_REV_TYPE] < DR_NREV ? proj.par[P_REV_TYPE] : 2, into = proj.par[P_DLY_ROUTE];
    const float len = rev_secs(proj.par[P_REV_LEN]), mix = (float)proj.par[P_REV_MIX] * 0.01f;
    const float damp = (float)proj.par[P_REV_DAMP] * 0.01f;
    const float r0 = mix > 0.0f ? 12.0f + 22.0f * mix : 8.0f;   /* as tall as the delay's; lit, half again Mix 0's gray
                                                                * ring at least (the review, 2026-11-17) */
    const int32_t mid = 62;
    float t = 0.0f;
    int k;
    for (k = 0; k < 9; k++, t = k == 1 ? 0.42f : t * 1.75f) {
        const float x = 137.0f + 25.7f * fm_logf(1.0f + t), a = len <= 0.0f ? 1.0f : 1.0f - t / len;
        const float ry = r0 * a, age = (float)k / 6.0f;
        uint32_t c;
        if (x > 231.0f || ry < 2.0f)           /* off the axis, or died away */
            break;
        c = lk_mix888(lk_mix888(0xC9F6FFu, 0x507FCEu, fm_minf(age, 1.0f)), 0x3A3646u, fm_minf(damp * age, 0.85f));
        lk_ring_tilt((int32_t)(x + 0.5f), mid, 3.0f + 0.38f * WIDE[ty] * ry, ry,   /* as wide as before */ ty == 3 ? (k & 1 ? -1 : 1) : 0,
                     mix > 0.0f ? lk_mix(0x07060Bu, c, 1.0f) : LK_UNLIT);
    }
    if (ui.view != V_FX2) {                    /* Details' SEL tag over Type says it ("SEL Both"), and sat on these
                                                * words (Evan, 2026-11-18): Space only */
        cv_text(130, 104, &FONT_XS, "echoes", mix > 0.0f && into != 2 ? LK_INK : LK_LABEL);   /* Into: Both, Echoes, */
        cv_text(138 + text_w(&FONT_XS, "echoes"), 104, &FONT_XS, "drones",                    /* Drones; at 15 (Evan), */
                mix > 0.0f && into != 1 ? LK_INK : LK_LABEL);                                 /* one line under the rings */
    }
    /* the axis's length (40 s) isn't written on the screen either: it read as the reverb's Length (Evan, 2026-12-01) */
}

/* THE STRINGS' picture (the board 486:2, redrawn 2026-11-19 as "the pinned lens": the free ends had looked like sperm
 * swimming, Evan): eight strings the same length, each in its own lane (fixed, so a turn of Chord never swaps them),
 * pinned at a nut and a bridge. Each is a vibrating string's blur: a lens widest at the pluck point (Hollow: its whole
 * turn from the nut to the middle), carrying from there as far as Length lets it (Evan, 2026-11-19: Length had shown
 * least; short, only near the pluck point, the rest of the string calm; long, to both ends), as wide as the strings are heard (Mix, and Length as they ring on), each string's
 * share from its own line in the engine; inside it a ripple running along the string, tighter for a higher string (9
 * half-cycles across at drone I's pitch, twice that an octave up), round at Tone 0 and pointed at 100 (Evan: the
 * string's own wave, drawn small, "seemed kind of random"); paler as it rises; off (Mix 0), or on an FM-1 that can't
 * run them, still gray lines */
#define LK_ST_X0 13                          /* the nut's side (the board's 26) */
#define LK_ST_X1 226                         /* the strings end here; the bridge at 227 (the board's 454, 12 px in as the nut) */
#define LK_ST_W (LK_ST_X1 - LK_ST_X0)
#define LK_ST_AMAX 5.0f                      /* a lens's half-width at most (lanes 12 apart) */
#define LK_ST_TN 64                          /* the ripple's shape, a cycle */
static const uint8_t LK_ST_LANE[DR_ST_N] = {4, 0, 2, 6, 7, 5, 1, 3};   /* each string's lane, from the bottom */
static void lk_pic_strings(void)
{
    static float ph[DR_ST_N], sh[DR_ST_N];   /* each ripple's phase; each string's share of the loudest, lately */
    const float heard = dr_st_heard(), m = fm_minf(1.0f, fm_sqrtf(heard) * 0.7f);   /* ~ Mix / 100 */
    const float lit = fm_minf(1.0f, 3.0f * m), amax = LK_ST_AMAX * fm_sqrtf(m);
    const float pl = fm_clampf((float)proj.par[P_ST_HOLLOW] * 0.005f, 0.06f, 0.5f);   /* the pluck point */
    const float pw = 1.0f + 0.03f * (float)proj.par[P_ST_TONE];   /* Tone: 1 a sine, 4 pointed */
    float semi[DR_ST_N], ev[LK_ST_W + 1], tw[LK_ST_TN], lv[DR_ST_N], top = 1.0f;
    int i, x;
    dr_st_semis(semi);
    cv_rect(LK_ST_X0 - 1, 4, 1, 96, LK_RULE);          /* the nut */
    cv_rect(LK_ST_X1 + 1, 4, 1, 96, LK_RULE);          /* the bridge */
    const float lf = (float)proj.par[P_ST_LENGTH] * 0.01f, reach = 0.06f + 1.2f * lf * lf;   /* Length: how far */
    for (x = 0; x <= LK_ST_W; x++) {                   /* the lens: up to the pluck point, then down to the bridge, */
        const float u = (float)x * (1.0f / (float)LK_ST_W);   /* fading from the pluck point as far as Length carries */
        ev[x] = (u < pl ? fm_sinf(0.5f * FM_PI * u / pl) : fm_sinf(0.5f * FM_PI * (1.0f - (u - pl) / (1.0f - pl)))) *
                fm_exp2f(-1.4427f * fm_fabsf(u - pl) / reach);
    }
    for (x = 0; x < LK_ST_TN; x++) {                   /* the ripple: a sine, sharpened by Tone */
        const float sv = fm_sinf(2.0f * FM_PI * (float)x * (1.0f / (float)LK_ST_TN)), av = fm_fabsf(sv);
        tw[x] = av > 0.0f ? (sv < 0.0f ? -fm_powf(av, pw) : fm_powf(av, pw)) : 0.0f;
    }
    for (i = 0; i < DR_ST_N; i++) {                    /* each string's level: its line's peak over a cycle */
        uint32_t w, j;
        float cyc, p = 0.0f;
        const int16_t *ln = dr_st_line(i, &w, &cyc);
        const uint32_t nc = (uint32_t)fm_clampf(cyc, 8.0f, (float)DR_ST_LINE);
        for (j = 1; j <= nc; j += 2)
            p = fm_maxf(p, fm_fabsf((float)ln[(w - j) & (DR_ST_LINE - 1u)]));
        lv[i] = p;
        top = fm_maxf(top, p);
    }
    for (i = 0; i < DR_ST_N; i++) {
        const int32_t cy = 94 - 12 * LK_ST_LANE[i];
        const float n = fm_clampf(semi[i], -12.0f, 24.0f), t = (n + 12.0f) * (1.0f / 36.0f), r = fm_exp2f(n * (1.0f / 12.0f));
        const uint32_t hue = (uint32_t)(120.0f + 81.0f * t) << 16 | (uint32_t)(173.0f + 73.0f * t) << 8 | 255u;
        const uint32_t c24 = lk_mix888(0x07060Bu, hue, 0.35f + 0.65f * lit);   /* from its own blue, dim (Evan: from the
                                                  unlit gray it passed a mauve, "kind of red ... not on brand") */
        const uint16_t c = lk_mix(0x07060Bu, c24, 0.35f), cs = lk_mix(0x07060Bu, c24, 1.0f);
        const float k = fm_clampf(9.0f * r, 3.0f, 36.0f);   /* half-cycles across */
        float a;
        int16_t prev = 0;
        if (heard <= 0.0f) {                     /* still */
            sh[i] = 0.0f;
            cv_rect(LK_ST_X0, cy, LK_ST_W + 1, 1, LK_UNLIT);
            continue;
        }
        sh[i] = fm_maxf(fm_sqrtf(lv[i] / top), sh[i] * 0.9f);   /* the square root evens them */
        a = amax * (0.4f + 0.6f * sh[i]);
        ph[i] += 0.35f * r;                      /* the ripple runs, faster for a higher string */
        if (ph[i] > 1000.0f)
            ph[i] -= 1000.0f;
        for (x = 0; x < LK_ST_W; x += 2) {       /* the lens's edge, faint, then the ripple over it */
            const int xn = x + 2 > LK_ST_W ? LK_ST_W : x + 2;
            const int32_t e0 = (int32_t)fm_floorf(a * ev[x] + 0.5f), e1 = (int32_t)fm_floorf(a * ev[xn] + 0.5f);
            cv_line(LK_ST_X0 + x, cy - e0, LK_ST_X0 + xn, cy - e1, c);
            cv_line(LK_ST_X0 + x, cy + e0, LK_ST_X0 + xn, cy + e1, c);
        }
        for (x = 0; x <= LK_ST_W; x++) {
            const float q = 0.5f * k * (float)x * (1.0f / (float)LK_ST_W) - ph[i] * (1.0f / (2.0f * FM_PI));
            const int ti = (int)((q - fm_floorf(q)) * (float)LK_ST_TN) & (LK_ST_TN - 1);
            const int16_t yy = (int16_t)(cy - (int32_t)fm_floorf(tw[ti] * a * ev[x] + 0.5f));
            if (x)
                cv_line(LK_ST_X0 + x - 1, prev, LK_ST_X0 + x, yy, cs);
            prev = yy;
        }
    }
}

static void lk_pic_space(void)
{
    lk_pic_delay();
    lk_pic_reverb();
    cv_rect(123, 4, 1, LK_PIC_H - 8, LK_RULE);   /* DELAY | REVERB */
    cv_text(10, 2, &LK_F_SMALL, "DELAY", LK_FX);
    cv_text(130, 2, &LK_F_SMALL, "REVERB", LK_REV_C);
}

/* Pitch's picture (Evan, 2026-11-17): one wave over the other on one clock, drone I above, drone II below, each
 * drone's name at its lane's left (II with its interval, the arrow first), so the two pitches can be compared */
#ifndef LK_BED_RA
#define LK_BED_RA 0.35f                         /* the river's half height while the bed shows, of the wave's */
#endif
#ifndef LK_BED_SHAPE
#define LK_BED_SHAPE 0.5f                       /* the filter's -24 .. 0 dB share of the bed; the resonance the rest */
#endif
static const uint32_t LK_DRONE888[2] = {0xFF9A1Fu, 0x1FC8FFu};   /* LK_DRONE's, 0xRRGGBB (to dim it) */
static void lk_pitch_lanes(void)
{
    const float p1 = dr_pitch[0] + dr_mac_pitch(0), p2 = dr_pitch[1] + dr_mac_pitch(1);
    /* Across the page two cycles of the lower drone; each drone's captured cycle repeated at its own rate, placed by
     * when it was captured (the engine's common sample clock), so a detune slides II along I at the beat rate and a
     * pure interval stands still. A tick where each cycle starts, on the lanes' inner edges (a wave with several
     * bumps a cycle still counts). Its Reso turning or its filter key tapped: the river bed, below, grown to the
     * whole picture */
    static const char *const MODE[3] = {"LP", "BP", "HP"};
    static float mx[2];                        /* each drone's bed coming in (0 .. 1) */
    static uint32_t last;
    static int16_t bed[2][57];
    const int32_t x0 = 8, w = 224, H = LK_PIC_H, lh = H / 2;
    const float ci0 = dr_scope_ci[0] > 1e-6f ? dr_scope_ci[0] : 8.1757989f * fm_exp2f(p1 / 12.0f) / DR_SR;
    const float ci1 = dr_scope_ci[1] > 1e-6f ? dr_scope_ci[1] : 8.1757989f * fm_exp2f(p2 / 12.0f) / DR_SR;
    const float win = 2.0f / fm_minf(ci0, ci1);        /* samples across the page */
    const float lag = (float)(int32_t)(dr_scope_t0[0] - dr_scope_t0[1]);   /* II's capture began this much earlier */
    const uint32_t now = plat_ms();
    const float dt = fm_minf((float)(now - last) * 0.001f, 0.1f);
    int over[2], reso[2], bg;
    float mb;
    int g, j, i;
    last = now;
    for (g = 0; g < 2; g++) {                  /* in about 0.2 s, back over about 0.5 s */
        over[g] = now < ui.filt_t[g];          /* its filter key tapped: the type and key by the name */
        reso[g] = now < ui.touch_t[g ? 3 : 1] + 300u;   /* its Reso turning, and 1.5 s after */
        mx[g] = over[g] || reso[g] ? fm_minf(mx[g] + dt / 0.2f, 1.0f) : fm_maxf(mx[g] - dt / 0.5f, 0.0f);
    }
    /* the bed grows to the whole picture (Evan, 2026-11-18: "the height should increase by a lot and then slide back
     * down to the wave form"; a lane is ~33 px, too short to tell LP, BP and HP apart): the drone being touched, or
     * the one further in; the other drone fades out under it and comes back as it slides down */
    bg = (over[1] || reso[1]) && !(over[0] || reso[0]) ? 1 : (over[0] || reso[0]) && !(over[1] || reso[1]) ? 0 :
         mx[1] > mx[0];
    mb = mx[bg] * mx[bg] * (3.0f - 2.0f * mx[bg]);   /* eased */
    for (g = 0; g < 2; g++) {
        const int big = g == bg && mb > 0.0f;
        const float fo = g == bg ? 1.0f : 1.0f - mb;   /* the other drone, fading under the big bed */
        const int32_t ly = big ? (int32_t)((float)(g * lh) * (1.0f - mb) + 0.5f) : g * lh;   /* its name row slides
                                                * to the top (II's), its lane's floor to the picture's (I's) */
        const int32_t lb = big ? (int32_t)((float)(g * lh + lh) + (float)(H - g * lh - lh) * mb + 0.5f) : g * lh + lh;
        const int32_t base = ly + 2 + LK_B(LK_F_DRONE);
        const int32_t wt = g * lh + (int32_t)LK_F_DRONE.h + (g ? 7 : 3), wb = g * lh + lh - (g ? 3 : 7);   /* room for
                                                * the ticks: under I's wave, over II's (the wave keeps its lane) */
        const int32_t mid = (wt + wb) / 2, amp = (wb - wt) / 2;
        const float ci = g ? ci1 : ci0, dec = (float)(dr_scope_dec[g] ? dr_scope_dec[g] : 1u);
        const float off = g ? lag * ci1 : 0.0f;  /* II's phase at I's capture start */
        const uint16_t nc = fo >= 1.0f ? LK_DRONE[g] : lk_mix(0x07060Bu, LK_DRONE888[g], fo);
        float br, cl;
        int32_t x;
        if (fo < 0.03f)                        /* under the other's bed */
            continue;
        x = cv_text(10, ly + 2, &LK_F_DRONE, g ? "II" : "I", nc) + 6;
        if (over[g]) {                         /* "BP [A#3]", the interval giving way meanwhile */
            const int m = gpar(g, GP_MODE);
            lk_key(cv_text(x, base - LK_B(LK_F_SMALL), &LK_F_SMALL, MODE[(unsigned)m < 3u ? m : 0], nc) + 5,
                   base, LK_BKEY[g ? 7 : 2]);
        } else if (g) {
            char t[24];
            const int c1 = proj.par[DR_GP(0, GP_PITCH)],
                      c2 = proj.par[P_PLINK] ? c1 + proj.par[P_PLINK_OFF] : proj.par[DR_GP(1, GP_PITCH)];
            if (!dr_tun_name(proj.par[P_TUNING], c1, c1, c2, t))
                lk_interval(t, c2 - c1);
            if (c2 != c1) {                    /* the arrow first, beside the name: which drone is higher, at a
                                                * glance (Evan, 2026-11-17) */
                lk_arrow(x, base - 1, 11, c2 > c1, nc);
                x += 13;
            }
            cv_text(x, base - LK_B(LK_F_SMALL), &LK_F_SMALL, t, nc);
        }
        {   /* its Reso turning or its filter key tapped: the filter's curve as a still, thin line, a river bed, and
             * the wave flowing on it as the river, its middle following the bed (Evan, 2026-11-17: "a river bed where
             * the wave form is a moving river") */
            const float ra = (float)amp * LK_BED_RA;  /* the river's half height on its bed, thin, so the bed gets
                                                * the room */
            const float gap = 3.0f;                   /* between the river and its bed, so the bed reads (Evan,
                                                * 2026-11-17: "a tiny bit more room"); the wave slides up with it */
            const int32_t bt = ly + (int32_t)LK_F_DRONE.h + 3, bb = lb - 2;   /* the bed's room: under the name to
                                                * the floor, the ticks' room too (they sit on the bed) */
            const float me = mx[g] * mx[g] * (3.0f - 2.0f * mx[g]);
            const float span = ((float)(bb - bt) - 2.0f * ra - gap) * me, rr = reso_now(g) * 0.001f;   /* it rises
                                                * from the floor as it comes in and slides back down */
            const float bx = 56.0f * fm_clampf(dr_cut[g] * 0.01f, 0.0f, 1.0f), bs = (22.0f - 14.0f * rr) * 0.25f;
            if (mx[g] > 0.0f)
                for (i = 0; i <= 56; i++) {         /* the filter's shape, -24 .. 0 dB over the bed's lower part;
                                                * the resonance a peak at the cutoff over the rest, its height
                                                * Reso as heard, evenly over the dial (the review: 5-6 px at 86) */
                    const float d = filt_db(g, dr_cut[g], 100.0f * (float)i / 56.0f), u = ((float)i - bx) / bs;
                    const float pk = u > -3.0f && u < 3.0f ? rr * fm_exp2f(-1.442695f * u * u) : 0.0f;
                    bed[g][i] = (int16_t)(bb - (int32_t)(((fm_clampf(d, -24.0f, 0.0f) + 24.0f) / 24.0f * LK_BED_SHAPE +
                                                          (1.0f - LK_BED_SHAPE) * pk) * span + 0.5f));
                }
            if (!lk_heard(g, &br, &cl)) {
                cv_rect(x0, mid, w, 1, LK_UNLIT);
                continue;
            }
            br *= fo;
            {
                const float sc = (float)amp / (float)((H - 2 - (2 + (int32_t)LK_F_DRONE.h + 2)) / 2);
                const float m = me;
                if (m > 0.0f) {                /* the bed: 1 px, still, light (the drone's light end halfway to
                                                * white, the review: drone II's read gray), coming in with it; a
                                                * white tick under the cutoff; 2 px while it's big */
                    const uint32_t l = lk_ramp888(g, 1.0f);
                    const uint32_t hi = ((l >> 16 & 255u) + 255u) / 2u << 16 | ((l >> 8 & 255u) + 255u) / 2u << 8 |
                                        ((l & 255u) + 255u) / 2u;
                    const uint16_t bc = lk_mix(0x07060Bu, hi, m * fo);
                    const int32_t cx = x0 + (int32_t)(bx * 4.0f);
                    for (i = 1; i <= 56; i++) {
                        cv_line(x0 + 4 * (i - 1), bed[g][i - 1], x0 + 4 * i, bed[g][i], bc);
                        if (big && mb > 0.5f)
                            cv_line(x0 + 4 * (i - 1), bed[g][i - 1] + 1, x0 + 4 * i, bed[g][i] + 1, bc);
                    }
                    if (m > 0.5f)
                        cv_rect(cx < x0 + 1 ? x0 + 1 : cx > x0 + w - 3 ? x0 + w - 3 : cx, bb - 3, 2, 4, LK_WHITE);
                }
                for (j = 0; j < LK_STRANDS; j++) {
                    const uint16_t c = lk_mix(0x07060Bu, lk_ramp888(g, (float)j / (float)(LK_STRANDS - 1)), br);
                    int32_t py = 0;
                    for (i = 0; i < w; i++) {
                        float ph = off + (float)i / (float)(w - 1) * win * ci;   /* cycles */
                        int k;
                        int32_t y;
                        float v;
                        ph -= fm_floorf(ph);
                        k = (int)((ph / ci + 1.0f) / dec) - 1;   /* point k sits at ((k + 1) dec - 1) samples */
                        k = k < 0 ? 0 : k > DR_SCOPE_N - 1 ? DR_SCOPE_N - 1 : k;
                        v = (float)lk_hist[g][j][k] * sc;   /* its lane's height at any level: a quiet drone dims,
                                                * it doesn't shrink (the review) */
                        y = mid - (int32_t)v;
                        if (m > 0.0f) {        /* on the bed: its middle ra over the bed, its height ra */
                            const float u = (float)i * 0.25f;
                            const int a = u >= 56.0f ? 55 : (int)u;
                            const float f = u - (float)a, b = (float)bed[g][a] + ((float)bed[g][a + 1] - (float)bed[g][a]) * f;
                            const float yr = b - gap - ra - v * ra / (float)(amp > 0 ? amp : 1);
                            y = (int32_t)((float)y + ((yr - (float)y) * m) + 0.5f);
                        }
                        if (i) {
                            cv_line(x0 + i - 1, py, x0 + i, y, c);
                            cv_line(x0 + i - 1, py + 1, x0 + i, y + 1, c);
                        }
                        py = y;
                    }
                }
                if (m > 0.5f) {                /* on the bed: the cycle ticks sit on it (the review) */
                    for (i = 0; i < w; i++) {
                        const float a = off + (float)i / (float)(w - 1) * win * ci, b = off + (float)(i + 1) / (float)(w - 1) * win * ci;
                        if (i == 0 ? a - fm_floorf(a) < 1e-3f : fm_floorf(b) != fm_floorf(a)) {
                            const int32_t tx = i < 1 ? 1 : i > w - 3 ? w - 3 : i;
                            const int ia = tx / 4 > 55 ? 55 : tx / 4;
                            cv_rect(x0 + tx, bed[g][ia] - 2, 2, 5, nc);
                        }
                    }
                    continue;
                }
            }
            for (i = 0; i < w; i++) {          /* a tick at each cycle's start: under I's wave, over II's; 2 px,
                                                * kept in from the edges (the review) */
                const float a = off + (float)i / (float)(w - 1) * win * ci, b = off + (float)(i + 1) / (float)(w - 1) * win * ci;
                if (i == 0 ? a - fm_floorf(a) < 1e-3f : fm_floorf(b) != fm_floorf(a)) {
                    const int32_t tx = x0 + (i < 1 ? 1 : i > w - 3 ? w - 3 : i);
                    cv_rect(tx, g ? wt - 5 : wb, 2, 5, nc);
                }
            }
        }
    }
}
static void lk_pic(void)
{
    const int msg = plat_ms() < ui.msg_until;
    uint32_t h = hash(hash(2166136261u, 0x4C50u | (uint32_t)msg | (uint32_t)lit(0) << 1 | (uint32_t)lit(2) << 2 |
                                            (ui.btn >> B_SEL & 1u) << 3 | (uint32_t)ui.view << 4),
                      msg ? ui.msg_until : 0);
    if (h == ui.sig[1] && ui.frame % SCOPE_EVERY)
        return;
    ui.sig[1] = h;
    cv_begin(240, LK_PIC_H, LK_BG);
    switch (ui.view) {
    case V_PLAY2: lk_pic_drones1(); break;
    case V_LIFE: lk_pic_life(); break;
    case V_TONE: lk_pic_tone(); break;
    case V_NOISE2: lk_pic_noise2(); break;
    case V_OSC: lk_pic_osc(); break;
    case V_SOURCE: lk_pic_source(); break;
    case V_PARTNER: lk_pic_partner(); break;
    case V_MOVES: lk_pic_moves(); break;
    case V_LFO: lk_pic_lfo(); break;
    case V_LFO2: lk_pic_mods(); break;
    case V_PULSE: lk_pic_swell(); break;
    case V_SETUP: lk_pic_setup1(); break;
    case V_SETUP2: lk_pic_setup2(); break;
    case V_MIDI: lk_pic_midi(); break;
    case V_FXLFO: lk_pic_fxlfo(); break;
    case V_FX:
    case V_FX2: lk_pic_space(); break;
    case V_STRINGS: lk_pic_strings(); break;
    default: lk_pic_drones2(); break;
    }
    if (ui.view == V_FX2 && !msg) {            /* Details' second jobs, on the rule above Time and Type: the delay's
                                                * type, what goes into the reverb; SEL held, the value they return to */
        int c;
        for (c = 1; c < 4; c += 2) {
            char t[16];
            const int ps = sel_job(ui.view, c), held = (int)(ui.btn >> B_SEL & 1u);
            if (held)                          /* SEL held: the job it returns to, by name ("time", "type") */
                scopy(t, c == 1 ? "time" : "type");
            else
                dr_param_text(ps, proj.par[ps], t);
            lk_sel_tag(c, t, held);
        }
    }
#if OM_PLAITS
    if (ui.view == V_OSC && !msg) {            /* Osc's SEL tags (row 128, lk_sel_col): "eng" over KNOB 1 / 3, the
                                                * Harmonics by the engine's name over KNOB 2 / 4 ("spread 50",
                                                * Wavetable "bank 40"), none on X-Wave; SEL held, the boxes fill (the
                                                * cards say the rest) */
        /* (no "turn [SEL] + KNOB 1 / 3: engine" hint on opening since row 128: the boxes over the knobs say it;
         * Evan, 2026-11-27, it showed for a moment before them) */
        const int held = (int)(ui.btn >> B_SEL & 1u);
        int g;
        for (g = 0; g < 2; g++) {
            const int en = pl_shown(g), p = P_PL_HARM_0 + g;
            char t[24], *q;
            lk_sel_col(2 * g, held ? "" : "eng", held, g ? 128 : 8, g ? 232 : 112);   /* (row 128) */
            if (en == PL_OURS)                 /* X-Wave: no Harmonics */
                continue;
            q = scopy(t, PL_KNOB[en][2]);
            t[0] = (char)(t[0] + 32);          /* lower case, as Strings' "hollow 60" */
            *q++ = ' ';
            lk_text(p, proj.par[p], q);
            lk_sel_col(2 * g + 1, held ? "" : t, held, g ? 128 : 8, g ? 232 : 112);
        }
    }
#endif
#if OM_PLAITS
    if (ui.view == V_TONE && !msg) {           /* Noise's second jobs (0.4), as Osc's: each half's source from its
                                                * left edge ("filtered"); SEL held, the boxes fill (the cards say the
                                                * rest: Source by KNOB 1 / 3; KNOB 2 / 4 alone Color, or the
                                                * engine's Reso or Density). No hint on opening (Evan, 2026-11-27, row
                                                * 128: Osc's and Noise's both taken out) */
        const int held = (int)(ui.btn >> B_SEL & 1u);
        int g;
        for (g = 0; g < 2; g++) {
            const int src = proj.par[P_NZ_SRC_0 + g];
            char t[24];
            int k;
            scopy(t, DR_NZ_NAME[src >= 0 && src < DR_NNZ ? src : 0]);   /* (its octave: Noise setup's) */
            for (k = 0; t[k]; k++)             /* lower case, as Strings' "hollow 60" */
                if (t[k] >= 'A' && t[k] <= 'Z')
                    t[k] = (char)(t[k] + 32);
            lk_sel_tag_at(g ? 128 : 8, held ? "" : t, held);
        }
    }
#endif
#if OM_PLAITS
    if (ui.view == V_NOISE2 && !msg) {         /* Noise setup's one second job: each engine's octave, from its half's
                                                * left edge ("+1 oct"); none on white-pink (not tuned) */
        const int held = (int)(ui.btn >> B_SEL & 1u);
        int g;
        for (g = 0; g < 2; g++) {
            char t[16];
            if (proj.par[P_NZ_SRC_0 + g] == DR_NZ_OURS)
                continue;
            lk_text(P_NZ_OCT_0 + g, proj.par[P_NZ_OCT_0 + g], t);
            lk_sel_tag_at(g ? 128 : 8, held ? "" : t, held);
        }
    }
#endif
    if (ui.view == V_STRINGS && !msg) {        /* Strings: Hollow over Tone, named (a number alone says nothing) */
        char t[16] = "hollow ";
        if (ui.btn >> B_SEL & 1u)
            scopy(t, "tone");
        else
            itoa_u((uint32_t)proj.par[P_ST_HOLLOW], t + 7);
        lk_sel_tag(2, t, (int)(ui.btn >> B_SEL & 1u));
    }
    if (msg)
        lk_banner();
    cv_blit(0, LK_PIC_Y);
}

/* ---------------------------------------------------------- values row --- */
/* four columns of 56, each its name (20, else 18, else 17), its value (26 turning, 21 at rest, the unit smaller,
 * shrinking when long) on one baseline, and its meter; the knob turning in its drone's outline */
/* THE METERS' ONE FAMILY (Evan, 2026-11-07): every plain amount a row of 8 dots of 5 px, each page in its own colors (the
 * cells, pills, stripes and rulers before it); the meaningful ones keep their own: a caution's red, the centered rows,
 * the crossfaders, one of n, X-Wave's ticks */
static void lk_dotrow(int32_t cx, int32_t y, float frac, uint32_t c0, uint32_t c1, int red, int gray)   /* red: the last
                                                                                                  * n red, the value
                                                                                                  * rounding up into
                                                                                                  * them; gray: lit
                                                                                                  * but unheard */
{
    const float v = fm_clampf(frac, 0.0f, 1.0f) * 8.0f;
    int i, n = red && v > (float)(8 - red) ? (int)(v + 0.999f) : (int)(v + 0.5f);
    for (i = 0; i < 8; i++) {
        const int32_t x = cx - 25 + (int32_t)((float)i * 6.5f + 0.5f);
        const int r = red && i >= 8 - red;
        if (i < n) {
            cv_round(x, y, 5, 5, 2, r ? LK_RED : gray ? LK_UNLIT : lk_mix(c0, c1, (float)i / 7.0f));
        } else {
            cv_round(x, y, 5, 5, 2, r ? LK_RED : LK_UNLIT);
            cv_round(x + 1, y + 1, 3, 3, 1, LK_BG);
        }
    }
}
static void lk_cdots_c(int32_t cx, int32_t y, float frac, uint32_t c0, uint32_t c1)   /* 9 dots lit from the middle
                                                                                     * toward the value, c0 at the
                                                                                     * middle to c1 at the ends */
{
    const int k = (int)((fm_clampf(frac, 0.0f, 1.0f) - 0.5f) * 8.0f + (frac >= 0.5f ? 0.5f : -0.5f));
    const int a = k < 0 ? 4 + k : 4, b = k < 0 ? 4 : 4 + k;
    int i;
    for (i = 0; i < 9; i++) {
        const int32_t x = cx - 26 + (int32_t)((float)i * 5.75f + 0.5f);
        if (i >= a && i <= b) {
            cv_round(x, y, 5, 5, 2, lk_mix(c0, c1, (float)(i < 4 ? 4 - i : i - 4) / 4.0f));
        } else {
            cv_round(x, y, 5, 5, 2, LK_UNLIT);
            cv_round(x + 1, y + 1, 3, 3, 1, LK_BG);
        }
    }
}
static void lk_dots(int32_t cx, int32_t y, float frac, int g, int caution)   /* a dot row: 8 of 5 px; caution:
                                                                               * the last one red */
{
    int i, n = (int)(fm_clampf(frac, 0.0f, 1.0f) * 8.0f + 0.5f);
    for (i = 0; i < 8; i++) {
        const int32_t x = cx - 25 + (int32_t)((float)i * 6.5f + 0.5f);
        const uint16_t c = caution && i == 7 ? LK_RED : lk_ramp(g, (float)i / 7.0f);
        if (i < n) {
            cv_round(x, y, 5, 5, 2, c);
        } else {
            cv_round(x, y, 5, 5, 2, caution && i == 7 ? LK_RED : LK_UNLIT);
            cv_round(x + 1, y + 1, 3, 3, 1, LK_BG);
        }
    }
}

/* the Swell's meter: 9 pills of 5 in its coral ramp, unlit ones outlined; centred (Shape): from the middle one toward
 * gate (left) or ramp (right), even lighting the middle alone (the spec; the board, ARP 262:4) */
static void lk_dotrow(int32_t cx, int32_t y, float frac, uint32_t c0, uint32_t c1, int red, int gray);
static void lk_cdots_c(int32_t cx, int32_t y, float frac, uint32_t c0, uint32_t c1);
static void lk_pills(int32_t cx, int32_t y, float frac, int centred)   /* ARP's: a dot row in the Swell's coral, Shape's
                                                                       * from the middle (one meter family: Evan,
                                                                       * 2026-11-07, "dots, cells and pills look the
                                                                       * same") */
{
    if (centred)
        lk_cdots_c(cx, y, frac, 0xFF8F73u, 0xFFF0E6u);
    else
        lk_dotrow(cx, y, frac, 0xFF8F73u, 0xFFF0E6u, 0, 0);
}

static void lk_cells(int32_t cx, int32_t y, float frac, uint32_t c0, uint32_t c1, int caution)   /* ENV's: a dot row
                                                                                          * in its colors; caution
                                                                                          * (Feedback): the last two
                                                                                          * red */
{
    lk_dotrow(cx, y, frac, c0, c1, caution ? 2 : 0, 0);
}

static void lk_stripes(int32_t cx, int32_t y, float frac, int g, int gray)   /* EDIT's: a dot row in the drone's
                                                                                * ramp (was a stripe gauge), gray when
                                                                                * unheard */
{
    (void)y;
    lk_dotrow(cx, 70, frac, LK_RAMP[g][0], LK_RAMP[g][1], 0, gray);
}

static void lk_ticks4(int32_t cx, int32_t y)    /* under X-Wave's gauge: sine, triangle, saw, square */
{
    int k;
    for (k = 0; k < 4; k++)
        cv_rect(cx - 24 + (int32_t)(k * 46 / 3), y, 1, 3, LK_LABEL);
}

static void lk_cdots(int32_t cx, int32_t y, float frac)   /* Tune's: from the middle, in the neutral ramp */
{
    lk_cdots_c(cx, y, frac, LK_RAMP[LK_G][0], LK_RAMP[LK_G][1]);
}
static void lk_xfader(int32_t cx, int32_t y, float frac, int g)   /* Osc/Sub: the oscillators' color to a white mark,
                                                                    * the sub's lighter tint after it */
{
    const int32_t x0 = cx - 25, w = 50, m = x0 + (int32_t)(fm_clampf(frac, 0.0f, 1.0f) * (float)w);
    cv_rect(x0, y + 1, w, 3, lk_ramp(g, 0.75f));
    if (m > x0)
        cv_rect(x0, y + 1, m - x0, 3, LK_DRONE[g]);
    cv_rect(m - 1, y - 2, 2, 9, LK_WHITE);
}

static void lk_xfade_col(int32_t cx, int32_t y, float frac)   /* Tone's Color, as lk_xfader: pink as far as it
                                                                 * goes, white after it, a white mark */
{
    const int32_t x0 = cx - 25, w = 50, m = x0 + (int32_t)(fm_clampf(frac, 0.0f, 1.0f) * (float)w);
    cv_rect(x0, y + 1, w, 3, lk_mix(0x07060Bu, 0xFFFFFFu, 0.6f));
    if (m > x0)
        cv_rect(x0, y + 1, m - x0, 3, lk_mix(0x07060Bu, LK_PINK, 1.0f));
    cv_rect(m - 1, y - 2, 2, 9, LK_WHITE);
}

static void lk_one_of(int32_t cx, int32_t y, int n, int at, int g)   /* one of n segments, the chosen one lit */
{
    const int32_t sw = (50 - 2 * (n - 1)) / n;
    int k;
    for (k = 0; k < n; k++) {
        const int32_t x = cx - 25 + k * (sw + 2);
        cv_round(x, y, sw, 5, 1, k == at ? LK_DRONE[g] : LK_UNLIT);
        if (k != at)
            cv_round(x + 1, y + 1, sw - 2, 3, 1, LK_BG);
    }
}

static void lk_one_of_dots(int32_t cx, int32_t y, int n, int at, int g)   /* one dot of n lit (Mods' Source, Wander's
                                                                        * Scale: Evan, 2026-11-07, dots, not segments) */
{
    const int32_t step = 8, x0 = cx - (step * (n - 1)) / 2 - 2;
    int k;
    for (k = 0; k < n; k++) {
        cv_round(x0 + k * step, y, 5, 5, 2, k == at ? (g == LK_G ? LK_INK : LK_DRONE[g]) : LK_UNLIT);
        if (k != at)
            cv_round(x0 + k * step + 1, y + 1, 3, 3, 1, LK_BG);
    }
}

static const felucca_font_t *lk_name_font(const char *s)
{
    return text_w(&FONT_T20, s) <= 52 ? &FONT_T20 : text_w(&FONT_T18, s) <= 52 ? &FONT_T18 : &FONT_Q17;
}

/* a value's words in the new look: X-Wave's waves short and lower case, as the boards ("saw", "tri", "saw/sqr") */
static void lk_text(int p, int v, char *t)
{
    dr_param_text(p, v, t);
    if (p == P_MIDI_CH && proj.par[P_MIDI_MODE] == DR_MIDI_MULTI) {   /* Multi: drone I's channel and the next, "4-5" */
        const int c = v < 15 ? v : 15;
        itoa_u((uint32_t)c, t);
        while (*t)
            t++;
        *t++ = '-';
        itoa_u((uint32_t)(c + 1), t);
        return;
    }
#if OM_PLAITS
    if (p == P_PL_ENG_0 || p == P_PL_ENG_1) {  /* the engine, short to fit its card */
        static const char *const SHORT[PL_NENG] = {"Wave", "Additive", "Str. m.", "Analog", "Swarm", "Wavetbl",
                                                    "Formant"};
        scopy(t, SHORT[v >= 0 && v < PL_NENG ? v : 0]);
        return;
    }
    if (p == P_PL_HARM_0 || p == P_PL_HARM_1) {   /* the Harmonics: 0..100, none on X-Wave (Wavetable's Bank too:
                                                    * Plaits glides through its four banks over the first half, then
                                                    * steps through them, lo-fi, over the second) */
        if (pl_shown(p - P_PL_HARM_0) == PL_OURS)
            scopy(t, "-");
        else
            itoa_u((uint32_t)(v < 0 ? 0 : v), t);
        return;
    }
    if (p == P_NZ_SRC_0 || p == P_NZ_SRC_1) {  /* a noise source, short to fit its card (the tag says it whole) */
        static const char *const SHORT[DR_NNZ] = {"W-pink", "Filtered", "Particle"};
        scopy(t, SHORT[v >= 0 && v < DR_NNZ ? v : 0]);
        return;
    }
    if (p == P_NZ_OCT_0 || p == P_NZ_OCT_1) {  /* the noise's octave: "note" on the drone's, "+2 oct" over it */
        if (v <= 0) {
            scopy(t, "note");
        } else {
            t[0] = '+';
            t[1] = (char)('0' + (v > 9 ? 9 : v));
            scopy(t + 2, " oct");
        }
        return;
    }
    if (pl_card_name(p)) {                     /* an engine's control: the plain 0..100 */
        itoa_u((uint32_t)(v < 0 ? 0 : v), t);
        return;
    }
#endif
    if (p == P_PULSE_RATE) {                   /* below 1 Hz the seconds a breath ("5.9s"), Hz above (the spec) */
        const float hz = dr_pulse_hz(v);
        if (hz < 1.0f) {
            const float sec = 1.0f / hz;
            const int d = sec < 10.0f ? (int)(sec * 10.0f + 0.5f) : (int)(sec + 0.5f) * 10;
            char *q = t;
            itoa_u((uint32_t)(d / 10), q);
            while (*q)
                q++;
            if (sec < 10.0f) {
                *q++ = '.';
                *q++ = (char)('0' + d % 10);
            }
            scopy(q, "s");
        }
        return;
    }
    if (p == P_LFO_RMOD_SRC) {                 /* "LFO I", "LFO II", "LFO I+II" */
        char b[8];
        scopy(b, t);
        scopy(scopy(t, "LFO "), b);
        return;
    }
    if (p == P_WANDER) {                       /* "4.4-9s": no ".0" (the spec) */
        char *q, *o;
        for (q = o = t; *q; q++)
            if (!(q[0] == '.' && q[1] == '0' && (q[2] == '-' || q[2] == 's')))
                *o++ = *q;
            else
                q++;
        *o = 0;
        return;
    }
    if (p < P_XMOD && p % GP_N == GP_WAVE) {
        char *q;
        if (t[0] == 'T' && t[1] == 'r' && t[2] == 'i' && t[3] == 'a')
            t[3] = 0;                          /* Triangle: tri */
        for (q = t; *q; q++)
            if (*q >= 'A' && *q <= 'Z')
                *q = (char)(*q + 32);
    }
}

/* a knob that does nothing heard just now, and why: Width (the pulse width) without a square in the wave */
static const char *lk_unheard(int p)
{
    if (p == P_MIDI_CH && proj.par[P_MIDI_MODE] == DR_MIDI_OFF)   /* MIDI's channel with the notes off: gray in place */
        return "notes off";
    if (p == P_MIDI_SPLIT && proj.par[P_MIDI_MODE] != DR_MIDI_SPLIT)   /* the split note, but not split */
        return "not split";
    if (p >= P_ST_CHORD && p <= P_ST_HOLLOW && !proj.par[P_ST_MIX])   /* the strings off: their settings gray */
        return "Mix 0";
#if OM_PLAITS
    if (pl_card_name(p))                        /* an engine: Width is always heard */
        return 0;
#endif
    if (p < P_XMOD && p % GP_N == GP_WIDTH && gpar(p / GP_N, GP_WAVE) < 70)
        return "needs sqr";
    if (p < P_XMOD && p % GP_N == GP_DETUNE && !gpar(p / GP_N, GP_PARTNER))   /* its partner off (Evan, 2026-11-08) */
        return p / GP_N ? "needs [F#4]" : "needs [F#3]";
    return 0;
}

/* a value's second line (the boards'): "just" under a just interval and Shift's interval under its cents (1: under the
 * value, raised); the LFO pages' swing in real units in the meter band, their sliders the meters (2; a leading '>'
 * draws an arrow); Scale's long names on two lines at the value's size (3). 0: none */
static void lk_swing(char *q, float x, const char *unit)   /* "±3.6 oct", "±12c", one decimal below 10 */
{
    q = scopy(q, "\xC2\xB1");
    if (x < 9.95f)
        q = dec1(x, q);
    else {
        itoa_u((uint32_t)(x + 0.5f), q);
        while (*q)
            q++;
    }
    scopy(q, unit);
}

/* on a Tuning other than 12-tone and Quarter */
static int lk_tuned(void) { return proj.par[P_TUNING] != DR_TUN_12 && proj.par[P_TUNING] != DR_TUN_24; }
static int lk_line2(int p, int v, char *t, char *t2)
{
    const int gp = p < P_XMOD ? p % GP_N : -1;
    const float mv = (float)proj.par[P_MOVE] * 0.02f, d = (float)v * 0.01f, c = d * fm_fabsf(d) * mv;
    char *q;
    t2[0] = 0;
    if (gp == GP_NOISE && v > 100) {           /* NOISE ONLY (0.4): past 100 the number runs on, "only" under it
                                                * (Evan, 2026-11-23: A, the big number moving as the hand turns) */
        itoa_u((uint32_t)v, t);
        scopy(t2, "only");
        return 1;
    }
    if (p == P_CLK_SYNC) {                     /* what the clock is doing (the board's Sync states, 300:7) */
        if (!v) {
            scopy(t2, "free time");
        } else if (clk.following) {
            q = t2;
            itoa_u((uint32_t)clk.shown, q);
            while (*q)
                q++;
            scopy(q, " BPM");
        } else if (dr_ext_spb > 0.0f) {
            q = scopy(t2, "keeps ");
            itoa_u((uint32_t)(60.0f * DR_SR / dr_ext_spb + 0.5f), q);
        } else {
            scopy(t2, "no clock");
        }
        return 1;
    }
    if (gp == GP_INTERVAL) {                   /* "+5th just": "just" under it; on a Tuning the name alone (that
                                                * Tuning's fifth: tempered or just means nothing there) */
        for (q = t; *q && *q != ' '; q++)
            ;
        if (lk_tuned()) {
            /* in the Tuning's own terms (ledger 3a): what it plays, from the drone's note ("+7/4", "-11\19") */
            const int tn = proj.par[P_TUNING], g = p / GP_N, a = lk_tun_note(tn, proj.par[DR_GP(g, GP_PITCH)]);
            const float se = dr_partner_semi(g, v);
            const int b = a + (int)(se * 100.0f + (se < 0.0f ? -0.5f : 0.5f));
            char n[12];
            *q = 0;
            if (dr_tun_name(tn, proj.par[DR_GP(0, GP_PITCH)], a, b, n)) {
                t[0] = b < a ? '-' : '+';
                scopy(t + 1, n);
            }
            return 0;
        }
        if (*q) {
            *q = 0;
            scopy(t2, q + 1);
            return 1;
        }
        return 0;
    }
    if (p == P_SHIFT_MOVE) {                   /* plain cents, the fourths and fifths named under them */
        const int ct = v - DR_SHIFT_MID, a = ct < 0 ? -ct : ct;
        if (!ct) {
            scopy(t, "none");
            return 0;
        }
        q = t;
        *q++ = ct < 0 ? '-' : '+';
        if (dr_shift_on(proj.par[P_TUNING], proj.par[DR_GP(0, GP_PITCH)], ct)) {
            /* on a note of the Tuning: its interval by name (Evan, 2026-11-07); on another Tuning in its own terms
             * (ledger 3a: "+11\19", "+3/2"), else the nearest 12-tone name */
            static const char *const N[8] = {"", "m2", "M2", "m3", "M3", "4th", "tritone", "5th"};
            const int n = (a + 50) / 100, tn = proj.par[P_TUNING], p1 = proj.par[DR_GP(0, GP_PITCH)],
                      g1 = lk_tun_note(tn, p1);
            if (dr_tun_name(tn, p1, g1, g1 + ct, q))
                return 0;
            scopy(q, N[n < 8 ? n : 7]);
            if (!n)                            /* under a quarter tone: its cents */
                goto cents;
            return 0;
        }
cents:
        itoa_u((uint32_t)a, q);
        while (*q)
            q++;
        scopy(q, "c");
        return 0;
    }
    if (p == P_WSCALE) {                       /* "Minor / pent", "5ths + / 8ves" */
        char *sp = 0;
        for (q = t; *q; q++)
            if (*q == ' ')
                sp = q;
        if (!sp)
            return 0;
        *sp = 0;
        scopy(t2, sp + 1);
        return 3;
    }
    if (gp == GP_OLFO_DEPTH || gp == GP_FLFO_DEPTH) {   /* LFO sends: the swing, its unit following the key */
        const int g = p / GP_N;
        if (!v)
            scopy(t2, "none");
        else if (gp == GP_OLFO_DEPTH && gpar(g, GP_OLFO_DEST) == DR_TO_XWAVE)
            lk_swing(t2, fm_fabsf(c) * 100.0f, "%");
        else if (gp == GP_OLFO_DEPTH)
            fm_fabsf(c) * 24.0f < 1.0f ? lk_swing(t2, fm_fabsf(c) * 2400.0f, "c") : lk_swing(t2, fm_fabsf(c) * 24.0f, " st");
        else if (gpar(g, GP_FLFO_DEST) == DR_TO_RESO)
            lk_swing(t2, fm_fabsf(d) * mv * 100.0f, "%");
        else
            lk_swing(t2, fm_fabsf(c) * 5.0f, " oct");
        return 2;
    }
    if (p == P_LFO_RMOD) {                     /* "×0.5-2.6": how far the speed swings */
        const float rm = (float)v * 0.03f, rk = dr_lfo_rmod_k(rm, proj.par[P_LFO_RMOD_SRC], proj.par[P_LFO_W1],
                                                             proj.par[P_LFO_W2]);
        if (!v) {
            scopy(t2, "none");
            return 2;
        }
        q = dec1(rk * fm_exp2f(-fm_fabsf(rm)), scopy(t2, "\xC3\x97"));
        dec1(rk * fm_exp2f(fm_fabsf(rm)), scopy(q, "-"));
        return 2;
    }
    if (p == P_DLY_LFO_DEPTH || p == P_FXL_REVMIX || p == P_FXL_REVTONE || p == P_FXL_REPEATS) {
        /* up to ±25 % of the delay's time; ±100 of the reverb's mix or tone, ±85 of the repeats (squeezed at the ends) */
        if (!v)
            scopy(t2, "none");
        else
            lk_swing(t2, fm_fabsf(c) * (p == P_DLY_LFO_DEPTH ? 25.0f : p == P_FXL_REPEATS ? 85.0f : 100.0f),
                     p == P_DLY_LFO_DEPTH ? "%" : "");
        return 2;
    }
    if (p == P_NZ_LFO_0 || p == P_NZ_LFO_1) {  /* the noise send: how far Clock or Density swings, of its range */
        if (!v)
            scopy(t2, "none");
        else
            lk_swing(t2, fm_fabsf(c) * 100.0f, "%");
        return 2;
    }
    if (p == P_XMOD_AMT) {                     /* what it moves, after an arrow: cutoff, pitch, snarl, off */
        const int m = proj.par[P_XMOD];
        scopy(t2, m == DR_XMOD_CUT ? ">cutoff" : m == DR_XMOD_FM ? ">pitch" : m ? ">snarl" : "off");
        return 2;
    }
    if (p == P_PULSE_SHAPE) {                  /* the number large, its word small under it as a label ("96" over
                                                * "ramp"; gate is 100, even 0): the picture shows the shape (Evan,
                                                * 2026-11-03) */
        const int a = v < 0 ? -v : v;
        scopy(t2, v <= -100 ? "gate" : v < 0 ? "pulse" : v ? "ramp" : "even");
        itoa_u((uint32_t)(a > 100 ? 100 : a), t);
        return 1;
    }
    if (p == P_LFO_RMOD_SRC) {                 /* "LFO" over "I+II" (and "I", "II": it doesn't jump; Evan, 2026-11-03) */
        t[3] = 0;
        scopy(t2, t + 4);
        return 3;
    }
    return 0;
}

/* SEQ's ruler: ten ticks, lit tall, unlit short, a white mark at the value; centred (Shift's) lit from the middle */
static void lk_ruler(int32_t cx, int32_t y, float frac, int g, int centred)   /* SEQ's: a dot row (was a ruler),
                                                                                 * Shift's from the middle */
{
    const uint32_t c0 = g == LK_G ? 0xF2EEF8u : LK_RAMP[g][0], c1 = g == LK_G ? 0xF2EEF8u : LK_RAMP[g][1];
    if (centred)
        lk_cdots_c(cx, y, frac, c1, c0);
    else
        lk_dotrow(cx, y, frac, c0, c1, 0, 0);
}

/* A KNOB OF CHOICES TURNING (list_turn, 0.4): the readout's popup with the knob's name at its left and its list at its
 * right, as Osc's engines had it in the picture: the choice shown white, the one before above and after below gray
 * (Evan, 2026-11-27: "use the popup ... and put the same scroll there"). The picture stays, and changes when the
 * sound takes the choice */
#ifndef LK_LIST_NX
#define LK_LIST_NX 62                          /* the name's center */
#endif
#ifndef LK_LIST_CX
#define LK_LIST_CX 166                         /* the list's center, and its room */
#endif
#define LK_LIST_W 120
static int lk_list_pop(void)
{
    const int p = ui.ls_p - 1;
    const char *nm;
    uint32_t col, h;
    int v, k, two;
    const char *a = ui.glab[0], *b;
    if (!ui.ls_p || (int32_t)(ui.ls_until - plat_ms()) <= 0)
        return 0;
    for (b = list_name(p); *a && *a == *b; a++, b++)
        ;
    if (*a != *b)
        return 0;                              /* (a later readout, SELECT's say, has the popup) */
    v = p == LS_RESET ? 0 : list_shown(p);
    h = hash(hash(hash(2166136261u, 0x4C4Cu), (uint32_t)p << 8 | (uint32_t)(uint8_t)v),
             (uint32_t)(uintptr_t)ui.ls_n1 ^ (uint32_t)(uintptr_t)ui.ls_n2 << 1);
    if (h == ui.sig[2])
        return 1;
    ui.sig[2] = h;
    nm = list_name(p);
    col = p == P_SUBW_0 || p == P_PL_ENG_0 || p == P_NZ_SRC_0 || (p < P_XMOD && p < GP_N) ? LK_DRONE[0]
        : p == P_SUBW_1 || p == P_PL_ENG_1 || p == P_NZ_SRC_1 || p < P_XMOD ? LK_DRONE[1] : LK_VIOLET;
    if (p == LS_RESET)                         /* the LFO's restart: no choices, its word alone */
        two = 2;
    else {     /* two choices (a black key's on / off, Pitch or Wave): the other once, before or after it, not on both sides */
        const dr_param_t *in = dr_param_info(p);
        two = in->hi - in->lo == 1 ? (v == in->lo ? 1 : -1) : 0;
    }
    cv_begin(240, LK_VAL_H, LK_BG);
    cv_rect(8, 0, 224, 1, LK_RULE);
    cv_round(9, 4, 222, 81, 5, LK_VIOLET);
    cv_round(10, 5, 220, 79, 4, LK_BG);
    if (ui.ls_n1) {                            /* why it isn't heard, gray under the name, where the eye is (Evan,
                                                * 2026-11-29); the name moves up for it */
        const int n = ui.ls_n2 ? 2 : 1, y0 = n == 2 ? 24 : 32;
        text_c(LK_LIST_NX, y0 - (int32_t)FONT_T20.h / 2, &FONT_T20, nm, col);
        lk_ktext(LK_LIST_NX - lk_ktext_w(&LK_F_SMALL, ui.ls_n1) / 2, y0 + 24 - (int32_t)LK_F_SMALL.h / 2,
                 &LK_F_SMALL, ui.ls_n1, LK_LABEL);
        if (ui.ls_n2)
            lk_ktext(LK_LIST_NX - lk_ktext_w(&LK_F_SMALL, ui.ls_n2) / 2, y0 + 46 - (int32_t)LK_F_SMALL.h / 2,
                     &LK_F_SMALL, ui.ls_n2, LK_LABEL);
    } else if (p == P_PLOCK) {                 /* "Pitch lock" over "btwn scenes": it keeps the pitch when a scene or
                                                * a Preset arrives, the knobs still tune (Evan, 2026-11-29: "lock"
                                                * alone read as the knobs blocked) */
        text_c(LK_LIST_NX, 30 - (int32_t)FONT_T20.h / 2, &FONT_T20, nm, col);
        text_c(LK_LIST_NX, 58 - (int32_t)FONT_T20.h / 2, &FONT_T20, "btwn scenes", col);   /* ("between" ran past the
                                                * popup's edge even a size down; Evan: "shorten to btwn") */
    } else
        text_c(LK_LIST_NX, 44 - (int32_t)FONT_T20.h / 2, &FONT_T20, nm, col);
    for (k = -1; k <= 1; k++) {
        char t[16];
        const int c = k && p != LS_RESET ? list_step(p, v, k) : v;
        const felucca_font_t *f = k ? &LK_F_SMALL : &FONT_T20;
        if (k && (c == v || (two && k != two)))
            continue;                          /* a list's end: nothing past it */
        if (list_ends(p)) {                    /* named as its card names it ("+7/4" on a Tuning, "8 bars") */
            char t2[16];
            lk_text(p, c, t);
            if (lk_line2(p, c, t, t2) && t2[0]) {
                char *q = t;
                while (*q)
                    q++;
                *q++ = ' ';
                scopy(q, t2);
            }
        } else if (p == LS_RESET || p == P_LFO_LOCK) {
            scopy(t, p == LS_RESET ? "Reset" : c ? "Locked" : "Free");
        } else if (p < P_XMOD && p % GP_N == GP_OLFO_DEST && c) {
            scopy(t, xw_dest(p / GP_N, 0));    /* what the send moves: "wave", or "osc" on an engine */
            t[0] = (char)(t[0] - 32);
        } else {
            dr_param_text(p, c, t);
        }
        if (!k && text_w(f, t) > LK_LIST_W)
            f = &LK_F_SMALL;
        text_c(LK_LIST_CX, 44 + k * 22 - (int32_t)f->h / 2, f, t, k ? LK_LABEL : LK_WHITE);
    }
    cv_blit(0, LK_VAL_Y);
    return 1;
}

/* SELECT, ALGORITHM or PRESETS turning (ui.glab): its name and value across the whole values row in one violet
 * outline (the spec); the page's picture stays (Evan, 2026-11-02: the old page showed behind it) */
static int lk_readout(void)
{
    const char *q;
    uint32_t h = hash(2166136261u, 0x4C47u);
    const felucca_font_t *fb;
    if (lk_list_pop())
        return 1;
    if (plat_ms() >= ui.glab_until)
        return 0;
    for (q = ui.glab[0]; *q; q++)
        h = hash(h, (uint32_t)*q);
    for (q = ui.glab[1]; *q; q++)
        h = hash(h, (uint32_t)*q << 8);
    if (h == ui.sig[2])
        return 1;
    ui.sig[2] = h;
    cv_begin(240, LK_VAL_H, LK_BG);
    cv_rect(8, 0, 224, 1, LK_RULE);
    cv_round(9, 4, 222, 81, 5, LK_VIOLET);
    cv_round(10, 5, 220, 79, 4, LK_BG);
    text_c(120, 9, &FONT_T20, ui.glab[0], LK_VIOLET);
    fb = text_w(&FONT_N1, ui.glab[1]) <= 210 ? &FONT_N1 : &FONT_N2;
    text_c(120, 9 + (int32_t)FONT_T20.h + (62 - (int32_t)FONT_T20.h - (int32_t)fb->h) / 2, fb, ui.glab[1], LK_WHITE);
    cv_blit(0, LK_VAL_Y);
    return 1;
}

static void lk_values(void)
{
    const int held = (int)(ui.btn >> B_SEL & 1u);
    uint32_t h = hash(2166136261u, 0x4C56u | ui.view << 16 | (uint32_t)(proj.par[P_PLOCK] != 0) << 21 |
                                       (uint32_t)proj.par[P_PLINK] << 22 | (uint32_t)held << 23), i;
    int sh[G];
    for (i = 0; i < G; i++) {                  /* Shift's move of each drone now, cents: the pitch as heard */
        const float c = dr_gest_pitch((int)i) * 100.0f;
        sh[i] = (int)(c + (c >= 0.0f ? 0.5f : -0.5f));
        h = hash(h, (uint32_t)sh[i]);
    }
    for (i = 0; i < 4; i++) {
        const int p = knob_param((int)i);
        h = hash(h, (p < 0 ? 0xFFFFu : (uint32_t)(uint16_t)proj.par[p]) | (uint32_t)lit((int)i) << 16);
#if OM_PLAITS
        if (ui.view == V_OSC)                  /* a pick waiting; the cards' names follow the engine */
            h = hash(h, (uint32_t)(pl_shown(0) | pl_shown(1) << 4));
#endif
        if (VIEW_KNOB[ui.view][i].g < G)       /* a drone's knob may follow another of its settings (PW the wave,
                                                * a send its key) */
            h = hash(h, (uint32_t)gpar(VIEW_KNOB[ui.view][i].g, GP_WAVE) |
                            (uint32_t)gpar(VIEW_KNOB[ui.view][i].g, GP_OLFO_DEST) << 8 |
                            (uint32_t)gpar(VIEW_KNOB[ui.view][i].g, GP_FLFO_DEST) << 9);
    }
    h = hash(h, (uint32_t)clk.shown | (uint32_t)clk.following << 12 | (uint32_t)(dr_ext_spb > 0.0f) << 13 |
                    (uint32_t)dr_st_avail << 14);   /* Sync; the strings' core */
    h = hash(h, (uint32_t)proj.par[P_MOVE] | (uint32_t)proj.par[P_XMOD] << 8 | (uint32_t)proj.par[P_LFO_RMOD_SRC] << 12 |
                    (uint32_t)proj.par[P_LFO_W1] << 16 | (uint32_t)proj.par[P_LFO_W2] << 20);
    if (h == ui.sig[2])
        return;
    ui.sig[2] = h;
    cv_begin(240, LK_VAL_H, LK_BG);
    cv_rect(8, 0, 224, 1, LK_RULE);
    if (VIEW_KNOB[ui.view][0].g < G)
        cv_rect(119, 9, 1, 74, LK_RULE);       /* drone I | drone II (not on a global page) */
    for (i = 0; i < 4; i++) {
        const int p = knob_param((int)i), second = held && sel_job(ui.view, (int)i) >= 0;
        const knob_t kn = VIEW_KNOB[ui.view][i];
        const int g = kn.g < G ? kn.g : LK_G, is_pitch = kn.p == GP_PITCH && kn.g < G;   /* a global knob: neutral */
        const uint16_t acc = ui.view == V_PULSE ? LK_SWELL : LK_DRONE[g];   /* the Swell's in its coral */
        const int32_t x = 8 + 56 * (int32_t)i, cx = x + 28;
        const char *why = second ? 0 : lk_unheard(p), *name;
        int on = lit((int)i), v, lo, hi;
        const felucca_font_t *fb, *fs, *fn;
        char t[16], t2[16], *sp;
        int pre, mode;
        int32_t wb, ws, y;
        if (p < 0) {
#if OM_PLAITS
            if (ui.view == V_NOISE2 && !(i & 1))   /* Noise setup on white-pink: nothing to set (Evan, 2026-11-24: "keep
                                                    * it"), in its half's place, gray */
                for (y = 0; y < 2; y++)
                    text_c(cx + 28, 20 + 22 * y, &LK_F_SMALL, y ? "no setup" : "white-pink:", LK_LABEL);
#endif
            continue;
        }
        v = proj.par[p];
#if OM_PLAITS
        if (p == P_PL_ENG_0 || p == P_PL_ENG_1)   /* a pick waiting to start shows at once */
            v = pl_shown(p - P_PL_ENG_0);
#endif
        if (is_pitch && (p == P_PLINK_OFF ? sh[1] != sh[0] : sh[g] != 0)) {
            v += p == P_PLINK_OFF ? sh[1] - sh[0] : sh[g];   /* Shift moving it: the pitch as heard, lit */
            on = 1;
        }
        lo = dr_param_info(p)->lo;
        hi = dr_param_info(p)->hi;
        if (ui.view == V_STRINGS && !dr_st_avail) {   /* an FM-1 that can't run them: the names, gray, and a line */
            name = second ? sel_job_name(p) : card_name(p);
            fn = lk_name_font(name);
            text_c(cx, 7 + (int32_t)(FONT_T20.h - fn->h) / 2, fn, name, LK_LABEL);
            continue;
        }
        if (on) {
            cv_round(x + 1, 4, 54, 81, 5, acc);
            cv_round(x + 2, 5, 52, 79, 4, LK_BG);
        }
        name = second ? (p == P_SUBW_0 || p == P_SUBW_1 ? "Sub wave" : sel_job_name(p))
             : p == P_DLY_MIX || p == P_REV_MIX ? "Mix"   /* the page says which (the spec) */
             : card_name(p);
        fn = lk_name_font(name);
        text_c(cx, 7 + (int32_t)(FONT_T20.h - fn->h) / 2, fn, name, on || second ? acc : LK_LABEL);
        if (ui.view == V_LFO)                  /* the sends: each name underlined in its drone's color */
            cv_rect(cx - 22, 28, 44, 1, LK_DRONE[g]);
        lk_text(p, v, t);
        mode = second ? 0 : lk_line2(p, v, t, t2);
        if (mode == 3) {                       /* two lines at the value's size */
            const felucca_font_t *f2 = text_w(&FONT_N2, t) <= 58 && text_w(&FONT_N2, t2) <= 58 ? &FONT_N2 : &FONT_U1;
            text_c(cx, 27, f2, t, LK_WHITE);
            text_c(cx, 27 + (int32_t)f2->h - 4, f2, t2, LK_WHITE);
            if (ui.view == V_PULSE)
                lk_pills(cx, 70, hi > lo ? (float)(v - lo) / (float)(hi - lo) : 0.0f, p == P_PULSE_SHAPE);
            else
                lk_one_of_dots(cx, 72, dr_param_info(p)->hi - lo + 1, v - lo, g);
            continue;
        }
        sp = t;                                /* "D2 +2": the note large, the cents smaller; "177ms": the unit */
        while (*sp && *sp != ' ')
            sp++;
        {                                      /* words alone are one name, on one line in one size: "LFO II",
                                                * "Chorus hall" (Evan, 2026-11-07: "hall" sat above "Chorus", as a unit) */
            const char *d = t;
            while (*d && !(*d >= '0' && *d <= '9'))
                d++;
            if (!*d || p == P_LFO_RMOD_SRC)
                while (*sp)
                    sp++;
        }
        pre = *sp == ' ' && t[0] >= 'A' && t[0] <= 'Z' && sp[1] >= '0' && sp[1] <= '9';   /* "Pink 70": the word
                                                                                       * smaller, before it */
        if (!*sp)
            for (sp = t; *sp && !(*sp >= 'a' && *sp <= 'z' && sp > t && sp[-1] >= '0' && sp[-1] <= '9'); sp++)
                ;
        {
            static const felucca_font_t *const BIG[6] = {&FONT_N1, &FONT_N2, &FONT_U1, &FONT_U2, &FONT_XS, &FONT_U3},
                                         *const SMALL[6] = {&FONT_U1, &FONT_U2, &FONT_U2, &FONT_U2, &FONT_U2, &FONT_U2};
            static const uint8_t TUN_STEP[6] = {0, 1, 2, 4, 3, 5};   /* the Tuning's: 26, 21, 16, 15, 13, 12, to fit 52
                                                                      * px ("Harrison" 15, "Harmonics" 12; Evan,
                                                                      * 2026-11-07: a little smaller) */
            const int tun = p == P_TUNING;
            char big[16];
            const int nb = (int)(sp - t), sep = *sp == ' ' ? 3 : 1;
            const char *unit = *sp == ' ' ? sp + 1 : sp;
            int c, f = on ? 0 : 1;
            for (c = 0; c < nb; c++)
                big[c] = t[c];
            big[nb] = 0;
            if (pre) {                         /* swapped: the number large, the word as the unit */
                scopy(big, sp + 1);
                unit = t;
                *sp = 0;
            }
            for (;; f++) {                     /* as large as fits: 26 turning, 21 at rest, else 16, else 13 (a long
                                                * name: "Cathedral", "Chorus hall", the board's size) */
                const int k = tun ? TUN_STEP[f] : f;
                fb = BIG[k];
                fs = SMALL[k];
                wb = text_w(fb, big);
                ws = *unit ? sep + text_w(fs, unit) : 0;
                if (wb + ws <= (f == 0 ? 50 : tun ? 52 : 58) || f == (tun ? 5 : 3))   /* 26 inside the outline; 21
                                                                 * may touch the column's edges (a note and its cents,
                                                                 * "Ab3 +17") */
                    break;
            }
            y = 9 + (int32_t)FONT_T20.h + (62 - (int32_t)FONT_T20.h - (int32_t)fb->h) / 2;
            if (mode == 1 && p != P_CLK_SYNC)  /* raised for the line under it (Sync's: in the meters' place, its
                                                * value on the others' line; Evan, 2026-11-07) */
                y -= 8;
            if (pre) {
                cv_text(cx - (wb + ws) / 2, y + (int32_t)(fb->h - fs->h) - 2, fs, unit, LK_WHITE);
                cv_text(cx - (wb + ws) / 2 + ws, y, fb, big, LK_WHITE);
            } else {
                cv_text(cx - (wb + ws) / 2, y, fb, big, why ? LK_LABEL : LK_WHITE);
                if (ws)
                    cv_text(cx - (wb + ws) / 2 + wb + sep, y + (int32_t)(fb->h - fs->h) - 2, fs, unit,
                            why ? LK_LABEL : LK_WHITE);
            }
        }
        if (mode == 1)                  /* the word under a value at its units' size, as the "c" in "+700c"
                                                * and the "th" in "+5th" ("just", "pulse"; Evan,
                                                * 2026-11-07: smaller, across the firmware); Sync's line keeps its */
            text_c(cx, p == P_CLK_SYNC ? 78 - LK_B(LK_F_TAG) : y + (int32_t)fb->h - 6,
                   p != P_CLK_SYNC || text_w(&LK_F_TAG, t2) > 54 ? &FONT_U2 : &LK_F_TAG, t2,
                   p == P_CLK_SYNC && !clk.following ? LK_LABEL : LK_WHITE);   /* Sync: the tempo white, else gray;
                                                                                * "keeps 120" smaller to fit */
        if (p == P_CLK_SYNC || p == P_MIDI_MODE || p == P_MIDI_CH || p == P_MIDI_SPLIT)   /* no meter: Sync's line says it, MIDI's picture
                                                                     * the notes' (the board) */
            continue;
        if (mode == 2) {                       /* the swing in the meter band (the sliders are in the picture) */
            const int arrow = t2[0] == '>';
            const char *w2 = t2 + arrow;
            const felucca_font_t *f2 = text_w(&LK_F_TAG, w2) + (arrow ? 12 : 0) <= 54 ? &LK_F_TAG : &FONT_U2;
            const int32_t ww = text_w(f2, w2) + (arrow ? 12 : 0), x2 = cx - ww / 2;
            const uint16_t c2 = !v || !proj.par[P_MOVE] || (p == P_XMOD_AMT && !proj.par[P_XMOD]) ? LK_LABEL
                              : p == P_XMOD_AMT && proj.par[P_XMOD] == DR_XMOD_CUT ? LK_DRONE[1] : LK_WHITE;
            if (arrow)
                lk_harrow(x2, 70, 8, 1, c2);
            cv_text(x2 + (arrow ? 12 : 0), 62 + (int32_t)(LK_B(LK_F_TAG) - (f2 == &FONT_U2 ? LK_B(FONT_U2) : LK_B(LK_F_TAG))), f2,
                    w2, c2);
            continue;
        }
        {   /* the meter, the page's kind */
            const int gp = p < P_XMOD ? p % GP_N : -1;
            const float frac = hi > lo ? (float)(v - lo) / (float)(hi - lo) : 0.0f;
#if OM_PLAITS
            if (p == P_PL_ENG_0 || p == P_PL_ENG_1)   /* the engine: one of seven */
                lk_one_of(cx, 70, PL_NENG, pl_pos(v), g);
            else if (p == P_PL_HARM_0 || p == P_PL_HARM_1) {   /* the Harmonics: none on X-Wave */
                if (pl_shown(p - P_PL_HARM_0) != PL_OURS)
                    lk_dots(cx, 70, frac, g, 0);
            } else
#endif
            if (p == P_REV_TYPE)               /* the reverb's type: four segments, one lit */
                lk_one_of(cx, 70, hi - lo + 1, v - lo, g);
            else if (p == P_TUNING) {          /* a marker on a track: its place in the list (the spec) */
                cv_rect(cx - 25, 72, 50, 1, LK_UNLIT);
                cv_round(cx - 25 + (int32_t)(frac * 50.0f + 0.5f) - 3, 69, 7, 7, 3, LK_WHITE);
            } else if (p == P_TUNE)            /* a dot row from the middle, 440 there */
                lk_cdots(cx, 70, frac);
            else if (p == P_WIDTH)             /* Stereo a slider, mono .. wide */
                lk_xfader(cx, 70, frac, LK_G);
            else if (ui.view == V_PULSE)       /* ARP's pills; Shape's from the middle */
                lk_pills(cx, 70, frac, p == P_PULSE_SHAPE);
            else if (p == P_WSCALE)            /* Scale's dots, one-word names too (Evan: Dorian had a ruler) */
                lk_one_of_dots(cx, 72, hi - lo + 1, list_pos(p, v), g);
            else if (ui.view == V_PARTNER || ui.view == V_MOVES)   /* SEQ's rulers; Shift's from the middle */
                lk_ruler(cx, 70, frac, g, p == P_SHIFT_MOVE);
            else if (gp == GP_NCOLOR && ui.view == V_TONE)   /* a crossfade, white to pink (Evan, 2026-11-02) */
                lk_xfade_col(cx, 70, frac);
            else if (ui.view == V_LIFE || ui.view == V_TONE)   /* ENV's square cells */
                lk_cells(cx, 70, frac, LK_RAMP[g][0], LK_RAMP[g][1], p == P_FEEDBACK);
            else if (second)
                lk_one_of(cx, 70, hi - lo + 1, list_pos(p, v), g);
            else if (gp == GP_MIX)
                lk_xfader(cx, 70, frac, g);
            else if (gp == GP_WAVE) {
                lk_stripes(cx, 70, frac, g, 0);
                lk_ticks4(cx, 77);             /* under the dots: sine, triangle, saw, square */
            } else if (gp == GP_WIDTH || gp == GP_DRIVE)
                lk_stripes(cx, 66, frac, g, why != 0);   /* gray with its value when unheard */
            else
                lk_dots(cx, 70, frac, g, gp == GP_RESO);
        }
    }
    if (ui.view == V_STRINGS && !dr_st_avail)  /* (the second core can't run them: Evan, 2026-11-18, "say it on the page") */
        text_c(120, 42, &FONT_T20, "Not on this FM-1", LK_INK);
    cv_blit(0, LK_VAL_Y);
}

/* a frame of the new look (every page since 0.3's PR H) */
/* between the bands: the knobs and keys read again, so a turn waits for one band's drawing, not three (on the FM-1
 * the audio nests in the drawing: at a 66 % load the picture alone took ~7 ms of wall time, the knobs 12-18 ms behind,
 * 53-75 ms when the bands changed together). A page changed: the rest waits for the next frame, which
 * draws them afresh */
static int lk_between(void)
{
    const int v = ui.view;
    input();
    return ui.view != v;
}
static void lk_frame(void)
{
    lk_osc_keep();
    lk_bar();
    if (lk_between())
        return;
    lk_pic();
    if (lk_between())
        return;
    if (!lk_readout())
        lk_values();
}
