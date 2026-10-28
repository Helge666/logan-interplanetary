# M3 – polish: sample-rate accuracy, smoothing, factory presets

Date: 2026-10-28.

## Sample-rate accuracy: matched filters instead of bilinear ones

The backlog blamed the Hermite delay interpolation for the ~1 dB top-end difference of the ensemble at
44.1/48 kHz vs. 96 kHz. Measured, the interpolation loses at most 0.10 dB at 6 kHz (44.1 kHz, worst
fraction), 0.31 dB at 8 kHz. It is not the cause. The cause is the bilinear transform (TPT filters,
prewarped at the corner): it compresses the response towards Nyquist, which hurts steep filters with
corners near 5 kHz.

Deviation from the analog prototype (dB), BBD cascade (AA 5.38 kHz Q 1.5 + 5.46 kHz Q 0.4 + recon
5.38 kHz Q 1.5):

| Frequency | analog level | bilinear 44.1 / 48 / 96 kHz | matched 44.1 / 48 / 96 kHz |
|---|---|---|---|
| 6 kHz | −4.5 dB | −0.54 / −0.45 / −0.11 | 0.00 / 0.00 / 0.00 |
| 7 kHz | −12.1 dB | −2.01 / −1.67 / −0.39 | +0.01 / +0.01 / 0.00 |
| 8 kHz | −19.5 dB | −3.69 / −3.06 / −0.71 | +0.02 / +0.02 / 0.00 |
| 10 kHz | −31.8 dB | −7.64 / −6.29 / −1.42 | +0.09 / +0.06 / 0.00 |

First-order low-passes (summer 4.2 kHz, mode network 1.6 kHz), bilinear: −1.2…−1.6 dB at 10 kHz
(44.1 kHz); matched: within 0.03 dB up to 12 kHz.

Implementation (`src/dsp/Matched.h`): poles by impulse invariance, zeros chosen so that the magnitude
matches the analog one at DC and at a second frequency. Second order after Vicanek, "Matched Second
Order Digital Filters" (2016); first order matched at fs/4. Used for the three BBD filters per line, the
BBD noise colouring, the summer and the mode network. Filters that are modulated, or sit far below
Nyquist (bass/perc, 120 Hz high-pass, register networks), stay as they are. The Hermite interpolation stays.

Unit tests tightened: dry path within 0.3 dB (weak partials 0.5 dB) instead of 0.5/1.0 dB; ensemble within
0.3/0.5 dB instead of 0.75/1.25 dB, across 44.1/48/96 (/192) kHz.

A/B against Kebu after the change (same renders as in M2, 44.1 kHz, band-level RMS 250 Hz–6.3 kHz):
O 1.07 dB (before 1.04), SOLO 1.05 (1.02), ORGAN 1.68 (1.67), ORCH 3.32 (3.30). The calibration holds.

## Zipper-free controls

- Drawbars glide towards their targets with τ = 15 ms (the same as the mode switching). While they move,
  the register networks are re-solved every 8 samples, which costs nothing when nothing moves.
- Bass, perc, noise and hum levels glide per sample with the same τ.
- Switching into ORCH glides into its register mix together with the routing ramp.
- `LoganEngine::settle()` jumps everything to its target (startup, `prepareToPlay`).
- Unit test: a drawbar step 0 → 10 from the host gives < 10 % of the final level in the first ms and is
  settled within 100 ms.

## Factory presets

The five panel buttons: O, ACC., SOLO, ORCH., ORGAN (`src/plugin/Presets.h`). The original has no patch
memory, so a preset resets the panel (drawbars, attack/sustain, bass/perc) to the default and selects the
mode. Player settings stay: volume, octave, split, pitch, stereo, character (noise, hum, drift, tolerance,
unit) and gate. The host sees them as programs; the current program is saved with the state. The test editor
has a preset box. The 11 presets of the old emulation are not carried over (decision 2026-10-28).

## Performance

Unchanged: 49 keys + bass + perc + ensemble + character, 48 kHz: 10 s in 0.62 s (6.2 % of one core,
kellerkind2).

## Open

- DAW test (Helge): loading, automation, save/restore, presets, 44.1/48/96 kHz, small and large buffers.
