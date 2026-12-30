/* Open Stomp shells: what the pedal and a loaded shell share (C and C++). A DRAFT: it may
 * still change until 1.2.2 is released; OSS_ABI 0 says so. Writing a shell: README.md, with the SDK.
 *
 * A shell draws the pedal's screens. It gets a description of what to show (struct oss_desc: flat, no pointers) and
 * writes 320 x 240 RGB565 pixels into a buffer in its own memory; the pedal puts them on the display. It never changes
 * a value itself: it says which stops the knob visits on Home and what each does, from a fixed list (enum oss_action).
 *
 * The file (.osshell, little-endian):
 *   struct oss_header                      192 bytes
 *   struct oss_setting   [nsettings]       48 bytes each
 *   char                 [nlabels][16]     the list settings' choices, in the settings' order
 *   zeroes up to a multiple of 32          (so that code can run in place from a 32-byte aligned file)
 *   code                 code_size bytes   linked at 0
 *   data                 data_size bytes   linked at OSS_DATA_BASE: copied into the shell's memory, then bss_size zeroes
 *   relocations          nreloc x u32      as an effect's (sdk/os/osfx_abi.h). A shell without any in its code (built with
 *                                          -fpie, no statics) could also run in place, from flash
 * crc: CRC-32 (IEEE) of the whole file with the crc field as zero.
 *
 * The shell's memory, from its start: stack (growing down to the start: too deep is a fault, not a spoilt neighbour),
 * struct oss_call, struct oss_desc, the pixels, data and bss, the fonts, the arena. The pedal calls entry(&call) from its
 * main loop, unprivileged (drivers/shell.c): the shell can read and run its code and read and write its memory; anything
 * else faults. The sound goes on meanwhile (it interrupts the shell). A shell that faults or takes too long is ended.
 *
 * Growing without breaking older shells or pedals:
 *   - new fields only at the end of oss_desc's parts (and oss_call); what is there never moves or changes meaning;
 *   - the elements of arrays never grow (what is new about them gets an array of its own, at the end);
 *   - oss_head.size says how much of a part the pedal filled; the rest of OSS_DESC_ROOM is zero, so a newer shell on an
 *     older pedal reads 0 there: 0 must always mean "not known / no";
 *   - a new kind of screen, action or flag is a new number: a shell isn't asked for a screen it didn't list (screens),
 *     and leaves a flag it doesn't know alone.
 *   OSS_ABI goes up only when that isn't possible; the pedal then refuses the shell and says why. */
#ifndef OSSHELL_ABI_H
#define OSSHELL_ABI_H
#include <stdint.h>

#define OSS_MAGIC      0x4853534Fu     /* "OSSH" */
#define OSS_FORMAT     1u
#define OSS_ABI        0u              /* (the draft) */
#define OSS_DATA_BASE  0x10000000u     /* where data is linked (code is linked at 0) */
#define OSS_W          320
#define OSS_H          240
#define OSS_BAND       8               /* what changed is told in bands of 8 lines: bit b of oss_call.bands */
#define OSS_NBANDS     (OSS_H / OSS_BAND)
#define OSS_ALL_BANDS  ((1u << OSS_NBANDS) - 1u)
#define OSS_MAX_SET    12
#define OSS_MAX_LABELS 64              /* over all its list settings */

/* ---- the file ------------------------------------------------------------------------------------------------- */
struct oss_header {
    uint32_t magic;
    uint16_t format, abi;
    uint32_t file_size, crc;
    uint32_t code_size, data_size, bss_size;
    uint32_t entry;                     /* offset in code (Thumb: odd) */
    uint32_t nreloc;
    uint32_t stack, arena;              /* bytes */
    uint32_t screens;                   /* 1 << enum oss_kind: what it draws; the pedal draws the others itself */
    uint32_t models;                    /* 1 << enum oss_model: what it was made for */
    uint32_t flags;                     /* OSS_HF_* */
    uint16_t version;                   /* the shell's own (1, 2, ...) */
    uint8_t nsettings, nlabels;
    char id[24];                        /* as an effect's: [a-z0-9] then [a-z0-9._-], zero-padded: its settings are kept by it */
    char name[24], author[16];          /* zero-padded */
    uint32_t desc_size;                 /* sizeof(struct oss_desc) it was built with (for messages; 0 is allowed) */
    uint8_t reserved[64];
};
#define OSS_HF_ALL_FONTS 1u            /* it wants OSS_FONT_TINY and the pixel letters too (oss_font_id): 100 KB more of the memory */
enum { OSS_LIST = 0, OSS_SWITCH, OSS_NUMBER };
struct oss_setting {                    /* a row in Settings, under the shell's name; the pedal stores its value */
    char name[20];
    uint8_t type, nlabels, reserved[2]; /* a list: its values are 0 .. nlabels - 1 */
    int16_t lo, hi, def, step;          /* a number's */
    char unit[4];                       /* "%", "px" */
    uint32_t key;                       /* its number in what is stored (never reuse one in a later version) */
    uint8_t reserved2[8];
};

