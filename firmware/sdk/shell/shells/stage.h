/* Big Stage: an example shell. Everything as large as it goes, to be read standing: the preset's name, what the
 * footswitches do, one block at a time in the chain, a tuner that lights up. A block's own page, Settings and typing a name
 * stay the pedal's.   tools/osshell.py preview firmware/sdk/shell/shells/stage.h */
#pragma once
#include "oss/shell.h"

struct Stage : oss::Shell<Stage> {
    static constexpr oss::Info info = oss::Info{"Big Stage"}.id("open-stomp.stage").version(2).author("Open Stomp");

    oss::List colours{"Colours", 1, {"Pedal", "Black", "Paper"}, 1};
    oss::List strip{"Chain Strip", 2, {"Off", "Bars", "Icons"}, 1};
    oss::Switch number{"Preset Number", 3, true};
    oss::Switch bright{"Bright Footswitches", 4, true};

    void theme(oss::Theme &t)
    {
        if (colours == 1) t = oss::make_theme(false, 0x000000, 0x16181C, 0x2A2E36, 0xFFC53D, 0xFFFFFF, 0xA0A6B0, 0x4C525C, 0x1C1F24);
        if (colours == 2) t = oss::make_theme(true, 0xF7F7EF, 0xEBE6DA, 0xD8D1C0, 0xC2410C, 0x111111, 0x55524A, 0x9A9588, 0xD2CBBB, 0x14693A, 0x8A4B08, 0xB8123F);
    }

    int at_preset = 0, at_scene = 0, at_strip = 0;
    void layout(oss::Layout &l, const oss_home &h)
    {
        l.stop(OSS_A_NEXT_STOP, OSS_A_MENU);
        at_preset = l.stop(OSS_A_NEXT_STOP, OSS_A_PRESETS);
        at_scene = h.flags & OSS_H_SCENES ? l.stop(OSS_A_SCENE, OSS_A_TURN) : -1;
        at_strip = strip && h.nblocks ? l.stop(OSS_A_NEXT_STOP, OSS_A_CHAIN) : -1;
        l.rows(5);
    }

