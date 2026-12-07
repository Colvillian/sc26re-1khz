MEMORY
{
  FLASH (rx) : ORIGIN = 0x00032380, LENGTH = 0x2000
  RAM  (rw)  : ORIGIN = 0x2001fc00, LENGTH = 0x300
}
SECTIONS
{
  .text : {
    KEEP(*(.entry))
    *(.text .text.*)
    *(.rodata .rodata.*)
    . = ALIGN(4);
  } > FLASH
  .data : { *(.data .data.*) } > FLASH
  .bss (NOLOAD) : { *(.bss .bss.* COMMON) } > RAM
  /DISCARD/ : { *(.ARM.exidx*) *(.ARM.attributes) *(.comment) *(.note*) }
}
ASSERT(SIZEOF(.data) == 0, "no initialised RAM data allowed")
