#include "PluginProcessor.h"
#include "PluginEditor.h"

const double BackdraftProcessor::kBars[6] = { 0.5, 1, 2, 4, 8, 16 };
const double BackdraftProcessor::kEcho[7] = { 0.25, 1.0 / 3, 0.5, 0.75, 1, 1.5, 2 };   // beats

// makes the sound again a moment after the last change, and when the song's tempo moves
class BackdraftProcessor::Renderer : public juce::Thread
{
public:
    explicit Renderer (BackdraftProcessor& p) : juce::Thread ("BACKDRAFT renderer"), proc (p) { startThread (juce::Thread::Priority::normal); }
    ~Renderer() override { signalThreadShouldExit(); wake.signal(); stopThread (8000); }
    void run() override
    {
        while (! threadShouldExit())
        {
            wake.wait (40); if (threadShouldExit()) break;
            if (! proc.dirty.load() && proc.madeAtBpm.load() > 0 && std::abs (proc.tempo() - proc.madeAtBpm.load()) > 0.005) proc.requestRender();
            if (proc.dirty.load() && juce::Time::getMillisecondCounterHiRes() - proc.lastRequest.load() > 50.0) proc.doRender();
            proc.tidy();
        }
    }
    juce::WaitableEvent wake;
private:
    BackdraftProcessor& proc;
};

