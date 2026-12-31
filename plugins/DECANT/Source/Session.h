#pragma once
// Everything DECANT knows about the song on its track: the captured or loaded audio, its stems, what they are like,
// the plan, and the background work (separating, aligning, deciding, saving, exporting). The audio thread only ever
// try-locks the song: while a new one is swapped in, a block passes through untouched.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "DecantDSP.h"
#include "Separator.h"
#include "Live.h"
#include <deque>
#include <climits>
#include <atomic>
#include <memory>

namespace dc
{
enum class Stage { empty, capturing, separating, ready, failed };

struct Controls                                                    // what the audio thread needs from the parameters
{
    bool compare = false;                                          // B: the song as it came in
    bool delta = false;                                            // only the change
    std::array<bool, kStems> solo {}, mute {};
    std::array<UserEq, kStems> eq {};                              // the user's own EQ per stem
    std::array<float, kStems> liveGainDb {};                       // LIVE: each stem's own gain, set by hand (heard at once)
    bool offline = false;                                          // the host renders faster than real time (a bounce)
    int deltaStem = -1;                                            // LIVE: only the change made to this stem
    bool peakGuard = true;                                         // turns the output down if the peaks would rise above the song's own
};

struct View                                                        // a copy for the editor
{
    Stage stage = Stage::empty;
    float progress = 0;
    juce::String status, songName, refName, modelName, modelKind, modelDetail;
    bool hasSong = false, hasRef = false, haveModel = false, planning = false;
    // the models DECANT found on this computer (it looks by itself: its Models folder, Downloads, Desktop, Documents, Music)
    bool haveFour = false, haveFine = false, haveLiveFiles = false, lookingForModels = false; int modelPick = 0;   // 0 4-source, 2 fine-tuned
    double songSeconds = 0, songRate = 0, songBpm = 0, hostBpm = 0;   // the song's own tempo, the DAW's (0: unknown)
    Balance now, target;
    Plan plan;
    std::array<int, kStems> home {};
    std::vector<float> overview;
    std::array<std::vector<float>, kStems> act;                    // each stem's activity, ~600 points
    std::array<std::array<float, kHomeBands>, kStems> bandDb {};   // each stem's level in the home bands, dB
    // LIVE
    bool live = false, haveLiveModel = false, liveLoading = false, liveSettled = false;
    juce::String liveModelDetail;
    double liveDelay = 0; float liveLoad = 0; long liveMisses = 0;  // seconds; share of one core; blocks passed through
    Balance liveNow; std::array<double, kStems> liveGainDb {};     // the balance heard over the last 20 s, and the gains now
};

class Session : private juce::Thread
{
public:
    Session();
    ~Session() override;

    // ---- audio thread
    void prepare (double sampleRate, int maxBlock);
    // stemOut: where each stem goes on its own (L, R per stem; nullptr: not wanted), already cleared by the caller
    void process (juce::AudioBuffer<float>& buffer, int channels, juce::AudioPlayHead* head, const Controls& c, const std::array<float*, 2 * kStems>& stemOut = {});
    float matchDb() const { return matchGain.load(); }              // what the peak guard is doing now (0 or below)
    int liveStems() const { return liveSource.load(); }            // LIVE: 1 the decanted song's own stems are playing, 0 the live model's
    float playheadSeconds() const { return playhead.load(); }
    bool inSync() const { return synced.load(); }
    int syncTrouble() const { return syncProblem.load(); }         // lined up but stepping aside: 1 the level is far off, 2 it plays differently
    float syncLevelDb() const { return syncLevel.load(); }         // how much louder (+) or quieter the track plays the song
    double hostBpm() const { return hostTempo.load(); }
    // ---- the standalone app's own player (there is no DAW to play the song): the song goes in where the input would, on its
    // own timeline from 0, so everything after it works as in a DAW. While capturing, or with no song, the input is heard instead.
    void usePlayer (bool on) { playerOn.store (on); }               // (once, before the audio starts)
    bool hasPlayer() const { return playerOn.load(); }
    void play (bool on) { playWant.store (on); }
    bool playing() const { return playWant.load(); }
    void seek (double seconds) { seekTo.store ((long long) std::llround (juce::jmax (0.0, seconds) * rate)); }
    double capturedSeconds() const { return (double) capFrames.load() / rate; }
    bool capturing() const { return capArmed.load(); }

