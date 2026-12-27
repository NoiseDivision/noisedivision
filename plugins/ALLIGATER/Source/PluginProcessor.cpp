#include "PluginProcessor.h"
#include "PluginEditor.h"

AlligaterProcessor::AlligaterProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                                       .withInput ("Sidechain", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undo, "ALLIGATER", layout())
{
    for (int i = 0; i < ag::kSlots; ++i) curves[(size_t) i] = ag::laneStart (i % ag::kLanes);
    events.reserve (512);
    for (int b = 0; b < ag::kBands; ++b) for (int ln = 0; ln < ag::kLanes; ++ln) if (ag::laneInBand (b, ln)) { rawOn[b][ln] = apvts.getRawParameterValue (onId (b, ln)); rawSm[b][ln] = apvts.getRawParameterValue (smId (b, ln)); }
    for (int ln = 0; ln < ag::kLanes; ++ln) rawMix[ln] = apvts.getRawParameterValue (mixId (ln));
    for (int k = 0; k < 4; ++k) rawChain[k] = apvts.getRawParameterValue ("chain" + juce::String (k + 1));
    apvts.state.addListener (this);
    applyPreset (0);
    undo.clearUndoHistory();
}
AlligaterProcessor::~AlligaterProcessor() { apvts.state.removeListener (this); }

