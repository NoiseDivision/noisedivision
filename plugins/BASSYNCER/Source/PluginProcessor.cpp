#include "PluginProcessor.h"
#include "PluginEditor.h"

using APF = juce::AudioParameterFloat; using APB = juce::AudioParameterBool; using APC = juce::AudioParameterChoice;

static juce::NormalisableRange<float> logRange (float lo, float hi, float centre)
{
    juce::NormalisableRange<float> r (lo, hi); r.setSkewForCentre (centre); return r;
}

juce::AudioProcessorValueTreeState::ParameterLayout BassyncerProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    auto pct = juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; });
    auto db = juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " dB"; });
    auto hz = juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v < 20 ? juce::String ("OFF") : juce::String (juce::roundToInt (v)) + " Hz"; });
    auto ms = juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " ms"; });
    auto x = juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String::fromUTF8 ("\xc3\x97") + juce::String (v, v < 10 ? 2 : 1); });
    l.add (std::make_unique<APC> (juce::ParameterID { "mode", 1 }, "Mode", juce::StringArray { "MIX", "FOCUS" }, 0));
    l.add (std::make_unique<APB> (juce::ParameterID { "hq", 1 }, "HQ (look-ahead)", false));
    l.add (std::make_unique<APC> (juce::ParameterID { "pitchSrc", 1 }, "Pitch from", juce::StringArray { "AUTO", "MIDI", "AUDIO" }, 0));
    // where the other basses come from: the sidechains, or LINK (an instance on each bass track)
    l.add (std::make_unique<APC> (juce::ParameterID { "source", 1 }, "Source", juce::StringArray { "SIDECHAIN", "LINK" }, 1));
    l.add (std::make_unique<APC> (juce::ParameterID { "role", 1 }, "Link role", juce::StringArray { "MAIN", "SUB", "LOW", "BODY", "AIR" }, 0));
    juce::StringArray groups; for (int g = 1; g <= bs::kGroups; ++g) groups.add (juce::String (g));
    l.add (std::make_unique<APC> (juce::ParameterID { "group", 1 }, "Link group", groups, 0));
    // tracks sharing a role (LINK): MATCH levels them toward the role's average energy; BEST lets each keep the
    // harmonics where it is the strongest
    l.add (std::make_unique<APF> (juce::ParameterID { "lmatch", 1 }, "Shared roles: match", juce::NormalisableRange<float> (0.0f, 100.0f), 100.0f, pct));
    l.add (std::make_unique<APF> (juce::ParameterID { "lbest", 1 }, "Shared roles: best", juce::NormalisableRange<float> (0.0f, 100.0f), 50.0f, pct));
    // SIDECHAIN: each sidechain input's role (several may share one, as in LINK), and its own tuning
    {
        const char* defRole[] = { "SUB", "LOW", "BODY", "AIR" }; const juce::StringArray roles { "MAIN", "SUB", "LOW", "BODY", "AIR" };
        for (int n = 1; n <= 4; ++n)
        {
            const juce::String sc ("sc" + juce::String (n)), nm ("Sidechain " + juce::String (n));
            l.add (std::make_unique<APC> (juce::ParameterID { sc + "role", 1 }, nm + " role", roles, roles.indexOf (defRole[n - 1])));
            l.add (std::make_unique<APF> (juce::ParameterID { sc + "bal", 1 }, nm + " balance in role", juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, db));
            for (int h = 1; h <= bs::kHarm; ++h)
            {
                l.add (std::make_unique<APF> (juce::ParameterID { sc + "heq" + juce::String (h), 1 }, nm + " harmonic " + juce::String (h) + " EQ", juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, db));
                l.add (std::make_unique<APF> (juce::ParameterID { sc + "hw" + juce::String (h), 1 }, nm + " harmonic " + juce::String (h) + " width", logRange (0.25f, 4.0f, 1.0f), 1.0f));
            }
            for (int b = 1; b <= bs::kFree; ++b)
            {
                const juce::String k (b);
                l.add (std::make_unique<APB> (juce::ParameterID { sc + "fbOn" + k, 1 }, nm + " band " + k + " on", false));
                l.add (std::make_unique<APF> (juce::ParameterID { sc + "fbF" + k, 1 }, nm + " band " + k + " freq", logRange (20.0f, 4000.0f, 200.0f), 60.0f * (float) b, hz));
                l.add (std::make_unique<APF> (juce::ParameterID { sc + "fbG" + k, 1 }, nm + " band " + k + " gain", juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, db));
                l.add (std::make_unique<APF> (juce::ParameterID { sc + "fbQ" + k, 1 }, nm + " band " + k + " Q", logRange (0.3f, 8.0f, 1.5f), 1.0f));
            }
        }
    }
    // this track's place in its role (LINK, TUNE): its blend against the role's other tracks, and its EQ at each harmonic
    l.add (std::make_unique<APF> (juce::ParameterID { "bal", 1 }, "Balance in role", juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, db));
    auto wd = juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String::fromUTF8 ("\xc3\x97") + juce::String (v, 2); });
    for (int h = 1; h <= bs::kHarm; ++h)
    {
        l.add (std::make_unique<APF> (juce::ParameterID { "heq" + juce::String (h), 1 }, "Harmonic " + juce::String (h) + " EQ", juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, db));
        l.add (std::make_unique<APF> (juce::ParameterID { "hw" + juce::String (h), 1 }, "Harmonic " + juce::String (h) + " width", logRange (0.25f, 4.0f, 1.0f), 1.0f, wd));
    }
    // free bands (TUNE): at fixed frequencies, not following the note
    for (int b = 1; b <= bs::kFree; ++b)
    {
        const juce::String n (b);
        l.add (std::make_unique<APB> (juce::ParameterID { "fbOn" + n, 1 }, "Band " + n + " on", false));
        l.add (std::make_unique<APF> (juce::ParameterID { "fbF" + n, 1 }, "Band " + n + " freq", logRange (20.0f, 4000.0f, 200.0f), 60.0f * (float) b, hz));
        l.add (std::make_unique<APF> (juce::ParameterID { "fbG" + n, 1 }, "Band " + n + " gain", juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, db));
        l.add (std::make_unique<APF> (juce::ParameterID { "fbQ" + n, 1 }, "Band " + n + " Q", logRange (0.3f, 8.0f, 1.5f), 1.0f));
    }
    // MIX
    const float lo[] = { 1.0f, 1.5f, 2.0f, 4.0f }, hi[] = { 4.0f, 8.0f, 16.0f, 48.0f }, def[] = { 1.5f, 3.5f, 8.0f, 24.0f }, mid[] = { 1.7f, 3.5f, 7.0f, 16.0f };
    for (int k = 0; k < bs::kHandovers; ++k)
        l.add (std::make_unique<APF> (juce::ParameterID { "h" + juce::String (k + 1), 1 }, "Handover " + juce::String (k + 1), logRange (lo[k], hi[k], mid[k]), def[k], x));
    l.add (std::make_unique<APF> (juce::ParameterID { "glide", 1 }, "Glide", logRange (0.0f, 200.0f, 20.0f), 8.0f, ms));
    l.add (std::make_unique<APF> (juce::ParameterID { "monoMix", 1 }, "Mono below (MIX)", logRange (0.0f, 300.0f, 80.0f), 62.0f, hz));
    l.add (std::make_unique<APF> (juce::ParameterID { "even", 1 }, "Even notes amount", juce::NormalisableRange<float> (0.0f, 100.0f), 60.0f, pct));
    l.add (std::make_unique<APB> (juce::ParameterID { "evenOn", 1 }, "Even notes", false));
    l.add (std::make_unique<APB> (juce::ParameterID { "phaseAuto", 1 }, "Phase auto", true));
    l.add (std::make_unique<APF> (juce::ParameterID { "outMix", 1 }, "Output (MIX)", juce::NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f, db));
    // GLUE: one compressor on the whole stack (MIX), on the low end (FOCUS)
    l.add (std::make_unique<APF> (juce::ParameterID { "glue", 1 }, "Glue (MIX)", juce::NormalisableRange<float> (0.0f, 100.0f), 0.0f, pct));
    l.add (std::make_unique<APC> (juce::ParameterID { "glueStyle", 1 }, "Glue style (MIX)", juce::StringArray { "SUBTLE", "MEDIUM", "PUNCH" }, 1));
    l.add (std::make_unique<APF> (juce::ParameterID { "glueF", 1 }, "Glue (FOCUS)", juce::NormalisableRange<float> (0.0f, 100.0f), 0.0f, pct));
    l.add (std::make_unique<APC> (juce::ParameterID { "glueFStyle", 1 }, "Glue style (FOCUS)", juce::StringArray { "SUBTLE", "MEDIUM", "PUNCH" }, 1));
    for (int i = 0; i < bs::kLayers; ++i)
    {
        static const char* inName[] = { "SUB / SC1", "LOW / SC2", "BODY / SC3", "MAIN", "AIR / SC4" };
        const juce::String n (inName[i]), id (i);
        l.add (std::make_unique<APF> (juce::ParameterID { "lvl" + id, 1 }, n + " level", juce::NormalisableRange<float> (-30.0f, 12.0f, 0.1f), 0.0f, db));
        l.add (std::make_unique<APF> (juce::ParameterID { "fol" + id, 1 }, n + " follow", juce::NormalisableRange<float> (0.0f, 100.0f), 0.0f, pct));
        l.add (std::make_unique<APB> (juce::ParameterID { "solo" + id, 1 }, n + " solo", false));
        l.add (std::make_unique<APB> (juce::ParameterID { "mute" + id, 1 }, n + " mute", false));
        l.add (std::make_unique<APB> (juce::ParameterID { "flip" + id, 1 }, n + " polarity", false));
    }
    // FOCUS
    l.add (std::make_unique<APC> (juce::ParameterID { "style", 1 }, "Style", juce::StringArray { "PUNCHY", "SMOOTH" }, 0));
    l.add (std::make_unique<APF> (juce::ParameterID { "contrast", 1 }, "Contrast", juce::NormalisableRange<float> (-100.0f, 100.0f), 35.0f, pct));
    l.add (std::make_unique<APF> (juce::ParameterID { "lgain", 1 }, "Low-end gain", juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, db));
    l.add (std::make_unique<APF> (juce::ParameterID { "transF", 1 }, "Transient", juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, db));
    l.add (std::make_unique<APF> (juce::ParameterID { "susF", 1 }, "Sustain", juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, db));
    l.add (std::make_unique<APC> (juce::ParameterID { "regMode", 1 }, "Region", juce::StringArray { "AUTO", "MANUAL" }, 0));
    l.add (std::make_unique<APC> (juce::ParameterID { "edgeF", 1 }, "Region edges", juce::StringArray { "SHARP", "SOFT" }, 0));
    l.add (std::make_unique<APF> (juce::ParameterID { "regLo", 1 }, "Region low", logRange (20.0f, 300.0f, 60.0f), 20.0f, hz));
    l.add (std::make_unique<APF> (juce::ParameterID { "regHi", 1 }, "Region high", logRange (20.0f, 300.0f, 60.0f), 120.0f, hz));
    l.add (std::make_unique<APF> (juce::ParameterID { "tighten", 1 }, "Tighten", juce::NormalisableRange<float> (0.0f, 100.0f), 40.0f, pct));
    l.add (std::make_unique<APF> (juce::ParameterID { "evenF", 1 }, "Even notes (FOCUS)", juce::NormalisableRange<float> (0.0f, 100.0f), 70.0f, pct));
    l.add (std::make_unique<APF> (juce::ParameterID { "clean", 1 }, "Clean mud", juce::NormalisableRange<float> (0.0f, 100.0f), 50.0f, pct));
    l.add (std::make_unique<APF> (juce::ParameterID { "monoF", 1 }, "Mono below (FOCUS)", logRange (0.0f, 300.0f, 80.0f), 80.0f, hz));
    l.add (std::make_unique<APF> (juce::ParameterID { "outF", 1 }, "Output (FOCUS)", juce::NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f, db));
    l.add (std::make_unique<APB> (juce::ParameterID { "match", 1 }, "Gain match", true));
    l.add (std::make_unique<APB> (juce::ParameterID { "delta", 1 }, "Delta", false));
    l.add (std::make_unique<APB> (juce::ParameterID { "soloF", 1 }, "Region solo", false));
    return l;
}

