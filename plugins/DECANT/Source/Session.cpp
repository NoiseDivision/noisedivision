#include "Session.h"
#include <juce_dsp/juce_dsp.h>
#include <climits>
#include <map>
#include <mutex>

namespace dc
{
namespace
{
constexpr double kMaxSongSeconds = 12 * 60;
constexpr double kAlignSeconds = 4;
constexpr int kAlignMax = 4;                                     // a song that repeats: listened to for up to 4 x as long

std::vector<float> squeeze (const std::vector<float>& v, int points)
{
    std::vector<float> out ((size_t) points, 0.0f);
    if (v.empty()) return out;
    for (int i = 0; i < points; ++i)
    {   const size_t a = (size_t) ((double) v.size() * i / points), b = std::max (a + 1, (size_t) ((double) v.size() * (i + 1) / points));
        float s = 0; for (size_t t = a; t < b && t < v.size(); ++t) s = std::max (s, v[t]); out[(size_t) i] = s; }
    return out;
}
}

Session::Session() : juce::Thread ("DECANT worker")
{
    formats.registerBasicFormats();
    for (auto& b : shapeBuf) b.assign (2 * 4096, 0.0f);
    for (auto& b : liveBuf) b.assign (4096, 0.0f);
    for (auto& b : liveDry) b.assign (2 * 4096, 0.0f);
    for (auto& t : liveTargetDb) t.store (0.0f);
    describeModel (modelFile());
    wantFind = true;                                                // look for the models once (in the background)
    { const juce::ScopedLock l (viewLock); shown.haveLiveFiles = liveModelFile().existsAsFile(); }   // (loaded when LIVE is first switched on)
    startThread (juce::Thread::Priority::low);
}

Session::~Session() { cancel.store (true); stopThread (20000); const juce::SpinLock::ScopedLockType l (liveLock); runner.stop(); }

juce::File Session::modelFile()
{
    juce::PropertiesFile::Options o; o.applicationName = "DECANT"; o.filenameSuffix = ".settings"; o.folderName = "Noise Division"; o.osxLibrarySubFolder = "Application Support";
    juce::PropertiesFile p (o);
    return juce::File (p.getValue ("model"));
}
// ---------------------------------------------------------------- finding the models
static juce::PropertiesFile::Options settingsOptions()
{   juce::PropertiesFile::Options o; o.applicationName = "DECANT"; o.filenameSuffix = ".settings"; o.folderName = "Noise Division"; o.osxLibrarySubFolder = "Application Support"; return o; }

juce::File Session::modelsFolder()
{
    auto d = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
   #if JUCE_MAC
    d = d.getChildFile ("Application Support");
   #endif
    d = d.getChildFile ("Noise Division").getChildFile ("DECANT").getChildFile ("Models");
    d.createDirectory();
    return d;
}

juce::Array<juce::File> Session::vst3Folders()
{
    juce::Array<juce::File> v; const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory);
   #if JUCE_MAC
    v.add (juce::File ("/Library/Audio/Plug-Ins/VST3")); v.add (home.getChildFile ("Library/Audio/Plug-Ins/VST3"));
   #elif JUCE_WINDOWS
    v.add (juce::File::getSpecialLocation (juce::File::globalApplicationsDirectory).getChildFile ("Common Files/VST3"));
    v.add (juce::File::getSpecialLocation (juce::File::windowsLocalAppData).getChildFile ("Programs/Common/VST3"));
   #else
    v.add (home.getChildFile (".vst3")); v.add (juce::File ("/usr/lib/vst3")); v.add (juce::File ("/usr/local/lib/vst3"));
   #endif
    return v;
}
juce::File Session::installFolder() { for (const auto& v : vst3Folders()) if (v.isDirectory()) return v; return modelsFolder(); }

// how long decanting takes, per second of song: measured on this computer after a song, else a typical computer
// (about 5 minutes for a 4-minute song with 4-SOURCE, about 20 with FINE-TUNED)
double Session::secondsPerSongSecond (int kind)
{
    juce::PropertiesFile p (settingsOptions());
    const double v = p.getDoubleValue (kind == 2 ? "speedFt" : "speed4", -1);
    return v > 0 ? v : (kind == 2 ? 5.0 : 1.25);
}

Session::Found Session::findModels()
{
    Found f; int seen = 0;
    auto isFour = [] (const juce::File& x) { const auto n = x.getFileName().toLowerCase();
        return n.endsWith (".bin") && n.contains ("htdemucs") && ! n.contains ("_ft_") && ! n.contains ("6s") && modelInfo (x.getFullPathName().toStdString()).kind == 0; };
    auto isFine = [] (const juce::File& x) { const auto n = x.getFileName().toLowerCase();
        return n.endsWith (".bin") && n.contains ("_ft_") && modelInfo (x.getFullPathName().toStdString()).ok; };
    auto isLive = [] (const juce::File& x) { const auto n = x.getFileName().toLowerCase();
        if (! n.endsWith (".pth") || ! (n.startsWith ("drums-") || n.startsWith ("bass-") || n.startsWith ("other-") || n.startsWith ("vocals-"))) return false;
        for (const auto& g : liveModelFiles (x)) if (! g.existsAsFile()) return false; return true; };
    std::function<void (const juce::File&, int)> walk = [&] (const juce::File& dir, int depth)
    {
        if (++seen > 6000 || (f.four.existsAsFile() && f.fine.existsAsFile() && f.live.existsAsFile())) return;
        juce::Array<juce::File> sub;
        for (const auto& e : juce::RangedDirectoryIterator (dir, false, "*", juce::File::findFilesAndDirectories | juce::File::ignoreHiddenFiles))
        {   const auto x = e.getFile();
            if (e.isDirectory()) { const auto n = x.getFileName(); if (n.endsWithIgnoreCase (".vst3") && ! n.startsWithIgnoreCase ("DECANT")) continue;   // (another plug-in's own files)
                if (depth > 0 && ! n.endsWith (".app") && ! n.endsWith (".bundle") && n != "Library" && n != "node_modules" && n != "AppData") sub.add (x); continue; }
            const auto ext = x.getFileExtension().toLowerCase();
            if (ext == ".bin" && x.getSize() > 10'000'000)
            {   if (! f.four.existsAsFile() && isFour (x)) f.four = x;
                else if (! f.fine.existsAsFile() && isFine (x)) f.fine = x; }
            else if (ext == ".pth" && ! f.live.existsAsFile() && isLive (x)) f.live = x; }
        for (const auto& d : sub) walk (d, depth - 1);
    };
    // where they were last time, DECANT's own folder, then the usual places
    juce::PropertiesFile p (settingsOptions());
    juce::Array<juce::File> roots;
    const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory);
    for (const char* key : { "model4", "modelFt", "liveModel", "model" }) { const juce::File was (p.getValue (key)); if (was.existsAsFile()) roots.addIfNotAlreadyThere (was.getParentDirectory()); }
    roots.add (modelsFolder());
    // the models that come with the download: inside DECANT's own VST3 (Contents/Resources/Models), found from this
    // plug-in itself, from beside the app, and where the VST3 is installed
    {   const auto me = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
        for (auto d = me.getParentDirectory(); d.getFullPathName().length() > 3; d = d.getParentDirectory())
            if (d.getFileName() == "Contents") { roots.insert (0, d.getChildFile ("Resources/Models")); break; }
        const auto beside = me.getParentDirectory();
        roots.addIfNotAlreadyThere (beside.getChildFile ("DECANT.vst3/Contents/Resources/Models"));
        roots.addIfNotAlreadyThere (beside.getChildFile ("Models"));
        for (const auto& v : vst3Folders()) roots.addIfNotAlreadyThere (v.getChildFile ("DECANT.vst3/Contents/Resources/Models")); }
    int personal = roots.size();
    for (auto d : { home.getChildFile ("Downloads"), juce::File::getSpecialLocation (juce::File::userDesktopDirectory), juce::File::getSpecialLocation (juce::File::userDocumentsDirectory),
                    juce::File::getSpecialLocation (juce::File::userMusicDirectory) }) roots.addIfNotAlreadyThere (d);
    personal = roots.size() - personal;
    // the models are bundled with the download, so before the personal folders: anywhere inside the VST3 folder, however the
    // zip was put there (its whole folder, the suite's, DECANT.vst3 alone, or the model files loose)
    const int own = roots.size() - personal;
    for (int i = 0; i <= roots.size(); ++i)
    {   if (i == own) for (const auto& v : vst3Folders()) if (v.isDirectory()) { seen = 0; walk (v, 7); }
        if (i < roots.size() && roots[i].isDirectory()) { if (i == own) seen = 0; walk (roots[i], 3); } }
    if (home.isDirectory()) walk (home, 0);                         // and the home folder itself, without going in
    return f;
}

void Session::lookForModels()
{
    { const juce::ScopedLock l (reqLock); wantFind = true; }
    { const juce::ScopedLock l (viewLock); shown.lookingForModels = true; }
    notify();
}

