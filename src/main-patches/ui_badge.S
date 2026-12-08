@ dmr_mode_text(dst, mode, data) at J 0x203681b0..0x2036820c: text of the mode button.
@   DMR/YSF/P25 active, FM, DATA off -> "DMR" / "YSF" / "P25" (table at 0x20368ea8)
@   FreeDV active, LSB or USB        -> name the module puts in status.source_id
@                                       ("700D", "700E", "1600"); stock text while it is empty
@   otherwise                        -> stock text
@ Returns the character count (counted string, as the stock function does).
        .syntax unified
        .thumb
        push    {r4, r5, r6, lr}
        mov     r5, r0
        mov     r6, r1
        mov     r4, r2
        bl      active_fn                @ 0x20368054
        cbz     r0, stock
        ldr     r3, status_lit           @ 0x2036910c
        ldr     r2, [r3]                 @ enabled
        cmp     r2, #3
        bhi     fdv
        cmp     r6, #7
        bne     stock
        cbnz    r4, stock
        ldr     r3, names_lit            @ 0x20368ea4 + 4*enabled
        add     r3, r3, r2, lsl #2
        movs    r1, #0
        b       copy
fdv:    cmp     r6, #1
        bhi     stock
        adds    r3, #12                  @ status.source_id: 4-char mode name, NUL in talkgroup
        movs    r1, #0xff                @ still unset (station fills 0xff): stock text
copy:   movs    r0, #0
1:      ldrb    r2, [r3, r0]
        cbz     r2, 2f
        cmp     r2, r1
        beq     2f
        strb    r2, [r5, r0]
        adds    r0, #1
        b       1b
2:      cbz     r0, stock
        pop     {r4, r5, r6, pc}
stock:  mov     r2, r4
        mov     r1, r6
        mov     r0, r5
        ldr     r3, stock_lit
        pop     {r4, r5, r6, lr}
        bx      r3
        .balign 4
status_lit: .word 0x2036910c
names_lit:  .word 0x20368ea4
stock_lit:  .word 0x20178938
end:
