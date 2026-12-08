@ Region is constant in _A/_E, so the three region helpers become constants and their
@ bodies hold the offset fix (the first try in .rodata at 0x202d7b4c is not executable).
@   0x200984a8 region==0 -> 0;  0x200984d4 region==1 -> REG==1;  0x20098500 region==4 -> 0
@ Fix (called from 0x2000ab94 instead of "ldrb r0,[r6,#5]", r6 = VFO, r7 = direction):
@ on a repeater range, an offset still equal to the Japanese default of its group
@ becomes the default of the current region.
        .arm
        .section .h0,"ax"
h0:     mov     r0, #0
        bx      lr
c1:     cmp     r7, #0
        ldrbeq  r0, [r6, #5]
        bxeq    lr
        push    {r4, lr}
        ldr     r0, [r6]
        bl      band_num
        bl      off_group
        mov     r4, r0
        b       c2
        .section .h1,"ax"
h1:     mov     r0, #IS_US
        bx      lr
c2:     movw    r1, #0x0aec
        movt    r1, #0x2030
        ldr     r1, [r1, r4, lsl #2]
        ldr     r2, [r6, #0xa]
        cmp     r2, r1
        bne     c3e
        mov     r0, r4
        bl      off_default
        b       c3
        .section .h4,"ax"
h4:     mov     r0, #0
        bx      lr
c3:     str     r0, [r6, #0xa]
c3e:    ldrb    r0, [r6, #5]
        pop     {r4, pc}
