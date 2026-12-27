#include "PluginProcessor.h"
#ifndef TARE_NO_EDITOR
 #include "PluginEditor.h"
#endif

using F = juce::AudioParameterFloat; using B = juce::AudioParameterBool; using C = juce::AudioParameterChoice; using R = juce::NormalisableRange<float>;
static juce::ParameterID pid (const char* s) { return { s, 1 }; }

// MATCH PAIR: instances in the same process find each other here. A BEFORE writes its level; an AFTER reads it.
namespace
{
struct PairSlot { std::atomic<float> lufs { -200.0f }, plr { 0.0f }; std::atomic<bool> plrOk { false };   // plr: true peak over loudness going out of BEFORE
                  std::atomic<juce::uint32> stamp { 0 }; std::atomic<const void*> owner { nullptr };
                  tdiff::Ring ring; };                                                   // DIFFERENCE: what BEFORE sends into the chain
PairSlot& pairSlot (int i) { static PairSlot slots[8]; return slots[juce::jlimit (0, 7, i)]; }

juce::File settingsFile() { return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Noise Division").getChildFile ("TARE.settings"); }
// what a preset may set (everything else belongs to the track)
const char* const kPresetIds[] = { "polL", "polR", "swap", "mono", "dc", "panMode", "pan", "width", "bassOn", "bassHz", "bassMode", "bassDepth", "lowCut", "highCut",
                                    "bands", "bw1", "bw2", "bw3", "bw4", "bw5", "bxo1", "bxo2", "bxo3", "bxo4", "floor" };
}

void TareProcessor::DiffSearch::run()
{
    while (! threadShouldExit())
    {
        wait (250);
        if ((int) p.raw.role->load() == 2 && p.linked.load() && p.diff->sampleRate() > 0) p.diff->search (pairSlot ((int) p.raw.pair->load() - 1).ring);
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout TareProcessor::layout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    auto db = [] (float v, int) { return (v > 0 ? "+" : "") + juce::String (v, 1) + " dB"; };
    l.add (std::make_unique<F> (pid ("trim"), "Trim (in)", R (-24.0f, 24.0f, 0.1f), 0.0f, juce::AudioParameterFloatAttributes().withStringFromValueFunction (db)));
    l.add (std::make_unique<F> (pid ("gain"), "Gain (out)", R (-24.0f, 12.0f, 0.1f), 0.0f, juce::AudioParameterFloatAttributes().withStringFromValueFunction (db)));
    l.add (std::make_unique<F> (pid ("target"), "Target", R (-40.0f, 0.0f, 0.5f), -18.0f));
    l.add (std::make_unique<C> (pid ("meter"), "Meter", juce::StringArray { "Peak", "VU", "LUFS" }, 2));
    l.add (std::make_unique<B> (pid ("polL"), "Polarity left", false));
    l.add (std::make_unique<B> (pid ("polR"), "Polarity right", false));
    l.add (std::make_unique<B> (pid ("swap"), "Swap left and right", false));
    l.add (std::make_unique<B> (pid ("mono"), "Mono", false));
    l.add (std::make_unique<B> (pid ("mute"), "Mute", false));
    l.add (std::make_unique<B> (pid ("dc"), "DC filter", false));
    l.add (std::make_unique<C> (pid ("panMode"), "Pan mode", juce::StringArray { "Balance", "Stereo pan" }, 0));
    l.add (std::make_unique<F> (pid ("pan"), "Pan", R (-100.0f, 100.0f, 1.0f), 0.0f,
           juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { const int i = juce::roundToInt (v); return i == 0 ? juce::String ("C") : (i < 0 ? "L " + juce::String (-i) : "R " + juce::String (i)); })));
    l.add (std::make_unique<F> (pid ("width"), "Width", R (0.0f, 200.0f, 1.0f), 100.0f, juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; })));
    {   // BANDS: width by band, with the phase floor
        auto pct = juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; });
        auto hz = juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v >= 1000.0f ? juce::String (v / 1000.0f, v < 9950.0f ? 1 : 0) + " k" : juce::String (juce::roundToInt (v)); });
        l.add (std::make_unique<B> (pid ("bands"), "Width by band", false));
        const char* names[] = { "Width, lows", "Width, low mids", "Width, mids", "Width, upper mids", "Width, top" };
        for (int k = 0; k < 5; ++k) l.add (std::make_unique<F> (pid ((juce::String ("bw") + juce::String (k + 1)).toRawUTF8()), names[k], R (0.0f, 200.0f, 1.0f), 100.0f, pct));
        { R r (40.0f, 400.0f, 1.0f); r.setSkewForCentre (90.0f); l.add (std::make_unique<F> (pid ("bxo1"), "Band split, lows", r, 90.0f, hz)); }
        { R r (180.0f, 1500.0f, 1.0f); r.setSkewForCentre (500.0f); l.add (std::make_unique<F> (pid ("bxo2"), "Band split, mids", r, 500.0f, hz)); }
        { R r (700.0f, 6000.0f, 1.0f); r.setSkewForCentre (2000.0f); l.add (std::make_unique<F> (pid ("bxo3"), "Band split, upper mids", r, 2000.0f, hz)); }
        { R r (3000.0f, 18000.0f, 10.0f); r.setSkewForCentre (10000.0f); l.add (std::make_unique<F> (pid ("bxo4"), "Band split, top", r, 10000.0f, hz)); }
        l.add (std::make_unique<F> (pid ("floor"), "Phase floor", R (-0.55f, 0.5f, 0.05f), 0.0f, juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
              { return v < -0.525f ? juce::String ("off") : (v > 0.0249f ? "+" : (v < -0.0249f ? juce::String::fromUTF8 ("\xe2\x88\x92") : juce::String())) + juce::String (std::abs (v), 2); })));
    }
    l.add (std::make_unique<B> (pid ("bassOn"), "Bass mono", false));
    { R r (40.0f, 400.0f, 1.0f); r.setSkewForCentre (120.0f); l.add (std::make_unique<F> (pid ("bassHz"), "Bass mono below", r, 120.0f, juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " Hz"; }))); }
    l.add (std::make_unique<C> (pid ("bassMode"), "Bass mono from", juce::StringArray { "Sum", "Left", "Right", "Aligned", "Shelf" }, 0));
    l.add (std::make_unique<F> (pid ("bassDepth"), "Bass shelf depth", R (-24.0f, 0.0f, 0.5f), -12.0f, juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " dB"; })));
    { R r (15.0f, 500.0f, 1.0f); r.setSkewForCentre (80.0f); l.add (std::make_unique<F> (pid ("lowCut"), "Low cut", r, 15.0f, juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v < 19.5f ? juce::String ("Off") : juce::String (juce::roundToInt (v)) + " Hz"; }))); }
    { R r (1000.0f, 21000.0f, 10.0f); r.setSkewForCentre (6000.0f); l.add (std::make_unique<F> (pid ("highCut"), "High cut", r, 21000.0f, juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v > 20000.0f ? juce::String ("Off") : (v >= 10000.0f ? juce::String (v / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"); }))); }
    l.add (std::make_unique<F> (pid ("delay"), "Delay", R (-20.0f, 20.0f, 0.01f), 0.0f, juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return (v > 0 ? "+" : "") + juce::String (v, 2) + " ms"; })));
    l.add (std::make_unique<C> (pid ("role"), "Match pair", juce::StringArray { "Off", "Before", "After" }, 0));
    l.add (std::make_unique<juce::AudioParameterInt> (pid ("pair"), "Match pair number", 1, 8, 1));
    l.add (std::make_unique<B> (pid ("hold"), "Match hold", false));
    l.add (std::make_unique<B> (pid ("muteStop"), "Mute on stop", false));
    return l;
}

TareProcessor::TareProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true).withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                                       .withInput ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, &undo, "TARE", layout())
{
    auto g = [this] (const char* id) { return apvts.getRawParameterValue (id); };
    raw = { g ("trim"), g ("gain"), g ("target"), g ("meter"), g ("polL"), g ("polR"), g ("swap"), g ("mono"), g ("mute"), g ("dc"), g ("panMode"), g ("pan"), g ("width"), g ("bassOn"), g ("bassHz"), g ("bassMode"), g ("bassDepth"),
            g ("lowCut"), g ("highCut"), g ("delay"), g ("role"), g ("pair"), g ("hold"), g ("muteStop"),
            g ("bands"), { g ("bw1"), g ("bw2"), g ("bw3"), g ("bw4"), g ("bw5") }, { g ("bxo1"), g ("bxo2"), g ("bxo3"), g ("bxo4") }, g ("floor") };
    capM.assign (kFlipN, 0.0f); capS.assign (kFlipN, 0.0f); snapM.assign (kFlipN, 0.0f); snapS.assign (kFlipN, 0.0f);
    { juce::PropertiesFile::Options o; juce::PropertiesFile f (settingsFile(), o); dark = f.getBoolValue ("dark", false); }
    startTimerHz (10); diffSearch.startThread (juce::Thread::Priority::low);
}
TareProcessor::~TareProcessor()
{
    diffSearch.stopThread (2000); stopTimer();
    for (int i = 0; i < 8; ++i) { const void* me = this; pairSlot (i).owner.compare_exchange_strong (me, nullptr); }
}

