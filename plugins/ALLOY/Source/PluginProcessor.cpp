#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
juce::String hz (float v)
{
    return v >= 1000.0f ? juce::String (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz";
}
juce::NormalisableRange<float> logRange (float a, float b)
{
    return { a, b,
             [] (float lo, float hi, float t) { return lo * std::pow (hi / lo, t); },
             [] (float lo, float hi, float v) { return std::log (v / lo) / std::log (hi / lo); },
             [] (float, float, float v) { return v; } };
}
const char* bandIds[] = { "0", "1", "2", "3" };
const char* bandNames[] = { "Low", "Low mid", "High mid", "Air" };
}

juce::AudioProcessorValueTreeState::ParameterLayout AlloyProcessor::createLayout()
{
    using Float = juce::AudioParameterFloat; using Choice = juce::AudioParameterChoice; using Bool = juce::AudioParameterBool;
    using Attr = juce::AudioParameterFloatAttributes;
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    auto db = [] (float v, int) { return (v > 0.05f ? "+" : "") + juce::String (std::abs (v) < 0.05f ? 0.0f : v, 1) + " dB"; };
    auto step = [] (float v, int) { return juce::String (v, 1); };
    auto hzf = [] (float v, int) { return hz (v); };

    l.add (std::make_unique<Choice> (juce::ParameterID { "lowFreq", 1 }, "Low freq", juce::StringArray { "20 Hz", "30 Hz", "60 Hz", "100 Hz" }, 2));
    l.add (std::make_unique<Float> (juce::ParameterID { "lowBoost", 1 }, "Low boost", juce::NormalisableRange<float> (0, 10, 0.1f), 0, Attr().withStringFromValueFunction (step)));
    l.add (std::make_unique<Float> (juce::ParameterID { "lowAtten", 1 }, "Low atten", juce::NormalisableRange<float> (0, 10, 0.1f), 0, Attr().withStringFromValueFunction (step)));
    l.add (std::make_unique<Float> (juce::ParameterID { "lmFreq", 1 }, "Low mid freq", logRange (100, 1500), 400, Attr().withStringFromValueFunction (hzf)));
    l.add (std::make_unique<Float> (juce::ParameterID { "lmGain", 1 }, "Low mid gain", juce::NormalisableRange<float> (-15, 15, 0.1f), 0, Attr().withStringFromValueFunction (db)));
    l.add (std::make_unique<Float> (juce::ParameterID { "hmFreq", 1 }, "High mid freq", logRange (800, 8000), 3000, Attr().withStringFromValueFunction (hzf)));
    l.add (std::make_unique<Float> (juce::ParameterID { "hmGain", 1 }, "High mid gain", juce::NormalisableRange<float> (-15, 15, 0.1f), 0, Attr().withStringFromValueFunction (db)));
    l.add (std::make_unique<Choice> (juce::ParameterID { "airFreq", 1 }, "Air freq", juce::StringArray { "5 kHz", "8 kHz", "10 kHz", "12 kHz", "16 kHz", "20 kHz" }, 3));
    l.add (std::make_unique<Float> (juce::ParameterID { "airBoost", 1 }, "Air boost", juce::NormalisableRange<float> (0, 10, 0.1f), 0, Attr().withStringFromValueFunction (step)));
    l.add (std::make_unique<Float> (juce::ParameterID { "airAtten", 1 }, "Air atten", juce::NormalisableRange<float> (0, 10, 0.1f), 0, Attr().withStringFromValueFunction (step)));
    for (int b = 0; b < al::kBands; ++b)
    {
        const juce::String i (bandIds[b]), n (bandNames[b]);
        l.add (std::make_unique<Bool> (juce::ParameterID { "dyn" + i, 1 }, n + " dynamic", false));
        l.add (std::make_unique<Choice> (juce::ParameterID { "ms" + i, 1 }, n + " channels", juce::StringArray { "Stereo", "Mid", "Side" }, 0));
        l.add (std::make_unique<Bool> (juce::ParameterID { "lin" + i, 1 }, n + " linear phase", false));
    }
    for (int k = 1; k <= al::kNotches; ++k)
    {
        const juce::String i (k);
        l.add (std::make_unique<Bool> (juce::ParameterID { "n" + i + "on", 1 }, "Notch " + i, false));
        l.add (std::make_unique<Float> (juce::ParameterID { "n" + i + "f", 1 }, "Notch " + i + " freq", logRange (20, 20000), 1000, Attr().withStringFromValueFunction (hzf)));
        l.add (std::make_unique<Float> (juce::ParameterID { "n" + i + "g", 1 }, "Notch " + i + " gain", juce::NormalisableRange<float> (-24, 6, 0.1f), -6, Attr().withStringFromValueFunction (db)));
        l.add (std::make_unique<Float> (juce::ParameterID { "n" + i + "q", 1 }, "Notch " + i + " Q", logRange (1, 24), 8, Attr().withStringFromValueFunction ([] (float v, int) { return "Q " + juce::String (v, 1); })));
    }
    l.add (std::make_unique<Choice> (juce::ParameterID { "circuit", 1 }, "Circuit", juce::StringArray { "Iron", "Valve", "Clean" }, 2));
    l.add (std::make_unique<Float> (juce::ParameterID { "drive", 1 }, "Drive", juce::NormalisableRange<float> (0, 100, 0.1f), 0,
                                    Attr().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; })));
    l.add (std::make_unique<Bool> (juce::ParameterID { "post", 1 }, "Circuit after EQ", true));
    l.add (std::make_unique<Float> (juce::ParameterID { "output", 1 }, "Output", juce::NormalisableRange<float> (-18, 18, 0.1f), 0, Attr().withStringFromValueFunction (db)));
    l.add (std::make_unique<Bool> (juce::ParameterID { "auto", 1 }, "Auto gain", false));
    l.add (std::make_unique<Float> (juce::ParameterID { "input", 1 }, "Input", juce::NormalisableRange<float> (-18, 18, 0.1f), 0, Attr().withStringFromValueFunction (db)));
    l.add (std::make_unique<Bool> (juce::ParameterID { "power", 1 }, "Power", true));
    return l;
}

