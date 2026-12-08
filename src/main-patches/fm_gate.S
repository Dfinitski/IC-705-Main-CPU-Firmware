        .syntax unified
        .arm
        cmp     r6, #3
        movhi   r0, #1
        bxhi    lr
        ldr     r2, fm_lit
        ldr     pc, resume_lit
