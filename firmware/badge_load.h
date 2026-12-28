/* Puts Doom's data into the pin's storage, over Bluetooth, for bg02_doom.py. Included once,
 * by qix_raw_flash.c. It can only touch the space of the stock pictures: not their first
 * sector (the index), nor anything that starting up or updating needs.
 *
 *   0xD0 [address][4096]     erase a sector           -> 0xD8 [state][address]
 *   0xD1 [address][data]     write and read back      -> 0xD9 [state][next address]
 *   0xD5 [address][length]   ask for a checksum       -> 0xDD [state][crc32]
 *   state: 0 = done, 1 = it did not take, 2 = not allowed */
#define LOAD_FROM 0x105000u
#define LOAD_END  0x1DC000u
#define LOAD_MOST 512
extern u32 load_read(u8 *buf, u32 addr, u32 len) __asm__("sfc_read");
extern u32 load_write(const u8 *buf, u32 addr, u32 len) __asm__("sfc_write");
extern bool load_erase(int cmd, u32 addr) __asm__("sfc_erase");
static u8 g_load_buf[LOAD_MOST] __attribute__((aligned(4)));

static u32 load_u32(const u8 *p) { return p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24; }

/* Is the storage the same as this, or blank if there is nothing to compare? */
static int load_same(const u8 *data, u32 addr, u32 len)
{
    u8 b[64];
    for (u32 at = 0; at < len; at += sizeof(b)) {
        u32 n = len - at < sizeof(b) ? len - at : sizeof(b);
        load_read(b, addr + at, n);
        for (u32 i = 0; i < n; i++) {
            if (b[i] != (data ? data[at + i] : 0xFF)) { return 0; }
        }
    }
    return 1;
}

static int badge_load_handle(u8 cmd, const u8 *p, u16 plen)
{
    if ((cmd != 0xD0 && cmd != 0xD1 && cmd != 0xD5) || plen < 5) { return 0; }
    u32 addr = load_u32(p), len = cmd == 0xD1 ? plen - 4u : plen >= 8 ? load_u32(p + 4) : 0, value = addr + len;
    u8 state = 2;
    if (addr >= LOAD_FROM && addr < LOAD_END && len && len <= LOAD_END - addr) {
        if (cmd == 0xD0 && len == 4096 && !(addr & 4095)) {
            value = addr;
            load_erase(2, addr);
            state = !load_same(NULL, addr, len);
        } else if (cmd == 0xD1 && len <= LOAD_MOST && !((addr | len) & 3)) {
            memcpy(g_load_buf, p + 4, len);
            load_write(g_load_buf, addr, len);
            state = !load_same(g_load_buf, addr, len);
        } else if (cmd == 0xD5 && len <= 65536) {
            value = 0xFFFFFFFFu;
            for (u32 at = 0; at < len; at += LOAD_MOST) {
                u32 n = len - at < LOAD_MOST ? len - at : LOAD_MOST;
                load_read(g_load_buf, addr + at, n);
                for (u32 i = 0; i < n; i++) {
                    value ^= g_load_buf[i];
                    for (int bit = 0; bit < 8; bit++) { value = value >> 1 ^ (0xEDB88320u & -(value & 1)); }
                }
            }
            value = ~value;
            state = 0;
        }
    }
    u8 r[5] = { state, (u8)value, (u8)(value >> 8), (u8)(value >> 16), (u8)(value >> 24) };
    raw_send(cmd + 8, r, 5);
    return 1;
}
