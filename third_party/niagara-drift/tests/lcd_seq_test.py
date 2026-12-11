#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""firmware/src/lcd_seq.h's LCD_SEQ (lcd.c's, and the update loader's screen's), walked as lcd_init walks it (command, count, that many bytes; command 0 a wait of
one byte): the walk ends exactly at the table's end, every count fits lcd_small and the loader's scr_small, and the commands and their bytes are
M-VAVE's own ST7789V setup in M-VAVE's order (public issue #125: the newer FM-1s' screen). What the panel shows is
only seen on an FM-1. Run from the repo root:
  python3 tests/lcd_seq_test.py"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = (ROOT / "firmware" / "src" / "lcd.c").read_text()
SEQ = (ROOT / "firmware" / "src" / "lcd_seq.h").read_text()
LDR = (ROOT / "firmware" / "loader" / "ldr_screen.c").read_text()

# M-VAVE's sequence (command, bytes; None = a wait of that many ms), as Dinghy's docs/NEWER-FM1-SCREEN.md lists it.
GAMMA = [0xD0, 0x0D, 0x14, 0x0B, 0x0B, 0x07, 0x3A, 0x44, 0x50, 0x08, 0x13, 0x13, 0x2D, 0x32]
WANT = [
    (0x01, []), (None, 150), (0x28, []), (None, 100), (0x11, []), (None, 120),
    (0xB2, [0x0C, 0x0C, 0x0C, 0x00, 0x33]), (0xB7, [0x56]), (0xBB, [0x18]), (0xC0, [0x2C]), (0xC2, [0x01]),
    (0xC3, [0x1F]), (0xC4, [0x20]), (0xC6, [0x0F]), (0xD0, [0xA6, 0xA1]), (0xE0, GAMMA), (0xE1, GAMMA),
    (0x36, [0x00]), (0x3A, [0x55]), (0xE7, [0x00]), (0x51, [0xFF]), (0x21, []), (0x13, []),
]

failed = 0


def ok(cond, what):
    global failed
    print(("  ok   " if cond else "  FAIL ") + what)
    failed += not cond


m = re.search(r"static const uint8_t LCD_SEQ\[\] = \{(.*?)\n\};", SEQ, re.S)
ok(m is not None, "LCD_SEQ found in firmware/src/lcd_seq.h")
if m is None:
    sys.exit(1)
body = re.sub(r"/\*.*?\*/", "", m.group(1), flags=re.S)
seq = [int(t, 0) for t in re.findall(r"0x[0-9A-Fa-f]+|\d+", body)]
small = min(int(re.search(r"static uint8_t lcd_small\[(\d+)\]", SRC).group(1)),
            int(re.search(r"static uint8_t scr_small\[(\d+)\]", LDR).group(1)))

got, r, walk_ok = [], 0, True
while r < len(seq):
    if r + 1 >= len(seq):
        walk_ok = False
        break
    cmd, n = seq[r], seq[r + 1]
    if r + 2 + n > len(seq) or n > small:
        walk_ok = False
        break
    data = seq[r + 2:r + 2 + n]
    got.append((None, data[0]) if cmd == 0 and n == 1 else (cmd, data))
    if cmd == 0 and n != 1:
        walk_ok = False
    r += 2 + n
ok(walk_ok and r == len(seq), "the walk ends exactly at the table's end, counts within lcd_small and scr_small (%d)" % small)
ok(got == WANT, "M-VAVE's registers, values and order (%d steps)" % len(WANT))
if got != WANT:
    for i, (g, w) in enumerate(zip(got + [None] * len(WANT), WANT + [None] * len(got))):
        if g != w:
            print("    step %d: got %s, want %s" % (i, g, w))
            break
init = SRC[SRC.find("static void lcd_init(void)"):]
pos = [init.find(t) for t in ("fm1_lcd_hw_init()", "LCD_SEQ[r]", "fm1_lcd_baud(LCD_BAUD)")]
ok(min(pos) >= 0 and pos == sorted(pos),
   "lcd_init: fm1_lcd_hw_init (12 MHz), then the table, then the pixel clock (fm1_lcd_baud(LCD_BAUD))")
sys.exit(1 if failed else 0)