AlloyProcessor::AlloyProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undo, "ALLOY", createLayout())
{
    startTimerHz (12);
}

bool AlloyProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return out == l.getMainInputChannelSet();
}

al::Settings AlloyProcessor::currentSettings() const
{
    auto v = [this] (const juce::String& id) { return apvts.getRawParameterValue (id)->load(); };
    al::Settings s;
    s.lowFreq = juce::roundToInt (v ("lowFreq")); s.lowBoost = v ("lowBoost"); s.lowAtten = v ("lowAtten");
    s.lmFreq = v ("lmFreq"); s.lmGain = v ("lmGain"); s.hmFreq = v ("hmFreq"); s.hmGain = v ("hmGain");
    s.airFreq = juce::roundToInt (v ("airFreq")); s.airBoost = v ("airBoost"); s.airAtten = v ("airAtten");
    for (int b = 0; b < al::kBands; ++b)
    {
        const juce::String i (bandIds[b]);
        s.band[(size_t) b] = { v ("dyn" + i) > 0.5f, juce::roundToInt (v ("ms" + i)), v ("lin" + i) > 0.5f };
    }
    for (int k = 0; k < al::kNotches; ++k)
    {
        const juce::String i (k + 1);
        s.notch[(size_t) k] = { v ("n" + i + "on") > 0.5f, v ("n" + i + "f"), v ("n" + i + "g"), v ("n" + i + "q") };
    }
    s.circuit = juce::roundToInt (v ("circuit")); s.drive = v ("drive"); s.post = v ("post") > 0.5f;
    s.outDb = v ("output"); s.autoGain = v ("auto") > 0.5f;
    s.inDb = v ("input"); s.power = v ("power") > 0.5f;
    return s;
}

void AlloyProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    hostBypass.prepare (sampleRate, juce::jmax (1, getMainBusNumInputChannels()), 0.25);
    engine.prepare (sampleRate, std::max (samplesPerBlock, 32));
    engine.setSettings (currentSettings(), true);
    firKey = {}; prepared = true;
    updateFirNow();
    latencyReport.now (engine.latency());
}

void AlloyProcessor::updateFirNow()
{
    if (! prepared) return;
    const auto s = currentSettings();
    const auto key = al::Engine::linKey (s);
    if (key == firKey) return;
    firKey = key;
    engine.buildFir (s);
}

void AlloyProcessor::timerCallback() { updateFirNow(); }

void AlloyProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    ::nd::cleanInput (buffer);
    hostBypass.bypass (buffer, getMainBusNumInputChannels(), getTotalNumOutputChannels(), getLatencySamples());
}

void AlloyProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    ::nd::cleanInput (buffer);                                        // a NaN or infinity from upstream must not get stuck in here
    hostBypass.push (buffer, getMainBusNumInputChannels());
    auto main = getBusBuffer (buffer, true, 0);
    const int n = buffer.getNumSamples(), ch = main.getNumChannels();
    if (ch == 0 || n == 0) return;
    engine.setSettings (currentSettings());
    latencyReport.set (engine.latency());                           // a band went LIN, or back (the host is told from the message thread)
    engine.process (main.getWritePointer (0), ch > 1 ? main.getWritePointer (1) : nullptr, n);
    for (int c = ch; c < getTotalNumOutputChannels(); ++c) buffer.clear (c, 0, n);
}

// ---- A / B
juce::ValueTree AlloyProcessor::snapshot() const
{
    juce::ValueTree t ("SLOT");
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            t.setProperty (rp->paramID, rp->getValue(), nullptr);
    t.setProperty ("presetName", presets.getCurrentName(), nullptr);
    return t;
}

void AlloyProcessor::restore (const juce::ValueTree& t)
{
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (t.hasProperty (rp->paramID))
            { rp->beginChangeGesture(); rp->setValueNotifyingHost ((float) t.getProperty (rp->paramID)); rp->endChangeGesture(); }
    if (t.hasProperty ("presetName")) presets.setCurrentName (t.getProperty ("presetName").toString());
}

void AlloyProcessor::toggleAB()
{
    auto other = apvts.state.getChildWithName ("SLOT").createCopy();
    auto now = snapshot();
    apvts.state.removeChild (apvts.state.getChildWithName ("SLOT"), nullptr);
    apvts.state.appendChild (now, nullptr);
    if (other.isValid()) restore (other);
    apvts.state.setProperty ("abSlot", 1 - abSlot(), nullptr);
}

void AlloyProcessor::copyToOther()
{
    apvts.state.removeChild (apvts.state.getChildWithName ("SLOT"), nullptr);
    apvts.state.appendChild (snapshot(), nullptr);
}

juce::AudioProcessorEditor* AlloyProcessor::createEditor() { return new AlloyEditor (*this); }

void AlloyProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void AlloyProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        { apvts.replaceState (juce::ValueTree::fromXml (*xml)); undo.clearUndoHistory(); }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new AlloyProcessor(); }
