/* Pong for the BG02 custom firmware. Included once, by badge_games.h.
 *
 * Drag a finger anywhere to move the lower paddle. First to PONG_WIN points wins.
 * Everything is built once and reused, because creating objects per visit leaks. */
#ifndef BADGE_PONG_H
#define BADGE_PONG_H

/* Play area in pixels. Its corners stay inside the round 240 px panel. */
#define PONG_LEFT      44
#define PONG_RIGHT     196
#define PONG_CPU_Y     36              /* lower edge of the CPU paddle */
#define PONG_YOU_Y     204             /* upper edge of your paddle */
#define PONG_PAD_W     44
#define PONG_PAD_H     7
#define PONG_BALL      10
#define PONG_WIN       5

/* Speeds in pixels per second. Positions are kept in 1/1000 pixel. */
#define PONG_SERVE     150
#define PONG_FASTEST   300
#define PONG_CPU_SPEED 80
#define PONG_PAUSE_MS  800

enum { PONG_READY, PONG_SERVING, PONG_PLAYING, PONG_OVER };

static lv_obj_t *g_pong_scr, *g_pong_ball, *g_pong_you, *g_pong_cpu;
static lv_obj_t *g_pong_you_lbl, *g_pong_cpu_lbl, *g_pong_title, *g_pong_hint, *g_pong_keytgt;
static lv_timer_t *g_pong_timer;
static struct {
    int state, you, cpu;                /* scores */
    int32_t x, y, vx, vy;               /* ball centre, 1/1000 px, and px per second */
    int32_t you_x, cpu_x, cpu_aim;      /* paddle centres, and how far the CPU misjudges */
    uint32_t last_ms, state_ms, seed;
} g_pong;

