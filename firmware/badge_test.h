/* The Pin test screen: how much room there is for something bigger. Only reads.
 * Included once, by badge_games.h. */
#ifndef BADGE_TEST_H
#define BADGE_TEST_H

extern u32 test_flash_read(u8 *buf, u32 addr, u32 len) __asm__("sfc_read");
extern u32 test_heap_pages(void) __asm__("xPortGetPhysiceMemorySize") __attribute__((weak));
extern int test_clock(const char *name) __asm__("clk_get") __attribute__((weak));
extern u32 test_mapped(u32 addr) __asm__("sdfile_flash_addr2cpu_addr") __attribute__((weak));

/* Memory taken from the caches for the SDK's own menus, which this firmware does not use. */
extern u32 test_extra_a[] __asm__("icache_ram_bss_remain_begin"), test_extra_a_end[] __asm__("icache_ram_bss_remain_end");
extern u32 test_extra_b[] __asm__("dcache_ram_bss_remain_begin"), test_extra_b_end[] __asm__("dcache_ram_bss_remain_end");

#define TEST_STOCK 0x104000u            /* the factory's pictures */
#define TEST_DATA  0x18d000u            /* its other data */
#define TEST_END   0x1dd000u            /* updates use what follows */

static lv_obj_t *g_test_scr, *g_test_lbl, *g_test_btns[2];
static lv_timer_t *g_test_timer;
static struct {
    u8 stage;                           /* 0 = the safe tests; the More button does the rest */
    u32 at, read_us, blank[2], wait_from;
    int rows, step_us[3];               /* one strip the old way: place, start, wait */
    int way[4], calls;                  /* a whole frame, each way, in tenths of a ms */
    int block, direct, direct_ms, extra[2];
} g_test;

static int test_kb(u32 (*ask)(void)) { return ask ? (int)(ask() / 1024) : -1; }

static void test_show(const char *doing)
{
    static const char *const sync[] = { "not tried", "in sync", "no sync", "too slow" };
    static const char *const direct[] = { "", "none", "differs", "ok" };
    char text[320];
    u32 done = g_test.at - TEST_STOCK;
    int speed = g_test.read_us > 1000 ? (int)(done / (g_test.read_us / 1000)) : 0;     /* KB/s */
    int pos = lv_snprintf(text, sizeof(text), "free %d K  %d MHz\n", test_kb(test_heap_pages),
                          test_clock ? test_clock("sys") / 1000000 : -1);
    if (g_test.at < TEST_END) {
        pos += lv_snprintf(text + pos, sizeof(text) - pos, "reading %d%%\n",
                           (int)(done * 100 / (TEST_END - TEST_STOCK)));
    } else {
        pos += lv_snprintf(text + pos, sizeof(text) - pos, "blank %d + %d K  %d K/s\n",
                           (int)g_test.blank[0], (int)g_test.blank[1], speed);
    }
    pos += lv_snprintf(text + pos, sizeof(text) - pos, "screen %s %d Hz %d/%d\nmaze %d fps, %d + %d ms\n",
                       sync[g_scr.state], g_scr.period ? 10000 / g_scr.period : 0, g_scr.lines, g_scr.pin,
                       g_scr.fps / 10, g_scr.draw / 16, g_scr.send / 16);
    if (g_scr.state == SCR_NONE && g_test.stage < 4) {
        const u16 *s = g_scr.said;
        pos += lv_snprintf(text + pos, sizeof(text) - pos, "%04X %04X %04X %04X\n%04X %04X %04X %04X\n",
                           s[0], s[1], s[2], s[3], s[4], s[5], s[6], s[7]);
        pos += lv_snprintf(text + pos, sizeof(text) - pos, "%06X  pins %d %d %d\n", (unsigned)g_bg02_lcd_id,
                           g_scr.edges[0], g_scr.edges[1], g_scr.edges[2]);
    }
    if (doing) {
        lv_snprintf(text + pos, sizeof(text) - pos, "%s", doing);
    } else if (g_test.stage >= 2) {
        pos += lv_snprintf(text + pos, sizeof(text) - pos, "block %d K  direct %s %d ms", g_test.block,
                           direct[g_test.direct], g_test.direct_ms);
        if (g_test.stage >= 4) {
            pos += lv_snprintf(text + pos, sizeof(text) - pos, "\n%d rows %d %d %d us\n%d %d %d %d ms/10\ncalls %d lost %d %s",
                        g_test.rows, g_test.step_us[0], g_test.step_us[1], g_test.step_us[2], g_test.way[0],
                        g_test.way[1], g_test.way[2], g_test.way[3], g_test.calls, g_scr.lost, g_scr.quick ? "quick" : "");
            if (g_test.stage == 5) {
                lv_snprintf(text + pos, sizeof(text) - pos, "\nextra %d + %d K", g_test.extra[0], g_test.extra[1]);
            }
        }
    }
    lv_label_set_text(g_test_lbl, text);
}

