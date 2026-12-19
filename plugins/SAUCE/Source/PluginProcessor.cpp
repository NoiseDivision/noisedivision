#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::AudioProcessorValueTreeState::ParameterLayout SauceProcessor::createLayout()
{
    using Float = juce::AudioParameterFloat; using Choice = juce::AudioParameterChoice; using Bool = juce::AudioParameterBool;
    using Attr = juce::AudioParameterFloatAttributes;
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    auto db = [] (float v, int) { return juce::String (v, 1) + " dB"; };
    auto pct = [] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; };
    auto ms = [] (float v, int) { return v < 10 ? juce::String (v, 1) + " ms" : juce::String (juce::roundToInt (v)) + " ms"; };
    auto hz = [] (float v, int) { return v >= 1000 ? juce::String (v / 1000.0f, v >= 10000 ? 1 : 2).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " kHz"
                                                    : juce::String (juce::roundToInt (v)) + " Hz"; };
    auto logRange = [] (float lo, float hi) { return juce::NormalisableRange<float> (lo, hi,
        [] (float a, float b, float t) { return a * std::pow (b / a, t); },
        [] (float a, float b, float v) { return std::log (v / a) / std::log (b / a); },
        [] (float a, float b, float v) { return juce::jlimit (a, b, v); }); };

    l.add (std::make_unique<Float> (juce::ParameterID { "amount", 1 }, "Reduce", juce::NormalisableRange<float> (0, 12, 0.1f), 6, Attr().withStringFromValueFunction (db)));
    l.add (std::make_unique<Float> (juce::ParameterID { "sens", 1 }, "Taste", juce::NormalisableRange<float> (0, 100, 1), 50, Attr().withStringFromValueFunction (pct)));
    l.add (std::make_unique<Float> (juce::ParameterID { "attack", 1 }, "Attack", logRange (0.5f, 100), 10, Attr().withStringFromValueFunction (ms)));
    l.add (std::make_unique<Float> (juce::ParameterID { "release", 1 }, "Release", logRange (20, 1000), 150, Attr().withStringFromValueFunction (ms)));
    l.add (std::make_unique<Float> (juce::ParameterID { "range", 1 }, "Depth", juce::NormalisableRange<float> (1, 24, 0.1f), 10, Attr().withStringFromValueFunction (db)));
    l.add (std::make_unique<Float> (juce::ParameterID { "mix", 1 }, "Blend", juce::NormalisableRange<float> (0, 100, 0.1f), 100, Attr().withStringFromValueFunction (pct)));
    l.add (std::make_unique<Float> (juce::ParameterID { "lowHz", 1 }, "Low", logRange (20, 2000), 40, Attr().withStringFromValueFunction (hz)));
    l.add (std::make_unique<Float> (juce::ParameterID { "highHz", 1 }, "High", logRange (500, 20000), 16000, Attr().withStringFromValueFunction (hz)));
    l.add (std::make_unique<Choice> (juce::ParameterID { "mode", 1 }, "Prep", juce::StringArray { "Chop", "Simmer" }, 1));
    l.add (std::make_unique<Choice> (juce::ParameterID { "stereo", 1 }, "Stereo field", juce::StringArray { "Stereo", "Mid", "Side", "M+S", "Smart" }, 0));
    l.add (std::make_unique<Float> (juce::ParameterID { "midDepth", 1 }, "Mid depth", juce::NormalisableRange<float> (0, 100, 1), 100, Attr().withStringFromValueFunction (pct)));
    l.add (std::make_unique<Float> (juce::ParameterID { "sideDepth", 1 }, "Side depth", juce::NormalisableRange<float> (0, 100, 1), 100, Attr().withStringFromValueFunction (pct)));
    l.add (std::make_unique<Float> (juce::ParameterID { "preserve", 1 }, "Preserve", juce::NormalisableRange<float> (0, 100, 1), 50, Attr().withStringFromValueFunction (pct)));
    l.add (std::make_unique<Choice> (juce::ParameterID { "link", 1 }, "Role", juce::StringArray { "Off", "Hero", "Body", "Base" }, 0));
    l.add (std::make_unique<Choice> (juce::ParameterID { "group", 1 }, "Group", juce::StringArray { "A", "B", "C", "D" }, 0));
    l.add (std::make_unique<Float> (juce::ParameterID { "weight", 1 }, "Weight", juce::NormalisableRange<float> (0, 100, 1), 100, Attr().withStringFromValueFunction (pct)));
    l.add (std::make_unique<Float> (juce::ParameterID { "midInfl", 1 }, "Mid influence", juce::NormalisableRange<float> (0, 100, 1), 100, Attr().withStringFromValueFunction (pct)));
    l.add (std::make_unique<Float> (juce::ParameterID { "sideInfl", 1 }, "Side influence", juce::NormalisableRange<float> (0, 100, 1), 100, Attr().withStringFromValueFunction (pct)));
    l.add (std::make_unique<Bool> (juce::ParameterID { "bodyToBase", 1 }, "Body to base", true));
    l.add (std::make_unique<Bool> (juce::ParameterID { "sameRole", 1 }, "Same role", false));
    l.add (std::make_unique<Choice> (juce::ParameterID { "quality", 1 }, "Cook", juce::StringArray { "Quick", "Slow-cooked" }, 0));
    l.add (std::make_unique<Bool> (juce::ParameterID { "autoAmt", 1 }, "Auto season", false));
    l.add (std::make_unique<Bool> (juce::ParameterID { "lufs", 1 }, "Plate match", false));
    l.add (std::make_unique<Bool> (juce::ParameterID { "sclisten", 1 }, "Taste SC", false));
    l.add (std::make_unique<Bool> (juce::ParameterID { "delta", 1 }, "Strained", false));
    l.add (std::make_unique<Bool> (juce::ParameterID { "mono", 1 }, "Mono check", false));
    l.add (std::make_unique<Bool> (juce::ParameterID { "mixlock", 1 }, "Mix lock", false));
    l.add (std::make_unique<Bool> (juce::ParameterID { "power", 1 }, "In", true));
    l.add (std::make_unique<Bool> (juce::ParameterID { "align", 2 }, "Align", false));
    return l;
}