void TareProcessor::setParam (const juce::String& id, float v) { if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v)); }
void TareProcessor::setDarkLook (bool d)
{
    dark = d; juce::PropertiesFile::Options o; settingsFile().getParentDirectory().createDirectory();
    juce::PropertiesFile f (settingsFile(), o); f.setValue ("dark", d); f.saveIfNeeded();
}

void TareProcessor::applyPreset (int index)
{
    index = juce::jlimit (0, tare::kNumPresets - 1, index); undo.beginNewTransaction();
    for (auto* id : kPresetIds) if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->getDefaultValue());
    for (auto& v : tare::kPresets[index].v) if (v.id != nullptr) setParam (v.id, v.value);
    preset.store (index); apvts.state.setProperty ("preset", index, nullptr);
}

bool TareProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    if (in != out && ! (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo())) return false;
    if (l.inputBuses.size() > 1) { const auto sc = l.getChannelSet (true, 1); if (! sc.isDisabled() && sc != juce::AudioChannelSet::mono() && sc != juce::AudioChannelSet::stereo()) return false; }
    return true;
}

int TareProcessor::delaySamplesSigned() const { return juce::roundToInt (raw.delay->load() * 0.001 * rate); }

void TareProcessor::prepareToPlay (double sr, int block)
{
    rate = sr; engine.prepare (sr, block); scratch.assign ((size_t) juce::jmax (block, 8192) + 16, 0.0f);
    bypass.prepare (sr, 2, 0.05); latency.now (juce::jmax (0, -delaySamplesSigned())); capPos = 0; scEnv = 0; wasPlaying = false;
    diff->prepare (sr); diffTap = -1.0; std::fill (std::begin (taps), std::end (taps), 0.0f);
}

void TareProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals nd;
    const int n = buffer.getNumSamples(); if (n == 0) return;
    const int nIn = getMainBusNumInputChannels(), nOut = getMainBusNumOutputChannels();
    ::nd::cleanInput (buffer); bypass.push (buffer, nIn);
    if ((int) scratch.size() < n) return;                                       // (a block bigger than any host sends: left untouched)

    // the sidechain, as one signal, before the main channels are written
    const float* sc0 = nullptr; const float* sc1 = nullptr;
    if (getBusCount (true) > 1 && getBus (true, 1) != nullptr && getBus (true, 1)->isEnabled())
    {
        const int first = getChannelIndexInProcessBlockBuffer (true, 1, 0), cnt = getChannelCountOfBus (true, 1);
        if (cnt > 0 && first < buffer.getNumChannels()) { sc0 = buffer.getReadPointer (first); sc1 = (cnt > 1 && first + 1 < buffer.getNumChannels()) ? buffer.getReadPointer (first + 1) : sc0; }
    }
    float* L = buffer.getWritePointer (0); float* Rr = nOut > 1 && buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : scratch.data();
    if (nIn < 2 || nOut < 2) std::memcpy (Rr, L, sizeof (float) * (size_t) n);    // a mono track: both sides are the one signal

    // DIFFERENCE, on an AFTER: keep what comes back from the chain, as it comes in
    const int roleNow = (int) raw.role->load(), pairNow = (int) raw.pair->load() - 1;
    if (roleNow != diffRole || pairNow != diffPair) { diffRole = roleNow; diffPair = pairNow; diff->forget(); diff->generation.fetch_add (1); }
    const uint64_t diffAt = diff->mine.written.load (std::memory_order_relaxed);
    if (roleNow == 2) diff->mine.push (L, Rr, n);

    // FLIP CHECK: collect this track as it comes in, and the other one
    if (flipWanted.load (std::memory_order_relaxed) && sc0 != nullptr)
    {
        float pk = 0;
        for (int i = 0; i < n; ++i)
        {
            const float s = 0.5f * (sc0[i] + sc1[i]); pk = juce::jmax (pk, std::abs (s));
            capM[(size_t) capPos] = 0.5f * (L[i] + Rr[i]); capS[(size_t) capPos] = s;
            if (++capPos >= kFlipN) { capPos = 0; if (! snapReady.load()) { std::memcpy (snapM.data(), capM.data(), sizeof (float) * kFlipN); std::memcpy (snapS.data(), capS.data(), sizeof (float) * kFlipN); snapReady.store (true); } }
        }
        scEnv = juce::jmax (pk, scEnv * 0.9f); sidechainHeard.store (scEnv > 1.0e-4f);
    }
    else if (sc0 == nullptr) sidechainHeard.store (false);

    bool playing = false; if (auto* ph = getPlayHead()) if (auto pos = ph->getPosition()) playing = pos->getIsPlaying();

    // TARE
    const int mode = juce::jlimit (0, 2, (int) raw.meter->load());
    switch (tareCmd.exchange (0))
    {
        case 1: engine.learner.start(); engine.learner.on = false; tareWait = std::max (1, (int) (0.3 * (getSampleRate() > 0 ? getSampleRate() : 48000.0))); taring.store (true); note.store (0); break;      // (it starts weighing once TRIM has settled at 0)
        case 2: if (taring.load()) { engine.learner.on = false; taring.store (false); tareResult.store ((float) engine.learner.result (mode)); tareDone.store (true); } break;
        default: break;
    }
    if (taring.load() && tareWait > 0) { tareWait -= buffer.getNumSamples(); if (tareWait <= 0) engine.learner.on = true; }
    if (taring.load() && ((wasPlaying && ! playing && engine.learner.n >= 10) || engine.learner.n >= tare::Learner::kMax))     // the song stopped, or ten minutes have gone by
    { engine.learner.on = false; taring.store (false); tareResult.store ((float) engine.learner.result (mode)); tareDone.store (true); }
    wasPlaying = playing; tareSteps.store (engine.learner.n);

    // MATCH PAIR
    const int role = (int) raw.role->load(), pairNo = (int) raw.pair->load() - 1; float match = matchNow.load();
    if (role == 2)
    {
        auto& slot = pairSlot (pairNo); const juce::uint32 now = juce::Time::getMillisecondCounter();
        const bool fresh = slot.owner.load() != nullptr && slot.owner.load() != this && (now - slot.stamp.load()) < 700u; linked.store (fresh);
        if (fresh && raw.hold->load() < 0.5f)
        {
            const float before = slot.lufs.load(), mine = engine.meters.inLufs.load();
            if (before > -60.0f && mine > -60.0f)
            {   // towards the difference, 6 dB a second at most, so it settles without pumping
                const float want = juce::jlimit (-24.0f, 24.0f, before - mine), stepMax = 6.0f * (float) n / (float) rate;
                match += juce::jlimit (-stepMax, stepMax, want - match);
            }
        }
    }
    else { match = 0.0f; linked.store (false); }
    {   // the chain's PEAK: how much higher the peaks stand over the loudness here than going out of BEFORE (the same
        // music, at matched loudness: what the plugins between them added to the peaks)
        bool ok = false;
        if (role == 2 && linked.load())
        {   auto& slot = pairSlot (pairNo); const float tp = engine.meters.tpInDb.load(), lu = engine.meters.inLufs.load();
            if (slot.plrOk.load() && tp > -60.0f && lu > -60.0f) { chainPeak.store ((tp - lu) - slot.plr.load()); ok = true; } }
        chainOk.store (ok);
    }
    matchNow.store (match);

    auto& p = engine.p;
    p.trimDb = raw.trim->load(); p.gainDb = raw.gain->load(); p.matchDb = match;
    p.polL = raw.polL->load() > 0.5f; p.polR = raw.polR->load() > 0.5f; p.swap = raw.swap->load() > 0.5f; p.mono = raw.mono->load() > 0.5f; p.mute = raw.mute->load() > 0.5f; p.dc = raw.dc->load() > 0.5f;
    p.muteNow = raw.muteStop->load() > 0.5f && ! playing;
    p.panMode = (int) raw.panMode->load(); p.pan = raw.pan->load() * 0.01; p.width = raw.width->load() * 0.01;
    p.bassOn = raw.bassOn->load() > 0.5f; p.bassHz = raw.bassHz->load(); p.bassMode = (int) raw.bassMode->load(); p.bassDepthDb = raw.bassDepth->load(); p.hearLows = hearLows.load();
    p.bands.on = raw.bands->load() > 0.5f;
    for (int k = 0; k < tw::kBands; ++k) p.bands.width[k] = raw.bw[k]->load() / 100.0;
    for (int k = 0; k < tw::kBands - 1; ++k) p.bands.xo[k] = raw.bxo[k]->load();
    { const float f = raw.floor->load(); p.bands.floorOn = f > -0.525f; p.bands.floor = juce::jlimit (-0.5f, 0.5f, f); }
    p.lowCutHz = raw.lowCut->load() < 19.5f ? 0.0 : (double) raw.lowCut->load(); p.highCutHz = raw.highCut->load() > 20000.0f ? 0.0 : (double) raw.highCut->load();
    const int d = delaySamplesSigned(); p.delaySamples = juce::jmax (0, d); latency.set (juce::jmax (0, -d));      // earlier: nothing is delayed here, the host moves the track
    p.monitor = monitor.load(); p.dim = dim.load(); engine.meterMode = mode;

    engine.measureIn = role == 2; engine.measureOut = role == 1;
    engine.process (L, Rr, n);

    if (role == 1) pairSlot (pairNo).ring.push (L, Rr, n);
    if (role == 2 && linked.load())
    {
        const auto& ring = pairSlot (pairNo).ring; diff->process (ring);
        if (hearDiff.load()) listenDiff (ring, diffAt, L, Rr, n);
    }
    else if (role == 2 && hearDiff.load()) { std::fill (L, L + n, 0.0f); std::fill (Rr, Rr + n, 0.0f); }

    if (role == 1) { auto& slot = pairSlot (pairNo); slot.lufs.store (engine.meters.outLufs.load());
                     { const float tp = engine.meters.tpOutDb.load(), lu = engine.meters.outLufs.load(); const bool ok = tp > -60.0f && lu > -60.0f; slot.plr.store (ok ? tp - lu : 0.0f); slot.plrOk.store (ok); } slot.stamp.store (juce::Time::getMillisecondCounter()); slot.owner.store (this); }
    for (int c = nOut; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, n);     // the sidechain's channels carry nothing out
}

