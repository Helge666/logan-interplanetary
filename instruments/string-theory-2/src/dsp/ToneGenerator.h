#pragma once

// Master clock + MK50240 top-octave generator + binary divider chains.
//
// Each of the 12 top-octave outputs is a 32.32 fixed-point phase accumulator. The phase of the
// s-th divider below it is (acc >> s): all octaves of a note stay phase-locked and run freely,
// exactly like the hardware's divider chains, independent of key presses.

#include "Components.h"

#include <array>
#include <cmath>
#include <cstdint>

namespace logan
{
class ToneGenerator
{
public:
    static constexpr int kNumNotes = 12; // pitch classes C#..C (index 0..11)

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        updateIncrements();
    }

    void reset() { acc.fill (0); }

    // Global tuning offset in cents (the hardware's pitch trimmer).
    void setTuning (double cents)
    {
        if (std::fabs (cents - tuningCents) > 1e-9)
        {
            tuningCents = cents;
            updateIncrements();
        }
    }

    // Per pitch-class offsets in cents (unit tolerances), index 0 = C# .. 11 = C.
    void setNoteOffsets (const std::array<double, kNumNotes>& cents)
    {
        noteCents = cents;
        updateIncrements();
    }

    void advance()
    {
        for (int i = 0; i < kNumNotes; ++i)
            acc[(size_t) i] += inc[(size_t) i];
    }

    // Phase in cycles [0, 1) of note i at divider stage s.
    double phase (int i, int s) const
    {
        return (double) (uint32_t) (acc[(size_t) i] >> s) * kInv2Pow32;
    }

    // Phase increment in cycles per sample of note i at stage s.
    double increment (int i, int s) const { return (double) (inc[(size_t) i] >> s) * kInv2Pow32; }

    // Frequency in Hz of note i at stage s.
    double frequency (int i, int s) const { return topFreq[(size_t) i] / (double) (1 << s); }

    // Maps a sounding MIDI pitch (36..108) to (note index, stage). Returns false if out of range.
    static bool locate (int midiPitch, int& note, int& stage)
    {
        const int pc = ((midiPitch % 12) + 12) % 12;       // 0 = C
        note = pc == 0 ? 11 : pc - 1;                       // 0 = C#, 11 = C
        const int top = hw::kTopOctaveLowestMidi + note;    // MIDI pitch of the top-octave output
        const int diff = top - midiPitch;
        stage = diff / 12;
        return diff >= 0 && diff % 12 == 0 && stage < hw::kMaxStage;
    }

private:
    void updateIncrements()
    {
        const double clock = hw::kA7 * hw::kDivisorA * std::pow (2.0, tuningCents / 1200.0);
        for (int i = 0; i < kNumNotes; ++i)
        {
            topFreq[(size_t) i] = clock / hw::kTopOctaveDivisors[(size_t) i] * std::pow (2.0, noteCents[(size_t) i] / 1200.0);
            inc[(size_t) i] = (uint64_t) std::llround (topFreq[(size_t) i] / sr * 4294967296.0);
        }
    }

    static constexpr double kInv2Pow32 = 1.0 / 4294967296.0;
    double sr = 48000.0;
    double tuningCents = 0.0;
    std::array<double, kNumNotes> noteCents {};
    std::array<uint64_t, kNumNotes> acc {};
    std::array<uint64_t, kNumNotes> inc {};
    std::array<double, kNumNotes> topFreq {};
};
} // namespace logan