/* ---- the description ------------------------------------------------------------------------------------------- */
enum oss_model { OSS_DUAL_STOMP = 1, OSS_DUAL_STOMP_LITE = 2, OSS_TINY_STOMP = 3 };   /* (the firmware's hw_model) */
enum oss_kind {
    OSS_NONE = 0,
    OSS_HOME,                           /* oss_home */
    OSS_CHAIN,                          /* oss_home: the chain view */
    OSS_PAGE,                           /* oss_page: a block, the looper, the drums, the mixer: a panel and cards */
    OSS_EQ,                             /* oss_page: an EQ with its response */
    OSS_SETTINGS, OSS_PRESETS, OSS_PICK,    /* oss_page: rows */
    OSS_NAME,                           /* oss_page: typing a name */
    OSS_TUNER,                          /* oss_tuner */
    OSS_ASK,                            /* (never oss_head.kind, only a bit of oss_header.screens: oss_desc.ask) */
    OSS_KINDS
};
enum { OSS_MSG_NONE = 0, OSS_MSG_ACCENT, OSS_MSG_RED, OSS_MSG_MUTED };

struct oss_meter { uint8_t lit, peak; };  /* 0 .. 120: -48 .. 0 dBFS */

#define OSS_MAX_MENU 12
struct oss_item { char name[20], value[12]; };   /* "Home Screen", "Performance" */

/* every screen's; it never grows (reserved) */
struct oss_head {
    uint16_t size;                      /* bytes of the description filled, from here */
    uint8_t kind, model;                /* enum oss_kind, oss_model */
    uint32_t flags;                     /* OSS_F_* */
    int8_t bat_pct;                     /* -1 unknown, else 0 .. 100 */
    uint8_t bat_show;                   /* Settings > Battery: 0 % in the icon, 1 icon, 2 %, 3 icon and % */
    uint8_t dsp_load;                   /* 0 .. 100 % */
    uint8_t msg_level;                  /* OSS_MSG_* */
    uint16_t bpm;
    uint8_t hold_pct, menu_idx;         /* a hold's wait, 1 .. 100 (0: none); the menu's row (OSS_F_MENU_OPEN) */
    char exp[8];                        /* the expression pedal's slot; "" none */
    char msg[48];                       /* a message; "" none */
    char hold[24];                      /* "Hold: Home" */
    struct oss_item menu[OSS_MAX_MENU]; /* the menu's rows; name "": the end */
    uint8_t reserved[32];
};
#define OSS_F_CHARGING   (1u << 0)
#define OSS_F_BT         (1u << 1)
#define OSS_F_USB        (1u << 2)
#define OSS_F_SHOW_DSP   (1u << 3)
#define OSS_F_MENU_ICON  (1u << 4)     /* the menu is reached on the screen (the Tiny Stomp) */
#define OSS_F_MENU_SEL   (1u << 5)     /* the knob is on it */
#define OSS_F_BACK_SEL   (1u << 6)
#define OSS_F_MENU_OPEN  (1u << 7)
#define OSS_F_KNOB_ONLY  (1u << 8)     /* no buttons but the knob and the footswitches: a hold of it is Back */

