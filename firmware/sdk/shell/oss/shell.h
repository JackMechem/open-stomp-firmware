/* Open Stomp shell SDK: everything. A shell is one struct:
 *
 *   #include "oss/shell.h"
 *   struct Plain : oss::Shell<Plain> {
 *       static constexpr oss::Info info = oss::Info{"Plain"}.id("jane.plain").author("Jane");
 *       oss::Switch tempo{"Tempo", 1, true};                          // a row in Settings; 1: its key, for good
 *
 *       void home(oss::Canvas &g, const oss_home &h)
 *       {
 *           g.fit({10, 60, 300, 80}, h.name, oss::Huge, g.t.text, oss::Middle, 2);
 *           if (tempo) { char v[8]; g.number(v, g.head.bpm); g.text({10, 200, 300, 20}, v, oss::Body, g.t.dim, oss::Middle); }
 *       }
 *   };
 *   OS_SHELL(Plain)
 *
 * What the author may write (at least one screen; the pedal draws the ones left out itself):
 *   home, chain (Canvas &g, const oss_home &)       Home; the chain view
 *   page, eq (Canvas &g, const oss_page &)          a block's controls, the looper, the drums, the mixer; an EQ's
 *   rows (Canvas &g, const oss_page &)              Settings, the presets and the pickers; or one by one: settings,
 *                                                   presets, pick
 *   name (Canvas &g, const oss_page &)              typing a name
 *   tuner (Canvas &g, const oss_tuner &)
 * and, when the SDK's own don't suit (it draws them over every screen):
 *   menu, message, hold (Canvas &g)                 the menu; a message; a button held (g.head has what they show)
 *   ask (Canvas &g, const oss_ask &)                a question
 * and:
 *   theme (oss::Theme &t)                           before every draw: t is the pedal's colours; change what you like
 *   layout (oss::Layout &l, const oss_home &)       the knob's stops on Home (h.stop: the one it is on), and how many
 *                                                   rows and controls a screen of yours shows
 *
 * Rules: a picture depends on the description and the settings only (paint.h says why): no counters, no random numbers,
 * nothing changed in a drawing function. No heap, no libm, no exceptions; float but no double. */
#pragma once
#include <new>
#include <type_traits>
#include "paint.h"
#include "text.h"
#include "widgets.h"

namespace oss {

struct Info {
    const char *name_;                                     /* at most 23 characters */
    const char *id_ = nullptr;                             /* [a-z0-9] then [a-z0-9._-], at most 24: its settings are kept by it */
    const char *author_ = "";                              /* at most 15 */
    uint16_t version_ = 1;                                 /* 1, 2, ...: the pedal shows it */
    uint32_t models_ = 1u << OSS_DUAL_STOMP | 1u << OSS_DUAL_STOMP_LITE | 1u << OSS_TINY_STOMP;
    constexpr Info id(const char *v) const { Info i = *this; i.id_ = v; return i; }
    constexpr Info author(const char *v) const { Info i = *this; i.author_ = v; return i; }
    constexpr Info version(uint16_t v) const { Info i = *this; i.version_ = v; return i; }
    constexpr Info only(oss_model m) const { Info i = *this; i.models_ = 1u << m; return i; }   /* for one model */
};

/* ---- settings: members, declared in the order Settings shows them (at most 12) ------------------------------------ */
class Setting;
namespace detail {
struct Base {
    Setting *set[OSS_MAX_SET];
    int nset = 0, over = 0;
    inline Base();
};
inline Base *building = nullptr;
inline Base::Base() { building = this; }
}  // namespace detail

class Setting {
public:
    Setting(const Setting &) = delete;
    Setting &operator=(const Setting &) = delete;
    operator int() const { return value; }

