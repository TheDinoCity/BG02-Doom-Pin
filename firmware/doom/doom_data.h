/* Made by mkdata.py. Where things are in the game data, as the pin's processor sees it. */
#ifndef DOOM_DATA_H
#define DOOM_DATA_H
#define DOOM_BASE        0x0C104000u
#define DOOM_MARK        0x3A99D734u
#define DOOM_BLANK       (DOOM_BASE + 64)
#define DOOM_FINESINE    (DOOM_BASE + 1088)
#define DOOM_FINETANGENT (DOOM_BASE + 42048)
#define DOOM_TANTOANGLE  (DOOM_BASE + 58432)
#define DOOM_VIEWANGLETOX (DOOM_BASE + 66628)
#define DOOM_WAD         (DOOM_BASE + 74944)
#define DOOM_CACHE       (DOOM_BASE + 863616)
#define DOOM_CACHE_SIZE  12096
#define DOOM_SIZE_FIXED 388
#define DOOM_SIZE_LEVEL 60
#define DOOM_SIZE_MOBJ 92
#define DOOM_SIZE_NODE 28
#define DOOM_SIZE_NODE2 12
#define DOOM_SIZE_SECTOR 44
#define DOOM_SIZE_SEG 32
#define DOOM_SIZE_STATIC 44
#define DOOM_SIZE_SUB 8
#endif
