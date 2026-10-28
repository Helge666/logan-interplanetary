#pragma once

// Fixed low-pass filters whose magnitude response matches the analog prototype up to close to
// Nyquist. The bilinear transform (TPT) compresses the response towards Nyquist: at 44.1/48 kHz the
// steep BBD filters were up to 3 dB darker at 8 kHz than at 96 kHz, the first-order summer and mode
// network filters up to 1.5 dB at 10 kHz.
//
// Poles: impulse invariance (exact pole positions). Zeros: chosen so that the magnitude equals the
// analog one at DC and at a second frequency.
//   - MatchedOnePole: matched at fs/4; within 0.03 dB of the analog response up to 12 kHz at 44.1 kHz.
//   - MatchedLowpass2: Vicanek, "Matched Second Order Digital Filters" (2016); within 0.02 dB up to
//     8 kHz at 44.1 kHz for the BBD filters.
// Only for filters with fixed coefficients (no modulation).

#include <algorithm>
#include <cmath>

namespace logan
{
class MatchedOnePole
{
public:
    void setup (double sampleRate, double cutoffHz)
    {
        constexpr double pi = 3.14159265358979323846;
        a1 = -std::exp (-2.0 * pi * cutoffHz / sampleRate);
        // |H(fs/4)|^2 of the analog prototype times |1 + a1 e^{-j pi/2}|^2 = 1 + a1^2.
        const double r = sampleRate / (4.0 * cutoffHz);
        const double a2 = (1.0 + a1 * a1) / (1.0 + r * r);
        const double s = 1.0 + a1; // DC: b0 + b1 = 1 + a1
        b0 = 0.5 * (s + std::sqrt (std::max (2.0 * a2 - s * s, 0.0)));
        b1 = s - b0;
    }

    void reset() { z = 0.0; }

    double process (double x)
    {
        const double y = b0 * x + z;
        z = b1 * x - a1 * y;
        return y;
    }

private:
    double b0 = 1.0, b1 = 0.0, a1 = 0.0, z = 0.0;
};

class MatchedLowpass2
{
public:
    void setup (double sampleRate, double cutoffHz, double q)
    {
        constexpr double pi = 3.14159265358979323846;
        const double w0 = 2.0 * pi * cutoffHz / sampleRate;
        const double zeta = 0.5 / q;
        a1 = zeta <= 1.0 ? -2.0 * std::exp (-zeta * w0) * std::cos (std::sqrt (1.0 - zeta * zeta) * w0)
                         : -2.0 * std::exp (-zeta * w0) * std::cosh (std::sqrt (zeta * zeta - 1.0) * w0);
        a2 = std::exp (-2.0 * zeta * w0);
        const double A0 = (1.0 + a1 + a2) * (1.0 + a1 + a2);
        const double A1 = (1.0 - a1 + a2) * (1.0 - a1 + a2);
        const double A2 = -4.0 * a2;
        const double phi1 = std::sin (0.5 * w0) * std::sin (0.5 * w0);
        const double phi0 = 1.0 - phi1;
        const double phi2 = 4.0 * phi0 * phi1;
        const double R1 = (A0 * phi0 + A1 * phi1 + A2 * phi2) * q * q;
        const double B0 = A0;
        const double B1 = std::max ((R1 - B0 * phi0) / phi1, 0.0);
        b0 = 0.5 * (std::sqrt (B0) + std::sqrt (B1));
        b1 = std::sqrt (B0) - b0;
    }

    void reset() { z1 = z2 = 0.0; }

    // Transposed direct form II.
    double process (double x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = -a2 * y;
        return y;
    }

private:
    double b0 = 1.0, b1 = 0.0, a1 = 0.0, a2 = 0.0, z1 = 0.0, z2 = 0.0;
};
} // namespace logan
