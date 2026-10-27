#include "Parameters.h"

#include <dsp/LoganEngine.h>

namespace logan::param
{
juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { masterVolume, 1 }, "Volume",
        NormalisableRange<float> { -60.0f, 6.0f, 0.1f }, 0.0f,
        AudioParameterFloatAttributes().withLabel ("dB")));

    // Lowest key = C(octave + 1) in MIDI terms; 1 -> C2 (MIDI 36), the default.
    layout.add (std::make_unique<AudioParameterInt> (
        ParameterID { octave, 1 }, "Octave", -1, 3, (kDefaultLowestNote / 12) - 2));

    // Number of keys (from the left) that play the bass section. Original: 24.
    layout.add (std::make_unique<AudioParameterInt> (
        ParameterID { splitKey, 1 }, "Split", 0, kNumKeys, kDefaultSplitKey));

    return layout;
}
} // namespace logan::param
