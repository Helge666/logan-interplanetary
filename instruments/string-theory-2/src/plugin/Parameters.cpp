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
        NormalisableRange<float> { -60.0f, 6.0f, 0.1f }, -6.0f,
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

    // IMPED. screw: 50K series rheostat at the output; lowers level and softens the top a little.
    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { impedance, 1 }, "Imped.",
        NormalisableRange<float> { 0.0f, 100.0f, 0.1f }, 15.0f,
        AudioParameterFloatAttributes().withLabel ("%")));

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
    // Mono like the original; Wide spreads the three BBD lines; Dual runs two takes of the same unit hard
    // left/right (double tracking, twice the CPU).
    layout.add (std::make_unique<AudioParameterChoice> (
        ParameterID { stereoMode, 1 }, "Stereo", StringArray { "Mono", "Wide", "Dual" }, 0));

    const auto percent = AudioParameterFloatAttributes().withLabel ("%");
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { noise, 1 }, "Noise", NormalisableRange<float> { 0.0f, 200.0f, 1.0f }, 45.0f, percent));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { hum, 1 }, "Hum", NormalisableRange<float> { 0.0f, 200.0f, 1.0f }, 100.0f, percent));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { mains, 1 }, "Mains", StringArray { "50 Hz", "60 Hz" }, 0));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { drift, 1 }, "Drift", NormalisableRange<float> { 0.0f, 200.0f, 1.0f }, 100.0f, percent));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { tolerance, 1 }, "Tolerance", NormalisableRange<float> { 0.0f, 100.0f, 1.0f }, 25.0f, percent));
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { unitSeed, 1 }, "Unit", 1, 999, 1));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { gate, 1 }, "Gate", false));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { gateThreshold, 1 }, "Gate Threshold",
        NormalisableRange<float> { -80.0f, -20.0f, 0.1f }, -50.0f, AudioParameterFloatAttributes().withLabel ("dB")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { gateRange, 1 }, "Gate Range",
        NormalisableRange<float> { 0.0f, 60.0f, 0.1f }, 20.0f, AudioParameterFloatAttributes().withLabel ("dB")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { gateRelease, 1 }, "Gate Release",
        NormalisableRange<float> { 0.02f, 1.0f, 0.001f, 0.5f }, 0.15f, AudioParameterFloatAttributes().withLabel ("s")));

    layout.add (std::make_unique<AudioParameterChoice> (
        ParameterID { backdrop, 1 }, "Backdrop", StringArray { "Plain Black", "Blue Velvet", "Red Velvet" }, 0,
        AudioParameterChoiceAttributes().withAutomatable (false)));

    return layout;
}
} // namespace logan::param
