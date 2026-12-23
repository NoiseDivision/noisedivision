#include "PluginProcessor.h"
#include "PluginEditor.h"

WaverProcessor::WaverProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undo, "WAVER", layout())
{
}

juce::AudioProcessorValueTreeState::ParameterLayout WaverProcessor::layout()
{
    using Float = juce::AudioParameterFloat; using Bool = juce::AudioParameterBool; using Choice = juce::AudioParameterChoice; using Int = juce::AudioParameterInt;
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    auto unit = [] (const char* u, int decimals) { return juce::AudioParameterFloatAttributes().withLabel (u).withStringFromValueFunction ([u, decimals] (float v, int) { return juce::String (v, decimals) + " " + u; }); };
    auto range = [] (float a, float b, float step, float centre = -1) { juce::NormalisableRange<float> r (a, b, step); if (centre > 0) r.setSkewForCentre (centre); return r; };
    auto add = [&] (const char* id, const char* name, juce::NormalisableRange<float> r, float def, juce::AudioParameterFloatAttributes a) { l.add (std::make_unique<Float> (juce::ParameterID { id, 1 }, name, r, def, a)); };
    auto pct = unit ("%", 0);

    l.add (std::make_unique<Choice> (juce::ParameterID { "type", 1 }, "Effect", juce::StringArray { "Chorus", "Hyper / Dimension", "Flanger", "Phaser", "Trem / Pan" }, 0));
    l.add (std::make_unique<Choice> (juce::ParameterID { "chStyle", 1 }, "Chorus style", juce::StringArray { "Ensemble", "Tape", "Analog", "Clean" }, 0));
    l.add (std::make_unique<Choice> (juce::ParameterID { "flStyle", 1 }, "Flanger style", juce::StringArray { "Tape", "Jet", "Through-zero", "Clean" }, 1));
    l.add (std::make_unique<Choice> (juce::ParameterID { "phStyle", 1 }, "Phaser style", juce::StringArray { "Vintage", "Smooth", "Deep", "Spiral" }, 0));
    // the LFO
    l.add (std::make_unique<Bool> (juce::ParameterID { "sync", 1 }, "Rate follows the song", true));
    { juce::StringArray d; for (int i = 0; i < waver::kDivs; ++i) d.add (waver::divName (i)); l.add (std::make_unique<Choice> (juce::ParameterID { "div", 1 }, "Rate (song)", d, 3)); }
    add ("rateHz", "Rate (Hz)", range (0.02f, 20.0f, 0.001f, 1.0f), 0.5f, unit ("Hz", 2));
    l.add (std::make_unique<Choice> (juce::ParameterID { "lfoShape", 1 }, "LFO shape", juce::StringArray { "Sine", "Triangle", "Random", "Smooth random" }, 0));
    add ("lfoStart", "LFO start", range (0, 360, 1), 0, unit ("deg", 0));
    // the four main controls
    add ("depth", "Depth", range (0, 100, 0.1f), 42, pct);
    add ("width", "Width", range (0, 100, 0.1f), 80, pct);
    add ("mix", "Mix", range (0, 100, 0.1f), 35, pct);
    // CHORUS
    l.add (std::make_unique<Int> (juce::ParameterID { "voices", 1 }, "Chorus voices", 1, 8, 4));
    add ("delay", "Chorus delay", range (1, 30, 0.01f), 12, unit ("ms", 1));
    add ("spread", "Chorus spread", range (0, 20, 0.01f), 6, unit ("ms", 1));
    add ("chFeedback", "Chorus feedback", range (0, 90, 0.1f), 0, pct);
    add ("toneHz", "Tone", range (200, 20000, 1, 3000), 12000, unit ("Hz", 0));
    l.add (std::make_unique<Choice> (juce::ParameterID { "toneMode", 1 }, "Tone filter", juce::StringArray { "LPF", "HPF" }, 0));
    // HYPER / DIMENSION
    l.add (std::make_unique<Bool> (juce::ParameterID { "hyperOn", 1 }, "Hyper", true));
    l.add (std::make_unique<Bool> (juce::ParameterID { "dimOn", 1 }, "Dimension", true));
    l.add (std::make_unique<Int> (juce::ParameterID { "unison", 1 }, "Unison", 1, 7, 7));
    add ("hyperMix", "Hyper mix", range (0, 100, 0.1f), 60, pct);
    add ("size", "Dimension size", range (0, 100, 0.1f), 55, pct);
    add ("dimMix", "Dimension mix", range (0, 100, 0.1f), 40, pct);
    add ("hyperWidth", "Hyper width", range (0, 100, 0.1f), 80, pct);
    // FLANGER
    add ("flDelay", "Flanger delay", range (0.1f, 10, 0.01f, 2), 2, unit ("ms", 2));
    add ("flFeedback", "Flanger feedback", range (-95, 95, 0.1f), 70, pct);
    l.add (std::make_unique<Bool> (juce::ParameterID { "flInvert", 1 }, "Flanger polarity inverted", false));
    // PHASER
    add ("phFreq", "Phaser frequency", range (40, 8000, 1, 800), 800, unit ("Hz", 0));
    add ("phFeedback", "Phaser feedback", range (0, 95, 0.1f), 40, pct);
    l.add (std::make_unique<Choice> (juce::ParameterID { "stages", 1 }, "Phaser stages", juce::StringArray { "2", "4", "6", "8", "10", "12" }, 2));
    add ("stageSpread", "Phaser stage spread", range (0, 100, 0.1f), 0, pct);
    // TREM / PAN
    l.add (std::make_unique<Choice> (juce::ParameterID { "tremMode", 1 }, "Trem / pan mode", juce::StringArray { "Tremolo", "Auto-pan", "Both" }, 1));
    l.add (std::make_unique<Choice> (juce::ParameterID { "tremShape", 1 }, "Trem / pan shape", juce::StringArray { "Sine", "Triangle", "Square", "Saw" }, 0));
    add ("smooth", "Trem / pan smooth", range (0, 100, 0.1f), 30, pct);
    // the guards
    l.add (std::make_unique<Bool> (juce::ParameterID { "lowGuard", 1 }, "Low guard", true));
    add ("lowHz", "Low guard frequency", range (40, 400, 1, 150), 150, unit ("Hz", 0));
    l.add (std::make_unique<Bool> (juce::ParameterID { "monoGuard", 1 }, "Mono guard", true));
    add ("monoLimit", "Mono guard limit", range (0.5f, 6, 0.1f), 1.5f, unit ("dB", 1));
    l.add (std::make_unique<Bool> (juce::ParameterID { "peakGuard", 1 }, "Peak guard", true));
    l.add (std::make_unique<Bool> (juce::ParameterID { "duck", 1 }, "Duck on hits", false));
    add ("duckAmount", "Duck amount", range (0, 100, 0.1f), 50, pct);
    add ("duckReturn", "Duck return", range (20, 500, 1, 100), 80, unit ("ms", 0));
    return l;
}

