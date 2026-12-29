ENTRY(Reset_Handler)

MEMORY {
  FLASH (rx) : ORIGIN = 0x08000000, LENGTH = 0x00200000
  RAM (rwx) : ORIGIN = 0x20000000, LENGTH = 0x00040000
}

_estack = ORIGIN(RAM) + LENGTH(RAM);

SECTIONS {
  .text : {
    KEEP(*(.isr_vector))
    *(.text)
    *(.text.*)
    *(.rodata)
    *(.rodata.*)
    _sidata = LOADADDR(.data);
  } > FLASH

  .data : {
    _sdata = .;
    *(.data)
    *(.data.*)
    *(COMMON)
    _edata = .;
  } > RAM AT> FLASH

  .bss : {
    _sbss = .;
    *(.bss)
    *(.bss.*)
    *(COMMON)
    _ebss = .;
  } > RAM

  .stack : {
    . = ALIGN(8);
    . = . + 0x400;
  } > RAM
}
