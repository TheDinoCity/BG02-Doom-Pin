/* Maze: a first-person shooter for the BG02 custom firmware. Included once, by badge_games.h.
 *
 * Every level is a new random maze. Find the key, then the portal. The picture is drawn
 * straight into the screen driver's own buffer, a strip at a time, so it needs no big
 * memory of its own. Distances are in 1/65536 of a cell and angles in tenths of a degree. */
#ifndef BADGE_MAZE_H
#define BADGE_MAZE_H

#define MZ_ONE       65536
#define MZ_N         23                 /* the largest maze */
#define MZ_COLS      120                /* rays; each is two pixels wide */
#define MZ_TALL      181                /* height of a wall one cell away */
#define MZ_FOES      14
#define MZ_SHOTS     6
#define MZ_THINGS    8
#define MZ_WALK      (3 * MZ_ONE)       /* cells per second */
#define MZ_TURN      1700               /* tenths of a degree per second */
#define MZ_BODY      (MZ_ONE / 4)
#define MZ_FIRE_MS   260
#define MZ_SHADES    8

enum { MZ_PLAY, MZ_BETWEEN, MZ_PAUSED };
enum { MZ_SLIME, MZ_BOT };
enum { MZ_KEY, MZ_HEALTH, MZ_PORTAL };

/* Colors: one letter each in the pictures below. */
static const uint32_t mz_palette[] = {
    0x000000, 0x202028, 0x585868, 0xB0B0C0, 0xFFFFFF,       /* a-e greys */
    0x9A3B26, 0xC0563A, 0x6E2A1C,                           /* f-h brick */
    0x4A6FA5, 0x7FA6D8, 0x2C466E,                           /* i-k steel */
    0x2E8B3A, 0x58D068, 0xB4FF9C,                           /* l-n green */
    0xFFD040, 0xFF8020, 0xE02828,                           /* o-q yellow, orange, red */
    0x7038C0, 0xB070FF, 0x40E0E0,                           /* r-t purple, cyan */
};
#define MZ_COLORS ((int)(sizeof(mz_palette) / sizeof(mz_palette[0])))

/* Pictures, 16 by 16. A dot is see-through. */
static const char *const mz_art[] = {
    /* slime */
    "................" "................" "................" "................"
    "................" "......llll......" "....llmmmmll...." "...lmmnnmmmml..."
    "..lmmnmmmmmmml.." "..lmeemmmeemml.." ".lmmeammmeammml." ".lmmmmmmmmmmmml."
    ".lmmmaaaaaammml." "lmmmmmaqqammmmml" "lmmmmmmmmmmmmmml" ".llllllllllllll.",
    /* bot */
    ".......q........" ".......b........" "....kkkkkkkk...." "...kjjjjjjjjk..."
    "...kjaaaaaajk..." "...kjaqaaqajk..." "...kjaaaaaajk..." "...kiiiiiiiik..."
    "....kkkkkkkk...." ".kkkiiiiiiiikkk." ".kikiioooiiikik." ".kikiioooiiikik."
    ".kck.iiiiii.kck." ".....kk..kk....." "....kkk..kkk...." "...cccc..cccc...",
    /* fireball */
    "................" "................" "................" "......pp........"
    ".....pppppp....." "....ppooooppp..." "...ppooeeoopp..." "...ppoeeeeopp..."
    "...ppoeeeeopp..." "...ppooeeoopp..." "....ppooooppp..." ".....pppppp....."
    ".......pp......." "................" "................" "................",
    /* key */
    "................" "................" "................" "................"
    "................" "................" "................" "..oooo.........."
    ".oo..oo........." ".o....oooooooo.." ".o....ooooooooo." ".oo..oo....oo.o."
    "..oooo.....oo.o." "................" "................" "................",
    /* health */
    "................" "................" "................" "................"
    "................" "................" "................" "....cccccccc...."
    "..eeeeeeeeeeee.." "..eeeeeqqeeeee.." "..eeeeeqqeeeee.." "..eeeqqqqqqeee.."
    "..eeeqqqqqqeee.." "..eeeeeqqeeeee.." "..eeeeeqqeeeee.." "..dddddddddddd..",
    /* portal */
    ".....tttttt....." "...ttrrrrrrtt..." "..ttrssssssrtt.." "..trssttttssrt.."
    ".ttrstteettsrtt." ".trssteeeetssrt." ".trstteeeettsrt." ".trstteeeettsrt."
    ".trstteeeettsrt." ".trstteeeettsrt." ".trssteeeetssrt." ".ttrstteettsrtt."
    "..trssttttssrt.." "..ttrssssssrtt.." "...ttrrrrrrtt..." ".....tttttt.....",
    /* splat */
    "................" "................" "................" "................"
    "................" "................" "................" "................"
    "................" "................" "................" "................"
    "......l..m......" "...lmmmmmlll.l.." ".llmmnmmmmmmmll." "...lllllllllll..",
};
enum { MZ_ART_SLIME, MZ_ART_BOT, MZ_ART_BALL, MZ_ART_KEY, MZ_ART_HEALTH, MZ_ART_PORTAL, MZ_ART_SPLAT };

/* Three by five pixel letters: five rows of three bits, for 0-9 and A-Z. */
static const u16 mz_font[36] = {
    0x7B6F, 0x2C97, 0x73E7, 0x73CF, 0x5BC9, 0x79CF, 0x79EF, 0x7249, 0x7BEF, 0x7BCF,
    0x2BED, 0x6BAE, 0x3923, 0x6B6E, 0x79A7, 0x79A4, 0x396B, 0x5BED, 0x7497, 0x126A,
    0x5BAD, 0x4927, 0x5FED, 0x6B6D, 0x2B6A, 0x6BA4, 0x2B73, 0x6BAD, 0x388E, 0x7492,
    0x5B6F, 0x5B6A, 0x5BFD, 0x5AAD, 0x5A92, 0x72A7,
};

