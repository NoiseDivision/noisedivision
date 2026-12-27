#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "HostSafety.h"
#include "TareDSP.h"
#include "Presets.h"
#include "DiffMeter.h"

class TareProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    TareProcessor();
    ~TareProcessor() override;
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void reset() override { engine.reset(); }
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "TARE"; }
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

    juce::UndoManager undo;
    juce::AudioProcessorValueTreeState apvts;
    tare::Engine engine;

    float param (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); }
    void setParam (const juce::String& id, float v);          // in the parameter's own units
    void applyPreset (int index);
    int presetIndex() const { return preset.load(); }

    // TARE: weigh the loudest part and set TRIM
    void startTare();      // TRIM goes back to 0 first, so the track is weighed as it comes in (and can be weighed again at any time)
    void finishTare() { tareCmd.store (2); }
    bool isTaring() const { return taring.load(); }
    float taredSeconds() const { return 0.1f * (float) tareSteps.load(); }
    int tareNote() const { return note.load(); }               // 0 nothing to say, 1 set, 2 nothing was heard
    float lastTareDb() const { return lastMeasured.load(); }

    // listening aids: never saved, off again when the window closes
    std::atomic<int> monitor { 0 }; std::atomic<bool> dim { false }, hearLows { false };

    // FLIP CHECK (against the sidechain)
    std::atomic<bool> flipWanted { false }, flipValid { false }, flipFlip { false }, sidechainHeard { false };
    std::atomic<int> flipLag { 0 }; std::atomic<float> flipGainDb { 0.0f };
    void applyFlip();
    bool flipIsApplied() const;

    // MATCH PAIR
    float matchDb() const { return matchNow.load(); }
    bool matchLinked() const { return linked.load(); }
    std::atomic<float> chainPeak { 0.0f }; std::atomic<bool> chainOk { false };   // MATCH PAIR, on AFTER: how much the chain between the pair raised the peaks
    // DIFFERENCE, on AFTER: how much the chain changed the sound, at equal loudness (see DiffMeter.h)
    std::unique_ptr<tdiff::Meter> diff { std::make_unique<tdiff::Meter>() };
    std::atomic<bool> hearDiff { false };                      // listening aid: never saved

    // A | B
    void switchAB(); bool isB() const { return onB; }

    bool darkLook() const { return dark; }
    void setDarkLook (bool);
    float sampleRateNow() const { return (float) rate; }

private:
    void timerCallback() override;
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    void listenDiff (const tdiff::Ring&, uint64_t at, float* L, float* R, int n);
    struct DiffSearch : juce::Thread { TareProcessor& p; explicit DiffSearch (TareProcessor& o) : juce::Thread ("TARE difference"), p (o) {} void run() override; } diffSearch { *this };
    friend struct DiffSearch;
    static constexpr int kTaps = 32, kLook = 16; float taps[kTaps] {}; double diffTap = -1.0; int diffRole = -1, diffPair = -1;
    int delaySamplesSigned() const;

    struct Raw { std::atomic<float>* trim; std::atomic<float>* gain; std::atomic<float>* target; std::atomic<float>* meter; std::atomic<float>* polL; std::atomic<float>* polR; std::atomic<float>* swap; std::atomic<float>* mono;
                 std::atomic<float>* mute; std::atomic<float>* dc; std::atomic<float>* panMode; std::atomic<float>* pan; std::atomic<float>* width; std::atomic<float>* bassOn; std::atomic<float>* bassHz; std::atomic<float>* bassMode; std::atomic<float>* bassDepth;
                 std::atomic<float>* lowCut; std::atomic<float>* highCut; std::atomic<float>* delay; std::atomic<float>* role; std::atomic<float>* pair; std::atomic<float>* hold; std::atomic<float>* muteStop;
                 std::atomic<float>* bands; std::atomic<float>* bw[5]; std::atomic<float>* bxo[4]; std::atomic<float>* floor; } raw {};
    nd::HostBypass bypass; nd::LatencyReporter latency { *this };
    double rate = 48000; std::vector<float> scratch;
    std::atomic<int> tareCmd { 0 }, tareSteps { 0 }, note { 0 }, preset { 0 }; std::atomic<bool> taring { false }, tareDone { false }; float trimBefore = 0; int tareWait = 0;
    std::atomic<float> tareResult { -200.0f }, lastMeasured { -200.0f }, matchNow { 0.0f }; std::atomic<bool> linked { false };
    bool wasPlaying = false;
    // FLIP CHECK: the audio thread fills a block of both signals and hands it over when the last one has been looked at
    static constexpr int kFlipN = 16384; std::vector<float> capM, capS, snapM, snapS; int capPos = 0; std::atomic<bool> snapReady { false }; float scEnv = 0;
    juce::ValueTree stateA, stateB; bool onB = false, dark = false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TareProcessor)
};