const juce::StringArray& WaverProcessor::soundIds()
{
    static const juce::StringArray ids { "type", "chStyle", "flStyle", "phStyle", "sync", "div", "rateHz", "lfoShape", "lfoStart", "depth", "width", "mix", "voices", "delay", "spread", "chFeedback", "toneHz", "toneMode",
        "hyperOn", "dimOn", "unison", "hyperMix", "size", "dimMix", "hyperWidth", "flDelay", "flFeedback", "flInvert", "phFreq", "phFeedback", "stages", "stageSpread", "tremMode", "tremShape", "smooth",
        "lowGuard", "lowHz", "monoGuard", "monoLimit", "peakGuard", "duck", "duckAmount", "duckReturn" };
    return ids;
}

bool WaverProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return out == l.getMainInputChannelSet();
}

void WaverProcessor::prepareToPlay (double sr, int block)
{
    rate = sr > 0 ? sr : 48000.0;
    bypass.prepare (rate, juce::jmax (1, getMainBusNumInputChannels()), 0.25);
    engine.prepare (rate, block);
    engine.setSettings (settings());
}

waver::Settings WaverProcessor::settings() const
{
    waver::Settings s;
    s.type = juce::jlimit (0, waver::kTypes - 1, juce::roundToInt (param ("type"))); s.style = juce::jlimit (0, 3, juce::roundToInt (param (s.type == waver::Flanger ? "flStyle" : s.type == waver::Phaser ? "phStyle" : "chStyle")));
    s.sync = param ("sync") > 0.5f; s.div = juce::roundToInt (param ("div")); s.rateHz = param ("rateHz"); s.lfoShape = juce::roundToInt (param ("lfoShape")); s.lfoStart = param ("lfoStart") / 360.0;
    s.depth = param ("depth") * 0.01; s.width = param ("width") * 0.01; s.mix = param ("mix") * 0.01;
    s.voices = juce::roundToInt (param ("voices")); s.delayMs = param ("delay"); s.spreadMs = param ("spread"); s.chFeedback = param ("chFeedback") * 0.01; s.toneHz = param ("toneHz"); s.toneMode = juce::roundToInt (param ("toneMode"));
    s.hyperOn = param ("hyperOn") > 0.5f; s.dimOn = param ("dimOn") > 0.5f; s.unison = juce::roundToInt (param ("unison")); s.hyperMix = param ("hyperMix") * 0.01; s.size = param ("size") * 0.01; s.dimMix = param ("dimMix") * 0.01; s.hyperWidth = param ("hyperWidth") * 0.01;
    s.flDelayMs = param ("flDelay"); s.flFeedback = param ("flFeedback") * 0.01; s.flInvert = param ("flInvert") > 0.5f;
    s.phFreq = param ("phFreq"); s.phFeedback = param ("phFeedback") * 0.01; s.stages = 2 * (juce::roundToInt (param ("stages")) + 1); s.stageSpread = param ("stageSpread") * 0.01;
    s.tremMode = juce::roundToInt (param ("tremMode")); s.tremShape = juce::roundToInt (param ("tremShape")); s.smooth = param ("smooth") * 0.01;
    s.lowGuard = param ("lowGuard") > 0.5f; s.lowHz = param ("lowHz"); s.monoGuard = param ("monoGuard") > 0.5f; s.monoLimitDb = param ("monoLimit"); s.peakGuard = param ("peakGuard") > 0.5f;
    s.duck = param ("duck") > 0.5f; s.duckAmount = param ("duckAmount") * 0.01; s.duckReturnMs = param ("duckReturn");
    return s;
}

