#include "PluginProcessor.h"
#ifndef VERDICT_NO_EDITOR
 #include "PluginEditor.h"
#endif

namespace
{
juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    using namespace juce; AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "line", 1 }, "Cut when at least this sure", NormalisableRange<float> (30.0f, 99.0f, 1.0f), 75.0f, AudioParameterFloatAttributes().withLabel ("%")));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "track", 1 }, "Track type", VerdictProcessor::trackTypes(), 0));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "guard", 1 }, "Peak guard", true));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "compare", 1 }, "Bypass, level-matched", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "balOn", 1 }, "Balance", true));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "balAmount", 1 }, "Balance: verdicts", NormalisableRange<float> (0.0f, 150.0f, 1.0f), 100.0f, AudioParameterFloatAttributes().withLabel ("%")));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "balEase", 1 }, "Balance: ease", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 0.0f, AudioParameterFloatAttributes().withLabel ("%")));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "balLift", 1 }, "Balance: lift", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 0.0f, AudioParameterFloatAttributes().withLabel ("%")));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "balTilt", 1 }, "Balance: tilt", NormalisableRange<float> (-100.0f, 100.0f, 1.0f), 0.0f, AudioParameterFloatAttributes().withLabel ("%")));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "balLow", 1 }, "Balance: keep low end", true));
    return l;
}
juce::File settingsFile() { return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Noise Division").getChildFile ("VERDICT.settings"); }
juce::String clock (double s) { const int t = (int) std::floor (s + 0.5); return juce::String (t / 60) + ":" + juce::String (t % 60).paddedLeft ('0', 2); }
}

VerdictProcessor::VerdictProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true).withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      juce::Thread ("VERDICT analysis"), apvts (*this, &undo, "VERDICT", layout())
{
    samples.assign ((size_t) sampleFifo.getTotalSize(), 0.0f); samplesR = samples; heads.assign ((size_t) headFifo.getTotalSize(), Head { 0, 0 }); monoScratch.assign (8192, 0.0f);
    { juce::PropertiesFile::Options o; juce::PropertiesFile f (settingsFile(), o); dark = f.getBoolValue ("dark", false); }
    cutter.prepare (48000.0); startThread (juce::Thread::Priority::low); startTimerHz (15);
}
VerdictProcessor::~VerdictProcessor() { stopTimer(); stopThread (4000); }

void VerdictProcessor::setDarkLook (bool d)
{
    dark = d; juce::PropertiesFile::Options o; settingsFile().getParentDirectory().createDirectory();
    juce::PropertiesFile f (settingsFile(), o); f.setValue ("dark", d); f.saveIfNeeded();
}

bool VerdictProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo()) && (in == out || in == juce::AudioChannelSet::mono());
}

void VerdictProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate; if (std::abs (hostRate.load() - sampleRate) > 0.5) { hostRate.store (sampleRate); rateChanged.store (true); }
    const double kin = cutter.guardPeakIn(), kout = cutter.guardPeakOut(); cutter.prepare (sampleRate); cutter.setGuardMemory (kin, kout);
    monoScratch.assign ((size_t) std::max (8192, samplesPerBlock * 2), 0.0f); setLatencySamples (0); seenVersion = -1;      // the cuts are handed over again
}

void VerdictProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    for (int c = getTotalNumInputChannels(); c < getTotalNumOutputChannels(); ++c) buffer.clear (c, 0, buffer.getNumSamples());      // no latency: the sound simply passes
}

void VerdictProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals; nd::cleanInput (buffer);
    const int all = buffer.getNumSamples(), ins = getTotalNumInputChannels(), outs = getTotalNumOutputChannels(); if (all <= 0 || buffer.getNumChannels() < 1 || monoScratch.size() < 2) return;

    // where in the song?
    bool play = false; double pos0 = posNow.load();
    if (auto* ph = getPlayHead()) if (auto p = ph->getPosition()) { play = p->getIsPlaying(); if (auto t = p->getTimeInSamples()) pos0 = (double) *t / sr; else if (auto s = p->getTimeInSeconds()) pos0 = *s; }
    playing.store (play); if (play) posNow.store (pos0 + all / sr);

    // a block bigger than announced is taken in pieces that fit the reserve (nothing is allocated here)
    const int most = (int) monoScratch.size() / 2;
    for (int off = 0; off < all; off += most)
    {
        const int n = std::min (most, all - off); const double pos = pos0 + off / sr;
        float* L = buffer.getWritePointer (0) + off; float* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) + off : monoScratch.data() + n;
        if (ins < 2 || buffer.getNumChannels() < 2) std::memcpy (R, L, sizeof (float) * (size_t) n);      // a mono track: both sides alike
        processPiece (L, R, n, play, pos);
    }
    for (int c = std::max (2, ins); c < outs && c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, all);
}