juce::AudioProcessorValueTreeState::ParameterLayout BackdraftProcessor::layout()
{
    using F = juce::AudioParameterFloat; using A = juce::AudioParameterFloatAttributes; using C = juce::AudioParameterChoice; using B = juce::AudioParameterBool; using R = juce::NormalisableRange<float>;
    juce::AudioProcessorValueTreeState::ParameterLayout l; const bd::Params d;
    auto id = [] (const juce::String& s) { return juce::ParameterID { s, 1 }; };
    auto pct = [] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; };
    auto db = [] (float v, int) { return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB"; };
    auto st = [] (float v, int) { return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " st"; };
    l.add (std::make_unique<C> (id ("type"), "Type", juce::StringArray { "Riser", "Downlifter", "Drone" }, 0));
    l.add (std::make_unique<C> (id ("len"), "Length", juce::StringArray { "1/2 bar", "1 bar", "2 bars", "4 bars", "8 bars", "16 bars" }, 2));
    l.add (std::make_unique<F> (id ("trimA"), "Sample start", R (0, 100, 0.1f), 0.0f, A().withStringFromValueFunction (pct)));
    l.add (std::make_unique<F> (id ("trimB"), "Sample end", R (0, 100, 0.1f), 100.0f, A().withStringFromValueFunction (pct)));
    l.add (std::make_unique<F> (id ("tune"), "Tune", R (-24, 24, 0.1f), 0.0f, A().withStringFromValueFunction (st)));
    l.add (std::make_unique<F> (id ("wash"), "Space reverb", R (0, 200, 0.1f), 100 * d.wash, A().withStringFromValueFunction (pct)));
    l.add (std::make_unique<F> (id ("rise"), "Rise", R (6, 60, 0.5f), d.rise, A().withStringFromValueFunction (db)));
    l.add (std::make_unique<F> (id ("tone"), "Tone", R (0, 100, 0.1f), 100 * d.tone, A().withStringFromValueFunction (pct)));
    l.add (std::make_unique<F> (id ("grain"), "Grain", R (0, 100, 0.1f), 100 * d.grain, A().withStringFromValueFunction (pct)));
    l.add (std::make_unique<F> (id ("shimmer"), "Shimmer", R (0, 100, 0.1f), 100 * d.shimmer, A().withStringFromValueFunction (pct)));
    l.add (std::make_unique<F> (id ("hit"), "Hit", R (0, 100, 0.1f), 0.0f, A().withStringFromValueFunction (pct)));
    l.add (std::make_unique<B> (id ("echo"), "Echo", d.echo));
    l.add (std::make_unique<C> (id ("eTime"), "Echo time", juce::StringArray { "1/16", "1/8T", "1/8", "1/8D", "1/4", "1/4D", "1/2" }, 2));
    l.add (std::make_unique<C> (id ("eSpeed"), "Echo speed up", juce::StringArray { "Even", "x2", "x4" }, d.speed));
    l.add (std::make_unique<F> (id ("eLevel"), "Echo level", R (-30, 6, 0.1f), d.echoDb, A().withStringFromValueFunction (db)));
    l.add (std::make_unique<B> (id ("eFwd"), "Echo forwards", d.forward));
    const char* nm[] = { "Volume", "Filter", "Pitch", "Width", "Grit" };
    for (int k = 0; k < bd::kLanes; ++k)
    {   const auto& ln = d.lane[(size_t) k];
        l.add (std::make_unique<F> (id (laneId (k, 'a')), juce::String (nm[k]) + " start", R (0, 1), ln.from));
        l.add (std::make_unique<F> (id (laneId (k, 'b')), juce::String (nm[k]) + " drop", R (0, 1), ln.to));
        l.add (std::make_unique<F> (id (laneId (k, 'c')), juce::String (nm[k]) + " bend", R (-1, 1), ln.bend));
        const auto& af = d.after[(size_t) k];
        l.add (std::make_unique<F> (id (laneId (k, 'd')), juce::String (nm[k]) + " after the drop", R (0, 1), af.from));
        l.add (std::make_unique<F> (id (laneId (k, 'e')), juce::String (nm[k]) + " at the end", R (0, 1), af.to));
        l.add (std::make_unique<F> (id (laneId (k, 'f')), juce::String (nm[k]) + " bend after the drop", R (-1, 1), af.bend)); }
    l.add (std::make_unique<C> (id ("drop"), "At the drop", juce::StringArray { "Nothing", "The sample", "Impact", "Both" }, 0));
    l.add (std::make_unique<F> (id ("dropLvl"), "Drop sample level", R (-24, 6, 0.1f), 0.0f, A().withStringFromValueFunction (db)));
    l.add (std::make_unique<F> (id ("iLvl"), "Impact level", R (-24, 6, 0.1f), 0.0f, A().withStringFromValueFunction (db)));
    l.add (std::make_unique<F> (id ("iPitch"), "Impact pitch", R (25, 100, 0.1f), d.hitHz, A().withStringFromValueFunction ([] (float v, int) { const int m = juce::roundToInt (69 + 12 * std::log2 (v / 440)); return juce::String (juce::roundToInt (v)) + " Hz " + juce::MidiMessage::getMidiNoteName (m, true, true, 4); })));
    l.add (std::make_unique<B> (id ("iKey"), "Impact in key", true));
    l.add (std::make_unique<F> (id ("iPunch"), "Impact punch", R (0, 100, 0.1f), 100 * d.punch, A().withStringFromValueFunction (pct)));
    auto sec = [] (float v, int) { return juce::String (v, 2) + " s"; };
    { R r (0.2f, 6, 0.01f); r.setSkewForCentre (1.5f); l.add (std::make_unique<F> (id ("iLen"), "Impact length", r, d.hitSecs, A().withStringFromValueFunction (sec))); }
    l.add (std::make_unique<F> (id ("iNoise"), "Impact noise", R (0, 100, 0.1f), 100 * d.noise, A().withStringFromValueFunction (pct)));
    l.add (std::make_unique<F> (id ("dlAmt"), "Drop delay", R (0, 100, 0.1f), 100 * d.delay, A().withStringFromValueFunction (pct)));
    l.add (std::make_unique<C> (id ("dlTime"), "Drop delay time", juce::StringArray { "1/16", "1/8T", "1/8", "1/8D", "1/4", "1/4D", "1/2" }, 3));
    l.add (std::make_unique<F> (id ("dlFeed"), "Drop delay feedback", R (0, 95, 0.1f), 100 * d.delayFeed, A().withStringFromValueFunction (pct)));
    l.add (std::make_unique<F> (id ("rvAmt"), "Drop reverb", R (0, 100, 0.1f), 100 * d.verb, A().withStringFromValueFunction (pct)));
    { R r (0.2f, 10, 0.01f); r.setSkewForCentre (2.0f); l.add (std::make_unique<F> (id ("rvLen"), "Drop reverb length", r, d.verbSecs, A().withStringFromValueFunction (sec))); }
    const char* fn[] = { "Phaser", "Chorus", "Flanger" }; const int fr[] = { 4, 3, 5 }; const float fd[] = { 60, 45, 70 }, ff[] = { 40, 0, 55 };
    for (int k = 0; k < bd::kFx; ++k)
    {   const juce::String n (fn[k]);
        l.add (std::make_unique<B> (id (fxId (k, "on")), n, false)); l.add (std::make_unique<C> (id (fxId (k, "rate")), n + " rate", juce::StringArray { "1/8", "1/4", "1/2", "1 bar", "2 bars", "4 bars", "8 bars" }, fr[k]));
        l.add (std::make_unique<F> (id (fxId (k, "depth")), n + " depth", R (0, 100, 0.1f), fd[k], A().withStringFromValueFunction (pct))); l.add (std::make_unique<F> (id (fxId (k, "feed")), n + " feedback", R (0, 100, 0.1f), ff[k], A().withStringFromValueFunction (pct)));
        l.add (std::make_unique<F> (id (fxId (k, "mix")), n + " mix", R (0, 100, 0.1f), 60.0f, A().withStringFromValueFunction (pct))); l.add (std::make_unique<F> (id (fxId (k, "build")), n + " build", R (0, 100, 0.1f), 0.0f, A().withStringFromValueFunction (pct))); }
    l.add (std::make_unique<C> (id ("nType"), "Noise", juce::StringArray { "Off", "White", "Pink" }, 0));
    l.add (std::make_unique<F> (id ("nLevel"), "Noise level", R (-36, 6, 0.1f), d.noiseDb, A().withStringFromValueFunction (db)));
    { R r (20, 1000, 1); r.setSkewForCentre (150); l.add (std::make_unique<F> (id ("lowcut"), "Low cut", r, d.lowCut, A().withStringFromValueFunction ([] (float v, int) { return v < 21 ? juce::String ("off") : juce::String (juce::roundToInt (v)) + " Hz"; }))); }
    l.add (std::make_unique<F> (id ("out"), "Output", R (-24, 12, 0.1f), 0.0f, A().withStringFromValueFunction (db)));
    l.add (std::make_unique<F> (id ("tempo"), "Tempo without a DAW", R (60, 200, 0.1f), 128.0f, A().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " BPM"; })));
    l.add (std::make_unique<B> (id ("gate"), "Stop with the note", false));
    l.add (std::make_unique<juce::AudioParameterInt> (id ("seed"), "Variation", 1, 9999, 1));
    return l;
}

