@ dmr_ui_input retry guard at J 0x203683cc..0x203683e2: keep retrying while the
@ mode is DV, FM, AM, LSB or USB (was DV or FM only).
        .syntax unified
        .thumb
        ldr     r2, lit                  @ existing literal 0x203e2100 at 0x20368490
        ldrb.w  r3, [r2, #0x28]
        lsrs    r3, r3, #4
        movw    r2, #0x2c3               @ bits 0 (LSB), 1 (USB), 6 (AM), 7 (FM), 9 (DV)
        lsrs    r2, r3
        lsls    r2, r2, #31
        beq     stop_tail                @ 0x2036841e
        nop
        .org 0x20368490 - 0x203683cc
lit:
