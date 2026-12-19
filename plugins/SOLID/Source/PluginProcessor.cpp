#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::AudioProcessorValueTreeState::ParameterLayout SolidProcessor::createLayout()
{
    using Float = juce::AudioParameterFloat; using Choice = juce::AudioParameterChoice; using Bool = juce::AudioParameterBool;
    using Attr = juce::AudioParameterFloatAttributes;
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    auto db = [] (float v, int) { return (v > 0.05f ? "+" : "") + juce::String (std::abs (v) < 0.05f ? 0.0f : v, 1) + " dB"; };
    auto pct = [] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; };

    l.add (std::make_unique<Float> (juce::ParameterID { "threshold", 1 }, "Threshold", juce::NormalisableRange<float> (-15, 15, 0.1f), 0, Attr().withStringFromValueFunction (db)));
    l.add (std::make_unique<Choice> (juce::ParameterID { "ratio", 1 }, "Ratio", juce::StringArray { "1.5 : 1", "2 : 1", "4 : 1", "10 : 1" }, 1));
    l.add (std::make_unique<Choice> (juce::ParameterID { "attack", 1 }, "Attack", juce::StringArray { "0.1 ms", "0.3 ms", "1 ms", "3 ms", "10 ms", "30 ms" }, 5));
    l.add (std::make_unique<Choice> (juce::ParameterID { "release", 1 }, "Release", juce::StringArray { "0.1 s", "0.3 s", "0.6 s", "1.2 s", "AUTO" }, 4));
    l.add (std::make_unique<Float> (juce::ParameterID { "makeup", 1 }, "Makeup", juce::NormalisableRange<float> (-5, 15, 0.1f), 0, Attr().withStringFromValueFunction (db)));
    l.add (std::make_unique<Float> (juce::ParameterID { "range", 1 }, "Range", juce::NormalisableRange<float> (1, 20, 0.1f), 20,
                                    Attr().withStringFromValueFunction ([] (float v, int) { return v >= 19.95f ? juce::String ("OFF") : juce::String (v, 1) + " dB"; })));
    l.add (std::make_unique<Float> (juce::ParameterID { "scHpf", 1 }, "Sidechain HPF", juce::NormalisableRange<float> (0, 250, 1, 0.6f), 0,
                                    Attr().withStringFromValueFunction ([] (float v, int) { return v < 1 ? juce::String ("OFF") : juce::String (juce::roundToInt (v)) + " Hz"; })));
    l.add (std::make_unique<Float> (juce::ParameterID { "mix", 1 }, "Mix", juce::NormalisableRange<float> (0, 100, 0.1f), 100, Attr().withStringFromValueFunction (pct)));
    l.add (std::make_unique<Bool> (juce::ParameterID { "link", 1 }, "Stereo link", true));
    l.add (std::make_unique<Bool> (juce::ParameterID { "ms", 1 }, "Mid / side", false));
    l.add (std::make_unique<Choice> (juce::ParameterID { "analog", 1 }, "Analog", juce::StringArray { "Off", "On", "On + noise" }, 0));
    l.add (std::make_unique<Bool> (juce::ParameterID { "lufs", 1 }, "LUFS match", false));
    l.add (std::make_unique<Bool> (juce::ParameterID { "tone", 1 }, "Tone lock", false));
    l.add (std::make_unique<Bool> (juce::ParameterID { "extsc", 1 }, "External sidechain", false));
    l.add (std::make_unique<Choice> (juce::ParameterID { "flavour", 1 }, "Auto release", juce::StringArray { "Classic", "Smooth", "Punch" }, 0));
    l.add (std::make_unique<Bool> (juce::ParameterID { "tempo", 1 }, "Tempo release", false));
    l.add (std::make_unique<Float> (juce::ParameterID { "target", 1 }, "Target GR", juce::NormalisableRange<float> (0.5f, 8, 0.5f), 2,
                                    Attr().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " dB"; })));
    l.add (std::make_unique<Choice> (juce::ParameterID { "antipump", 1 }, "Anti-pump", juce::StringArray { "Off", "Warn", "Fix" }, 1));
    l.add (std::make_unique<Bool> (juce::ParameterID { "peakclip", 1 }, "Peak clip", false));
    l.add (std::make_unique<Bool> (juce::ParameterID { "lookahead", 1 }, "Lookahead", false));
    l.add (std::make_unique<Bool> (juce::ParameterID { "mixlock", 1 }, "Mix lock", false));
    l.add (std::make_unique<Bool> (juce::ParameterID { "delta", 1 }, "Delta", false));
    l.add (std::make_unique<Choice> (juce::ParameterID { "os", 1 }, "Oversampling", juce::StringArray { "Off", "2x", "4x" }, 1));
    l.add (std::make_unique<Bool> (juce::ParameterID { "power", 1 }, "In", true));
    return l;
}

SolidProcessor::SolidProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                                       .withInput ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, &undo, "SOLID", createLayout())
{
    presets.setMixLockQuery ([this] { return apvts.getRawParameterValue ("mixlock")->load() > 0.5f; });
}

bool SolidProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    if (out != l.getMainInputChannelSet()) return false;
    if (l.inputBuses.size() > 1)
    {
        const auto sc = l.getChannelSet (true, 1);
        if (! sc.isDisabled() && sc != juce::AudioChannelSet::mono() && sc != juce::AudioChannelSet::stereo()) return false;
    }
    return true;
}