BackdraftProcessor::BackdraftProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)), apvts (*this, nullptr, "BACKDRAFT", layout())
{
    formats.registerBasicFormats();
    for (auto* p : getParameters()) if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p)) apvts.addParameterListener (rp->paramID, this);
    renderer = std::make_unique<Renderer> (*this);
}
BackdraftProcessor::~BackdraftProcessor()
{
    for (auto* p : getParameters()) if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p)) apvts.removeParameterListener (rp->paramID, this);
    renderer.reset();
}
bool BackdraftProcessor::isBusesLayoutSupported (const BusesLayout& l) const { const auto o = l.getMainOutputChannelSet(); return o == juce::AudioChannelSet::stereo() || o == juce::AudioChannelSet::mono(); }
void BackdraftProcessor::prepareToPlay (double sr, int)
{
    for (auto& v : voices) v = Voice(); for (auto& u : inUse) u.store (nullptr); if (current != nullptr) inUse[4].store (current);
    playPos.store (-1);
    if (std::abs (sr - hostRate.load()) > 0.5) { hostRate.store (sr); requestRender(); }
}
void BackdraftProcessor::setParam (const juce::String& id, float v) { if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v)); }
double BackdraftProcessor::tempo() const { const double h = hostBpm.load(); return h > 0 ? h : (double) param ("tempo"); }

bd::Params BackdraftProcessor::settings() const
{
    bd::Params p; auto ix = [this] (const char* id) { return juce::roundToInt (param (id)); };
    p.type = ix ("type"); p.bars = kBars[juce::jlimit (0, 5, ix ("len"))]; p.bpm = tempo();
    p.trimA = param ("trimA") / 100; p.trimB = param ("trimB") / 100; p.tune = param ("tune");
    p.rise = param ("rise"); p.tone = param ("tone") / 100; p.grain = param ("grain") / 100; p.shimmer = param ("shimmer") / 100; p.hit = param ("hit") / 100;
    p.echo = param ("echo") > 0.5f; p.echoBeats = kEcho[juce::jlimit (0, 6, ix ("eTime"))]; p.speed = ix ("eSpeed"); p.echoDb = param ("eLevel"); p.forward = param ("eFwd") > 0.5f;
    for (int k = 0; k < bd::kLanes; ++k) { p.lane[(size_t) k] = { param (laneId (k, 'a')), param (laneId (k, 'b')), param (laneId (k, 'c')) }; p.after[(size_t) k] = { param (laneId (k, 'd')), param (laneId (k, 'e')), param (laneId (k, 'f')) }; }
    p.wash = param ("wash") / 100;
    { const juce::ScopedLock sl (lock); for (int k = 0; k < 2 * bd::kLanes; ++k) { auto& ln = k < bd::kLanes ? p.lane[(size_t) k] : p.after[(size_t) (k - bd::kLanes)]; for (auto& q : extra[(size_t) k]) if (ln.dots < bd::kMaxDots) ln.dot[(size_t) ln.dots++] = q; } }
    p.noiseType = ix ("nType"); p.noiseDb = param ("nLevel");
    p.drop = ix ("drop"); p.dropDb = param ("dropLvl"); p.lowCut = param ("lowcut"); p.outDb = param ("out"); p.seed = (std::uint32_t) ix ("seed");
    p.hitDb = param ("iLvl"); p.hitHz = impactHz(); p.punch = param ("iPunch") / 100; p.hitSecs = param ("iLen"); p.noise = param ("iNoise") / 100;
    p.verb = param ("rvAmt") / 100; p.verbSecs = param ("rvLen"); p.delay = param ("dlAmt") / 100; p.delayBeats = (float) kEcho[juce::jlimit (0, 6, juce::roundToInt (param ("dlTime")))]; p.delayFeed = param ("dlFeed") / 100;
    static const double cyc[] = { 0.5, 1, 2, 4, 8, 16, 32 };
    for (int k = 0; k < bd::kFx; ++k) p.fx[(size_t) k] = { param (fxId (k, "on")) > 0.5f, cyc[juce::jlimit (0, 6, juce::roundToInt (param (fxId (k, "rate"))))], param (fxId (k, "depth")) / 100, param (fxId (k, "feed")) / 100, param (fxId (k, "mix")) / 100, param (fxId (k, "build")) / 100 };
    return p;
}

