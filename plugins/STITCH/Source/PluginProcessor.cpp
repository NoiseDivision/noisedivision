#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::AudioProcessorValueTreeState::ParameterLayout StitchProcessor::layout()
{
    using F = juce::AudioParameterFloat; using B = juce::AudioParameterBool;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    p.push_back (std::make_unique<F> (juce::ParameterID { "ceiling", 1 }, "Ceiling", juce::NormalisableRange<float> (-3.0f, 0.0f, 0.01f), -0.2f,
                                      juce::AudioParameterFloatAttributes().withLabel ("dBTP")
                                          .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 2) + " dBTP"; })));
    p.push_back (std::make_unique<F> (juce::ParameterID { "length", 1 }, "Length", juce::NormalisableRange<float> (0.25f, 2.0f, 0.01f, 0.6f), 0.5f,
                                      juce::AudioParameterFloatAttributes().withLabel ("ms")
                                          .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 2) + " ms"; })));
    p.push_back (std::make_unique<B> (juce::ParameterID { "link", 1 }, "Link", true));
    p.push_back (std::make_unique<B> (juce::ParameterID { "delta", 1 }, "Delta", false));
    return { p.begin(), p.end() };
}

StitchProcessor::StitchProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true).withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STITCH", layout())
{
}

stc::Settings StitchProcessor::settingsNow() const
{
    stc::Settings s;
    s.ceilingDb = param ("ceiling"); s.lengthMs = param ("length"); s.link = param ("link") > 0.5f; s.delta = param ("delta") > 0.5f;
    return s;
}

void StitchProcessor::prepareToPlay (double sampleRate, int)
{
    rate = sampleRate;
    engine.prepare (sampleRate);
    engine.apply (settingsNow());
    bypass.prepare (sampleRate, juce::jmax (1, getMainBusNumInputChannels()), 0.05);
    latency.now (latencyNow());
}

bool StitchProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return l.getMainInputChannelSet() == out;
}

void StitchProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    bypass.bypass (buffer, getMainBusNumInputChannels(), getTotalNumOutputChannels(), getLatencySamples());
}

void StitchProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int nIn = getMainBusNumInputChannels(), n = buffer.getNumSamples();
    for (int c = nIn; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, n);
    nd::cleanInput (buffer);
    bypass.push (buffer, nIn);
    const auto s = settingsNow();
    engine.apply (s);
    latency.set (engine.latencyFor (s));
    if (nIn <= 0 || n <= 0) return;
    engine.process (buffer.getWritePointer (0), nIn > 1 ? buffer.getWritePointer (1) : nullptr, n, nIn);
}

void StitchProcessor::setParam (const juce::String& id, float v)
{
    if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v));
}

void StitchProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto st = apvts.copyState(); st.setProperty ("version", JucePlugin_VersionString, nullptr);
    if (auto xml = st.createXml()) copyXmlToBinary (*xml, dest);
}

void StitchProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* StitchProcessor::createEditor() { return new StitchEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new StitchProcessor(); }
