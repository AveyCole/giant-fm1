#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Build the Niagara Drift host simulator (the whole app on this machine) into build/host/omni_host.
# Same sources as the firmware, -ffp-contract=off like the device (no fused multiply-add).
# With the drones' Plaits engines (Mutable Instruments' C++, firmware/third_party/mutable); OM_PLAITS=0: without
# (X-Wave alone, as the unit tests build drone.c).
set -e
cd "$(dirname "$0")/.."
CC="${CC:-cc}"
CXX="${CXX:-c++}"
mkdir -p build/gen build/host
[ build/gen/felucca_font.h -nt tools/gen_font.py ] || python3 tools/gen_font.py build/gen/felucca_font.h >/dev/null
python3 tools/gen_words.py firmware/words.tsv web/words build/gen/ann_words.h >/dev/null
if [ "${OM_PLAITS:-1}" = 1 ]; then
    MI=firmware/third_party/mutable
    mkdir -p build/host/pl
    objs=""
    for f in firmware/src/dsp/drone_plaits.cc $MI/plaits/dsp/engine/additive_engine.cc \
             $MI/plaits/dsp/engine2/string_machine_engine.cc $MI/plaits/dsp/chords/chord_bank.cc \
             $MI/plaits/dsp/engine/virtual_analog_engine.cc $MI/plaits/dsp/engine/swarm_engine.cc \
             $MI/plaits/dsp/engine/wavetable_engine.cc $MI/plaits/dsp/engine/grain_engine.cc $MI/plaits/dsp/engine/noise_engine.cc \
             $MI/plaits/resources.cc $MI/stmlib/dsp/units.cc $MI/stmlib/utils/random.cc; do
        o=build/host/pl/$(basename "$f" .cc).o
        $CXX -O2 -ffp-contract=off -std=c++11 -fno-exceptions -fno-rtti -DOM_HOST -DOM_PLAITS=1 -DTEST -DPLAITS_NO_AUX -DPLAITS_TUNED $PL_CFLAGS \
            -Ifirmware/third_party/compat -I$MI -Ifirmware/src/dsp -c "$f" -o "$o"
        objs="$objs $o"
    done
    $CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wno-unused-function -Wno-unused-parameter \
        -DOM_HOST -DOM_PLAITS=1 -Ifirmware/src -Ifirmware/src/dsp -Ibuild/gen -c host/omni_host.c -o build/host/pl/omni_host.o
    $CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wno-unused-function -Wno-unused-parameter \
        -DOM_HOST -DOM_PLAITS=1 $PL_CFLAGS -Ifirmware/src -Ifirmware/src/dsp -Ibuild/gen -c firmware/src/dsp/drone.c -o build/host/pl/drone.o
    $CXX -o build/host/omni_host build/host/pl/omni_host.o build/host/pl/drone.o $objs -lm
else
    $CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wno-unused-function -Wno-unused-parameter \
        -DOM_HOST -Ifirmware/src -Ifirmware/src/dsp -Ibuild/gen -o build/host/omni_host host/omni_host.c \
        firmware/src/dsp/drone.c -lm
fi
echo "host: build/host/omni_host"
