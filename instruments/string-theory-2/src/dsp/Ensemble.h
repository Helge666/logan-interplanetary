#pragma once

// Ensemble (Mod. 120 + 121): two sine LFOs, each split into three phases (0/120/240 deg), modulate
// three bucket-brigade delay lines (TCA350). Modelled in the delay domain:
//   D_i(t) = D0 + depthSlow * sin(wSlow t + phi_i) + depthFast * sin(wFast t + phi_i)
// Depths and rates measured on Kebu's unit (analysis/AUDIOANALYSE.md). Every time is in seconds,
// so the effect is identical at every sample rate.
//
// Each line: anti-aliasing low-pass -> modulated fractional delay (4-point Hermite) ->
// reconstruction low-pass. The filters are magnitude-matched (Matched.h), so the steep roll-off above
// 5 kHz is the same at 44.1 and 96 kHz. Hermite interpolation loses at most 0.1 dB at 6 kHz (44.1 kHz).

#include "Character.h"
#include "Matched.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace logan
{
namespace ens
{
inline constexpr double kSlowHz = 0.62, kFastHz = 5.92;
inline constexpr double kDepthSlow = 0.71e-3, kDepthFast = 0.31e-3; // seconds (O, ORCH, SOLO)
inline constexpr double kCenterDelay = 2.0e-3;                      // seconds (not audible, see docs)
inline constexpr double kMaxDelay = 5.0e-3;

// BBD path filters (calibrated against Kebu's O vs. ACC spectra).
inline constexpr double kAntiAliasHz1 = 5380.0, kAntiAliasQ1 = 1.5, kAntiAliasHz2 = 5460.0, kAntiAliasQ2 = 0.4;
inline constexpr double kReconHz = 5380.0, kReconQ = 1.5;
inline constexpr double kHighPassHz = 120.0; // low cut of the BBD path (all ensemble modes are ~2.5 dB leaner below 200 Hz)
} // namespace ens

class BbdLine
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        buffer.assign ((size_t) std::ceil (ens::kMaxDelay * sr) + 8, 0.0);
        aa1.setup (sr, ens::kAntiAliasHz1, ens::kAntiAliasQ1);
        aa2.setup (sr, ens::kAntiAliasHz2, ens::kAntiAliasQ2);
        recon.setup (sr, ens::kReconHz, ens::kReconQ);
        hpG = std::tan (3.14159265358979323846 * ens::kHighPassHz / sr); // 120 Hz: warping negligible
        reset();
    }

    void reset()
    {
        std::fill (buffer.begin(), buffer.end(), 0.0);
        write = 0;
        aa1.reset();
        aa2.reset();
        recon.reset();
        hpZ = 0.0;
    }

    double process (double x, double delaySeconds, double noise = 0.0)
    {
        const double in = aa2.process (aa1.process (x));
        buffer[write] = in;
        const auto n = buffer.size();
        const double d = std::clamp (delaySeconds * sr, 2.0, (double) n - 4.0);
        const double pos = (double) write - d + (double) n;
        const auto i = (size_t) pos;
        const double f = pos - (double) i;
        const double y0 = buffer[(i - 1) % n], y1 = buffer[i % n], y2 = buffer[(i + 1) % n], y3 = buffer[(i + 2) % n];
        // 4-point Hermite
        const double c1 = 0.5 * (y2 - y0);
        const double c2 = y0 - 2.5 * y1 + 2.0 * y2 - 0.5 * y3;
        const double c3 = 0.5 * (y3 - y0) + 1.5 * (y1 - y2);
        const double out = ((c3 * f + c2) * f + c1) * f + y1;
        write = (write + 1) % n;
        const double y = recon.process (out + noise);
        const double lp = (hpG * y + hpZ) / (1.0 + hpG); // first-order high-pass = y - lp (TPT)
        hpZ = 2.0 * lp - hpZ;
        return y - lp;
    }

private:
    double sr = 48000.0;
    std::vector<double> buffer;
    size_t write = 0;
    MatchedLowpass2 aa1, aa2, recon;
    double hpG = 0.0, hpZ = 0.0;
};

class Ensemble
{
public:
    static constexpr int kLines = 3;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (size_t i = 0; i < lines.size(); ++i)
        {
            lines[i].prepare (sr);
            noise[i].prepare (sr, chr::kBbdNoisePsd, (0xB0B0 + 7919 * i) ^ takeMix());
        }
        for (auto& f : noiseLp)
        {
            f.setup (sr, chr::kBbdNoiseCornerHz);
            f.reset();
        }
        setLfoRate (lfoRateFactor);
    }

    // Unit tolerances: LFO rate and depth factors.
    void setLfoRate (double factor)
    {
        lfoRateFactor = factor;
        dSlow = 2.0 * kPi * ens::kSlowHz * factor / sr;
        dFast = 2.0 * kPi * ens::kFastHz * factor / sr;
    }
    void setLfoDepth (double factor) { depthFactor = factor; }

    // BBD noise level relative to the calibrated one (0 = silent).
    void setNoiseAmount (double amount) { noiseAmount = amount; }

    void reset()
    {
        for (auto& l : lines)
            l.reset();
        // A different take starts the free-running LFOs at other phases.
        phSlow = 2.0 * kPi * std::fmod (0.6180339887498949 * take, 1.0);
        phFast = 2.0 * kPi * std::fmod (0.4142135623730951 * take, 1.0);
    }

    // Take: an independent performance on the same unit (other noise and LFO phases). Before prepare().
    void setTake (uint32_t t) { take = t; }

    // Centre-delay spread between the lines (seconds): line 0 -spread, line 1 0, line 2 +spread.
    // Models the clock tolerances of the three BBD clock oscillators.
    void setSpread (double seconds) { spread = seconds; }

    // depthScale: (slow, fast) multipliers of the measured depths (mode dependent).
    // Writes the three line outputs into out.
    void process (double x, double slowScale, double fastScale, std::array<double, kLines>& out)
    {
        for (int i = 0; i < kLines; ++i)
        {
            const double ph = 2.0 * kPi * i / 3.0;
            const double d = ens::kCenterDelay + (i - 1) * spread
                             + depthFactor * (slowScale * ens::kDepthSlow * std::sin (phSlow + ph)
                                              + fastScale * ens::kDepthFast * std::sin (phFast + ph));
            double n = 0.0;
            if (noiseAmount > 0.0)
            {
                n = noiseLp[(size_t) i].process (noiseAmount * noise[(size_t) i].next());
            }
            out[(size_t) i] = lines[(size_t) i].process (x, d, n);
        }
        phSlow = std::fmod (phSlow + dSlow, 2.0 * kPi);
        phFast = std::fmod (phFast + dFast, 2.0 * kPi);
    }

private:
    static constexpr double kPi = 3.14159265358979323846;
    double sr = 48000.0;
    std::array<BbdLine, kLines> lines;
    double phSlow = 0.0, phFast = 0.0, dSlow = 0.0, dFast = 0.0;
    double spread = 0.0;
    uint32_t take = 0;
    uint64_t takeMix() const { return (uint64_t) take * 0x9E3779B97F4A7C15ull; }
    double lfoRateFactor = 1.0, depthFactor = 1.0, noiseAmount = 0.0;
    std::array<WhiteNoise, kLines> noise;
    std::array<MatchedOnePole, kLines> noiseLp;
};
} // namespace logan
