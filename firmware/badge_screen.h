/* Sends pictures to the BG02's screen without tearing. Included once, by badge_games.h.
 *
 * The board has no wire that says when the screen starts a new picture, but the screen
 * can be asked which line it is showing. A frame is sent from top to bottom just behind
 * that line, so the two never cross. If the answers make no sense, a few pins are checked
 * for a signal after all, and without one, frames are simply sent at once, as before. The names in quotes are the SDK's own; giving them our own names
 * here keeps clear of its headers. A weak one is zero if the firmware does not have it. */
#ifndef BADGE_SCREEN_H
#define BADGE_SCREEN_H

extern void scr_read_cmd(u32 cmd, u8 *buf, u8 len) __asm__("lcd_read_cmd");
extern void scr_set_area(int x0, int x1, int y0, int y1) __asm__("lcd_set_draw_area");
extern void scr_start(u8 *buf, int x0, int x1, int y0, int y1) __asm__("lcd_draw_kistart");
extern void scr_continue(u8 *buf, int x0, int x1, int y0, int y1) __asm__("lcd_draw_continue");
extern void scr_on_sent(void (*sent)(int err)) __asm__("lcd_draw_set_callback") __attribute__((weak));
extern u32 scr_clock(void) __asm__("get_system_us") __attribute__((weak));
extern void scr_wait_sent(void) __asm__("lcd_wait_busy");
extern void scr_delay_us(u32 us) __asm__("udelay");
extern volatile u32 g_bg02_lcd_id;

enum { SCR_NEW, SCR_SYNC, SCR_NONE, SCR_SLOW };
#define SCR_SAMPLES 96
#define SCR_PINS 3
static struct {
    u8 quick, lost_now;                 /* wait for the driver's call; how many in a row did not come */
    int lost;                           /* and in all */
    u8 state, len, shift, sending, missed;
    u8 pin;                             /* 1 to 3 = PC0 to PC2 says when a picture starts */
    u8 gap;                             /* what the pin says between pictures */
    u8 edges[SCR_PINS];                 /* what the pins did, for the Test screen */
    u16 mask, said[8];                  /* and some of the screen's answers */
    int lines;                          /* how many the screen counts per picture */
    int period;                         /* time per picture, in tenths of a ms */
    int send;                           /* time to send a frame, in sixteenths of a ms */
    int draw;                           /* time to draw one, the same */
    int fps;                            /* in tenths */
    u32 fps_from, fps_frames;
} g_scr = { .send = 22 * 16 };
static u32 g_scr_seen[SCR_SAMPLES];

static u32 scr_ask(void)
{
    u8 b[4] = { 0 };
    scr_read_cmd(0x45, b, g_scr.len);
    return (u32)b[0] << 24 | (u32)b[1] << 16 | (u32)b[2] << 8 | b[3];
}

static int scr_line(void) { return (int)(scr_ask() >> g_scr.shift & g_scr.mask); }

/* Find the line number in the samples. Returns how many of them fit. */
static int scr_search(int best)
{
    for (int i = 0; i < 2 * 23; i++) {
        int shift = i / 2, top = 0, moves = 0, fits = 0, wraps = 0, last = 0;
        u16 mask = i & 1 ? 0x1ff : 0x3ff;
        for (int k = 0; k < SCR_SAMPLES; k++) {
            int v = (int)(g_scr_seen[k] >> shift & mask), step = v - last;
            last = v;
            top = LV_MAX(top, v);
            if (!k) { continue; }
            if (step >= 0 && step <= 80) { fits++; moves += step > 0; }
            else if (step < -120) { fits++; moves++; wraps++; }
        }
        if (top >= 235 && top < 470 && wraps && wraps < 16 && moves > SCR_SAMPLES / 2
            && fits > SCR_SAMPLES - 6 && fits > best) {
            best = fits;
            g_scr.shift = (u8)shift;
            g_scr.mask = mask;
            /* Some screens rest at one number between pictures. */
            g_scr.lines = (top + 1) * (SCR_SAMPLES - 1) / moves;
        }
    }
    return best;
}

