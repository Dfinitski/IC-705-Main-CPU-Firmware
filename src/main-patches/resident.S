@ FD8 resident helpers, placed in the DV reason-string area of the J140 station
@ (0x20368eb4..0x20368f39). r6 = requested DV mode in dmr_rx_set_enabled
@ (1..3 DMR/YSF/P25, 4.. FreeDV) at every call site used here.
        .syntax unified
        .section .text
        .org 0                           @ = 0x20368ed4
        .arm
        .global fm_gate, dv_open, ssb_select, dv_match
fm_gate:                                 @ replaces factory_fm_available()
        cmp     r6, #3
        movhi   r0, #1                   @ FreeDV does not need the FM receive path
        bxhi    lr
        ldr     r2, fm_lit               @ stock stub: 0x20368ea0 -> 0x203e2100
        ldr     pc, resume_lit           @             0x20368ea4 -> 0x202e7490
dv_open:                                 @ replaces sd_open(path, 0, &fd)
        cmp     r6, #3
        adrhi   r0, fdv_path             @ FreeDV module file; DMR keeps the stock path
        b       sd_open
fdv_path:
        .asciz  "C:\\IC-705\\FDVRX.BIN"
        .balign 4
        .thumb
        .thumb_func
ssb_select:                              @ AM -> SSB with the stock band rule (LSB < 10 MHz)
        push    {r4, lr}
        ldr     r4, ms_lit
        movs    r0, #2
        movs    r1, #0
        blx     r4                       @ mode_select(2, 0)
        pop     {r4, pc}
ms_lit: .word   0x20080a34
        .thumb_func
dv_match:                                @ replaces dmr_resource_matches(base)
        cmp     r6, #3
        bhi     1f
        ldr     r3, match_lit            @ DMR/YSF/P25: stock SHA-256 of the original DMRRX.BIN
        bx      r3
1:      ldr     r1, [r0]                 @ FreeDV: image must start with "AFDV"
        ldr     r2, magic
        subs    r0, r1, r2
        rsbs    r1, r0, #0
        adcs    r0, r1                   @ r0 = (word == magic)
        bx      lr
        .balign 4
match_lit: .word 0x20368c1d
magic:     .word 0x56444641
end_blob:
