/* The shells (analysis/ui-shells.md): which one is chosen (Settings > Appearance > Shell, USB, "new_ui"), its settings' rows and
 * values, starting it, and what happens when it fails. The original interface is ui.c's own drawing: num 0, always there. The
 * New Interface (its name on the pedal: Experimental, UI_NEW_NAME) is a shell's file in the resource area (tools/uinew.py), the others are installed ones (drivers/shellstore.h).
 * All of it is the main loop's. Most of it in the ITCM: the resource area is full, and the New Interface's code left it. Included by main.c.
 *
 * A shell that ends (a fault, too slow, it won't start) is off: the original interface shows, with a message. It is started
 * again at the next power-on, or when it is chosen again; after the third time, or when the pedal restarted while it
 * was starting, only when it is chosen again.
 *
 * "new_ui", "ui_style", "scheme" and "ui_font", which older Managers know, still work: they show the New Interface's choice and
 * settings, and a change of one changes those. They are in the settings image as before, so an older firmware finds them. The
 * place 0 copy (shellval.h) says what they were when it was written: another value now means that something else wrote them
 * since (an older firmware, a restored backup), and it counts. */
#include "shellval.h"
#include "unlz.h"
#include "../../ui/ui_new_file.h"

static void cmp_swap(int on);
static void pp_rows_build(void);
static void rows_new_ui(void);                             /* (settings.h) */
#if !defined(SHELL_TEST) && !defined(NEWUI_BUILTIN)        /* (the two test builds: they don't fit .res) */
#define SHELL_COMMANDS
#endif
#define SH_NEW_ID "os.new-interface"                       /* (ui_new_file.h's) */
static uint32_t SH_NEW;                                    /* its num */
static uint32_t sh_run UI_OCRAM, sh_down UI_OCRAM;         /* the shell that draws (0: the original), the one that was ended */
static int sh_wait UI_OCRAM, sh_dirty UI_OCRAM;            /* start-up: not yet; a copy to save */
static uint32_t sh_t0 UI_OCRAM; static int sh_mark UI_OCRAM;   /* it started then, and hasn't drawn for long enough yet */
static uint32_t sh_nums[SHELLSTORE_MAX + 2] SDRAM_CC; static int sh_nn UI_OCRAM;   /* the row Shell's choices */
static volatile float sh_val[OSS_MAX_SET] UI_OCRAM;        /* the shown shell's rows */
static float sh_was[OSS_MAX_SET] UI_OCRAM, sh_row_was UI_OCRAM, sh_old[4] UI_OCRAM;
static struct oss_setting sh_set[OSS_MAX_SET] SDRAM_CC;    /* ... and what they are (sh_rows) */
static char sh_lab[OSS_MAX_LABELS][17] SDRAM_CC;
static uint8_t sh_lab_at[OSS_MAX_SET] UI_OCRAM, sh_ns UI_OCRAM;
static const uint8_t style_ids[UI_CSTYLE_ROWS] = UI_CSTYLE_OF_ROW;
static volatile float *const sh_olds[4] = {&s_new_ui, &s_ui_style, &s_palette, &s_font};
static const float sh_defs[4] = {0, UI_CSTYLE_AEON, 1 + UI_CTHEME_TOKYO_NEON, 0};

/* the store is read at the first use */
static int shs_n(void)
{
    static int read;
    if (!read) { SH_NEW = osfx_number(SH_NEW_ID); shellstore_build(hw_model); read = 1; }
    return shellstore_count();
}

/* ---- what a shell is, factory or installed ------------------------------------------------------------------- */
#ifdef UI_SHELL_DIRECT
static const UI_RES_RO struct ui_new_file sh_new = UI_NEW_FILE;
static const uint8_t *new_file(void) { return (const uint8_t *)&sh_new; }
#define NEW_SIZE ((uint32_t)sizeof sh_new)
#define NEW_CRC  FW_BUILD
#else
static uint32_t sh_has UI_OCRAM;                           /* whose file is there (0: nobody's) */
static __attribute__((section(".tuner.shell"), aligned(8))) uint8_t sh_file[SHELLSTORE_PLACE];   /* a shell's file, to load it (the
                                                              tuner's megabyte has room, cached) */