#define OSS_MAX_BLOCKS 12
struct oss_block {                      /* 80 bytes */
    char id[6], name[16], model[24], info[16];    /* "Dly 2", the block's name, its type / model / IR, Chain Tiles Show */
    uint16_t color, bg;                 /* its colour, and a tint of it to fill with */
    uint8_t icon, num, lane, flags;     /* enum oss_icon; a copy's number (0: the only one); 0 main, 1 row A, 2 row B */
    struct oss_meter in, out;
    uint16_t dsp;                       /* its share of the DSP, in tenths of a %; 0: not to be shown (off, or the setting) */
    uint8_t reserved[4];
};
enum { OSS_B_ON = 1, OSS_B_EMPTY = 2, OSS_B_POST = 4 };   /* EMPTY: an Amp with no model; POST: after the Split */
enum oss_icon { OSS_I_GATE, OSS_I_DRIVE, OSS_I_AMP, OSS_I_CAB, OSS_I_EQ, OSS_I_MOD, OSS_I_DELAY, OSS_I_REVERB, OSS_I_WAH, OSS_I_SPLIT };
struct oss_foot { char label[28], state[16]; uint16_t led, reserved; };   /* a footswitch: what a press does; its light */

struct oss_home {
    uint32_t flags;                     /* OSS_H_* */
    uint8_t preset;                     /* 1 .. 100; 0: none */
    uint8_t scene;                      /* 0 .. 3 */
    uint8_t stop;                       /* OSS_HOME: the knob's stop, an index into oss_layout.stop; OSS_NO_STOP: hidden (it hides after a few seconds) */
    int8_t block;                       /* the block selected; -1 */
    uint8_t nblocks, move_pos, move_total;   /* a block being moved (OSS_H_MOVING): its place in its lane, from 1 */
    uint8_t loop;                       /* the looper: 0 not running, 1 recording, 2 playing, 3 overdub, 5 waiting */
    uint8_t loop_pos;                   /* 1 .. 64; 0 not playing */
    uint8_t chain_focus;                /* OSS_CHAIN: enum oss_chain_focus */
    uint8_t name_size;                  /* Settings: 0 the largest that fits, 1 large, 2 medium */
    uint8_t tiles;                      /* Settings > Chain Tiles Show: 2 nothing */
    char name[24], mark[12], vol[12];   /* the preset; "*", "Edited", "Saved" or ""; "+1.5 dB" or "" */
    char scenes[4][12];
    struct oss_meter out;
    uint8_t reserved[2];
    struct oss_foot fs[2];
    char fs_mode[2][16];
    struct oss_block blocks[OSS_MAX_BLOCKS], split;
};
#define OSS_NO_STOP      255
#define OSS_H_EDITED     (1u << 0)
#define OSS_H_PENDING    (1u << 1)     /* the knob turned to this preset; it isn't loaded yet */
#define OSS_H_SCENES     (1u << 2)     /* show the scenes */
#define OSS_H_BAR        (1u << 3)     /* show the footswitches */
#define OSS_H_NAMES      (1u << 4)     /* Settings > Tile Labels: names, not icons */
#define OSS_H_METERS     (1u << 5)
#define OSS_H_DRUMS      (1u << 6)     /* the drums run */
#define OSS_H_LIVE       (1u << 7)     /* Performance Home as the Live view */
#define OSS_H_PERF       (1u << 8)     /* Performance Home (else the chain is Home) */
#define OSS_H_PRESET_PAGE (1u << 9)
#define OSS_H_FREE       (1u << 10)    /* a free chain */
#define OSS_H_SPLIT      (1u << 11)
#define OSS_H_SPLIT_ON   (1u << 12)
#define OSS_H_ADD_FIRST  (1u << 13)    /* a "+" before the chain, after it, at the end of rows A and B */
#define OSS_H_ADD_LAST   (1u << 14)
#define OSS_H_ADD_A      (1u << 15)
#define OSS_H_ADD_B      (1u << 16)
#define OSS_H_MOVING     (1u << 17)
#define OSS_H_STOP_ON    (1u << 18)    /* the knob was pressed there and turns what it is on (OSS_A_TURN) */
enum oss_chain_focus { OSS_C_BLOCK, OSS_C_PRESET, OSS_C_SCENE, OSS_C_SCENE_PICK, OSS_C_PRESET_PAGE, OSS_C_MENU, OSS_C_SPLIT,
                       OSS_C_ADD_FIRST, OSS_C_ADD_LAST, OSS_C_ADD_A, OSS_C_ADD_B, OSS_C_BACK };

