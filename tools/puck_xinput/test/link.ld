MEMORY { CODE (rx) : ORIGIN = 0, LENGTH = 0x40000  RAM (rw) : ORIGIN = 0x20100000, LENGTH = 0x100000 }
SECTIONS {
  .vectors 0x0 : { KEEP(*(.vectors)) }
  .tr_c650 0xc650 : { KEEP(*(.tr_c650)) }
  .tr_e1b4 0xe1b4 : { KEEP(*(.tr_e1b4)) }
  .tr_faa0 0xfaa0 : { KEEP(*(.tr_faa0)) }
  .tr_ffbc 0xffbc : { KEEP(*(.tr_ffbc)) }
  .tr_1abb8 0x1abb8 : { KEEP(*(.tr_1abb8)) }
  .tr_1f9cc 0x1f9cc : { KEEP(*(.tr_1f9cc)) }
  .tr_1fae8 0x1fae8 : { KEEP(*(.tr_1fae8)) }
  .tr_1fc1a 0x1fc1a : { KEEP(*(.tr_1fc1a)) }
  .tr_200c6 0x200c6 : { KEEP(*(.tr_200c6)) }
  .tr_200ce 0x200ce : { KEEP(*(.tr_200ce)) }
  .tr_2011a 0x2011a : { KEEP(*(.tr_2011a)) }
  .tr_235d0 0x235d0 : { KEEP(*(.tr_235d0)) }
  .tr_a366 0xa366 : { KEEP(*(.tr_a366)) }
  .tr_a478 0xa478 : { KEEP(*(.tr_a478)) }
  .tr_b3a0 0xb3a0 : { KEEP(*(.tr_b3a0)) }
  .blob 0x32380 : { KEEP(*(.blob)) }
  .text 0x34000 : { *(.text*) *(.rodata*) }
  .data 0x38000 : { *(.data*) }
  .bss : { *(.bss*) *(COMMON) }
}