typedef struct { int32_t x, y; } mz_spot_t;
typedef struct { mz_spot_t at, seen; int16_t wait, hurt, turn; u8 kind, hp, awake; } mz_foe_t;
typedef struct { mz_spot_t at, step; int16_t ms; } mz_shot_t;
typedef struct { mz_spot_t at; u8 kind, on; } mz_thing_t;

static struct {
    u8 map[MZ_N][MZ_N];                 /* 0 = floor, otherwise the kind of wall */
    u8 known[MZ_N][MZ_N];               /* for the map: seen already */
    int size, level, health, state, has_key, foes;
    int32_t x, y, angle, dir_x, dir_y;  /* the direction is in 1/32768 */
    int reload, flash, hurt, bob, wait, said_ms;
    const char *said;
    uint32_t last_ms, touch_ms, touch_from;
    int touch_x, touch_moved, touching, show_map, step_ms;
    u8 old_buttons, old_b14, armed;
} g_mz;
static mz_foe_t g_mz_foe[MZ_FOES];
static mz_shot_t g_mz_shot[MZ_SHOTS];
static mz_thing_t g_mz_thing[MZ_THINGS];
static int g_mz_best;

static u8 g_mz_wall[4][32][32];         /* pictures of walls: [kind][across][down] */
static lv_color_t g_mz_color[MZ_SHADES][MZ_COLORS], g_mz_back[240];
static struct { int16_t top, tall; u8 kind, across, shade; } g_mz_col[MZ_COLS];
static int32_t g_mz_depth[MZ_COLS];
typedef struct { int32_t depth; int16_t left, top, size; u8 art, shade, white; } mz_seen_t;
static mz_seen_t g_mz_seen[MZ_FOES + MZ_SHOTS + MZ_THINGS];
static int g_mz_seen_count;

/* ---- Numbers ------------------------------------------------------------------- */

static int mz_rand(int below)
{
    g_pong.seed = g_pong.seed * 1103515245u + 12345u;
    return (int)((g_pong.seed >> 16) % (uint32_t)below);
}

/* Sine of tenths of a degree, in 1/32768. */
static int32_t mz_sin(int32_t angle)
{
    angle = (angle % 3600 + 3600) % 3600;
    int32_t a = lv_trigo_sin(angle / 10), b = lv_trigo_sin(angle / 10 + 1);
    return a + (b - a) * (angle % 10) / 10;
}

static int32_t mz_mul(int32_t a, int32_t b, int shift)
{
    return (int32_t)(((int64_t)a * b) >> shift);
}

static uint32_t mz_root(uint32_t v)
{
    uint32_t root = 0;
    for (uint32_t bit = 1u << 30; bit; bit >>= 2) {
        if (v >= root + bit) {
            v -= root + bit;
            root = (root >> 1) + bit;
        } else {
            root >>= 1;
        }
    }
    return root;
}

/* Distance between two places. */
static int32_t mz_far(int32_t dx, int32_t dy)
{
    dx = LV_ABS(dx) >> 6;
    dy = LV_ABS(dy) >> 6;
    return (int32_t)mz_root((uint32_t)(dx * dx + dy * dy)) << 6;
}

/* ---- Making a level ------------------------------------------------------------ */

static int mz_wall_at(int32_t x, int32_t y)
{
    int cx = x >> 16, cy = y >> 16;
    return cx < 0 || cy < 0 || cx >= g_mz.size || cy >= g_mz.size || g_mz.map[cy][cx];
}

static void mz_pictures(void)
{
    for (int x = 0; x < 32; x++) {
        for (int y = 0; y < 32; y++) {
            int row = y / 8, along = (x + (row & 1) * 8) % 16, grain = (x * 7 + y * 13 + x * y) % 11;
            g_mz_wall[0][x][y] = y % 8 == 7 || along == 15 ? 2 : grain == 0 ? 7 : grain < 3 ? 6 : 5;
            int edge = x % 16 == 0 || y % 16 == 0, shine = x % 16 == 1 || y % 16 == 1;
            int bolt = (x % 16 == 3 || x % 16 == 13) && (y % 16 == 3 || y % 16 == 13);
            g_mz_wall[1][x][y] = edge ? 10 : bolt ? 3 : shine ? 9 : 8;
            along = (x + (y / 11) * 9) % 32;
            g_mz_wall[2][x][y] = y % 11 == 10 || along % 13 == 12 ? 1 : grain < 2 ? 12 : grain < 4 ? 11 : 2;
            g_mz_wall[3][x][y] = (x + y) % 16 < 2 ? 18 : (x - y + 32) % 16 < 2 ? 17 : grain < 2 ? 2 : 1;
        }
    }
    for (int shade = 0; shade < MZ_SHADES; shade++) {
        for (int c = 0; c < MZ_COLORS; c++) {
            uint32_t rgb = mz_palette[c], light = 256 - shade * 30;
            g_mz_color[shade][c] = lv_color_make((u8)((rgb >> 16) * light >> 8),
                                                 (u8)((rgb >> 8 & 255) * light >> 8),
                                                 (u8)((rgb & 255) * light >> 8));
        }
    }
}

