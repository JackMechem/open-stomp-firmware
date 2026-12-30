/* Doom on the pedal: the game's side. Its main loop never returns, and it waits in the middle of things (the melting screen,
 * the next tic), so it has a stack of its own: a call from the firmware goes on where the game stopped last, and the game gives
 * the pedal back (pause_as) at every picture and every wait. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "doom_abi.h"
#include "config.h"
#include "doomtype.h"
#include "doomkeys.h"
#include "doomstat.h"
#include "d_event.h"
#include "i_sound.h"
#include "i_system.h"
#include "i_video.h"
#include "m_controls.h"
#include "m_menu.h"
#include "v_video.h"
#include "w_wad.h"
#include "z_zone.h"
#include "doomgeneric.h"

#define CALL ((struct doom_call *)DOOM_RAM)

extern uint8_t __data_start[], __data_end[], __data_load[], __bss_start[], __bss_end[], __image_size[], __game_stack[];
void doom_entry(struct doom_call *c);
void port_fail(const char *m);
void port_leave(void);

__attribute__((section(".header"), used)) static const struct doom_header header = {
    DOOM_MAGIC, DOOM_ABI, (uint32_t)__image_size, (uint32_t)doom_entry};

/* ---- the two stacks ------------------------------------------------------------------------------------------ */
static uint32_t game_sp, call_sp;
__attribute__((naked, noinline)) static void swap(uint32_t *save __attribute__((unused)), uint32_t to __attribute__((unused)))
{
    __asm volatile("push {r4-r11, lr}\n"
                   "vpush {s16-s31}\n"
                   "mov r2, sp\n"
                   "str r2, [r0]\n"
                   "mov sp, r1\n"
                   "vpop {s16-s31}\n"
                   "pop {r4-r11, pc}\n");
}
static void mix(void);
static void pause_as(int state)
{
    mix();
    CALL->state = (uint32_t)state;
    swap(&game_sp, call_sp);
}

void port_leave(void) { for (;;) pause_as(DOOM_QUIT); }

static int has(const char *lump)                           /* in the data file's list? (before the game reads it) */
{
    const uint8_t *w = (const uint8_t *)DOOM_WAD;
    uint32_t n, at, size = CALL->wad_size;
    memcpy(&n, w + 4, 4); memcpy(&at, w + 8, 4);
    if (at > size || n > (size - at) / 16u) return 0;
    for (uint32_t i = 0; i < n; i++) if (!strncmp((const char *)w + at + 16u * i + 8u, lump, 8)) return 1;
    return 0;
}
char port_wad[16];
static void game(void)
{
    if (memcmp((const char *)DOOM_WAD, "IWAD", 4) || !(has("E1M1") || has("MAP01"))) port_fail("This is not a Doom game file");
    strcpy(port_wad, has("MAP01") ? "doom2.wad" : has("E2M1") ? "doom.wad" : "doom1.wad");   /* (the game goes by the name) */
    static char *argv[] = {"doom", "-iwad", port_wad, "-mb", "5", 0};
    key_nextweapon = ']'; key_prevweapon = '[';
    I_AtExit(port_leave, false);
    doomgeneric_Create(5, argv);
    for (;;) doomgeneric_Tick();
}

void doom_entry(struct doom_call *c)
{
    if (c->ms == 0) {                                      /* the first call: the variables aren't there yet */
        memcpy(__data_start, __data_load, (size_t)(__data_end - __data_start));
        memset(__bss_start, 0, (size_t)(__bss_end - __bss_start));
        /* what swap takes off a stack: s16-s31, r4-r11, pc: 25 words, and 2 more to stay on a multiple of 8 */
        uint32_t *sp = (uint32_t *)((uint32_t)__game_stack - 4u * 27u);
        memset(sp, 0, 4u * 27u);
        sp[24] = (uint32_t)game | 1u;
        game_sp = (uint32_t)sp;
    }
    swap(&call_sp, game_sp);
}

/* ---- the picture --------------------------------------------------------------------------------------------- */
byte *I_VideoBuffer;
boolean screensaver_mode, screenvisible;
int usegamma, usemouse, fb_scaling = 1;
float mouse_acceleration = 1.0f;
int mouse_threshold = 10;
static uint16_t pal[256];
static byte pal_rgb[768];

