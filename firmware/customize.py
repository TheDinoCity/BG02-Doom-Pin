#!/usr/bin/env python3
"""Put the games and a version label into the BG02 firmware source.

    customize.py --repo DIR --label v8

The label appears on the Update screen.
"""
import argparse
import re
import shutil
from pathlib import Path

UI = "SDK/apps/common/ui/lvgl_v8/"
SDK = "tools/community-re/jieli-sdks/e_badge_707_sdk_200/"
# Text in lvgl_main.c and its replacement, to put Games in the menu.
GAME_EDITS = [
    ('static lv_obj_t *g_menu_btns[4];\n',
     '#ifdef CONFIG_BADGE_BOARD_BG02\n'
     '#define MENU_ITEMS 5\n'
     '#else\n'
     '#define MENU_ITEMS 4\n'
     '#endif\n'
     'static lv_obj_t *g_menu_btns[MENU_ITEMS];\n'),
    ('#if defined(CONFIG_BADGE_BOARD_BG02)\n'
     '    for (int i = 0; i < 4; i++) {\n'
     '        if (g_menu_btns[i])',
     '#if defined(CONFIG_BADGE_BOARD_BG02)\n'
     '    for (int i = 0; i < MENU_ITEMS; i++) {\n'
     '        if (g_menu_btns[i])'),
    ('static void badge_menu_build(void)\n'
     '{\n'
     '    static const char *const items[4] = {\n'
     '        "Bluetooth Spoofing", "Bluetooth Mouse", "Bluetooth Scanner", "Settings"\n'
     '    };\n',
     '#ifdef CONFIG_BADGE_BOARD_BG02\n'
     '#include "badge_games.h"\n'
     '#endif\n'
     '\n'
     'static void badge_menu_build(void)\n'
     '{\n'
     '    static const char *const items[MENU_ITEMS] = {\n'
     '        "Bluetooth Spoofing", "Bluetooth Mouse", "Bluetooth Scanner", "Settings",\n'
     '#ifdef CONFIG_BADGE_BOARD_BG02\n'
     '        "Games"\n'
     '#endif\n'
     '    };\n'),
    ('    for (int i = 0; i < 4; i++) {\n'
     '        lv_obj_t *btn = g_menu_btns[i] = lv_btn_create(scr);\n',
     '#ifdef CONFIG_BADGE_BOARD_BG02\n'
     '    games_build();\n'
     '#endif\n'
     '    for (int i = 0; i < MENU_ITEMS; i++) {\n'
     '        lv_obj_t *btn = g_menu_btns[i] = lv_btn_create(scr);\n'),
    ('        /* Keep the complete four-button menu inside the round 240px panel. */\n'
     '        lv_obj_set_size(btn, 164, 34);\n'
     '        lv_obj_align(btn, LV_ALIGN_TOP_MID, 0, 45 + i * 38);\n',
     '        /* Keep the complete five-button menu inside the round 240px panel. */\n'
     '        lv_obj_set_size(btn, 164, 29);\n'
     '        lv_obj_align(btn, LV_ALIGN_TOP_MID, 0, 42 + i * 33);\n'),
    ('                            LV_EVENT_SHORT_CLICKED, (void *)items[i]);\n'
     '        lv_obj_t *lbl = lv_label_create(btn);\n',
     '                            LV_EVENT_SHORT_CLICKED, (void *)items[i]);\n'
     '#ifdef CONFIG_BADGE_BOARD_BG02\n'
     '        if (i == 4) {\n'
     '            lv_obj_remove_event_cb(btn, spoof_open_cb);\n'
     '            lv_obj_add_event_cb(btn, games_open_cb, LV_EVENT_SHORT_CLICKED, NULL);\n'
     '        }\n'
     '#endif\n'
     '        lv_obj_t *lbl = lv_label_create(btn);\n'),
]
# Edits to JieLi's Bluetooth code and to the scanner, for the controller.
RCSP = "SDK/apps/common/third_party_profile/jieli/rcsp/"
BG02 = "#ifdef CONFIG_BADGE_BOARD_BG02\n"
SCANNER = "void badge_scanner_on_hci(uint8_t packet_type, uint8_t *packet, uint16_t size)\n{\n"
CONNECT = ("    app_ble_att_client_status(le_multi_client_hdl[cur_dev_cid], addr);\n"
           "    return client_create_connect_api(addr, addr_type, 0);\n}\n")
