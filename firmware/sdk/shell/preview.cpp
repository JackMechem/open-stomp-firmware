/* A shell on this computer (tools/osshell.py builds and runs it): what it is, and its pictures of the samples (samples.h).
 *   info                      who it is, its settings, the screens it draws (JSON)
 *   samples                   the samples it draws (JSON)
 *   shots FONTS JOBS OUT      a job a line: sample theme model stop set0 .. set11 (names; stop -1: none). OUT: the pixels of
 *                             each; OUT.in: what the pedal would have given it (the emulator's checks draw from the same)
 *   steps FONTS JOBS          one after the other in one shell, painting only what changed: is each picture what a shell
 *                             that starts there draws? */
#define OSS_LINT
#include "samples.h"
#include SHELL_PATH
#include <stdlib.h>
#include <algorithm>
#include <string>
#include <vector>

typedef oss::detail::Runner<oss_the_shell> Runner;
static const oss::Info info = oss_the_shell::info;

/* ---- what looks wrong: text cut or off the screen, text over other text */
struct Ink { int x, y, w, h; std::string s; size_t covers; };
static std::vector<Ink> inks;
static std::vector<oss::Box> covers;
static std::vector<std::string> notes;
static bool noting;
namespace oss {
void lint_cover(int x, int y, int w, int h)
{
    if (noting) covers.push_back({x, y, w, h});
}
void lint_text(int x, int y, int w, int h, const char *s, bool cut)
{
    if (!noting) return;
    if (cut) notes.push_back(std::string("cut: \"") + s + "...\"");
    if (x < 0 || y < 0 || x + w > OSS_W || y + h > OSS_H) notes.push_back(std::string("off the screen: \"") + s + "\"");
    for (const Ink &k : inks) {
        const int x0 = std::max(x, k.x), y0 = std::max(y, k.y), x1 = std::min(x + w, k.x + k.w), y1 = std::min(y + h, k.y + k.h);
        bool gone = x0 >= x1 || y0 >= y1;
        for (size_t i = k.covers; i < covers.size() && !gone; i++)   /* (painted over since) */
            gone = covers[i].x <= x0 && covers[i].y <= y0 && covers[i].right() >= x1 && covers[i].bottom() >= y1;
        if (!gone) notes.push_back(std::string("over each other: \"") + k.s + "\" and \"" + s + "\"");
    }
    inks.push_back({x, y, w, h, s, covers.size()});
}
}  // namespace oss

static std::string js(const char *s)
{
    std::string o = "\"";
    for (; s && *s; s++) { if (*s == '"' || *s == '\\') o += '\\'; o += *s; }
    return o + "\"";
}
static std::vector<uint8_t> file(const char *p)
{
    FILE *f = fopen(p, "rb");
    std::vector<uint8_t> v;
    if (!f) { fprintf(stderr, "can't open %s\n", p); exit(2); }
    for (int c; (c = fgetc(f)) != EOF;) v.push_back((uint8_t)c);
    fclose(f);
    return v;
}

struct Job { const samples::Sample *s; const samples::Colours *c; int model, stop, set[OSS_MAX_SET]; std::string name; };
static std::vector<Job> read_jobs(const char *p)
{
    std::vector<Job> v;
    FILE *f = fopen(p, "r");
    char a[64], b[32], l[512];
    while (f && fgets(l, sizeof l, f)) {
        Job j{};
        int n = 0;
        if (sscanf(l, "%63s %31s %d %d%n", a, b, &j.model, &j.stop, &n) < 4) continue;
        char *q = l + n;
        for (int i = 0; i < OSS_MAX_SET; i++) j.set[i] = (int)strtol(q, &q, 10);
        for (const auto &s : samples::all) if (!strcmp(s.name, a)) j.s = &s;
        for (const auto &c : samples::themes) if (!strcmp(c.name, b)) j.c = &c;
        if (!j.s || !j.c) { fprintf(stderr, "no sample %s or theme %s\n", a, b); exit(2); }
        j.name = a;
        v.push_back(j);
    }
    if (f) fclose(f);
    return v;
}

struct Pedal {                                             /* one shell, called as the pedal does */
    alignas(8) unsigned char room[sizeof(Runner)];
    uint16_t fb[OSS_W * OSS_H];
    oss_desc d;
    oss_call c;
    void call(uint32_t op) { c.op = op; c.desc = &d; c.fb = fb; oss::detail::run<oss_the_shell>(room, &c); }
    void setup(const Job &j, const oss_font *fonts, bool start)
    {
        c.size = sizeof c; c.model = (uint32_t)j.model; c.fw_build = 0; c.font = fonts;
        c.theme = j.c->t;
        for (int i = 0; i < OSS_MAX_SET; i++) c.set[i] = j.set[i];
        if (start) call(OSS_OP_START);
        samples::Ctx x{j.model, j.c->t, {}};
        samples::head(d, x, OSS_HOME);
        j.s->make(d, x);                                   /* (LAYOUT: from Home, if the sample is one) */
        c.layout = {};
        call(OSS_OP_LAYOUT);
        x.lay = c.layout;
        j.s->make(d, x);
        if (d.h.kind == OSS_HOME && j.stop >= 0 && j.stop < c.layout.nstops) d.u.home.stop = (uint8_t)j.stop;
    }
};

