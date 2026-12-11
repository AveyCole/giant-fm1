#!/bin/sh
# Giant FM-1: builds every firmware cartridge library (lib cart_*.so, arm64) into $1 (default $TEMP/giantfm1-carts).
#   Felucca and JIANT: their own browser emulators (third_party/Felucca, third_party/JIANT, from GitHub).
#   The rest: Avey Cole's FM13DS ports (third_party/fm13ds): the kit ports through cart_kit.c on a stand-in for the
#   3DS's system header, the core-API ports through cart_core.c, OberVave through cart_obv.c.
#   The community firmware (third_party/<name>, each from GitHub): the Felucca forks like Felucca (their build/gen
#   made by their own tools/gen_*.py; Felucca's tables fill in any they lack, such as the UI font), the web-emulator
#   ones through cart_webemu.c (or their own adapters), the dinghy-style ones through cart_obv.c as Faded Signal.
set -e
cd "$(dirname "$0")"
OUT="${1:-$TEMP/giantfm1-carts}"; mkdir -p "$OUT"
NDK="${ANDROID_NDK:-$LOCALAPPDATA/Android/Sdk/ndk/27.2.12479018}"
CC="${CART_CC:-$NDK/toolchains/llvm/prebuilt/windows-x86_64/bin/clang.exe --target=aarch64-none-linux-android29}"
LIBFLAGS="-O2 -w -fPIC -shared -fvisibility=hidden -Wl,-Bsymbolic -lm ${CART_LIBS--llog}"
K=../third_party/fm13ds
SD=${CART_SD:-/data/data/com.aveycole.giantfm1/files}
say() { echo "cart: $1"; }

for fw in Felucca JIANT; do
	T=../third_party/$fw; low=$(echo $fw | tr A-Z a-z)
	V=$(sed -n 's/^#define FELUCCA_VERSION "\([^"]*\)".*/\1/p' $T/firmware/src/felucca.c | head -1)
	say $low
	$CC -std=gnu99 -ffp-contract=off "-DFELUCCA_VERSION=\"$V\"" -I$T/build/gen -I$T/firmware/src -I$T/firmware/hal \
		-I$T/firmware/bsp/chip -I$T/firmware/bsp/boards/fm1 "-DCART_WEB=\"$T/web/emu/felucca_web.c\"" \
		-o "$OUT/libcart_$low.so" cart_felucca.c $LIBFLAGS
done

kit() {   # kit <port> <fork> <title> <name> [flags]
	P=$K/ports/$1; F=$K/forks/$2; T=$3; N=$4; shift 4
	say $N
	$CC -std=gnu99 -fno-builtin-memset -fno-builtin-memcpy -fno-builtin-memcmp -D__3DS__ "-DFEL_TITLE=\"$T\"" \
		'-DFEL_VERSION="VR"' "-DFEL_SD_DIR=\"$SD/$N\"" -Ifake3ds -I$P/build -I$K/kit/core -I$K/kit/hal3ds -I$K/kit/shell \
		-I$P/build/fw -I$F/build/gen -I$P "$@" "-DKIT_UNITY=\"$P/build/fel_unity.c\"" -o "$OUT/libcart_$N.so" cart_kit.c $LIBFLAGS
}
kit sloop-2.8.5 sloop-2.8.5 SLOOP sloop '-DFELUCCA_ID="SLOOPVR"'
kit hortator hortator HORTATOR hortator '-DFELUCCA_ID="HORT3DS"' -DFEL_PORT_LEDS
kit tonitor tonitor TONITOR tonitor
kit ghoulbox ghoulbox GHOULBOX ghoulbox '-DFELUCCA_ID="GHLB3DS"' -DFEL_PORT_FAULT
kit skiff skiff SKIFF skiff '-DFELUCCA_ID="SKIF3DS"' -DFEL_PORT_FAULT
kit coralflower coralflower CORALFLOWER coralflower '-DFELUCCA_ID="CRFL3DS"'

