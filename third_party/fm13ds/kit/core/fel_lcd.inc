/* felucca-3ds-kit, 3DS LCD: the firmware's lcd.c replaced by a 240 x 240 RAM
 * framebuffer the shell shows on a 3DS screen.
 *
 * Pixels are stored in the FM-1 panel's SPI wire order (byte-swapped RGB565),
 * as the reference SLOOP 3DS port does: every Felucca-lineage lcd.c swaps the
 * colour in lcd_fill but sends lcd_blit buffers as they are, because the
 * drawing code (gfx.c) already builds them in wire order. The shell swaps back
 * when it uploads the texture. (Storing fills unswapped -- kit v1 -- scrambled
 * every blitted glyph and icon.) */
static uint16_t fel_fb[240 * 240];
static volatile int fel_fb_dirty = 1;
static uint8_t lcd_busy;
/* Tonitor-lineage lcd.c runs this while a frame is on the SPI wire (~75 ms) so
 * sequencer notes keep time; the 3DS framebuffer write is instant: never called. */
static void (*lcd_idle)(void) __attribute__((unused));
static void lcd_sync(void) { lcd_busy = 0; }
static void lcd_fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c)
{
    uint32_t r, i;
    uint16_t s = (uint16_t)((c >> 8) | (c << 8));
    if (!w || !h || x >= 240u || y >= 240u) return;
    if (x + w > 240u) w = 240u - x;
    if (y + h > 240u) h = 240u - y;
    for (r = 0; r < h; r++) {
        uint16_t *d = &fel_fb[(y + r) * 240u + x];
        for (i = 0; i < w; i++) d[i] = s;
    }
    fel_fb_dirty = 1;
}
static void lcd_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *px)
{
    uint32_t r, i;
    if (!w || !h || x >= 240u || y >= 240u) return;
    for (r = 0; r < h && y + r < 240u; r++)
        for (i = 0; i < w && x + i < 240u; i++)
            fel_fb[(y + r) * 240u + x + i] = px[r * w + i];
    fel_fb_dirty = 1;
}
static void lcd_init(void)
{
    memset(fel_fb, 0, sizeof fel_fb);
    lcd_busy = 0;
    fel_fb_dirty = 1;
}
/* Felucca 1.1+ SCREEN OFF: the panel's sleep (0 off, 1 SLPOUT, 2 DISPON) and the crash screen's wake. The 3DS
 * screen is the shell's, always on: nothing to do */
static void __attribute__((unused)) lcd_power(uint32_t s) { (void)s; }
static void __attribute__((unused)) lcd_wake_now(void) {}
