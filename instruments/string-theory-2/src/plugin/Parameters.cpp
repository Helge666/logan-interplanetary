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

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { tuning, 1 }, "Pitch",
        NormalisableRange<float> { -50.0f, 50.0f, 0.1f }, 0.0f,
        AudioParameterFloatAttributes().withLabel ("ct")));

    // Drawbars 0..10 (like the panel scale). Defaults: a classic treble/bass string mix.
    static constexpr std::array<std::array<const char*, 3>, 2> names { { { "Treble Violin", "Treble Viola", "Treble Cello" },
                                                                          { "Bass Violin", "Bass Viola", "Bass Cello" } } };
    static constexpr std::array<std::array<float, 3>, 2> defaults { { { 6.0f, 7.0f, 4.0f }, { 4.0f, 6.0f, 8.0f } } };
    for (size_t sec = 0; sec < 2; ++sec)
        for (size_t f = 0; f < 3; ++f)
            layout.add (std::make_unique<AudioParameterFloat> (
                ParameterID { drawbar[sec][f], 1 }, names[sec][f],
                NormalisableRange<float> { 0.0f, 10.0f, 0.01f }, defaults[sec][f]));

    static constexpr std::array<const char*, 2> attackNames { "Treble Attack", "Bass Attack" };
    static constexpr std::array<const char*, 2> sustainNames { "Treble Sustain", "Bass Sustain" };
    for (size_t sec = 0; sec < 2; ++sec)
    {
        layout.add (std::make_unique<AudioParameterFloat> (
            ParameterID { attack[sec], 1 }, attackNames[sec], NormalisableRange<float> { 0.0f, 10.0f, 0.01f }, 3.0f));
        layout.add (std::make_unique<AudioParameterFloat> (
            ParameterID { sustain[sec], 1 }, sustainNames[sec], NormalisableRange<float> { 0.0f, 10.0f, 0.01f }, 5.0f));
    }

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { bassBass, 1 }, "Bass", NormalisableRange<float> { 0.0f, 10.0f, 0.01f }, 6.0f));
    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { bassPerc, 1 }, "Perc", NormalisableRange<float> { 0.0f, 10.0f, 0.01f }, 0.0f));
    layout.add (std::make_unique<AudioParameterChoice> (
        ParameterID { mode, 1 }, "Mode", StringArray { "O", "ACC.", "SOLO", "ORCH.", "ORGAN" }, 0));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { stereo, 1 }, "Stereo Ensemble", false));

    return layout;
}
} // namespace logan::param
