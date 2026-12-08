/* FDVRX.BIN layout. Loader constants are DMRRX.BIN's: image <= 0x293A8 bytes,
   memory 0x41E18 bytes; the station owns three words at fixed offsets. */
ENTRY(fdv_work)
SECTIONS {
  .head BASE : { __image_start = .; LONG(0x56444641) LONG(0) }   /* "AFDV", reloc dummy word at +4 */
  .e0 BASE + 0x188  : { KEEP(*(.e_switch)) }
  .e1 BASE + 0x21C  : { KEEP(*(.e_input)) }
  .e2 BASE + 0x294  : { KEEP(*(.e_work)) }
  .e3 BASE + 0x6E8  : { KEEP(*(.e_status)) }
  .e4 BASE + 0x1080 : { KEEP(*(.e_pull)) }
  .text BASE + 0x1100 : { *(.text .text.*) }
  .rodata : { *(.rodata .rodata.*) }
  .data : { *(.data .data.*) . = ALIGN(16); __image_end = .; }
  .bss (NOLOAD) : { *(.bss .bss.* COMMON) . = ALIGN(16); __heap0 = .; }
  .v_mode BASE + 0x293C0 (NOLOAD) : { KEEP(*(.v_mode)) }
  .v_tune BASE + 0x2C6A8 (NOLOAD) : { KEEP(*(.v_tune)) }
  .v_prod BASE + 0x2EED8 (NOLOAD) : { KEEP(*(.v_prod)) }
  /DISCARD/ : { *(.ARM.exidx* .ARM.attributes .comment) }
}
__heap0_end = BASE + 0x293C0;
__heap1 = BASE + 0x293D0;  __heap1_end = BASE + 0x2C6A0;
__heap2 = BASE + 0x2C6B0;  __heap2_end = BASE + 0x2EED0;
__heap3 = BASE + 0x2EEE0;  __heap3_end = BASE + 0x41E00;
ASSERT(__image_end <= BASE + 0x293A8, "image too large for the DV loader")
ASSERT(__heap0 <= __heap0_end, "bss overlaps CORE_MODE")