void WaverProcessor::readPosition (waver::Transport& tp)
{
    tp = waver::Transport {};
    if (auto* ph = getPlayHead())
        if (const auto pos = ph->getPosition(); pos.hasValue())
        {
            if (auto bpm = pos->getBpm(); bpm.hasValue() && *bpm > 1.0) tp.bpm = *bpm;
            tp.playing = pos->getIsPlaying();
            if (auto ppq = pos->getPpqPosition(); ppq.hasValue() && std::isfinite (*ppq)) { tp.ppq = *ppq; tp.has = true; }
        }
    playing.store (tp.playing); ppqNow.store (tp.ppq); bpmNow.store (tp.bpm);
}

void WaverProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    ::nd::cleanInput (buffer);
    bypass.bypass (buffer, getMainBusNumInputChannels(), getTotalNumOutputChannels(), 0);
    wasBypassed = true;      // (what rang before is dropped when the plugin comes back)
}

void WaverProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    ::nd::cleanInput (buffer);
    bypass.push (buffer, getMainBusNumInputChannels());
    const int ins = getMainBusNumInputChannels(), outs = getTotalNumOutputChannels();
    for (int c = ins; c < outs; ++c) buffer.clear (c, 0, buffer.getNumSamples());
    waver::Transport tp; readPosition (tp);
    if (wasBypassed) { engine.reset(); wasBypassed = false; }
    engine.setSettings (settings());
    const int ch = juce::jmin (ins, buffer.getNumChannels());
    if (ch > 0) engine.process (buffer.getWritePointer (0), ch > 1 ? buffer.getWritePointer (1) : nullptr, buffer.getNumSamples(), tp);
}

void WaverProcessor::setParam (const juce::String& id, float v)
{
    if (auto* p = apvts.getParameter (id)) { p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (v)); p->endChangeGesture(); }
}

static bool isGuard (const juce::String& id) { return id == "lowGuard" || id == "lowHz" || id == "monoGuard" || id == "monoLimit" || id == "peakGuard" || id == "duck" || id == "duckAmount" || id == "duckReturn"; }

float WaverProcessor::presetValue (const juce::String& id) const
{
    if (userPresetName().isNotEmpty()) { auto u = apvts.state.getChildWithName ("USER"); if (u.isValid() && u.hasProperty (id)) return (float) u.getProperty (id); }
    const auto& p = waver::kPresets[juce::jlimit (0, waver::kNumPresets - 1, presetIndex())];
    for (auto& kv : p.set) if (id == kv.first) return kv.second;
    if (auto* prm = apvts.getParameter (id)) return prm->convertFrom0to1 (prm->getDefaultValue());
    return 0;
}

