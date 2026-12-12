// Giant FM-1: the cartridges on the shelf. A new firmware goes in this list (the shelf has room for sixteen).
#include "firmware.h"

extern const Firmware FW_FADED_SIGNAL;
extern const Firmware FW_FELUCCA;
extern const Firmware FW_JIANT;
extern const Firmware FW_SLOOP;
extern const Firmware FW_HORTATOR;
extern const Firmware FW_TONITOR;
extern const Firmware FW_GHOULBOX;
extern const Firmware FW_SKIFF;
extern const Firmware FW_CORALFLOWER;
extern const Firmware FW_X0X;
extern const Firmware FW_AMB;
extern const Firmware FW_LOOM;
extern const Firmware FW_MELODEE;
extern const Firmware FW_OBERVAVE;
extern const Firmware FW_NIAGARA;
extern const Firmware FW_FOMNI;
extern const Firmware FW_GLITCHBOX;
extern const Firmware FW_MEOW1;
extern const Firmware FW_BYTEMANIA;
extern const Firmware FW_SID1;
extern const Firmware FW_WITCHBOX;
extern const Firmware FW_BIGORNA;
extern const Firmware FW_MNM1;
extern const Firmware FW_BLUEHARE;
extern const Firmware FW_GOLANA;
extern const Firmware FW_WAVELOOP;
extern const Firmware FW_CESARI;
extern const Firmware FW_SIMORGH;
extern const Firmware FW_MINITONE;
extern const Firmware FW_MAKU;
extern const Firmware FW_PELUCCO;
extern const Firmware FW_TUNA;
extern const Firmware FW_YANFEI;
extern const Firmware FW_PATRICKTRONICS;
extern const Firmware FW_TRIBE;
extern const Firmware FW_DUB1;
extern const Firmware FW_LCD4;
extern const Firmware FW_CRT4;
extern const Firmware FW_FM18P;
extern Firmware FW_HUB;   // (fw_hub.c: whatever came last from the Firmware Hub; last, so the built-in ones keep their numbers)

const Firmware *const g_firmwares[] = {
	&FW_FADED_SIGNAL,
	&FW_FELUCCA,
	&FW_JIANT,
	&FW_SLOOP,
	&FW_HORTATOR,
	&FW_TONITOR,
	&FW_GHOULBOX,
	&FW_SKIFF,
	&FW_CORALFLOWER,
	&FW_X0X,
	&FW_AMB,
	&FW_LOOM,
	&FW_MELODEE,
	&FW_OBERVAVE,
	&FW_FOMNI,
	&FW_NIAGARA,
	&FW_GLITCHBOX,
	&FW_MEOW1,
	&FW_BYTEMANIA,
	&FW_SID1,
	&FW_WITCHBOX,
	&FW_BIGORNA,
	&FW_MNM1,
	&FW_BLUEHARE,
	&FW_GOLANA,
	&FW_WAVELOOP,
	&FW_CESARI,
	&FW_SIMORGH,
	&FW_MINITONE,
	&FW_MAKU,
	&FW_PELUCCO,
	&FW_TUNA,
	&FW_YANFEI,
	&FW_PATRICKTRONICS,
	&FW_TRIBE,
	&FW_DUB1,
	&FW_LCD4,
	&FW_CRT4,
	&FW_FM18P,
	&FW_HUB,
};
const int g_firmware_count = (int)(sizeof g_firmwares / sizeof g_firmwares[0]);

const char *const BTN_NAME[BTN_COUNT] = {
	"FX", "SCL", "ENV", "LFO", "EDIT", "GLO", "HOME", "SAVE", "ARP", "SEQ", "PLAY", "REC", "OCT-", "OCT+",
};
const char *const ENC_NAME[ENC_COUNT] = {
	"PRESETS", "ALGORITHM", "SELECT", "KNOB1", "KNOB2", "KNOB3", "KNOB4", "MASTER",
};
