/* Where a crash happened. Included once, by badge_doom.h.
 *
 * When a program does something impossible, JieLi's code calls exception_analyze_release(), which
 * only restarts the pin. The one below takes its place: it first keeps the processor's registers in
 * a corner of memory that a restart leaves alone. The next time Doom is opened, they are shown. */
#ifndef BADGE_CRASH_H
#define BADGE_CRASH_H

#define CRASH_MARK 0x5AFE9217u
#define CRASH_WAY  16

extern void crash_restart(u32 why) __asm__("system_reset");
extern bool crash_kind(int why) __asm__("is_system_reset") __attribute__((weak));
extern u32 crash_frame(u8 which) __asm__("exception_analyze_get_sp_value") __attribute__((weak));
extern const char *os_current_task(void);
#ifndef CRASH_REG
#define CRASH_REG(at) (*(volatile u32 *)(uintptr_t)(at))
#define CRASH_CODE(v) (((v) >= 0x0C000100u && (v) < 0x0C100000u) || ((v) >= 0xF8000u && (v) < 0x108000u))
#define CRASH_RAM(v)  ((v) >= 0x100000u && (v) < 0x137000u && !((v) & 3))
#endif

/* 0 to 15 are the registers R0 to R15. */
enum { CRASH_RETI = 16, CRASH_RETE, CRASH_RETX, CRASH_RETS, CRASH_PSR, CRASH_ICFG, CRASH_USP, CRASH_SSP, CRASH_CPU };
enum { CRASH_MSG = 18, CRASH_TRACE = 4 };

/* The SDK keeps this part of memory for records that should outlive a restart. */
static volatile struct {
    u32 mark, sum, seconds, told;
    u32 cpu[CRASH_CPU], msg[CRASH_MSG], trace[CRASH_TRACE], way[CRASH_WAY];
    char task[16];
} g_crash __attribute__((section(".debug_record")));
static volatile u32 g_crash_seconds;    /* since Doom began */

/* What the parts of the chip complain about: processor, two caches, then for the core, the fast
 * and the slow devices four words and who it was. */
static const u32 crash_msgs[CRASH_MSG] = {
    0xFFE204, 0xFF0508, 0xFFE408,
    0xFF0214, 0xFF0218, 0xFF021C, 0xFF0220, 0xFF0224,
    0xFE0014, 0xFE0018, 0xFE001C, 0xFE0020, 0xFE0024,
    0xFD0014, 0xFD0018, 0xFD001C, 0xFD0020, 0xFD0024,
};

static u32 crash_sum(void)
{
    u32 sum = CRASH_MARK;
    for (int i = 0; i < CRASH_CPU; i++) { sum = sum * 31 + g_crash.cpu[i]; }
    for (int i = 0; i < CRASH_MSG; i++) { sum = sum * 31 + g_crash.msg[i]; }
    return sum;
}

/* Values on a stack that look like places in the program: most are where a function returns to. */
static int crash_walk(int n, int most, u32 at)
{
    for (int i = 0; i < 160 && n < most; i++, at += 4) {
        if (!CRASH_RAM(at)) { break; }
        u32 v = CRASH_REG(at);
        if (CRASH_CODE(v) && (!n || g_crash.way[n - 1] != v)) { g_crash.way[n++] = v; }
    }
    return n;
}

__attribute__((used)) void exception_analyze_release(void)
{
    u32 sp = crash_frame ? crash_frame(0) : 0;
    g_crash.mark = 0;
    g_crash.told = 0;
    g_crash.seconds = g_crash_seconds;
    g_crash.task[0] = 0;
    for (int i = 0; i < CRASH_MSG; i++) { g_crash.msg[i] = CRASH_REG(crash_msgs[i]); }
    for (int i = 0; i < CRASH_TRACE; i++) { g_crash.trace[i] = CRASH_REG(0xFFE1C4 + 4 * i); }
    for (int i = 0; i < CRASH_CPU; i++) { g_crash.cpu[i] = CRASH_RAM(sp) ? CRASH_REG(sp + 4 * i) : 0; }
    for (int i = 0; i < CRASH_WAY; i++) { g_crash.way[i] = 0; }
    g_crash.sum = crash_sum();
    g_crash.mark = CRASH_MARK;          /* the rest is extra */
    /* In an interrupt, its stack goes on above the frame of the crash itself. */
    u32 ssp = g_crash.cpu[CRASH_SSP];
    int n = ssp - sp > 96 && ssp - sp < 0x4000 ? crash_walk(0, CRASH_WAY / 2, sp + 96) : 0;
    crash_walk(n, CRASH_WAY, g_crash.cpu[CRASH_USP]);
    const char *name = os_current_task();
    for (int i = 0; name && i < 15 && name[i]; i++) {
        g_crash.task[i + 1] = 0;
        g_crash.task[i] = name[i] >= ' ' && name[i] < 127 ? name[i] : '?';
    }
    crash_restart(1);
    for (;;) { }
}

/* The watchdog normally restarts the pin at once. The SDK can have it report a crash instead,
 * which says where everything hung. These are the two switches that its debug version sets. */
static void crash_dog_tells(void)
{
#ifndef DOOM_SIM
    *(volatile u8 *)0xF2C818 = 0x20;
    __asm__ volatile("csync");
    *(volatile u8 *)0xF2C860 = 0x40;
    __asm__ volatile("csync");
#endif
}

