#include "PluginProcessor.h"
#if ! QUENCH_NO_EDITOR
 #include "PluginEditor.h"
#endif

using namespace qn;
static const char* kSetIds[kSettings] = { "thresh", "ratio", "attack", "release", "knee", "ahead", "mix", "makeup", "range", "hold" };
static const char* kAutoIds[kSettings] = { "aThresh", "aRatio", "aAttack", "aRelease", "aKnee", "aAhead", "aMix", "aMakeup", "aRange", "aHold" };
static const char* kSetNames[kSettings] = { "THRESH", "RATIO", "ATTACK", "RELEASE", "KNEE", "AHEAD", "MIX", "MAKE-UP", "RANGE", "HOLD" };
static const char* kJobNames[kJobs] = { "LEVEL", "PUNCH", "TAME", "UP FRONT", "GLUE" };
const char* QuenchProcessor::settingId (int s) { return kSetIds[juce::jlimit (0, (int) kSettings - 1, s)]; }
const char* QuenchProcessor::autoId (int s) { return kAutoIds[juce::jlimit (0, (int) kSettings - 1, s)]; }
const char* QuenchProcessor::settingName (int s) { return kSetNames[juce::jlimit (0, (int) kSettings - 1, s)]; }
const char* QuenchProcessor::jobName (int j) { return kJobNames[juce::jlimit (0, (int) kJobs - 1, j)]; }

juce::String QuenchProcessor::settingText (int s, float v)
{
    switch (s)
    {
        case Thresh:  return juce::String (v, 1) + " dB";
        case Ratio:   return juce::String (v, 1) + " : 1";
        case Attack:  return (v < 10 ? juce::String (v, v < 0.1f ? 3 : v < 1 ? 2 : 1) : juce::String (juce::roundToInt (v))) + " ms";
        case Range:   return v >= 39.95f ? juce::String ("no limit") : juce::String (v, 1) + " dB";
        case Hold:    return juce::String (juce::roundToInt (v)) + " ms";
        case Release: return juce::String (juce::roundToInt (v)) + " ms";
        case Knee:    return juce::String (juce::roundToInt (v)) + " dB";
        case Ahead:   return juce::String (v, 1) + " ms";
        case Mix:     return juce::String (juce::roundToInt (v)) + " %";
        default:      return (v >= 0 ? "+" : "") + juce::String (v, 1) + " dB";
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout QuenchProcessor::layout()
{
    using F = juce::AudioParameterFloat; using C = juce::AudioParameterChoice; using B = juce::AudioParameterBool;
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<C> (juce::ParameterID { "job", 1 }, "Job", juce::StringArray { "Level", "Punch", "Tame", "Up front", "Glue" }, 0));
    l.add (std::make_unique<F> (juce::ParameterID { "amount", 1 }, "Amount", juce::NormalisableRange<float> (0, 100, 0.1f), 50.0f,
                               juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; })));
    l.add (std::make_unique<C> (juce::ParameterID { "character", 1 }, "Character", juce::StringArray { "Clean", "Warm", "Grit" }, 0));
    static const char* names[kSettings] = { "Threshold", "Ratio", "Attack", "Release", "Knee", "Look-ahead", "Mix", "Make-up", "Range", "Hold" };
    static const float skewMid[kSettings] = { 0, 4, 10, 200, 0, 0, 0, 0, 0, 60 };
    for (int s = 0; s < kSettings; ++s)
    {
        const auto r = range (s); juce::NormalisableRange<float> nr ((float) r.lo, (float) r.hi, s == Attack ? 0.001f : 0.01f);
        if (skewMid[s] > 0) nr.setSkewForCentre (skewMid[s]);
        l.add (std::make_unique<F> (juce::ParameterID { kSetIds[s], 1 }, names[s], nr, (float) r.def,
                                   juce::AudioParameterFloatAttributes().withStringFromValueFunction ([s] (float v, int) { return settingText (s, v); })));
    }
    for (int s = 0; s < kSettings; ++s) l.add (std::make_unique<B> (juce::ParameterID { kAutoIds[s], 1 }, juce::String (names[s]) + " auto", true));
    juce::NormalisableRange<float> lo (20, 500, 1); lo.setSkewForCentre (100); juce::NormalisableRange<float> hz (500, 8000, 1); hz.setSkewForCentre (2000);
    l.add (std::make_unique<F> (juce::ParameterID { "scLow", 1 }, "Listen low cut", lo, 90.0f, juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " Hz"; })));
    l.add (std::make_unique<F> (juce::ParameterID { "scHz", 1 }, "Listen bell frequency", hz, 3000.0f, juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " Hz"; })));
    l.add (std::make_unique<F> (juce::ParameterID { "scDb", 1 }, "Listen bell gain", juce::NormalisableRange<float> (-12, 12, 0.1f), 0.0f, juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return (v >= 0 ? "+" : "") + juce::String (v, 1) + " dB"; })));
    l.add (std::make_unique<B> (juce::ParameterID { "ext", 1 }, "External sidechain", false));
    l.add (std::make_unique<B> (juce::ParameterID { "link", 1 }, "Stereo link", true));
    juce::NormalisableRange<float> hc (1000, 20000, 1); hc.setSkewForCentre (6000);
    l.add (std::make_unique<F> (juce::ParameterID { "scHigh", 1 }, "Listen high cut", hc, 20000.0f, juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v >= 19000 ? juce::String ("off") : juce::String (juce::roundToInt (v)) + " Hz"; })));
    l.add (std::make_unique<B> (juce::ParameterID { "lock", 1 }, "Lock", false));
    l.add (std::make_unique<B> (juce::ParameterID { "safe", 1 }, "Safe ceiling", false));
    l.add (std::make_unique<C> (juce::ParameterID { "quality", 1 }, "Quality", juce::StringArray { "1x", "2x", "4x", "8x" }, 0));
    l.add (std::make_unique<C> (juce::ParameterID { "beat", 1 }, "Beat trigger", juce::StringArray { "Off", "1 bar", "1/2", "1/4", "1/8", "1/16" }, 0));
    return l;
}

