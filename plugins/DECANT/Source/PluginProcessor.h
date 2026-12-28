#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "HostSafety.h"
#include "Session.h"

class DecantProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    DecantProcessor();
    ~DecantProcessor() override;
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "DECANT"; }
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
    dc::Session session;
    float param (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); }
    void setParam (const juce::String& id, float v);
    dc::Settings settingsNow() const;
    int targetMode() const { return (int) std::lround (param ("target")); }   // 0: REFERENCE, 1: MANUAL, 2: STYLE
    bool useReference() const { return targetMode() == 0; }
    static juce::String stemId (const char* what, int k) { return juce::String (what) + juce::String (k); }
    // the user's EQ: "ueq<stem>on", "ueq<stem><g|f|q><band>"
    static juce::String eqId (int k, const char* what, int band = -1) { return "ueq" + juce::String (k) + what + (band >= 0 ? juce::String (band) : juce::String()); }
    std::array<dc::UserEq, dc::kStems> userEq() const;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    void timerCallback() override;
    nd::HostBypass bypass;
    juce::String lastSettings;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DecantProcessor)
};
