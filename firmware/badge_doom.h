/* Doom on the BG02: the menu's side of it. Included once, by badge_games.h.
 *
 * The engine takes over this task and never gives it back: leaving Doom restarts the pin.
 * That way it can use any memory it likes, and every game starts afresh. The game's data
 * is not in the firmware but in the space that held the stock pictures; bg02_doom.py puts
 * it there. */
#ifndef BADGE_DOOM_H
#define BADGE_DOOM_H
#include "../../doom/doom_api.h"

#define DOOM_FLASH 0x105000u
extern u32 doom_mapped(u32 addr) __asm__("sdfile_flash_addr2cpu_addr") __attribute__((weak));
extern void doom_set_dog(u32 time) __asm__("wdt_init");
extern void doom_feed_dog(void) __asm__("wdt_clear");
extern u32 doom_heap(void) __asm__("xPortGetPhysiceMemorySize") __attribute__((weak));
extern bool doom_reset_why(int source) __asm__("is_reset_source") __attribute__((weak));
extern volatile u8 g_badge_adkey_kv;
#ifndef DOOM_CODE_FROM
#define DOOM_CODE_FROM 0x0C000000u      /* where names can be */
#define DOOM_CODE_END  0x0C100000u
#endif

/* The engine's picture, in memory taken from the cache. */
/* The SDK keeps this part of memory for records that should outlive a restart. */
doom_note_t doom_note __attribute__((section(".debug_record")));
static u8 g_doom_screen[DOOM_SCREEN] __attribute__((section(".dch_ram_bss"), aligned(4)));

#include "badge_crash.h"

#define DOOM_CLOCK 192                  /* MHz while Doom runs */
extern int clock_force_lock(const char *name, u32 clk) __attribute__((weak));
extern u32 clk_get(const char *name);

static lv_obj_t *g_doom_scr, *g_doom_lbl, *g_doom_keytgt;
static lv_timer_t *g_doom_timer;
static lv_disp_drv_t *g_doom_drv;       /* the way to the screen */
static struct {
    u8 state;                           /* 0 = a message, 1 = about to start, 2 = running */
    u8 let_go, was_playing, frames, select;
    u32 select_from;
    int top, end;                       /* rows that are being sent */
    u32 from;                           /* when the game began */
    volatile u32 shown;                 /* when the last picture was */
    void *parts[3];                     /* the memory for the engine */
} g_doom;

void doom_rest(void) { os_time_dly(1); }
unsigned doom_ms(void) { return lv_tick_get(); }
unsigned doom_us(void) { return scr_us(); }
unsigned doom_memory(void) { return doom_heap ? doom_heap() : 0; }
unsigned doom_sound_restarts(void) { return g_snd_restarts; }
unsigned char doom_sound_story(int i, unsigned *value) { u32 v = 0; u8 c = snd_story(i, &v); *value = v; return c; }
void doom_sound_again(void) { g_snd_again = 1; }

/* ---- When it goes wrong --------------------------------------------------------- */

/* Writes lines of text right to the screen. LVGL is not to be used while Doom runs. */
static void doom_say(const char *const *line, int lines, int scale)
{
    lv_disp_drv_t *drv = g_doom_drv;
    lv_color_t *to = drv->draw_buf->buf1;
    int most = (int)LV_MIN(drv->draw_buf->size / 240, 240), step = 7 * scale + 2, top = 120 - lines * step / 2;
    g_scr.sending = 0;
    scr_set_area(0, 239, 0, 239);
    for (int y = 0; y < 240; y += most) {
        mz_strip_t s = { to, y, LV_MIN(y + most, 240) };
        memset(to, 0, (size_t)(s.y1 - y) * 240 * sizeof(*to));
        for (int i = 0; i < lines; i++) { mz_write(&s, line[i], top + i * step, scale, lv_color_white()); }
        if (drv->clean_dcache_cb) { drv->clean_dcache_cb(drv); }
        g_scr_sent = 0;
        if (!y) { scr_start((u8 *)to, 0, 239, 0, s.y1 - 1); } else { scr_continue((u8 *)to, 0, 239, y, s.y1 - 1); }
        u32 from = scr_us();
        while (!g_scr_sent && scr_us() - from < 12000) { }
    }
}

