// Giant FM-1: the old PC's web browser (java/.../WebPanel.java): an Android WebView whose picture arrives in a
// GL_TEXTURE_EXTERNAL_OES texture. Call everything from the render thread.
#pragma once
#include <stdbool.h>

void web_bind(void *javaVM, void *activity);   // (once, at start: the JavaVM* and the activity's jobject)
void web_frame(void);          // each frame: starts the browser the first time, then takes its newest picture
unsigned web_tex(void);        // its texture (0: not up yet), for gfx_draw_ext
int web_w(void), web_h(void);  // its size in pixels
void web_touch(int action, float u, float v);   // 0 down, 1 up, 2 move; u, v 0..1 across and down the page
void web_scroll(int dy);                         // pixels, down positive
void web_type(const char *text, int key);        // text, or a key: 1 backspace, 2 enter
void web_back(void), web_home(void), web_reload(void);
bool web_take_keys(void);      // a text box was just tapped (asking clears it)
bool web_loading(void);

int studio_sharing(void);
int studio_guest(void);
unsigned studio_texture(void);
void studio_touch(int,float,float);
void studio_scroll(int);
void studio_type(const char*,int);
void studio_home(void),studio_back(void),studio_reload(void);