/* Count pictures for 0.4 s, by line numbers or by a pin. */
static void scr_time(void)
{
    int wraps = -1, last = g_scr.pin ? !g_scr.gap : scr_line();
    u32 start = lv_tick_get(), first = start, end = start;
    while (lv_tick_elaps(start) < 400) {
        scr_delay_us(g_scr.pin ? 50 : 200);
        int v = g_scr.pin ? !!gpio_read(IO_PORTC_00 + g_scr.pin - 1) : scr_line();
        if (g_scr.pin ? last == g_scr.gap && v != last : v < last - 120) {
            end = lv_tick_get();
            if (++wraps == 0) { first = end; }
        }
        last = v;
    }
    g_scr.period = wraps > 0 ? (int)(end - first) * 10 / wraps : 0;
    if (wraps >= 5 && g_scr.period >= 80 && g_scr.period <= 500) { g_scr.state = SCR_SYNC; }
}

/* Learn where in the answer the line number is, how far it counts and how fast.
 * Takes about half a second, once. */
static void scr_learn(void)
{
    int best = 0, best_len = 0;
    g_scr.state = SCR_NONE;
    for (int len = 2; len <= 4; len++) {
        g_scr.len = (u8)len;
        for (int i = 0; i < SCR_SAMPLES; i++) {
            g_scr_seen[i] = scr_ask();
            scr_delay_us(500);
        }
        if (len == 2) {
            for (int i = 0; i < 8; i++) { g_scr.said[i] = (u16)(g_scr_seen[i * 4] >> 16); }
        }
        int fits = scr_search(best);
        if (fits > best) { best = fits; best_len = len; }
    }
    g_scr.len = (u8)LV_MAX(best_len, 2);
    if (best) { scr_time(); }
    if (g_scr.state == SCR_SYNC) { return; }

    /* Otherwise look for a wire from the screen that pulses once per picture. The SDK's
     * boards have it on PC0; this board uses PC3 for something else. */
    for (int i = 0; i < SCR_PINS; i++) {
        int pin = IO_PORTC_00 + i, last, high = 0;
        gpio_set_mode(IO_PORT_SPILT(pin), PORT_INPUT_PULLUP_10K);
        scr_delay_us(100);
        last = !!gpio_read(pin);
        for (int k = 0; k < 1000; k++) {        /* at least 0.1 s */
            scr_delay_us(100);
            int v = !!gpio_read(pin);
            if (v != last && g_scr.edges[i] < 255) { g_scr.edges[i]++; }
            last = v;
            high += v;
        }
        if (!g_scr.pin && g_scr.edges[i] >= 8 && g_scr.edges[i] <= 40) {
            g_scr.pin = (u8)(i + 1);
            g_scr.gap = high < 500;     /* the gap is the shorter part */
            scr_time();
            if (g_scr.state != SCR_SYNC) { g_scr.pin = 0; }
            g_scr.lines = 320;          /* close enough: the pin gives the start only */
        }
    }
}

