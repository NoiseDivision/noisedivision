#include "PluginProcessor.h"
#include "PluginEditor.h"

using APVTS = juce::AudioProcessorValueTreeState;

// what a preset holds (not "send": that belongs to the track, not to the sound)
static const char* const kPresetIds[] = { "style", "sync", "division", "time", "feedback", "wet", "dry", "right", "age", "mod", "reverse", "clear", "throw", "hold", "pingpong", "freeze",
                                          "swing", "feel", "accent", "width", "lowcut", "highcut", "drive", "gap", "under", "ring", "cut", "level",
                                          "r1gain", "r2gain", "r3gain", "r4gain", "r5gain", "r6gain", "r1pan", "r2pan", "r3pan", "r4pan", "r5pan", "r6pan", "r1mute", "r2mute", "r3mute", "r4mute", "r5mute", "r6mute" };

APVTS::ParameterLayout RecallProcessor::createLayout()
{
    using P = juce::AudioParameterFloat; using C = juce::AudioParameterChoice; using B = juce::AudioParameterBool; using R = juce::NormalisableRange<float>;
    APVTS::ParameterLayout l;
    juce::StringArray styles; for (auto* n : recall::kStyleNames) styles.add (n);
    juce::StringArray divs; for (auto& d : recall::kDivisions) divs.add (d.name);
    auto pid = [] (const char* id) { return juce::ParameterID { id, 1 }; };
    l.add (std::make_unique<C> (pid ("style"), "Style", styles, 0));
    l.add (std::make_unique<B> (pid ("sync"), "Sync", true));
    l.add (std::make_unique<C> (pid ("division"), "Division", divs, 8));
    { R r (5.0f, 2000.0f, 0.1f); r.setSkewForCentre (250.0f); l.add (std::make_unique<P> (pid ("time"), "Time", r, 375.0f, juce::AudioParameterFloatAttributes().withLabel ("ms"))); }
    l.add (std::make_unique<P> (pid ("feedback"), "Repeats", R (0.0f, 105.0f, 0.1f), 40.0f, juce::AudioParameterFloatAttributes().withLabel ("%")));
    l.add (std::make_unique<P> (pid ("wet"), "Wet", R (0.0f, 100.0f, 0.1f), 60.0f, juce::AudioParameterFloatAttributes().withLabel ("%")));
    l.add (std::make_unique<P> (pid ("dry"), "Dry", R (0.0f, 100.0f, 0.1f), 100.0f, juce::AudioParameterFloatAttributes().withLabel ("%")));
    l.add (std::make_unique<B> (pid ("send"), "Send Mode", false));      // on a send or a bus: the echoes only, at full level. Presets leave it alone.
    l.add (std::make_unique<C> (pid ("right"), "Right Time", juce::StringArray { "SAME", "x 1/2", "x 2/3", "x 3/4", "x 4/3", "x 3/2", "x 2" }, 0));
    l.add (std::make_unique<P> (pid ("age"), "Age", R (0.0f, 200.0f, 0.1f), 100.0f, juce::AudioParameterFloatAttributes().withLabel ("%")));
    l.add (std::make_unique<B> (pid ("reverse"), "Reverse", false));
    l.add (std::make_unique<B> (pid ("eco"), "Eco", false));            // the light engine: no separate repeats, no INSPECT. Presets leave it alone.
    for (int k = 1; k <= 6; ++k)
    {   // each of the first six repeats: its own level, pan and mute (shaped on the photos in INSPECT)
        const juce::String n (k);
        l.add (std::make_unique<P> (juce::ParameterID { "r" + n + "gain", 1 }, "Repeat " + n + " Level", R (-24.0f, 12.0f, 0.1f), 0.0f, juce::AudioParameterFloatAttributes().withLabel ("dB")));
        l.add (std::make_unique<P> (juce::ParameterID { "r" + n + "pan", 1 }, "Repeat " + n + " Pan", R (-100.0f, 100.0f, 1.0f), 0.0f));
        l.add (std::make_unique<B> (juce::ParameterID { "r" + n + "mute", 1 }, "Repeat " + n + " Mute", false));
    }
    l.add (std::make_unique<P> (pid ("mod"), "Mod", R (0.0f, 100.0f, 0.1f), 0.0f, juce::AudioParameterFloatAttributes().withLabel ("%")));
    l.add (std::make_unique<P> (pid ("clear"), "Clear", R (0.0f, 100.0f, 0.1f), 0.0f, juce::AudioParameterFloatAttributes().withLabel ("%")));
    l.add (std::make_unique<C> (pid ("throw"), "Throw", juce::StringArray { "OFF", "AUTO", "HOLD" }, 0));
    l.add (std::make_unique<B> (pid ("hold"), "Throw Hold", false));
    l.add (std::make_unique<B> (pid ("pingpong"), "Ping-Pong", false));
    l.add (std::make_unique<B> (pid ("freeze"), "Freeze", false));
    l.add (std::make_unique<P> (pid ("swing"), "Swing", R (-50.0f, 50.0f, 0.1f), 0.0f, juce::AudioParameterFloatAttributes().withLabel ("%")));
    l.add (std::make_unique<P> (pid ("feel"), "Feel", R (-10.0f, 10.0f, 0.1f), 0.0f, juce::AudioParameterFloatAttributes().withLabel ("%")));
    l.add (std::make_unique<P> (pid ("accent"), "Accent", R (-100.0f, 100.0f, 0.1f), 0.0f, juce::AudioParameterFloatAttributes().withLabel ("%")));
    l.add (std::make_unique<P> (pid ("width"), "Width", R (0.0f, 200.0f, 0.1f), 100.0f, juce::AudioParameterFloatAttributes().withLabel ("%")));
    { R r (20.0f, 1000.0f, 1.0f); r.setSkewForCentre (150.0f); l.add (std::make_unique<P> (pid ("lowcut"), "Low Cut", r, 20.0f, juce::AudioParameterFloatAttributes().withLabel ("Hz"))); }
    { R r (1000.0f, 20000.0f, 1.0f); r.setSkewForCentre (5000.0f); l.add (std::make_unique<P> (pid ("highcut"), "High Cut", r, 20000.0f, juce::AudioParameterFloatAttributes().withLabel ("Hz"))); }
    l.add (std::make_unique<P> (pid ("drive"), "Drive", R (0.0f, 18.0f, 0.1f), 0.0f, juce::AudioParameterFloatAttributes().withLabel ("dB")));
    l.add (std::make_unique<P> (pid ("gap"), "Throw Gap", R (40.0f, 600.0f, 1.0f), 300.0f, juce::AudioParameterFloatAttributes().withLabel ("ms")));
    l.add (std::make_unique<P> (pid ("under"), "Throw Under", R (0.0f, 100.0f, 0.1f), 0.0f, juce::AudioParameterFloatAttributes().withLabel ("%")));
    l.add (std::make_unique<P> (pid ("ring"), "Throw Ring", R (0.0f, 100.0f, 0.1f), 0.0f, juce::AudioParameterFloatAttributes().withLabel ("%")));
    l.add (std::make_unique<B> (pid ("cut"), "Throw Cut", false));
    l.add (std::make_unique<P> (pid ("level"), "Throw Level", R (0.0f, 100.0f, 0.1f), 100.0f, juce::AudioParameterFloatAttributes().withLabel ("%")));
    l.add (std::make_unique<B> (pid ("kill"), "Kill", false));   // for automation: going on empties the delay once. Not part of a preset.
    return l;
}

