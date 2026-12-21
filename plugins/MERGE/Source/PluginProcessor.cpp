#include "PluginProcessor.h"
#include "PluginEditor.h"

// ---- the renderer: a thread that re-makes the compound 60 ms after the last change
class MergeProcessor::Renderer : public juce::Thread
{
public:
    explicit Renderer (MergeProcessor& p) : juce::Thread ("MERGE renderer"), proc (p) { startThread (juce::Thread::Priority::normal); }
    ~Renderer() override { signalThreadShouldExit(); wake.signal(); stopThread (4000); }
    void run() override
    {
        while (! threadShouldExit())
        {
            wake.wait (40);
            if (threadShouldExit()) break;
            if (proc.dirty.load() && juce::Time::getMillisecondCounterHiRes() - proc.lastRequest.load() > 60.0) proc.doRender();
            proc.tidy();
        }
    }
    juce::WaitableEvent wake;
private:
    MergeProcessor& proc;
};

namespace
{
juce::String hz (float v) { return v >= 1000.0f ? juce::String (v / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; }
}

juce::AudioProcessorValueTreeState::ParameterLayout MergeProcessor::createLayout()
{
    using Float = juce::AudioParameterFloat; using Attr = juce::AudioParameterFloatAttributes;
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    auto pct = [] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; };
    auto db = [] (float v, int) { return (v > 0.05f ? "+" : "") + juce::String (std::abs (v) < 0.05f ? 0.0f : v, 1) + " dB"; };
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "react", 1 }, "React", true));
    l.add (std::make_unique<Float> (juce::ParameterID { "catalyst", 1 }, "Catalyst", juce::NormalisableRange<float> (0, 100, 0.1f), 80, Attr().withStringFromValueFunction (pct)));
    l.add (std::make_unique<Float> (juce::ParameterID { "focus", 1 }, "Focus", juce::NormalisableRange<float> (0, 100, 0.1f), 60, Attr().withStringFromValueFunction (pct)));
    {
        juce::NormalisableRange<float> r (30, 3000, 1); r.setSkewForCentre (400);
        l.add (std::make_unique<Float> (juce::ParameterID { "tail", 1 }, "Tail", r, 3000,
            Attr().withStringFromValueFunction ([] (float v, int) { return v >= 2990 ? juce::String ("FULL") : juce::String (juce::roundToInt (v)) + " ms"; })));
    }
    l.add (std::make_unique<Float> (juce::ParameterID { "output", 1 }, "Output", juce::NormalisableRange<float> (-24, 12, 0.1f), 0, Attr().withStringFromValueFunction (db)));
    const float xd[] = { 180, 1200, 6500 }, xlo[] = { 40, 400, 2000 }, xhi[] = { 800, 5000, 16000 }, xc[] = { 180, 1200, 6500 };
    for (int i = 0; i < 3; ++i)
    {
        juce::NormalisableRange<float> r (xlo[i], xhi[i], 1); r.setSkewForCentre (xc[i]);
        l.add (std::make_unique<Float> (juce::ParameterID { "x" + juce::String (i + 1), 1 }, "Crossover " + juce::String (i + 1), r, xd[i],
                                        Attr().withStringFromValueFunction ([] (float v, int) { return hz (v); })));
    }
    // band owners: a set of layers (bit k: layer k + 1); 0 is every layer
    auto ownersText = [] (int m, int) { if (m == 0) return juce::String ("All"); juce::String t; for (int k = 0; k < mg::kMaxLayers; ++k) if (m & (1 << k)) t << (t.isEmpty() ? "" : "+") << (k + 1); return t; };
    auto ownersValue = [] (const juce::String& t) { if (t.trim().equalsIgnoreCase ("all")) return 0; int m = 0;
        for (auto& n : juce::StringArray::fromTokens (t, "+, ", "")) { const int k = n.getIntValue(); if (k >= 1 && k <= mg::kMaxLayers) m |= 1 << (k - 1); } return m; };
    for (int b = 0; b < mg::kBands; ++b)
    {
        const juce::String n (mg::bandName (b));
        l.add (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { "own" + juce::String (b), 1 }, n + " owners", 0, (1 << mg::kMaxLayers) - 1, 0,
                                                         juce::AudioParameterIntAttributes().withStringFromValueFunction (ownersText).withValueFromStringFunction (ownersValue)));
        l.add (std::make_unique<Float> (juce::ParameterID { "atk" + juce::String (b), 1 }, n + " attack", juce::NormalisableRange<float> (-12, 12, 0.1f), 0, Attr().withStringFromValueFunction (db)));
        l.add (std::make_unique<Float> (juce::ParameterID { "sus" + juce::String (b), 1 }, n + " sustain", juce::NormalisableRange<float> (-12, 12, 0.1f), 0, Attr().withStringFromValueFunction (db)));
    }
    l.add (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { "lead", 1 }, "Lead layer", 1, mg::kMaxLayers, 1));
    // the master shaper (the whole sound) and the clipper
    l.add (std::make_unique<Float> (juce::ParameterID { "mAtk", 1 }, "Master attack", juce::NormalisableRange<float> (-12, 12, 0.1f), 0, Attr().withStringFromValueFunction (db)));
    l.add (std::make_unique<Float> (juce::ParameterID { "mPump", 1 }, "Master pump", juce::NormalisableRange<float> (-12, 12, 0.1f), 0, Attr().withStringFromValueFunction (db)));
    l.add (std::make_unique<Float> (juce::ParameterID { "mSus", 1 }, "Master sustain", juce::NormalisableRange<float> (-12, 12, 0.1f), 0, Attr().withStringFromValueFunction (db)));
    l.add (std::make_unique<Float> (juce::ParameterID { "mSpeed", 1 }, "Master speed", juce::NormalisableRange<float> (0, 100, 0.1f), 50, Attr().withStringFromValueFunction (pct)));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "clip", 1 }, "Clip", false));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "key", 1 }, "Key",
                                                         juce::StringArray { "Off", "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0));
    l.add (std::make_unique<Float> (juce::ParameterID { "clipCeil", 1 }, "Clip ceiling", juce::NormalisableRange<float> (-18, 0, 0.1f), -0.3f, Attr().withStringFromValueFunction (db)));
    l.add (std::make_unique<Float> (juce::ParameterID { "clipSoft", 1 }, "Clip softness", juce::NormalisableRange<float> (0, 100, 0.1f), 30, Attr().withStringFromValueFunction (pct)));
    // (added later; their defaults leave an older project sounding as it did)
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "match", 1 }, "Tune to lead", false));
    l.add (std::make_unique<Float> (juce::ParameterID { "hand", 1 }, "Front to body handover", juce::NormalisableRange<float> (3, 80, 0.1f), 20,
        Attr().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " ms"; })));
    l.add (std::make_unique<Float> (juce::ParameterID { "vel", 1 }, "Velocity", juce::NormalisableRange<float> (0, 100, 0.1f), 100, Attr().withStringFromValueFunction (pct)));
    return l;
}