QuenchProcessor::QuenchProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true).withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                                       .withInput ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, &undo, "QUENCH", layout())
{
    pJob = apvts.getRawParameterValue ("job"); pAmount = apvts.getRawParameterValue ("amount"); pChar = apvts.getRawParameterValue ("character");
    for (int s = 0; s < kSettings; ++s) { pSet[s] = apvts.getRawParameterValue (kSetIds[s]); pAuto[s] = apvts.getRawParameterValue (kAutoIds[s]); }
    pScLow = apvts.getRawParameterValue ("scLow"); pScHz = apvts.getRawParameterValue ("scHz"); pScDb = apvts.getRawParameterValue ("scDb");
    pExt = apvts.getRawParameterValue ("ext"); pLink = apvts.getRawParameterValue ("link");
    pScHigh = apvts.getRawParameterValue ("scHigh"); pLock = apvts.getRawParameterValue ("lock"); pSafe = apvts.getRawParameterValue ("safe"); pQuality = apvts.getRawParameterValue ("quality"); pBeat = apvts.getRawParameterValue ("beat");
    apvts.addParameterListener ("quality", this);
    apvts.state.setProperty ("presetName", "DEFAULT", nullptr);
    undo.clearUndoHistory();
}

bool QuenchProcessor::isBusesLayoutSupported (const BusesLayout& l) const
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

void QuenchProcessor::prepareToPlay (double sr, int block)
{
    rate = sr; tmp.setSize (4, juce::jlimit (512, 2048, block)); hostBypass.prepare (sr, 2, 0.1);          // (longer blocks are worked through in pieces)
    osOrder = -1; configure();
}
// the engine runs at 1, 2, 4 or 8 times the sample rate; the look-ahead in use and the oversampling's own delay are reported
void QuenchProcessor::configure()
{
    const int q = juce::jlimit (0, 3, (int) pQuality->load()), f = 1 << q;
    const int job = (int) pJob->load(); const bool a = pAuto[Ahead]->load() > 0.5f; const double ms = a ? (job == Tame ? 1.0 : 0.0) : (double) pSet[Ahead]->load();
    int lat = 0;
    // The oversamplers exist only for the QUALITY in use, and only for two channels each: one pair for the track (up and
    // down), one for the sidechain input (up only). They are built here, off the audio thread, and swapped in under the lock.
    using OS = juce::dsp::Oversampling<float>; std::unique_ptr<OS> newMain, newSc; const bool rebuild = q != osOrder || tmp.getNumSamples() != osBlock;
    if (rebuild && q > 0)
    {
        newMain = std::make_unique<OS> (2, q, OS::filterHalfBandFIREquiripple, false, true); newSc = std::make_unique<OS> (2, q, OS::filterHalfBandFIREquiripple, false, true);
        newMain->initProcessing ((size_t) tmp.getNumSamples()); newSc->initProcessing ((size_t) tmp.getNumSamples());
    }
    {
        const juce::SpinLock::ScopedLockType l (setup);
        if (rebuild) { std::swap (osMain, newMain); std::swap (osSc, newSc); osOrder = q; osBlock = tmp.getNumSamples(); }
        factor = f; engine.prepare (rate * f, 8192 * f);
        if (q > 0 && osMain != nullptr) { osMain->reset(); osSc->reset(); osLatency = juce::roundToInt (osMain->getLatencyInSamples()); } else osLatency = 0;
        lat = osLatency + juce::roundToInt (ms * 0.001 * rate);
    }
    latency.now (lat);
}

