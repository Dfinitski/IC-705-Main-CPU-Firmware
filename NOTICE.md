# Notices and licensing

This repository publishes **modifications to the Icom IC-705 main-CPU firmware** for amateur-radio use,
plus a FreeDV receive module. It deliberately does **not** contain Icom's firmware image.

## What this repo contains and under what terms

- **Our own work** — the FreeDV module glue (`src/freedv-module/fdvrx.c`, `fdvlibc.c`, `entry.S`,
  `link.ld`, `build.sh`, `pack.py`, FIR headers), the main-image patch scripts and assembly
  (`src/main-patches/*`), the autolevel source (`src/autolevel/*`), and the documentation
  (`docs/*`). You may use and adapt these for amateur-radio purposes.
- **Codec2 / FreeDV** — `src/freedv-module/c2` is a copy of David Rowe's Codec2 (LGPL-2.1-or-later),
  with local modifications for a bare-metal integer build. Upstream: https://github.com/drowe67/codec2
  Its own licence applies to those files.

## What this repo does NOT contain (obtain separately)

- **Icom firmware** (stock 1.40 `.dat`): © Icom Inc., proprietary. Download from Icom. The build
  scripts apply our changes to *your* copy; no Icom code is distributed here.
- **BI1BIF v1.8.1** (`DMRRX.BIN` and the v1.8.1 patch): from the BI1BIF IC-705 project, under its own
  terms.
- **IC-705-Firmware tooling** (`decode_705_main.py`): from that project, under its own terms.

## Reverse engineering

The `docs/` notes are our own analysis (addresses, data layout, behaviour) produced for
interoperability and for building the amateur-radio features here. They contain descriptions, not
Icom's code.

## No warranty / safety

These modifications are provided as-is, with no warranty. Flashing a modified main-CPU image can
render a radio unbootable; keep the stock image to recover. Transmit only within your own licence and
on an appropriate load. The region/band and auto-repeater changes open amateur segments per region —
responsibility for lawful operation rests with the licensed operator.