MergeProcessor::MergeProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "MERGE", createLayout())
{
    pVel = apvts.getRawParameterValue ("vel");
    formats.registerBasicFormats();
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p)) apvts.addParameterListener (rp->paramID, this);
    renderer = std::make_unique<Renderer> (*this);
}

MergeProcessor::~MergeProcessor()
{
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p)) apvts.removeParameterListener (rp->paramID, this);
    renderer.reset();
}

bool MergeProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto o = l.getMainOutputChannelSet();
    return o == juce::AudioChannelSet::stereo() || o == juce::AudioChannelSet::mono();
}

void MergeProcessor::prepareToPlay (double sampleRate, int)
{
    if (std::abs (sampleRate - hostRate.load()) > 0.5) { hostRate.store (sampleRate); requestRender(); }
    for (auto& v : voices) { v.on = false; v.s = nullptr; }
}

// ---- layers
juce::String MergeProcessor::symbolFor (const juce::String& fileName)
{
    const auto n = fileName.toLowerCase();
    const std::pair<const char*, const char*> words[] = { { "kick", "Kk" }, { "808", "Sb" }, { "sub", "Sb" }, { "snare", "Sn" }, { "clap", "Cl" }, { "rim", "Rm" },
                                                          { "hat", "Ht" }, { "tom", "Tm" }, { "noise", "Nz" }, { "crash", "Cr" }, { "ride", "Rd" },
                                                          { "shaker", "Sh" }, { "perc", "Pc" }, { "snap", "Sp" }, { "room", "Ro" } };
    for (const auto& [w, sym] : words) if (n.contains (w)) return sym;
    const auto letters = fileName.retainCharacters ("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz");
    if (letters.length() >= 2) return letters.substring (0, 1).toUpperCase() + letters.substring (1, 2).toLowerCase();
    return "Xx";
}