#define OSS_MAX_PARAMS 8
#define OSS_MAX_ROWS   10
#define OSS_EQ_PTS     146
#define OSS_EQ_BANDS   10
#define OSS_PEAKS      240
#define OSS_FREQ       1000             /* a place on a frequency axis: 0 is 20 Hz, 1000 is 20 kHz */
struct oss_param {                      /* 48 bytes */
    char label[18], value[20];
    uint8_t pct, pct0;                  /* 0 .. 100; where its bar starts (the middle: a control either side of 0) */
    uint16_t flags;
    struct oss_meter meter;
    uint8_t reserved[4];
};
enum { OSS_P_VALID = 1, OSS_P_BAR = 2, OSS_P_DIAL = 4, OSS_P_METER = 8, OSS_P_SEL = 16, OSS_P_EDIT = 32, OSS_P_READONLY = 64,
       OSS_P_REMOVE = 128 };
struct oss_row { char key[28], value[24], num[4]; uint16_t flags; uint8_t reserved[2]; };   /* 60 bytes */
enum { OSS_R_SEL = 1, OSS_R_EDIT = 2, OSS_R_CURRENT = 4, OSS_R_DIM = 8, OSS_R_WARN = 16, OSS_R_HEAD = 32, OSS_R_DANGER = 64 };
enum { OSS_PANEL_NONE, OSS_PANEL_CAB, OSS_PANEL_LOOPER, OSS_PANEL_DRUMS, OSS_PANEL_MIXER };

struct oss_page {                       /* a page of controls, or rows */
    uint32_t flags;                     /* OSS_G_* */
    uint8_t panel;                      /* OSS_PANEL_* */
    uint8_t nparams, nrows, nhdr;
    char title[20], pages[8], preset[8];    /* "Reverb"; "1/2"; "12*" */
    uint16_t color, bg;                 /* the block's */
    char model_label[12], model[28];    /* OSS_G_MODEL: "Type" / "Model" / "IR" on a row of its own */
    char hint[112];                     /* a line about what is selected */
    struct oss_param params[OSS_MAX_PARAMS];
    uint16_t sel_row, rows, top_row;    /* the row selected, how many there are, the first one here */
    uint16_t dsp;                       /* OSS_PAGE: the block's share of the DSP, as oss_block's */
    struct oss_row row[OSS_MAX_ROWS];
    struct oss_meter in, out;           /* OSS_G_METERS */
    int16_t cut_x[2];                   /* a cab's cuts: 0 .. OSS_FREQ (20 Hz .. 20 kHz, log); -1 off */
    char cut[2][12];
    /* an EQ */
    struct oss_param hdr[3];            /* its Type, Preset, Level */
    uint8_t eq_n, eq_band;
    int16_t eq_x[OSS_EQ_BANDS];         /* 0 .. OSS_FREQ */
    char eq_tag[OSS_EQ_BANDS][8], eq_val[OSS_EQ_BANDS][8];
    uint8_t eq_pct[OSS_EQ_BANDS];
    int16_t eq_db[OSS_EQ_PTS];          /* the response, at even steps from 0 to OSS_FREQ: tenths of a dB, -150 .. 150 */
    /* the looper, the drums, the mixer */
    uint8_t lp_state, lp_pos;           /* 0 empty, 1 rec, 2 play, 3 dub, 4 stopped, 5 waiting; 0 .. 255 */
    uint16_t lp_tenths, lp_max, lp_peaks;   /* (peaks filled below) */
    char lp_fs[48];
    uint8_t dr_beat, dr_beats;
    char dr_name[20];
    struct oss_meter mix[2];            /* the output, USB playback */
    char text[24];                      /* OSS_NAME: the name so far; the looper: lp_state in words */
    uint8_t cursor, len;
    uint8_t peaks[OSS_PEAKS];           /* the loop's waveform */
};
#define OSS_G_HAS_ON     (1u << 0)
#define OSS_G_ON         (1u << 1)
#define OSS_G_ON_SEL     (1u << 2)
#define OSS_G_MODEL      (1u << 3)
#define OSS_G_MODEL_SEL  (1u << 4)
#define OSS_G_REMOVE_SEL (1u << 5)
#define OSS_G_METERS     (1u << 6)
#define OSS_G_EQ_GRAPHIC (1u << 7)
#define OSS_G_EQ_IN      (1u << 8)     /* the knob is on that band */
#define OSS_G_DRUMS      (1u << 9)     /* the drums run */
#define OSS_G_WIDE       (1u << 10)    /* few controls: 2 x 2 */

