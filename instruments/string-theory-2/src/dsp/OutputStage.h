#pragma once

// Output stage (discrete push-pull, +18 V rail) and optional noise gate.
//
// Saturation: slightly asymmetric tanh around the operating point, normalized to unity small-signal
// gain. Only the nonlinear residual r(u) = f(u) - u goes through first-order antiderivative
// anti-aliasing (ADAA), so small signals pass exactly (no ADAA droop or half-sample delay) while
// the distortion products stay alias-poor without oversampling. A coupling high-pass removes the
// DC introduced by the asymmetry.

#include "Components.h"
#include "Matched.h"

#include <cmath>

namespace logan
{
// IMPED. rheostat into the assumed load (Components.h): level R_L / (R + R_L), low-pass at
// 1 / (2 pi (R || R_L) C_cable). Travel 0 = no series resistance (bypass).
class OutputJack
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        setTravel (travel, true);
        lp.reset();
    }

    void setTravel (double t, bool force = false)
    {
        t = t < 0.0 ? 0.0 : (t > 1.0 ? 1.0 : t);
        if (! force && std::fabs (t - travel) < 1e-9)
            return;
        travel = t;
        const double r = std::fmax (t * hw::kImpedR, 1.0);
        gain = hw::kLoadR / (r + hw::kLoadR);
        const double rPar = r * hw::kLoadR / (r + hw::kLoadR);
        lp.setup (fs, 1.0 / (2.0 * 3.14159265358979323846 * rPar * hw::kCableC));
    }

    double process (double x) { return gain * lp.process (x); }

private:
    double fs = 48000.0, travel = 0.0, gain = 1.0;
    MatchedOnePole lp;
};

class OutputStage
{
public:
    static constexpr double kRail = 8.5; // volts of headroom (summer-output scale)
    static constexpr double kBias = 0.12; // asymmetry

    void prepare (double sampleRate)
    {
        hpG = std::tan (kPi * 5.0 / sampleRate);
        reset();
    }

    void reset()
    {
        x1 = 0.0;
        hpZ = 0.0;
    }

    double process (double x)
    {
        const double u = x / kRail;
        double res;
        const double d = u - x1;
        if (std::fabs (d) < 1e-6)
            res = r (0.5 * (u + x1));
        else
            res = (R (u) - R (x1)) / d;
        x1 = u;
        const double y = (u + res) * kRail;
        const double lp = (hpG * y + hpZ) / (1.0 + hpG);
        hpZ = 2.0 * lp - hpZ;
        return y - lp;
    }

private:
    // f(u) = (tanh(u + b) - tanh(b)) / s with s = 1 - tanh^2(b): unity slope at u = 0.
    static double slope() { const double t = std::tanh (kBias); return 1.0 - t * t; }
    static double f (double u) { return (std::tanh (u + kBias) - std::tanh (kBias)) / slope(); }
    static double F (double u) { return (logCosh (u + kBias) - std::tanh (kBias) * u) / slope(); }
    // Nonlinear residual and its antiderivative.
    static double r (double u) { return f (u) - u; }
    static double R (double u) { return F (u) - F (0.0) - 0.5 * u * u; }
    static double logCosh (double v)
    {
        const double a = std::fabs (v);
        return a + std::log1p (std::exp (-2.0 * a)) - 0.6931471805599453;
    }

    static constexpr double kPi = 3.14159265358979323846;
    double x1 = 0.0, hpG = 0.0, hpZ = 0.0;
};

// Simple downward gate/expander with RMS detector (like the gate used with real units on stage).
class Gate
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        detA = 1.0 - std::exp (-1.0 / (0.01 * sr));
        attackA = 1.0 - std::exp (-1.0 / (0.002 * sr));
        setRelease (0.15);
        env = 0.0;
        gain = 1.0;
    }

    void setThresholdDb (double db) { threshold = std::pow (10.0, db / 20.0); }
    void setRangeDb (double db) { floorGain = std::pow (10.0, -std::fabs (db) / 20.0); }
    void setRelease (double seconds) { releaseA = 1.0 - std::exp (-1.0 / (std::fmax (seconds, 0.005) * sr)); }

    // Returns the gain to apply for the detector input x.
    double process (double x)
    {
        env += (x * x - env) * detA;
        const double target = std::sqrt (env) >= threshold ? 1.0 : floorGain;
        gain += (target - gain) * (target > gain ? attackA : releaseA);
        return gain;
    }

private:
    double sr = 48000.0, detA = 0.0, attackA = 0.0, releaseA = 0.0;
    double env = 0.0, gain = 1.0, threshold = 0.001, floorGain = 0.1;
};
} // namespace logan
