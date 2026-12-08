@ dmr_ui_touch DV-key decision at J 0x20368274..0x20368298 (36 bytes).
@   running P25 (3)      -> stop + stock DV key
@   running anything     -> next mode (DMR->YSF->P25, FreeDV 700D->700E->1600->...)
@   FM  (idle)           -> DMR  (wanted 1; stock path re-selects FM, DATA off)
@   AM  (idle)           -> FreeDV (switch to USB, wanted 3+1 = 4)
@   any other mode       -> stop + stock DV key (D-STAR)
        .syntax unified
        .thumb
        ldr     r5, [r0]
        cmp     r5, #3
        beq     stopft
        cbnz    r5, start
        ldr     r3, lit                  @ existing literal 0x203e2100 at 0x20368344
        ldrb.w  r3, [r3, #0x28]
        lsrs    r3, r3, #4
        cmp     r3, #7                   @ FM
        beq     start
        cmp     r3, #6                   @ AM
        beq     am
stopft: bl      stop_fn                  @ stop() 0x203680e4
        .short  0xe030                   @ b.n 0x203682f4: tail into stock ft_touch()
am:     bl      to_usb_fn
        movs    r5, #3
start:
        .org 0x20368344 - 0x20368274
lit:
