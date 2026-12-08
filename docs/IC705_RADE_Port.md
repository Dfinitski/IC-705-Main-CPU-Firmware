# IC-705: FreeDV RADE receive — feasibility (not pursued)

Investigation of running RADE (ML-based FreeDV) inside the IC-705 main CPU. Conclusion: not feasible in memory; FreeDV classic modes were used instead (see `IC705_FreeDV_RX.md`).

## Result: NOT FEASIBLE in memory
- On-radio benchmark showed "RADE BM ERR NO RAM FOR WEIGHTS H 30K": after the DV module (265 KiB) loads, the largest free radio_alloc block is ~30 KiB.
- Needed: FARGAN int8 811 KB + float 61 KB, RADE decoder int8 835 KB + float 321 KB + int 64 KB ≈ 2.1 MB. Already int8; no meaningful reduction without retraining.
- SRAM map (10 MiB on-chip, no SDRAM): main image 0x20005000..0x20387B40 (~3.5 MiB); stock .bss ~4.6 MiB (fragmented, no 2 MiB region); radio_alloc heap ~720 KiB (mostly in use); LCD buffers 0x20900000..0x209F3380.
- Weights cannot run from SPI NOR XIP: FARGAN reads ~3 MB of weights per 10 ms frame (~300 MB/s), far above quad-SPI bandwidth.
- Alternatives: RADE on an external device via the IC-705 USB/WLAN audio; or FreeDV classic modes (codec2 + OFDM) inside the DV module budget — chosen.

## BI1BIF DV module ABI (confirmed on air) — reused by FDVRX.BIN
- Card C:\IC-705\DMRRX.BIN, RESOURCE_BYTES 169930 (0x297CA), IMAGE_BYTES 0x293A8, 529 u16 word relocations after the image, MEM_BYTES 0x41E18 (loader zeroes IMAGE..MEM), LINK_BASE 0x20700000, 64-byte aligned radio_alloc block.
- SHA-256 of the whole card checked against 8 words at 0x20369084. Changing only this slot lets any same-size card run; FDVRX.BIN instead carries the "AFDV" header the firmware checks.
- Entries (A32, blx image+off): +0x188 switch(mode), +0x21C input(pcm36, gen, tag), +0x294 work() in the worker thread (16 KiB stack), +0x6E8 status(&status), +0x1080 pull6(pcm) → sample count.
- status struct {enabled, phase, color_code, source_id, talkgroup, sample_blocks, varying_blocks, decoded_samples, playback_samples, char row[48]}.
- Firmware services: radio_alloc 0x20127A28, radio_free 0x20127A78, sd_open 0x2023FEC8, sd_read 0x2023FF00, sd_close 0x2023FEE4. RTX tick 0x20381E08 (~1 ms).
- DV input is SSI0 slot PCM (36 samples/block, 48 kHz) at 0x204014A2 + 72*slot.
- RTX context switch saves/restores d16-d31, so NEON is safe in threads.

## Build notes
- clang 18, -marm -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -mno-movt (word relocations only); relocations found by linking at 0x20700000 and 0x20710000 and diffing; padded to 529.
- Own freestanding runtime (fdvlibc.c): mem*, bump malloc, aeabi div, exp/log/pow/floor.
