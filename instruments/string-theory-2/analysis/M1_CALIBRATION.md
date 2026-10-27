# M1 – dry signal path and calibration against the dry chord

Date: 2026-10-27. Reference: `audio/Cello_viola_violin.mp3` (C4–E4–G4: cello, + viola, + violin; dry).

## Implemented (src/dsp)

| Module | File | Notes |
|---|---|---|
| Tone generator | `ToneGenerator.h` | 12 top-octave 32.32 phase accumulators with MK50240 divisors (239..451), A4 = 440 Hz; divider stage `s` = `acc >> s`, so all octaves stay phase-locked and free-running |
| Keying cell waveform | `KeyerWave.h` | discharge pulse + RC charge `1 - exp(-(p - wp) T/τ)`; τ = 47K × timing C of the source stage; polyBLEP (step) + polyBLAMP (2 kinks) anti-aliasing; computed once per (note, stage) and scaled per key |
| Key envelopes | `LoganEngine.h` | one RC node per key, exponential attack/release, τ mapped exponentially (attack 2 ms…1.5 s, release 5 ms…2.2 s) |
| Busses | `LoganEngine.h` | treble/bass × 4'/8'/16' current busses; footage: cello = key, viola +12, violin +24; output resistor per key octave (330K…820K); movable split |
| Register networks | `Register.h`, `RcNetwork.h` | CR ladders + 10KA pots + 47K/100n wiper path solved by nodal analysis (trapezoidal); optional direct 100K path (aux) |
| Summer + mode net | `LoganEngine.h` | 560K ‖ 68 pF (4.2 kHz), 100K/1n RC low-pass (1.6 kHz), 0.34 Hz coupling high-pass |

## Calibration results

1. **Global tilt.** Without the 100K/1n low-pass the render was 4–13 dB too bright above 600 Hz. The schematic's
   100K/1n network after the fourth summer explains it exactly; with it, the band medians are within ±5 dB with no
   systematic tilt. Per-partial RMS difference: 9.7 dB → 7.6 dB.
2. **Direct 100K path** in the dry mix: no improvement (8.0 dB with, 7.6 without) → off for the dry path (mode-dependent later).
3. **Pulse width / τ scale** (grid search 0–4× / 0.5–2×): flat optimum (6.7–6.9 dB). The recording does not
   constrain them; schematic τ kept, pulse width set to 0.1× of the first estimate (~15–30 µs per stage). The remaining
   ~6.8 dB is per-note fine structure (individual notches) that a global model can't resolve from three notes.
4. **Register balance** (⅓-octave bands, changes relative to cello-only):
   - cello-only spectral shape matches within 1–5 dB in all bands; render ~4 dB brighter at 0.8–1.3 kHz;
   - adding the violin: matches within ±1.5 dB above 1 kHz;
   - adding the viola: render adds ~3.5 dB more at 500–800 Hz (Kebu's slider positions are unknown, all at 10 here);
   - below 200 Hz the recording has hum/noise (M4).
5. **Tuning.** Model uses the exact MK50240 divisors (−2 … +0.4 cent vs. equal temperament). Kebu's chord
   deviates ~2 cent from the predicted E/G vs. C relation; divisor table may differ per chip revision → revisit.

Listening file (not in Git): `analysis/ab/AB_dry_chord.wav`. Each pair is recording, then render, level-matched:
cello, cello + viola, cello + viola + violin.

## Listening feedback (Helge, A/B v1) and follow-up measurements

| Observation | Measurement | Conclusion |
|---|---|---|
| Tone character close to Kebu | – | dry path confirmed |
| Kebu "swells in", render starts instantly | Kebu: −38 → −7 dB in 30 ms, full level after 100–120 ms → RC attack τ ≈ 30 ms; render used attack 0 (τ = 2 ms) | both correct; Kebu's attack slider was slightly open (≈ 4/10). A/B v2 uses attack 4.1 |
| Kebu floats/wobbles a bit more ("analog") | render: exactly 0 pitch/AM modulation. Kebu dry: 0.1–0.4 cent pitch RMS, 0.2–0.3 dB AM, 20 ms level std 0.58 dB (render 0.47 dB). Chord tuning differs from the MK50240 prediction by 1.5–3 cent (E–C interval −1.4 c measured vs +1.8 c model) → different beat rates inside the chord | M4: subtle oscillator drift/jitter, supply-ripple modulation, noise; investigate the divisor table / per-unit tuning offsets |
| Kebu seems to have EQ on the highs | harmonic energy 2–12 kHz matches within 0.4–1.8 dB; >12 kHz render −5.7 dB; noise floor between partials 40–54 dB higher in Kebu | no EQ on this file: it is hiss/noise (+ MP3); M4 noise model |

Listening file v2: `analysis/ab/AB_dry_chord_v2.wav` (attack matched).

## Tests and performance

- 7 unit tests (Windows + Linux): footage mapping, tuning, sample-rate invariance (44.1/48/96/192 kHz,
  partials within 0.5 dB, weak partials within 1 dB), exponential release time constant.
- CPU: all 49 keys held, 48 kHz: 10 s rendered in 0.48 s → 4.8 % of one core (Ryzen 7 5700X), unoptimized.

## Open for later milestones

- Attack curve over the full control range, ORGAN fine-tuning, per-chip divisor table.
- Envelope/keyer interaction (cell charging toward a moving envelope), diode leakage, noise and hum (M4).
- Modes, ensemble, bass/perc (M2); pot smoothing (zipper-free drawbar moves).