BassyncerProcessor::BassyncerProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input (TOP)", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                          .withInput ("Sidechain 1 (SUB)", juce::AudioChannelSet::stereo(), true)
                          .withInput ("Sidechain 2 (LOW)", juce::AudioChannelSet::stereo(), true)
                          .withInput ("Sidechain 3 (BODY)", juce::AudioChannelSet::stereo(), true)
                          .withInput ("Sidechain 4 (AIR)", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "BASSYNCER", createLayout())
{
    for (auto& c : connected) c = false;
    apvts.state.setProperty ("presetName", "Default", nullptr);
    link.claim ((std::uint64_t) juce::Random::getSystemRandom().nextInt64() ^ (std::uint64_t) juce::Time::getHighResolutionTicks());
    // SIDECHAIN: one engine per input (in layer order: SC1, SC2, SC3, main, SC4) on this plugin's own board; slot i = input i
    scBoard = std::make_unique<bs::LinkBoard> (bs::kLayers);
    scBoard->firstSlot = bs::kTop;
    for (int i = 0; i < bs::kLayers; ++i)
    {
        scEng[(size_t) i].useBoard (scBoard.get()); scEng[(size_t) i].claim ((std::uint64_t) (i + 1));
        scBoard->setName (i, i == bs::kTop ? "MAIN INPUT" : ("SIDECHAIN " + juce::String (busOfLayer (i))).toRawUTF8());
        if (i != bs::kTop) scTele[(size_t) i] = std::make_unique<bs::Telemetry>();
    }
    for (int h = 0; h < bs::kHarm; ++h) { heqParams[(size_t) h] = apvts.getRawParameterValue ("heq" + juce::String (h + 1)); hwParams[(size_t) h] = apvts.getRawParameterValue ("hw" + juce::String (h + 1)); }
    startTimerHz (20);                                  // (edits asked for from other tracks' TUNE views)
}

