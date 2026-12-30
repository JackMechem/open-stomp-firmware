/* Dashboard: an example shell. Everything at a glance, small and in its place: the whole chain with models and levels on Home,
 * eight controls on a page, ten rows on a list. It draws every screen.
 *   tools/osshell.py preview firmware/sdk/shell/shells/dashboard.h */
#pragma once
#include "oss/shell.h"

struct Dashboard : oss::Shell<Dashboard> {
    static constexpr oss::Info info = oss::Info{"Dashboard"}.id("open-stomp.dashboard").version(2).author("Open Stomp");

    oss::List colours{"Colours", 1, {"Pedal", "Graphite", "Daylight"}, 0};
    oss::Switch levels{"Block Levels", 2, true};
    oss::Switch tempo{"Tempo", 3, true};
    oss::Number corners{"Corners", 4, 0, 10, 5, "px"};

    void theme(oss::Theme &t)
    {
        if (colours == 1) t = oss::make_theme(false, 0x15171A, 0x24282D, 0x363C44, 0x5AD1C0, 0xF0F2F4, 0x9BA3AD, 0x565E68, 0x101214);
        if (colours == 2) t = oss::make_theme(true, 0xE9EDF1, 0xFFFFFF, 0xD3DCE6, 0x0B6E8F, 0x14202B, 0x4E5D6B, 0x8996A3, 0xCBD4DD, 0x14693A, 0x8A4B08, 0xB8123F);
    }

    int at_preset = 0, at_scene = 0, at_chain = 0, at_block[OSS_MAX_BLOCKS] = {};
    void layout(oss::Layout &l, const oss_home &h)          /* in the order they are on the screen */
    {
        l.stop(OSS_A_NEXT_STOP, OSS_A_MENU);
        at_preset = l.stop(OSS_A_NEXT_STOP, OSS_A_PRESETS);
        for (int p = 0; p < 4; p++)                         /* (as tiles() places them) */
            for (int i = 0; i < h.nblocks; i++)
                if (part(h.blocks[i]) == p) at_block[i] = l.stop(OSS_A_NEXT_STOP, OSS_A_BLOCK_1 + i);
        at_chain = l.stop(OSS_A_NEXT_STOP, OSS_A_CHAIN);
        at_scene = h.flags & OSS_H_SCENES ? l.stop(OSS_A_SCENE, OSS_A_TURN) : -1;
        l.rows(10);
        l.params(8);
    }

    static constexpr int GAP = 5;
    static int part(const oss_block &k) { return k.lane ? k.lane : k.flags & OSS_B_POST ? 3 : 0; }   /* before a Split, its A, B, after it */
    void card(oss::Canvas &g, oss::Box b, oss::Color c) { g.round(b, corners, c); }

