#!/usr/bin/env bash
set -eu
root=$PWD
tmp=$(mktemp -d)
cp -r src "$tmp/"
cp -r browser-port/* "$tmp/"
cp cartridges/{cart_obv.c,cart_api.h} "$tmp/"
cd "$tmp"
ln -s "$root/third_party" third_party
cp -r third_party/mutable mutable
mkdir -p obj site android
echo '#define __android_log_print(...) 0' >android/log.h
bash mi.sh
bash cc src/{world,venues,gfx,canvas,hub,fw_hub,fw_open,firmware,json,agent_looper,tape,fx,monocypher/monocypher}.c cart_obv.c third_party/fadedsignal-fm1/firmware/src/faded.c random.c
bash linkweb
cp site/game.{wasm,js} src/{robot,cart_art,radio,potato,chicken}.bin "$root/docs/"
cd "$root" && python3 browser-port/models.py
