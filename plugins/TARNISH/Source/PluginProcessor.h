#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "TarnishDSP.h"
#include "Presets.h"
#include "HostSafety.h"

class TarnishProcessor : public juce::AudioProcessor, private juce::AudioProcessorValueTreeState::Listener, private juce::AsyncUpdater
{
public:
    TarnishProcessor();
    ~TarnishProcessor() override;
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "TARNISH"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    tar::Meters& meters() { return engine.meters; }
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    static const char* trimId (int stage);
    static const char* stageName (int stage);

    int presetIndex() const { return preset; }
    void loadPreset (int index);                       // sets the medium, the curves and the drawer's choices, resets the trims; the knob stays where it is
    bool loadPreset (const juce::String& name);
    void stepPreset (int by);
    void switchAB();                                   // A | B: two snapshots of everything; switching stores the current one first
    int abSlot() const { return slot; }
    void newTake();                                    // another variation of everything random
    void setParam (const juce::String& id, float value);
    float param (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); }
    std::atomic<int> listen { 0 };                    // hear only what TARNISH adds; not saved, not automated

private:
    void run (juce::AudioBuffer<float>&, bool bypassed);
    juce::AudioBuffer<float> monoTmp;
    void parameterChanged (const juce::String&, float) override;
    void handleAsyncUpdate() override;
    juce::ValueTree snapshot();
    void restore (const juce::ValueTree&);

    tar::Engine engine;
    std::atomic<float>* pAmount = nullptr; std::atomic<float>* pTrim[tar::kStages] = {};
    std::atomic<float>* pMedium = nullptr; std::atomic<float>* pNoise = nullptr; std::atomic<float>* pDrift = nullptr; std::atomic<float>* pEcho = nullptr; std::atomic<float>* pRoom = nullptr;
    std::atomic<float>* pMatch = nullptr; std::atomic<float>* pTake = nullptr;
    std::atomic<int> preset { 0 };
    juce::ValueTree ab[2]; int slot = 0;
    // the rooms: the decoded impulse responses are shared by all TARNISHes; each one builds only the room it uses
    struct IrBank { juce::AudioBuffer<float> ir[tar::kStudios]; IrBank(); };
    juce::SharedResourcePointer<IrBank> bank;
    std::unique_ptr<tar::Convolver> makeRoom (int index, double sampleRate) const;
    std::unique_ptr<tar::Convolver> roomActive, roomPending; int roomPendingIdx = -1; std::atomic<bool> roomNew { false }; juce::SpinLock roomLock; double rate = 48000;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TarnishProcessor)
};