void BackdraftProcessor::setDots (int lane, std::vector<bd::Dot> d)
{
    if (d.size() > (size_t) bd::kMaxDots) d.resize ((size_t) bd::kMaxDots);
    for (auto& q : d) { q.x = lane < bd::kLanes ? juce::jlimit (0.001f, 0.999f, q.x) : juce::jlimit (0.001f, 200.0f, q.x); q.v = juce::jlimit (0.0f, 1.0f, q.v); q.bend = juce::jlimit (-1.0f, 1.0f, q.bend); }
    std::sort (d.begin(), d.end(), [] (const bd::Dot& a, const bd::Dot& b) { return a.x < b.x; });
    { const juce::ScopedLock l (lock); extra[(size_t) lane] = std::move (d); }
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true)); requestRender();
}

// ---------------------------------------------------------------- the key
bd::Key BackdraftProcessor::keyInName (const juce::String& name)     // "..._Fmin", "Vox (C# minor)", "..._F": a bare letter only at the very end
{
    bd::Key k; const auto t = juce::StringArray::fromTokens (name.replace ("minor", "min", true).replace ("major", "maj", true), " _-.()[]", ""); juce::StringArray w; for (auto& x : t) if (x.isNotEmpty()) w.add (x);
    for (int i = w.size(); --i >= 0;)
    {   const auto x = w[i]; const int at = juce::String ("C D EF G A B").indexOfChar (x[0]); if (at < 0) continue; int root = at; auto rest = x.substring (1); bool acc = false;
        if (rest.startsWithChar ('#')) { ++root; acc = true; rest = rest.substring (1); } else if (rest.startsWithChar ('b')) { --root; acc = true; rest = rest.substring (1); }
        int mode = -1; if (rest.isEmpty() && i + 1 < w.size() && (w[i + 1].equalsIgnoreCase ("min") || w[i + 1].equalsIgnoreCase ("maj"))) mode = w[i + 1].equalsIgnoreCase ("min") ? 1 : 0;
        else if (rest == "m" || rest.equalsIgnoreCase ("min")) mode = 1; else if (rest == "M" || rest.equalsIgnoreCase ("maj")) mode = 0; else if (rest.isNotEmpty() || (! acc && i + 1 < w.size())) continue;
        k.root = (root + 12) % 12; k.mode = mode; k.sure = 1; return k; }
    return k;
}
juce::String BackdraftProcessor::keyText (int root, int mode) { static const char* n[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; return root < 0 ? juce::String ("?") : juce::String (n[root % 12]) + (mode == 1 ? " min" : mode == 0 ? " maj" : ""); }
BackdraftProcessor::KeyNow BackdraftProcessor::keyNow() const
{
    KeyNow r; const juce::ScopedLock l (lock); if (source == nullptr) return r; auto k = picked; r.from = KeyNow::Picked;
    if (! k.found()) { k = keyInName (source->name); r.from = KeyNow::Named; } if (! k.found()) { k = heard; r.from = KeyNow::Heard; }
    if (k.found()) { r.root = ((k.root + juce::roundToInt (param ("tune"))) % 12 + 12) % 12; r.mode = k.mode; } return r;
}
void BackdraftProcessor::pickKey (int root, int mode)
{
    { const juce::ScopedLock l (lock); picked = {}; if (root >= 0) { picked.root = ((root - juce::roundToInt (param ("tune"))) % 12 + 12) % 12; picked.mode = mode; } }
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true)); requestRender();
}
float BackdraftProcessor::impactHz() const
{
    const float hz = param ("iPitch"); if (param ("iKey") < 0.5f) return hz; const auto k = keyNow(); if (k.root < 0) return hz;
    const double st = 69 + 12 * std::log2 (hz / 440.0), n = k.root + 12 * std::round ((st - k.root) / 12); return (float) (440 * std::pow (2.0, (n - 69) / 12));
}
void BackdraftProcessor::listen()                                    // (the renderer's thread; again when the sample or its ends change)
{
    const auto s = sample(); const float a = param ("trimA") / 100, b = param ("trimB") / 100; if (s == heardIn && a == heardA && b == heardB) return;
    const auto k = s != nullptr ? bd::findKey (s->audio, s->rate, a, b) : bd::Key(); const juce::ScopedLock l (lock); heard = k; heardIn = s; heardA = a; heardB = b;
}