extern const uint8_t newui_z[];                            /* tools/uinew.py: "UINW", size, crc, the stream's size, the stream */
#define NEW_SIZE rd32le(newui_z + 4)
#define NEW_CRC  rd32le(newui_z + 8)
UI_COLD static void calls_back(uint8_t *b, uint32_t n)     /* tools/uinew.py thumb(): each BL's place to go to as a distance again */
{
    uint16_t *h = (uint16_t *)(void *)b;
    for (uint32_t i = 0; i + 2u <= n / 2u; i++)
        if ((h[i] & 0xF800u) == 0xF000u && (h[i + 1] & 0xF800u) == 0xF800u) {
            uint32_t v = ((h[i] & 0x7FFu) << 11 | (h[i + 1] & 0x7FFu)) - i;
            h[i] = (uint16_t)(0xF000u | (v >> 11 & 0x7FFu)); h[i + 1] = (uint16_t)(0xF800u | (v & 0x7FFu));
            i++;
        }
}
static const uint8_t *new_file(void)               /* unpacked (~10 ms); 0: damaged */
{
    if (sh_has == SH_NEW) return sh_file;
    const uint32_t n = NEW_SIZE;
    sh_has = 0;
    if (rd32le(newui_z) != 0x574E4955u || n > sizeof sh_file || unlz(newui_z + 16, rd32le(newui_z + 12), sh_file, n) != n ||
        (calls_back(sh_file, n), 0) || crc32_image(sh_file, n, CRC_NO_SKIP) != NEW_CRC) return 0;
    sh_has = SH_NEW;
    return sh_file;
}
#endif
static const struct shellinfo *sh_info(uint32_t num)   /* as shellstore_find, the factory one too; 0: no such shell */
{
    static struct shellinfo f SDRAM_CC;
    shs_n();
    if (num != SH_NEW) return shellstore_find(num);
    const struct ui_new_file *w = (const struct ui_new_file *)(const void *)new_file();
    f = (struct shellinfo){.num = num, .size = NEW_SIZE, .crc = NEW_CRC, .state = SHS_OK};
    if (!w) { ui_put(f.id, SH_NEW_ID); ui_put(f.name, UI_NEW_NAME); return &f; }
    f.screens = w->h.screens; f.models = w->h.models; f.version = w->h.version; f.abi = w->h.abi;
    f.nsettings = w->h.nsettings; f.nlabels = w->h.nlabels;
    ui_put(f.id, w->h.id); ui_put(f.name, w->h.name); ui_put(f.author, w->h.author);
    return &f;
}
#ifdef SHELL_COMMANDS
static const struct shellinfo *sh_at(int i) { return i ? (shs_n(), shellstore_at(i - 1)) : (shs_n(), sh_info(SH_NEW)); }
#endif
static int sh_setting(const struct shellinfo *s, int k, struct oss_setting *t)
{
    if (s->num != SH_NEW) return shellstore_setting(s, k, t);
    if (k < 0 || k >= s->nsettings) return -1;
    *t = ((const struct ui_new_file *)(const void *)new_file())->s[k];
    return 0;
}
static int sh_label(const struct shellinfo *s, int k, int j, char out[17])
{
    if (s->num != SH_NEW) return shellstore_label(s, k, j, out);
    const struct ui_new_file *w = (const struct ui_new_file *)(const void *)new_file();
    for (int i = 0; i < k; i++) j += w->s[i].nlabels;
    for (int i = 0; i < 16; i++) out[i] = w->l[j][i];
    out[16] = 0;
    return 0;
}
static int sh_value(uint32_t num, const struct oss_setting *t)   /* a setting's value (its default: none kept, or not in range) */
{
    int32_t v = shv_get(num, t->key, t->def);
    return v < t->lo || v > t->hi ? t->def : (int)v;
}
static int sh_state(uint32_t num) { return (int)shv_get(num, SHV_STATE, 0); }   /* times ended, + 256: off */
static int sh_gone(void) { return shv_get(0, SHV_GONE, 0) != 0; }   /* the factory one was removed: in no list until it is restored */
static int sh_off(uint32_t num) { return num == sh_down || sh_state(num) >= 256; }