void VerdictProcessor::processPiece (float* L, float* R, int n, bool play, double pos)
{

    // hand the sound to the analysis (mono), with its place in the song
    float* mono = monoScratch.data(); for (int i = 0; i < n; ++i) mono[i] = 0.5f * (L[i] + R[i]);
    if (hearing.load (std::memory_order_relaxed) && play && sampleFifo.getFreeSpace() >= n && headFifo.getFreeSpace() >= 1)
    {
        int s1, n1, s2, n2; sampleFifo.prepareToWrite (n, s1, n1, s2, n2);
        if (n1 > 0) { std::memcpy (samples.data() + s1, L, sizeof (float) * (size_t) n1); std::memcpy (samplesR.data() + s1, R, sizeof (float) * (size_t) n1); }
        if (n2 > 0) { std::memcpy (samples.data() + s2, L + n1, sizeof (float) * (size_t) n2); std::memcpy (samplesR.data() + s2, R + n1, sizeof (float) * (size_t) n2); }
        sampleFifo.finishedWrite (n1 + n2);
        headFifo.prepareToWrite (1, s1, n1, s2, n2); if (n1 > 0) heads[(size_t) s1] = { pos, n }; else if (n2 > 0) heads[(size_t) s2] = { pos, n }; headFifo.finishedWrite (1);
    }
    { int p = scopePos.load (std::memory_order_relaxed); for (int i = 0; i < n; ++i) scopeIn[(p + i) & (kScope - 1)] = mono[i]; }

    // new decisions from the window
    if (cutsWaiting.load (std::memory_order_relaxed)) { const juce::SpinLock::ScopedTryLockType l (cutLock); if (l.isLocked()) { if (pendingTrim >= 0) { cutter.setGuardMemory (pendingIn, pendingOut); pendingTrim = -1; } cutter.setCuts (pendingCuts); cutter.balance.setMoves (pendingMoves); cutsWaiting.store (false); } }
    cutter.guard.store (param ("guard") > 0.5f, std::memory_order_relaxed); cutter.bypass.store (param ("compare") > 0.5f, std::memory_order_relaxed);
    { auto& b = cutter.balance; b.on.store (param ("balOn") > 0.5f, std::memory_order_relaxed); b.keepLow.store (param ("balLow") > 0.5f, std::memory_order_relaxed); b.amount.store (param ("balAmount") * 0.01f, std::memory_order_relaxed);
      b.ease.store (param ("balEase") * 0.01f, std::memory_order_relaxed); b.lift.store (param ("balLift") * 0.01f, std::memory_order_relaxed); b.tilt.store (param ("balTilt") * 0.01f, std::memory_order_relaxed); }
    cutter.process (L, R, n, play ? pos : -1.0);

    { int p = scopePos.load (std::memory_order_relaxed); for (int i = 0; i < n; ++i) scopeOut[(p + i) & (kScope - 1)] = 0.5f * (L[i] + R[i]); scopePos.store ((p + n) & (kScope - 1), std::memory_order_relaxed); }
}

// ---------------------------------------------------------------------------------------------------------- analysis thread
verdict::Settings VerdictProcessor::settingsNow() const
{
    verdict::Settings s; const int t = (int) param ("track");
    if (t == 1) { s.minHz = 80; s.minQ = 8.0f; }                 // vocal: vowels are broad; only narrow things count
    if (t == 2) { s.maxHz = 3000; }                              // bass
    if (t == 5 || t == 6 || t == 7) s.expectHits = true;         // drums, snare, toms
    if (t == 6) s.minHz = 100; if (t == 8) s.minHz = 200;        // snare; overheads
    return s;
}

