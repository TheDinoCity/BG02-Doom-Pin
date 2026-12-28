/* Xbox controller over Bluetooth LE, for the BG02 custom firmware.
 * Included once, inside ble_rcsp_multi_client.c, whose connection code it reuses.
 *
 * The Bluetooth callbacks below only store what happened. pad_service() runs in the menu
 * task and makes every decision, so nothing here blocks the Bluetooth task. */
#ifndef BADGE_PAD_H
#define BADGE_PAD_H

#include "badge_pad_api.h"

/* Not every build of the closed library may have this one. */
extern void sm_set_master_authentication_requirements(uint8_t auth_req) __attribute__((weak));

#define XPAD_REPORTS 4                   /* input reports to switch on */

volatile u8 g_badge_pad;                /* buttons held, XPAD_ values */
static struct {
    volatile u8 phase, found, linked, ended, encrypted, searched, live;
    u8 addr[6], addr_type;
    u8 method, asked, step;
    u8 old_flags, old_maker;
    volatile u8 flags, maker;           /* from its advert, to tell pairing mode apart */
    volatile u8 count;                  /* reports found */
    u16 reports[XPAD_REPORTS];
    u32 since;
    volatile u8 raw[16], raw_len;
    volatile u8 log_code[XPAD_LOG], log_value[XPAD_LOG], log_total;
} g_padlink;

/* Ways to connect, tried in turn. Times are in the units of the Bluetooth standard.
 * wide: how long the controller listens for our first packet, in 1.25 ms steps (the library
 * always says 2). aim: 1 = time that packet from the moment the controller's advert came in,
 * 0 = leave it to the library, which counts from whenever it gets around to it. */
static const struct {
    u8 ext, window, min, max, pair;     /* pair: 1 = ask at once, 0 = let the link settle */
    u8 wide, aim;
    u16 timeout;
} pad_methods[] = {
    { 0, 0, 24, 24, 0, 8, 1, 400 },
    { 0, 0, 24, 24, 0, 2, 1, 400 },
    { 1, 48, 40, 40, 0, 8, 0, 600 },
    { 1, 96, 40, 40, 1, 8, 1, 600 },
};
#define PAD_METHODS (sizeof(pad_methods) / sizeof(pad_methods[0]))

static void pad_note(char code, u8 value)
{
    u8 at = g_padlink.log_total % XPAD_LOG;
    g_padlink.log_code[at] = code;
    g_padlink.log_value[at] = value;
    g_padlink.log_total++;
}

static void pad_phase(u8 phase)
{
    g_padlink.phase = phase;
    g_padlink.since = timer_get_ms();
}

/* ---- The first packet of a link ------------------------------------------------- */

/* The radio library reaches its baseband through a table of functions. While we wait for the
 * controller to answer, a copy of that table stands in for it, so that we can set when our
 * first packet goes out, and measure. These run in the radio's interrupts. */
struct pad_radio_ops {
    void *before[9];
    int (*initiating)(void *hw, u8 *conn);
    void (*handler)(void *hw, void *priv, const void *handler);
    void *packet;
    void (*ioctrl)(void *hw, int ctrl, ...);
    void *after[4];
};
struct pad_radio_handler {
    void (*rx)(void *priv, void *rx, int param);
    void *post;
    void *tx;
    void (*event)(void *priv, int type, int param);
    void *post_event;
};
extern const struct pad_radio_ops *__ble_ops;
extern const struct pad_radio_handler conn_handler;
extern u32 bb_le_clk_get_time_us(void);

static const struct pad_radio_ops *pad_real_ops;
static struct pad_radio_ops pad_ops;
static struct pad_radio_handler pad_handler;
static volatile struct {
    u32 heard;                          /* when the advert that we answer came in */
    u8 late, rounds, replies, other;
} g_padradio;

static void pad_radio_rx(void *priv, void *rx, int param)
{
    if (g_padradio.replies < 255) { g_padradio.replies++; }
    conn_handler.rx(priv, rx, param);
}

static void pad_radio_event(void *priv, int type, int param)
{
    if (!type && g_padradio.rounds < 255) { g_padradio.rounds++; }
    conn_handler.event(priv, type, param);
}

static int pad_radio_initiating(void *hw, u8 *conn)
{
    /* conn: 8 bytes about scanning, then the link: address 4, check 3, window size, offset... */
    conn[8 + 7] = pad_methods[g_padlink.method].wide;
    return pad_real_ops->initiating(hw, conn);
}

