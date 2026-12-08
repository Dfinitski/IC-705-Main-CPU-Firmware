@ Select SSB for FreeDV with the stock band rule (LSB below 10 MHz, USB above),
@ which is also the FreeDV sideband convention. Thumb.
        .syntax unified
        .thumb
        push    {r4, lr}
        ldr     r4, ms_lit               @ mode_select (ARM)
        movs    r0, #2
        movs    r1, #0
        blx     r4                       @ MODE > SSB
        pop     {r4, pc}
        .balign 4
ms_lit: .word   0x20080a34
        .space  20
