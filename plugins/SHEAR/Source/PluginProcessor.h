#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include "HostSafety.h"
#include "ShearDSP.h"
#include "KeyDetect.h"
#include <array>
#include <atomic>

class PresetManager;

class ShearProcessor : public juce::AudioProcessor, private juce::Timer, private juce::ValueTree::Listener, private juce::AsyncUpdater
{
public:
    ShearProcessor();
    ~ShearProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;   // bypassed by the host: the dry sound, at the reported latency
    nd::HostBypass hostBypass;
    nd::LatencyReporter latencyReport { *this };

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "SHEAR"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static juce::String sid (const char* base, int slice) { return juce::String (base) + juce::String (slice + 1); }

    juce::UndoManager undo { 300000, 60 };   // before apvts: the state records into it
    juce::AudioProcessorValueTreeState apvts;
    std::unique_ptr<PresetManager> presets;
    shr::Engine engine;

    // the key RESONATE and the cutoff snap use: detected (AUTO) or chosen
    int keyTonic() const { return keyTonicA.load(); }
    bool keyMinor() const { return keyMinorA.load(); }
    bool keyDetected() const { return keyAutoA.load(); }
    int lastMidiNote() const { return midiNoteA.load(); }
    double sampleRateNow() const { return rate; }

    // A/B
    int abSlot = 0;
    juce::ValueTree abStore[2];
    void switchAB (int slot);

    // ---- LFOs: shapes and routes live in the state (saved with the project, presets, A/B); edited on the message thread
    lfo::Shape getShape (int i) const;
    void setShape (int i, const lfo::Shape&);
    lfo::Shape getCurve (int slice) const;           // DRAW
    void setCurve (int slice, const lfo::Shape&);
    enum RandomWhat { RandSmart = 0, RandSlices, RandFilter, RandMod, RandAll };
    void randomize (int what);

    // a slice's settings as one block: copy / paste / swap, and the BAND count change (new bands come in clean at the
    // low end, the existing ones keep their sound and range)
    struct SliceData
    {
        float type = 0, drive = 0, chr = 50, bias = 0, smix = 100, level = 0;
        bool solo = false, mute = false;
        bool hasCurve = false; juce::String curvePoints, curveName; int curveGrid = 8;
        std::vector<std::pair<int, std::pair<juce::String, float>>> routes;   // source, (param base, depth)
    };
    SliceData getSlice (int slice) const;
    void setSlice (int slice, const SliceData&, bool withSoloMute);
    static SliceData cleanSlice() { return {}; }
    void copySliceTo (int from, int to);
    void swapSlices (int a, int b);
    void setSliceCount (int n);                  // the SLICES buttons: in BAND, adds / removes bands at the low end
    std::unique_ptr<SliceData> sliceClipboard;
    struct Route { int lfo; juce::String param; float depth; bool bypass = false; };
    std::vector<Route> getRoutes() const;
    std::vector<Route> routesFor (const juce::String& param) const;
    void setRoute (int lfoIndex, const juce::String& param, float depth);   // adds or changes
    void removeRoute (int lfoIndex, const juce::String& param);
    void setRouteBypass (int lfoIndex, const juce::String& param, bool bypass);   // kept, but does nothing while bypassed
    void removeSource (int lfoIndex);                  // every route of one source
    int hoverSource = -1;                              // UI only: the source under the mouse (its knobs light up)
    static bool canModulate (const juce::String& param) { return shr::setterFor (param) != nullptr; }
    void rebuildMod();                 // after any change to shapes or routes (and after loading a state)
    int selectedLfo = 0;               // the editor's current LFO (not saved)
    int selectedEnv = 0;
    std::atomic<int> modSerial { 0 };  // bumps on every change, for the editor

    // the editor's view: which slice is selected (not automatable, kept with the project)
    int selectedSlice() const { return (int) apvts.state.getProperty ("selSlice", 1); }
    void setSelectedSlice (int s) { apvts.state.setProperty ("selSlice", s, nullptr); }

private:
    void timerCallback() override;
    // undo / redo of shapes, curves and routes: rebuild the routing when their part of the state changes
    static bool isModTree (const juce::ValueTree& t) { const auto ty = t.getType().toString(); return ty == "LFOS" || ty == "ROUTES" || ty == "CURVES" || ty == "LFO" || ty == "R" || ty == "CURVE"; }
    void valueTreePropertyChanged (juce::ValueTree& t, const juce::Identifier&) override { if (isModTree (t)) triggerAsyncUpdate(); }
    void valueTreeChildAdded (juce::ValueTree& p, juce::ValueTree&) override { if (isModTree (p) || p == apvts.state) triggerAsyncUpdate(); }
    void valueTreeChildRemoved (juce::ValueTree& p, juce::ValueTree&, int) override { if (isModTree (p) || p == apvts.state) triggerAsyncUpdate(); }
    void valueTreeRedirected (juce::ValueTree&) override { triggerAsyncUpdate(); }
    void handleAsyncUpdate() override { rebuildMod(); }
    juce::ValueTree curveTree();
    void readSettings (shr::Settings&);

    double rate = 48000;
    // key detection: the audio thread writes mono into a FIFO, the timer feeds the tracker
    juce::AbstractFifo keyFifo { 1 << 16 };
    std::vector<float> keyBuf = std::vector<float> (1 << 16, 0.0f);
    vt::KeyTracker tracker;
    std::vector<float> keyTmp = std::vector<float> (1 << 16, 0.0f);
    int keyDecim = 1, keyTick = 0;
    std::atomic<int> keyTonicA { -1 }, midiNoteA { -1 };
    std::atomic<bool> keyMinorA { true }, keyAutoA { true };
    std::atomic<bool> needClear { false };
    float keyDecimAcc = 0; int keyDecimN = 0;

    struct P { std::atomic<float>* v = nullptr; float get() const { return v != nullptr ? v->load (std::memory_order_relaxed) : 0.0f; } };
    P axis, slices, xo[3], cutHit, cutBody, polBias, os;
    P type[shr::kMaxSlices], drive[shr::kMaxSlices], chr[shr::kMaxSlices], bias[shr::kMaxSlices], smix[shr::kMaxSlices], level[shr::kMaxSlices], solo[shr::kMaxSlices], mute[shr::kMaxSlices];
    P fOn, fType, fPost, fSlice, fKey, cutoff, morph, spread, res, fDrive, fMix;
    P fb, decay, rTone, rMode, rPitch, rThru, key;
    struct LfoP { P sync, div, hz, trig, phase, smooth, bi; } lfoP[lfo::kLfos];
    struct EnvP { P src, att, rel, gain; } envP[shr::kEnvs];
    P macroP[shr::kMacros];
    // the mod state: built on the message thread, copied to the audio thread when it changes
    juce::SpinLock modLock;
    shr::ModState modStaging, modAudio;
    std::atomic<int> modVersion { 0 }; int modSeen = -1;
    std::atomic<int> midiNoteCount { 0 };
    std::array<juce::RangedAudioParameter*, shr::ModState::kMaxTargets> targetParams {}, targetParamsAudio {};   // the first under modLock, the second the audio thread's copy
    juce::ValueTree lfoTree();
    juce::ValueTree routeTree();
    P heatLo, heatHi, tilt, dyn, mix, out, lvlMatch, clip, delta, linear, glue, glueMode, eqOn, eqPost;
    P eqF[4], eqG[4], eqQ[4];
    P carSrc, carShape, carOct, carSemi, carFine, carHz, carSide;
    P wmType, wmDepth, wmRatio, wmPost;
    int reportedLatency = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ShearProcessor)
};
