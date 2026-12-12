// Giant FM-1: the Firmware Hub's cartridge (fw_hub.c): what it runs is set when a firmware is chosen on the hub screen.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "firmware.h"
extern Firmware FW_HUB;
// the package to run, where its flash is kept, and what its cartridge says (credit: '|' between lines)
void fw_hub_set(const char *pkg, const char *save, const char *name, const char *tagline, const char *credit,
                uint32_t shell, uint32_t accent);
bool fw_hub_ready(void);
float fw_hub_speed(void);                 // how much faster than real time it could run (0: not measured yet)
bool fw_hub_halted(char *why, int n);     // it stopped (why: the reason)
