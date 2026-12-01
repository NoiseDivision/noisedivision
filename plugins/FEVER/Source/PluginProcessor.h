#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "FeverDSP.h"
#include "PresetManager.h"
#include <atomic>

// FEVER: analog saturation. See FeverDSP.h for the sound.
class FeverProcessor : public juce::AudioProcessor
{
public:
    FeverProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "FEVER"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    fv::Settings currentSettings() const;

    // A / B: two settings to compare. The one not in use is kept in the state.
    int abSlot() const { return (int) apvts.state.getProperty ("abSlot", 0); }
    void toggleAB();
    void copyToOther();      // the other slot becomes the same as this one

    juce::AudioProcessorValueTreeState apvts;
    PresetManager presets { apvts };

    // for the editor: linear peaks since it last read them
    std::atomic<float> inPeak { 0.0f }, outPeak { 0.0f };
    float takeDrivePeak() { return engine.drivePeak.exchange (0.0f); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::ValueTree snapshot() const;
    void restore (const juce::ValueTree&);
    fv::Engine engine;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FeverProcessor)
};