core() {  # core <port> <prefix> <rate> <boot call> [flags]
	P=$K/ports/$1; X=$2; RT=$3; BC=$4; N=$1; shift 4
	INC=$(grep -E "^INCLUDES" $P/Makefile | sed 's/^INCLUDES[^=]*=//'); I=""; for d in $INC; do I="$I -I$P/$d"; done
	DEF=$(grep -oE "\-D[A-Za-z0-9_]+(=[^ ']+)?" $P/Makefile | grep -v "__3DS__" | tr '\n' ' ')
	SRCS=$(ls $P/source/*.c | grep -vE "/main\.c|/wifimidi\.c")
	say $N
	$CC -std=gnu11 -fno-strict-aliasing $DEF "$@" $I -I$P/source "-DPFX=$X" "-DRATE=$RT" "-DBOOT_CALL=$BC" \
		"-DCORE_H=\"${X}_core.h\"" -o "$OUT/libcart_$N.so" cart_core.c $SRCS $LIBFLAGS
}
core x0x x0 X0_RATE 'x0_boot(1234567u,0)'
core amb x0 X0_RATE 'x0_boot(1234567u,0)'
core loom x0 X0_RATE 'x0_boot(1234567u,0)'
core melodee mel MEL_RATE 'mel_boot(800)' -DHAS_DIM

say obervave
P=$K/ports/obervave
$CC -std=gnu11 -fno-strict-aliasing -I$P/source -I$K/forks/obervave/firmware/src -I$K/forks/obervave/firmware/gen \
	-I$K/forks/obervave/tests -o "$OUT/libcart_obervave.so" cart_obv.c $P/source/obv_core.c $LIBFLAGS
say fadedsignal
F=../third_party/fadedsignal-fm1/firmware
V=3.8   # (its git tag, v3.8; tools/build.py sets the version from --release)
$CC -std=gnu11 -fno-strict-aliasing -DDINGHY_HOST -DCART_NO_WM "-DAPP_VER=\"$V\"" -I$F/hal -I$F/src -I$F/gen \
	-o "$OUT/libcart_fadedsignal.so" cart_obv.c $F/src/faded.c $LIBFLAGS

fork() {  # fork <dir> <name>: a Felucca fork, built as Felucca is
	T=../third_party/$1; N=$2
	V=$(sed -n 's/^#define FELUCCA_VERSION "\([^"]*\)".*/\1/p' $T/firmware/src/felucca.c | head -1)
	say $N
	$CC -std=gnu99 -ffp-contract=off "-DFELUCCA_VERSION=\"${V:-VR}\"" -I$T/build/gen -I../third_party/Felucca/build/gen \
		-I$T/firmware/src -I$T/firmware/hal -I$T/firmware/bsp/chip -I$T/firmware/bsp/boards/fm1 \
		"-DCART_WEB=\"$T/web/emu/felucca_web.c\"" -o "$OUT/libcart_$N.so" cart_felucca.c $LIBFLAGS
}
# (Meow-1, Cesari and Simorgh from their own branches, meow, cesari and santur: their main branches are Felucca's)
for f in glitchbox:glitchbox meow-1:meow1 golana:golana waveloop:waveloop cesari:cesari \
         simorgh:simorgh mini-tone:minitone maku:maku pelucco:pelucco tuna:tuna yanfei:yanfei \
         patricktronics:patricktronics; do fork ${f%%:*} ${f##*:}; done

# Blue Hare (its blue-hare branch): its own layout, Felucca's emulator interface
T=../third_party/blue-hare
V=$(sed -n 's/^#define BLUEHARE_VERSION "\([^"]*\)".*/\1/p' $T/firmware/fm1/bluehare.c | head -1)
say bluehare
$CC -std=gnu99 -ffp-contract=off "-DBLUEHARE_VERSION=\"${V:-VR}\"" -DBLUEHARE_DIST=hare_fm1 -I$T/build/gen -I$T/firmware/baseline \
	-I$T/firmware/os -I$T/firmware/fm1 "-DCART_WEB=\"$T/web/emu/bluehare_web.c\"" -o "$OUT/libcart_bluehare.so" cart_felucca.c $LIBFLAGS

# Niagara Drift: FoMni's emulator interface, with Mutable Instruments' Plaits (C++) for its drones
T=../third_party/niagara-drift; MI=$T/firmware/third_party/mutable; O="$OUT/niagara-obj"; mkdir -p "$O"
say niagara
CXX=$(echo "$CC" | sed 's/clang\.exe/clang++.exe/')
PL=""
for f in $T/firmware/src/dsp/drone_plaits.cc $MI/plaits/dsp/engine/additive_engine.cc $MI/plaits/dsp/engine2/string_machine_engine.cc \
         $MI/plaits/dsp/chords/chord_bank.cc $MI/plaits/dsp/engine/virtual_analog_engine.cc $MI/plaits/dsp/engine/swarm_engine.cc \
         $MI/plaits/dsp/engine/wavetable_engine.cc $MI/plaits/dsp/engine/grain_engine.cc $MI/plaits/dsp/engine/noise_engine.cc \
         $MI/plaits/resources.cc $MI/stmlib/dsp/units.cc $MI/stmlib/utils/random.cc; do
	o="$O/$(basename "$f" .cc).o"
	$CXX -O2 -fPIC -w -ffp-contract=off -std=c++11 -fno-exceptions -fno-rtti -fvisibility=hidden -DOM_HOST -DOM_WEB -DOM_PLAITS=1 -DTEST \
		-DPLAITS_NO_AUX -DPLAITS_TUNED -I$T/firmware/third_party/compat -I$MI -I$T/firmware/src/dsp -c "$f" -o "$o"
	PL="$PL $o"
done
$CC -std=gnu99 -ffp-contract=off -w -fPIC -fvisibility=hidden -DOM_HOST -DOM_WEB -DOM_PLAITS=1 '-DOM_VERSION="VR"' -I$T/firmware/src \
	-I$T/firmware/src/dsp -I$T/build/gen "-DCART_WEB=\"$T/web/emu/omni_web.c\"" -c cart_fomni.c -o "$O/cart.o"
$CC -std=gnu99 -ffp-contract=off -w -fPIC -fvisibility=hidden -DOM_HOST -DOM_WEB -DOM_PLAITS=1 -I$T/firmware/src -I$T/firmware/src/dsp \
	-I$T/build/gen -c $T/firmware/src/dsp/drone.c -o "$O/drone.o"
$CXX -o "$OUT/libcart_niagara.so" "$O/cart.o" "$O/drone.o" $PL -static-libstdc++ $LIBFLAGS
rm -rf "$O"

web() {   # web <dir> <name> <adapter> <its web/emu file, or -> "<flags, as its web/emu/build.sh>" [its other sources]
	T=../third_party/$1; N=$2; A=$3; W=""; FL=$5
	[ "$4" != "-" ] && W="-DCART_WEB=\"$T/web/emu/$4\""
	shift 5
	S=""; for f in "$@"; do S="$S $T/$f"; done
	say $N
	$CC -std=gnu11 -DBIONIC_IOCTL_NO_SIGNEDNESS_OVERLOAD -ffp-contract=off -fno-strict-aliasing $FL -I$T/build/gen \
		-I$T/firmware/src -I$T/firmware/src/dsp -I$T/firmware/hal -I$T/firmware/gen -I$T/web/emu -I$T/tests $W \
		-o "$OUT/libcart_$N.so" $A $S $LIBFLAGS
}
EN='-DEN_HOST -DEN_WEB -DEN_VERSION="VR"'; OM='-DOM_HOST -DOM_WEB -DOM_VERSION="VR"'
web fm1-fomni fomni cart_fomni.c - "$OM" firmware/src/dsp/omni.c
web mnm1 mnm1 cart_mnm1.c - "$OM" firmware/src/dsp/mnm.c
web bigorna bigorna cart_bigorna.c - ""
web dub1 dub1 cart_webemu.c amb_web.c "$EN -DDUB1_CUES=0" firmware/src/dsp/amb.c
web lcd4 lcd4 cart_webemu.c lcd4_web.c "$EN" firmware/src/dsp/lcd4.c
web crt4 crt4 cart_webemu.c crt4_web.c "$EN" firmware/src/dsp/crt4.c
TR="firmware/src/dsp/drum909.c firmware/src/dsp/drum808.c firmware/src/dsp/acid.c firmware/src/dsp/lead.c firmware/src/dsp/fm4.c
    firmware/src/dsp/noise.c firmware/src/dsp/tribe_syn.c firmware/src/dsp/cycle.c firmware/src/dsp/svf.c firmware/src/dsp/master.c
    firmware/src/tribe/engine.c firmware/src/tribe/mfx.c firmware/src/tribe/scatter.c firmware/src/tribe/engines.c
    firmware/src/dsp/kicks.c firmware/src/tribe/project.c firmware/src/tribe/store.c"
web tribe tribe cart_webemu.c tribe_web.c "-DX0X_HOST -DTRIBE_WEB" $TR

dinghy() {  # dinghy <dir> <name> <main source> <its host define> [other sources]: as Faded Signal
	F=../third_party/$1/firmware; N=$2; M=$3; D=$4; shift 4
	S=""; for f in "$@"; do S="$S $F/src/$f"; done
	say $N
	$CC -std=gnu11 -fno-strict-aliasing -D$D -DGIANTFM1_CART -DCART_NO_WM '-DAPP_VER="VR"' -I$F/hal -I$F/src -I$F/gen \
		-o "$OUT/libcart_$N.so" cart_obv.c $F/src/$M $S $LIBFLAGS
}
dinghy bytemania bytemania bytemania.c DINGHY_HOST
dinghy sid-1 sid1 sid1.c SID1_HOST sid.c
dinghy witchbox witchbox witchbox.c DINGHY_HOST
# fm1-dock modules: FM1-8P (its module.cfg's sources) on cart_hbmod.c, a host for fm1-dock's module interface
T=../third_party/fm1-8p; F=$T/firmware
say fm1-8p
S="$T/engine/*.c $F/fm1_8p/fm1_8p.c $F/fm1_8p/draw.c"
for f in play patch_now ui ui_save ui_seq ui_map ui_settings seq seq_meter pattern_now pattern_store settings_store patches \
         patch patch_store slot_bank jx8p syx_import dfont skyline; do S="$S $F/$f.c"; done
$CC -std=gnu11 -fno-strict-aliasing -I$T/dock -I$F -I$F/fm1_8p -I$T/docs/ui/mockups -I$T/engine -I. \
	-o "$OUT/libcart_fm18p.so" cart_hbmod.c $S $LIBFLAGS
echo "cart: done -> $OUT"
