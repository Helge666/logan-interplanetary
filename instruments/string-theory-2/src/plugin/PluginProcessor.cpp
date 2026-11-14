#include "PluginProcessor.h"

#include "Parameters.h"
#include "PluginEditor.h"
#include "Presets.h"

StringTheoryProcessor::StringTheoryProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      // "LoganRuns" is the type of the saved state (the name before String Theory II).
      // Never change it: projects saved with older builds would no longer load their settings.
      state (*this, nullptr, "LoganRuns", logan::param::createLayout())
{
    auto p2 = engine2.getParams();
    p2.take = 1;
    engine2.setParams (p2);
}

void StringTheoryProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    outputGain.reset (sampleRate, 0.02);
    updateEngineParams();
    engine.prepare (sampleRate, samplesPerBlock);
    engine2.prepare (sampleRate, samplesPerBlock);
    scratchA.assign ((size_t) std::max (samplesPerBlock, 1), 0.0f);
    scratchB.assign ((size_t) std::max (samplesPerBlock, 1), 0.0f);
    outputGain.setCurrentAndTargetValue (outputGain.getTargetValue());
}

int StringTheoryProcessor::getNumPrograms()
{
    return (int) logan::presets::kNames.size();
}

void StringTheoryProcessor::setCurrentProgram (int index)
{
    if (index < 0 || index >= getNumPrograms())
        return;
    currentProgram = index;
    logan::presets::apply (state, index);
}

const juce::String StringTheoryProcessor::getProgramName (int index)
{
    return index >= 0 && index < getNumPrograms() ? juce::String (logan::presets::kNames[(size_t) index]) : juce::String();
}

bool StringTheoryProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void StringTheoryProcessor::updateEngineParams()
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
    const int stereoMode = juce::roundToInt (state.getRawParameterValue (logan::param::stereoMode)->load());
    p.stereo = stereoMode == 1;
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

    // Dual: a second take of the same unit on the right channel. When it comes in, it starts from silence
    // with the keys that are already held.
    auto p2 = p;
    p2.stereo = false;
    p2.take = 1;
    engine2.setParams (p2);
    const bool wasDual = dual;
    dual = stereoMode == 2;
    if (dual && ! wasDual)
    {
        engine2.reset();
        for (int k = 0; k < logan::kNumKeys; ++k)
            if (engine.isKeyDown (k))
                engine2.noteOn (p.lowestNote + k);
    }
    outputGain.setTargetValue (juce::Decibels::decibelsToGain (
        state.getRawParameterValue (logan::param::masterVolume)->load(), -60.0f));
}

void StringTheoryProcessor::handleMidi (const juce::MidiMessage& m)
{
    for (auto* e : { &engine, &engine2 })
    {
        if (m.isNoteOn())
            e->noteOn (m.getNoteNumber());
        else if (m.isNoteOff())
            e->noteOff (m.getNoteNumber());
        else if (m.isAllNotesOff() || m.isAllSoundOff())
            e->allNotesOff();
    }
}

void StringTheoryProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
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
            const int n = std::min (len, (int) scratchA.size());
            float* l = left + start;
            float* r = right != nullptr ? right + start : scratchA.data();
            if (dual)
            {
                engine.process (l, scratchA.data(), n);              // take 1 (mono) -> left
                engine2.process (scratchB.data(), scratchA.data(), n); // take 2 (mono) -> right
                std::copy_n (scratchB.data(), n, r);
            }
            else
                engine.process (l, r, n);
            if (right == nullptr)
                for (int i = 0; i < n; ++i)
                    l[i] = 0.5f * (l[i] + scratchA[(size_t) i]);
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

juce::AudioProcessorEditor* StringTheoryProcessor::createEditor()
{
    return new StringTheoryEditor (*this);
}

void StringTheoryProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto tree = state.copyState();
    tree.setProperty ("program", currentProgram, nullptr);
    if (auto xml = tree.createXml())
        copyXmlToBinary (*xml, destData);
}

void StringTheoryProcessor::setStateInformation (const void* data, int sizeInBytes)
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
    return new StringTheoryProcessor();
}