// on the worker thread: remember what was found, keep the user's pick, and load the live model if there is none yet
void Session::useFound (const Found& f)
{
    juce::PropertiesFile p (settingsOptions());
    if (f.four.existsAsFile()) p.setValue ("model4", f.four.getFullPathName());
    if (f.fine.existsAsFile()) p.setValue ("modelFt", f.fine.getFullPathName());
    const juce::File four (p.getValue ("model4")), fine (p.getValue ("modelFt"));
    int pick = p.getIntValue ("modelPick", -1);
    if (pick < 0) pick = modelInfo (modelFile().getFullPathName().toStdString()).kind == 2 ? 2 : 0;   // (whatever was chosen by hand before)
    const juce::File use = pick == 2 && fine.existsAsFile() ? fine : four.existsAsFile() ? four : fine.existsAsFile() ? fine : modelFile();
    if (use.existsAsFile() && use != modelFile()) p.setValue ("model", use.getFullPathName());
    p.setValue ("modelPick", pick); p.saveIfNeeded();
    describeModel (use.existsAsFile() ? use : modelFile());
    if (f.live.existsAsFile() && ! liveModelFile().existsAsFile()) { p.setValue ("liveModel", liveModelFiles (f.live)[0].getFullPathName()); p.saveIfNeeded(); }
    if (liveWanted.load() && (liveModel == nullptr || ! liveModel->loaded()) && liveModelFile().existsAsFile()) { const juce::ScopedLock l (reqLock); wantLiveModel = liveModelFile(); }
    const juce::ScopedLock l (viewLock);
    shown.haveFour = four.existsAsFile(); shown.haveFine = fine.existsAsFile(); shown.haveLiveFiles = f.live.existsAsFile() || liveModelFile().existsAsFile();
    shown.modelPick = use == fine && fine.existsAsFile() ? 2 : 0; shown.lookingForModels = false;
    shown.liveLoading = wantLiveModel.existsAsFile();
}

void Session::pickModel (int kind)
{
    juce::PropertiesFile p (settingsOptions());
    const juce::File f (p.getValue (kind == 2 ? "modelFt" : "model4"));
    if (! f.existsAsFile()) return;
    p.setValue ("modelPick", kind); p.saveIfNeeded();
    setModel (f);
    const juce::ScopedLock l (viewLock); shown.modelPick = kind;
}

juce::File Session::liveModelFile()
{
    juce::PropertiesFile::Options o; o.applicationName = "DECANT"; o.filenameSuffix = ".settings"; o.folderName = "Noise Division"; o.osxLibrarySubFolder = "Application Support";
    juce::PropertiesFile p (o);
    return juce::File (p.getValue ("liveModel"));
}
std::array<juce::File, kStems> Session::liveModelFiles (const juce::File& any)
{
    const auto dir = any.isDirectory() ? any : any.getParentDirectory();
    static const char* words[kStems] = { "drums", "bass", "other", "vocals" };
    std::array<juce::File, kStems> out;
    for (int k = 0; k < kStems; ++k)
    {   auto found = dir.findChildFiles (juce::File::findFiles, false, juce::String (words[k]) + "*.pth");
        found.sort();
        if (! found.isEmpty()) out[(size_t) k] = found[0]; }
    return out;
}
juce::File Session::cacheFolder()
{
    auto f = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Noise Division").getChildFile ("DECANT").getChildFile ("Stems");
    f.createDirectory(); return f;
}

// ---------------------------------------------------------------- audio thread
void Session::prepare (double sampleRate, int maxBlock)
{
    if (std::abs (sampleRate - rate) > 0.5 && song != nullptr) { const juce::ScopedLock l (reqLock); planDirty = true; }
    if (rate > 0) playPos = (long long) std::llround ((double) playPos * sampleRate / rate);   // the app's player stays at the same moment
    playGain = 0;
    rate = sampleRate; maxBlockSize = juce::jmax (1, maxBlock);
    renderer.prepare (rate); userEq.prepare (rate);
    { const juce::SpinLock::ScopedLockType l (songLock); if (analysis) renderer.setPlan (livePlan, analysis.get()); }
    alignRing.assign ((size_t) (kAlignMax * kAlignSeconds * rate), 0.0f); alignLen.store ((long) (kAlignSeconds * rate)); alignFill.store (0);
    expectNext = -1; badBlocks = 0; fade = 0;
    loud.prepare (rate); for (auto& v : matchRef) v.assign ((size_t) juce::jmax (maxBlockSize, 8192), 0.0f); matchG.assign (matchRef[0].size(), 1.0f);
    const juce::SpinLock::ScopedLockType l (liveLock); prepared = true; startLive();
}

// ---------------------------------------------------------------- LIVE
void Session::startLive()
{
    runner.stop();
    if (liveWanted.load() && liveModel != nullptr && liveModel->loaded() && prepared)
    {
        liveMeas.begin (rate); liveWin.clear(); liveG = { 1, 1, 1, 1 }; liveM = { 1, 1, 1, 1 };
        for (auto& t : liveTargetDb) t.store (0.0f);
        { const juce::ScopedLock l (viewLock); shown.liveSettled = false; shown.liveGainDb = {}; }
        runner.onStems = [this] (const float* st, int n) { liveMeasure (st, n); };
        runner.start (liveModel, rate, maxBlockSize);
        liveLat.store (runner.latency());
    }
    else liveLat.store (0);
}
void Session::setLive (bool on)
{
    if (on == liveWanted.load()) return;
    liveWanted.store (on);
    if (on && (liveModel == nullptr || ! liveModel->loaded()) && liveModelFile().existsAsFile()) setLiveModel (liveModelFile());
    const juce::SpinLock::ScopedLockType l (liveLock); startLive();
}
void Session::setLiveModel (const juce::File& any)
{
    { const juce::ScopedLock l (reqLock); wantLiveModel = any; }
    { const juce::ScopedLock l (viewLock); shown.liveLoading = true; }
    notify();
}
void Session::adoptLiveModel (std::shared_ptr<live::Model> m)
{
    { const juce::SpinLock::ScopedLockType l (liveLock); liveModel = std::move (m); startLive(); }
    const juce::ScopedLock l (viewLock); shown.haveLiveModel = liveModel != nullptr && liveModel->loaded(); shown.liveLoading = false;
}

// On the live worker's thread: the stems as they come, measured the way a song is (400 ms blocks), the last 20 s of
// sound kept (silence left out), and the gains that put that balance where the target wants it.
void Session::liveMeasure (const float* st, int n)
{
    liveMix.resize ((size_t) n * 2); for (auto& v : liveSt) v.resize ((size_t) n * 2);
    for (int i = 0; i < n; ++i) for (int c = 0; c < 2; ++c)
    {   float m = 0; for (int k = 0; k < kStems; ++k) { const float v = st[(size_t) i * 8 + (size_t) (2 * k + c)]; liveSt[(size_t) k][(size_t) (2 * i + c)] = v; m += v; }
        liveMix[(size_t) (2 * i + c)] = m; }
    liveMeas.push (liveMix.data(), { liveSt[0].data(), liveSt[1].data(), liveSt[2].data(), liveSt[3].data() }, n);
    bool fresh = false;
    for (const auto& G : liveMeas.gram)
        if (-0.691 + 10 * std::log10 (G[0] / liveMeas.block + 1e-20) > -50)
        {   liveWin.push_back (G); if (liveWin.size() > 50) liveWin.pop_front(); fresh = true; }
    liveMeas.gram.clear(); liveMeas.frames = 0;
    if (! fresh || liveWin.size() < 10) return;                    // 4 s of sound before the first move

    {   const juce::ScopedTryLock l (reqLock);
        if (l.isLocked()) { liveSettings = settings; liveUseRef = useRef && hasRef; liveRef = refBalance; } }
    Measure w; w.sr = rate; w.block = liveMeas.block; w.gram.assign (liveWin.begin(), liveWin.end()); w.frames = (int) w.gram.size();
    const Balance now = balanceOf (w);
    const Balance aim = liveSettings.style >= 0 ? styleTarget (now, liveSettings.style) : liveUseRef ? liveRef : now;
    Balance want;
    // (the faders are not in this: they act on their own, at once)
    for (int k = 0; k < kStems; ++k) want.rel[k] = now.rel[k] + liveSettings.amount * (aim.rel[k] - now.rel[k]);
    auto g = solveGains (w, want, liveSettings.rangeDb);
    for (int k = 0; k < kStems; ++k)
        if (now.rel[k] < -30) g[(size_t) k] = 0;                   // a stem that is hardly there is left alone
    for (int k = 0; k < kStems; ++k) liveTargetDb[(size_t) k].store ((float) g[(size_t) k]);
    const juce::ScopedTryLock l (viewLock);
    if (l.isLocked()) { shown.liveNow = now; shown.liveGainDb = g; shown.liveSettled = true; }
}

