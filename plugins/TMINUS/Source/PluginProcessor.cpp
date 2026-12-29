#include "PluginProcessor.h"
#include "PluginEditor.h"

TMinusProcessor::TMinusProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undo, "TMINUS", layout())
{
    markerTree();
    apvts.state.addListener (this);
    pushMarkers();
}

TMinusProcessor::~TMinusProcessor() { apvts.state.removeListener (this); }

juce::AudioProcessorValueTreeState::ParameterLayout TMinusProcessor::layout()
{
    using Float = juce::AudioParameterFloat; using Bool = juce::AudioParameterBool;
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<Float> (juce::ParameterID { "thrust", 1 }, "Thrust", juce::NormalisableRange<float> (0.0f, 100.0f, 0.01f), 0.0f,
                                    juce::AudioParameterFloatAttributes().withLabel ("%").withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " %"; })));
    l.add (std::make_unique<Bool> (juce::ParameterID { "peakGuard", 1 }, "Peak guard", true));
    l.add (std::make_unique<Bool> (juce::ParameterID { "lowGuard", 1 }, "Low guard", true));
    l.add (std::make_unique<Bool> (juce::ParameterID { "power", 1 }, "Power", true));
    // the stages' depths (INIT's values)
    auto pct = juce::AudioParameterFloatAttributes().withLabel ("%").withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; });
    const auto& init = tminus::kPresets[0];
    l.add (std::make_unique<Float> (juce::ParameterID { "filter", 1 }, "Filter depth", juce::NormalisableRange<float> (0, 100, 0.1f), init.filter, pct));
    // each stage's bend (FILTER's from the mission, the others their own defaults)
    for (int i = 0; i < tminus::kStages; ++i)
        l.add (std::make_unique<Float> (juce::ParameterID { tminus::curveParamOf (i), 1 }, juce::String (tminus::stageName (i)) + " curve", juce::NormalisableRange<float> ((float) tminus::kCurveMin, (float) tminus::kCurveMax, 0.01f),
                                        i == 0 ? init.filterCurve : (float) tminus::defaultCurve (i),
                                        juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return std::abs (v) < 0.05f ? juce::String ("even") : (v > 0 ? "later " : "earlier ") + juce::String (std::abs (v), 1); })));
    l.add (std::make_unique<Float> (juce::ParameterID { "dryFade", 1 }, "Dry fade depth", juce::NormalisableRange<float> (0, 100, 0.1f), init.dryFade, pct));
    l.add (std::make_unique<Float> (juce::ParameterID { "dim", 1 }, "Dim depth", juce::NormalisableRange<float> (0, 100, 0.1f), init.dim, pct));
    l.add (std::make_unique<Float> (juce::ParameterID { "phaser", 1 }, "Phaser depth", juce::NormalisableRange<float> (0, 100, 0.1f), init.phaser, pct));
    l.add (std::make_unique<Float> (juce::ParameterID { "flanger", 1 }, "Flanger depth", juce::NormalisableRange<float> (0, 100, 0.1f), init.flanger, pct));
    l.add (std::make_unique<Float> (juce::ParameterID { "noisePan", 1 }, "Riser noise pan", juce::NormalisableRange<float> (0, 100, 0.1f), init.noisePan, pct));
    l.add (std::make_unique<Float> (juce::ParameterID { "noiseFilter", 1 }, "Riser follows filter", juce::NormalisableRange<float> (0, 100, 0.1f), init.noiseFilter, pct));
    l.add (std::make_unique<Float> (juce::ParameterID { "riseStart", 1 }, "Riser starts at", juce::NormalisableRange<float> (0, 90, 0.1f), init.riseStart, pct));
    l.add (std::make_unique<Float> (juce::ParameterID { "echo", 1 }, "Echo level", juce::NormalisableRange<float> (0, 100, 0.1f), init.echo, pct));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "echoTime", 1 }, "Echo time", juce::StringArray { "Off", "1/16", "1/8", "3/16", "1/4" }, init.echoTime));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "slope", 1 }, "Filter slope", juce::StringArray { "6 dB/oct", "12 dB/oct", "18 dB/oct", "24 dB/oct", "36 dB/oct", "48 dB/oct" }, init.slope));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "toneWave", 1 }, "Riser tone wave", juce::StringArray { "Sine", "Saw" }, init.toneWave));
    l.add (std::make_unique<Float> (juce::ParameterID { "detune", 1 }, "Riser tone detune", juce::NormalisableRange<float> (0, 100, 0.1f), init.detune, pct));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "roll", 1 }, "Roll up to", juce::StringArray { "Off", "1/4", "1/8", "1/16", "1/32" }, init.roll));
    l.add (std::make_unique<Float> (juce::ParameterID { "pitch", 1 }, "Riser pitch at the top", juce::NormalisableRange<float> (0, 60, 0.1f), init.pitch,
                                    juce::AudioParameterFloatAttributes().withLabel ("st").withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " st"; })));
    l.add (std::make_unique<Float> (juce::ParameterID { "space", 1 }, "Space depth", juce::NormalisableRange<float> (0, 100, 0.1f), init.space, pct));
    l.add (std::make_unique<Float> (juce::ParameterID { "width", 1 }, "Width depth (below 0: towards mono)", juce::NormalisableRange<float> (-100, 100, 0.1f), init.width, pct));
    l.add (std::make_unique<Float> (juce::ParameterID { "grit", 1 }, "Grit depth", juce::NormalisableRange<float> (0, 100, 0.1f), init.grit, pct));
    l.add (std::make_unique<Float> (juce::ParameterID { "rise", 1 }, "Rise layer", juce::NormalisableRange<float> (0, 100, 0.1f), init.rise, pct));
    l.add (std::make_unique<Float> (juce::ParameterID { "noise", 1 }, "Riser noise", juce::NormalisableRange<float> (0, 100, 0.1f), init.noise, pct));
    l.add (std::make_unique<Float> (juce::ParameterID { "tone", 1 }, "Riser tone", juce::NormalisableRange<float> (0, 100, 0.1f), init.tone, pct));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "key", 1 }, "Rise key",
                                                         juce::StringArray { "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" }, 3));
    return l;
}

