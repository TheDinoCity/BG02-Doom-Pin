/* Games for the BG02 custom firmware. Included once, by lvgl_main.c.
 *
 * Holds the Games menu, Breakout, Snake and the Controller screen. Pong is in badge_pong.h,
 * Maze in badge_maze.h, sound in badge_sound.h and the controller's Bluetooth side in
 * badge_pad.h.
 * Breakout and Snake share one screen and paint themselves, because an LVGL object for
 * every brick or cell would use up the small memory pool. */
#ifndef BADGE_GAMES_H
#define BADGE_GAMES_H

#include "badge_pad_api.h"

#define g_pad g_badge_pad               /* buttons held on the controller */
static u8 g_pad_old;                    /* the same, one step earlier */

static void games_open_cb(lv_event_t *e);
#include "badge_sound.h"
#include "badge_pong.h"

#define GAME_PAUSE_MS 800

typedef struct {
    const char *title, *hint;
    void (*start)(void);
    void (*step)(int32_t ms);
    void (*touch)(int32_t x, int32_t y, int pressed);
    void (*paint)(void);
    u8 uses_b;                          /* B does not leave this game */
} game_t;

enum { GAME_READY, GAME_PLAYING, GAME_OVER };

#if BADGE_DOOM
#define GAMES_ITEMS 9
#else
#define GAMES_ITEMS 8
#endif
static lv_obj_t *g_games_scr, *g_games_btns[GAMES_ITEMS], *g_sound_lbl;
static lv_obj_t *g_pad_scr, *g_pad_status, *g_pad_held, *g_pad_info, *g_pad_field, *g_pad_keytgt;
static u8 g_pad_seen[16];               /* the report that the Controller screen shows */
static lv_timer_t *g_pad_timer;
static lv_obj_t *g_game_scr, *g_game_field, *g_game_score_lbl, *g_game_title, *g_game_hint;
static lv_obj_t *g_game_keytgt;
static lv_timer_t *g_game_timer;
static const game_t *g_game;
static int g_game_state, g_game_score;
static uint32_t g_game_last_ms, g_game_state_ms;

/* ---- Painting ------------------------------------------------------------------ */

/* LVGL 8.2 changed how things are painted. Support both ways. */
#if LVGL_VERSION_MINOR >= 2
static lv_draw_ctx_t *g_paint;
#define PAINT_BEGIN(e)      (g_paint = lv_event_get_draw_ctx(e))
#define PAINT_CLIP()        (g_paint->clip_area)
#define PAINT_RECT(area, d) lv_draw_rect(g_paint, d, area)
#else
static const lv_area_t *g_paint;
#define PAINT_BEGIN(e)      (g_paint = lv_event_get_clip_area(e))
#define PAINT_CLIP()        (g_paint)
#define PAINT_RECT(area, d) lv_draw_rect(area, g_paint, d)
#endif

static void game_rect(int x, int y, int w, int h, uint32_t color, int radius)
{
    const lv_area_t *clip = PAINT_CLIP();
    lv_area_t a = { x, y, x + w - 1, y + h - 1 };
    if (a.x1 > clip->x2 || a.x2 < clip->x1 || a.y1 > clip->y2 || a.y2 < clip->y1) { return; }
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = lv_color_hex(color);
    d.radius = radius;
    PAINT_RECT(&a, &d);
}

static void game_repaint(int x, int y, int w, int h)
{
    lv_area_t a = { x, y, x + w - 1, y + h - 1 };
    lv_obj_invalidate_area(g_game_field, &a);
}

static void game_paint_cb(lv_event_t *e)
{
    PAINT_BEGIN(e);
    if (g_game) { g_game->paint(); }
}

/* ---- Shared by Breakout and Snake ---------------------------------------------- */

