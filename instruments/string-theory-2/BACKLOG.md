# Backlog – solve later

Open points that are known and parked on purpose. Most recent first.

## Sound

- **ORCH similarity to Kebu (parked 2026-10-27).** All ORCH variants are only partly similar to Kebu's unit.
  Ear test `analysis/ab/AB_orch_variants.wav`: Helge rated "variant 2" closest, but it is ambiguous whether that
  means clip 2 (A, current) or variant B (violin 6). Redo it unambiguously: one file per variant, each Kebu then
  that variant, file name stating the variant (e.g. `AB_orch_A_current.wav`, `AB_orch_B_violin6.wav`).
  Details in `analysis/M2_CALIBRATION.md`. Ideas:
  - ORCH preset values beyond the drawbars (envelope part of the preset)
  - phase relations between registers at shared partials (E5 outlier)
  - the unit-tolerance controls of M4 (BBD line spread, trimmer emulation)
- **ORGAN:** low partials modulate a bit less than on Kebu's unit.
- **Bass:** a bit too dark above the 9th harmonic. Bass/perc levels relative to the strings are not calibrated
  (set them by ear).
- **Tuning:** Kebu's chord intervals deviate 1.5–3 cent from the MK50240 divisor model. Check other top-octave
  chips' divisor tables or allow per-unit tuning offsets.
- **Attack curve** over the full control range: only single points are known from the recordings.
- **Keying waveform fine structure:** per-stage pulse width is not constrained by the recordings (flat optimum).

## Quality / engineering

- **Delay interpolation:** at 44.1/48 kHz the Hermite interpolation loses about 1 dB more near 6 kHz than at
  96 kHz. Use a higher-order or oversampled interpolation.
- **Drawbar moves:** pot changes are applied per block. Add smoothing for zipper-free automation.
- **CPU:** about 5.4 % of one core with everything active, still unoptimized (per-sample `exp` in the keyer
  waveform, scalar loops).
