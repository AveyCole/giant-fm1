# SLOOP 2.8.5 through felucca-3ds-kit (the reference port).
# Upstream: https://github.com/isod89/sloop-fm1  (GPL-3.0-only)
TARGET      := sloop-3ds
FW_ROOT     ?= ../../forks/sloop-2.8.5
FEL_TITLE   := SLOOP 2.8.5
FEL_VERSION := 3DS kit
# The reference SLOOP 3DS port's SD folder: flash.bin (projects, presets,
# samples) and controls.ini are shared with it.
FEL_SD_DIR  := sdmc:/3ds/sloop
FELUCCA_ID  := SLOOP3DS
APP_TITLE   := SLOOP
APP_LONG_TITLE := SLOOP 2.8.5
APP_AUTHOR  := isod89 / kurogedelic
APP_PRODUCT_CODE := CTR-P-SLOP
APP_UNIQUE_ID := 0xF5100
ICON        := icon.png
ICON_SMALL  := icon_small.png
PORT_CFLAGS := '-DFELUCCA_ID="$(FELUCCA_ID)"'

include ../../kit/kit.mk