RecallProcessor::RecallProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                                       .withInput ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, &undo, "RECALL", createLayout())
{
    auto g = [this] (const juce::String& id) { auto* a = apvts.getRawParameterValue (id); jassert (a != nullptr); return a; };
    killRaw = g ("kill");
    raw = { g ("style"), g ("sync"), g ("division"), g ("time"), g ("feedback"), g ("wet"), g ("dry"), g ("send"), g ("right"), g ("age"), g ("reverse"), g ("mod"), g ("eco"), g ("clear"), g ("throw"), g ("hold"),
            g ("pingpong"), g ("freeze"), g ("swing"), g ("feel"), g ("accent"), g ("width"), g ("lowcut"), g ("highcut"), g ("drive"), g ("gap"), g ("under"), g ("ring"), g ("cut"), g ("level") };
    startTimerHz (8);
    for (int k = 0; k < 6; ++k) { const juce::String n (k + 1); repGain[k] = g ("r" + n + "gain"); repPan[k] = g ("r" + n + "pan"); repMute[k] = g ("r" + n + "mute"); }
}

bool RecallProcessor::isBusesLayoutSupported (const BusesLayout& l) const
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

recall::Params RecallProcessor::currentParams (double bpm) const
{
    auto v = [] (const std::atomic<float>* a) { return (double) a->load(); };
    recall::Params p;
    p.style = juce::jlimit (0, recall::kStyles - 1, (int) v (raw.style));
    const int div = juce::jlimit (0, recall::kNumDivisions - 1, (int) v (raw.division));
    p.timeSec = v (raw.sync) > 0.5 ? recall::kDivisions[div].beats * 60.0 / juce::jlimit (30.0, 300.0, bpm) : v (raw.time) * 0.001;
    p.timeSec = juce::jlimit (0.005, 2.0, p.timeSec);
    p.feedback = v (raw.feedback) * 0.01; p.clear = v (raw.clear) * 0.01;
    const bool send = v (raw.send) > 0.5; p.dry = send ? 0.0 : v (raw.dry) * 0.01; p.wet = send ? 1.0 : v (raw.wet) * 0.01;
    static const double ratios[] = { 1.0, 0.5, 2.0 / 3.0, 0.75, 4.0 / 3.0, 1.5, 2.0 }; p.rightRatio = ratios[juce::jlimit (0, 6, (int) v (raw.right))];
    p.age = v (raw.age) * 0.01; p.reverse = v (raw.reverse) > 0.5; p.mod = v (raw.mod) * 0.01; p.listen = listen.load();
    p.eco = v (raw.eco) > 0.5; p.inspect = inspect.load() && ! p.eco;
    for (int k = 0; k < 6; ++k) { p.repGain[k] = std::pow (10.0, v (repGain[k]) / 20.0); p.repPan[k] = v (repPan[k]) * 0.01; p.repMute[k] = v (repMute[k]) > 0.5; }
    p.throwMode = (int) v (raw.thr); p.throwHold = v (raw.hold) > 0.5; p.pingPong = v (raw.pingpong) > 0.5; p.freeze = v (raw.freeze) > 0.5;
    p.swing = v (raw.swing) * 0.01; p.feel = v (raw.feel) * 0.01; p.accent = v (raw.accent) * 0.01; p.width = v (raw.width) * 0.01;
    p.lowCut = v (raw.lowcut); p.highCut = v (raw.highcut); p.drive = v (raw.drive); p.throwGap = v (raw.gap) * 0.001; p.throwUnder = v (raw.under) * 0.01; p.throwRing = v (raw.ring) * 0.01; p.throwCut = v (raw.cut) > 0.5; p.throwLevel = v (raw.level) * 0.01;
    return p;
}

void RecallProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.p = currentParams (bpmNow.load());
    rate = sampleRate > 0 ? sampleRate : 48000.0;
    engine.prepare (sampleRate);
    const size_t n = (size_t) juce::jmax (512, samplesPerBlock);
    tmpR.assign (n, 0.0f); keyL.assign (n, 0.0f); keyR.assign (n, 0.0f); gateBuf.assign (n, 0.0f); monoBuf.assign (n, 0.0f);
}

void RecallProcessor::run (juce::AudioBuffer<float>& buffer)
{
    juce::ScopedNoDenormals noDenormals;
    ::nd::cleanInput (buffer);
    const int n = buffer.getNumSamples(); if (n == 0) return;
    const int mainCh = juce::jmin (2, getMainBusNumInputChannels(), buffer.getNumChannels()); if (mainCh < 1) return;

    double bpm = bpmNow.load(), ppq = 0, songT = -1.0; bool rolling = false, playing = false;
    if (auto* ph = getPlayHead()) if (auto pos = ph->getPosition())
    {
        playing = pos->getIsPlaying();
        if (auto b = pos->getBpm()) if (*b > 1.0) bpm = *b;
        if (auto q = pos->getPpqPosition()) { ppq = *q; rolling = playing; }
        if (auto t = pos->getTimeInSeconds()) songT = *t;
        else if (auto smp = pos->getTimeInSamples()) songT = (double) *smp / rate;
    }
    bpmNow.store ((float) bpm);
    auto p = currentParams (bpm);

    // LEARN: start, stop, forget (asked for by the window), and the end of a pass when the song stops
    // The song has just stopped and the repeats are set never to end: empty the delay. (Anything under 98 % rings out by itself.)
    if (wasPlaying && ! playing && ! p.freeze && p.feedback >= 0.98) engine.flush();
    wasPlaying = playing;
    {   // KILL: the button, or the Kill parameter going on. Empties the delay at once (a 20 ms fade), frozen or not; what comes in afterwards is echoed as usual.
        const bool k = killRaw != nullptr && killRaw->load() > 0.5f; if (killCmd.exchange (false) || (k && ! wasKill)) engine.flush(); wasKill = k;
    }
    const bool songRuns = playing && songT >= 0.0;
    switch (learnCmd.exchange (0))
    {
        case 1: learner.begin (rate, work); learnHeard = false; learnDone = false; learnRuns.store (0); learning.store (true); break;
        case 2: if (learning.load()) learnDone = true; break;
        case 3: { learning.store (false); learnDone = false; const juce::SpinLock::ScopedTryLockType lk (mapLock); if (lk.isLocked()) map.n = 0; else learnCmd.store (3); break; }
        default: break;
    }
    if (learning.load() && learnHeard && ! songRuns) learnDone = true;
    if (learnDone) finishLearn();
    const bool learnNow = learning.load() && songRuns;

    // the map, when there is one and the song is running: it says where the throws are
    const juce::SpinLock::ScopedTryLockType mapHeld (mapLock);
    const bool useMap = mapHeld.isLocked() && map.n > 0 && songRuns && ! learning.load() && p.throwMode == 1;
    if (useMap) { bool ringing = false; float one = 0.0f; map.fill (&one, 1, songT, rate, p.throwGap, ringing); p.mapped = true; p.mapRinging = ringing; }
    mapActive.store (useMap);
    if (mapHeld.isLocked()) mapCount.store (map.throws (p.throwGap));
    if (p.reverse && rolling && raw.sync->load() > 0.5f)
    {   // REVERSE turns round on the host's grid: one repeat time per turn
        const double beats = recall::kDivisions[juce::jlimit (0, recall::kNumDivisions - 1, (int) raw.division->load())].beats;
        double ph = std::fmod (ppq / beats, 1.0); if (ph < 0) ph += 1.0; p.beatPhase = ph;
    }
    engine.setParams (p); timeNow.store ((float) p.timeSec);

    // the sidechain, when the host gives one: CLEAR then also makes room for that track
    const float* scL = nullptr; const float* scR = nullptr;
    if (getBusCount (true) > 1) if (auto* bus = getBus (true, 1)) if (bus->isEnabled() && bus->getNumberOfChannels() > 0)
    {
        const int first = bus->getChannelIndexInProcessBlockBuffer (0);
        if (first < buffer.getNumChannels()) { scL = buffer.getReadPointer (first); scR = bus->getNumberOfChannels() > 1 && first + 1 < buffer.getNumChannels() ? buffer.getReadPointer (first + 1) : scL; }
    }
    hasKey.store (scL != nullptr);

    float* L = buffer.getWritePointer (0); float* R = mainCh > 1 ? buffer.getWritePointer (1) : nullptr;
    float peak = 0.0f; int sp = scopePos.load();
    const int chunkMax = (int) tmpR.size();
    for (int o = 0; o < n; o += chunkMax)
    {
        const int c = juce::jmin (chunkMax, n - o);
        float* l = L + o; float* r = R ? R + o : tmpR.data();
        if (! R) std::copy (l, l + c, r);
        for (int i = 0; i < c; ++i) { const float m = 0.5f * (l[i] + r[i]); scope[sp] = m; sp = (sp + 1) & (kScope - 1); peak = juce::jmax (peak, std::abs (m)); }
        const double chunkT = songT + (double) o / rate;
        if (learnNow) { for (int i = 0; i < c; ++i) monoBuf[(size_t) i] = 0.5f * (l[i] + r[i]); learner.feed (monoBuf.data(), c, chunkT); learnHeard = true; learnRuns.store (work.n); }
        const float* gate = nullptr;
        if (useMap)
        {   // the gate for the sound that leaves the look-back in this chunk; the cut by the song's own clock
            bool ringing = false; map.fill (gateBuf.data(), c, chunkT - (double) engine.lookSamples / rate, rate, p.throwGap, ringing);
            engine.cutAt = p.throwCut ? map.cutIndex (chunkT, c, rate, p.throwGap) : -1; gate = gateBuf.data();
        }
        if (scL) { for (int i = 0; i < c; ++i) { keyL[(size_t) i] = l[i] + scL[o + i]; keyR[(size_t) i] = r[i] + scR[o + i]; } engine.process (l, r, c, keyL.data(), keyR.data(), gate); }
        else engine.process (l, r, c, nullptr, nullptr, gate);
        if (! R) for (int i = 0; i < c; ++i) l[i] = 0.5f * (l[i] + r[i]);
    }
    scopePos.store (sp); inLevel.store (juce::jmax (peak, inLevel.load() * 0.9f));
    gateNow.store (engine.meterGate.load()); clearNow.store (engine.meterClear.load());
    for (int c = mainCh; c < getTotalNumOutputChannels() && c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, n);
}

void RecallProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) { run (buffer); }

// The end of a learning pass (audio thread; nothing here allocates). If the map is being read or written elsewhere this very moment, it is tried again on the next block.
void RecallProcessor::finishLearn()
{
    const juce::SpinLock::ScopedTryLockType lk (mapLock); if (! lk.isLocked()) return;
    learner.end(); work.sortAndClean();
    map.n = work.n; std::copy (work.r, work.r + work.n, map.r);
    const double found = work.suggestGap();
    if (found > 0) { gapFound.store ((float) found); gapPending.store (true); }
    learnRuns.store (work.n); learnDone = false; learning.store (false);
}

void RecallProcessor::applyLearnResult()
{
    if (gapPending.exchange (false)) setParam ("gap", std::round (gapFound.load() * 1000.0f));
}


void RecallProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    // no latency: the input goes straight through. Outputs beyond the main pair are silenced.
    ::nd::cleanInput (buffer);
    const int mainCh = juce::jmin (2, getMainBusNumInputChannels(), buffer.getNumChannels());
    for (int c = mainCh; c < getTotalNumOutputChannels() && c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, buffer.getNumSamples());
}

void RecallProcessor::setParam (const juce::String& id, float value)
{
    if (auto* p = apvts.getParameter (id)) { p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (value)); p->endChangeGesture(); }
}