/* Steps from a cell to every other cell, 255 = wall. */
static u8 g_mz_steps[MZ_N][MZ_N];
static void mz_measure(int from_x, int from_y)
{
    memset(g_mz_steps, 255, sizeof(g_mz_steps));
    g_mz_steps[from_y][from_x] = 0;
    for (int far = 0, more = 1; more && far < 254; far++) {
        more = 0;
        for (int y = 1; y < g_mz.size - 1; y++) {
            for (int x = 1; x < g_mz.size - 1; x++) {
                if (g_mz_steps[y][x] != far) { continue; }
                static const signed char to[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
                for (int i = 0; i < 4; i++) {
                    int nx = x + to[i][0], ny = y + to[i][1];
                    if (!g_mz.map[ny][nx] && g_mz_steps[ny][nx] == 255) {
                        g_mz_steps[ny][nx] = (u8)(far + 1);
                        more = 1;
                    }
                }
            }
        }
    }
}

static mz_spot_t mz_middle(int x, int y)
{
    mz_spot_t spot = { x * MZ_ONE + MZ_ONE / 2, y * MZ_ONE + MZ_ONE / 2 };
    return spot;
}

/* A free floor cell at least that many steps from the start, or the furthest one found. */
static mz_spot_t mz_free_cell(int steps)
{
    int best = 0, bx = 1, by = 1;
    for (int i = 0; i < 200; i++) {
        int x = 1 + mz_rand(g_mz.size - 2), y = 1 + mz_rand(g_mz.size - 2), far = g_mz_steps[y][x];
        if (far == 255 || far <= best) { continue; }
        mz_spot_t here = mz_middle(x, y);
        int taken = 0;
        for (int t = 0; t < MZ_THINGS; t++) {
            taken |= g_mz_thing[t].on && g_mz_thing[t].at.x == here.x && g_mz_thing[t].at.y == here.y;
        }
        for (int f = 0; f < g_mz.foes; f++) {
            taken |= g_mz_foe[f].at.x == here.x && g_mz_foe[f].at.y == here.y;
        }
        if (taken) { continue; }
        best = far;
        bx = x;
        by = y;
        if (far >= steps) { break; }
    }
    return mz_middle(bx, by);
}

static void mz_say(const char *text, int ms)
{
    g_mz.said = text;
    g_mz.said_ms = ms;
}

static void mz_put(int slot, int kind, mz_spot_t at)
{
    g_mz_thing[slot].kind = (u8)kind;
    g_mz_thing[slot].on = 1;
    g_mz_thing[slot].at = at;
}

static void mz_build(void)
{
    int size = g_mz.size = LV_MIN(9 + 2 * g_mz.level, MZ_N);
    memset(g_mz.known, 0, sizeof(g_mz.known));
    memset(g_mz_thing, 0, sizeof(g_mz_thing));
    memset(g_mz_foe, 0, sizeof(g_mz_foe));
    memset(g_mz_shot, 0, sizeof(g_mz_shot));
    g_mz.foes = 0;

    /* Walls get a look by area, so that places can be told apart. */
    for (int y = 0; y < MZ_N; y++) {
        for (int x = 0; x < MZ_N; x++) { g_mz.map[y][x] = (u8)(1 + ((x / 6 + y / 6 * 2 + g_mz.level) & 3)); }
    }
    /* Carve passages two cells at a time, turning back when stuck. The way back is kept in
     * the steps table, which is not in use yet. */
    int x = 1, y = 1;
    memset(g_mz_steps, 255, sizeof(g_mz_steps));
    g_mz.map[1][1] = 0;
    static const signed char to[4][2] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } };
    for (;;) {
        int ways[4], count = 0;
        for (int i = 0; i < 4; i++) {
            int nx = x + 2 * to[i][0], ny = y + 2 * to[i][1];
            if (nx > 0 && ny > 0 && nx < size - 1 && ny < size - 1 && g_mz.map[ny][nx]) { ways[count++] = i; }
        }
        if (count) {
            int way = ways[mz_rand(count)];
            g_mz.map[y + to[way][1]][x + to[way][0]] = 0;
            x += 2 * to[way][0];
            y += 2 * to[way][1];
            g_mz.map[y][x] = 0;
            g_mz_steps[y][x] = (u8)way;
        } else {
            int way = g_mz_steps[y][x];
            if (way == 255) { break; }
            x -= 2 * to[way][0];
            y -= 2 * to[way][1];
        }
    }
    /* Open some walls, so there is more than one way round, and clear a few rooms. */
    for (int i = 0; i < size; i++) {
        int wx = 1 + mz_rand(size - 2), wy = 1 + mz_rand(size - 2);
        if ((wx ^ wy) & 1) { g_mz.map[wy][wx] = 0; }
    }
    for (int i = 0; i < size / 6; i++) {
        int rx = 2 + mz_rand(size - 6), ry = 2 + mz_rand(size - 6);
        for (int j = 0; j < 9; j++) { g_mz.map[ry + j / 3][rx + j % 3] = 0; }
    }

    g_mz.x = g_mz.y = MZ_ONE * 3 / 2;
    g_mz.angle = g_mz.map[1][2] ? 900 : 0;      /* look along the passage */
    g_mz.has_key = 0;
    mz_measure(1, 1);
    mz_put(0, MZ_PORTAL, mz_free_cell(250));
    mz_put(1, MZ_KEY, mz_free_cell(size));
    for (int i = 0; i < LV_MIN(1 + g_mz.level / 2, 4); i++) { mz_put(2 + i, MZ_HEALTH, mz_free_cell(4)); }
    int foes = LV_MIN(2 + g_mz.level * 2, MZ_FOES);
    while (g_mz.foes < foes) {
        mz_foe_t *foe = &g_mz_foe[g_mz.foes];
        mz_spot_t at = mz_free_cell(5 + mz_rand(size));
        foe->at = foe->seen = at;
        foe->kind = g_mz.level > 1 && mz_rand(3) == 0 ? MZ_BOT : MZ_SLIME;
        foe->hp = foe->kind == MZ_BOT ? 3 : 2;
        foe->wait = (int16_t)(500 + mz_rand(1000));
        g_mz.foes++;
    }
    g_mz.state = MZ_PLAY;
    g_mz.reload = g_mz.flash = g_mz.hurt = 0;
    mz_say("FIND THE KEY", 2500);
}