    /* ---- Home and the chain share the top line and the tiles */
    oss::Box top(oss::Canvas &g, oss::Box &all, const oss_home &h, bool chain, bool on_name)
    {
        oss::Box b = all.cut_top(22, GAP);
        char v[8];
        if (chain) g.nav(b, 24, GAP, h.flags & OSS_H_PERF); else if (g.head.flags & OSS_F_MENU_ICON) g.menu_button(b.cut_left(24, GAP));
        if (h.preset) {
            g.number(v, h.preset, 2);
            const oss::Box n = b.cut_left(g.width(v, oss::Body) + 12, 7);
            card(g, n, g.t.accent);
            g.text(n, v, oss::Body, oss::ink_on(g.t.accent), oss::Middle);
        }
        b.cut_right(g.status(b, g.t.dim), 6);
        if (tempo && !chain && !g.head.exp[0]) {
            g.number(v, g.head.bpm);
            g.text(b.cut_right(g.width("BPM", oss::Small), 4), "BPM", oss::Small, g.t.dim);
            g.text(b.cut_right(g.width(v, oss::Small), 8), v, oss::Small, g.t.text);
        }
        if (h.flags & (OSS_H_EDITED | OSS_H_PENDING)) g.disc((float)b.right() - 6.0f, b.cy(), 4.0f, g.t.warn), b.cut_right(14);
        if (on_name) g.frame({b.x - 4, b.y, b.w + 8, b.h}, corners < 6 ? corners : 6, 2, g.t.accent, g.t.bg);
        g.fit(b, h.name, oss::Title, on_name || h.flags & OSS_H_PENDING ? g.t.accent : g.t.text);
        return b;
    }
    void tile(oss::Canvas &g, oss::Box b, const oss_block &k, bool sel)
    {
        const bool on = k.flags & OSS_B_ON;
        const oss::Color c = on ? g.on_card(k.color) : g.t.off;
        card(g, b, sel ? g.t.accent : on ? g.tint(k.color) : g.t.panel);
        const oss::Color ink = sel ? oss::ink_on(g.t.accent) : on ? g.t.text : g.t.dim, ic = sel ? ink : c;
        if (k.lane) {                                       /* which side of the Split */
            const oss::Box l{b.right() - 15, b.y + 3, 12, 12};
            g.text(l, k.lane == 1 ? "A" : "B", oss::Small, ic, oss::Middle);
        }
        if (levels && b.h > 24) { const oss::Box m = b.inset(5, 4).cut_bottom(3); if (on && !sel) g.meter(m, k.out); b.h -= 4; }
        oss::Box in = b.inset(4, 3);
        if (in.h >= 30) {                                   /* the icon and the name, the model under them */
            oss::Box l = in.cut_top(16, 1);
            if (k.lane) l.w -= 13;
            if (!k.lane || g.width(k.id, oss::Small) <= l.w - 19) g.icon(l.cut_left(16, 3), k.icon, ic);
            char v[8];
            g.percent(v, k.dsp);                            /* its share of the DSP, if there is room */
            if (v[0] && g.width(k.id, oss::Small) + g.width(v, oss::Small) + 4 <= l.w) g.text(l.cut_right(g.width(v, oss::Small), 4), v, oss::Small, sel ? ink : g.t.dim);
            g.text(l, g.width(k.name, oss::Small) <= l.w ? k.name : k.id, oss::Small, ic);
            g.fit(in, k.model, oss::Small, ink, oss::Left, 2);
        } else {
            if (k.lane) in.w -= 12;
            g.text(in, k.model, oss::Small, ink);
        }
    }
    void tiles(oss::Canvas &g, oss::Box b, const oss_home &h, bool chain)
    {
        const bool split = chain && h.flags & OSS_H_SPLIT;
        const int f = chain ? h.chain_focus : -1;
        const bool af = chain && h.flags & OSS_H_ADD_FIRST, al = chain && h.flags & OSS_H_ADD_LAST;
        const int n = h.nblocks + af + al + split + (split && h.flags & OSS_H_ADD_A) + (split && h.flags & OSS_H_ADD_B);
        const int rows = n > 8 ? (n + 3) / 4 : 2;
        int at = 0;
        auto plus = [&](int what, const char *lane) {
            const oss::Box p = b.cell(at++, 4, rows, GAP);
            const bool sel = f == what;
            card(g, p, sel ? g.t.accent : g.t.track);
            const oss::Color c = sel ? oss::ink_on(g.t.accent) : g.t.dim;
            g.fill(p.middle(12, 2), c); g.fill(p.middle(2, 12), c);
            if (lane[0]) g.text({p.right() - 15, p.y + 3, 12, 12}, lane, oss::Small, c, oss::Middle);
        };
        auto lane = [&](int which, bool post) {
            for (int i = 0; i < h.nblocks; i++)
                if (h.blocks[i].lane == which && !(h.blocks[i].flags & OSS_B_POST) == !post)
                    tile(g, b.cell(at++, 4, rows, GAP), h.blocks[i], chain ? f == OSS_C_BLOCK && h.block == i : h.stop == at_block[i]);
        };
        if (af) plus(OSS_C_ADD_FIRST, "");
        lane(0, false);
        if (split) tile(g, b.cell(at++, 4, rows, GAP), h.split, f == OSS_C_SPLIT);
        lane(1, false);
        if (split && h.flags & OSS_H_ADD_A) plus(OSS_C_ADD_A, "A");
        lane(2, false);
        if (split && h.flags & OSS_H_ADD_B) plus(OSS_C_ADD_B, "B");
        lane(0, true);
        if (al) plus(OSS_C_ADD_LAST, "");
        if (!n) g.text(b, "No Blocks", oss::Body, g.t.dim, oss::Middle);
    }
    void scenes(oss::Canvas &g, oss::Box b, const oss_home &h, bool at, bool sel)   /* at: the knob is on them; sel: turning it goes through them */
    {
        if (at && !sel) g.frame(b, corners, 2, g.t.accent, g.t.panel); else card(g, b, g.t.panel);
        for (int i = 0; i < 4; i++) {
            const oss::Box s = b.col(i, 4);
            const bool on = i == h.scene;
            if (on) card(g, s.inset(2), sel ? g.t.accent : g.t.sel);
            g.fit(s.inset(5, 0), h.scenes[i], oss::Small, on ? sel ? oss::ink_on(g.t.accent) : g.t.text : g.t.dim, oss::Middle);
        }
    }
    void home(oss::Canvas &g, const oss_home &h)
    {
        oss::Box all = oss::SCREEN.inset(6);
        top(g, all, h, false, h.stop == at_preset);
        if (h.flags & OSS_H_BAR) {
            const oss::Box bar = all.cut_bottom(37, GAP);
            for (int i = 0; i < 2; i++) {
                const oss::Box b = bar.col(i, 2, GAP);
                card(g, b, g.t.panel);
                oss::Box in = b.inset(7, 4);
                g.round(in.cut_left(4, 7), 2, h.fs[i].led);
                g.text(in.cut_top(10, 4), h.fs[i].state[0] ? h.fs[i].state : h.fs_mode[i], oss::Small, g.t.dim);
                g.fit(in, h.fs[i].label, oss::Body, g.t.text);
            }
        }
        if (h.loop) g.bar(all.cut_bottom(4, GAP), h.loop_pos * 100 / 64, 0, h.loop == 1 ? g.t.bad : g.t.good);
        if (h.flags & OSS_H_SCENES) scenes(g, all.cut_bottom(22, GAP), h, h.stop == at_scene, h.stop == at_scene && h.flags & OSS_H_STOP_ON);
        if (h.flags & OSS_H_METERS) {                       /* what goes out, down the right side */
            g.meter(all.cut_right(6, GAP), h.out);
        }
        if (h.stop == at_chain) g.frame(all.inset(-4), corners + 4, 2, g.t.accent, g.t.bg);   /* all of it: the chain's own screen */
        tiles(g, all, h, false);
    }
    void chain(oss::Canvas &g, const oss_home &h)
    {
        oss::Box all = oss::SCREEN.inset(6);
        const int f = h.chain_focus;
        top(g, all, h, true, f == OSS_C_PRESET || f == OSS_C_PRESET_PAGE);
        oss::Box line = all.cut_bottom(28, GAP);            /* what is selected, written out */
        const oss_block *k = f == OSS_C_SPLIT ? &h.split : f == OSS_C_BLOCK && h.block >= 0 ? &h.blocks[h.block % OSS_MAX_BLOCKS] : nullptr;
        card(g, line, g.t.panel);
        oss::Box in = line.inset(9, 0);
        if (k) {
            const bool on = k->flags & OSS_B_ON;
            const char *s = h.flags & OSS_H_MOVING ? "Moving" : on ? "On" : k->flags & OSS_B_EMPTY ? "" : "Off";
            g.text(in.cut_right(g.width(s, oss::Body), 8), s, oss::Body, h.flags & OSS_H_MOVING ? g.t.accent : on ? g.t.good : g.t.dim);
            char v[8];
            g.percent(v, k->dsp);
            if (v[0]) g.text(in.cut_right(g.width(v, oss::Small), 8), v, oss::Small, g.t.dim);
            g.text(in.cut_left(g.width(k->name, oss::Body), 9), k->name, oss::Body, g.on_card(k->color));
            g.fit(in, k->model, oss::Body, g.t.text);
        } else
            g.text(in, f == OSS_C_PRESET ? "Turn for Another Preset" : f == OSS_C_PRESET_PAGE ? "The Preset's Settings" : f == OSS_C_MENU ? "Menu"
                       : f == OSS_C_BACK ? "Back" : f == OSS_C_SCENE || f == OSS_C_SCENE_PICK ? "Scene" : "Add a Block", oss::Body, g.t.text);
        if (h.flags & OSS_H_SCENES) scenes(g, all.cut_bottom(22, GAP), h, f == OSS_C_SCENE || f == OSS_C_SCENE_PICK, f == OSS_C_SCENE_PICK);
        tiles(g, all, h, true);
    }