/* ---- the row Shell and the shown shell's own rows (settings.h rows_new_ui puts them on the page) ---- */
UI_COLD static const char *lab_shell(int i)
{
    const struct shellinfo *s = i > 0 && i < sh_nn ? sh_nums[i] == SH_NEW ? 0 : shellstore_find(sh_nums[i]) : 0;
    return i <= 0 || i >= sh_nn ? "Original" : s ? s->name : UI_NEW_NAME;
}
UI_COLD static const char *lab_shv(int i)                  /* a choice, or a number with its unit */
{
    static char b[12];
    const int k = ui_label_p ? (int)(ui_label_p->v - sh_val) : 0;
    if (k < 0 || k >= sh_ns) return "?";
    const struct oss_setting *t = &sh_set[k];
    if (t->type == OSS_LIST) return i >= 0 && i < t->nlabels ? sh_lab[sh_lab_at[k] + i] : "?";
    char *o = b;
    if (i < 0) *o++ = '-';
    o = ui_put_u(o, (uint32_t)(i < 0 ? -i : i));
    if (t->unit[0]) {
        if (t->unit[0] != '%') *o++ = ' ';
        for (int c = 0; c < 4 && t->unit[c]; c++) *o++ = t->unit[c];
        *o = 0;
    }
    return b;
}
UI_COLD static void sh_row(int k, struct ui_param *p, const char **help)
{
    static const char *const nh[UI_NSETS] = {"How its screens are drawn.", "Its colours. Auto: from the Theme above.",
                                             "Its letters. Auto: the style's own."};
    const struct oss_setting *t = &sh_set[k];
    *p = (struct ui_param){t->name, &sh_val[k], t->lo, t->hi, t->step, t->type == OSS_LIST ? UI_LIST : t->type == OSS_SWITCH ? UI_ONOFF : UI_NUM,
                           UI_DEP, t->type == OSS_SWITCH ? 0 : lab_shv};
    *help = sh_run == SH_NEW && k < UI_NSETS ? nh[k] : 0;
}
static int row_to(float r) { return (int)(r < 0 ? r - 0.5f : r + 0.5f); }
UI_COLD static void sh_rows(void)
{
    shs_n();
    sh_nums[0] = 0; sh_nn = 1;
    if (!sh_gone()) sh_nums[sh_nn++] = SH_NEW;
    for (int i = 0; i < shellstore_count() && sh_nn < SHELLSTORE_MAX + 2; i++)
        if (shellstore_at(i)->state == SHS_OK) sh_nums[sh_nn++] = shellstore_at(i)->num;
    int r = 0, l = 0;
    while (r < sh_nn && sh_nums[r] != sh_run) r++;
    s_shell = sh_row_was = r < sh_nn ? (float)r : 0.0f;
    const struct shellinfo *s = sh_run ? sh_info(sh_run) : 0;
    sh_ns = 0;
    for (int k = 0; s && k < s->nsettings; k++) {
        struct oss_setting *t = &sh_set[k];
        if (sh_setting(s, k, t)) break;
        if (t->step < 1) t->step = 1;
        sh_lab_at[k] = (uint8_t)l;
        for (int j = 0; t->type == OSS_LIST && j < t->nlabels && l < OSS_MAX_LABELS; j++) sh_label(s, k, j, sh_lab[l++]);
        sh_ns++;
        sh_val[k] = sh_was[k] = (float)sh_value(sh_run, t);
    }
    rows_new_ui();
}
UI_COLD static int sh_row_def(volatile float *v, float x)  /* settings.h set_isdef: -1 not one of these */
{
    if (v == &s_shell) return x < 0.5f;
    return v >= sh_val && v < sh_val + sh_ns ? row_to(x) == sh_set[v - sh_val].def : -1;
}

