/* Runs the pin's Doom sources on a PC, at the pin's own addresses. */
#define _GNU_SOURCE
#include <sys/mman.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdlib.h>
#include <ucontext.h>
#include <time.h>
#undef printf
extern int printf(const char *, ...);
#include "doomstat.h"
#include "d_main.h"
#include "global_data.h"
#include "w_wad.h"
#include "z_zone.h"
#include "p_mobj.h"
#include "tables.h"
#include "r_main.h"
#include "doom_api.h"
#include "g_game.h"
extern int host_printf(const char *, ...) __asm__("printf");
extern void *host_fopen(const char *, const char *) __asm__("fopen");
extern int host_fprintf(void *, const char *, ...) __asm__("fprintf");
extern unsigned host_fwrite(const void *, unsigned, unsigned, void *) __asm__("fwrite");
extern int host_fclose(void *) __asm__("fclose");
extern int host_sprintf(char *, const char *, ...) __asm__("sprintf");
extern int host_dp(int, const char *, ...) __asm__("dprintf");
doom_note_t doom_note;
#define P(...) host_dp(1, __VA_ARGS__)
unsigned char room[DOOM_ROOM + 64] __attribute__((section(".room")));
static struct timespec t0;
static int gsw, exits; static unsigned clk = 2000; static int frames, maxf = 2000, god, dump, maxkills, peak, map0, ends; static unsigned char *shot;
static unsigned char bigview[DOOM_VIEW], tables[DOOM_TABLES] __attribute__((aligned(4))); static unsigned char bigscreen[DOOM_SCREEN] __attribute__((section(".dchbss"))); static const char *outname; static unsigned char *stk;
extern uint32_t currentImmutableFlashOffset, currentLevelFlashOffset;
unsigned doom_ms(void) { clk += 7; return clk / 1000; }
void doom_loading(const char *step) { }
void doom_rest(void) { clk += 10000; }
unsigned doom_us(void) { return clk; }
void doom_stopped(const char *why, int n) { P("STOPPED %s %d (0x%x) frame %d\n", why, n, n, frames); _exit(1); }
static void save(const char *n) { void *f = host_fopen(n, "wb"); host_fprintf(f, "P6 160 128 255\n"); host_fwrite(shot, 1, 160 * 128 * 3, f); host_fclose(f); }
unsigned doom_sound_restarts(void) { return 0; }
unsigned doom_memory(void) { return 0; }
void doom_sound_again(void) { }
unsigned char doom_sound_story(int i, unsigned *value) { *value = 0x12ABCDEF + i; return i > 2 ? 0 : i ? (unsigned char)(68 + i) : 49; }
extern int host_show(const unsigned char *rows, const unsigned short *colors, int first, int last, int playing) __attribute__((weak));
void doom_show(const unsigned char *rows, const unsigned short *colors, int first, int last, int playing);
static unsigned char round_shot[240 * 240 * 3];
void doom_show_view(const unsigned char *view, const unsigned char *bar, const unsigned short *colors)
{
    for (int y = 0; y < 240; y++) for (int x = 0; x < 240; x++) {
        unsigned c = colors[view[y / 2 * 160 + x * 2 / 3]]; if (y >= 172 && y < 204 && x >= 40 && x < 200) { c = colors[bar[(y - 172) * 160 + x - 40]]; }
        if ((x - 119.5) * (x - 119.5) + (y - 119.5) * (y - 119.5) > 14400) { c = 0x39e7; }
        unsigned char *p = round_shot + (y * 240 + x) * 3; p[0] = (c >> 11) << 3; p[1] = (c >> 5 & 63) << 2; p[2] = (c & 31) << 3; }
    static unsigned char z[160 * 96]; doom_show(z, colors, 0, 95, 1); doom_show(bar, colors, 96, 127, 1);
    if (outname && !dump && (getenv("EV") ? frames % atoi(getenv("EV")) == 0 : frames % (maxf / 6) == 0)) { char n[80]; host_sprintf(n, "%sv%06d.ppm", outname, frames); void *f = host_fopen(n, "wb"); host_fprintf(f, "P6 240 240 255\n"); host_fwrite(round_shot, 1, sizeof(round_shot), f); host_fclose(f); }
}
void doom_show(const unsigned char *rows, const unsigned short *colors, int first, int last, int playing)
{
    if (host_show) { host_show(rows, colors, first, last, playing); }
    for (int y = first; y <= last; y++) for (int x = 0; x < 160; x++) {
        unsigned c = colors[rows[(y - first) * 160 + x]]; unsigned char *p = shot + (y * 160 + x) * 3;
        p[0] = (c >> 11) << 3; p[1] = (c >> 5 & 63) << 2; p[2] = (c & 31) << 3; }
    if (last < 127) { return; }
    if (getenv("TR")) { P("frame %d: %u entries\n", frames, DOOM_NOTE->count); }
    if (!frames && getenv("T0")) { struct timespec b; clock_gettime(1, &b); extern int dm_lumpByNameRequest; P("first frame after %ld us\n", (b.tv_sec-t0.tv_sec)*1000000L+(b.tv_nsec-t0.tv_nsec)/1000); }
    frames++; DOOM_NOTE->frames++; clk += 30000;
    int s = 0; for (int i = 0; i < 1323; i++) { int v = abs(doom_sample()); if (v > s) { s = v; } } if (s > peak) { peak = s; }
    if (_g->player.killcount > maxkills) { maxkills = _g->player.killcount; }
    if (_g->gamemap != map0) { map0 = _g->gamemap; ends++; }
    if (outname && !dump && (frames == 40 || frames % (maxf / 6) == 0)) { char n[80]; host_sprintf(n, "%s%06d.ppm", outname, frames); save(n); }
    if (god > 1 && frames % 2500 == 0 && _g->gamestate == GS_LEVEL) { G_ExitLevel(); }
    if (_g->gamestate == GS_INTERMISSION && gsw != GS_INTERMISSION) { exits++; } gsw = _g->gamestate;
    if (frames < maxf) { return; }
    { int i = 0; while (stk && stk[i] == 0xA5) { i++; } P("stack %d, exits %d; ", 65536 - i, exits); }
    P("END %d frames, map %d, kills %d, maps seen %d, sound peak %d, cache %u + %u\n", frames, _g->gamemap, maxkills, ends, peak, currentImmutableFlashOffset, currentLevelFlashOffset);
    if (dump) {
        void *f = host_fopen(outname, "wb"); host_fwrite((void *)DOOM_CACHE, 1, DOOM_CACHE_SIZE, f); host_fclose(f);
#ifdef DOOM_MAKE
        f = host_fopen("tables.bin", "wb"); host_fwrite(finesine, 1, 40960, f); host_fwrite(finetangent, 1, 16384, f); host_fwrite(tantoangle, 1, 8196, f); host_fwrite(viewangletox, 1, 8192, f); host_fclose(f);
#endif
    }
    _exit(0);
}
extern int doom_script(int frame) __attribute__((weak));
int doom_pad(int *ahead, int *aside, int *turn)
{
    *ahead = *aside = *turn = 0; int k = 0;
    if (_g->gamestate != GS_LEVEL || _g->menuactive) { return frames / 8 & 1 ? DOOM_KEY_USE | DOOM_KEY_FIRE : 0; }
    mobj_t *me = _g->player.mo; if (!me) { return 0; }
    if (_g->player.playerstate == PST_DEAD) { return frames & 8 ? DOOM_KEY_USE : 0; }
    if (god) { _g->player.cheats |= CF_GODMODE; }
    if (rand() % 900 == 0) { return DOOM_KEY_MENU; }
    if (rand() % 900 == 0) { k |= DOOM_KEY_MAP; }
    if (rand() % 300 == 0) { k |= DOOM_KEY_NEXT; }
    if (rand() % 3) { k |= DOOM_KEY_RUN; }
    mobj_t *best = 0; fixed_t bd = 1500 << 16;
    for (thinker_t *t = getThinkerNext(&thinkercap); t != &thinkercap; t = getThinkerNext(t)) {
        if (t->function != P_MobjThinker) { continue; }
        mobj_t *m = (mobj_t *)t;
        if ((m->flags & MF_COUNTKILL) && m->health > 0) { fixed_t d = P_AproxDistance(m->x - me->x, m->y - me->y); if (d < bd && P_CheckSight(me, m)) { bd = d; best = m; } } }
    if (best) { int a = (int)(R_PointToAngle2(me->x, me->y, best->x, best->y) - me->angle);
        *turn = a > 0x2000000 ? -150 : a < -0x2000000 ? 150 : 0; if (abs(a) < 0x6000000) { k |= DOOM_KEY_FIRE; } if (rand() % 3 == 0) { *ahead = 256; } *aside = rand() % 2 ? 200 : 0; return k; }
    static int turn1, dir; static fixed_t lx, ly;
    if (frames % 16 == 0) { if (P_AproxDistance(me->x - lx, me->y - ly) < (20 << 16)) { turn1 = 6 + rand() % 20; dir = rand() & 1; } lx = me->x; ly = me->y; }
    if (turn1 > 0) { turn1--; *turn = dir ? -256 : 256; } else { *ahead = 256; if (rand() % 60 == 0) { turn1 = rand() % 8; dir = rand() & 1; } }
    if (frames % 10 == 0) { k |= DOOM_KEY_USE; }
    return k;
}
int main(int c, char **v)
{   /* image, frames, god, seed, out, dump */
    shot = mmap(0, 65536, 3, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    clock_gettime(1, &t0); maxf = atoi(v[2]); god = atoi(v[3]); srand(atoi(v[4])); outname = c > 5 && v[5][0] ? v[5] : 0; dump = c > 6;
    int f = open(v[1], O_RDONLY), n = lseek(f, 0, 2);
    char *at = mmap((void *)DOOM_BASE, 0x120000, 3, MAP_FIXED | MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (at == MAP_FAILED || pread(f, at, n, 0) != n) { P("no image\n"); return 1; }
    for (char *p = at + n; p < at + 0x120000; p++) { *p = -1; }
#ifndef DOOM_MAKE
    mprotect(at, 0x120000, PROT_READ);
#endif
    /* on a painted stack, to see how deep it goes */
    static unsigned char *st; st = mmap(0, 65536, 3, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); stk = st;
    for (int i = 0; i < 65536; i++) { st[i] = 0xA5; }
    static ucontext_t a, b; getcontext(&b); b.uc_stack.ss_sp = st; b.uc_stack.ss_size = 65536; b.uc_link = 0;
    makecontext(&b, (void (*)(void))doom_run, 4, room, bigscreen, bigview, tables); swapcontext(&a, &b);
}