bool Session::processLive (float* L, float* R, int n, const Controls& c, const std::array<float*, 2 * kStems>& stemOut, long long t, bool playing)
{
    const juce::SpinLock::ScopedTryLockType ll (liveLock);
    if (! ll.isLocked() || ! runner.running()) return false;
    const bool anySolo = false;                                     // (LIVE has no solo or mute: the stems leak too much for them)
    const double quick = 1.0 - std::exp (-1.0 / (0.02 * rate));     // the faders' own at once (20 ms, so a move doesn't click)
    const int sk = scopeStem.load (std::memory_order_relaxed); const long long w0 = scopeW.load (std::memory_order_relaxed);
    for (int i0 = 0; i0 < n; i0 += 4096)
    {
        const int m = juce::jmin (4096, n - i0);
        std::array<float*, 2 * kStems> st; for (int k = 0; k < 2 * kStems; ++k) st[(size_t) k] = liveBuf[(size_t) k].data();
        bool ok = runner.process (L + i0, R + i0, m, st, c.offline);
        std::array<std::vector<float>, kStems>& dry = liveDry;                            // the stems as separated (for the change)
        for (int k = 0; k < kStems; ++k) for (int ch = 0; ch < 2; ++ch) std::copy (st[(size_t) (2 * k + ch)], st[(size_t) (2 * k + ch)] + m, dry[(size_t) k].begin() + ch * 4096);
        // The song decanted with the ACCURATE model and lined up here: its stems are far cleaner than the live model's, so
        // they take over (at the same delay) for as long as what comes in matches the song; the live model covers the rest.
        {   const juce::SpinLock::ScopedTryLockType sl (songLock);
            const Song* sg = sl.isLocked() && song != nullptr && song->ready() && songStart != LLONG_MIN && playing ? song.get() : nullptr;
            const long long fd = sg != nullptr ? t + i0 - liveLat.load() - songStart : -1;
            const bool inside = sg != nullptr && fd >= 0 && fd + m <= sg->n;
            if (! inside || fd != accNext) { accRun = 0; accFresh = true; }
            accNext = inside ? fd + m : LLONG_MIN;
            if (inside)
            {   double ein = 1e-12, em = 1e-12, ex = 0;                   // the delayed input against the song (as the ACCURATE check)
                for (int i = 0; i < m; ++i) for (int ch = 0; ch < 2; ++ch)
                {   double a = 0; for (int k = 0; k < kStems; ++k) a += dry[(size_t) k][(size_t) (ch * 4096 + i)];
                    const double b = sg->mix[(size_t) (2 * (fd + i) + ch)]; ein += a * a; em += b * b; ex += a * b; }
                if (ein > 1e-8 * m && em > 1e-8 * m)
                {   const double gl = ex / em, ed = juce::jmax (0.0, ein - ex * ex / em);
                    if (gl > 0.25 && gl < 4.0 && ed <= 0.05 * ein) { accRun += m; accGain = accFresh ? gl : accGain + 0.1 * (gl - accGain); accFresh = false; }
                    else accRun = 0; } }
            const bool want = inside && accRun >= (long) (0.25 * rate);
            const float step = 1.0f / (float) juce::jmax (1.0, 0.02 * rate);
            if (want || accFade > 0.0f)
                for (int i = 0; i < m; ++i)
                {   accFade = want ? juce::jmin (1.0f, accFade + step) : juce::jmax (0.0f, accFade - step);
                    const float a = accFade;
                    for (int k = 0; k < kStems; ++k) for (int ch = 0; ch < 2; ++ch)
                    {   const float acc = inside ? (float) (accGain * sg->stem[(size_t) k][(size_t) (2 * (fd + i) + ch)]) : 0.0f;
                        float& e = st[(size_t) (2 * k + ch)][i]; float& d = dry[(size_t) k][(size_t) (ch * 4096 + i)];
                        const float in = ok ? e : d;
                        e = a * acc + (1 - a) * in; d = a * acc + (1 - a) * d; } }
            liveSource.store (accFade > 0.5f ? 1 : 0);
            if (accFade >= 1.0f) ok = true; }                         // (the work behind doesn't matter while the song's own stems play)
        if (ok && ! c.compare) for (int k = 0; k < kStems; ++k) { userEq.set (k, c.eq[(size_t) k]); userEq.process (k, st[(size_t) (2 * k)], st[(size_t) (2 * k + 1)], m, 1); }
        double mTo[kStems];                                          // the faders only (no target in LIVE: the stems aren't clean enough for it)
        for (int k = 0; k < kStems; ++k) mTo[k] = dbToGain (juce::jlimit (-24.0f, 24.0f, c.liveGainDb[(size_t) k]));
        for (int i = 0; i < m; ++i)
        {
            for (int k = 0; k < kStems; ++k) liveM[(size_t) k] += quick * (mTo[k] - liveM[(size_t) k]);
            for (int ch = 0; ch < 2; ++ch)
            {
                double in = 0, sum = 0, change = 0, focusChange = 0; (void) anySolo; (void) sum;
                for (int k = 0; k < kStems; ++k) in += dry[(size_t) k][(size_t) (ch * 4096 + i)];   // the delayed song
                if ((size_t) (i0 + i) < matchRef[ch].size()) matchRef[ch][(size_t) (i0 + i)] = (float) in;
                for (int k = 0; k < kStems; ++k)
                {   const double s = dry[(size_t) k][(size_t) (ch * 4096 + i)], e = st[(size_t) (2 * k + ch)][i];
                    const double y = c.compare || ! ok ? s : liveM[(size_t) k] * e;     // (behind: the song passes as it was)
                    if (k == sk) { float& r = scope[(size_t) ((w0 + i0 + i) & (kScope - 1))]; r = (ch == 0 ? 0.0f : r) + 0.5f * (float) y; }
                    if (float* so = stemOut[(size_t) (2 * k + ch)]) so[i0 + i] = (float) y;
                    sum += y; change += y - s;
                    if (k == c.deltaStem) focusChange = y - s; }
                double out = in + change;
                if (c.delta) out = change;
                if (c.deltaStem >= 0) out = focusChange;               // DELTA on the focus: only what its fader changes
                (ch == 0 ? L : R)[i0 + i] = (float) out;
                if (sk >= 0) { float& r = scopeIn[(size_t) ((w0 + i0 + i) & (kScope - 1))]; r = (ch == 0 ? 0.0f : r) + 0.5f * (float) in; }
            }
        }
    }
    if (sk >= 0) scopeW.store (w0 + n, std::memory_order_release);
    return true;
}

// ---------------------------------------------------------------- what one stem sounds like, for the EQ page
long long Session::readScopeIn (float* out, int n) const
{
    const long long w = scopeW.load (std::memory_order_acquire);
    for (int i = 0; i < n; ++i) out[i] = scopeIn[(size_t) ((w - n + i) & (kScope - 1))];
    return w;
}
long long Session::readScope (float* out, int n) const
{
    const long long w = scopeW.load (std::memory_order_acquire);
    for (int i = 0; i < n; ++i) out[i] = scope[(size_t) ((w - n + i) & (kScope - 1))];
    return w;
}

std::vector<float> Session::songSpectrum (int k, int order) const
{
    std::shared_ptr<Song> s; { const juce::SpinLock::ScopedLockType l (const_cast<juce::SpinLock&> (songLock)); s = song; }
    std::vector<float> out; if (s == nullptr || ! s->ready() || k < 0 || k >= kStems) return out;
    const int N = 1 << order; juce::dsp::FFT fft (order); std::vector<float> buf ((size_t) (2 * N)), win ((size_t) N); std::vector<double> sum ((size_t) (N / 2 + 1), 0.0);
    for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) i / (float) N);
    const float* x = s->stem[(size_t) k].data(); long frames = 0;
    for (long p = 0; p + N <= s->n; p += N)
    {   double e = 0;
        for (int i = 0; i < N; ++i) { const float v = 0.5f * (x[2 * (p + i)] + x[2 * (p + i) + 1]); buf[(size_t) i] = v * win[(size_t) i]; e += v * v; }
        if (e / N < 1e-9) continue;                                // only while it plays
        std::fill (buf.begin() + N, buf.end(), 0.0f); fft.performFrequencyOnlyForwardTransform (buf.data(), true);
        for (int b = 0; b <= N / 2; ++b) sum[(size_t) b] += (double) buf[(size_t) b] * buf[(size_t) b];
        ++frames; }
    if (frames == 0) return out;
    out.resize (sum.size()); for (size_t b = 0; b < sum.size(); ++b) out[b] = (float) (sum[b] / (double) frames);   // power per bin
    return out;
}

void Session::process (juce::AudioBuffer<float>& buffer, int channels, juce::AudioPlayHead* head, const Controls& c, const std::array<float*, 2 * kStems>& stemOut)
{
    const int n = buffer.getNumSamples();
    // the standalone app's player: the song from its own memory in place of the input
    struct PlayerHead : juce::AudioPlayHead
    {   long long at = 0; bool on = false;
        juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setTimeInSamples (at); p.setIsPlaying (on); return p; } } own;
    bool ours = false;
    if (playerOn.load() && ! capArmed.load() && channels >= 2 && n > 0)
    {   const juce::SpinLock::ScopedTryLockType sl (songLock);
        if (! sl.isLocked()) { buffer.clear(); return; }             // (a new song is being put in)
        if (song != nullptr && song->ready())
        {   const Song& s = *song; ours = true; head = &own;
            const bool usable = std::abs (s.sr - rate) < 0.5;        // (just after the device's rate changed: not yet)
            if (playGain <= 0.0f) if (const auto to = seekTo.exchange (-1); to >= 0) playPos = to;
            if (playPos >= s.n) playPos = 0;
            own.at = playPos; own.on = usable && (playWant.load() || playGain > 0.0f);
            if (own.on || ! liveWanted.load())                       // (LIVE with the player stopped: the input is balanced)
            {   buffer.clear();
                if (own.on)
                {   const int m = (int) juce::jmin ((long long) n, (long long) s.n - playPos);
                    for (int ch = 0; ch < 2; ++ch) { float* d = buffer.getWritePointer (ch); for (int i = 0; i < m; ++i) d[i] = s.mix[(size_t) (2 * (playPos + i) + ch)]; } } } } }
    // the song as it came in, for the peak guard (LIVE puts the delayed song here instead, to match the same moments)
    const bool canMatch = channels >= 2 && n > 0 && n <= (int) matchRef[0].size();
    if (canMatch) for (int ch = 0; ch < 2; ++ch) std::copy (buffer.getReadPointer (ch), buffer.getReadPointer (ch) + n, matchRef[ch].begin());
    processInner (buffer, channels, head, c, stemOut);
    if (canMatch)
    {   bool solo = false; for (bool b : c.solo) solo |= b;
        const bool live = liveWanted.load();
        const bool apply = ! c.delta && c.deltaStem < 0 && (live || ! solo);      // (only the change, or a solo: not matched)
        const bool working = synced.load() || (live && liveRan);                 // (passing the song through: nothing to match)
        loud.process (matchRef[0].data(), matchRef[1].data(), buffer.getWritePointer (0), buffer.getWritePointer (1), n, c.peakGuard && working, apply, matchG.data());
        if (apply) for (auto* so : stemOut) if (so != nullptr) for (int i = 0; i < n; ++i) so[i] *= matchG[(size_t) i];   // the stem outputs alike, so they still add up
        matchGain.store ((float) loud.gainDb()); }
    if (ours && own.on)
    {   const float step = 1.0f / (float) juce::jmax (1.0, 0.01 * rate), to = playWant.load() && seekTo.load() < 0 ? 1.0f : 0.0f;
        for (int i = 0; i < n; ++i)
        {   playGain = to > playGain ? juce::jmin (to, playGain + step) : juce::jmax (to, playGain - step);
            for (int ch = 0; ch < buffer.getNumChannels(); ++ch) buffer.getWritePointer (ch)[i] *= playGain; }
        playPos += n;
        const juce::SpinLock::ScopedTryLockType sl (songLock);
        if (sl.isLocked() && song != nullptr && playPos >= song->n) { playPos = 0; playGain = 0; playWant.store (false); } }   // the end: back to the start
}

