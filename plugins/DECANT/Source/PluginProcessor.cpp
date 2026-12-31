#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::AudioProcessorValueTreeState::ParameterLayout DecantProcessor::layout()
{
    using F = juce::AudioParameterFloat; using B = juce::AudioParameterBool; using C = juce::AudioParameterChoice;
    auto db = [] (float v, int) { return (v > 0 ? "+" : "") + juce::String (v, 1) + " dB"; };
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    p.push_back (std::make_unique<C> (juce::ParameterID { "target", 1 }, "Target", juce::StringArray { "Reference", "Manual", "Style" }, 1));
    {   juce::StringArray names; for (const auto& st : dc::kStyles) names.add (st.name);
        p.push_back (std::make_unique<C> (juce::ParameterID { "style", 1 }, "Style", names, 0)); }
    p.push_back (std::make_unique<F> (juce::ParameterID { "amount", 1 }, "Amount", juce::NormalisableRange<float> (0.0f, 100.0f, 1.0f), 70.0f,
                                      juce::AudioParameterFloatAttributes().withLabel ("%").withStringFromValueFunction ([] (float v, int) { return juce::String ((int) v) + " %"; })));
    p.push_back (std::make_unique<F> (juce::ParameterID { "range", 1 }, "Range", juce::NormalisableRange<float> (1.0f, 12.0f, 0.5f), 3.0f,
                                      juce::AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return "+-" + juce::String (v, 1) + " dB"; })));
    p.push_back (std::make_unique<B> (juce::ParameterID { "room", 1 }, "Make Room", true));
    p.push_back (std::make_unique<F> (juce::ParameterID { "roomLimit", 1 }, "Room Limit", juce::NormalisableRange<float> (0.5f, 6.0f, 0.1f), 3.0f,
                                      juce::AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return "-" + juce::String (v, 1) + " dB"; })));
    p.push_back (std::make_unique<B> (juce::ParameterID { "eq", 1 }, "Gentle EQ", true));
    p.push_back (std::make_unique<B> (juce::ParameterID { "sections", 1 }, "By Section", false));
    p.push_back (std::make_unique<B> (juce::ParameterID { "live", 1 }, "Live", false));
    for (int k = 0; k < dc::kStems; ++k)
        p.push_back (std::make_unique<F> (juce::ParameterID { stemId ("trim", k), 1 }, juce::String (dc::kNames[k]).toLowerCase().replaceSection (0, 1, juce::String (dc::kNames[k]).substring (0, 1)) + " Trim",
                                          juce::NormalisableRange<float> (-6.0f, 6.0f, 0.1f), 0.0f, juce::AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (db)));
    // the user's own EQ per stem: low shelf, three bells, high shelf
    for (int k = 0; k < dc::kStems; ++k)
    {   const juce::String nm = juce::String (dc::kNames[k]).toLowerCase().replaceSection (0, 1, juce::String (dc::kNames[k]).substring (0, 1));
        p.push_back (std::make_unique<B> (juce::ParameterID { eqId (k, "enabled"), 1 }, nm + " EQ On", true));
        for (int b = 0; b < dc::kUserBands; ++b)
        {   const juce::String bn = nm + " EQ " + juce::String (b + 1);
            juce::NormalisableRange<float> fr (20.0f, 20000.0f); fr.setSkewForCentre (632.0f);
            juce::NormalisableRange<float> qr (0.3f, 6.0f); qr.setSkewForCentre (1.2f);
            p.push_back (std::make_unique<F> (juce::ParameterID { eqId (k, "g", b), 1 }, bn + " Gain", juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f,
                                              juce::AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (db)));
            p.push_back (std::make_unique<F> (juce::ParameterID { eqId (k, "f", b), 1 }, bn + " Freq", fr, (float) dc::kUserHz[b],
                                              juce::AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction ([] (float v, int) { return v >= 1000 ? juce::String (v / 1000.0f, 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; })));
            p.push_back (std::make_unique<F> (juce::ParameterID { eqId (k, "q", b), 1 }, bn + " Width (Q)", qr, 0.9f,
                                              juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 2); }))); } }
    p.push_back (std::make_unique<B> (juce::ParameterID { "compare", 1 }, "Compare (B)", false));
    p.push_back (std::make_unique<B> (juce::ParameterID { "delta", 1 }, "Delta", false));
    for (int k = 0; k < dc::kStems; ++k)
    {   const juce::String nm = juce::String (dc::kNames[k]).toLowerCase().replaceSection (0, 1, juce::String (dc::kNames[k]).substring (0, 1));
        p.push_back (std::make_unique<B> (juce::ParameterID { stemId ("solo", k), 1 }, nm + " Solo", false));
        p.push_back (std::make_unique<B> (juce::ParameterID { stemId ("mute", k), 1 }, nm + " Mute", false)); }
    // LIVE: each stem's own gain (the one the focus picks is on the fader), heard at once
    for (int k = 0; k < dc::kStems; ++k)
    {   const juce::String nm = juce::String (dc::kNames[k]).toLowerCase().replaceSection (0, 1, juce::String (dc::kNames[k]).substring (0, 1));
        p.push_back (std::make_unique<F> (juce::ParameterID { stemId ("gain", k), 1 }, nm + " Gain (Live)", juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f,
                                          juce::AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (db))); }
    p.push_back (std::make_unique<C> (juce::ParameterID { "focus", 1 }, "Focus (Live)", juce::StringArray { "Drums", "Bass", "Other", "Vocals" }, 3));
    p.push_back (std::make_unique<B> (juce::ParameterID { "fdelta", 1 }, "Focus Delta (Live)", false));
    p.push_back (std::make_unique<B> (juce::ParameterID { "guard", 1 }, "Peak Guard", true));
    return { p.begin(), p.end() };
}

