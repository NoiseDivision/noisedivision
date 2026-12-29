#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "HostSafety.h"
#include "TMinusModel.h"
#include "TMinusDSP.h"
#include "Presets.h"
#include <atomic>

// T-MINUS: build-ups, exits and falls into the drops you mark. THRUST (automated towards each drop marker) drives seven
// stages and the rising layer (TMinusDSP.h); each marker has its own mode, HOLD and AT ZERO.
class TMinusProcessor : public juce::AudioProcessor, private juce::ValueTree::Listener
{
public:
    TMinusProcessor();
    ~TMinusProcessor() override;
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    bool wasBypassed = false;      // (audio thread only)
    float stopGain = 1.0f; bool stoppedClean = false;   // the DAW stopped: faded to silence, tails dropped (audio thread only)
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "T-MINUS"; }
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
    float param (juce::StringRef id) const { return apvts.getRawParameterValue (id)->load(); }    // (by StringRef: no allocation on the audio thread)

    // ---- the song position, as the host last reported it (written by the audio thread)
    tminus::Position position() const;
    bool hostGivesPosition() const { return hasPos.load(); }

    // ---- drop markers (message thread; kept in the state, undoable)
    std::vector<tminus::Marker> markers() const;
    enum class SetResult { Added, NoPosition, Taken, Full };
    SetResult setDropAtCursor (bool snapToBar, double* where = nullptr);
    void removeMarker (int index);
    void setMarkerField (int index, const juce::Identifier& field, int value);
    juce::ValueTree markerTree() { return apvts.state.getOrCreateChildWithName ("MARKERS", nullptr); }
    int compareElements (const juce::ValueTree&, const juce::ValueTree&);     // (markers in song order)
    int openMarker() const { return (int) apvts.state.getProperty ("openMarker", 0); }
    void setOpenMarker (int i) { apvts.state.setProperty ("openMarker", i, nullptr); }

    // ---- window preferences (saved with the project; not undoable)
    bool pref (const char* key, bool def) const { return (bool) apvts.state.getProperty (key, def); }
    void setPref (const char* key, bool v) { apvts.state.setProperty (key, v, nullptr); }

    // ---- missions (presets) and A / B
    void applyPreset (int index);
    int presetIndex() const { return (int) apvts.state.getProperty ("preset", 0); }
    void switchAB(); bool isB() const { return (bool) apvts.state.getProperty ("abB", false); }
    void setParam (const juce::String& id, float v);
    // ---- what the engine is doing (for the window)
    float guardDb() const { return guardNow.load(); }
    int engineMode() const { return modeNow.load(); }

    // ---- the SET DROP click: a short snap and thump, played once through T-MINUS's output (only while you click)
    void playClick() { if (pref ("clickSound", true)) clickWanted.store (true); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    void readPosition();
    void pushMarkers();
    tminus::Settings settings() const;
    void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree&) override { pushMarkers(); }
    void valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree&, int) override { pushMarkers(); }
    void valueTreePropertyChanged (juce::ValueTree& t, const juce::Identifier&) override { if (t.hasType ("MARKER")) pushMarkers(); }
    void valueTreeRedirected (juce::ValueTree&) override { pushMarkers(); }
    juce::ValueTree snapshot() const;
public:
    // user presets: the sound settings (not the markers, not THRUST), in Documents/Noise Division/T-MINUS/Presets
    static juce::File userFolder();
    juce::StringArray userPresets() const;
    bool saveUser (const juce::String& name);
    bool loadUser (const juce::String& name);
    bool deleteUser (const juce::String& name);
    juce::String userPresetName() const { return apvts.state.getProperty ("userPreset").toString(); }
    float missionValue (const juce::String& id) const;      // what double-click goes back to: the mission's, or the user preset's
private:
    void restore (const juce::ValueTree&);
    void renderClick (juce::AudioBuffer<float>&, int channels);

    nd::HostBypass bypass;
    double rate = 48000;
    std::atomic<bool> hasPos { false }, playing { false }, clickWanted { false };
    std::atomic<double> ppqNow { 0 }, bpmNow { 120 }, barStart { 0 };
    std::atomic<int> sigNum { 4 }, sigDen { 4 };
    int clickPos = -1; juce::Random clickRand { 1 };
    tminus::Engine engine;
    juce::SpinLock markLock; std::array<tminus::Marker, tminus::kMaxMarkers> markShared {}; int markSharedN = 0; std::atomic<bool> markNew { true };
    std::array<tminus::Marker, tminus::kMaxMarkers> markAudio {}; int markAudioN = 0;
    std::atomic<float> guardNow { 0 }; std::atomic<int> modeNow { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TMinusProcessor)
};