void I_InitGraphics(void) { I_VideoBuffer = Z_Malloc(SCREENWIDTH * SCREENHEIGHT, PU_STATIC, 0); screenvisible = true; }
void I_ShutdownGraphics(void) { }
void I_StartFrame(void) { }
void I_UpdateNoBlit(void) { }
void I_ReadScreen(byte *s) { memcpy(s, I_VideoBuffer, SCREENWIDTH * SCREENHEIGHT); }
void I_SetPalette(byte *p)
{
    memcpy(pal_rgb, p, sizeof pal_rgb);
    for (int i = 0; i < 256; i++, p += 3) {
        int r = gammatable[usegamma][p[0]], g = gammatable[usegamma][p[1]], b = gammatable[usegamma][p[2]];
        pal[i] = (uint16_t)((r & 0xF8) << 8 | (g & 0xFC) << 3 | b >> 3);
    }
}
int I_GetPaletteIndex(int r, int g, int b)
{
    int best = 0, least = 1 << 30;
    for (int i = 0; i < 256; i++) {
        int x = r - pal_rgb[3 * i], y = g - pal_rgb[3 * i + 1], z = b - pal_rgb[3 * i + 2], d = x * x + y * y + z * z;
        if (d < least) { least = d; best = i; }
    }
    return best;
}
void I_BeginRead(void) { }
void I_EndRead(void) { }
void I_SetWindowTitle(char *t) { (void)t; }
void I_GraphicsCheckCommandLine(void) { }
void I_SetGrabMouseCallback(grabmouse_callback_t f) { (void)f; }
void I_EnableLoadingDisk(void) { }
void I_BindVideoVariables(void) { }
void I_DisplayFPSDots(boolean on) { (void)on; }
void I_CheckIsScreensaver(void) { }

/* 200 lines on 240, the shape Doom had on a monitor: after every five lines, one between it and the next */
void I_FinishUpdate(void)
{
    typedef uint32_t __attribute__((may_alias)) w32;
    const byte *s = I_VideoBuffer;
    uint16_t *d = (uint16_t *)DOOM_FB;
    for (int y = 0; y < SCREENHEIGHT; y++, s += SCREENWIDTH) {
        for (int x = 0; x < SCREENWIDTH; x += 2) *(w32 *)(d + x) = pal[s[x]] | (uint32_t)pal[s[x + 1]] << 16;
        d += SCREENWIDTH;
        if (y % 5 != 4) continue;
        const byte *n = y < SCREENHEIGHT - 1 ? s + SCREENWIDTH : s;
        for (int x = 0; x < SCREENWIDTH; x++) {
            uint32_t a = pal[s[x]], b = pal[n[x]];
            d[x] = (uint16_t)((a & b) + (((a ^ b) & 0xF7DEu) >> 1));
        }
        d += SCREENWIDTH;
    }
    pause_as(DOOM_FRAME);
}

/* ---- time ---------------------------------------------------------------------------------------------------- */
int vanilla_keyboard_mapping = 1;
void DG_Init(void) { }
void DG_DrawFrame(void) { }
void DG_SetWindowTitle(const char *t) { (void)t; }
int DG_GetKey(int *p, unsigned char *k) { (void)p; (void)k; return 0; }
uint32_t DG_GetTicksMs(void) { return CALL->ms; }
void DG_SleepMs(uint32_t ms)
{
    uint32_t t = CALL->ms;
    do pause_as(DOOM_WAIT); while (CALL->ms - t < ms);
}

/* ---- the controls --------------------------------------------------------------------------------------------- */
static void key(int k, int down)
{
    event_t e = {0};
    e.type = down ? ev_keydown : ev_keyup;
    e.data1 = k;
    e.data2 = down ? k : 0;
    D_PostEvent(&e);
}
static void tap(int k) { key(k, 1); key(k, 0); }
static uint8_t is_down[256];
static void hold(int k, int down)                          /* a key as long as `down` */
{
    if (is_down[k & 255] == down) return;
    is_down[k & 255] = (uint8_t)down;
    key(k, down);
}
extern int saveStringEnter, messageToPrint;
#define STEP 176                                           /* a knob step: about 8 degrees */
#define HOLD 220u                                          /* ms: longer than a tap */
#define MENU 700u                                          /* ms with both footswitches down */

