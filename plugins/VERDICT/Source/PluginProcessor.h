// VERDICT: the plugin around the analysis (VerdictAnalysis.h) and the cutting engine (VerdictDSP.h).
//
// Three threads:
//   audio      runs the cuts and the balance stage; while "hear the song" is on and the song plays, hands the sound and its song position on
//   analysis   takes that sound (or a bounced file), keeps the spectra, and when asked gives the verdict (the exhibits)
//   message    the window; decides from the exhibits, the confidence line and the user's own choices which cuts are made
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "HostSafety.h"
#include "VerdictAnalysis.h"
#include "VerdictDSP.h"
#include "VerdictTone.h"

struct Item                                   // one exhibit, with what the user decided about it
{
    verdict::Exhibit e;
    int choice = 0;                           // 0 the plugin decides (by the line), 1 cut, 2 leave alone
    int mode = -1;                            // -1 the plugin's own (see modeOf), 0 when it rings, 1 tail only, 2 steady (in its parts of the song)
    bool follow = false;
    float depth = -1;                         // -1 the verdict's own depth; else the user's (dB taken away at most, set when CUT is ON)
};

struct ToneItem                               // one verdict on the song's tone (the balance stage), with what the user decided about it
{
    verdict::ToneFind f;
    int choice = 0;                           // 0 the plugin decides (by the line), 1 make the move, 2 leave it
};

class VerdictProcessor : public juce::AudioProcessor, private juce::Thread, private juce::Timer
{
public:
    VerdictProcessor();
    ~VerdictProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "VERDICT"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts; juce::UndoManager undo;
    static juce::StringArray trackTypes() { return { "FULL MIX", "VOCAL", "BASS", "GUITAR", "KEYS", "DRUM BUS", "SNARE", "TOMS", "OVERHEADS" }; }
    float param (const char* id) const { return apvts.getRawParameterValue (id)->load(); }
    void setParam (const char* id, float v) { if (auto* p = apvts.getParameter (id)) { p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (v)); p->endChangeGesture(); } }

    // --- the exhibits (message thread)
    std::vector<Item> items() const { const juce::ScopedLock l (itemLock); return list; }
    void setChoice (int i, int choice); void setMode (int i, int mode); void setFollow (int i, bool on); void setDepth (int i, float db);
    float depthOf (const Item&) const;                                // the depth the cut uses: the user's when set, else the verdict's
    static float maxDepth (const Item&);
    bool isCut (const Item&) const;                                   // by the line, or by the user's own choice
    // the plugin's own choice: tail only for a ring after hits; a steady cut for a thin tone that stays (a detector would hardly see it,
    // and a cut that does not move adds nothing of its own); else only while it rings. All of them only in the exhibit's parts of the song.
    int modeOf (const Item& it) const { return it.mode >= 0 ? it.mode : (it.e.kind == 1 ? 1 : (it.e.high && it.e.kind == 0 ? 2 : 0)); }
    int numItems() const { const juce::ScopedLock l (itemLock); return (int) list.size(); }

    // --- the verdicts on the tone (what the balance stage acts on)
    std::vector<ToneItem> toneItems() const { const juce::ScopedLock l (itemLock); return tone; }
    void setToneChoice (int i, int choice);
    bool isMade (const ToneItem&) const;                              // a move, and above the line (or the user's own choice)
    bool toneCurve (std::array<float, verdict::kToneBands>& c) const { const juce::ScopedLock l (itemLock); c = curve; return hasCurve; }

    // --- hearing the song, or a bounce of it
    void startHearing(); void stopHearing(); bool isHearing() const { return hearing.load(); }
    void analyseFile (const juce::File&); bool isReadingFile() const { return fileBusy.load(); }
    float fileProgress() const { return progress.load(); }
    double secondsHeard() const { return heardSeconds.load(); }      // how much of the song the map rests on
    double songLength() const { return songSeconds.load(); }
    juce::String sourceNote() const { const juce::ScopedLock l (itemLock); return note; }
    int verdictCount() const { return version.load(); }

    // --- for the window
    verdict::Cutter cutter;
    double positionNow() const { return posNow.load(); } bool songRuns() const { return playing.load(); }
    static constexpr int kScope = 4096; float scopeIn[kScope] = {}, scopeOut[kScope] = {}; std::atomic<int> scopePos { 0 };
    double rate() const { return sr; }
    bool darkLook() const { return dark; } void setDarkLook (bool);
    void swapAB(); bool onB() const { return isB; }
    int backlog() const { return sampleFifo.getNumReady(); }           // (tests) sound still on its way to the analysis
    void processPiece (float* L, float* R, int n, bool play, double pos);      // (the audio thread) one piece of a block, at most half the reserve
    void pushCutsNow();                                                // (tests) decide the cuts at once, not at the next timer tick

private:
    void run() override; void timerCallback() override;
    void takeVerdict(); verdict::Settings settingsNow() const; void rebuildCuts();
    juce::ValueTree itemsToTree() const; void itemsFromTree (const juce::ValueTree&);

    double sr = 48000; bool dark = false, isB = false; std::unique_ptr<juce::XmlElement> other;
    // audio -> analysis
    struct Head { double pos; int n; };
    juce::AbstractFifo sampleFifo { 1 << 17 }, headFifo { 4096 }; std::vector<float> samples, samplesR; std::vector<Head> heads; std::vector<float> monoScratch;
    std::atomic<bool> hearing { false }, playing { false }, fileBusy { false }, wantVerdict { false }, wantClear { false }, rateChanged { true }, sayHeard { false };
    std::atomic<double> posNow { 0 }, heardSeconds { 0 }, songSeconds { 0 }, hostRate { 48000 }; std::atomic<float> progress { 0 }; std::atomic<int> version { 0 }, stoppedFor { 0 };
    verdict::Analyzer analyzer; verdict::PeakLog peaks; double anRate = 0, expectPos = -1; juce::File pendingFile; juce::CriticalSection fileLock;
    // the exhibits and the cuts
    juce::CriticalSection itemLock; std::vector<Item> list; std::vector<ToneItem> tone; std::array<float, verdict::kToneBands> curve {}; bool hasCurve = false; juce::String note; int seenVersion = -1; float seenLine = -1, seenTrack = -1;
    juce::SpinLock cutLock; verdict::CutSet pendingCuts; verdict::MoveSet pendingMoves; std::atomic<bool> cutsWaiting { false }; double pendingTrim = -1, pendingIn = 0, pendingOut = 0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VerdictProcessor)
};
