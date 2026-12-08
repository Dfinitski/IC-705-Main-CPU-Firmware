@ FDVRX.BIN: A32 entry stubs at the offsets the BI1BIF DV station calls
@ (same ABI as DMRRX.BIN). The module body is Thumb-2; 'ldr pc' interworks.
        .syntax unified
        .arm
        .macro stub sec, target
        .section \sec,"ax"
        ldr     pc, 1f
1:      .word   \target
        .endm
        stub .e_switch, fdv_switch       @ +0x188  CORE_SWITCH(mode)
        stub .e_input,  fdv_input        @ +0x21C  CORE_INPUT(pcm, gen, tag)
        stub .e_work,   fdv_work         @ +0x294  CORE_WORK()
        stub .e_status, fdv_status       @ +0x6E8  CORE_STATUS(&status)
        stub .e_pull,   fdv_pull6        @ +0x1080 AUDIO_PULL6(pcm)
