#pragma once

// Topology-preserving-transform state-variable filter (Zavalishin). Prewarped, so corner
// frequency and Q are the same at every sample rate.

#include <cmath>

namespace logan
{
class Svf
{
public:
    void setup (double sampleRate, double cutoffHz, double q)
    {
        constexpr double pi = 3.14159265358979323846;
        g = std::tan (pi * std::fmin (cutoffHz, 0.49 * sampleRate) / sampleRate);
        k = 1.0 / q;
        a1 = 1.0 / (1.0 + g * (g + k));
    }

    void reset() { s1 = s2 = 0.0; }

    // Returns the low-pass output; band-pass and high-pass are available afterwards.
    double process (double x)
    {
        const double v3 = x - s2;
        const double v1 = a1 * (s1 + g * v3);
        const double v2 = s2 + g * v1;
        s1 = 2.0 * v1 - s1;
        s2 = 2.0 * v2 - s2;
        lp = v2;
        bp = v1;
        hp = x - k * v1 - v2;
        return lp;
    }

    double lp = 0.0, bp = 0.0, hp = 0.0;

private:
    double g = 0.0, k = 1.4142135623730951, a1 = 1.0;
    double s1 = 0.0, s2 = 0.0;
};
} // namespace logan