    /* ---- pages */
    void page_top(oss::Canvas &g, oss::Box &all, const oss_page &p, oss::Color c)
    {
        oss::Box b = all.cut_top(22, GAP);
        g.nav(b);
        g.round(b.cut_left(5, 7), 2, c);
        if (p.flags & OSS_G_HAS_ON) {
            const bool on = p.flags & OSS_G_ON, sel = p.flags & OSS_G_ON_SEL;
            const oss::Box s = b.cut_right(38, 8);
            card(g, s, sel ? g.t.accent : on ? g.tint(c) : g.t.panel);
            g.text(s, on ? "On" : "Off", oss::Body, sel ? oss::ink_on(g.t.accent) : on ? c : g.t.dim, oss::Middle);
        }
        if (p.pages[0]) g.text(b.cut_right(g.width(p.pages, oss::Small), 10), p.pages, oss::Small, g.t.dim);
        if (p.preset[0]) g.text(b.cut_right(g.width(p.preset, oss::Small), 10), p.preset, oss::Small, g.t.dim);
        if (p.flags & OSS_G_METERS) {
            const oss::Box m = b.cut_right(70, 10);
            g.meter({m.x, m.y + 5, m.w, 4}, p.in); g.meter({m.x, m.y + 13, m.w, 4}, p.out);
        }
        char v[8];
        g.percent(v, p.dsp);
        if (v[0]) g.text(b.cut_right(g.width(v, oss::Small), 10), v, oss::Small, g.t.dim);
        g.fit(b, p.title, oss::Title, g.t.text);
    }
    void hint(oss::Canvas &g, oss::Box &all, const char *s, bool two)
    {
        if (g.width(s, oss::Small) <= all.w || !two) g.text(all.cut_bottom(14, GAP), s, oss::Small, g.t.dim);
        else g.para(all.cut_bottom(29, GAP), s, oss::Small, g.t.dim);
    }
    void param(oss::Canvas &g, oss::Box b, const oss_param &q, oss::Color c)
    {
        const bool sel = q.flags & OSS_P_SEL, edit = q.flags & OSS_P_EDIT;
        const oss::Color bg = edit ? g.t.accent : sel ? g.t.sel : g.t.panel;
        const oss::Color ink = edit ? oss::ink_on(bg) : q.flags & OSS_P_REMOVE ? oss::readable(g.t.bad, bg) : g.t.text;
        card(g, b, bg);
        if (sel && !edit) g.round({b.x + 3, b.y + 3, 3, b.h - 6}, 1, g.t.accent);
        oss::Box in = b.inset(10, 0);
        g.fit(in.cut_left(112, 6), q.label, oss::Small, edit ? ink : sel ? g.t.text : g.t.dim);
        const bool bar = q.flags & (OSS_P_BAR | OSS_P_METER) && g.width(q.value, oss::Small) <= 76;   /* (else the value alone) */
        const oss::Box v = bar ? in.cut_right(76, 8) : in;
        g.fit(v, q.value, b.h > 19 ? oss::Body : oss::Small, ink, oss::Right);
        if (!bar) return;
        if (q.flags & OSS_P_METER) { g.bar({in.x, b.y + b.h / 2 - 6, in.w, 5}, q.pct, q.pct0, edit ? ink : c); g.meter({in.x, b.y + b.h / 2 + 2, in.w, 4}, q.meter); }
        else g.bar({in.x, b.y + b.h / 2 - 3, in.w, 6}, q.pct, q.pct0, edit ? ink : c);
    }
    void panel(oss::Canvas &g, oss::Box b, const oss_page &p, oss::Color c)
    {
        card(g, b, g.t.panel);
        oss::Box in = b.inset(9, 7);
        char v[12];
        if (p.panel == OSS_PANEL_CAB) {                     /* what the cuts leave */
            const int lo = p.cut_x[0] < 0 ? 0 : p.cut_x[0], hi = p.cut_x[1] < 0 ? OSS_FREQ : p.cut_x[1];
            oss::Box t = in.cut_bottom(14, 5);
            const int a = in.w * lo / OSS_FREQ, e = in.w * hi / OSS_FREQ;
            g.round(in, 4, g.t.track);
            g.round({in.x + a, in.y, e - a, in.h}, 4, g.tint(c));
            if (lo) g.fill({in.x + a, in.y, 2, in.h}, c);
            if (hi < OSS_FREQ) g.fill({in.x + e - 2, in.y, 2, in.h}, c);
            g.text(t, p.cut_x[0] < 0 ? "No Low Cut" : p.cut[0], oss::Small, g.t.text);
            g.text(t, p.cut_x[1] < 0 ? "No High Cut" : p.cut[1], oss::Small, g.t.text, oss::Right);
        } else if (p.panel == OSS_PANEL_LOOPER) {
            static const char *const st[] = {"Empty", "Recording", "Playing", "Overdub", "Stopped", "Waiting"};
            oss::Box t = in.cut_top(14, 5);
            const oss::Color s = p.lp_state == 1 || p.lp_state == 3 ? g.t.bad : p.lp_state == 2 ? g.t.good : g.t.dim;
            g.text(t, st[p.lp_state < 6 ? p.lp_state : 0], oss::Small, s);
            seconds(g, v, p.lp_state ? p.lp_tenths : p.lp_max);
            g.text(t, v, oss::Small, g.t.text, oss::Right);
            const int n = p.lp_peaks ? p.lp_peaks : 1, bars = in.w / 4;
            const int at = p.lp_state ? bars * p.lp_pos / 255 : 0;
            for (int i = 0; i < bars; i++) {
                const int h = p.lp_peaks ? 2 + (in.h - 2) * p.peaks[i * n / bars % OSS_PEAKS] / 255 : 2;
                g.fill({in.x + 4 * i, in.y + (in.h - h) / 2, 3, h}, i < at ? c : g.t.off);
            }
        } else if (p.panel == OSS_PANEL_DRUMS) {
            const bool run = p.flags & OSS_G_DRUMS;
            g.text(in.cut_top(16, 6), p.dr_name, oss::Body, g.t.text);
            const int n = p.dr_beats ? p.dr_beats : 4;
            for (int i = 0; i < n; i++) card(g, in.col(i, n, 5), run && i == p.dr_beat ? c : g.t.track);
        } else if (p.panel == OSS_PANEL_MIXER) {
            static const char *const nm[] = {"Output", "USB"};
            for (int i = 0; i < 2; i++) {
                oss::Box r = in.row(i, 2, 4);
                g.text(r.cut_left(48), nm[i], oss::Small, g.t.dim);
                g.meter(r.middle(r.w, 8), p.mix[i]);
            }
        }
    }
    static void seconds(oss::Canvas &g, char *v, int tenths)   /* "7.4 s" */
    {
        g.number(v, tenths / 10);
        while (*v) v++;
        *v++ = '.'; *v++ = (char)('0' + tenths % 10); *v++ = ' '; *v++ = 's'; *v = 0;
    }
    void page(oss::Canvas &g, const oss_page &p)
    {
        oss::Box all = oss::SCREEN.inset(6);
        const oss::Color c = g.on_card(p.color);
        page_top(g, all, p, c);
        hint(g, all, p.hint, true);
        if (p.flags & OSS_G_MODEL) {
            const bool sel = p.flags & OSS_G_MODEL_SEL;
            const oss::Box b = all.cut_top(26, GAP);
            card(g, b, sel ? g.t.accent : g.tint(c));
            oss::Box in = b.inset(10, 0);
            g.text(in.cut_left(44, 6), p.model_label, oss::Small, sel ? oss::ink_on(g.t.accent) : c);
            g.fit(in, p.model, oss::Body, sel ? oss::ink_on(g.t.accent) : g.t.text);
        }
        if (p.panel && p.panel != OSS_PANEL_MIXER) panel(g, all.cut_top(p.flags & OSS_G_MODEL ? 58 : 74, GAP), p, c);
        else if (p.panel) panel(g, all.cut_top(44, GAP), p, c);
        const int rows = p.nparams > 4 ? p.nparams : 4;
        for (int i = 0; i < p.nparams; i++) param(g, all.row(i, rows, 3), p.params[i], c);
    }

