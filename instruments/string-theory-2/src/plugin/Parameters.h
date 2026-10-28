#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>

// Parameter IDs are the contract with the GUI (see ARCHITEKTUR.md, section 6). Never rename an ID
// once released; add new ones instead.
namespace logan::param
{
inline constexpr const char* masterVolume = "master_volume";
inline constexpr const char* octave = "octave";
inline constexpr const char* splitKey = "split_key";
inline constexpr const char* tuning = "tuning";
inline constexpr const char* impedance = "impedance"; // IMPED. screw (output rheostat)

// Drawbars 0..10, indexed [section][footage] like EngineParams::drawbar (section 0 = treble, 1 = bass;
// footage 0 = violin, 1 = viola, 2 = cello).
inline constexpr std::array<std::array<const char*, 3>, 2> drawbar { { { "treble_violin", "treble_viola", "treble_cello" },
                                                                       { "bass_violin", "bass_viola", "bass_cello" } } };
inline constexpr std::array<const char*, 2> attack { "treble_attack", "bass_attack" };
inline constexpr std::array<const char*, 2> sustain { "treble_sustain", "bass_sustain" };
inline constexpr const char* bassBass = "bass_bass";
inline constexpr const char* bassPerc = "bass_perc";
inline constexpr const char* mode = "mode"; // choice: O, ACC, SOLO, ORCH, ORGAN
inline constexpr const char* stereoMode = "stereo_mode"; // choice: Mono, Wide (lines spread), Dual (two units L/R)

// Character of the unit (100 % = levels measured on a real unit).
inline constexpr const char* noise = "noise";
inline constexpr const char* hum = "hum";
inline constexpr const char* mains = "mains"; // choice: 50 Hz, 60 Hz
inline constexpr const char* drift = "drift";
inline constexpr const char* tolerance = "tolerance";
inline constexpr const char* unitSeed = "unit";
inline constexpr const char* gate = "gate";
inline constexpr const char* gateThreshold = "gate_threshold";
inline constexpr const char* gateRange = "gate_range";
inline constexpr const char* gateRelease = "gate_release";

// Look of the editor (no effect on the sound, not automatable): what lies under the instrument.
inline constexpr const char* backdrop = "backdrop"; // choice: Plain Black, Blue Velvet, Red Velvet

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
} // namespace logan::param
