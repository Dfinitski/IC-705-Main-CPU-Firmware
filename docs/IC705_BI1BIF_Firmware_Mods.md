# IC-705 — BI1BIF firmware: base, build pipeline and autolevel mod

Radio: Japanese IC-705, UI English. Base: Icom stock 1.40, then BI1BIF v1.8.1, then own builds.

## Our base build: AL6 (autolevel)
- **705J140AL6.dat** (SHA-256 0d204f87…3581): BI1BIF v1.8.1 + FT8/FT4 English default + spectrum auto level (MicronSDR style) + REF shown as +0.0..+40.0 dB. Confirmed working.
- **705E140AL6.dat** (SHA-256 01c4fba2…d5eb): same for the E (Europe/USA) radio, compact single-part code.
- Version marker: our builds replace the label "Main CPU:" (SET > Others > Information > Version) with "Main ALn:" / "Main F11:" etc.

## Build pipeline facts (verified offline)
- v1.8.1 = Icom stock DAT XOR BI1BIF's published patch.
- `tools/decode_705_main.py` (from the IC-705-Firmware project, stdlib only) extracts bootstrap + main.bin (load 0x20005000, entry 0x20005060).
- BI1BIF main header is 2 words (csz, osz) at flash 0x10000. BI1BIF's LZSS is optimal.
- `splice_repack.py`: re-encode only windows around changes (start at a flag group, end at an original group ≥ change+4096, token count % 8 == 0); the rest of the stream is byte-identical. Header csz updated when growing.
- Flash after the stream: unreferenced old-stream remnant up to FT_ART = 0x218500. J v1.8.1 ends 0x217F26 (1498 B free); E v1.8.1 ends 0x2184C4 (60 B free).
- selected_flash(): *(u8*)0x2038089D ? 0x18000000 : 0x185F0000 (slot A/B flash bases).
- ft_language @ 0x2082510D (payload byte 0x20386DED, J and E): 0 = Chinese, 1 = English.
- Toolchain: clang 18 --target=armv7a-none-eabi -mcpu=cortex-a9 -mthumb. Cortex-A9: no hardware divide.

## Spectrum scope / REF (stock 1.40)
- Converter J 0x201202D0 / E 0x201203B4 (A32, 188 B; sole caller BL at J 0x201203C4 / E 0x201204A8): raw 0x20498F04 = 238 words (9-bit); out 0x204992BC, 475 bytes 0..160; stock offset = REF/5 - 80, REF u16 at 0x203E1B30+134.
- REF encoding: raw = 200 + 10*dB (-20..+20 dB → 0..400), 0.5 dB = 1 point.
- REF text formatter J 0x200918E0 / E 0x20091848 (A32). AL6 patches give "+ 0.0 dB" .. "+40.0 dB".
- TX status: 0x203806F4 bit 7 (CI-V 1C 00).

## Auto level, MicronSDR "bottom = noise" style (AL5/AL6)
- floor = 20th percentile (smallest v with count(points ≤ v) ≥ 96 of 476); f += (16p − f)/8; applied b moves when |f−b| > 3 dB, step ssat7((f−b)*13 >> 6), stops < 10; frozen in TX.
- out = clamp(raw − (b+8)/16 + REF/5, 0, 160): noise height = REF/5 points.
- J AL6: part A Thumb 160 B at 0x201202D0 (caller BLX 0xFAFFFFC1); part B 58 B at 0x20820344; state at 0x20820394.
- E AL6: compact single part, 188 B at 0x201203B4 (successive approximation; REF/5 = REF*205>>10); state at 0x2081FDF0. Bit-exact with the J model (300-frame emulation incl. state).

## DV module / RADE facts
- BI1BIF's DV module = DMRRX.BIN from SD, SHA-256 checked by firmware, linked at 0x20700000.
- RADE (FARGAN) cannot run inside the IC-705 main CPU (needs ~2 MiB; see `IC705_RADE_Port.md`). FreeDV classic modes (700D/700E/1600, codec2 + OFDM) fit the existing 265 KiB DV module budget — this is what FDVRX.BIN does.