void VerdictProcessor::takeVerdict()
{
    auto found = analyzer.verdict (settingsNow()); std::vector<Item> next; const auto old = items();
    for (auto& e : found)
    {
        Item it; it.e = e;
        for (auto& o : old) if (std::abs (1200.0 * std::log2 (o.e.freq / e.freq)) < 50.0) { it.choice = o.choice; it.mode = o.mode; it.follow = o.follow; it.depth = o.depth; break; }      // the user's own choices stay
        next.push_back (std::move (it));
    }
    // the tone: the song against the range, its parts against the song, and what the loudest peaks have in common
    auto rep = verdict::toneVerdict (analyzer, peaks, (int) param ("track") == 0); std::vector<ToneItem> nextTone; const auto oldTone = toneItems();
    for (auto& f : rep.finds) { ToneItem t; t.f = f; for (auto& o : oldTone) if (o.f.kind == f.kind && o.f.title == f.title) { t.choice = o.choice; break; } nextTone.push_back (std::move (t)); }
    heardSeconds.store (analyzer.secondsHeard()); songSeconds.store (std::max (songSeconds.load(), analyzer.songSeconds()));
    { const juce::ScopedLock l (itemLock); list = std::move (next); tone = std::move (nextTone); curve = rep.curve; hasCurve = rep.hasCurve; if (sayHeard.exchange (false)) note = "Heard " + clock (analyzer.secondsHeard()) + " of the song."; } version.fetch_add (1);
}

void VerdictProcessor::run()
{
    std::vector<float> tmp (16384), tmpR (16384); juce::int64 lastVerdict = 0;
    while (! threadShouldExit())
    {
        if (rateChanged.exchange (false) || wantClear.exchange (false))
        {   // start afresh: drop what is still on its way, and get ready at the host's rate
            sampleFifo.finishedRead (sampleFifo.getNumReady()); headFifo.finishedRead (headFifo.getNumReady()); anRate = hostRate.load(); analyzer.prepare (anRate, 720.0); peaks.prepare (anRate); expectPos = -1; heardSeconds.store (0); songSeconds.store (0);
        }
        bool got = false;
        while (headFifo.getNumReady() > 0 && ! threadShouldExit())
        {
            int s1, n1, s2, n2; headFifo.prepareToRead (1, s1, n1, s2, n2); const Head h = n1 > 0 ? heads[(size_t) s1] : heads[(size_t) s2]; headFifo.finishedRead (1);
            if (h.n <= 0 || h.n > sampleFifo.getNumReady()) break; if ((int) tmp.size() < h.n) { tmp.resize ((size_t) h.n); tmpR.resize ((size_t) h.n); }
            sampleFifo.prepareToRead (h.n, s1, n1, s2, n2);
            if (n1 > 0) { std::memcpy (tmp.data(), samples.data() + s1, sizeof (float) * (size_t) n1); std::memcpy (tmpR.data(), samplesR.data() + s1, sizeof (float) * (size_t) n1); }
            if (n2 > 0) { std::memcpy (tmp.data() + n1, samples.data() + s2, sizeof (float) * (size_t) n2); std::memcpy (tmpR.data() + n1, samplesR.data() + s2, sizeof (float) * (size_t) n2); }
            sampleFifo.finishedRead (n1 + n2);
            if (anRate <= 0) continue; double at = h.pos * anRate; if (expectPos < 0 || std::abs (at - expectPos) > 2.0) analyzer.setPosition (at); else at = expectPos;      // the song jumped, or looped
            peaks.process (tmp.data(), tmpR.data(), h.n, (juce::int64) std::llround (at));      // (the peak map wants both sides)
            for (int i = 0; i < h.n; ++i) tmp[(size_t) i] = 0.5f * (tmp[(size_t) i] + tmpR[(size_t) i]);
            analyzer.push (tmp.data(), h.n); expectPos = at + h.n; got = true;
        }
        if (got) songSeconds.store (std::max (songSeconds.load(), analyzer.songSeconds()));
        juce::File f; { const juce::ScopedLock l (fileLock); f = pendingFile; pendingFile = juce::File(); }
        if (f.existsAsFile())
        {
            fileBusy.store (true); progress.store (0); juce::AudioFormatManager fm; fm.registerBasicFormats(); std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f)); juce::String say = "Could not read that file.";
            if (r != nullptr && r->sampleRate > 8000 && r->lengthInSamples > (juce::int64) r->sampleRate)
            {
                const double secs = (double) r->lengthInSamples / r->sampleRate; anRate = r->sampleRate; analyzer.prepare (anRate, std::min (1800.0, secs + 2.0)); analyzer.setPosition (0); peaks.prepare (anRate); expectPos = -1;
                juce::AudioBuffer<float> buf ((int) r->numChannels, 32768); std::vector<float> mono (32768);
                for (juce::int64 at = 0; at < r->lengthInSamples && ! threadShouldExit(); at += 32768)
                {
                    const int n = (int) std::min<juce::int64> (32768, r->lengthInSamples - at); r->read (&buf, 0, n, at, true, true);
                    for (int i = 0; i < n; ++i) { float s = 0; for (int c = 0; c < buf.getNumChannels(); ++c) s += buf.getSample (c, i); mono[(size_t) i] = s / (float) buf.getNumChannels(); }
                    peaks.process (buf.getReadPointer (0), buf.getReadPointer (buf.getNumChannels() > 1 ? 1 : 0), n, at);
                    analyzer.push (mono.data(), n); progress.store ((float) ((double) (at + n) / (double) r->lengthInSamples));
                }
                songSeconds.store (analyzer.songSeconds()); say = "Bounce heard in full, " + clock (secs) + "."; wantVerdict.store (true);
            }
            { const juce::ScopedLock l (itemLock); note = say; } fileBusy.store (false);
        }
        const auto now = juce::Time::currentTimeMillis();
        if (hearing.load() && got && now - lastVerdict > 5000 && analyzer.numFrames() > 200) wantVerdict.store (true);      // while listening: a first verdict every few seconds
        if (wantVerdict.exchange (false)) { takeVerdict(); lastVerdict = juce::Time::currentTimeMillis(); }
        wait (15);
    }
}

