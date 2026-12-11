# Tonitor through felucca-3ds-kit.
# Upstream: https://github.com/nzimas/tonitor  (GPL-3.0-only), by nzimas,
# a work based on Felucca (Leo Kuroshita) and SLOOP (isod89).
TARGET      := tonitor-3ds
FW_ROOT     ?= ../../forks/tonitor
FEL_UNITY   := tonitor.c
FEL_KEEP_MAIN := 1
FEL_TITLE   := TONITOR
FEL_VERSION := 3DS kit
FEL_SD_DIR  := sdmc:/3ds/tonitor
APP_TITLE   := TONITOR
APP_LONG_TITLE := Tonitor
APP_AUTHOR  := nzimas
APP_PRODUCT_CODE := CTR-P-TNTR
APP_UNIQUE_ID := 0xF5102
ICON        := icon.png
ICON_SMALL  := icon_small.png
FEL_BOOT    := port_boot.inc
FEL_GLUE    := port_glue.inc
FEL_USB     := port_usb.inc
PORT_CFLAGS := -I.

include ../../kit/kit.mk