juce::AudioProcessorValueTreeState::ParameterLayout AlligaterProcessor::layout()
{
    using Float = juce::AudioParameterFloat; using Bool = juce::AudioParameterBool; using Choice = juce::AudioParameterChoice; using Int = juce::AudioParameterInt;
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    auto unit = [] (const char* u, int decimals) { return juce::AudioParameterFloatAttributes().withLabel (u).withStringFromValueFunction ([u, decimals] (float v, int) { return juce::String (v, decimals) + " " + u; }); };
    auto range = [] (float a, float b, float step, float centre = -1) { juce::NormalisableRange<float> r (a, b, step); if (centre > 0) r.setSkewForCentre (centre); return r; };
    auto add = [&] (const juce::String& id, const juce::String& name, juce::NormalisableRange<float> r, float def, juce::AudioParameterFloatAttributes a) { l.add (std::make_unique<Float> (juce::ParameterID { id, 1 }, name, r, def, a)); };
    auto pct = unit ("%", 0);
    const juce::StringArray abcd { "A", "B", "C", "D" };

    l.add (std::make_unique<Choice> (juce::ParameterID { "pattern", 1 }, "Pattern", abcd, 0));
    l.add (std::make_unique<Choice> (juce::ParameterID { "trigger", 1 }, "Plays from", juce::StringArray { "Song", "MIDI", "Notes" }, 0));
    add ("swing", "Swing", range (0, 100, 0.1f), 0, pct);
    add ("mix", "Mix", range (0, 100, 0.1f), 100, pct);
    add ("out", "Output", range (-24, 12, 0.1f), 0, unit ("dB", 1));
    // the lanes: on / off for the whole sound and each band
    const char* bandNames[] = { "", "Low ", "Mid ", "High " };
    for (int b = 0; b < ag::kBands; ++b)
        for (int ln = 0; ln < ag::kLanes; ++ln)
            if (ag::laneInBand (b, ln))
                l.add (std::make_unique<Bool> (juce::ParameterID { onId (b, ln), 1 }, juce::String (bandNames[b]) + juce::String (ag::laneName (ln)).toLowerCase() + " on", b == 0 && ln == ag::Gate));
    const char* laneTitle[] = { "Gate", "Duck", "Filter", "Time", "Width", "Crush" };
    for (int ln = 0; ln < ag::kLanes; ++ln) add (mixId (ln), juce::String (laneTitle[ln]) + " mix", range (0, 100, 0.1f), 100, pct);
    for (int b = 0; b < ag::kBands; ++b)
        for (int ln = 0; ln < ag::kLanes; ++ln)
            if (ag::laneInBand (b, ln)) add (smId (b, ln), juce::String (bandNames[b]) + juce::String (ag::laneName (ln)).toLowerCase() + " smooth", range (0, 100, 0.1f), 0, pct);
    // GATE
    add ("gateDepth", "Gate depth", range (0, 100, 0.1f), 100, pct);
    // DUCK
    add ("duckDepth", "Duck depth", range (-60, 0, 0.1f), -24, unit ("dB", 1));
    l.add (std::make_unique<Choice> (juce::ParameterID { "duckTrig", 1 }, "Duck plays from", juce::StringArray { "With the others", "Sidechain" }, 0));
    // FILTER
    l.add (std::make_unique<Choice> (juce::ParameterID { "filterType", 1 }, "Filter type", juce::StringArray { "Low-pass", "High-pass", "Band-pass" }, 0));
    add ("filterLo", "Filter low", range (20, 20000, 1, 600), 200, unit ("Hz", 0));
    add ("filterHi", "Filter high", range (20, 20000, 1, 600), 14000, unit ("Hz", 0));
    add ("filterRes", "Filter resonance", range (0, 100, 0.1f), 18, pct);
    // WIDTH
    l.add (std::make_unique<Choice> (juce::ParameterID { "widthMode", 1 }, "Width mode", juce::StringArray { "Width", "Pan", "Both" }, 0));
    add ("widthAmt", "Width amount", range (0, 100, 0.1f), 70, pct);
    add ("panAmt", "Pan amount", range (0, 100, 0.1f), 40, pct);
    l.add (std::make_unique<Bool> (juce::ParameterID { "lowsMono", 1 }, "Lows stay mono", true));
    // CRUSH
    l.add (std::make_unique<Int> (juce::ParameterID { "crushBits", 1 }, "Crush bits", 2, 16, 6));
    add ("crushRate", "Crush rate", range (500, 48000, 1, 8000), 11000, unit ("Hz", 0));
    add ("crushDrive", "Crush drive", range (0, 100, 0.1f), 30, pct);
    // bands
    add ("lowX", "Low / mid split", range (40, 1000, 1, 200), 180, unit ("Hz", 0));
    add ("highX", "Mid / high split", range (600, 16000, 1, 2500), 2400, unit ("Hz", 0));
    // guards
    l.add (std::make_unique<Bool> (juce::ParameterID { "levelGuard", 1 }, "Level guard", true));
    add ("clickMs", "Click guard", range (0, 5, 0.01f), 0.8f, unit ("ms", 1));
    // the drawer
    l.add (std::make_unique<Bool> (juce::ParameterID { "follow", 1 }, "Follow the notes", false));
    add ("followReach", "Follow reach", range (5, 120, 0.1f), 30, unit ("ms", 0));
    add ("followListen", "Follow listen", range (0, 100, 0.1f), 60, pct);
    l.add (std::make_unique<Bool> (juce::ParameterID { "ghost", 1 }, "Ghost", false));
    l.add (std::make_unique<Choice> (juce::ParameterID { "ghostTime", 1 }, "Ghost time", juce::StringArray { "1/16", "1/8", "1/8 dot", "1/4", "1/4 dot", "1/2" }, 2));
    add ("ghostLevel", "Ghost level", range (-40, 0, 0.1f), -14, unit ("dB", 1));
    add ("ghostFb", "Ghost feedback", range (0, 90, 0.1f), 35, pct);
    l.add (std::make_unique<Choice> (juce::ParameterID { "varEvery", 1 }, "Variation every", juce::StringArray { "Off", "2 bars", "4 bars", "8 bars" }, 0));
    l.add (std::make_unique<Choice> (juce::ParameterID { "varMode", 1 }, "Variation does", juce::StringArray { "Fill", "Drop steps" }, 0));
    l.add (std::make_unique<Bool> (juce::ParameterID { "chainOn", 1 }, "Chain", false));
    l.add (std::make_unique<Choice> (juce::ParameterID { "chainBars", 1 }, "Chain step", juce::StringArray { "1 bar", "2 bars", "4 bars", "8 bars" }, 1));
    for (int k = 0; k < 4; ++k) l.add (std::make_unique<Choice> (juce::ParameterID { "chain" + juce::String (k + 1), 1 }, "Chain " + juce::String (k + 1), abcd, k == 2 ? 1 : 0));
    l.add (std::make_unique<Choice> (juce::ParameterID { "midiLane", 1 }, "MIDI out lane", juce::StringArray { "Off", "Gate", "Duck", "Filter", "Time", "Width", "Crush" }, 0));
    l.add (std::make_unique<Int> (juce::ParameterID { "midiCC", 1 }, "MIDI out CC", 1, 127, 74));
    return l;
}

