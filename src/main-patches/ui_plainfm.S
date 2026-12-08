@ UI plain_fm() at J 0x20368034 ("is the radio in the mode this DV module needs?").
@ r4 = UI state at both call sites; [r4,#1] = wanted DV mode.
@   wanted 1..3 (DMR/YSF/P25): FM with DATA off
@   wanted 4..  (FreeDV):      LSB or USB, any DATA
        .syntax unified
        .thumb
        ldr     r2, lit                  @ 0x203e2110
        ldrh    r3, [r2, #0x18]          @ mode byte | data byte << 8
        and     r3, r3, #0x1f0
        ldrb    r2, [r4, #1]
        cmp     r2, #3
        ite     hi
        bichi   r3, r3, #0x110           @ FreeDV: 0 for LSB/USB
        eorls   r3, r3, #0x70            @ DMR:    0 for FM, DATA off
        rsbs    r0, r3, #0
        adcs    r0, r3                   @ r0 = (r3 == 0)
        bx      lr
        .balign 4
lit:    .word   0x203e2110
