#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "HostSafety.h"
#include "RecallDSP.h"
#include "ThrowMap.h"
#include "Presets.h"
#include <atomic>

// RECALL: a delay with eight machine characters that keeps out of the way (CLEAR) and can echo only the ends of phrases (THROW).
// The engine is in RecallDSP.h.
namespace recall
{
struct Division { const char* name; double beats; };
static const Division kDivisions[] = { { "1/32", 0.125 }, { "1/16T", 1.0 / 6.0 }, { "1/16", 0.25 }, { "1/8T", 1.0 / 3.0 }, { "1/16D", 0.375 }, { "1/8", 0.5 }, { "1/4T", 2.0 / 3.0 },
                                       { "1/8D", 0.75 }, { "1/4", 1.0 }, { "1/2T", 4.0 / 3.0 }, { "1/4D", 1.5 }, { "1/2", 2.0 }, { "1/2D", 3.0 }, { "1/1", 4.0 } };
static constexpr int kNumDivisions = (int) (sizeof (kDivisions) / sizeof (kDivisions[0]));
}

class RecallProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    RecallProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "RECALL"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 20.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    recall::Params currentParams (double bpm) const;

    // presets: the factory ones are built in; yours are small files in
    //   Windows: %APPDATA%\Noise Division\RECALL\Presets      macOS: ~/Library/Application Support/Noise Division/RECALL/Presets
    void applyPreset (int index);
    int presetIndex() const { return (int) apvts.state.getProperty ("preset", 0); }          // -1: one of yours
    juce::String presetName() const { return apvts.state.getProperty ("presetName", "DEFAULT").toString(); }
    static juce::File userPresetDir();
    static juce::StringArray userPresetNames();
    bool saveUserPreset (const juce::String& name);
    bool loadUserPreset (const juce::String& name);

    // A/B: two settings to switch between. The other one is kept with the project.
    int abSlot() const { return (int) apvts.state.getProperty ("abSlot", 0); }
    void toggleAB();
    void copyToOther();

    std::atomic<bool> listen { false };                    // DELTA: the echoes only. Never saved.
    // LEARN (THROW AUTO): press it, play the track through with the song, press it again or stop. From then on the plugin knows
    // where each phrase ends. The map is kept with the project. It holds times in the song, so it has to be learned again
    // when the track is moved or edited.
    void startLearn() { learnCmd.store (1); }
    void stopLearn()  { learnCmd.store (2); }
    void forgetLearn() { learnCmd.store (3); }
    void kill() { killCmd.store (true); }        // empties the delay at once
    bool isLearning() const { return learning.load(); }
    int learnedRuns() const { return learnRuns.load(); }                   // while learning: stretches of sound heard so far
    int mapThrows() const { return mapCount.load(); }                      // the phrase ends the map throws at the present GAP (0: no map)
    bool followingMap() const { return mapActive.load(); }                 // the map is driving the throws right now
    void applyLearnResult();                                               // sets GAP to what the learning found (called from a timer; public for the tests)

    std::atomic<bool> inspect { false };                   // INSPECT: the live delay stops and the captured sound is played repeat by repeat. Never saved.
    void setParam (const juce::String& id, float value);    // one whole gesture, in real units

    juce::UndoManager undo;
    juce::AudioProcessorValueTreeState apvts;
    recall::Engine engine;

    // for the display
    std::atomic<float> bpmNow { 120.0f }, timeNow { 0.375f }, gateNow { 0.0f }, clearNow { 0.0f }, inLevel { 0.0f };
    std::atomic<bool> hasKey { false };
    static constexpr int kScope = 4096;
    float scope[kScope] = {}; std::atomic<int> scopePos { 0 };      // the latest input, mono (read by the editor, a torn read only costs one frame of the drawing)

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void run (juce::AudioBuffer<float>&);
    juce::String settingsToText() const;                    // every preset parameter, in real units
    void textToSettings (const juce::String&);
    std::vector<float> tmpR, keyL, keyR, gateBuf, monoBuf;
    void timerCallback() override { applyLearnResult(); }
    void finishLearn();
    recall::ThrowMap map, work;                               // map: shared, behind mapLock. work: the audio thread's own while it learns
    recall::ThrowLearner learner;
    juce::SpinLock mapLock;
    std::atomic<int> learnCmd { 0 }, learnRuns { 0 }, mapCount { 0 };
    std::atomic<bool> learning { false }, mapActive { false }, gapPending { false };
    std::atomic<float> gapFound { 0.0f };
    bool learnHeard = false, learnDone = false, wasPlaying = false, wasKill = false;
    std::atomic<bool> killCmd { false }; std::atomic<float>* killRaw = nullptr;
    double rate = 48000.0;                                    // the rate given to prepareToPlay
    std::atomic<float>* repGain[6] = {}; std::atomic<float>* repPan[6] = {}; std::atomic<float>* repMute[6] = {};   // looked up once
    struct Raw { std::atomic<float> *style, *sync, *division, *time, *feedback, *wet, *dry, *send, *right, *age, *reverse, *mod, *eco, *clear, *thr, *hold, *pingpong, *freeze, *swing, *feel, *accent, *width, *lowcut, *highcut, *drive, *gap, *under, *ring, *cut, *level; } raw {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RecallProcessor)
};