/* If the engine was made with TRACE=1: the names of the last functions, newest first, in capitals as the letters above need. */
static int doom_trail(char out[][28], int most)
{
    volatile doom_note_t *note = DOOM_NOTE;
    int n = 0;
    for (unsigned i = 1; i <= DOOM_TRAIL && i <= note->count && n < most; i++) {
        const char *name = note->at[(note->count - i) % DOOM_TRAIL];
        u32 at = (u32)(uintptr_t)name;
        if (at < DOOM_CODE_FROM || at >= DOOM_CODE_END) { continue; }
        int k = 0;
        for (; k < 27 && name[k] > ' ' && name[k] < 127; k++) {
            char c = name[k];
            out[n][k] = c >= 'a' && c <= 'z' ? c - 32 : c == '_' ? ' ' : c;
        }
        out[n][k] = 0;
        if (k && (!n || strcmp(out[n], out[n - 1]))) { n++; }
    }
    return n;
}

static void doom_report(const char *title, const char *detail)
{
    static char trail[DOOM_TRAIL][28], frames[28];
    const char *line[4 + DOOM_TRAIL] = { title, detail, frames, "" };
    lv_snprintf(frames, sizeof(frames), "FRAME %u", DOOM_NOTE->frames);
    int n = doom_trail(trail, 7);
    for (int i = 0; i < n; i++) { line[4 + i] = trail[i]; }
    DOOM_NOTE->mark = 0;                /* it has been told */
    doom_say(line, 4 + n, 2);
    for (int i = 0; i < 2500; i++) {
        doom_feed_dog();
        os_time_dly(1);
    }
    cpu_reset();
    for (;;) { }
}

void doom_stopped(const char *why, int number)
{
    char what[28];
    const char *name = strrchr(why, '/');
    g_snd_doom = 0;
    lv_snprintf(what, sizeof(what), "%s %d", name ? name + 1 : why, number);
    for (char *c = what; *c; c++) { if (*c >= 'a' && *c <= 'z') { *c -= 32; } else if (*c == '_') { *c = ' '; } }
    doom_report("DOOM STOPPED", what);
}

/* Called by the sound task, which goes before Doom: is there still a new picture now and then? */
static void doom_watch(void)
{
    doom_feed_dog();
    if (lv_tick_elaps(g_doom.shown) < 3000) { return; }
    g_snd_doom = 0;
    doom_report("DOOM IS STUCK", "");
}

static void doom_leave(void)
{
    DOOM_NOTE->mark = 0;
    g_run.mark = RUN_LEFT;
    cpu_reset();
}

/* ---- Controller ---------------------------------------------------------------- */

int doom_pad(int *ahead, int *aside, int *turn)
{
    int keys = 0;
    *ahead = *aside = *turn = 0;
    /* A button on the pin itself leaves the game, once the press that started it is over. */
    if (g_badge_adkey_kv == NO_KEY) { g_doom.let_go = 1; }
    else if (g_doom.let_go) { doom_leave(); }
    badge_pad_service();
    if (badge_pad_phase() != XPAD_READY) { return 0; }
    u8 raw[16];
    badge_pad_raw(raw);
    *aside = mz_stick(&raw[0]);
    *ahead = -mz_stick(&raw[2]);
    *turn = mz_stick(&raw[4]);
    u8 hat = raw[12];                   /* 1 = up, then clockwise */
    if (hat == 8 || hat == 1 || hat == 2) { keys |= DOOM_KEY_UP; }
    if (hat >= 4 && hat <= 6) { keys |= DOOM_KEY_DOWN; }
    if (hat >= 2 && hat <= 4) { keys |= DOOM_KEY_RIGHT; }
    if (hat >= 6 && hat <= 8) { keys |= DOOM_KEY_LEFT; }
    if ((raw[11] & 3) || raw[10] > 100 || (raw[13] & 1)) { keys |= DOOM_KEY_FIRE; }     /* RT, A */
    if (raw[13] & 0x0A) { keys |= DOOM_KEY_USE; }                                       /* B, X */
    if (raw[13] & 0x90) { keys |= DOOM_KEY_NEXT; }                                      /* Y, RB */
    if (raw[13] & 0x40) { keys |= DOOM_KEY_LAST; }                                      /* LB */
    if ((raw[9] & 3) || raw[8] > 100) { keys |= DOOM_KEY_RUN; }                         /* LT */
    if (raw[14] & 8) { keys |= DOOM_KEY_MENU; }                                         /* start */
    u8 select = raw[14] & 4;                                    /* tap = map, hold = leave */
    if (select && !g_doom.select) { g_doom.select_from = lv_tick_get(); }
    if (select && lv_tick_elaps(g_doom.select_from) > 1500) { doom_leave(); }
    if (!select && g_doom.select) { keys |= DOOM_KEY_MAP; }
    g_doom.select = select;
    return keys;
}

