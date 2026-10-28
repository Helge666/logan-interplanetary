#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <dsp/LoganEngine.h>

#include <cmath>
#include <complex>
#include <vector>

namespace
{
constexpr double kPi = 3.14159265358979323846;

// The clean model: no noise, hum or drift (tested separately).
logan::EngineParams quiet()
{
    logan::EngineParams p;
    p.noiseAmount = p.humAmount = p.driftAmount = 0.0;
    return p;
}

std::vector<float> render (double sr, double seconds, int note, logan::EngineParams p = quiet(), double holdSeconds = -1.0)
{
    logan::LoganEngine engine;
    engine.setParams (p);
    engine.prepare (sr, 256);
    if (note >= 0)
        engine.noteOn (note);
    const auto total = (size_t) (seconds * sr);
    const auto hold = holdSeconds < 0 ? total : (size_t) (holdSeconds * sr);
    std::vector<float> l (total), r (total);
    size_t pos = 0;
    while (pos < total)
    {
        size_t n = std::min<size_t> (256, total - pos);
        if (pos < hold && pos + n > hold)
            n = hold - pos;
        engine.process (l.data() + pos, r.data() + pos, (int) n);
        pos += n;
        if (pos == hold)
            engine.noteOff (note);
    }
    return l;
}

// Amplitude of frequency f in x[start, start+len) (Hann-windowed correlation).
double amplitude (const std::vector<float>& x, double sr, double f, size_t start, size_t len)
{
    std::complex<double> acc {};
    double wsum = 0.0;
    for (size_t i = 0; i < len; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2.0 * kPi * (double) i / (double) len);
        acc += w * (double) x[start + i] * std::polar (1.0, -2.0 * kPi * f * (double) i / sr);
        wsum += w;
    }
    return 2.0 * std::abs (acc) / wsum;
}

double rms (const std::vector<float>& x, size_t start, size_t len)
{
    double s = 0.0;
    for (size_t i = start; i < start + len; ++i)
        s += (double) x[i] * x[i];
    return std::sqrt (s / (double) len);
}

double db (double v) { return 20.0 * std::log10 (v + 1e-30); }

logan::EngineParams onlyCello()
{
    auto p = quiet();
    p.mode = logan::Mode::ACC;
    p.drawbar = { { { 0.0, 0.0, 1.0 }, { 0.0, 0.0, 1.0 } } };
    p.attack = { 0.0, 0.0 };
    return p;
}
} // namespace

