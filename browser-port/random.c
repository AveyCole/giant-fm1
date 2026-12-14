#include <emscripten.h>
EM_JS(int, getrandom,(void *p,int n,int flags),{let a=new Uint8Array(n);crypto.getRandomValues(a);HEAPU8.set(a,p);return n;});