    const char *name, *unit = "";
    uint32_t key;                                          /* how the pedal finds its value: never give it to another one */
    uint8_t type, nlabels = 0;
    int lo, hi, def, step = 1, value;
    const char *label[OSS_MAX_LABELS / 4];

protected:
    Setting(const char *n, uint32_t k, uint8_t ty, int l, int h, int d) : name(n), key(k), type(ty), lo(l), hi(h), def(d), value(d)
    {
        detail::Base *b = detail::building;
        if (b->nset < OSS_MAX_SET) b->set[b->nset++] = this; else b->over++;
    }
};
struct Switch : Setting {
    Switch(const char *name, uint32_t key, bool def) : Setting(name, key, OSS_SWITCH, 0, 1, def) {}
    operator bool() const { return value != 0; }
};
struct List : Setting {                                    /* oss::List side{"Number", 2, {"Left", "Right"}}; its value: 0, 1 .. */
    template <int N>
    List(const char *name, uint32_t key, const char *const (&labels)[N], int def = 0) : Setting(name, key, OSS_LIST, 0, N - 1, def)
    {
        static_assert(N <= OSS_MAX_LABELS / 4, "a list has at most 16 choices");
        nlabels = N;
        for (int i = 0; i < N; i++) label[i] = labels[i];
    }
};
struct Number : Setting {
    Number(const char *name, uint32_t key, int lo, int hi, int def, const char *u = "", int st = 1)
        : Setting(name, key, OSS_NUMBER, lo, hi, def) { unit = u; step = st; }
};

/* ---- LAYOUT: the knob on Home ---------------------------------------------------------------------------------------- */
class Layout {
public:
    explicit Layout(oss_layout &o) : out(o) {}
    /* the next stop: what turning does there (OSS_A_NEXT_STOP: moves on) and what a press does (enum oss_action): its index,
     * to compare with h.stop (show it: the knob is there). A press of OSS_A_TURN makes turning do `turn` until the next
     * press (OSS_H_STOP_ON). Which ones the pedal runs: osshell_abi.h, enum oss_action */
    int stop(int turn, int press)
    {
        if (out.nstops >= OSS_MAX_STOPS) return OSS_NO_STOP;
        out.stop[out.nstops].turn = (uint8_t)turn; out.stop[out.nstops].press = (uint8_t)press;
        return out.nstops++;
    }
    void rows(int n) { out.rows = (uint8_t)n; }            /* on a screen of rows (at most 10; else 6) */
    void params(int n) { out.params = (uint8_t)n; }        /* on a page (at most 8; else 6) */

private:
    oss_layout &out;
};

/* ---- the shell --------------------------------------------------------------------------------------------------------- */
template <class T>
struct Shell : detail::Base {
    void theme(Theme &) {}
    void layout(Layout &l, const oss_home &h)              /* the menu, the preset, the scenes, the chain */
    {
        l.stop(OSS_A_NEXT_STOP, OSS_A_MENU);
        l.stop(OSS_A_NEXT_STOP, OSS_A_PRESETS);
        if (h.flags & OSS_H_SCENES) l.stop(OSS_A_SCENE, OSS_A_TURN);
        l.stop(OSS_A_NEXT_STOP, OSS_A_CHAIN);
    }
    void message(Canvas &g)
    {
        const char *m = g.head.msg;
        const uint8_t l = g.head.msg_level;
        const Color c = l == OSS_MSG_RED ? g.t.bad : l == OSS_MSG_MUTED ? g.t.track : g.t.accent;
        const Color ink = l == OSS_MSG_MUTED ? g.t.text : ink_on(c);
        const Font f = g.fitting(284, 20, m, Body);
        const int w = g.width(m, f) + 28;
        const Box b = Box{0, 204, OSS_W, 30}.middle(w < 304 ? w : 304, 30);
        g.round(b.inset(-2), 11, g.t.bg);
        g.round(b, 9, c);
        g.text(b.inset(10, 0), m, f, ink, Middle);
    }
    void hold(Canvas &g)
    {
        Box b{40, 200, 240, 34};
        g.round(b.inset(-2), 11, g.t.bg);
        g.round(b, 9, g.t.sel);
        b = b.inset(12, 5);
        g.text(b.cut_top(14), g.head.hold, Small, g.t.text, Middle);
        g.bar(b.cut_bottom(6), g.head.hold_pct, 0, g.t.accent);
    }
    void menu(Canvas &g)
    {
        int n = 0;
        while (n < OSS_MAX_MENU && g.head.menu[n].name[0]) n++;
        g.darken();
        Box b = SCREEN.middle(250, 18 * n + 14);
        g.round(b, 10, g.t.panel);
        b = b.inset(7);
        for (int i = 0; i < n; i++) {
            const Box r = b.row(i, n);
            const bool on = i == g.head.menu_idx;
            const Color c = on ? ink_on(g.t.accent) : g.t.text;
            if (on) g.round(r, 6, g.t.accent);
            Box in = r.inset(9, 0);
            if (g.head.menu[i].value[0]) g.text(in.cut_right(g.width(g.head.menu[i].value, Small), 8), g.head.menu[i].value, Small, on ? c : g.t.dim);
            g.text(in, g.head.menu[i].name, Small, c);
        }
    }
    void ask(Canvas &g, const oss_ask &a)
    {
        g.darken();
        const int n = a.n < 4 ? a.n : 4;
        Box b = SCREEN.middle(264, 66 + 30 * n);
        g.round(b, 12, g.t.panel);
        b = b.inset(14, 12);
        g.fit(b.cut_top(20, 4), a.title, Body, g.t.text, Middle);
        g.text(b.cut_top(14, 8), a.name, Small, g.t.dim, Middle);
        for (int i = 0; i < n; i++) {
            const bool on = i == a.sel;
            const Color c = on ? a.armed ? g.t.bad : g.t.accent : g.t.track;
            const Box r{b.x, b.y + 30 * i, b.w, 26};
            g.round(r, 7, c);
            g.fit(r.inset(8, 4), a.answer[i], Body, on ? ink_on(c) : g.t.text, Middle);
        }
    }
};

/* ---- the runner ----------------------------------------------------------------------------------------------------- */
namespace detail {
#define OSS_HAS(fn, part)                                                                                              \
    template <class T, class = void> struct has_##fn : std::false_type {};                                              \
    template <class T> struct has_##fn<T, std::void_t<decltype(std::declval<T &>().fn(std::declval<Canvas &>(),            \
                                                                                   std::declval<const part &>()))>> : std::true_type {};