bool BassyncerProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet(), in = layouts.getMainInputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono()) return false;
    if (in != juce::AudioChannelSet::stereo() && in != juce::AudioChannelSet::mono()) return false;
    for (int b = 1; b < layouts.inputBuses.size(); ++b)
    {
        const auto s = layouts.inputBuses.getReference (b);
        if (! s.isDisabled() && s != juce::AudioChannelSet::stereo() && s != juce::AudioChannelSet::mono()) return false;
    }
    return true;
}

juce::String BassyncerProcessor::layerInputName (int layer) const
{
    const int b = busOfLayer (layer);
    return b == 0 ? juce::String ("MAIN INPUT") : "SIDECHAIN " + juce::String (b);
}

void BassyncerProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    hostBypass.prepare (sampleRate, juce::jmax (1, getMainBusNumInputChannels()), 0.25);
    fs = sampleRate;
    lastHq = param ("hq") > 0.5f; look = lastHq ? (int) std::lround (0.040 * fs) : 0;
    mix.prepare (fs, look); focus.prepare (fs, look); link.prepare (fs, look);
    for (auto& e : scEng) e.prepare (fs, look);
    scPos = 0; scQuiet.fill (0);
    setLatencySamples (latencyFor ((int) param ("mode")));
    silence.assign ((size_t) std::max (8192, samplesPerBlock), 0.0f);
    scratchL.assign ((size_t) std::max (8192, samplesPerBlock), 0.0f); scratchR.assign ((size_t) std::max (8192, samplesPerBlock), 0.0f);
    scTmpL.assign ((size_t) std::max (8192, samplesPerBlock), 0.0f); scTmpR.assign ((size_t) std::max (8192, samplesPerBlock), 0.0f);
    held.reset(); midiHz = 0; lastMode = -1;
}