    /* ---- an EQ */
    void eq(oss::Canvas &g, const oss_page &p)
    {
        oss::Box all = oss::SCREEN.inset(6);
        const oss::Color c = g.on_card(p.color);
        page_top(g, all, p, c);
        if (p.nhdr) {                                       /* Type, Preset, Level */
            const oss::Box row = all.cut_top(37, GAP);
            for (int i = 0; i < p.nhdr; i++) small_param(g, row.col(i, p.nhdr, GAP), p.hdr[i]);
        }
        if (p.nparams) {
            const oss::Box row = all.cut_bottom(37, GAP);
            for (int i = 0; i < p.nparams; i++) small_param(g, row.col(i, p.nparams, GAP), p.params[i]);
        }
        oss::Box b = all;
        card(g, b, g.t.panel);
        b = b.inset(8, 6);
        const int n = p.eq_n < OSS_EQ_BANDS ? p.eq_n : OSS_EQ_BANDS;
        const oss::Box tags = b.cut_bottom(12, 5);
        const int band = p.flags & OSS_G_EQ_IN ? p.eq_band : -1;
        if (p.flags & OSS_G_EQ_GRAPHIC) {
            const oss::Box vals = b.cut_top(12, 4);
            for (int i = 0; i < n; i++) {
                const oss::Box s = b.col(i, n, 4), t = s.middle(8, s.h);
                const int mid = t.y + t.h / 2, y = t.bottom() - t.h * p.eq_pct[i] / 100;
                const bool sel = i == band;
                g.round(t, 4, g.t.track);
                if (y < mid) g.round({t.x, y, t.w, mid - y + 1}, 3, sel ? g.t.accent : c);
                else g.round({t.x, mid, t.w, y - mid + 1}, 3, sel ? g.t.accent : c);
                g.fill({s.x + s.w / 2 - 8, mid, 16, 1}, g.t.off);
                g.text(vals.col(i, n), p.eq_val[i], oss::Small, sel ? g.t.accent : g.t.dim, oss::Middle);
                g.text(tags.col(i, n), p.eq_tag[i], oss::Small, sel ? g.t.accent : g.t.dim, oss::Middle);
            }
            return;
        }
        int16_t y[OSS_EQ_PTS];
        const int mid = b.y + b.h / 2;
        for (int i = 0; i < OSS_EQ_PTS; i++) y[i] = (int16_t)(mid - p.eq_db[i] * (b.h / 2) / 150);
        g.fill({b.x, mid, b.w, 1}, g.t.track);
        g.curve(b.x, y, b.w / 2 < OSS_EQ_PTS ? b.w / 2 : OSS_EQ_PTS, 2, 2.0f, p.flags & OSS_G_ON ? c : g.t.off, b, true, b.bottom(), p.flags & OSS_G_ON ? g.tint(c) : g.t.track);
        for (int i = 0; i < n; i++) {
            const int x = b.x + b.w * p.eq_x[i] / OSS_FREQ, k = p.eq_x[i] * (OSS_EQ_PTS - 1) / OSS_FREQ;
            const bool sel = i == band;
            g.disc((float)x, (float)y[k], sel ? 6.0f : 4.0f, sel ? g.t.accent : g.t.text);
            if (sel) g.disc((float)x, (float)y[k], 2.5f, oss::ink_on(g.t.accent));
            g.fit(tags.col(i, n), p.eq_tag[i], oss::Small, sel ? g.t.accent : g.t.dim, oss::Middle);
        }
    }
    void small_param(oss::Canvas &g, oss::Box b, const oss_param &q)
    {
        const bool sel = q.flags & OSS_P_SEL, edit = q.flags & OSS_P_EDIT;
        const oss::Color bg = edit ? g.t.accent : sel ? g.t.sel : g.t.panel;
        card(g, b, bg);
        if (sel && !edit) g.round({b.x + 3, b.y + 4, 3, b.h - 8}, 1, g.t.accent);
        oss::Box in = b.inset(9, 4);
        g.fit(in.cut_top(10, 4), q.label, oss::Small, edit ? oss::ink_on(bg) : g.t.dim);
        g.fit(in, q.value, oss::Body, edit ? oss::ink_on(bg) : g.t.text);
    }