OSS_HAS(home, oss_home) OSS_HAS(chain, oss_home) OSS_HAS(page, oss_page) OSS_HAS(eq, oss_page) OSS_HAS(rows, oss_page)
OSS_HAS(settings, oss_page) OSS_HAS(presets, oss_page) OSS_HAS(pick, oss_page) OSS_HAS(name, oss_page) OSS_HAS(tuner, oss_tuner)
#undef OSS_HAS

/* the shell's function for a kind of screen; g 0: only whether it has one */
template <class T> bool screen(T &s, int kind, Canvas *g, const oss_desc *d)
{
#define OSS_TRY(fn, part) if constexpr (has_##fn<T>::value) { if (g) s.fn(*g, d->u.part); return true; }
    switch (kind) {
    case OSS_HOME: OSS_TRY(home, home) break;
    case OSS_CHAIN: OSS_TRY(chain, home) break;
    case OSS_PAGE: OSS_TRY(page, page) break;
    case OSS_EQ: OSS_TRY(eq, page) break;
    case OSS_SETTINGS: OSS_TRY(settings, page) OSS_TRY(rows, page) break;
    case OSS_PRESETS: OSS_TRY(presets, page) OSS_TRY(rows, page) break;
    case OSS_PICK: OSS_TRY(pick, page) OSS_TRY(rows, page) break;
    case OSS_NAME: OSS_TRY(name, page) break;
    case OSS_TUNER: OSS_TRY(tuner, tuner) break;
    default: break;
    }
#undef OSS_TRY
    return false;
}

