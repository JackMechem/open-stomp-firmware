/* A shell (osshell_abi.h): code and constants linked at 0, data at OSS_DATA_BASE; as an effect module (sdk/module) */
ENTRY(oss_entry)
SECTIONS
{
    .text 0 : { KEEP(*(.text.oss_entry)) *(.text*) *(.rodata*) . = ALIGN(8); }
    .data 0x10000000 : { *(.data*) . = ALIGN(8); }
    .bss ALIGN(ADDR(.data) + SIZEOF(.data), 64) : { *(.bss*) *(COMMON) . = ALIGN(8); }
    .init_array : { KEEP(*(.init_array*)) }           /* must be empty */
    /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.ARM.attributes) *(.comment) *(.fini_array*) }
}
