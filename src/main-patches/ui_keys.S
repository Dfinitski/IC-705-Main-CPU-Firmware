@ MODE-menu keys while a DV module is active (replaces the tap-on-notice code
@ at J 0x2036830c..0x20368336). Entered from 0x203682ee with r5 = x-10 (<= 83),
@ r6 = y, r4 = UI state. Key rows: SSB/CW/RTTY/AM at y 171..213, FM/DV at 220..262.
        .syntax unified
        .thumb
        .org 0x00                        @ 0x20368250
ret1:
        .org 0x3c                        @ 0x2036828c
stopft:
        .org 0xa4                        @ 0x203682f4
ft:
        .org 0xbc                        @ 0x2036830c
        subs    r6, #171
        cmp     r6, #42
        bls     ssbkey
        subs    r6, #49                  @ y - 220
        cmp     r6, #42
        bls     stopft                   @ FM key: stop, then the stock key (0x2036828c)
        b       ft                       @ 0x203682f4: stock touch handler
ssbkey: ldrb    r3, [r4, #1]             @ wanted
        cmp     r3, #3
        bls     ft                       @ DMR: stock SSB key; leaving FM stops it
        movs    r0, #1                   @ FreeDV: SSB key = leave FreeDV, keep the sideband
        strb    r0, [r4, #0xc]           @ held
        ldr     r3, beep_lit             @ 0x2036835c -> beep
        blx     r3
        bl      stop_fn                  @ 0x203680e4
        ldr     r3, pop_lit              @ 0x20368348 -> mode_pop (close the MODE menu)
        blx     r3
        b       ret1                     @ 0x20368250: return 1 (touch consumed)
        .org 0xf8                        @ 0x20368348
pop_lit: .word 0
        .org 0x10c                       @ 0x2036835c
beep_lit: .word 0
