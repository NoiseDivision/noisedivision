#include "PluginProcessor.h"
#include "PluginEditor.h"

MasterFuseProcessor::MasterFuseProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
}

juce::AudioProcessorValueTreeState::ParameterLayout MasterFuseProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "amount", 1 }, "Amount",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), kAmountDefault,
        juce::AudioParameterFloatAttributes()
            .withLabel ("%")
            .withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)); })));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "enabled", 1 }, "Enabled", true));

    // MATCH: brings the processed signal to the untouched signal's loudness, for fair on/off comparisons
    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "match", 1 }, "Level Match", false));

    // ---- the character (set together by the presets, see kPresets)
    // CLEAN: the crossovers only listen; what you hear is split by gentle bands that add back exactly (less phase turn)
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "clean", 1 }, "Clean Split", true));
    // TREE: the side narrowed by band after the bands: narrower lows, closed top
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "tree", 1 }, "Tree", false));
    // TRUE PEAK: the limiter holds the peaks between the samples too (dBTP); off, only the samples (louder, overs between them)
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "truepeak", 1 }, "True Peak", true));

    // ---- advanced section
    auto db = [] (float v, int) { return juce::String (v, 1); };

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "input", 1 }, "Input",
        juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (db)));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "limiter", 1 }, "Limiter Gain",
        juce::NormalisableRange<float> (0.0f, 12.0f, 0.1f), kLimiterGainDefault,
        juce::AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (db)));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "output", 1 }, "Output",
        juce::NormalisableRange<float> (-24.0f, 0.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (db)));

    return layout;
}

bool MasterFuseProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    auto out = l.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo())
           && out == l.getMainInputChannelSet();
}

void MasterFuseProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    hostBypass.prepare (sampleRate, juce::jmax (1, getMainBusNumInputChannels()), 0.25);
    dsp.setAmount (apvts.getRawParameterValue ("amount")->load() * kReferenceScale);
    // the limiter works at 0 dB and its output is then trimmed to the ceiling,
    // so the gain into it is the limiter gain plus the (negative) ceiling
    dsp.outputGainDb = apvts.getRawParameterValue ("limiter")->load() + dsp.ceilingDb;
    readCharacter();
    dsp.prepare (sampleRate);

    inputGain.reset (sampleRate, 0.03);
    outputGain.reset (sampleRate, 0.03);
    inputGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("input")->load()));
    outputGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("output")->load()));

    latency = dsp.getLatency();
    setLatencySamples (latency);

    for (auto& d : dryDelay)
        d.assign ((size_t) juce::jmax (1, latency), 0.0f);
    dryPos = 0;

    chunkSize = juce::jmax (16, samplesPerBlock);
    scratch.setSize (3, chunkSize);

    matcher.prepare (sampleRate);
    matchGain.reset (sampleRate, 0.25);
    matchGain.setCurrentAndTargetValue (1.0f);
    matchGainDb.store (0.0f);

    wetMix.reset (sampleRate, 0.015);
    wetMix.setCurrentAndTargetValue (apvts.getRawParameterValue ("enabled")->load() > 0.5f ? 1.0f : 0.0f);
}

void MasterFuseProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    ::nd::cleanInput (buffer);
    hostBypass.bypass (buffer, getMainBusNumInputChannels(), getTotalNumOutputChannels(), getLatencySamples());
}

void MasterFuseProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    ::nd::cleanInput (buffer);                                        // a NaN or infinity from upstream must not get stuck in here
    hostBypass.push (buffer, getMainBusNumInputChannels());

    const int numCh = juce::jmin (2, buffer.getNumChannels());
    const int total = buffer.getNumSamples();
    if (numCh == 0 || total == 0 || chunkSize == 0)
        return;

    dsp.setAmount (apvts.getRawParameterValue ("amount")->load() * kReferenceScale);
    dsp.outputGainDb = apvts.getRawParameterValue ("limiter")->load() + dsp.ceilingDb;
    readCharacter();
    inputGain.setTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("input")->load()));
    outputGain.setTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("output")->load()));
    wetMix.setTargetValue (apvts.getRawParameterValue ("enabled")->load() > 0.5f ? 1.0f : 0.0f);
    const bool match = apvts.getRawParameterValue ("match")->load() > 0.5f;

    const int delayLen = (int) dryDelay[0].size();

    // hosts may send more samples than they announced, so work in chunks
    for (int start = 0; start < total; start += chunkSize)
    {
        const int n = juce::jmin (chunkSize, total - start);

        float* left = buffer.getWritePointer (0, start);
        float* right = numCh > 1 ? buffer.getWritePointer (1, start) : scratch.getWritePointer (0);
        if (numCh == 1)
            juce::FloatVectorOperations::copy (right, left, n);

        // keep the untouched signal, delayed to line up with the processed one
        float* dry[2] = { scratch.getWritePointer (1), scratch.getWritePointer (2) };
        {
            const float* in[2] = { left, right };
            int pos = dryPos;
            for (int i = 0; i < n; ++i)
            {
                for (int ch = 0; ch < 2; ++ch)
                {
                    float& slot = dryDelay[ch][(size_t) pos];
                    dry[ch][i] = latency > 0 ? slot : in[ch][i];
                    slot = in[ch][i];
                }
                if (++pos >= delayLen) pos = 0;
            }
            dryPos = pos;
        }

        // input gain -> processing and limiter -> output gain
        if (inputGain.isSmoothing())
            for (int i = 0; i < n; ++i) { const float g = inputGain.getNextValue(); left[i] *= g; right[i] *= g; }
        else if (const float g = inputGain.getTargetValue(); g != 1.0f)
            for (int i = 0; i < n; ++i) { left[i] *= g; right[i] *= g; }

        dsp.process (left, right, n);

        if (outputGain.isSmoothing())
            for (int i = 0; i < n; ++i) { const float g = outputGain.getNextValue(); left[i] *= g; right[i] *= g; }
        else if (const float g = outputGain.getTargetValue(); g != 1.0f)
            for (int i = 0; i < n; ++i) { left[i] *= g; right[i] *= g; }

        // MATCH: keep measuring both signals, so the gain is ready the moment it's switched on
        matcher.analyse (dry[0], dry[1], left, right, n);
        matchGainDb.store (matcher.getGainDb());
        matchGain.setTargetValue (match ? juce::Decibels::decibelsToGain (matcher.getGainDb()) : 1.0f);
        if (matchGain.isSmoothing())
            for (int i = 0; i < n; ++i) { const float g = matchGain.getNextValue(); left[i] *= g; right[i] *= g; }
        else if (const float g = matchGain.getTargetValue(); g != 1.0f)
            for (int i = 0; i < n; ++i) { left[i] *= g; right[i] *= g; }

        // on/off switch: a short crossfade between processed and untouched
        if (wetMix.isSmoothing() || wetMix.getTargetValue() < 0.5f)
        {
            for (int i = 0; i < n; ++i)
            {
                const float m = wetMix.getNextValue();
                left[i]  = dry[0][i] + m * (left[i]  - dry[0][i]);
                right[i] = dry[1][i] + m * (right[i] - dry[1][i]);
            }
        }
    }
}

void MasterFuseProcessor::readCharacter() noexcept
{
    dsp.cleanSplit = apvts.getRawParameterValue ("clean")->load() > 0.5f;
    dsp.treeOn     = apvts.getRawParameterValue ("tree")->load() > 0.5f;
    dsp.truePeak   = apvts.getRawParameterValue ("truepeak")->load() > 0.5f;
}

void MasterFuseProcessor::applyPreset (int index)
{
    if (index < 0 || index >= kNumPresets) return;
    const auto& pr = kPresets[index];
    auto set = [this] (const char* id, bool v) { if (auto* prm = apvts.getParameter (id)) prm->setValueNotifyingHost (v ? 1.0f : 0.0f); };
    set ("clean", pr.clean); set ("tree", pr.tree); set ("truepeak", pr.truePeak);
}

int MasterFuseProcessor::currentPreset() const
{   // which preset the split and the tree match (TRUE PEAK can be changed on its own)
    // (the parameters themselves: their raw copies can still be a step behind while a change is being announced, which left
    // CLEAN lit when a host switched to TREE)
    const auto on = [this] (const char* id) { auto* prm = apvts.getParameter (id); return prm != nullptr && prm->getValue() > 0.5f; };
    const bool clean = on ("clean"), tree = on ("tree");
    for (int i = 0; i < kNumPresets; ++i)
        if (kPresets[i].clean == clean && kPresets[i].tree == tree) return i;
    return -1;
}

juce::AudioProcessorEditor* MasterFuseProcessor::createEditor()
{
    return new MasterFuseEditor (*this);
}

void MasterFuseProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void MasterFuseProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            // a session saved before 1.1.0 has no "clean": it keeps the sound it was made with (MODERN WIDE)
            bool hasClean = false;
            for (auto* e : xml->getChildIterator())
                if (e->getStringAttribute ("id") == "clean") hasClean = true;
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            if (! hasClean)
                if (auto* prm = apvts.getParameter ("clean")) prm->setValueNotifyingHost (0.0f);
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MasterFuseProcessor();
}