bool MergeProcessor::loadInto (mg::Layer& l, const juce::File& f)
{
    l.path = f.getFullPathName();
    l.sym = symbolFor (f.getFileNameWithoutExtension());
    std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (f));
    if (r == nullptr || r->lengthInSamples <= 0) { l.audio.setSize (2, 0); return false; }
    const int n = (int) std::min<juce::int64> (r->lengthInSamples, (juce::int64) (r->sampleRate * 6.0));
    juce::AudioBuffer<float> b ((int) juce::jmax (1u, r->numChannels), n);
    r->read (&b, 0, n, 0, true, true);
    l.audio.setSize (2, n);
    l.audio.copyFrom (0, 0, b, 0, 0, n);
    l.audio.copyFrom (1, 0, b, juce::jmin (1, b.getNumChannels() - 1), 0, n);
    l.rate = r->sampleRate;
    return true;
}

int MergeProcessor::addLayer (const juce::File& f)
{
    auto l = std::make_unique<mg::Layer>();
    if (! loadInto (*l, f)) return -1;
    int slot = -1;
    {
        const juce::ScopedLock sl (layerLock);
        for (int i = 0; i < mg::kMaxLayers; ++i) if (slots[(size_t) i] == nullptr) { slot = i; break; }
        if (slot < 0) return -1;
        slots[(size_t) slot] = std::move (l);
    }
    requestRender();
    return slot;
}

