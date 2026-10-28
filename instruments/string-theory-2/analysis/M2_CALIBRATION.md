# M2 – ensemble, modes and bass/perc: calibration

Date: 2026-10-27. Reference: `audio/Cello_w_ensemble_variations.mp3` (C3–E3–G3, bass cello; segments
O, ACC, SOLO, ORCH, ORGAN in panel order) and `audio/Perc_and_bass.mp3`. Scripts: `analysis/ab_modes.py`,
`analysis/modebands.py` (on kellerkind2).

## Findings from the recordings (before modelling)

Band levels of each mode relative to ACC:

- **ACC is the dry path with the 100K/1n low-pass.** Kebu's "dry" register recording (M1) was played in ACC.
- **O does not pass the 1.6 kHz low-pass.** It goes through the BBD filters: flat to ~3 kHz, resonance around
  4–5 kHz (+7…8 dB relative to ACC), then steep (−9 dB at 8 kHz relative to ACC).
- **SOLO** is O's single line with a low shelf: −2.5 dB at 125 Hz, +1.7 dB above 500 Hz relative to O.
- **ORCH** adds a lot of register content regardless of the drawbars (+13 dB at 250–315 Hz, +18 dB at
  4–5 kHz): consistent with the literature ("a preset that sets the sliders to a string mix").
- **ORGAN** has the same filters as O, with reduced modulation.

## Model (src/dsp/Ensemble.h, BassPerc.h, LoganEngine.h)

| Part | Values |
|---|---|
| LFOs | 0.62 Hz and 5.92 Hz sine, phases 0/120/240° per line |
| Delay modulation | ±0.71 ms (slow) and ±0.31 ms (fast) around 2 ms; ORGAN: × 0.7 / × 0.25 |
| BBD line | AA low-pass 5.38 kHz Q 1.5 + 5.46 kHz Q 0.4, Hermite fractional delay, reconstruction low-pass 5.38 kHz Q 1.5, high-pass 120 Hz |
| Mixing | lines × 0.40 each; SOLO = line 0 × 0.75 through a −4 dB low shelf at 250 Hz; ACC = dry path |
| ORCH | O routing with the drawbars forced to violin 8.5, viola 10, cello 10 (both sections) |
| Mode switching | all paths always run; gains and depths ramp with τ = 15 ms (click-free) |
| Bass | lowest held bass key, one octave down (divider + 1); 46 % high, then exponential decay τ = 2 ms; 1-pole LP 90 Hz; attack 5 ms, release 10 ms |
| Perc | square (duty 0.485), 2-pole LP 113 Hz, decay τ = 0.39 s, retriggered by each new lowest key |
| Stereo (option, off) | line 0 left, line 1 right, line 2 centre |

## A/B results (render vs. Kebu, same chord and register)

Band-level difference relative to ACC, 250 Hz – 6.3 kHz (RMS):

| Mode | first model | calibrated |
|---|---|---|
| O | 1.69 dB | **1.04 dB** |
| SOLO | 1.62 dB | **1.02 dB** |
| ORGAN | 2.38 dB | **1.67 dB** |
| ORCH | 7.86 dB | **3.30 dB** |

Pitch-modulation RMS (cent) at 131 / 262 / 523 / 1046 / 2093 Hz:

| Mode | Kebu | render |
|---|---|---|
| O | 1.3 / 6.1 / 28.0 / 15.6 / 7.9 | 0.8 / 5.6 / 25.1 / 16.0 / 9.2 |
| SOLO | 15.4 / 15.9 / 14.6 / 14.0 / 9.6 | 14.2 / 14.1 / 13.7 / 13.0 / 9.8 |
| ORCH | 1.6 / 6.7 / 27.6 / 17.2 / 8.4 | 0.8 / 5.6 / 25.0 / 16.0 / 9.1 |
| ORGAN | 0.8 / 1.4 / 3.3 / 4.1 / 4.5 | 0.1 / 0.5 / 4.0 / 4.3 / 5.9 |
| ACC | 0.6 / 1.3 / 0.5 / 0.3 / 0.2 | 0 (static) |

Bass/perc (rendered D2 against the recorded notes): perc decay τ 391 ms (recording 375–400 ms); harmonic
structure within a few dB for h1–h8; the bass is a bit too dark above h9.

Listening file (not in Git): `analysis/ab/AB_modes.wav`. For each mode O, ACC, SOLO, ORCH, ORGAN it plays the
recording, then the render, level-matched.

## Listening feedback: ORCH "one partial slightly too loud"

Helge heard it only in ORCH. Partial-by-partial comparison (`analysis/orch_partials.py`):

- The most prominent difference is **E5 (659 Hz)**: the violin fundamental of the E key, which is also the viola's
  2nd and the cello's 4th harmonic. It is about 15 dB louder in the render. **C5, however, is 6 dB softer**,
  and G5 is +7 dB.
- Changing the ORCH register mix barely moves it: violin 8.5 → 5 gives E5 +15.7 → +12.9 dB; reducing the
  cello changes nothing.
- A centre-delay spread between the three BBD lines (clock tolerances, `EngineParams::lineSpread`) doesn't
  remove it either. With 0.15 ms, O improves from 1.04 to 0.94 dB and ORGAN from 1.67 to 0.98 dB, but the
  pitch modulation at 262 Hz moves away from Kebu's.
- Kebu's other measurements also show frequency-specific carrier cancellations, e.g. G3·9 at −79 dB, that no
  global model parameter reproduces. A fit of per-line delays is not consistent between O and ORGAN.

**Conclusion:** most likely a property of Kebu's individual unit: trimmer settings (R4–R6 BBD input levels,
R22/R23 LFO amplitudes) and component tolerances that change the phase relations between registers and lines.
Not a systematic model error. **The model stays unchanged**; `lineSpread` stays at 0 and is kept as a hook for the
unit-tolerance controls (M4).

Ear test (not in Git): `analysis/ab/AB_orch_variants.wav`. It plays Kebu ORCH, then our ORCH (A, current), then
the ORCH mix with violin at 6 (B), then A with a 0.15 ms line spread (C).

## Tests and performance

- 10 unit tests on Windows and Linux. New: the ensemble is sample-rate invariant (band levels within 0.75 dB,
  weak top bands within 1.25 dB); ACC is static and O modulates; the bass is monophonic on the lowest key, one
  octave down.
- CPU: 49 keys + bass + perc + ensemble, 48 kHz: 10 s in 0.54 s, i.e. 5.4 % of one core.

## Open

- ORCH: register preset only approximated (3.3 dB); the envelope part of the preset is unknown.
- ORGAN: low partials modulate a little less than on Kebu's unit.
- Bass: brightness above h9; level balance bass/perc vs. strings not calibrated (relative levels unknown).
- ~~Delay interpolation~~: resolved in M3. The ~1 dB sample-rate difference at 6 kHz came from the bilinear
  warping of the BBD filters, not from the interpolation (`analysis/M3_POLISH.md`).
- Not yet modelled: BBD noise, clock feedthrough and compression (M4).