/* ---- How the last game went ----------------------------------------------------- */

#define RUN_MARK 0x0D00A11Fu
#define RUN_LEFT 0x0D00B0EEu            /* ended by the player */
#define RUN_CHANGES 4
static volatile struct {
    u32 mark, seconds, mhz, sounds, sound_at, step, place, battery, low;
    u32 letter[RUN_CHANGES], value[RUN_CHANGES];
} g_run __attribute__((section(".debug_record")));
extern u16 get_vbat_voltage(void) __attribute__((weak));

static void run_battery(void)
{
    u32 now = get_vbat_voltage ? get_vbat_voltage() : 0;
    g_run.battery = now;
    if (now && (!g_run.low || now < g_run.low)) { g_run.low = now; }
}

/* The sound's task calls this when its hardware stops, and for each thing that it then tries. */
static void run_sound(int step)
{
    g_run.step = (u32)step;
    if (step != 1) { return; }
    g_run.sounds++;
    if (g_run.sounds > 1) { return; }
    g_run.sound_at = g_run.seconds;
    for (int i = 0; i < RUN_CHANGES + 1; i++) {
        u32 value = 0;
        u8 letter = snd_story(i, &value);
        if (!letter) { break; }
        if (!i) { g_run.place = value; }
        else { g_run.letter[i - 1] = letter; g_run.value[i - 1] = value; }
    }
}

static void run_start(u32 mhz)
{
    memset((void *)&g_run, 0, sizeof(g_run));
    g_run.mhz = mhz;
    run_battery();
    g_run.mark = RUN_MARK;
    g_snd_tell = run_sound;
}

/* Once after a game that the player did not end. `restarted` = the chip says it restarted itself. */
static int run_page(char *out, int size, int restarted, const char *why)
{
    static u8 told;
    u32 mark = g_run.mark;
    if (told || !(mark == RUN_MARK || (restarted && mark != RUN_LEFT))) { return 0; }
    told = 1;
    if (mark != RUN_MARK) {
        lv_snprintf(out, size, "NOTES LOST\n\n%s\n\n%08X\n\nPhoto, please", why, (unsigned)mark);
        return 1;
    }
    g_run.mark = 0;
    int len = lv_snprintf(out, size, "LAST GAME\n%s\n%d s at %d MHz\nbattery %d, low %d\nsound %d, step %d, %d s", why,
                          (int)g_run.seconds, (int)g_run.mhz, (int)g_run.battery, (int)g_run.low,
                          (int)g_run.sounds, (int)g_run.step, (int)g_run.sound_at);
    if (g_run.sounds) { len += lv_snprintf(out + len, size - len, "\n1 %08X", (unsigned)g_run.place); }
    for (int i = 0; i < RUN_CHANGES && g_run.letter[i]; i++) {
        len += lv_snprintf(out + len, size - len, "%s%c %08X", i & 1 ? "  " : "\n", (char)g_run.letter[i], (unsigned)g_run.value[i]);
    }
    lv_snprintf(out + len, size - len, "\n%s", g_crash.mark == CRASH_MARK ? "MORE: open again" : "no crash record");
    return 1;
}

/* The next page of the report, 0 when there is none or all of it has been shown. */
static int crash_page(char *out, int size)
{
    if (g_crash.mark != CRASH_MARK || g_crash.sum != crash_sum()) { return 0; }
    u32 page = g_crash.told++;
    int len = lv_snprintf(out, size, "CRASH %d of 3", (int)page + 1);
#define CRASH_PUT(...) (len += lv_snprintf(out + len, size - len, __VA_ARGS__))
    if (page == 0) {
        char task[16];
        for (int i = 0; i < 16; i++) { task[i] = g_crash.task[i]; }
        task[15] = 0;
        CRASH_PUT("\n%s %d s\nat %08X\nby %08X\n%08X", task, (int)g_crash.seconds, (unsigned)g_crash.cpu[CRASH_RETI],
                  (unsigned)g_crash.cpu[CRASH_RETS], (unsigned)g_crash.msg[0]);
        for (int i = 1, shown = 0; i < CRASH_MSG && shown < 8; i++) {
            if (g_crash.msg[i]) { CRASH_PUT("%s%c %08X", shown & 1 ? "  " : "\n", 'A' + i, (unsigned)g_crash.msg[i]); shown++; }
        }
    } else if (page == 1) {
        for (int i = 0; i < 16; i += 2) { CRASH_PUT("\n%08X  %08X", (unsigned)g_crash.cpu[i], (unsigned)g_crash.cpu[i + 1]); }
        CRASH_PUT("\n%08X  %08X", (unsigned)g_crash.cpu[CRASH_USP], (unsigned)g_crash.cpu[CRASH_SSP]);
    } else if (page == 2) {
        for (int i = 0; i < CRASH_TRACE; i += 2) { CRASH_PUT("\n%08X  %08X", (unsigned)g_crash.trace[i], (unsigned)g_crash.trace[i + 1]); }
        for (int i = 0; i < 14; i += 2) { CRASH_PUT("\n%08X  %08X", (unsigned)g_crash.way[i], (unsigned)g_crash.way[i + 1]); }
    } else {
        g_crash.mark = 0;               /* all told */
        return 0;
    }
#undef CRASH_PUT
    return 1;
}
#endif
