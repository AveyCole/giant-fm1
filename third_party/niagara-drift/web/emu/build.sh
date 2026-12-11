#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# OMNI in the browser: the host simulator compiled to WebAssembly (Emscripten), plus its page.
#   [OM_VERSION=0.1] web/emu/build.sh  ->  build/emu/{index.html, worklet.js, og.png, omni.wasm, fonts/}
# Same sources and flags as host/build_host.sh (-ffp-contract=off, like the device).
set -e
cd "$(dirname "$0")/../.."
mkdir -p build/gen build/emu
[ -f build/gen/felucca_font.h ] || python3 tools/gen_font.py build/gen/felucca_font.h >/dev/null
python3 tools/gen_words.py firmware/words.tsv web/words build/gen/ann_words.h >/dev/null
# the drones' Plaits engines (Mutable Instruments' C++, as host/build_host.sh): each unit to an object, then one link
MI=firmware/third_party/mutable
mkdir -p build/emu-pl
pl=""
for f in firmware/src/dsp/drone_plaits.cc $MI/plaits/dsp/engine/additive_engine.cc \
         $MI/plaits/dsp/engine2/string_machine_engine.cc $MI/plaits/dsp/chords/chord_bank.cc \
         $MI/plaits/dsp/engine/virtual_analog_engine.cc $MI/plaits/dsp/engine/swarm_engine.cc \
         $MI/plaits/dsp/engine/wavetable_engine.cc $MI/plaits/dsp/engine/grain_engine.cc $MI/plaits/dsp/engine/noise_engine.cc \
         $MI/plaits/resources.cc $MI/stmlib/dsp/units.cc $MI/stmlib/utils/random.cc; do
    o=build/emu-pl/$(basename "$f" .cc).o
    em++ -O2 -ffp-contract=off -std=c++11 -fno-exceptions -fno-rtti -DOM_HOST -DOM_WEB -DOM_PLAITS=1 -DTEST -DPLAITS_NO_AUX -DPLAITS_TUNED \
        -Ifirmware/third_party/compat -I$MI -Ifirmware/src/dsp -c "$f" -o "$o"
    pl="$pl $o"
done
emcc -O2 -ffp-contract=off -std=gnu99 -Wall -Wno-unused-function -Wno-unused-parameter -Wno-unused-variable \
    -DOM_HOST -DOM_WEB -DOM_PLAITS=1 "-DOM_VERSION=\"$(printf %s "${OM_VERSION:-DEV}" | tr a-z- A-Z' ')\"" -Ifirmware/src -Ifirmware/src/dsp -Ibuild/gen \
    -c web/emu/omni_web.c -o build/emu-pl/omni_web.o
emcc -O2 -ffp-contract=off -std=gnu99 -Wall -Wno-unused-function -Wno-unused-parameter -Wno-unused-variable \
    -DOM_HOST -DOM_WEB -DOM_PLAITS=1 -Ifirmware/src -Ifirmware/src/dsp -Ibuild/gen \
    -c firmware/src/dsp/drone.c -o build/emu-pl/drone.o
em++ -O2 --no-entry -sSTANDALONE_WASM -sSTACK_SIZE=1048576 -sINITIAL_MEMORY=33554432 -sFILESYSTEM=0 \
    -o build/emu/omni.wasm build/emu-pl/omni_web.o build/emu-pl/drone.o $pl
cp web/emu/index.html web/emu/worklet.js web/emu/og.png build/emu/
mkdir -p build/emu/fonts && cp web/emu/fonts/* build/emu/fonts/
mkdir -p build/emu/cheatsheet && cp web/emu/cheatsheet/* build/emu/cheatsheet/   # the printable cheat sheet (drawn in Figma)
python3 tools/make_ja.py build/emu >/dev/null   # the front page in Japanese, build/emu/ja
python3 tools/make_manual.py build/emu       # the manual's pages, build/emu/manual (its sounds once rendered:
                                              # tools/make_manual.py --renders)
echo "emu: build/emu ($(wc -c < build/emu/omni.wasm) B wasm)"
