/* SPDX-License-Identifier: MIT */
/* QEMU MPS2 AN505 secure aliases. */
ENTRY(Reset_Handler)

MEMORY
{
    ROM (rx)  : ORIGIN = 0x10000000, LENGTH = 1M
    RAM (rwx) : ORIGIN = 0x38000000, LENGTH = 512K
}

__StackTop = ORIGIN(RAM) + LENGTH(RAM);

SECTIONS
{
    .text :
    {
        KEEP(*(.isr_vector))
        *(.text .text.* .rodata .rodata.*)
    } > ROM

    .ARM.extab : { *(.ARM.extab*) } > ROM
    .ARM.exidx :
    {
        __exidx_start = .;
        *(.ARM.exidx*)
        __exidx_end = .;
    } > ROM

    .data :
    {
        . = ALIGN(8);
        __data_start__ = .;
        *(.data .data.*)
        __data_end__ = .;
    } > RAM AT > ROM
    __data_load__ = LOADADDR(.data);

    .bss (NOLOAD) :
    {
        . = ALIGN(8);
        __bss_start__ = .;
        *(.bss .bss.* COMMON)
        . = ALIGN(8);
        __bss_end__ = .;
    } > RAM
    end = .;
    _end = .;
}
