#include "PluginProcessor.h"
#include <BinaryData.h>
#if ! SPOTLIGHT_NO_EDITOR
 #include "PluginEditor.h"
#endif

using namespace spot;
static const char* kTrimIds[kStages] = { "tGate", "tTune", "tDeess", "tComp", "tTone", "tHeat", "tWidth", "tSpace" };
static const char* kStageNames[kStages] = { "GATE", "TUNE", "DE-ESS", "COMP", "TONE", "HEAT", "WIDTH", "SPACE" };
const char* SpotlightProcessor::trimId (int s) { return kTrimIds[juce::jlimit (0, (int) kStages - 1, s)]; }
const char* SpotlightProcessor::stageName (int s) { return kStageNames[juce::jlimit (0, (int) kStages - 1, s)]; }

juce::AudioProcessorValueTreeState::ParameterLayout SpotlightProcessor::layout()
{
    using F = juce::AudioParameterFloat; using C = juce::AudioParameterChoice; using B = juce::AudioParameterBool;
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    auto pct = juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; });
    l.add (std::make_unique<F> (juce::ParameterID { "amount", 1 }, "Amount", juce::NormalisableRange<float> (0, 100, 0.1f), 35.0f, pct));
    for (int s = 0; s < kStages; ++s)
        l.add (std::make_unique<F> (juce::ParameterID { kTrimIds[s], 1 }, juce::String (kStageNames[s]) + " trim", juce::NormalisableRange<float> (-100, 100, 1), 0.0f,
                                   juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return (v > 0 ? "+" : "") + juce::String (juce::roundToInt (v)); })));
    l.add (std::make_unique<C> (juce::ParameterID { "key", 1 }, "Key", juce::StringArray { "Auto", "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0));
    l.add (std::make_unique<C> (juce::ParameterID { "scale", 1 }, "Scale", juce::StringArray { "Major", "Minor", "Chromatic" }, 0));
    l.add (std::make_unique<F> (juce::ParameterID { "speed", 1 }, "Tune speed", juce::NormalisableRange<float> (0, 200, 1, 0.5f), 25.0f,
                               juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " ms"; })));
    l.add (std::make_unique<C> (juce::ParameterID { "dtime", 1 }, "Delay time", juce::StringArray { "Slap", "1/16", "1/8", "1/8 dot", "1/4" }, 0));
    l.add (std::make_unique<C> (juce::ParameterID { "stype", 1 }, "Space", juce::StringArray { "Plate", "Room", "Hall", "Small Live Room", "Rock Room", "Wood Room", "Echo Chamber", "Stone Chapel", "London Scoring Room" }, 0));
    l.add (std::make_unique<B> (juce::ParameterID { "match", 1 }, "Level match", true));
    l.add (std::make_unique<B> (juce::ParameterID { "live", 1 }, "Live (no latency)", false));
    l.add (std::make_unique<F> (juce::ParameterID { "dlevel", 1 }, "Delay level", juce::NormalisableRange<float> (0, 150, 1), 30.0f,
                               juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; })));
    l.add (std::make_unique<C> (juce::ParameterID { "dstyle", 1 }, "Delay style", juce::StringArray { "Clean", "Studio", "Loop", "Bucket", "Ensemble", "Rack", "Dust", "Diffuse" }, 1));
    return l;
}

