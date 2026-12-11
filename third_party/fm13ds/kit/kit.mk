# felucca-3ds-kit: shared build rules. A port Makefile sets the variables
# below and ends with:   include ../../kit/kit.mk
#
# Required
#   TARGET            output name (TARGET.3dsx / TARGET.cia)
#   FW_ROOT           the fork's checkout (has firmware/src/felucca.c)
# Optional
#   GEN_DIR           generated headers   (default $(FW_ROOT)/build/gen)
#   FEL_TITLE         side-strip title     (default $(TARGET))
#   FEL_VERSION       side-strip subtitle  (default "3DS kit")
#   FEL_SD_DIR        SD folder: flash.bin, keymap.txt, boot.log
#                     (default sdmc:/3ds/$(TARGET)) -- one per fork, because a
#                     fork's flash layout may not match another's
#   APP_TITLE         HOME Menu title, max 8 chars in the exheader name
#   APP_LONG_TITLE    icon description line
#   APP_AUTHOR        icon author line
#   APP_PRODUCT_CODE  CTR-P-XXXX
#   APP_UNIQUE_ID     0xF0000-0xFFFFF homebrew range; unique per port!
#   ICON / ICON_SMALL 48x48 / 24x24 PNG (default: kit/icon/default-icon.png)
#   FEL_GLUE          glue file name on the include path (default fel_glue.inc)
#   FEL_BOOT          boot file: fel_init/fel_frame/fel_render_audio (default fel_boot.inc)
#   FEL_USB           USB stub on the include path (default fel_usb.inc)
#   XIP_ALLOW         extra 0x020xxxxx literals proven to be arithmetic, not addresses
#                     (check each with objdump: used by mul/add, never loaded from)
#   FEL_UNITY         the fork's one-unit file (default felucca.c)
#   FEL_KEEP_MAIN     1 = keep the fork's main.c (see gen_unity.py --keep-main)
#   PORT_PATCHES      exact-text patches applied to the mirrored firmware (see gen_unity.py)
#   PORT_CFLAGS       extra -D/-I, e.g. -DFELUCCA_UART=0 or -I. for port_glue.inc
#   PYTHON            default python3
#   MAKEROM           default kit/tools/makerom(.exe), else makerom on PATH
#
# Targets:  make  ->  TARGET.3dsx      make cia  ->  TARGET.cia      make clean
KIT        := $(patsubst %/,%,$(dir $(lastword $(MAKEFILE_LIST))))
BUILD      ?= build
GEN_DIR    ?= $(FW_ROOT)/build/gen
FEL_TITLE  ?= $(TARGET)
FEL_VERSION ?= 3DS kit
FEL_SD_DIR ?= sdmc:/3ds/$(TARGET)
APP_TITLE  ?= $(TARGET)
APP_LONG_TITLE ?= $(FEL_TITLE) on 3DS
APP_AUTHOR ?= felucca-3ds-kit
APP_PRODUCT_CODE ?= CTR-P-FELK
APP_UNIQUE_ID ?= 0xF4E10
ICON       ?= $(KIT)/icon/default-icon.png
ICON_SMALL ?= $(ICON)
FEL_GLUE   ?= fel_glue.inc
FEL_BOOT   ?= fel_boot.inc
FEL_USB    ?= fel_usb.inc
PORT_PATCHES ?=
XIP_ALLOW  ?=
FEL_UNITY  ?= felucca.c
FEL_KEEP_MAIN ?=
PYTHON     ?= python3
MAKEROM    ?= $(firstword $(wildcard $(KIT)/tools/makerom.exe $(KIT)/tools/makerom) makerom)
SMDHTOOL   ?= smdhtool

