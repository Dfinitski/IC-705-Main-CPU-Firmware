@ IC-705 J140 (BI1BIF v1.8.1 base): spectrum scope automatic level, MicronSDR "bottom = noise".
@ Replaces the stock A32 converter at 0x201202D0 (sole caller 0x201203C4 becomes BLX -> Thumb).
@   stock: out[i] = clamp(raw[i] + REF/5 - 80, 0, 160)       raw: 2 x 9-bit points per word
@   new:   out[i] = clamp(raw[i] + REF/5 - 80 - floor, 0, 160)
@   floor: 20th percentile of the 476 raw points (bisection), ~8-frame mean (Q4), applied with
@          3 dB hysteresis, 20 % of the distance per frame, 0.1..2 dB per step; frozen during TX.
@   => REF is a constant on the scale: REF 0 dB = noise floor on the bottom line.
        .syntax unified
        .cpu cortex-a9
        .thumb
        .text
        .global scope_convert
        .thumb_func
scope_convert:
        push    {r4-r7, lr}
        ldr     r4, =0x20498F04         @ RAW: 238 words
        ldr     r7, =0x20820380         @ state {f, b, mov}, zero-initialised RAM
        ldr     r0, =0x203806F4         @ TX status, bit 7
        ldrb    r0, [r0]
        tst     r0, #0x80
        bne     apply
        movs    r1, #0                  @ lo
        movw    r2, #511                @ hi
bis:    cmp     r1, r2
        bhs     found
        adds    r3, r1, r2
        lsrs    r3, r3, #1              @ mid
        movs    r5, #0                  @ count <= mid
        movs    r6, #0
cnt:    ldr     r0, [r4, r6]
        ubfx    r12, r0, #8, #9
        cmp     r12, r3
        it      ls
        addls   r5, #1
        ubfx    r12, r0, #17, #9
        cmp     r12, r3
        it      ls
        addls   r5, #1
        adds    r6, #4
        cmp     r6, #952
        bne     cnt
        cmp     r5, #96
        ite     hs
        movhs   r2, r3
        addlo   r1, r3, #1
        b       bis
found:  lsls    r1, r1, #4              @ p (Q4)
        ldm     r7, {r2, r3, r5}        @ f, b, mov
        cbnz    r3, started
        orr     r3, r1, #1
        mov     r2, r3
started:
        subs    r0, r1, r2
        add     r2, r2, r0, asr #3      @ f += (p - f) / 8
        subs    r0, r2, r3              @ e = f - b
        eor     r6, r0, r0, asr #31
        sub     r6, r6, r0, asr #31     @ |e|
        cmp     r6, #96                 @ > 3 dB: start moving
        it      hi
        movhi   r5, #1
        cmp     r6, #10                 @ < 0.3 dB: stop
        it      lo
        movlo   r5, #0
        cbz     r5, store
        movs    r6, #13
        muls    r6, r0, r6
        asrs    r6, r6, #6              @ d ~ 0.2 e
        ssat    r6, #7, r6              @ |d| <= 2 dB
        adds    r12, r6, #2
        cmp     r12, #5
        bhs     step
        movs    r6, #3                  @ |d| >= 0.1 dB
        cmp     r0, #0
        it      le
        mvnle   r6, #2
step:   add     r3, r6
store:  stm     r7, {r2, r3, r5}
apply:  ldr     r3, [r7, #4]            @ b
        ldr     r0, =0x203E1BB6         @ REF (stock record 0x203E1B30 + 134)
        ldrh    r0, [r0]
        movw    r1, #0xCCCD
        muls    r0, r1, r0
        lsrs    r0, r0, #18             @ REF / 5
        subs    r0, #80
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
