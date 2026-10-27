# M4 – character: noise, hum, drift, output stage, unit tolerances, gate

Date: 2026-10-27. References: pauses and sustained notes in Kebu's recordings. Scripts: `analysis/noise_profile.py`
(pause noise per ⅓ octave relative to the adjacent signal, hum harmonics) and `analysis/modulation.py`.

## Measured on Kebu's unit (relative to the signal RMS of the adjacent chord)

- **Dry (ACC) floor:** −62…−70 dB per ⅓-octave band. About flat up to 1 kHz, then falling ~5 dB/oct; a steep
  cut above ~11 kHz, probably MP3. The source therefore sits *before* the 100K/1n mode network, in the
  keyers and summers, not in the output amp.
- **Hum:** 50 Hz −49…−54 dB; 100 Hz −61…−67; 150 Hz −67…−75; 200–300 Hz ≈ −78 dB. European mains.
- **Ensemble (absolute, pause vs. pause):** +14 / +13 / +16 / +8 / −4 dB in the bands 0.3–1 / 1–3 / 3–6 / 6–10 /
  10–16 kHz relative to the dry floor (BBD noise, cut by the reconstruction filter).
- **Dry wobble:** pitch 0.13–0.4 cent RMS, level 0.2–0.3 dB RMS.
- **Gate:** some pauses fall by ~16 dB within 5 ms at note ends, so the pause levels are a lower bound (probably a
  gate or expander, see AUDIOANALYSE.md).

## Model (src/dsp/Character.h, OutputStage.h)

| Source | Where | Calibrated value |
|---|---|---|
| Mixer noise | summer output, before the mode networks | white, 4.2e-10 V²/Hz (summer-output volts; 10 V = 0 dBFS) |
| BBD noise | each line, before the reconstruction filter | 1.8e-8 V²/Hz, coloured by a 1st-order low-pass at 1.5 kHz |
| Output floor | output amplifier | white, 2e-12 V²/Hz |
| Hum | output amplifier | 50/60 Hz + 5 harmonics: 2.1 mV, 0.46, 0.20, 0.13, 0.08, 0.08 mV peak |
| Oscillator drift | master clock (control rate) | random wander 0.25 cent SD, 0.4 Hz bandwidth |
| Supply wander | keying level | 0.25 dB SD, 1.5 Hz bandwidth |
| Output stage | after the mix | asymmetric tanh, ±8.5 V headroom; ADAA on the nonlinear residual only (small signals exact) |
| Unit tolerances | seed-based, amount 0…1 (default 0) | pitch-class offsets 1.2 cent SD, timing-C ±8 %, register gain 0.7 dB SD, BBD line spread 0.2 ms SD, LFO rate ±4 %, depth ±10 % |
| Noise gate | output, optional (default off) | RMS detector, threshold / range / release |

All noise sources are specified as power spectral densities, so the noise spectrum is the same at every sample
rate. Unit test: within 1 dB per ⅓-octave band at 44.1/48/96 kHz.

## Results (render vs. Kebu)

| Quantity | Kebu | Render |
|---|---|---|
| Dry floor, ⅓-oct bands 0.4–5 kHz, rel. signal | −64.6…−68.3 dB | −64.8…−68.2 dB |
| Hum 50 / 100 / 150 Hz | −51.2 / −64 / −73 dB | −51.6 / −63.3 / −70.1 dB |
| Ensemble minus dry, 0.3–1 / 1–3 / 3–6 / 6–10 / 10–16 kHz | +14 / +13 / +16 / +8 / −4 dB | +13.0 / +13.6 / +16.1 / +10.0 / −1.8 dB |
| Pitch wobble (dry) | 0.13–0.4 cent RMS | 0.23–0.24 cent RMS |
| Level wobble (dry) | 0.2–0.3 dB RMS | 0.2 dB RMS |

Above ~11 kHz Kebu's recordings fall off steeply (MP3); the model doesn't copy that.

## Parameters

- Defaults: Noise 100 % (= Kebu), Hum 100 % at 50 Hz, Drift 100 %, Tolerance 0 %, Unit 1, Gate off.
- Ranges: Noise, Hum and Drift up to 200 % ("noisier than Kebu's"); the mains choice switches 50/60 Hz.

## Listening files (not in Git; one file per variant, Kebu first)

| File | Content |
|---|---|
| `analysis/ab/AB_m4_dry_character100.wav` | Kebu dry chord with pause, then render with full character |
| `analysis/ab/AB_m4_dry_clean.wav` | Kebu, then render without noise, hum and drift |
| `analysis/ab/AB_m4_O_character100.wav` | Kebu O mode with pause, then render with full character |
| `analysis/ab/AB_m4_O_clean.wav` | Kebu O, then clean render |

## Tests and performance

- 14 unit tests (Windows + Linux). New: noise PSD is sample-rate invariant; hum follows 50/60 Hz; tolerances are
  deterministic per unit and differ between units; the gate attenuates by its range.
- CPU: everything active with 49 keys at 48 kHz: 10 s in 0.62 s, i.e. 6.2 % of one core.

## Open

- Key leakage (released keys still faintly audible through diode leakage) is not modelled.
- The true noise level may be higher than Kebu's gated pauses suggest; adjust by ear (Noise up to 200 %).