    /* ---- Home */
    void foot(oss::Canvas &g, oss::Box b, const oss_foot &f, const char *mode)
    {
        const bool lit = bright && oss::vivid(f.led);
        const oss::Color c = lit ? f.led : g.t.panel, ink = lit ? oss::ink_on(c) : g.t.text;
        g.round(b, 10, c);
        oss::Box in = b.inset(10, 6);
        if (!lit) g.round(in.cut_left(4, 8).inset(0, 2), 2, f.led);
        g.text(in.cut_top(11, 3), f.state[0] ? f.state : mode, oss::Small, lit ? ink : g.t.dim);
        g.fit(in, f.label, oss::Title, ink, oss::Left, 2);
    }
    void chain_strip(oss::Canvas &g, oss::Box b, const oss_home &h)
    {
        const int n = h.nblocks, of = n > 8 ? n : 8;
        for (int i = 0; i < n; i++) {
            const oss_block &k = h.blocks[i];
            const bool on = k.flags & OSS_B_ON;
            const oss::Box c = b.col(i, of, 4);
            if (strip == 1) g.round(c, 3, on ? k.color : g.t.track);
            else { g.round(c, 6, on ? g.tint(k.color) : g.t.panel); g.icon(c.middle(18, 18), k.icon, on ? g.on_card(k.color) : g.t.off); }
        }
    }
    void home(oss::Canvas &g, const oss_home &h)
    {
        oss::Box all = oss::SCREEN.inset(8, 6);
        char v[8];

        if (h.flags & OSS_H_BAR) {
            const oss::Box bar = all.cut_bottom(54, 8);
            for (int i = 0; i < 2; i++) foot(g, bar.col(i, 2, 8), h.fs[i], h.fs_mode[i]);
        }
        if (strip && h.nblocks) {
            const oss::Box row = all.cut_bottom(strip == 1 ? 7 : 26, 8);
            if (h.stop == at_strip) g.frame(row.inset(-4), 9, 2, g.t.accent, g.t.bg);
            chain_strip(g, row, h);
        }
        if (h.flags & OSS_H_SCENES) {                       /* the scene: its name, and which of the four */
            const oss::Box row = all.cut_bottom(18, 10);
            const bool at = h.stop == at_scene, on = at && h.flags & OSS_H_STOP_ON;   /* (on: turning goes through them) */
            const oss::Box r = row.inset(-6, -4);
            if (on) g.round(r, 7, g.t.accent); else if (at) g.frame(r, 7, 2, g.t.accent, g.t.bg);
            const oss::Color c = on ? oss::ink_on(g.t.accent) : g.t.text;
            g.text(row, h.scenes[h.scene & 3], oss::Title, c);
            for (int i = 0; i < 4; i++) g.round(oss::Box{row.right() - 92, row.y + 6, 92, 6}.col(i, 4, 6), 3, i == h.scene ? c : on ? oss::mix(g.t.accent, c, 70) : g.t.track);
        }

        oss::Box top = all.cut_top(24, 8);
        if (g.head.flags & OSS_F_MENU_ICON) g.menu_button(top.cut_left(28, 10).middle(28, 24));
        top.cut_right(g.status(top, g.t.dim), 8);
        if (number && h.preset) {
            g.number(v, h.preset, 2);
            g.text(top.cut_left(g.width(v, oss::Title), 10), v, oss::Title, g.t.accent);
        }
        if (h.loop) g.text(top, h.loop == 1 ? "Recording" : h.loop == 3 ? "Overdub" : h.loop == 5 ? "Looper Ready" : "Loop", oss::Body, h.loop == 1 ? g.t.bad : g.t.good);
        else g.text(top, h.flags & OSS_H_PENDING ? "Press to Load" : h.flags & OSS_H_EDITED ? "Edited" : "", oss::Body, g.t.warn);
        if (h.loop && h.loop_pos) g.bar(all.cut_bottom(5, 4), h.loop_pos * 100 / 64, 0, g.t.good);
        if (h.stop == at_preset) g.frame(all.inset(-6, -3), 10, 2, g.t.accent, g.t.bg);
        g.fit(all, h.name, oss::Huge, h.flags & OSS_H_PENDING ? g.t.accent : g.t.text, oss::Left, 2);
    }