void VerdictProcessor::startHearing() { { const juce::ScopedLock l (itemLock); note = "Listening. Play the song from start to end."; } stoppedFor.store (0); wantClear.store (true); hearing.store (true); }
void VerdictProcessor::stopHearing()
{
    if (! hearing.exchange (false)) return; sayHeard.store (true); wantVerdict.store (true);
}
void VerdictProcessor::analyseFile (const juce::File& f) { hearing.store (false); const juce::ScopedLock l (fileLock); pendingFile = f; }

// ---------------------------------------------------------------------------------------------------------- message thread
bool VerdictProcessor::isCut (const Item& it) const
{
    if (it.choice == 1) return true; if (it.choice == 2) return false;
    return it.e.confidence >= (float) verdict::lineFor (it.e.freq, param ("line") / 100.0);
}
void VerdictProcessor::setChoice (int i, int c) { { const juce::ScopedLock l (itemLock); if (i < 0 || i >= (int) list.size()) return; list[(size_t) i].choice = c; } seenVersion = -1; }
void VerdictProcessor::setMode (int i, int m) { { const juce::ScopedLock l (itemLock); if (i < 0 || i >= (int) list.size()) return; list[(size_t) i].mode = m; } seenVersion = -1; }
void VerdictProcessor::setToneChoice (int i, int c) { { const juce::ScopedLock l (itemLock); if (i < 0 || i >= (int) tone.size()) return; tone[(size_t) i].choice = c; } seenVersion = -1; }
bool VerdictProcessor::isMade (const ToneItem& t) const
{
    if (t.f.gainDb == 0.0f || t.choice == 2) return false; if (t.choice == 1) return true;
    return t.f.confidence >= (float) verdict::lineFor (t.f.hz, param ("line") / 100.0);
}
float VerdictProcessor::maxDepth (const Item& it) { return verdict::maxDepthAt (it.e.freq); }
float VerdictProcessor::depthOf (const Item& it) const
{
    if (it.choice == 1 && it.depth >= 0) return juce::jlimit (0.5f, maxDepth (it), it.depth);      // the user's own depth counts with CUT: ON (and is remembered otherwise)
    return juce::jlimit (3.0f, std::min (9.0f, maxDepth (it)), it.e.cutDb);
}
void VerdictProcessor::setDepth (int i, float db) { { const juce::ScopedLock l (itemLock); if (i < 0 || i >= (int) list.size()) return; list[(size_t) i].depth = db < 0 ? -1.0f : juce::jlimit (0.5f, maxDepth (list[(size_t) i]), db); } seenVersion = -1; }
void VerdictProcessor::setFollow (int i, bool on) { { const juce::ScopedLock l (itemLock); if (i < 0 || i >= (int) list.size()) return; list[(size_t) i].follow = on; } seenVersion = -1; }

