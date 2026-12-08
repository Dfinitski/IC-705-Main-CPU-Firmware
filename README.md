# IC-705 Main-CPU Firmware mods

Amateur-radio modifications of the Icom IC-705 main-CPU firmware, built on top of
[Icom stock 1.40] → [BI1BIF v1.8.1] → our changes:

- **Spectrum auto-level** (MicronSDR style: the noise floor sits at a fixed height) and a readable
  **REF scale** (+0.0 … +40.0 dB).
- **FreeDV receive** (modes 700D / 700E / 1600) as a loadable DV module, selected from the MODE menu
  alongside the BI1BIF DMR/YSF/P25 module. Receive only — the IC-705 cannot feed the internal
  microphone to the CPU separately from the transmitted mix, so voice transmit is not possible without
  a Bluetooth headset (see `docs/IC705_FreeDV_TX_Log.md`).
- **Region band plans and auto-repeater** for the Japanese radio (USA `_A` / Europe `_E`).
- Ports for both the **Japanese (J140)** and **American/European (E140)** radios.

All of the above has been confirmed working on real radios.

## Layout

```
firmware/     The FreeDV modules (our code) + the build chain to produce a flashable image.
              No Icom .dat is included — see firmware/README.md.
src/
  freedv-module/   FreeDV RX module: fdvrx.c + a bare-metal Codec2 build (LGPL).
  main-patches/    Scripts + ARM/Thumb helpers that patch the decompressed main image
                   (FreeDV: build_fw.py / build_e_fw.py; region bands: build_region.py).
  autolevel/       Spectrum auto-level and REF-text source.
docs/         Reverse-engineering notes, build pipeline, per-feature status and addresses.
NOTICE.md     Licensing: our work, Codec2 (LGPL), and the Icom/BI1BIF pieces to obtain separately.
```

## Getting started

Read `firmware/README.md` for the build chain and the external pieces you need (Icom stock firmware,
BI1BIF v1.8.1, the decode/repack tooling). Read `NOTICE.md` before redistributing anything.

## Safety

Modifying the main-CPU image can leave a radio that will not boot — keep the stock `.dat` to recover.
Transmit only within your own licence and on an appropriate load.
