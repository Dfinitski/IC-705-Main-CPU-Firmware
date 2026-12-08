# IC-705 FreeDV transmit — test log and findings

Companion to `IC705_FreeDV_RX.md` (design, addresses, build method). This file records what the radio showed and what each build changed.

## Status in one paragraph
PTT, the transmitter hook and the modem path work on the radio, and since FDV14 the modem signal has no gaps. The open problem is the microphone. The DSP→CPU audio streams A and B carry the mix that goes to the modulator (T1–T6); the DV routing flags in USB did not separate the microphone (D1–D4); and the quiet-microphone idea fails because the microphone and the CPU input share one gain (Q1/Q2): at MIC GAIN 0 % both disappear, so the voice cannot be made quieter than our signal. The subtraction itself would work (the path is linear: a fitted FIR removes the known signal by ~40–45 dB). Native D-STAR works because the AMBE vocoder sits in the DSP. No Bluetooth headset. Transmit was therefore dropped; the release (FDV19) is receive-only.

## FDV12 on the radio (first transmit build)
- **Works:** PTT keys the radio in FreeDV mode and it returns to receive. So redirecting the TX-guard literal works, and the modulation-source override is honoured in plain SSB.
- **Bad signal:** amplitude "jerks". Row: m −10 dB constant, b −3…−4, c −21, u 999.

## FDV14–FDV16 experiments on the radio (700D, USB)
Levels page = loudest while the operator speaks (modem off) / quietest with the modem on and the operator silent.

| Test | Setting | Observation |
|---|---|---|
| T1 | mask 01 (stock SSB from MIC) | ordinary SSB voice on the air |
| T2 | mask 09 (MIC + CPU 48k) | "first the microphone signal, then the digital signal" on the air |
| T3 | mask 09, MIC mute left on | — |
| T4 | mask 09, gain byte 0 | — |
| T5 | mask 08, gain byte 0 | — |
| T6 | mask 08 (as FDV13) | — |

Conclusions: A/B carry exactly what goes to the modulator; timing fixed (longest work 34–42 ms, worker 35–41 % during transmit).

## FDV17 (D1–D4, DV routing flags in USB) — result
No test showed voice in A/B without the voice on the air. Setting +0x335 = 0 silences stream A only; B keeps carrying the mix.

## FDV18 — quiet microphone (Q1, Q2) — result
Q1: mask 09 with 0x20060f5c `mov r4,#255` → NOP (gain byte = the radio's MIC GAIN). Q2: mask 09 stock (gain 255). Known noise instead of the modem (16-bit Galois LFSR).
- **Shared gain:** in Q1 the noise level follows MIC GAIN; in Q2 MIC GAIN has no effect. So r4 scales both inputs; the voice-to-signal ratio cannot be changed by the gain.
- **Subtraction works:** a least-squares FIR fitted on the silent tail removes the known reference by ~40–45 dB. The path recorder ← mixer ← our input is linear.

## Firmware facts found by disassembly (J140 AL6 main)
DMA handlers:
- **0x200ffc70** (DMAC ch3, receive): left → A 0x20401b6c, right → B 0x20401bb4 (int16[36] each).
- **0x200ffd48** (ch4, transmit): left = playback, right = modulation block. Source byte [0x20380875]: 0 → zeros, 1 → 6 samples at 8 kHz × gain (Bluetooth microphone path), 2 → hook, then MODIN 0x20401c14 × gain table.
- **0x200fff4c** (ch8, receive): left → C 0x20401d34; right (int32) → framed DSP data.

**Audio routing function 0x20060c74**: the modulation-source hook sits at 0x20060d28; the return value indexes table 0x202e0451 = {01, 04, 05, 08}; bits: 1 = MIC, 2 = CPU 8 kHz, 4 = USB, 8 = CPU 48 kHz. In transmit r4 is one gain for all selected inputs. The CPU firmware has D-STAR frame constants used for terminal/access-point mode: the CPU sees AMBE frames, not microphone audio.

**Display redraw:** element routines compare the model 0x204bab5c with the drawn copy 0x204bd690 (memcpy after each frame at 0x2013d4b0). Mode button 0x2015c980, FIL 0x2015ce04.

## Remaining options (transmit)
1. **Bluetooth headset** (Icom VS-3): its audio passes through the CPU.
2. **AMBE route:** get AMBE frames from the DSP as in terminal mode, decode and re-encode to Codec2 — double vocoding; unknown whether possible.
3. **FreeDV transmit as a callsign beacon only** (modem with silence + text) — works now.
4. **Receive-only release** (chosen): FDV19.