    /* ---- Settings, the presets, the pickers */
    void rows(oss::Canvas &g, const oss_page &p)
    {
        oss::Box all = oss::SCREEN.inset(6);
        oss::Box b = all.cut_top(20, 4);
        g.nav(b);
        char v[12];
        g.number(v, p.sel_row + 1);
        int n = 0;
        while (v[n]) n++;
        v[n++] = '/'; g.number(v + n, p.rows);
        g.text(b.cut_right(g.width(v, oss::Small), 8), v, oss::Small, g.t.dim);
        g.fit(b, p.title, oss::Title, g.t.text);
        const bool two = p.nrows <= 8;                      /* (room for a longer hint) */
        hint(g, all, p.hint, two);
        if (p.rows > p.nrows) g.scrollbar(all.cut_right(4, 5), p.top_row, p.nrows, p.rows);
        for (int i = 0; i < p.nrows; i++) {
            const oss_row &r = p.row[i];
            const oss::Box s = all.row(i, p.nrows > 8 ? 10 : 8, 1);
            const bool sel = r.flags & OSS_R_SEL, edit = r.flags & OSS_R_EDIT;
            if (r.flags & OSS_R_HEAD) {
                g.text(s.inset(8, 0), r.key, oss::Small, g.t.accent);
                continue;
            }
            const oss::Color bg = edit ? g.t.accent : sel ? g.t.sel : g.t.bg;
            if (sel) card(g, s, bg);
            const oss::Color ink = edit ? oss::ink_on(bg) : r.flags & OSS_R_DANGER ? oss::readable(g.t.bad, bg) : r.flags & OSS_R_DIM && !sel ? g.t.off
                                 : r.flags & OSS_R_CURRENT ? oss::readable(g.t.accent, bg) : g.t.text;
            oss::Box in = s.inset(8, 0);
            if (r.num[0]) g.text(in.cut_left(24, 6), r.num, oss::Small, edit ? ink : g.t.dim);
            if (r.value[0]) g.text(in.cut_right(g.width(r.value, oss::Small), 8), r.value, oss::Small, edit ? ink : r.flags & OSS_R_WARN ? g.t.warn : g.t.dim);
            g.text(in, r.key, oss::Small, ink);
        }
    }

