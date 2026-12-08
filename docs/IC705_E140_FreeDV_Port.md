# IC-705 E140 (American/European radio): FreeDV RX port — WORKS (confirmed)

FreeDV receive ported to the E-version radio, base 705E140AL6.dat (BI1BIF 1.8.1 + autolevel). Confirmed working on an E radio.
Built by `src/main-patches/build_e_fw.py` + `hbuild.py` + `mapper.py`.
- 705E140FD11.dat marker "Main F11:", 336 changed main bytes, bootstrap untouched.
- FDVRX.BIN E module (built with -DE140).
- DMRRX.BIN — SAME as J140 (modules link at 0x20700000; E140 hash slot = J140).

## Method
- E140 data region = J140 (display 0x204bab5c/0x204bd690, audio 0x20401b6c/bb4/d34, flags, MYCALL, TICKS) → the module is almost unchanged.
- Resident block: code +0x560, strings/tables/hash +0x570 (the extra 0x10 bytes appear near 0x20368e6e). Firmware functions shift per-address (−0xf0…+0xe4); mapped from E's own literal pools (mapper.py) and cross-checked by code context.
- Boundary +0x560/+0x570: ≤0x20368e60 → +0x560; ≥0x20368e6e → +0x570.

## Address map (J→E), verified
- fm_gate 0x20369444, dv_open 0x20369458, ssb_select 0x20369478, dv_match 0x20369488 (E resident).
- Station literals E: 0x20368f3c→fm_gate, 0x20368f50→dv_open, 0x20368f60→dv_match|1.
- resume plain_fm 0x202e7490→0x202e7570. sd_open 0x2023fec8→0x2023ffac. mode_select 0x20080a34→0x2008099c. active helper 0x20178938→0x20178a1c.
- Strings 0x20369424, RES_AT 0x20369444, strtab 0x203694c0, DMR table 0x20369418, FDVRX path 0x20369464, hash slot 0x203695f4.

## E-module fingerprint (fdvrx.c, #ifdef E140), disassembly-verified
U32(0x20369780)==0x20369668, U32(0x20368cb8)==0x20127b5c, U32(0x20369730)==0xe59f0048. Only gates the mode-button redraw; receive does not depend on it.

## Verification (bench, then radio)
- All "old byte" asserts in build_e_fw.py passed (addresses correct).
- Each helper slice and the J module were reproduced byte-for-byte before building E; E differs only by remapped addresses/fingerprint.
- E resident block disassembled = J FD11 logic.
- Image decodes back to the exact patched main.
- Confirmed working on an E radio.

## IC-705 line (all confirmed on radio)
- Japanese (J140): 705J140FD11.dat — BI1BIF 1.8.1 + autolevel + FreeDV RX. Region variants _A/_E — see `IC705_Region_Bands.md`.
- American (E140): 705E140FD11.dat — same + FreeDV RX (this port).