CANCEL = BG02 + "    extern void badge_client_cancel(void);\n    badge_client_cancel();\n#endif\n"
DISCONNECT = "    ble_multi_client_disconnect();\n    g_badge_gatt_state = 0;\n"
TIMEOUT = "    if (g_badge_gatt_state == 1) {\n        g_badge_gatt_state = 4;\n"
OTHERS = "#ifndef CONFIG_BADGE_BOARD_BG02\n"
WALLPAPER = '#include "lock_wallpaper.h"             /* embedded 144x144 RGB565 lock-screen wallpaper */\n'
RESOLVE = ("static const lv_img_dsc_t *lock_img_resolve(void)\n{\n    return &lock_wallpaper;\n}\n")
PICTURE = ("        const lv_img_dsc_t *wp = lock_img_resolve();\n"
           "        u16 zoom = (u16)(256u * LCD_WIDTH / (wp->header.w ? wp->header.w : LCD_WIDTH));\n"
           "        lv_obj_t *img = lv_img_create(g_lock_scr);\n"
           "        lv_img_set_src(img, wp);\n"
           "        lv_obj_center(img);\n"
           "        lv_img_set_zoom(img, zoom);\n"
           "        lv_obj_add_flag(img, LV_OBJ_FLAG_GESTURE_BUBBLE);\n")
RAW_HANDLE = ("/* Try to handle a raw-flash command. Returns 1 if handled, 0 to pass it to the normal\n"
              " * Qix OTA dispatch. Called from qix_handle_frame() under CONFIG_BADGE_MENU. */\n")
RAW_REFUSE = BG02 + "    if (cmd == QIX_CMD_RAW_ERASE || cmd == QIX_CMD_RAW_WRITE) {\n"
MOUSE_START = "    /* Mouse screen: the whole screen is the trackpad. No on-screen Back button \u2014\n".encode().decode("latin-1")
MOUSE_END = ("    lv_obj_add_event_cb(g_mouse_keytgt, mouse_back_cb, LV_EVENT_SHORT_CLICKED, NULL);\n")
MOUSE_LOCK = "                            if (lv_scr_act() == g_mouse_scr) { mouse_back_cb(NULL); }\n"
OLD_ITEMS = ('        "Bluetooth Spoofing", "Bluetooth Mouse", "Bluetooth Scanner", "Settings",\n'
             + BG02 + '        "Games"\n#endif\n')
OLD_LAYOUT = ("        /* Keep the complete five-button menu inside the round 240px panel. */\n"
              "        lv_obj_set_size(btn, 164, 29);\n"
              "        lv_obj_align(btn, LV_ALIGN_TOP_MID, 0, 42 + i * 33);\n")
OLD_OPEN = ("        lv_obj_add_event_cb(btn,\n"
            "                            i == 1 ? mouse_open_cb : (i == 2 ? scanner_open_cb : (i == 3 ? settings_open_cb : spoof_open_cb)),\n"
            "                            LV_EVENT_SHORT_CLICKED, (void *)items[i]);\n")
OLD_FIFTH = (BG02 + "        if (i == 4) {\n"
             "            lv_obj_remove_event_cb(btn, spoof_open_cb);\n"
             "            lv_obj_add_event_cb(btn, games_open_cb, LV_EVENT_SHORT_CLICKED, NULL);\n"
             "        }\n#endif\n")