/* Wait until a frame can be sent without meeting the line that is being shown. */
static void scr_sync(void)
{
    if (g_scr.state == SCR_NEW) { scr_learn(); }
    if (g_scr.state != SCR_SYNC && g_scr.state != SCR_SLOW) { return; }
    int n = g_scr.lines, top = g_bg02_lcd_id == 0x985300 && !g_scr.pin ? 40 : 0;
    int send = g_scr.send * 10 / 16 * n / g_scr.period;     /* in lines */
    int from = top + 35 + LV_MAX(0, 240 - send);
    int to = LV_MIN(n - 2, top + n + 230 - send);
    g_scr.state = to < from + 12 ? SCR_SLOW : SCR_SYNC;
    if (g_scr.state == SCR_SLOW) { return; }
    u32 start = lv_tick_get();
    if (g_scr.pin) {
        int last = !g_scr.gap;
        for (int i = 0; i < 4000 && lv_tick_elaps(start) < 70; i++) {
            int v = !!gpio_read(IO_PORTC_00 + g_scr.pin - 1);
            if (last == g_scr.gap && v != last) {       /* the first line; let some go by */
                scr_delay_us((u32)(from * g_scr.period * 100 / n));
                g_scr.missed = 0;
                return;
            }
            last = v;
            scr_delay_us(30);
        }
    } else {
        for (int i = 0; i < 4000 && lv_tick_elaps(start) < 70; i++) {
            int v = scr_line();
            if (v >= from && v < to) { g_scr.missed = 0; return; }
            scr_delay_us(40);
        }
    }
    if (++g_scr.missed > 20) { g_scr.state = SCR_NONE; }
}

static u32 scr_us(void) { return scr_clock ? scr_clock() : lv_tick_get() * 1000; }

static volatile u8 g_scr_sent;
static void scr_sent_cb(int err) { (void)err; g_scr_sent = 1; }

/* A frame is sent in strips: start each one, then draw the next while it goes out. The
 * screen is told once per frame where the picture goes; later strips just continue it. */
static void scr_finish(void)
{
    if (!g_scr.sending) { return; }
    g_scr.sending = 0;
    if (g_scr.quick) {
        /* The SDK's own wait sleeps until the next 10 ms tick, for a strip that takes one. */
        u32 start = scr_us();
        while (!g_scr_sent && scr_us() - start < 12000) { }
        if (g_scr_sent) { g_scr.lost_now = 0; return; }
        /* One can go missing, or the driver forget whom to call after a rest: ask again. */
        g_scr.lost++;
        if (++g_scr.lost_now >= 30) { g_scr.quick = 0; }
        scr_on_sent(scr_sent_cb);
    }
    scr_wait_sent();
}

/* The same for what LVGL draws: the menus and the other games. */
static void scr_flush(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color)
{
    scr_finish();
    g_scr_sent = 0;
    scr_set_area(area->x1, area->x2, area->y1, area->y2);
    scr_start((u8 *)color, area->x1, area->x2, area->y1, area->y2);
    g_scr.sending = 1;
    scr_finish();
    lv_disp_flush_ready(drv);
}

static void scr_init(void)
{
    if (!scr_on_sent || !scr_clock) { return; }
    scr_on_sent(scr_sent_cb);
    g_scr.quick = 1;
    lv_disp_get_default()->driver->flush_cb = scr_flush;
}

static void scr_send(lv_disp_drv_t *drv, lv_color_t *strip, int y0, int y1)
{
    scr_finish();
    if (drv->clean_dcache_cb) { drv->clean_dcache_cb(drv); }
    g_scr_sent = 0;
    if (!y0) {
        scr_set_area(0, 239, 0, 239);
        scr_start((u8 *)strip, 0, 239, 0, y1 - 1);
    } else {
        scr_continue((u8 *)strip, 0, 239, y0, y1 - 1);
    }
    g_scr.sending = 1;
}

static void scr_count(u32 sent_from, u32 draw_us)
{
    int send = (int)LV_MIN((scr_us() - sent_from) / 63, 3200);     /* 62.5 us each, nearly */
    g_scr.send += (send - g_scr.send) / 8;
    g_scr.draw += ((int)LV_MIN(draw_us / 63, 3200) - g_scr.draw) / 8;
    g_scr.fps_frames++;
    u32 ms = lv_tick_elaps(g_scr.fps_from);
    if (ms >= 2000) {
        if (ms < 3000) { g_scr.fps = (int)(g_scr.fps_frames * 10000 / ms); }
        g_scr.fps_from = lv_tick_get();
        g_scr.fps_frames = 0;
    }
}
#endif