sd::Settings SolidProcessor::currentSettings() const
{
    auto v = [this] (const juce::String& id) { return apvts.getRawParameterValue (id)->load(); };
    sd::Settings s;
    s.threshold = v ("threshold"); s.ratio = juce::roundToInt (v ("ratio")); s.attack = juce::roundToInt (v ("attack"));
    s.release = juce::roundToInt (v ("release")); s.makeup = v ("makeup"); s.range = v ("range") >= 19.95f ? 60.0f : v ("range");
    s.scHpf = v ("scHpf"); s.mix = v ("mix") * 0.01f;
    s.link = v ("link") > 0.5f; s.ms = v ("ms") > 0.5f; s.analog = juce::roundToInt (v ("analog"));
    s.lufs = v ("lufs") > 0.5f; s.toneLock = v ("tone") > 0.5f; s.extSc = v ("extsc") > 0.5f;
    s.flavour = juce::roundToInt (v ("flavour")); s.tempo = v ("tempo") > 0.5f; s.antiPump = juce::roundToInt (v ("antipump"));
    s.peakClip = v ("peakclip") > 0.5f; s.lookahead = v ("lookahead") > 0.5f; s.delta = v ("delta") > 0.5f;
    s.oversampling = juce::roundToInt (v ("os")); s.power = v ("power") > 0.5f;
    return s;
}

void SolidProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    hostBypass.prepare (sampleRate, juce::jmax (1, getMainBusNumInputChannels()), 0.25);
    engine.prepare (sampleRate, std::max (samplesPerBlock, 32));
    engine.prepareToneSplit();
    engine.setSettings (currentSettings());
    latencyReport.now (engine.latency());
}

void SolidProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    ::nd::cleanInput (buffer);
    hostBypass.bypass (buffer, getMainBusNumInputChannels(), getTotalNumOutputChannels(), getLatencySamples());
}

void SolidProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    ::nd::cleanInput (buffer);                                        // a NaN or infinity from upstream must not get stuck in here
    hostBypass.push (buffer, getMainBusNumInputChannels());
    auto main = getBusBuffer (buffer, true, 0);
    const int n = buffer.getNumSamples(), ch = main.getNumChannels();
    if (ch == 0 || n == 0) return;
    auto s = currentSettings();
    // the external sidechain, when it is switched on and the host feeds it
    const float* scL = nullptr; const float* scR = nullptr;
    if (getBusCount (true) > 1 && getBus (true, 1)->isEnabled())
    {
        auto sc = getBusBuffer (buffer, true, 1);
        hasExtSc.store (sc.getNumChannels() > 0);
        if (s.extSc && sc.getNumChannels() > 0) { scL = sc.getReadPointer (0); scR = sc.getNumChannels() > 1 ? sc.getReadPointer (1) : scL; }
    }
    else hasExtSc.store (false);
    engine.setSettings (s);
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto bpm = pos->getBpm()) engine.setTempo (*bpm);
            const bool playing = pos->getIsPlaying();
            const double t = pos->getTimeInSeconds().orFallback (0.0);
            engine.setTransport (playing, t);
            wasPlaying = playing;
        }
    latencyReport.set (engine.latency());                           // (the host is told from the message thread)
    engine.process (main.getWritePointer (0), ch > 1 ? main.getWritePointer (1) : nullptr, scL, scR, n);
    for (int c = ch; c < getTotalNumOutputChannels(); ++c) buffer.clear (c, 0, n);
}

void SolidProcessor::learnToggle()
{
    if (! engine.learning.load()) { engine.learnStart(); return; }
    const float target = apvts.getRawParameterValue ("target")->load();
    const float knob = engine.learnStop (target);
    if (std::isfinite (knob))
        if (auto* p = apvts.getParameter ("threshold"))
        { p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (knob)); p->endChangeGesture(); }
}

// ---- A / B
juce::ValueTree SolidProcessor::snapshot() const
{
    juce::ValueTree t ("SLOT");
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            t.setProperty (rp->paramID, rp->getValue(), nullptr);
    t.setProperty ("presetName", presets.getCurrentName(), nullptr);
    return t;
}

void SolidProcessor::restore (const juce::ValueTree& t)
{
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (t.hasProperty (rp->paramID))
            { rp->beginChangeGesture(); rp->setValueNotifyingHost ((float) t.getProperty (rp->paramID)); rp->endChangeGesture(); }
    if (t.hasProperty ("presetName")) presets.setCurrentName (t.getProperty ("presetName").toString());
}

void SolidProcessor::toggleAB()
{
    auto other = apvts.state.getChildWithName ("SLOT").createCopy();
    auto now = snapshot();
    apvts.state.removeChild (apvts.state.getChildWithName ("SLOT"), nullptr);
    apvts.state.appendChild (now, nullptr);
    if (other.isValid()) restore (other);
    apvts.state.setProperty ("abSlot", 1 - abSlot(), nullptr);
}

void SolidProcessor::copyToOther()
{
    apvts.state.removeChild (apvts.state.getChildWithName ("SLOT"), nullptr);
    apvts.state.appendChild (snapshot(), nullptr);
}

juce::AudioProcessorEditor* SolidProcessor::createEditor() { return new SolidEditor (*this); }

void SolidProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void SolidProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        { apvts.replaceState (juce::ValueTree::fromXml (*xml)); undo.clearUndoHistory(); }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SolidProcessor(); }