mg::Edit MergeProcessor::layerEdit (int slot) const
{
    const juce::ScopedLock sl (layerLock);
    return (slot >= 0 && slot < mg::kMaxLayers && slots[(size_t) slot] != nullptr) ? slots[(size_t) slot]->edit : mg::Edit();
}
bool MergeProcessor::layerEdited (int slot) const
{
    const juce::ScopedLock sl (layerLock);
    return slot >= 0 && slot < mg::kMaxLayers && slots[(size_t) slot] != nullptr && ! slots[(size_t) slot]->edit.flat();
}
void MergeProcessor::setLayerEdit (int slot, const mg::Edit& e)
{
    {
        const juce::ScopedLock sl (layerLock);
        if (slot < 0 || slot >= mg::kMaxLayers || slots[(size_t) slot] == nullptr) return;
        auto c = e;
        c.pan = juce::jlimit (-1.0f, 1.0f, c.pan); c.cutoff = juce::jlimit (20.0f, 20000.0f, c.cutoff); c.reso = juce::jlimit (0.0f, 100.0f, c.reso);
        c.filtType = juce::jlimit (0, mg::filtTypes - 1, c.filtType); c.distType = juce::jlimit (0, mg::distTypes - 1, c.distType); c.driveDb = juce::jlimit (0.0f, 36.0f, c.driveDb);
        for (auto* v : { &c.eqLow, &c.eqMid, &c.eqHigh, &c.atk, &c.pump, &c.sus }) *v = juce::jlimit (-12.0f, 12.0f, *v);
        c.speed = juce::jlimit (0.0f, 100.0f, c.speed);
        for (auto* en : { &c.gain, &c.pitch, &c.filt, &c.drive })
        {
            if (en->size() > 16) en->resize (16);
            for (auto& pt : *en) { pt.ms = juce::jlimit (0.0f, 4000.0f, pt.ms); pt.v = juce::jlimit (0.0f, 1.0f, pt.v); }
            std::stable_sort (en->begin(), en->end(), [] (const mg::EnvPt& a, const mg::EnvPt& b) { return a.ms < b.ms; });
        }
        slots[(size_t) slot]->edit = c;
    }
    requestRender();
}
// (an envelope in a project: "ms:value ms:value")
static juce::String envText (const mg::Env& e) { juce::StringArray a; for (auto& p : e) a.add (juce::String (p.ms, 2) + ":" + juce::String (p.v, 4)); return a.joinIntoString (" "); }
static mg::Env envFrom (const juce::String& t)
{
    mg::Env e; for (auto& tok : juce::StringArray::fromTokens (t, " ", "")) if (tok.containsChar (':') && e.size() < 16)
        e.push_back ({ juce::jlimit (0.0f, 4000.0f, tok.upToFirstOccurrenceOf (":", false, false).getFloatValue()), juce::jlimit (0.0f, 1.0f, tok.fromFirstOccurrenceOf (":", false, false).getFloatValue()) });
    std::stable_sort (e.begin(), e.end(), [] (const mg::EnvPt& a, const mg::EnvPt& b) { return a.ms < b.ms; });
    return e;
}
// a SUB: a layer with no sample. The engine makes it from the lead (its low note, and how its low end swells and dies).
int MergeProcessor::addSub()
{
    auto l = std::make_unique<mg::Layer>(); l->generated = true; l->sym = "Sb"; l->path = "generated sub"; l->audio.setSize (2, 0); l->gainDb = -6.0f;
    int slot = -1;
    {
        const juce::ScopedLock sl (layerLock);
        for (auto& s : slots) if (s != nullptr && s->generated) return -1;
        for (int i = 0; i < mg::kMaxLayers; ++i) if (slots[(size_t) i] == nullptr) { slot = i; break; }
        if (slot < 0) return -1;
        slots[(size_t) slot] = std::move (l);
    }
    requestRender();
    return slot;
}
bool MergeProcessor::hasSub() const { const juce::ScopedLock sl (layerLock); for (auto& s : slots) if (s != nullptr && s->generated) return true; return false; }
void MergeProcessor::removeLayer (int slot)
{
    if (slot < 0 || slot >= mg::kMaxLayers) return;
    {
        const juce::ScopedLock sl (layerLock);
        slots[(size_t) slot].reset();
        // close the gap, so the layers stay numbered 1, 2, 3...
        for (int i = slot; i < mg::kMaxLayers - 1; ++i) slots[(size_t) i] = std::move (slots[(size_t) i + 1]);
    }
    // band owners and the lead follow the renumbering
    for (int b = 0; b < mg::kBands; ++b)
        if (auto* p = apvts.getParameter ("own" + juce::String (b)))
        {
            const int o = juce::roundToInt (p->convertFrom0to1 (p->getValue()));
            const int n = (o & ((1 << slot) - 1)) | ((o >> (slot + 1)) << slot);   // drop its bit, the ones above move down
            if (n != o) p->setValueNotifyingHost (p->convertTo0to1 ((float) n));
        }
    const int lead = juce::roundToInt (apvts.getRawParameterValue ("lead")->load()) - 1;
    if (lead >= slot && lead > 0) setLead (lead == slot ? 0 : lead - 1);
    requestRender();
}

MergeProcessor::LayerView MergeProcessor::layer (int slot) const
{
    LayerView v;
    const juce::ScopedLock sl (layerLock);
    if (slot < 0 || slot >= mg::kMaxLayers || slots[(size_t) slot] == nullptr) return v;
    const auto& l = *slots[(size_t) slot];
    v.used = true; v.missing = l.audio.getNumSamples() == 0; v.mute = l.mute; v.flipInvert = l.flipInvert;
    v.path = l.path; v.name = juce::File (l.path).getFileName(); v.sym = l.sym;
    v.gainDb = l.gainDb; v.nudgeMs = l.nudgeMs; v.tune = l.tune; v.part = l.part; v.generated = l.generated;
    if (l.generated) { v.missing = false; v.name = "generated from the lead"; }
    v.lengthMs = l.audio.getNumSamples() > 0 ? (float) (l.audio.getNumSamples() * 1000.0 / l.rate) : 0.0f;
    return v;
}

int MergeProcessor::numLayers() const
{
    const juce::ScopedLock sl (layerLock);
    int n = 0; for (auto& s : slots) if (s != nullptr) ++n;
    return n;
}

