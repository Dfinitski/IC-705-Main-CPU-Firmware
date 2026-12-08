@ IC-705 spectrum scope auto level (MicronSDR "bottom = noise"), compact single-part version.
@ Bit-exact with AL6: floor p = smallest v with count(points <= v) >= 96 (20th percentile of 476),
@ f += (p*16 - f)/8, b moves when |f-b| > 96 (3 dB), stops < 10, step ssat7((f-b)*13 >> 6),
@ frozen in TX (0x203806F4 bit 7); out = clamp(raw - (b+8)/16 + REF/5, 0, 160).
        .syntax unified
        .cpu cortex-a9
        .thumb
        .text
        .global scope_convert
        .thumb_func
scope_convert:
        push    {r4-r7, lr}
        ldr     r4, =0x20498F04         @ RAW: 238 words, 2 x 9-bit points
        ldr     r7, =STATE              @ {f, b, mov}
        ldr     r3, [r7, #4]            @ b (kept as is during TX)
        ldr     r0, =0x203806F4         @ TX status
        ldrb    r0, [r0]
        lsls    r0, r0, #24
        bmi     apply
        movs    r1, #0                  @ p
        movs    r2, #1
        lsls    r2, r2, #8              @ step 256
sar:    adds    r3, r1, r2              @ t = p + step
        movs    r5, #0
        movw    r6, #948
cnt:    ldr     r0, [r4, r6]
        ubfx    r12, r0, #8, #9
        cmp     r12, r3
        it      lo
        addlo   r5, #1
        ubfx    r12, r0, #17, #9
        cmp     r12, r3
        it      lo
        addlo   r5, #1
        subs    r6, #4
        bpl     cnt
        cmp     r5, #96
        it      lo
        addlo   r1, r2
        lsrs    r2, r2, #1
        bne     sar
        lsls    r1, r1, #4              @ p (Q4)
        ldm     r7!, {r2, r3, r5}       @ f, b, mov
        subs    r0, r1, r2
        add     r2, r2, r0, asr #3      @ f += (p - f) / 8
        subs    r0, r2, r3              @ e = f - b
        asrs    r1, r0, #31
        adds    r6, r0, r1
        eors    r6, r1                  @ |e|
        cmp     r6, #96
        it      hi
        movhi   r5, #1
        cmp     r6, #10
        it      lo
        movlo   r5, #0
        cbz     r5, store
        movs    r6, #13
        muls    r6, r0, r6
        asrs    r6, r6, #6
        ssat    r6, #7, r6
        add     r3, r6
store:  subs    r7, #12
        stm     r7!, {r2, r3, r5}
apply:  ldr     r0, =0x203E1BB6         @ REF (raw 0..400 = -20..+20 dB)
        ldrh    r0, [r0]
        movs    r1, #205
        muls    r0, r1, r0
        lsrs    r0, r0, #10             @ REF / 5 (exact below 1020)
        adds    r3, #8
        sub     r0, r0, r3, asr #4      @ offset
        add     r5, r4, #952            @ OUT: 475 bytes
        movw    r6, #474
conv:   lsrs    r1, r6, #1              @ C = odd point
        ldr     r1, [r4, r1, lsl #2]
        it      cs
        lsrcs   r1, r1, #9
        ubfx    r1, r1, #8, #9
        add     r1, r0
        usat    r1, #8, r1
        cmp     r1, #160
        it      hi
        movhi   r1, #160
        strb    r1, [r5, r6]
        subs    r6, #1
        bpl     conv
        pop     {r4-r7, pc}
        .ltorg