static void mz_start(void)
{
    if (!g_scr.quick) { scr_init(); }     /* give the quick way another chance */
    g_scr.lost_now = 0;
    if (g_scr.state == SCR_NONE && g_scr.period) { g_scr.state = SCR_SYNC; g_scr.missed = 0; }
    mz_pictures();
    g_mz.level = 1;
    g_mz.health = 100;
    g_mz.show_map = g_mz.touching = 0;
    g_mz.last_ms = lv_tick_get();
    g_mz.old_buttons = g_mz.old_b14 = 0xFF;
    g_mz.armed = 0;
    lv_obj_add_flag(g_game_score_lbl, LV_OBJ_FLAG_HIDDEN);
    mz_build();
}

/* ---- Moving -------------------------------------------------------------------- */

static int mz_blocked(int32_t x, int32_t y)
{
    return mz_wall_at(x - MZ_BODY, y - MZ_BODY) || mz_wall_at(x + MZ_BODY, y - MZ_BODY)
           || mz_wall_at(x - MZ_BODY, y + MZ_BODY) || mz_wall_at(x + MZ_BODY, y + MZ_BODY);
}

/* Slides along walls. Returns 0 if it could not move at all. */
static int mz_move(int32_t *x, int32_t *y, int32_t dx, int32_t dy)
{
    int moved = 0;
    if (dx && !mz_blocked(*x + dx, *y)) { *x += dx; moved = 1; }
    if (dy && !mz_blocked(*x, *y + dy)) { *y += dy; moved = 1; }
    return moved;
}

/* Is there a clear line between two places? */
static int mz_clear(int32_t x, int32_t y, int32_t to_x, int32_t to_y)
{
    int steps = mz_far(to_x - x, to_y - y) / (MZ_ONE / 5) + 1;
    int32_t dx = (to_x - x) / steps, dy = (to_y - y) / steps;
    while (steps-- > 0) {
        if (mz_wall_at(x, y)) { return 0; }
        x += dx;
        y += dy;
    }
    return 1;
}

static void mz_damage(int amount)
{
    if (g_mz.state != MZ_PLAY) { return; }
    g_mz.health -= amount;
    g_mz.hurt = 160;
    if (g_mz.health > 0) {
        snd_play(SND_HURT);
        return;
    }
    g_mz.health = 0;
    snd_play(SND_LOSE);
    game_over("GAME\nOVER", &g_mz_best);
}

static void mz_foe_step(mz_foe_t *foe, int32_t ms)
{
    if (!foe->hp) { return; }
    if (foe->hurt > 0) { foe->hurt -= ms; }
    if (foe->wait > 0) { foe->wait -= ms; }
    int32_t dx = g_mz.x - foe->at.x, dy = g_mz.y - foe->at.y, far = mz_far(dx, dy);
    int sees = far < 9 * MZ_ONE && mz_clear(foe->at.x, foe->at.y, g_mz.x, g_mz.y);
    if (sees) {
        foe->awake = 1;
        foe->seen.x = g_mz.x;
        foe->seen.y = g_mz.y;
    }
    if (!foe->awake) { return; }
    if (foe->kind == MZ_SLIME && far < MZ_ONE * 4 / 5) {
        if (foe->wait <= 0 && sees) {
            foe->wait = 900;
            mz_damage(8 + g_mz.level);
        }
        return;
    }
    if (foe->kind == MZ_BOT && sees && far < 6 * MZ_ONE) {
        if (foe->wait <= 0 && far > 0) {
            foe->wait = (int16_t)LV_MAX(2000 - 100 * g_mz.level, 1000);
            for (int i = 0; i < MZ_SHOTS; i++) {
                mz_shot_t *shot = &g_mz_shot[i];
                if (shot->ms > 0) { continue; }
                shot->ms = 4000;
                shot->at = foe->at;     /* the step is per second */
                shot->step.x = (int32_t)((int64_t)dx * MZ_ONE * 7 / 2 / far);
                shot->step.y = (int32_t)((int64_t)dy * MZ_ONE * 7 / 2 / far);
                snd_play(SND_FIRE);
                break;
            }
        }
        if (far < 3 * MZ_ONE) { return; }
    }
    /* Head for where the player was last seen. Then wander until they show up again. */
    dx = foe->seen.x - foe->at.x;
    dy = foe->seen.y - foe->at.y;
    far = mz_far(dx, dy);
    int32_t step = (foe->kind == MZ_BOT ? MZ_ONE : MZ_ONE * 3 / 2) / 1000 * ms;
    if (foe->hurt > 0) { step /= 3; }
    int moved = far > MZ_ONE / 8 && mz_move(&foe->at.x, &foe->at.y,
                                            (int32_t)((int64_t)dx * step / far),
                                            (int32_t)((int64_t)dy * step / far));
    if (!moved && !sees) {
        static const signed char to[4][2] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } };
        int way = mz_rand(4), cx = foe->at.x >> 16, cy = foe->at.y >> 16;
        if (!g_mz.map[cy + to[way][1]][cx + to[way][0]]) { foe->seen = mz_middle(cx + to[way][0], cy + to[way][1]); }
        else { foe->seen = mz_middle(cx, cy); }
    }
}

/* Where something is on the screen. Returns its distance ahead, or 0 if it is behind. */
static int32_t mz_project(mz_spot_t at, int *middle, int *size)
{
    int32_t dx = at.x - g_mz.x, dy = at.y - g_mz.y;
    int32_t ahead = mz_mul(dx, g_mz.dir_x, 15) + mz_mul(dy, g_mz.dir_y, 15);
    int32_t aside = mz_mul(dy, g_mz.dir_x, 15) - mz_mul(dx, g_mz.dir_y, 15);
    if (ahead < MZ_ONE / 6) { return 0; }
    *middle = 120 + (int)((int64_t)aside * MZ_TALL / ahead);
    *size = (int)((int64_t)MZ_ONE * MZ_TALL / ahead);
    return ahead;
}

