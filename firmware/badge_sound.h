/* Sound effects for the BG02 custom firmware. Included once, by badge_games.h.
 *
 * A small task makes the tones and feeds the chip's audio output, which drives the
 * speaker directly. The steps follow JieLi's own audio_dac_demo.c. Games only call
 * snd_play(), which never waits. */
#ifndef BADGE_SOUND_H
#define BADGE_SOUND_H

#define SND_RATE   44100
#define SND_PRIORITY 22                 /* before Doom (19), but after Bluetooth (23 and 24) */
#define SND_FRAMES 220                  /* samples made at a time, 5 ms */
#define SND_LEVEL  9000                 /* loudness, up to 32767 */

#include "badge_doom_on.h"
#if BADGE_DOOM
extern int doom_sample(void);
static void doom_watch(void);
#endif

struct audio_dac_hdl;
extern struct audio_dac_hdl dac_hdl;
extern int audio_dac_set_sample_rate(struct audio_dac_hdl *dac, int sample_rate);
extern int audio_dac_set_volume(struct audio_dac_hdl *dac, u8 gain);
extern int audio_dac_set_digital_vol(struct audio_dac_hdl *dac, u16 vol);
extern int audio_dac_start(struct audio_dac_hdl *dac);
extern int audio_dac_stop(struct audio_dac_hdl *dac);
extern int audio_dac_close(struct audio_dac_hdl *dac);
extern void audio_dac_channel_start(void *private_data);
extern void audio_dac_channel_close(void *private_data);
extern int get_dac_channel_num(void);
extern int audio_general_out_dev_bit_width();

#ifndef SND_SYNC
#define SND_SYNC() __asm__ volatile("csync;")       /* wait until the writes have arrived */
#define SND_REG(at) (*(volatile u32 *)(uintptr_t)(at))
#endif

enum { SND_NONE, SND_BLIP, SND_HIT, SND_BRICK, SND_EAT, SND_SHOOT, SND_FIRE, SND_HURT, SND_KILL,
       SND_KEY, SND_HEAL, SND_NEXT, SND_LOSE };

/* A sound is up to four notes. Each slides from one pitch to another; noise is a hiss that
 * changes that many times a second. Later sounds in the list above cut off earlier ones. */
typedef struct { u16 from, to, ms; u8 noise; } snd_note_t;
static const snd_note_t snd_notes[][4] = {
    [SND_BLIP]  = { { 440, 440, 30 } },
    [SND_HIT]   = { { 660, 620, 45 } },
    [SND_BRICK] = { { 990, 1320, 50 } },
    [SND_EAT]   = { { 520, 780, 60 }, { 1040, 1040, 60 } },
    [SND_SHOOT] = { { 1500, 260, 110 }, { 3000, 900, 50, 1 } },
    [SND_FIRE]  = { { 300, 700, 140 } },
    [SND_HURT]  = { { 2400, 900, 90, 1 }, { 190, 110, 130 } },
    [SND_KILL]  = { { 5000, 700, 160, 1 }, { 330, 90, 180 } },
    [SND_KEY]   = { { 784, 784, 70 }, { 988, 988, 70 }, { 1319, 1319, 160 } },
    [SND_HEAL]  = { { 523, 659, 90 }, { 784, 784, 120 } },
    [SND_NEXT]  = { { 523, 523, 110 }, { 659, 659, 110 }, { 784, 784, 110 }, { 1047, 1047, 260 } },
    [SND_LOSE]  = { { 440, 415, 180 }, { 370, 349, 180 }, { 294, 277, 180 }, { 220, 110, 480 } },
};
#define SND_COUNT ((int)(sizeof(snd_notes) / sizeof(snd_notes[0])))

static u8 g_snd_off;                    /* switched off by the user */
static volatile u8 g_snd_next, g_snd_now, g_snd_failed;
static volatile u8 g_snd_doom;          /* Doom makes the sound */
static volatile u8 g_snd_again;         /* somebody wants the output nudged */
static volatile u32 g_snd_restarts;     /* how often it stopped by itself and was nudged */

static void snd_play(u8 sound)
{
    if (!g_snd_off && sound >= g_snd_now && sound >= g_snd_next) { g_snd_next = sound; }
}

