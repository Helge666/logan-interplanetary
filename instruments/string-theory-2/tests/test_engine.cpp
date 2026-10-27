#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <dsp/LoganEngine.h>

#include <cmath>
#include <complex>
#include <vector>

namespace
{
constexpr double kPi = 3.14159265358979323846;

std::vector<float> render (double sr, double seconds, int note, logan::EngineParams p = {}, double holdSeconds = -1.0)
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
    logan::EngineParams p;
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
    logan::EngineParams p;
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
    logan::EngineParams p;
    p.splitKey = 0;
    p.attack = { 0.0, 0.0 };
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
        // Strong partials must match within 0.5 dB; weak high partials may differ by up to 1 dB
        // (bilinear frequency warping of the first-order low-passes, largest at 44.1 kHz).
        for (size_t k = 0; k < h.size(); ++k)
            if (ref[k] > ref[0] - 40.0)
                REQUIRE (h[k] == Catch::Approx (ref[k]).margin (ref[k] > ref[0] - 20.0 ? 0.5 : 1.0));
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
