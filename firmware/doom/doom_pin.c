/* The pin's side of the Doom engine: start, keys, clock and sound. GPL v2 or later.
 * The engine is Nicola Wrachien's port for small chips, from doomhack's GBA Doom. */
#include "doomstat.h"
#include "d_main.h"
#include "d_event.h"
#include "global_data.h"
#include "w_wad.h"
#include "z_zone.h"
#include "p_mobj.h"
#include "p_spec.h"
#include "r_defs.h"
#include "i_video.h"
#include "sounds.h"
#include "s_sound.h"
#include "i_sound.h"
#include "i_main.h"
#include "pwm_audio.h"
#include "tables.h"
#include "doom_api.h"
#include "doom_music.h"
#include <stdarg.h>

/* The data was made on another machine, and the pool is just big enough: check the layout. */
_Static_assert(sizeof(globals_t) <= DOOM_ROOM - DOOM_POOL - 2560, "globals_t");
_Static_assert(MAXDRAWSEGS * sizeof(drawseg_t) + MAXVISSPRITES * sizeof(vissprite_t) <= DOOM_TABLES, "tables");
_Static_assert(sizeof(line_t) == 56, "line_t");
_Static_assert(sizeof(seg_t) == DOOM_SIZE_SEG, "seg_t");
_Static_assert(sizeof(side_t) == 12, "side_t");
_Static_assert(sizeof(vertex_t) == 8, "vertex_t");
_Static_assert(sizeof(mapnode_t) == DOOM_SIZE_NODE, "mapnode_t");
_Static_assert(sizeof(sector_t) == DOOM_SIZE_SECTOR, "sector_t");
_Static_assert(sizeof(subsector_t) == DOOM_SIZE_SUB, "subsector_t");
_Static_assert(sizeof(mobj_t) == DOOM_SIZE_MOBJ, "mobj_t");
_Static_assert(sizeof(static_mobj_t) == DOOM_SIZE_STATIC, "static_mobj_t");
_Static_assert(sizeof(msecnode_t) == DOOM_SIZE_NODE2, "msecnode_t");
_Static_assert(sizeof(linedata_t) == 4, "linedata_t");
_Static_assert(sizeof(wad_immutable_flash_data_t) == DOOM_SIZE_FIXED, "wad_immutable_flash_data_t");
_Static_assert(sizeof(wad_level_flash_data_t) == DOOM_SIZE_LEVEL, "wad_level_flash_data_t");

const uint8_t *doom_fp;
short *doom_openings;
unsigned doom_low;                       /* where short pointers count from */
uint8_t *doom_pool, *doom_screen, *doom_view;
globals_t *doom_globals;
soundChannel_t soundChannels[MAX_CHANNELS];
int doom_ahead, doom_aside, doom_turn, doom_runs;
static volatile uint8_t started;

unsigned doom_data_start(void) { return DOOM_BASE; }
unsigned doom_data_mark(void) { return DOOM_MARK; }

void doom_fail(const char *why, int number)
{
    started = 0;
    doom_stopped(why, number);
    for (;;) { }
}

/* Knows %c, %s, %d and %i, the last two with digits as in %.3d, %02d or %2.2d. */
int doom_format(char *to, int size, const char *format, ...)
{
    va_list args;
    int n = 0;
    va_start(args, format);
    for (; *format; format++) {
        char digits[12];
        const char *text = digits;
        if (*format != '%') { digits[0] = *format; digits[1] = 0; }
        else {
            int least = 1, count = 11, value;
            for (format++; (*format >= '0' && *format <= '9') || *format == '.'; format++) {
                if (*format != '.') { least = *format - '0'; }
            }
            if (*format == 'c') { digits[0] = (char)va_arg(args, int); digits[1] = 0; }
            else if (*format == 's') { text = va_arg(args, const char *); }
            else if (*format == 'd' || *format == 'i') {
                value = va_arg(args, int);
                unsigned left = value < 0 ? -(unsigned)value : (unsigned)value;
                digits[count] = 0;
                do { digits[--count] = (char)('0' + left % 10); left /= 10; least--; } while (count > 1 && (left || least > 0));
                if (value < 0) { digits[--count] = '-'; }
                text = digits + count;
            } else { doom_fail("format", *format); }
        }
        while (*text && n < size - 1) { to[n++] = *text++; }
    }
    va_end(args);
    to[n] = 0;
    return n;
}

