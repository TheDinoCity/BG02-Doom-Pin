/* Included before everything else in every Doom file: fits the engine to the BG02 pin. */
#ifndef DOOM_PORT_H
#define DOOM_PORT_H
#include "doom_names.h"
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include "doom_data.h"
#include "doom_api.h"
#ifndef INT_MAX
#define INT_MAX 0x7FFFFFFF
#define INT_MIN (-INT_MAX - 1)
#endif
#ifndef UINT_MAX
#define UINT_MAX 0xFFFFFFFFu
#endif
#ifndef HAVE_CONFIG_H
#define HAVE_CONFIG_H
#endif

/* There is nowhere to print to. */
#undef printf
#define printf(...) ((void)0)
#undef toupper
#define toupper(c) ((c) >= 'a' && (c) <= 'z' ? (c) - 32 : (c))
#undef malloc
#undef free
#define malloc(size) Z_Malloc(size, PU_STATIC, NULL)
#define free(p) Z_Free(p)

void doom_fail(const char *why, int number) __attribute__((noreturn));

/* The pin's own text functions leave things out, "%.3d" for one. These are the same everywhere. */
int doom_format(char *to, int size, const char *format, ...);
#undef sprintf
#undef snprintf
#undef strlen
#undef strcpy
#undef strncpy
#undef strncmp
#define sprintf(to, ...) doom_format(to, 64, __VA_ARGS__)
#define snprintf(to, size, ...) doom_format(to, size, __VA_ARGS__)
#define strlen doom_strlen
#define strcpy doom_strcpy
#define strncpy doom_strncpy
#define strncmp doom_strncmp
static inline unsigned doom_strlen(const char *s) { unsigned n = 0; while (s[n]) { n++; } return n; }
static inline char *doom_strcpy(char *to, const char *s) { char *t = to; while ((*t++ = *s++)) { } return to; }
static inline char *doom_strncpy(char *to, const char *s, unsigned n)
{
    for (unsigned i = 0; i < n; i++) { to[i] = *s; if (*s) { s++; } }
    return to;
}
static inline int doom_strncmp(const char *a, const char *b, unsigned n)
{
    for (; n; n--, a++, b++) { if (*a != *b || !*a) { return (unsigned char)*a - (unsigned char)*b; } }
    return 0;
}
extern short *doom_openings;
#define openings doom_openings
extern uint8_t *doom_screen;
#define displayBuffer doom_screen
#endif
