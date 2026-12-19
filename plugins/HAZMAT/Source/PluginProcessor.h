#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "HostSafety.h"
#include "ImpactEngine.h"
#include "KitMap.h"
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>

class PresetManager;

// The controls a macro can move (continuous parameters only)
namespace macros
{
inline const juce::StringArray& targets()
{
    static const juce::StringArray t = []
    {
        juce::StringArray a { "punch", "crisp", "glue", "dark", "balKick", "balSnare", "balHats", "bodyHz", "clickHz", "tail",
                              "cThresh", "cRatio", "cAttack", "cRelease", "drive", "tone", "hp", "lp", "compBlend", "mix", "out" };
        for (int i = 0; i < kit::kNumParts; ++i) a.add (juce::String ("pg_") + kit::parts()[i].id);   // KIT MAP levels
        a.add ("ghostDb"); a.add ("ghostPunch"); a.add ("dirtBlend");
        a.add ("lvlKick"); a.add ("lvlSnare"); a.add ("lvlRim"); a.add ("lvlHats"); a.add ("lvlToms");
        for (auto* n : { "Kick", "Snare", "Hats", "Rim", "Ghost", "Toms" }) a.add (juce::String ("atk") + n);
        for (auto* n : { "Kick", "Snare", "Hats", "Rim", "Ghost", "Toms" }) a.add (juce::String ("sus") + n);
        a.add ("boom"); a.add ("boomHz"); a.add ("boomDecay");
        a.add ("air");
        return a;
    }();
    return t;
}
inline juce::String labelOf (const juce::String& id)
{
    static const std::pair<const char*, const char*> n[] = {
        { "punch", "PUNCH" }, { "crisp", "CRISP" }, { "air", "AIR" }, { "glue", "GLUE" }, { "dark", "DARKNESS" }, { "balKick", "KICK BAL" }, { "balSnare", "SNARE BAL" },
        { "balHats", "HATS BAL" }, { "bodyHz", "BODY HZ" }, { "clickHz", "CLICK" }, { "tail", "TAIL" }, { "cThresh", "THRESH" }, { "cRatio", "RATIO" },
        { "cAttack", "ATTACK" }, { "cRelease", "RELEASE" }, { "drive", "DRIVE" }, { "tone", "DIST TONE" }, { "hp", "HP" }, { "lp", "LP" },
        { "compBlend", "COMP BLEND" }, { "dirtBlend", "DIST BLEND" }, { "mix", "MIX" }, { "out", "OUTPUT" }, { "ghostDb", "GHOST LEVEL" }, { "boom", "BOOM" }, { "boomHz", "BOOM HZ" }, { "boomDecay", "BOOM DECAY" }, { "lvlKick", "KICK LEVEL" }, { "lvlSnare", "SNARE LEVEL" }, { "lvlRim", "RIM LEVEL" }, { "lvlHats", "HATS LEVEL" }, { "lvlToms", "TOMS LEVEL" }, { "ghostPunch", "GHOST PUNCH" } };
    for (auto& p : n) if (id == p.first) return p.second;
    for (int i = 0; i < kit::kNumParts; ++i)
        if (id == juce::String ("pg_") + kit::parts()[i].id) return juce::String (kit::parts()[i].full).toUpperCase();
    if (id.startsWith ("atk")) return id.substring (3).toUpperCase() + " ATTACK";
    if (id.startsWith ("sus")) return id.substring (3).toUpperCase() + " SUSTAIN";
    return id.toUpperCase();
}
constexpr int kNumMacros = 4, kMaxSlots = 5, kMaxTargets = 80;
}

class ImpactProcessor : public juce::AudioProcessor, private juce::ValueTree::Listener, private juce::Timer
{
public:
    ImpactProcessor();
    ~ImpactProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;   // bypassed by the host: the dry sound, at the reported latency
    nd::HostBypass hostBypass;
    nd::LatencyReporter latencyReport { *this };

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "HAZMAT"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    juce::AudioProcessorValueTreeState apvts;
    std::unique_ptr<PresetManager> presets;
    imp::Engine engine;

