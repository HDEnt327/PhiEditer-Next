OUTPUT_FORMAT(elf32-i386)
ENTRY(tick_hook)
PHDRS
{
    executable PT_LOAD FLAGS(5);
    writable PT_LOAD FLAGS(6);
}
SECTIONS
{
    . = 0x87000;
    .payload : {
        KEEP(*(.entry))
        *(.text .text.*)
        *(.rodata .rodata.*)
        *(.got .got.*)
    } :executable
    . = 0x8f000;
    .state (NOLOAD) : {
        *(.bss .bss.*)
    } :writable
    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) *(.data*) }
    ASSERT(SIZEOF(.payload) <= 0x8000, "Code exceeds its reserved range")
    ASSERT(SIZEOF(.state) <= 0x4000, "State exceeds its reserved range")
}