    /* ---- the chain: a map of it, and the selected block in large */
    void cell(oss::Canvas &g, oss::Box b, const oss_block *k, bool sel)
    {
        b = b.w > 34 ? b.middle(34, b.h) : b;
        const bool on = k && k->flags & OSS_B_ON;
        g.round(b, 6, sel ? k ? k->color : g.t.accent : on ? g.tint(k->color) : g.t.panel);
        const oss::Color c = sel ? oss::ink_on(k ? k->color : g.t.accent) : on ? g.on_card(k->color) : g.t.off;
        const int s = b.w - 4 < 18 ? b.w - 4 : 18;
        if (k) g.icon(b.middle(s, s), k->icon, c);
        else { g.fill(b.middle(10, 2), c); g.fill(b.middle(2, 10), c); }
    }
    /* one row of the map: the blocks of a lane (before or after the Split), with a "+" before or after them */
    void lane(oss::Canvas &g, oss::Box b, const oss_home &h, int which, bool post, int cells, bool first, bool last, int f_first, int f_last)
    {
        int at = 0;
        if (first) cell(g, b.col(at++, cells, 3), nullptr, h.chain_focus == f_first);
        for (int i = 0; i < h.nblocks; i++)
            if (h.blocks[i].lane == which && !(h.blocks[i].flags & OSS_B_POST) == !post)
                cell(g, b.col(at++, cells, 3), &h.blocks[i], h.chain_focus == OSS_C_BLOCK && h.block == i);
        if (last) cell(g, b.col(at++, cells, 3), nullptr, h.chain_focus == f_last);
    }
    void chain(oss::Canvas &g, const oss_home &h)
    {
        oss::Box all = oss::SCREEN.inset(8, 6);
        oss::Box top = all.cut_top(24, 10);
        char v[8];
        g.nav(top, 28, 7, h.flags & OSS_H_PERF);
        top.cut_right(g.status(top, g.t.dim), 8);
        g.number(v, h.preset, 2);
        const bool on_preset = h.chain_focus == OSS_C_PRESET || h.chain_focus == OSS_C_PRESET_PAGE;
        g.text(top.cut_left(g.width(v, oss::Body), 8), v, oss::Body, g.t.accent);
        g.text(top, h.name, oss::Body, on_preset ? g.t.accent : g.t.dim);

        /* the map */
        const bool split = h.flags & OSS_H_SPLIT;
        int n[4] = {0, 0, 0, 0};                            /* before the Split, A, B, after it */
        for (int i = 0; i < h.nblocks; i++) n[h.blocks[i].lane ? h.blocks[i].lane : h.blocks[i].flags & OSS_B_POST ? 3 : 0]++;
        const bool af = h.flags & OSS_H_ADD_FIRST, al = h.flags & OSS_H_ADD_LAST, aa = h.flags & OSS_H_ADD_A, ab = h.flags & OSS_H_ADD_B;
        oss::Box map = all.cut_bottom(split ? 58 : 34);
        if (split) {
            const int pre = n[0] + af, a = n[1] + aa, b = n[2] + ab, mid = a > b ? a : b, post = n[3] + al, cols = pre + 1 + mid + post;
            const int w = map.w / (cols > 9 ? cols : 9);
            lane(g, {map.x, map.y + 14, w * pre - 3, 28}, h, 0, false, pre, af, false, OSS_C_ADD_FIRST, -1);
            const oss::Box s{map.x + w * pre, map.y + 14, w - 3, 28};
            cell(g, s, &h.split, h.chain_focus == OSS_C_SPLIT);
            lane(g, {s.x + w, map.y, w * mid - 3, 28}, h, 1, false, mid, false, aa, -1, OSS_C_ADD_A);
            lane(g, {s.x + w, map.y + 30, w * mid - 3, 28}, h, 2, false, mid, false, ab, -1, OSS_C_ADD_B);
            lane(g, {s.x + w * (mid + 1), map.y + 14, w * post - 3, 28}, h, 0, true, post, false, al, -1, OSS_C_ADD_LAST);
        } else {
            const int c = h.nblocks + af + al;
            lane(g, map, h, 0, false, c > 8 ? c : 8, af, al, OSS_C_ADD_FIRST, OSS_C_ADD_LAST);
        }
        all.cut_bottom(8);

        /* what is selected */
        const oss_block *k = h.chain_focus == OSS_C_SPLIT ? &h.split : h.chain_focus == OSS_C_BLOCK && h.block >= 0 ? &h.blocks[h.block % OSS_MAX_BLOCKS] : nullptr;
        if (k) {
            const bool on = k->flags & OSS_B_ON;
            const bool none = k->flags & OSS_B_EMPTY;
            const char *s = h.flags & OSS_H_MOVING ? "Moving" : on ? "On" : none ? "" : "Off";
            oss::Box line = all.cut_top(40, 8);
            const int w = g.width(s, oss::Title);
            if (s[0]) g.text(line.cut_right(w, 10), s, oss::Title, h.flags & OSS_H_MOVING ? g.t.accent : on ? g.on_card(k->color) : g.t.dim, oss::Right);
            g.fit(line, k->name, oss::Huge, on ? g.on_card(k->color) : g.t.dim);
            g.percent(v, k->dsp);
            if (v[0]) {                                     /* its share of the DSP */
                oss::Box d = all.cut_bottom(16, 4);
                g.text(d.cut_left(g.width("DSP", oss::Body), 6), "DSP", oss::Body, g.t.dim);
                g.text(d, v, oss::Body, g.t.text);
            }
            g.fit(all, k->model, oss::Big, on ? g.t.text : g.t.dim, oss::Left, 2);
            return;
        }
        const int f = h.chain_focus;
        const char *what = f == OSS_C_PRESET ? h.name : f == OSS_C_PRESET_PAGE ? "Preset" : f == OSS_C_MENU ? "Menu" : f == OSS_C_BACK ? "Back"
                         : f == OSS_C_SCENE || f == OSS_C_SCENE_PICK ? h.scenes[h.scene & 3] : "Add a Block";
        const char *kind = f == OSS_C_PRESET ? "Preset" : f == OSS_C_SCENE || f == OSS_C_SCENE_PICK ? "Scene" : "";
        if (kind[0]) g.text(all.cut_top(16, 6), kind, oss::Body, g.t.dim);
        g.fit(all, what, oss::Huge, g.t.accent, oss::Left, 2);
    }