    // ---- message thread
    void armCapture();
    void stopCapture();
    void loadSong (const juce::File& f);
    void loadReference (const juce::File& f);
    void clearReference();
    void setModel (const juce::File& f);
    void describeModel (const juce::File& f);
    void exportStems (const juce::File& folder, bool rebalanced, std::array<bool, kStems> which, bool fullMix, const std::array<UserEq, kStems>& eq = {});
    void cancelWork();
    void settingsChanged (const Settings& s, bool useReference);  // re-plan in the background
    View view() const;
    // for tests and pictures: use stems that are already separated (no model needed), or a reference's numbers
    void adoptSong (std::shared_ptr<Song> s, long long start, const juce::String& name, bool save = false);
    void adoptReference (const Balance& b, const std::array<std::array<double, kEqBands>, kStems>& eq, const juce::String& name);
    bool busy() const;

    // ---- saved with the project
    juce::ValueTree saveState() const;
    void restoreState (const juce::ValueTree& t);

    // ---- LIVE: separated and balanced as it plays, with a lighter model and a fixed delay (message thread)
    void resync();                                                  // find where the song plays again (message thread)
    // BY SECTION by hand (message thread): the lines (song frames after 0) and the copies, one per section; auto: DECANT's own again
    void setSections (const std::vector<long>& starts, const std::vector<Settings::Copy>& copies);
    void autoSections();
    bool sectionsByHand() const { const juce::ScopedLock l (const_cast<juce::CriticalSection&> (reqLock)); return byHand; }
    std::vector<Settings::Copy> sectionCopies() const { const juce::ScopedLock l (const_cast<juce::CriticalSection&> (reqLock)); return userCopies; }
    long long lineUp() const { const juce::SpinLock::ScopedLockType l (const_cast<juce::SpinLock&> (songLock)); return songStart; }   // where the song's start sits on the timeline
    void setLive (bool on);
    long liveLatency() const { return liveLat.load(); }             // samples (0: LIVE is off or has no model)
    void setLiveModel (const juce::File& anyOfTheFour);
    void adoptLiveModel (std::shared_ptr<live::Model> m);           // for tests
    static juce::File liveModelFile();
    static std::array<juce::File, kStems> liveModelFiles (const juce::File& anyOfTheFour);   // the four, found beside it

    // the EQ page's spectrum: one stem as heard (after its gain and EQ), the last samples played; and its average over the song
    void watchStem (int k) { scopeStem.store (k); }                 // -1: none
    double sampleRate() const { return rate; }
    long long readScope (float* out, int n) const;                  // the last n samples (mono); returns how many were ever written
    long long readScopeIn (float* out, int n) const;                // LIVE: the same moments of the song as it came in (mono)
    std::vector<float> songSpectrum (int k, int order = 12) const;  // power per bin, while the stem plays (empty: no song)

    static juce::File modelFile();                                  // the model chosen on this computer (shared by every instance)
    // finding the models by themselves
    struct Found { juce::File four, fine, live; };                  // fine: one of its four files; live: one of its four
    static juce::File modelsFolder();                               // DECANT's own: <app data>/Noise Division/DECANT/Models
    static juce::Array<juce::File> vst3Folders();                   // where plug-ins are installed: the whole unzipped download can lie anywhere in there
    static juce::File installFolder();                              // the one to put it in (DECANT's Models folder if there is none)
    static Found findModels();
    static double secondsPerSongSecond (int kind);                  // decanting time per second of song (0 4-SOURCE, 2 FINE-TUNED)                                      // looks through the usual places (a second or two at most)
    void lookForModels();                                           // in the background, then uses what it found
    void pickModel (int kind);                                      // 0: 4-SOURCE, 2: FINE-TUNED (if found)
    static juce::File cacheFolder();

private:
    void run() override;
    void setStatus (Stage st, const juce::String& s, float prog = -1);
    bool separate (std::shared_ptr<Song>& song, const juce::String& what);
    bool readFile (const juce::File& f, Song& into, double rate, juce::String& err);
    void finishSong (std::shared_ptr<Song> song, const juce::String& name, bool save);
    void replan();
    void align();
    void processInner (juce::AudioBuffer<float>& buffer, int channels, juce::AudioPlayHead* head, const Controls& c, const std::array<float*, 2 * kStems>& stemOut);
    PeakGuard loud; bool liveRan = false; std::vector<float> matchRef[2], matchG; std::atomic<float> matchGain { 0.0f }; std::atomic<int> liveSource { 0 };
    void restartAlign();
    void newSongForPlayer() { playWant.store (false); seekTo.store (0); }
    std::atomic<bool> playerOn { false }, playWant { false }; std::atomic<long long> seekTo { -1 };
    long long playPos = 0; float playGain = 0;                      // audio thread: where the player is, and its fade (10 ms at every start, stop and jump)
    bool byHand = false; std::vector<long> userStarts; std::vector<Settings::Copy> userCopies;   // (under reqLock)
    bool writeCache (const Song& s, const juce::String& id);
    bool readCache (const juce::String& id, Song& s);
    void doExport();
    void startLive();                                              // with liveLock held
    void liveMeasure (const float* stems, int n);                  // the live worker's thread
    bool processLive (float* L, float* R, int n, const Controls& c, const std::array<float*, 2 * kStems>& stemOut, long long t, bool playing);
    long long accNext = LLONG_MIN; long accRun = 0; bool accFresh = true; double accGain = 1.0; float accFade = 0.0f;   // LIVE on a decanted song

