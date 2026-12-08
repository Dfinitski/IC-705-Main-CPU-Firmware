        .syntax unified
        .cpu cortex-a9
        .thumb
        .section .tailcode,"ax"
        .global scope_apply
        .thumb_func
scope_apply:                            @ in: r0 = REF term, r3 = b (Q4), r4 = RAW
        adds    r3, #8
        sub     r0, r0, r3, asr #4      @ offset
        add     r5, r4, #952            @ OUT: 475 bytes
        movs    r6, #0
        movw    r7, #475
conv:   lsrs    r1, r6, #1
        ldr     r1, [r4, r1, lsl #2]
        tst     r6, #1
        ite     eq
        ubfxeq  r1, r1, #8, #9
        ubfxne  r1, r1, #17, #9
        add     r1, r0
        usat    r1, #8, r1
        cmp     r1, #160
        it      hi
        movhi   r1, #160
        strb    r1, [r5, r6]
        adds    r6, #1
        cmp     r6, r7
        bne     conv
        pop     {r4-r7, pc}
        .ltorg