ifeq ($(strip $(FW_ROOT)),)
$(error FW_ROOT is not set: point it at the fork's checkout)
endif

ARCH := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
# -fno-tree-loop-distribute-patterns and -fno-builtin-mem* are LOAD-BEARING:
# Felucca's libc.c defines memset/memcpy/memcmp as byte loops; at -O2 GCC
# turns the memset loop into a call to memset (infinite recursion) and the
# app dies before its first frame. (SLOOP 3DS port, proven 2026-11-29.)
CFLAGS := -g -Wall -O2 -mword-relocations -ffunction-sections \
          -fno-tree-loop-distribute-patterns \
          -fno-builtin-memset -fno-builtin-memcpy -fno-builtin-memcmp \
          $(ARCH) -D__3DS__ \
          '-DFEL_TITLE="$(FEL_TITLE)"' '-DFEL_VERSION="$(FEL_VERSION)"' '-DFEL_SD_DIR="$(FEL_SD_DIR)"' \
          -I$(BUILD) -I$(KIT)/core -I$(KIT)/hal3ds -I$(KIT)/shell \
          -I$(BUILD)/fw -I$(GEN_DIR) -I$(DEVKITPRO)/libctru/include \
          $(PORT_CFLAGS)
LDFLAGS := -specs=3dsx.specs -g $(ARCH) -Wl,-Map,$(TARGET).map -L$(DEVKITPRO)/libctru/lib
LIBS    := -lcitro2d -lcitro3d -lctru -lm

FW_SRCS  := $(wildcard $(FW_ROOT)/firmware/src/*.c $(FW_ROOT)/firmware/src/*.h)
KIT_DEPS := $(wildcard $(KIT)/core/* $(KIT)/hal3ds/*) $(wildcard $(FEL_GLUE) $(FEL_BOOT) $(FEL_USB))
UNITY    := $(BUILD)/fel_unity.c
OFILES   := $(BUILD)/fel_unity.o $(BUILD)/shell.o $(BUILD)/wifimidi.o

.PHONY: all clean cia check-gen
all: $(TARGET).3dsx

check-gen:
	@test -d $(GEN_DIR) || { echo "kit: $(GEN_DIR) missing -- run the fork's header generators (see README)"; exit 1; }

$(UNITY): $(FW_SRCS) $(KIT)/tools/gen_unity.py $(PORT_PATCHES) | check-gen
	@mkdir -p $(BUILD)
	$(PYTHON) -I $(KIT)/tools/gen_unity.py $(FW_ROOT)/firmware/src $(BUILD) --glue $(FEL_GLUE) --boot $(FEL_BOOT) --usb $(FEL_USB) --unity $(FEL_UNITY) $(if $(FEL_KEEP_MAIN),--keep-main) $(if $(PORT_PATCHES),--patches $(PORT_PATCHES))

$(BUILD)/fel_unity.o: $(UNITY) $(KIT_DEPS) $(wildcard $(BUILD)/fw/*)
	arm-none-eabi-gcc $(CFLAGS) -c $< -o $@

$(BUILD)/wifimidi.o: $(KIT)/shell/wifimidi.c $(KIT)/shell/wifimidi.h
	@mkdir -p $(BUILD)
	arm-none-eabi-gcc $(CFLAGS) -c $< -o $@

$(BUILD)/shell.o: $(KIT)/shell/fel_shell.c $(KIT)/shell/fel_api.h
	@mkdir -p $(BUILD)
	arm-none-eabi-gcc $(CFLAGS) -c $< -o $@

# The XIP guard: no FM-1 XIP-window literal (0x020xxxxx) may survive in the
# image -- it means a firmware file reached the FM-1 HAL (crashes on hardware,
# not in Azahar). Known benign: __linear_heap_size (0x02000000) and the
# compiler's reciprocal multipliers 0x02040811 / 0x02040812 (x/127); a port adds
# its own proven-arithmetic literals with XIP_ALLOW.
$(TARGET).elf: $(OFILES)
	arm-none-eabi-gcc $(LDFLAGS) $(OFILES) $(LIBS) -o $@
	@leak=$$(arm-none-eabi-objdump -d $@ | grep -E '\.word[[:space:]]+0x020[0-9a-f]{5}' | grep -v -e '0x02000000' -e '0x02040811' -e '0x02040812' $(foreach a,$(XIP_ALLOW),-e '$(a)') || true); \
	if [ -n "$$leak" ]; then echo "kit: FM-1 XIP address literal survived in $@:"; echo "$$leak"; rm -f $@; exit 1; fi

$(TARGET).smdh: $(ICON)
	$(SMDHTOOL) --create "$(APP_LONG_TITLE)" "$(APP_LONG_TITLE)" "$(APP_AUTHOR)" $(ICON) $@ $(ICON_SMALL)

$(TARGET).3dsx: $(TARGET).elf $(TARGET).smdh
	3dsxtool $< $@ --smdh=$(TARGET).smdh

cia: $(TARGET).cia
$(TARGET).cia: $(TARGET).elf $(TARGET).smdh $(KIT)/rsf/app.rsf
	$(MAKEROM) -f cia -o $@ -rsf $(KIT)/rsf/app.rsf -target t -exefslogo \
		-elf $(TARGET).elf -icon $(TARGET).smdh \
		-DAPP_TITLE="$(APP_TITLE)" -DAPP_PRODUCT_CODE=$(APP_PRODUCT_CODE) -DAPP_UNIQUE_ID=$(APP_UNIQUE_ID)

clean:
	rm -rf $(BUILD) $(TARGET).elf $(TARGET).3dsx $(TARGET).cia $(TARGET).smdh $(TARGET).map