void Session::processInner (juce::AudioBuffer<float>& buffer, int channels, juce::AudioPlayHead* head, const Controls& c, const std::array<float*, 2 * kStems>& stemOut)
{
    const int n = buffer.getNumSamples();
    if (n <= 0 || channels < 2) { synced.store (false); return; }
    bool playing = true; long long t = ownClock; ownClock += n;
    if (head != nullptr)
        if (auto pos = head->getPosition())
        {   playing = pos->getIsPlaying();
            if (auto s = pos->getTimeInSamples()) t = *s;
            if (auto b = pos->getBpm()) hostTempo.store (*b); }
    float* L = buffer.getWritePointer (0); float* R = buffer.getWritePointer (1);

    // capture: the song as it plays, by its place on the timeline
    const juce::SpinLock::ScopedTryLockType cl (capLock);
    if (cl.isLocked() && capArmed.load())
    {
        if (playing)
        {   if (capStart < 0) { capStart = t; capNext = t; capRunning.store (true); }
            if (t != capNext) { capArmed.store (false); capDone.store (true); notify(); }
            else
            {   const long at = (long) (t - capStart), room = (long) capBuf.size() / 2 - at, m = juce::jmin ((long) n, room);
                for (long i = 0; i < m; ++i) { capBuf[(size_t) (2 * (at + i))] = L[i]; capBuf[(size_t) (2 * (at + i) + 1)] = R[i]; }
                capNext = t + n; capFrames.store (at + juce::jmax (0L, m));
                if (m < n) { capArmed.store (false); capDone.store (true); notify(); } } }
        else if (capStart >= 0) { capArmed.store (false); capDone.store (true); notify(); }
    }
    // alignment of a loaded song: hold the last few seconds of input
    if (alignWanted.load() && playing && ! alignRing.empty())
    {
        long f = alignFill.load();
        if (alignRestart.exchange (false)) f = 0;                   // (asked for by the worker: only this thread resets the ring)
        if (f > 0 && f < (long) alignRing.size() && t != alignStartPos + f) f = 0;   // a jump while listening: start again (full: left for the worker)
        if (f == 0) alignStartPos = t;
        // it keeps listening past the window (up to the ring's end) while the window is looked at, so a longer look needs no wait
        const long len = juce::jmin (alignLen.load(), (long) alignRing.size()), cap = (long) alignRing.size();
        const long room = cap - f, m = juce::jmax (0L, juce::jmin ((long) n, room));
        for (long i = 0; i < m; ++i) alignRing[(size_t) (f + i)] = 0.5f * (L[i] + R[i]);
        alignFill.store (f + m);
        if (f < len && f + m >= len) { alignReady.store (true); notify(); }
        // (full: it just stops writing; only the worker ends the listening, so a restart it asks for can't be lost)
    }

    liveRan = liveWanted.load() && processLive (L, R, n, c, stemOut, t, playing);
    if (liveRan) { synced.store (false); return; }

    const juce::SpinLock::ScopedTryLockType sl (songLock);
    if (! sl.isLocked() || song == nullptr || analysis == nullptr || ! song->ready()) { synced.store (false); fade = 0; return; }
    const Song& s = *song;
    if (planFresh.exchange (false)) { livePlan = plan; renderer.setPlan (livePlan, analysis.get()); }
    if (songStart == LLONG_MIN) { synced.store (false); fade = 0; return; }      // a loaded song not lined up yet
    const long long f = t - songStart;
    playhead.store ((float) ((double) juce::jlimit (0LL, (long long) s.n, f) / s.sr));
    const bool inside = playing && f >= 0 && f + n <= s.n;
    // a jump on the timeline: the filters start again from rest, so the change fades back in (20 ms) over the restart
    if (f != expectNext) { renderer.clear(); badBlocks = 0; goodRun = 1L << 40; fade = 0; syncFresh = true; }
    expectNext = f + n;

    // is the song coming in the one we separated? (the input against the stored song)
    // The track may play it louder or quieter (a clip's gain, the channel's volume): that level is measured and followed,
    // the stems scaled to it. What must match is the shape: anything else (stretched, processed, another file) steps aside.
    if (inside)
    {   double ein = 1e-12, em = 1e-12, ex = 0;
        for (int i = 0; i < n; ++i) { const double a = L[i], b = R[i], ma = s.mix[(size_t) (2 * (f + i))], mb = s.mix[(size_t) (2 * (f + i) + 1)];
            ein += a * a + b * b; em += ma * ma + mb * mb; ex += a * ma + b * mb; }
        const bool quiet = ein < 1e-8 * n || em < 1e-8 * n;
        if (! quiet)
        {   const double gl = ex / em, ed = juce::jmax (0.0, ein - ex * ex / em);          // the level that fits best, and what's left
            const bool level = gl > 0.25 && gl < 4.0, shape = ed <= 0.05 * ein;
            // after a wrong block it trusts the song again only after a quarter second of right ones (a different version can
            // match now and then; the same song matches all the time)
            if (level && shape) { goodRun += n; if (goodRun >= (long) (0.25 * rate)) badBlocks = 0; }
            else { badBlocks += 1; goodRun = 0; }
            syncProblem.store (! shape ? 2 : ! level ? 1 : 0);
            if (level && shape) { syncGain = syncFresh ? gl : syncGain + 0.1 * (gl - syncGain); syncFresh = false; syncLevel.store ((float) (20 * std::log10 (syncGain))); } } }
    const bool ok = inside && badBlocks == 0;                       // one wrong block and DECANT steps aside
    synced.store (ok);
    const float want = ok ? 1.0f : 0.0f;
    if (want <= 0.0f && fade <= 0.0f) return;

    // each stem's level glides to a new plan's over about 50 ms (whatever the block size), sample by sample
    double gTo[kStems]; for (int k = 0; k < kStems; ++k) gTo[k] = stemGainAt (livePlan, k, (long) f, s.sr);
    const double glide = 1.0 - std::exp (-1.0 / (0.016 * rate));
    bool anySolo = false; for (bool b : c.solo) anySolo |= b;
    const float fadeStep = 1.0f / (float) juce::jmax (1.0, 0.02 * rate);
    const int sk = scopeStem.load (std::memory_order_relaxed); const long long w0 = scopeW.load (std::memory_order_relaxed);
    for (int i0 = 0; i0 < n; i0 += 4096)
    {
        const int m = juce::jmin (4096, n - i0);
        if (! c.compare)
        {   renderer.shape (s, (long) (f + i0), m, { shapeBuf[0].data(), shapeBuf[1].data(), shapeBuf[2].data(), shapeBuf[3].data() });
            for (int k = 0; k < kStems; ++k) { userEq.set (k, c.eq[(size_t) k]); userEq.process (k, shapeBuf[(size_t) k].data(), shapeBuf[(size_t) k].data() + 1, m, 2); } }
        for (int i = 0; i < m; ++i)
        {
            const long tt = (long) (f + i0 + i);
            if (((i0 + i) & 63) == 0 && livePlan.sections.size() > 1) for (int k = 0; k < kStems; ++k) gTo[k] = stemGainAt (livePlan, k, tt, s.sr);
            for (int k = 0; k < kStems; ++k) liveGain[(size_t) k] += glide * (gTo[k] - liveGain[(size_t) k]);
            fade = want > fade ? juce::jmin (want, fade + fadeStep) : juce::jmax (want, fade - fadeStep);
            for (int ch = 0; ch < 2; ++ch)
            {
                float* io = ch == 0 ? L : R; const double in = io[i0 + i];
                double sum = 0, change = 0;
                for (int k = 0; k < kStems; ++k)
                {   const double st = syncGain * (tt >= 0 && tt < s.n ? s.stem[(size_t) k][(size_t) (2 * tt + ch)] : 0.0);   // at the level the track plays it
                    const double g = liveGain[(size_t) k] * syncGain;
                    const double y = c.compare ? st : g * shapeBuf[(size_t) k][(size_t) (2 * i + ch)];
                    if (k == sk) { float& r = scope[(size_t) ((w0 + i0 + i) & (kScope - 1))]; r = (ch == 0 ? 0.0f : r) + 0.5f * (float) y; }
                    const bool heard = anySolo ? c.solo[(size_t) k] : ! c.mute[(size_t) k];
                    if (float* so = stemOut[(size_t) (2 * k + ch)]) so[i0 + i] = heard ? (float) (fade * y) : 0.0f;
                    if (heard) sum += y;
                    change += (heard ? y : 0.0) - st; }
                double out = anySolo ? sum : in + change;
                if (c.delta) out = anySolo ? sum : change;
                io[i0 + i] = (float) (in + fade * (out - in));
            }
        }
    }
    if (sk >= 0) scopeW.store (w0 + n, std::memory_order_release);
}

