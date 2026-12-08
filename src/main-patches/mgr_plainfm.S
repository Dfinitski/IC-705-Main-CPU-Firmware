@ APRS manager plain_fm body at J 0x202e7490 (ARM): accept FM (no DATA) or USB-D.
        .syntax unified
        .arm
        ldrh    r3, [r2, #0x28]
        and     r3, r3, #0x1f0
        cmp     r3, #0x70
        cmpne   r3, #0x110
        bne     fail_ret                 @ 0x202e7504
        nop
        nop
