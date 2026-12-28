/* Short pointers, fitted to the BG02 pin. GPL v2 or later, like the rest of the engine.
 *
 * They count from just below the engine's own memory, wherever the pin's heap puts that: 16
 * bits reach 256 KB in steps of 4, and 15 bits half of that. 24 bits hold any address in
 * the first 8 MB, where all memory is, or in the first 8 MB of the flash window. */
#ifndef DOOM_INCLUDE_I_MEMORY_H_
#define DOOM_INCLUDE_I_MEMORY_H_
#include <stdint.h>
#include "doom_api.h"

extern unsigned doom_low;
#define RAM_PTR_BASE   doom_low
#define RAM_PTR_END    (doom_low + 64 + DOOM_ROOM)
#define FLASH_PTR_BASE 0x0C000000u
#define EXT_FLASH_BASE (DOOM_WAD - 4)
#define WAD_ADDRESS    DOOM_WAD
#define FLASH_ADDRESS  DOOM_CACHE
#define FLASH_IMMUTABLE_REGION_ADDRESS FLASH_ADDRESS
#define FLASH_IMMUTABLE_REGION 0
#define FLASH_LEVEL_REGION 1
#define FLASH_CACHE_REGION_SIZE DOOM_CACHE_SIZE
#define FLASH_BLOCK_SIZE 64
#define isOnExternalFlash(a) 0      /* the pin reads its whole storage directly */

typedef struct { uint8_t addrBytes[3]; } __attribute__((packed)) packedAddress_t;

static inline void *getLongPtr(unsigned short p)
{
    return p ? (void *)(((unsigned)p << 2) + RAM_PTR_BASE) : 0;
}

static inline unsigned short getShortPtr(void *p)
{
    if (!p) { return 0; }
#ifdef DOOM_SIM
    if ((unsigned)p <= RAM_PTR_BASE || (unsigned)p >= RAM_PTR_END || ((unsigned)p & 3)) {
        doom_fail("bad short pointer", (int)(unsigned)p);
    }
#endif
    return (unsigned short)(((unsigned)p - RAM_PTR_BASE) >> 2);
}

static inline packedAddress_t getPackedAddress(void *addr)
{
    unsigned a = (unsigned)addr, bits = (a & 0x7FFFFF) | (a >= FLASH_PTR_BASE ? 0x800000 : 0);
#ifdef DOOM_SIM
    if (a >= FLASH_PTR_BASE ? a >= FLASH_PTR_BASE + 0x800000 : a >= 0x800000) { doom_fail("bad packed pointer", (int)a); }
#endif
    packedAddress_t r = { { (uint8_t)bits, (uint8_t)(bits >> 8), (uint8_t)(bits >> 16) } };
    return r;
}

static inline void *unpackAddress(packedAddress_t p)
{
    unsigned a = p.addrBytes[0] | p.addrBytes[1] << 8 | (p.addrBytes[2] & 0x7F) << 16;
    if (p.addrBytes[2] & 0x80) { a |= FLASH_PTR_BASE; }
    return (void *)a;
}
#endif