static int32_t pong_clamp(int32_t v, int32_t lo, int32_t hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

/* A number from -range to range. */
static int32_t pong_random(int32_t range)
{
    uint32_t s = g_pong.seed ? g_pong.seed : 1;
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    g_pong.seed = s;
    return (int32_t)(s % (uint32_t)(2 * range + 1)) - range;
}

static void pong_set_state(int state)
{
    g_pong.state = state;
    g_pong.state_ms = lv_tick_get();
}

static void pong_draw(void)
{
    lv_obj_set_pos(g_pong_ball, g_pong.x / 1000 - PONG_BALL / 2, g_pong.y / 1000 - PONG_BALL / 2);
    lv_obj_set_pos(g_pong_you, g_pong.you_x / 1000 - PONG_PAD_W / 2, PONG_YOU_Y);
    lv_obj_set_pos(g_pong_cpu, g_pong.cpu_x / 1000 - PONG_PAD_W / 2, PONG_CPU_Y - PONG_PAD_H);
}

static void pong_show_score(void)
{
    lv_label_set_text_fmt(g_pong_you_lbl, "%d", g_pong.you);
    lv_label_set_text_fmt(g_pong_cpu_lbl, "%d", g_pong.cpu);
}

/* Show the title and hint and hide the game, or the other way round. */
static void pong_show_text(const char *title, const char *hint)
{
    lv_obj_t *text[] = { g_pong_title, g_pong_hint };
    lv_obj_t *game[] = { g_pong_ball, g_pong_you_lbl, g_pong_cpu_lbl };
    for (int i = 0; i < 2; i++) {
        if (title) { lv_obj_clear_flag(text[i], LV_OBJ_FLAG_HIDDEN); }
        else       { lv_obj_add_flag(text[i], LV_OBJ_FLAG_HIDDEN); }
    }
    for (int i = 0; i < 3; i++) {
        if (title) { lv_obj_add_flag(game[i], LV_OBJ_FLAG_HIDDEN); }
        else       { lv_obj_clear_flag(game[i], LV_OBJ_FLAG_HIDDEN); }
    }
    if (title) {
        lv_label_set_text(g_pong_title, title);
        lv_label_set_text(g_pong_hint, hint);
    }
}

/* Put the ball in the middle, heading for the side that just lost the point. */
static void pong_serve(int to_you)
{
    g_pong.x = (PONG_LEFT + PONG_RIGHT) * 500;
    g_pong.y = (PONG_CPU_Y + PONG_YOU_Y) * 500;
    g_pong.vy = to_you ? PONG_SERVE : -PONG_SERVE;
    g_pong.vx = pong_random(60);
    g_pong.cpu_aim = pong_random(16);
    pong_set_state(PONG_SERVING);
}

static void pong_new_game(void)
{
    g_pong.you = g_pong.cpu = 0;
    g_pong.seed ^= lv_tick_get();
    pong_show_score();
    pong_show_text(NULL, NULL);
    pong_serve(1);
}

static void pong_point(int you_scored)
{
    if (you_scored) { g_pong.you++; } else { g_pong.cpu++; }
    snd_play(you_scored ? SND_EAT : SND_HURT);
    pong_show_score();
    if (g_pong.you < PONG_WIN && g_pong.cpu < PONG_WIN) {
        pong_serve(!you_scored);
        return;
    }
    char hint[48];
    lv_snprintf(hint, sizeof(hint), "%d - %d\ntap to play again\nbutton 1 = back",
                g_pong.you, g_pong.cpu);
    snd_play(you_scored ? SND_NEXT : SND_LOSE);
    pong_show_text(you_scored ? "YOU WIN!" : "CPU WINS", hint);
    pong_set_state(PONG_OVER);
}

/* Send the ball back. Hitting it off-centre gives it an angle. */
static void pong_bounce(int32_t paddle_x, int up)
{
    snd_play(up ? SND_HIT : SND_BLIP);
    int32_t speed = g_pong.vy < 0 ? -g_pong.vy : g_pong.vy;
    speed = pong_clamp(speed + speed / 10, PONG_SERVE, PONG_FASTEST);
    g_pong.vy = up ? -speed : speed;
    g_pong.vx = (g_pong.x - paddle_x) / 1000 * speed / (PONG_PAD_W / 2 + PONG_BALL / 2);
    g_pong.cpu_aim = pong_random(16);
}

static void pong_step(int32_t ms)
{
    const int32_t half = PONG_BALL * 500;
    const int32_t reach = (PONG_PAD_W + PONG_BALL) * 500;
    const int32_t you_line = PONG_YOU_Y * 1000 - half, cpu_line = PONG_CPU_Y * 1000 + half;
    int32_t old_y = g_pong.y;

    g_pong.x += g_pong.vx * ms;
    g_pong.y += g_pong.vy * ms;
    if (g_pong.x < PONG_LEFT * 1000 + half) {
        g_pong.x = PONG_LEFT * 1000 + half;
        g_pong.vx = g_pong.vx < 0 ? -g_pong.vx : g_pong.vx;
    } else if (g_pong.x > PONG_RIGHT * 1000 - half) {
        g_pong.x = PONG_RIGHT * 1000 - half;
        g_pong.vx = g_pong.vx > 0 ? -g_pong.vx : g_pong.vx;
    }

    /* The CPU gets quicker as you score. It drifts to the middle when it can rest. */
    int32_t aim = g_pong.vy < 0 ? g_pong.x + g_pong.cpu_aim * 1000
                                : (PONG_LEFT + PONG_RIGHT) * 500;
    int32_t most = (PONG_CPU_SPEED + 9 * g_pong.you) * ms;
    g_pong.cpu_x += pong_clamp(aim - g_pong.cpu_x, -most, most);
    g_pong.cpu_x = pong_clamp(g_pong.cpu_x, (PONG_LEFT + PONG_PAD_W / 2) * 1000,
                              (PONG_RIGHT - PONG_PAD_W / 2) * 1000);

    /* Test for crossing the paddle line, so a fast ball cannot jump through. */
    if (g_pong.vy > 0 && old_y <= you_line && g_pong.y > you_line
            && LV_ABS(g_pong.x - g_pong.you_x) <= reach) {
        g_pong.y = you_line;
        pong_bounce(g_pong.you_x, 1);
    } else if (g_pong.vy < 0 && old_y >= cpu_line && g_pong.y < cpu_line
            && LV_ABS(g_pong.x - g_pong.cpu_x) <= reach) {
        g_pong.y = cpu_line;
        pong_bounce(g_pong.cpu_x, 0);
    } else if (g_pong.y > (PONG_YOU_Y + 14) * 1000) {
        pong_point(0);
    } else if (g_pong.y < (PONG_CPU_Y - 14) * 1000) {
        pong_point(1);
    }
}

/* Wait a moment after a lost game, or the last swipe would start a new one. */
static int pong_may_start(void)
{
    return g_pong.state == PONG_READY
           || (g_pong.state == PONG_OVER && lv_tick_elaps(g_pong.state_ms) >= PONG_PAUSE_MS);
}

static void pong_tick(lv_timer_t *timer)
{
    /* The lock, charging and warning screens can take over at any time. */
    if (lv_scr_act() != g_pong_scr) {
        lv_timer_pause(timer);
        return;
    }
    int32_t ms = pong_clamp((int32_t)lv_tick_elaps(g_pong.last_ms), 0, 40);
    g_pong.last_ms = lv_tick_get();
    if (g_pad & (XPAD_LEFT | XPAD_RIGHT)) {
        int32_t move = (g_pad & XPAD_LEFT ? -220 : 220) * ms;
        g_pong.you_x = pong_clamp(g_pong.you_x + move, (PONG_LEFT + PONG_PAD_W / 2) * 1000,
                                  (PONG_RIGHT - PONG_PAD_W / 2) * 1000);
    }
    u8 now = g_pad & ~g_pad_old;
    g_pad_old = g_pad;
    if (now & XPAD_B) {
        games_open_cb(NULL);
        return;
    }
    if ((now & XPAD_A) && pong_may_start()) { pong_new_game(); }
    if (g_pong.state == PONG_SERVING && lv_tick_elaps(g_pong.state_ms) >= PONG_PAUSE_MS) {
        pong_set_state(PONG_PLAYING);
    }
    if (g_pong.state == PONG_PLAYING) { pong_step(ms); }
    pong_draw();
}

static void pong_touch_cb(lv_event_t *e)
{
    lv_indev_t *indev = lv_indev_get_act();
    if (!indev || lv_indev_get_type(indev) != LV_INDEV_TYPE_POINTER) { return; }
    lv_point_t p;
    lv_indev_get_point(indev, &p);
    g_pong.you_x = pong_clamp((int32_t)p.x, PONG_LEFT + PONG_PAD_W / 2,
                              PONG_RIGHT - PONG_PAD_W / 2) * 1000;
    if (lv_event_get_code(e) != LV_EVENT_PRESSED) { return; }
    if (pong_may_start()) { pong_new_game(); }
}

static void pong_open_cb(lv_event_t *e)
{
    (void)e;
    g_pong.x = g_pong.you_x = g_pong.cpu_x = (PONG_LEFT + PONG_RIGHT) * 500;
    g_pong.y = (PONG_CPU_Y + PONG_YOU_Y) * 500;
    g_pong.last_ms = lv_tick_get();
    g_pad_old = g_pad;
    pong_show_text("PONG", "drag to move\nfirst to 5 wins\ntap to start");
    pong_set_state(PONG_READY);
    pong_draw();
    lv_scr_load(g_pong_scr);
    lv_timer_resume(g_pong_timer);
    kp_set_one(g_pong_keytgt);          /* button 1 = back */
}

static void pong_back_cb(lv_event_t *e)
{
    (void)e;
    lv_timer_pause(g_pong_timer);
    games_open_cb(NULL);
}

static lv_obj_t *pong_box(int x, int y, int w, int h, uint32_t color, int radius)
{
    lv_obj_t *o = lv_obj_create(g_pong_scr);
    lv_obj_remove_style_all(o);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(o, radius, 0);
    return o;
}

static lv_obj_t *pong_label(int y, uint32_t color, const lv_font_t *font)
{
    lv_obj_t *o = lv_label_create(g_pong_scr);
    lv_obj_set_style_text_color(o, lv_color_hex(color), 0);
    lv_obj_set_style_text_align(o, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(o, font, 0);
    lv_label_set_text(o, "");
    lv_obj_align(o, LV_ALIGN_TOP_MID, 0, y);
    return o;
}

static void pong_build(void)
{
    g_pong_scr = lv_obj_create(NULL);
    lv_obj_clear_flag(g_pong_scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(g_pong_scr, lv_color_black(), 0);
    lv_obj_add_event_cb(g_pong_scr, pong_touch_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(g_pong_scr, pong_touch_cb, LV_EVENT_PRESSING, NULL);

    pong_box(PONG_LEFT - 2, PONG_CPU_Y, 2, PONG_YOU_Y - PONG_CPU_Y, 0x404040, 0);
    pong_box(PONG_RIGHT, PONG_CPU_Y, 2, PONG_YOU_Y - PONG_CPU_Y, 0x404040, 0);
    g_pong_cpu_lbl = pong_label(66, 0x505050, &lv_font_montserrat_36);
    g_pong_you_lbl = pong_label(134, 0x505050, &lv_font_montserrat_36);
    g_pong_title = pong_label(66, 0xFFD000, &lv_font_montserrat_36);
    g_pong_hint = pong_label(116, 0xFFFFFF, LV_FONT_DEFAULT);
    g_pong_cpu = pong_box(0, 0, PONG_PAD_W, PONG_PAD_H, 0xFF5050, 3);
    g_pong_you = pong_box(0, 0, PONG_PAD_W, PONG_PAD_H, 0x33C0FF, 3);
    g_pong_ball = pong_box(0, 0, PONG_BALL, PONG_BALL, 0xFFFFFF, PONG_BALL / 2);

    g_pong_keytgt = lv_btn_create(g_pong_scr);
    lv_obj_set_size(g_pong_keytgt, 1, 1);
    lv_obj_align(g_pong_keytgt, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_set_style_opa(g_pong_keytgt, LV_OPA_TRANSP, 0);
    lv_obj_add_event_cb(g_pong_keytgt, pong_back_cb, LV_EVENT_SHORT_CLICKED, NULL);

    g_pong_timer = lv_timer_create(pong_tick, 20, NULL);
    lv_timer_pause(g_pong_timer);
}
#endif
