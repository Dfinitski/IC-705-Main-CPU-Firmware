# Source

Three independent parts. The Python build scripts are the **working copies** and still contain
absolute paths from the build machine (e.g. `/home/claude/...`) and an assertion against a reference
`main.bin`. Adjust the paths at the top of each script and point them at your own decoded base image
before running. They depend on `decode_705_main.py` and `splice_repack.py` (the latter is included
under `autolevel/`; `decode_705_main.py` comes from the IC-705-Firmware project).

## freedv-module/
The FreeDV receive module, linked at `0x20700000` and packed into `FDVRX.BIN` with the BI1BIF DV-module
ABI (see `docs/IC705_RADE_Port.md`).
- `fdvrx.c` — the module: audio taps, worker, status row, mode-button redraw, `#ifdef E140` fingerprint.
- `fdvlibc.c`, `inc/` — freestanding runtime (no libc on the target).
- `c2/` — Codec2 (LGPL-2.1), modified for a bare-metal integer build. See `../../NOTICE.md`.
- `build.sh` — builds the host simulator and the two-base ARM images; `pack.py` — makes `FDVRX.BIN`.
- `fdvrx_tx_experiments.c` — the transmit experiments kept for reference (not in the release).

## main-patches/
Patches applied to the **decompressed** main image (so the delta is a few hundred bytes, then the
image is recompressed by `splice_repack`).
- `build_fw.py` — FreeDV RX on the J140 AL6 base → FD11.
- `build_e_fw.py` + `hbuild.py` + `mapper.py` — the E140 port (J→E address mapping from E's own
  literal pools; `hbuild.py` reproduces each helper for J byte-for-byte before building E).
- `build_region.py` — region band plans and auto-repeater (J only) → `_A` / `_E`.
- `*.S` / `*.bin` — the ARM/Thumb helper blobs placed into the resident station area
  (`resident`, `ui_plainfm`, `ui_touch`, `ui_keys`, `ui_badge`, `ui_retry`, `cave2`).

## autolevel/
Spectrum auto-level and the +0.0…+40.0 dB REF text.
- `build_autolevel.py` (J) / `buildE.py` (E), with `partA.S`/`partB.S` (J two-part) and `compact.S`
  (E single-part), `link.ld`, and `splice_repack.py`.
