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
    // 1.1: a notch can cut only when its frequency rings (added last, so older projects and hosts keep their places)
    for (int k = 1; k <= al::kNotches; ++k)
        l.add (std::make_unique<Bool> (juce::ParameterID { "n" + juce::String (k) + "ring", 2 }, "Notch " + juce::String (k) + " when it rings", false));
    // 1.1: the guards (on in a new ALLOY; a project from 1.0 opens with them off, so it sounds as it did)
    l.add (std::make_unique<Bool> (juce::ParameterID { "peakGuard", 2 }, "Peak guard", true));
    l.add (std::make_unique<Bool> (juce::ParameterID { "lowGuard", 2 }, "Low guard", true));
    return l;
}

AlloyProcessor::AlloyProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undo, "ALLOY", createLayout()), juce::Thread ("ALLOY FIND")
{
    fifoData.assign ((size_t) fifo.getTotalSize(), 0.0f);
    startTimerHz (12);
    startThread (juce::Thread::Priority::low);
}

AlloyProcessor::~AlloyProcessor()
{
    stopTimer();
    stopThread (4000);
}

// ---- FIND: VERDICT's analysis, listening to ALLOY's input on its own thread
void AlloyProcessor::setFinding (bool on)
{
    if (on) restartFind.store (true);
    finding.store (on);
    if (! on) { const juce::ScopedLock l (foundLock); found.clear(); foundVersion.fetch_add (1); }
}

std::vector<verdict::Exhibit> AlloyProcessor::exhibits() const
{
    const juce::ScopedLock l (foundLock);
    return found;
}

verdict::Settings AlloyProcessor::findSettings()
{
    verdict::Settings s; s.maxExhibits = 12;
    return s;
}

void AlloyProcessor::run()
{
    std::vector<float> tmp (8192);
    juce::int64 lastVerdict = 0; int fedSince = 0;
    while (! threadShouldExit())
    {
        bool got = false;
        {
        const juce::ScopedLock busy (findBusy);
        if (restartFind.exchange (false))
        {
            fifo.finishedRead (fifo.getNumReady());
            analyzer.prepare (findRate.load(), kFindSeconds); analyzer.setPosition (0);
            findReady = true; fedSince = 0; lastVerdict = juce::Time::getMillisecondCounter();
            heard.store (0.0f);
            const juce::ScopedLock l (foundLock); found.clear(); foundVersion.fetch_add (1);
        }
        while (fifo.getNumReady() > 0 && ! threadShouldExit())
        {
            const int n = std::min ((int) tmp.size(), fifo.getNumReady());
            int s1, n1, s2, n2; fifo.prepareToRead (n, s1, n1, s2, n2);
            std::copy_n (fifoData.data() + s1, n1, tmp.data()); if (n2 > 0) std::copy_n (fifoData.data() + s2, n2, tmp.data() + n1);
            fifo.finishedRead (n1 + n2);
            if (findReady && finding.load()) { analyzer.push (tmp.data(), n1 + n2); fedSince += n1 + n2; got = true; }
        }
        if (got) heard.store ((float) analyzer.secondsHeard());
        const auto now = juce::Time::getMillisecondCounter();
        // a verdict every few seconds while new sound comes in (sooner at the start)
        const juce::int64 every = analyzer.secondsHeard() < 20.0 ? 2500 : 5000;
        if (findReady && finding.load() && fedSince > 0 && (juce::int64) now - lastVerdict > every && analyzer.numFrames() > 120)
        {
            auto next = analyzer.verdict (findSettings());
            lastVerdict = now; fedSince = 0;
            if (finding.load()) { const juce::ScopedLock l (foundLock); found = std::move (next); foundVersion.fetch_add (1); }
        }
        }
        if (! got) wait (40);
    }
}