void I_InitInput(void) { }
void I_StartTic(void)
{
    static uint32_t was, t_right, t_both;
    static int left_over, both_done, right_used;
    static uint32_t old;                                   /* held since before the game went on: not for the game */
    const uint32_t both = DOOM_B_LEFT | DOOM_B_RIGHT;
    uint32_t b = CALL->buttons, now = CALL->ms, on = b & ~was;
    int turn = CALL->turn, open = (on & DOOM_B_HOME) != 0;
    CALL->turn = 0;
    was = b;
    if ((b & both) != both) { t_both = now; both_done = 0; }
    else if (!both_done && now - t_both >= MENU) { both_done = 1; open = 1; }
    if (on & DOOM_B_RIGHT) { t_right = now; right_used = 0; }
    if (menuactive || demoplayback || gamestate != GS_LEVEL) {
        hold(key_up, 0); hold(key_down, 0); hold(key_fire, 0);
        left_over = 0;
        old = b;
        if (menuactive) hold(key_use, 0);
        if (menuactive && messageToPrint) {                /* a question: the knob is yes, a footswitch no */
            if (on & DOOM_B_KNOB) tap('y');
            else if (on & (both | DOOM_B_HOME)) tap('n');
        } else if (!menuactive) {                          /* the title, a demo, the tally between levels */
            if (open || (on && (demoplayback || gamestate == GS_DEMOSCREEN))) tap(KEY_ESCAPE);
            else if (!demoplayback) hold(key_use, (b & (both | DOOM_B_KNOB)) != 0);
        } else {
            for (; turn > 0; turn--) tap(KEY_DOWNARROW);
            for (; turn < 0; turn++) tap(KEY_UPARROW);
            if (on & DOOM_B_KNOB) {
                if (saveStringEnter) { tap('p'); tap('e'); tap('d'); tap('a'); tap('l'); }   /* (nothing to type a name with) */
                tap(KEY_ENTER);
            } else if (open) tap(KEY_ESCAPE);              /* closes it */
            else if (on & DOOM_B_LEFT) tap(KEY_LEFTARROW); /* the volume, the screen's size */
            else if (on & DOOM_B_RIGHT) tap(KEY_RIGHTARROW);
        }
        return;
    }
    if (open) { tap(KEY_ESCAPE); return; }
    old &= b;
    b &= ~old;
    if ((b & DOOM_B_RIGHT) && turn) {                      /* the right footswitch held, the knob turned: another weapon */
        tap(turn > 0 ? key_nextweapon : key_prevweapon);
        right_used = 1; turn = 0;
    }
    hold(key_speed, 1);                                    /* (always running) */
    hold(key_fire, (b & DOOM_B_KNOB) != 0);
    hold(key_up, (b & both) == DOOM_B_LEFT);
    hold(key_use, (b & DOOM_B_RIGHT) && now - t_right < HOLD);
    hold(key_down, (b & both) == DOOM_B_RIGHT && now - t_right >= HOLD && !right_used);
    for (int i = 0; i < 7; i++) if (on & DOOM_B_WEAPON(i)) tap('1' + i);
    left_over += turn * STEP;                              /* a step spread over the next tics, so it doesn't jump */
    int go = abs(left_over) < 24 ? left_over : left_over / 2;
    if (go) {
        event_t e = {0};
        e.type = ev_mouse;
        e.data2 = go;
        D_PostEvent(&e);
        left_over -= go;
    }
}

/* ---- the sound effects (the music would need the sound card's synthesizer) -------------------------------------- */
#define VOICES 8
static struct voice { const byte *p; uint32_t n, at, step; int l, r; } voice[VOICES];
static boolean prefix;
static snddevice_t devices[] = {SNDDEVICE_SB, SNDDEVICE_PAS, SNDDEVICE_GUS, SNDDEVICE_ADLIB};

