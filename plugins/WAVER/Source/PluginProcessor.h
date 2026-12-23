#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "HostSafety.h"
#include "WaverDSP.h"
#include "Presets.h"
#include <atomic>

// WAVER: chorus, hyper / dimension, flanger, phaser and tremolo / auto-pan in one, with the LFO locked to the song and
// four guards that keep the result safe in a club (WaverDSP.h).
class WaverProcessor : public juce::AudioProcessor
{
public:
    WaverProcessor();
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "WAVER"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.2; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::UndoManager undo;
    juce::AudioProcessorValueTreeState apvts;
    float param (juce::StringRef id) const { return apvts.getRawParameterValue (id)->load(); }    // (by StringRef: no allocation on the audio thread)
    void setParam (const juce::String& id, float v);
    static const juce::StringArray& soundIds();                                                   // every sound control (not the window's)
    static const juce::StringArray& fxIds();                                                      // one slot's effect controls (slot 2: "b_" + these)
    waver::Fx fx (int slot) const;

    // ---- the song position, as the host last reported it
    bool hostPlaying() const { return playing.load(); }
    double hostPpq() const { return ppqNow.load(); }
    double hostBpm() const { return bpmNow.load(); }

    // ---- window preferences (saved with the project; not undoable)
    bool pref (const char* key, bool def) const { return (bool) apvts.state.getProperty (key, def); }
    void setPref (const char* key, bool v) { apvts.state.setProperty (key, v, nullptr); }

    // ---- presets, user presets and A / B
    void applyPreset (int index);
    int presetIndex() const { return (int) apvts.state.getProperty ("preset", 0); }
    void switchAB(); bool isB() const { return (bool) apvts.state.getProperty ("abB", false); }
    static juce::File userFolder();
    juce::StringArray userPresets() const;
    bool saveUser (const juce::String& name);
    bool loadUser (const juce::String& name);
    bool deleteUser (const juce::String& name);
    juce::String userPresetName() const { return apvts.state.getProperty ("userPreset").toString(); }
    float presetValue (const juce::String& id) const;      // what Ctrl / Cmd-click goes back to: the preset's (or the user preset's)

    waver::Engine engine;

    // the output's last samples, for the live view's spectrum (written by the audio thread, read by the window; a torn read only costs a frame)
    static constexpr int kScope = 8192;
    void scopeCopy (float* l, float* r, int n) const
    {
        const int w = scopeW.load (std::memory_order_acquire);
        for (int i = 0; i < n; ++i) { const int k = (w - n + i) & (kScope - 1); l[i] = scopeL[(size_t) k]; r[i] = scopeR[(size_t) k]; }
    }
    double sampleRate() const { return rate; }
    waver::Settings settings() const;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    juce::ValueTree snapshot() const;
    void restore (const juce::ValueTree&);
    void readPosition (waver::Transport&);

    nd::HostBypass bypass;
    double rate = 48000;
    bool wasBypassed = false;      // (audio thread only)
    std::atomic<bool> playing { false };
    std::atomic<double> ppqNow { 0 }, bpmNow { 120 };
    std::array<float, kScope> scopeL {}, scopeR {}; std::atomic<int> scopeW { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WaverProcessor)
};
