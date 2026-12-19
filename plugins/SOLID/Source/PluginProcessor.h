#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "HostSafety.h"
#include "SolidDSP.h"
#include "PresetManager.h"
#include <atomic>

// SOLID: a bus compressor in the console tradition, with modern helpers. See SolidDSP.h for the sound.
class SolidProcessor : public juce::AudioProcessor
{
public:
    SolidProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;   // bypassed by the host: the dry sound, at the reported latency
    nd::HostBypass hostBypass;
    nd::LatencyReporter latencyReport { *this };

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "SOLID"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.5; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    sd::Settings currentSettings() const;
    double sampleRateNow() const { return getSampleRate() > 0 ? getSampleRate() : 48000.0; }

    // A / B
    int abSlot() const { return (int) apvts.state.getProperty ("abSlot", 0); }
    void toggleAB();
    void copyToOther();

    // LEARN: press to start listening, press again to set THRESHOLD for TARGET on the loudest part
    void learnToggle();
    bool isLearning() const { return engine.learning.load(); }
    std::atomic<bool> hasExtSc { false };            // the host feeds the sidechain input

    juce::UndoManager undo;
    juce::AudioProcessorValueTreeState apvts;
    PresetManager presets { apvts };
    sd::Engine engine;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::ValueTree snapshot() const;
    void restore (const juce::ValueTree&);
    bool wasPlaying = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SolidProcessor)
};