static void game_text(const char *title, const char *hint)
{
    lv_obj_t *text[] = { g_game_title, g_game_hint };
    lv_obj_t *play[] = { g_game_field, g_game_score_lbl };
    for (int i = 0; i < 2; i++) {
        if (title) {
            lv_obj_clear_flag(text[i], LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(play[i], LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(text[i], LV_OBJ_FLAG_HIDDEN);
            lv_obj_clear_flag(play[i], LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (title) {
        lv_label_set_text(g_game_title, title);
        lv_label_set_text(g_game_hint, hint);
    }
}

static void game_over(const char *title, int *best)
{
    char hint[64];
    if (g_game_score > *best) { *best = g_game_score; }
    lv_snprintf(hint, sizeof(hint), "score %d   best %d\ntap to play again\nbutton 1 = back",
                g_game_score, *best);
    game_text(title, hint);
    g_game_state = GAME_OVER;
    g_game_state_ms = lv_tick_get();
}

static void game_play(void)
{
    g_game_score = 0;
    g_pong.seed ^= lv_tick_get();       /* one random number source for all games */
    g_game->start();
    game_text(NULL, NULL);
    g_game_state = GAME_PLAYING;
}

/* Wait a moment after a lost game, or the last swipe would start a new one. */
static int game_may_start(void)
{
    return g_game_state == GAME_READY
           || (g_game_state == GAME_OVER && lv_tick_elaps(g_game_state_ms) >= GAME_PAUSE_MS);
}

static void game_tick(lv_timer_t *timer)
{
    /* The lock, charging and warning screens can take over at any time. */
    if (lv_scr_act() != g_game_scr) {
        lv_timer_pause(timer);
        return;
    }
    int32_t ms = pong_clamp((int32_t)lv_tick_elaps(g_game_last_ms), 0, 40);
    g_game_last_ms = lv_tick_get();
    u8 pad = g_pad;
    if ((pad & ~g_pad_old & XPAD_B) && !(g_game->uses_b && g_game_state == GAME_PLAYING)) {
        games_open_cb(NULL);
        return;
    }
    if ((pad & ~g_pad_old & XPAD_A) && game_may_start()) { game_play(); }
    if (g_game_state == GAME_PLAYING) { g_game->step(ms); }
    g_pad_old = pad;
}

static void game_touch_cb(lv_event_t *e)
{
    lv_indev_t *indev = lv_indev_get_act();
    if (!indev || lv_indev_get_type(indev) != LV_INDEV_TYPE_POINTER || !g_game) { return; }
    lv_point_t p;
    lv_indev_get_point(indev, &p);
    int pressed = lv_event_get_code(e) == LV_EVENT_PRESSED;
    if (pressed && game_may_start()) { game_play(); }
    g_game->touch(p.x, p.y, pressed);
}

/* ---- Breakout ------------------------------------------------------------------ */

#define BRK_LEFT    44                  /* play area, inside the round panel */
#define BRK_RIGHT   196
#define BRK_TOP     38
#define BRK_COLS    8
#define BRK_ROWS    5
#define BRK_W       19
#define BRK_H       10
#define BRK_WALL_Y  52                  /* top of the bricks */
#define BRK_PAD_Y   200
#define BRK_PAD_W   38
#define BRK_PAD_H   7
#define BRK_BALL    8
#define BRK_SPEED   150                 /* pixels per second */
#define BRK_FASTEST 270
#define BRK_LIVES   3

static struct {
    u8 rows[BRK_ROWS];                  /* one bit for each brick */
    int lives, level, hits, waiting;
    int32_t x, y, dx, dy, pad_x;        /* 1/1000 px; direction is in 1/256 */
    int32_t shown_x;                    /* paddle as painted; a touch can move pad_x any time */
} g_brk;
static int g_brk_best;

static void brk_score(void)
{
    lv_label_set_text_fmt(g_game_score_lbl, "%d   x%d", g_game_score, g_brk.lives);
}

static void brk_fill(void)
{
    memset(g_brk.rows, 0xFF, sizeof(g_brk.rows));
    g_brk.hits = 0;
}

static void brk_serve(void)
{
    g_brk.waiting = GAME_PAUSE_MS;
    g_brk.dx = pong_random(110);
    g_brk.dy = -230;
}

static void brk_start(void)
{
    g_brk.lives = BRK_LIVES;
    g_brk.level = 0;
    g_brk.pad_x = g_brk.shown_x = (BRK_LEFT + BRK_RIGHT) * 500;
    g_brk.x = g_brk.pad_x;
    g_brk.y = BRK_PAD_Y * 1000 - BRK_BALL * 500;
    brk_fill();
    brk_serve();
    brk_score();
}

static void brk_touch(int32_t x, int32_t y, int pressed)
{
    (void)y;
    (void)pressed;
    g_brk.pad_x = pong_clamp(x, BRK_LEFT + BRK_PAD_W / 2, BRK_RIGHT - BRK_PAD_W / 2) * 1000;
}

/* Remove one brick under the ball. Returns 1 if there was one. */
static int brk_hit(void)
{
    int x = g_brk.x / 1000 - BRK_BALL / 2 - BRK_LEFT, y = g_brk.y / 1000 - BRK_BALL / 2 - BRK_WALL_Y;
    if (y + BRK_BALL <= 0 || y >= BRK_ROWS * BRK_H) { return 0; }
    int left = pong_clamp(x, 0, BRK_COLS * BRK_W - 1) / BRK_W;
    int right = pong_clamp(x + BRK_BALL - 1, 0, BRK_COLS * BRK_W - 1) / BRK_W;
    int top = pong_clamp(y, 0, BRK_ROWS * BRK_H - 1) / BRK_H;
    int low = pong_clamp(y + BRK_BALL - 1, 0, BRK_ROWS * BRK_H - 1) / BRK_H;
    for (int r = low; r >= top; r--) {
        for (int c = left; c <= right; c++) {
            if (!(g_brk.rows[r] & (1 << c))) { continue; }
            g_brk.rows[r] &= ~(1 << c);
            g_brk.hits++;
            g_game_score += 10 * (BRK_ROWS - r);
            snd_play(SND_BRICK);
            game_repaint(BRK_LEFT + c * BRK_W, BRK_WALL_Y + r * BRK_H, BRK_W, BRK_H);
            brk_score();
            return 1;
        }
    }
    return 0;
}

/* Off the paddle: the further from its middle, the flatter the angle. */
static void brk_bounce(void)
{
    static const u8 across[] = { 20, 70, 120, 165, 200, 222 };      /* sine, 1/256 */
    static const u8 up[] = { 255, 246, 226, 196, 160, 128 };        /* cosine */
    int32_t off = (g_brk.x - g_brk.pad_x) / 1000;
    int i = pong_clamp(LV_ABS(off) / 4, 0, 5);
    g_brk.dx = off < 0 ? -across[i] : across[i];
    g_brk.dy = -up[i];
}

static void brk_move(int32_t dist)
{
    const int32_t half = BRK_BALL * 500;
    g_brk.x += g_brk.dx * dist / 256;
    if (g_brk.x < BRK_LEFT * 1000 + half || g_brk.x > BRK_RIGHT * 1000 - half) {
        g_brk.x = pong_clamp(g_brk.x, BRK_LEFT * 1000 + half, BRK_RIGHT * 1000 - half);
        g_brk.dx = -g_brk.dx;
    } else if (brk_hit()) {
        g_brk.x -= g_brk.dx * dist / 256;
        g_brk.dx = -g_brk.dx;
    }
    g_brk.y += g_brk.dy * dist / 256;
    if (g_brk.y < BRK_TOP * 1000 + half) {
        g_brk.y = BRK_TOP * 1000 + half;
        g_brk.dy = -g_brk.dy;
    } else if (brk_hit()) {
        g_brk.y -= g_brk.dy * dist / 256;
        g_brk.dy = -g_brk.dy;
    }
    if (g_brk.dy > 0 && g_brk.y + half >= BRK_PAD_Y * 1000
            && g_brk.y + half < (BRK_PAD_Y + BRK_PAD_H) * 1000
            && LV_ABS(g_brk.x - g_brk.pad_x) <= (BRK_PAD_W + BRK_BALL) * 500) {
        g_brk.y = BRK_PAD_Y * 1000 - half;
        brk_bounce();
        snd_play(SND_BLIP);
    }
}

static void brk_show(void)
{
    game_repaint(g_brk.x / 1000 - BRK_BALL / 2, g_brk.y / 1000 - BRK_BALL / 2, BRK_BALL, BRK_BALL);
}

static void brk_step(int32_t ms)
{
    brk_show();
    if (g_pad & (XPAD_LEFT | XPAD_RIGHT)) {
        int32_t move = (g_pad & XPAD_LEFT ? -220 : 220) * ms;
        g_brk.pad_x = pong_clamp(g_brk.pad_x + move, (BRK_LEFT + BRK_PAD_W / 2) * 1000,
                                 (BRK_RIGHT - BRK_PAD_W / 2) * 1000);
    }
    if (g_brk.waiting > 0) {            /* the ball rides on the paddle, then takes off */
        g_brk.waiting -= ms;
        g_brk.x = g_brk.pad_x;
        g_brk.y = BRK_PAD_Y * 1000 - BRK_BALL * 500;
    } else {
        int32_t speed = BRK_SPEED + 15 * g_brk.level + 2 * g_brk.hits;
        int32_t dist = pong_clamp(speed, 0, BRK_FASTEST) * ms;
        for (; dist > 0; dist -= 3000) { brk_move(LV_MIN(dist, 3000)); }
    }
    brk_show();
    if (g_brk.pad_x != g_brk.shown_x) {
        game_repaint(g_brk.shown_x / 1000 - BRK_PAD_W / 2, BRK_PAD_Y, BRK_PAD_W, BRK_PAD_H);
        game_repaint(g_brk.pad_x / 1000 - BRK_PAD_W / 2, BRK_PAD_Y, BRK_PAD_W, BRK_PAD_H);
        g_brk.shown_x = g_brk.pad_x;
    }
    if (g_brk.hits == BRK_ROWS * BRK_COLS) {
        g_brk.level++;
        snd_play(SND_NEXT);
        brk_fill();
        brk_serve();
        lv_obj_invalidate(g_game_field);
    } else if (g_brk.y > (BRK_PAD_Y + 18) * 1000) {
        g_brk.lives--;
        snd_play(g_brk.lives ? SND_HURT : SND_LOSE);
        brk_score();
        if (g_brk.lives) { brk_serve(); }
        else { game_over("GAME\nOVER", &g_brk_best); }
    }
}

static void brk_paint(void)
{
    static const uint32_t colors[BRK_ROWS] = { 0xFF5050, 0xFF9A33, 0xFFD000, 0x50D060, 0x33C0FF };
    int width = BRK_RIGHT - BRK_LEFT, height = BRK_PAD_Y + BRK_PAD_H - BRK_TOP;
    game_rect(BRK_LEFT - 2, BRK_TOP - 2, width + 4, 2, 0x404040, 0);
    game_rect(BRK_LEFT - 2, BRK_TOP, 2, height, 0x404040, 0);
    game_rect(BRK_RIGHT, BRK_TOP, 2, height, 0x404040, 0);
    for (int r = 0; r < BRK_ROWS; r++) {
        for (int c = 0; c < BRK_COLS; c++) {
            if (g_brk.rows[r] & (1 << c)) {
                game_rect(BRK_LEFT + c * BRK_W + 1, BRK_WALL_Y + r * BRK_H + 1,
                          BRK_W - 2, BRK_H - 2, colors[r], 0);
            }
        }
    }
    game_rect(g_brk.shown_x / 1000 - BRK_PAD_W / 2, BRK_PAD_Y, BRK_PAD_W, BRK_PAD_H, 0xFFFFFF, 3);
    game_rect(g_brk.x / 1000 - BRK_BALL / 2, g_brk.y / 1000 - BRK_BALL / 2,
              BRK_BALL, BRK_BALL, 0xFFFFFF, BRK_BALL / 2);
}

/* ---- Snake --------------------------------------------------------------------- */

#define SNK_N       15                  /* cells across and down */
#define SNK_CELL    11
#define SNK_ORIGIN  37                  /* the square just fits in the round panel */
#define SNK_CELLS   (SNK_N * SNK_N)
#define SNK_SLOWEST 230                 /* ms per move */
#define SNK_FASTEST 95
#define SNK_SWIPE   14                  /* pixels */

static struct {
    u8 body[SNK_CELLS];                 /* ring of cell numbers; head is the newest */
    int head, len, food;
    u8 dir, turns[2], queued;           /* directions are XPAD_ values */
    int32_t wait, touch_x, touch_y;
} g_snk;
static int g_snk_best;

static int snk_cell(int back)           /* 0 = head */
{
    return g_snk.body[(g_snk.head - back + SNK_CELLS) % SNK_CELLS];
}

static int snk_covers(int cell, int len)
{
    for (int i = 0; i < len; i++) {
        if (snk_cell(i) == cell) { return 1; }
    }
    return 0;
}

static void snk_show(int cell)
{
    game_repaint(SNK_ORIGIN + cell % SNK_N * SNK_CELL, SNK_ORIGIN + cell / SNK_N * SNK_CELL,
                 SNK_CELL, SNK_CELL);
}

/* Put the food on a random free cell. */
static void snk_feed(void)
{
    int skip = pong_random(SNK_CELLS) + SNK_CELLS;
    skip %= SNK_CELLS - g_snk.len;
    for (int cell = 0; cell < SNK_CELLS; cell++) {
        if (!snk_covers(cell, g_snk.len) && skip-- == 0) {
            g_snk.food = cell;
            break;
        }
    }
    snk_show(g_snk.food);
}

static void snk_start(void)
{
    g_snk.len = 3;
    g_snk.head = 2;
    for (int i = 0; i < 3; i++) { g_snk.body[i] = SNK_N * (SNK_N / 2) + 3 + i; }
    g_snk.dir = XPAD_RIGHT;
    g_snk.queued = 0;
    g_snk.wait = GAME_PAUSE_MS;
    snk_feed();
    lv_label_set_text(g_game_score_lbl, "0");
}

/* Remember up to two turns, so a quick corner is not lost. */
static void snk_turn(u8 dir)
{
    u8 last = g_snk.queued ? g_snk.turns[g_snk.queued - 1] : g_snk.dir;
    u8 sideways = XPAD_LEFT | XPAD_RIGHT;
    if (g_snk.queued == 2 || !(last & sideways) == !(dir & sideways)) { return; }
    g_snk.turns[g_snk.queued++] = dir;
}

static void snk_touch(int32_t x, int32_t y, int pressed)
{
    int32_t dx = x - g_snk.touch_x, dy = y - g_snk.touch_y;
    if (!pressed) {
        if (LV_MAX(LV_ABS(dx), LV_ABS(dy)) < SNK_SWIPE) { return; }
        if (LV_ABS(dx) > LV_ABS(dy)) { snk_turn(dx < 0 ? XPAD_LEFT : XPAD_RIGHT); }
        else { snk_turn(dy < 0 ? XPAD_UP : XPAD_DOWN); }
    }
    g_snk.touch_x = x;                  /* one drag can hold several turns */
    g_snk.touch_y = y;
}

static void snk_step(int32_t ms)
{
    u8 now = g_pad & ~g_pad_old;
    for (u8 dir = XPAD_LEFT; dir <= XPAD_DOWN; dir <<= 1) {
        if (now & dir) { snk_turn(dir); }
    }
    g_snk.wait -= ms;
    if (g_snk.wait > 0) { return; }
    g_snk.wait += LV_MAX(SNK_SLOWEST - 4 * g_snk.len, SNK_FASTEST);

    if (g_snk.queued) {
        g_snk.dir = g_snk.turns[0];
        g_snk.turns[0] = g_snk.turns[1];
        g_snk.queued--;
    }
    int cell = snk_cell(0), x = cell % SNK_N, y = cell / SNK_N;
    x += (g_snk.dir == XPAD_RIGHT) - (g_snk.dir == XPAD_LEFT);
    y += (g_snk.dir == XPAD_DOWN) - (g_snk.dir == XPAD_UP);
    cell = y * SNK_N + x;
    int eats = cell == g_snk.food;
    /* The tail moves away in the same step, so its cell is free unless the snake grows. */
    if (x < 0 || y < 0 || x >= SNK_N || y >= SNK_N
            || snk_covers(cell, eats ? g_snk.len : g_snk.len - 1)) {
        snd_play(SND_LOSE);
        game_over("GAME\nOVER", &g_snk_best);
        return;
    }
    snk_show(snk_cell(0));
    snk_show(snk_cell(g_snk.len - 1));
    g_snk.head = (g_snk.head + 1) % SNK_CELLS;
    g_snk.body[g_snk.head] = cell;
    snk_show(cell);
    if (eats) {
        g_snk.len++;
        g_game_score++;
        snd_play(g_snk.len == SNK_CELLS ? SND_NEXT : SND_EAT);
        lv_label_set_text_fmt(g_game_score_lbl, "%d", g_game_score);
        if (g_snk.len == SNK_CELLS) { game_over("YOU WIN!", &g_snk_best); }
        else { snk_feed(); }
    }
}

static void snk_paint(void)
{
    int size = SNK_N * SNK_CELL, from = SNK_ORIGIN;
    game_rect(from - 1, from - 1, size + 2, size + 2, 0x505050, 0);
    game_rect(from, from, size, size, 0x101010, 0);
    game_rect(from + g_snk.food % SNK_N * SNK_CELL + 1, from + g_snk.food / SNK_N * SNK_CELL + 1,
              SNK_CELL - 2, SNK_CELL - 2, 0xFF5050, SNK_CELL / 2);
    for (int i = 0; i < g_snk.len; i++) {
        int cell = snk_cell(i);
        game_rect(from + cell % SNK_N * SNK_CELL, from + cell / SNK_N * SNK_CELL,
                  SNK_CELL - 1, SNK_CELL - 1, i ? 0x40C050 : 0xB0FF60, 2);
    }
}

#include "badge_screen.h"
#include "badge_maze.h"

/* ---- Screens ------------------------------------------------------------------- */

static const game_t g_breakout = { "BREAKOUT", "drag to move\ntap to start",
                                   brk_start, brk_step, brk_touch, brk_paint, 0 };
static const game_t g_snake = { "SNAKE", "swipe to turn\ntap to start",
                                snk_start, snk_step, snk_touch, snk_paint, 0 };
static const game_t g_maze = { "MAZE", "find the key,\nthen the portal\nY = map\nA or tap = start",
                               mz_start, mz_step, mz_touch, mz_paint, 1 };

static void game_open_cb(lv_event_t *e)
{
    g_game = (const game_t *)lv_event_get_user_data(e);
    g_game_state = GAME_READY;
    g_game_last_ms = lv_tick_get();
    g_pad_old = g_pad;
    game_text(g_game->title, g_game->hint);
    lv_scr_load(g_game_scr);
    lv_timer_resume(g_game_timer);
    kp_set_one(g_game_keytgt);          /* button 1 = back */
}

/* Shows the Games menu, from the main menu or out of a game. */
static void games_open_cb(lv_event_t *e)
{
    (void)e;
    lv_timer_pause(g_game_timer);
    lv_timer_pause(g_pong_timer);
    g_pad_old = g_pad;
    lv_scr_load(g_games_scr);
    if (!g_kp_group) { return; }
    lv_group_remove_all_objs(g_kp_group);
    g_kp_single = 0;
    int first = BADGE_DOOM ? 8 : 0;     /* Doom is at the top */
    for (int i = 0; i < GAMES_ITEMS; i++) { lv_group_add_obj(g_kp_group, g_games_btns[(first + i) % GAMES_ITEMS]); }
    lv_group_focus_obj(g_games_btns[first]);
}

/* ---- Controller ---------------------------------------------------------------- */

static void pad_off(void)
{
    if (!badge_pad_phase()) { return; }
    badge_pad_stop();
    lv_timer_pause(g_pad_timer);
    ble_off();
}

/* A stick as a dot in a ring: two bytes each for x and y, 0x8000 is the middle. */
static void pad_stick(int x, int y, const u8 *d, int pressed)
{
    game_rect(x - 24, y - 24, 49, 49, 0x404040, LV_RADIUS_CIRCLE);
    game_rect(x - 22, y - 22, 45, 45, 0x000000, LV_RADIUS_CIRCLE);
    game_rect(x - 6 + (d[1] - 128) / 8, y - 6 + (d[3] - 128) / 8, 13, 13,
              pressed ? 0xFFD000 : 0x60FF60, LV_RADIUS_CIRCLE);
}

/* A trigger as a bar that fills up: two bytes, 0 to 1023. */
static void pad_trigger(int x, const u8 *d)
{
    int fill = (d[0] | (d[1] & 3) << 8) * 48 / 1023;
    game_rect(x, 80, 48, 8, 0x404040, 2);
    if (fill) { game_rect(x, 80, fill, 8, 0x60FF60, 0); }
}

static void pad_paint_cb(lv_event_t *e)
{
    PAINT_BEGIN(e);
    if (badge_pad_phase() != XPAD_READY) { return; }
    pad_trigger(56, &g_pad_seen[8]);
    pad_trigger(136, &g_pad_seen[10]);
    pad_stick(80, 118, &g_pad_seen[0], g_pad_seen[14] & 0x20);
    pad_stick(160, 118, &g_pad_seen[4], g_pad_seen[14] & 0x40);
}

/* The names of everything held down, from the controller's own report. */
static void pad_names(const u8 *d, char *out, int size)
{
    static const struct { u8 at, bit; const char *name; } buttons[] = {
        { 13, 0x01, "A" }, { 13, 0x02, "B" }, { 13, 0x08, "X" }, { 13, 0x10, "Y" },
        { 13, 0x40, "LB" }, { 13, 0x80, "RB" }, { 14, 0x04, "SELECT" }, { 14, 0x08, "START" },
        { 14, 0x10, "XBOX" }, { 14, 0x20, "L STICK" }, { 14, 0x40, "R STICK" }, { 15, 0x01, "SHARE" } };
    static const char *const hat[] = { "", "UP ", "UP RIGHT ", "RIGHT ", "DOWN RIGHT ", "DOWN ",
                                       "DOWN LEFT ", "LEFT ", "UP LEFT " };
    int len = lv_snprintf(out, size, "%s%s%s", hat[d[12] <= 8 ? d[12] : 0],
                          d[8] | d[9] ? "LT " : "", d[10] | d[11] ? "RT " : "");
    for (u8 i = 0; i < sizeof(buttons) / sizeof(buttons[0]) && len < size - 10; i++) {
        if (d[buttons[i].at] & buttons[i].bit) {
            len += lv_snprintf(out + len, size - len, "%s ", buttons[i].name);
        }
    }
}

static void pad_label(lv_obj_t *label, const char *text)
{
    if (strcmp(lv_label_get_text(label), text)) { lv_label_set_text(label, text); }
}

static void pad_show(void)
{
    static const char *const text[] = {
        "off", "trying again...", "hold the pair button\nuntil the X blinks fast", "found it...",
        "connecting...", "pairing...", "finding buttons...", "press any button", "connected!" };
    static u8 was_ready;
    char buf[160];
    u8 raw[16], ready = badge_pad_phase() == XPAD_READY;
    badge_pad_raw(raw);
    pad_label(g_pad_status, text[badge_pad_phase()]);
    if (ready != was_ready || memcmp(raw, g_pad_seen, sizeof(raw))) {
        was_ready = ready;
        memcpy(g_pad_seen, raw, sizeof(raw));
        lv_obj_invalidate(g_pad_field);
    }
    buf[0] = 0;
    if (ready) { pad_names(raw, buf, sizeof(buf)); }
    pad_label(g_pad_held, buf);
    buf[0] = 0;
    if (!ready) { badge_pad_log(buf, sizeof(buf)); }
    pad_label(g_pad_info, buf);
}

/* Runs while the controller is in use: keeps the link going and moves around the menu. */
static void pad_tick(lv_timer_t *timer)
{
    (void)timer;
    badge_pad_service();
    u8 now = g_pad & ~g_pad_old;
    if (lv_scr_act() == g_pad_scr) {
        if (!badge_pad_busy()) { pad_show(); }
    } else if (lv_scr_act() == g_games_scr && g_kp_group) {
        g_pad_old = g_pad;
        if (now & XPAD_DOWN) { lv_group_focus_next(g_kp_group); }
        if (now & XPAD_UP) { lv_group_focus_prev(g_kp_group); }
        lv_obj_t *focus = lv_group_get_focused(g_kp_group);
        if ((now & XPAD_A) && focus) { lv_event_send(focus, LV_EVENT_SHORT_CLICKED, NULL); }
    }
}

static void pad_open_cb(lv_event_t *e)
{
    (void)e;
    if (!badge_pad_phase()) {
        extern void rcsp_bt_ble_adv_enable(u8 enable);
        if (badge_ble_battery_gate()) { return; }       /* it shows its own warning */
        ble_on();
        rcsp_bt_ble_adv_enable(0);      /* leave the radio free, as the scanner does */
        /* Or every lost link would start our own advertising again. Each time that takes
         * another of the radio's few slots, and the pin froze when none were left. */
        g_ble_want_on = 0;
        badge_pad_start();
        lv_timer_resume(g_pad_timer);
    }
    pad_show();
    lv_scr_load(g_pad_scr);
    kp_set_one(g_pad_keytgt);           /* button 1 = back */
}

/* Keep a working controller for the games; otherwise stop looking for one. */
static void pad_back_cb(lv_event_t *e)
{
    if (badge_pad_phase() != XPAD_READY) { pad_off(); }
    games_open_cb(e);
}

static void sound_cb(lv_event_t *e)
{
    (void)e;
    g_snd_off ^= 1;
    lv_label_set_text(g_sound_lbl, g_snd_failed ? "No sound" : g_snd_off ? "Sound: off" : "Sound: on");
    snd_play(SND_EAT);
}

static void games_back_cb(lv_event_t *e)
{
    (void)e;
    pad_off();
    lv_scr_load(g_menu_scr);
    kp_set_menu();
}

static lv_obj_t *game_screen(void)
{
    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
    return scr;
}

static lv_obj_t *game_label(lv_obj_t *scr, int y, uint32_t color, const lv_font_t *font)
{
    lv_obj_t *o = lv_label_create(scr);
    lv_obj_set_style_text_color(o, lv_color_hex(color), 0);
    lv_obj_set_style_text_align(o, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(o, font, 0);
    lv_label_set_text(o, "");
    lv_obj_align(o, LV_ALIGN_TOP_MID, 0, y);
    return o;
}

/* ---- Lock screen --------------------------------------------------------------- */

static void lock_paint_cb(lv_event_t *e)
{
    PAINT_BEGIN(e);
    static const uint32_t colors[] = { 0xFF4040, 0xFF9020, 0xFFD000, 0x40D060, 0x40A0FF };
    for (int row = 0; row < 5; row++) {
        int half = 2 + (row > 0) + (row > 2);           /* fits the round screen */
        for (int i = -half; i < half; i++) {
            if ((row * 7 + i * 5 + 40) % 9 == 0) { continue; }      /* bricks already hit */
            game_rect(120 + i * 25, 24 + row * 11, 23, 9, colors[row], 2);
        }
    }
    game_rect(146, 172, 8, 8, 0xFFFFFF, LV_RADIUS_CIRCLE);
    game_rect(94, 190, 52, 8, 0xFFFFFF, 4);
}

static void lock_draw(lv_obj_t *scr)
{
    lv_label_set_text(lv_obj_get_child(scr, 0), "swipe or press a button");
    lv_obj_align(lv_obj_get_child(scr, 0), LV_ALIGN_TOP_MID, 0, 140);
    lv_label_set_text(game_label(scr, 94, 0xFFFFFF, &lv_font_montserrat_36), "BG02");
    lv_obj_add_event_cb(scr, lock_paint_cb, LV_EVENT_DRAW_MAIN_END, NULL);
}

#include "badge_test.h"
#if BADGE_DOOM
#include "badge_doom.h"
#endif

#ifndef BADGE_FILLER
#define BADGE_FILLER 512
#endif
/* Does nothing. Some program sizes leave no room for a table at the end of the update file, and
 * then build.sh tries again with more of this. */
static const u8 g_filler[BADGE_FILLER] = { 1 };

static void games_build(void)
{
    (void)*(const volatile u8 *)&g_filler[lv_tick_get() % BADGE_FILLER];
    scr_init();
    static const char *const names[] = { "Maze", "Pong", "Breakout", "Snake", "Controller", "Test",
                                         "< Back", "Sound: on", "Doom" };
    pong_build();
    snd_init();

    g_games_scr = game_screen();
    lv_label_set_text(game_label(g_games_scr, 16, 0xFFFFFF, LV_FONT_DEFAULT), "GAMES");
    for (int i = 0; i < GAMES_ITEMS; i++) {
        lv_obj_t *btn = g_games_btns[i] = lv_btn_create(g_games_scr);
        static const struct { u8 x, row, width; } at[] = {
            { BADGE_DOOM ? 124 : 45, 0, BADGE_DOOM ? 71 : 150 }, { 45, 1, 150 }, { 45, 2, 150 }, { 45, 3, 150 },
            { 28, 4, 110 }, { 142, 4, 70 }, { 40, 5, 78 }, { 122, 5, 78 }, { 45, 0, 71 },
        };
        lv_obj_set_size(btn, at[i].width, 26);
        lv_obj_align(btn, LV_ALIGN_TOP_LEFT, at[i].x, 38 + at[i].row * 31);
        lv_obj_t *lbl = lv_label_create(btn);
        lv_label_set_text(lbl, names[i]);
        lv_obj_center(lbl);
        if (i == 7) { g_sound_lbl = lbl; }
    }
    lv_obj_add_event_cb(g_games_btns[0], game_open_cb, LV_EVENT_SHORT_CLICKED, (void *)&g_maze);
    lv_obj_add_event_cb(g_games_btns[1], pong_open_cb, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_add_event_cb(g_games_btns[2], game_open_cb, LV_EVENT_SHORT_CLICKED, (void *)&g_breakout);
    lv_obj_add_event_cb(g_games_btns[3], game_open_cb, LV_EVENT_SHORT_CLICKED, (void *)&g_snake);
    lv_obj_add_event_cb(g_games_btns[4], pad_open_cb, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_add_event_cb(g_games_btns[5], test_open_cb, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_add_event_cb(g_games_btns[6], games_back_cb, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_add_event_cb(g_games_btns[7], sound_cb, LV_EVENT_SHORT_CLICKED, NULL);
#if BADGE_DOOM
    lv_obj_add_event_cb(g_games_btns[8], doom_open_cb, LV_EVENT_SHORT_CLICKED, NULL);
    doom_build();
#endif

    g_game_scr = game_screen();
    lv_obj_add_event_cb(g_game_scr, game_touch_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(g_game_scr, game_touch_cb, LV_EVENT_PRESSING, NULL);
    g_game_field = lv_obj_create(g_game_scr);
    lv_obj_remove_style_all(g_game_field);
    lv_obj_clear_flag(g_game_field, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(g_game_field, 240, 240);
    lv_obj_add_event_cb(g_game_field, game_paint_cb, LV_EVENT_DRAW_MAIN, NULL);
    g_game_score_lbl = game_label(g_game_scr, 14, 0xFFFFFF, LV_FONT_DEFAULT);
    g_game_title = game_label(g_game_scr, 52, 0xFFD000, &lv_font_montserrat_36);
    g_game_hint = game_label(g_game_scr, 142, 0xFFFFFF, LV_FONT_DEFAULT);

    g_game_keytgt = lv_btn_create(g_game_scr);
    lv_obj_set_size(g_game_keytgt, 1, 1);
    lv_obj_align(g_game_keytgt, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_set_style_opa(g_game_keytgt, LV_OPA_TRANSP, 0);
    lv_obj_add_event_cb(g_game_keytgt, games_open_cb, LV_EVENT_SHORT_CLICKED, NULL);

    g_game_timer = lv_timer_create(game_tick, 20, NULL);
    lv_timer_pause(g_game_timer);

    test_build();

    g_pad_scr = game_screen();
    lv_label_set_text(game_label(g_pad_scr, 22, 0xFFD000, LV_FONT_DEFAULT), "CONTROLLER");
    g_pad_status = game_label(g_pad_scr, 50, 0xFFFFFF, LV_FONT_DEFAULT);
    g_pad_field = lv_obj_create(g_pad_scr);
    lv_obj_remove_style_all(g_pad_field);
    lv_obj_clear_flag(g_pad_field, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(g_pad_field, 136, 68);
    lv_obj_align(g_pad_field, LV_ALIGN_TOP_MID, 0, 77);
    lv_obj_add_event_cb(g_pad_field, pad_paint_cb, LV_EVENT_DRAW_MAIN, NULL);
    g_pad_held = game_label(g_pad_scr, 154, 0x60FF60, LV_FONT_DEFAULT);
    lv_obj_set_width(g_pad_held, 190);  /* wraps */
    g_pad_info = game_label(g_pad_scr, 120, 0x909090, LV_FONT_DEFAULT);
    lv_obj_set_width(g_pad_info, 190);  /* wraps */
    g_pad_keytgt = lv_btn_create(g_pad_scr);
    lv_obj_set_size(g_pad_keytgt, 1, 1);
    lv_obj_align(g_pad_keytgt, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_set_style_opa(g_pad_keytgt, LV_OPA_TRANSP, 0);
    lv_obj_add_event_cb(g_pad_keytgt, pad_back_cb, LV_EVENT_SHORT_CLICKED, NULL);
    g_pad_timer = lv_timer_create(pad_tick, 40, NULL);
    lv_timer_pause(g_pad_timer);
}
#endif