void MergeProcessor::setLayer (int slot, Field f, float value)
{
    {
        const juce::ScopedLock sl (layerLock);
        if (slot < 0 || slot >= mg::kMaxLayers || slots[(size_t) slot] == nullptr) return;
        auto& l = *slots[(size_t) slot];
        switch (f)
        {
            case Gain:  l.gainDb = juce::jlimit (-36.0f, 12.0f, value); break;
            case Nudge: l.nudgeMs = juce::jlimit (-5.0f, 5.0f, value); break;
            case Tune:  l.tune = juce::jlimit (-12.0f, 12.0f, value); break;
            case Flip:  l.flipInvert = value > 0.5f; break;
            case Mute:  l.mute = value > 0.5f; break;
            case Part:  l.part = juce::jlimit (0, 2, juce::roundToInt (value)); break;
        }
    }
    requestRender();
}

void MergeProcessor::setLead (int slot)
{
    if (auto* p = apvts.getParameter ("lead")) { p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 ((float) (slot + 1))); p->endChangeGesture(); }
}

// ---- rendering
mg::Settings MergeProcessor::settings() const
{
    auto v = [this] (const juce::String& id) { return apvts.getRawParameterValue (id)->load(); };
    mg::Settings s;
    s.react = v ("react") > 0.5f;
    s.catalyst = v ("catalyst") * 0.01f; s.focus = v ("focus") * 0.01f;
    s.tailMs = v ("tail") >= 2990 ? 100000.0f : v ("tail");
    s.outDb = v ("output");
    for (int i = 0; i < 3; ++i) s.xover[(size_t) i] = v ("x" + juce::String (i + 1));
    std::sort (s.xover.begin(), s.xover.end());
    for (int b = 0; b < mg::kBands; ++b)
    {
        s.owner[(size_t) b] = (juce::uint32) juce::roundToInt (v ("own" + juce::String (b)));
        s.attack[(size_t) b] = v ("atk" + juce::String (b));
        s.sustain[(size_t) b] = v ("sus" + juce::String (b));
    }
    s.lead = juce::roundToInt (v ("lead")) - 1;
    s.mAttack = v ("mAtk"); s.mPump = v ("mPump"); s.mSustain = v ("mSus"); s.mSpeed = v ("mSpeed");
    s.key = juce::roundToInt (v ("key")) - 1;
    s.clip = v ("clip") > 0.5f; s.clipDb = v ("clipCeil"); s.clipSoft = v ("clipSoft") * 0.01f;
    s.match = v ("match") > 0.5f; s.handMs = v ("hand");
    return s;
}

void MergeProcessor::requestRender()
{
    lastRequest.store (juce::Time::getMillisecondCounterHiRes());
    dirty.store (true);
    if (renderer) renderer->wake.signal();
}

void MergeProcessor::doRender()
{
    busy.store (true);
    dirty.store (false);
    std::vector<mg::Layer> copies; std::vector<const mg::Layer*> ptrs;
    {
        const juce::ScopedLock sl (layerLock);
        copies.reserve ((size_t) mg::kMaxLayers);
        for (auto& s : slots) if (s != nullptr) copies.push_back (*s);
    }
    for (auto& c : copies) ptrs.push_back (&c);
    auto r = std::make_shared<mg::Result> (mg::render (ptrs, settings(), hostRate.load()));
    Sample::Ptr smp (new Sample());
    smp->audio.makeCopyOf (r->audio); smp->rate = r->rate;
    {
        const juce::SpinLock::ScopedLockType sl (sampleLock);
        keep.add (smp);
        pending = smp;
    }
    { const juce::ScopedLock l (resultLock); result = r; }
    renders.fetch_add (1);
    busy.store (false);
}

void MergeProcessor::tidy()
{
    const juce::SpinLock::ScopedLockType sl (sampleLock);
    for (int i = keep.size(); --i >= 0;)
    {
        auto* s = keep.getUnchecked (i).get();
        if (s != playing.get() && s != pending.get() && s->getReferenceCount() == 1) keep.remove (i);
    }
}

void MergeProcessor::renderNow() { doRender(); }

