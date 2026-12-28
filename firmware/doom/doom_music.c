/* Doom's music on the BG02 pin: reads the game's own songs (MUS files) and plays them on a
 * small two-tone FM synth, much like the sound cards of the time. GPL v2 or later.
 *
 * It runs in the sound task. The game's task only leaves a wish in want, which is picked up
 * at the start of the next block. 22050 samples a second, in blocks of a third of a tick. */
#include "doom_music.h"

enum { VOICES = 14, CHANNELS = 16, DRUMS = 15, BLOCKS = 420 };  /* blocks a second; a tick has 3 */
#define LEVEL 5600                      /* the loudest that one voice gets */

static const int16_t sine[256] = {
    402, 1206, 2009, 2811, 3612, 4410, 5205, 5998, 6786, 7571, 8351, 9126,
    9896, 10659, 11417, 12167, 12910, 13645, 14372, 15090, 15800, 16499, 17189, 17869,
    18537, 19195, 19841, 20475, 21096, 21705, 22301, 22884, 23452, 24007, 24547, 25072,
    25582, 26077, 26556, 27019, 27466, 27896, 28310, 28706, 29085, 29447, 29791, 30117,
    30424, 30714, 30985, 31237, 31470, 31685, 31880, 32057, 32213, 32351, 32469, 32567,
    32646, 32705, 32745, 32765, 32765, 32745, 32705, 32646, 32567, 32469, 32351, 32213,
    32057, 31880, 31685, 31470, 31237, 30985, 30714, 30424, 30117, 29791, 29447, 29085,
    28706, 28310, 27896, 27466, 27019, 26556, 26077, 25582, 25072, 24547, 24007, 23452,
    22884, 22301, 21705, 21096, 20475, 19841, 19195, 18537, 17869, 17189, 16499, 15800,
    15090, 14372, 13645, 12910, 12167, 11417, 10659, 9896, 9126, 8351, 7571, 6786,
    5998, 5205, 4410, 3612, 2811, 2009, 1206, 402, -402, -1206, -2009, -2811,
    -3612, -4410, -5205, -5998, -6786, -7571, -8351, -9126, -9896, -10659, -11417, -12167,
    -12910, -13645, -14372, -15090, -15800, -16499, -17189, -17869, -18537, -19195, -19841, -20475,
    -21096, -21705, -22301, -22884, -23452, -24007, -24547, -25072, -25582, -26077, -26556, -27019,
    -27466, -27896, -28310, -28706, -29085, -29447, -29791, -30117, -30424, -30714, -30985, -31237,
    -31470, -31685, -31880, -32057, -32213, -32351, -32469, -32567, -32646, -32705, -32745, -32765,
    -32765, -32745, -32705, -32646, -32567, -32469, -32351, -32213, -32057, -31880, -31685, -31470,
    -31237, -30985, -30714, -30424, -30117, -29791, -29447, -29085, -28706, -28310, -27896, -27466,
    -27019, -26556, -26077, -25582, -25072, -24547, -24007, -23452, -22884, -22301, -21705, -21096,
    -20475, -19841, -19195, -18537, -17869, -17189, -16499, -15800, -15090, -14372, -13645, -12910,
    -12167, -11417, -10659, -9896, -9126, -8351, -7571, -6786, -5998, -5205, -4410, -3612,
    -2811, -2009, -1206, -402,
};
static const uint32_t steps[12] = {     /* the highest octave, C to B */
    815363807, 863847862, 915214929, 969636441,
    1027294024, 1088380105, 1153098554, 1221665363,
    1294309365, 1371273005, 1452813141, 1539201906,
};

/* How far something falls in a block if it takes that many ms to get down to a third. */
#define FALL(ms) ((uint16_t)(65536 - 65536 * 10 / ((ms) * BLOCKS / 100)))
/* A phase of so many tenths of a radian for each unit of the sine table. */
#define BEND(tenths) ((tenths) * 2086)

