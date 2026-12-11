# GHOULBOX through felucca-3ds-kit.
# Upstream: https://github.com/jasonpersinger/ghoulbox-fm1-dungeon-synth  (GPL-3.0-only), by Jason Persinger,
# built on Felucca by Leo Kuroshita (Hugelton Instruments).
TARGET      := ghoulbox-3ds
FW_ROOT     ?= ../../forks/ghoulbox
FEL_TITLE   := GHOULBOX
FEL_VERSION := 3DS kit
FEL_SD_DIR  := sdmc:/3ds/ghoulbox
APP_TITLE   := GHOULBOX
APP_LONG_TITLE := GHOULBOX dungeon synth
APP_AUTHOR  := Jason Persinger / kurogedelic
APP_PRODUCT_CODE := CTR-P-GHLB
APP_UNIQUE_ID := 0xF5107
ICON        := icon.png
ICON_SMALL  := icon_small.png
FEL_BOOT    := port_boot.inc
FEL_GLUE    := port_glue.inc
FEL_USB     := port_usb.inc
PORT_CFLAGS := '-DFELUCCA_ID="GHLB3DS"' -I. -DFEL_PORT_FAULT

include ../../kit/kit.mk
