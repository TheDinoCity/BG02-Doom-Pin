/* What the games and the Bluetooth code share about the controller. */
#ifndef BADGE_PAD_API_H
#define BADGE_PAD_API_H

enum { XPAD_LEFT = 1, XPAD_RIGHT = 2, XPAD_UP = 4, XPAD_DOWN = 8,
       XPAD_A = 16, XPAD_B = 32, XPAD_X = 64, XPAD_Y = 128 };
enum { XPAD_OFF, XPAD_REST, XPAD_SCAN, XPAD_FOUND, XPAD_CONNECT, XPAD_PAIR, XPAD_SEARCH, XPAD_SETUP,
       XPAD_READY };
#define XPAD_LOG 32                      /* a power of two */

extern volatile u8 g_badge_pad;
void badge_pad_start(void);
void badge_pad_stop(void);
void badge_pad_service(void);
u8 badge_pad_phase(void);
u8 badge_pad_busy(void);
u8 badge_pad_raw(u8 *out);
void badge_pad_log(char *out, int size);
void badge_pad_on_adv(const u8 *packet, u16 size);
#endif