void RecallProcessor::applyPreset (int index)
{
    index = juce::jlimit (0, recall::kNumPresets - 1, index);
    for (auto* id : kPresetIds) if (auto* prm = apvts.getParameter (id)) { prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->getDefaultValue()); prm->endChangeGesture(); }
    for (const auto& pv : recall::kPresets[index].v) if (pv.id != nullptr) setParam (pv.id, pv.value);
    apvts.state.setProperty ("preset", index, nullptr); apvts.state.setProperty ("presetName", recall::kPresets[index].name, nullptr);
}

juce::String RecallProcessor::settingsToText() const
{
    juce::StringArray parts;
    for (auto* id : kPresetIds) if (auto* prm = apvts.getParameter (id)) parts.add (juce::String (id) + "=" + juce::String (prm->convertFrom0to1 (prm->getValue()), 4));
    return parts.joinIntoString (";");
}
void RecallProcessor::textToSettings (const juce::String& text)
{
    juce::StringArray parts; parts.addTokens (text, ";", "");
    for (const auto& part : parts) { const auto id = part.upToFirstOccurrenceOf ("=", false, false); if (apvts.getParameter (id) != nullptr) setParam (id, part.fromFirstOccurrenceOf ("=", false, false).getFloatValue()); }
}

juce::File RecallProcessor::userPresetDir()
{
    const auto env = juce::SystemStats::getEnvironmentVariable ("RECALL_PRESET_DIR", {});
    if (env.isNotEmpty()) return juce::File (env);
    auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
   #if JUCE_MAC
    base = base.getChildFile ("Application Support");
   #endif
    return base.getChildFile ("Noise Division").getChildFile ("RECALL").getChildFile ("Presets");
}
juce::StringArray RecallProcessor::userPresetNames()
{
    juce::StringArray names; for (const auto& f : userPresetDir().findChildFiles (juce::File::findFiles, false, "*.rcpreset")) names.add (f.getFileNameWithoutExtension());
    names.sortNatural(); return names;
}
bool RecallProcessor::saveUserPreset (const juce::String& rawName)
{
    const auto name = juce::File::createLegalFileName (rawName.trim()).toUpperCase(); if (name.isEmpty()) return false;
    const auto dir = userPresetDir(); if (! dir.isDirectory() && ! dir.createDirectory().wasOk()) return false;
    if (! dir.getChildFile (name + ".rcpreset").replaceWithText (settingsToText())) return false;
    apvts.state.setProperty ("preset", -1, nullptr); apvts.state.setProperty ("presetName", name, nullptr); return true;
}
bool RecallProcessor::loadUserPreset (const juce::String& name)
{
    const auto f = userPresetDir().getChildFile (name + ".rcpreset"); if (! f.existsAsFile()) return false;
    textToSettings (f.loadFileAsString()); apvts.state.setProperty ("preset", -1, nullptr); apvts.state.setProperty ("presetName", name, nullptr); return true;
}

