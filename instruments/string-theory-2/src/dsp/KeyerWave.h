#pragma once

// Waveform of a Mod. 117 keying cell, normalized to the envelope voltage (0..1).
//
// Per period (phase p in cycles): the divider pulse discharges the timing capacitor during
// 0 <= p < wp, then it charges through 47K:  x(p) = 1 - exp(-(p - wp) * T / tau).
// The shape only depends on (pitch class, divider stage), so all keys sharing a source reuse it;
// each key scales it by its own envelope.
//
// Anti-aliasing: polyBLEP for the discharge step at the wrap, polyBLAMP for the slope
// discontinuities at the wrap and at the start of the charge.

#include <cmath>

namespace logan
{
class KeyerWave
{
public:
    // period/tau and pulse width in seconds are per source; dp = phase increment per sample.
    void configure (double frequencyHz, double tauSeconds, double pulseSeconds, double maxPulseFraction)
    {
        periodOverTau = 1.0 / (frequencyHz * tauSeconds);
        wp = std::fmin (pulseSeconds * frequencyHz, maxPulseFraction);
        endValue = 1.0 - std::exp (-(1.0 - wp) * periodOverTau);
        endSlope = periodOverTau * (1.0 - endValue); // dx/dp just before the wrap
    }

    // Value at phase p (cycles) with phase increment dp (cycles/sample).
    double value (double p, double dp) const
    {
        double x = p < wp ? 0.0 : 1.0 - std::exp (-(p - wp) * periodOverTau);

        // Discharge step at p = 0 (height -endValue) and slope change -endSlope.
        x += -endValue * 0.5 * blep (p, dp) - endSlope * dp * blamp (p, dp);
        // Start of charging at p = wp: slope change +periodOverTau.
        double q = p - wp;
        if (q < -0.5)
            q += 1.0;
        else if (q >= 0.5)
            q -= 1.0;
        x += periodOverTau * dp * blampAt (q, dp);
        return x;
    }

private:
    // 2-point polyBLEP residual for a unit step at phase 0 (wrapping), scaled for a step of 2.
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

    // polyBLAMP residual for a unit (per-sample) slope change at phase 0 (wrapping).
    static double blamp (double p, double dp)
    {
        if (p < dp)
            return blampAt (p, dp);
        if (p > 1.0 - dp)
            return blampAt (p - 1.0, dp);
        return 0.0;
    }

    // q = signed phase distance from the event, |q| < 0.5.
    static double blampAt (double q, double dp)
    {
        const double t = q / dp;
        if (t >= 0.0 && t < 1.0)
        {
            const double u = 1.0 - t;
            return u * u * u / 6.0;
        }
        if (t < 0.0 && t > -1.0)
        {
            const double u = 1.0 + t;
            return u * u * u / 6.0;
        }
        return 0.0;
    }

    double periodOverTau = 1.0;
    double wp = 0.0;
    double endValue = 0.0;
    double endSlope = 0.0;
};
} // namespace logan