/* The screen is round: the last row above it and the first below it, for each column of the view. */
const signed char doom_round_top[160] = {
    46, 44, 41, 39, 36, 35, 33, 32, 30, 29, 27, 26, 25, 24, 23, 22, 21, 20, 19, 18,
    17, 17, 16, 15, 14, 14, 13, 13, 12, 11, 11, 10, 9, 9, 8, 8, 7, 7, 7, 6,
    6, 5, 5, 5, 4, 4, 3, 3, 3, 3, 2, 2, 2, 1, 1, 1, 1, 1, 0, 0,
    0, 0, 0, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 0, 0, 0,
    0, 0, 1, 1, 1, 1, 1, 2, 2, 2, 3, 3, 3, 3, 4, 4, 5, 5, 5, 6,
    6, 7, 7, 7, 8, 8, 9, 9, 10, 11, 11, 12, 13, 13, 14, 14, 15, 16, 17, 17,
    18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 29, 30, 32, 33, 35, 36, 39, 41, 44, 46,
};
const signed char doom_round_end[160] = {
    73, 75, 78, 80, 83, 84, 86, 87, 89, 90, 92, 93, 94, 95, 96, 97, 98, 99, 100, 101,
    102, 102, 103, 104, 105, 105, 106, 106, 107, 108, 108, 109, 110, 110, 111, 111, 112, 112, 112, 113,
    113, 114, 114, 114, 115, 115, 116, 116, 116, 116, 117, 117, 117, 118, 118, 118, 118, 118, 119, 119,
    119, 119, 119, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120,
    120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 119, 119, 119,
    119, 119, 118, 118, 118, 118, 118, 117, 117, 117, 116, 116, 116, 116, 115, 115, 114, 114, 114, 113,
    113, 112, 112, 112, 111, 111, 110, 110, 109, 108, 108, 107, 106, 106, 105, 105, 104, 103, 102, 102,
    101, 100, 99, 98, 97, 96, 95, 94, 93, 92, 90, 89, 87, 86, 84, 83, 80, 78, 75, 73,
};

void doom_run(void *room, void *screen, void *view, void *tables)
{
    uint8_t *at = room;
    doom_screen = screen;
    doom_view = view;
    memset(view, 0, DOOM_VIEW);
    memset(at, 0, DOOM_ROOM);
    doom_low = (unsigned)at - 64;
    doom_pool = at;
    doom_globals = (globals_t *)(at + DOOM_POOL);
    doom_openings = (short *)(at + DOOM_ROOM - 2560);
    Z_Init();
    InitGlobals();
    memset(tables, 0, DOOM_TABLES);
    _g->drawsegs = tables;
    _g->vissprites = (vissprite_t *)(_g->drawsegs + MAXDRAWSEGS);
    D_DoomMain();
    doom_fail("ended", 0);
}

unsigned int I_GetTimeDeciMicrosecs(void) { return doom_us() * 10; }

unsigned int I_GetTime(void)
{
    static uint32_t from;
    static uint8_t set;
    uint32_t now = doom_ms();
    if (!set) { set = 1; from = now; }
    return (unsigned)((uint64_t)(now - from) * TICRATE / 1000);
}

void I_Init(void) { }

/* How the pin is doing, always on screen while this is being tested: memory left, seconds
 * played, and how often the speaker and the music had to be started again. */
static void tell_again(char *text) { _g->player.message = text; }

static void tell(void)
{
    static char text[32];
    static int second = -1;
    if (_g->gamestate != GS_LEVEL || !doom_memory()) { return; }
    if (_g->gametic / TICRATE != second) {
        second = _g->gametic / TICRATE;
        static int turn;
        int sound = (int)doom_sound_restarts(), music = (int)doom_music_restarts();
        unsigned value = 0;
        unsigned char letter = 0;
        if (sound && second % 3 == 0) { /* three seconds for each thing to say */
            letter = turn ? doom_sound_story(turn - 1, &value) : 0;
            turn = turn && !letter ? 0 : turn + 1;
        } else if (sound) { return tell_again(text); }
        if (letter) {
            text[0] = (char)letter;
            text[1] = ' ';
            for (int i = 0; i < 8; i++) { text[2 + i] = "0123456789ABCDEF"[value >> (28 - 4 * i) & 15]; }
            text[10] = 0;
        } else {
            snprintf(text, sizeof(text), sound ? "%d K %d SOUND %d" : music ? "%d K %d MUSIC %d" : "%d K  %d SEC",
                     (int)(doom_memory() / 1024), second, sound ? sound : music);
        }
    }
    _g->player.message = text;
}