/* The screen's own memory, which is idle between frames. Its size differs per build. */
static u8 *test_buffer(u32 *size)
{
    lv_disp_draw_buf_t *mem = lv_disp_get_default()->driver->draw_buf;
    *size = LV_MIN(mem->size * sizeof(lv_color_t), 4096) & ~255u;
    return mem->flushing || !*size ? NULL : mem->buf1;
}

static int test_blank(const u8 *p, u32 len)
{
    while (len && *p == 0xff) { p++; len--; }
    return !len;
}

/* One dark frame, a strip at a time. Way 0 places every strip by itself, as LVGL does
 * here. Way 1 places the frame and continues it. Way 2 does so and waits for the driver's
 * call instead of asking it. */
static void test_frame(int way, u8 *buf, int rows)
{
    for (int y = 0; y < 240; y += rows) {
        int end = LV_MIN(y + rows, 240) - 1;
        u32 a = scr_us(), b, c;
        g_scr_sent = 0;
        if (!way) {
            scr_set_area(0, 239, y, end);
        } else if (!y) {
            scr_set_area(0, 239, 0, 239);
        }
        b = scr_us();
        if (!way || !y) { scr_start(buf, 0, 239, y, end); } else { scr_continue(buf, 0, 239, y, end); }
        c = scr_us();
        if (way == 2) {
            while (!g_scr_sent && scr_us() - c < 40000) { }
            g_test.calls += g_scr_sent;
            if (!g_scr_sent) { scr_wait_sent(); }
        } else {
            scr_wait_sent();
        }
        if (!way) {
            g_test.step_us[0] = (int)(b - a);
            g_test.step_us[1] = (int)(c - b);
            g_test.step_us[2] = (int)(scr_us() - c);
        }
    }
}

static void test_screen(void)
{
    lv_disp_draw_buf_t *mem = lv_disp_get_default()->driver->draw_buf;
    u8 quick = g_scr.quick;
    int rows = g_test.rows = (int)LV_MIN(mem->size / 240, 240), big = 64;
    if (rows < 1) { return; }
    scr_finish();
    memset(mem->buf1, 0, (size_t)rows * 480);
    for (int way = 0; way < 3; way++) {
        if (way == 2) {
            if (!scr_on_sent || !scr_clock) { break; }
            scr_on_sent(scr_sent_cb);
        }
        u32 start = scr_us();
        g_test.calls = 0;
        for (int i = 0; i < 4; i++) { test_frame(way, mem->buf1, rows); }
        g_test.way[way] = (int)(scr_us() - start) / 400;
    }
    if (g_test.calls == 4 * ((239 + rows) / rows)) { quick = 1; }
    g_scr.quick = quick;

    u8 *room = NULL;                    /* and in few, large pieces: what the wires can do */
    while (big > rows && !(room = malloc((size_t)big * 480))) { big /= 2; }
    if (room) {
        memset(room, 0, (size_t)big * 480);
        u32 start = scr_us();
        test_frame(1, room, big);
        g_test.way[3] = (int)(scr_us() - start) / 100;
        free(room);
    }
}

/* How many KB keep what is written to them. Puts back what was there. */
static int test_extra(volatile u32 *from, volatile u32 *end)
{
    u32 keep[32], good = 0;
    for (volatile u32 *p = from; end - p >= 32; p += 32) {
        int ok = 1;
        for (int i = 0; i < 32; i++) { keep[i] = p[i]; }
        for (u32 turn = 0; turn < 2; turn++) {
            for (u32 i = 0; i < 32; i++) { p[i] = (u32)(uintptr_t)&p[i] * 2654435761u ^ -turn; }
            scr_delay_us(20);
            for (u32 i = 0; i < 32; i++) { ok &= p[i] == ((u32)(uintptr_t)&p[i] * 2654435761u ^ -turn); }
        }
        for (int i = 0; i < 32; i++) { p[i] = keep[i]; }
        good += ok ? 128 : 0;
    }
    return (int)(good / 1024);
}