static void mix(void)
{
    struct doom_call *c = CALL;
    uint32_t w = c->snd_wr, r = c->snd_rd;
    if ((int32_t)(w - r) < 0 || w - r > DOOM_SND) w = r;   /* (it ran dry) */
    for (; w - r < 2880u; w++) {                           /* 60 ms ahead: a picture takes less */
        int l = 0, m = 0;
        for (int i = 0; i < VOICES; i++) {
            struct voice *v = &voice[i];
            if (!v->p) continue;
            uint32_t k = v->at >> 16;
            if (k + 1u >= v->n) { v->p = 0; continue; }
            int f = (int)(v->at >> 8 & 255u), s = (v->p[k] - 128) * (256 - f) + (v->p[k + 1] - 128) * f;
            l += (s >> 1) * v->l >> 8; m += (s >> 1) * v->r >> 8;
            v->at += v->step;
        }
        c->snd[w % DOOM_SND][0] = (int16_t)(l > 32767 ? 32767 : l < -32767 ? -32767 : l);
        c->snd[w % DOOM_SND][1] = (int16_t)(m > 32767 ? 32767 : m < -32767 ? -32767 : m);
    }
    __asm volatile("dmb");
    c->snd_wr = w;
}
static boolean snd_init(boolean p) { prefix = p; return true; }
static void nothing(void) { }
static int snd_lump(sfxinfo_t *s)
{
    char n[12];
    if (s->link) s = s->link;
    snprintf(n, sizeof n, prefix ? "ds%s" : "%s", s->name);
    return W_CheckNumForName(n);
}
static void snd_params(int ch, int vol, int sep)
{
    if (ch < 0 || ch >= VOICES) return;
    int l = (254 - sep) * vol / 127, r = sep * vol / 127;
    voice[ch].l = l < 0 ? 0 : l > 255 ? 255 : l;
    voice[ch].r = r < 0 ? 0 : r > 255 ? 255 : r;
}
static int snd_start(sfxinfo_t *s, int ch, int vol, int sep)
{
    if (ch < 0 || ch >= VOICES || s->lumpnum < 0) return -1;
    voice[ch].p = 0;
    uint32_t len = (uint32_t)W_LumpLength((unsigned)s->lumpnum), n;
    if (len < 48u) return -1;
    const byte *d = W_CacheLumpNum(s->lumpnum, PU_STATIC); /* (kept: they are small, and one may be playing) */
    memcpy(&n, d + 4, 4);
    if (d[0] != 3 || d[1] || n > len - 8u || n <= 48u) return -1;
    snd_params(ch, vol, sep);
    voice[ch].n = n - 32u;                                 /* (16 bytes of padding at each end) */
    voice[ch].at = 0;
    voice[ch].step = ((d[2] | (uint32_t)d[3] << 8) << 16) / 48000u;
    voice[ch].p = d + 24;
    return ch;
}
static void snd_stop(int ch) { if (ch >= 0 && ch < VOICES) voice[ch].p = 0; }
static boolean snd_playing(int ch) { return ch >= 0 && ch < VOICES && voice[ch].p; }
static void snd_cache(sfxinfo_t *s, int n) { (void)s; (void)n; }
sound_module_t DG_sound_module = {devices, 4, snd_init, nothing, snd_lump, nothing, snd_params, snd_start, snd_stop,
                                  snd_playing, snd_cache};
static boolean mus_init(void) { return true; }
static void mus_volume(int v) { (void)v; }
static void *mus_song(void *d, int n) { (void)n; return d; }
static void mus_free(void *h) { (void)h; }
static void mus_play(void *h, boolean l) { (void)h; (void)l; }
static boolean mus_playing(void) { return false; }
music_module_t DG_music_module = {devices, 4, mus_init, nothing, mus_volume, nothing, nothing, mus_song, mus_free, mus_play,
                                  nothing, mus_playing, nothing};
int use_libsamplerate;
float libsamplerate_scale = 0.65f;

/* ---- the end --------------------------------------------------------------------------------------------------- */
void port_fail(const char *m)                              /* I_Error (patch.py) */
{
    char *d = CALL->msg;
    size_t i = 0;
    for (; m[i] && i < sizeof CALL->msg - 1u; i++) d[i] = m[i] >= ' ' && m[i] < 127 ? m[i] : ' ';
    d[i] = 0;
    for (;;) pause_as(DOOM_ERROR);
}
