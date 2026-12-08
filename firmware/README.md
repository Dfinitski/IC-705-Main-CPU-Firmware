# Firmware

## Why there are no `.dat` files here

A flashable `.dat` is ~12 MB of **Icom's proprietary firmware**; our changes are only a few hundred
bytes. Publishing the full image would redistribute Icom's copyrighted code, so this repository ships
**our changes as source and build scripts** instead — the same approach the BI1BIF project uses
(it publishes XOR patches, not Icom's image). You rebuild the flashable image from a base you already
have on your own radio / SD card.

## What is here

- `FDVRX_J140.BIN` — FreeDV receive module for the Japanese (J140) radio. **Our own code**
  (Codec2 + OFDM, see `../src/freedv-module`); contains no Icom firmware. Copy it to `IC-705\FDVRX.BIN`.
- `FDVRX_E140.BIN` — the same module built for the E (USA/Europe) radio.

## The build chain (how to get a flashable image)

Each layer takes the previous `.dat` and produces the next. You supply the stock image.

```
Icom stock 1.40  (705J140.dat / 705E140.dat)      ← download from Icom
      │  BI1BIF v1.8.1 patch                       ← from the BI1BIF project
      ▼
705xxxxV1-8-1.dat
      │  autolevel  (src/autolevel/build_autolevel.py  /  buildE.py)
      ▼
705xxxxAL6.dat                                     ← spectrum auto-level + REF text
      │  FreeDV RX  (src/main-patches/build_fw.py  /  build_e_fw.py)
      ▼
705J140FD11.dat  /  705E140FD11.dat                ← + FreeDV receive
      │  region bands (optional, J only: src/main-patches/build_region.py)
      ▼
705J140FD11_A.dat (USA)  /  _E.dat (Europe)
```

Then put on the SD card, under `IC-705\`:
- the built `.dat`
- `FDVRX_J140.BIN` → `FDVRX.BIN` (or `FDVRX_E140.BIN` for an E radio)
- the original BI1BIF `DMRRX.BIN` (from the BI1BIF project — not redistributed here)

and update the radio from the SD card.

## External pieces you need (not redistributed)

- **Icom stock firmware 1.40** — from Icom.
- **BI1BIF v1.8.1** (DMRRX.BIN and the v1.8.1 patch) — from the BI1BIF IC-705 project.
- **decode/repack tooling** (`decode_705_main.py`, used by the build scripts) — from the
  IC-705-Firmware project.
- **Codec2** — bundled under `src/freedv-module/c2` (LGPL-2.1, modified; see `../NOTICE.md`).

## Safety

Modifying the main-CPU image can leave a radio that will not boot. Keep the stock `.dat` so you can
reflash it. Only transmit within your own licence and on an appropriate load.