const juce::StringArray& AlligaterProcessor::soundIds()
{
    static const juce::StringArray ids = []
    {
        juce::StringArray a { "pattern", "trigger", "swing", "mix", "out", "gateDepth", "duckDepth", "duckTrig", "filterType", "filterLo", "filterHi", "filterRes",
                              "widthMode", "widthAmt", "panAmt", "lowsMono", "crushBits", "crushRate", "crushDrive", "lowX", "highX", "levelGuard", "clickMs",
                              "follow", "followReach", "followListen", "ghost", "ghostTime", "ghostLevel", "ghostFb", "varEvery", "varMode",
                              "chainOn", "chainBars", "chain1", "chain2", "chain3", "chain4", "midiLane", "midiCC" };
        for (int b = 0; b < ag::kBands; ++b) for (int ln = 0; ln < ag::kLanes; ++ln) if (ag::laneInBand (b, ln)) a.add (onId (b, ln));
        for (int ln = 0; ln < ag::kLanes; ++ln) a.add (mixId (ln));
        for (int b = 0; b < ag::kBands; ++b) for (int ln = 0; ln < ag::kLanes; ++ln) if (ag::laneInBand (b, ln)) a.add (smId (b, ln));
        return a;
    }();
    return ids;
}

bool AlligaterProcessor::isBusesLayoutSupported (const BusesLayout& l) const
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

void AlligaterProcessor::prepareToPlay (double sr, int block)
{
    rate = sr > 0 ? sr : 48000.0;
    bypass.prepare (rate, juce::jmax (1, getMainBusNumInputChannels()), 0.25);
    engine.prepare (rate, block);
}

ag::Settings AlligaterProcessor::settings() const
{
    ag::Settings s;
    auto P = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    auto I = [&] (const char* id) { return juce::roundToInt (P (id)); };
    s.pattern = I ("pattern"); s.trigger = I ("trigger"); s.swing = P ("swing") * 0.01; s.mix = P ("mix") * 0.01; s.outGain = juce::Decibels::decibelsToGain ((double) P ("out"));
    for (int b = 0; b < ag::kBands; ++b) for (int ln = 0; ln < ag::kLanes; ++ln) s.on[b][ln] = rawOn[b][ln] != nullptr && rawOn[b][ln]->load() > 0.5f;   // (pointers found once: no strings built on the audio thread)
    for (int ln = 0; ln < ag::kLanes; ++ln) s.laneMix[ln] = rawMix[ln]->load() * 0.01;
    s.gateDepth = P ("gateDepth") * 0.01;
    for (int b = 0; b < ag::kBands; ++b) for (int ln = 0; ln < ag::kLanes; ++ln) s.smooth[b][ln] = rawSm[b][ln] != nullptr ? (double) rawSm[b][ln]->load() : 0.0;
    s.duckDepthDb = P ("duckDepth"); s.duckTrig = I ("duckTrig");
    s.filterType = I ("filterType"); s.filterLo = P ("filterLo"); s.filterHi = P ("filterHi"); s.filterRes = P ("filterRes") * 0.01;
    s.widthMode = I ("widthMode"); s.widthAmt = P ("widthAmt") * 0.01; s.panAmt = P ("panAmt") * 0.01; s.lowsMono = P ("lowsMono") > 0.5f;
    s.crushBits = I ("crushBits"); s.crushRate = P ("crushRate"); s.crushDrive = P ("crushDrive") * 0.01;
    s.lowX = P ("lowX"); s.highX = P ("highX");
    s.levelGuard = P ("levelGuard") > 0.5f; s.clickMs = P ("clickMs");
    s.follow = P ("follow") > 0.5f; s.followReachMs = P ("followReach"); s.followListen = P ("followListen") * 0.01;
    static const double ghostBeats[] = { 0.25, 0.5, 0.75, 1.0, 1.5, 2.0 };
    s.ghost = P ("ghost") > 0.5f; s.ghostBeats = ghostBeats[juce::jlimit (0, 5, I ("ghostTime"))]; s.ghostLevel = juce::Decibels::decibelsToGain ((double) P ("ghostLevel")); s.ghostFb = P ("ghostFb") * 0.01;
    static const int every[] = { 0, 2, 4, 8 };
    s.varEvery = every[juce::jlimit (0, 3, I ("varEvery"))]; s.varMode = I ("varMode");
    static const int bars[] = { 1, 2, 4, 8 };
    s.chainOn = P ("chainOn") > 0.5f; s.chainBars = bars[juce::jlimit (0, 3, I ("chainBars"))];
    for (int k = 0; k < 4; ++k) s.chain[k] = juce::roundToInt (rawChain[k]->load());
    s.midiLane = I ("midiLane") - 1;
    return s;
}