    /* ---- typing a name */
    void name(oss::Canvas &g, const oss_page &p)
    {
        oss::Box all = oss::SCREEN.inset(6);
        oss::Box b = all.cut_top(20, 4);
        g.nav(b);
        g.text(b, "Name", oss::Title, g.t.text);
        g.text(b, p.preset, oss::Small, g.t.dim, oss::Right);
        hint(g, all, p.hint, true);
        const oss::Box grid = all.middle(all.w, 88);        /* two lines of twelve */
        for (int i = 0; i < 23; i++) {
            const oss::Box k = grid.cell(i, 12, 2, 4);
            const bool at = i == p.cursor;
            const char s[2] = {i < p.len ? p.text[i] : (char)0, 0};
            card(g, k, at ? g.t.accent : i < p.len ? g.t.panel : g.t.track);
            if (s[0]) g.text(k, s, oss::Title, at ? oss::ink_on(g.t.accent) : g.t.text, oss::Middle);
        }
    }

    /* ---- the tuner */
    void tuner(oss::Canvas &g, const oss_tuner &u)
    {
        const bool note = u.flags & 1u, live = u.flags & 2u;
        const int off = u.cents < 0 ? -u.cents : u.cents;
        const oss::Color c = !live ? g.t.off : off <= 2 ? g.t.good : off <= 15 ? g.t.warn : g.t.bad;
        oss::Box all = oss::SCREEN.inset(6);
        oss::Box b = all.cut_top(20, GAP);
        char v[12];
        g.text(b, "Tuner", oss::Title, g.t.text);
        g.text(b, u.flags & 4u ? "Muted" : "", oss::Small, g.t.dim, oss::Right);
        const oss::Box str = all.cut_bottom(26, GAP);        /* the strings */
        for (int i = 0; i < 6; i++) {
            const char s[2] = {"EADGBE"[i], 0};
            const oss::Box k = str.col(i, 6, GAP);
            const bool on = note && i == u.string;
            card(g, k, on ? c : g.t.panel);
            g.text(k, s, oss::Body, on ? oss::ink_on(c) : g.t.dim, oss::Middle);
        }
        const oss::Box scale = all.cut_bottom(46, GAP);      /* 21 steps of 5 cents */
        card(g, scale, g.t.panel);
        const oss::Box in = scale.inset(8, 6);
        const int at = note ? 10 + (u.cents + (u.cents < 0 ? -2 : 2)) / 5 : -1;
        for (int i = 0; i < 21; i++) {
            const oss::Box s = in.col(i, 21, 4);
            const int h = i == 10 ? in.h : i % 5 ? in.h / 2 : in.h * 3 / 4;
            g.round(s.middle(s.w, h), 2, i == at ? c : i == 10 ? g.t.dim : g.t.track);
        }
        const oss::Box l = all.col(0, 2, GAP), r = all.col(1, 2, GAP);
        card(g, l, g.t.panel); card(g, r, g.t.panel);
        if (!note) {
            g.text(l, "-", oss::Huge, g.t.off, oss::Middle);
            g.text(r, "Play a String", oss::Body, g.t.dim, oss::Middle);
            return;
        }
        g.text(l, u.note, oss::Huge, c, oss::Middle);
        oss::Box t = r.inset(12, 10);
        char *o = v;
        if (u.cents > 0) *o++ = '+';
        g.number(o, u.cents);
        value(g, t.row(0, 3), "Cents", v);
        g.number(v, u.hz_x10 / 10);
        for (o = v; *o;) o++;
        *o++ = '.'; *o++ = (char)('0' + u.hz_x10 % 10); *o = 0;
        value(g, t.row(1, 3), "Hz", v);
        g.number(v, u.a4_hz);
        value(g, t.row(2, 3), "A4", v);
    }
    void value(oss::Canvas &g, oss::Box b, const char *label, const char *v)
    {
        g.text(b, label, oss::Small, g.t.dim);
        g.text(b, v, oss::Title, g.t.text, oss::Right);
    }
};
OS_SHELL(Dashboard)