// DIFFERENCE, heard: AFTER at BEFORE's loudness, less BEFORE moved by the delay found. Both 16 samples late, so the
// fraction of a sample can be read with a short windowed sinc on either side (only while listening; never reported).
void TareProcessor::listenDiff (const tdiff::Ring& ring, uint64_t at, float* L, float* R, int n)
{
    auto& m = *diff;
    if (! m.valid.load()) { std::fill (L, L + n, 0.0f); std::fill (R, R + n, 0.0f); return; }
    const double D = m.delay.load(); const int64_t Di = (int64_t) std::floor (D); const double fr = D - (double) Di;
    if (fr != diffTap)
    {   diffTap = fr; double sum = 0;
        for (int t = 0; t < kTaps; ++t) { const double x = (double) (t - kTaps / 2) + fr;      // the tap's distance from the point read, x + k - D
            const double w = 0.5 + 0.5 * std::cos (juce::MathConstants<double>::pi * x / (kTaps / 2 + 1));
            const double sc = std::abs (x) < 1.0e-9 ? 1.0 : std::sin (juce::MathConstants<double>::pi * x) / (juce::MathConstants<double>::pi * x);
            taps[t] = (float) (sc * w); sum += sc * w; }
        for (auto& t : taps) t = (float) (t / sum); }
    const float g = (float) m.gainNow.load(); const int64_t k = m.offsetNow.load(); const float sg = m.flipped.load() ? -1.0f : 1.0f;
    const uint64_t bw = ring.written.load (std::memory_order_acquire);
    for (int i = 0; i < n; ++i)
    {
        const int64_t x = (int64_t) at + i - kLook;                              // this AFTER's sample heard now
        const int64_t b0 = x + k - Di - kTaps / 2;                               // BEFORE's first tap around x + k - D
        if (x < 0 || b0 < 0 || b0 + kTaps > (int64_t) bw || (uint64_t) b0 + tdiff::kRing < bw + 64) { L[i] = R[i] = 0.0f; continue; }
        float bl = 0, br = 0; for (int t = 0; t < kTaps; ++t) { bl += taps[t] * ring.l ((uint64_t) (b0 + t)); br += taps[t] * ring.r ((uint64_t) (b0 + t)); }
        L[i] = g * diff->mine.l ((uint64_t) x) - sg * bl; R[i] = g * diff->mine.r ((uint64_t) x) - sg * br;
    }
}

void TareProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    ::nd::cleanInput (buffer);
    bypass.bypass (buffer, getMainBusNumInputChannels(), getTotalNumOutputChannels(), getLatencySamples());
}

void TareProcessor::startTare()
{
    if (taring.load()) return; trimBefore = raw.trim->load(); undo.beginNewTransaction(); setParam ("trim", 0.0f); tareCmd.store (1);
}

// the message thread: what the audio thread found, put into the parameters
void TareProcessor::timerCallback()
{
    if (tareDone.exchange (false))
    {
        const float measured = tareResult.load(); lastMeasured.store (measured);
        if (measured > -150.0f)
        {   // the scale reads after TRIM, so TRIM moves by what is missing
            setParam ("trim", juce::jlimit (-24.0f, 24.0f, raw.trim->load() + raw.target->load() - measured)); note.store (1);      // (one undo step with the reset: UNDO brings the old TRIM back)
        }
        else { setParam ("trim", trimBefore); note.store (2); }      // nothing heard: the old TRIM is back
    }
    if (flipWanted.load() && snapReady.load())
    {
        const int maxLag = juce::jlimit (16, 1024, (int) (0.005 * rate));
        const auto r = tare::analyseFlip (snapM.data(), snapS.data(), kFlipN, maxLag, delaySamplesSigned(), raw.polL->load() > 0.5f && raw.polR->load() > 0.5f);
        flipValid.store (r.valid); flipFlip.store (r.flip); flipLag.store (r.lag); flipGainDb.store ((float) r.gainDb); snapReady.store (false);
    }
}