    /* ---- the presets and the pickers: five large rows */
    void big_rows(oss::Canvas &g, const oss_page &p)
    {
        oss::Box all = oss::SCREEN.inset(8, 6);
        oss::Box top = all.cut_top(24, 6);
        g.nav(top, 28, 7);
        g.text(top, p.title, oss::Title, g.t.text);
        g.scrollbar(all.cut_right(5, 6), p.top_row, p.nrows, p.rows);
        for (int i = 0; i < p.nrows; i++) {
            const oss_row &r = p.row[i];
            const oss::Box b = all.row(i, 5, 4);
            const bool sel = r.flags & OSS_R_SEL;
            if (sel) g.round(b, 8, g.t.accent);
            const oss::Color ink = sel ? oss::ink_on(g.t.accent) : r.flags & OSS_R_DIM ? g.t.off : r.flags & OSS_R_CURRENT ? g.t.accent : g.t.text;
            oss::Box in = b.inset(8, 0);
            if (r.num[0]) g.text(in.cut_left(38, 4), r.num, oss::Title, sel ? ink : g.t.dim);
            if (r.value[0]) g.text(in.cut_right(g.width(r.value, oss::Body), 8), r.value, oss::Body, sel ? ink : r.flags & OSS_R_WARN ? g.t.warn : g.t.dim);
            g.fit(in, r.key, oss::Title, ink, oss::Left, 2);
        }
    }
    void presets(oss::Canvas &g, const oss_page &p) { big_rows(g, p); }
    void pick(oss::Canvas &g, const oss_page &p) { big_rows(g, p); }

    /* ---- the tuner: the whole screen says when it is right */
    void tuner(oss::Canvas &g, const oss_tuner &u)
    {
        const bool note = u.flags & 1u, live = u.flags & 2u;
        const int off = u.cents < 0 ? -u.cents : u.cents;
        const bool good = live && off <= 2;
        const oss::Color bg = good ? g.t.good : g.t.bg, ink = good ? oss::ink_on(bg) : live ? g.t.text : g.t.off, dim = good ? ink : g.t.dim;
        char v[8];
        g.fill(oss::SCREEN, bg);
        oss::Box all = oss::SCREEN.inset(12, 10), foot = all.cut_bottom(18, 14);
        g.number(v, u.a4_hz);
        g.text(foot.cut_left(g.width("A4 = ", oss::Body)), "A4 = ", oss::Body, dim);
        g.text(foot, v, oss::Body, dim);
        g.text(foot, u.flags & 4u ? "Muted" : "", oss::Body, dim, oss::Right);

        const oss::Box bar = all.cut_bottom(26, 12);        /* how far off: from the middle */
        g.round(bar, 6, good ? oss::mix(bg, ink, 40) : g.t.track);
        const int mid = bar.x + bar.w / 2, w = bar.w / 2 * off / 50;
        if (note && w > 2) g.round({u.cents < 0 ? mid - w : mid, bar.y, w, bar.h}, 6, good ? ink : live ? off > 15 ? g.t.bad : g.t.warn : g.t.off);
        g.fill({mid - 1, bar.y - 5, 3, bar.h + 10}, ink);

        if (!note) { g.text(all, "Play a String", oss::Big, g.t.dim, oss::Middle); return; }
        const char l[2] = {u.note[0], 0};
        g.text(all, l, oss::Note, ink, oss::Middle);
        if (u.note[1]) g.text({all.x + all.w / 2 + g.width(l, oss::Note) / 2 + 6, all.y, 60, 50}, "#", oss::Huge, ink);
        if (off > 2) g.triangle(u.cents < 0 ? oss::Box{all.x + 14, all.y + all.h / 2 - 22, 30, 44} : oss::Box{all.right() - 44, all.y + all.h / 2 - 22, 30, 44},
                                live ? g.t.accent : g.t.off, u.cents > 0);
    }
};
OS_SHELL(Stage)