void BassyncerProcessor::handleAsyncUpdate() { setLatencySamples (pendingLatency.load()); }

// another track's TUNE view asked this track to change its balance, a harmonic's EQ, or its mute: done here (the message
// thread), as if from its own controls, so it saves with this track and the host sees it
void BassyncerProcessor::timerCallback()
{
    const int s = link.slotIndex(); if (s < 0) return;
    auto& sl = bs::LinkBoard::get().slots[(size_t) s];
    const auto& ids = bs::tuneRequestIds();
    for (int i = 0; i < bs::kRequests; ++i)
    {
        const float v = sl.req[(size_t) i].exchange (-999.0f); if (v <= -900) continue;
        const juce::String id (ids[(size_t) i]);
        setParamValue (id == "mute" ? "mute" + juce::String (bs::roleLayer ((int) param ("role"))) : id, v);
    }
}

// set a value of a track in this group: this track's own parameter, or a request to the track that owns it
void BassyncerProcessor::setTrackValue (int slot, const juce::String& what, float v)
{
    if (slot < 0) return;
    if (! isLink())
    {   // SIDECHAIN: slot = input (layer order); the main input's tuning is the plain parameters, a sidechain's "scN..."
        if (slot >= bs::kLayers) return;
        if (what == "mute") { setParamValue ("mute" + juce::String (slot), v); return; }
        setParamValue (slot == bs::kTop ? what : "sc" + juce::String (busOfLayer (slot)) + what, v);
        return;
    }
    if (slot == link.slotIndex())
    {
        if (what == "mute") setParamValue ("mute" + juce::String (bs::roleLayer ((int) param ("role"))), v);
        else setParamValue (what, v);
        return;
    }
    auto& sl = bs::LinkBoard::get().slots[(size_t) slot];
    const auto& ids = bs::tuneRequestIds();
    for (int i = 0; i < bs::kRequests; ++i) if (what == juce::String (ids[(size_t) i])) { sl.req[(size_t) i] = v; return; }
}

void BassyncerProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    ::nd::cleanInput (buffer);
    hostBypass.bypass (buffer, getMainBusNumInputChannels(), getTotalNumOutputChannels(), getLatencySamples());
}

void BassyncerProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals nd;
    ::nd::cleanInput (buffer);                                        // a NaN or infinity from upstream must not get stuck in here
    hostBypass.push (buffer, getMainBusNumInputChannels());
    bs::LinkBoard::patience().store (isNonRealtime() ? 5000u : 400u);
    const int n = buffer.getNumSamples(); if (n == 0) return;
    if ((int) scratchL.size() < n) { scratchL.resize ((size_t) n); scratchR.resize ((size_t) n); silence.resize ((size_t) n); scTmpL.resize ((size_t) n); scTmpR.resize ((size_t) n); }   // (a host that sends a larger block than promised)
    const int mode = (int) param ("mode");
    const bool hq = param ("hq") > 0.5f;
    if (hq != lastHq)
    {
        lastHq = hq; look = hq ? (int) std::lround (0.040 * fs) : 0;
        mix.setLookahead (look); focus.setLookahead (look); link.setLookahead (look); for (auto& e : scEng) e.setLookahead (look);
        pendingLatency = latencyFor (mode); triggerAsyncUpdate();
    }
    const bool linked = mode == 0 && param ("source") > 0.5f;
    if (mode != lastMode && lastMode >= 0) { pendingLatency = latencyFor (mode); triggerAsyncUpdate(); }   // (FOCUS has the linear-phase band's latency too)
    if (mode != lastMode || linked != lastLinked) { mix.reset(); focus.reset(); link.reset(); for (auto& e : scEng) e.reset(); lastMode = mode; lastLinked = linked; }
    if (! linked) link.unpublish();
    // the song position (LINK compares readings from different tracks against it; stopped, the turns hold)
    double songPos = -1;
    if (linked) if (auto* ph = getPlayHead()) if (auto pos = ph->getPosition()) if (pos->getIsPlaying()) if (auto ts = pos->getTimeInSamples()) songPos = (double) *ts;

    // the inputs: main = TOP; the sidechains (if the host connected them) = SUB, LOW, BODY, AIR
    const auto mainIn = getBusBuffer (buffer, true, 0);
    const float* in[bs::kLayers][2] {};
    for (int i = 0; i < bs::kLayers; ++i)
    {
        const int b = busOfLayer (i);
        auto* bus = getBus (true, b);
        if (bus == nullptr || ! bus->isEnabled() || bus->getNumberOfChannels() == 0) { connected[(size_t) i] = false; continue; }
        auto bb = getBusBuffer (buffer, true, b);
        if (bb.getNumChannels() == 0) { connected[(size_t) i] = false; continue; }
        connected[(size_t) i] = true;
        in[i][0] = bb.getReadPointer (0); in[i][1] = bb.getNumChannels() > 1 ? bb.getReadPointer (1) : bb.getReadPointer (0);
    }
    if (in[bs::kTop][0] == nullptr) { in[bs::kTop][0] = silence.data(); in[bs::kTop][1] = silence.data(); connected[bs::kTop] = true; }

    bs::MixParams mp; bs::FocusParams fp;
    for (int k = 0; k < bs::kHandovers; ++k) mp.ratio[(size_t) k] = param (("h" + juce::String (k + 1)).toRawUTF8());
    mp.glideMs = param ("glide"); mp.monoHz = param ("monoMix") < 20 ? 0.0f : param ("monoMix"); mp.even = param ("even") / 100.0f; mp.evenOn = param ("evenOn") > 0.5f;
    mp.phaseAuto = param ("phaseAuto") > 0.5f; mp.outDb = param ("outMix"); mp.pitchSource = (int) param ("pitchSrc");
    mp.glue = param ("glue") / 100.0f; mp.glueStyle = (int) param ("glueStyle");
    for (int i = 0; i < bs::kLayers; ++i)
    {
        const juce::String id (i);
        mp.levelDb[(size_t) i] = param (("lvl" + id).toRawUTF8()); mp.follow[(size_t) i] = param (("fol" + id).toRawUTF8()) / 100.0f;
        mp.solo[(size_t) i] = param (("solo" + id).toRawUTF8()) > 0.5f; mp.mute[(size_t) i] = param (("mute" + id).toRawUTF8()) > 0.5f; mp.flip[(size_t) i] = param (("flip" + id).toRawUTF8()) > 0.5f;
    }
    fp.punchy = (int) param ("style") == 0; fp.contrast = param ("contrast") / 100.0f; fp.tighten = param ("tighten") / 100.0f; fp.even = param ("evenF") / 100.0f;
    fp.clean = param ("clean") / 100.0f; fp.monoHz = param ("monoF") < 20 ? 0.0f : param ("monoF"); fp.outDb = param ("outF"); fp.gainMatch = param ("match") > 0.5f; fp.delta = param ("delta") > 0.5f; fp.solo = param ("soloF") > 0.5f;
    fp.lowGainDb = param ("lgain"); fp.transDb = param ("transF"); fp.susDb = param ("susF");
    fp.manualRegion = param ("regMode") > 0.5f; fp.softEdge = param ("edgeF") > 0.5f; fp.regLo = param ("regLo"); fp.regHi = param ("regHi");
    fp.pitchSource = mp.pitchSource; fp.glue = param ("glueF") / 100.0f; fp.glueStyle = (int) param ("glueFStyle");

    bs::TuneParams tuneNow; tuneNow.bal = param ("bal");
    for (int h = 0; h < bs::kHarm; ++h) { tuneNow.heq[(size_t) h] = heqParams[(size_t) h]->load(); tuneNow.hw[(size_t) h] = hwParams[(size_t) h]->load(); }
    for (int b = 0; b < bs::kFree; ++b) { const juce::String n (b + 1); tuneNow.fbOn[(size_t) b] = param (("fbOn" + n).toRawUTF8()) > 0.5f; tuneNow.fbF[(size_t) b] = param (("fbF" + n).toRawUTF8()); tuneNow.fbG[(size_t) b] = param (("fbG" + n).toRawUTF8()); tuneNow.fbQ[(size_t) b] = param (("fbQ" + n).toRawUTF8()); }
    // each sidechain's tuning (SIDECHAIN)
    if (! linked && mode == 0)
        for (int i : { 0, 1, 2, 4 })
        {
            const juce::String sc ("sc" + juce::String (busOfLayer (i))); auto& tpi = scTune[(size_t) i];
            tpi.bal = param ((sc + "bal").toRawUTF8());
            for (int h = 0; h < bs::kHarm; ++h) { tpi.heq[(size_t) h] = param ((sc + "heq" + juce::String (h + 1)).toRawUTF8()); tpi.hw[(size_t) h] = param ((sc + "hw" + juce::String (h + 1)).toRawUTF8()); }
            for (int b = 0; b < bs::kFree; ++b) { const juce::String k (b + 1); tpi.fbOn[(size_t) b] = param ((sc + "fbOn" + k).toRawUTF8()) > 0.5f; tpi.fbF[(size_t) b] = param ((sc + "fbF" + k).toRawUTF8()); tpi.fbG[(size_t) b] = param ((sc + "fbG" + k).toRawUTF8()); tpi.fbQ[(size_t) b] = param ((sc + "fbQ" + k).toRawUTF8()); }
        }
    // in sections between MIDI events, so a new note moves the handovers on its own sample
    int pos = 0;
    auto run = [&] (int upto)
    {
        const int len = upto - pos; if (len <= 0) return;
        if (linked)
        {
            link.process (in[bs::kTop][0] + pos, in[bs::kTop][1] + pos, len, scratchL.data() + pos, scratchR.data() + pos, midiHz,
                          (int) param ("role"), (int) param ("group"), mp, param ("lmatch") / 100.0f, param ("lbest") / 100.0f, tuneNow, songPos >= 0 ? songPos + pos : -1.0, tele);
        }
        else if (mode == 0)
        {
            // SIDECHAIN: each input is a track of the stack (its role from its own selector; the main input is MAIN),
            // all in this instance, against this plugin's own sample count (so it aligns with the song stopped too)
            bool anySolo = false; for (int i = 0; i < bs::kLayers; ++i) anySolo = anySolo || (in[i][0] != nullptr && mp.solo[(size_t) i]);
            std::fill (scratchL.begin() + pos, scratchL.begin() + pos + len, 0.0f); std::fill (scratchR.begin() + pos, scratchR.begin() + pos + len, 0.0f);
            for (int i : { bs::kTop, 0, 1, 2, 4 })
            {
                auto& eng = scEng[(size_t) i];
                if (in[i][0] == nullptr) { eng.unpublish(); continue; }
                {   // an input silent for half a second rests (no CPU; its turn and readings are kept for when it plays again)
                    float pk = 0; for (int c = 0; c < 2; ++c) pk = std::max (pk, juce::FloatVectorOperations::findMaximum (in[i][c] + pos, len)), pk = std::max (pk, -juce::FloatVectorOperations::findMinimum (in[i][c] + pos, len));
                    auto& q = scQuiet[(size_t) i]; q = pk < 1.0e-5f ? q + len : 0;
                    if (i != bs::kTop && q > (int) (0.5 * getSampleRate()) + 2 * getLatencySamples()) { eng.unpublish(); continue; }
                }
                const int role = i == bs::kTop ? 0 : (int) param (("sc" + juce::String (busOfLayer (i)) + "role").toRawUTF8());
                const int layer = bs::roleLayer (role);
                bs::MixParams own = mp;                                         // (this input's level, follow, mute, polarity at its role's layer)
                own.levelDb[(size_t) layer] = mp.levelDb[(size_t) i]; own.follow[(size_t) layer] = mp.follow[(size_t) i];
                own.mute[(size_t) layer] = mp.mute[(size_t) i] || (anySolo && ! mp.solo[(size_t) i]); own.flip[(size_t) layer] = mp.flip[(size_t) i];
                eng.process (in[i][0] + pos, in[i][1] + pos, len, scTmpL.data(), scTmpR.data(), midiHz, role, 0, own,
                             param ("lmatch") / 100.0f, param ("lbest") / 100.0f, i == bs::kTop ? tuneNow : scTune[(size_t) i], scPos + pos, i == bs::kTop ? tele : *scTele[(size_t) i]);
                juce::FloatVectorOperations::add (scratchL.data() + pos, scTmpL.data(), len);
                juce::FloatVectorOperations::add (scratchR.data() + pos, scTmpR.data(), len);
            }
        }
        else focus.process (in[bs::kTop][0] + pos, in[bs::kTop][1] + pos, len, scratchL.data() + pos, scratchR.data() + pos, midiHz, fp, tele);
        pos = upto;
    };
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        run (juce::jlimit (0, n, meta.samplePosition));
        if (m.isNoteOn()) held.set ((size_t) m.getNoteNumber());
        else if (m.isNoteOff()) held.reset ((size_t) m.getNoteNumber());
        else if (m.isAllNotesOff() || m.isAllSoundOff()) held.reset();
        midiHz = 0; for (int k = 0; k < 128; ++k) if (held.test ((size_t) k)) { midiHz = bs::midiToHz (k); break; }   // the lowest held note
    }
    run (n);
    midi.clear();
    scPos += n;

    auto out = getBusBuffer (buffer, false, 0);
    for (int c = 0; c < out.getNumChannels(); ++c) juce::FloatVectorOperations::copy (out.getWritePointer (c), c == 0 ? scratchL.data() : scratchR.data(), n);
    if (out.getNumChannels() == 1) juce::FloatVectorOperations::addWithMultiply (out.getWritePointer (0), scratchR.data(), 1.0f, n), juce::FloatVectorOperations::multiply (out.getWritePointer (0), 0.5f, n);
    (void) mainIn;
}

