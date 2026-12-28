/* What the pin's menu and the Doom engine know of each other. */
#ifndef DOOM_API_H
#define DOOM_API_H
#define DOOM_SCREEN (160 * 96)                  /* bytes for menus and the like, and the status bar */
#define DOOM_ROWS   120
#define DOOM_VIEW   (160 * DOOM_ROWS)           /* bytes for the view, which fills the screen */
#define DOOM_POOL   34000                       /* bytes for the engine's own use */
#define DOOM_ROOM   (DOOM_POOL + 2688 + 2560)   /* what doom_run() needs in one piece */
#define DOOM_TABLES 7168                        /* and for two tables that can be elsewhere */

/* In the engine. */
void doom_run(void *room, void *screen, void *view, void *tables);        /* never returns */
int doom_sample(void);                          /* the next sound sample, 44100 a second */
unsigned doom_data_start(void);                 /* where the engine expects its data */
unsigned doom_data_mark(void);                  /* and the number it should begin with */

/* Where the engine is, kept in a corner of memory that nothing else uses and that a restart
 * may leave alone: a mark, a count, and the names of the last eight functions entered. */
#define DOOM_TRAIL 8
typedef struct { unsigned mark, count, frames; const char *at[DOOM_TRAIL]; } doom_note_t;
extern doom_note_t doom_note;
#define DOOM_NOTE ((volatile doom_note_t *)&doom_note)
#define DOOM_AT(name) (DOOM_NOTE->at[DOOM_NOTE->count++ % DOOM_TRAIL] = (name))

/* In the menu. */
void doom_show(const unsigned char *rows, const unsigned short *colors, int first, int last, int playing);
/* The view with the status bar (160 by 32) on it, over the whole screen. */
void doom_show_view(const unsigned char *view, const unsigned char *bar, const unsigned short *colors);
unsigned doom_memory(void);                     /* what the pin has left, in bytes; 0 = unknown */
unsigned doom_sound_restarts(void);             /* how often the speaker had to be started again */
unsigned char doom_sound_story(int i, unsigned *value); /* what had changed when it stopped: a letter, or 0 */
void doom_sound_again(void);                    /* starts it again */
void doom_rest(void);                           /* nothing to do for a moment */
unsigned doom_ms(void);
unsigned doom_us(void);
int doom_pad(int *ahead, int *aside, int *turn);        /* DOOM_KEY bits; -256 to 256 */
void doom_stopped(const char *why, int number);         /* never returns */

enum { DOOM_KEY_FIRE = 1, DOOM_KEY_USE = 2, DOOM_KEY_NEXT = 4, DOOM_KEY_LAST = 8, DOOM_KEY_UP = 16,
       DOOM_KEY_DOWN = 32, DOOM_KEY_LEFT = 64, DOOM_KEY_RIGHT = 128, DOOM_KEY_MENU = 256,
       DOOM_KEY_MAP = 512, DOOM_KEY_RUN = 1024 };
#endif
