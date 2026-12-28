/* Reading the game's data. It is in plain sight, but was written for a separate chip. */
#ifndef I_SPI_SUPPORT_H_
#define I_SPI_SUPPORT_H_
#include <stdint.h>
#include <string.h>
extern const uint8_t *doom_fp;
static inline uint32_t spiFlashSetAddress(uint32_t a) { doom_fp = (const uint8_t *)a; return a; }
static inline uint8_t spiFlashGetByte(void) { return *doom_fp++; }
static inline short spiFlashGetShort(void) { const uint8_t *p = doom_fp; doom_fp = p + 2; return (short)(p[0] | p[1] << 8); }
static inline uint8_t spiFlashGetByteFromAddress(const void *a) { return *(const uint8_t *)a; }
static inline void *spiFlashGetData(void *to, unsigned int n) { memcpy(to, doom_fp, n); doom_fp += n; return to; }
#endif
