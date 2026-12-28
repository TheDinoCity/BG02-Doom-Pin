/* Doom's music: see doom_music.c. */
#ifndef DOOM_MUSIC_H
#define DOOM_MUSIC_H
#include <stdint.h>
#include <string.h>
#define DOOM_MUSIC_RATE 22050
void doom_music_play(const uint8_t *mus, int size, int again);  /* NULL = silence */
void doom_music_volume(int volume);                             /* 0 to 15 */
unsigned doom_music_restarts(void);                             /* how often a song had to be saved */
int doom_music_next(void);                                      /* the next sample, up to 16000 */
#endif
