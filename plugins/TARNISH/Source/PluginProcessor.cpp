#include "PluginProcessor.h"
#include <BinaryData.h>
#if ! TARNISH_NO_EDITOR
 #include "PluginEditor.h"
#endif

using namespace tar;
static const char* kTrimIds[kStages] = { "tDrive", "tDrift", "tBand", "tCrush", "tWear", "tNoise", "tEcho", "tRoom" };
static const char* kStageNames[kStages] = { "DRIVE", "DRIFT", "BAND", "CRUSH", "WEAR", "NOISE", "ECHO", "ROOM" };
const char* TarnishProcessor::trimId (int s) { return kTrimIds[juce::jlimit (0, (int) kStages - 1, s)]; }
const char* TarnishProcessor::stageName (int s) { return kStageNames[juce::jlimit (0, (int) kStages - 1, s)]; }

juce::AudioProcessorValueTreeState::ParameterLayout TarnishProcessor::layout()
{
    using F = juce::AudioParameterFloat; using C = juce::AudioParameterChoice; using B = juce::AudioParameterBool; using I = juce::AudioParameterInt;
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    auto pct = juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; });
    l.add (std::make_unique<F> (juce::ParameterID { "amount", 1 }, "Tarnish", juce::NormalisableRange<float> (0, 100, 0.1f), 35.0f, pct));
    for (int s = 0; s < kStages; ++s)
        l.add (std::make_unique<F> (juce::ParameterID { kTrimIds[s], 1 }, juce::String (kStageNames[s]) + " trim", juce::NormalisableRange<float> (-100, 100, 1), 0.0f,
                                   juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return (v > 0 ? "+" : "") + juce::String (juce::roundToInt (v)); })));
    l.add (std::make_unique<C> (juce::ParameterID { "medium", 1 }, "Medium", juce::StringArray { "Cassette", "Reel", "Vinyl", "VHS", "Sampler", "Phone" }, 0));
    l.add (std::make_unique<C> (juce::ParameterID { "noise", 1 }, "Noise", juce::StringArray { "The medium's own", "Tape hiss", "Vinyl crackle", "Mains hum 50 Hz", "Mains hum 60 Hz", "Static" }, 0));
    l.add (std::make_unique<C> (juce::ParameterID { "drift", 1 }, "Drift speed", juce::StringArray { "Natural", "Slow", "Fast", "1 bar", "1/2", "1/4" }, 0));
    l.add (std::make_unique<C> (juce::ParameterID { "etime", 1 }, "Echo time", juce::StringArray { "Slap", "1/16", "1/8", "1/8 dot", "1/4" }, 0));
    l.add (std::make_unique<C> (juce::ParameterID { "room", 1 }, "Room", juce::StringArray { "Small Live Room", "Rock Room", "Wood Room", "Echo Chamber", "Stone Chapel", "London Scoring Room" }, 2));
    l.add (std::make_unique<B> (juce::ParameterID { "match", 1 }, "Level match", true));
    l.add (std::make_unique<I> (juce::ParameterID { "take", 1 }, "Take", 0, 999, 0, juce::AudioParameterIntAttributes().withAutomatable (false)));
    return l;
}

TarnishProcessor::TarnishProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true).withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "TARNISH", layout())
{
    pAmount = apvts.getRawParameterValue ("amount");
    for (int s = 0; s < kStages; ++s) pTrim[s] = apvts.getRawParameterValue (kTrimIds[s]);
    pMedium = apvts.getRawParameterValue ("medium"); pNoise = apvts.getRawParameterValue ("noise"); pDrift = apvts.getRawParameterValue ("drift");
    pEcho = apvts.getRawParameterValue ("etime"); pRoom = apvts.getRawParameterValue ("room"); pMatch = apvts.getRawParameterValue ("match"); pTake = apvts.getRawParameterValue ("take");
    apvts.addParameterListener ("room", this);
    loadPreset (0);
}
TarnishProcessor::~TarnishProcessor() { apvts.removeParameterListener ("room", this); cancelPendingUpdate(); }

bool TarnishProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return in == out || (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo());
}