DecantProcessor::DecantProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true).withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                      .withOutput ("Drums", juce::AudioChannelSet::stereo(), false).withOutput ("Bass", juce::AudioChannelSet::stereo(), false)
                      .withOutput ("Other", juce::AudioChannelSet::stereo(), false).withOutput ("Vocals", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, nullptr, "DECANT", layout())
{
    session.usePlayer (wrapperType == wrapperType_Standalone);       // no DAW there to play the song
    startTimerHz (30);
}

DecantProcessor::~DecantProcessor() { stopTimer(); }

dc::Settings DecantProcessor::settingsNow() const
{
    dc::Settings s;
    s.amount = param ("amount") / 100.0; s.rangeDb = param ("range");
    s.makeRoom = param ("room") > 0.5f; s.roomLimitDb = param ("roomLimit");
    s.gentleEq = param ("eq") > 0.5f; s.bySection = param ("sections") > 0.5f;
    for (int k = 0; k < dc::kStems; ++k) s.trimDb[(size_t) k] = param (stemId ("trim", k));
    s.style = targetMode() == 2 ? (int) std::lround (param ("style")) : -1;
    return s;
}

// The plan follows the settings: whenever they change, it is worked out again in the background.
void DecantProcessor::timerCallback()
{
    const auto s = settingsNow();
    juce::String key; key << s.style << "/" << s.amount << s.rangeDb << (int) s.makeRoom << s.roomLimitDb << (int) s.gentleEq << (int) s.bySection << (int) useReference();
    for (double t : s.trimDb) key << "," << t;
    if (key != lastSettings) { lastSettings = key; session.settingsChanged (s, useReference()); }
    session.setLive (param ("live") > 0.5f);
    if (const int lat = (int) session.liveLatency(); lat != getLatencySamples()) setLatencySamples (lat);
}