SauceProcessor::SauceProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                                       .withInput ("Sidechain", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undo, "SAUCE", createLayout())
{
    presets.setMixLockQuery ([this] { return apvts.getRawParameterValue ("mixlock")->load() > 0.5f; });
    startTimerHz (15);
}

bool SauceProcessor::isBusesLayoutSupported (const BusesLayout& l) const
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

sauce::Settings SauceProcessor::currentSettings() const
{
    auto v = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    auto on = [&] (const char* id) { return v (id) > 0.5f; };
    sauce::Settings s;
    s.amount = v ("amount"); s.sens = v ("sens") * 0.01f; s.attackMs = v ("attack"); s.releaseMs = v ("release");
    s.range = v ("range"); s.mix = v ("mix") * 0.01f; s.lowHz = v ("lowHz"); s.highHz = std::max (v ("highHz"), s.lowHz * 1.5f);
    s.mode = juce::roundToInt (v ("mode")); s.stereoMode = juce::roundToInt (v ("stereo"));
    s.midDepth = v ("midDepth") * 0.01f; s.sideDepth = v ("sideDepth") * 0.01f; s.preserve = v ("preserve") * 0.01f;
    s.role = juce::roundToInt (v ("link")); s.group = juce::roundToInt (v ("group"));
    s.weight = v ("weight") * 0.01f; s.midInfl = v ("midInfl") * 0.01f; s.sideInfl = v ("sideInfl") * 0.01f;
    s.bodyToBase = on ("bodyToBase"); s.sameRole = on ("sameRole");
    s.quality = juce::roundToInt (v ("quality"));
    s.autoAmount = on ("autoAmt"); s.lufs = on ("lufs"); s.scListen = on ("sclisten"); s.delta = on ("delta"); s.mono = on ("mono");
    s.power = on ("power");
    return s;
}

void SauceProcessor::setParam (const juce::String& id, float value)
{
    if (auto* p = apvts.getParameter (id)) { p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (value)); p->endChangeGesture(); }
}

// another instance's INGREDIENTS list asked this one to change its weight or its Mid / Side influence
void SauceProcessor::timerCallback()
{
    storeAlign();
    // the latency is reported from here (the message thread), not from the audio thread
    const int lat = apvts.getRawParameterValue ("quality")->load() > 0.5f ? engine.hqLatency() : 0;
    if (lat != getLatencySamples()) setLatencySamples (lat);
    const int slot = engine.slot();
    if (slot < 0) return;
    auto& sl = sauce::LinkBoard::get().slots[(size_t) slot];
    const std::pair<std::atomic<float>*, const char*> req[] = { { &sl.reqWeight, "weight" }, { &sl.reqMid, "midInfl" }, { &sl.reqSide, "sideInfl" } };
    for (auto& r : req)
    {
        const float v = r.first->exchange (-1.0f);
        if (v >= 0) setParam (r.second, v * 100.0f);
    }
}

void SauceProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.setSettings (currentSettings());
    engine.prepare (sampleRate, std::max (samplesPerBlock, 32));
    aligner.prepare (sampleRate);
    restoreAlign();
    setLatencySamples (engine.latency());
}

void SauceProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) { run (buffer, false); }

// Bypassed by the host: the sound passes untouched but still delayed by the reported latency (SLOW-COOKED), so the track
// does not jump in time, and this track stops asking the others for room.
void SauceProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) { run (buffer, true); }