static void pad_radio_handler_set(void *hw, void *priv, const void *handler)
{
    pad_real_ops->handler(hw, priv, handler == &conn_handler ? &pad_handler : handler);
}

static void pad_radio_ioctrl(void *hw, int ctrl, ...)
{
    int a, b, c;
    __builtin_va_list ap;
    __builtin_va_start(ap, ctrl);       /* the real one takes three more at most */
    a = __builtin_va_arg(ap, int);
    b = __builtin_va_arg(ap, int);
    c = __builtin_va_arg(ap, int);
    __builtin_va_end(ap);
    if (ctrl == 40 && a == 6) {         /* an advert that the radio is answering */
        g_padradio.heard = bb_le_clk_get_time_us();
    } else if (ctrl == 6 && g_padradio.heard) {     /* the link starts */
        u8 *radio = *(u8 **)hw;
        const u8 *link = (const u8 *)(intptr_t)a;
        volatile u32 *first = (volatile u32 *)(radio + 508);
        u32 late = (bb_le_clk_get_time_us() - g_padradio.heard) / 100;
        g_padradio.late = late > 255 ? 255 : late;
        g_padradio.other = memcmp(radio + 412, (const void *)g_padlink.addr, 6) != 0;
        /* 493 is the radio's state, 3 = answering; the time is unset (all ones) until now */
        if (pad_methods[g_padlink.method].aim && radio[493] == 3 && *first == 0xFFFFFFFF) {
            /* Our answer ends about 0.5 ms after the advert. The controller listens from
             * 1.25 ms after that plus the offset, for the window: aim for its middle. */
            u32 offset = link[8] | link[9] << 8;
            *first = g_padradio.heard + 500 + 1250 + offset * 1250
                     + pad_methods[g_padlink.method].wide * 625;
        }
    }
    pad_real_ops->ioctrl(hw, ctrl, a, b, c);
}

static void pad_radio_hook(void)
{
    memset((void *)&g_padradio, 0, sizeof(g_padradio));
    if (pad_real_ops) {
        __ble_ops = &pad_ops;
        return;
    }
    const struct pad_radio_ops *real = __ble_ops;
    memcpy(&pad_ops, real, sizeof(pad_ops));
    pad_ops.initiating = pad_radio_initiating;
    pad_ops.handler = pad_radio_handler_set;
    pad_ops.ioctrl = pad_radio_ioctrl;
    memcpy(&pad_handler, &conn_handler, sizeof(pad_handler));
    pad_handler.rx = pad_radio_rx;
    pad_handler.event = pad_radio_event;
    pad_real_ops = real;
    __ble_ops = &pad_ops;
}

/* pad_real_ops stays set: a call may still be on its way through the copy. */
static void pad_radio_unhook(void)
{
    if (pad_real_ops) { __ble_ops = pad_real_ops; }
}

/* ---- Bluetooth callbacks ------------------------------------------------------- */

/* Is this advert from a game controller? Looks at its appearance and its name. */
static int pad_is_controller(const u8 *data, u8 len)
{
    int match = 0;
    for (u8 i = 0; i + 1 < len && data[i];) {
        u8 size = data[i], type = data[i + 1];
        const u8 *value = &data[i + 2];
        if (i + 1 + size > len) { break; }
        if (type == 0x19 && size == 3 && value[1] == 0x03 && (value[0] == 0xC4 || value[0] == 0xC3)) {
            match = 1;
        }
        if ((type == 0x08 || type == 0x09) && size >= 5 && !memcmp(value, "Xbox", 4)) { match = 1; }
        if (type == 0x01 && size == 2) { g_padlink.flags = value[0]; }
        if (type == 0xFF && size >= 4 && value[0] == 0x06 && !value[1]) { g_padlink.maker = value[2]; }
        i += size + 1;
    }
    return match;
}

void badge_pad_on_adv(const u8 *packet, u16 size)
{
    if (g_padlink.phase != XPAD_SCAN || g_padlink.found || size < 12) { return; }
    const adv_report_t *r = (const adv_report_t *)&packet[2];
    int room = (int)size - (int)((const u8 *)r->data - packet);
    if (room <= 0 || r->length > room) { return; }
    if (r->event_type == 2 || r->event_type == 3) { return; }       /* cannot be connected to */
    if (!pad_is_controller(r->data, r->length)) { return; }
    memcpy(g_padlink.addr, r->address, 6);
    g_padlink.addr_type = r->address_type;
    if (g_padlink.flags != g_padlink.old_flags) { pad_note('G', g_padlink.old_flags = g_padlink.flags); }
    if (g_padlink.maker != g_padlink.old_maker) { pad_note('M', g_padlink.old_maker = g_padlink.maker); }
    if ((r->event_type << 4 | r->address_type) != 1) { pad_note('F', r->event_type << 4 | r->address_type); }
    g_padlink.found = 1;
}