// ---------------------------------------------------------------- message thread
void Session::armCapture()
{
    cancel.store (false); capArmed.store (false);
    std::vector<float> fresh ((size_t) (2 * kMaxSongSeconds * rate), 0.0f);
    {   const juce::SpinLock::ScopedLockType l (capLock);
        capStart = -1; capNext = -1; capFrames.store (0); capDone.store (false); capRunning.store (false);
        capBuf.swap (fresh); capArmed.store (true); }
    setStatus (Stage::capturing, "Play the song from its start. Stop to finish.", 0);
}
void Session::stopCapture() { if (capArmed.load()) { capArmed.store (false); capDone.store (true); notify(); } }
void Session::loadSong (const juce::File& f) { cancel.store (false); { const juce::ScopedLock l (reqLock); wantSong = f; } notify(); }
void Session::loadReference (const juce::File& f) { cancel.store (false); { const juce::ScopedLock l (reqLock); wantRef = f; } notify(); }
void Session::clearReference() { { const juce::ScopedLock l (reqLock); wantClearRef = true; } notify(); }
void Session::adoptSong (std::shared_ptr<Song> s, long long start, const juce::String& name, bool save)
{
    { const juce::SpinLock::ScopedLockType l (songLock); songStart = start; }
    finishSong (s, name, save);
}
void Session::adoptReference (const Balance& b, const std::array<std::array<double, kEqBands>, kStems>& eq, const juce::String& name)
{
    { const juce::ScopedLock l (reqLock); hasRef = true; refBalance = b; refEq = eq; refName = name; planDirty = true; planAt = 0; }
    const juce::ScopedLock l (viewLock); shown.hasRef = true; shown.refName = name;
}
bool Session::busy() const
{
    { const juce::ScopedLock l (const_cast<juce::CriticalSection&> (reqLock)); if (planDirty || wantExport) return true; }
    const juce::ScopedLock l (viewLock); return shown.planning || shown.stage == Stage::separating;
}
void Session::cancelWork() { cancel.store (true); capArmed.store (false); }
void Session::setModel (const juce::File& f)
{
    juce::PropertiesFile::Options o; o.applicationName = "DECANT"; o.filenameSuffix = ".settings"; o.folderName = "Noise Division"; o.osxLibrarySubFolder = "Application Support";
    juce::PropertiesFile p (o); p.setValue ("model", f.getFullPathName());
    const auto i = modelInfo (f.getFullPathName().toStdString());
    if (i.ok) { p.setValue (i.kind == 2 ? "modelFt" : "model4", f.getFullPathName()); p.setValue ("modelPick", i.kind); }
    p.saveIfNeeded();
    describeModel (f);
    if (i.ok) { const juce::ScopedLock l (viewLock); (i.kind == 2 ? shown.haveFine : shown.haveFour) = true; shown.modelPick = i.kind; }
}
void Session::describeModel (const juce::File& f)
{
    const auto i = modelInfo (f.getFullPathName().toStdString());
    const juce::ScopedLock l (viewLock);
    shown.haveModel = i.ok; shown.modelName = f.getFileName(); shown.modelKind = i.name; shown.modelDetail = ! f.existsAsFile() ? juce::String() : i.ok ? juce::String (i.detail) : "Can't use " + f.getFileName() + ": " + juce::String (i.detail);
}
void Session::exportStems (const juce::File& folder, bool rebalanced, std::array<bool, kStems> which, bool fullMix, const std::array<UserEq, kStems>& eq)
{
    { const juce::ScopedLock l (reqLock); wantExportDir = folder; wantExport = true; wantExportRebalanced = rebalanced; wantExportStems = which; wantExportMix = fullMix; wantExportEq = eq; }
    notify();
}
void Session::settingsChanged (const Settings& s, bool useReference)
{
    { const juce::ScopedLock l (reqLock); settings = s; useRef = useReference; planDirty = true; planAt = juce::Time::getMillisecondCounter(); }
    notify();
}
View Session::view() const
{
    const juce::ScopedLock l (viewLock); View v = shown; v.hostBpm = hostTempo.load();
    v.live = liveWanted.load(); v.liveDelay = (double) liveLat.load() / rate; v.liveLoad = runner.load(); v.liveMisses = runner.misses();
    return v;
}

void Session::setStatus (Stage st, const juce::String& s, float prog)
{
    const juce::ScopedLock l (viewLock); shown.stage = st; shown.status = s; if (prog >= 0) shown.progress = prog;
}