void I_StartTic(void)
{
    static const struct { uint16_t bit; uint8_t key; } keys[] = {
        { DOOM_KEY_FIRE, KEYD_FIRE }, { DOOM_KEY_USE, KEYD_USE }, { DOOM_KEY_NEXT, KEYD_CHGW },
        { DOOM_KEY_LAST, KEYD_CHGWDOWN }, { DOOM_KEY_UP, KEYD_UP }, { DOOM_KEY_DOWN, KEYD_DOWN },
        { DOOM_KEY_LEFT, KEYD_LEFT }, { DOOM_KEY_RIGHT, KEYD_RIGHT }, { DOOM_KEY_MENU, KEYD_MENU },
        { DOOM_KEY_MAP, KEYD_MAP1 } };
    static uint16_t was;
    int now = doom_pad(&doom_ahead, &doom_aside, &doom_turn);
    doom_runs = (now & DOOM_KEY_RUN) != 0;
    if (_g->menuactive || _g->gamestate != GS_LEVEL) {      /* the stick moves around menus */
        if (doom_ahead > 128) { now |= DOOM_KEY_UP; }
        if (doom_ahead < -128) { now |= DOOM_KEY_DOWN; }
        if (doom_aside > 128) { now |= DOOM_KEY_RIGHT; }
        if (doom_aside < -128) { now |= DOOM_KEY_LEFT; }
        doom_ahead = doom_aside = doom_turn = 0;
    }
    if (_g->gametic < 3) { return; }            /* the engine drops keys this early */
    tell();
    for (unsigned i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
        if ((now ^ was) & keys[i].bit) {
            event_t ev = { 0 };
            ev.type = now & keys[i].bit ? ev_keydown : ev_keyup;
            ev.data1 = keys[i].key;
            D_PostEvent(&ev);
        }
    }
    was = (uint16_t)now;
}

/* ---- Sound: up to eight at once, 11025 samples a second, made as they are needed. */

void initPwmAudio(void) { started = 1; }
void updateSound(void) { }
void muteSound(void) { memset(soundChannels, 0, sizeof(soundChannels)); }

void I_InitMusic(void) { }
void I_PauseSong(int handle) { }                /* doom_sample() sees mus_paused for itself */
void I_ResumeSong(int handle) { }
void I_StopSong(int handle) { doom_music_play(NULL, 0, 0); }
void I_SetMusicVolume(int volume)
{
    static int8_t was = -1;
    doom_music_volume(volume);
    if (was >= 0 && was != volume) { doom_sound_again(); }      /* a way out if it ever falls silent */
    was = (int8_t)volume;
}

void I_PlaySong(int handle, int looping)
{
    char name[9] = "D_E1M1";
    if (handle >= mus_e1m1 && handle <= mus_e1m9) { name[5] = (char)('1' + handle - mus_e1m1); }
    else if (handle == mus_inter) { strcpy(name, "D_INTER"); }
    else if (handle == mus_intro || handle == mus_introa) { strcpy(name, "D_INTRO"); }
    else if (handle == mus_victor) { strcpy(name, "D_VICTOR"); }
    else { return; }
    int lump = W_CheckNumForName(name);
    if (lump < 0) { return; }                   /* silence is fine too */
    const wadinfo_t *head = (const wadinfo_t *)WAD_ADDRESS;
    const filelump_t *entry = (const filelump_t *)(WAD_ADDRESS + head->infotableofs) + lump;
    doom_music_play((const uint8_t *)WAD_ADDRESS + entry->filepos, entry->size, looping);
}

/* Effects have 11025 samples a second and music has 22050; what comes out has 44100. */
static int effects(void)
{
    static int last, next;
    static uint8_t part;
    if (part++ & 3) { return last += (next - last) / 4; }
    int sum = 0;
    for (int i = 0; i < MAX_CHANNELS; i++) {
        soundChannel_t *c = &soundChannels[i];
        int id = c->sfxIdx, volume = c->volume;
        if (!id || !volume || id >= NUMSFX) { continue; }
        int lump = (int)p_wad_immutable_flash_data->soundLumps[id];
        const wadinfo_t *head = (const wadinfo_t *)WAD_ADDRESS;
        if (lump < 0 || lump >= head->numlumps) { continue; }
        const filelump_t *entry = (const filelump_t *)(WAD_ADDRESS + head->infotableofs) + lump;
        if (c->offset + 8 >= entry->size) {
            c->sfxIdx = 0;
            continue;
        }
        sum += (((const uint8_t *)WAD_ADDRESS)[entry->filepos + 8 + c->offset] - 128) * volume;
        c->offset++;
    }
    next = sum > 30000 ? 30000 : sum < -30000 ? -30000 : sum;    /* one sound uses half of it */
    return last;
}

int doom_sample(void)
{
    static int now, then;
    static uint8_t part;
    if (!started) { return 0; }
    int music = now;
    if (part++ & 1) {
        then = now;
        now = _g->mus_paused || !_g->snd_MusicVolume ? 0 : doom_music_next();
        music = (then + now) / 2;
    }
    int sum = effects() + music;
    return sum > 32000 ? 32000 : sum < -32000 ? -32000 : sum;
}