# Leave out the stored picture, Mouse and Spoofing, to make room for games. Without a way
# to open them, the compiler drops their code.
SPACE_EDITS = [
    ("#define MENU_ITEMS 5\n", "#define MENU_ITEMS 3\n"),
    (WALLPAPER, OTHERS + WALLPAPER + "#endif\n"),
    ("#else\n" + RESOLVE, "#elif !defined(CONFIG_BADGE_BOARD_BG02)\n" + RESOLVE),
    (OLD_ITEMS, BG02 + '        "Games", "Bluetooth Scanner", "Settings"\n#else\n'
     '        "Bluetooth Spoofing", "Bluetooth Mouse", "Bluetooth Scanner", "Settings"\n#endif\n'),
    (OLD_LAYOUT, "        /* Keep the complete menu inside the round 240px panel. */\n"
     "        lv_obj_set_size(btn, 170, 40);\n"
     "        lv_obj_align(btn, LV_ALIGN_TOP_MID, 0, 56 + i * 50);\n"),
    (OLD_OPEN + OLD_FIFTH, BG02
     + "        lv_obj_add_event_cb(btn, i == 0 ? games_open_cb : (i == 1 ? scanner_open_cb : settings_open_cb),\n"
     "                            LV_EVENT_SHORT_CLICKED, NULL);\n"
     "        (void)spoof_open_cb;\n        (void)mouse_open_cb;\n        (void)mouse_pad_cb;\n"
     "#else\n" + OLD_OPEN + "#endif\n"),
    (MOUSE_START, OTHERS + MOUSE_START), (MOUSE_END, MOUSE_END + "#endif\n"),
    (MOUSE_LOCK, OTHERS + MOUSE_LOCK + "#endif\n"),
    (PICTURE, OTHERS + PICTURE + "#else\n        (void)li;\n        lock_draw(g_lock_scr);\n#endif\n"),
]
PAD_EDITS = {                           # file: [(old, new)]
    UI + "lvgl_main.c": SPACE_EDITS + [
        (SCANNER, BG02 + '#include "badge_pad_api.h"\n#endif\n' + SCANNER + BG02
         + "    if (packet_type == HCI_EVENT_PACKET && packet[0] == 0xE2 && badge_pad_phase()) {\n"
         "        badge_pad_on_adv(packet, size);\n    }\n#endif\n")],
    RCSP + "ble_rcsp_multi_client.c": [
        (CONNECT, CONNECT + "\n" + BG02 + '#include "badge_pad.h"\n#endif\n')],
    RCSP + "ble_rcsp_server.c": [       # a failed connection used to block all later ones
        (DISCONNECT, CANCEL + DISCONNECT), (TIMEOUT, CANCEL + TIMEOUT)],
    RCSP + "qix_raw_flash.c": [         # lets a PC put Doom's data where the pictures were
        (RAW_HANDLE, BG02 + '#include "badge_load.h"\n#endif\n' + RAW_HANDLE),
        (RAW_REFUSE, BG02 + "    if (badge_load_handle(cmd, p, plen)) { return 1; }\n#endif\n" + RAW_REFUSE)],
}

# The settings database takes 64 KB in the middle of the space that Doom needs, and it is
# empty: nothing in this firmware stores anything there. Use the SDK's stand-in for it.
STORAGE = "SDK/apps/watch/data_storage/data_storage_"
FDB_ON = "#if TCFG_DATA_STORAGE_ENABLE && (TCFG_DATA_STORAGE_FDB_ENABLE||TCFG_DATA_STORAGE_FDB_EXFLASH_ENABLE)\n"
NULL_ON = "#if !TCFG_DATA_STORAGE_ENABLE\n"
# Doom's files get their own settings: small, but fast where the picture and the music are made.
DOOM = "SDK/apps/common/doom"
MAKE_AT = "c_OBJS    := $(c_SRC_FILES:%.c=%.c.o)\n"
MAKE_DOOM = """# BG02 kit: Doom
c_SRC_FILES += $(wildcard apps/common/doom/*.c)
$(BUILD_DIR)/apps/common/doom/%.o: CFLAGS += -w -fno-strict-aliasing -Iapps/common/doom -include apps/common/doom/doom_port.h
$(BUILD_DIR)/apps/common/doom/r_%.o $(BUILD_DIR)/apps/common/doom/v_%.o: CFLAGS += -O2
$(BUILD_DIR)/apps/common/doom/doom_music.c.o: CFLAGS += -O2
# BG02 kit: end
"""

