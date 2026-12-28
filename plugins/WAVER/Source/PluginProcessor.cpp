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
    auto add = [&] (const juce::String& id, const juce::String& name, juce::NormalisableRange<float> r, float def, juce::AudioParameterFloatAttributes a) { l.add (std::make_unique<Float> (juce::ParameterID { id, 1 }, name, r, def, a)); };
    auto pct = unit ("%", 0);

    // the effect controls, once for each slot ("b_" for the second)
    auto addFx = [&] (const juce::String pre, const juce::String name)
    {
        l.add (std::make_unique<Choice> (juce::ParameterID { pre + "type", 1 }, name + "Effect", juce::StringArray { "Chorus", "Hyper / Dimension", "Flanger", "Phaser", "Trem / Pan" }, 0));
        l.add (std::make_unique<Choice> (juce::ParameterID { pre + "chStyle", 1 }, name + "Chorus style", juce::StringArray { "Ensemble", "Tape", "Analog", "Clean", "Classic" }, 4));
        l.add (std::make_unique<Choice> (juce::ParameterID { pre + "flStyle", 1 }, name + "Flanger style", juce::StringArray { "Tape", "Jet", "Through-zero", "Clean", "Classic" }, 4));
        l.add (std::make_unique<Choice> (juce::ParameterID { pre + "phStyle", 1 }, name + "Phaser style", juce::StringArray { "Vintage", "Smooth", "Deep", "Spiral", "Classic" }, 4));
        // the LFO
        l.add (std::make_unique<Bool> (juce::ParameterID { pre + "sync", 1 }, name + "Rate follows the song", true));
        { juce::StringArray d; for (int i = 0; i < waver::kDivs; ++i) d.add (waver::divName (i)); l.add (std::make_unique<Choice> (juce::ParameterID { pre + "div", 1 }, name + "Rate (song)", d, 3)); }
        add (pre + "rateHz", name + "Rate (Hz)", range (0.02f, 20.0f, 0.001f, 1.0f), 0.5f, unit ("Hz", 2));
        l.add (std::make_unique<Choice> (juce::ParameterID { pre + "lfoShape", 1 }, name + "LFO shape", juce::StringArray { "Sine", "Triangle", "Random", "Smooth random" }, 1));
        add (pre + "lfoStart", name + "LFO start", range (0, 360, 1), 0, unit ("deg", 0));
        // the four main controls
        add (pre + "depth", name + "Depth", range (0, 100, 0.1f), 42, pct);
        add (pre + "width", name + "Width", range (0, 100, 0.1f), 80, pct);
        add (pre + "mix", name + "Mix", range (0, 100, 0.1f), 35, pct);
        // CHORUS
        l.add (std::make_unique<Int> (juce::ParameterID { pre + "voices", 1 }, name + "Chorus voices", 1, 8, 4));
        add (pre + "delay", name + "Chorus delay", range (0, 30, 0.01f), 5, unit ("ms", 1));
        add (pre + "spread", name + "Chorus spread", range (0, 20, 0.01f), 0, unit ("ms", 1));
        add (pre + "chFeedback", name + "Chorus feedback", range (0, 100, 0.1f), 0, pct);
        add (pre + "toneHz", name + "Tone", range (200, 20000, 1, 3000), 20000, unit ("Hz", 0));
        l.add (std::make_unique<Choice> (juce::ParameterID { pre + "toneMode", 1 }, name + "Tone filter", juce::StringArray { "LPF", "HPF" }, 0));
        // HYPER / DIMENSION
        l.add (std::make_unique<Bool> (juce::ParameterID { pre + "hyperOn", 1 }, name + "Hyper", true));
        l.add (std::make_unique<Bool> (juce::ParameterID { pre + "dimOn", 1 }, name + "Dimension", true));
        l.add (std::make_unique<Int> (juce::ParameterID { pre + "unison", 1 }, name + "Unison", 1, 7, 7));
        add (pre + "hyperMix", name + "Hyper mix", range (0, 100, 0.1f), 60, pct);
        add (pre + "size", name + "Dimension size", range (0, 100, 0.1f), 55, pct);
        add (pre + "dimMix", name + "Dimension mix", range (0, 100, 0.1f), 40, pct);
        add (pre + "hyperWidth", name + "Hyper width", range (0, 100, 0.1f), 80, pct);
        // FLANGER
        add (pre + "flDelay", name + "Flanger delay", range (0.05f, 10, 0.01f, 2), 0.14f, unit ("ms", 2));
        add (pre + "flFeedback", name + "Flanger feedback", range (-100, 100, 0.1f), 0, pct);
        l.add (std::make_unique<Bool> (juce::ParameterID { pre + "flInvert", 1 }, name + "Flanger polarity inverted", false));
        // PHASER
        add (pre + "phFreq", name + "Phaser frequency", range (20, 18000, 1, 600), 600, unit ("Hz", 0));
        add (pre + "phFeedback", name + "Phaser feedback", range (0, 100, 0.1f), 0, pct);
        l.add (std::make_unique<Choice> (juce::ParameterID { pre + "stages", 1 }, name + "Phaser stages", juce::StringArray { "2", "4", "6", "8", "10", "12", "14", "16", "18", "20", "22", "24" }, 3));
        add (pre + "stageSpread", name + "Phaser stage spread", range (0, 100, 0.1f), 0, pct);
        // TREM / PAN
        l.add (std::make_unique<Choice> (juce::ParameterID { pre + "tremMode", 1 }, name + "Trem / pan mode", juce::StringArray { "Tremolo", "Auto-pan", "Both" }, 1));
        l.add (std::make_unique<Choice> (juce::ParameterID { pre + "tremShape", 1 }, name + "Trem / pan shape", juce::StringArray { "Sine", "Triangle", "Square", "Saw" }, 0));
        add (pre + "smooth", name + "Trem / pan smooth", range (0, 100, 0.1f), 30, pct);
    };
    addFx ("", "");
    l.add (std::make_unique<Bool> (juce::ParameterID { "bOn", 1 }, "Second effect", false));
    addFx ("b_", "2: ");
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

