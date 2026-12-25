#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "HostSafety.h"
#include "StitchDSP.h"

class StitchProcessor : public juce::AudioProcessor
{
public:
    StitchProcessor();
    ~StitchProcessor() override = default;
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void reset() override { engine.reset(); }
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "STITCH"; }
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

    juce::AudioProcessorValueTreeState apvts;
    stc::Engine engine;
    float param (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); }
    void setParam (const juce::String& id, float v);          // in the parameter's own units
    stc::Settings settingsNow() const;
    int latencyNow() const { return engine.latencyFor (settingsNow()); }
    double sampleRateNow() const { return rate; }
    void resetCount() { engine.report.fixes = 0; engine.report.deepestDb = 0; }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    nd::HostBypass bypass; nd::LatencyReporter latency { *this };
    double rate = 48000;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StitchProcessor)
};
