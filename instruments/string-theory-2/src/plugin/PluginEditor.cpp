#include "PluginEditor.h"

LoganRunsEditor::LoganRunsEditor (LoganRunsProcessor& p)
    : AudioProcessorEditor (p),
      processor (p),
      generic (p),
      keyboard (p.getKeyboardState(), juce::MidiKeyboardComponent::horizontalKeyboard)
{
    for (int i = 0; i < p.getNumPrograms(); ++i)
        presets.addItem (p.getProgramName (i), i + 1);
    presets.setSelectedId (p.getCurrentProgram() + 1, juce::dontSendNotification);
    presets.onChange = [this] { processor.setCurrentProgram (presets.getSelectedId() - 1); };
    addAndMakeVisible (presets);
    keyboard.setAvailableRange (logan::kDefaultLowestNote, logan::kDefaultLowestNote + logan::kNumKeys - 1);
    addAndMakeVisible (generic);
    addAndMakeVisible (keyboard);
    setSize (720, 350);
}

void LoganRunsEditor::resized()
{
    auto area = getLocalBounds();
    keyboard.setBounds (area.removeFromBottom (90));
    presets.setBounds (area.removeFromTop (28).reduced (4, 2).withWidth (200));
    generic.setBounds (area);
}