bool TMinusProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return out == l.getMainInputChannelSet();
}

void TMinusProcessor::prepareToPlay (double sr, int)
{
    rate = sr > 0 ? sr : 48000.0;
    bypass.prepare (rate, juce::jmax (1, getMainBusNumInputChannels()), 0.25);
    clickPos = -1;
    engine.prepare (rate, 512);
    engine.setSettings (settings());
    markNew.store (true);
}

void TMinusProcessor::readPosition()
{
    auto* ph = getPlayHead();
    if (ph == nullptr) { hasPos.store (false); return; }
    const auto pos = ph->getPosition();
    if (! pos.hasValue()) { hasPos.store (false); return; }
    const auto ppq = pos->getPpqPosition();
    if (! ppq.hasValue()) { hasPos.store (false); return; }
    ppqNow.store (*ppq);
    if (auto bpm = pos->getBpm(); bpm.hasValue() && *bpm > 1.0) bpmNow.store (*bpm);
    const auto sig = pos->getTimeSignature().orFallback (juce::AudioPlayHead::TimeSignature {});
    sigNum.store (juce::jlimit (1, 32, sig.numerator)); sigDen.store (juce::jlimit (1, 32, sig.denominator));
    if (auto b = pos->getPpqPositionOfLastBarStart(); b.hasValue()) barStart.store (*b);
    playing.store (pos->getIsPlaying());
    hasPos.store (true);
}

tminus::Position TMinusProcessor::position() const
{
    tminus::Position p;
    p.has = hasPos.load(); p.playing = playing.load(); p.ppq = ppqNow.load(); p.bpm = bpmNow.load(); p.barStartPpq = barStart.load();
    p.num = sigNum.load(); p.den = sigDen.load();
    return p;
}

void TMinusProcessor::renderClick (juce::AudioBuffer<float>& buffer, int channels)
{
    if (clickWanted.exchange (false)) clickPos = 0;
    if (clickPos < 0) return;
    const int len = (int) (0.1 * rate), snap = (int) (0.012 * rate), n = buffer.getNumSamples();
    const double k = juce::MathConstants<double>::twoPi / rate;
    for (int i = 0; i < n && clickPos < len; ++i, ++clickPos)
    {
        const double t = clickPos / rate;
        double v = 0.45 * std::exp (-t / 0.025) * std::sin (k * rate * (55.0 * t + (150.0 - 55.0) * 0.02 * (1.0 - std::exp (-t / 0.02))));      // a thump falling from 150 to 55 Hz
        if (clickPos < snap) { const double e = 1.0 - (double) clickPos / snap; v += 0.35 * e * e * e * (clickRand.nextFloat() * 2.0 - 1.0); }  // the snap
        const float s = (float) (0.1 * v);       // about -20 dBFS at its peak
        for (int c = 0; c < channels; ++c) buffer.addSample (c, i, s);
    }
    if (clickPos >= len) clickPos = -1;
}

void TMinusProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    ::nd::cleanInput (buffer);
    readPosition();
    bypass.bypass (buffer, getMainBusNumInputChannels(), getTotalNumOutputChannels(), 0);
    wasBypassed = true;      // (the tails left from before are dropped when the plugin comes back)
}

void TMinusProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    ::nd::cleanInput (buffer);
    bypass.push (buffer, getMainBusNumInputChannels());
    readPosition();
    const int ins = getMainBusNumInputChannels(), outs = getTotalNumOutputChannels();
    for (int c = ins; c < outs; ++c) buffer.clear (c, 0, buffer.getNumSamples());
    // the markers, when they have changed (never waits for the window)
    if (markNew.load())
    {
        const juce::SpinLock::ScopedTryLockType l (markLock);
        if (l.isLocked()) { markAudio = markShared; markAudioN = markSharedN; markNew.store (false); engine.setMarkers (markAudio.data(), markAudioN); }
    }
    tminus::Transport tp; const auto pos = position();
    tp.has = pos.has; tp.playing = pos.playing; tp.ppq = pos.ppq; tp.bpm = pos.bpm; tp.num = pos.num; tp.den = pos.den;
    // the mode: the marker just passed (for its zero), else the next one, else the last
    int mode = tminus::Build;
    {
        int nxt = -1, passed = -1;
        for (int i = 0; i < markAudioN; ++i) { if (markAudio[(size_t) i].ppq > pos.ppq + 1e-6) { nxt = i; break; } passed = i; }
        if (passed >= 0 && pos.has && (pos.ppq - markAudio[(size_t) passed].ppq) * pos.secondsPerQuarter() < tminus::kZeroSeconds) mode = markAudio[(size_t) passed].mode;
        else if (nxt >= 0) mode = markAudio[(size_t) nxt].mode;
        else if (markAudioN > 0) mode = markAudio[(size_t) (markAudioN - 1)].mode;
    }
    modeNow.store (mode);
    if (wasBypassed) { engine.reset(); wasBypassed = false; }      // back from bypass: no old echoes, rolls or guard state
    engine.setSettings (settings());
    const int ch = juce::jmin (ins, buffer.getNumChannels()), n = buffer.getNumSamples();
    // the DAW stopped: a 10 ms fade, then silence, and every tail dropped (no reverb, echo or riser rings on, and nothing
    // old comes back when it plays again). Without a playhead (some hosts) it never goes quiet.
    const bool stopped = pos.has && ! pos.playing;
    if (stopped && stopGain <= 0.0f)
    {   if (! stoppedClean) { engine.reset(); stoppedClean = true; }
        buffer.clear(); guardNow.store (0.0f);
        renderClick (buffer, juce::jmin (outs, buffer.getNumChannels()));     // (the window's own click when a marker is set)
        return; }
    stoppedClean = false;
    if (! stopped) stopGain = 1.0f;
    if (ch > 0) engine.process (buffer.getWritePointer (0), ch > 1 ? buffer.getWritePointer (1) : nullptr, n, param ("thrust") / 100.0, mode, tp);
    if (stopped)
    {   const float step = 1.0f / (float) juce::jmax (1.0, 0.010 * rate);
        for (int i = 0; i < n; ++i) { stopGain = juce::jmax (0.0f, stopGain - step); for (int c = 0; c < buffer.getNumChannels(); ++c) buffer.setSample (c, i, buffer.getSample (c, i) * stopGain); } }
    guardNow.store (engine.guardDb());
    renderClick (buffer, juce::jmin (outs, buffer.getNumChannels()));
}