/* ---- Picture -------------------------------------------------------------------
 * The engine makes 160 by 128, the lower quarter being the status bar, in two parts: the
 * first 96 rows and then the rest. The map goes across the middle at one and a half times
 * the size and the bar below it at its own, so that it fits. Menus and the like are drawn as
 * one picture that is small enough to see all of. The game itself: see doom_show_view(). */
typedef struct { short top, end, from, left, wide, step; } doom_part_t;    /* step: 1/256 of a row */
static const doom_part_t doom_parts[2][2] = {
    { { 40, 160, 0, 20, 200, 205 }, { 160, 200, 96, 20, 200, 205 } },
    { { 28, 172, 0, 0, 240, 171 }, { 172, 204, 96, 40, 160, 256 } },
};

static void doom_draw(lv_color_t *to, const doom_part_t *p, const u8 *rows, const u16 *colors, int y0, int y1)
{
    memset(to, 0, (size_t)(y1 - y0) * 240 * sizeof(*to));
    for (int y = LV_MAX(y0, p->top); y < LV_MIN(y1, p->end); y++) {
        const u8 *row = rows + ((y - p->top) * p->step >> 8) * 160;
        u16 *out = (u16 *)to + (y - y0) * 240 + p->left;
        if (p->wide == 160) {
            for (int x = 0; x < 160; x++) { out[x] = colors[row[x]]; }
        } else if (p->wide == 240) {            /* 2 dots become 3 */
            for (int x = 0; x < 80; x++, row += 2, out += 3) {
                u16 a = colors[row[0]], b = colors[row[1]];
                out[0] = a;
                out[1] = (u16)(((a & 0xF7DE) >> 1) + ((b & 0xF7DE) >> 1));
                out[2] = b;
            }
        } else {
            for (int x = 0; x < p->wide; x++) { out[x] = colors[row[x * p->step >> 8]]; }
        }
    }
}

/* After each picture. */
static void doom_shown(void)
{
    g_doom.shown = lv_tick_get();
    DOOM_NOTE->frames++;
    u32 seconds = lv_tick_elaps(g_doom.from) / 1000;
    if (seconds != g_crash_seconds) { run_battery(); }
    g_crash_seconds = g_run.seconds = seconds;
    if (g_doom.frames < 255) { g_doom.frames++; }
    else { g_doom.frames = 128; }
    doom_feed_dog();
    if (g_doom.frames & 1) { os_time_dly(1); }      /* the rest of the pin needs a turn too */
}

void doom_show(const u8 *rows, const u16 *colors, int first, int last, int playing)
{
    (void)last;
    lv_disp_drv_t *drv = g_doom_drv;
    lv_disp_draw_buf_t *mem = drv->draw_buf;
    lv_color_t *bufs[2] = { mem->buf1, mem->buf2 ? mem->buf2 : mem->buf1 };
    int most = (int)LV_MIN(mem->size / 240, 240), part = first > 0;
    const doom_part_t *p = &doom_parts[playing != 0][part];
    if (!part) {
        /* When the layout changes, the edges have to be cleared as well. */
        int all = g_doom.frames < 2 || playing != g_doom.was_playing;
        g_doom.was_playing = (u8)playing;
        g_doom.top = all ? 0 : p->top;
        g_doom.end = all ? 240 : doom_parts[playing != 0][1].end;
        scr_finish();
        scr_sync();
        scr_set_area(0, 239, g_doom.top, g_doom.end - 1);
    }
    int end = part ? g_doom.end : p->end;
    for (int y = part ? p->top : g_doom.top, turn = 0; y < end; y += most, turn ^= 1) {
        int y1 = LV_MIN(y + most, end);
        if (bufs[0] == bufs[1]) { scr_finish(); }
        doom_draw(bufs[turn], p, rows, colors, y, y1);
        scr_finish();
        if (drv->clean_dcache_cb) { drv->clean_dcache_cb(drv); }
        g_scr_sent = 0;
        if (y == g_doom.top) { scr_start((u8 *)bufs[turn], 0, 239, y, y1 - 1); }
        else { scr_continue((u8 *)bufs[turn], 0, 239, y, y1 - 1); }
        g_scr.sending = 1;
    }
    scr_finish();
    if (part) { doom_shown(); }
}

/* The view is 160 by 120 and fills the screen: 2 dots become 3, and each row is sent twice.
 * The bar, 160 by 32 at its own size, lies on top where the round screen is still wide enough. */