struct oss_tuner {
    uint32_t flags;                     /* 1 a note, 2 it sounds now, 4 the output is muted */
    char note[4];
    int16_t cents;                      /* -50 .. 50 */
    uint16_t hz_x10, a4_hz;
    uint8_t string, reserved;           /* 0 .. 5 */
};
struct oss_ask {                        /* a question over the screen described beside it; n 0: none */
    char title[28], name[24];           /* "Overwrite P12?"; the preset's name */
    char answer[4][24];                 /* "" none */
    uint8_t n, sel, armed, reserved;    /* armed: the one selected needs a second press */
};
#define OSS_DESC_ROOM 4096
#define OSS_ASK_ROOM  256
struct oss_desc {                       /* what isn't filled is zero */
    struct oss_head h;
    union { struct oss_home home; struct oss_page page; struct oss_tuner tuner;
            uint8_t room[OSS_DESC_ROOM - OSS_ASK_ROOM - 512]; } u;
    /* A question (save over this preset?): u stays what it was, so the shell draws that screen and the question on it:
     * a picture depends on its description alone. A shell without OSS_ASK in its screens: the pedal draws it */
    union { struct oss_ask ask; uint8_t ask_room[OSS_ASK_ROOM]; } q;
};

/* ---- the call -------------------------------------------------------------------------------------------------- */
enum oss_op { OSS_OP_START = 1, OSS_OP_LAYOUT = 2, OSS_OP_DRAW = 3,
              OSS_OP_LOOK = 4 };        /* the colours it draws in: the pedal draws Settings, and works out the blocks' colours, in
                                           them. theme holds Settings > Theme's; change it and answer 1 (0: as it is) */

/* The colours of Settings > Theme, for a shell that follows it */
struct oss_theme { uint16_t bg, panel, sel, accent, text, dim, off, track, flags, good, warn, bad; };
enum { OSS_T_LIGHT = 1, OSS_T_MONO = 2,   /* (LOOK's answer:) MONO: blocks have no colour of their own; OWN: not the theme's */
       OSS_T_OWN = 4, OSS_T_PIXEL = 8 };  /* colours for the blocks, but theirs; PIXEL: the pixel letters */
/* good: on, in tune; warn: a high load, not saved; bad: wrong, deletes something (0, 0, 0: not told) */

/* A font: ASCII 0x20 .. 0x7E. A glyph's pixels: 4-bit coverage, column by column, two a byte (the first in the low half) */
struct oss_glyph { uint16_t off; uint8_t w, h; int8_t x0, y0; uint8_t adv, reserved; };
struct oss_font { const struct oss_glyph *g; const uint8_t *px; uint8_t height, base, reserved[2]; };
/* (lines of 17, 21, 29, 40, 54 pixels; NOTE, 121, has only A .. G and "-"; TINY, 14, for marks). px 0: this pedal doesn't
 * give it. The same sizes in pixel letters: OSS_FONT_PIXEL + the font (no NOTE). These and TINY: only for a shell whose
 * header asks (OSS_HF_ALL_FONTS) */
enum oss_font_id { OSS_FONT_SMALL, OSS_FONT_BODY, OSS_FONT_TITLE, OSS_FONT_BIG, OSS_FONT_HUGE, OSS_FONT_NOTE,
                   OSS_FONT_TINY, OSS_FONT_PIXEL = 8, OSS_FONTS = 16 };

/* LAYOUT: the stops the knob visits on Home, in order, and what a turn and a press do there. The pedal runs them. Asked
 * after START and again when the settings, the flags (oss_head's, oss_home's), preset, nblocks or a block's lane change; desc is then Home's.
 * What the pedal runs so far; a stop with anything else is left out, so the knob never gets to it:
 *   turn OSS_A_NEXT_STOP with a press of PRESETS (the preset list), PRESET_PAGE, CHAIN, BLOCK_1 .. 12 (its page), MENU, SAVE
 *   or SETTINGS;
 *   turn OSS_A_SCENE with a press of TURN.
 * Turning while the knob is hidden (OSS_NO_STOP) goes through the presets. */
