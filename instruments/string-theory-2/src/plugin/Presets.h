#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>

// Factory presets: the five panel buttons of the original (O, ACC., SOLO, ORCH., ORGAN). The
// instrument has no patch memory; a preset puts the panel (drawbars, attack/sustain, bass/perc) back
// to its default and selects the mode. Player settings stay as they are: volume, octave, split,
// pitch, stereo, character (noise, hum, drift, tolerance, unit) and gate.
namespace logan::presets
{
inline constexpr std::array<const char*, 5> kNames { "O", "ACC.", "SOLO", "ORCH.", "ORGAN" };

void apply (juce::AudioProcessorValueTreeState& state, int index);
} // namespace logan::presets
