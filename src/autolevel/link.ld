SECTIONS {
  .text    0x201202D0 : { partA.o(.text) }
  .tailcode 0x20820344 : { partB.o(.tailcode) }
}
