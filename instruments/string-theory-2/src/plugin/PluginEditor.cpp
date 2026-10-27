#include "PluginEditor.h"

LoganRunsEditor::LoganRunsEditor (LoganRunsProcessor& p)
    : AudioProcessorEditor (p),
      generic (p),
      keyboard (p.getKeyboardState(), juce::MidiKeyboardComponent::horizontalKeyboard)
{
    keyboard.setAvailableRange (logan::kDefaultLowestNote, logan::kDefaultLowestNote + logan::kNumKeys - 1);
    addAndMakeVisible (generic);
    addAndMakeVisible (keyboard);
    setSize (720, 320);
}

void LoganRunsEditor::resized()
{
    auto area = getLocalBounds();
    keyboard.setBounds (area.removeFromBottom (90));
    generic.setBounds (area);
}
