#!/bin/bash
# Run under WSL in the same MinGW-w64 environment as build.sh.
set -eu
D=$(cd "$(dirname "$0")" && pwd)
B=$(mktemp -d)
cd "$B"
cp -r "$D/../"{cartridges,third_party,src} .
mkdir -p cartridges/{sys,android} "$D/cartridges"
printf '#define fork() (-1)\n#define waitpid(a,b,c) (-1)\n#define pipe(fd) (-1)\n#define WIFEXITED(s) 0\n#define WEXITSTATUS(s) 1\n' >cartridges/sys/wait.h
echo '#include <stdio.h>
#define __android_log_print(x,y,...) fprintf(stderr,__VA_ARGS__)' >cartridges/android/log.h
sed -i 's/visibility("default")/dllexport/' cartridges/cart_api.h
sed -i '/^#define memset/i void *fel_fw_memset(void *,int,unsigned);' cartridges/cart_kit.c
sed -i 's/mkdir(p, 0777)/mkdir(p)/g' third_party/fm13ds/kit/core/fel_core.inc
sed -i 's/-Wl,-Bsymbolic/-s/;s/-fvisibility=hidden//;s/\.so"/.dll"/g;s/^CXX=.*/CXX=x86_64-w64-mingw32-g++-posix/;s/-std=c++11/-std=gnu++11/g' cartridges/build.sh
CART_CC="x86_64-w64-mingw32-gcc-posix -I." CART_LIBS="-static -lpthread" CART_SD=. bash cartridges/build.sh "$D/cartridges"
# Build the additional libcart_fwsc.dll from cartridges/fwsc using cargo on Windows.
