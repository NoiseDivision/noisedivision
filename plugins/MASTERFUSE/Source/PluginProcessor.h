#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "HostSafety.h"
#include "KnobDSP.h"
#include "LevelMatch.h"
#include <atomic>
#include <vector>

// MASTERFUSE: one control, 0-100 %, plus an on/off switch for comparing with the
// untouched sound, and three "advanced" gains: input, limiter gain and output.
// The processing itself lives in KnobDSP.h.
//
//   input gain -> band processing (the knob) -> limiter gain -> limiter -> output gain
class MasterFuseProcessor : public juce::AudioProcessor
{
public:
    MasterFuseProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;   // bypassed by the host: the dry sound, at the reported latency
    nd::HostBypass hostBypass;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "MASTERFUSE"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }   // a nameless program fails the VST3 validator
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static constexpr float kAmountDefault = 50.0f;
    static constexpr float kLimiterGainDefault = 5.0f;   // dB pushed into the limiter, as in the reference's default

    // The knob's 0-100 % covers the whole measured range of the reference (0-200 %),
    // so 50 % on the knob is the reference's own default of 100 %.
    static constexpr float kReferenceScale = 2.0f;

    juce::AudioProcessorValueTreeState apvts;

    // the presets set the character: the split, the tree and true peak
    struct Preset { const char* name; bool clean, tree, truePeak; const char* tip; };
    static constexpr int kNumPresets = 3;
    static constexpr Preset kPresets[kNumPresets] = {
        { "MODERN WIDE", false, false, true,  "MODERN WIDE: the original MASTERFUSE. The bands you hear are the crossover bands, which turn the phase of the bass and the mids against each other: fuller, a little smeared, and peaks about 2 dB higher for the limiter to catch. True peak on." },
        { "CLEAN",       true,  false, true,  "CLEAN: the same tone and push, but the crossovers only listen. What you hear is split by gentle bands that add back to the input exactly, so the phase hardly turns and the limiter works on music, not on phase peaks. True peak on." },
        { "TREE",        true,  true,  false, "TREE: CLEAN, then the stereo shaped like a tree: the deep lows narrowed to half, the low mids and the upper mids opened a little, the air above 10 kHz closed, and no band ever pulled out of phase. A solid centre for a loud club master. True peak off: the limiter holds the samples only, for the most level." },
    };
    void applyPreset (int index);
    int currentPreset() const;     // -1 when the split and the tree match none

    // gain the MATCH switch applies (dB), for display
    std::atomic<float> matchGainDb { 0.0f };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void readCharacter() noexcept;

    knobdsp::Processor dsp;

    // untouched signal, delayed by the processing latency, for the on/off switch
    std::vector<float> dryDelay[2];
    int dryPos = 0, latency = 0;
    juce::SmoothedValue<float> wetMix;          // 1 = processed, 0 = untouched
    juce::SmoothedValue<float> inputGain, outputGain;
    LevelMatcher matcher;                       // works out the MATCH gain
    juce::SmoothedValue<float> matchGain;       // applied to the processed signal while MATCH is on
    juce::AudioBuffer<float> scratch;           // [0] second channel for mono, [1..2] delayed dry
    int chunkSize = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterFuseProcessor)
};
