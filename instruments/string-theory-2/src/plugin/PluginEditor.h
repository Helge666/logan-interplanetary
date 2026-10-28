#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>

#include "PluginProcessor.h"

// Temporary test editor (generic parameter sliders + on-screen keyboard) until the HTML/JS GUI is
// integrated via WebBrowserComponent (ARCHITEKTUR.md, section 6).
class LoganRunsEditor final : public juce::AudioProcessorEditor
{
public:
    explicit LoganRunsEditor (LoganRunsProcessor&);

    void resized() override;

private:
    LoganRunsProcessor& processor;
    juce::ComboBox presets;
    juce::GenericAudioProcessorEditor generic;
    juce::MidiKeyboardComponent keyboard;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LoganRunsEditor)
};