static void mz_fire(void)
{
    if (g_mz.reload > 0) { return; }
    g_mz.reload = MZ_FIRE_MS;
    g_mz.flash = 70;
    snd_play(SND_SHOOT);
    mz_foe_t *hit = NULL;
    int32_t nearest = INT32_MAX;
    for (int i = 0; i < g_mz.foes; i++) {
        mz_foe_t *foe = &g_mz_foe[i];
        int middle, size;
        int32_t ahead = foe->hp ? mz_project(foe->at, &middle, &size) : 0;
        if (ahead && ahead < nearest && LV_ABS(middle - 120) <= size / 3 + 4
                && mz_clear(g_mz.x, g_mz.y, foe->at.x, foe->at.y)) {
            nearest = ahead;
            hit = foe;
        }
    }
    for (int i = 0; i < g_mz.foes; i++) {           /* the noise wakes those nearby */
        if (mz_far(g_mz_foe[i].at.x - g_mz.x, g_mz_foe[i].at.y - g_mz.y) < 5 * MZ_ONE) {
            g_mz_foe[i].awake = 1;
        }
    }
    if (!hit) { return; }
    hit->awake = 1;
    hit->hurt = 200;
    if (--hit->hp) { return; }
    g_game_score += hit->kind == MZ_BOT ? 150 : 100;
    snd_play(SND_KILL);
}

static void mz_touch_things(void)
{
    for (int i = 0; i < MZ_THINGS; i++) {
        mz_thing_t *thing = &g_mz_thing[i];
        if (!thing->on || mz_far(thing->at.x - g_mz.x, thing->at.y - g_mz.y) > MZ_ONE * 3 / 5) { continue; }
        if (thing->kind == MZ_KEY) {
            thing->on = 0;
            g_mz.has_key = 1;
            g_game_score += 50;
            snd_play(SND_KEY);
            mz_say("FIND THE PORTAL", 2500);
        } else if (thing->kind == MZ_HEALTH && g_mz.health < 100) {
            thing->on = 0;
            g_mz.health = LV_MIN(g_mz.health + 30, 100);
            snd_play(SND_HEAL);
        } else if (thing->kind == MZ_PORTAL) {
            if (g_mz.has_key) {
                g_game_score += 250 + 50 * g_mz.level;
                g_mz.level++;
                g_mz.state = MZ_BETWEEN;
                g_mz.wait = 1800;
                snd_play(SND_NEXT);
            } else {
                mz_say("YOU NEED THE KEY", 800);
            }
        }
    }
}

/* A stick, -256 to 256, with a dead zone and finer control near the middle. */
static int mz_stick(const u8 *d)
{
    int v = (d[0] | d[1] << 8) - 32768, size = LV_ABS(v) - 5000;
    if (size <= 0) { return 0; }
    size = LV_MIN(size * 256 / 26500, 256);
    size = (size + size * size / 256) / 2;
    return v < 0 ? -size : size;
}

static void mz_control(int32_t ms)
{
    int ahead = 0, aside = 0, turn = 0, fire = 0;
    if (badge_pad_phase() == XPAD_READY) {
        u8 raw[16];
        badge_pad_raw(raw);
        aside = mz_stick(&raw[0]);
        ahead = -mz_stick(&raw[2]);
        turn = mz_stick(&raw[4]);
        u8 hat = raw[12];                       /* 1 = up, then clockwise */
        if (hat == 8 || hat == 1 || hat == 2) { ahead = 256; }
        if (hat >= 4 && hat <= 6) { ahead = -256; }
        if (hat >= 2 && hat <= 4) { turn = 200; }
        if (hat >= 6 && hat <= 8) { turn = -200; }
        u8 down = raw[13] & ~g_mz.old_buttons, down14 = raw[14] & ~g_mz.old_b14;
        g_mz.old_buttons = raw[13];
        g_mz.old_b14 = raw[14];
        fire = (raw[11] & 3) || raw[10] > 100 || (raw[13] & 1);     /* right trigger or A */
        if (!fire) { g_mz.armed = 1; }
        if (!g_mz.armed) { fire = 0; }          /* still held from starting the game */
        if (down & 0x50) { g_mz.show_map ^= 1; }                /* Y or LB */
        if (down14 & 4) {                                       /* select */
            games_open_cb(NULL);
            return;
        }
        if ((down14 & 8) && g_mz.state != MZ_BETWEEN) {         /* start */
            g_mz.state = g_mz.state == MZ_PAUSED ? MZ_PLAY : MZ_PAUSED;
        }
    }
    /* Without a controller: drag to turn, keep holding to walk, tap to shoot. */
    if (g_mz.touching && lv_tick_elaps(g_mz.touch_ms) > 130) {
        g_mz.touching = 0;
        if (g_mz.touch_ms - g_mz.touch_from < 220 && g_mz.touch_moved < 12) { fire = 1; }
    } else if (g_mz.touching && lv_tick_elaps(g_mz.touch_from) > 250) {
        ahead = 220;
    }
    if (g_mz.state != MZ_PLAY) { return; }

    g_mz.angle = (g_mz.angle + turn * MZ_TURN / 256 * ms / 1000 + 3600) % 3600;
    g_mz.dir_x = mz_sin(g_mz.angle + 900);
    g_mz.dir_y = mz_sin(g_mz.angle);
    int32_t walk = MZ_WALK / 1000 * ms;
    int32_t fx = mz_mul(g_mz.dir_x, walk, 15), fy = mz_mul(g_mz.dir_y, walk, 15);
    if (ahead || aside) {
        mz_move(&g_mz.x, &g_mz.y, (fx * ahead - fy * aside) / 256, (fy * ahead + fx * aside) / 256);
        g_mz.bob = (g_mz.bob + ms * 7) % 3600;
    }
    if (fire) { mz_fire(); }
}