typedef struct {
    uint8_t ratio;                      /* pitch of the second tone, in halves of the first */
    uint8_t loud;                       /* of 100 */
    uint8_t echo;                       /* how much the second tone bends itself: rough sound */
    uint8_t attack;                     /* blocks */
    uint8_t bright, bright_end;         /* how much the second bends the first, in tenths */
    uint8_t sustain;                    /* of 100 */
    uint16_t dull, decay, release;
} patch_t;

/* One for each family of eight instruments, then some that the songs lean on. */
static const patch_t patches[] = {
    { 2, 70, 0, 1, 25,  4,  0, FALL(250), FALL(700), FALL(90) },        /* piano */
    { 7, 60, 0, 1, 18,  2,  0, FALL(200), FALL(500), FALL(200) },       /* bells */
    { 4, 45, 0, 2, 15, 13, 90, FALL(400), FALL(900), FALL(40) },        /* organ */
    { 2, 60, 3, 1, 30, 12, 20, FALL(180), FALL(450), FALL(60) },        /* guitar */
    { 2, 95, 4, 1, 45, 20, 45, FALL(140), FALL(500), FALL(50) },        /* bass */
    { 2, 50, 4, 14, 14, 16, 85, FALL(400), FALL(900), FALL(130) },      /* strings */
    { 2, 50, 3, 18, 12, 15, 90, FALL(400), FALL(900), FALL(170) },      /* choir */
    { 2, 60, 4, 5, 12, 24, 80, FALL(120), FALL(600), FALL(60) },        /* brass */
    { 2, 60, 3, 4, 20, 18, 85, FALL(200), FALL(600), FALL(50) },        /* reeds */
    { 2, 60, 0, 6,  6,  5, 90, FALL(200), FALL(600), FALL(60) },        /* pipes */
    { 2, 50, 6, 2, 24, 22, 90, FALL(300), FALL(900), FALL(50) },        /* lead */
    { 3, 45, 2, 40, 10, 20, 90, FALL(900), FALL(900), FALL(300) },      /* pad */
    { 5, 45, 2, 20, 16, 12, 80, FALL(700), FALL(900), FALL(250) },      /* effects */
    { 6, 60, 0, 1, 20,  2,  0, FALL(120), FALL(350), FALL(120) },       /* plucked */
    { 3, 95, 3, 1, 40,  3,  0, FALL(60),  FALL(220), FALL(150) },       /* drums with a pitch */
    { 5, 25, 7, 8, 40, 30, 40, FALL(300), FALL(500), FALL(100) },       /* noises */
    { 2, 58, 8, 1, 50, 34, 80, FALL(300), FALL(1200), FALL(45) },       /* 16: loud guitars */
    { 4, 50, 0, 1, 14,  2,  0, FALL(200), FALL(600), FALL(300) },       /* 17: harp and pizzicato */
};

typedef struct { uint16_t from, to; uint8_t tone, hiss, thin; uint16_t slide, tone_fall, hiss_fall; } drum_t;
enum { KICK, SNARE, STICK, HAT, OPEN_HAT, CRASH, RIDE, TOM, WOOD, BELL };
static const drum_t drums[] = {         /* Hz, loudness of 100, whether the hiss is thin */
    [KICK]     = { 420, 62, 130, 25, 1, FALL(22), FALL(110), FALL(5) },
    [SNARE]    = { 330, 180, 60, 75, 0, FALL(30), FALL(60), FALL(75) },
    [STICK]    = { 1100, 800, 60, 30, 1, FALL(20), FALL(18), FALL(10) },
    [HAT]      = { 0, 0, 0, 38, 1, FALL(20), FALL(20), FALL(22) },
    [OPEN_HAT] = { 0, 0, 0, 36, 1, FALL(20), FALL(20), FALL(130) },
    [CRASH]    = { 0, 0, 0, 55, 1, FALL(20), FALL(20), FALL(420) },
    [RIDE]     = { 2900, 2850, 12, 22, 1, FALL(50), FALL(200), FALL(120) },
    [TOM]      = { 0, 0, 110, 14, 0, FALL(70), FALL(140), FALL(18) },
    [WOOD]     = { 1700, 1500, 60, 0, 0, FALL(20), FALL(25), FALL(5) },
    [BELL]     = { 5200, 5200, 25, 0, 0, FALL(50), FALL(170), FALL(5) },
};

