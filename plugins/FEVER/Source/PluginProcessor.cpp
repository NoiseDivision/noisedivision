#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
juce::String hz (float v, int)
{
    return v >= 1000.0f ? juce::String (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz";
}
}

juce::AudioProcessorValueTreeState::ParameterLayout FeverProcessor::createLayout()
{
    using Float = juce::AudioParameterFloat;
    using Choice = juce::AudioParameterChoice;
    using Bool = juce::AudioParameterBool;
    using Attr = juce::AudioParameterFloatAttributes;
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    auto pct = [] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; };

    l.add (std::make_unique<Choice> (juce::ParameterID { "style", 1 }, "Style", juce::StringArray { "Tape", "Iron", "Germanium", "Triode", "Pentode" }, 0));
    l.add (std::make_unique<Float> (juce::ParameterID { "temp", 1 }, "Temperature", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 30.0f,
                                    Attr().withLabel ("%").withStringFromValueFunction (pct)));
    {   // HEAT BAND: two edges on a log scale (20 Hz and 20 kHz are off: the whole sound gets the heat)
        auto logRange = [] (float def)
        {
            juce::ignoreUnused (def);
            return juce::NormalisableRange<float> (fv::kBandMin, fv::kBandMax,
                [] (float a, float b, float t) { return a * std::pow (b / a, t); },
                [] (float a, float b, float v) { return std::log (v / a) / std::log (b / a); },
                [] (float, float, float v) { return v; });
        };
        l.add (std::make_unique<Float> (juce::ParameterID { "bandlo", 1 }, "Heat Band Low", logRange (20), fv::kBandMin,
                                        Attr().withLabel ("Hz").withStringFromValueFunction ([] (float v, int) { return v <= fv::kBandMin + 0.5f ? juce::String ("OFF") : hz (v, 0); })));
        l.add (std::make_unique<Float> (juce::ParameterID { "bandhi", 1 }, "Heat Band High", logRange (20000), fv::kBandMax,
                                        Attr().withLabel ("Hz").withStringFromValueFunction ([] (float v, int) { return v >= fv::kBandMax - 0.5f ? juce::String ("OFF") : hz (v, 0); })));
    }
    {
        juce::NormalisableRange<float> r (10.0f, 1000.0f, 0.1f); r.setSkewForCentre (80.0f);
        l.add (std::make_unique<Float> (juce::ParameterID { "lowcut", 1 }, "Low Cut", r, 10.0f,
                                        Attr().withLabel ("Hz").withStringFromValueFunction ([] (float v, int) { return v <= 10.5f ? juce::String ("OFF") : hz (v, 0); })));
    }
    l.add (std::make_unique<Bool> (juce::ParameterID { "bump", 1 }, "Bump", false));
    l.add (std::make_unique<Float> (juce::ParameterID { "tilt", 1 }, "Tilt", juce::NormalisableRange<float> (-6.0f, 6.0f, 0.1f), 0.0f,
                                    Attr().withLabel ("dB").withStringFromValueFunction ([] (float v, int)
                                    { return std::abs (v) < 0.05f ? juce::String ("0.0") : (v > 0 ? "+" : "") + juce::String (v, 1) + (v > 0 ? " bright" : " dark"); })));
    {
        juce::NormalisableRange<float> r (1000.0f, 22000.0f, 1.0f); r.setSkewForCentre (6000.0f);
        l.add (std::make_unique<Float> (juce::ParameterID { "highcut", 1 }, "High Cut", r, 22000.0f,
                                        Attr().withLabel ("Hz").withStringFromValueFunction ([] (float v, int) { return v >= 21000.0f ? juce::String ("OFF") : hz (v, 0); })));
    }
    l.add (std::make_unique<Bool> (juce::ParameterID { "steep", 1 }, "Steep", false));
    l.add (std::make_unique<Float> (juce::ParameterID { "mix", 1 }, "Mix", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f,
                                    Attr().withLabel ("%").withStringFromValueFunction (pct)));
    l.add (std::make_unique<Float> (juce::ParameterID { "output", 1 }, "Output", juce::NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f,
                                    Attr().withLabel ("dB").withStringFromValueFunction ([] (float v, int)
                                    { return (v > 0.05f ? "+" : "") + juce::String (std::abs (v) < 0.05f ? 0.0f : v, 1) + " dB"; })));
    l.add (std::make_unique<Bool> (juce::ParameterID { "auto", 1 }, "Auto Gain", true));
    l.add (std::make_unique<Choice> (juce::ParameterID { "channels", 1 }, "Channels", juce::StringArray { "Stereo", "Mid/Side", "Mid Only" }, 0));
    l.add (std::make_unique<Choice> (juce::ParameterID { "os", 1 }, "Oversampling", juce::StringArray { "2x", "4x", "8x" }, 1));
    l.add (std::make_unique<Bool> (juce::ParameterID { "delta", 1 }, "Delta", false));
    return l;
}