bool TareProcessor::flipIsApplied() const
{
    return flipValid.load() && flipLag.load() == juce::jlimit (-(int) (0.005 * rate), (int) (0.005 * rate), delaySamplesSigned()) && flipFlip.load() == (raw.polL->load() > 0.5f && raw.polR->load() > 0.5f);
}
void TareProcessor::applyFlip()
{
    if (! flipValid.load()) return;
    undo.beginNewTransaction(); const bool f = flipFlip.load();
    setParam ("polL", f ? 1.0f : 0.0f); setParam ("polR", f ? 1.0f : 0.0f); setParam ("delay", (float) (flipLag.load() * 1000.0 / rate));
}

void TareProcessor::switchAB()
{
    auto now = apvts.copyState(); auto& other = onB ? stateA : stateB; (onB ? stateB : stateA) = now;
    if (other.isValid()) apvts.replaceState (other.createCopy());
    onB = ! onB; preset.store ((int) apvts.state.getProperty ("preset", 0));
}

void TareProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto s = apvts.copyState(); s.setProperty ("matchDb", matchNow.load(), nullptr); s.setProperty ("preset", preset.load(), nullptr);
    if (auto xml = s.createXml()) copyXmlToBinary (*xml, dest);
}
void TareProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size)) if (xml->hasTagName (apvts.state.getType()))
    {
        auto s = juce::ValueTree::fromXml (*xml); if (! s.isValid()) return;
        apvts.replaceState (s);
        const float m = (float) (double) s.getProperty ("matchDb", 0.0); matchNow.store (std::isfinite (m) ? juce::jlimit (-24.0f, 24.0f, m) : 0.0f);
        preset.store (juce::jlimit (0, tare::kNumPresets - 1, (int) s.getProperty ("preset", 0)));
    }
}

#ifndef TARE_NO_EDITOR
juce::AudioProcessorEditor* TareProcessor::createEditor() { return new TareEditor (*this); }
#else
juce::AudioProcessorEditor* TareProcessor::createEditor() { return nullptr; }
#endif
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TareProcessor(); }