/* One sample of the sound that is playing, 0 when there is none. */
static int snd_sample(void)
{
    static u8 note;
    static u32 at, phase, hiss = 1;
    if (g_snd_next) {
        g_snd_now = g_snd_next;
        g_snd_next = 0;
        note = 0;
        at = phase = 0;
    }
#if BADGE_DOOM
    if (!g_snd_now && g_snd_doom) {
        int value = doom_sample();
        return g_snd_off ? 0 : value;
    }
#endif
    if (!g_snd_now) { return 0; }
    const snd_note_t *n = &snd_notes[g_snd_now][note];
    u32 length = n->ms * (SND_RATE / 100) / 10;
    int pitch = n->from + ((int)n->to - n->from) * (int)(at * 256 / length) / 256;
    u32 old = phase;
    phase += (u32)pitch * (0xFFFFFFFFu / SND_RATE);
    if (n->noise && phase < old) { hiss = hiss >> 1 ^ (-(hiss & 1) & 0xB400u); }
    int level = SND_LEVEL - SND_LEVEL * 3 / 4 * (int)(at * 256 / length) / 256;     /* fades */
    int value = (n->noise ? hiss & 1 : phase >> 31) ? level : -level;
    if (++at >= length) {
        at = 0;
        if (++note == 4 || !snd_notes[g_snd_now][note].ms) { g_snd_now = 0; }
    }
    return value;
}

/* The samples go straight into the ring that the hardware plays from. JieLi's audio_dac_write()
 * does the same, but it keeps books of its own next to the hardware's, and if the two ever differ
 * it resets the chip: that is how Doom used to end. Here only the hardware counts.
 * APA_LEN is the size of the ring, APA_SWP is where to write, APA_SWN reads as the room that is
 * left, and writing n to it hands over n samples. */
static int snd_put(const u8 *from, int frames, int size)
{
    u32 len = JL_APA->APA_LEN, room = JL_APA->APA_SWN, at = JL_APA->APA_SWP;
    if (!len || at >= len) { return 0; }
    if (room < (u32)frames + 8) { return 0; }
    u8 *ring = (u8 *)(uintptr_t)JL_APA->APA_ADR;
    u32 first = len - at < (u32)frames ? len - at : (u32)frames;
    memcpy(ring + at * size, from, first * size);
    memcpy(ring, from + first * size, (frames - first) * size);
    SND_SYNC();
    JL_APA->APA_SWN = (u16)frames;
    SND_SYNC();
    for (int i = 0; i < 500; i++) {     /* it notices at once, if it is alive */
        if (JL_APA->APA_SWP != at) { return 1; }
    }
    return 0;
}

/* Everything that the output depends on, and which bits of it are the output's own. JieLi's code
 * sets most of the clocks only once, at power-on, so opening the output again does not repair them. */
static const struct { u32 at, ours; } snd_regs[] = {
    { 0xFD4010, 0x00FF0100 }, { 0xFD4014, 0 }, { 0xFD4018, 0 }, { 0xFD401C, 0 },        /* A to D */
    { 0xFD4020, 0x040001E3 }, { 0xFD4024, 0 }, { 0xFD4028, 0x00000002 }, { 0xFD400C, 0 },   /* E to H */
    { 0xFD4100, 0 }, { 0xFD4104, 0 }, { 0xFD4108, 0x0000000F }, { 0xFD410C, 0 }, { 0xFD4110, 0 },   /* I to M: the PLL */
    { 0xF10100, 0xFFFFFFFF }, { 0xF10104, 0 }, { 0xF11014, 0x80000000 },       /* N to P */
    { 0xF1110C, 0 }, { 0xF11110, 0 }, { 0xF11124, 0 }, { 0xF11128, 0xFFEFFFFF },        /* Q to T: address, size, CON0, CON1 */
    { 0xF1112C, 0xFFFFFFFF }, { 0xF11130, 0xFFFFFFFF }, { 0xF11134, 0xFFFFFFFF },       /* U to W: CON2 to CON4 */
    { 0xF11138, 0xFFFFFFFF }, { 0xF1113C, 0xFFFFFFFF }, { 0xF11140, 0xFFFFFFFF },       /* X to Z: CON5 to CON7 */
};
enum { SND_REGS = sizeof(snd_regs) / sizeof(snd_regs[0]) };
static u32 g_snd_good[SND_REGS], g_snd_bad[SND_REGS], g_snd_place;
static u8 g_snd_known;

static void snd_look(u32 *to)
{
    for (int i = 0; i < SND_REGS; i++) { to[i] = SND_REG(snd_regs[i].at); }
}

/* The i-th thing to say about the last stop: a letter and the bits that had changed. The first is
 * where the hardware was: the room in the ring and the place to write. 0 = no more. */
static u8 snd_story(int i, u32 *value)
{
    if (!i) { *value = g_snd_place; return '1'; }
    for (int k = 0; k < SND_REGS; k++) {
        u32 other = g_snd_good[k] ^ g_snd_bad[k];
        if (snd_regs[k].at == 0xF11124) { other &= ~0x001000E0u; }      /* only says what goes on */
        if (other && !--i) { *value = other; return (u8)('A' + k); }
    }
    return 0;
}

/* The hardware takes nothing any more. Put back what somebody changed, then empty the ring and
 * start it the way JieLi's code does, but without switching its power or memory. */