TarnishProcessor::IrBank::IrBank()
{
    const char* data[tar::kStudios] = { BinaryData::roomlive_flac, BinaryData::roomrock_flac, BinaryData::roomwood_flac, BinaryData::roomchamber_flac, BinaryData::roomchapel_flac, BinaryData::roomscoring_flac };
    const int size[tar::kStudios] = { BinaryData::roomlive_flacSize, BinaryData::roomrock_flacSize, BinaryData::roomwood_flacSize, BinaryData::roomchamber_flacSize, BinaryData::roomchapel_flacSize, BinaryData::roomscoring_flacSize };
    juce::FlacAudioFormat flac;
    for (int i = 0; i < tar::kStudios; ++i)
        if (std::unique_ptr<juce::AudioFormatReader> r { flac.createReaderFor (new juce::MemoryInputStream (data[i], (size_t) size[i], false), true) })
        { ir[i].setSize (2, (int) r->lengthInSamples); r->read (&ir[i], 0, ir[i].getNumSamples(), 0, true, true); }
}

// the room at this sample rate, ready to run (the files are 48 kHz)
std::unique_ptr<tar::Convolver> TarnishProcessor::makeRoom (int index, double sampleRate) const
{
    if (index < 0 || index >= tar::kStudios || bank->ir[index].getNumSamples() == 0) return nullptr;
    const auto& src = bank->ir[index]; const double ratio = 48000.0 / sampleRate; const int len = (int) (src.getNumSamples() / ratio);
    juce::AudioBuffer<float> b (2, len);
    for (int c = 0; c < 2; ++c)
    {
        if (std::abs (ratio - 1) < 1.0e-9) { b.copyFrom (c, 0, src, c, 0, len); continue; }
        juce::LagrangeInterpolator li; li.process (ratio, src.getReadPointer (c), b.getWritePointer (c), len, src.getNumSamples(), 0);
        b.applyGain (c, 0, len, (float) std::sqrt (ratio));                       // the same energy at any rate
    }
    auto c = std::make_unique<tar::Convolver>(); c->build (b.getReadPointer (0), b.getReadPointer (1), len); return c;
}

void TarnishProcessor::prepareToPlay (double sr, int block)
{
    rate = sr; monoTmp.setSize (2, 8192);
    engine.prepare (sr, juce::jmax (block, 8192));
    setLatencySamples (0);
    {   // the room in use, built here so the first block already has it
        const int idx = (int) pRoom->load(); auto r = makeRoom (idx, sr);
        const juce::SpinLock::ScopedLockType l (roomLock);
        roomActive = std::move (r); engine.room = roomActive.get(); engine.roomIdx = roomActive ? idx : -1; roomPending = nullptr; roomNew = false;
    }
}

void TarnishProcessor::parameterChanged (const juce::String&, float) { triggerAsyncUpdate(); }
void TarnishProcessor::handleAsyncUpdate()
{
    // another room chosen: build it here (not on the audio thread) and hand it over
    const int idx = (int) pRoom->load();
    std::unique_ptr<tar::Convolver> old;
    { const juce::SpinLock::ScopedLockType l (roomLock); if (! roomNew.load()) old = std::move (roomPending); }
    old = nullptr;
    if (idx != engine.roomIdx)
    {
        auto r = makeRoom (idx, rate);
        const juce::SpinLock::ScopedLockType l (roomLock); roomPending = std::move (r); roomPendingIdx = idx; roomNew = true;
    }
}

void TarnishProcessor::processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&) { run (buf, false); }
void TarnishProcessor::processBlockBypassed (juce::AudioBuffer<float>& buf, juce::MidiBuffer&) { run (buf, true); }

