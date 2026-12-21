#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "BruntDSP.h"
#include "Presets.h"
#include "HostSafety.h"

class BruntProcessor : public juce::AudioProcessor, private juce::ValueTree::Listener
{
public:
    BruntProcessor();
    ~BruntProcessor() override { apvts.state.removeListener (this); }
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "BRUNT"; }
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
    tw::Engine engine;
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    void setParam (const juce::String& id, float value);
    float param (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); }

    // the lines (0 = low band, 1 = high band, 2 = the whole sound, used when the split is off). They live in the saved state, not in parameters.
    tw::Line line (int band) const;
    void setLine (int band, const tw::Line&);
    void setLines (const std::vector<tw::Point>& high, const std::vector<tw::Point>& low);
    void setFull (const std::vector<tw::Point>&);      // the one line of SPLIT OFF
    tw::Settings settings() const;                     // everything the shaping needs, as the audio thread sees it (for the window's redraw)

    juce::String presetName() const { return apvts.state.getProperty ("presetName", "DEFAULT, NOTHING SHAPED").toString(); }
    void loadPreset (int index);
    bool loadPreset (const juce::String& name);
    static juce::File userFolder();
    juce::StringArray userPresets() const;
    bool saveUser (const juce::String& name);
    bool loadUser (const juce::String& name);
    void switchAB();
    int abSlot() const { return slot; }
    std::atomic<int> delta { 0 }, solo { 0 };          // never saved, never automated

private:
    void run (juce::AudioBuffer<float>&, bool bypassed);
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override { readLines(); }
    void valueTreeRedirected (juce::ValueTree&) override { readLines(); }
    void readLines();
    static juce::String toText (const tw::Line&);
    static tw::Line fromText (const juce::String&);
    void restore (const juce::ValueTree&);

    nd::HostBypass hostBypass; nd::LatencyReporter latency { *this }; juce::AudioBuffer<float> tmp;
    std::atomic<float>* pTwo = nullptr; std::atomic<float>* pTrig = nullptr; std::atomic<float>* pAhead = nullptr; std::atomic<float>* pMatch = nullptr;
    std::atomic<float>* pSplit = nullptr; std::atomic<float>* pSense = nullptr; std::atomic<float>* pHits = nullptr; std::atomic<float>* pClip = nullptr; std::atomic<float>* pCeil = nullptr;
    std::atomic<float>* pPunch = nullptr; std::atomic<float>* pAir = nullptr; std::atomic<float>* pMix = nullptr; std::atomic<float>* pOut = nullptr;
    tw::Line lines[3][2]; std::atomic<int> lineIdx[3] { { 0 }, { 0 }, { 0 } };       // two copies of each line; the audio thread reads the one that is not being written
    mutable std::atomic<juce::uint32> stamps[3][2] {};                       // odd while that copy is being written
    juce::ValueTree ab[2]; int slot = 0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BruntProcessor)
};
