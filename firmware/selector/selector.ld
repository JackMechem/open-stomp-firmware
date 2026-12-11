/* Selector stub: lives in the stock app's zero padding, ITCM 0x3E000..0x3F000 (flash 0x6007E000),
 * reached through the stock app's redirected reset vector. */
MEMORY
{
    STUB  (rwx) : ORIGIN = 0x0003E000, LENGTH = 0x1000
    TRAMP (rwx) : ORIGIN = 0x0003F800, LENGTH = 0x800
    DTCM  (rw)  : ORIGIN = 0x20030000, LENGTH = 0x8000
}
ENTRY(reset_handler)
SECTIONS
{
    .vectors : { KEEP(*(.vectors)) } > STUB
    .config ORIGIN(STUB) + 0x40 : { KEEP(*(.config)) } > STUB
    .text : { *(.text*) *(.rodata*) } > STUB
    .tramp : { __tramp_start = .; KEEP(*(.tramp)) . = ALIGN(4); __tramp_end = .; } > TRAMP AT > STUB
    __tramp_load = LOADADDR(.tramp);
    .data : { *(.data*) } > STUB
    .bss (NOLOAD) : { *(.bss*) *(COMMON) } > DTCM
    /DISCARD/ : { *(.ARM.exidx*) *(.ARM.attributes) *(.comment) }
    __stack_top = ORIGIN(DTCM) + LENGTH(DTCM);
    ASSERT(SIZEOF(.data) == 0, "selector must not have initialised data")
    ASSERT(SIZEOF(.bss) == 0, "selector must not have zero-initialised data")
}