typedef struct {
    uint8_t kind;                       /* 0 = free, 1 = a tone, 2 = a drum */
    uint8_t channel, note, held;
    const patch_t *patch;
    const drum_t *drum;
    uint32_t phase, phase2, step, step2, base;
    int32_t gain;                       /* what the last block ended with */
    int32_t loud, env, bright, most;    /* env and bright: 65536 = all of it; drums keep the hiss in bright */
    int32_t last;
    uint8_t rising, rich;               /* rich: of 16, more overtones for low notes */
} voice_t;

static volatile struct { const uint8_t *song; int size, loop, count; } want;
static volatile int volume = 15;
static voice_t voices[VOICES];
static struct { uint8_t program, volume, velocity; uint16_t bend; } channels[CHANNELS];
static const uint8_t *song, *at, *end;
static int seen, loop, wait, third;
static uint32_t dice = 0x1234567;

void doom_music_play(const uint8_t *mus, int size, int again)
{
    want.song = mus;
    want.size = size;
    want.loop = again;
    want.count++;                       /* last: now it may be read */
}

static volatile unsigned restarts;
void doom_music_volume(int v) { volume = v; }
unsigned doom_music_restarts(void) { return restarts; }

static void rewind_song(void)
{
    for (int i = 0; i < CHANNELS; i++) {
        channels[i].program = 0;
        channels[i].volume = channels[i].velocity = 100;
        channels[i].bend = 32768;       /* 32768 = as written */
    }
    at = song ? song + (song[6] | song[7] << 8) : 0;
    wait = 0;
}

static void let_go(int channel, int note)       /* note -1 = all of them */
{
    for (voice_t *v = voices; v < voices + VOICES; v++) {
        if (v->kind == 1 && v->held && (channel < 0 || v->channel == channel) && (note < 0 || v->note == note)) { v->held = 0; }
    }
}

static voice_t *free_voice(void)
{
    voice_t *best = voices;
    int least = 0x7FFFFFFF;
    for (voice_t *v = voices; v < voices + VOICES; v++) {
        if (!v->kind) { return v; }
        int worth = (v->env >> 4) * (v->loud >> 4) / 16 + (v->held ? 1 << 24 : 0);
        if (worth < least) { least = worth; best = v; }
    }
    return best;
}

static const patch_t *patch_for(int program)
{
    if (program >= 29 && program <= 31) { return &patches[16]; }
    if (program == 45 || program == 46) { return &patches[17]; }
    if (program == 47 || (program >= 116 && program <= 118)) { return &patches[14]; }
    static const uint8_t family[16] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 };
    return &patches[family[program >> 3 & 15]];
}

static uint32_t hertz(int f) { return (uint32_t)f * (0xFFFFFFFFu / DOOM_MUSIC_RATE); }

static void hit(int note, int loud)
{
    int k;
    switch (note) {
    case 35: case 36: k = KICK; break;
    case 38: case 40: case 39: k = SNARE; break;
    case 37: k = STICK; break;
    case 42: case 44: case 54: case 69: case 70: k = HAT; break;
    case 46: k = OPEN_HAT; break;
    case 49: case 52: case 55: case 57: k = CRASH; break;
    case 51: case 53: case 59: k = RIDE; break;
    case 41: case 43: case 45: case 47: case 48: case 50: k = TOM; break;
    case 80: case 81: k = BELL; break;
    default: k = WOOD; break;
    }
    if (k == HAT) {                     /* closing it stops the open one */
        for (voice_t *v = voices; v < voices + VOICES; v++) { if (v->drum == &drums[OPEN_HAT]) { v->kind = 0; v->drum = 0; } }
    }
    voice_t *v = free_voice();
    memset(v, 0, sizeof(*v));
    v->kind = 2;
    v->channel = DRUMS;
    v->note = (uint8_t)note;
    v->drum = &drums[k];
    v->loud = loud;
    v->env = v->bright = 65536;
    v->step = hertz(k == TOM ? 200 + (note - 41) * 22 : v->drum->from);
    v->base = hertz(k == TOM ? 95 + (note - 41) * 11 : v->drum->to);
}