    // the song the audio thread plays against (under songLock)
    juce::SpinLock songLock;
    std::shared_ptr<Song> song;                                    // stems at the host rate
    std::shared_ptr<Analysis> analysis;
    Plan plan; std::atomic<bool> planFresh { false };
    long long songStart = 0;                                       // host timeline sample where the song's frame 0 plays

    // audio thread state
    Renderer renderer; StemEq userEq; Plan livePlan; std::array<double, kStems> liveGain { 1, 1, 1, 1 };
    std::array<std::vector<float>, kStems> shapeBuf;
    double rate = 48000; int maxBlockSize = 512;
    long long expectNext = -1, ownClock = 0;
    float syncErr = 0; int badBlocks = 0; float fade = 0;
    std::atomic<float> playhead { 0 }; std::atomic<bool> synced { false }; std::atomic<double> hostTempo { 0 };

    // capture (audio thread writes, worker reads once finished)
    juce::SpinLock capLock; std::vector<float> capBuf; std::atomic<long> capFrames { 0 }; std::atomic<bool> capArmed { false }, capRunning { false }, capDone { false };
    long long capStart = -1, capNext = -1;
    // alignment of a loaded song: the last seconds of input with their host position
    std::vector<float> alignRing; std::atomic<long> alignFill { 0 }, alignLen { 0 }; long long avoidStart = LLONG_MIN; long long alignStartPos = 0; std::atomic<bool> alignWanted { false }, alignReady { false }, alignRestart { false };
    double syncGain = 1.0; bool syncFresh = true; long goodRun = 1L << 40; std::atomic<int> syncProblem { 0 }; std::atomic<float> syncLevel { 0.0f };

    // background work requests
    std::atomic<bool> cancel { false };
    juce::CriticalSection reqLock;
    juce::File wantSong, wantRef, wantExportDir; bool wantExport = false, wantExportRebalanced = true, wantExportMix = false;
    std::array<bool, kStems> wantExportStems { true, true, true, true }; std::array<UserEq, kStems> wantExportEq {};
    bool wantClearRef = false, wantRestore = false; juce::String restoreId;
    Settings settings; bool useRef = false; bool planDirty = false; juce::uint32 planAt = 0;

    // reference
    bool hasRef = false; Balance refBalance; std::array<std::array<double, kEqBands>, kStems> refEq {}; juce::String refName;

    // LIVE
    juce::SpinLock liveLock; live::Runner runner; std::shared_ptr<live::Model> liveModel;
    std::atomic<bool> liveWanted { false }; std::atomic<long> liveLat { 0 }; bool prepared = false;
    std::array<std::vector<float>, 2 * kStems> liveBuf; std::array<std::vector<float>, kStems> liveDry; std::array<double, kStems> liveG { 1, 1, 1, 1 }, liveM { 1, 1, 1, 1 };
    std::array<std::atomic<float>, kStems> liveTargetDb;
    juce::File wantLiveModel; bool wantFind = false; void useFound (const Found& f);
    Measure liveMeas; std::deque<std::array<double, 25>> liveWin; std::vector<float> liveMix; std::array<std::vector<float>, kStems> liveSt;
    Settings liveSettings; bool liveUseRef = false; Balance liveRef;

    static constexpr int kScope = 16384;
    std::atomic<int> scopeStem { -1 }; std::vector<float> scope = std::vector<float> (kScope, 0.0f), scopeIn = std::vector<float> (kScope, 0.0f); std::atomic<long long> scopeW { 0 };

    // what the editor sees
    mutable juce::CriticalSection viewLock;
    View shown;
    juce::String songName, cacheId;
    double songRate = 0;
    juce::AudioFormatManager formats;
    JUCE_DECLARE_NON_COPYABLE (Session)
};
}