    // macros: the slots live in apvts.state ("MACROS"); this is the audio thread's copy
    juce::ValueTree macroTree();
    void setDefaultMacros (juce::ValueTree target);
    static juce::String defaultMacroName (int m) { static const char* n[] = { "SMASH", "SNAP", "GRIT", "THROW" }; return n[juce::jlimit (0, 3, m)]; }
    float effectiveNorm (int target) const { return effNorm[(size_t) target].load (std::memory_order_relaxed); }
    float macroDepthFor (int m, int target) const { return depth[(size_t) m][(size_t) target].load (std::memory_order_relaxed); }

    // A/B
    int abSlot = 0;
    juce::ValueTree abStore[2];
    void switchAB (int slot);

    // the mode's own BODY / CLICK defaults, used when the mode is picked in the UI
    static void modeDefaults (int mode, float& body, float& click);
    static double noteHz (int key);         // BOOM key: 1 = C1 ... 24 = B2
    static int nearestKey (double hz);

    // ---- KIT MAP
    juce::ValueTree kitTree();
    float partHz (int part) const { return partHzA[(size_t) part].load (std::memory_order_relaxed); }
    void setPartHz (int part, float hz);
    float partWidth (int part) const { return partWA[(size_t) part].load (std::memory_order_relaxed); }
    void setPartWidth (int part, float w);
    std::atomic<int> listenPart { -1 };     // KIT page: hear only this part's band
    float xoLow() const { return xoLowA.load(); }
    float xoHigh() const { return xoHighA.load(); }
    // SCAN: listens to the hits, then finds each part's frequency
    void startScan();
    void stopScan();
    bool isScanning() const { return scanning; }
    int scanHits() const { int n = 0; for (int c : scanCount) n += c; return n; }
    int scanMode() const { return scanModeV; }
    std::function<void()> onScanFinished;

private:
    void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree& c) override { if (c.hasType ("SLOT") || c.hasType ("MACROS")) rebuildMacros(); if (c.hasType ("KITMAP")) rebuildKit(); }
    void valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree& c, int) override { if (c.hasType ("SLOT") || c.hasType ("MACROS")) rebuildMacros(); }
    void valueTreePropertyChanged (juce::ValueTree& t, const juce::Identifier&) override { if (t.hasType ("MACROS") || t.hasType ("SLOT")) rebuildMacros(); if (t.hasType ("KITMAP")) rebuildKit(); }
    void valueTreeRedirected (juce::ValueTree&) override { rebuildMacros(); rebuildKit(); }
    void rebuildMacros();
    void rebuildKit();
    void timerCallback() override;
    void analyseHit (const imp::Engine::HitEv&);
    void finishScan();

    std::array<std::atomic<float>, kit::kNumParts> partHzA {}, partWA {};
    std::atomic<float> xoLowA { 150 }, xoHighA { 4500 };
    juce::RangedAudioParameter* partParams[kit::kNumParts] {};
    // scan
    static constexpr int kFftOrder = 13, kFft = 1 << kFftOrder;
    juce::dsp::FFT fft { kFftOrder };
    std::vector<float> fftBuf = std::vector<float> ((size_t) kFft * 2, 0.f);
    std::vector<double> acc[kit::kNumDrums];
    int scanCount[kit::kNumDrums] {}, scanModeV = 0, hitRead = 0;
    bool scanning = false;
    double scanStarted = 0;
    std::vector<imp::Engine::HitEv> pending, recent;

    std::array<std::array<std::atomic<float>, macros::kMaxTargets>, macros::kNumMacros> depth {};
    std::array<std::atomic<float>, macros::kMaxTargets> effNorm {};
    std::array<juce::RangedAudioParameter*, macros::kMaxTargets> targetParams {};
    juce::RangedAudioParameter* macroParams[macros::kNumMacros] {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ImpactProcessor)
};