void DecantProcessor::prepareToPlay (double sampleRate, int block)
{
    session.setLive (param ("live") > 0.5f);
    session.prepare (sampleRate, block);
    bypass.prepare (sampleRate, 2, 4.0);                           // (LIVE's delay is under 3 s)
    setLatencySamples ((int) session.liveLatency());
}

bool DecantProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    if (l.getMainOutputChannelSet() != juce::AudioChannelSet::stereo() || l.getMainInputChannelSet() != juce::AudioChannelSet::stereo()) return false;
    for (int b = 1; b < l.outputBuses.size(); ++b)                  // the stem outputs: off, or stereo
        if (! l.outputBuses[b].isDisabled() && l.outputBuses[b] != juce::AudioChannelSet::stereo()) return false;
    return true;
}

void DecantProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    bypass.bypass (buffer, getMainBusNumInputChannels(), getTotalNumOutputChannels(), getLatencySamples());
}

void DecantProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int nIn = getMainBusNumInputChannels(), n = buffer.getNumSamples();
    for (int c = nIn; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, n);
    nd::cleanInput (buffer);
    bypass.push (buffer, nIn);
    if (nIn < 2 || n <= 0) return;
    dc::Controls c;
    c.compare = param ("compare") > 0.5f; c.delta = param ("delta") > 0.5f;
    for (int k = 0; k < dc::kStems; ++k) { c.solo[(size_t) k] = param (stemId ("solo", k)) > 0.5f; c.mute[(size_t) k] = param (stemId ("mute", k)) > 0.5f; }
    c.eq = userEq();
    for (int k = 0; k < dc::kStems; ++k) c.liveGainDb[(size_t) k] = param (stemId ("gain", k));
    c.offline = isNonRealtime();
    c.peakGuard = param ("guard") > 0.5f;
    if (param ("live") > 0.5f && param ("fdelta") > 0.5f) c.deltaStem = juce::jlimit (0, dc::kStems - 1, (int) std::lround (param ("focus")));
    // the stem outputs the host has switched on (each stem as processed, on its own channel pair)
    std::array<float*, 2 * dc::kStems> stemOut {};
    for (int k = 0; k < dc::kStems; ++k)
        if (auto* bus = getBus (false, 1 + k); bus != nullptr && bus->isEnabled() && bus->getNumberOfChannels() == 2)
        {   auto sb = getBusBuffer (buffer, false, 1 + k); stemOut[(size_t) (2 * k)] = sb.getWritePointer (0); stemOut[(size_t) (2 * k + 1)] = sb.getWritePointer (1); }
    session.process (buffer, nIn, getPlayHead(), c, stemOut);
}

std::array<dc::UserEq, dc::kStems> DecantProcessor::userEq() const
{
    std::array<dc::UserEq, dc::kStems> e;
    for (int k = 0; k < dc::kStems; ++k)
    {   e[(size_t) k].on = param (eqId (k, "enabled")) > 0.5f;
        for (int b = 0; b < dc::kUserBands; ++b)
            e[(size_t) k].band[(size_t) b] = { param (eqId (k, "f", b)), param (eqId (k, "g", b)), param (eqId (k, "q", b)) }; }
    return e;
}

void DecantProcessor::setParam (const juce::String& id, float v)
{
    if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v));
}

void DecantProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto st = apvts.copyState(); st.setProperty ("version", JucePlugin_VersionString, nullptr);
    st.removeChild (st.getChildWithName ("SESSION"), nullptr);
    st.appendChild (session.saveState(), nullptr);
    if (auto xml = st.createXml()) copyXmlToBinary (*xml, dest);
}

void DecantProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {   auto t = juce::ValueTree::fromXml (*xml);
            const auto ses = t.getChildWithName ("SESSION").createCopy();
            t.removeChild (t.getChildWithName ("SESSION"), nullptr);
            apvts.replaceState (t);
            session.restoreState (ses); }
}

juce::AudioProcessorEditor* DecantProcessor::createEditor() { return new DecantEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DecantProcessor(); }
