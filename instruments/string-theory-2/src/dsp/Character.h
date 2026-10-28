#pragma once

// "Character" of a real unit: noise, mains hum, master-oscillator drift and component tolerances.
// Levels are calibrated against Kebu's recordings (analysis/M4_CALIBRATION.md). Noise is specified as
// a power spectral density, so it sounds the same at every sample rate.

#include <array>
#include <cmath>
#include <cstdint>

namespace logan
{
namespace chr
{
// White noise PSDs in V^2/Hz at the points where they enter (summer-output volts, 10 V = 0 dBFS).
inline constexpr double kMixerNoisePsd = 4.2e-10;  // keyers/summers, before the mode networks
inline constexpr double kOutputNoisePsd = 2.0e-12; // output amplifier floor (flat)
inline constexpr double kBbdNoisePsd = 1.8e-8;     // per BBD line, before the reconstruction filter
inline constexpr double kBbdNoiseCornerHz = 1500.0; // BBD noise colour (first-order low-pass)
// Mains hum at the output (volts peak) for 50 Hz and its harmonics.
inline constexpr std::array<double, 6> kHumVolts { 2.1e-3, 4.6e-4, 2.0e-4, 1.3e-4, 8.0e-5, 8.0e-5 };
// Master oscillator drift: random wander, standard deviation in cents and its bandwidth.
inline constexpr double kDriftCents = 0.25, kDriftHz = 0.4;
// Supply wander: slow random level fluctuation of the keying voltage (dB standard deviation).
inline constexpr double kLevelWanderDb = 0.25, kLevelWanderHz = 1.5;
} // namespace chr

// Fast deterministic noise: xorshift64*, approximately Gaussian (Irwin-Hall, 4 uniforms), unit variance.
class Noise
{
public:
    explicit Noise (uint64_t seed = 0x9E3779B97F4A7C15ull) : state (seed | 1) {}

    void seed (uint64_t s) { state = s | 1; }

    double uniform() // [0, 1)
    {
        state ^= state >> 12;
        state ^= state << 25;
        state ^= state >> 27;
        return (double) ((state * 0x2545F4914F6CDD1Dull) >> 11) * (1.0 / 9007199254740992.0);
    }

    double gaussian()
    {
        return (uniform() + uniform() + uniform() + uniform() - 2.0) * 1.7320508075688772;
    }

private:
    uint64_t state;
};

// White noise with a given one-sided PSD (V^2/Hz): sigma = sqrt(PSD * fs / 2).
class WhiteNoise
{
public:
    void prepare (double sampleRate, double psd, uint64_t seed)
    {
        sigma = std::sqrt (psd * sampleRate * 0.5);
        rng.seed (seed);
    }
    double next() { return sigma * rng.gaussian(); }

private:
    Noise rng;
    double sigma = 0.0;
};

class Hum
{
public:
    void prepare (double sampleRate, double mainsHz)
    {
        inc = 2.0 * kPi * mainsHz / sampleRate;
    }

    void setPhase (double radians) { phase = std::fmod (radians, 2.0 * kPi); }

    double next()
    {
        double y = 0.0;
        for (size_t h = 0; h < chr::kHumVolts.size(); ++h)
            y += chr::kHumVolts[h] * std::sin ((double) (h + 1) * phase + 0.7 * (double) h);
        phase = std::fmod (phase + inc, 2.0 * kPi);
        return y;
    }

private:
    static constexpr double kPi = 3.14159265358979323846;
    double inc = 0.0, phase = 0.0;
};

// Slow random wander: low-passed Gaussian noise with a given standard deviation and bandwidth.
// Used for the master oscillator (cents) and the supply level (dB).
class Drift
{
public:
    void prepare (double controlRate, uint64_t seed, double sd = chr::kDriftCents, double bandwidthHz = chr::kDriftHz)
    {
        scale = sd;
        a = 1.0 - std::exp (-2.0 * kPi * bandwidthHz / controlRate);
        // Gain so that the first-order low-passed unit noise has unit standard deviation.
        gain = std::sqrt ((2.0 - a) / a);
        rng.seed (seed);
        y = 0.0;
    }

    double next() // cents
    {
        y += a * (rng.gaussian() - y);
        return scale * gain * y;
    }

private:
    static constexpr double kPi = 3.14159265358979323846;
    Noise rng;
    double a = 0.0, gain = 1.0, y = 0.0, scale = 1.0;
};

// Component tolerances of one particular unit, derived from a seed. amount 0 = nominal values.
struct Tolerances
{
    std::array<double, 12> noteCents {};    // per pitch class (top-octave chip / divider timing)
    std::array<double, 7> stageTau {};      // relative timing-capacitor error per divider stage
    std::array<std::array<double, 3>, 2> registerGain {}; // linear gain factors [section][footage]
    double lineSpread = 0.0;                // BBD centre-delay spread (s)
    double lfoRate = 1.0, lfoDepth = 1.0;   // factors

    static Tolerances make (uint32_t seed, double amount)
    {
        Tolerances t;
        Noise rng (0xA5A5A5A5ull * (uint64_t) (seed + 1));
        for (auto& c : t.noteCents)
            c = amount * 1.2 * rng.gaussian();
        for (auto& s : t.stageTau)
            s = 1.0 + amount * 0.08 * rng.gaussian();
        for (auto& sec : t.registerGain)
            for (auto& g : sec)
                g = std::pow (10.0, amount * 0.7 * rng.gaussian() / 20.0);
        t.lineSpread = amount * 0.2e-3 * rng.gaussian();
        t.lfoRate = 1.0 + amount * 0.04 * rng.gaussian();
        t.lfoDepth = 1.0 + amount * 0.10 * rng.gaussian();
        return t;
    }
};
} // namespace logan