void VerdictProcessor::rebuildCuts()
{
    verdict::CutSet set; const auto all = items();
    for (int i = 0; i < (int) all.size() && i < verdict::kMaxCuts; ++i)
    {
        const auto& it = all[(size_t) i]; auto& c = set.c[i]; c.on = isCut (it); c.freq = it.e.freq; c.q = juce::jlimit (4.0f, verdict::maxQAt (it.e.freq), it.e.q);
        c.depthDb = depthOf (it); c.mode = modeOf (it); c.follow = it.follow;
        // its parts of the song, with half a second to spare either side (16 at most; any more are joined at the end)
        for (auto& s : it.e.sections) { if (c.parts < verdict::kMaxParts) { c.from[c.parts] = s.from - 0.5f; c.to[c.parts] = s.to + 0.5f; ++c.parts; } else c.to[verdict::kMaxParts - 1] = s.to + 0.5f; }
    }
    verdict::MoveSet moves; int mi = 0;
    for (auto& t : toneItems())
    {
        if (! isMade (t) || mi >= verdict::kMaxMoves) continue; auto& m = moves.m[mi++]; m.on = true; m.hz = (float) t.f.hz; m.widthOct = t.f.widthOct; m.gainDb = t.f.gainDb; m.whole = t.f.whole; m.parts = 0;
        if (! t.f.whole) for (auto& s : t.f.sections) { if (m.parts < verdict::kMoveParts) { m.from[m.parts] = s.from - 0.5f; m.to[m.parts] = s.to + 0.5f; ++m.parts; } else m.to[verdict::kMoveParts - 1] = s.to + 0.5f; }
    }
    { const juce::SpinLock::ScopedLockType l (cutLock); pendingCuts = set; pendingMoves = moves; } cutsWaiting.store (true);
}
void VerdictProcessor::pushCutsNow() { rebuildCuts(); seenVersion = version.load(); seenLine = param ("line"); seenTrack = param ("track"); }

void VerdictProcessor::timerCallback()
{
    // the song stopped while listening: that was it
    if (hearing.load()) { if (! playing.load() && songSeconds.load() > 2.0) { if (stoppedFor.fetch_add (1) > 10) stopHearing(); } else stoppedFor.store (0); }
    const float line = param ("line"), track = param ("track");
    if (track != seenTrack && seenTrack >= 0 && analyzer.numFrames() > 200) wantVerdict.store (true);      // another kind of track: judge again
    if (version.load() != seenVersion || line != seenLine || track != seenTrack) { seenVersion = version.load(); seenLine = line; seenTrack = track; rebuildCuts(); }
}