// ---------------------------------------------------------------- the sample
static std::shared_ptr<BackdraftProcessor::Sample> readAll (juce::AudioFormatReader& r, const juce::String& name)
{
    const int n = (int) std::min<juce::int64> (r.lengthInSamples, (juce::int64) (6.0 * r.sampleRate)); if (n < 32) return {};   // (up to 6 s)
    juce::AudioBuffer<float> b (2, n); r.read (&b, 0, n, 0, true, true);
    auto s = std::make_shared<BackdraftProcessor::Sample>(); s->rate = r.sampleRate; s->name = name;
    for (int c = 0; c < 2; ++c) { const float* x = b.getReadPointer (r.numChannels > 1 ? c : 0); s->audio[(size_t) c].assign (x, x + n); }
    if (const double pk = bd::peakOf (s->audio); pk > 1.0) for (auto& c : s->audio) for (auto& v : c) v = (float) (v / pk);   // (a hot float file)
    return s;
}
bool BackdraftProcessor::loadSample (const juce::File& f)
{
    std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (f)); if (r == nullptr) return false;
    auto s = readAll (*r, f.getFileNameWithoutExtension()); if (s == nullptr) return false;
    { const juce::ScopedLock l (lock); source = s; picked = {}; heard = {}; }
    setParam ("trimA", 0); setParam ("trimB", 100); requestRender(); return true;
}

// ---------------------------------------------------------------- making the sound
void BackdraftProcessor::requestRender() { lastRequest.store (juce::Time::getMillisecondCounterHiRes()); dirty.store (true); if (renderer) renderer->wake.signal(); }
void BackdraftProcessor::doRender()
{
    busy.store (true); dirty.store (false);
    listen(); const auto src = sample(); const auto p = settings(); madeAtBpm.store (p.bpm);
    if (src != nullptr)
    {   auto r = std::make_shared<const bd::Result> (bd::render (src->audio, src->rate, p, hostRate.load()));
        { const juce::SpinLock::ScopedLockType sl (soundLock); keep.push_back (r); pending = r; }
        { const juce::ScopedLock l (lock); result = r; }
        renders.fetch_add (1); }
    busy.store (false);
}
void BackdraftProcessor::tidy()                                      // frees what no voice plays any more (never on the audio thread)
{
    std::vector<Sound> gone;
    {   const juce::SpinLock::ScopedLockType sl (soundLock);
        for (size_t i = keep.size(); i-- > 0;)
        {   bool used = keep[i] == pending || i + 1 == keep.size(); for (auto& u : inUse) used |= u.load() == keep[i].get();
            if (! used) { gone.push_back (std::move (keep[i])); keep.erase (keep.begin() + (long) i); } } }
}
juce::String BackdraftProcessor::outName() const
{
    const auto s = sample(); const auto p = settings(); const char* ty[] = { "riser", "downlifter", "drone" };
    return juce::File::createLegalFileName ((s != nullptr ? s->name : juce::String ("sample")) + " " + ty[juce::jlimit (0, 2, p.type)] + " " + (p.bars < 1 ? juce::String ("half bar") : juce::String ((int) p.bars) + (p.bars > 1 ? " bars" : " bar")) + " " + juce::String (juce::roundToInt (p.bpm)) + "bpm");
}
bool BackdraftProcessor::exportWav (const juce::File& f) const
{
    const auto r = latest(); if (r == nullptr || r->audio[0].empty()) return false;
    f.deleteFile(); std::unique_ptr<juce::FileOutputStream> os (f.createOutputStream()); if (os == nullptr) return false;
    juce::WavAudioFormat wav; std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), r->rate, 2, 24, {}, 0)); if (w == nullptr) return false;
    os.release(); const float* ch[2] = { r->audio[0].data(), r->audio[1].data() };
    return w->writeFromFloatArrays (ch, 2, (int) r->audio[0].size());
}

