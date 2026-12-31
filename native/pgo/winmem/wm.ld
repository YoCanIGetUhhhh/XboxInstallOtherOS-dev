ENTRY(_start32)
SECTIONS { . = 0xffffffff80100000; .all : AT(0x100000) { *(.boot) *(.text*) *(.rodata*) *(.data*) } .bss : { *(.bss*) *(COMMON) } _end = .; }