// ---------------------------------------------------------------------------------------------------------- state
juce::ValueTree VerdictProcessor::itemsToTree() const
{
    juce::ValueTree t ("ITEMS"); t.setProperty ("song", songSeconds.load(), nullptr); t.setProperty ("heard", heardSeconds.load(), nullptr); t.setProperty ("note", sourceNote(), nullptr); t.setProperty ("pkin", cutter.guardPeakIn(), nullptr); t.setProperty ("pkout", cutter.guardPeakOut(), nullptr);
    for (auto& it : items())
    {
        juce::ValueTree v ("X"); const auto& e = it.e; juce::String parts; for (auto& s : e.sections) parts << s.from << "-" << s.to << ";";
        v.setProperty ("f", e.freq, nullptr); v.setProperty ("q", e.q, nullptr); v.setProperty ("w", e.widthCents, nullptr); v.setProperty ("g", e.prominenceDb, nullptr); v.setProperty ("c", e.confidence, nullptr); v.setProperty ("k", e.kind, nullptr);
        v.setProperty ("hi", e.high, nullptr); v.setProperty ("lo", e.loose, nullptr); v.setProperty ("cut", e.cutDb, nullptr); v.setProperty ("n", e.contexts, nullptr); v.setProperty ("s", e.seconds, nullptr); v.setProperty ("ring", e.ringSeconds, nullptr);
        v.setProperty ("why", juce::String (e.reason), nullptr); v.setProperty ("parts", parts, nullptr); v.setProperty ("choice", it.choice, nullptr); v.setProperty ("mode", it.mode, nullptr); v.setProperty ("follow", it.follow, nullptr); v.setProperty ("depth", it.depth, nullptr); t.appendChild (v, nullptr);
    }
    juce::String cv; { std::array<float, verdict::kToneBands> c; if (toneCurve (c)) for (float v : c) cv << juce::String (v, 2) << ";"; } t.setProperty ("curve", cv, nullptr);
    for (auto& it : toneItems())
    {
        juce::ValueTree v ("T"); const auto& f = it.f; juce::String parts; for (auto& s : f.sections) parts << s.from << "~" << s.to << ";";
        v.setProperty ("k", f.kind, nullptr); v.setProperty ("f", f.hz, nullptr); v.setProperty ("w", f.widthOct, nullptr); v.setProperty ("a", f.amountDb, nullptr); v.setProperty ("g", f.gainDb, nullptr); v.setProperty ("s", f.share, nullptr); v.setProperty ("c", f.confidence, nullptr);
        v.setProperty ("whole", f.whole, nullptr); v.setProperty ("title", juce::String (f.title), nullptr); v.setProperty ("why", juce::String (f.reason), nullptr); v.setProperty ("advice", juce::String (f.advice), nullptr); v.setProperty ("parts", parts, nullptr); v.setProperty ("choice", it.choice, nullptr); t.appendChild (v, nullptr);
    }
    return t;
}
void VerdictProcessor::itemsFromTree (const juce::ValueTree& t)
{
    std::vector<ToneItem> nextTone; auto fin = [] (double v, double lo, double hi, double def) { return std::isfinite (v) ? juce::jlimit (lo, hi, v) : def; };
    for (auto v : t)
    {
        if (! v.hasType ("T") || nextTone.size() >= 16) continue; ToneItem it; auto& f = it.f;
        f.kind = juce::jlimit (0, 3, (int) v["k"]); f.hz = fin ((double) v["f"], 20.0, 20000.0, 1000.0); f.widthOct = (float) fin ((double) v["w"], 0.3, 6.0, 1.0); f.amountDb = (float) fin ((double) v["a"], -40.0, 40.0, 0.0); f.gainDb = (float) fin ((double) v["g"], -3.0, 3.0, 0.0);
        f.share = (float) fin ((double) v["s"], 0.0, 1.0, 0.0); f.confidence = (float) fin ((double) v["c"], 0.0, 1.0, 0.0); f.whole = (bool) v["whole"]; f.title = v["title"].toString().substring (0, 80).toStdString(); f.reason = v["why"].toString().substring (0, 300).toStdString(); f.advice = v["advice"].toString().substring (0, 300).toStdString();
        juce::StringArray parts; parts.addTokens (v["parts"].toString(), ";", ""); for (auto& p : parts) { const int d = p.indexOfChar ('~'); if (d > 0 && f.sections.size() < 64) { const float a = p.substring (0, d).getFloatValue(), b = p.substring (d + 1).getFloatValue(); if (std::isfinite (a) && std::isfinite (b) && b > a) f.sections.push_back ({ a, b }); } }
        it.choice = juce::jlimit (0, 2, (int) v["choice"]); nextTone.push_back (std::move (it));
    }
    std::array<float, verdict::kToneBands> cv {}; bool hasCv = false; { juce::StringArray c; c.addTokens (t.getProperty ("curve", "").toString(), ";", ""); c.removeEmptyStrings(); if (c.size() == verdict::kToneBands) { hasCv = true; for (int i = 0; i < verdict::kToneBands; ++i) cv[(size_t) i] = (float) fin (c[i].getDoubleValue(), -60.0, 60.0, 0.0); } }
    std::vector<Item> next;
    for (auto v : t)
    {
        if (! v.hasType ("X") || next.size() >= 32) continue; Item it; auto& e = it.e;
        e.freq = juce::jlimit (20.0, 20000.0, (double) v["f"]); e.q = juce::jlimit (1.0f, 5000.0f, (float) v["q"]); e.widthCents = (float) v["w"]; e.prominenceDb = juce::jlimit (0.0f, 40.0f, (float) v["g"]); e.confidence = juce::jlimit (0.0f, 1.0f, (float) v["c"]); e.kind = juce::jlimit (0, 2, (int) v["k"]);
        e.high = (bool) v["hi"]; e.loose = (bool) v["lo"]; e.cutDb = juce::jlimit (0.0f, 12.0f, (float) v["cut"]); e.contexts = (int) v["n"]; e.seconds = (float) v["s"]; e.ringSeconds = (float) v["ring"]; e.reason = v["why"].toString().substring (0, 300).toStdString();
        juce::StringArray parts; parts.addTokens (v["parts"].toString(), ";", ""); for (auto& p : parts) { const int d = p.indexOfChar (1, '-'); if (d > 0 && e.sections.size() < 64) { const float a = p.substring (0, d).getFloatValue(), b = p.substring (d + 1).getFloatValue(); if (std::isfinite (a) && std::isfinite (b) && b > a) e.sections.push_back ({ a, b }); } }
        if (! std::isfinite (e.freq) || ! std::isfinite (e.confidence)) continue;
        it.choice = juce::jlimit (0, 2, (int) v["choice"]); it.mode = juce::jlimit (-1, 2, (int) v["mode"]); it.follow = (bool) v["follow"]; it.depth = v.hasProperty ("depth") ? juce::jlimit (-1.0f, 24.0f, (float) v["depth"]) : -1.0f; next.push_back (std::move (it));
    }
    const double song = (double) t.getProperty ("song", 0.0), heard = (double) t.getProperty ("heard", 0.0), pin = (double) t.getProperty ("pkin", 0.0), pout = (double) t.getProperty ("pkout", 0.0);
    songSeconds.store (std::isfinite (song) ? juce::jlimit (0.0, 3600.0, song) : 0.0); heardSeconds.store (std::isfinite (heard) ? juce::jlimit (0.0, 3600.0, heard) : 0.0);
    { const juce::ScopedLock l (itemLock); list = std::move (next); tone = std::move (nextTone); curve = cv; hasCurve = hasCv; note = t.getProperty ("note", "").toString().substring (0, 200); }
    { const juce::SpinLock::ScopedLockType l (cutLock); const bool ok = std::isfinite (pin) && std::isfinite (pout) && pin >= 0 && pout >= 0; pendingIn = ok ? pin : 0.0; pendingOut = ok ? pout : 0.0; pendingTrim = 1; } version.fetch_add (1);
}

void VerdictProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState(); state.removeChild (state.getChildWithName ("ITEMS"), nullptr); state.appendChild (itemsToTree(), nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}
void VerdictProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size)) if (xml->hasTagName (apvts.state.getType()))
    {
        auto state = juce::ValueTree::fromXml (*xml); const auto its = state.getChildWithName ("ITEMS"); if (its.isValid()) state.removeChild (its, nullptr);
        apvts.replaceState (state); itemsFromTree (its.isValid() ? its : juce::ValueTree ("ITEMS"));
    }
}
void VerdictProcessor::swapAB()
{
    juce::MemoryBlock now; getStateInformation (now); auto cur = getXmlFromBinary (now.getData(), (int) now.getSize());
    if (other != nullptr) { juce::MemoryBlock b; copyXmlToBinary (*other, b); setStateInformation (b.getData(), (int) b.getSize()); }
    other = std::move (cur); isB = ! isB;
}

#ifndef VERDICT_NO_EDITOR
juce::AudioProcessorEditor* VerdictProcessor::createEditor() { return new VerdictEditor (*this); }
#else
juce::AudioProcessorEditor* VerdictProcessor::createEditor() { return nullptr; }
#endif
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new VerdictProcessor(); }