TEST_CASE ("engine renders silence without notes at all sample rates")
{
    for (double sr : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
    {
        const auto x = render (sr, 0.05, -1);
        for (float v : x)
            REQUIRE (v == 0.0f);
    }
}

TEST_CASE ("keyboard maps MIDI notes to 49 keys and ignores notes outside")
{
    logan::LoganEngine engine;
    engine.prepare (48000.0, 256);

    engine.noteOn (logan::kDefaultLowestNote);
    engine.noteOn (logan::kDefaultLowestNote + logan::kNumKeys - 1);
    engine.noteOn (logan::kDefaultLowestNote - 1);
    engine.noteOn (logan::kDefaultLowestNote + logan::kNumKeys);

    REQUIRE (engine.isKeyDown (0));
    REQUIRE (engine.isKeyDown (logan::kNumKeys - 1));
    int down = 0;
    for (int k = 0; k < logan::kNumKeys; ++k)
        down += engine.isKeyDown (k) ? 1 : 0;
    REQUIRE (down == 2);

    engine.noteOff (logan::kDefaultLowestNote);
    REQUIRE_FALSE (engine.isKeyDown (0));
    engine.allNotesOff();
    REQUIRE_FALSE (engine.isKeyDown (logan::kNumKeys - 1));
}

TEST_CASE ("split key decides bass or treble section")
{
    logan::LoganEngine engine;
    auto p = quiet();
    p.splitKey = 12;
    engine.setParams (p);
    REQUIRE (engine.isBassKey (11));
    REQUIRE_FALSE (engine.isBassKey (12));

    p.splitKey = 0;
    engine.setParams (p);
    REQUIRE_FALSE (engine.isBassKey (0));
}

TEST_CASE ("footages: cello sounds the key, viola +1 octave, violin +2 octaves")
{
    int note = 0, stage = 0;
    REQUIRE (logan::ToneGenerator::locate (108, note, stage)); // C8 = top-octave C
    REQUIRE ((note == 11 && stage == 0));
    REQUIRE (logan::ToneGenerator::locate (36, note, stage)); // C2 = sixth divider below
    REQUIRE ((note == 11 && stage == 6));
    REQUIRE (logan::ToneGenerator::locate (105 - 24, note, stage)); // A5
    REQUIRE ((note == 8 && stage == 2));

    // A4 key, cello only: strongest partial at 440 Hz (+/- divider tuning), none at 220 Hz.
    const double sr = 48000.0;
    const auto x = render (sr, 1.0, 69, onlyCello());
    const size_t start = 24000, len = 16384;
    REQUIRE (amplitude (x, sr, 440.0, start, len) > 20.0 * amplitude (x, sr, 220.0, start, len));
}

TEST_CASE ("tuning follows the MK50240 divisors with A4 = 440 Hz")
{
    logan::ToneGenerator tg;
    tg.prepare (48000.0);
    int note = 0, stage = 0;
    logan::ToneGenerator::locate (69, note, stage);
    REQUIRE (tg.frequency (note, stage) == Catch::Approx (440.0).epsilon (1e-9));
    logan::ToneGenerator::locate (60, note, stage); // C4: divisor 239 -> about -1.3 cent
    const double cents = 1200.0 * std::log2 (tg.frequency (note, stage) / 261.6255653);
    REQUIRE (cents == Catch::Approx (-1.34).margin (0.05));
}

TEST_CASE ("sound is independent of the sample rate")
{
    // A3 key (cello 220, viola 440, violin 880 Hz) with all treble drawbars open.
    auto p = quiet();
    p.splitKey = 0;
    p.attack = { 0.0, 0.0 };
    p.mode = logan::Mode::ACC; // dry path; the ensemble has its own test
    const double f0 = 220.0;
    std::vector<double> ref;
    for (double sr : { 48000.0, 44100.0, 96000.0, 192000.0 })
    {
        const auto x = render (sr, 0.8, 57, p);
        const auto start = (size_t) (0.4 * sr), len = (size_t) (0.3 * sr);
        std::vector<double> h;
        for (int k = 1; k <= 24; ++k)
            h.push_back (db (amplitude (x, sr, k * f0, start, len)));
        if (ref.empty())
        {
            ref = h;
            continue;
        }
        // Strong partials within 0.3 dB, weak high partials within 0.5 dB (magnitude-matched filters).
        for (size_t k = 0; k < h.size(); ++k)
            if (ref[k] > ref[0] - 40.0)
                REQUIRE (h[k] == Catch::Approx (ref[k]).margin (ref[k] > ref[0] - 20.0 ? 0.3 : 0.5));
    }
}

TEST_CASE ("release is exponential with the configured time constant")
{
    const double sr = 48000.0;
    auto p = onlyCello();
    p.sustain = { 0.5, 0.5 }; // tau = sqrt(5 ms * 2.2 s) ~ 105 ms
    const double tau = 0.005 * std::sqrt (2.2 / 0.005);
    const auto x = render (sr, 1.2, 60, p, 0.5);
    const auto win = (size_t) (0.02 * sr);
    const double a = rms (x, (size_t) (0.6 * sr), win);
    const double b = rms (x, (size_t) (0.8 * sr), win);
    const double measuredTau = 0.2 / std::log (a / b);
    REQUIRE (measuredTau == Catch::Approx (tau).epsilon (0.03));
}

namespace
{
// Energy in 1/3-octave bands from 200 Hz to 6.3 kHz (dB), via a plain DFT over the window.
std::vector<double> bandLevels (const std::vector<float>& x, double sr, size_t start, size_t len)
{
    std::vector<double> out;
    for (double c = 200.0; c < 6500.0; c *= std::pow (2.0, 1.0 / 3.0))
    {
        double e = 0.0;
        for (double f = c / std::pow (2.0, 1.0 / 6.0); f < c * std::pow (2.0, 1.0 / 6.0); f += 2.0 * sr / (double) len)
            e += std::pow (amplitude (x, sr, f, start, len), 2.0);
        out.push_back (10.0 * std::log10 (e + 1e-30));
    }
    return out;
}
} // namespace

TEST_CASE ("ensemble (mode O) sounds the same at all sample rates")
{
    auto p = quiet();
    p.splitKey = 0;
    p.attack = { 0.0, 0.0 };
    p.mode = logan::Mode::O;
    std::vector<double> ref;
    for (double sr : { 48000.0, 44100.0, 96000.0 })
    {
        const auto x = render (sr, 0.9, 57, p);
        const auto b = bandLevels (x, sr, (size_t) (0.4 * sr), (size_t) (0.4 * sr));
        if (ref.empty())
            ref = b;
        else
        {
            // Strong bands within 0.3 dB, weak top bands within 0.5 dB (magnitude-matched BBD filters;
            // the remaining spread is the modulated delay sampling a short window).
            const double top = *std::max_element (ref.begin(), ref.end());
            for (size_t i = 0; i < b.size(); ++i)
                if (ref[i] > top - 30.0)
                    REQUIRE (b[i] == Catch::Approx (ref[i]).margin (ref[i] > top - 20.0 ? 0.3 : 0.5));
        }
    }
}

TEST_CASE ("ACC is static, O modulates")
{
    const double sr = 48000.0;
    auto p = onlyCello();
    auto levelSpread = [&] (logan::Mode m)
    {
        p.mode = m;
        const auto x = render (sr, 2.5, 60, p);
        double lo = 1e9, hi = -1e9;
        for (double t = 0.8; t < 2.4; t += 0.05) // 1046 Hz partial (h4) amplitude over time
        {
            const double a = db (amplitude (x, sr, 4.0 * 261.42, (size_t) (t * sr), 4096));
            lo = std::min (lo, a);
            hi = std::max (hi, a);
        }
        return hi - lo;
    };
    REQUIRE (levelSpread (logan::Mode::ACC) < 0.5);
    REQUIRE (levelSpread (logan::Mode::O) > 3.0);
}

TEST_CASE ("bass is monophonic: lowest bass key, one octave below")
{
    const double sr = 48000.0;
    auto p = quiet();
    p.mode = logan::Mode::ACC;
    p.drawbar = { { { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 } } };
    p.bassLevel = 1.0;
    logan::LoganEngine engine;
    engine.setParams (p);
    engine.prepare (sr, 256);
    engine.noteOn (45); // A2 key (bass section)
    engine.noteOn (52); // E3 key (bass section, higher)
    std::vector<float> l ((size_t) sr), r ((size_t) sr);
    for (size_t pos = 0; pos < l.size(); pos += 256)
        engine.process (l.data() + pos, r.data() + pos, (int) std::min<size_t> (256, l.size() - pos));
    const size_t start = 12000, len = 32768;
    const double a55 = amplitude (l, sr, 55.0, start, len);  // A1 = lowest key - 12
    const double e82 = amplitude (l, sr, 82.4, start, len);  // E2 = would be the higher key - 12
    REQUIRE (a55 > 10.0 * e82);
}

TEST_CASE ("noise floor has the same spectral density at every sample rate")
{
    auto p = quiet();
    p.noiseAmount = 1.0;
    p.mode = logan::Mode::ACC;
    std::vector<double> ref;
    for (double sr : { 48000.0, 44100.0, 96000.0 })
    {
        const auto x = render (sr, 1.2, -1, p);
        const auto b = bandLevels (x, sr, (size_t) (0.2 * sr), (size_t) (1.0 * sr));
        if (ref.empty())
            ref = b;
        else
            for (size_t i = 7; i < b.size(); ++i) // 1 kHz .. 6.3 kHz (enough bins for a stable estimate)
                REQUIRE (b[i] == Catch::Approx (ref[i]).margin (1.0));
    }
}

TEST_CASE ("mains hum follows the 50/60 Hz setting")
{
    const double sr = 48000.0;
    auto p = quiet();
    p.humAmount = 1.0;
    p.mainsHz = 50.0;
    auto x = render (sr, 1.2, -1, p);
    REQUIRE (amplitude (x, sr, 50.0, 12000, 32768) > 10.0 * amplitude (x, sr, 60.0, 12000, 32768));
    p.mainsHz = 60.0;
    x = render (sr, 1.2, -1, p);
    REQUIRE (amplitude (x, sr, 60.0, 12000, 32768) > 10.0 * amplitude (x, sr, 50.0, 12000, 32768));
}

TEST_CASE ("unit tolerances are deterministic per unit and differ between units")
{
    const double sr = 48000.0;
    auto p = quiet();
    p.tolerance = 1.0;
    p.unitSeed = 7;
    const auto a = render (sr, 0.3, 60, p);
    const auto b = render (sr, 0.3, 60, p);
    REQUIRE (a == b);
    p.unitSeed = 8;
    const auto c = render (sr, 0.3, 60, p);
    REQUIRE (a != c);
}

TEST_CASE ("noise gate attenuates the idle noise by its range")
{
    const double sr = 48000.0;
    auto p = quiet();
    p.noiseAmount = 1.0;
    p.mode = logan::Mode::ACC;
    const auto open = render (sr, 1.0, -1, p);
    p.gate = true;
    p.gateThresholdDb = -40.0;
    p.gateRangeDb = 20.0;
    const auto gated = render (sr, 1.0, -1, p);
    const double diff = db (rms (open, 24000, 24000)) - db (rms (gated, 24000, 24000));
    REQUIRE (diff == Catch::Approx (20.0).margin (1.0));
}

TEST_CASE ("drawbar moves glide instead of jumping")
{
    const double sr = 48000.0;
    auto p = onlyCello();
    p.drawbar = { { { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 } } };
    logan::LoganEngine engine;
    engine.setParams (p);
    engine.prepare (sr, 256);
    engine.noteOn (60); // treble key
    const auto half = (size_t) (0.5 * sr);
    std::vector<float> l (2 * half), r (2 * half);
    constexpr size_t block = 250; // divides `half`
    for (size_t pos = 0; pos < l.size(); pos += block)
    {
        if (pos == half)
        {
            p.drawbar[0][2] = 1.0; // treble cello 0 -> 10 in one step (host automation)
            engine.setParams (p);
        }
        engine.process (l.data() + pos, r.data() + pos, (int) block);
    }
    const double steady = rms (l, half + (size_t) (0.3 * sr), (size_t) (0.15 * sr));
    REQUIRE (steady > 1e-3);
    REQUIRE (rms (l, half, (size_t) (0.001 * sr)) < 0.1 * steady);                     // no jump
    REQUIRE (db (rms (l, half + (size_t) (0.1 * sr), (size_t) (0.05 * sr))) == Catch::Approx (db (steady)).margin (1.0)); // settled
}

TEST_CASE ("IMPED. lowers the level and softens the top")
{
    const double sr = 48000.0;
    auto p = quiet();
    p.splitKey = 0;
    p.attack = { 0.0, 0.0 };
    p.mode = logan::Mode::ACC;
    const auto open = render (sr, 0.8, 57, p);
    p.impedance = 1.0; // 50K into 47K || 1 nF
    const auto full = render (sr, 0.8, 57, p);
    const auto start = (size_t) (0.4 * sr), len = (size_t) (0.3 * sr);
    const double expectDb = 20.0 * std::log10 (47.0 / 97.0); // divider: -6.3 dB
    const double lowDiff = db (amplitude (full, sr, 220.0, start, len)) - db (amplitude (open, sr, 220.0, start, len));
    const double highDiff = db (amplitude (full, sr, 220.0 * 24, start, len)) - db (amplitude (open, sr, 220.0 * 24, start, len));
    REQUIRE (lowDiff == Catch::Approx (expectDb).margin (0.1));
    // First-order low-pass at 1 / (2 pi (50K || 47K) 1n) = 6.6 kHz, seen at h24 = 5.28 kHz.
    const double fc = 1.0 / (2.0 * kPi * (50.0e3 * 47.0e3 / 97.0e3) * 1.0e-9);
    const double lpDb = -10.0 * std::log10 (1.0 + std::pow (220.0 * 24 / fc, 2.0));
    REQUIRE (highDiff - lowDiff == Catch::Approx (lpDb).margin (0.15));
}

TEST_CASE ("a second take of the same unit differs in detail but not in sound")
{
    const double sr = 48000.0;
    auto p = logan::EngineParams {}; // with noise, hum and drift
    p.splitKey = 0;
    p.attack = { 0.0, 0.0 };
    p.mode = logan::Mode::O;
    const auto a = render (sr, 1.5, 57, p);
    p.take = 1;
    const auto b = render (sr, 1.5, 57, p);
    const auto start = (size_t) (0.5 * sr), len = (size_t) (1.0 * sr);
    double ab = 0.0, aa = 0.0, bb = 0.0;
    for (size_t i = start; i < start + len; ++i)
    {
        ab += (double) a[i] * b[i];
        aa += (double) a[i] * a[i];
        bb += (double) b[i] * b[i];
    }
    REQUIRE (ab / std::sqrt (aa * bb) < 0.98);                                   // not a copy: wide when panned L/R
    REQUIRE (db (rms (a, start, len)) == Catch::Approx (db (rms (b, start, len))).margin (0.5)); // same level
}