void doom_show_view(const u8 *view, const u8 *bar, const u16 *colors)
{
    enum { BAR = 172, BAR_END = BAR + 32 };
    lv_disp_drv_t *drv = g_doom_drv;
    lv_disp_draw_buf_t *mem = drv->draw_buf;
    lv_color_t *bufs[2] = { mem->buf1, mem->buf2 ? mem->buf2 : mem->buf1 };
    int most = (int)LV_MIN(mem->size / 240, 240);
    g_doom.was_playing = 2;
    scr_finish();
    scr_sync();
    scr_set_area(0, 239, 0, 239);
    for (int y = 0, turn = 0; y < 240; y += most, turn ^= 1) {
        int y1 = LV_MIN(y + most, 240);
        if (bufs[0] == bufs[1]) { scr_finish(); }
        u16 *out = (u16 *)bufs[turn];
        for (int row = y; row < y1; row++, out += 240) {
            if ((row & 1) && row > y && !(row > BAR && row <= BAR_END)) {
                memcpy(out, out - 240, 240 * sizeof(*out));
                continue;
            }
            const u8 *from = view + row / 2 * 160;
            u16 *to = out;
            for (int x = 0; x < 80; x++, from += 2, to += 3) {
                u16 a = colors[from[0]], b = colors[from[1]];
                to[0] = a;
                to[1] = (u16)(((a & 0xF7DE) >> 1) + ((b & 0xF7DE) >> 1));
                to[2] = b;
            }
            if (row >= BAR && row < BAR_END) {
                const u8 *dots = bar + (row - BAR) * 160;
                for (int x = 0; x < 160; x++) { out[40 + x] = colors[dots[x]]; }
            }
        }
        scr_finish();
        if (drv->clean_dcache_cb) { drv->clean_dcache_cb(drv); }
        g_scr_sent = 0;
        if (!y) { scr_start((u8 *)bufs[turn], 0, 239, y, y1 - 1); }
        else { scr_continue((u8 *)bufs[turn], 0, 239, y, y1 - 1); }
        g_scr.sending = 1;
    }
    scr_finish();
    doom_shown();
}

/* The engine's own memory is LVGL's: only this task uses LVGL, it does not come back, and leaving
 * Doom restarts the pin. So all of its memory is emptied. From here on no page, label or timer
 * exists, and only g_doom_drv says how to reach the screen. What else Doom needs comes from the
 * memory that the speaker and Bluetooth need as well, so it takes as little of that as it can. */
static void *doom_take_room(void)
{
    lv_mem_deinit();                    /* empties it and sets it up again */
    return lv_mem_alloc(DOOM_ROOM);
}

/* ---- Starting ------------------------------------------------------------------ */

/* Doom is always busy. Every task of the firmware (20 and up) has to come before it, or they
 * fall behind: in the menu's task, at 23, it left Bluetooth and the rest too little time. */
#define DOOM_PRIORITY 19
static void doom_task(void *arg)
{
    (void)arg;
    doom_run(g_doom.parts[0], g_doom_screen, g_doom.parts[1], g_doom.parts[2]);
}