/* ---- Drawing ------------------------------------------------------------------- */

static int mz_shade(int32_t depth)
{
    return (int)LV_MIN(depth / (MZ_ONE * 5 / 4), MZ_SHADES - 2);
}

/* One ray for each pair of columns: how far the wall is, and which part of it. */
static void mz_look(void)
{
    for (int c = 0; c < MZ_COLS; c++) {
        int32_t lean = (2 * c + 1 - MZ_COLS) * 21725 / MZ_COLS;     /* 0.663, half the view */
        int32_t rx = g_mz.dir_x - mz_mul(g_mz.dir_y, lean, 15);
        int32_t ry = g_mz.dir_y + mz_mul(g_mz.dir_x, lean, 15);
        int32_t each_x = rx ? (int32_t)LV_MIN((1u << 31) / (uint32_t)LV_ABS(rx), 1u << 25) : 1 << 25;
        int32_t each_y = ry ? (int32_t)LV_MIN((1u << 31) / (uint32_t)LV_ABS(ry), 1u << 25) : 1 << 25;
        int cx = g_mz.x >> 16, cy = g_mz.y >> 16, side = 0;
        int32_t in_x = g_mz.x & 0xFFFF, in_y = g_mz.y & 0xFFFF;
        int32_t next_x = mz_mul(rx < 0 ? in_x : MZ_ONE - in_x, each_x, 16);
        int32_t next_y = mz_mul(ry < 0 ? in_y : MZ_ONE - in_y, each_y, 16), depth = 0;
        for (int i = 0; i < 2 * MZ_N; i++) {
            if (next_x < next_y) { depth = next_x; next_x += each_x; cx += rx < 0 ? -1 : 1; side = 0; }
            else                 { depth = next_y; next_y += each_y; cy += ry < 0 ? -1 : 1; side = 1; }
            if (cx < 0 || cy < 0 || cx >= g_mz.size || cy >= g_mz.size) { break; }
            g_mz.known[cy][cx] = 1;
            if (g_mz.map[cy][cx]) { break; }
        }
        cx = pong_clamp(cx, 0, g_mz.size - 1);
        cy = pong_clamp(cy, 0, g_mz.size - 1);
        depth = LV_MAX(depth, MZ_ONE / 16);
        int32_t at = side ? g_mz.x + mz_mul(depth, rx, 15) : g_mz.y + mz_mul(depth, ry, 15);
        g_mz_depth[c] = depth;
        g_mz_col[c].tall = (int16_t)((int64_t)MZ_ONE * MZ_TALL / depth);
        g_mz_col[c].top = (int16_t)(120 - g_mz_col[c].tall / 2);
        g_mz_col[c].kind = (u8)((g_mz.map[cy][cx] - 1) & 3);
        g_mz_col[c].across = (u8)((at & 0xFFFF) >> 11);
        g_mz_col[c].shade = (u8)(mz_shade(depth) + side);
    }
}

static void mz_see(mz_spot_t at, int art, int white)
{
    int middle, size;
    int32_t ahead = mz_project(at, &middle, &size);
    if (!ahead || middle + size / 2 < 0 || middle - size / 2 > 239) { return; }
    /* Keep the list sorted, furthest first. */
    int i = g_mz_seen_count++;
    while (i > 0 && g_mz_seen[i - 1].depth < ahead) {
        g_mz_seen[i] = g_mz_seen[i - 1];
        i--;
    }
    mz_seen_t *seen = &g_mz_seen[i];
    seen->depth = ahead;
    seen->size = (int16_t)(size * 4 / 5);
    seen->left = (int16_t)(middle - seen->size / 2);
    seen->top = (int16_t)(120 + size / 2 - seen->size);         /* stands on the floor */
    if (art == MZ_ART_BALL) {
        seen->size /= 2;
        seen->left = (int16_t)(middle - seen->size / 2);
        seen->top = (int16_t)(120 - seen->size / 2);
    }
    seen->art = (u8)art;
    seen->shade = (u8)(art == MZ_ART_BALL || art == MZ_ART_PORTAL ? 0 : mz_shade(ahead));
    seen->white = (u8)white;
}

typedef struct { lv_color_t *to; int y0, y1; } mz_strip_t;

static void mz_box(const mz_strip_t *s, int x, int y, int w, int h, lv_color_t color)
{
    int x1 = LV_MIN(x + w, 240), y1 = LV_MIN(y + h, s->y1);
    x = LV_MAX(x, 0);
    for (y = LV_MAX(y, s->y0); y < y1; y++) {
        lv_color_t *line = s->to + (y - s->y0) * 240;
        for (int i = x; i < x1; i++) { line[i] = color; }
    }
}

static void mz_write(const mz_strip_t *s, const char *text, int y, int scale, lv_color_t color)
{
    if (y >= s->y1 || y + 5 * scale <= s->y0) { return; }
    int x = 120 - ((int)strlen(text) * 4 - 1) * scale / 2;
    for (; *text; text++, x += 4 * scale) {
        int at = *text >= '0' && *text <= '9' ? *text - '0' : *text >= 'A' && *text <= 'Z' ? *text - 'A' + 10 : -1;
        for (int bit = 0; at >= 0 && bit < 15; bit++) {
            if (mz_font[at] >> (14 - bit) & 1) {
                mz_box(s, x + bit % 3 * scale, y + bit / 3 * scale, scale, scale, color);
            }
        }
    }
}

