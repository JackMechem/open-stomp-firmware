/* The game's image: runs where it is loaded (doom_abi.h). Its variables' first values follow its constants. */
MEMORY
{
    CODE (rx) : ORIGIN = 0x80800000, LENGTH = 0x100000
    VARS (rw) : ORIGIN = 0x80930000, LENGTH = 0x1D0000
}
ENTRY(doom_entry)
SECTIONS
{
    .text : { KEEP(*(.header)) *(.text*) *(.rodata*) . = ALIGN(8); } > CODE
    .ARM.exidx : { *(.ARM.exidx*) *(.ARM.extab*) . = ALIGN(8); } > CODE
    .data : { __data_start = .; *(.data*) . = ALIGN(8); __data_end = .; } > VARS AT > CODE
    __data_load = LOADADDR(.data);
    __image_size = __data_load + SIZEOF(.data) - ORIGIN(CODE);
    .bss (NOLOAD) : { __bss_start = .; *(.bss*) *(COMMON) . = ALIGN(8); __bss_end = .; } > VARS
    .stack (NOLOAD) : { . = ALIGN(8); . += 0x20000; __game_stack = .; } > VARS
    /DISCARD/ : { *(.comment) *(.ARM.attributes) *(.init_array*) *(.fini_array*) *(.init) *(.fini) }
}
