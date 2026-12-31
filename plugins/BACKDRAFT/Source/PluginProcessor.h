#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "KeyFinder.h"
#include <atomic>
#include <memory>

// BACKDRAFT: an instrument. Drop a short sample in; the engine makes a riser (or a downlifter, or a drone) from it in the
// background, as long as the song's tempo says, and any MIDI note plays it. It can also be dragged out as a WAV.
class BackdraftProcessor : public juce::AudioProcessor, private juce::AudioProcessorValueTreeState::Listener
{
public:
    BackdraftProcessor();
    ~BackdraftProcessor() override;
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "BACKDRAFT"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 15.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- the sample (message thread). It is kept inside the project, so nothing goes missing.
    struct Sample { bd::Stereo audio; double rate = 44100; juce::String name; };
    bool loadSample (const juce::File&);
    std::shared_ptr<const Sample> sample() const { const juce::ScopedLock l (lock); return source; }

    // ---- the sample's key: picked by hand, or written in the file's name, or heard in the part that is used. As it plays: TUNE moves it along.
    struct KeyNow { int root = -1, mode = -1; enum From { Heard, Named, Picked } from = Heard; };
    KeyNow keyNow() const;
    void pickKey (int root, int mode);                             // as it plays (root -1: listen again)
    static bd::Key keyInName (const juce::String&);
    static juce::String keyText (int root, int mode);
    float impactHz() const;                                        // PITCH, or the key's note nearest to it

    // ---- what the engine made
    std::shared_ptr<const bd::Result> latest() const { const juce::ScopedLock l (lock); return result; }
    int renderCount() const { return renders.load(); }
    bool rendering() const { return dirty.load() || busy.load(); }
    void renderNow() { doRender(); }                               // blocking (tests)
    bool exportWav (const juce::File&) const;
    juce::String outName() const;                                  // "dun riser 2 bars 128bpm"
    void preview() { previewWanted.store (true); }
    void stop() { stopWanted.store (true); }
    float playing() const { return playPos.load(); }               // samples into the sound (-1: not playing)
    double tempo() const;                                          // the DAW's, or the one set here
    bool hostTempoKnown() const { return hostBpm.load() > 0; }

    // ---- ANOTHER: a new variation (sample, length, type and what happens at the drop stay); BACK: the one before
    void another();
    void back();
    bool canGoBack() const { return ! history.empty(); }

    juce::AudioProcessorValueTreeState apvts;
    juce::AudioFormatManager formats;
    float param (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); }
    void setParam (const juce::String& id, float v);
    // the dots added to a lane's line, beside its start and end (message thread; kept in the project). lane + kLanes: the line after the drop, its dots in beats
    std::vector<bd::Dot> dots (int lane) const { const juce::ScopedLock l (lock); return extra[(size_t) lane]; }
    void setDots (int lane, std::vector<bd::Dot>);
    static juce::String laneId (int lane, char which) { return "l" + juce::String (lane) + juce::String::charToString (which); }   // which: a (start), b (drop), c (bend); after the drop: d (start), e (end), f (bend)
    static juce::String fxId (int k, const char* what) { return "fx" + juce::String (k) + what; }   // what: on, rate, depth, feed, mix, build
    bd::Params settings() const;
    static const double kBars[6];
    static const double kEcho[7];

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    void parameterChanged (const juce::String&, float) override { requestRender(); }
    void listen(); bd::Key heard, picked; std::shared_ptr<const Sample> heardIn; float heardA = -1, heardB = -1;
    void requestRender(); void fallAway (juce::Random&);
    void doRender();
    void tidy();
    class Renderer;
    std::unique_ptr<Renderer> renderer;
    std::atomic<bool> dirty { false }, busy { false };
    std::atomic<double> lastRequest { 0 }, hostRate { 48000 }, hostBpm { 0 }, madeAtBpm { 0 };
    std::atomic<int> renders { 0 };
    mutable juce::CriticalSection lock;
    std::shared_ptr<const Sample> source;
    std::shared_ptr<const bd::Result> result;
    using Extra = std::array<std::vector<bd::Dot>, 2 * bd::kLanes>; Extra extra;
    struct Before { std::vector<std::pair<juce::String, float>> values; Extra extra; };
    std::vector<Before> history;

    // the audio side: a finished sound swapped in without waiting; the renderer thread frees the old ones
    using Sound = std::shared_ptr<const bd::Result>;
    juce::SpinLock soundLock; Sound pending; std::vector<Sound> keep;
    struct Voice { const bd::Result* s = nullptr; double pos = 0; float gain = 0, env = 0; bool on = false, ending = false; int note = -1; };
    std::array<Voice, 4> voices; const bd::Result* current = nullptr;
    std::atomic<const bd::Result*> inUse[5] {};
    void start (int note, float vel); void endAll();
    std::atomic<bool> previewWanted { false }, stopWanted { false }; std::atomic<float> playPos { -1 };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BackdraftProcessor)
};