void AlloyProcessor::findNow()
{   // (tests) everything fed so far, judged now, on the calling thread's time (the FIND thread waits for it)
    for (int i = 0; i < 400 && (fifo.getNumReady() > 0 || restartFind.load()); ++i) juce::Thread::sleep (10);
    juce::Thread::sleep (60);
    const juce::ScopedLock g (findBusy);
    if (! findReady) return;
    auto next = analyzer.verdict (findSettings());
    const juce::ScopedLock l (foundLock); found = std::move (next); foundVersion.fetch_add (1);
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
        s.notch[(size_t) k] = { v ("n" + i + "on") > 0.5f, v ("n" + i + "f"), v ("n" + i + "g"), v ("n" + i + "q"), v ("n" + i + "ring") > 0.5f };
    }
    s.circuit = juce::roundToInt (v ("circuit")); s.drive = v ("drive"); s.post = v ("post") > 0.5f;
    s.outDb = v ("output"); s.autoGain = v ("auto") > 0.5f;
    s.inDb = v ("input"); s.power = v ("power") > 0.5f;
    s.peakGuard = v ("peakGuard") > 0.5f; s.lowGuard = v ("lowGuard") > 0.5f;
    return s;
}

void AlloyProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    hostBypass.prepare (sampleRate, juce::jmax (1, getMainBusNumInputChannels()), 0.25);
    engine.prepare (sampleRate, std::max (samplesPerBlock, 32));
    if (std::abs (findRate.load() - sampleRate) > 0.5) { findRate.store (sampleRate); if (finding.load()) restartFind.store (true); }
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
    if (finding.load (std::memory_order_relaxed) && fifo.getFreeSpace() >= n)
    {   // FIND listens to the input (before ALLOY's own EQ, so a notch it sets does not hide what it found); silence is skipped
        float pk = 0; const float* a = main.getReadPointer (0); const float* b = main.getReadPointer (ch > 1 ? 1 : 0);
        for (int i = 0; i < n; ++i) pk = std::max (pk, std::abs (a[i] + b[i]));
        if (pk > 2e-5f)
        {
            int s1, n1, s2, n2; fifo.prepareToWrite (n, s1, n1, s2, n2);
            for (int i = 0; i < n1; ++i) fifoData[(size_t) (s1 + i)] = 0.5f * (a[i] + b[i]);
            for (int i = 0; i < n2; ++i) fifoData[(size_t) (s2 + i)] = 0.5f * (a[n1 + i] + b[n1 + i]);
            fifo.finishedWrite (n1 + n2);
        }
    }
    engine.setSettings (currentSettings());
    if (guardPending.exchange (false)) engine.setGuardMemory ({ pendingIn.load(), pendingOut.load(), pendingTrim.load() });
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
    auto st = apvts.copyState();
    const auto gm = engine.guardMemory();      // what the peak guard has learned: a reopened project starts with it
    st.setProperty ("guardIn", gm.in, nullptr); st.setProperty ("guardOut", gm.out, nullptr); st.setProperty ("guardTrim", gm.trim, nullptr);
    if (auto xml = st.createXml()) copyXmlToBinary (*xml, dest);
}

void AlloyProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto t = juce::ValueTree::fromXml (*xml);
            // a project from ALLOY 1.0 has no guards: they stay off, so it sounds exactly as it did
            for (auto id : { "peakGuard", "lowGuard" })
                if (! t.getChildWithProperty ("id", id).isValid())
                { juce::ValueTree p ("PARAM"); p.setProperty ("id", id, nullptr); p.setProperty ("value", 0.0f, nullptr); t.appendChild (p, nullptr); }
            if (t.hasProperty ("guardTrim"))
            {
                pendingIn.store ((float) t.getProperty ("guardIn")); pendingOut.store ((float) t.getProperty ("guardOut")); pendingTrim.store ((float) t.getProperty ("guardTrim"));
                guardPending.store (true);
            }
            apvts.replaceState (t); undo.clearUndoHistory();
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new AlloyProcessor(); }