// ---------------------------------------------------------------- ANOTHER
void BackdraftProcessor::another()
{
    std::vector<std::pair<juce::String, float>> now; juce::StringArray ids { "rise", "tone", "grain", "shimmer", "echo", "eTime", "eSpeed", "eLevel", "eFwd", "tune", "seed", "nType", "nLevel" };
    for (int k = 0; k < bd::kLanes; ++k) for (char c : { 'a', 'b', 'c' }) ids.add (laneId (k, c));
    for (int k = 0; k < bd::kFx; ++k) for (const char* w : { "on", "rate", "depth", "feed", "mix", "build" }) ids.add (fxId (k, w));
    for (auto& i : ids) now.push_back ({ i, param (i) });
    { Before b { std::move (now), {} }; for (int k = 0; k < bd::kLanes; ++k) b.extra[(size_t) k] = dots (k); history.push_back (std::move (b)); } if (history.size() > 50) history.erase (history.begin());
    auto& r = juce::Random::getSystemRandom(); auto in = [&] (float a, float b) { return a + (b - a) * r.nextFloat(); }; auto odds = [&] (float p) { return r.nextFloat() < p; };
    setParam ("seed", (float) (1 + r.nextInt (9998)));
    if (juce::roundToInt (param ("type")) == bd::Downlifter) { fallAway (r); return; }
    setParam ("rise", in (22, 50)); setParam ("tone", in (30, 100)); setParam ("grain", odds (0.6f) ? 0.0f : in (35, 85)); setParam ("shimmer", odds (0.4f) ? 0.0f : in (15, 75));
    setParam ("echo", odds (0.7f) ? 1.0f : 0.0f); { const int t[] = { 0, 2, 2, 3, 4, 4 }; setParam ("eTime", (float) t[r.nextInt (6)]); } setParam ("eSpeed", (float) (odds (0.3f) ? 0 : 1 + r.nextInt (2))); setParam ("eLevel", in (-14, -2)); setParam ("eFwd", odds (0.65f) ? 1.0f : 0.0f);
    setParam ("tune", odds (0.65f) ? 0.0f : odds (0.5f) ? -12.0f : 12.0f);
    setParam ("nType", (float) (odds (0.4f) ? bd::NoNoise : odds (0.5f) ? bd::White : bd::Pink)); setParam ("nLevel", in (-20, -5));   // most of them with noise under
    auto lane = [&] (int k, float a, float b, float c) { setParam (laneId (k, 'a'), a); setParam (laneId (k, 'b'), b); setParam (laneId (k, 'c'), c); if (! dots (k).empty()) setDots (k, {}); };
    lane (bd::Volume, 1, 1, 0); lane (bd::Filter, in (0.3f, 0.75f), 1, in (-0.3f, 0.5f));
    if (odds (0.5f)) lane (bd::Pitch, 0.5f, 0.5f, 0); else lane (bd::Pitch, 0.5f + (odds (0.75f) ? -1.0f : 1.0f) * (float) std::array<int, 3> { 7, 12, 24 }[(size_t) r.nextInt (3)] / 48.0f, 0.5f, in (-0.2f, 0.6f));   // ends in tune
    lane (bd::Width, in (0, 0.4f), in (0.45f, 0.8f), in (-0.3f, 0.3f)); if (odds (0.6f)) lane (bd::Grit, 0, 0, 0); else lane (bd::Grit, 0, in (0.15f, 0.6f), in (0, 0.7f));
    const int pick = odds (0.5f) ? -1 : r.nextInt (bd::kFx);        // half of them with one of the effects
    for (int k = 0; k < bd::kFx; ++k) { setParam (fxId (k, "on"), k == pick ? 1.0f : 0.0f); if (k != pick) continue; setParam (fxId (k, "rate"), (float) (k == bd::Chorus ? 2 + r.nextInt (3) : 3 + r.nextInt (3))); setParam (fxId (k, "depth"), in (35, 90)); setParam (fxId (k, "feed"), k == bd::Chorus ? 0.0f : in (20, 75)); setParam (fxId (k, "mix"), in (40, 85)); setParam (fxId (k, "build"), odds (0.5f) ? 0.0f : 100.0f); }
}
// A downlifter's own dice: it starts bright and full on the drop, then falls: darker, lower, further apart. (The lines run
// from its far end, 'a', to the drop, 'b'.)
void BackdraftProcessor::fallAway (juce::Random& r)
{
    auto in = [&] (float a, float b) { return a + (b - a) * r.nextFloat(); }; auto odds = [&] (float p) { return r.nextFloat() < p; };
    auto lane = [&] (int k, float a, float b, float c) { setParam (laneId (k, 'a'), a); setParam (laneId (k, 'b'), b); setParam (laneId (k, 'c'), c); if (! dots (k).empty()) setDots (k, {}); };
    setParam ("rise", in (24, 44)); setParam ("tone", in (20, 75)); setParam ("grain", odds (0.7f) ? 0.0f : in (30, 70)); setParam ("shimmer", odds (0.6f) ? 0.0f : in (10, 45));
    setParam ("echo", odds (0.5f) ? 1.0f : 0.0f); { const int t[] = { 2, 3, 4, 4, 5 }; setParam ("eTime", (float) t[r.nextInt (5)]); } setParam ("eSpeed", odds (0.7f) ? 0.0f : 1.0f); setParam ("eLevel", in (-16, -6)); setParam ("eFwd", odds (0.8f) ? 1.0f : 0.0f);
    setParam ("tune", odds (0.6f) ? 0.0f : odds (0.75f) ? -12.0f : 12.0f);
    setParam ("nType", (float) (odds (0.2f) ? bd::NoNoise : odds (0.6f) ? bd::White : bd::Pink)); setParam ("nLevel", in (-14, -2));
    lane (bd::Volume, 1, 1, 0); lane (bd::Filter, in (0.15f, 0.45f), in (0.9f, 1.0f), in (-0.4f, 0.3f));
    if (odds (0.2f)) lane (bd::Pitch, 0.5f, 0.5f, 0); else lane (bd::Pitch, 0.5f - (float) std::array<int, 4> { 7, 12, 12, 24 }[(size_t) r.nextInt (4)] / 48.0f, 0.5f, in (-0.4f, 0.5f));   // it starts in tune and falls
    if (odds (0.6f)) lane (bd::Width, in (0.65f, 0.95f), in (0.35f, 0.55f), in (-0.3f, 0.3f)); else lane (bd::Width, in (0.1f, 0.35f), in (0.6f, 0.85f), in (-0.3f, 0.3f));   // opens out, or closes in
    if (odds (0.7f)) lane (bd::Grit, 0, 0, 0); else lane (bd::Grit, 0, in (0.2f, 0.7f), in (0.2f, 0.8f));      // dirty on the drop, clean after
    const int pick = odds (0.4f) ? -1 : odds (0.45f) ? bd::Phaser : odds (0.65f) ? bd::Flanger : bd::Chorus;   // slow sweeps
    for (int k = 0; k < bd::kFx; ++k) { setParam (fxId (k, "on"), k == pick ? 1.0f : 0.0f); if (k != pick) continue; setParam (fxId (k, "rate"), (float) (3 + r.nextInt (4))); setParam (fxId (k, "depth"), in (50, 100)); setParam (fxId (k, "feed"), k == bd::Chorus ? 0.0f : in (30, 75)); setParam (fxId (k, "mix"), in (45, 90)); setParam (fxId (k, "build"), 0.0f); }
}
void BackdraftProcessor::back() { if (history.empty()) return; const auto h = history.back(); history.pop_back(); for (auto& [i, v] : h.values) setParam (i, v); for (int k = 0; k < bd::kLanes; ++k) setDots (k, h.extra[(size_t) k]); }

