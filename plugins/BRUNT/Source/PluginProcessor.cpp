#include "PluginProcessor.h"
#if ! BRUNT_NO_EDITOR
 #include "PluginEditor.h"
#endif
using namespace tw;
static const char* const kLineIds[3] = { "lineLow", "lineHigh", "lineFull" };

juce::AudioProcessorValueTreeState::ParameterLayout BruntProcessor::layout()
{
    using F = juce::AudioParameterFloat; using C = juce::AudioParameterChoice; using B = juce::AudioParameterBool;
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    auto pct = [] { return juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; }); };
    auto db = [] { return juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return (v > 0 ? "+" : "") + juce::String (v, 1) + " dB"; }); };
    l.add (std::make_unique<F> (juce::ParameterID { "punch", 1 }, "Punch", juce::NormalisableRange<float> (0, 100, 0.1f), 0.0f, pct()));
    l.add (std::make_unique<F> (juce::ParameterID { "air", 1 }, "Air", juce::NormalisableRange<float> (0, 100, 0.1f), 0.0f, pct()));
    l.add (std::make_unique<C> (juce::ParameterID { "hits", 1 }, "Hits", juce::StringArray { "All", "Loud", "Quiet" }, 0));
    l.add (std::make_unique<C> (juce::ParameterID { "clip", 1 }, "Clip-safe", juce::StringArray { "Off", "Soft", "Hard" }, 1));
    juce::NormalisableRange<float> sp (60, 1000, 1); sp.setSkewForCentre (220);
    l.add (std::make_unique<F> (juce::ParameterID { "split", 1 }, "Split", sp, 180.0f, juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " Hz"; })));
    l.add (std::make_unique<F> (juce::ParameterID { "sense", 1 }, "Sense", juce::NormalisableRange<float> (0, 100, 0.1f), 60.0f, pct()));
    l.add (std::make_unique<F> (juce::ParameterID { "mix", 1 }, "Mix", juce::NormalisableRange<float> (0, 100, 0.1f), 100.0f, pct()));
    l.add (std::make_unique<F> (juce::ParameterID { "out", 1 }, "Output", juce::NormalisableRange<float> (-12, 12, 0.1f), 0.0f, db()));
    l.add (std::make_unique<F> (juce::ParameterID { "ceiling", 1 }, "Ceiling", juce::NormalisableRange<float> (-12, 0, 0.1f), -0.3f, db()));
    l.add (std::make_unique<C> (juce::ParameterID { "trigger", 1 }, "Hits found in", juce::StringArray { "Whole sound", "Low band", "High band", "Sidechain" }, 0));
    l.add (std::make_unique<B> (juce::ParameterID { "ahead", 1 }, "Look-ahead", true));
    l.add (std::make_unique<B> (juce::ParameterID { "match", 1 }, "Level match", false));
    l.add (std::make_unique<B> (juce::ParameterID { "twoLines", 1 }, "Two lines (low and high)", false));      // off by default (see MANUAL-NOTES.md for what each costs)
    return l;
}

BruntProcessor::BruntProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true).withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                                       .withInput ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, &undo, "BRUNT", layout())
{
    pSplit = apvts.getRawParameterValue ("split"); pSense = apvts.getRawParameterValue ("sense"); pHits = apvts.getRawParameterValue ("hits"); pClip = apvts.getRawParameterValue ("clip");
    pCeil = apvts.getRawParameterValue ("ceiling"); pPunch = apvts.getRawParameterValue ("punch"); pAir = apvts.getRawParameterValue ("air"); pMix = apvts.getRawParameterValue ("mix"); pOut = apvts.getRawParameterValue ("out");
    pTrig = apvts.getRawParameterValue ("trigger"); pAhead = apvts.getRawParameterValue ("ahead"); pMatch = apvts.getRawParameterValue ("match"); pTwo = apvts.getRawParameterValue ("twoLines");
    apvts.state.setProperty ("presetName", "DEFAULT, NOTHING SHAPED", nullptr);
    apvts.state.setProperty ("lineLow", toText (Line()), nullptr); apvts.state.setProperty ("lineHigh", toText (Line()), nullptr); apvts.state.setProperty ("lineFull", toText (Line()), nullptr);
    apvts.state.addListener (this); undo.clearUndoHistory();
}

bool BruntProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    if (! ((out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo()) && out == l.getMainInputChannelSet())) return false;
    if (l.inputBuses.size() > 1) { const auto sc = l.getChannelSet (true, 1); if (! sc.isDisabled() && sc != juce::AudioChannelSet::mono() && sc != juce::AudioChannelSet::stereo()) return false; }
    return true;
}

void BruntProcessor::prepareToPlay (double sr, int block)
{
    engine.prepare (sr, block); tmp.setSize (2, juce::jmax (block, 8192)); hostBypass.prepare (sr, 2, 0.05);
    latency.now (pAhead->load() > 0.5f ? juce::roundToInt (tw::kAheadMs * 0.001 * sr) : 0);
}

