# Skiff through felucca-3ds-kit.
# Upstream: https://github.com/illuminus5/skiff  (GPL-3.0-only), by illuminus5,
# built on Felucca by Leo Kuroshita (Hugelton Instruments).
TARGET      := skiff-3ds
FW_ROOT     ?= ../../forks/skiff
FEL_TITLE   := SKIFF
FEL_VERSION := 3DS kit
FEL_SD_DIR  := sdmc:/3ds/skiff
APP_TITLE   := SKIFF
APP_LONG_TITLE := Skiff: six tracks, fourteen engines
APP_AUTHOR  := illuminus5 / kurogedelic
APP_PRODUCT_CODE := CTR-P-SKIF
APP_UNIQUE_ID := 0xF5108
ICON        := icon.png
ICON_SMALL  := icon_small.png
FEL_BOOT    := port_boot.inc
FEL_GLUE    := port_glue.inc
FEL_USB     := port_usb.inc
# Checked with objdump (2026-11-30): graph_duck (ui_graph.c) loads 0x02040818 only as a umull operand, the
# compiler's reciprocal for a division; never loaded from: a constant, not an FM-1 XIP address.
XIP_ALLOW   := 0x02040818
PORT_CFLAGS := '-DFELUCCA_ID="SKIF3DS"' -I. -DFEL_PORT_FAULT

include ../../kit/kit.mk