bool MergeProcessor::exportWav (const juce::File& f) const
{
    auto r = latest();
    if (r == nullptr || r->active == 0) return false;
    f.deleteFile();
    std::unique_ptr<juce::FileOutputStream> os (f.createOutputStream());
    if (os == nullptr) return false;
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), r->rate, 2, 24, {}, 0));
    if (w == nullptr) return false;
    os.release();
    return w->writeFromAudioSampleBuffer (r->audio, 0, r->audio.getNumSamples());
}

// ---- playing
void MergeProcessor::startVoice (int note, float vel)
{
    if (playing == nullptr || playing->audio.getNumSamples() < 2) return;
    Voice* v = nullptr;
    for (auto& x : voices) if (! x.on) { v = &x; break; }
    if (v == nullptr) { v = &voices[0]; for (auto& x : voices) if (x.age < v->age) v = &x; }
    v->s = playing; v->pos = 0; v->on = true; v->age = ++ageCounter;
    v->step = playing->rate / getSampleRate() * std::pow (2.0, (note - 60) / 12.0);
    // VELOCITY: at 100 % a soft key is a quiet hit (as it always was); at 0 % every hit plays at full level
    v->gain = std::pow (juce::jlimit (0.0f, 1.0f, vel), 1.5f * juce::jlimit (0.0f, 1.0f, (pVel != nullptr ? pVel->load() : 100.0f) * 0.01f));
}

void MergeProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals nd;
    buffer.clear();
    {
        const juce::SpinLock::ScopedTryLockType sl (sampleLock);
        if (sl.isLocked() && pending != nullptr) { playing = pending; pending = nullptr; }
    }
    const float av = auditionVel.exchange (-1.0f);
    if (av >= 0.0f) startVoice (60, av);

    const int n = buffer.getNumSamples(), nch = buffer.getNumChannels();
    auto renderSpan = [&] (int from, int to)
    {
        for (auto& v : voices)
        {
            if (! v.on) continue;
            const auto& a = v.s->audio; const int len = a.getNumSamples();
            for (int i = from; i < to; ++i)
            {
                const int i0 = (int) v.pos; if (i0 >= len - 1) { v.on = false; v.s = nullptr; break; }
                const float fr = (float) (v.pos - i0);
                for (int c = 0; c < nch; ++c)
                {
                    const int sc = juce::jmin (c, 1);
                    const float x = a.getSample (sc, i0) + fr * (a.getSample (sc, i0 + 1) - a.getSample (sc, i0));
                    buffer.addSample (c, i, x * v.gain);
                }
                v.pos += v.step;
            }
        }
    };
    int at = 0;
    for (const auto m : midi)
    {
        const auto msg = m.getMessage(); const int pos = juce::jlimit (0, n, m.samplePosition);
        renderSpan (at, pos); at = pos;
        if (msg.isNoteOn()) startVoice (msg.getNoteNumber(), msg.getFloatVelocity());
        else if (msg.isAllNotesOff() || msg.isAllSoundOff()) for (auto& v : voices) { v.on = false; v.s = nullptr; }
    }
    renderSpan (at, n);
    const float pk = buffer.getMagnitude (0, n);
    if (pk > outPeak.load()) outPeak.store (pk);
}

