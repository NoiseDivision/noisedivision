#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "PresetManager.h"

using APF = juce::AudioParameterFloat;
using NR = juce::NormalisableRange<float>;

static NR skewed (float lo, float hi, float centre, float step = 0.f)
{
    NR r (lo, hi, step);
    r.setSkewForCentre (centre);
    return r;
}

static juce::AudioParameterFloatAttributes fmt (std::function<juce::String (float, int)> f) { return juce::AudioParameterFloatAttributes().withStringFromValueFunction (std::move (f)); }
static juce::String dbStr (float v, int) { return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB"; }
static juce::String pctStr (float v, int) { return juce::String (juce::roundToInt (v)) + "%"; }
static juce::String bipStr (float v, int) { const int i = juce::roundToInt (v); return (i > 0 ? "+" : "") + juce::String (i) + "%"; }
static juce::String hzStr (float v, int) { return v >= 1000.f ? juce::String (v / 1000.f, v >= 10000.f ? 1 : 2) + " k" : juce::String (juce::roundToInt (v)) + " Hz"; }
static juce::String msStr (float v, int) { return v < 10.f ? juce::String (v, 1) + " ms" : juce::String (juce::roundToInt (v)) + " ms"; }

juce::AudioProcessorValueTreeState::ParameterLayout ImpactProcessor::createLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    auto add = [&p] (auto* x) { p.emplace_back (x); };
    using PID = juce::ParameterID;
    add (new juce::AudioParameterChoice (PID { "mode", 1 }, "Mode", juce::StringArray { "BUS", "KICK", "SNARE", "HATS", "TOMS" }, 0));
    // PUNCH is FAT since 1.1: the 0..12 range is kept so old sessions and automation load, shown as 0..100 %
    add (new APF (PID { "punch", 1 }, "Punch", NR (0.f, 12.f, 0.01f), 0.f, fmt ([] (float v, int) { return juce::String (juce::roundToInt (v / 12.f * 100.f)) + "%"; })));
    add (new APF (PID { "crisp", 1 }, "Crisp", NR (0.f, 12.f, 0.01f), 0.f, fmt (dbStr)));
    add (new APF (PID { "glue", 1 }, "Glue", NR (0.f, 100.f, 0.1f), 0.f, fmt (pctStr)));
    add (new APF (PID { "dark", 1 }, "Darkness", NR (-100.f, 100.f, 0.1f), 0.f, fmt (bipStr)));
    add (new APF (PID { "balKick", 1 }, "Kick Balance", NR (-100.f, 100.f, 0.1f), 0.f, fmt (bipStr)));
    add (new APF (PID { "balSnare", 1 }, "Snare Balance", NR (-100.f, 100.f, 0.1f), 0.f, fmt (bipStr)));
    add (new APF (PID { "balHats", 1 }, "Hats Balance", NR (-100.f, 100.f, 0.1f), 0.f, fmt (bipStr)));
    add (new APF (PID { "bodyHz", 1 }, "Body Hz", skewed (20.f, 1000.f, 120.f, 0.1f), 60.f, fmt (hzStr)));
    add (new APF (PID { "clickHz", 1 }, "Click Hz", skewed (1000.f, 16000.f, 4000.f, 1.f), 3500.f, fmt (hzStr)));
    add (new APF (PID { "tail", 1 }, "Tail", NR (-12.f, 12.f, 0.01f), 0.f, fmt (dbStr)));
    add (new APF (PID { "cThresh", 1 }, "Comp Threshold", NR (-48.f, 0.f, 0.1f), -18.f, fmt (dbStr)));
    add (new APF (PID { "cRatio", 1 }, "Comp Ratio", skewed (1.f, 20.f, 4.f, 0.01f), 6.f, fmt ([] (float v, int) { return juce::String (v, v < 10 ? 1 : 0) + ":1"; })));
    add (new APF (PID { "cAttack", 1 }, "Comp Attack", skewed (0.1f, 50.f, 5.f, 0.01f), 3.f, fmt (msStr)));
    add (new APF (PID { "cRelease", 1 }, "Comp Release", skewed (10.f, 1000.f, 120.f, 0.1f), 80.f, fmt (msStr)));
    add (new juce::AudioParameterChoice (PID { "order", 1 }, "Order", juce::StringArray { "SIDE BY SIDE", "COMP > DIST", "DIST > COMP" }, 0));
    add (new juce::AudioParameterChoice (PID { "dirtType", 1 }, "Dist Type", juce::StringArray { "TAPE", "TUBE", "FUZZ", "CRUSH" }, 1));
    add (new APF (PID { "drive", 1 }, "Drive", NR (0.f, 36.f, 0.01f), 12.f, fmt (dbStr)));
    add (new APF (PID { "tone", 1 }, "Dist Tone", NR (-100.f, 100.f, 0.1f), 0.f, fmt (bipStr)));
    add (new APF (PID { "hp", 1 }, "Parallel HP", skewed (20.f, 1000.f, 120.f, 0.1f), 80.f, fmt (hzStr)));
    add (new APF (PID { "lp", 1 }, "Parallel LP", skewed (1000.f, 22000.f, 6000.f, 1.f), 16000.f, fmt (hzStr)));
    add (new APF (PID { "compBlend", 1 }, "Comp Blend", NR (0.f, 100.f, 0.1f), 0.f, fmt (pctStr)));
    add (new APF (PID { "dirtBlend", 1 }, "Dist Blend", NR (0.f, 100.f, 0.1f), 0.f, fmt (pctStr)));
    add (new juce::AudioParameterChoice (PID { "clip", 1 }, "Clip", juce::StringArray { "SOFT", "HARD", "PUNCH" }, 0));
    add (new APF (PID { "mix", 1 }, "Mix", NR (0.f, 100.f, 0.1f), 100.f, fmt (pctStr)));
    add (new APF (PID { "out", 1 }, "Output", NR (-24.f, 12.f, 0.01f), 0.f, fmt (dbStr)));
    add (new juce::AudioParameterBool (PID { "levelMatch", 1 }, "Level Match", false));
    add (new juce::AudioParameterBool (PID { "delta", 1 }, "Delta", false));
    for (int i = 0; i < kit::kNumParts; ++i)
        add (new APF (PID { juce::String ("pg_") + kit::parts()[i].id, 1 }, kit::parts()[i].full, NR (-12.f, 6.f, 0.01f), 0.f, fmt (dbStr)));
    add (new APF (PID { "ghostDb", 1 }, "Ghost Level", NR (-12.f, 12.f, 0.01f), 0.f, fmt (dbStr)));
    add (new APF (PID { "ghostPunch", 1 }, "Ghost Punch", NR (0.f, 100.f, 0.1f), 50.f, fmt (pctStr)));
    add (new APF (PID { "lvlKick", 1 }, "Kick Level", NR (-12.f, 12.f, 0.01f), 0.f, fmt (dbStr)));
    add (new APF (PID { "lvlSnare", 1 }, "Snare Level", NR (-12.f, 12.f, 0.01f), 0.f, fmt (dbStr)));
    add (new APF (PID { "lvlRim", 1 }, "Rim Level", NR (-12.f, 12.f, 0.01f), 0.f, fmt (dbStr)));
    add (new APF (PID { "lvlHats", 1 }, "Hats Level", NR (-12.f, 12.f, 0.01f), 0.f, fmt (dbStr)));
    add (new APF (PID { "lvlToms", 1 }, "Toms Level", NR (-12.f, 12.f, 0.01f), 0.f, fmt (dbStr)));
    {
        const char* d[] = { "Kick", "Snare", "Hats", "Rim", "Ghost", "Toms" };       // the drum order of kit::Drum
        for (auto* n : d) add (new APF (PID { juce::String ("atk") + n, 1 }, juce::String (n) + " Attack", NR (-12.f, 12.f, 0.01f), 0.f, fmt (dbStr)));
        for (auto* n : d) add (new APF (PID { juce::String ("sus") + n, 1 }, juce::String (n) + " Sustain", NR (-12.f, 12.f, 0.01f), 0.f, fmt (dbStr)));
    }
    add (new APF (PID { "boom", 1 }, "Boom", NR (0.f, 100.f, 0.1f), 0.f, fmt (pctStr)));
    add (new APF (PID { "boomHz", 1 }, "Boom Hz", NR (30.f, 120.f, 0.1f), 50.f, fmt (hzStr)));
    add (new APF (PID { "boomDecay", 1 }, "Boom Decay", skewed (50.f, 1500.f, 300.f, 1.f), 300.f, fmt (msStr)));
    {
        // BOOM by the song's key: 0 = by Hz (the HZ knob), else a note from C1 to B2
        juce::StringArray k { "Hz" };
        const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        int key = 0;
        for (int o = 1; o <= 2; ++o)
            for (auto* n : names)
                k.add (juce::String (n) + juce::String (o) + " " + juce::String (juce::roundToInt (440.0 * std::pow (2.0, (23 + ++key - 69) / 12.0))) + "Hz");
        add (new juce::AudioParameterChoice (PID { "boomKey", 1 }, "Boom Key", k, 0));
    }
    add (new juce::AudioParameterChoice (PID { "dirtOs", 1 }, "Dist Oversampling", juce::StringArray { "1x", "2x", "4x" }, 0));
    add (new APF (PID { "ghostThr", 1 }, "Ghost Below", NR (6.f, 30.f, 0.1f), 12.f, fmt ([] (float v, int) { return "-" + juce::String (juce::roundToInt (v)) + " dB"; })));
    add (new APF (PID { "rimSense", 1 }, "Rim Sense", NR (0.f, 100.f, 0.1f), 50.f, fmt (pctStr)));
    add (new APF (PID { "air", 1 }, "Air", NR (0.f, 100.f, 0.1f), 0.f, fmt (pctStr)));
    for (int m = 0; m < macros::kNumMacros; ++m)
        add (new APF (PID { "macro" + juce::String (m + 1), 1 }, "Macro " + juce::String (m + 1), NR (0.f, 100.f, 0.1f), 0.f, fmt (pctStr)));
    return { p.begin(), p.end() };
}