int main(int argc, char **argv)
{
    const std::string cmd = argc > 1 ? argv[1] : "";
    static Runner probe;
    const uint32_t screens = probe.screens();
    if (cmd == "info") {
        printf("{\"name\": %s, \"id\": %s, \"author\": %s, \"version\": %d, \"models\": %u, \"screens\": %u, \"over\": %d, \"room\": %zu, \"settings\": [",
               js(info.name_).c_str(), info.id_ ? js(info.id_).c_str() : "null", js(info.author_).c_str(), info.version_, info.models_, screens,
               probe.shell.over, sizeof(Runner));
        for (int i = 0; i < probe.shell.nset; i++) {
            const oss::Setting &s = *probe.shell.set[i];
            printf("%s{\"name\": %s, \"key\": %u, \"type\": %d, \"lo\": %d, \"hi\": %d, \"def\": %d, \"step\": %d, \"unit\": %s, \"labels\": [", i ? ", " : "",
                   js(s.name).c_str(), s.key, s.type, s.lo, s.hi, s.def, s.step, js(s.unit).c_str());
            for (int k = 0; k < s.nlabels; k++) printf("%s%s", k ? ", " : "", js(s.label[k]).c_str());
            printf("]}");
        }
        printf("], \"badstops\": [");                       /* (stops the pedal leaves out: osshell_abi.h, enum oss_action) */
        static Pedal p;
        Job j{};
        for (const auto &s : samples::all) if (s.kind == OSS_HOME && !j.s) j.s = &s;
        j.c = &samples::themes[0]; j.model = 3; j.stop = -1;
        for (int i = 0; i < probe.shell.nset && i < OSS_MAX_SET; i++) j.set[i] = probe.shell.set[i]->def;
        static oss_font none[OSS_FONTS];
        if (screens >> OSS_HOME & 1u) p.setup(j, none, true);
        for (int i = 0, n = 0; i < p.c.layout.nstops; i++) {
            const int t = p.c.layout.stop[i].turn, q = p.c.layout.stop[i].press;
            const bool ok = q == OSS_A_TURN ? t == OSS_A_SCENE
                : t == OSS_A_NEXT_STOP && (q == OSS_A_PRESETS || q == OSS_A_PRESET_PAGE || q == OSS_A_CHAIN || q == OSS_A_MENU || q == OSS_A_SAVE ||
                                           q == OSS_A_SETTINGS || (q >= OSS_A_BLOCK_1 && q < OSS_A_BLOCK_1 + OSS_MAX_BLOCKS));
            if (!ok) printf("%s%d", n++ ? ", " : "", i + 1);
        }
        printf("]}\n");
        return 0;
    }
    if (cmd == "samples") {
        printf("[");
        bool first = true;
        for (const auto &s : samples::all)
            if (screens >> s.kind & 1u) { printf("%s{\"name\": \"%s\", \"kind\": %d, \"models\": %d}", first ? "" : ", ", s.name, s.kind, s.models); first = false; }
        printf("]\n");
        return 0;
    }
    if ((cmd == "shots" && argc == 5) || (cmd == "steps" && argc == 4)) {
        std::vector<uint8_t> f = file(argv[2]);
        oss_font fonts[OSS_FONTS] = {};
        const uint32_t *w = (const uint32_t *)(const void *)f.data();
        for (int i = 0; i < OSS_FONTS; i++) {              /* (tools/osshell.py: for each, where its glyphs and pixels are) */
            if (!w[4 * i + 2]) continue;
            fonts[i] = {(const oss_glyph *)(const void *)(f.data() + w[4 * i]), f.data() + w[4 * i + 1], (uint8_t)w[4 * i + 3], (uint8_t)(w[4 * i + 3] >> 8), {0, 0}};
        }
        std::vector<Job> jobs = read_jobs(argv[3]);
        static Pedal a, b;
        FILE *o = cmd == "shots" ? fopen(argv[4], "wb") : 0, *in = o ? fopen((std::string(argv[4]) + ".in").c_str(), "wb") : 0;
        int bad = 0;
        for (size_t i = 0; i < jobs.size(); i++) {
            const Job &j = jobs[i];
            a.setup(j, fonts, true);
            memset(a.fb, 0xA5, sizeof a.fb);
            inks.clear(); covers.clear(); notes.clear(); noting = true;
            a.c.full = 1; a.c.bands = 0;
            a.call(OSS_OP_DRAW);
            noting = false;
            if (o) {
                fwrite(a.fb, 1, sizeof a.fb, o);
                fwrite(&a.d, 1, sizeof a.d, in); fwrite(&a.c.theme, 1, sizeof a.c.theme, in); fwrite(a.c.set, 1, sizeof a.c.set, in);
                const uint32_t m = (uint32_t)j.model;
                fwrite(&m, 1, 4, in);
                printf("shot %zu %d\n", i, (int)a.c.result);
                for (const auto &n : notes) printf("note %zu %s\n", i, n.c_str());
                continue;
            }
            b.setup(j, fonts, i == 0);
            static uint16_t was[OSS_W * OSS_H];
            memcpy(was, b.fb, sizeof was);
            b.c.full = i == 0; b.c.bands = 0;
            b.call(OSS_OP_DRAW);
            int px = 0, told = 0;
            for (int k = 0; k < OSS_W * OSS_H; k++) {
                px += a.fb[k] != b.fb[k];
                told += b.fb[k] != was[k] && !(b.c.bands >> (k / OSS_W / OSS_BAND) & 1u);
            }
            if (px || told) {
                printf("differs %zu %d %d\n", i, px, told);
                bad++;
                memcpy(b.fb, a.fb, sizeof b.fb);
            }
        }
        if (o) { fclose(o); fclose(in); }
        else printf("steps %zu bad %d\n", jobs.size(), bad);
        return 0;
    }
    fprintf(stderr, "usage: preview info | samples | shots FONTS JOBS OUT | steps FONTS JOBS\n");
    return 2;
}
