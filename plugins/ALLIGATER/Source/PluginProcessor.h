#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "HostSafety.h"
#include "AlligaterDSP.h"
#include "Presets.h"
#include <atomic>

// ALLIGATER: an LFO tool and rhythm shaper. Six lanes of drawn curves on one timeline (AlligaterDSP.h, Curve.h).
class AlligaterProcessor : public juce::AudioProcessor, private juce::ValueTree::Listener
{
public:
    AlligaterProcessor();
    ~AlligaterProcessor() override;
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "ALLIGATER"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    double getTailLengthSeconds() const override { return 4.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::UndoManager undo;
    juce::AudioProcessorValueTreeState apvts;
    float param (juce::StringRef id) const { return apvts.getRawParameterValue (id)->load(); }
    void setParam (const juce::String& id, float v);
    static const juce::StringArray& soundIds();
    static juce::String onId (int band, int lane) { return "on_" + juce::String (band) + "_" + juce::String (lane); }
    static juce::String smId (int band, int lane) { return "sm_" + juce::String (band) + "_" + juce::String (lane); }   // SMOOTH of a lane in a band
    static juce::String mixId (int lane) { static const char* n[] = { "mixGate", "mixDuck", "mixFilter", "mixTime", "mixWidth", "mixCrush" }; return n[juce::jlimit (0, ag::kLanes - 1, lane)]; }
    ag::Settings settings() const;

    // ---- the curves (message thread). setCurve: saved with the project, one undo step; liveCurve: heard now, saved by the next setCurve
    const ag::Shape& curve (int slot) const { return curves[(size_t) juce::jlimit (0, ag::kSlots - 1, slot)]; }
    void setCurve (int slot, ag::Shape s, bool undoable = true);
    void liveCurve (int slot, ag::Shape s);
    void copyPattern (int from, int to);
    void clearPattern (int p);
    static juce::String curveKey (int slot) { return "c" + juce::String (slot); }

    // ---- the song position, as the host last reported it
    bool hostPlaying() const { return playing.load(); }
    double hostBpm() const { return bpmNow.load(); }
    bool sidechainOn() const { return scOn.load(); }

    // ---- window preferences (saved with the project; not undoable)
    juce::var pref (const char* key, juce::var def) const { return apvts.state.getProperty (key, def); }
    void setPref (const char* key, juce::var v) { apvts.state.setProperty (key, v, nullptr); }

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
    float defaultValue (const juce::String& id) const;

    ag::Engine engine;
    double sampleRate() const { return rate; }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    juce::ValueTree snapshot() const;
    void restore (const juce::ValueTree&);
    void syncCurves();                  // the curves from the state (after loading, undo, presets)
    juce::ValueTree curveTree();
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
    void valueTreeRedirected (juce::ValueTree&) override { syncCurves(); }
    void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree&) override { syncCurves(); }
    void valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree&, int) override { syncCurves(); }

    nd::HostBypass bypass;
    double rate = 48000;
    bool wasBypassed = false;
    std::atomic<bool> playing { false }, scOn { false };
    std::atomic<double> bpmNow { 120 };
    std::array<ag::Shape, ag::kSlots> curves;      // (message thread) what the window shows and edits
    ag::ShapeStore store;
    std::array<const ag::Shape*, ag::kSlots> view {};
    std::vector<ag::Event> events;
    int lastCc = -1;
    std::atomic<float>* rawOn[ag::kBands][ag::kLanes] {}; std::atomic<float>* rawSm[ag::kBands][ag::kLanes] {}; std::atomic<float>* rawMix[ag::kLanes] {}; std::atomic<float>* rawChain[4] {};   // found once
    bool syncing = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AlligaterProcessor)
};