// ---------------------------------------------------------------------------------------------------------------- the curves
juce::ValueTree AlligaterProcessor::curveTree()
{
    auto t = apvts.state.getChildWithName ("CURVES");
    if (! t.isValid()) { t = juce::ValueTree ("CURVES"); apvts.state.appendChild (t, nullptr); }
    return t;
}
void AlligaterProcessor::liveCurve (int slot, ag::Shape s)
{
    if (slot < 0 || slot >= ag::kSlots) return;
    ag::tidy (s); curves[(size_t) slot] = s; store.publish (slot, s);
}
void AlligaterProcessor::setCurve (int slot, ag::Shape s, bool undoable)
{
    if (slot < 0 || slot >= ag::kSlots) return;
    liveCurve (slot, std::move (s));
    const juce::ScopedValueSetter<bool> busy (syncing, true);
    curveTree().setProperty (curveKey (slot), juce::String (ag::toText (curves[(size_t) slot])), undoable ? &undo : nullptr);
}
void AlligaterProcessor::syncCurves()
{
    if (syncing) return;
    const juce::ScopedValueSetter<bool> busy (syncing, true);
    const auto t = apvts.state.getChildWithName ("CURVES");
    for (int i = 0; i < ag::kSlots; ++i)
    {
        ag::Shape s = ag::laneStart (i % ag::kLanes);
        if (t.isValid() && t.hasProperty (curveKey (i))) { ag::Shape r; if (ag::fromText (t.getProperty (curveKey (i)).toString().toStdString(), r)) s = std::move (r); }
        curves[(size_t) i] = s; store.publish (i, s);
    }
}
void AlligaterProcessor::valueTreePropertyChanged (juce::ValueTree& t, const juce::Identifier& id)
{
    if (syncing || ! t.hasType ("CURVES")) return;
    const auto key = id.toString(); if (! key.startsWith ("c")) return;
    const int slot = key.substring (1).getIntValue(); if (slot < 0 || slot >= ag::kSlots) return;
    ag::Shape s = ag::laneStart (slot % ag::kLanes);
    if (t.hasProperty (id)) { ag::Shape r; if (ag::fromText (t.getProperty (id).toString().toStdString(), r)) s = std::move (r); }
    curves[(size_t) slot] = s; store.publish (slot, s);
}
void AlligaterProcessor::copyPattern (int from, int to)
{
    if (from == to) return;
    for (int b = 0; b < ag::kBands; ++b) for (int ln = 0; ln < ag::kLanes; ++ln) setCurve (ag::slotOf (to, b, ln), curve (ag::slotOf (from, b, ln)));
}
void AlligaterProcessor::clearPattern (int p)
{
    for (int b = 0; b < ag::kBands; ++b) for (int ln = 0; ln < ag::kLanes; ++ln) setCurve (ag::slotOf (p, b, ln), ag::laneStart (ln));
}

