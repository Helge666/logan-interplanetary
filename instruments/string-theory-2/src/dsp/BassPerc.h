#pragma once

// Monophonic bass section (Mod. 118): the lowest held key of the bass section drives a
// divide-by-two flip-flop (SAJ210), i.e. one octave below the key.
//  - BASS: square from the divider, charged through a diode and discharged with a fixed RC
//    (exponential decay, tau ~ 2 ms), then a first-order low-pass at ~90 Hz. Gated per key.
//  - PERC: near-square (duty 0.485) through a 2-pole low-pass at ~113 Hz with a percussive
//    exponential decay (tau ~ 0.39 s), retriggered by every new lowest key.
// Shapes, corners and time constants fitted to Kebu's Perc_and_bass recording.

#include "Svf.h"

#include <cmath>

namespace logan
{
namespace bp
{
inline constexpr double kBassHighDuty = 0.46;
inline constexpr double kBassDecayTau = 2.0e-3;
inline constexpr double kBassLowpassHz = 90.0;
inline constexpr double kBassAttackTau = 5.0e-3, kBassReleaseTau = 10.0e-3;
inline constexpr double kPercDuty = 0.485;
inline constexpr double kPercLowpassHz = 113.0;
inline constexpr double kPercDecayTau = 0.39;
} // namespace bp

class BassPerc
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        bassLpG = std::tan (kPi * bp::kBassLowpassHz / sr);
        percLp.setup (sr, bp::kPercLowpassHz, 0.7071);
        bassAtk = 1.0 - std::exp (-1.0 / (bp::kBassAttackTau * sr));
        bassRel = 1.0 - std::exp (-1.0 / (bp::kBassReleaseTau * sr));
        percDecay = std::exp (-1.0 / (bp::kPercDecayTau * sr));
        reset();
    }

    void reset()
    {
        bassEnv = percEnv = bassLpZ = 0.0;
        percLp.reset();
        lastKey = -1;
    }

    // key: lowest held bass key index (-1 if none). phase/dp: divider phase one octave below the key.
    // Returns {bass, perc} normalized signals (roughly +-1 at full level).
    void process (int key, double phase, double dp, double& bassOut, double& percOut)
    {
        if (key >= 0 && key != lastKey)
            percEnv = 1.0; // new lowest key: retrigger the percussion
        lastKey = key;
        const bool gate = key >= 0;
        bassEnv += ((gate ? 1.0 : 0.0) - bassEnv) * (gate ? bassAtk : bassRel);
        percEnv *= percDecay;

        double b = 0.0, p = 0.0;
        if (bassEnv > 1e-6 || percEnv > 1e-6)
        {
            b = bassWave (phase, dp);
            p = (phase < bp::kPercDuty ? 1.0 : -1.0) + squareBleps (phase, dp, bp::kPercDuty);
        }
        // first-order low-pass (TPT) for the bass
        const double v = (bassLpG * (b - 0.5) + bassLpZ) / (1.0 + bassLpG);
        bassLpZ = 2.0 * v - bassLpZ;
        bassOut = v * bassEnv * 4.0;
        percOut = percLp.process (p) * percEnv;
    }

private:
    // High for kBassHighDuty of the period, then exponential discharge.
    double bassWave (double p, double dp) const
    {
        const double T = dp > 0.0 ? 1.0 / (dp * sr) : 1.0; // period in seconds
        const double r = T / bp::kBassDecayTau;
        const double d = bp::kBassHighDuty;
        double x = p < d ? 1.0 : std::exp (-(p - d) * r);
        const double endValue = std::exp (-(1.0 - d) * r);
        x += (1.0 - endValue) * 0.5 * blep (p, dp);                  // rising step at p = 0
        x += -r * dp * blampAt (wrapDistance (p - d), dp);          // slope change at p = d
        x += r * endValue * dp * blampAt (wrapDistance (p), dp);   // slope change at p = 0
        return x;
    }

    static double squareBleps (double p, double dp, double duty)
    {
        double q = p - duty;
        if (q < 0.0)
            q += 1.0;
        return blep (p, dp) - blep (q, dp); // +2 step at 0, -2 step at duty
    }

    static double wrapDistance (double q)
    {
        if (q < -0.5)
            return q + 1.0;
        if (q >= 0.5)
            return q - 1.0;
        return q;
    }

    static double blep (double p, double dp)
    {
        if (p < dp)
        {
            const double t = p / dp;
            return t + t - t * t - 1.0;
        }
        if (p > 1.0 - dp)
        {
            const double t = (p - 1.0) / dp;
            return t * t + t + t + 1.0;
        }
        return 0.0;
    }

    static double blampAt (double q, double dp)
    {
        const double t = q / dp;
        if (t >= 0.0 && t < 1.0)
            return (1.0 - t) * (1.0 - t) * (1.0 - t) / 6.0;
        if (t < 0.0 && t > -1.0)
            return (1.0 + t) * (1.0 + t) * (1.0 + t) / 6.0;
        return 0.0;
    }

    static constexpr double kPi = 3.14159265358979323846;
    double sr = 48000.0;
    double bassLpG = 0.0, bassLpZ = 0.0;
    double bassAtk = 0.0, bassRel = 0.0, percDecay = 0.0;
    double bassEnv = 0.0, percEnv = 0.0;
    int lastKey = -1;
    Svf percLp;
};
} // namespace logan
