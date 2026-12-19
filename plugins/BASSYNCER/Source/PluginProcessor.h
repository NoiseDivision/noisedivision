#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "HostSafety.h"
#include "Link.h"
#include <bitset>

class BassyncerProcessor : public juce::AudioProcessor, private juce::AsyncUpdater, private juce::Timer
{
public:
    BassyncerProcessor();
    ~BassyncerProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;   // bypassed by the host: the dry sound, at the reported latency
    nd::HostBypass hostBypass;

    juce::AudioProcessorEditor* createEditor() override;
    void updateTrackProperties (const TrackProperties& tp) override { if (tp.name.isNotEmpty()) link.setName (tp.name.toUpperCase().toRawUTF8()); }
    bool isLink() const { return param ("source") > 0.5f; }
    juce::String linkName (int slot) const { if (slot < 0) return {}; char b[24]; board().nameOf (slot, b); return juce::String::fromUTF8 (b); }
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "BASSYNCER"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::AudioProcessorValueTreeState apvts;
    bs::Telemetry tele;

    // which input feeds each layer (SUB, LOW, BODY, TOP, AIR): -1 = the main input
    static int busOfLayer (int layer) { static const int b[] = { 1, 2, 3, 0, 4 }; return b[layer]; }
    bool layerConnected (int layer) const { return connected[(size_t) layer].load(); }
    juce::String layerInputName (int layer) const;

    // presets
    struct Factory { juce::String name, mode; std::vector<std::pair<juce::String, float>> values; };
    static const std::vector<Factory>& factoryPresets();
    static juce::File userPresetDir();
    juce::StringArray userPresetNames() const;
    void loadPreset (const juce::String& name);
    bool saveUserPreset (const juce::String& name);
    bool deleteUserPreset (const juce::String& name);
    juce::String currentPreset() const { return apvts.state.getProperty ("presetName", "Default").toString(); }

    // A/B
    void toggleAB();
    bool showingB() const { return abIsB; }

    float param (const char* id) const { return apvts.getRawParameterValue (id)->load(); }
    void setTrackValue (int slot, const juce::String& what, float v);
    int latencyFor (int mode) const { return mode == 1 ? focus.latency() : look; }
    int linkSlot() const { return isLink() ? link.slotIndex() : bs::kTop; }
    // the board the editor reads: the DAW-wide one (LINK) or this plugin's own (SIDECHAIN)
    bs::LinkBoard& board() const { return isLink() ? bs::LinkBoard::get() : *scBoard; }

private:
    void handleAsyncUpdate() override;
    void timerCallback() override;
    std::array<std::atomic<float>*, bs::kHarm> heqParams {}, hwParams {};
    bs::MixEngine mix; bs::FocusEngine focus; bs::LinkEngine link;
    // SIDECHAIN: an engine per input on this plugin's own board
    std::unique_ptr<bs::LinkBoard> scBoard; std::array<bs::LinkEngine, bs::kLayers> scEng; std::array<std::unique_ptr<bs::Telemetry>, bs::kLayers> scTele;
    std::array<bs::TuneParams, bs::kLayers> scTune; std::vector<float> scTmpL, scTmpR; double scPos = 0; std::array<int, bs::kLayers> scQuiet {};
    std::bitset<128> held; double midiHz = 0;
    std::array<std::atomic<bool>, bs::kLayers> connected {};
    std::vector<float> silence, scratchL, scratchR;
    double fs = 48000; int lastMode = -1, look = 0; bool lastHq = false, lastLinked = false;
    std::atomic<int> pendingLatency { 0 };
    juce::ValueTree slotA, slotB; bool abIsB = false;
    void setParamValue (const juce::String& id, float realValue);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BassyncerProcessor)
};
