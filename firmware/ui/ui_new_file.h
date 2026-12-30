/* The New Interface's .osshell file: its header, settings and their choices, once, for everything that needs them. The pedal's
 * build makes the file from it (tools/uinew.py: this in front of the code, sizes and checksum filled in); where the New
 * Interface is built in (ui_shell.h UI_SHELL_DIRECT) ui_shell.c includes it. */
#pragma once
#include "ui_new_set.h"
#include "../sdk/shell/osshell_abi.h"

#define UI_NEW_NAME   "Experimental"                       /* the name people see; its id stays */
#define UI_NEW_LABELS (UI_CSTYLE_ROWS + 1 + UI_CTHEME_COUNT + 3)
struct ui_new_file {
    struct oss_header h;
    struct oss_setting s[UI_NSETS];
    char l[UI_NEW_LABELS][16];
};
#define UI_NEW_FILE { \
    .h = {.magic = OSS_MAGIC, .format = OSS_FORMAT, .abi = OSS_ABI, .stack = 8192, \
          .screens = 1u << OSS_HOME | 1u << OSS_CHAIN | 1u << OSS_PAGE | 1u << OSS_EQ | 1u << OSS_SETTINGS | 1u << OSS_PRESETS | \
                     1u << OSS_PICK | 1u << OSS_NAME | 1u << OSS_TUNER | 1u << OSS_ASK, \
          .models = 1u << OSS_DUAL_STOMP | 1u << OSS_DUAL_STOMP_LITE | 1u << OSS_TINY_STOMP, .flags = OSS_HF_ALL_FONTS, .version = 1, \
          .nsettings = UI_NSETS, .nlabels = UI_NEW_LABELS, .id = "os.new-interface", .name = UI_NEW_NAME, \
          .author = "psicojimi", .desc_size = OSS_DESC_ROOM}, \
    .s = {{.name = "Style", .type = OSS_LIST, .nlabels = UI_CSTYLE_ROWS, .hi = UI_CSTYLE_ROWS - 1, .step = 1, .key = 1}, \
          {.name = "Colours", .type = OSS_LIST, .nlabels = 1 + UI_CTHEME_COUNT, .hi = UI_CTHEME_COUNT, \
           .def = 1 + UI_CTHEME_TOKYO_NEON, .step = 1, .key = 2}, \
          {.name = "Font", .type = OSS_LIST, .nlabels = 3, .hi = 2, .step = 1, .key = 3}}, \
    .l = {"Aeon", "Lofi", "Brutal", "Soft", "Glass", "Auto", UI_NEW_COLOUR_NAMES, "Auto", "Pixel", "Smooth"}}