// ---- state
void MergeProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto st = apvts.copyState();
    st.removeChild (st.getChildWithName ("LAYERS"), nullptr);
    juce::ValueTree ls ("LAYERS");
    {
        const juce::ScopedLock sl (layerLock);
        for (auto& s : slots)
            if (s != nullptr)
            {
                juce::ValueTree t ("LAYER");
                t.setProperty ("path", s->path, nullptr); t.setProperty ("gain", s->gainDb, nullptr); t.setProperty ("nudge", s->nudgeMs, nullptr);
                t.setProperty ("tune", s->tune, nullptr); t.setProperty ("flip", s->flipInvert, nullptr); t.setProperty ("mute", s->mute, nullptr);
                t.setProperty ("part", s->part, nullptr); t.setProperty ("sub", s->generated, nullptr);
                if (! s->edit.flat() || ! s->edit.filt.empty() || ! s->edit.drive.empty())
                {
                    const auto& e = s->edit; juce::ValueTree ed ("EDIT");
                    ed.setProperty ("pan", e.pan, nullptr); ed.setProperty ("filt", e.filtType, nullptr); ed.setProperty ("cutoff", e.cutoff, nullptr); ed.setProperty ("reso", e.reso, nullptr);
                    ed.setProperty ("dist", e.distType, nullptr); ed.setProperty ("drive", e.driveDb, nullptr);
                    ed.setProperty ("eqLow", e.eqLow, nullptr); ed.setProperty ("eqMid", e.eqMid, nullptr); ed.setProperty ("eqHigh", e.eqHigh, nullptr);
                    ed.setProperty ("atk", e.atk, nullptr); ed.setProperty ("pump", e.pump, nullptr); ed.setProperty ("sus", e.sus, nullptr); ed.setProperty ("speed", e.speed, nullptr);
                    ed.setProperty ("envGain", envText (e.gain), nullptr); ed.setProperty ("envPitch", envText (e.pitch), nullptr);
                    ed.setProperty ("envFilt", envText (e.filt), nullptr); ed.setProperty ("envDrive", envText (e.drive), nullptr);
                    t.appendChild (ed, nullptr);
                }
                ls.appendChild (t, nullptr);
            }
    }
    st.appendChild (ls, nullptr);
    if (auto xml = st.createXml()) copyXmlToBinary (*xml, dest);
}

void MergeProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    auto st = juce::ValueTree::fromXml (*xml);
    const auto ls = st.getChildWithName ("LAYERS").createCopy();
    st.removeChild (st.getChildWithName ("LAYERS"), nullptr);
    apvts.replaceState (st);
    std::array<std::unique_ptr<mg::Layer>, mg::kMaxLayers> fresh;
    int i = 0;
    for (const auto& t : ls)
    {
        if (i >= mg::kMaxLayers) break;
        auto l = std::make_unique<mg::Layer>();
        if ((bool) t.getProperty ("sub", false)) { l->generated = true; l->sym = "Sb"; l->path = "generated sub"; l->audio.setSize (2, 0); }
        else loadInto (*l, juce::File (t.getProperty ("path").toString()));       // a missing file stays as an empty slot, marked MISSING
        l->part = juce::jlimit (0, 2, (int) t.getProperty ("part", 0));
        if (const auto ed = t.getChildWithName ("EDIT"); ed.isValid())
        {
            auto& e = l->edit; auto f = [&] (const char* id, float d, float lo, float hi) { return juce::jlimit (lo, hi, (float) ed.getProperty (id, d)); };
            e.pan = f ("pan", 0, -1, 1); e.filtType = juce::jlimit (0, mg::filtTypes - 1, (int) ed.getProperty ("filt", 0)); e.cutoff = f ("cutoff", 1000, 20, 20000); e.reso = f ("reso", 0, 0, 100);
            e.distType = juce::jlimit (0, mg::distTypes - 1, (int) ed.getProperty ("dist", 0)); e.driveDb = f ("drive", 12, 0, 36);
            e.eqLow = f ("eqLow", 0, -12, 12); e.eqMid = f ("eqMid", 0, -12, 12); e.eqHigh = f ("eqHigh", 0, -12, 12);
            e.atk = f ("atk", 0, -12, 12); e.pump = f ("pump", 0, -12, 12); e.sus = f ("sus", 0, -12, 12); e.speed = f ("speed", 50, 0, 100);
            e.gain = envFrom (ed.getProperty ("envGain").toString()); e.pitch = envFrom (ed.getProperty ("envPitch").toString());
            e.filt = envFrom (ed.getProperty ("envFilt").toString()); e.drive = envFrom (ed.getProperty ("envDrive").toString());
        }
        l->gainDb = t.getProperty ("gain", 0.0f); l->nudgeMs = t.getProperty ("nudge", 0.0f); l->tune = t.getProperty ("tune", 0.0f);
        l->flipInvert = t.getProperty ("flip", false); l->mute = t.getProperty ("mute", false);
        fresh[(size_t) i++] = std::move (l);
    }
    { const juce::ScopedLock sl (layerLock); slots = std::move (fresh); }
    requestRender();
}

juce::AudioProcessorEditor* MergeProcessor::createEditor() { return new MergeEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MergeProcessor(); }