# Version 3 had only Pong. Its text, and what it is now.
FROM_PONG = [('"badge_pong.h"', '"badge_games.h"'), ("    pong_build();", "    games_build();"),
             ('        "Pong"', '        "Games"'), ("(btn, pong_open_cb,", "(btn, games_open_cb,")]
LABEL = re.compile(r'(#define UPDATE_WAIT_TEXT "BG02 UPDATE)[^\\"]*(\\n)')


def swap_label(text, label):
    text, count = LABEL.subn(lambda m: f"{m[1]} {label}{m[2]}", text)
    if count != 1:
        raise SystemExit("STOPPED: the Update screen text is not where it should be.")
    return text


def recount(patch, name):
    """Correct the line counts of one file in the patch after lines were added."""
    start = patch.index(name + "\n", patch.index("diff --git"))
    end = patch.index("\ndiff --git ", start)
    shift, parts = 0, re.split(r"(?m)^(?=@@ )", patch[start:end])
    for i, part in enumerate(parts[1:], 1):
        head, body = part.split("\n", 1)
        lines = body.rstrip("\n").split("\n")
        m = re.fullmatch(r"(@@ -\d+,(\d+) \+)\d+,\d+( @@.*)", head)
        old, new = (sum(line[0] in kinds for line in lines) for kinds in (" -", " +"))
        if old != int(m[2]):
            raise SystemExit("STOPPED: the patch is not what this kit expects.")
        first = int(re.search(r"-(\d+)", m[1])[1]) + shift
        parts[i] = f"{m[1]}{first},{new}{m[3]}\n{body}"
        shift += new - old
    return patch[:start] + "".join(parts) + patch[end:]


def add_games(text, prefix):
    if "badge_games.h" in text:
        return text                     # added by an earlier run
    if "badge_pong.h" in text:
        for old, new in FROM_PONG:
            if text.count(old) != 1:
                raise SystemExit("STOPPED: the menu code is not what this kit expects.")
            text = text.replace(old, new)
        return text
    for old, new in GAME_EDITS:
        # In the patch, all of this is added code: every line starts with "+".
        old, new = (re.sub(r"(?m)^(?!\Z)", lambda _: prefix, s) for s in (old, new))
        if text.count("\n" + old) != 1:
            raise SystemExit("STOPPED: the menu code is not what this kit expects.")
        text = text.replace("\n" + old, "\n" + new)
    return recount(text, "b/SDK/" + UI[4:] + "lvgl_main.c") if prefix else text


def add_pad(text, name, prefix):
    if prefix:                          # only look inside this file's part of the patch
        start = text.index(f"diff --git a/{name} ")
        end = text.find("\ndiff --git ", start)
        end = len(text) if end < 0 else end
    else:
        start, end = 0, len(text)
    part = text[start:end]
    for old, new in PAD_EDITS[name]:
        old, new = (re.sub(r"(?m)^(?!\Z)", lambda _: prefix, s) for s in (old, new))
        if new in part:
            continue                    # added by an earlier run
        if part.count("\n" + old) != 1:
            raise SystemExit(f"STOPPED: {name} is not what this kit expects.")
        part = part.replace("\n" + old, "\n" + new)
    text = text[:start] + part + text[end:]
    return recount(text, "b/" + name) if prefix else text


