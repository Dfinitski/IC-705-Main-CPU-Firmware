# IC-705 FreeDV module — status

- **Current release (2026-12-07): firmware FD11 + module FDV19 — receive only.** Transmit was tried (FDV12–FDV18) and dropped: the IC-705's DSP gives the CPU the internal microphone only mixed into what is being transmitted, so FreeDV voice transmit is not possible without a Bluetooth headset. Details: `IC705_FreeDV_TX_Log.md`.
- FDV19 (sha256 1cecdc88…d522). In FreeDV the firmware's DV TX guard blocks PTT, as for DMR. The module patches nothing in the transmitter.
- Confirmed on the radio: FreeDV receive (FD7+), activation/exit scheme (FD9), mode name on the mode button with immediate redraw (FDV15+). The mode button's width is the radio's own layout.

## Layout since FD8: two module files
- **C:\IC-705\DMRRX.BIN** — the original BI1BIF 1.8.1 DMR/YSF/P25 module (48bef243…bbd0). Loaded by the stock path and checked by the stock SHA-256.
- **C:\IC-705\FDVRX.BIN** — the FreeDV module. Same size/ABI constants as DMRRX.BIN (RES 0x297CA, IMAGE 0x293A8, MEM 0x41E18, 529 relocs). The firmware only checks that it starts with the word "AFDV" (0x56444641).
- Consequence: FDVRX.BIN can be rebuilt without reflashing the radio.

## Activation scheme
The DV key in the MODE menu does the following:
- **LSB / USB / CW / other:** stock D-STAR.
- **FM:** starts DMR (mode 1). Next presses go YSF → P25 → stop + D-STAR.
- **AM:** `mode_select(2,0)` picks SSB by the stock band rule (LSB below 10 MHz, USB above; also the FreeDV convention). FreeDV then starts (mode 4). Next presses cycle 700D → 700E → 1600 → …

Leaving (since FD9):
- **FreeDV:** the SSB key in the MODE menu stops FreeDV, closes the menu and keeps the sideband. FM / CW / RTTY / AM also stop it.
- **DMR/YSF/P25:** stop when the radio leaves FM with DATA off, as in the BI1BIF original.
- Side effect: FreeDV on the non-default sideband is not reachable from the keys.

Indication:
- **Mode button:** DMR / YSF / P25 in FM as before. With FreeDV active in LSB/USB it shows the 4-character name the module puts in `status.source_id` (LE bytes, terminated by `status.talkgroup = 0`). The module asks for a redraw by spoiling the drawn copy of the display model: bytes 0x204bd690+0x49 (mode, compared by the mode button 0x2015c980) and +0x4c (compared by the FIL button 0x2015ce04, drawn right after) set to the complement of the model 0x204bab5c, six times 40 ms apart, only when the firmware was recognised (`fw_ok`).
- **Status row:** "SNR 6dB CALL" in sync, "no sync, in -42dB" otherwise, "no RAM Nk" on allocation failure.

## History
- **FD1–FD3:** wrong trigger logic (USB-D detection, APRS-manager patch).
- **FD4 (on air):** FreeDV worker hung in its first CORE_WORK.
- **FD5:** LSB/USB both accepted. Never flashed.
- **FD6:** module fixes. The radio did not accept the slot (see packing rule).
- **FD7 (on air):** FreeDV works. DMR via a chain loader inside the FreeDV module froze the radio.
- **FD8 (on air):** two files and resident helpers; all worked.
- **FD9 (on air):** SSB key leaves FreeDV; plain_fm mode-aware. Confirmed.
- **FD10/FD11:** mode name on the mode button; row without the mode name.
- **FDV12–FDV18 (module only):** transmit attempts and microphone experiments — see the TX log.
- **FDV19 (module only):** receive-only release. Kept from the TX work: integer decimator (Q15, doubled history), integer VQ search, `-fcx-limited-range`, word-wise memcpy/memset, mode-button redraw. Source of the TX experiments kept as `fdvrx_tx_experiments.c`.

## Packing rule (FD6 slot rejection)
- splice_repack used to keep the old header csz when the stream got shorter, leaving FF bytes inside the stream.
- Builds with an FF suffix of 0, 1 or 2 booted. FD6 had 8 and was rejected.
- Repacking with csz = exact stream length fixed it. splice_repack.py now always does this; build_fw.py asserts `ff_suffix_bytes == 0`.

## Module bugs found after FD4 (fixed since FD6)
1. **sqrt self-loop:** `__builtin_sqrtf` inside `sqrtf()` compiled to `b sqrtf` on ARM. Fix: inline `vsqrt`, `-fno-math-errno`, build-time self-call scan.
2. **Stack overflow:** 700D needed 16.4 KB on the 16 KiB worker stack. VLAs moved to transient heap blocks / shared scratch; worst case now 8.5 KB.
3. The FD6/FD7 chain loader is gone; why it froze the radio was never found. RTX threads run privileged (os_flags at 0x2030bf20 = 1).

## Test method
- The module is built as a freestanding **ILP32 i386** program with the radio's four heap region sizes and a painted 16 KiB worker stack (see `fdv/m32` in the working tree): sim32 (receive), simtx (transmit) and instrumented copies; prof.sh / proftx.sh print the deepest stack chain. The size of heap region 0 is taken from the ARM link (`-DFDV_HEAP0`).
- FDV19 in simulation: heap peak 88.7 / 59.4 / 80.4 KB (700D / 700E / 1600) of 106 KB, stack ≤ 8.5 KB, no malloc failures; BER equals stock freedv_rx.
- arm/build.sh checks: no VFP/NEON in interrupt-context functions, interrupt handlers call nothing but fifo_push, no self-calling runtime function.
- Receive CPU share on the radio: 28–60 %, usually 32 %.

## FD11 firmware patches (J AL6 main), built by src/main-patches/build_fw.py
- **UI plain_fm** at 0x20368034 (ui_plainfm.S), mode-aware via wanted = [r4,#1]: wanted ≤ 3 needs FM with DATA off; wanted ≥ 4 needs LSB/USB.
- **Mode-button text** dmr_mode_text at 0x203681b0..0x2036820c (ui_badge.S, exactly 92 B).
- **DV-key block** at 0x20368274 (36 B, ui_touch.S): FM → start; AM → `bl ssb_select` + r5=3; otherwise `bl stop` + b 0x203682f4.
- **Key rows while a module is active** (ui_keys.S) at 0x2036830c..0x20368332.
- **Retry guard** at 0x203683cc.
- **Reason strings** at 0x20368eb4 (table 0x20368f50).
- **Resident helpers** (resident.S) at 0x20368ed4..0x20368f34: fm_gate, dv_open (opens FDVRX.BIN for modes > 3), ssb_select, dv_match (first word == "AFDV").

## Files (SD folder IC-705), current
- **705J140FD11.dat:** marker "Main F11:" (built from 705J140AL6.dat by build_fw.py — not redistributed; see /firmware).
- **FDVRX.BIN:** FDV19 1cecdc88…d522 (receive only).
- **DMRRX.BIN:** original BI1BIF (48bef243…bbd0).

## Open questions
- FreeDV audio quality and sync on real signals.
- int16 newamp1 codebook: waveform differs from the float decode after ~3 s; band energies match within 0.7 dB.
- Transmit would be possible with an Icom VS-3 Bluetooth headset (its audio passes through the CPU).
