#!/bin/bash
# WSL Ubuntu, mingw-w64 POSIX compilers, python3 and JDK JNI headers
set -eu
D=$(cd "$(dirname "$0")" && pwd)
S="$D/../src"
B=$(mktemp -d)
cd "$B"
W=$B
C=x86_64-w64-mingw32-gcc-posix
P=x86_64-w64-mingw32-g++-posix
F="-O2 -I. -Isrc -Iegl -DTEST -ffunction-sections -fdata-sections"
mkdir -p egl/android
cp "$D/"{voice.c,endpoint.inc,reach.inc,desktop.c,web.c,names.c,lock_input.inc} .
cp "$D/"{web.c,names.c} egl/
cp "$JAVA_HOME/include/"{jni.h,linux/jni_md.h} egl/
echo '#include <stdio.h>
#define __android_log_print(x,y,...) fprintf(stderr,__VA_ARGS__)' >egl/android/log.h
cp -r "$S" .;cp -r "$S/../third_party/mutable" .
sed -i 's/mkdir(folder,0755)/mkdir(folder)/;s/int count=scandir(folder,\&entries,wav_entry,wav_order);/int count=0; if(DIR *d=opendir(folder)){while(auto e=readdir(d))if(wav_entry(e)){entries=(dirent**)realloc(entries,(count+1)*sizeof(*entries));entries[count]=new dirent(*e);count++;}closedir(d);} if(count)qsort(entries,count,sizeof(*entries),(int(*)(const void*,const void*))wav_order);/;s/free(entries\[i\])/delete entries[i]/' src/pulse_samples.inc
find mutable/{plaits,rings,clouds,stmlib/dsp,stmlib/utils} src/mi.cc -name '*.cc' | grep -v string_synth_part |xargs -P6 -I@ bash -c '$0 '"$F"' -Imutable -std=gnu++14 -D_USE_MATH_DEFINES -w -ffast-math -c "$1" -o "${1//\//_}.o"' $P @ 2>mi.log || { head -16 mi.log;exit 1; }
sed -i 's|POINT AND PINCH OR PULL TRIGGER     /     STICK + A OR X|D-PAD SELECT    A APPLY    B CANCEL|;s|A / X|APPLY|' src/start_menu.inc
cp "$D/FM1.ico" .; echo '101 ICON "FM1.ico"' >icon.rc;x86_64-w64-mingw32-windres --preprocessor=$C --preprocessor-arg=-E --preprocessor-arg=-xc icon.rc icon.o
cp "$W/egl/web.c" .;cp "$W/egl/names.c" .
sed -i 's/\.section .rodata/.section .rdata,"dr"/g;s/\.previous/.text/g;s/\.section .rdata,"dr"/.section .rdata/g' src/world.c
sed -i -E 's/mkdir\(([^,]*), 07[0-9]+\)/mkdir(\1)/g;s/static int tab;/static int tab=1;/' src/tape.c src/hub.c
sed -i 's@#include <GLES3/gl3.h>@#include "desktopgl.h"@;s@#include <GLES2/gl2ext.h>@@;s/version 300 es/version 330 core/g;s/precision mediump float;//g;s/highp //g;s/samplerExternalOES/sampler2D/g;s/#extension GL_OES_EGL_image_external_essl3 : require//g;s/GL_TEXTURE_EXTERNAL_OES/GL_TEXTURE_2D/g' src/gfx.c
sed -i 's@#include <GLES3/gl3.h>@extern void desktop_depth(void);@' src/start_menu.inc
sed -i 's/glClear(GL_DEPTH_BUFFER_BIT)/desktop_depth()/' src/world.c
python3 - <<'PY'
import re,pathlib
s=open("src/gfx.c").read()
gl=(pathlib.Path('/usr/share/mingw-w64/include/GL/gl.h')).read_text()
names=[f for f in sorted(set(re.findall(r'\bgl[A-Z]\w*(?=\()',s))) if not re.search(r'\b'+f+r'\s*\(',gl)]
with open('desktopgl.h','w') as o:
 print('#define WIN32_LEAN_AND_MEAN\n#include <windows.h>\n#include <GL/gl.h>\n#include <GL/glext.h>',file=o)
 for f in names:print('static PFN'+f.upper()+'PROC '+f+';',file=o)
 print('int loadGL(void){',file=o)
 for f in names:print(f+'=(void*)wglGetProcAddress("'+f+'");if(!'+f+')return 0;',file=o)
 print('return 1;} void desktop_depth(void){glClear(GL_DEPTH_BUFFER_BIT);}',file=o)
PY
source "$D/prepare-hub.sh"
cp "$D/locks.inc" .
sed -i 's/if(fclose(f)==0\&\&ok)rename(tmp,path);/extern int pulse_replace(const char*,const char*);if(fclose(f)==0\&\&ok) pulse_replace(tmp,path);/' src/pulse.inc
$C $F -c "$D/net.c" -o net.o
$C $F -Wa,-Isrc -c src/{gfx,canvas,venues,fx,tape,agent_looper,json}.c web.c 2>err || { head -22 err;exit 1; }
cp "$S/world.c" src/world.c;sed -i 's/\.section .rodata/.section .rdata/g;s/\.previous/.text/g;s/glClear(GL_DEPTH_BUFFER_BIT)/desktop_depth()/;s/^\s*draw_hands();/\/\/ Desktop reticle replaces tracked hands./' src/world.c
echo '#include "reach.inc"' >>src/world.c
$C $F -Wa,-Isrc -c src/world.c src/monocypher/monocypher.c 2>world.log || { head -18 world.log; exit 1; }
# Pin both SDL headers and the x64 runtime used for PlayStation and Xbox input.
curl -fsSL https://www.libsdl.org/release/SDL2-2.32.10.tar.gz -o sdl-source.tar.gz
curl -fsSL https://www.libsdl.org/release/SDL2-2.32.10-win32-x64.zip -o sdl-win.zip
echo "5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165  sdl-source.tar.gz" | sha256sum -c -
echo "6cf9706eefd0a4a06dc764007934d428afaf029fabdd408a9e646048c91e18fb  sdl-win.zip" | sha256sum -c -
tar xf sdl-source.tar.gz
python3 -m zipfile -e sdl-win.zip runtime
$C $F -ISDL2-2.32.10/include -c desktop.c -o desktop.o 2>derr || { head -18 derr;exit 1; }
$P -s -static -mwindows -Wl,--gc-sections -o "$W/GiantFM1.exe" *.o runtime/SDL2.dll -lbcrypt -lws2_32 -lwinhttp -lopengl32 -lgdi32 -lwinmm -lxinput9_1_0 -lpthread -lole32 -luuid -lavrt 2>link.log || { head -12 link.log; exit 1; }
cp GiantFM1.exe runtime/SDL2.dll "$D/"
cp SDL2-2.32.10/LICENSE.txt "$D/SDL-LICENSE.txt"

