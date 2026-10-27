#pragma once

// Logan String Melody II engine: framework-free, real-time safe (no allocation after prepare()).
//
// Signal chain so far (ARCHITEKTUR.md, section 4):
//   ToneGenerator (MK50240 + divider chains)
//   -> keying cells per key and footage (RC "shark fin", amplitude = key envelope)
//   -> six footage busses (treble/bass x 4'/8'/16', split movable)
//   -> register networks (CR ladders + drawbar pots)
//   -> LM3900 summer (560K || 68p) -> mode-network RC low-pass (100K/1n) -> coupling high-pass
//   -> output (mono, both channels)
// Not yet: modes, ensemble, bass/perc, output stage, noise.

#include "Components.h"
#include "KeyerWave.h"
#include "Register.h"
#include "ToneGenerator.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace logan
{
inline constexpr int kNumKeys = 49;          // C..C, like the original keyboard
inline constexpr int kDefaultLowestNote = 36; // MIDI note of the lowest key (C2)
inline constexpr int kDefaultSplitKey = 24;   // keys [0, split) play the bass section (original: 24)

enum Footage
{
    violin4 = 0,
    viola8 = 1,
    cello16 = 2,
    kNumFootages = 3
};

enum Section
{
    treble = 0,
    bass = 1,
    kNumSections = 2
};

struct EngineParams
{
    float masterVolume = 1.0f; // linear gain
    int lowestNote = kDefaultLowestNote;
    int splitKey = kDefaultSplitKey;
    double tuningCents = 0.0;

    // Drawbar travel 0..1, indexed [section][footage].
    std::array<std::array<double, kNumFootages>, kNumSections> drawbar { { { 1.0, 1.0, 1.0 }, { 1.0, 1.0, 1.0 } } };

    // Envelope controls 0..1 per section (exponential mapping to time constants).
    std::array<double, kNumSections> attack { 0.3, 0.3 };
    std::array<double, kNumSections> sustain { 0.5, 0.5 };

    // Gain of the unfiltered 100K paths in the dry mix (mode dependent; calibration).
    double directMix = 0.0;

    // Calibration scales for the keying cell waveform (1 = values from Components.h).
    double pulseScale = 1.0;
    double tauScale = 1.0;
};

class LoganEngine
{
public:
    LoganEngine()
    {
        for (int sec = 0; sec < kNumSections; ++sec)
            for (int f = 0; f < kNumFootages; ++f)
                registers[(size_t) sec][(size_t) f].configure (ladderFor (sec, f), hasDirectPath (sec, f));
        updateCellMap();
    }

    void prepare (double newSampleRate, int newMaxBlockSize)
    {
        sampleRate = newSampleRate;
        maxBlockSize = newMaxBlockSize;
        tone.prepare (sampleRate);
        tone.setTuning (params.tuningCents);
        configureWaves();
        for (auto& sec : registers)
            for (auto& r : sec)
                r.prepare (sampleRate);
        summerG = std::tan (kPi * summerCutoff() / sampleRate);
        modeNetG = std::tan (kPi / (2.0 * kPi * hw::kModeNetR * hw::kModeNetC) / sampleRate);
        dcG = std::tan (kPi * kDcBlockHz / sampleRate);
        updateEnvelopeCoefficients();
        reset();
    }

    void reset()
    {
        keyDown.fill (false);
        envelope.fill (0.0);
        tone.reset();
        for (auto& sec : registers)
            for (auto& r : sec)
                r.reset();
        summerZ = modeNetZ = dcZ = 0.0;
    }

    void setParams (const EngineParams& p)
    {
        const bool retune = std::fabs (p.tuningCents - params.tuningCents) > 1e-9;
        const bool remap = p.lowestNote != params.lowestNote;
        const bool reshape = std::fabs (p.pulseScale - params.pulseScale) > 1e-12 || std::fabs (p.tauScale - params.tauScale) > 1e-12;
        params = p;
        if (retune || reshape)
        {
            tone.setTuning (params.tuningCents);
            configureWaves();
        }
        if (remap)
        {
            allNotesOff();
            updateCellMap();
        }
        for (int sec = 0; sec < kNumSections; ++sec)
            for (int f = 0; f < kNumFootages; ++f)
                registers[(size_t) sec][(size_t) f].setLevel (params.drawbar[(size_t) sec][(size_t) f]);
        updateEnvelopeCoefficients();
    }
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
    double keyEnvelope (int key) const { return envelope[(size_t) key]; }

    // Renders numSamples into left/right (overwrites).
    void process (float* left, float* right, int numSamples)
    {
        // Which (note, stage) sources are needed in this block.
        std::array<std::array<bool, hw::kMaxStage>, ToneGenerator::kNumNotes> needed {};
        bool anyActive = false;
        for (int k = 0; k < kNumKeys; ++k)
            if (keyDown[(size_t) k] || envelope[(size_t) k] > kSilent)
            {
                anyActive = true;
                for (int f = 0; f < kNumFootages; ++f)
                    if (const auto& c = cells[(size_t) k][(size_t) f]; c.valid)
                        needed[(size_t) c.note][(size_t) c.stage] = true;
            }
            else
                envelope[(size_t) k] = 0.0;

        const double outScale = params.masterVolume / hw::kOutputVoltsFullScale;
        std::array<std::array<double, hw::kMaxStage>, ToneGenerator::kNumNotes> wave {};

        for (int n = 0; n < numSamples; ++n)
        {
            std::array<std::array<double, kNumFootages>, kNumSections> bus {};
            if (anyActive)
            {
                for (int i = 0; i < ToneGenerator::kNumNotes; ++i)
                    for (int s = 0; s < hw::kMaxStage; ++s)
                        if (needed[(size_t) i][(size_t) s])
                            wave[(size_t) i][(size_t) s] = waves[(size_t) i][(size_t) s].value (tone.phase (i, s), tone.increment (i, s));

                for (int k = 0; k < kNumKeys; ++k)
                {
                    const bool down = keyDown[(size_t) k];
                    double& e = envelope[(size_t) k];
                    if (! down && e <= kSilent)
                        continue;
                    const int sec = k < params.splitKey ? bass : treble;
                    e += ((down ? 1.0 : 0.0) - e) * (down ? attackCoeff[(size_t) sec] : releaseCoeff[(size_t) sec]);
                    const double amp = e * hw::kEnvelopeVolts * cellConductance[(size_t) k];
                    for (int f = 0; f < kNumFootages; ++f)
                        if (const auto& c = cells[(size_t) k][(size_t) f]; c.valid)
                            bus[(size_t) sec][(size_t) f] += amp * wave[(size_t) c.note][(size_t) c.stage];
                }
            }

            double summerIn = 0.0;
            for (int sec = 0; sec < kNumSections; ++sec)
                for (int f = 0; f < kNumFootages; ++f)
                {
                    auto& r = registers[(size_t) sec][(size_t) f];
                    summerIn += r.process (bus[(size_t) sec][(size_t) f]);
                    summerIn += params.directMix * r.aux();
                }

            // LM3900 summer: v = I * 560K, first-order low-pass (TPT).
            const double x = summerIn * hw::kSummerR;
            const double vLp = (summerG * x + summerZ) / (1.0 + summerG);
            summerZ = 2.0 * vLp - summerZ;
            // Mode network RC low-pass (TPT).
            const double vMode = (modeNetG * vLp + modeNetZ) / (1.0 + modeNetG);
            modeNetZ = 2.0 * vMode - modeNetZ;
            // Coupling capacitor into the next stage: first-order high-pass (TPT).
            const double vHpLp = (dcG * vMode + dcZ) / (1.0 + dcG);
            dcZ = 2.0 * vHpLp - dcZ;
            const auto y = (float) ((vMode - vHpLp) * outScale);

            left[n] = y;
            right[n] = y;
            tone.advance();
        }
    }

    double getSampleRate() const { return sampleRate; }

private:
    struct Cell
    {
        bool valid = false;
        int note = 0, stage = 0;
    };

    static constexpr double kPi = 3.14159265358979323846;
    static constexpr double kSilent = 1.0e-6; // envelope below this = key inactive (-120 dB)
    static constexpr double kDcBlockHz = 1.0 / (2.0 * kPi * 1.0e-6 * 470.0e3);

    static double summerCutoff() { return 1.0 / (2.0 * kPi * hw::kSummerR * hw::kSummerC); }

    static const hw::Ladder& ladderFor (int sec, int f)
    {
        if (sec == treble)
            return f == violin4 ? hw::kViolinTrebleLadder : f == viola8 ? hw::kViolaTrebleLadder : hw::kCelloTrebleLadder;
        return f == violin4 ? hw::kViolinBassLadder : hw::kNoLadder;
    }

    // The unfiltered 100K path exists on the viola and cello registers of both sections.
    static bool hasDirectPath (int, int f) { return f != violin4; }

    int keyIndex (int midiNote) const
    {
        const int k = midiNote - params.lowestNote;
        return (k >= 0 && k < kNumKeys) ? k : -1;
    }

    // Footage -> sounding pitch: cello 16' = key, viola 8' = +12, violin 4' = +24.
    void updateCellMap()
    {
        static constexpr std::array<int, kNumFootages> offset { 24, 12, 0 };
        for (int k = 0; k < kNumKeys; ++k)
        {
            for (int f = 0; f < kNumFootages; ++f)
            {
                Cell c;
                c.valid = ToneGenerator::locate (params.lowestNote + k + offset[(size_t) f], c.note, c.stage);
                cells[(size_t) k][(size_t) f] = c;
            }
            const int octaveFromTop = std::min ((kNumKeys - 1 - k) / 12, (int) hw::kOutputR.size() - 1);
            cellConductance[(size_t) k] = 1.0 / hw::kOutputR[(size_t) octaveFromTop];
        }
    }

    void configureWaves()
    {
        for (int i = 0; i < ToneGenerator::kNumNotes; ++i)
            for (int s = 0; s < hw::kMaxStage; ++s)
                waves[(size_t) i][(size_t) s].configure (tone.frequency (i, s),
                                                         params.tauScale * hw::kChargeR * hw::kTimingC[(size_t) s],
                                                         params.pulseScale * hw::kPulseWidthPerFarad * hw::kCouplingC[(size_t) s],
                                                         hw::kMaxPulseFraction);
    }

    void updateEnvelopeCoefficients()
    {
        for (int sec = 0; sec < kNumSections; ++sec)
        {
            const double ta = hw::kAttackTauMin * std::pow (hw::kAttackTauMax / hw::kAttackTauMin, params.attack[(size_t) sec]);
            const double tr = hw::kReleaseTauMin * std::pow (hw::kReleaseTauMax / hw::kReleaseTauMin, params.sustain[(size_t) sec]);
            attackCoeff[(size_t) sec] = 1.0 - std::exp (-1.0 / (ta * sampleRate));
            releaseCoeff[(size_t) sec] = 1.0 - std::exp (-1.0 / (tr * sampleRate));
        }
    }

    double sampleRate = 48000.0;
    int maxBlockSize = 512;
    EngineParams params;
    ToneGenerator tone;
    std::array<std::array<KeyerWave, hw::kMaxStage>, ToneGenerator::kNumNotes> waves {};
    std::array<std::array<Cell, kNumFootages>, kNumKeys> cells {};
    std::array<double, kNumKeys> cellConductance {};
    std::array<bool, kNumKeys> keyDown {};
    std::array<double, kNumKeys> envelope {};
    std::array<double, kNumSections> attackCoeff {}, releaseCoeff {};
    std::array<std::array<Register, kNumFootages>, kNumSections> registers;
    double summerG = 0.0, summerZ = 0.0, modeNetG = 0.0, modeNetZ = 0.0, dcG = 0.0, dcZ = 0.0;
};
} // namespace logan
