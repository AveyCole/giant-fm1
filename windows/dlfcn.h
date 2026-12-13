void *cart_load(const char*);
void *cart_lookup(void*,const char*);
#define dlopen(n,flags) cart_load(n)
#define dlsym(h,n) cart_lookup(h,n)
#define dlerror() "Windows cartridge unavailable"
