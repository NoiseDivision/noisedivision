#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "SpotDSP.h"
#include "Presets.h"
#include "HostSafety.h"

class SpotlightProcessor : public juce::AudioProcessor, private juce::AudioProcessorValueTreeState::Listener, private juce::AsyncUpdater, private juce::Timer
{
public:
    SpotlightProcessor();
    ~SpotlightProcessor() override;
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "SPOTLIGHT"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 6.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    spot::Meters& meters() { return engine.meters; }
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    static const char* trimId (int stage);
    static const char* stageName (int stage);

    int presetIndex() const { return preset; }
    void loadPreset (int index);                       // sets the preset's character, resets the trims; the knob stays where it is
    bool loadPreset (const juce::String& name);
    void stepPreset (int by);
    // A | B: two snapshots of everything; switching stores the current one first
    void switchAB();
    int abSlot() const { return slot; }
    void setParam (const juce::String& id, float value);
    float param (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); }
    std::atomic<int> listen { 0 };                    // hear only what is removed (1 the de-esser, 2 the resonance suppressor); not saved, not automated
    juce::String keyText() const;                      // "AUTO", "AUTO · G maj" or the chosen key

private:
    void timerCallback() override { engine.redesignIfWanted(); }      // the linear-phase low cut, redesigned when it moves
    void run (juce::AudioBuffer<float>&, bool bypassed);
    juce::AudioBuffer<float> monoTmp;
    void parameterChanged (const juce::String&, float) override;
    void handleAsyncUpdate() override;
    juce::ValueTree snapshot();
    void restore (const juce::ValueTree&);

    spot::Engine engine;
    std::atomic<float>* pAmount = nullptr; std::atomic<float>* pTrim[spot::kStages] = {};
    std::atomic<float>* pKey = nullptr; std::atomic<float>* pScale = nullptr; std::atomic<float>* pSpeed = nullptr; std::atomic<float>* pDly = nullptr; std::atomic<float>* pDlyStyle = nullptr; std::atomic<float>* pDlyLevel = nullptr; std::atomic<float>* pSpace = nullptr;
    std::atomic<float>* pMatch = nullptr; std::atomic<float>* pLive = nullptr;
    std::atomic<int> preset { 0 }, pendingVoice { 0 }; int voiceLoaded = -1; bool liveNow = false;
    juce::ValueTree ab[2]; int slot = 0;
    // the studio rooms: the decoded impulse responses are shared by all SPOTLIGHTs; each one builds only the room it uses
    struct IrBank { juce::AudioBuffer<float> ir[spot::kStudios]; IrBank(); };
    juce::SharedResourcePointer<IrBank> bank;
    std::unique_ptr<spot::Convolver> makeRoom (int index, double sampleRate) const;
    std::unique_ptr<spot::Convolver> roomActive, roomPending; int roomPendingIdx = -1; std::atomic<bool> roomNew { false }; juce::SpinLock roomLock; double rate = 48000;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SpotlightProcessor)
};