static void press(int channel, int note)
{
    int loud = channels[channel].velocity * channels[channel].volume / 127;
    loud = loud * LEVEL / 127;
    if (channel == DRUMS) { hit(note, loud); return; }
    let_go(channel, note);
    voice_t *v = free_voice();
    const patch_t *p = patch_for(channels[channel].program);
    memset(v, 0, sizeof(*v));
    v->kind = v->held = v->rising = 1;
    v->channel = (uint8_t)channel;
    v->note = (uint8_t)note;
    v->patch = p;
    v->loud = loud * p->loud / 100;
    v->bright = 65536;
    if (note > 119) { note = 119; }
    v->base = steps[note % 12] >> (9 - note / 12);
    v->rich = (uint8_t)(note < 60 ? 16 + (60 - note) * 5 / 6 : 16);
    /* Overtones that would not fit under half the sample rate come back as wrong notes. */
    uint32_t second = v->base / 2 * p->ratio;
    int most = (int)(0x70000000u / (second / 10 + 1)) - 10;
    v->most = most < 0 ? 0 : most > 100 ? 100 : most;
}

static void read_events(void)
{
    for (int guard = 0; guard < 400 && at; guard++) {
        if (at < song || at >= end) {           /* should not happen: a song has an end mark */
            let_go(-1, -1);
            at = 0;
            return;
        }
        int event = *at++, channel = event & 15, a = 0;
        switch (event >> 4 & 7) {
        case 0: let_go(channel, *at++ & 127); break;
        case 1:
            a = *at++;
            if (a & 128) { channels[channel].velocity = *at++ & 127; }
            press(channel, a & 127);
            break;
        case 2: {                       /* 128 = none, 64 = a semitone */
            int t = *at++ - 128;
            channels[channel].bend = (uint16_t)(32768 + t * 2957 / 100 + t * t * 1334 / 100000);
            break; }
        case 3:
            a = *at++ & 127;
            if (a == 10 || a == 11) { let_go(channel, -1); }
            break;
        case 4:
            a = *at++ & 127;
            if (a == 0) { channels[channel].program = *at & 127; }
            if (a == 3) { channels[channel].volume = *at & 127; }
            at++;
            break;
        case 6:
            let_go(-1, -1);
            if (!loop) { song = at = 0; return; }
            rewind_song();
            wait = 1;
            return;
        default: break;
        }
        if (event & 128) {
            int ticks = 0, more = 128;
            while ((more & 128) && at < end) { more = *at++; ticks = ticks << 7 | (more & 127); }
            wait = ticks;
            if (ticks) { return; }
        }
    }
}

static void tone(voice_t *v, int32_t *out, int n)
{
    const patch_t *p = v->patch;
    int full = p->sustain * 65536 / 100;
    if (!v->held) {
        v->env = (int)((uint32_t)(v->env >> 1) * p->release >> 15);
        if (v->env < 500) { v->kind = 0; }
    } else if (v->rising) {
        v->env += 65536 / p->attack;
        if (v->env >= 65536) { v->env = 65536; v->rising = 0; }
    } else {
        v->env = full + (int)((uint32_t)((v->env - full) >> 1) * p->decay >> 15);
        if (v->env < 300) { v->kind = 0; }
    }
    v->bright = (int)((uint32_t)(v->bright >> 1) * p->dull >> 15);
    int bright = p->bright_end + ((p->bright - p->bright_end) * (v->bright >> 8) >> 8);
    bright = bright * v->rich >> 4;     /* a small speaker has no bass: the overtones carry it */
    if (bright > v->most) { bright = v->most; }
    uint32_t depth = BEND((uint32_t)bright), echo = BEND((uint32_t)p->echo) / 2;
    uint32_t step = (uint32_t)((uint64_t)v->base * channels[v->channel].bend >> 15), step2 = step / 2 * p->ratio;
    uint32_t phase = v->phase, phase2 = v->phase2;
    int gain = v->gain, target = v->kind ? (int)((v->env >> 4) * v->loud) >> 4 : 0;    /* 256 times */
    int slope = (target - gain) / n;
    int32_t last = v->last;
    for (int i = 0; i < n; i++) {
        last = sine[(phase2 + (uint32_t)last * echo) >> 24];
        out[i] += sine[(phase + (uint32_t)last * depth) >> 24] * (gain >> 6) >> 17;
        phase += step;
        phase2 += step2;
        gain += slope;
    }
    v->phase = phase;
    v->phase2 = phase2;
    v->gain = gain;
    v->last = last;
}

