// Giant FM-1: swappable environments (Studio, Poolrooms, Liminal, Loft 16, Interior 20, Old Factory)
#pragma once
enum { ENV_STUDIO = 0, ENV_POOLROOMS, ENV_LIMINAL, ENV_LOFT, ENV_INTERIOR20, ENV_FACTORY, ENV_COUNT };
void room_init(void);
void room_update(float dt);
void room_draw(void);
void room_set_env(int env);
int  room_get_env(void);
void room_next_env(void);
const char *room_env_name(int env);
// how many of the current environment's triangles a box (centre c, turned by q, half-sizes h) cuts (counting stops at stop)
#include <stdbool.h>
#include "vmath.h"
int room_box_hits(V3 c, Q4 q, V3 h, int stop);
