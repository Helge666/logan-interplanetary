#include "PluginProcessor.h"

#include "Parameters.h"
#include "PluginEditor.h"
#include "Presets.h"

LoganRunsProcessor::LoganRunsProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "LoganRuns", logan::param::createLayout())
{
}

void LoganRunsProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
    monoScratch.assign ((size_t) std::max (samplesPerBlock, 1), 0.0f);
    outputGain.reset (sampleRate, 0.02);
    updateEngineParams();
    engine.settle();
    outputGain.setCurrentAndTargetValue (outputGain.getTargetValue());
}

int LoganRunsProcessor::getNumPrograms()
{
    return (int) logan::presets::kNames.size();
}

void LoganRunsProcessor::setCurrentProgram (int index)
{
    if (index < 0 || index >= getNumPrograms())
        return;
    currentProgram = index;
    logan::presets::apply (state, index);
}

const juce::String LoganRunsProcessor::getProgramName (int index)
{
    return index >= 0 && index < getNumPrograms() ? juce::String (logan::presets::kNames[(size_t) index]) : juce::String();
}

bool LoganRunsProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void LoganRunsProcessor::updateEngineParams()
{
    auto p = engine.getParams();
    p.lowestNote = 12 * (static_cast<int> (*state.getRawParameterValue (logan::param::octave)) + 2);
    p.splitKey = static_cast<int> (*state.getRawParameterValue (logan::param::splitKey));
    p.tuningCents = *state.getRawParameterValue (logan::param::tuning);
    p.impedance = *state.getRawParameterValue (logan::param::impedance) / 100.0;
    for (size_t sec = 0; sec < 2; ++sec)
    {
        for (size_t f = 0; f < 3; ++f)
            p.drawbar[sec][f] = *state.getRawParameterValue (logan::param::drawbar[sec][f]) / 10.0;
        p.attack[sec] = *state.getRawParameterValue (logan::param::attack[sec]) / 10.0;
        p.sustain[sec] = *state.getRawParameterValue (logan::param::sustain[sec]) / 10.0;
    }
    p.bassLevel = *state.getRawParameterValue (logan::param::bassBass) / 10.0;
    p.percLevel = *state.getRawParameterValue (logan::param::bassPerc) / 10.0;
    p.mode = static_cast<logan::Mode> (static_cast<int> (*state.getRawParameterValue (logan::param::mode)));
    p.stereo = *state.getRawParameterValue (logan::param::stereo) > 0.5f;
    p.noiseAmount = *state.getRawParameterValue (logan::param::noise) / 100.0;
    p.humAmount = *state.getRawParameterValue (logan::param::hum) / 100.0;
    p.mainsHz = *state.getRawParameterValue (logan::param::mains) > 0.5f ? 60.0 : 50.0;
    p.driftAmount = *state.getRawParameterValue (logan::param::drift) / 100.0;
    p.tolerance = *state.getRawParameterValue (logan::param::tolerance) / 100.0;
    p.unitSeed = (uint32_t) static_cast<int> (*state.getRawParameterValue (logan::param::unitSeed));
    p.gate = *state.getRawParameterValue (logan::param::gate) > 0.5f;
    p.gateThresholdDb = *state.getRawParameterValue (logan::param::gateThreshold);
    p.gateRangeDb = *state.getRawParameterValue (logan::param::gateRange);
    p.gateRelease = *state.getRawParameterValue (logan::param::gateRelease);
    engine.setParams (p);
    outputGain.setTargetValue (juce::Decibels::decibelsToGain (
        state.getRawParameterValue (logan::param::masterVolume)->load(), -60.0f));
}

void LoganRunsProcessor::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn())
        engine.noteOn (m.getNoteNumber());
    else if (m.isNoteOff())
        engine.noteOff (m.getNoteNumber());
    else if (m.isAllNotesOff() || m.isAllSoundOff())
        engine.allNotesOff();
}

void LoganRunsProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    updateEngineParams();

    const int numSamples = buffer.getNumSamples();
    keyboardState.processNextMidiBuffer (midi, 0, numSamples, true);
    float* left = buffer.getWritePointer (0);
    float* right = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;

    // Renders [start, start + len); on a mono bus the stereo result is folded down.
    auto render = [&] (int start, int len)
    {
        while (len > 0)
        {
            const int n = right != nullptr ? len : std::min (len, (int) monoScratch.size());
            engine.process (left + start, right != nullptr ? right + start : monoScratch.data(), n);
            if (right == nullptr)
                for (int i = 0; i < n; ++i)
                    left[start + i] = 0.5f * (left[start + i] + monoScratch[(size_t) i]);
            start += n;
            len -= n;
        }
    };

    // Sample-accurate MIDI: render up to each event, then apply it.
    int pos = 0;
    for (const auto meta : midi)
    {
        const int eventPos = juce::jlimit (0, numSamples, meta.samplePosition);
        if (eventPos > pos)
            render (pos, eventPos - pos);
        handleMidi (meta.getMessage());
        pos = std::max (pos, eventPos);
    }
    if (pos < numSamples)
        render (pos, numSamples - pos);

    outputGain.applyGain (buffer, numSamples);
}

juce::AudioProcessorEditor* LoganRunsProcessor::createEditor()
{
    return new LoganRunsEditor (*this);
}

void LoganRunsProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto tree = state.copyState();
    tree.setProperty ("program", currentProgram, nullptr);
    if (auto xml = tree.createXml())
        copyXmlToBinary (*xml, destData);
}

void LoganRunsProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes); xml != nullptr && xml->hasTagName (state.state.getType()))
    {
        auto tree = juce::ValueTree::fromXml (*xml);
        currentProgram = juce::jlimit (0, getNumPrograms() - 1, (int) tree.getProperty ("program", 0));
        state.replaceState (tree);
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new LoganRunsProcessor();
}