/* ---- running one ----------------------------------------------------------------------------------------------- */
/* the old settings, as they stand for what is chosen; sh_old: as last seen here */
static void sh_olds_out(void)
{
    struct oss_setting t;
    const struct shellinfo *s = sh_info(SH_NEW);
    s_new_ui = shv.chosen == SH_NEW && !sh_off(SH_NEW) ? 1.0f : 0.0f;
    if (!sh_setting(s, UI_NSET_STYLE, &t)) s_ui_style = style_ids[sh_value(SH_NEW, &t)];
    if (!sh_setting(s, UI_NSET_COLOURS, &t)) s_palette = (float)sh_value(SH_NEW, &t);
    if (!sh_setting(s, UI_NSET_FONT, &t)) s_font = (float)sh_value(SH_NEW, &t);
    for (int i = 0; i < 4; i++) sh_old[i] = *sh_olds[i];
}
static int sh_save(void)                           /* now: 0 done */
{
    sh_dirty = 0;
    if (shv_n > SHV_MAX - OSS_MAX_SET - 1)                 /* (no room for another's: what isn't installed any more goes) */
        for (int i = 0; i < shv_n;) { const uint32_t n = shv.v[i].num; if (!n || n == SH_NEW || shellstore_find(n)) i++; else shv_drop(n); }
    for (int i = 0; i < 4; i++) {
        shv.old[i] = *sh_olds[i];
        for (unsigned k = 0; k < NSKEYS; k++) if (skeys[k].v == sh_olds[i]) shv.before[i] = set_saved[k];
    }
    settings_gen++;
    return flash_ok ? shv_save() : -1;
}
/* what draws now: `num`, loaded already, or 0. (Live and Compare are only a shell's) */
static void sh_show(uint32_t num)
{
    sh_run = num;
    if (!num && s_home > 1.5f) { s_home = 0; shv_set(0, SHV_LIVE, 1); sh_dirty = 1; }
    else if (num && shv_get(0, SHV_LIVE, 0)) {             /* (it was Live before the original: again, unless Chain was chosen) */
        shv_set(0, SHV_LIVE, 0);
        sh_dirty = 1;
        if (s_home < 0.5f) s_home = 2;
    }
    if (!num && cmp_on) cmp_swap(0);
    ui_set_menu(num ? menu_page_new : tiny ? menu_page : 0);
    ui_set_new(0);
    if (num) ui_set_new(1);
    else ui_shell_end();
    pp_rows_build();
    sh_rows();
}
static void sh_said(const char *name, const char *b)
{
    char n[19];                                            /* (the original interface's line has room for 30) */
    int i = 0;
    for (; i < 18 && name[i]; i++) n[i] = name[i];
    n[i] = 0;
    ui_message(n, b);
}
static void sh_drawn(void) { sh_mark = 0; if (flash_ok) shv_started(1); }   /* it isn't starting any more */
/* the last one that ended (USB shwhy) */
static struct { uint32_t num, n, semc; int why, kind; struct modfx_end e; } sh_last UI_OCRAM;
/* the shell chosen ended, or couldn't start: the original from now on. Three times: not tried again at the next power-on */
static void sh_fail(uint32_t num, const char *what)
{
    const struct shellinfo *s = sh_info(num);
    int n = sh_state(num) & 255;
    sh_last.num = num; sh_last.n++; sh_last.why = ui_shell_why(); sh_last.kind = ui_desc.h.kind; sh_last.e = *ui_shell_how();
    sh_last.semc = REG32(0x402F003Cu);
    if (n < 255) n++;
    shv_set(num, SHV_STATE, n | (n >= 3 ? 256 : 0));
    sh_down = num;
    sh_drawn();
    sh_show(0);
    sh_olds_out();
    sh_save();
    if (s) sh_said(s->name, what);
}
static int sh_load(const struct shellinfo *s)
{
    struct oss_setting t;
    for (int k = 0; k < OSS_MAX_SET; k++) ui_shell_set(k, sh_setting(s, k, &t) ? 0 : sh_value(s->num, &t));
#ifdef UI_SHELL_DIRECT
    return s->num == SH_NEW ? ui_shell_use(0, 0) : -1;
#else
    if (s->num == SH_NEW) { if (!new_file()) return -1; }
    else if (sh_has != s->num) {
        sh_has = 0;
        if (flash_read(shellstore_file(s), sh_file, s->size)) return -1;
        sh_has = s->num;
    }
    return ui_shell_use(sh_file, s->size);
#endif
}
static int sh_start(uint32_t num)                  /* 0: it draws */
{
    const struct shellinfo *s = sh_info(num);
    if (!s || s->state != SHS_OK) {                        /* (another firmware's or pedal's: the original, and it isn't counted) */
        sh_down = num;
        sh_show(0);
        sh_olds_out();
        if (s) sh_said(s->name, s->state == SHS_OLDER ? " is too old" : s->state == SHS_NEWER ? " is too new" : " can't start");
        return -1;
    }
    ui_shell_end();
    if (flash_ok) shv_started(0);
    const int e = sh_load(s);
    sh_mark = 1; sh_t0 = main_ms;
    if (e) { sh_fail(num, " can't start"); return e; }
    sh_down = 0;
    sh_show(num);
    return 0;
}
/* num from now on (0: the original), and after power-on. 0, or -1: it couldn't start (it is chosen all the same: the next
 * power-on tries again) */