static void drum(voice_t *v, int32_t *out, int n)
{
    const drum_t *d = v->drum;
    int a = (v->env >> 8) * v->loud / 100 * d->tone >> 8, b = (v->bright >> 8) * v->loud / 100 * d->hiss >> 8;
    if (a > 0) {
        uint32_t phase = v->phase;
        for (int i = 0; i < n; i++) { out[i] += sine[phase >> 24] * a >> 15; phase += v->step; }
        v->phase = phase;
        v->step = v->base + (uint32_t)((uint64_t)(v->step - v->base) * d->slide >> 16);
    }
    if (b > 0) {
        int32_t last = v->last;
        uint32_t x = dice;
        for (int i = 0; i < n; i++) {
            x ^= x << 13; x ^= x >> 17; x ^= x << 5;
            int now = (int16_t)x;
            out[i] += (d->thin ? (now - last) / 2 : (now + last) / 2) * b >> 15;
            last = now;
        }
        dice = x;
        v->last = last;
    }
    v->env = (int)((uint32_t)(v->env >> 1) * d->tone_fall >> 15);
    v->bright = (int)((uint32_t)(v->bright >> 1) * d->hiss_fall >> 15);
    if (a < 4 && b < 4) { v->kind = 0; }
}

int doom_music_next(void)
{
    static int32_t block[53];
    static uint8_t left, size;
    if (left) { return block[size - left--]; }
    if (seen != want.count) {
        seen = want.count;
        let_go(-1, -1);
        song = want.song;
        loop = want.loop;
        end = song ? song + want.size : 0;
        if (song && (want.size < 20 || memcmp(song, "MUS\x1a", 4))) { song = 0; }
        rewind_song();
        third = 0;
    }
    /* If a song that should go on for ever is gone, start it again. */
    if (!at && want.loop && want.song && want.size >= 20) {
        song = want.song;
        end = song + want.size;
        loop = 1;
        rewind_song();
        restarts++;
    }
    if (!third) {
        if (wait) { wait--; }
        if (!wait) { read_events(); }
    }
    third = (third + 1) % 3;
    size = size == 53 ? 52 : 53;        /* 52.5 on average */
    memset(block, 0, sizeof(block));
    for (voice_t *v = voices; v < voices + VOICES; v++) {
        if (v->kind == 1) { tone(v, block, size); }
        else if (v->kind == 2) { drum(v, block, size); }
    }
    static int32_t low;
    int v = volume;
    for (int i = 0; i < size; i++) {
        int s = block[i];
        low += s * 16 - (low >> 4);     /* takes out what the speaker cannot play, below 220 Hz */
        s -= low >> 8;
        s = s * 3 / 2;
        int over = s > 7000 ? s - 7000 : s < -7000 ? s + 7000 : 0;
        s -= over - over / 3;           /* the loudest moments are squeezed, not cut off */
        s = s > 16000 ? 16000 : s < -16000 ? -16000 : s;
        block[i] = s * v / 15;
    }
    left = (uint8_t)(size - 1);
    return block[0];
}
