/* Trampolines, linked to run from ITCM 0x3F800: above the 0x3F000-byte boot-copy window, so they
 * survive overwriting ITCM 0..0x3F000. They use no stack. */
    .syntax unified
    .thumb
    .section .tramp, "ax"

/* tramp_copy(src, len): copy len bytes (multiple of 4) from flash src to ITCM 0, enter *(u32*)4 */
    .global tramp_copy
    .thumb_func
tramp_copy:
    movs r2, #0
1:  ldr  r3, [r0], #4
    str  r3, [r2], #4
    subs r1, r1, #4
    bne  1b
    dsb
    isb
    cpsid i
    movs r0, #4
    ldr  r0, [r0]
    blx  r0
2:  b    2b

/* tramp_stock(pad_start, pad_end, entry): zero [pad_start, pad_end) (this stub's home, zero in
 * the stock image), put entry back as the reset vector at ITCM 4, enter it like the boot program */
    .global tramp_stock
    .thumb_func
tramp_stock:
    movs r3, #0
3:  str  r3, [r0], #4
    cmp  r0, r1
    blo  3b
    movs r0, #4
    str  r2, [r0]
    dsb
    isb
    cpsid i
    blx  r2
4:  b    4b