void SauceProcessor::run (juce::AudioBuffer<float>& buffer, bool bypassed)
{
    juce::ScopedNoDenormals noDenormals;
    ::nd::cleanInput (buffer);                                      // a NaN or infinity from upstream must not get stuck in here
    auto main = getBusBuffer (buffer, true, 0);
    const int n = buffer.getNumSamples(), ch = main.getNumChannels();
    if (ch == 0 || n == 0) return;
    const float* scL = nullptr; const float* scR = nullptr;
    if (getBusCount (true) > 1 && getBus (true, 1)->isEnabled())
    {
        auto sc = getBusBuffer (buffer, true, 1);
        hasExtSc.store (sc.getNumChannels() > 0);
        if (sc.getNumChannels() > 0) { scL = sc.getReadPointer (0); scR = sc.getNumChannels() > 1 ? sc.getReadPointer (1) : scL; }
    }
    else hasExtSc.store (false);
    auto st = currentSettings();
    if (bypassed) { st.power = false; st.role = sauce::off; st.scListen = st.mono = false; }
    engine.setSettings (st);
    if (isNonRealtime() && engine.latency() != getLatencySamples()) setLatencySamples (engine.latency());   // (a bounce cannot wait for the timer)
    sauce::LinkBoard::get().patience.store (isNonRealtime() ? 5000u : 400u);      // a slow bounce: blocks can take longer than real time
    {   // ALIGN first: the rest of SAUCE then works on the aligned sound. It needs the song position (while the host plays).
        juce::int64 songPos = -1;
        if (auto* ph = getPlayHead()) if (auto pos = ph->getPosition()) if (pos->getIsPlaying()) if (auto ts = pos->getTimeInSamples()) songPos = *ts;
        aligner.process (main.getWritePointer (0), ch > 1 ? main.getWritePointer (1) : nullptr, scL, scR, n, engine.settings(),
                         apvts.getRawParameterValue ("align")->load() > 0.5f, engine.slot(), songPos);
    }
    engine.process (main.getWritePointer (0), ch > 1 ? main.getWritePointer (1) : nullptr, scL, scR, n);
    for (int c = ch; c < getTotalNumOutputChannels(); ++c) buffer.clear (c, 0, n);
}

// ---- A / B
juce::ValueTree SauceProcessor::snapshot() const
{
    juce::ValueTree t ("SLOT");
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            t.setProperty (rp->paramID, rp->getValue(), nullptr);
    t.setProperty ("presetName", presets.getCurrentName(), nullptr);
    return t;
}

void SauceProcessor::restore (const juce::ValueTree& t)
{
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (t.hasProperty (rp->paramID) && rp->paramID != "align")      // (A / B never switches ALIGN: it would have to learn again)
            { rp->beginChangeGesture(); rp->setValueNotifyingHost ((float) t.getProperty (rp->paramID)); rp->endChangeGesture(); }
    if (t.hasProperty ("presetName")) presets.setCurrentName (t.getProperty ("presetName").toString());
}

void SauceProcessor::toggleAB()
{
    auto other = apvts.state.getChildWithName ("SLOT").createCopy();
    auto now = snapshot();
    apvts.state.removeChild (apvts.state.getChildWithName ("SLOT"), nullptr);
    apvts.state.appendChild (now, nullptr);
    if (other.isValid()) restore (other);
    apvts.state.setProperty ("abSlot", 1 - abSlot(), nullptr);
}

void SauceProcessor::copyToOther()
{
    apvts.state.removeChild (apvts.state.getChildWithName ("SLOT"), nullptr);
    apvts.state.appendChild (snapshot(), nullptr);
}

void SauceProcessor::updateTrackProperties (const TrackProperties& p)
{
    if (p.name.isNotEmpty()) hostName = p.name;
    applyName();
}

juce::String SauceProcessor::trackName() const
{
    const auto own = apvts.state.getProperty ("trackName").toString();
    return own.isNotEmpty() ? own : hostName;
}

void SauceProcessor::setTrackName (const juce::String& n)
{
    apvts.state.setProperty ("trackName", n.trim(), nullptr);
    applyName();
}

void SauceProcessor::applyName() { engine.setName (trackName()); }

// ALIGN: keep what it learned with the project (and forget it when it relearns). Message thread only.
void SauceProcessor::storeAlign()
{
    if (aligner.pendingCand.load() != -3) return;           // a saved correction is still waiting for the first block
    const int cand = aligner.lockedCand.load(), code = cand == -3 ? -1 : (cand + 2) * 2 + aligner.lockedFlip.load();
    if (code != (int) apvts.state.getProperty ("alignLock", -1)) apvts.state.setProperty ("alignLock", code, nullptr);
}

void SauceProcessor::restoreAlign()
{
    const int code = (int) apvts.state.getProperty ("alignLock", -1);
    if (code >= 0) aligner.restore (code / 2 - 2, (code & 1) != 0);
}

juce::AudioProcessorEditor* SauceProcessor::createEditor() { return new SauceEditor (*this); }

void SauceProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    storeAlign();
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void SauceProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        { apvts.replaceState (juce::ValueTree::fromXml (*xml)); undo.clearUndoHistory(); applyName(); restoreAlign(); }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SauceProcessor(); }