ImpactProcessor::ImpactProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "HAZMAT", createLayout())
{
    presets = std::make_unique<PresetManager> (apvts, [this] (juce::ValueTree t) { setDefaultMacros (t); });
    const auto& t = macros::targets();
    for (int i = 0; i < t.size(); ++i) targetParams[(size_t) i] = apvts.getParameter (t[i]);
    for (int m = 0; m < macros::kNumMacros; ++m) macroParams[m] = apvts.getParameter ("macro" + juce::String (m + 1));
    for (auto& row : depth) for (auto& d : row) d.store (0.f);
    setDefaultMacros (macroTree());
    for (int i = 0; i < kit::kNumParts; ++i) { partParams[i] = apvts.getParameter (juce::String ("pg_") + kit::parts()[i].id); partHzA[(size_t) i].store (kit::parts()[i].defHz); }
    kitTree();
    apvts.state.addListener (this);
    rebuildMacros();
    rebuildKit();
    startTimerHz (25);
}

ImpactProcessor::~ImpactProcessor() { stopTimer(); apvts.state.removeListener (this); }

juce::ValueTree ImpactProcessor::macroTree() { return apvts.state.getOrCreateChildWithName ("MACROS", nullptr); }

void ImpactProcessor::setDefaultMacros (juce::ValueTree t)
{
    t.removeAllChildren (nullptr);
    t.removeAllProperties (nullptr);
    const std::vector<std::vector<std::pair<const char*, float>>> d {
        { { "compBlend", 0.70f }, { "cRatio", 0.40f }, { "glue", 0.35f } },
        { { "punch", 0.55f }, { "crisp", 0.40f }, { "cAttack", -0.30f } },
        { { "drive", 0.80f }, { "dirtBlend", 0.50f }, { "tone", -0.25f }, { "dark", 0.20f } },
        { { "compBlend", 0.60f }, { "dirtBlend", 0.90f }, { "drive", 0.50f }, { "out", -0.20f } } };
    for (int m = 0; m < macros::kNumMacros; ++m)
    {
        t.setProperty ("name" + juce::String (m), defaultMacroName (m), nullptr);
        for (auto& [id, dp] : d[(size_t) m])
        {
            juce::ValueTree s ("SLOT");
            s.setProperty ("m", m, nullptr); s.setProperty ("id", id, nullptr); s.setProperty ("depth", dp, nullptr);
            t.appendChild (s, nullptr);
        }
    }
}

