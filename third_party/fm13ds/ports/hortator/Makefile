# Hortator through felucca-3ds-kit.
# Upstream: https://github.com/DeadActive/hortator  (GPL-3.0-only), by DEADACTIVE,
# built on Felucca by Leo Kuroshita (Hugelton Instruments).
TARGET      := hortator-3ds
FW_ROOT     ?= ../../forks/hortator
FEL_TITLE   := HORTATOR
FEL_VERSION := 3DS kit
FEL_SD_DIR  := sdmc:/3ds/hortator
APP_TITLE   := HORTATOR
APP_LONG_TITLE := Hortator drum machine
APP_AUTHOR  := DEADACTIVE / kurogedelic
APP_PRODUCT_CODE := CTR-P-HRTR
APP_UNIQUE_ID := 0xF5101
ICON        := icon.png
ICON_SMALL  := icon_small.png
FEL_BOOT    := port_boot.inc
FEL_GLUE    := port_glue.inc
FEL_USB     := port_usb.inc
PORT_PATCHES := port_patches.txt
# Checked with objdump (2026-11-29): reson_block uses 0x0201712e as a umull
# operand, cbtrx (dm_trxcb.c) adds 0x02062687 to a computed value. Neither is
# ever loaded from: fixed-point constants, not FM-1 XIP addresses.
XIP_ALLOW   := 0x0201712e 0x02062687
PORT_CFLAGS := '-DFELUCCA_ID="HORT3DS"' -I. -DFEL_PORT_LEDS

include ../../kit/kit.mk
