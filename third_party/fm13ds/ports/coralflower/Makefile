# CoralFlower through felucca-3ds-kit.
# Upstream: https://github.com/FicusFicusov/CoralFlower  (GPL-3.0-only), by FicusFicusov,
# built on ChoralRoot / Felucca by Leo Kuroshita (Hugelton Instruments).
TARGET      := coralflower-3ds
FW_ROOT     ?= ../../forks/coralflower
FEL_UNITY   := coralflower.c
FEL_KEEP_MAIN := 1
FEL_TITLE   := CORALFLOWER
FEL_VERSION := 3DS kit
FEL_SD_DIR  := sdmc:/3ds/coralflower
APP_TITLE   := CORALFLW
APP_LONG_TITLE := CoralFlower chord synth
APP_AUTHOR  := FicusFicusov / kurogedelic
APP_PRODUCT_CODE := CTR-P-CRFL
APP_UNIQUE_ID := 0xF5109
ICON        := icon.png
ICON_SMALL  := icon_small.png
FEL_BOOT    := port_boot.inc
FEL_GLUE    := port_glue.inc
FEL_USB     := port_usb.inc
PORT_CFLAGS := '-DFELUCCA_ID="CRFL3DS"' -I.

include ../../kit/kit.mk