void ImpactProcessor::rebuildMacros()
{
    float d[macros::kNumMacros][macros::kMaxTargets] {};
    auto t = apvts.state.getChildWithName ("MACROS");
    for (const auto& s : t)
    {
        const int m = (int) s.getProperty ("m", -1), idx = macros::targets().indexOf (s.getProperty ("id").toString());
        if (m >= 0 && m < macros::kNumMacros && idx >= 0) d[m][idx] += (float) s.getProperty ("depth", 0.f);
    }
    for (int m = 0; m < macros::kNumMacros; ++m)
        for (int i = 0; i < macros::kMaxTargets; ++i) depth[(size_t) m][(size_t) i].store (juce::jlimit (-1.f, 1.f, d[m][i]));
}

double ImpactProcessor::noteHz (int key) { return 440.0 * std::pow (2.0, (23 + key - 69) / 12.0); }     // key 1 = C1 (MIDI 24)

int ImpactProcessor::nearestKey (double hz)
{
    int best = 1; double bd = 1e9;
    for (int k = 1; k <= 24; ++k) { const double d = std::abs (std::log2 (noteHz (k) / hz)); if (d < bd) { bd = d; best = k; } }
    return best;
}

void ImpactProcessor::modeDefaults (int mode, float& body, float& click)
{
    static const float b[] = { 60, 55, 200, 600, 100 }, c[] = { 3500, 3400, 5000, 8000, 3000 };
    body = b[juce::jlimit (0, 4, mode)]; click = c[juce::jlimit (0, 4, mode)];
}

void ImpactProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    hostBypass.prepare (sampleRate, juce::jmax (1, getMainBusNumInputChannels()), 0.25);
    engine.prepare (sampleRate, samplesPerBlock);
    latencyReport.now (engine.latencyFor (juce::roundToInt (apvts.getRawParameterValue ("dirtOs")->load())));
}

bool ImpactProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return layouts.getMainInputChannelSet() == out;
}

void ImpactProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    ::nd::cleanInput (buffer);
    hostBypass.bypass (buffer, getMainBusNumInputChannels(), getTotalNumOutputChannels(), getLatencySamples());
}

void ImpactProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    ::nd::cleanInput (buffer);                                        // a NaN or infinity from upstream must not get stuck in here
    hostBypass.push (buffer, getMainBusNumInputChannels());
    for (int c = getTotalNumInputChannels(); c < getTotalNumOutputChannels(); ++c) buffer.clear (c, 0, buffer.getNumSamples());

    // every continuous parameter = its own value + what the macros add
    float macroVal[macros::kNumMacros];
    for (int m = 0; m < macros::kNumMacros; ++m) macroVal[m] = macroParams[m]->getValue();
    float val[macros::kMaxTargets] {};
    const int nT = macros::targets().size();
    for (int i = 0; i < nT; ++i)
    {
        float n = targetParams[(size_t) i]->getValue();
        for (int m = 0; m < macros::kNumMacros; ++m) n += macroVal[m] * depth[(size_t) m][(size_t) i].load (std::memory_order_relaxed);
        n = juce::jlimit (0.f, 1.f, n);
        effNorm[(size_t) i].store (n, std::memory_order_relaxed);
        val[i] = targetParams[(size_t) i]->convertFrom0to1 (n);
    }
    auto choice = [this] (const char* id) { return juce::roundToInt (apvts.getRawParameterValue (id)->load()); };

    imp::Settings s;
    s.mode = choice ("mode");
    s.punchDb = val[0]; s.crispDb = val[1]; s.glue = val[2] / 100.0; s.dark = val[3] / 100.0;
    s.balKick = val[4] / 100.0; s.balSnare = val[5] / 100.0; s.balHats = val[6] / 100.0;
    s.bodyHz = val[7]; s.clickHz = val[8]; s.tailDb = val[9];
    s.cThresh = val[10]; s.cRatio = val[11]; s.cAttackMs = val[12]; s.cReleaseMs = val[13];
    s.driveDb = val[14]; s.tone = val[15] / 100.0; s.hpHz = val[16]; s.lpHz = val[17]; s.compBlend = val[18] / 100.0; s.dirtBlend = val[23 + kit::kNumParts] / 100.0;
    s.mix = val[19] / 100.0; s.outDb = val[20];
    {
        static const int airIdx = macros::targets().indexOf ("air");
        s.air = val[airIdx] / 100.0;
    }
    s.order = choice ("order"); s.dirt = choice ("dirtType"); s.clip = choice ("clip");
    s.levelMatch = apvts.getRawParameterValue ("levelMatch")->load() > 0.5f;
    s.dirtOs = choice ("dirtOs");
    s.xoLow = xoLowA.load(); s.xoHigh = xoHighA.load();
    s.listen = -1;
    {
        const int lp = listenPart.load(), f0 = kit::firstOf (choice ("mode"));
        if (lp >= f0 && lp < f0 + kit::countOf (choice ("mode"))) s.listen = lp - f0;
    }
    s.ghostDb = val[21 + kit::kNumParts]; s.ghostPunch = val[22 + kit::kNumParts] / 100.0;
    {
        const int b = 24 + kit::kNumParts;     // lvlKick, lvlSnare, lvlRim, lvlHats, lvlToms in the macro targets
        for (int d = 0; d < 6; ++d) { s.atkDb[d] = val[b + 5 + d]; s.susDb[d] = val[b + 11 + d]; }
        s.boom = val[b + 17] / 100.0; s.boomHz = val[b + 18]; s.boomDecayMs = val[b + 19];
        if (const int key = choice ("boomKey"); key > 0) s.boomHz = noteHz (key);
        s.drumDb[kit::dKick] = val[b]; s.drumDb[kit::dSnare] = val[b + 1]; s.drumDb[kit::dRim] = val[b + 2]; s.drumDb[kit::dHats] = val[b + 3]; s.drumDb[kit::dToms] = val[b + 4];
    }
    s.ghostThrDb = apvts.getRawParameterValue ("ghostThr")->load(); s.rimSense = apvts.getRawParameterValue ("rimSense")->load() / 100.0;
    {
        const int f0 = kit::firstOf (s.mode);
        s.numParts = kit::countOf (s.mode);
        for (int k = 0; k < s.numParts; ++k)
        {
            const auto& P = kit::parts()[f0 + k];
            s.parts[k].hz = partHzA[(size_t) (f0 + k)].load (std::memory_order_relaxed);
            s.parts[k].q = P.q / partWA[(size_t) (f0 + k)].load (std::memory_order_relaxed); s.parts[k].drum = P.drum;
            s.parts[k].db = val[21 + f0 + k];
        }
    }
    s.delta = apvts.getRawParameterValue ("delta")->load() > 0.5f;

    engine.process (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), buffer.getNumSamples(), s);
    latencyReport.set (engine.latency());                           // only DIST oversampling adds latency (the host is told from the message thread)
}

