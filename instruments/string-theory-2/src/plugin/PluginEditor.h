#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_gui_extra/juce_gui_extra.h>

#include "PluginProcessor.h"

#include <array>
#include <memory>
#include <optional>
#include <vector>

// Editor: the HTML/JS GUI (ui/) in a web view when available (LOGAN_WEB_UI), otherwise the generic
// parameter sliders plus an on-screen keyboard.
//
// Bridge to ui/plugin.js: native functions loganHello / loganSet / loganGesture / loganNote; a 30 Hz timer
// pushes changed parameters ("loganParams") and the held keys ("loganKeys") to the page.
class StringTheoryEditor final : public juce::AudioProcessorEditor,
                              private juce::Timer
{
public:
    explicit StringTheoryEditor (StringTheoryProcessor&);
    ~StringTheoryEditor() override;

    void resized() override;

private:
    void timerCallback() override;
    void buildFallbackEditor();

#if LOGAN_WEB_UI
    juce::WebBrowserComponent::Options webOptions();
    static std::optional<juce::WebBrowserComponent::Resource> resource (const juce::String& url);
    juce::var helloPayload();
    juce::RangedAudioParameter* parameter (const juce::String& id) const;
    void endAllGestures();

    std::unique_ptr<juce::WebBrowserComponent> web;
    bool pageReady = false;
    std::vector<juce::RangedAudioParameter*> params;
    std::vector<float> sentValues;
    std::vector<juce::RangedAudioParameter*> gestures;
    std::array<bool, logan::kNumKeys> sentKeys {};
    int sentLowestNote = -1;
#endif

    StringTheoryProcessor& processor;
    std::unique_ptr<juce::GenericAudioProcessorEditor> generic;
    std::unique_ptr<juce::MidiKeyboardComponent> keyboard;
    juce::ComboBox presets;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StringTheoryEditor)
};