// ---------------------------------------------------------------------------------------------------------------- audio
void AlligaterProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    ::nd::cleanInput (buffer);
    bypass.bypass (buffer, getMainBusNumInputChannels(), getTotalNumOutputChannels(), 0);
    midi.clear();
    wasBypassed = true;
}

void AlligaterProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    ::nd::cleanInput (buffer);
    bypass.push (buffer, getMainBusNumInputChannels());
    auto main = getBusBuffer (buffer, true, 0);
    const int n = buffer.getNumSamples(), ch = juce::jmin (main.getNumChannels(), 2);

    ag::Transport tp;
    if (auto* ph = getPlayHead())
        if (const auto pos = ph->getPosition(); pos.hasValue())
        {
            if (auto bpm = pos->getBpm(); bpm.hasValue() && std::isfinite (*bpm) && *bpm > 1.0) tp.bpm = juce::jmin (999.0, *bpm);
            tp.playing = pos->getIsPlaying();
            if (auto ppq = pos->getPpqPosition(); ppq.hasValue() && std::isfinite (*ppq)) { tp.ppq = *ppq; tp.has = true; }
            if (auto ts = pos->getTimeSignature(); ts.hasValue() && ts->denominator > 0) tp.barBeats = juce::jlimit (1.0, 32.0, ts->numerator * 4.0 / ts->denominator);
        }
    playing.store (tp.has && tp.playing); bpmNow.store (tp.bpm);

    const float* sl = nullptr; const float* sr = nullptr;
    if (getBusCount (true) > 1 && getBus (true, 1)->isEnabled())
    {
        auto sc = getBusBuffer (buffer, true, 1);
        if (sc.getNumChannels() > 0) { sl = sc.getReadPointer (0); sr = sc.getNumChannels() > 1 ? sc.getReadPointer (1) : nullptr; }
    }
    scOn.store (sl != nullptr);

    events.clear();
    for (const auto m : midi)
    {
        const auto msg = m.getMessage();
        if (msg.isNoteOn() && events.size() < events.capacity()) events.push_back ({ juce::jlimit (0, juce::jmax (0, n - 1), m.samplePosition), msg.getNoteNumber() });
    }
    midi.clear();

    for (int c = getMainBusNumInputChannels(); c < getMainBusNumOutputChannels(); ++c) main.clear (c, 0, n);
    if (wasBypassed) { engine.reset(); wasBypassed = false; }
    const auto s = settings();
    store.begin (view.data());
    if (ch > 0 && n > 0) engine.process (main.getWritePointer (0), ch > 1 ? main.getWritePointer (1) : nullptr, sl, sr, n, tp, s, view.data(), events.data(), (int) events.size());
    store.end();

    const int cc = engine.midiValue.load();
    if (cc >= 0 && cc != lastCc) midi.addEvent (juce::MidiMessage::controllerEvent (1, juce::roundToInt (param ("midiCC")), cc), 0);
    lastCc = cc;
}

void AlligaterProcessor::setParam (const juce::String& id, float v)
{
    if (auto* p = apvts.getParameter (id)) { p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (v)); p->endChangeGesture(); }
}
float AlligaterProcessor::defaultValue (const juce::String& id) const
{
    if (auto* p = apvts.getParameter (id)) return p->convertFrom0to1 (p->getDefaultValue());
    return 0;
}

// ---------------------------------------------------------------------------------------------------------------- presets
void AlligaterProcessor::applyPreset (int index)
{
    const auto& list = ag::presets();
    index = juce::jlimit (0, (int) list.size() - 1, index);
    const auto& p = list[(size_t) index];
    undo.beginNewTransaction ("Preset");
    apvts.state.setProperty ("preset", index, nullptr); apvts.state.setProperty ("userPreset", "", nullptr);
    for (auto& id : soundIds())
    {
        if (id == "levelGuard" || id == "clickMs") continue;      // (the guards stay as they are)
        float v = defaultValue (id);
        for (auto& kv : p.set) if (id == kv.first) v = kv.second;
        setParam (id, v);
    }
    ag::Curves c; p.draw (c);
    for (int i = 0; i < ag::kSlots; ++i) setCurve (i, c.count (i) ? c[i] : ag::laneStart (i % ag::kLanes));
}

