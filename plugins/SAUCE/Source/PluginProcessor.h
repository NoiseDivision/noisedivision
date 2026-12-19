#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "HostSafety.h"
#include "SauceDSP.h"
#include "SauceAlign.h"
#include "PresetManager.h"
#include <atomic>

// SAUCE: a mix balancer (a track spacer). See SauceDSP.h for how it works.
class SauceProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    SauceProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "SAUCE"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.1; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    sauce::Settings currentSettings() const;
    double sampleRateNow() const { return getSampleRate() > 0 ? getSampleRate() : 48000.0; }

    int abSlot() const { return (int) apvts.state.getProperty ("abSlot", 0); }
    void toggleAB();
    void copyToOther();
    std::atomic<bool> hasExtSc { false };
    // the name on this track's ticket: your own, else the DAW's track name, else "TRACK n"
    void updateTrackProperties (const TrackProperties&) override;
    juce::String trackName() const;
    void setTrackName (const juce::String&);
    void setParam (const juce::String& id, float value);   // a whole gesture, in real units

    juce::UndoManager undo;
    juce::AudioProcessorValueTreeState apvts;
    PresetManager presets { apvts };
    sauce::Engine engine;
    sauce::Aligner aligner;                              // ALIGN: lines the low end up with the anchor, before SAUCE makes room

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::ValueTree snapshot() const;
    void restore (const juce::ValueTree&);
    void applyName();
    void run (juce::AudioBuffer<float>&, bool bypassed);
    void storeAlign();
    void restoreAlign();                                // hands ALIGN the correction saved with the project
    void timerCallback() override;                      // applies the edits other instances ask for
    juce::String hostName;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SauceProcessor)
};
