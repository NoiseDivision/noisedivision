#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include "QuenchDSP.h"
#include "Presets.h"
#include "HostSafety.h"

class QuenchProcessor : public juce::AudioProcessor, private juce::AudioProcessorValueTreeState::Listener, private juce::AsyncUpdater
{
public:
    QuenchProcessor();
    ~QuenchProcessor() override { apvts.removeParameterListener ("quality", this); cancelPendingUpdate(); }
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "QUENCH"; }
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
    qn::Meters& meters() { return engine.meters; }
    qn::History& history() { return engine.history; }
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    static const char* settingId (int s);            // "thresh", "ratio", ...
    static const char* autoId (int s);               // "aThresh", ...
    static const char* settingName (int s);
    static const char* jobName (int j);
    static juce::String settingText (int s, float v);

    void setParam (const juce::String& id, float value);
    float param (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); }
    void pickJob (int job);                            // a new job: everything goes back to auto, and it listens the way that job does
    void takeOver (int setting, float value);          // a value set by hand: it stays until it is handed back
    void handBack (int setting);
    float inUse (int setting) const { return engine.meters.set[setting].load(); }

    juce::String presetName() const { return apvts.state.getProperty ("presetName", "DEFAULT").toString(); }
    void loadPreset (int index);
    bool loadPreset (const juce::String& name);
    void stepPreset (int by);
    static juce::File userFolder();
    juce::StringArray userPresets() const;
    bool saveUser (const juce::String& name);
    bool loadUser (const juce::String& name);
    void switchAB();
    int abSlot() const { return slot; }
    bool hasSidechain() const { return scConnected.load(); }
    std::atomic<int> delta { 0 }, listen { 0 };       // hear only what is held back / what it listens to; not saved, not automated

private:
    void run (juce::AudioBuffer<float>&, bool bypassed);
    void parameterChanged (const juce::String&, float) override { triggerAsyncUpdate(); }
    void handleAsyncUpdate() override { configure(); }
    void configure();                                  // sets the engine up for the sample rate and the QUALITY in use (never on the audio thread)
    juce::ValueTree snapshot();
    void restore (const juce::ValueTree&);

    qn::Engine engine; nd::HostBypass hostBypass; nd::LatencyReporter latency { *this };
    juce::AudioBuffer<float> tmp;
    std::unique_ptr<juce::dsp::Oversampling<float>> osMain, osSc; int osOrder = -1, osBlock = 0;   // for the QUALITY in use only (none at 1x)
    juce::SpinLock setup; double rate = 48000; int factor = 1, osLatency = 0;
    std::atomic<float>* pScHigh = nullptr; std::atomic<float>* pLock = nullptr; std::atomic<float>* pSafe = nullptr; std::atomic<float>* pQuality = nullptr; std::atomic<float>* pBeat = nullptr;
    std::atomic<float>* pJob = nullptr; std::atomic<float>* pAmount = nullptr; std::atomic<float>* pChar = nullptr;
    std::atomic<float>* pSet[qn::kSettings] = {}; std::atomic<float>* pAuto[qn::kSettings] = {};
    std::atomic<float>* pScLow = nullptr; std::atomic<float>* pScHz = nullptr; std::atomic<float>* pScDb = nullptr; std::atomic<float>* pExt = nullptr; std::atomic<float>* pLink = nullptr;
    std::atomic<bool> scConnected { false };
    juce::ValueTree ab[2]; int slot = 0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (QuenchProcessor)
};