void QuenchProcessor::processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&) { run (buf, false); }
void QuenchProcessor::processBlockBypassed (juce::AudioBuffer<float>& buf, juce::MidiBuffer&) { run (buf, true); }

void QuenchProcessor::run (juce::AudioBuffer<float>& buf, bool bypassed)
{
    juce::ScopedNoDenormals nd;
    ::nd::cleanInput (buf);
    const int n = buf.getNumSamples(); if (n == 0) return;
    auto main = getBusBuffer (buf, true, 0); const int chMain = juce::jmin (2, main.getNumChannels()); if (chMain == 0) return;
    const int outs = getTotalNumOutputChannels();
    if (bypassed) { hostBypass.bypass (buf, chMain, outs, getLatencySamples()); return; }
    hostBypass.push (buf, chMain);

    Control c; c.job = (int) pJob->load(); c.character = (int) pChar->load(); c.amount = juce::jlimit (0.0f, 100.0f, pAmount->load()) / 100.0;
    for (int s = 0; s < kSettings; ++s) { c.isAuto[s] = pAuto[s]->load() > 0.5f; c.value[s] = pSet[s]->load(); }
    c.scLow = pScLow->load(); c.scHz = pScHz->load(); c.scDb = pScDb->load(); c.link = pLink->load() > 0.5f;
    c.scHigh = pScHigh->load(); c.lock = pLock->load() > 0.5f; c.safe = pSafe->load() > 0.5f;
    static const double beats[6] = { 0, 4, 2, 1, 0.5, 0.25 }; c.beat = beats[juce::jlimit (0, 5, (int) pBeat->load())];
    if (auto* ph = getPlayHead()) if (auto pos = ph->getPosition())
    {
        if (auto bpm = pos->getBpm()) c.bpm = *bpm;
        if (auto ppq = pos->getPpqPosition()) { c.ppq = *ppq; c.playing = pos->getIsPlaying(); }
    }
    c.delta = delta.load() != 0; c.listen = listen.load() != 0;

    // what it listens to: the sidechain input if EXT IN is on and something is connected, else the track itself
    const float* sc[2] = { nullptr, nullptr }; bool haveSc = false;
    if (getBusCount (true) > 1 && getBus (true, 1)->isEnabled())
    {
        auto scBuf = getBusBuffer (buf, true, 1);
        if (scBuf.getNumChannels() > 0) { haveSc = true; sc[0] = scBuf.getReadPointer (0); sc[1] = scBuf.getReadPointer (scBuf.getNumChannels() > 1 ? 1 : 0); }
    }
    scConnected.store (haveSc);
    c.ext = haveSc && pExt->load() > 0.5f;

    float* L = main.getWritePointer (0); float* R = chMain > 1 ? main.getWritePointer (1) : nullptr;
    const int cap = tmp.getNumSamples();
    const juce::SpinLock::ScopedTryLockType lock (setup);
    if (! lock.isLocked()) { hostBypass.bypass (buf, chMain, outs, getLatencySamples()); return; }     // the engine is being set up for another QUALITY: the untouched sound for this block
    for (int o = 0; o < n; o += cap)
    {
        const int m = juce::jmin (cap, n - o);
        float* a = tmp.getWritePointer (0); float* b = tmp.getWritePointer (1); float* sa = tmp.getWritePointer (2); float* sb = tmp.getWritePointer (3);
        std::copy (L + o, L + o + m, a); std::copy ((R ? R : L) + o, (R ? R : L) + o + m, b);
        if (c.ext) { std::copy (sc[0] + o, sc[0] + o + m, sa); std::copy (sc[1] + o, sc[1] + o + m, sb); }
        if (factor == 1) engine.process (a, b, c.ext ? sa : a, c.ext ? sb : b, m, c);                        // (not EXT IN: it listens to the track itself, no copy needed)
        else
        {
            juce::dsp::AudioBlock<float> blk (tmp.getArrayOfWritePointers(), 2, (size_t) m); auto up = osMain->processSamplesUp (blk);
            const float* ua = up.getChannelPointer (0); const float* ub = up.getChannelPointer (1);             // it listens to the track itself...
            if (c.ext) { juce::dsp::AudioBlock<float> sblk (tmp.getArrayOfWritePointers() + 2, 2, (size_t) m); auto sup = osSc->processSamplesUp (sblk); ua = sup.getChannelPointer (0); ub = sup.getChannelPointer (1); }   // ...or to the sidechain, brought up the same way
            engine.process (up.getChannelPointer (0), up.getChannelPointer (1), ua, ub, (int) up.getNumSamples(), c);
            osMain->processSamplesDown (blk);
        }
        if (c.beat > 0) c.ppq += (double) m * c.bpm / 60.0 / rate;
        if (R) { std::copy (a, a + m, L + o); std::copy (b, b + m, R + o); }
        else for (int i = 0; i < m; ++i) L[o + i] = 0.5f * (a[i] + b[i]);
    }
    for (int ch = chMain; ch < juce::jmin (outs, buf.getNumChannels()); ++ch) buf.clear (ch, 0, n);
    latency.set (osLatency + engine.latency() / factor);
}

