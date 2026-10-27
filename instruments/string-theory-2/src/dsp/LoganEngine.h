#pragma once

// Logan String Melody II engine: framework-free, real-time safe (no allocation after prepare()).
// M0: keyboard state and parameter plumbing only; the signal chain is added module by module
// (see ARCHITEKTUR.md, section 4).

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace logan
{

inline constexpr int kNumKeys = 49;          // C..C, like the original keyboard
inline constexpr int kDefaultLowestNote = 36; // MIDI note of the lowest key (C2); "octave" shifts this
inline constexpr int kDefaultSplitKey = 24;   // keys [0, split) feed the bass busses (original: 24 bass keys)

struct EngineParams
{
    float masterVolume = 1.0f; // linear gain
    int lowestNote = kDefaultLowestNote;
    int splitKey = kDefaultSplitKey;
};

class LoganEngine
{
public:
    void prepare (double newSampleRate, int newMaxBlockSize)
    {
        sampleRate = newSampleRate;
        maxBlockSize = newMaxBlockSize;
        reset();
    }

    void reset()
    {
        keyDown.fill (false);
    }

    void setParams (const EngineParams& p) { params = p; }
    const EngineParams& getParams() const { return params; }

    void noteOn (int midiNote)
    {
        if (const int k = keyIndex (midiNote); k >= 0)
            keyDown[(size_t) k] = true;
    }

    void noteOff (int midiNote)
    {
        if (const int k = keyIndex (midiNote); k >= 0)
            keyDown[(size_t) k] = false;
    }

    void allNotesOff() { keyDown.fill (false); }

    bool isKeyDown (int key) const { return key >= 0 && key < kNumKeys && keyDown[(size_t) key]; }
    bool isBassKey (int key) const { return key < params.splitKey; }

    // Renders numSamples into left/right (overwrites). M0: silence.
    void process (float* left, float* right, int numSamples)
    {
        std::fill (left, left + numSamples, 0.0f);
        std::fill (right, right + numSamples, 0.0f);
    }

    double getSampleRate() const { return sampleRate; }

private:
    int keyIndex (int midiNote) const
    {
        const int k = midiNote - params.lowestNote;
        return (k >= 0 && k < kNumKeys) ? k : -1;
    }

    double sampleRate = 48000.0;
    int maxBlockSize = 512;
    EngineParams params;
    std::array<bool, kNumKeys> keyDown {};
};

} // namespace logan
