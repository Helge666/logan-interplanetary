#pragma once

// Logan String Melody II engine: framework-free, real-time safe (no allocation after prepare()).
//
// Signal chain so far (ARCHITEKTUR.md, section 4):
//   ToneGenerator (MK50240 + divider chains)
//   -> keying cells per key and footage (RC "shark fin", amplitude = key envelope)
//   -> six footage busses (treble/bass x 4'/8'/16', split movable)
//   -> register networks (CR ladders + drawbar pots)
//   -> LM3900 summer (560K || 68p), plus the monophonic bass/perc section (Mod. 118)
//   -> mode routing: ACC = dry path through the 100K/1n network; O / ORCH / ORGAN = three BBD
//      lines (Mod. 120/121); SOLO = one BBD line through the SOLO network
//   -> coupling high-pass -> output (mono; optional stereo spread of the three lines)
//   -> character: output noise floor, mains hum, BBD noise, oscillator drift, unit tolerances
//   -> output stage (soft saturation) -> IMPED. rheostat into the amp input -> optional noise gate

#include "BassPerc.h"
#include "Character.h"
#include "Components.h"
#include "OutputStage.h"
#include "Ensemble.h"
#include "KeyerWave.h"
#include "Matched.h"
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

// Panel buttons (exclusive, like the hardware).
enum class Mode
{
    O = 0,
    ACC,
    SOLO,
    ORCH,
    ORGAN
};
inline constexpr int kNumModes = 5;

