// Giant FM-1: the Firmware Hub screen (hub.c). It lists the firmwares on The Firmware Hub (its catalog, fetched once
// a day) and the cartridges built into the game; one chosen is fetched (a hub package) and asked for with hub_take,
// and the world sends its cartridge down the pneumatic tube into the dock.
#pragma once
#include <stdbool.h>

#define HUB_W 1024
#define HUB_H 640

void hub_bind(void *javaVM, void *activity);
void hub_init(const char *dataDir);
void hub_frame(float dt);                 // each frame (the GL thread): the screen redrawn when it changed
unsigned hub_tex(void);
void hub_point(int hand, float u, float v, bool on);   // where a hand points on the screen (0..1 from the top left)
void hub_tap(float u, float v);           // a press there
void hub_scroll(int pages);
int hub_take(void);                       // a firmware to put in the dock (its g_firmwares index), or -1
bool hub_take_return(void);               // RETURN was pressed: send the docked cartridge back up the tube
bool hub_pending(void);                   // a firmware fetched, not yet given to the hub's cartridge
void hub_commit(void);                    // the hub's cartridge is out of the dock: give it the firmware fetched last
void hub_set_docked(int fw);              // what is in the dock now (-1: nothing), for the screen
const char *hub_debug_pick(const char *id);   // (the preview: choose a hub firmware by id, as a tap on SEND would)