// ---------------------------------------------------------------- playing
void BackdraftProcessor::endAll() { for (auto& v : voices) if (v.on) v.ending = true; }
void BackdraftProcessor::start (int note, float vel)
{
    if (current == nullptr || current->audio[0].empty()) return;
    endAll();                                                       // one at a time: the last one fades out in a few ms
    int at = -1; for (int i = 0; i < 4; ++i) if (! voices[(size_t) i].on) { at = i; break; }
    if (at < 0) { at = 0; for (int i = 1; i < 4; ++i) if (voices[(size_t) i].env < voices[(size_t) at].env) at = i; }
    Voice v; v.s = current; v.on = true; v.env = 1; v.note = note; v.gain = std::pow (juce::jlimit (0.0f, 1.0f, vel), 0.8f); voices[(size_t) at] = v; inUse[at].store (current);
}
void BackdraftProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals nd; buffer.clear();
    if (auto* h = getPlayHead()) if (const auto pos = h->getPosition()) if (const auto b = pos->getBpm()) if (*b > 20 && *b < 999) hostBpm.store (*b);
    {   const juce::SpinLock::ScopedTryLockType sl (soundLock);
        if (sl.isLocked() && pending != nullptr) { current = pending.get(); inUse[4].store (current); pending = nullptr; } }      // (`keep` holds it while inUse names it)
    if (stopWanted.exchange (false)) endAll();
    if (previewWanted.exchange (false)) start (-1, 1.0f);
    const int n = buffer.getNumSamples(), nch = juce::jmin (2, buffer.getNumChannels()); const double sr = juce::jmax (8000.0, hostRate.load()); const float fall = (float) (1.0 / (0.008 * sr)); const bool gate = param ("gate") > 0.5f;
    auto span = [&] (int from, int to)
    {   for (int vi = 0; vi < 4; ++vi)
        {   auto& v = voices[(size_t) vi]; if (! v.on) continue;
            const long len = (long) v.s->audio[0].size(); const double step = v.s->rate / sr;
            for (int i = from; i < to; ++i)
            {   const long a = (long) v.pos; if (a >= len || v.env <= 0) { v.on = false; v.s = nullptr; inUse[vi].store (nullptr); break; }
                const float fr = (float) (v.pos - a), g = v.gain * v.env; float y[2];
                for (int c = 0; c < 2; ++c) { const auto& x = v.s->audio[(size_t) c]; const float x0 = x[(size_t) a], x1 = a + 1 < len ? x[(size_t) a + 1] : 0.0f; y[c] = g * (x0 + fr * (x1 - x0)); }
                if (nch > 1) { buffer.addSample (0, i, y[0]); buffer.addSample (1, i, y[1]); } else if (nch == 1) buffer.addSample (0, i, 0.5f * (y[0] + y[1]));
                v.pos += step; if (v.ending) v.env -= fall; } } };
    int at = 0;
    for (const auto m : midi)
    {   const auto msg = m.getMessage(); const int p = juce::jlimit (0, n, m.samplePosition); span (at, p); at = p;
        if (msg.isNoteOn()) start (msg.getNoteNumber(), msg.getFloatVelocity());
        else if (msg.isNoteOff() && gate) { for (auto& v : voices) if (v.on && v.note == msg.getNoteNumber()) v.ending = true; }
        else if (msg.isAllNotesOff() || msg.isAllSoundOff()) endAll(); }
    span (at, n);
    float pp = -1; for (auto& v : voices) if (v.on && ! v.ending) pp = (float) v.pos; playPos.store (pp);
}