static void snd_nudge(void)
{
    u32 len = JL_APA->APA_LEN;
    if (g_snd_known) {
        for (int i = 0; i < SND_REGS; i++) {
            u32 ours = snd_regs[i].ours, is = SND_REG(snd_regs[i].at);
            if ((is ^ g_snd_good[i]) & ours) { SND_REG(snd_regs[i].at) = (is & ~ours) | (g_snd_good[i] & ours); }
        }
        SND_SYNC();
        os_time_dly(1);
    }
    if (!len) { return; }
    JL_APA->APA_CON0 = (JL_APA->APA_CON0 & ~(1u << 4 | 1u << 5)) | 1u << 6;
    SND_SYNC();
    os_time_dly(1);
    JL_APA->APA_SWP = 0;
    JL_APA->APA_HRP = 0;
    JL_APA->APA_CON0 |= 1u << 4;
    SND_SYNC();
    os_time_dly(1);
    JL_APA->APA_CON1 |= 1u << 20;
    os_time_dly(1);
    JL_APA->APA_SWP = (u16)(len - 1);
    JL_APA->APA_HRP = (u16)(len - 1);
    SND_SYNC();
    os_time_dly(1);
    JL_APA->APA_SWN = 1;
    SND_SYNC();
}

static void snd_close(void)
{
    JL_APA->APA_VL0 = 0;                /* or JieLi's code waits for a fade that may never end */
    audio_dac_channel_close(NULL);
    audio_dac_stop(&dac_hdl);
    audio_dac_close(&dac_hdl);
}

static void (*volatile g_snd_tell)(int step);    /* hears of each thing that is tried */
#define SND_TELL(step) do { if (g_snd_tell) { g_snd_tell(step); } } while (0)

static void snd_task(void *arg)
{
    static s32 out[SND_FRAMES * 2];
    int open = 0, quiet = 0, fails = 0, fine = 0;
    (void)arg;
    for (;;) {
#if BADGE_DOOM
        if (g_snd_doom) { doom_watch(); }
#endif
        if (!open) {
            if (!(g_snd_next || g_snd_doom) || g_snd_failed) {
                os_time_dly(2);
                continue;
            }
            audio_dac_set_volume(&dac_hdl, 16);
            audio_dac_set_sample_rate(&dac_hdl, SND_RATE);
            audio_dac_start(&dac_hdl);
            audio_dac_channel_start(NULL);
            audio_dac_set_digital_vol(&dac_hdl, 16384);
            JL_APA->APA_VL0 = 0x40004000;       /* full scale, as in JieLi's demo */
            /* its interrupt is only for JieLi's own books */
            JL_APA->APA_CON0 = (JL_APA->APA_CON0 & ~(1u << 5)) | 1u << 6;
            open = 1;
            quiet = fine = 0;
        }
        int both = get_dac_channel_num() == 2, wide = audio_general_out_dev_bit_width() != 0;
        int count = 0, playing = 0;
        for (int i = 0; i < SND_FRAMES; i++) {
            int value = snd_sample();
            playing |= value;
            for (int side = 0; side <= both; side++, count++) {
                if (wide) { out[count] = value * 256; } else { ((s16 *)out)[count] = value; }
            }
        }
        int size = (both + 1) * (wide ? 4 : 2), stuck = 0, done = 0;
        while (!(done = snd_put((u8 *)out, SND_FRAMES, size)) && stuck < 20) {
            os_time_dly(1);             /* its ring is full */
            stuck++;
        }
        quiet = playing || g_snd_doom ? 0 : quiet + 1;
        if (done) {
            if (fails) { SND_TELL(5); }     /* it works again */
            fails = 0;
            if (++fine == 200) {        /* a second of sound: this is how it has to be */
                snd_look(g_snd_good);
                g_snd_known = 1;
            }
        }
        if (!done || g_snd_again) {     /* it took nothing for 0.2 s, and it holds much less */
            if (!done) {
                if (!fails) {
                    g_snd_place = (u32)JL_APA->APA_SWN << 16 | JL_APA->APA_SWP;
                    if (g_snd_known) { snd_look(g_snd_bad); }
                }
                g_snd_restarts++;
                fails++;
            }
            g_snd_again = 0;
            SND_TELL(1);
            snd_nudge();
            SND_TELL(2);
            if (fails && fails % 4 == 0) {      /* that does not help: all of it, from the start */
                SND_TELL(3);
                snd_close();
                open = 0;
                SND_TELL(4);
                os_time_dly(50);
            }
            if (fails >= 9) {           /* nor does that */
                if (g_snd_doom) { os_time_dly(100); } else { g_snd_failed = 1; }
            }
        }
        if (open && (g_snd_failed || quiet > 10 * SND_RATE / SND_FRAMES)) {     /* 10 s of silence */
            snd_close();
            open = 0;
        }
    }
}

static void snd_init(void)
{
    if (os_task_create(snd_task, NULL, SND_PRIORITY, 1024, 0, "badge_snd")) { g_snd_failed = 1; }
}
#endif