static void pad_packet_handler(void *hdl, uint8_t type, uint16_t channel, uint8_t *packet, uint16_t size)
{
    u8 event = type == HCI_EVENT_PACKET ? packet[0] : 0;
    if (event == GAP_EVENT_ADVERTISING_REPORT && g_padlink.phase) {
        badge_pad_on_adv(packet, size);
        return;
    }
    u16 before = client_con_handle[cur_dev_cid];
    cbk_packet_handler(hdl, type, channel, packet, size);
    if (!g_padlink.phase) { return; }
    u16 now = client_con_handle[cur_dev_cid];
    if (event == HCI_EVENT_LE_META && (packet[2] == HCI_SUBEVENT_LE_ENHANCED_CONNECTION_COMPLETE
                                       || packet[2] == HCI_SUBEVENT_LE_CONNECTION_COMPLETE)) {
        pad_radio_unhook();
        if (packet[3]) { pad_note('K', packet[3]); }
        if (g_padradio.heard) { pad_note('W', g_padradio.late); }
        if (g_padradio.other) { pad_note('Z', g_padradio.other); }
        if (now) { g_padlink.linked = 1; }
    } else if (event == HCI_EVENT_DISCONNECTION_COMPLETE && before && !now) {
        pad_note('V', g_padradio.rounds);
        if (g_padradio.replies) { pad_note('r', g_padradio.replies); }
        pad_note('D', packet[5]);
        g_badge_pad = 0;
        g_padlink.ended = 1;
    } else if (event == HCI_EVENT_ENCRYPTION_CHANGE) {
        pad_note('E', packet[2]);
        if (!packet[2]) { g_padlink.encrypted = 1; }
    }
}

static void pad_sm_handler(void *hdl, uint8_t type, uint16_t channel, uint8_t *packet, uint16_t size)
{
    if (g_padlink.phase && type == HCI_EVENT_PACKET) {
        if (packet[0] == SM_EVENT_PAIR_PROCESS) {
            pad_note('P', ((sm_just_event_t *)packet)->data[0]);
        } else {
            pad_note('p', packet[0]);
        }
    }
    smbox_client_cbk_sm_packet_handler(hdl, type, channel, packet, size);
}

/* Xbox report: four 16-bit sticks, two triggers, d-pad (1 = up, clockwise), buttons. */
static void pad_decode(const u8 *d)
{
    static const u8 hat[9] = { 0, XPAD_UP, XPAD_UP | XPAD_RIGHT, XPAD_RIGHT, XPAD_DOWN | XPAD_RIGHT,
                               XPAD_DOWN, XPAD_DOWN | XPAD_LEFT, XPAD_LEFT, XPAD_UP | XPAD_LEFT };
    u8 x = d[1], y = d[3];              /* high bytes; 0x80 is the middle */
    u8 held = d[12] <= 8 ? hat[d[12]] : 0;
    if (x < 0x48) { held |= XPAD_LEFT; } else if (x > 0xB8) { held |= XPAD_RIGHT; }
    if (y < 0x48) { held |= XPAD_UP; } else if (y > 0xB8) { held |= XPAD_DOWN; }
    if (d[13] & 0x01) { held |= XPAD_A; }
    if (d[13] & 0x02) { held |= XPAD_B; }
    if (d[13] & 0x08) { held |= XPAD_X; }
    if (d[13] & 0x10) { held |= XPAD_Y; }
    g_badge_pad = held;
}

static void pad_report(att_data_report_t *r, target_uuid_t *uuid)
{
    (void)uuid;
    if (r->packet_type != GATT_EVENT_NOTIFICATION || !r->blob_length) { return; }
    u8 len = r->blob_length > 16 ? 16 : r->blob_length;
    if (!g_padlink.live || len != g_padlink.raw_len) { pad_note('R', len); }
    for (u8 i = 0; i < len; i++) { g_padlink.raw[i] = r->blob[i]; }
    g_padlink.raw_len = len;
    if (len >= 14) {
        pad_decode(r->blob);
        g_padlink.live = 1;
    }
}