juce::String BruntProcessor::toText (const Line& l)
{
    juce::String s; for (int i = 0; i < l.n; ++i) s << (i ? ";" : "") << juce::String (l.p[i].ms, 2) << ":" << juce::String (l.p[i].db, 2); return s;
}
Line BruntProcessor::fromText (const juce::String& t)
{
    Line l; l.n = 0;
    for (auto& tok : juce::StringArray::fromTokens (t, ";", ""))
    {
        if (l.n >= kMaxPts || ! tok.contains (":")) continue;
        Point p { juce::jlimit (0.0f, (float) kSpanMs, tok.upToFirstOccurrenceOf (":", false, false).getFloatValue()), juce::jlimit (-18.0f, 18.0f, tok.fromFirstOccurrenceOf (":", false, false).getFloatValue()) };
        if (! std::isfinite (p.ms) || ! std::isfinite (p.db)) continue;
        if (l.n > 0 && p.ms < l.p[l.n - 1].ms) p.ms = l.p[l.n - 1].ms;
        l.p[l.n++] = p;
    }
    if (l.n < 2) l = Line();
    return l;
}
void BruntProcessor::readLines()
{
    for (int b = 0; b < 3; ++b)
    {
        const Line l = fromText (apvts.state.getProperty (kLineIds[b]).toString()); const int next = 1 - lineIdx[b].load();
        stamps[b][next].fetch_add (1, std::memory_order_release); lines[b][next] = l; stamps[b][next].fetch_add (1, std::memory_order_release); lineIdx[b].store (next, std::memory_order_release);
    }
}
// The audio thread reads the copy that is not being written. Each copy carries a count that is odd while it is being
// written; a reader whose copy was written under it (two changes within the few nanoseconds of the read) takes it again.
Line BruntProcessor::line (int band) const
{
    Line l;
    for (int tries = 0; tries < 4; ++tries)
    {
        const int i = lineIdx[band].load (std::memory_order_acquire); const auto before = stamps[band][i].load (std::memory_order_acquire);
        l = lines[band][i]; if ((before & 1u) == 0 && stamps[band][i].load (std::memory_order_acquire) == before) return l;
    }
    return l;
}
void BruntProcessor::setLine (int band, const Line& l) { apvts.state.setProperty (kLineIds[juce::jlimit (0, 2, band)], toText (l), &undo); }
void BruntProcessor::setFull (const std::vector<Point>& pts) { Line l; l.n = 0; for (auto& p : pts) if (l.n < kMaxPts) l.p[l.n++] = p; setLine (2, l); }
void BruntProcessor::setLines (const std::vector<Point>& high, const std::vector<Point>& low)
{
    Line h, l; h.n = l.n = 0; for (auto& p : high) if (h.n < kMaxPts) h.p[h.n++] = p; for (auto& p : low) if (l.n < kMaxPts) l.p[l.n++] = p;
    setLine (1, h); setLine (0, l);
}
Settings BruntProcessor::settings() const
{
    Settings s; s.low = line (0); s.high = line (1); s.full = line (2); s.split = pTwo->load() > 0.5f; s.splitHz = pSplit->load(); s.sense = pSense->load() / 100.0; s.hits = (int) pHits->load(); s.clip = (int) pClip->load();
    s.ceilingDb = pCeil->load(); s.punch = pPunch->load() / 100.0; s.air = pAir->load() / 100.0; s.mix = pMix->load() / 100.0; s.outDb = pOut->load();
    s.delta = delta.load() != 0; s.solo = solo.load(); if (! s.split && (s.solo == soloLow || s.solo == soloHigh)) s.solo = soloNone; s.trigger = (int) pTrig->load(); s.ahead = pAhead->load() > 0.5f; s.match = pMatch->load() > 0.5f; return s;
}