juce::ValueTree AlligaterProcessor::snapshot() const
{
    juce::ValueTree t ("SLOT");
    for (auto& id : soundIds()) t.setProperty (id, param (id), nullptr);
    for (int i = 0; i < ag::kSlots; ++i) t.setProperty (curveKey (i), juce::String (ag::toText (curves[(size_t) i])), nullptr);
    t.setProperty ("preset", presetIndex(), nullptr); t.setProperty ("userPreset", userPresetName(), nullptr);
    return t;
}
void AlligaterProcessor::restore (const juce::ValueTree& t)
{
    for (int i = 0; i < t.getNumProperties(); ++i)
    {
        const auto id = t.getPropertyName (i).toString();
        if (id == "preset" || id == "userPreset") apvts.state.setProperty (id, t.getProperty (id), nullptr);
        else if (id.startsWith ("c") && id.substring (1).containsOnly ("0123456789"))
        {
            const int slot = id.substring (1).getIntValue(); ag::Shape s;
            if (slot >= 0 && slot < ag::kSlots && ag::fromText (t.getProperty (id).toString().toStdString(), s)) setCurve (slot, s);
        }
        else if (apvts.getParameter (id) != nullptr) { const float v = (float) t.getProperty (id); if (std::isfinite (v)) setParam (id, v); }
    }
}
void AlligaterProcessor::switchAB()
{
    undo.beginNewTransaction ("A / B");
    auto other = apvts.state.getChildWithName ("SLOT").createCopy();
    auto now = snapshot();
    apvts.state.removeChild (apvts.state.getChildWithName ("SLOT"), nullptr);
    apvts.state.appendChild (now, nullptr);
    if (other.isValid()) restore (other);
    apvts.state.setProperty ("abB", ! isB(), nullptr);
}

juce::File AlligaterProcessor::userFolder() { return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Noise Division").getChildFile ("ALLIGATER").getChildFile ("Presets"); }
juce::StringArray AlligaterProcessor::userPresets() const
{
    juce::StringArray a; for (auto& f : userFolder().findChildFiles (juce::File::findFiles, false, "*.alligater")) a.add (f.getFileNameWithoutExtension()); a.sortNatural(); return a;
}
bool AlligaterProcessor::saveUser (const juce::String& name)
{
    const auto clean = juce::File::createLegalFileName (name.trim()).toUpperCase(); if (clean.isEmpty()) return false;
    const auto dir = userFolder(); if (! dir.createDirectory()) return false;
    apvts.state.setProperty ("userPreset", clean, nullptr); apvts.state.setProperty ("preset", -1, nullptr);
    auto t = snapshot(); t.removeProperty ("preset", nullptr); t.removeProperty ("userPreset", nullptr);
    if (auto xml = t.createXml()) return xml->writeTo (dir.getChildFile (clean + ".alligater"));
    return false;
}
bool AlligaterProcessor::loadUser (const juce::String& name)
{
    const auto f = userFolder().getChildFile (juce::File::createLegalFileName (name) + ".alligater"); if (! f.existsAsFile()) return false;
    auto xml = juce::parseXML (f); if (xml == nullptr || ! xml->hasTagName ("SLOT")) return false;
    auto t = juce::ValueTree::fromXml (*xml); t.removeProperty ("preset", nullptr); t.removeProperty ("userPreset", nullptr);
    undo.beginNewTransaction ("Preset");
    restore (t);
    apvts.state.setProperty ("preset", -1, nullptr); apvts.state.setProperty ("userPreset", name, nullptr);
    return true;
}
bool AlligaterProcessor::deleteUser (const juce::String& name)
{
    const auto f = userFolder().getChildFile (juce::File::createLegalFileName (name) + ".alligater");
    return f.existsAsFile() && (f.moveToTrash() || f.deleteFile());
}

void AlligaterProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}
void AlligaterProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            syncCurves();
            undo.clearUndoHistory();
        }
}

juce::AudioProcessorEditor* AlligaterProcessor::createEditor() { return new AlligaterEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new AlligaterProcessor(); }
