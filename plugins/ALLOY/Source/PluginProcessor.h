#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "HostSafety.h"
#include "AlloyDSP.h"
#include "VerdictAnalysis.h"
#include "PresetManager.h"
#include <atomic>

// ALLOY: an analog-style EQ with digital powers. See AlloyDSP.h for the sound.
class AlloyProcessor : public juce::AudioProcessor, private juce::Timer, private juce::Thread
{
public:
    AlloyProcessor();
    ~AlloyProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;   // bypassed by the host: the dry sound, at the reported latency
    nd::HostBypass hostBypass;
    nd::LatencyReporter latencyReport { *this };

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "ALLOY"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.2; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    al::Settings currentSettings() const;
    double sampleRateNow() const { return getSampleRate() > 0 ? getSampleRate() : 48000.0; }

    // A / B: two settings to compare. The one not in use is kept in the state.
    int abSlot() const { return (int) apvts.state.getProperty ("abSlot", 0); }
    void toggleAB();
    void copyToOther();

    juce::UndoManager undo;
    juce::AudioProcessorValueTreeState apvts;
    PresetManager presets { apvts };
    al::Engine engine;

    void timerCallback() override;      // builds the linear-phase FIR when the LIN bands change
    void updateFirNow();                // the same, right away (tests)

    // FIND: VERDICT's resonance analysis on ALLOY's input. It listens while FIND is on (up to kFindSeconds of sound), judges
    // every few seconds, and keeps what it found until FIND is switched off. Each find has a confidence (0..1).
    static constexpr double kFindSeconds = 720.0;
    void setFinding (bool on);
    bool isFinding() const { return finding.load(); }
    std::vector<verdict::Exhibit> exhibits() const;
    int exhibitsVersion() const { return foundVersion.load(); }
    float secondsHeard() const { return heard.load(); }
    static verdict::Settings findSettings();
    void findNow();                     // (tests)
    int findBacklog() const { return fifo.getNumReady(); }   // (tests) sound still on its way to FIND

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::ValueTree snapshot() const;
    void restore (const juce::ValueTree&);
    juce::String firKey;
    bool prepared = false;
    void run() override;
    std::atomic<bool> finding { false }, restartFind { false };
    std::atomic<double> findRate { 48000.0 };
    std::atomic<int> foundVersion { 0 }; std::atomic<float> heard { 0 };
    juce::AbstractFifo fifo { 1 << 17 }; std::vector<float> fifoData;
    verdict::Analyzer analyzer; bool findReady = false;
    juce::CriticalSection foundLock, findBusy;
    std::vector<verdict::Exhibit> found;
    std::atomic<bool> guardPending { false }; std::atomic<float> pendingIn { 0 }, pendingOut { 0 }, pendingTrim { 1 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AlloyProcessor)
};