template <class T> struct Runner {
    T shell;
    Sums was;                                              /* what is in the pixels */
    bool drawn = false;

    uint32_t screens()
    {
        uint32_t m = 1u << OSS_ASK;
        for (int k = OSS_HOME; k < OSS_KINDS; k++) if (screen(shell, k, nullptr, nullptr)) m |= 1u << k;
        return m;
    }
    void paint(Canvas &g, const oss_desc &d)
    {
        g.fill(SCREEN, g.t.bg);
        screen(shell, d.h.kind, &g, &d);
        if (g.head.flags & OSS_F_MENU_OPEN) shell.menu(g);
        if (g.head.hold_pct) shell.hold(g);
        else if (g.head.msg[0]) shell.message(g);
        if (d.q.ask.n) shell.ask(g, d.q.ask);
    }
    void draw(oss_call &c)
    {
        const oss_desc &d = *c.desc;
        if (!screen(shell, d.h.kind, nullptr, nullptr)) return;
        Canvas g(c.fb, c.font, d.h);
        static_cast<oss_theme &>(g.t) = c.theme;
        if (!g.t.good) g.t.good = rgb(g.t.light() ? 0x14693A : 0x50C878);
        if (!g.t.warn) g.t.warn = rgb(g.t.light() ? 0x8A4B08 : 0xF59E0B);
        if (!g.t.bad) g.t.bad = rgb(g.t.light() ? 0xB8123F : 0xFF5A50);
        shell.theme(g.t);
        Sums now{};
        c.result = 1;
        if (c.full || !drawn) {
            g.pass(&now, true, SCREEN);
            paint(g, d);
            c.bands = OSS_ALL_BANDS;
        } else {
            g.pass(&now, false, SCREEN);
            paint(g, d);
            Box area[3];
            const int n = changed(now, area, c.bands);
            for (int i = 0; i < n; i++) { g.pass(nullptr, true, area[i]); paint(g, d); }
        }
        was = now;
        drawn = true;
    }
    /* the cells that differ, as at most three areas, one below the other */
    int changed(const Sums &now, Box *area, uint32_t &bands)
    {
        int n = 0;
        bands = 0;
        for (int r = 0; r < OSS_NBANDS; r++) {
            int a = COLS, e = 0;
            for (int i = 0; i < COLS; i++) if (now.c[r][i] != was.c[r][i]) { if (i < a) a = i; e = i + 1; }
            if (!e) continue;
            Box b{a * CELL_W, r * OSS_BAND, (e - a) * CELL_W, OSS_BAND};
            if (n && (area[n - 1].bottom() == b.y || n == 3)) {
                Box &l = area[n - 1];
                const int x1 = l.right() > b.right() ? l.right() : b.right();
                if (b.x < l.x) l.x = b.x;
                l.w = x1 - l.x; l.h = b.bottom() - l.y;
            } else area[n++] = b;
        }
        for (int i = 0; i < n; i++)
            for (int r = area[i].y / OSS_BAND; r < area[i].bottom() / OSS_BAND; r++) bands |= 1u << r;
        return n;
    }
};

template <class T> void run(void *room, oss_call *c)
{
    Runner<T> *r = (Runner<T> *)room;
    c->result = 0;
    if (c->op == OSS_OP_START) r = new (room) Runner<T>;
    for (int i = 0; i < r->shell.nset; i++) {
        Setting &s = *r->shell.set[i];
        s.value = c->set[i] < s.lo ? s.lo : c->set[i] > s.hi ? s.hi : c->set[i];
    }
    if (c->op == OSS_OP_START) c->result = 1;
    else if (c->op == OSS_OP_LAYOUT) {
        Layout l(c->layout);
        r->shell.layout(l, c->desc->u.home);
        c->result = 1;
    } else if (c->op == OSS_OP_DRAW) r->draw(*c);
}
}  // namespace detail

/* what builds a shell (sdk/shell/entry.cpp on the pedal, preview.cpp on a computer) starts it with */
#define OS_SHELL(T)                                                                                                    \
    alignas(8) static unsigned char oss_room[sizeof(oss::detail::Runner<T>)];                                             \
    typedef T oss_the_shell;                                                                                          \
    static void oss_run(oss_call *c) { oss::detail::run<T>(oss_room, c); }

}  // namespace oss