FeverProcessor::FeverProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "FEVER", createLayout())
{
}

bool FeverProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return out == l.getMainInputChannelSet();
}

fv::Settings FeverProcessor::currentSettings() const
{
    auto v = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    fv::Settings s;
    s.style = juce::roundToInt (v ("style"));
    s.temperature = v ("temp");
    s.bandLo = v ("bandlo"); s.bandHi = v ("bandhi");
    if (s.bandHi < s.bandLo) std::swap (s.bandLo, s.bandHi);
    s.lowCut = v ("lowcut");
    s.bump = v ("bump") > 0.5f;
    s.tiltDb = v ("tilt");
    s.highCut = v ("highcut");
    s.steep = v ("steep") > 0.5f;
    s.mix = v ("mix") * 0.01f;
    s.outDb = v ("output");
    s.autoGain = v ("auto") > 0.5f;
    s.channels = juce::roundToInt (v ("channels"));
    s.oversampling = juce::jlimit (0, 2, juce::roundToInt (v ("os")));
    s.delta = v ("delta") > 0.5f;
    return s;
}

void FeverProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, std::max (samplesPerBlock, 32));
    engine.setSettings (currentSettings());
    setLatencySamples (engine.latency());
}

void FeverProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    auto main = getBusBuffer (buffer, true, 0);
    const int n = buffer.getNumSamples(), ch = main.getNumChannels();
    if (ch == 0 || n == 0) return;

    engine.setSettings (currentSettings());
    if (engine.latency() != getLatencySamples()) setLatencySamples (engine.latency());   // oversampling changed

    float pin = 0.0f;
    for (int c = 0; c < ch; ++c) pin = std::max (pin, main.getMagnitude (c, 0, n));
    engine.process (main.getWritePointer (0), ch > 1 ? main.getWritePointer (1) : nullptr, n);
    float pout = 0.0f;
    for (int c = 0; c < ch; ++c) pout = std::max (pout, main.getMagnitude (c, 0, n));
    if (pin > inPeak.load()) inPeak.store (pin);
    if (pout > outPeak.load()) outPeak.store (pout);
    for (int c = ch; c < getTotalNumOutputChannels(); ++c) buffer.clear (c, 0, n);
}

// ---- A / B
juce::ValueTree FeverProcessor::snapshot() const
{
    juce::ValueTree t ("SLOT");
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (rp->paramID != "delta" && rp->paramID != "os")
                t.setProperty (rp->paramID, rp->getValue(), nullptr);
    t.setProperty ("presetName", presets.getCurrentName(), nullptr);
    return t;
}

void FeverProcessor::restore (const juce::ValueTree& t)
{
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (t.hasProperty (rp->paramID))
            {
                rp->beginChangeGesture(); rp->setValueNotifyingHost ((float) t.getProperty (rp->paramID)); rp->endChangeGesture();
            }
    if (t.hasProperty ("presetName")) presets.setCurrentName (t.getProperty ("presetName").toString());
}

void FeverProcessor::toggleAB()
{
    auto other = apvts.state.getChildWithName ("SLOT").createCopy();
    auto now = snapshot();
    apvts.state.removeChild (apvts.state.getChildWithName ("SLOT"), nullptr);
    apvts.state.appendChild (now, nullptr);
    if (other.isValid()) restore (other);         // the first time, B starts as a copy of A
    apvts.state.setProperty ("abSlot", 1 - abSlot(), nullptr);
}

void FeverProcessor::copyToOther()
{
    apvts.state.removeChild (apvts.state.getChildWithName ("SLOT"), nullptr);
    apvts.state.appendChild (snapshot(), nullptr);
}

juce::AudioProcessorEditor* FeverProcessor::createEditor() { return new FeverEditor (*this); }

void FeverProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void FeverProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new FeverProcessor(); }