void WaverProcessor::applyPreset (int index)
{
    index = juce::jlimit (0, waver::kNumPresets - 1, index);
    undo.beginNewTransaction ("Preset");
    apvts.state.setProperty ("preset", index, nullptr); apvts.state.setProperty ("userPreset", "", nullptr);
    for (auto& id : soundIds())
        if (! isGuard (id)) setParam (id, presetValue (id));
    for (auto& kv : waver::kPresets[index].set) if (isGuard (kv.first)) setParam (kv.first, kv.second);
}

// A / B and user presets: the sound settings
juce::ValueTree WaverProcessor::snapshot() const
{
    juce::ValueTree t ("SLOT");
    for (auto& id : soundIds()) t.setProperty (id, param (id), nullptr);
    t.setProperty ("preset", presetIndex(), nullptr); t.setProperty ("userPreset", userPresetName(), nullptr);
    return t;
}
void WaverProcessor::restore (const juce::ValueTree& t)
{
    for (int i = 0; i < t.getNumProperties(); ++i)
    {
        const auto id = t.getPropertyName (i).toString();
        if (id == "preset" || id == "userPreset") apvts.state.setProperty (id, t.getProperty (id), nullptr);
        else if (apvts.getParameter (id) != nullptr) { const float v = (float) t.getProperty (id); if (std::isfinite (v)) setParam (id, v); }
    }
}
void WaverProcessor::switchAB()
{
    auto other = apvts.state.getChildWithName ("SLOT").createCopy();
    auto now = snapshot();
    apvts.state.removeChild (apvts.state.getChildWithName ("SLOT"), nullptr);
    apvts.state.appendChild (now, nullptr);
    if (other.isValid()) restore (other);
    apvts.state.setProperty ("abB", ! isB(), nullptr);
}

juce::File WaverProcessor::userFolder() { return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Noise Division").getChildFile ("WAVER").getChildFile ("Presets"); }
juce::StringArray WaverProcessor::userPresets() const
{
    juce::StringArray a; for (auto& f : userFolder().findChildFiles (juce::File::findFiles, false, "*.waver")) a.add (f.getFileNameWithoutExtension()); a.sortNatural(); return a;
}
bool WaverProcessor::saveUser (const juce::String& name)
{
    const auto clean = juce::File::createLegalFileName (name.trim()).toUpperCase(); if (clean.isEmpty()) return false;
    const auto dir = userFolder(); if (! dir.createDirectory()) return false;
    apvts.state.setProperty ("userPreset", clean, nullptr); apvts.state.setProperty ("preset", -1, nullptr);
    auto t = snapshot(); t.removeProperty ("preset", nullptr); t.removeProperty ("userPreset", nullptr);
    auto u = apvts.state.getChildWithName ("USER"); if (u.isValid()) apvts.state.removeChild (u, nullptr);
    { juce::ValueTree k ("USER"); k.copyPropertiesFrom (t, nullptr); k.setProperty ("name", clean, nullptr); apvts.state.appendChild (k, nullptr); }
    if (auto xml = t.createXml()) return xml->writeTo (dir.getChildFile (clean + ".waver"));
    return false;
}
bool WaverProcessor::loadUser (const juce::String& name)
{
    const auto f = userFolder().getChildFile (juce::File::createLegalFileName (name) + ".waver"); if (! f.existsAsFile()) return false;
    auto xml = juce::parseXML (f); if (xml == nullptr || ! xml->hasTagName ("SLOT")) return false;
    auto t = juce::ValueTree::fromXml (*xml); t.removeProperty ("preset", nullptr); t.removeProperty ("userPreset", nullptr);
    undo.beginNewTransaction ("Preset");
    restore (t);
    apvts.state.setProperty ("preset", -1, nullptr); apvts.state.setProperty ("userPreset", name, nullptr);
    auto u = apvts.state.getChildWithName ("USER"); if (u.isValid()) apvts.state.removeChild (u, nullptr);
    { juce::ValueTree k ("USER"); k.copyPropertiesFrom (t, nullptr); k.setProperty ("name", name, nullptr); apvts.state.appendChild (k, nullptr); }
    return true;
}
bool WaverProcessor::deleteUser (const juce::String& name)
{
    const auto f = userFolder().getChildFile (juce::File::createLegalFileName (name) + ".waver");
    return f.existsAsFile() && (f.moveToTrash() || f.deleteFile());
}

void WaverProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}
void WaverProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType())) { apvts.replaceState (juce::ValueTree::fromXml (*xml)); undo.clearUndoHistory(); }
}

juce::AudioProcessorEditor* WaverProcessor::createEditor() { return new WaverEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new WaverProcessor(); }