void ImpactProcessor::switchAB (int slot)
{
    slot = juce::jlimit (0, 1, slot);
    if (slot == abSlot) return;
    abStore[abSlot] = apvts.copyState();
    if (abStore[slot].isValid())
    {
        auto keep = apvts.state.getProperty ("uiScale");
        apvts.replaceState (abStore[slot].createCopy());
        if (! keep.isVoid()) apvts.state.setProperty ("uiScale", keep, nullptr);
    }
    abSlot = slot;
}

void ImpactProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, destData);
}

void ImpactProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            if (! apvts.state.getChildWithName ("MACROS").isValid()) setDefaultMacros (macroTree());
            rebuildMacros();
        }
}

// ============================================================ KIT MAP
juce::ValueTree ImpactProcessor::kitTree() { return apvts.state.getOrCreateChildWithName ("KITMAP", nullptr); }

void ImpactProcessor::setPartHz (int part, float hz)
{
    const auto& P = kit::parts()[part];
    kitTree().setProperty (juce::String ("f_") + P.id, juce::jlimit (P.lo, P.hi, hz), nullptr);
}

void ImpactProcessor::setPartWidth (int part, float w)
{
    kitTree().setProperty (juce::String ("w_") + kit::parts()[part].id, juce::jlimit (0.4f, 2.5f, w), nullptr);
}

void ImpactProcessor::rebuildKit()
{
    auto t = apvts.state.getChildWithName ("KITMAP");
    for (int i = 0; i < kit::kNumParts; ++i)
    {
        partHzA[(size_t) i].store (t.isValid() ? (float) t.getProperty (juce::String ("f_") + kit::parts()[i].id, kit::parts()[i].defHz) : kit::parts()[i].defHz);
        partWA[(size_t) i].store (t.isValid() ? (float) t.getProperty (juce::String ("w_") + kit::parts()[i].id, 1.f) : 1.f);
    }
    xoLowA.store (t.isValid() ? (float) t.getProperty ("xoLow", 150.f) : 150.f);
    xoHighA.store (t.isValid() ? (float) t.getProperty ("xoHigh", 4500.f) : 4500.f);
}