static void doom_tick(lv_timer_t *timer)
{
    lv_timer_pause(timer);
    if (g_doom.state != 1 || lv_scr_act() != g_doom_scr) { return; }
    u8 *view = malloc(DOOM_VIEW), *tables = view ? malloc(DOOM_TABLES) : NULL;
    u32 at = (u32)(uintptr_t)tables;
    if (!tables || at > 0x800000u || (u32)(uintptr_t)view > 0x800000u || ((at | (u32)(uintptr_t)view) & 3)) {
        if (tables) { free(tables); }
        if (view) { free(view); }
        lv_label_set_text_fmt(g_doom_lbl, "Not enough memory\n%X, %d K free\n\nRestart the pin\nand try again", (unsigned)at,
                              doom_heap ? (int)(doom_heap() / 1024) : -1);
        return;
    }
    if (!g_scr.quick) { scr_init(); }
    g_scr.lost_now = 0;
    g_doom_drv = lv_disp_get_default()->driver;
    g_doom.state = 2;
    memset((void *)DOOM_NOTE, 0, sizeof(doom_note_t));
    DOOM_NOTE->mark = doom_data_mark();
    /* This memory was only tried in words so far. The engine writes single dots. */
    volatile u8 *dots = g_doom_screen;
    int bad = 0;
    for (int i = 0; i < DOOM_SCREEN; i++) { dots[i] = (u8)(i * 7 + i / 251); }
    for (int i = 0; i < DOOM_SCREEN; i++) { bad += dots[i] != (u8)(i * 7 + i / 251); }
    if (bad) { doom_stopped("SCREEN MEMORY", bad); }
    const char *const wait[] = { "DOOM", "", "LOADING" };
    doom_say(wait, 3, 4);
    void *room = doom_take_room();
    if (!room || (u32)(uintptr_t)room > 0x700000u) { doom_stopped("ENGINE MEMORY", 0); }
    doom_set_dog(13);                   /* 8 s: if everything stops, the pin restarts by itself */
    crash_dog_tells();
    /* The menu keeps the processor at its limit, 288 MHz. There its core gets its power without a
     * regulator of its own, and Doom, unlike the menu, never rests. */
    if (clock_force_lock) { clock_force_lock("doom", DOOM_CLOCK * 1000000u); }
    run_start(clk_get("sys") / 1000000u);
    g_doom.from = lv_tick_get();
    g_doom.shown = lv_tick_get();
    snd_play(SND_NEXT);                 /* opens the speaker */
    g_snd_doom = 1;
    g_doom.parts[0] = room;
    g_doom.parts[1] = view;
    g_doom.parts[2] = tables;
    if (os_task_create(doom_task, NULL, DOOM_PRIORITY, 2304, 0, "badge_doom")) { doom_stopped("NO TASK", 0); }
    for (;;) { os_time_dly(100); }      /* the menu is over */
}

static void doom_open_cb(lv_event_t *e)
{
    (void)e;
    const u32 *data = doom_mapped ? (const u32 *)(uintptr_t)doom_mapped(DOOM_FLASH) : NULL;
    char crash[260];
    memset(&g_doom, 0, sizeof(g_doom));
    char why[80];                       /* the chip's own numbers for the last restart */
    int len = lv_snprintf(why, sizeof(why), "restart"), itself = 0;
    for (int i = 0; doom_reset_why && i < 64 && len < 60; i++) {
        if (doom_reset_why(i)) { len += lv_snprintf(why + len, sizeof(why) - len, " %d", i); itself |= i == 19 || i == 25; }
    }
    if (crash_kind) { lv_snprintf(why + len, sizeof(why) - len, "%s", crash_kind(1) ? " crash" : crash_kind(2) ? " assert" : ""); }
    if (run_page(crash, sizeof(crash), itself, why) || crash_page(crash, sizeof(crash))) {     /* one page each time that this is opened */
        lv_label_set_text(g_doom_lbl, crash);
    } else if (!data || (u32)(uintptr_t)data != doom_data_start()) {
        lv_label_set_text_fmt(g_doom_lbl, "Wrong address\n%X\n%X", (unsigned)(uintptr_t)data, doom_data_start());
    } else if (data[0] != doom_data_mark()) {
        lv_label_set_text(g_doom_lbl, "The game data\nis not here yet\n\nRun bg02_doom.py\non your PC");
    } else if (badge_pad_phase() != XPAD_READY) {
        lv_label_set_text_fmt(g_doom_lbl, "Connect the\ncontroller first\n\n%s", why);
    } else {
        lv_label_set_text(g_doom_lbl, "DOOM\n\nloading...");
        g_doom.state = 1;
    }
    lv_scr_load(g_doom_scr);
    kp_set_one(g_doom_keytgt);          /* button 1 = back */
    if (g_doom.state) {
        lv_timer_reset(g_doom_timer);
        lv_timer_resume(g_doom_timer);
    }
}

static void doom_back_cb(lv_event_t *e)
{
    g_doom.state = 0;
    games_open_cb(e);
}

static void doom_build(void)
{
    g_doom_scr = game_screen();
    lv_obj_add_event_cb(g_doom_scr, doom_back_cb, LV_EVENT_SHORT_CLICKED, NULL);
    g_doom_lbl = game_label(g_doom_scr, 34, 0xFFFFFF, LV_FONT_DEFAULT);
    g_doom_keytgt = lv_btn_create(g_doom_scr);
    lv_obj_set_size(g_doom_keytgt, 1, 1);
    lv_obj_align(g_doom_keytgt, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_set_style_opa(g_doom_keytgt, LV_OPA_TRANSP, 0);
    lv_obj_add_event_cb(g_doom_keytgt, doom_back_cb, LV_EVENT_SHORT_CLICKED, NULL);
    g_doom_timer = lv_timer_create(doom_tick, 300, NULL);
    lv_timer_pause(g_doom_timer);
}
#endif