namespace mode
{
// Per-mode routing gains and ensemble depth scales (calibrated, analysis/M2_CALIBRATION.md).
struct Routing
{
    double dry, lines, solo, slowDepth, fastDepth;
};
inline constexpr std::array<Routing, kNumModes> kRouting { {
    { 0.0, 1.0, 0.0, 1.0, 1.0 },  // O
    { 1.0, 0.0, 0.0, 1.0, 1.0 },  // ACC (dry)
    { 0.0, 0.0, 1.0, 1.0, 1.0 },  // SOLO (one line)
    { 0.0, 1.0, 0.0, 1.0, 1.0 },  // ORCH (like O + register preset)
    { 0.0, 1.0, 0.0, 0.7, 0.25 }, // ORGAN (reduced, mostly slow modulation)
} };
// ORCH recalls a fixed register mix (drawbar travel 0..1, [section][footage]).
inline constexpr std::array<std::array<double, 3>, 2> kOrchDrawbars { { { 0.85, 1.0, 1.0 }, { 0.85, 1.0, 1.0 } } };
inline constexpr double kLineGain = 0.40;     // per BBD line relative to the dry path
inline constexpr double kSoloGain = 0.75;
inline constexpr double kSoloShelfHz = 250.0; // SOLO network: low shelf
inline constexpr double kSoloShelfDb = -4.0;
inline constexpr double kBassGain = 0.6, kPercGain = 0.8; // bass/perc volts at full drawbar
inline constexpr double kRampSeconds = 0.015; // click-free mode switching and control smoothing
} // namespace mode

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

    Mode mode = Mode::O;
    double bassLevel = 0.0, percLevel = 0.0; // drawbar travel 0..1 (Mod. 118)
    bool stereo = false;                     // spread the three BBD lines left / right / centre (not original)
    double impedance = 0.0;                  // IMPED. screw: series rheostat travel 0..1 (0 = 0 ohm)
    double lineSpread = 0.0;                 // centre-delay tolerance between the BBD lines (seconds)

    // Character of the unit (1 = levels measured on Kebu's unit).
    double noiseAmount = 1.0;  // output floor and BBD noise
    double humAmount = 1.0;
    double mainsHz = 50.0;     // 50 or 60
    double driftAmount = 1.0;  // master oscillator wander
    double tolerance = 0.0;    // 0 = nominal components, 1 = typical spread of a real unit
    uint32_t unitSeed = 1;     // which "unit" (tolerance pattern)
    uint32_t take = 0;         // independent performance on the same unit: noise, drift, hum and LFO phases
                               // (dual stereo = two takes hard left/right). Takes effect in prepare().

    // Optional noise gate (off like the hardware; many players used one).
    bool gate = false;
    double gateThresholdDb = -50.0, gateRangeDb = 20.0, gateRelease = 0.15;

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
        summerLp.setup (sampleRate, summerCutoff());
        modeNetLp.setup (sampleRate, 1.0 / (2.0 * kPi * hw::kModeNetR * hw::kModeNetC));
        dcG = std::tan (kPi * kDcBlockHz / sampleRate);
        soloShelfG = std::tan (kPi * mode::kSoloShelfHz / sampleRate);
        rampCoeff = 1.0 - std::exp (-1.0 / (mode::kRampSeconds * sampleRate));
        drawbarCoeff = 1.0 - std::exp (-(double) kDrawbarInterval / (mode::kRampSeconds * sampleRate));
        controlCoeff = 1.0 - std::exp (-(double) kControlInterval / (mode::kRampSeconds * sampleRate));
        ensemble.setTake (params.take);
        ensemble.prepare (sampleRate);
        bassPerc.prepare (sampleRate);
        const uint64_t takeMix = (uint64_t) params.take * 0x9E3779B97F4A7C15ull;
        outNoise.prepare (sampleRate, chr::kOutputNoisePsd, 0x5EED ^ takeMix);
        mixNoise.prepare (sampleRate, chr::kMixerNoisePsd, 0xC0FFEE ^ takeMix);
        hum.prepare (sampleRate, params.mainsHz);
        hum.setPhase (2.399963229728653 * params.take);
        drift.prepare (sampleRate / kControlInterval, (0xD71F7 + params.unitSeed) ^ takeMix);
        levelWander.prepare (sampleRate / kControlInterval, (0x1E7E1 + params.unitSeed) ^ takeMix, chr::kLevelWanderDb, chr::kLevelWanderHz);
        for (auto& o : outputStage)
            o.prepare (sampleRate);
        for (auto& j : outputJack)
            j.prepare (sampleRate);
        gate.prepare (sampleRate);
        applyCharacter();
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
        summerLp.reset();
        modeNetLp.reset();
        dcZ = dcZR = soloShelfZ = 0.0;
        ensemble.reset();
        bassPerc.reset();
        settle();
    }

    // Jumps all smoothed controls (drawbars, levels, mode routing) to their targets. Call after a
    // preset load or at startup; normal parameter changes glide (mode::kRampSeconds).
    void settle()
    {
        for (int sec = 0; sec < kNumSections; ++sec)
            for (int f = 0; f < kNumFootages; ++f)
            {
                drawbarNow[(size_t) sec][(size_t) f] = drawbarTarget (sec, f);
                registers[(size_t) sec][(size_t) f].setLevel (drawbarNow[(size_t) sec][(size_t) f]);
            }
        drawbarsMoving = false;
        bassNow = bassTarget;
        percNow = percTarget;
        noiseNow = params.noiseAmount;
        humNow = params.humAmount;
        impedanceNow = params.impedance;
        for (auto& j : outputJack)
            j.setTravel (impedanceNow);
        routing = target();
    }

    void setParams (const EngineParams& p)
    {
        const bool retune = std::fabs (p.tuningCents - params.tuningCents) > 1e-9;
        const bool remap = p.lowestNote != params.lowestNote;
        const bool reshape = std::fabs (p.pulseScale - params.pulseScale) > 1e-12 || std::fabs (p.tauScale - params.tauScale) > 1e-12
                             || std::fabs (p.tolerance - params.tolerance) > 1e-12 || p.unitSeed != params.unitSeed;
        const bool mainsChanged = std::fabs (p.mainsHz - params.mainsHz) > 1e-9;
        params = p;
        if (reshape)
            tolerances = Tolerances::make (params.unitSeed, params.tolerance);
        if (retune || reshape)
        {
            tone.setNoteOffsets (tolerances.noteCents);
            tone.setTuning (params.tuningCents);
            configureWaves();
        }
        if (mainsChanged)
            hum.prepare (sampleRate, params.mainsHz);
        if (remap)
        {
            allNotesOff();
            updateCellMap();
        }
        for (int sec = 0; sec < kNumSections; ++sec)
            for (int f = 0; f < kNumFootages; ++f)
                if (std::fabs (drawbarTarget (sec, f) - drawbarNow[(size_t) sec][(size_t) f]) > 0.0)
                    drawbarsMoving = true;
        bassTarget = mode::kBassGain * Register::taper (params.bassLevel);
        percTarget = mode::kPercGain * Register::taper (params.percLevel);
        applyCharacter();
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

        // Monophonic bass: lowest held key of the bass section, one octave below (divider + 1).
        int bassKey = -1, bassNote = 0, bassStage = 0;
        for (int k = 0; k < std::min (params.splitKey, kNumKeys); ++k)
            if (keyDown[(size_t) k] && ToneGenerator::locate (params.lowestNote + k, bassNote, bassStage))
            {
                bassKey = k;
                break;
            }
        const auto goal = target();

        for (int n = 0; n < numSamples; ++n)
        {
            // Drawbars glide towards their targets; the register networks are re-solved every
            // kDrawbarInterval samples while they move (zipper-free automation).
            if (drawbarsMoving && ++drawbarCounter >= kDrawbarInterval)
            {
                drawbarCounter = 0;
                glideDrawbars();
            }
            glide (bassNow, bassTarget, rampCoeff);
            glide (percNow, percTarget, rampCoeff);
            glide (noiseNow, params.noiseAmount, rampCoeff);
            glide (humNow, params.humAmount, rampCoeff);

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
                    summerIn += tolerances.registerGain[(size_t) sec][(size_t) f]
                                * (r.process (bus[(size_t) sec][(size_t) f]) + params.directMix * r.aux());
                }

            // Master oscillator drift (control rate).
            if (++controlCounter >= kControlInterval)
            {
                controlCounter = 0;
                if (std::fabs (params.impedance - impedanceNow) > 0.0)
                {
                    glide (impedanceNow, params.impedance, controlCoeff);
                    for (auto& j : outputJack)
                        j.setTravel (impedanceNow);
                }
                if (params.driftAmount > 0.0)
                {
                    tone.setTuning (params.tuningCents + params.driftAmount * drift.next());
                    supplyGain = std::pow (10.0, params.driftAmount * levelWander.next() / 20.0);
                }
                else
                    supplyGain = 1.0;
            }

            // LM3900 summer: v = I * 560K, first-order low-pass.
            const double vLp = summerLp.process (summerIn * hw::kSummerR * supplyGain);
            // Bass section (Mod. 118) enters the summers like the registers.
            double bassOut = 0.0, percOut = 0.0;
            bassPerc.process (bassKey, bassKey >= 0 ? tone.phase (bassNote, bassStage + 1) : 0.0,
                              bassKey >= 0 ? tone.increment (bassNote, bassStage + 1) : 0.0, bassOut, percOut);
            const double vSum = vLp + bassNow * bassOut + percNow * percOut
                                + (noiseNow > 0.0 ? noiseNow * mixNoise.next() : 0.0);

            // Smoothed mode routing.
            routing.dry += (goal.dry - routing.dry) * rampCoeff;
            routing.lines += (goal.lines - routing.lines) * rampCoeff;
            routing.solo += (goal.solo - routing.solo) * rampCoeff;
            routing.slowDepth += (goal.slowDepth - routing.slowDepth) * rampCoeff;
            routing.fastDepth += (goal.fastDepth - routing.fastDepth) * rampCoeff;

            // ACC / dry path: mode network RC low-pass.
            const double vMode = modeNetLp.process (vSum);

            // Ensemble lines (run continuously so a mode switch never starts from silence).
            std::array<double, Ensemble::kLines> line {};
            ensemble.process (vSum, routing.slowDepth, routing.fastDepth, line);

            // SOLO network on line 0: low shelf (TPT one-pole split).
            const double shelfLp = (soloShelfG * line[0] + soloShelfZ) / (1.0 + soloShelfG);
            soloShelfZ = 2.0 * shelfLp - soloShelfZ;
            const double solo = line[0] + (soloShelfGain - 1.0) * shelfLp;

            const double common = routing.dry * vMode + routing.solo * mode::kSoloGain * solo;
            const double g = routing.lines * mode::kLineGain;
            double l = common, r = common;
            if (params.stereo)
            {
                l += g * (1.5 * line[0] + 0.75 * line[2]);
                r += g * (1.5 * line[1] + 0.75 * line[2]);
            }
            else
            {
                l += g * (line[0] + line[1] + line[2]);
                r = l;
            }

            // Coupling capacitor into the next stage: first-order high-pass (TPT), per channel.
            const double hl = (dcG * l + dcZ) / (1.0 + dcG);
            dcZ = 2.0 * hl - dcZ;
            const double hr = (dcG * r + dcZR) / (1.0 + dcG);
            dcZR = 2.0 * hr - dcZR;

            // Output amplifier: noise floor and mains hum enter here, then the saturating stage.
            const double floorV = (noiseNow > 0.0 ? noiseNow * outNoise.next() : 0.0)
                                 + (humNow > 0.0 ? humNow * hum.next() : 0.0);
            double ol = outputJack[0].process (outputStage[0].process (l - hl + floorV));
            double orr = outputJack[1].process (outputStage[1].process (r - hr + floorV));
            if (params.gate)
            {
                const double gGate = gate.process (0.5 * (ol + orr) * outScale);
                ol *= gGate;
                orr *= gGate;
            }
            left[n] = (float) (ol * outScale);
            right[n] = (float) (orr * outScale);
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

    mode::Routing target() const { return mode::kRouting[(size_t) params.mode]; }

    // ORCH recalls its own register mix; otherwise the drawbars.
    double drawbarTarget (int sec, int f) const
    {
        return params.mode == Mode::ORCH ? mode::kOrchDrawbars[(size_t) sec][(size_t) f]
                                         : params.drawbar[(size_t) sec][(size_t) f];
    }

    static void glide (double& value, double goal, double coeff)
    {
        value += (goal - value) * coeff;
        if (std::fabs (goal - value) < 1e-9)
            value = goal;
    }

    void glideDrawbars()
    {
        drawbarsMoving = false;
        for (int sec = 0; sec < kNumSections; ++sec)
            for (int f = 0; f < kNumFootages; ++f)
            {
                double& now = drawbarNow[(size_t) sec][(size_t) f];
                const double goal = drawbarTarget (sec, f);
                now += (goal - now) * drawbarCoeff;
                if (std::fabs (goal - now) < 1e-4)
                    now = goal;
                else
                    drawbarsMoving = true;
                registers[(size_t) sec][(size_t) f].setLevel (now);
            }
    }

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

    void applyCharacter()
    {
        ensemble.setSpread (params.lineSpread + tolerances.lineSpread);
        ensemble.setLfoRate (tolerances.lfoRate);
        ensemble.setLfoDepth (tolerances.lfoDepth);
        ensemble.setNoiseAmount (params.noiseAmount);
        gate.setThresholdDb (params.gateThresholdDb);
        gate.setRangeDb (params.gateRangeDb);
        gate.setRelease (params.gateRelease);
    }

    void configureWaves()
    {
        for (int i = 0; i < ToneGenerator::kNumNotes; ++i)
            for (int s = 0; s < hw::kMaxStage; ++s)
                waves[(size_t) i][(size_t) s].configure (tone.frequency (i, s),
                                                         params.tauScale * tolerances.stageTau[(size_t) s] * hw::kChargeR * hw::kTimingC[(size_t) s],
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
    MatchedOnePole summerLp, modeNetLp;
    double dcG = 0.0, dcZ = 0.0, dcZR = 0.0;
    double soloShelfG = 0.0, soloShelfZ = 0.0, rampCoeff = 1.0;
    const double soloShelfGain = std::pow (10.0, mode::kSoloShelfDb / 20.0);
    double bassTarget = 0.0, percTarget = 0.0, bassNow = 0.0, percNow = 0.0, noiseNow = 0.0, humNow = 0.0;
    static constexpr int kDrawbarInterval = 8;
    std::array<std::array<double, kNumFootages>, kNumSections> drawbarNow {};
    double drawbarCoeff = 1.0, controlCoeff = 1.0, impedanceNow = 0.0;
    int drawbarCounter = 0;
    bool drawbarsMoving = false;
    mode::Routing routing {};
    Ensemble ensemble;
    BassPerc bassPerc;

    static constexpr int kControlInterval = 32;
    int controlCounter = 0;
    Tolerances tolerances = Tolerances::make (1, 0.0);
    WhiteNoise outNoise, mixNoise;
    Hum hum;
    Drift drift, levelWander;
    double supplyGain = 1.0;
    std::array<OutputStage, 2> outputStage;
    std::array<OutputJack, 2> outputJack;
    Gate gate;
};
} // namespace logan