const juce::StringArray& WaverProcessor::fxIds()
{
    static const juce::StringArray ids { "type", "chStyle", "flStyle", "phStyle", "sync", "div", "rateHz", "lfoShape", "lfoStart", "depth", "width", "mix", "voices", "delay", "spread", "chFeedback", "toneHz", "toneMode",
        "hyperOn", "dimOn", "unison", "hyperMix", "size", "dimMix", "hyperWidth", "flDelay", "flFeedback", "flInvert", "phFreq", "phFeedback", "stages", "stageSpread", "tremMode", "tremShape", "smooth" };
    return ids;
}
const juce::StringArray& WaverProcessor::soundIds()
{
    static const juce::StringArray ids = []
    {
        juce::StringArray a (fxIds()); a.add ("bOn"); for (auto& id : fxIds()) a.add ("b_" + id);
        a.addArray (juce::StringArray { "lowGuard", "lowHz", "monoGuard", "monoLimit", "peakGuard", "duck", "duckAmount", "duckReturn" });
        return a;
    }();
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

waver::Fx WaverProcessor::fx (int slot) const
{
    const juce::String pre = slot == 1 ? "b_" : "";
    auto P = [&] (const char* id) { return apvts.getRawParameterValue (pre + id)->load(); };
    waver::Fx s;
    s.type = juce::jlimit (0, waver::kTypes - 1, juce::roundToInt (P ("type"))); s.style = juce::jlimit (0, 4, juce::roundToInt (P (s.type == waver::Flanger ? "flStyle" : s.type == waver::Phaser ? "phStyle" : "chStyle")));
    s.sync = P ("sync") > 0.5f; s.div = juce::roundToInt (P ("div")); s.rateHz = P ("rateHz"); s.lfoShape = juce::roundToInt (P ("lfoShape")); s.lfoStart = P ("lfoStart") / 360.0;
    s.depth = P ("depth") * 0.01; s.width = P ("width") * 0.01; s.mix = P ("mix") * 0.01;
    s.voices = juce::roundToInt (P ("voices")); s.delayMs = P ("delay"); s.spreadMs = P ("spread"); s.chFeedback = P ("chFeedback") * 0.01; s.toneHz = P ("toneHz"); s.toneMode = juce::roundToInt (P ("toneMode"));
    s.hyperOn = P ("hyperOn") > 0.5f; s.dimOn = P ("dimOn") > 0.5f; s.unison = juce::roundToInt (P ("unison")); s.hyperMix = P ("hyperMix") * 0.01; s.size = P ("size") * 0.01; s.dimMix = P ("dimMix") * 0.01; s.hyperWidth = P ("hyperWidth") * 0.01;
    s.flDelayMs = P ("flDelay"); s.flFeedback = P ("flFeedback") * 0.01; s.flInvert = P ("flInvert") > 0.5f;
    s.phFreq = P ("phFreq"); s.phFeedback = P ("phFeedback") * 0.01; s.stages = 2 * (juce::roundToInt (P ("stages")) + 1); s.stageSpread = P ("stageSpread") * 0.01;
    s.tremMode = juce::roundToInt (P ("tremMode")); s.tremShape = juce::roundToInt (P ("tremShape")); s.smooth = P ("smooth") * 0.01;
    return s;
}

waver::Settings WaverProcessor::settings() const
{
    waver::Settings s;
    s.a = fx (0); s.b = fx (1); s.bOn = param ("bOn") > 0.5f;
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
    if (ch > 0)
    {
        const float* l = buffer.getReadPointer (0); const float* r = buffer.getReadPointer (ch > 1 ? 1 : 0); int w = scopeW.load (std::memory_order_relaxed);
        for (int i = 0; i < buffer.getNumSamples(); ++i) { scopeL[(size_t) w] = l[i]; scopeR[(size_t) w] = r[i]; w = (w + 1) & (kScope - 1); }
        scopeW.store (w, std::memory_order_release);
    }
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