tminus::Settings TMinusProcessor::settings() const
{
    tminus::Settings s;
    s.filter = param ("filter") / 100.0f; for (int i = 0; i < tminus::kStages; ++i) s.curve[i] = param (tminus::curveParamOf (i)); s.dryFade = param ("dryFade") / 100.0f; s.dim = param ("dim") / 100.0f; s.phaser = param ("phaser") / 100.0f; s.flanger = param ("flanger") / 100.0f; s.toneWave = juce::roundToInt (param ("toneWave")); { static const int db[] = { 6, 12, 18, 24, 36, 48 }; s.slope = db[juce::jlimit (0, 5, juce::roundToInt (param ("slope")))]; } s.detune = param ("detune") / 100.0f; s.noisePan = param ("noisePan") / 100.0f; s.noiseFilter = param ("noiseFilter") / 100.0f; s.riseStart = param ("riseStart") / 100.0f; s.echo = param ("echo") / 100.0f; s.echoTime = juce::roundToInt (param ("echoTime")); s.rollMax = juce::roundToInt (param ("roll")); s.pitch = param ("pitch") / 60.0f;
    s.space = param ("space") / 100.0f; s.width = param ("width") / 100.0f; s.grit = param ("grit") / 100.0f;
    s.rise = param ("rise") / 100.0f; s.noise = param ("noise") / 100.0f; s.tone = param ("tone") / 100.0f; s.key = juce::roundToInt (param ("key"));
    s.peakGuard = param ("peakGuard") > 0.5f; s.lowGuard = param ("lowGuard") > 0.5f; s.power = param ("power") > 0.5f;
    return s;
}

void TMinusProcessor::pushMarkers()
{
    const auto ms = markers();
    const juce::SpinLock::ScopedLockType l (markLock);
    markSharedN = (int) ms.size(); for (int i = 0; i < markSharedN; ++i) markShared[(size_t) i] = ms[(size_t) i];
    markNew.store (true);
}

void TMinusProcessor::setParam (const juce::String& id, float v)
{
    if (auto* p = apvts.getParameter (id)) { p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (v)); p->endChangeGesture(); }
}

void TMinusProcessor::applyPreset (int index)
{
    index = juce::jlimit (0, tminus::kNumPresets - 1, index);
    const auto& p = tminus::kPresets[index];
    undo.beginNewTransaction ("Mission");
    setParam ("filter", p.filter); setParam ("roll", (float) p.roll); setParam ("pitch", p.pitch); setParam ("space", p.space);
    setParam ("width", p.width); setParam ("grit", p.grit); setParam ("rise", p.rise); setParam ("noise", p.noise); setParam ("tone", p.tone);
    setParam ("filterCurve", p.filterCurve); for (int i = 1; i < tminus::kStages; ++i) setParam (tminus::curveParamOf (i), (float) tminus::defaultCurve (i)); setParam ("dryFade", p.dryFade); setParam ("dim", p.dim); setParam ("phaser", p.phaser); setParam ("flanger", p.flanger); setParam ("toneWave", (float) p.toneWave); setParam ("slope", (float) p.slope); setParam ("detune", p.detune); setParam ("noisePan", p.noisePan); setParam ("noiseFilter", p.noiseFilter); setParam ("riseStart", p.riseStart); setParam ("echo", p.echo); setParam ("echoTime", (float) p.echoTime);
    apvts.state.setProperty ("preset", index, nullptr); apvts.state.setProperty ("userPreset", "", nullptr);
}

// A / B: the sound settings (not the markers, not THRUST)
juce::ValueTree TMinusProcessor::snapshot() const
{
    juce::ValueTree t ("SLOT");
    for (auto id : { "filter", "filterCurve", "rollCurve", "pitchCurve", "spaceCurve", "widthCurve", "gritCurve", "riseCurve", "dryCurve", "dimCurve", "phaserCurve", "flangerCurve", "dim", "phaser", "flanger", "slope", "toneWave", "detune", "roll", "pitch", "space", "width", "grit", "rise", "noise", "tone", "dryFade", "noisePan", "noiseFilter", "riseStart", "echo", "echoTime", "key", "peakGuard", "lowGuard" })
        t.setProperty (id, param (id), nullptr);
    t.setProperty ("preset", presetIndex(), nullptr); t.setProperty ("userPreset", userPresetName(), nullptr);
    return t;
}