SpotlightProcessor::SpotlightProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true).withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "SPOTLIGHT", layout())
{
    startTimerHz (10);
    pAmount = apvts.getRawParameterValue ("amount");
    for (int s = 0; s < kStages; ++s) pTrim[s] = apvts.getRawParameterValue (kTrimIds[s]);
    pKey = apvts.getRawParameterValue ("key"); pScale = apvts.getRawParameterValue ("scale"); pSpeed = apvts.getRawParameterValue ("speed");
    pDly = apvts.getRawParameterValue ("dtime"); pDlyStyle = apvts.getRawParameterValue ("dstyle"); pDlyLevel = apvts.getRawParameterValue ("dlevel"); pSpace = apvts.getRawParameterValue ("stype"); pMatch = apvts.getRawParameterValue ("match"); pLive = apvts.getRawParameterValue ("live");
    apvts.addParameterListener ("live", this); apvts.addParameterListener ("stype", this);
    apvts.state.setProperty ("preset", 0, nullptr);
    const auto& v = factory()[0].v;
    setParam ("speed", v.tuneSpeed); setParam ("dtime", (float) v.dlyTime); setParam ("dstyle", (float) v.dlyStyle); setParam ("dlevel", std::round (v.dlySend * 100.0f)); setParam ("stype", (float) v.space);
}
SpotlightProcessor::~SpotlightProcessor() { stopTimer(); apvts.removeParameterListener ("live", this); apvts.removeParameterListener ("stype", this); cancelPendingUpdate(); }

bool SpotlightProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return in == out || (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo());
}

SpotlightProcessor::IrBank::IrBank()
{
    const char* data[spot::kStudios] = { BinaryData::roomlive_flac, BinaryData::roomrock_flac, BinaryData::roomwood_flac, BinaryData::roomchamber_flac, BinaryData::roomchapel_flac, BinaryData::roomscoring_flac };
    const int size[spot::kStudios] = { BinaryData::roomlive_flacSize, BinaryData::roomrock_flacSize, BinaryData::roomwood_flacSize, BinaryData::roomchamber_flacSize, BinaryData::roomchapel_flacSize, BinaryData::roomscoring_flacSize };
    juce::FlacAudioFormat flac;
    for (int i = 0; i < spot::kStudios; ++i)
        if (std::unique_ptr<juce::AudioFormatReader> r { flac.createReaderFor (new juce::MemoryInputStream (data[i], (size_t) size[i], false), true) })
        { ir[i].setSize (2, (int) r->lengthInSamples); r->read (&ir[i], 0, ir[i].getNumSamples(), 0, true, true); }
}

// the room at this sample rate, ready to run (the files are 48 kHz)
std::unique_ptr<spot::Convolver> SpotlightProcessor::makeRoom (int index, double sampleRate) const
{
    if (index < 0 || index >= spot::kStudios || bank->ir[index].getNumSamples() == 0) return nullptr;
    const auto& src = bank->ir[index]; const double ratio = 48000.0 / sampleRate; const int len = (int) (src.getNumSamples() / ratio);
    juce::AudioBuffer<float> b (2, len);
    for (int c = 0; c < 2; ++c)
    {
        if (std::abs (ratio - 1) < 1.0e-9) { b.copyFrom (c, 0, src, c, 0, len); continue; }
        juce::LagrangeInterpolator li; li.process (ratio, src.getReadPointer (c), b.getWritePointer (c), len, src.getNumSamples(), 0);
        b.applyGain (c, 0, len, (float) std::sqrt (ratio));                       // the same energy at any rate
    }
    auto c = std::make_unique<spot::Convolver>(); c->build (b.getReadPointer (0), b.getReadPointer (1), len); return c;
}

void SpotlightProcessor::prepareToPlay (double sr, int block)
{
    rate = sr; monoTmp.setSize (2, 8192);
    engine.prepare (sr, juce::jmax (block, 8192));
    engine.setVoice (factory()[(size_t) juce::jlimit (0, (int) factory().size() - 1, preset.load())].v); voiceLoaded = preset.load();
    liveNow = pLive->load() > 0.5f;
    setLatencySamples (engine.latency (liveNow));
    {   // the studio in use, built here so the first block already has it
        const int idx = (int) pSpace->load() - spot::LiveRoomSp; auto r = makeRoom (idx, sr);
        const juce::SpinLock::ScopedLockType l (roomLock);
        roomActive = std::move (r); engine.room = roomActive.get(); engine.roomIdx = roomActive ? idx : -1; roomPending = nullptr; roomNew = false;
    }
}