void ImpactProcessor::startScan()
{
    scanModeV = juce::roundToInt (apvts.getRawParameterValue ("mode")->load());
    for (auto& a : acc) a.assign ((size_t) kFft / 2 + 1, 0.0);
    for (auto& c : scanCount) c = 0;
    hitRead = engine.hitWrite.load();
    pending.clear(); recent.clear();
    scanStarted = juce::Time::getMillisecondCounterHiRes();
    scanning = true;
}

void ImpactProcessor::stopScan() { if (scanning) finishScan(); }

void ImpactProcessor::timerCallback()
{
    if (! scanning) return;
    if (juce::roundToInt (apvts.getRawParameterValue ("mode")->load()) != scanModeV) { scanning = false; return; }
    const int w = engine.hitWrite.load (std::memory_order_acquire);
    if (w - hitRead > imp::Engine::kHitQ) hitRead = w - imp::Engine::kHitQ;
    for (; hitRead < w; ++hitRead)
    {
        const auto h = engine.hitQ[(size_t) (hitRead % imp::Engine::kHitQ)];
        if (! kit::modeHasDrum (scanModeV, h.lane)) continue;
        pending.push_back (h);
        recent.push_back (h);
        if (recent.size() > 64) recent.erase (recent.begin());
    }
    const double fs = engine.sampleRate();
    const int len = juce::jmin (kFft, (int) std::lround (0.12 * fs)), pre = (int) std::lround (0.002 * fs);
    const long long now = engine.ringWrite.load (std::memory_order_acquire);
    for (size_t i = 0; i < pending.size();)
    {
        if (pending[i].pos + len - pre <= now)
        {
            // a kick's click also trips the hats detector, a snare can trip the kick one: count each hit once, for its main drum
            const auto& h = pending[i];
            bool owned = ! h.strong;
            for (auto& r : recent)
                if (kit::priority (r.lane) < kit::priority (h.lane) && r.strong && std::abs (r.pos - h.pos) < (long long) (0.012 * fs)) owned = true;
            if (! owned && now - h.pos < imp::Engine::kRing / 2) analyseHit (h);
            pending.erase (pending.begin() + (long) i);
        }
        else ++i;
    }
    const double elapsed = (juce::Time::getMillisecondCounterHiRes() - scanStarted) / 1000.0;
    if (elapsed > 12.0 || (scanHits() >= 32 && elapsed > 3.0)) finishScan();
}

void ImpactProcessor::analyseHit (const imp::Engine::HitEv& h)
{
    const double fs = engine.sampleRate();
    const int len = juce::jmin (kFft, (int) std::lround (0.12 * fs)), pre = (int) std::lround (0.002 * fs);
    std::fill (fftBuf.begin(), fftBuf.end(), 0.f);
    for (int i = 0; i < len; ++i)
    {
        const long long p = h.pos - pre + i;
        float wnd = 1.f;
        if (i < pre) wnd = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * (float) i / (float) pre);
        else if (i > len * 0.3f) wnd = 0.5f + 0.5f * std::cos (juce::MathConstants<float>::pi * ((float) i - len * 0.3f) / (len * 0.7f));
        fftBuf[(size_t) i] = engine.ring[(size_t) (p & (imp::Engine::kRing - 1))] * wnd;
    }
    fft.performFrequencyOnlyForwardTransform (fftBuf.data(), true);
    const int lane = juce::jlimit (0, kit::kNumDrums - 1, h.lane);
    auto& a = acc[(size_t) lane];
    for (int b = 0; b <= kFft / 2; ++b) a[(size_t) b] += (double) fftBuf[(size_t) b] * fftBuf[(size_t) b];
    ++scanCount[lane];
}