def main():
    p = argparse.ArgumentParser(description=__doc__,
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--repo", type=Path, required=True)
    p.add_argument("--label", required=True)
    p.add_argument("--keep-messages", action="store_true",
                   help="leave the debug messages in, which take about 100 KB")
    p.add_argument("--filler", type=int, default=512, help="bytes that only change the program's size")
    p.add_argument("--no-doom", action="store_true", help="leave Doom out")
    a = p.parse_args()
    if not re.fullmatch(r"[A-Za-z0-9.]{1,8}", a.label):
        p.error("the label can have up to 8 letters, digits and dots")

    # The project checks that its patch matches the source, so change both alike.
    # Each entry: file, line prefix, holds the label.
    files = [(a.repo / "patches/badge/badge-menu.patch", "+", True),
             (a.repo / SDK / UI / "lvgl_main.c", "", True)]
    files += [(a.repo / SDK / name, "", False) for name in PAD_EDITS if RCSP in name]
    changed = []
    for path, prefix, has_label in files:
        # latin-1 and newline="" keep every other byte of the file as it was.
        with path.open(encoding="latin-1", newline="") as f:
            text = f.read()
        if has_label:
            text = add_games(swap_label(text, a.label), prefix)
        for name in PAD_EDITS:
            if prefix or path == a.repo / SDK / name:
                text = add_pad(text, name, prefix)
        changed.append((path, text))
    # Write only after every file has been checked. lvgl_main.c is always written,
    # so its new date makes the build pick up the new games.
    for path, text in changed:
        with path.open("w", encoding="latin-1", newline="") as f:
            f.write(text)
    for name in ("badge_games.h", "badge_pong.h", "badge_maze.h", "badge_sound.h",
                 "badge_screen.h", "badge_test.h", "badge_pad_api.h", "badge_doom.h", "badge_crash.h", "badge_doom_on.h"):
        shutil.copy(Path(__file__).with_name(name), a.repo / SDK / UI)
    for name in ("badge_pad.h", "badge_pad_api.h", "badge_load.h"):
        shutil.copy(Path(__file__).with_name(name), a.repo / SDK / RCSP)
    sdk = a.repo / SDK
    (sdk / UI / "badge_doom_on.h").write_text(f"#define BADGE_DOOM {int(not a.no_doom)}\n#define BADGE_FILLER {a.filler}\n")
    shutil.rmtree(sdk / DOOM, ignore_errors=True)
    if not a.no_doom:
        shutil.copytree(Path(__file__).with_name("doom"), sdk / DOOM, copy_function=shutil.copyfile)

    # Files that the project's patch does not touch, or not at this place. The build does
    # not notice changes to settings by itself: have it start afresh.
    # The switch for messages is the SDK's own for a release: none on the debug pin, and a
    # crash restarts the pin instead of stopping it.
    makefile = MAKE_DOOM + MAKE_AT if not a.no_doom else MAKE_AT
    messages = "TCFG_DEBUG_UART_ENABLE" if a.keep_messages else "0"
    settings = [
        ("SDK/apps/watch/include/app_config.h", r"(?m)^#define CONFIG_DEBUG_ENABLE [ \t]*\w+",
         "#define CONFIG_DEBUG_ENABLE " + messages),
        (STORAGE + "fdb.c", "(?m)^" + re.escape(FDB_ON) + "|^#if 0 /\\* BG02 kit \\*/\n", "#if 0 /* BG02 kit */\n"),
        (STORAGE + "null.c", "(?m)^" + re.escape(NULL_ON) + "|^#if 1 /\\* BG02 kit \\*/\n", "#if 1 /* BG02 kit */\n"),
        # Version 22 changed the menu's task. Put it back as it was: Doom has its own now.
        ("SDK/apps/watch/app_main.c", r'(?m)(?<=CONFIG_LVGL_UI_ENABLE\)\n)    \{"ui", .*$',
         '    {"ui",                  3 + TASK_PRIO_BASE,     0,   1408,  512  },'),
        ("SDK/build/Makefile.mk", "(?ms)(?:^# BG02 kit: Doom\n.*?^# BG02 kit: end\n)?^" + re.escape(MAKE_AT), makefile),
    ]
    for name, old, new in settings:
        path = sdk / name
        with path.open(encoding="latin-1", newline="") as f:
            text = f.read()
        result, n = re.subn(old, lambda m: new, text)
        if n != 1:
            raise SystemExit(f"STOPPED: {name} is not what this kit expects.")
        if result != text:
            with path.open("w", encoding="latin-1", newline="") as f:
                f.write(result)
            (sdk / "SDK/.kit-clean").touch()
    print("Games menu: Maze, Pong, Breakout, Snake, Controller and Test.")
    print(f"Update screen label: BG02 UPDATE {a.label}")


if __name__ == "__main__":
    main()