static void mz_draw_walls(const mz_strip_t *s)
{
    for (int c = 0; c < MZ_COLS; c++) {
        lv_color_t *to = s->to + c * 2;
        int top = g_mz_col[c].top, tall = g_mz_col[c].tall, end = top + tall;
        const u8 *picture = g_mz_wall[g_mz_col[c].kind][g_mz_col[c].across];
        const lv_color_t *color = g_mz_color[g_mz_col[c].shade];
        uint32_t step = (32u << 16) / (uint32_t)tall, at = 0;
        if (s->y0 > top) { at = (uint32_t)(s->y0 - top) * step; }
        for (int y = s->y0; y < s->y1; y++, to += 240) {
            if (y >= top && y < end) {
                to[0] = to[1] = color[picture[at >> 16 & 31]];
                at += step;
            } else {
                to[0] = to[1] = g_mz_back[y];
            }
        }
    }
}

static void mz_draw_seen(const mz_strip_t *s, const mz_seen_t *seen)
{
    int size = seen->size, y0 = LV_MAX(seen->top, s->y0), y1 = LV_MIN(seen->top + size, s->y1);
    if (size < 2 || y0 >= y1) { return; }
    const char *art = mz_art[seen->art];
    int x1 = LV_MIN(seen->left + size, 240);
    for (int x = LV_MAX(seen->left, 0); x < x1; x++) {
        if (g_mz_depth[x / 2] < seen->depth) { continue; }      /* behind a wall */
        int across = (x - seen->left) * 16 / size;
        lv_color_t *to = s->to + (y0 - s->y0) * 240 + x;
        for (int y = y0; y < y1; y++, to += 240) {
            char dot = art[(y - seen->top) * 16 / size * 16 + across];
            if (dot != '.') { *to = seen->white ? g_mz_color[0][4] : g_mz_color[seen->shade][dot - 'a']; }
        }
    }
}

static void mz_draw_front(const mz_strip_t *s)
{
    const lv_color_t *c = g_mz_color[0];
    int sway = mz_sin(g_mz.bob) * 5 / 32768, dip = LV_ABS(mz_sin(g_mz.bob)) * 4 / 32768;
    int kick = g_mz.flash > 0 ? 6 : 0, gx = 120 + sway, gy = 186 + dip + kick;

    if (g_mz.flash > 0) {
        mz_box(s, gx - 13, gy - 21, 26, 16, c[15]);
        mz_box(s, gx - 8, gy - 26, 16, 26, c[14]);
        mz_box(s, gx - 5, gy - 19, 10, 14, c[4]);
    }
    mz_box(s, gx - 7, gy - 8, 14, 30, c[2]);            /* barrel */
    mz_box(s, gx - 4, gy - 8, 3, 30, c[3]);
    mz_box(s, gx - 3, gy - 8, 6, 5, c[0]);
    mz_box(s, gx - 13, gy + 12, 26, 60, c[1]);          /* body */
    mz_box(s, gx - 10, gy + 14, 20, 56, c[8]);
    mz_box(s, gx - 10, gy + 14, 4, 56, c[9]);
    mz_box(s, gx - 3, gy + 20, 6, 6, c[g_mz.reload > 0 ? 16 : 12]);

    mz_box(s, 119, 112, 2, 6, c[4]);                    /* crosshair */
    mz_box(s, 119, 122, 2, 6, c[4]);
    mz_box(s, 112, 119, 6, 2, c[4]);
    mz_box(s, 122, 119, 6, 2, c[4]);

    char text[24];
    lv_snprintf(text, sizeof(text), "%d", g_game_score);
    mz_write(s, text, 10, 3, c[4]);
    mz_box(s, 38, 187, 54, 9, c[0]);                    /* health */
    mz_box(s, 40, 189, g_mz.health / 2, 5, c[g_mz.health > 50 ? 12 : g_mz.health > 25 ? 14 : 16]);
    if (g_mz.has_key) {
        mz_box(s, 150, 187, 10, 10, c[14]);
        mz_box(s, 153, 190, 4, 4, c[0]);
        mz_box(s, 160, 191, 14, 3, c[14]);
        mz_box(s, 168, 194, 3, 4, c[14]);
    }
}

static void mz_draw_map(const mz_strip_t *s)
{
    const lv_color_t *c = g_mz_color[0];
    int cell = 130 / g_mz.size, from = 120 - cell * g_mz.size / 2;
    mz_box(s, from - 3, from - 3, cell * g_mz.size + 6, cell * g_mz.size + 6, c[0]);
    for (int y = 0; y < g_mz.size; y++) {
        if (from + (y + 1) * cell <= s->y0 || from + y * cell >= s->y1) { continue; }
        for (int x = 0; x < g_mz.size; x++) {
            if (g_mz.known[y][x]) {
                mz_box(s, from + x * cell, from + y * cell, cell, cell, c[g_mz.map[y][x] ? 8 : 1]);
            }
        }
    }
    for (int i = 0; i < 2; i++) {                       /* the portal and the key, once seen */
        const mz_thing_t *thing = &g_mz_thing[i];
        int x = thing->at.x >> 16, y = thing->at.y >> 16;
        if (thing->on && g_mz.known[y][x]) {
            mz_box(s, from + x * cell, from + y * cell, cell, cell, c[thing->kind == MZ_KEY ? 14 : 18]);
        }
    }
    int x = from + mz_mul(g_mz.x, cell, 16), y = from + mz_mul(g_mz.y, cell, 16);
    mz_box(s, x - 2, y - 2, 4, 4, c[12]);
    mz_box(s, x - 1 + g_mz.dir_x * 5 / 32768, y - 1 + g_mz.dir_y * 5 / 32768, 2, 2, c[4]);
}

