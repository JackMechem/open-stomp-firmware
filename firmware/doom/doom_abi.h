/* Doom on the pedal: what the firmware (apps/v7-ui/doom.h) and the game's image (port.c) share. README.md says how it works.
 *
 * All of it is in the looper's memory, sent there over USB, and gone at power-off:
 *   DOOM_CODE   1 MB    the image: header, code, constants. The game can't write it.
 *   DOOM_RAM    2 MB    struct doom_call, the picture, the game's variables and stacks
 *   DOOM_WAD    the rest: the game's data as sent, then the game's memory
 * The game runs in the sandbox shells use (drivers/modfx.h, modfx_guest): it can write from DOOM_RAM to DOOM_END, no more. */
#pragma once
#include <stdint.h>

#define DOOM_CODE  0x80800000u
#define DOOM_RAM   0x80900000u
#define DOOM_WAD   0x80B00000u
#define DOOM_END   0x82000000u
#define DOOM_FB    (DOOM_RAM + 0x8000u)                    /* the picture: 320 x 240, RGB565 */
#define DOOM_VARS  (DOOM_RAM + 0x30000u)
#define DOOM_STACK (DOOM_RAM + 0x2F000u)                   /* the top of the stack a call starts on */
#define DOOM_WAD_MAX 0xF00000u                             /* 15 MB: leaves the game 6 MB */
#define DOOM_MAGIC 0x4D4F4F44u                             /* "DOOM" */
#define DOOM_ABI   1u

struct doom_header { uint32_t magic, abi, size, entry; };  /* size: the image's; entry: an address (odd: Thumb) */

enum { DOOM_WAIT, DOOM_FRAME, DOOM_QUIT, DOOM_ERROR };     /* a call's result: nothing new, a new picture, the player left */

/* The buttons held, by what they do */
#define DOOM_B_LEFT  1u                                    /* the footswitches */
#define DOOM_B_RIGHT 2u
#define DOOM_B_KNOB  4u
#define DOOM_B_HOME  8u                                    /* (these: not on the Tiny Stomp) */
#define DOOM_B_WEAPON(i) (16u << (i))                      /* the first seven module buttons */

#define DOOM_SND 4096u                                     /* stereo samples at 48 kHz, about 85 ms */
struct doom_call {
    /* the firmware's */
    uint32_t ms;                                           /* 0: the first call */
    uint32_t buttons, wad_size;
    int32_t turn;                                          /* the knob's steps since the last call */
    uint32_t model;                                        /* 1 Dual Stomp, 2 Dual Stomp Lite, 3 Tiny Stomp */
    volatile uint32_t snd_rd;                              /* samples played */
    /* the game's */
    uint32_t state;
    volatile uint32_t snd_wr;                              /* samples written: snd[n % DOOM_SND] */
    char msg[96];                                          /* DOOM_ERROR: why */
    int16_t snd[DOOM_SND][2];
};
_Static_assert(sizeof(struct doom_call) <= 0x8000u, "doom: the call's place");