// ---------------------------------------------------------------- worker
void Session::run()
{
    while (! threadShouldExit())
    {
        wait (100);
        if (threadShouldExit()) break;
        if (capDone.exchange (false))
        {
            const long nf = capFrames.load();
            if (nf < (long) (5 * rate)) { capBuf.clear(); capBuf.shrink_to_fit(); setStatus (Stage::failed, "Too short. Capture at least 5 seconds.", 0); continue; }
            auto s = std::make_shared<Song>(); s->sr = rate; s->n = nf;
            capBuf.resize ((size_t) (2 * nf)); s->mix.swap (capBuf); capBuf.clear(); capBuf.shrink_to_fit();
            const long long start = capStart;
            if (separate (s, "the song")) { { const juce::SpinLock::ScopedLockType l (songLock); songStart = playerOn.load() ? 0 : start; } finishSong (s, "Captured song", true); newSongForPlayer(); }
            continue;
        }
        bool find = false;
        juce::File fSong, fRef, fLive; bool clearRef = false, restore = false, exp = false, doPlan = false; juce::String rid;
        // one request at a time, the rest left waiting for the next round (taking them all at once lost any that came with
        // another: opening a project, its stems waited behind the first look for the models and were dropped)
        bool more = false;
        {   const juce::ScopedLock l (reqLock);
            if (wantFind) { wantFind = false; find = true; }
            else if (wantLiveModel != juce::File()) { fLive = wantLiveModel; wantLiveModel = juce::File(); }
            else if (wantRestore) { restore = true; wantRestore = false; rid = restoreId; }
            else if (wantSong != juce::File()) { fSong = wantSong; wantSong = juce::File(); }
            else if (wantRef != juce::File()) { fRef = wantRef; wantRef = juce::File(); }
            else if (wantClearRef) { clearRef = true; wantClearRef = false; }
            else if (wantExport) { exp = true; wantExport = false; }
            more = wantFind || wantLiveModel != juce::File() || wantRestore || wantSong != juce::File() || wantRef != juce::File() || wantClearRef || wantExport;
            doPlan = planDirty && juce::Time::getMillisecondCounter() - planAt > 120; }
        if (more) notify();                                          // (straight on to the next one)
        if (find) { { const juce::ScopedLock l (viewLock); shown.lookingForModels = true; } useFound (findModels()); notify(); continue; }
        if (fLive != juce::File())
        {
            const auto files = liveModelFiles (fLive); juce::String detail; bool all = true;
            for (const auto& f : files) all &= f.existsAsFile();
            static std::mutex shareLock; static std::map<juce::String, std::weak_ptr<live::Model>> shared;   // one copy for every DECANT
            std::shared_ptr<live::Model> m;
            { std::lock_guard<std::mutex> g (shareLock); if (auto it = shared.find (files[0].getFullPathName()); it != shared.end()) m = it->second.lock(); }
            const bool reuse = m != nullptr && m->loaded();
            if (! reuse) m = std::make_shared<live::Model>();
            if (reuse) { { const juce::SpinLock::ScopedLockType l (liveLock); liveModel = m; startLive(); } }
            else if (! all) detail = "The four files (drums, bass, other, vocals) go in one folder: choose any one of them.";
            else
            {   std::string err;
                if (m->load ({ files[0].getFullPathName().toStdString(), files[1].getFullPathName().toStdString(), files[2].getFullPathName().toStdString(), files[3].getFullPathName().toStdString() }, err))
                {   { std::lock_guard<std::mutex> g (shareLock); shared[files[0].getFullPathName()] = m; }
                    juce::PropertiesFile::Options o; o.applicationName = "DECANT"; o.filenameSuffix = ".settings"; o.folderName = "Noise Division"; o.osxLibrarySubFolder = "Application Support";
                    juce::PropertiesFile p (o); p.setValue ("liveModel", files[0].getFullPathName()); p.saveIfNeeded();
                    { const juce::SpinLock::ScopedLockType l (liveLock); liveModel = m; startLive(); } }
                else detail = "Can't use these files: " + juce::String (err); }
            const juce::ScopedLock l (viewLock);
            shown.liveLoading = false; shown.haveLiveModel = liveModel != nullptr && liveModel->loaded(); shown.liveModelDetail = detail;
            continue;
        }
        if (fSong != juce::File())
        {
            auto s = std::make_shared<Song>(); juce::String err;
            setStatus (Stage::separating, "Reading " + fSong.getFileName(), 0);
            if (! readFile (fSong, *s, rate, err)) { setStatus (Stage::failed, err, 0); continue; }
            if (separate (s, fSong.getFileName()))
            {   { const juce::SpinLock::ScopedLockType l (songLock); songStart = LLONG_MIN; }
                finishSong (s, fSong.getFileNameWithoutExtension(), true);
                if (playerOn.load())                                // (nothing to line up with: it plays from here)
                {   { const juce::SpinLock::ScopedLockType l (songLock); songStart = 0; } newSongForPlayer();
                    const juce::ScopedLock l (viewLock); shown.status = "Ready. Press PLAY."; continue; }
                restartAlign();
                const juce::ScopedLock l (viewLock); shown.status = "Ready. Play the song on this track to line it up."; }
            continue;
        }
        if (fRef != juce::File())
        {
            auto s = std::make_shared<Song>(); juce::String err;
            setStatus (Stage::separating, "Reading reference " + fRef.getFileName(), 0);
            const Stage back = song ? Stage::ready : Stage::empty;
            juce::AudioFormatReader* probe = formats.createReaderFor (fRef);
            const double refRate = probe ? probe->sampleRate : 44100.0; delete probe;
            if (! readFile (fRef, *s, refRate, err)) { setStatus (Stage::failed, err, 0); continue; }
            if (separate (s, "the reference " + fRef.getFileName()))
            {   Analysis a; a.run (*s);
                { const juce::ScopedLock l (reqLock); hasRef = true; refBalance = a.now; refEq = tonalBalance (a); refName = fRef.getFileNameWithoutExtension(); planDirty = true; planAt = 0; useRef = true; }
                { const juce::ScopedLock l (viewLock); shown.hasRef = true; shown.refName = refName; }
                setStatus (back, song ? "Reference ready." : "Reference ready. Now capture or load the song.", 1); }
            continue;
        }
        if (clearRef) { { const juce::ScopedLock l (reqLock); hasRef = false; refName = {}; planDirty = true; planAt = 0; } const juce::ScopedLock l (viewLock); shown.hasRef = false; shown.refName = {}; }
        if (restore && rid.isNotEmpty())
        {
            setStatus (Stage::separating, "Opening the stems saved with this project", 0.5f);
            auto s = std::make_shared<Song>();
            if (readCache (rid, *s))
            {   if (std::abs (s->sr - rate) > 0.5)
                {   long n2 = 0; auto conv = [&] (std::vector<float>& v) { v = resampleStereo (v.data(), s->n, s->sr, rate, &n2); };
                    conv (s->mix); for (auto& st : s->stem) conv (st);
                    { const juce::SpinLock::ScopedLockType l (songLock); if (songStart != LLONG_MIN) songStart = (long long) std::llround ((double) songStart * rate / s->sr); }
                    s->n = n2; s->sr = rate; }
                cacheId = rid; finishSong (s, songName, false); }
            else setStatus (Stage::failed, "The stems saved with this project are gone. Capture or load the song again.", 0);
            continue;
        }
        if (alignReady.exchange (false)) { align(); continue; }
        if (song && std::abs (song->sr - rate) > 0.5)
        {   // the host's rate changed: bring the stems to it
            auto s = std::make_shared<Song> (*song); long n2 = 0;
            auto conv = [&] (std::vector<float>& v) { v = resampleStereo (v.data(), s->n, s->sr, rate, &n2); };
            conv (s->mix); for (auto& st : s->stem) conv (st);
            { const juce::SpinLock::ScopedLockType l (songLock); if (songStart != LLONG_MIN) songStart = (long long) std::llround ((double) songStart * rate / s->sr); }
            s->n = n2; s->sr = rate; finishSong (s, songName, false); continue;
        }
        if (exp) { doExport(); continue; }
        if (doPlan) replan();
    }
}

bool Session::readFile (const juce::File& f, Song& into, double atRate, juce::String& err)
{
    std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (f));
    if (r == nullptr) { err = "Can't read " + f.getFileName(); return false; }
    const long n = (long) juce::jmin ((juce::int64) r->lengthInSamples, (juce::int64) (kMaxSongSeconds * r->sampleRate));
    if (n < (long) (5 * r->sampleRate)) { err = "Too short: at least 5 seconds."; return false; }
    juce::AudioBuffer<float> b (2, (int) n);
    r->read (&b, 0, (int) n, 0, true, r->numChannels > 1);
    if (r->numChannels == 1) b.copyFrom (1, 0, b, 0, 0, (int) n);
    std::vector<float> il ((size_t) (2 * n));
    for (long i = 0; i < n; ++i) { il[(size_t) (2 * i)] = b.getSample (0, (int) i); il[(size_t) (2 * i + 1)] = b.getSample (1, (int) i); }
    long m = n; into.mix = resampleStereo (il.data(), n, r->sampleRate, atRate, &m);
    into.n = m; into.sr = atRate;
    return true;
}

bool Session::separate (std::shared_ptr<Song>& s, const juce::String& what)
{
#if JUCE_INTEL
    if (! (juce::SystemStats::hasAVX2() && juce::SystemStats::hasFMA3())) { setStatus (Stage::failed, "This processor is too old for DECANT's separator (it needs AVX2).", 0); return false; }
#endif
    const auto mf = modelFile();
    if (! mf.existsAsFile()) { setStatus (Stage::failed, "Choose the separation model first (MODEL).", 0); return false; }
    setStatus (Stage::separating, "Loading the model", 0.01f);
    Separator sep; std::string err;
    if (! sep.load (mf.getFullPathName().toStdString(), err)) { setStatus (Stage::failed, "Model: " + juce::String (err), 0); return false; }
    const int mem = juce::SystemStats::getMemorySizeInMegabytes();
    const int threads = juce::jlimit (1, 8, juce::jmin (juce::SystemStats::getNumPhysicalCpus(), (mem - 3000) / 2600));
    setStatus (Stage::separating, "Decanting " + what + " into stems", 0.02f);
    std::array<std::vector<float>, 4> out;
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    const bool ok = sep.run (s->mix.data(), s->n, s->sr, out, [this] (float p) { const juce::ScopedLock l (viewLock); shown.progress = p; }, cancel, threads, err);
    if (ok && s->n > s->sr * 20)                                    // how long it took here, per second of song: the next estimates
    {   const double perSec = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0 / ((double) s->n / s->sr);
        const int kind = modelInfo (mf.getFullPathName().toStdString()).kind == 2 ? 2 : 0;
        juce::PropertiesFile p (settingsOptions()); const juce::String key = kind == 2 ? "speedFt" : "speed4";
        const double was = p.getDoubleValue (key, -1); p.setValue (key, was > 0 ? 0.5 * was + 0.5 * perSec : perSec); p.saveIfNeeded(); }
    if (! ok) { setStatus (cancel.load() ? (song ? Stage::ready : Stage::empty) : Stage::failed, cancel.load() ? juce::String ("Stopped.") : "Separation failed: " + juce::String (err), 0); cancel.store (false); return false; }
    for (int k = 0; k < kStems; ++k) s->stem[(size_t) k].swap (out[(size_t) k]);
    return true;
}

void Session::finishSong (std::shared_ptr<Song> s, const juce::String& name, bool save)
{
    setStatus (Stage::separating, "Measuring the stems", 0.99f);
    if (s->bpm <= 0) s->bpm = estimateBpm (s->mix.data(), s->n, s->sr);   // (first: the sections are counted in bars)
    auto a = std::make_shared<Analysis>(); a->run (*s);
    if (save) { cacheId = juce::Uuid().toString(); writeCache (*s, cacheId);
                const juce::ScopedLock l (reqLock); byHand = false; userStarts.clear(); userCopies.clear(); }   // a new song: its own sections
    std::shared_ptr<Song> oldSong; std::shared_ptr<Analysis> oldAn;
    {   const juce::SpinLock::ScopedLockType l (songLock);
        oldSong = song; oldAn = analysis; song = s; analysis = a; plan = Plan(); plan.after = a->now; livePlan = plan; planFresh.store (true); expectNext = -1; }
    oldSong.reset(); oldAn.reset();                                // freed here, not on the audio thread
    songName = name; songRate = s->sr;
    {   const juce::ScopedLock l (viewLock);
        shown.hasSong = true; shown.songName = name; shown.songSeconds = (double) s->n / s->sr; shown.songRate = s->sr; shown.songBpm = s->bpm; shown.now = a->now; shown.overview = a->overview;
        for (int k = 0; k < kStems; ++k) { shown.home[(size_t) k] = a->p[(size_t) k].home; shown.act[(size_t) k] = squeeze (a->p[(size_t) k].act, 600);
            for (int b = 0; b < kHomeBands; ++b) shown.bandDb[(size_t) k][(size_t) b] = (float) (10 * std::log10 (a->p[(size_t) k].homeE[(size_t) b] / (double) s->n + 1e-20)); }
        shown.stage = Stage::ready; shown.progress = 1; shown.status = "Ready."; }
    { const juce::ScopedLock l (reqLock); planDirty = true; planAt = 0; }
}