static int sh_choose(uint32_t num)
{
    if (num == SH_NEW && sh_gone()) num = 0;               /* (an older Manager's or firmware's new_ui: it stays removed) */
    shv.chosen = num;
    sh_down = 0;
    if (num) shv_set(num, SHV_STATE, 0);
    sh_olds_out();
    sh_dirty = 1;
    if (sh_wait) return 0;
    if (num) { sh_save(); return sh_start(num); }          /* (saved before it starts: a restart then is this one's) */
    sh_drawn();
    sh_show(0);
    return 0;
}
static int sh_put(uint32_t num, const struct oss_setting *t, int k, int v)   /* a setting's new value: shown at once. -1: no room */
{
    if (shv_set(num, t->key, v)) return -1;
    sh_dirty = 1;
    if (num != sh_run) return 0;
    ui_shell_set(k, v);
    sh_val[k] = sh_was[k] = (float)v;
    ui_set_theme(&theme_now);
    return 0;
}
static void sh_put_new(int k, int v)               /* one of the New Interface's three */
{
    struct oss_setting t;
    if (!sh_setting(sh_info(SH_NEW), k, &t) && v >= t.lo && v <= t.hi) sh_put(SH_NEW, &t, k, v);
}
static void sh_olds_in(void)                       /* an old setting was changed: by an older Manager, a backup, a reset */
{
    const float was = sh_old[0];
    float is[4];
    for (int i = 0; i < 4; i++) is[i] = *sh_olds[i];
    if (is[1] != sh_old[1]) {
        int r = UI_CSTYLE_ROWS - 1;
        while (r && style_ids[r] != (int)(is[1] + 0.5f)) r--;   /* (none of them: the first) */
        sh_put_new(UI_NSET_STYLE, r);
    }
    if (is[2] != sh_old[2]) sh_put_new(UI_NSET_COLOURS, (int)(is[2] + 0.5f));
    if (is[3] != sh_old[3]) sh_put_new(UI_NSET_FONT, (int)(is[3] + 0.5f));
    if ((is[0] > 0.5f) != (was > 0.5f)) {
        if (is[0] > 0.5f) sh_choose(SH_NEW);
        else if (shv.chosen == SH_NEW) sh_choose(0);
    }
    sh_olds_out();
}
/* at start, after settings_load: what was chosen, or what an older firmware's settings say */
__attribute__((noipa)) static void shells_load(int none)   /* none: bits: not in the settings image (sh_olds) */
{
    const int found = flash_ok ? shv_load() : 0;
    sh_run = sh_down = 0; sh_mark = sh_dirty = 0;
    shs_n();
    if (found && shv.chosen && !sh_info(shv.chosen)) shv.chosen = 0;   /* (deleted, and the power went before that was saved) */
    const int waits = sh_wait;
    sh_wait = 1;
    const int followed = !found || shv_was_followed();
    for (int i = 0; i < 4; i++) {                          /* (the settings image not written since: no change) */
        sh_old[i] = found ? shv.old[i] : i == 0 ? 0.0f : -1.0f;
        if (found && (none >> i & 1 || (!followed && *sh_olds[i] == shv.before[i]))) sh_old[i] = *sh_olds[i];
    }
    sh_olds_in();                                          /* (nothing saved yet: from all four) */
    sh_wait = waits;
    if (found == 2 && shv.chosen) {
        shv_set(shv.chosen, SHV_STATE, (sh_state(shv.chosen) & 255) | 256);
        sh_dirty = 1;
    }
    sh_olds_out();
    sh_rows();
}
__attribute__((noipa)) static void shells_go(int original)   /* the sound runs (it ends a shell that hangs): the chosen
                                                              one starts */
{
    const uint32_t c = shv.chosen;
    sh_wait = 0;
    if (original && c) { sh_choose(0); ui_message("Original interface: ", "knob held"); return; }
    if (!c) { sh_show(0); return; }
    if (sh_state(c) >= 256) {
        const struct shellinfo *s = sh_info(c);
        if (s) sh_said(s->name, " is off");
        sh_down = c;
        sh_olds_out();
        sh_show(0);
        return;
    }
    sh_start(c);
    sh_olds_out();
}
static int sh_changed(void)
{
    if (s_shell != sh_row_was && !ui_in_list()) return 1;  /* (a list: once it is closed) */
    for (int k = 0; k < sh_ns; k++) if (sh_val[k] != sh_was[k]) return 1;
    for (int i = 0; i < 4; i++) if (*sh_olds[i] != sh_old[i]) return 1;
    return 0;
}
static void sh_change(void)
{
    if (s_shell != sh_row_was && !ui_in_list()) {          /* the list's row */
        const int r = (int)(s_shell + 0.5f);
        sh_row_was = s_shell;
        sh_choose(r > 0 && r < sh_nn ? sh_nums[r] : 0);
        return;
    }
    for (int k = 0; k < sh_ns; k++) if (sh_val[k] != sh_was[k] && sh_put(sh_run, &sh_set[k], k, row_to(sh_val[k]))) sh_val[k] = sh_was[k];
    for (int i = 0; i < 4; i++) if (*sh_olds[i] != sh_old[i]) { sh_olds_in(); return; }
    sh_olds_out();
}
static void sh_ended(void) { sh_fail(sh_run, " stopped"); }
/* every pass (prefs_apply; cheap when nothing changed) */
static void shells_poll(void)
{
    if (sh_run && ui_shell_why()) sh_ended();
    if (sh_changed()) sh_change();
    if (sh_mark && main_ms - sh_t0 >= 100u) sh_drawn();   /* (its first pictures are drawn) */
}
static void shells_reset(void)                     /* Reset Settings: the original, and every shell's defaults */
{
    for (int i = 0; i < 4; i++) *sh_olds[i] = sh_old[i];   /* (all of them follow) */
    const int gone = sh_gone();                            /* (what is installed isn't a setting) */
    shv_n = 0;
    if (gone) shv_set(0, SHV_GONE, 1);
    sh_choose(0);
}
#ifdef SHELL_COMMANDS
/* a new version of it: the values of settings it no longer has go */
static void sh_keys(uint32_t num)
{
    const struct shellinfo *s = sh_info(num);
    struct oss_setting t;
    for (int i = 0; s && i < shv_n;) {
        int k = shv.v[i].num == num && shv.v[i].key != SHV_STATE ? 0 : -1;
        while (k >= 0 && k < s->nsettings) k = !sh_setting(s, k, &t) && t.key == shv.v[i].key ? -1 : k + 1;
        if (k < 0) i++; else shv.v[i] = shv.v[--shv_n];
    }
}
/* one was installed over another version of it, or deleted */
static void sh_store_changed(uint32_t num, int gone)
{
    if (sh_has == num) sh_has = 0;
    if (gone) shv_drop(num);
    else sh_keys(num);
    if (shv.chosen == num) sh_choose(gone ? 0 : num);
    else { if (sh_down == num) sh_down = 0; if (!gone) shv_set(num, SHV_STATE, 0); sh_rows(); }
    sh_dirty = 1;
}
/* the factory one off the lists, or back in them (its file stays in the firmware). 0, or -1: it is so already */
static int sh_factory(int gone)
{
    if (gone == sh_gone()) return -1;
    shv_set(0, SHV_GONE, gone);
    sh_store_changed(SH_NEW, gone);
    sh_olds_out();
    return 0;
}
#endif