// ---------------------------------------------------------------- the project
void BackdraftProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto st = apvts.copyState(); st.removeChild (st.getChildWithName ("SAMPLE"), nullptr);
    for (int k = 0; k < 2 * bd::kLanes; ++k)
    {   juce::String t; for (auto& q : dots (k)) t << juce::String (q.x, 5) << "," << juce::String (q.v, 5) << "," << juce::String (q.bend, 5) << ";";
        const juce::Identifier key ("dots" + juce::String (k)); if (t.isEmpty()) st.removeProperty (key, nullptr); else st.setProperty (key, t, nullptr); }
    { const juce::ScopedLock l (lock); if (picked.found()) st.setProperty ("key", juce::String (picked.root) + "," + juce::String (picked.mode), nullptr); else st.removeProperty ("key", nullptr); }
    if (const auto s = sample())
    {   juce::MemoryBlock mb; bool ok = false;                         // the sample itself, packed without loss
        juce::FlacAudioFormat flac; juce::WavAudioFormat wav;           // (WAV for a rate FLAC doesn't take)
        for (juce::AudioFormat* f : { (juce::AudioFormat*) &flac, (juce::AudioFormat*) &wav })
        {   if (ok) break; mb.reset(); auto os = std::make_unique<juce::MemoryOutputStream> (mb, false);
            if (auto w = std::unique_ptr<juce::AudioFormatWriter> (f->createWriterFor (os.get(), s->rate, 2, 24, {}, f == &flac ? 5 : 0)))
            {   os.release(); const float* ch[2] = { s->audio[0].data(), s->audio[1].data() }; ok = w->writeFromFloatArrays (ch, 2, (int) s->audio[0].size()); } }
        if (ok) { juce::ValueTree t ("SAMPLE"); t.setProperty ("name", s->name, nullptr); t.setProperty ("data", mb.toBase64Encoding(), nullptr); st.appendChild (t, nullptr); } }
    if (auto xml = st.createXml()) copyXmlToBinary (*xml, dest);
}
void BackdraftProcessor::setStateInformation (const void* data, int size)
{
    const auto xml = getXmlFromBinary (data, size); if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    auto st = juce::ValueTree::fromXml (*xml); const auto t = st.getChildWithName ("SAMPLE").createCopy(); st.removeChild (st.getChildWithName ("SAMPLE"), nullptr);
    const bool older = ! st.getChildWithProperty ("id", "iKey").isValid(); apvts.replaceState (st); if (older) setParam ("iKey", 0);   // (made before the impact knew the key: it stays where it was)
    { const auto v = juce::StringArray::fromTokens (st["key"].toString(), ",", ""); const juce::ScopedLock l (lock); picked = {}; heard = {}; if (v.size() == 2) { picked.root = juce::jlimit (0, 11, v[0].getIntValue()); picked.mode = juce::jlimit (-1, 1, v[1].getIntValue()); } }
    std::shared_ptr<Sample> s;
    if (t.isValid()) { juce::MemoryBlock mb; if (mb.fromBase64Encoding (t["data"].toString())) { if (auto r = std::unique_ptr<juce::AudioFormatReader> (formats.createReaderFor (std::make_unique<juce::MemoryInputStream> (mb, false)))) s = readAll (*r, t["name"].toString()); } }
    for (int k = 0; k < 2 * bd::kLanes; ++k)
    {   std::vector<bd::Dot> d; for (auto& one : juce::StringArray::fromTokens (st["dots" + juce::String (k)].toString(), ";", "")) { const auto v = juce::StringArray::fromTokens (one, ",", ""); if (v.size() == 3) d.push_back ({ v[0].getFloatValue(), v[1].getFloatValue(), v[2].getFloatValue() }); }
        if (d.size() > (size_t) bd::kMaxDots) d.resize ((size_t) bd::kMaxDots); std::sort (d.begin(), d.end(), [] (const bd::Dot& a, const bd::Dot& b) { return a.x < b.x; }); const juce::ScopedLock l (lock); extra[(size_t) k] = std::move (d); }
    { const juce::ScopedLock l (lock); source = s; if (s == nullptr) result = nullptr; }
    requestRender();
}

juce::AudioProcessorEditor* BackdraftProcessor::createEditor() { return new BackdraftEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new BackdraftProcessor(); }
