#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>

#include <dsp/LoganEngine.h>

#include <vector>

class StringTheoryProcessor final : public juce::AudioProcessor
{
public:
    StringTheoryProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }

    // Factory presets = the five panel buttons (Presets.h).
    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getState() { return state; }
    juce::MidiKeyboardState& getKeyboardState() { return keyboardState; }

private:
    void updateEngineParams();
    void handleMidi (const juce::MidiMessage& m);

    juce::AudioProcessorValueTreeState state;
    juce::MidiKeyboardState keyboardState; // on-screen keyboard of the test editor
    logan::LoganEngine engine;
    logan::LoganEngine engine2; // second take of the same unit, right channel in Dual stereo
    bool dual = false;
    juce::SmoothedValue<float> outputGain;
    std::vector<float> scratchA, scratchB;
    int currentProgram = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StringTheoryProcessor)
};
