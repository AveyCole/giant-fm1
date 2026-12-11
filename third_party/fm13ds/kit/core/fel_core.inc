/* felucca-3ds-kit: the generic core every port gets -- the flash image on SD,
 * the display / input / LED side of the shell API, the render lock, the
 * generic display-touch map and the crash screen. Included by the generated
 * unity file after the firmware, before the port's boot file and glue.
 * Behaviour follows the reference SLOOP 3DS port (Sloop3DS/source).
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */
#ifndef FEL_SPLASH
#define FEL_SPLASH() ((void)0)
#endif

/* ------------------------------------------------------------ flash image */
#define FEL_FLASH_PATH FEL_SD_DIR "/flash.bin"
#define FEL_FLASH_SIZE 0x100000u
#define FEL_FLASH_SECT 0x1000u
uint8_t fel_flash_mirror[FEL_FLASH_SIZE];
static uint8_t fel_flash_dirty[FEL_FLASH_SIZE / FEL_FLASH_SECT];
static volatile int fel_flash_dirty_any;
static FILE *fel_flash_fp;
volatile uint32_t fel_quit_req;

void fel_flash_mark(uint32_t off, uint32_t n)
{
    uint32_t s;
    if (!n) return;
    for (s = off / FEL_FLASH_SECT; s <= (off + n - 1u) / FEL_FLASH_SECT && s < FEL_FLASH_SIZE / FEL_FLASH_SECT; s++)
        fel_flash_dirty[s] = 1;
    fel_flash_dirty_any = 1;
}

static void fel_mkdirs(void)                    /* sdmc:/3ds/<port>: each parent first */
{
    char p[96];
    size_t i;
    snprintf(p, sizeof p, "%s", FEL_SD_DIR);
    for (i = 6; p[i]; i++)
        if (p[i] == '/') { p[i] = 0; mkdir(p, 0777); p[i] = '/'; }
    mkdir(p, 0777);
}

static void fel_flash_open(void)
{
    memset(fel_flash_mirror, 0xFF, FEL_FLASH_SIZE);        /* an erased part: a first boot finds nothing */
    fel_mkdirs();
    fel_flash_fp = fopen(FEL_FLASH_PATH, "r+b");
    if (fel_flash_fp) {
        size_t n = fread(fel_flash_mirror, 1, FEL_FLASH_SIZE, fel_flash_fp);
        if (n != FEL_FLASH_SIZE) memset(fel_flash_mirror + n, 0xFF, FEL_FLASH_SIZE - n);
    } else if ((fel_flash_fp = fopen(FEL_FLASH_PATH, "w+b")) != NULL) {
        fwrite(fel_flash_mirror, 1, FEL_FLASH_SIZE, fel_flash_fp);   /* full size: sectors rewritten in place */
        fflush(fel_flash_fp);
    }
}

void fel_flash_sync(void)
{
    uint32_t s;
    if (!fel_flash_dirty_any || !fel_flash_fp) return;
    fel_flash_dirty_any = 0;
    for (s = 0; s < FEL_FLASH_SIZE / FEL_FLASH_SECT; s++) {
        if (!fel_flash_dirty[s]) continue;
        fel_flash_dirty[s] = 0;
        fseek(fel_flash_fp, (long)(s * FEL_FLASH_SECT), SEEK_SET);
        fwrite(fel_flash_mirror + s * FEL_FLASH_SECT, 1, FEL_FLASH_SECT, fel_flash_fp);
    }
    fflush(fel_flash_fp);
}

/* the first thing every boot file's fel_init does */
static void fel_core_boot(void)
{
    RecursiveLock_Init(&fel_irq);
    fel_flash_open();
}

static inline void fel_tick_ms(void) { fm1_ms = (uint32_t)(svcGetSystemTick() / (SYSCLOCK_ARM11 / 1000u)); }
int fel_sample_rate(void) { return FS; }

/* ------------------------------------------------------- display + input */
const uint16_t *fel_display_fb(void) { return fel_fb; }
int fel_display_take_dirty(void) { int d = fel_fb_dirty; fel_fb_dirty = 0; return d; }

void fel_set_input(uint32_t buttons, uint32_t notes) { fm1_3ds_feed(buttons, notes); }
void fel_enc_add(int enc, int steps)
{
    if (enc < 0 || enc >= (int)FM1_NENC || !steps) return;
    fel_lock();
    fm1_3ds_enc_add((uint32_t)enc, steps);
    fel_unlock();
}

/* LED of a matrix key id: 2 lit, 1 glow / backlight, 0 off -- the FM-1 LED
 * matrix as the firmware left it (fm1_led_key, or fm1_led[] written directly).
 * A fork that composes its LEDs elsewhere (Hortator's led_dim layers) defines
 * FEL_PORT_LEDS and its own fel_led in its glue. */
#ifndef FEL_PORT_LEDS
int fel_led(int id)
{
    uint32_t p, r;
    for (p = 0; p < FM1_NCOL; p++)
        for (r = 1; r < 5u; r++)
            if (FM1_KEYMAP[r][p] == (int8_t)id) {
                if ((fm1_led[p] >> r) & 1u) return 2;
                if (((fm1_led_dim[p] | fm1_led_bg[p] | fm1_led_breath[p] | fm1_led_mid[p] | fm1_led_faint[p] |
                      fm1_led_dim2[p]) >> r) & 1u) return 1;
                return 0;
            }
    return 0;
}
#endif

/* The display as a touch screen (SELECT: display on the bottom). Each glue
 * defines fel_display_zone / fel_display_key; SLOOP's maps touches onto what
 * its own screens show (fel_glue.inc). This generic map works on any Felucca
 * screen and is what a glue calls when its firmware has nothing finer: the
 * title band turns SELECT (left) / ALGORITHM (right), the rest is four
 * columns = KNOB 1..4, the layout every Felucca page and its dials share. */
static int fel_generic_zone(int lx, int ly, int *arg)
{
    int col = lx < 0 ? 0 : lx >= 240 ? 3 : lx / 60;
    if (ly < 20) { *arg = lx < 120 ? FK_SELECT : FK_ALGO; return FEL_DZ_KNOB; }
    *arg = FK_K1 + col;
    return FEL_DZ_KNOB;
}
static int fel_generic_key(int lx, int ly) { (void)lx; (void)ly; return -1; }
/* Crash screen: the firmware calls fm1_fault on a detected fault (unless the
 * fork's kept main.c defines its own: FEL_PORT_FAULT, set by gen_unity). */
#ifndef FEL_PORT_FAULT
static void fm1_fault(const fm1_crash_t *c)
{
    char b[12];
    uint32_t i;
    lcd_fill(0, 0, 240, 240, RGB(160, 0, 0));
    draw_text_box(0, 8, 240, &FONT_S, FEL_TITLE " CRASH", C_WHITE, 1);
    for (i = 0; i < 8u; i++)
        b[i] = "0123456789ABCDEF"[(c->pc >> (28u - 4u * i)) & 15u];
    b[8] = 0;
    draw_text_box(10, 40, 220, &FONT_S, b, C_WHITE, 0);
    fel_quit_req = 1;
}
#endif