static void mz_draw(void)
{
    lv_disp_t *disp = lv_disp_get_default();
    lv_disp_drv_t *drv = disp->driver;
    lv_disp_draw_buf_t *mem = drv->draw_buf;
    int rows = (int)LV_MIN(mem->size / 240, 240);
    if (rows < 1 || !mem->buf1 || mem->flushing) { return; }
    lv_color_t *bufs[2] = { mem->buf1, mem->buf2 ? mem->buf2 : mem->buf1 };
    u32 sent_from = 0, draw_us = 0;

    /* A dark ceiling and floor, lighter towards the viewer; red for a moment when hurt. */
    for (int y = 0; y < 240; y++) {
        int far = LV_ABS(y - 120), light = far * 70 / 120;
        g_mz_back[y] = g_mz.hurt > 0 ? lv_color_make((u8)(110 + light), 10, 10)
                       : y < 120 ? lv_color_make((u8)(light / 3), (u8)(light / 3), (u8)(light * 2 / 3))
                       : lv_color_make((u8)light, (u8)(light * 5 / 6), (u8)(light * 2 / 3));
    }
    mz_look();
    g_mz_seen_count = 0;
    for (int i = 0; i < MZ_THINGS; i++) {
        static const u8 art[] = { MZ_ART_KEY, MZ_ART_HEALTH, MZ_ART_PORTAL };
        if (g_mz_thing[i].on) { mz_see(g_mz_thing[i].at, art[g_mz_thing[i].kind], 0); }
    }
    for (int i = 0; i < g_mz.foes; i++) {
        const mz_foe_t *foe = &g_mz_foe[i];
        mz_see(foe->at, !foe->hp ? MZ_ART_SPLAT : foe->kind == MZ_BOT ? MZ_ART_BOT : MZ_ART_SLIME,
               foe->hp && foe->hurt > 120);
    }
    for (int i = 0; i < MZ_SHOTS; i++) {
        if (g_mz_shot[i].ms > 0) { mz_see(g_mz_shot[i].at, MZ_ART_BALL, 0); }
    }

    char title[16] = "PAUSED";
    if (g_mz.state == MZ_BETWEEN) { lv_snprintf(title, sizeof(title), "LEVEL %d", g_mz.level); }
    for (int y = 0; y < 240; y += rows) {
        mz_strip_t s = { bufs[y / rows & 1], y, LV_MIN(y + rows, 240) };
        if (bufs[0] == bufs[1]) { scr_finish(); }
        u32 draw_from = scr_us();
        if (g_mz.state == MZ_BETWEEN) {
            mz_box(&s, 0, 0, 240, 240, g_mz_color[0][0]);
        } else {
            mz_draw_walls(&s);
            for (int i = 0; i < g_mz_seen_count; i++) { mz_draw_seen(&s, &g_mz_seen[i]); }
            mz_draw_front(&s);
            if (g_mz.show_map) { mz_draw_map(&s); }
            if (g_mz.said_ms > 0) { mz_write(&s, g_mz.said, 40, 2, g_mz_color[0][14]); }
        }
        if (g_mz.state != MZ_PLAY) { mz_write(&s, title, 100, 6, g_mz_color[0][4]); }
        draw_us += scr_us() - draw_from;
        if (!y) {
            scr_sync();
            sent_from = scr_us();
        }
        scr_send(drv, s.to, s.y0, s.y1);
    }
    scr_finish();
    scr_count(sent_from, draw_us);
}

/* ---- The game ------------------------------------------------------------------ */

static void mz_step(int32_t unused)
{
    (void)unused;                       /* a frame here can take longer than the shared limit */
    int32_t ms = pong_clamp((int32_t)lv_tick_elaps(g_mz.last_ms), 1, 100);
    g_mz.last_ms = lv_tick_get();
    mz_control(ms);
    if (lv_scr_act() != g_game_scr) { return; }
    if (g_mz.state == MZ_BETWEEN) {
        g_mz.wait -= ms;
        if (g_mz.wait <= 0) { mz_build(); }
    }
    if (g_mz.state == MZ_PLAY) {
        if (g_mz.reload > 0) { g_mz.reload -= ms; }
        if (g_mz.flash > 0) { g_mz.flash -= ms; }
        if (g_mz.hurt > 0) { g_mz.hurt -= ms; }
        if (g_mz.said_ms > 0) { g_mz.said_ms -= ms; }
        for (int i = 0; i < g_mz.foes && g_game_state == GAME_PLAYING; i++) { mz_foe_step(&g_mz_foe[i], ms); }
        for (int i = 0; i < MZ_SHOTS && g_game_state == GAME_PLAYING; i++) {
            mz_shot_t *shot = &g_mz_shot[i];
            if (shot->ms <= 0) { continue; }
            shot->ms -= ms;
            shot->at.x += shot->step.x / 1000 * ms;
            shot->at.y += shot->step.y / 1000 * ms;
            if (mz_wall_at(shot->at.x, shot->at.y)) {
                shot->ms = 0;
            } else if (mz_far(shot->at.x - g_mz.x, shot->at.y - g_mz.y) < MZ_ONE * 2 / 5) {
                shot->ms = 0;
                mz_damage(10 + g_mz.level);
            }
        }
        if (g_game_state == GAME_PLAYING) { mz_touch_things(); }
    }
    if (g_game_state == GAME_PLAYING) { mz_draw(); }
}

static void mz_touch(int32_t x, int32_t y, int pressed)
{
    (void)y;
    if (g_game_state != GAME_PLAYING) { return; }
    if (pressed || !g_mz.touching) {
        g_mz.touching = 1;
        g_mz.touch_from = lv_tick_get();
        g_mz.touch_moved = 0;
    } else if (g_mz.state == MZ_PLAY) {
        int moved = x - g_mz.touch_x;
        g_mz.angle = (g_mz.angle + moved * 9 + 3600) % 3600;
        g_mz.touch_moved += LV_ABS(moved);
    }
    g_mz.touch_ms = lv_tick_get();
    g_mz.touch_x = x;
}

static void mz_paint(void) { }          /* mz_draw() does it all */
#endif