juce::File TMinusProcessor::userFolder() { return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Noise Division").getChildFile ("T-MINUS").getChildFile ("Presets"); }
juce::StringArray TMinusProcessor::userPresets() const
{
    juce::StringArray a; for (auto& f : userFolder().findChildFiles (juce::File::findFiles, false, "*.tminus")) a.add (f.getFileNameWithoutExtension()); a.sortNatural(); return a;
}
bool TMinusProcessor::saveUser (const juce::String& name)
{
    const auto clean = juce::File::createLegalFileName (name.trim()).toUpperCase(); if (clean.isEmpty()) return false;
    const auto dir = userFolder(); if (! dir.createDirectory()) return false;
    apvts.state.setProperty ("userPreset", clean, nullptr); apvts.state.setProperty ("preset", -1, nullptr);
    auto t = snapshot(); t.removeProperty ("preset", nullptr); t.removeProperty ("userPreset", nullptr);
    auto u = apvts.state.getChildWithName ("USER"); if (u.isValid()) apvts.state.removeChild (u, nullptr);
    { juce::ValueTree k ("USER"); k.copyPropertiesFrom (t, nullptr); k.setProperty ("name", clean, nullptr); apvts.state.appendChild (k, nullptr); }
    if (auto xml = t.createXml()) return xml->writeTo (dir.getChildFile (clean + ".tminus"));
    return false;
}
bool TMinusProcessor::loadUser (const juce::String& name)
{
    const auto f = userFolder().getChildFile (juce::File::createLegalFileName (name) + ".tminus"); if (! f.existsAsFile()) return false;
    auto xml = juce::parseXML (f); if (xml == nullptr || ! xml->hasTagName ("SLOT")) return false;
    auto t = juce::ValueTree::fromXml (*xml); t.removeProperty ("preset", nullptr); t.removeProperty ("userPreset", nullptr);
    undo.beginNewTransaction ("Preset");
    restore (t);
    apvts.state.setProperty ("preset", -1, nullptr); apvts.state.setProperty ("userPreset", name, nullptr);
    auto u = apvts.state.getChildWithName ("USER"); if (u.isValid()) apvts.state.removeChild (u, nullptr);
    { juce::ValueTree k ("USER"); k.copyPropertiesFrom (t, nullptr); k.setProperty ("name", name, nullptr); apvts.state.appendChild (k, nullptr); }   // (what double-click goes back to)
    return true;
}
bool TMinusProcessor::deleteUser (const juce::String& name)
{
    const auto f = userFolder().getChildFile (juce::File::createLegalFileName (name) + ".tminus");
    return f.existsAsFile() && (f.moveToTrash() || f.deleteFile());      // (to the bin where there is one)
}
float TMinusProcessor::missionValue (const juce::String& id) const
{
    if (userPresetName().isNotEmpty()) { auto u = apvts.state.getChildWithName ("USER"); if (u.isValid() && u.hasProperty (id)) return (float) u.getProperty (id); }
    const auto& p = tminus::kPresets[juce::jlimit (0, tminus::kNumPresets - 1, presetIndex())];
    if (id == "filter") return p.filter; if (id == "filterCurve") return p.filterCurve; if (id == "roll") return (float) p.roll; if (id == "pitch") return p.pitch;
    if (id == "space") return p.space; if (id == "width") return p.width; if (id == "grit") return p.grit; if (id == "rise") return p.rise; if (id == "noise") return p.noise;
    if (id == "tone") return p.tone; if (id == "dryFade") return p.dryFade; if (id == "dim") return p.dim; if (id == "phaser") return p.phaser; if (id == "flanger") return p.flanger; if (id == "toneWave") return (float) p.toneWave; if (id == "slope") return (float) p.slope; if (id == "detune") return p.detune; if (id == "noisePan") return p.noisePan; if (id == "noiseFilter") return p.noiseFilter; if (id == "riseStart") return p.riseStart;
    if (id == "echo") return p.echo; if (id == "echoTime") return (float) p.echoTime;
    for (int i = 1; i < tminus::kStages; ++i) if (id == tminus::curveParamOf (i)) return (float) tminus::defaultCurve (i);
    if (auto* prm = apvts.getParameter (id)) return prm->convertFrom0to1 (prm->getDefaultValue());
    return 0;
}

void TMinusProcessor::restore (const juce::ValueTree& t)
{
    for (int i = 0; i < t.getNumProperties(); ++i)
    {
        const auto id = t.getPropertyName (i).toString();
        if (id == "preset" || id == "userPreset") apvts.state.setProperty (id, t.getProperty (id), nullptr);
        else if (apvts.getParameter (id) != nullptr) setParam (id, (float) t.getProperty (id));
    }
}

void TMinusProcessor::switchAB()
{
    auto other = apvts.state.getChildWithName ("SLOT").createCopy();
    auto now = snapshot();
    apvts.state.removeChild (apvts.state.getChildWithName ("SLOT"), nullptr);
    apvts.state.appendChild (now, nullptr);
    if (other.isValid()) restore (other);
    apvts.state.setProperty ("abB", ! isB(), nullptr);
}

// ---- markers
std::vector<tminus::Marker> TMinusProcessor::markers() const
{
    std::vector<tminus::Marker> v;
    const auto t = apvts.state.getChildWithName ("MARKERS");
    for (int i = 0; i < t.getNumChildren() && (int) v.size() < tminus::kMaxMarkers; ++i)
    {
        const auto c = t.getChild (i);
        v.push_back ({ (double) c.getProperty ("ppq", 0.0), juce::jlimit (0, 2, (int) c.getProperty ("mode", 0)),
                       juce::jlimit (0, 2, (int) c.getProperty ("hold", 0)), juce::jlimit (0, 2, (int) c.getProperty ("zero", 0)) });
    }
    std::sort (v.begin(), v.end(), [] (const tminus::Marker& a, const tminus::Marker& b) { return a.ppq < b.ppq; });
    return v;
}

TMinusProcessor::SetResult TMinusProcessor::setDropAtCursor (bool snapToBar, double* where)
{
    const auto p = position();
    if (! p.has) return SetResult::NoPosition;
    const double q = snapToBar ? p.snapToBar (p.ppq) : std::max (0.0, p.ppq);
    if (where != nullptr) *where = q;
    const auto ms = markers();
    for (auto& m : ms) if (std::abs (m.ppq - q) < 1e-3) return SetResult::Taken;
    if ((int) ms.size() >= tminus::kMaxMarkers) return SetResult::Full;
    undo.beginNewTransaction ("Set drop");
    auto t = markerTree();
    juce::ValueTree m ("MARKER");
    m.setProperty ("ppq", q, nullptr); m.setProperty ("mode", 0, nullptr); m.setProperty ("hold", 0, nullptr); m.setProperty ("zero", 0, nullptr);
    int at = 0; while (at < t.getNumChildren() && (double) t.getChild (at).getProperty ("ppq", 0.0) < q) ++at;   // kept in song order
    t.addChild (m, at, &undo);
    setOpenMarker (at);
    return SetResult::Added;
}

void TMinusProcessor::removeMarker (int index)
{
    auto t = markerTree();
    if (index < 0 || index >= t.getNumChildren()) return;
    undo.beginNewTransaction ("Remove drop");
    t.removeChild (index, &undo);
    setOpenMarker (juce::jlimit (0, juce::jmax (0, t.getNumChildren() - 1), index));
}

void TMinusProcessor::setMarkerField (int index, const juce::Identifier& field, int value)
{
    auto t = markerTree();
    if (index < 0 || index >= t.getNumChildren()) return;
    undo.beginNewTransaction ("Drop setting");
    t.getChild (index).setProperty (field, value, &undo);
}

// ---- state
void TMinusProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void TMinusProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto t = juce::ValueTree::fromXml (*xml);
            // a damaged or hand-made state: only well-formed markers, in song order, at most kMaxMarkers
            auto ms = t.getChildWithName ("MARKERS");
            if (ms.isValid())
            {
                for (int i = ms.getNumChildren() - 1; i >= 0; --i)
                {
                    const auto c = ms.getChild (i); const double q = (double) c.getProperty ("ppq", -1.0);
                    if (! c.hasType ("MARKER") || ! std::isfinite (q) || q < 0 || q > 1.0e7) ms.removeChild (i, nullptr);
                }
                while (ms.getNumChildren() > tminus::kMaxMarkers) ms.removeChild (ms.getNumChildren() - 1, nullptr);
                ms.sort (*this, nullptr, true);
            }
            apvts.replaceState (t);
            markerTree();
            pushMarkers();
            undo.clearUndoHistory();
        }
}

int TMinusProcessor::compareElements (const juce::ValueTree& a, const juce::ValueTree& b)
{
    const double x = a.getProperty ("ppq", 0.0), y = b.getProperty ("ppq", 0.0);
    return x < y ? -1 : (x > y ? 1 : 0);
}

juce::AudioProcessorEditor* TMinusProcessor::createEditor() { return new TMinusEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TMinusProcessor(); }