void RecallProcessor::toggleAB()
{
    const int slot = abSlot(); const juce::String other = apvts.state.getProperty ("abOther", "").toString(), otherName = apvts.state.getProperty ("abOtherName", presetName()).toString();
    const int otherIndex = (int) apvts.state.getProperty ("abOtherIndex", presetIndex());
    const juce::String mine = settingsToText(), myName = presetName(); const int myIndex = presetIndex();
    if (other.isNotEmpty()) { textToSettings (other); apvts.state.setProperty ("presetName", otherName, nullptr); apvts.state.setProperty ("preset", otherIndex, nullptr); }
    apvts.state.setProperty ("abOther", mine, nullptr); apvts.state.setProperty ("abOtherName", myName, nullptr); apvts.state.setProperty ("abOtherIndex", myIndex, nullptr);
    apvts.state.setProperty ("abSlot", 1 - slot, nullptr);
}
void RecallProcessor::copyToOther()
{
    apvts.state.setProperty ("abOther", settingsToText(), nullptr); apvts.state.setProperty ("abOtherName", presetName(), nullptr); apvts.state.setProperty ("abOtherIndex", presetIndex(), nullptr);
}

void RecallProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    {   // the learned map goes with the project: three numbers a stretch of sound
        const juce::SpinLock::ScopedLockType lk (mapLock);
        if (map.n > 0) { juce::MemoryBlock mb (map.r, sizeof (recall::ThrowRun) * (size_t) map.n); state.setProperty ("throwMap", mb.toBase64Encoding(), nullptr); }
        else state.removeProperty ("throwMap", nullptr);
    }
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void RecallProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size)) if (xml->hasTagName (apvts.state.getType()))
    {
        auto tree = juce::ValueTree::fromXml (*xml);
        juce::MemoryBlock mb; const bool has = mb.fromBase64Encoding (tree.getProperty ("throwMap", "").toString());
        tree.removeProperty ("throwMap", nullptr);
        apvts.replaceState (tree);
        const juce::SpinLock::ScopedLockType lk (mapLock);
        const size_t count = has ? juce::jmin (mb.getSize() / sizeof (recall::ThrowRun), (size_t) recall::ThrowMap::kMax) : 0;
        map.n = 0;
        for (size_t i = 0; i < count; ++i)
        {   // only stretches that make sense: finite, in order, the word inside its stretch
            recall::ThrowRun r; std::memcpy (&r, juce::addBytesToPointer (mb.getData(), i * sizeof (recall::ThrowRun)), sizeof (r));
            if (std::isfinite (r.a) && std::isfinite (r.b) && std::isfinite (r.w) && r.b > r.a && r.w >= r.a && r.w <= r.b && (map.n == 0 || r.a >= map.r[map.n - 1].b)) map.r[map.n++] = r;
        }
        mapCount.store (map.throws ((double) raw.gap->load() * 0.001));
    }
}

juce::AudioProcessorEditor* RecallProcessor::createEditor() { return new RecallEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new RecallProcessor(); }