void Session::replan()
{
    Settings st; bool ref = false; Balance target; std::array<std::array<double, kEqBands>, kStems> eq {};
    {   const juce::ScopedLock l (reqLock); planDirty = false; st = settings; ref = useRef && hasRef; target = refBalance; eq = refEq;
        if (byHand) { st.userStarts = userStarts; st.copies = userCopies; if (userStarts.empty()) st.userStarts = { LONG_MAX }; } }   // (by hand with no lines: one section)
    if (! song || ! analysis) return;
    { const juce::ScopedLock l (viewLock); shown.planning = true; }
    if (st.style >= 0) { target = styleTarget (analysis->now, st.style); ref = false; }   // STYLE: into the style's ranges
    else if (! ref) target = analysis->now;                         // MANUAL: the song's own balance, moved by the trims
    st.targetIsSong = st.style < 0 && ! ref;
    // first the plain gains (worked out from the loudness record alone, in a moment), so what is heard and shown
    // follows at once; then the room and the EQ, which need a pass over the whole song
    auto publish = [this] (const Plan& p, bool final)
    {   { const juce::SpinLock::ScopedLockType l (songLock); plan = p; planFresh.store (true); }
        const juce::ScopedLock l (viewLock); shown.plan = p; shown.target = p.target; shown.planning = ! final; };
    const bool shaping = st.makeRoom || (st.gentleEq && ref);
    Settings quick = st; quick.makeRoom = false; quick.gentleEq = false;
    publish (decide (*song, *analysis, target, quick, nullptr), ! shaping);
    if (! shaping) return;
    { const juce::ScopedLock l (reqLock); if (planDirty) return; }   // changed again meanwhile: start over with the new settings
    const Plan p = decide (*song, *analysis, target, st, ref ? &eq : nullptr);
    { const juce::ScopedLock l (reqLock); if (planDirty) return; }
    publish (p, true);
}

// Where does the loaded song play on the timeline? The last seconds of input against the song, by cross-correlation
// (coarse, at an eighth of the rate), then to the sample.
void Session::align()
{
    std::shared_ptr<Song> s; { const juce::SpinLock::ScopedLockType l (songLock); s = song; }
    if (! s) return;
    const long used = juce::jmin (alignLen.load(), (long) alignRing.size());
    const int D = 8; const long M = used / D, N = s->n / D;
    std::vector<float> tpl ((size_t) M), sig ((size_t) N);
    for (long i = 0; i < M; ++i) { double v = 0; for (int d = 0; d < D; ++d) v += alignRing[(size_t) (i * D + d)]; tpl[(size_t) i] = (float) (v / D); }
    for (long i = 0; i < N; ++i) { double v = 0; for (int d = 0; d < D; ++d) v += 0.5 * (s->mix[(size_t) (2 * (i * D + d))] + s->mix[(size_t) (2 * (i * D + d) + 1)]); sig[(size_t) i] = (float) (v / D); }
    double tplE = 1e-12; for (float v : tpl) tplE += (double) v * v;
    int order = 1; while ((1L << order) < 2 * M) ++order; ++order;
    const long F = 1L << order, step = F - M;
    juce::dsp::FFT fft (order);
    std::vector<std::complex<float>> T ((size_t) F), X ((size_t) F), Y ((size_t) F), tmp ((size_t) F);
    for (long i = 0; i < M; ++i) tmp[(size_t) i] = tpl[(size_t) i];
    fft.perform (tmp.data(), T.data(), false);
    double best = -1; long bestLag = 0;
    std::vector<std::pair<double, long>> peaks;                    // every lag's score, for the runner-up
    std::vector<double> csum ((size_t) N + 1, 0.0); for (long i = 0; i < N; ++i) csum[(size_t) i + 1] = csum[(size_t) i] + (double) sig[(size_t) i] * sig[(size_t) i];
    for (long a = 0; a + M <= N; a += step)
    {
        std::fill (tmp.begin(), tmp.end(), std::complex<float> {});
        for (long i = 0; i < F && a + i < N; ++i) tmp[(size_t) i] = sig[(size_t) (a + i)];
        fft.perform (tmp.data(), X.data(), false);
        for (long i = 0; i < F; ++i) X[(size_t) i] *= std::conj (T[(size_t) i]);
        fft.perform (X.data(), Y.data(), true);
        for (long lag = 0; lag < step && a + lag + M <= N; ++lag)
        {   const double c = Y[(size_t) lag].real(), e = csum[(size_t) (a + lag + M)] - csum[(size_t) (a + lag)];
            const double r = c / std::sqrt (tplE * (e + 1e-12));
            if (r > 0.5) peaks.push_back ({ r, a + lag });
            if (r > best) { best = r; bestLag = a + lag; } }
    }
    if (best < 0.6)
    {   const double hb = hostTempo.load(), sb = s->bpm;
        const juce::String why = sb > 0 && hb > 0 && std::abs (hb / sb - 1.0) > 0.002
            ? " The DAW is at " + juce::String (hb, 1) + " BPM and the song at " + juce::String (sb, 1) + ": if the DAW stretches the clip, set it to " + juce::String (sb, 1) + " or turn stretching off."
            : juce::String (" Play a part where the song is on this track.");
        setStatus (Stage::ready, "Couldn't find where this song plays here." + why, 1); restartAlign(); return; }
    // the song repeats here (another place, over a second away, matches about as well): listen longer before choosing;
    // after RESYNC, of places that match about as well, the one it chose before is left out
    {
        const long apart = (long) (s->sr / D);
        const long avoid = avoidStart != LLONG_MIN ? (alignStartPos - avoidStart) / D : LLONG_MIN;   // the last answer, as a lag
        double second = -1; for (auto& [r, lag] : peaks) if (std::abs (lag - bestLag) > apart) second = juce::jmax (second, r);
        if (second > best - 0.015 && used < (long) alignRing.size())
        {   const long more = juce::jmin ((long) alignRing.size(), used * 2); alignLen.store (more);
            if (alignFill.load() >= more) alignReady.store (true);        // (already heard: look again at once)
            setStatus (Stage::ready, "Lining up: the song repeats here, so listening a little longer.", 1); notify(); return; }
        if (avoid != LLONG_MIN && std::abs (bestLag - avoid) <= apart)
        {   double alt = -1; long altLag = bestLag;
            for (auto& [r, lag] : peaks) if (std::abs (lag - avoid) > apart && r > alt) { alt = r; altLag = lag; }
            if (alt > best - 0.05) { best = alt; bestLag = altLag; } }
    }
    // to the sample, around the coarse answer
    const long len = used; long fine = bestLag * D; double bestC = -1e30;
    for (long lag = bestLag * D - 2 * D; lag <= bestLag * D + 2 * D; ++lag)
    {   if (lag < 0 || lag + len > s->n) continue; double c = 0;
        for (long i = 0; i < len; i += 2) c += (double) alignRing[(size_t) i] * 0.5 * (s->mix[(size_t) (2 * (lag + i))] + s->mix[(size_t) (2 * (lag + i) + 1)]);
        if (c > bestC) { bestC = c; fine = lag; } }
    { const juce::SpinLock::ScopedLockType l (songLock); songStart = alignStartPos - fine; expectNext = -1; }
    alignWanted.store (false); avoidStart = LLONG_MIN; alignLen.store ((long) (kAlignSeconds * rate));
    setStatus (Stage::ready, "Lined up with the track.", 1);
}

void Session::setSections (const std::vector<long>& starts, const std::vector<Settings::Copy>& copies)
{
    {   const juce::ScopedLock l (reqLock); byHand = true; userStarts = starts; std::sort (userStarts.begin(), userStarts.end());
        userCopies = copies; userCopies.resize (userStarts.size() + 1); planDirty = true; planAt = 0; }
    notify();
}
void Session::autoSections()
{
    { const juce::ScopedLock l (reqLock); byHand = false; userStarts.clear(); userCopies.clear(); planDirty = true; planAt = 0; }
    notify();
}

// listening for the song from scratch: the audio thread empties the ring itself at its next block (the old way, the
// worker zeroing the count while the audio thread wrote, could lose the reset and leave it never trying again)
void Session::restartAlign()
{
    alignRestart.store (true); alignWanted.store (true);
}

// RESYNC: forget where the song was found and find it again from what plays next (somewhere else if the music repeats)
void Session::resync()
{
    {   const juce::SpinLock::ScopedLockType l (songLock);
        if (song == nullptr || playerOn.load()) return;
        avoidStart = songStart; songStart = LLONG_MIN; expectNext = -1; }
    alignLen.store ((long) (kAlignSeconds * rate)); restartAlign();
    setStatus (Stage::ready, "Lining up again: play the song on this track.", 1);
}