void BruntProcessor::processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&) { run (buf, false); }
void BruntProcessor::processBlockBypassed (juce::AudioBuffer<float>& buf, juce::MidiBuffer&) { run (buf, true); }
void BruntProcessor::run (juce::AudioBuffer<float>& buf, bool bypassed)
{
    juce::ScopedNoDenormals nd; ::nd::cleanInput (buf);
    auto main = getBusBuffer (buf, true, 0); const int n = buf.getNumSamples(), ch = juce::jmin (2, main.getNumChannels()), outs = getTotalNumOutputChannels(); if (n == 0 || ch == 0) return;
    if (bypassed) { hostBypass.bypass (buf, ch, outs, getLatencySamples()); return; }
    hostBypass.push (buf, ch);
    Settings s = settings();
    const float* sc[2] = { nullptr, nullptr };
    if (getBusCount (true) > 1 && getBus (true, 1)->isEnabled()) { auto b = getBusBuffer (buf, true, 1); if (b.getNumChannels() > 0) { sc[0] = b.getReadPointer (0); sc[1] = b.getReadPointer (b.getNumChannels() > 1 ? 1 : 0); } }
    if (s.trigger == trigExt && sc[0] == nullptr) s.trigger = trigFull;                 // nothing is routed to the sidechain: the track itself
    float* L = main.getWritePointer (0); float* R = ch > 1 ? main.getWritePointer (1) : nullptr; const int cap = tmp.getNumSamples();
    for (int o = 0; o < n; o += cap)
    {
        const int m = juce::jmin (cap, n - o); float* a = tmp.getWritePointer (0); float* b = tmp.getWritePointer (1);
        std::copy (L + o, L + o + m, a); std::copy ((R ? R : L) + o, (R ? R : L) + o + m, b);
        engine.process (a, b, m, s, sc[0] ? sc[0] + o : nullptr, sc[1] ? sc[1] + o : nullptr);
        if (R) { std::copy (a, a + m, L + o); std::copy (b, b + m, R + o); } else for (int i = 0; i < m; ++i) L[o + i] = 0.5f * (a[i] + b[i]);
    }
    for (int c = ch; c < juce::jmin (outs, buf.getNumChannels()); ++c) buf.clear (c, 0, n);
    latency.set (engine.latency());
}

void BruntProcessor::setParam (const juce::String& id, float value) { if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (value)); }

void BruntProcessor::loadPreset (int index)
{
    const int n = (int) factory().size(); index = ((index % n) + n) % n; const auto& p = factory()[(size_t) index];
    undo.beginNewTransaction(); setLines (p.high, p.low); setFull (p.full);
    setParam ("punch", p.punch); setParam ("air", p.air); setParam ("hits", (float) p.hits); setParam ("split", p.split); setParam ("mix", 100.0f); setParam ("trigger", 0.0f); setParam ("twoLines", p.mode > 0 ? 1.0f : 0.0f);   // (each preset says whether it is drawn with one line or two)
    apvts.state.setProperty ("presetName", p.name, nullptr);
}
bool BruntProcessor::loadPreset (const juce::String& name)
{
    for (int i = 0; i < (int) factory().size(); ++i) if (name.equalsIgnoreCase (factory()[(size_t) i].name)) { loadPreset (i); return true; }
    return loadUser (name);
}
juce::File BruntProcessor::userFolder() { return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Noise Division").getChildFile ("BRUNT").getChildFile ("Presets"); }
juce::StringArray BruntProcessor::userPresets() const
{
    juce::StringArray a; for (auto& f : userFolder().findChildFiles (juce::File::findFiles, false, "*.brunt")) a.add (f.getFileNameWithoutExtension()); a.sortNatural(); return a;
}
bool BruntProcessor::saveUser (const juce::String& name)
{
    const auto clean = juce::File::createLegalFileName (name.trim()).toUpperCase(); if (clean.isEmpty()) return false;
    const auto dir = userFolder(); if (! dir.createDirectory()) return false;
    apvts.state.setProperty ("presetName", clean, nullptr);
    auto t = apvts.copyState(); t.removeProperty ("uiScale", nullptr); t.removeProperty ("drawerOpen", nullptr);
    if (auto xml = t.createXml()) return xml->writeTo (dir.getChildFile (clean + ".brunt"));
    return false;
}
bool BruntProcessor::loadUser (const juce::String& name)
{
    const auto f = userFolder().getChildFile (juce::File::createLegalFileName (name) + ".brunt"); if (! f.existsAsFile()) return false;
    auto xml = juce::parseXML (f); if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return false;
    auto t = juce::ValueTree::fromXml (*xml); t.setProperty ("presetName", name, nullptr); restore (t); return true;
}
void BruntProcessor::restore (const juce::ValueTree& t)
{
    if (! t.isValid()) return;
    const auto scale = apvts.state.getProperty ("uiScale"), drawer = apvts.state.getProperty ("drawerOpen");
    apvts.replaceState (t.createCopy());
    if (! scale.isVoid()) apvts.state.setProperty ("uiScale", scale, nullptr);
    if (! drawer.isVoid()) apvts.state.setProperty ("drawerOpen", drawer, nullptr);
    readLines();
}
void BruntProcessor::switchAB() { ab[slot] = apvts.copyState(); slot = 1 - slot; if (ab[slot].isValid()) restore (ab[slot]); }

void BruntProcessor::getStateInformation (juce::MemoryBlock& dest) { if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest); }
void BruntProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size)) if (xml->hasTagName (apvts.state.getType())) { apvts.replaceState (juce::ValueTree::fromXml (*xml)); readLines(); }
}

#if BRUNT_NO_EDITOR
juce::AudioProcessorEditor* BruntProcessor::createEditor() { return nullptr; }
#else
juce::AudioProcessorEditor* BruntProcessor::createEditor() { return new BruntEditor (*this); }
#endif
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new BruntProcessor(); }