void ImpactProcessor::finishScan()
{
    scanning = false;
    auto t = kitTree();
    const double fs = engine.sampleRate(), binHz = fs / kFft;
    const int mode = scanModeV;
    float peakHz[kit::kNumParts] {};
    for (int row = 0; row < kit::numRows (mode); ++row)
    {
        const int lane = kit::rowDrum (mode, row);
        if (scanCount[lane] == 0) continue;
        std::vector<float> spec ((size_t) kit::kSpecPoints);
        juce::String str;
        for (int i = 0; i < kit::kSpecPoints; ++i)
        {
            const double f = kit::specHz (i), lo = f * std::pow (2.0, -1.0 / 12), hi = f * std::pow (2.0, 1.0 / 12);
            const int b0 = juce::jlimit (1, kFft / 2, (int) std::floor (lo / binHz)), b1 = juce::jlimit (b0, kFft / 2, (int) std::ceil (hi / binHz));
            double sum = 0; for (int b = b0; b <= b1; ++b) sum += acc[(size_t) lane][(size_t) b];
            spec[(size_t) i] = (float) (10 * std::log10 (sum / (b1 - b0 + 1) / scanCount[lane] + 1e-12));
            str << juce::String (spec[(size_t) i], 1) << (i + 1 < kit::kSpecPoints ? "," : "");
        }
        t.setProperty ("spec_" + juce::String (mode) + "_" + juce::String (lane), str, nullptr);
        // each part: the loudest point in its range
        for (int k = kit::firstOf (mode); k < kit::firstOf (mode) + kit::countOf (mode); ++k)
        {
            const auto& P = kit::parts()[k];
            if (P.drum != lane) continue;
            int best = -1;
            for (int i = 0; i < kit::kSpecPoints; ++i)
                if (kit::specHz (i) >= P.lo && kit::specHz (i) <= P.hi && (best < 0 || spec[(size_t) i] > spec[(size_t) best])) best = i;
            if (best < 0) continue;
            double pos = best;
            if (best > 0 && best < kit::kSpecPoints - 1)
            {
                const double y0 = spec[(size_t) best - 1], y1 = spec[(size_t) best], y2 = spec[(size_t) best + 1], den = y0 - 2 * y1 + y2;
                if (std::abs (den) > 1e-9) pos += juce::jlimit (-0.5, 0.5, 0.5 * (y0 - y2) / den);
            }
            const float hz = juce::jlimit (P.lo, P.hi, 20.f * std::pow (1000.f, (float) pos / (kit::kSpecPoints - 1)));
            peakHz[k] = hz;
            t.setProperty (juce::String ("f_") + P.id, hz, nullptr);
        }
    }
    for (int row = 0; row < kit::numRows (mode); ++row)
    {
        const int d = kit::rowDrum (mode, row);
        t.setProperty ("hits_" + juce::String (mode) + "_" + juce::String (d), scanCount[d], nullptr);
    }
    const juce::String mk = "hits_" + juce::String (mode);
    t.setProperty (mk, scanHits(), nullptr);
    if (mode == 0)
    {
        if (scanCount[kit::dKick] > 0 && scanCount[kit::dSnare] > 0) t.setProperty ("xoLow", juce::jlimit (70.f, 300.f, std::sqrt (peakHz[0] * peakHz[3])), nullptr);
        if (scanCount[kit::dSnare] > 0 && scanCount[kit::dHats] > 0) t.setProperty ("xoHigh", juce::jlimit (2500.f, 9000.f, std::sqrt (peakHz[5] * peakHz[10])), nullptr);
    }
    else if (scanCount[kit::rowDrum (mode, 0)] > 0)
    {
        // the drum's BODY and CLICK follow the scan
        const int f0 = kit::firstOf (mode);
        float body = peakHz[f0], click = peakHz[f0 + 2];
        if (mode == 3) { body = apvts.getRawParameterValue ("bodyHz")->load(); click = peakHz[f0 + 2] * 0.75f; }
        if (auto* p = apvts.getParameter ("bodyHz")) p->setValueNotifyingHost (p->convertTo0to1 (body));
        if (auto* p = apvts.getParameter ("clickHz")) p->setValueNotifyingHost (p->convertTo0to1 (juce::jlimit (1000.f, 16000.f, click)));
        t.setProperty ("snap_" + juce::String (mode), juce::String (body) + "," + juce::String (click), nullptr);
    }
    if (onScanFinished) onScanFinished();
}

juce::AudioProcessorEditor* ImpactProcessor::createEditor() { return new ImpactEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ImpactProcessor(); }