void TarnishProcessor::run (juce::AudioBuffer<float>& buf, bool bypassed)
{
    juce::ScopedNoDenormals nd;
    ::nd::cleanInput (buf);                                         // a NaN or infinity from upstream must not get stuck in here
    const int n = buf.getNumSamples(), chIn = getTotalNumInputChannels(), chOut = getTotalNumOutputChannels();
    if (n == 0 || chOut == 0) return;
    for (int c = chIn; c < chOut; ++c) if (chIn > 0 && c < buf.getNumChannels()) buf.copyFrom (c, 0, buf, 0, 0, n);

    if (roomNew.load() && roomLock.tryEnter())
    {   // a newly built room is waiting: take it (the old one is freed later, off this thread)
        std::swap (roomActive, roomPending); engine.room = roomActive.get(); engine.roomIdx = roomActive ? roomPendingIdx : -1; roomNew = false; roomLock.exit();
    }
    const auto& pr = factory()[(size_t) juce::jlimit (0, (int) factory().size() - 1, preset.load())];

    Control c; c.amount = bypassed ? 0.0 : juce::jlimit (0.0f, 100.0f, pAmount->load()) / 100.0;
    for (int s = 0; s < kStages; ++s)
    {   // the preset's curve through (0, 0), (50, a), (100, b); the trim scales it, and can bring in a stage the preset leaves out
        const double a = c.amount, c50 = pr.curve[s][0], c100 = pr.curve[s][1];
        const double cur = a < 0.5 ? c50 * a * 2 : c50 + (c100 - c50) * (a - 0.5) * 2, t = pTrim[s]->load() / 100.0;
        c.stage[s] = juce::jlimit (0.0, 1.5, cur * (1 + t) + (t > 0 ? t * 0.6 * a : 0.0));
    }
    c.medium = (int) pMedium->load(); c.noise = (int) pNoise->load(); c.drift = (int) pDrift->load(); c.echo = (int) pEcho->load(); c.take = (int) pTake->load();
    c.match = pMatch->load() > 0.5f; c.listen = bypassed ? 0 : listen.load();
    if (auto* ph = getPlayHead()) if (auto pos = ph->getPosition())
    {
        if (auto bpm = pos->getBpm()) c.bpm = *bpm;
        if (pos->getIsPlaying()) if (auto ts = pos->getTimeInSamples()) { c.hasPos = true; c.pos = *ts; }      // everything random follows the song position
    }

    float* L = buf.getWritePointer (0); float* R = buf.getNumChannels() > 1 ? buf.getWritePointer (1) : nullptr;
    if (R == nullptr)
    {   // mono track: the medium runs on a stereo copy and is folded back
        const int cap = monoTmp.getNumSamples(); float* a = monoTmp.getWritePointer (0); float* b = monoTmp.getWritePointer (1);
        for (int o = 0; o < n; o += cap)
        {
            const int m = juce::jmin (cap, n - o); std::copy (L + o, L + o + m, a); std::copy (L + o, L + o + m, b);
            engine.process (a, b, m, c); if (c.hasPos) c.pos += m;
            for (int i = 0; i < m; ++i) L[o + i] = 0.5f * (a[i] + b[i]);
        }
        return;
    }
    for (int o = 0; o < n; o += 8192) { engine.process (L + o, R + o, juce::jmin (8192, n - o), c); if (c.hasPos) c.pos += 8192; }
}

void TarnishProcessor::setParam (const juce::String& id, float value)
{
    if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (value));
}

void TarnishProcessor::loadPreset (int index)
{
    const int n = (int) factory().size(); index = ((index % n) + n) % n;
    const auto& p = factory()[(size_t) index];
    preset = index; apvts.state.setProperty ("preset", index, nullptr);
    for (int s = 0; s < kStages; ++s) setParam (kTrimIds[s], 0);
    setParam ("medium", (float) p.medium); setParam ("noise", (float) p.noise); setParam ("drift", (float) p.drift); setParam ("etime", (float) p.echo); setParam ("room", (float) p.room);
}
bool TarnishProcessor::loadPreset (const juce::String& name)
{
    for (int i = 0; i < (int) factory().size(); ++i) if (name.equalsIgnoreCase (factory()[(size_t) i].name)) { loadPreset (i); return true; }
    return false;
}
void TarnishProcessor::stepPreset (int by) { loadPreset (preset.load() + by); }
void TarnishProcessor::newTake() { setParam ("take", (float) (((int) pTake->load() + 1) % 1000)); }

juce::ValueTree TarnishProcessor::snapshot() { return apvts.copyState(); }
void TarnishProcessor::restore (const juce::ValueTree& t)
{
    if (! t.isValid()) return;
    const auto scale = apvts.state.getProperty ("uiScale"), drawer = apvts.state.getProperty ("advancedOpen");
    apvts.replaceState (t.createCopy());
    if (! scale.isVoid()) apvts.state.setProperty ("uiScale", scale, nullptr);
    if (! drawer.isVoid()) apvts.state.setProperty ("advancedOpen", drawer, nullptr);
    preset = juce::jlimit (0, (int) factory().size() - 1, (int) apvts.state.getProperty ("preset", 0));
}
void TarnishProcessor::switchAB()
{
    ab[slot] = snapshot(); slot = 1 - slot;
    if (ab[slot].isValid()) restore (ab[slot]);
}

void TarnishProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}
void TarnishProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size)) if (xml->hasTagName (apvts.state.getType()))
    {
        apvts.replaceState (juce::ValueTree::fromXml (*xml));
        preset = juce::jlimit (0, (int) factory().size() - 1, (int) apvts.state.getProperty ("preset", 0));
    }
}

#if TARNISH_NO_EDITOR
juce::AudioProcessorEditor* TarnishProcessor::createEditor() { return nullptr; }
#else
juce::AudioProcessorEditor* TarnishProcessor::createEditor() { return new TarnishEditor (*this); }
#endif
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TarnishProcessor(); }
