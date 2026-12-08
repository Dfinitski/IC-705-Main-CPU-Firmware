# IC-705 J140: band plans of other versions (FD11_A / FD11_E)

Built by `src/main-patches/build_region.py` (+ cave2.S). Base FD11. Confirmed working on the radio.
- 705J140FD11_A.dat marker "Main F1A:" — region 1 (USA), 68–74.8 MHz removed from the list (not an amateur band in the USA)
- 705J140FD11_E.dat marker "Main F1E:" — region 2 (Europe)
- Patches 1–6 below. For transmit stay within the operator's licence.

## How it works
- J region function 0x200984a0 = `mov r0,#0; bx lr` (hard-wired 0). E 0x20098408 reads option bits 1..4 of 0x203804c2 (from radio memory, address 0x3fc81) through the map 0x2030091c = 00 01 02 02 03 04.
- Receive tables J 0x20300830 = E 0x203008f4 (identical; regions 1..3: 0.03-200, 400-470 MHz).
- Transmit tables J 0x20300844: regions 1..3 are EMPTY → just changing 0→1/2 would block all transmit. E 0x20300908 has the full lists, copied in.
- The J band-edge list 0x203007ac (132 bytes) is used only in region 0 → freed for the E list.
- Extended transmit outside the amateur bands (E140 option levels 0/1: 0.1–74.8, 118–174, 400–470 MHz) is NOT ported.

## Auto repeater
- RAM 0x203870c8 (4 bands × 3 entries × 10 bytes: direction 1=−, 2=+; u32 start; u32 end), EEPROM 0x370e0.
- Factory tables: region 0 → 439–440 (−); else → 51.62–54, 145.2–145.5 (−), 146.61–147.0 (−), 147.0–147.39 (+), 442–445 (+), 447–450 (−).
- Offset value is kept per band in the VFO; region defaults at 0x20300aec. The Japanese radio keeps 0 for 2 m, so on a US region the 2 m repeater shift did not engage until patched.

## Patches (_A/_E)
1. 0x200984a0 → `mov r0,#REG`.
2. E TX[REG] written into 0x203007ac, pointer 0x20300844+4*REG → 0x203007ac. For _A, 68–74.8 removed.
3. 0x2007b4d0 `bl 0x2000a67c` → `bl 0x2000a69c`: load the region's factory repeater table into RAM at each start (EEPROM untouched).
4. 0x2000aa54 `beq 0x2000ac00` → nop: apply the shift without the option flag.
5. Region helpers → constants; their bodies (cave2.S) auto-fill the per-band offset default when it still equals the Japanese default.
6. Version marker.

## Status
Confirmed working on the radio: band plans, receive, auto repeater on 2 m and 70 cm (FM), and offset auto-fill. Test transmit only into a dummy load; stay within your licence.