void SpotlightProcessor::parameterChanged (const juce::String&, float) { triggerAsyncUpdate(); }
void SpotlightProcessor::handleAsyncUpdate()
{
    setLatencySamples (engine.latency (pLive->load() > 0.5f));
    // another studio chosen: build it here (not on the audio thread) and hand it over
    const int idx = (int) pSpace->load() - spot::LiveRoomSp;
    std::unique_ptr<spot::Convolver> old;
    { const juce::SpinLock::ScopedLockType l (roomLock); if (! roomNew.load()) old = std::move (roomPending); }
    old = nullptr;
    if (idx >= 0 && idx != engine.roomIdx)
    {
        auto r = makeRoom (idx, rate);
        const juce::SpinLock::ScopedLockType l (roomLock); roomPending = std::move (r); roomPendingIdx = idx; roomNew = true;
    }
}

void SpotlightProcessor::processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&) { run (buf, false); }
// the host's bypass: the untouched voice, but still delayed by the reported latency, so nothing shifts in time
void SpotlightProcessor::processBlockBypassed (juce::AudioBuffer<float>& buf, juce::MidiBuffer&) { run (buf, true); }

void SpotlightProcessor::run (juce::AudioBuffer<float>& buf, bool bypassed)
{
    juce::ScopedNoDenormals nd;
    ::nd::cleanInput (buf);                                         // a NaN or infinity from upstream must not get stuck in here
    const int n = buf.getNumSamples(), chIn = getTotalNumInputChannels(), chOut = getTotalNumOutputChannels();
    if (n == 0 || chOut == 0) return;
    for (int c = chIn; c < chOut; ++c) if (chIn > 0 && c < buf.getNumChannels()) buf.copyFrom (c, 0, buf, 0, 0, n);

    if (roomNew.load() && roomLock.tryEnter())
    {   // a newly built studio is waiting: take it (the old one is freed later, off this thread)
        std::swap (roomActive, roomPending); engine.room = roomActive.get(); engine.roomIdx = roomActive ? roomPendingIdx : -1; roomNew = false; roomLock.exit();
    }
    const int want = preset.load();
    if (want != voiceLoaded) { engine.setVoice (factory()[(size_t) juce::jlimit (0, (int) factory().size() - 1, want)].v); voiceLoaded = want; }
    const auto& v = factory()[(size_t) juce::jlimit (0, (int) factory().size() - 1, voiceLoaded)].v;

    Control c; c.amount = bypassed ? 0.0 : juce::jlimit (0.0f, 100.0f, pAmount->load()) / 100.0;
    for (int s = 0; s < kStages; ++s)
    {   // the preset's curve through (0, 0), (50, a), (100, b); the trim scales it, and can bring in a stage the preset leaves out
        const double a = c.amount, c50 = v.curve[s][0], c100 = v.curve[s][1];
        const double cur = a < 0.5 ? c50 * a * 2 : c50 + (c100 - c50) * (a - 0.5) * 2, t = pTrim[s]->load() / 100.0;
        c.stage[s] = juce::jlimit (0.0, 1.5, cur * (1 + t) + (t > 0 ? t * 0.6 * a : 0.0));
    }
    const int key = (int) pKey->load(), scale = (int) pScale->load();
    if (scale == 2) c.keyMask = 0xfff;
    else if (key == 0) c.keyMask = 0;
    else { static const int maj[7] = { 0, 2, 4, 5, 7, 9, 11 }, mn[7] = { 0, 2, 3, 5, 7, 8, 10 }; int m = 0; for (int i = 0; i < 7; ++i) m |= 1 << ((key - 1 + (scale == 1 ? mn[i] : maj[i])) % 12); c.keyMask = m; }
    c.speedMs = pSpeed->load(); c.dlyTime = (int) pDly->load(); c.dlyStyle = (int) pDlyStyle->load(); c.dlyLevel = pDlyLevel->load() * 0.01; c.space = (int) pSpace->load(); c.match = pMatch->load() > 0.5f; c.live = pLive->load() > 0.5f; c.listen = bypassed ? 0 : listen.load();
    if (auto* ph = getPlayHead()) if (auto pos = ph->getPosition()) if (auto bpm = pos->getBpm()) c.bpm = *bpm;

    float* L = buf.getWritePointer (0); float* R = buf.getNumChannels() > 1 ? buf.getWritePointer (1) : nullptr;
    if (R == nullptr)
    {   // mono track: the chain runs on a stereo copy and is folded back
        const int cap = monoTmp.getNumSamples(); float* a = monoTmp.getWritePointer (0); float* b = monoTmp.getWritePointer (1);
        for (int o = 0; o < n; o += cap)
        {
            const int m = juce::jmin (cap, n - o); std::copy (L + o, L + o + m, a); std::copy (L + o, L + o + m, b);
            engine.process (a, b, m, c);
            for (int i = 0; i < m; ++i) L[o + i] = 0.5f * (a[i] + b[i]);
        }
        return;
    }
    for (int o = 0; o < n; o += 8192) engine.process (L + o, R + o, juce::jmin (8192, n - o), c);
}