void QuenchProcessor::setParam (const juce::String& id, float value)
{
    if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (value));
}
void QuenchProcessor::pickJob (int job)
{
    job = juce::jlimit (0, (int) kJobs - 1, job); setParam ("job", (float) job);
    for (int s = 0; s < kSettings; ++s) setParam (kAutoIds[s], 1.0f);
    const auto e = ear (job); setParam ("scLow", e.low); setParam ("scHz", e.hz); setParam ("scDb", e.db); setParam ("scHigh", 20000.0f); setParam ("lock", 0.0f);
}
void QuenchProcessor::takeOver (int s, float value) { setParam (kSetIds[s], value); setParam (kAutoIds[s], 0.0f); }
void QuenchProcessor::handBack (int s) { setParam (kAutoIds[s], 1.0f); }

void QuenchProcessor::loadPreset (int index)
{
    const int n = (int) factory().size(); index = ((index % n) + n) % n; const auto& p = factory()[(size_t) index];
    undo.beginNewTransaction();
    pickJob (p.job); setParam ("amount", p.amount); setParam ("character", (float) p.character); setParam ("ext", 0.0f); setParam ("link", 1.0f); setParam ("beat", 0.0f);
    apvts.state.setProperty ("presetName", p.name, nullptr);
}
bool QuenchProcessor::loadPreset (const juce::String& name)
{
    for (int i = 0; i < (int) factory().size(); ++i) if (name.equalsIgnoreCase (factory()[(size_t) i].name)) { loadPreset (i); return true; }
    return loadUser (name);
}
void QuenchProcessor::stepPreset (int by)
{
    int at = -1; const auto name = presetName();
    for (int i = 0; i < (int) factory().size(); ++i) if (name.equalsIgnoreCase (factory()[(size_t) i].name)) at = i;
    loadPreset (at < 0 ? 0 : at + by);
}

juce::File QuenchProcessor::userFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Noise Division").getChildFile ("QUENCH").getChildFile ("Presets");
}
juce::StringArray QuenchProcessor::userPresets() const
{
    juce::StringArray a;
    for (auto& f : userFolder().findChildFiles (juce::File::findFiles, false, "*.quench")) a.add (f.getFileNameWithoutExtension());
    a.sortNatural(); return a;
}
bool QuenchProcessor::saveUser (const juce::String& name)
{
    const auto clean = juce::File::createLegalFileName (name.trim()).toUpperCase(); if (clean.isEmpty()) return false;
    const auto dir = userFolder(); if (! dir.createDirectory()) return false;
    apvts.state.setProperty ("presetName", clean, nullptr);
    auto t = apvts.copyState(); t.removeProperty ("uiScale", nullptr); t.removeProperty ("drawerOpen", nullptr);
    if (auto xml = t.createXml()) return xml->writeTo (dir.getChildFile (clean + ".quench"));
    return false;
}
bool QuenchProcessor::loadUser (const juce::String& name)
{
    const auto f = userFolder().getChildFile (juce::File::createLegalFileName (name) + ".quench"); if (! f.existsAsFile()) return false;
    auto xml = juce::parseXML (f); if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return false;
    auto t = juce::ValueTree::fromXml (*xml); t.setProperty ("presetName", name, nullptr); restore (t); return true;
}

juce::ValueTree QuenchProcessor::snapshot() { return apvts.copyState(); }
void QuenchProcessor::restore (const juce::ValueTree& t)
{
    if (! t.isValid()) return;
    const auto scale = apvts.state.getProperty ("uiScale"), drawer = apvts.state.getProperty ("drawerOpen");
    apvts.replaceState (t.createCopy());
    if (! scale.isVoid()) apvts.state.setProperty ("uiScale", scale, nullptr);
    if (! drawer.isVoid()) apvts.state.setProperty ("drawerOpen", drawer, nullptr);
}
void QuenchProcessor::switchAB()
{
    ab[slot] = snapshot(); slot = 1 - slot;
    if (ab[slot].isValid()) restore (ab[slot]);
}

void QuenchProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}
void QuenchProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size)) if (xml->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

#if QUENCH_NO_EDITOR
juce::AudioProcessorEditor* QuenchProcessor::createEditor() { return nullptr; }
#else
juce::AudioProcessorEditor* QuenchProcessor::createEditor() { return new QuenchEditor (*this); }
#endif
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new QuenchProcessor(); }