static void pad_event(le_client_event_e event, u8 *packet, int size)
{
    (void)size;
    if (event == CLI_EVENT_MATCH_UUID && g_padlink.count < XPAD_REPORTS) {
        g_padlink.reports[g_padlink.count++] = ((opt_handle_t *)packet)->value_handle;
    } else if (event == CLI_EVENT_SEARCH_PROFILE_COMPLETE) {
        pad_note('N', g_padlink.count);
        g_padlink.searched = 1;
    }
}

static const target_uuid_t pad_uuids[] = {
    { .services_uuid16 = 0x1812, .characteristic_uuid16 = 0x2A4D, .opt_type = ATT_PROPERTY_NOTIFY },
};

static const client_conn_cfg_t pad_config = {
    .report_data_callback = pad_report,
    .search_uuid_cnt = 1,
    .search_uuid_table = pad_uuids,
    .security_en = 1,                   /* look for the buttons only once encrypted */
    .event_callback = pad_event,
};

/* ---- Called from the menu task ------------------------------------------------- */

/* Drop an attempt that never connected. Without this, every later attempt is refused. */
void badge_client_cancel(void)
{
    client_create_cannel_api();
}

static void pad_scan(void)
{
    g_padlink.found = g_padlink.linked = g_padlink.ended = 0;
    g_padlink.encrypted = g_padlink.searched = g_padlink.live = 0;
    g_padlink.count = g_padlink.asked = g_padlink.step = 0;
    g_badge_pad = 0;
    pad_phase(XPAD_SCAN);
    ble_op_set_scan_param(1, 160, 160);
    int bad = ble_op_scan_enable2(1, 0);
    if (bad) { pad_note('S', bad); }
}

/* Returns the library's answer, 0 = accepted. */
static int pad_connect(void)
{
    u8 m = g_padlink.method;
    sm_set_master_request_pair(pad_methods[m].pair);
    app_ble_att_client_status(le_multi_client_hdl[cur_dev_cid], g_padlink.addr);
    if (get_ble_work_state(cur_dev_cid) == BLE_ST_SCAN) { ble_client_module_enable(0); }
    set_ble_work_state(cur_dev_cid, BLE_ST_CREATE_CONN);
    pad_radio_hook();
    if (pad_methods[m].ext) {
        static struct create_conn_param_ext_t p;
        memset(&p, 0, sizeof(p));
        p.le_scan_interval = 96;
        p.le_scan_window = pad_methods[m].window;
        p.peer_address_type = g_padlink.addr_type;
        memcpy(p.peer_address, g_padlink.addr, 6);
        p.conn_interval_min = pad_methods[m].min;
        p.conn_interval_max = pad_methods[m].max;
        p.supervision_timeout = pad_methods[m].timeout;
        p.minimum_ce_length = p.maximum_ce_length = 1;
        return ble_op_create_connection_ext(&p);
    }
    static struct create_conn_param_t p;
    p.conn_interval = pad_methods[m].max;
    p.conn_latency = 0;
    p.supervision_timeout = pad_methods[m].timeout;
    p.peer_address_type = g_padlink.addr_type;
    memcpy(p.peer_address, g_padlink.addr, 6);
    return ble_op_create_connection(&p);
}

void badge_pad_start(void)
{
    if (g_padlink.phase) { return; }
    memset((void *)&g_padlink, 0, sizeof(g_padlink));
    void *hdl = le_multi_client_hdl[cur_dev_cid];
    app_ble_att_server_packet_handler_register(hdl, pad_packet_handler);
    app_ble_hci_event_callback_register(hdl, pad_packet_handler);
    app_ble_l2cap_packet_handler_register(hdl, pad_packet_handler);
    app_ble_sm_event_callback_register(hdl, pad_sm_handler);
    client_init_config(0, &pad_config);
    sm_set_master_io_capabilities(IO_CAPABILITY_NO_INPUT_NO_OUTPUT);
    if (sm_set_master_authentication_requirements) {
        sm_set_master_authentication_requirements(SM_AUTHREQ_BONDING);
    }
    sm_set_master_pair_redo(1);
    badge_client_cancel();
    pad_scan();
}

void badge_pad_stop(void)
{
    if (!g_padlink.phase) { return; }
    g_padlink.phase = XPAD_OFF;
    pad_radio_unhook();
    g_badge_pad = 0;
    ble_op_scan_enable2(0, 0);
    badge_client_cancel();
    ble_multi_client_disconnect();
    sm_set_master_request_pair(0);
    sm_set_master_pair_redo(sm_master_pair_redo);
    if (sm_set_master_authentication_requirements) {
        sm_set_master_authentication_requirements(SM_AUTHREQ_BONDING | SM_AUTHREQ_SECURE_CONNECTION);
    }
    client_init_config(0, &client_conn_config);
    le_multi_client_hdl_init(cur_dev_cid);
}