void SpotlightProcessor::setParam (const juce::String& id, float value)
{
    if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (value));
}

void SpotlightProcessor::loadPreset (int index)
{
    const int n = (int) factory().size(); index = ((index % n) + n) % n;
    const auto& v = factory()[(size_t) index].v;
    preset = index; apvts.state.setProperty ("preset", index, nullptr);
    for (int s = 0; s < kStages; ++s) setParam (kTrimIds[s], 0);
    setParam ("speed", v.tuneSpeed); setParam ("dtime", (float) v.dlyTime); setParam ("dstyle", (float) v.dlyStyle); setParam ("dlevel", std::round (v.dlySend * 100.0f)); setParam ("stype", (float) v.space);
}
bool SpotlightProcessor::loadPreset (const juce::String& name)
{
    for (int i = 0; i < (int) factory().size(); ++i) if (name.equalsIgnoreCase (factory()[(size_t) i].name)) { loadPreset (i); return true; }
    return false;
}
void SpotlightProcessor::stepPreset (int by) { loadPreset (preset.load() + by); }

juce::ValueTree SpotlightProcessor::snapshot() { return apvts.copyState(); }
void SpotlightProcessor::restore (const juce::ValueTree& t)
{
    if (! t.isValid()) return;
    const auto scale = apvts.state.getProperty ("uiScale"), drawer = apvts.state.getProperty ("advancedOpen");
    apvts.replaceState (t.createCopy());
    if (! scale.isVoid()) apvts.state.setProperty ("uiScale", scale, nullptr);
    if (! drawer.isVoid()) apvts.state.setProperty ("advancedOpen", drawer, nullptr);
    preset = juce::jlimit (0, (int) factory().size() - 1, (int) apvts.state.getProperty ("preset", 0));
}
void SpotlightProcessor::switchAB()
{
    ab[slot] = snapshot(); slot = 1 - slot;
    if (ab[slot].isValid()) restore (ab[slot]);
}

juce::String SpotlightProcessor::keyText() const
{
    static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int key = (int) pKey->load(), scale = (int) pScale->load();
    if (scale == 2) return "Chromatic";
    if (key == 0) { const int k = engine.meters.autoKey.load(); return k < 0 ? juce::String ("Auto") : juce::String ("Auto ") + names[scale == 1 ? (k + 9) % 12 : k] + (scale == 1 ? " min" : " maj"); }
    return juce::String (names[key - 1]) + (scale == 1 ? " min" : " maj");
}

void SpotlightProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}
void SpotlightProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size)) if (xml->hasTagName (apvts.state.getType()))
    {
        apvts.replaceState (juce::ValueTree::fromXml (*xml));
        preset = juce::jlimit (0, (int) factory().size() - 1, (int) apvts.state.getProperty ("preset", 0));
    }
}

#if SPOTLIGHT_NO_EDITOR
juce::AudioProcessorEditor* SpotlightProcessor::createEditor() { return nullptr; }
#else
juce::AudioProcessorEditor* SpotlightProcessor::createEditor() { return new SpotlightEditor (*this); }
#endif
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SpotlightProcessor(); }