//============================================================================== state
void BassyncerProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}
void BassyncerProcessor::setStateInformation (const void* d, int size)
{
    if (auto xml = getXmlFromBinary (d, size))
        if (xml->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

//============================================================================== presets
void BassyncerProcessor::setParamValue (const juce::String& id, float realValue)
{
    if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (realValue));
}

const std::vector<BassyncerProcessor::Factory>& BassyncerProcessor::factoryPresets()
{
    static const std::vector<Factory> f {
        { "Default", "MIX", {} },
        { "Reese stack", "MIX", { { "h1", 1.5f }, { "h2", 3.5f }, { "h3", 8.0f }, { "h4", 24.0f }, { "fol0", 70.0f }, { "monoMix", 62.0f }, { "glue", 40.0f } } },
        { "808 + growl", "MIX", { { "h1", 2.5f }, { "glide", 25.0f }, { "monoMix", 90.0f }, { "evenOn", 1.0f }, { "even", 50.0f } } },
        { "Clean sub under", "MIX", { { "h1", 1.25f }, { "evenOn", 1.0f }, { "even", 80.0f }, { "monoMix", 80.0f }, { "fol0", 40.0f } } },
        { "Wide top", "MIX", { { "h1", 2.0f }, { "monoMix", 120.0f } } },
        { "Master tight", "FOCUS", { { "style", 0.0f }, { "contrast", -15.0f }, { "lgain", 1.5f }, { "tighten", 40.0f }, { "transF", 1.5f }, { "susF", 0.0f }, { "evenF", 70.0f }, { "clean", 50.0f }, { "monoF", 80.0f }, { "match", 1.0f }, { "edgeF", 1.0f } } },
        { "Master smooth", "FOCUS", { { "style", 1.0f }, { "contrast", -15.0f }, { "lgain", 1.5f }, { "tighten", 40.0f }, { "transF", 1.5f }, { "susF", 0.0f }, { "evenF", 70.0f }, { "clean", 50.0f }, { "monoF", 80.0f }, { "match", 1.0f }, { "edgeF", 1.0f } } },
        { "Warmer", "FOCUS", { { "style", 1.0f }, { "contrast", 78.0f }, { "lgain", 1.4f }, { "tighten", 20.0f }, { "transF", 0.0f }, { "susF", 0.5f }, { "evenF", 60.0f }, { "clean", 30.0f }, { "monoF", 80.0f }, { "match", 1.0f }, { "edgeF", 1.0f }, { "regMode", 1.0f }, { "regLo", 29.0f }, { "regHi", 182.0f } } },
        { "Tight Low End", "FOCUS", { { "style", 0.0f }, { "contrast", -14.0f }, { "lgain", 1.2f }, { "tighten", 60.0f }, { "transF", 0.5f }, { "susF", -0.5f }, { "evenF", 70.0f }, { "clean", 60.0f }, { "monoF", 90.0f }, { "match", 1.0f }, { "edgeF", 1.0f }, { "regMode", 1.0f }, { "regLo", 20.0f }, { "regHi", 169.0f } } },
        { "Glue", "FOCUS", { { "style", 1.0f }, { "contrast", -68.0f }, { "lgain", 0.3f }, { "tighten", 30.0f }, { "transF", 0.0f }, { "susF", 0.0f }, { "evenF", 80.0f }, { "clean", 40.0f }, { "monoF", 80.0f }, { "match", 1.0f }, { "edgeF", 1.0f }, { "regMode", 1.0f }, { "regLo", 20.0f }, { "regHi", 182.0f } } },
        { "Punchy", "FOCUS", { { "style", 0.0f }, { "contrast", 43.0f }, { "lgain", 1.4f }, { "tighten", 50.0f }, { "transF", 1.5f }, { "susF", -0.5f }, { "evenF", 60.0f }, { "clean", 50.0f }, { "monoF", 90.0f }, { "match", 1.0f }, { "edgeF", 1.0f }, { "regMode", 1.0f }, { "regLo", 29.0f }, { "regHi", 178.0f } } },
        { "Even", "FOCUS", { { "style", 1.0f }, { "contrast", -29.0f }, { "lgain", -1.8f }, { "tighten", 30.0f }, { "transF", 0.0f }, { "susF", 0.0f }, { "evenF", 85.0f }, { "clean", 40.0f }, { "monoF", 80.0f }, { "match", 1.0f }, { "edgeF", 1.0f }, { "regMode", 1.0f }, { "regLo", 20.0f }, { "regHi", 140.0f } } },
        { "Sub", "FOCUS", { { "style", 1.0f }, { "contrast", -17.0f }, { "lgain", 1.3f }, { "tighten", 20.0f }, { "transF", 0.0f }, { "susF", 0.0f }, { "evenF", 75.0f }, { "clean", 20.0f }, { "monoF", 60.0f }, { "match", 1.0f }, { "edgeF", 0.0f }, { "regMode", 1.0f }, { "regLo", 20.0f }, { "regHi", 49.0f } } },
        { "Blend", "FOCUS", { { "style", 1.0f }, { "contrast", -51.0f }, { "lgain", 1.2f }, { "tighten", 30.0f }, { "transF", 0.0f }, { "susF", 0.5f }, { "evenF", 70.0f }, { "clean", 45.0f }, { "monoF", 100.0f }, { "match", 1.0f }, { "edgeF", 1.0f }, { "regMode", 1.0f }, { "regLo", 38.0f }, { "regHi", 239.0f } } },
        { "Kick revive", "FOCUS", { { "style", 0.0f }, { "contrast", 25.0f }, { "lgain", 1.4f }, { "tighten", 50.0f }, { "transF", 2.0f }, { "susF", -1.0f }, { "evenF", 50.0f }, { "clean", 50.0f }, { "monoF", 100.0f }, { "match", 1.0f }, { "edgeF", 1.0f }, { "regMode", 1.0f }, { "regLo", 20.0f }, { "regHi", 112.0f } } },
        { "Snare control", "FOCUS", { { "style", 0.0f }, { "contrast", -46.0f }, { "lgain", 3.8f }, { "tighten", 30.0f }, { "transF", -0.5f }, { "susF", 0.0f }, { "evenF", 40.0f }, { "clean", 20.0f }, { "monoF", 80.0f }, { "match", 1.0f }, { "edgeF", 0.0f }, { "regMode", 1.0f }, { "regLo", 120.0f }, { "regHi", 300.0f } } },
        { "Snare punch", "FOCUS", { { "style", 0.0f }, { "contrast", 60.0f }, { "lgain", 3.8f }, { "tighten", 40.0f }, { "transF", 1.5f }, { "susF", -0.5f }, { "evenF", 40.0f }, { "clean", 20.0f }, { "monoF", 80.0f }, { "match", 1.0f }, { "edgeF", 0.0f }, { "regMode", 1.0f }, { "regLo", 120.0f }, { "regHi", 300.0f } } },
        { "Pop", "FOCUS", { { "style", 0.0f }, { "contrast", 43.0f }, { "lgain", 1.3f }, { "tighten", 40.0f }, { "transF", 1.0f }, { "susF", 0.0f }, { "evenF", 65.0f }, { "clean", 45.0f }, { "monoF", 90.0f }, { "match", 1.0f }, { "edgeF", 1.0f }, { "regMode", 1.0f }, { "regLo", 30.0f }, { "regHi", 210.0f } } },
    };
    return f;
}

juce::File BassyncerProcessor::userPresetDir()
{
    auto d = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
#if JUCE_MAC
                 .getChildFile ("Application Support")
#endif
                 .getChildFile ("BASSYNCER").getChildFile ("Presets");
    d.createDirectory();
    return d;
}

juce::StringArray BassyncerProcessor::userPresetNames() const
{
    juce::StringArray s;
    for (const auto& f : userPresetDir().findChildFiles (juce::File::findFiles, false, "*.bspreset")) s.add (f.getFileNameWithoutExtension());
    s.sortNatural(); return s;
}

void BassyncerProcessor::loadPreset (const juce::String& name)
{
    for (const auto& p : factoryPresets())
        if (p.name == name)
        {
            // every preset starts from the defaults, so nothing from the last one lingers (the mode is part of it)
            for (auto* prm : getParameters()) if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm)) if (r->paramID != "hq" && r->paramID != "pitchSrc" && r->paramID != "source" && r->paramID != "role" && r->paramID != "group" && r->paramID != "bal" && ! r->paramID.startsWith ("heq") && ! r->paramID.startsWith ("hw") && ! r->paramID.startsWith ("fb") && ! r->paramID.startsWith ("sc")) r->setValueNotifyingHost (r->getDefaultValue());
            setParamValue ("mode", p.mode == "FOCUS" ? 1.0f : 0.0f);
            for (const auto& [id, v] : p.values) setParamValue (id, v);
            apvts.state.setProperty ("presetName", name, nullptr);
            return;
        }
    const auto file = userPresetDir().getChildFile (name + ".bspreset");
    if (auto xml = juce::XmlDocument::parse (file))
    {
        auto tree = juce::ValueTree::fromXml (*xml);
        for (int i = 0; i < tree.getNumChildren(); ++i)
        {
            const auto c = tree.getChild (i);
            const auto id = c["id"].toString();
            if (id == "soloF" || id == "source" || id == "role" || id == "group" || id == "bal" || id.startsWith ("heq") || id.startsWith ("hw") || id.startsWith ("fb") || id.startsWith ("sc")) continue;   // (a track's tuning stays with it)      // (where this instance sits is the track's, not the preset's)
            if (c.hasProperty ("id") && c.hasProperty ("value")) setParamValue (id, (float) c["value"]);
        }
        apvts.state.setProperty ("presetName", name, nullptr);
    }
}

bool BassyncerProcessor::saveUserPreset (const juce::String& requested)
{
    const auto name = juce::File::createLegalFileName (requested.trim());
    if (name.isEmpty()) return false;
    auto state = apvts.copyState();
    for (const char* prop : { "presetName", "uiScale" }) state.removeProperty (prop, nullptr);
    if (auto xml = state.createXml())
        if (xml->writeTo (userPresetDir().getChildFile (name + ".bspreset")))
        { apvts.state.setProperty ("presetName", name, nullptr); return true; }
    return false;
}

bool BassyncerProcessor::deleteUserPreset (const juce::String& name) { return userPresetDir().getChildFile (name + ".bspreset").deleteFile(); }

//============================================================================== A/B
void BassyncerProcessor::toggleAB()
{
    auto now = apvts.copyState();
    if (abIsB) slotB = now; else slotA = now;
    abIsB = ! abIsB;
    auto& next = abIsB ? slotB : slotA;
    if (next.isValid())
        for (int i = 0; i < next.getNumChildren(); ++i)
        {
            const auto c = next.getChild (i);
            if (c.hasProperty ("id") && c.hasProperty ("value")) setParamValue (c["id"].toString(), (float) c["value"]);
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new BassyncerProcessor(); }
