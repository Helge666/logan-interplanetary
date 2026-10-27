#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// Parameter IDs are the contract with the GUI (see ARCHITEKTUR.md, section 6). Never rename an ID
// once released; add new ones instead.
namespace logan::param
{
inline constexpr const char* masterVolume = "master_volume";
inline constexpr const char* octave = "octave";
inline constexpr const char* splitKey = "split_key";

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
} // namespace logan::param
