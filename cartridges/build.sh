#!/bin/sh
# Giant FM-1: builds every firmware cartridge library (lib cart_*.so, arm64) into $1 (default $TEMP/giantfm1-carts).
#   Felucca and JIANT: their own browser emulators (third_party/Felucca, third_party/JIANT, from GitHub).
#   The rest: Avey Cole's FM13DS ports (third_party/fm13ds): the kit ports through cart_kit.c on a stand-in for the
#   3DS's system header, the core-API ports through cart_core.c, OberVave through cart_obv.c.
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
echo "cart: done -> $OUT"
