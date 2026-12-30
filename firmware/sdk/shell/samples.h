/* What a shell may be asked to draw: screens as the pedal describes them, the usual ones and the awkward ones (long names,
 * nothing loaded, full chains, splits). tools/osshell.py draws them on this computer and in the emulated pedal.
 * C++, for this computer only (preview.cpp). */
#pragma once
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "oss/shell.h"

namespace samples {

struct Ctx {                                               /* what the picture is for */
    int model;
    oss::Theme t;
    oss_layout lay;                                        /* the shell's answer to LAYOUT */
    int rows() const { return lay.rows ? lay.rows : 6; }
    int params() const { return lay.params ? lay.params : 6; }
};
template <int N> void str(char (&d)[N], const char *s) { snprintf(d, N, "%s", s); }

/* the blocks' colours, as the pedal gives them: made readable on the theme's cards */
struct Kind { const char *id, *name; uint32_t rgb; int icon; };
static const Kind kinds[] = {{"Gate", "Gate", 0x40C8B4, OSS_I_GATE}, {"OD", "OD/FX", 0xFF8038, OSS_I_DRIVE}, {"Amp", "Amp", 0xE6485A, OSS_I_AMP},
    {"Cab", "Cab", 0xC8A05A, OSS_I_CAB}, {"EQ", "EQ", 0x96D25A, OSS_I_EQ}, {"Mod", "Mod", 0xB478FF, OSS_I_MOD}, {"Dly", "Delay", 0x6096FF, OSS_I_DELAY},
    {"Rev", "Reverb", 0x78C8FF, OSS_I_REVERB}, {"Wah", "Wah", 0xF0C83C, OSS_I_WAH}, {"Spl", "Split", 0x96C8D2, OSS_I_SPLIT}};
enum { GATE, OD, AMP, CAB, EQ, MOD, DLY, REV, WAH, SPL };

/* made-up shares of the DSP, in tenths of a % (a real Split and a block that is off have none) */
static const uint16_t dsp_of[] = {3, 35, 382, 214, 8, 24, 31, 92, 6, 0};

static oss::Color color_of(const Ctx &c, int k) { return oss::readable(oss::rgb(kinds[k].rgb), c.t.panel, 3.0f); }
static oss_block block(const Ctx &c, int k, const char *model, const char *info, bool on = true, int num = 0, int lane = 0, int level = 70)
{
    oss_block b{};
    if (num) snprintf(b.id, sizeof b.id, "%s %d", kinds[k].id, num); else str(b.id, kinds[k].id);
    if (num) snprintf(b.name, sizeof b.name, "%s %d", kinds[k].name, num); else str(b.name, kinds[k].name);
    str(b.model, model); str(b.info, info);
    b.color = color_of(c, k); b.bg = oss::mix(c.t.panel, b.color, 48);
    b.icon = (uint8_t)kinds[k].icon; b.num = (uint8_t)num; b.lane = (uint8_t)lane;
    b.flags = (uint8_t)(on ? OSS_B_ON : 0);
    b.in = {(uint8_t)level, (uint8_t)(level + 14)}; b.out = {(uint8_t)(on ? level - 6 : level), (uint8_t)(level + 10)};
    b.dsp = on ? dsp_of[k] : 0;
    return b;
}

static void head(oss_desc &d, const Ctx &c, int kind)
{
    memset(&d, 0, sizeof d);
    d.h.kind = (uint8_t)kind; d.h.model = (uint8_t)c.model;
    d.h.bat_pct = 82; d.h.dsp_load = 64; d.h.bpm = 120;
    d.h.flags = OSS_F_SHOW_DSP;
    if (c.model == OSS_DUAL_STOMP) str(d.h.exp, "Vol");
    if (c.model == OSS_TINY_STOMP) d.h.flags |= OSS_F_MENU_ICON | OSS_F_KNOB_ONLY;
    d.h.size = (uint16_t)(sizeof d.h + (kind == OSS_HOME || kind == OSS_CHAIN ? sizeof d.u.home : kind == OSS_TUNER ? sizeof d.u.tuner : sizeof d.u.page));
}

/* ---- Home and the chain */
static void add(oss_home &h, const oss_block &b) { if (h.nblocks < OSS_MAX_BLOCKS) h.blocks[h.nblocks++] = b; }
static oss_home &home(oss_desc &d, const Ctx &c, bool chain = false)
{
    head(d, c, chain ? OSS_CHAIN : OSS_HOME);
    oss_home &h = d.u.home;
    h.flags = OSS_H_SCENES | OSS_H_BAR | OSS_H_PERF | OSS_H_PRESET_PAGE | OSS_H_METERS;
    h.preset = 12; h.block = -1; h.stop = OSS_NO_STOP;
    str(h.name, "Clean Chorus");
    str(h.scenes[0], "Verse"); str(h.scenes[1], "Chorus"); str(h.scenes[2], "Solo"); str(h.scenes[3], "Scene 4");
    h.scene = 1;
    h.out = {82, 96};
    str(h.fs[0].label, "11 Lead"); str(h.fs[1].label, "13 Ambient Swell");
    str(h.fs_mode[0], "Presets"); str(h.fs_mode[1], "Presets");
    h.fs[0].led = h.fs[1].led = oss::rgb(0xFFC828);
    add(h, block(c, GATE, "-52 dB", "-52 dB"));
    add(h, block(c, OD, "Red Comp", "Red Comp", false));
    add(h, block(c, AMP, "Vox AC30 Clean", "Vox AC30"));
    add(h, block(c, CAB, "2x12 Blue SM57", "2x12 Blue"));
    add(h, block(c, EQ, "Parametric", "Parametric", false));
    add(h, block(c, MOD, "Chorus", "Chorus"));
    add(h, block(c, DLY, "Tape", "380 ms"));
    add(h, block(c, REV, "Hall", "35 %"));
    if (chain) { h.block = 2; h.flags |= OSS_H_FREE | OSS_H_ADD_FIRST | OSS_H_ADD_LAST; h.chain_focus = OSS_C_BLOCK; }
    return h;
}
static void full_chain(oss_home &h, const Ctx &c)          /* twelve blocks */
{
    h.nblocks = 0;
    h.flags = (h.flags | OSS_H_FREE) & ~(uint32_t)(OSS_H_ADD_FIRST | OSS_H_ADD_LAST);
    add(h, block(c, WAH, "Expression", "Exp"));
    add(h, block(c, GATE, "-48 dB", "-48 dB"));
    add(h, block(c, OD, "Tube Screamer", "Tube Screamer", true, 1));
    add(h, block(c, OD, "Octave Fuzz Wide Range", "Octave Fuzz Wid", false, 2));
    add(h, block(c, AMP, "Ampeg SVT-VR Normal Full", "Ampeg SVT-VR No", true, 1));
    add(h, block(c, CAB, "8x10 Classic Fridge", "8x10 Classic Fr"));
    add(h, block(c, EQ, "Graphic 10", "Graphic 10", true, 1));
    add(h, block(c, EQ, "Parametric", "Parametric", false, 2));
    add(h, block(c, MOD, "Rotary", "Rotary", true, 1));
    add(h, block(c, MOD, "Mod Delay", "Mod Delay", false, 2));
    add(h, block(c, DLY, "Ping Pong", "Ping Pong", true));
    add(h, block(c, REV, "Shimmer", "Shimmer", true));
}
static void split(oss_home &h, const Ctx &c, bool on)
{
    h.nblocks = 0;
    h.flags |= OSS_H_FREE | OSS_H_SPLIT | OSS_H_ADD_FIRST | OSS_H_ADD_LAST | OSS_H_ADD_A | OSS_H_ADD_B | (on ? OSS_H_SPLIT_ON : 0);
    add(h, block(c, GATE, "-52 dB", "-52 dB"));
    add(h, block(c, AMP, "Vox AC30 Clean", "Vox AC30", on, 1, 1));
    add(h, block(c, CAB, "2x12 Blue SM57", "2x12 Blue", on, 1, 1));
    add(h, block(c, OD, "Tube Screamer", "Tube Screamer", on, 0, 2));
    add(h, block(c, AMP, "JCM800 Lead", "JCM800 Lead", on, 2, 2));
    add(h, block(c, CAB, "4x12 Greenback", "4x12 Greenback", on, 2, 2));
    oss_block r = block(c, REV, "Hall", "35 %");
    r.flags |= OSS_B_POST;
    add(h, r);
    h.split = block(c, SPL, "A / B", on ? "2 / 3" : "Off", on);
}
static void menu(oss_desc &d, int at)
{
    static const char *const m[11][2] = {{"Settings", ""}, {"Tuner", ""}, {"Looper", "Playing"}, {"Drums", "120 BPM"}, {"Compare With Saved", "Edited"},
        {"Save Preset", "P12"}, {"Preset", "Fixed Chain"}, {"Home Screen", "Performance"}, {"Chain", ""}, {"Mixer", ""}, {"Global EQ", ""}};
    d.h.flags |= OSS_F_MENU_OPEN;
    d.h.menu_idx = (uint8_t)at;
    for (int i = 0; i < 11; i++) { str(d.h.menu[i].name, m[i][0]); str(d.h.menu[i].value, m[i][1]); }
}
static void ask(oss_desc &d, const char *title, const char *name, int n, const char *const *a, int sel, bool armed)
{
    str(d.q.ask.title, title); str(d.q.ask.name, name);
    for (int i = 0; i < n; i++) str(d.q.ask.answer[i], a[i]);
    d.q.ask.n = (uint8_t)n; d.q.ask.sel = (uint8_t)sel; d.q.ask.armed = armed;
}

/* ---- pages */
static oss_page &page(oss_desc &d, const Ctx &c, int k, const char *title)
{
    head(d, c, OSS_PAGE);
    oss_page &p = d.u.page;
    p.flags = OSS_G_HAS_ON | OSS_G_ON | (k == SPL ? 0 : OSS_G_METERS);
    str(p.title, title); str(p.preset, "12*");
    p.color = color_of(c, k); p.bg = oss::mix(c.t.panel, p.color, 48);
    p.in = {74, 90}; p.out = {68, 86};
    p.dsp = dsp_of[k];
    str(p.hint, c.model == OSS_TINY_STOMP ? "Turn: Select   Press: Edit   Hold: Back" : "Turn: Select   Press: Edit   Home: Back");
    return p;
}
static oss_param param(const char *label, const char *value, int pct, int flags = OSS_P_BAR, int pct0 = 0)
{
    oss_param q{};
    str(q.label, label); str(q.value, value);
    q.pct = (uint8_t)pct; q.pct0 = (uint8_t)pct0; q.flags = (uint16_t)(OSS_P_VALID | flags);
    return q;
}
static void put(oss_page &p, const Ctx &c, const oss_param *q, int n, int sel, bool edit = false)
{
    const int per = p.panel || n <= 4 ? 4 : c.params(), first = sel < 0 ? 0 : sel / per * per;   /* (the page the knob is on) */
    for (int i = first; i < n && i < first + per && p.nparams < OSS_MAX_PARAMS; i++) {
        p.params[p.nparams] = q[i];
        if (i == sel) p.params[p.nparams].flags |= (uint16_t)(OSS_P_SEL | (edit ? OSS_P_EDIT : 0));
        p.nparams++;
    }
    if (per == 4) p.flags |= OSS_G_WIDE;
    if (n > per) snprintf(p.pages, sizeof p.pages, "%d/%d", first / per + 1, (n + per - 1) / per);
    if (edit) str(p.hint, "Turn: Change    Press: Done");
}

/* ---- rows */
static oss_row row(const char *key, const char *value, int flags = 0) { oss_row r{}; str(r.key, key); str(r.value, value); r.flags = (uint16_t)flags; return r; }
static oss_page &rows(oss_desc &d, const Ctx &c, int kind, const char *title, const oss_row *r, int n, int total, int first, int sel, bool numbers)
{
    head(d, c, kind);
    oss_page &p = d.u.page;
    str(p.title, title); str(p.preset, "12");
    p.color = c.t.accent; p.bg = oss::mix(c.t.panel, c.t.accent, 48);
    for (int i = 0; i < n && i < c.rows() && i < OSS_MAX_ROWS; i++) {
        p.row[i] = r[i];
        if (first + i == sel) p.row[i].flags |= OSS_R_SEL;
        if (numbers) snprintf(p.row[i].num, sizeof p.row[i].num, "%02d", (first + i + 1) % 1000);
        p.nrows++;
    }
    p.sel_row = (uint16_t)sel; p.rows = (uint16_t)total; p.top_row = (uint16_t)first;
    str(p.hint, c.model == OSS_TINY_STOMP ? "Turn: Select   Press: Open   Hold: Back" : "Turn: Select   Press: Open   Home: Back");
    return p;
}

static void eq(oss_page &p, bool graphic)
{
    static const float gp[7] = {0, 3.5f, -4, 0, 5, 2, 0}, gg[10] = {-6, 2, 4, 0, -3, -5, 1, 3, 6, -12};
    p.eq_n = graphic ? 10 : 7;
    static const char *const tp[7] = {"Lo Cut", "Bass", "Lo Mid", "Mid", "Hi Mid", "Treble", "Hi Cut"},
                      *const tg[10] = {"31", "63", "125", "250", "500", "1K", "2K", "4K", "8K", "16K"};
    for (int i = 0; i < p.eq_n; i++) {
        p.eq_x[i] = (int16_t)(graphic ? 63 + i * 97 : 60 + i * 147);
        str(p.eq_tag[i], graphic ? tg[i] : tp[i]);
        if (!graphic) continue;
        if (gg[i] != 0) snprintf(p.eq_val[i], sizeof p.eq_val[i], "%+d", (int)gg[i]); else str(p.eq_val[i], "0");
        p.eq_pct[i] = (uint8_t)(50 + gg[i] * 50 / 15);
    }
    for (int i = 0; i < OSS_EQ_PTS; i++) {
        float x = (float)i * OSS_FREQ / (OSS_EQ_PTS - 1), v = 0;
        for (int b = 0; b < p.eq_n; b++) { float u = (x - p.eq_x[b]) / (graphic ? 55.0f : 90.0f); v += (graphic ? gg[b] : gp[b]) * expf(-u * u); }
        if (!graphic && x < 100) v -= (100 - x) * 0.18f;
        v = v > 15 ? 15 : v < -15 ? -15 : v;
        p.eq_db[i] = (int16_t)lroundf(v * 10);
    }
}

/* ---- the list: kind (enum oss_kind), its name, whether only some models have it */
struct Sample { const char *name; int kind; void (*make)(oss_desc &, const Ctx &); int models = 0xE; };
#define S(kind, name, ...) {name, kind, [](oss_desc &d, const Ctx &c) { (void)c; __VA_ARGS__ }}
#define SM(models, kind, name, ...) {name, kind, [](oss_desc &d, const Ctx &c) { (void)c; __VA_ARGS__ }, models}
static const char *const save4[] = {"Save", "Save As...", "Discard Changes", "Cancel"}, *const yesno[] = {"Yes", "No"};
static const oss_param reverb[] = {param("Decay", "2.4 s", 48, OSS_P_BAR | OSS_P_DIAL), param("Pre-Delay", "20 ms", 20, OSS_P_BAR | OSS_P_DIAL),
    param("Tone", "6.2 kHz", 64, OSS_P_BAR | OSS_P_DIAL), param("Low Cut", "120 Hz", 30, OSS_P_BAR | OSS_P_DIAL), param("Width", "100 %", 100, OSS_P_BAR | OSS_P_DIAL),
    param("Mix", "35 %", 35, OSS_P_BAR | OSS_P_DIAL), param("Chain", "Remove", 0, OSS_P_REMOVE)};
static const oss_param amp[] = {param("Gain", "+3.0 dB", 60, OSS_P_BAR | OSS_P_DIAL, 50), param("Level", "-2.5 dB", 40, OSS_P_BAR | OSS_P_DIAL, 50),
    param("Normalize", "+9.4 dB", 71, OSS_P_BAR | OSS_P_DIAL), param("Learn Normalize", "Start", 0, 0)};

static const Sample all[] = {
    S(OSS_HOME, "home", home(d, c);),
    S(OSS_HOME, "home-edited", oss_home &h = home(d, c); h.flags |= OSS_H_EDITED; str(h.mark, "Edited"); str(h.vol, "+1.5 dB"); h.scene = 3;),
    S(OSS_HOME, "home-long-names", oss_home &h = home(d, c); h.preset = 100; str(h.name, "Ampeg Slap Bass With Fuz"); h.flags |= OSS_H_EDITED; str(h.mark, "*");
      str(h.scenes[0], "Clean Verse"); str(h.scenes[1], "Big Chorus!"); str(h.scenes[2], "Wide Middle"); str(h.scenes[3], "Outro Swell"); full_chain(h, c);
      str(h.fs[0].label, "99 Warm Jazz Neck Pickup Ro"); str(h.fs[1].label, "Tube Screamer Overdrive"); str(h.fs[1].state, "Long State Text");),
    S(OSS_HOME, "home-empty", oss_home &h = home(d, c); h.preset = 0; str(h.name, "No Preset"); h.nblocks = 0; h.flags = OSS_H_BAR | OSS_H_PERF | OSS_H_FREE | OSS_H_ADD_LAST;
      str(h.fs[0].label, "-"); str(h.fs[1].label, "-"); h.fs[0].led = h.fs[1].led = c.t.off; h.out = {0, 0};),
    S(OSS_HOME, "home-no-model", oss_home &h = home(d, c); str(h.name, "New Preset"); h.blocks[2] = block(c, AMP, "No Model", "No Model", false); h.blocks[2].flags = OSS_B_EMPTY;
      h.blocks[3] = block(c, CAB, "No IR", "No IR", false); h.blocks[3].flags = OSS_B_EMPTY;),
    S(OSS_HOME, "home-short", oss_home &h = home(d, c); h.preset = 3; str(h.name, "Lead"); h.flags &= ~(uint32_t)OSS_H_SCENES; h.nblocks = 3;),
    S(OSS_HOME, "home-one-word", oss_home &h = home(d, c); str(h.name, "Supercalifragilisticexp");),
    S(OSS_HOME, "home-split", oss_home &h = home(d, c); str(h.name, "Two Amps"); split(h, c, true);),
    S(OSS_HOME, "home-split-off", oss_home &h = home(d, c); str(h.name, "Two Amps"); split(h, c, false);),
    S(OSS_HOME, "home-stomp", oss_home &h = home(d, c); str(h.fs_mode[0], "Stomp"); str(h.fs_mode[1], "Stomp"); str(h.fs[0].label, "Delay"); str(h.fs[0].state, "On");
      str(h.fs[1].label, "Reverb"); str(h.fs[1].state, "Off"); h.fs[0].led = color_of(c, DLY); h.fs[1].led = c.t.off;),
    S(OSS_HOME, "home-looper", oss_home &h = home(d, c); str(h.fs_mode[0], "Playing"); str(h.fs_mode[1], "12 s"); h.loop = 2; h.loop_pos = 40; str(h.fs[0].label, "Overdub"); str(h.fs[1].label, "Stop");
      h.flags |= OSS_H_DRUMS; h.fs[0].led = c.t.good; h.fs[1].led = c.t.bad;),
    S(OSS_HOME, "home-bare", oss_home &h = home(d, c); h.flags &= ~(uint32_t)(OSS_H_SCENES | OSS_H_BAR | OSS_H_METERS); d.h.flags &= ~(uint32_t)OSS_F_SHOW_DSP; d.h.bat_pct = -1; d.h.exp[0] = 0;),
    S(OSS_HOME, "home-connected", home(d, c); d.h.flags |= OSS_F_BT | OSS_F_USB | OSS_F_CHARGING; d.h.bat_pct = 100; d.h.bat_show = 3; d.h.dsp_load = 100; d.h.bpm = 240; str(d.h.exp, "Exp 1");),
    S(OSS_HOME, "home-low-battery", home(d, c); d.h.bat_pct = 9; d.h.bat_show = 2; d.h.dsp_load = 88;),
    S(OSS_HOME, "home-turning", oss_home &h = home(d, c); h.flags |= OSS_H_PENDING; h.preset = 47; str(h.name, "Ambient Swell"); str(d.h.msg, "Turn: Preset   Press: Select   Hold: Menu"); d.h.msg_level = OSS_MSG_MUTED;),
    S(OSS_HOME, "home-saved", home(d, c); str(d.h.msg, "Saved to 12: Clean Chorus"); d.h.msg_level = OSS_MSG_ACCENT;),
    S(OSS_HOME, "home-overload", home(d, c); str(d.h.msg, "Overload: the reverb was switched off to help"); d.h.msg_level = OSS_MSG_RED; d.h.dsp_load = 100;),
    S(OSS_HOME, "home-hold", home(d, c); str(d.h.hold, "Hold: Save"); d.h.hold_pct = 60;),
    S(OSS_HOME, "home-live", oss_home &h = home(d, c); h.flags |= OSS_H_LIVE; h.flags &= ~(uint32_t)OSS_H_BAR;),
    SM(1 << OSS_TINY_STOMP, OSS_HOME, "home-menu-button", home(d, c); d.h.flags |= OSS_F_MENU_SEL;),
    S(OSS_HOME, "home-menu", home(d, c); menu(d, 5);),
    S(OSS_HOME, "home-ask-save", home(d, c); ask(d, "Save Changes to P12?", "Clean Chorus", 4, save4, 0, false);),
    S(OSS_HOME, "home-ask-discard", home(d, c); ask(d, "Save Changes to P12?", "Clean Chorus", 4, save4, 2, true);),
    S(OSS_HOME, "home-ask-overwrite", home(d, c); ask(d, "Overwrite P100?", "Ampeg Slap Bass With Fu", 2, yesno, 1, false);),

    S(OSS_CHAIN, "chain", home(d, c, true);),
    S(OSS_CHAIN, "chain-full", oss_home &h = home(d, c, true); full_chain(h, c); h.block = 4; str(h.name, "Ampeg Slap Bass With Fuz");),
    S(OSS_CHAIN, "chain-split", oss_home &h = home(d, c, true); split(h, c, true); h.block = 4;),
    S(OSS_CHAIN, "chain-on-split", oss_home &h = home(d, c, true); split(h, c, false); h.block = -1; h.chain_focus = OSS_C_SPLIT;),
    S(OSS_CHAIN, "chain-moving", oss_home &h = home(d, c, true); h.block = 5; h.flags |= OSS_H_MOVING; h.move_pos = 6; h.move_total = 8;),
    S(OSS_CHAIN, "chain-empty", oss_home &h = home(d, c, true); h.nblocks = 0; h.block = -1; h.flags &= ~(uint32_t)OSS_H_ADD_FIRST; h.chain_focus = OSS_C_ADD_LAST; str(h.name, "New Preset");),
    S(OSS_CHAIN, "chain-on-add", oss_home &h = home(d, c, true); h.block = -1; h.chain_focus = OSS_C_ADD_LAST;),
    S(OSS_CHAIN, "chain-on-preset", oss_home &h = home(d, c, true); h.block = -1; h.chain_focus = OSS_C_PRESET;),
    SM(1 << OSS_TINY_STOMP, OSS_CHAIN, "chain-on-menu", oss_home &h = home(d, c, true); h.block = -1; h.chain_focus = OSS_C_MENU; d.h.flags |= OSS_F_MENU_SEL;),
    SM(1 << OSS_TINY_STOMP, OSS_CHAIN, "chain-on-back", oss_home &h = home(d, c, true); h.block = -1; h.chain_focus = OSS_C_BACK; d.h.flags |= OSS_F_BACK_SEL;),
    S(OSS_CHAIN, "chain-on-scenes", oss_home &h = home(d, c, true); h.block = -1; h.chain_focus = OSS_C_SCENE;),
    S(OSS_CHAIN, "chain-no-model", oss_home &h = home(d, c, true); h.blocks[2] = block(c, AMP, "No Model", "No Model", false); h.blocks[2].flags = OSS_B_EMPTY;),

    S(OSS_PAGE, "page-reverb", oss_page &p = page(d, c, REV, "Reverb"); p.flags |= OSS_G_MODEL; str(p.model_label, "Type"); str(p.model, "Hall"); put(p, c, reverb, 7, 1);),
    S(OSS_PAGE, "page-editing", oss_page &p = page(d, c, REV, "Reverb"); p.flags |= OSS_G_MODEL; str(p.model_label, "Type"); str(p.model, "Hall"); put(p, c, reverb, 7, 0, true);),
    S(OSS_PAGE, "page-remove", oss_page &p = page(d, c, REV, "Reverb"); p.flags |= OSS_G_MODEL | OSS_G_REMOVE_SEL; str(p.model_label, "Type"); str(p.model, "Hall"); put(p, c, reverb, 7, 6);),
    S(OSS_PAGE, "page-amp", oss_page &p = page(d, c, AMP, "Amp 1"); p.flags |= OSS_G_MODEL | OSS_G_MODEL_SEL; str(p.model_label, "Model"); str(p.model, "04 Ampeg SVT-VR Normal Fu"); put(p, c, amp, 4, -1);),
    S(OSS_PAGE, "page-no-model", oss_page &p = page(d, c, AMP, "Amp"); p.flags = (p.flags | OSS_G_MODEL | OSS_G_MODEL_SEL) & ~(uint32_t)OSS_G_ON; str(p.model_label, "Model"); str(p.model, "No Model Loaded"); put(p, c, amp, 2, -1);
      str(p.hint, "Press: choose one. Add more from a computer with Open Stomp Manager (USB).");),
    S(OSS_PAGE, "page-off", oss_page &p = page(d, c, OD, "OD/FX 2"); p.flags = (p.flags | OSS_G_MODEL | OSS_G_ON_SEL) & ~(uint32_t)OSS_G_ON; str(p.model_label, "Type"); str(p.model, "Tube Screamer"); put(p, c, amp, 3, -1);),
    S(OSS_PAGE, "page-many", oss_page &p = page(d, c, MOD, "Expression"); static const oss_param q[] = {param("Sensitivity", "Very Long Value 12", 30), param("Attack Time Long", "120 ms", 40),
      param("On", "On", 0, 0), param("Wave", "Triangle", 0, 0), param("Depth", "70 %", 70), param("Rate", "1.25 Hz", 45), param("Tempo", "Own", 0, OSS_P_READONLY), param("Mix", "50 %", 50)}; put(p, c, q, 8, 4);),
    S(OSS_PAGE, "page-cab", oss_page &p = page(d, c, CAB, "Cab"); p.flags |= OSS_G_MODEL; p.panel = OSS_PANEL_CAB; str(p.model_label, "IR"); str(p.model, "02 2x12 Blue SM57 Cap Edge"); p.cut_x[0] = 200; p.cut_x[1] = 820;
      str(p.cut[0], "80 Hz"); str(p.cut[1], "6.5 kHz"); static const oss_param q[] = {param("Low Cut", "80 Hz", 20), param("High Cut", "6.5 kHz", 80), param("Level", "0.0 dB", 50, OSS_P_BAR, 50), param("Length", "Full", 0, 0)}; put(p, c, q, 4, 1);),
    S(OSS_PAGE, "page-looper", oss_page &p = page(d, c, MOD, "Looper"); p.color = oss::readable(oss::rgb(0x6EDC8C), c.t.panel, 3); p.flags &= ~(uint32_t)OSS_G_METERS; p.panel = OSS_PANEL_LOOPER; p.lp_state = 3; p.lp_pos = 150; p.lp_tenths = 74; p.lp_max = 1180;
      p.lp_peaks = 240; for (int i = 0; i < 240; i++) p.peaks[i] = (uint8_t)(20 + (i * 37 % 61) + 160 * (0.5 + 0.5 * sin(i * 0.12)) * (0.4 + 0.6 * ((i / 30) & 1))); str(p.lp_fs, "Left: Play    Right: Stop"); str(p.hint, p.lp_fs);
      static const oss_param q[] = {param("Level", "0.0 dB", 80), param("Undo", "Start", 0, 0), param("Clear", "Start", 0, 0), param("After Record", "Overdub", 0, 0)}; put(p, c, q, 4, 0);),
    S(OSS_PAGE, "page-looper-empty", oss_page &p = page(d, c, MOD, "Looper"); p.flags &= ~(uint32_t)(OSS_G_METERS | OSS_G_ON); p.panel = OSS_PANEL_LOOPER; p.lp_max = 1180; static const oss_param q[] = {param("Level", "0.0 dB", 80), param("After Record", "Play", 0, 0)}; put(p, c, q, 2, 0);),
    S(OSS_PAGE, "page-drums", oss_page &p = page(d, c, MOD, "Drums"); p.color = oss::readable(oss::rgb(0xFA78BE), c.t.panel, 3); p.flags = (p.flags | OSS_G_DRUMS) & ~(uint32_t)OSS_G_METERS; p.panel = OSS_PANEL_DRUMS; p.dr_beat = 2; p.dr_beats = 4; str(p.dr_name, "Blues Shuffle");
      static const oss_param q[] = {param("Pattern", "Blues Shuffle", 40), param("Tempo", "120 BPM", 40), param("Level", "-6.0 dB", 60), param("Count In", "Off", 0, 0)}; put(p, c, q, 4, 1);),
    S(OSS_PAGE, "page-mixer", oss_page &p = page(d, c, EQ, "Mixer"); p.color = c.t.accent; p.flags = 0; p.panel = OSS_PANEL_MIXER; p.mix[0] = {88, 100}; p.mix[1] = {40, 52};
      static oss_param q[] = {param("Preset", "+1.5 dB", 62, OSS_P_BAR | OSS_P_METER, 50), param("Guitar", "0.0 dB", 75, OSS_P_BAR | OSS_P_METER), param("Looper", "-3.0 dB", 65, OSS_P_BAR | OSS_P_METER), param("Drums", "-6.0 dB", 55, OSS_P_BAR | OSS_P_METER),
      param("USB Playback", "Off", 0, OSS_P_BAR | OSS_P_METER)}; for (int i = 0; i < 5; i++) q[i].meter = {(uint8_t)(90 - 18 * i), (uint8_t)(100 - 18 * i)}; put(p, c, q, 5, 0);),
    S(OSS_PAGE, "page-message", oss_page &p = page(d, c, REV, "Reverb"); put(p, c, reverb, 7, 1); str(d.h.msg, "Could not save to 12"); d.h.msg_level = OSS_MSG_RED;),
    SM(1 << OSS_TINY_STOMP, OSS_PAGE, "page-back", oss_page &p = page(d, c, REV, "Reverb"); put(p, c, reverb, 7, -1); d.h.flags |= OSS_F_BACK_SEL;),

    S(OSS_EQ, "eq", oss_page &p = page(d, c, EQ, "EQ"); d.h.kind = OSS_EQ; eq(p, false); p.eq_band = 4; p.flags |= OSS_G_EQ_IN; p.nhdr = 3; p.hdr[0] = param("Type", "Parametric", 0, 0); p.hdr[1] = param("Preset", "Mid Scoop", 0, 0); p.hdr[2] = param("Level", "+1.0 dB", 55, OSS_P_BAR, 50);
      static const oss_param q[] = {param("Frequency", "3.2 kHz", 60), param("Gain", "+5.0 dB", 66, OSS_P_BAR, 50), param("Width (Q)", "1.4", 40)}; put(p, c, q, 3, 1); p.pages[0] = 0;),
    S(OSS_EQ, "eq-graphic", oss_page &p = page(d, c, EQ, "EQ 1"); d.h.kind = OSS_EQ; eq(p, true); p.eq_band = 8; p.flags |= OSS_G_EQ_IN | OSS_G_EQ_GRAPHIC; p.nhdr = 3; p.hdr[0] = param("Type", "Graphic 10", 0, 0); p.hdr[1] = param("Preset", "Custom", 0, 0); p.hdr[2] = param("Level", "0.0 dB", 50, OSS_P_BAR, 50);
      static const oss_param q[] = {param("Gain", "+6 dB", 70, OSS_P_BAR, 50)}; put(p, c, q, 1, 0, true);),
    S(OSS_EQ, "eq-type", oss_page &p = page(d, c, EQ, "Global EQ"); d.h.kind = OSS_EQ; eq(p, false); p.flags &= ~(uint32_t)OSS_G_ON; p.nhdr = 1; p.hdr[0] = param("Level", "0.0 dB", 50, OSS_P_BAR | OSS_P_SEL, 50);
      static const oss_param q[] = {param("Frequency", "40 Hz", 10)}; put(p, c, q, 1, -1);),

    S(OSS_SETTINGS, "settings", static const oss_row r[] = {row("Theme", "Midnight"), row("Preset Name Size", "Large"), row("Home", "", OSS_R_HEAD), row("Footswitch Bar", "On"), row("Chain Tiles Show", "Type and Model Name"),
      row("Tile Labels", "Icons", OSS_R_DIM), row("Level Meters", "On"), row("Battery", "Icon and %"), row("Brightness", "80 %"), row("DSP Load", "On")}; rows(d, c, OSS_SETTINGS, "Appearance", r, 10, 18, 0, 1, false);),
    S(OSS_SETTINGS, "settings-editing", static const oss_row r[] = {row("Output", "Stereo"), row("Input Gain", "+3.0 dB", OSS_R_EDIT), row("Limiter", "On"), row("Restore Every Setting to Default", "", OSS_R_DANGER)}; oss_page &p = rows(d, c, OSS_SETTINGS, "Sound", r, 4, 4, 0, 1, false);
      str(p.hint, "How hot the guitar goes into the chain. Lower it for loud pickups that reach the red.");),
    S(OSS_PRESETS, "presets", static const oss_row r[] = {row("Clean DI", ""), row("SVT Grit", ""), row("Clean Chorus", "Edited", OSS_R_CURRENT | OSS_R_WARN), row("Empty", "", OSS_R_DIM), row("Ampeg Slap Bass With Fuz", ""), row("Fuzz Lead", ""),
      row("Empty", "", OSS_R_DIM), row("Ambient Swell", ""), row("Heaven's Drive", ""), row("Empty", "", OSS_R_DIM)}; rows(d, c, OSS_PRESETS, "Presets", r, 10, 100, 9, 13, true);),
    S(OSS_PRESETS, "presets-end", static const oss_row r[] = {row("Empty", "", OSS_R_DIM), row("Empty", "", OSS_R_DIM), row("Empty", "", OSS_R_DIM), row("Empty", "", OSS_R_DIM), row("Empty", "", OSS_R_DIM),
      row("Empty", "", OSS_R_DIM), row("Empty", "", OSS_R_DIM), row("Empty", "", OSS_R_DIM), row("Empty", "", OSS_R_DIM), row("Empty", "", OSS_R_DIM)}; rows(d, c, OSS_PRESETS, "Save To", r, 10, 100, 100 - (c.rows() < 10 ? c.rows() : 10), 99, true);),
    S(OSS_PICK, "pick", static const oss_row r[] = {row("Vox AC30 Clean", ""), row("Ampeg SVT-VR Normal Full Ra", "Active", OSS_R_CURRENT), row("JCM800 Lead", ""), row("Empty", ""), row("Deluxe Reverb", ""), row("Bassman", ""), row("5150 Red", ""), row("Empty", ""), row("Empty", ""), row("Empty", "")};
      rows(d, c, OSS_PICK, "Model", r, 10, 50, 0, 0, true);),
    S(OSS_PICK, "pick-short", static const oss_row r[] = {row("Mono", "Active", OSS_R_CURRENT), row("Stereo", "")}; rows(d, c, OSS_PICK, "Output", r, 2, 2, 0, 1, true);),

    S(OSS_NAME, "name", oss_page &p = page(d, c, EQ, "Name"); d.h.kind = OSS_NAME; p.flags = 0; str(p.preset, "12"); str(p.text, "Clean Chor"); p.len = 10; p.cursor = 9; str(p.hint, "Turn: Letter   Press: Next   Hold: Save");),
    S(OSS_NAME, "name-full", oss_page &p = page(d, c, EQ, "Name"); d.h.kind = OSS_NAME; p.flags = 0; str(p.preset, "100"); str(p.text, "Warm Jazz Neck With Mmm"); p.len = 23; p.cursor = 22;),
    S(OSS_NAME, "name-empty", oss_page &p = page(d, c, EQ, "Name"); d.h.kind = OSS_NAME; p.flags = 0; str(p.preset, "3");),

    S(OSS_TUNER, "tuner", head(d, c, OSS_TUNER); oss_tuner &u = d.u.tuner; u.flags = 3; str(u.note, "E"); u.cents = -18; u.hz_x10 = 815; u.a4_hz = 440;),
    S(OSS_TUNER, "tuner-in-tune", head(d, c, OSS_TUNER); oss_tuner &u = d.u.tuner; u.flags = 7; str(u.note, "F#"); u.cents = 1; u.hz_x10 = 1851; u.a4_hz = 440; u.string = 2;),
    S(OSS_TUNER, "tuner-sharp", head(d, c, OSS_TUNER); oss_tuner &u = d.u.tuner; u.flags = 3; str(u.note, "G"); u.cents = 50; u.hz_x10 = 2018; u.a4_hz = 432; u.string = 3;),
    S(OSS_TUNER, "tuner-fading", head(d, c, OSS_TUNER); oss_tuner &u = d.u.tuner; u.flags = 1; str(u.note, "A"); u.cents = 6; u.hz_x10 = 1104; u.a4_hz = 440; u.string = 1;),
    S(OSS_TUNER, "tuner-silent", head(d, c, OSS_TUNER); d.u.tuner.a4_hz = 440; d.u.tuner.flags = 4;),
};
#undef S
#undef SM
constexpr int COUNT = sizeof all / sizeof all[0];

/* the pedal's themes these are drawn with */
struct Colours { const char *name; oss::Theme t; };
static const Colours themes[] = {
    {"midnight", oss::make_theme(false, 0x0C0E12, 0x1A1E25, 0x2C323E, 0xFFB030, 0xECECEC, 0x969CA8, 0x505560, 0x14171D, 0x50C878, 0xFF7A2E, 0xFF5A50)},
    {"porcelain", oss::make_theme(true, 0xF4F2ED, 0xFFFFFF, 0xE3DFD6, 0x1D5FBF, 0x16181C, 0x575C66, 0x8E9097, 0xD5D1C7, 0x14693A, 0x8A4B08, 0xB8123F)},
    {"violet", oss::make_theme(false, 0x0C0914, 0x1E172E, 0x34264E, 0xDC7EFF, 0xEEE8F8, 0x9C8CB4, 0x504664, 0x141020)},
};

}  // namespace samples