enum oss_action {
    OSS_A_NONE = 0,
    /* turn */
    OSS_A_NEXT_STOP,                    /* on to the next / previous stop */
    OSS_A_PRESET,                       /* the next / previous preset */
    OSS_A_SCENE,
    OSS_A_TEMPO,
    OSS_A_VOLUME,                       /* the preset's */
    /* press */
    OSS_A_TURN = 32,                    /* turning now does the stop's turn action, until the next press */
    OSS_A_LOAD,                         /* load the preset turned to */
    OSS_A_SCENE_NEXT,
    OSS_A_SCENE_1, OSS_A_SCENE_2, OSS_A_SCENE_3, OSS_A_SCENE_4,
    OSS_A_CHAIN, OSS_A_BLOCK_1,         /* open the chain; block 1 .. 12: OSS_A_BLOCK_1 + i */
    OSS_A_BLOCK_ON_1 = OSS_A_BLOCK_1 + 12,   /* block 1 .. 12 on / off */
    OSS_A_PRESETS = OSS_A_BLOCK_ON_1 + 12, OSS_A_PRESET_PAGE, OSS_A_SAVE, OSS_A_MENU, OSS_A_SETTINGS, OSS_A_TUNER,
    OSS_A_LOOPER, OSS_A_DRUMS, OSS_A_MIXER, OSS_A_TAP, OSS_A_COMPARE
};
#define OSS_MAX_STOPS 24
struct oss_layout {
    uint8_t rows, params;               /* how many rows (OSS_MAX_ROWS at most) and cards (OSS_MAX_PARAMS) a screen of it
                                           shows; 0: 6 */
    uint8_t nstops, reserved;
    struct { uint8_t turn, press; } stop[OSS_MAX_STOPS];
};

struct oss_call {                       /* the pedal fills it before every call; the shell answers in it */
    uint32_t op;
    int32_t result;                     /* 1: done; 0: START: it refuses to run; DRAW: not this one (the pedal draws it) */
    uint32_t size;                      /* sizeof(struct oss_call) on this pedal */
    uint32_t fw_build;
    uint32_t model;                     /* enum oss_model */
    int32_t set[OSS_MAX_SET];           /* its settings' values, in its order: as they are now, at every call */
    struct oss_theme theme;
    const struct oss_desc *desc;        /* (in the shell's memory, as all below) */
    uint16_t *fb;                       /* the pixels: as the shell left them, unless full */
    void *arena;                        /* START: header.arena bytes, zeroed, 32-byte aligned: the shell's to keep */
    uint32_t arena_size;
    const struct oss_font *font;        /* [OSS_FONTS] */
    uint32_t full;                      /* DRAW: 1: draw all of it (fb holds something else) */
    uint32_t bands;                     /* DRAW, the answer: the bands that changed (bit b: lines 8 b .. 8 b + 7) */
    uint32_t reserved[4];
    struct oss_layout layout;           /* LAYOUT, the answer; checked by the pedal, which falls back to its own */
};

#ifdef __cplusplus
#define OSS_CHECK(c) static_assert(c, "osshell: layout")
#else
#define OSS_CHECK(c) _Static_assert(c, "osshell: layout")
#endif
OSS_CHECK(sizeof(struct oss_header) == 192 && sizeof(struct oss_setting) == 48);
OSS_CHECK(sizeof(struct oss_head) == 512 && sizeof(struct oss_block) == 80 && sizeof(struct oss_foot) == 48);
OSS_CHECK(sizeof(struct oss_param) == 48 && sizeof(struct oss_row) == 60 && sizeof(struct oss_glyph) == 8);
OSS_CHECK(sizeof(struct oss_desc) == OSS_DESC_ROOM && sizeof(struct oss_ask) <= OSS_ASK_ROOM);
OSS_CHECK(sizeof(struct oss_home) <= 1536 && sizeof(struct oss_page) <= 2560);   /* (room to grow) */
#endif
