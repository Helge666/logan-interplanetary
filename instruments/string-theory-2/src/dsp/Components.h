#pragma once

// Component values and constants of the Logan String Melody II, taken from the service schematic
// (reverse_engineering/SCHALTPLAN.md) and calibrated against measurements (analysis/AUDIOANALYSE.md).

#include <array>

namespace logan::hw
{
// ---- Tone generator (Mod. 122-B + MK50240) ---------------------------------------------------

// MK50240 divisors, pitch classes C#..C of the top octave (C#7..C8 at the Logan's clock).
// Index: 0 = C#, 1 = D, ... 10 = B, 11 = C (the highest output).
inline constexpr std::array<int, 12> kTopOctaveDivisors { 451, 426, 402, 379, 358, 338, 319, 301, 284, 268, 253, 239 };
inline constexpr int kDivisorA = 284;
inline constexpr int kTopOctaveLowestMidi = 97; // C#7: output of divisor 451
inline constexpr double kA7 = 3520.0;           // A7 for A4 = 440 Hz; sets the clock: f_clk = kA7 * kDivisorA

// ---- Keying cells (Mod. 117) ------------------------------------------------------------------
// Each footage of each key: a capacitor charged through 47K from the key's envelope node and
// discharged by a pulse from the divider stage that feeds it. Stage 0 = top-octave output,
// stage s = s-th binary divider below it.
inline constexpr int kMaxStage = 7;
inline constexpr double kChargeR = 47.0e3;

// Timing capacitor per source stage (A keys: 2n2 / 4n7 / 6n8 / 10n / 22n / 47n; stage 6 extrapolated).
inline constexpr std::array<double, kMaxStage> kTimingC { 2.2e-9, 4.7e-9, 6.8e-9, 10e-9, 22e-9, 47e-9, 100e-9 };

// Coupling capacitor of the pulse shaper per stage (470p, 1n, 2n2, 10n, 47n, 100n; stage 6 extrapolated).
inline constexpr std::array<double, kMaxStage> kCouplingC { 470e-12, 1e-9, 2.2e-9, 10e-9, 47e-9, 100e-9, 220e-9 };
// Effective resistance x log factor turning the coupling capacitor into the discharge pulse width.
// Calibration constant (A/B against the dry recording; the data favour short pulses).
inline constexpr double kPulseWidthPerFarad = 6.4e2;
// Upper bound of the discharge pulse as a fraction of the period.
inline constexpr double kMaxPulseFraction = 0.25;

// Output resistor of a cell into the footage bus, per key octave from the top (A4: 330K .. A1: 680K).
// Index 0 = top octave of the keyboard. The fifth (lowest) octave is extrapolated.
inline constexpr std::array<double, 5> kOutputR { 330e3, 470e3, 560e3, 680e3, 820e3 };

// Peak voltage of a fully charged key envelope node.
inline constexpr double kEnvelopeVolts = 10.0;

// ---- Envelopes --------------------------------------------------------------------------------
// Time constants span reached by the 10K log controls (measured: release 5 ms .. >= 420 ms,
// schematic bound 220K x 10u = 2.2 s; attack up to >= 340 ms).
inline constexpr double kAttackTauMin = 0.002, kAttackTauMax = 1.5;
inline constexpr double kReleaseTauMin = 0.005, kReleaseTauMax = 2.2;

// ---- Register filters and summers -------------------------------------------------------------
inline constexpr double kPotR = 10.0e3;       // 10KA drawbar pots
inline constexpr double kWiperR = 47.0e3;     // wiper -> 100n -> 47K -> summer input
inline constexpr double kWiperC = 100.0e-9;
inline constexpr double kDirectR = 100.0e3;   // unfiltered path from the register input to a summer
inline constexpr double kSummerR = 560.0e3;   // LM3900 feedback
inline constexpr double kSummerC = 68.0e-12;  // -> 4.2 kHz low-pass
inline constexpr double kOutputVoltsFullScale = 10.0; // summer output volts mapped to 0 dBFS

// RC low-pass in the mode network after the summers (100K into 1n, left board). Confirmed by the
// A/B comparison against the dry recording: the render without it was 4..13 dB too bright above 600 Hz.
inline constexpr double kModeNetR = 100.0e3;
inline constexpr double kModeNetC = 1.0e-9;

// Passive CR ladders (series C1..C3, shunt 100K, 33K, then the pot). Zero C = no ladder.
struct Ladder
{
    double c1, c2, c3;
};
inline constexpr Ladder kViolinTrebleLadder { 8.2e-9, 27e-9, 47e-9 };   // R15
inline constexpr Ladder kViolaTrebleLadder { 15e-9, 47e-9, 100e-9 };    // R14
inline constexpr Ladder kCelloTrebleLadder { 33e-9, 100e-9, 100e-9 };   // R13
inline constexpr Ladder kViolinBassLadder { 33e-9, 100e-9, 100e-9 };    // R12
inline constexpr Ladder kNoLadder { 0.0, 0.0, 0.0 };                    // Viola/Cello bass: direct
inline constexpr double kLadderR1 = 100.0e3, kLadderR2 = 33.0e3;

// Output jack: IMPED. (R20) is a 50K rheostat in series with the output (after 100u and the 15K
// bleeder). With the amplifier input and the cable it forms a divider and a gentle low-pass. The load
// is not part of the instrument; assumed: a 47K line/amp input and 1 nF of cable (about 10 m).
inline constexpr double kImpedR = 50.0e3;
inline constexpr double kLoadR = 47.0e3;
inline constexpr double kCableC = 1.0e-9;
} // namespace logan::hw