// ---------------------------------------------------------------- the stems saved with the project
bool Session::writeCache (const Song& s, const juce::String& id)
{
    auto f = cacheFolder().getChildFile (id + ".dcstems");
    juce::FileOutputStream o (f);
    if (! o.openedOk()) return false;
    o.write ("DCS1", 4); o.writeDouble (s.sr); o.writeInt64 (s.n);
    auto track = [&] (const std::vector<float>& v)
    {   float peak = 1e-9f; for (long i = 0; i < 2 * s.n; ++i) peak = std::max (peak, std::abs (v[(size_t) i]));
        const float scale = peak / 32767.0f; o.writeFloat (scale);
        std::vector<juce::int16> q ((size_t) (2 * s.n));
        for (long i = 0; i < 2 * s.n; ++i) q[(size_t) i] = (juce::int16) juce::jlimit (-32767, 32767, (int) std::lround (v[(size_t) i] / scale));
        o.write (q.data(), q.size() * sizeof (juce::int16)); };
    track (s.mix); for (auto& v : s.stem) track (v);
    o.flush(); return ! o.getStatus().failed();
}
bool Session::readCache (const juce::String& id, Song& s)
{
    auto f = cacheFolder().getChildFile (id + ".dcstems");
    juce::FileInputStream in (f);
    if (! in.openedOk()) return false;
    char magic[4] {}; in.read (magic, 4); if (std::memcmp (magic, "DCS1", 4) != 0) return false;
    s.sr = in.readDouble(); s.n = (long) in.readInt64();
    if (s.n <= 0 || s.sr < 8000 || s.n > (long) (kMaxSongSeconds * 400000)) return false;
    auto track = [&] (std::vector<float>& v)
    {   const float scale = in.readFloat(); std::vector<juce::int16> q ((size_t) (2 * s.n));
        if (in.read (q.data(), (int) (q.size() * sizeof (juce::int16))) != (int) (q.size() * sizeof (juce::int16))) return false;
        v.resize (q.size()); for (size_t i = 0; i < q.size(); ++i) v[i] = q[i] * scale; return true; };
    if (! track (s.mix)) return false;
    for (auto& v : s.stem) if (! track (v)) return false;
    return true;
}

void Session::doExport()
{
    juce::File dir; bool reb; bool mixToo; std::array<bool, kStems> which;
    { const juce::ScopedLock l (reqLock); dir = wantExportDir; reb = wantExportRebalanced; mixToo = wantExportMix; which = wantExportStems; }
    std::shared_ptr<Song> s; std::shared_ptr<Analysis> a; Plan p;
    { const juce::SpinLock::ScopedLockType l (songLock); s = song; a = analysis; p = plan; }
    if (! s || ! a) return;
    if (! reb) p = Plan();
    const Stage back = Stage::ready; dir.createDirectory();
    const juce::String base = juce::File::createLegalFileName (songName.isEmpty() ? juce::String ("song") : songName);
    const char* lower[kStems] = { "drums", "bass", "other", "vocals" };
    std::array<std::unique_ptr<juce::AudioFormatWriter>, kStems + 1> w;
    juce::WavAudioFormat wav; int count = 0;
    for (int k = 0; k <= kStems; ++k)
    {   if (k < kStems ? ! which[(size_t) k] : ! mixToo) continue;
        auto f = dir.getChildFile (base + "_" + (k < kStems ? juce::String (lower[k]) : juce::String (reb ? "rebalanced" : "mix")) + ".wav");
        f.deleteFile(); auto* os = f.createOutputStream().release();
        if (os == nullptr) { setStatus (Stage::failed, "Can't write to " + dir.getFullPathName(), 0); return; }
        w[(size_t) k].reset (wav.createWriterFor (os, s->sr, 2, 24, {}, 0)); ++count; }
    Renderer r; r.prepare (s->sr); r.setPlan (p, a.get());
    StemEq ueq; ueq.prepare (s->sr);
    std::array<UserEq, kStems> eqs; { const juce::ScopedLock l (reqLock); eqs = wantExportEq; }
    for (int k = 0; k < kStems; ++k) ueq.set (k, reb ? eqs[(size_t) k] : UserEq());
    const int chunk = 8192; std::array<std::vector<float>, kStems> buf; for (auto& v : buf) v.resize ((size_t) (2 * chunk));
    juce::AudioBuffer<float> outB (2, chunk);
    for (long pos = 0; pos < s->n; pos += chunk)
    {
        if (cancel.load()) { cancel.store (false); setStatus (back, "Export stopped.", 0); return; }
        const int m = (int) std::min ((long) chunk, s->n - pos);
        r.shape (*s, pos, m, { buf[0].data(), buf[1].data(), buf[2].data(), buf[3].data() });
        for (int k = 0; k < kStems; ++k) ueq.process (k, buf[(size_t) k].data(), buf[(size_t) k].data() + 1, m, 2);
        for (int k = 0; k <= kStems; ++k)
        {   if (! w[(size_t) k]) continue;
            for (int i = 0; i < m; ++i) for (int c = 0; c < 2; ++c)
            {   double v;
                if (k < kStems) v = stemGainAt (p, k, (long) (pos + i), s->sr) * buf[(size_t) k][(size_t) (2 * i + c)];
                else { v = s->mix[(size_t) (2 * (pos + i) + c)]; for (int j = 0; j < kStems; ++j) v += stemGainAt (p, j, (long) (pos + i), s->sr) * buf[(size_t) j][(size_t) (2 * i + c)] - s->stem[(size_t) j][(size_t) (2 * (pos + i) + c)]; }
                outB.setSample (c, i, (float) v); }
            w[(size_t) k]->writeFromAudioSampleBuffer (outB, 0, m); }
        setStatus (Stage::ready, "Exporting " + juce::String (count) + " files", (float) pos / (float) s->n);
    }
    for (auto& x : w) x.reset();
    setStatus (back, "Exported " + juce::String (count) + " files to " + dir.getFileName() + ".", 1);
}

// ---------------------------------------------------------------- project state
juce::ValueTree Session::saveState() const
{
    juce::ValueTree t ("SESSION");
    t.setProperty ("cache", cacheId, nullptr); t.setProperty ("name", songName, nullptr);
    long long start; { const juce::SpinLock::ScopedLockType l (const_cast<juce::SpinLock&> (songLock)); start = songStart; }
    t.setProperty ("start", juce::String (start), nullptr); t.setProperty ("rate", songRate, nullptr);
    const juce::ScopedLock l (const_cast<juce::CriticalSection&> (reqLock));
    t.setProperty ("hasRef", hasRef, nullptr); t.setProperty ("refName", refName, nullptr);
    juce::String r; for (int k = 0; k < kStems; ++k) r << juce::String (refBalance.rel[k], 4) << " ";
    for (int k = 0; k < kStems; ++k) for (int b = 0; b < kEqBands; ++b) r << juce::String (refEq[(size_t) k][(size_t) b], 3) << " ";
    t.setProperty ("ref", r.trim(), nullptr);
    if (byHand)
    {   juce::String a; for (long f : userStarts) a << juce::String ((juce::int64) f) << " ";
        juce::String c; for (const auto& cp : userCopies) { c << (cp.set ? 1 : 0); for (double g : cp.gainDb) c << " " << juce::String (g, 4); c << " " << juce::String (cp.levelDb, 4);
                                                             for (double tr : cp.trimDb) c << " " << juce::String (tr, 3);
                                                             c << " " << juce::String (cp.amount, 4) << " " << juce::String (cp.rangeDb, 2) << ";"; }
        t.setProperty ("secs", a.trim(), nullptr); t.setProperty ("secCopies", c, nullptr); t.setProperty ("byHand", true, nullptr); }
    return t;
}
void Session::restoreState (const juce::ValueTree& t)
{
    if (! t.isValid()) return;
    const juce::String id = t["cache"].toString();
    songName = t["name"].toString(); songRate = (double) t["rate"];
    const juce::String st = t["start"].toString();
    { const juce::SpinLock::ScopedLockType l (songLock); songStart = playerOn.load() ? 0 : st.isEmpty() ? LLONG_MIN : st.getLargeIntValue(); }
    {   const juce::ScopedLock l (reqLock);
        hasRef = (bool) t["hasRef"]; refName = t["refName"].toString();
        juce::StringArray v; v.addTokens (t["ref"].toString(), " ", {});
        if (v.size() >= kStems * (1 + kEqBands))
        {   int i = 0; for (int k = 0; k < kStems; ++k) refBalance.rel[k] = v[i++].getDoubleValue();
            for (int k = 0; k < kStems; ++k) for (int b = 0; b < kEqBands; ++b) refEq[(size_t) k][(size_t) b] = v[i++].getDoubleValue(); }
        else hasRef = false;
        byHand = (bool) t["byHand"]; userStarts.clear(); userCopies.clear();
        if (byHand)
        {   juce::StringArray a; a.addTokens (t["secs"].toString(), " ", {}); for (auto& f : a) if (f.isNotEmpty()) userStarts.push_back ((long) f.getLargeIntValue());
            juce::StringArray cs; cs.addTokens (t["secCopies"].toString(), ";", {});
            for (auto& c : cs) { juce::StringArray v; v.addTokens (c.trim(), " ", {}); if (v.size() < kStems + 2) continue;
                Settings::Copy cp; cp.set = v[0].getIntValue() != 0; for (int k = 0; k < kStems; ++k) cp.gainDb[(size_t) k] = v[1 + k].getDoubleValue(); cp.levelDb = v[1 + kStems].getDoubleValue();
                if (v.size() >= 2 * kStems + 2) for (int k = 0; k < kStems; ++k) cp.trimDb[(size_t) k] = v[2 + kStems + k].getDoubleValue();
                if (v.size() >= 2 * kStems + 4) { cp.amount = v[2 + 2 * kStems].getDoubleValue(); cp.rangeDb = v[3 + 2 * kStems].getDoubleValue(); }
                userCopies.push_back (cp); }
            userCopies.resize (userStarts.size() + 1); }
        if (id.isNotEmpty()) { wantRestore = true; restoreId = id; } }
    { const juce::ScopedLock l (viewLock); shown.hasRef = hasRef; shown.refName = refName; }
    notify();
}
}
