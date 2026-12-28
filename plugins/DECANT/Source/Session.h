#pragma once
// Everything DECANT knows about the song on its track: the captured or loaded audio, its stems, what they are like,
// the plan, and the background work (separating, aligning, deciding, saving, exporting). The audio thread only ever
// try-locks the song: while a new one is swapped in, a block passes through untouched.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "DecantDSP.h"
#include "Separator.h"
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
};

struct View                                                        // a copy for the editor
{
    Stage stage = Stage::empty;
    float progress = 0;
    juce::String status, songName, refName, modelName, modelKind, modelDetail;
    bool hasSong = false, hasRef = false, haveModel = false, planning = false;
    double songSeconds = 0, songRate = 0, songBpm = 0, hostBpm = 0;   // the song's own tempo, the DAW's (0: unknown)
    Balance now, target;
    Plan plan;
    std::array<int, kStems> home {};
    std::vector<float> overview;
    std::array<std::vector<float>, kStems> act;                    // each stem's activity, ~600 points
    std::array<std::array<float, kHomeBands>, kStems> bandDb {};   // each stem's level in the home bands, dB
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
    float playheadSeconds() const { return playhead.load(); }
    bool inSync() const { return synced.load(); }
    double hostBpm() const { return hostTempo.load(); }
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
    void exportStems (const juce::File& folder, bool rebalanced, std::array<bool, kStems> which, bool fullMix);
    void cancelWork();
    void settingsChanged (const Settings& s, bool useReference);  // re-plan in the background
    View view() const;
    // for tests and pictures: use stems that are already separated (no model needed), or a reference's numbers
    void adoptSong (std::shared_ptr<Song> s, long long start, const juce::String& name);
    void adoptReference (const Balance& b, const std::array<std::array<double, kEqBands>, kStems>& eq, const juce::String& name);
    bool busy() const;

    // ---- saved with the project
    juce::ValueTree saveState() const;
    void restoreState (const juce::ValueTree& t);

    static juce::File modelFile();                                  // the model chosen on this computer (shared by every instance)
    static juce::File cacheFolder();

private:
    void run() override;
    void setStatus (Stage st, const juce::String& s, float prog = -1);
    bool separate (std::shared_ptr<Song>& song, const juce::String& what);
    bool readFile (const juce::File& f, Song& into, double rate, juce::String& err);
    void finishSong (std::shared_ptr<Song> song, const juce::String& name, bool save);
    void replan();
    void align();
    bool writeCache (const Song& s, const juce::String& id);
    bool readCache (const juce::String& id, Song& s);
    void doExport();

    // the song the audio thread plays against (under songLock)
    juce::SpinLock songLock;
    std::shared_ptr<Song> song;                                    // stems at the host rate
    std::shared_ptr<Analysis> analysis;
    Plan plan; std::atomic<bool> planFresh { false };
    long long songStart = 0;                                       // host timeline sample where the song's frame 0 plays

    // audio thread state
    Renderer renderer; Plan livePlan; std::array<double, kStems> liveGain { 1, 1, 1, 1 };
    std::array<std::vector<float>, kStems> shapeBuf;
    double rate = 48000; int maxBlockSize = 512;
    long long expectNext = -1, ownClock = 0;
    float syncErr = 0; int badBlocks = 0; float fade = 0;
    std::atomic<float> playhead { 0 }; std::atomic<bool> synced { false }; std::atomic<double> hostTempo { 0 };

    // capture (audio thread writes, worker reads once finished)
    juce::SpinLock capLock; std::vector<float> capBuf; std::atomic<long> capFrames { 0 }; std::atomic<bool> capArmed { false }, capRunning { false }, capDone { false };
    long long capStart = -1, capNext = -1;
    // alignment of a loaded song: the last seconds of input with their host position
    std::vector<float> alignRing; std::atomic<long> alignFill { 0 }; long long alignStartPos = 0; std::atomic<bool> alignWanted { false }, alignReady { false };

    // background work requests
    std::atomic<bool> cancel { false };
    juce::CriticalSection reqLock;
    juce::File wantSong, wantRef, wantExportDir; bool wantExport = false, wantExportRebalanced = true, wantExportMix = false;
    std::array<bool, kStems> wantExportStems { true, true, true, true };
    bool wantClearRef = false, wantRestore = false; juce::String restoreId;
    Settings settings; bool useRef = false; bool planDirty = false; juce::uint32 planAt = 0;

    // reference
    bool hasRef = false; Balance refBalance; std::array<std::array<double, kEqBands>, kStems> refEq {}; juce::String refName;

    // what the editor sees
    mutable juce::CriticalSection viewLock;
    View shown;
    juce::String songName, cacheId;
    double songRate = 0;
    juce::AudioFormatManager formats;
    JUCE_DECLARE_NON_COPYABLE (Session)
};
}
