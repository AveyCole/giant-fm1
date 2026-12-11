/* SPDX-License-Identifier: GPL-3.0-only */
/* The FM-1 panel's setup, sent by the app (lcd.c) and by the update loader's screen (loader/ldr_screen.c). */
#ifndef LCD_SEQ_H
#define LCD_SEQ_H
/* ST7789V init: M-VAVE's own register values, in the order M-VAVE's firmware sends them. With only
 * the reset, color format, scan and inversion (as before), porch, gate, VCOM, the supplies, the frame
 * rate and both gammas stayed at the panel's defaults: the first FM-1s looked right with those, the
 * newer ones (the FM-1 / M-VAVE logo under the screen, most with the UC25HQ80 flash) came out washed
 * out, without reds or blank (public issue #125). Found by Jake Handy (h1 0.3.1), written up in
 * Dinghy's docs/NEWER-FM1-SCREEN.md (Sven, The Firmware Hub); fm1-base has the same values behind
 * lcd_panel. The setup goes at 12 MHz (fm1_lcd_hw_init), the pixels at LCD_BAUD, as h1 0.3.2 does
 * on every unit. Format: cmd, n, n data bytes; cmd 0x00 = wait (data byte: ~ms). */
static const uint8_t LCD_SEQ[] = {
    0x01, 0,                     /* SWRESET */
    0x00, 1, 150,
    0x28, 0,                     /* DISPOFF */
    0x00, 1, 100,
    0x11, 0,                     /* SLPOUT */
    0x00, 1, 120,
    0xB2, 5, 0x0C, 0x0C, 0x0C, 0x00, 0x33,   /* PORCTRL: porch */
    0xB7, 1, 0x56,                           /* GCTRL: VGH / VGL */
    0xBB, 1, 0x18,                           /* VCOMS */
    0xC0, 1, 0x2C,                           /* LCMCTRL */
    0xC2, 1, 0x01,                           /* VDVVRHEN */
    0xC3, 1, 0x1F,                           /* VRHS */
    0xC4, 1, 0x20,                           /* VDVS */
    0xC6, 1, 0x0F,                           /* FRCTRL2: 60 Hz */
    0xD0, 2, 0xA6, 0xA1,                     /* PWCTRL1 */
    0xE0, 14, 0xD0, 0x0D, 0x14, 0x0B, 0x0B, 0x07, 0x3A, 0x44, 0x50, 0x08, 0x13, 0x13, 0x2D, 0x32,   /* PVGAMCTRL */
    0xE1, 14, 0xD0, 0x0D, 0x14, 0x0B, 0x0B, 0x07, 0x3A, 0x44, 0x50, 0x08, 0x13, 0x13, 0x2D, 0x32,   /* NVGAMCTRL */
    0x36, 1, 0x00,               /* MADCTL: top-left origin, RGB order */
    0x3A, 1, 0x55,               /* COLMOD: RGB565 */
    0xE7, 1, 0x00,               /* SPI2EN: one data line */
    0x51, 1, 0xFF,               /* WRDISBV: full brightness */
    0x21, 0,                     /* INVON: IPS panel */
    0x13, 0,                     /* NORON */
};
#endif