static void test_tick(lv_timer_t *timer)
{
    (void)timer;
    if (lv_scr_act() != g_test_scr) { lv_timer_pause(g_test_timer); return; }
    u32 size;
    u8 *buf = test_buffer(&size);
    if (!buf) { test_show("screen memory is busy"); return; }
    if (g_test.at < TEST_END) {
        for (int i = 0; i < 2; i++) {   /* 4 KB each time: the smallest piece that can be erased */
            int blank = 1;
            for (u32 at = 0; at < 4096; at += size) {
                u32 len = LV_MIN(size, 4096 - at), start = scr_us();
                test_flash_read(buf, g_test.at + at, len);
                g_test.read_us += scr_us() - start;
                blank &= test_blank(buf, len);
            }
            g_test.blank[g_test.at >= TEST_DATA] += blank ? 4 : 0;
            g_test.at += 4096;
            if (g_test.at >= TEST_END) { break; }
        }
        g_test.wait_from = lv_tick_get();
        if (g_test.at >= TEST_END || g_test.at / 4096 % 16 < 2) {
            test_show(g_test.stage ? "next: memory" : NULL);
        }
        return;
    }
    if (!g_test.stage || g_test.stage > 4 || lv_tick_elaps(g_test.wait_from) < 1500) { return; }
    g_test.wait_from = lv_tick_get();
    if (g_test.stage == 1) {            /* the largest single piece of memory to be had */
        int most = test_kb(test_heap_pages) - 2;
        g_test.block = 0;
        for (int kb = 2; kb <= most; kb += 2) {
            void *p = malloc(kb * 1024);
            if (!p) { break; }
            free(p);
            g_test.block = kb;
        }
        g_test.stage = 2;
        char text[48];
        lv_snprintf(text, sizeof(text), "block %d K\nnext: direct reading", g_test.block);
        test_show(text);
    } else if (g_test.stage == 2) {     /* can the processor see that part of the flash itself? */
        const volatile u32 *p = test_mapped ? (const volatile u32 *)(uintptr_t)test_mapped(TEST_DATA) : NULL;
        g_test.direct = 1;
        if (p) {
            u32 sum = 0;
            int same = 1;
            test_flash_read(buf, TEST_DATA, size);
            for (u32 i = 0; i < size / 4; i++) { same &= p[i] == ((u32 *)(void *)buf)[i]; }
            u32 start = lv_tick_get();
            for (int i = 0; i < 0x40000 / 4; i++) { sum += p[i]; }      /* 256 KB */
            g_test.direct_ms = (int)lv_tick_elaps(start);
            (void)sum;
            g_test.direct = same ? 3 : 2;
        }
        g_test.stage = 3;
        test_show("next: screen speed");
    } else if (g_test.stage == 3) {
        test_screen();
        g_test.stage = 4;
        lv_obj_invalidate(g_test_scr);
        test_show("next: extra memory");
    } else {
        g_test.extra[0] = test_extra(test_extra_a, test_extra_a_end);
        g_test.extra[1] = test_extra(test_extra_b, test_extra_b_end);
        g_test.stage = 5;
        test_show(NULL);
    }
}

static void test_more_cb(lv_event_t *e)
{
    (void)e;
    if (g_test.stage && g_test.stage < 5) { return; }
    g_test.stage = 1;
    g_test.direct = 0;
    g_test.wait_from = lv_tick_get();
    test_show("next: memory");
}

static void test_open_cb(lv_event_t *e)
{
    (void)e;
    memset(&g_test, 0, sizeof(g_test));
    g_test.at = TEST_STOCK;
    test_show(NULL);
    lv_scr_load(g_test_scr);
    lv_timer_resume(g_test_timer);
    if (!g_kp_group) { return; }
    lv_group_remove_all_objs(g_kp_group);
    g_kp_single = 0;
    for (int i = 0; i < 2; i++) { lv_group_add_obj(g_kp_group, g_test_btns[i]); }
    lv_group_focus_obj(g_test_btns[0]);
}

static void test_build(void)
{
    g_test_scr = game_screen();
    lv_label_set_text(game_label(g_test_scr, 14, 0xFFD000, LV_FONT_DEFAULT), "PIN TEST");
    g_test_lbl = game_label(g_test_scr, 33, 0xFFFFFF, LV_FONT_DEFAULT);
    for (int i = 0; i < 2; i++) {
        lv_obj_t *btn = g_test_btns[i] = lv_btn_create(g_test_scr);
        lv_obj_set_size(btn, 72, 28);
        lv_obj_align(btn, LV_ALIGN_TOP_MID, i ? 39 : -39, 184);
        lv_obj_t *lbl = lv_label_create(btn);
        lv_label_set_text(lbl, i ? "More" : "< Back");
        lv_obj_center(lbl);
        lv_obj_add_event_cb(btn, i ? test_more_cb : games_open_cb, LV_EVENT_SHORT_CLICKED, NULL);
    }
    g_test_timer = lv_timer_create(test_tick, 20, NULL);
    lv_timer_pause(g_test_timer);
}
#endif