/* Read each report once and switch its notifications on. Some controllers want the read. */
static void pad_setup(void)
{
    u16 value;
    int busy;
    u8 n = g_padlink.step / 2;
    if (n >= g_padlink.count) { return; }
    if (g_padlink.step & 1) {
        value = 1;
        busy = client_operation_send(g_padlink.reports[n] + 1, (u8 *)&value, 2, ATT_OP_WRITE);
    } else {
        value = 0x55A1;                 /* the library's fixed value for a read */
        busy = client_operation_send(g_padlink.reports[n], (u8 *)&value, 2, ATT_OP_READ);
    }
    if (!busy) { g_padlink.step++; }    /* otherwise the queue is full: try again */
}

/* A method that got as far as encryption stays in use. */
static void pad_next_method(void)
{
    if (!g_padlink.encrypted) { g_padlink.method = (g_padlink.method + 1) % PAD_METHODS; }
}

static void pad_give_up(u8 why)
{
    pad_radio_unhook();
    pad_note('T', why);
    if (client_con_handle[cur_dev_cid]) {
        client_disconnect((void *)(intptr_t)cur_dev_cid);
    } else {
        badge_client_cancel();
    }
    pad_next_method();
    g_badge_pad = 0;
    pad_phase(XPAD_REST);
}

void badge_pad_service(void)
{
    u32 waited = timer_get_ms() - g_padlink.since;
    u16 handle = client_con_handle[cur_dev_cid];
    if (g_padlink.ended && g_padlink.phase > XPAD_REST) {
        pad_next_method();
        pad_phase(XPAD_REST);
        return;
    }
    switch (g_padlink.phase) {
    case XPAD_REST:
        if (waited > (handle ? 5000 : 700)) { pad_scan(); }     /* an old link may still be closing */
        break;
    case XPAD_SCAN:
        if (g_padlink.found) {
            ble_op_scan_enable2(0, 0);
            pad_phase(XPAD_FOUND);
        }
        break;
    case XPAD_FOUND:                     /* let the scan stop first */
        if (waited > 60) {
            pad_phase(XPAD_CONNECT);
            pad_note('C', g_padlink.method + 1);
            int bad = pad_connect();
            if (bad) { pad_note('c', bad); }
        }
        break;
    case XPAD_CONNECT:
        if (g_padlink.linked) { pad_phase(XPAD_PAIR); }
        else if (waited > 5000) { pad_give_up(XPAD_CONNECT); }
        break;
    case XPAD_PAIR:
        if (g_padlink.encrypted) {
            pad_phase(XPAD_SEARCH);
        } else if (waited > 1000 && !g_padlink.asked) {
            g_padlink.asked = 1;
            pad_note('A', sm_api_request_pairing(handle));
        } else if (waited > 12000) {
            pad_give_up(XPAD_PAIR);
        }
        break;
    case XPAD_SEARCH:
        if (g_padlink.searched && g_padlink.count) { pad_phase(XPAD_SETUP); }
        else if (g_padlink.searched || waited > 20000) { pad_give_up(XPAD_SEARCH); }
        break;
    case XPAD_SETUP:
        if (g_padlink.live) {
            pad_phase(XPAD_READY);
        } else if (waited > 250) {
            pad_setup();
            g_padlink.since = timer_get_ms();
        }
        break;
    default:
        break;
    }
}

u8 badge_pad_phase(void) { return g_padlink.phase; }

/* Drawing competes with the first moments of a link, so the screen holds still for them. */
u8 badge_pad_busy(void)
{
    return (g_padlink.phase == XPAD_CONNECT || g_padlink.phase == XPAD_PAIR)
           && timer_get_ms() - g_padlink.since < 1500;
}

u8 badge_pad_raw(u8 *out)
{
    for (u8 i = 0; i < 16; i++) { out[i] = g_padlink.raw[i]; }
    return g_padlink.raw_len;
}

/* The newest log entries, as "C0 K0 D3E". */
void badge_pad_log(char *out, int size)
{
    u8 total = g_padlink.log_total, n = total < XPAD_LOG ? total : XPAD_LOG;
    int len = 0;
    out[0] = 0;
    for (u8 i = 0; i < n && len < size - 6; i++) {
        u8 at = (u8)(total - n + i) % XPAD_LOG;
        len += snprintf(out + len, size - len, "%s%c%X", i ? " " : "",
                        g_padlink.log_code[at], g_padlink.log_value[at]);
    }
}
#endif
