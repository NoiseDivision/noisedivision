#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "MergeEngine.h"
#include <atomic>
#include <memory>

// MERGE: an instrument. Drop up to 8 drum samples in; they're fused (MergeEngine.h) into one compound,
// which plays from MIDI (C3 at its own pitch) and can be exported as a WAV.
class MergeProcessor : public juce::AudioProcessor, private juce::AudioProcessorValueTreeState::Listener
{
public:
    MergeProcessor();
    ~MergeProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "MERGE"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- layers (message thread)
    struct LayerView { bool used = false, missing = false, mute = false, flipInvert = false, generated = false; int part = 0; juce::String path, name, sym; float gainDb = 0, nudgeMs = 0, tune = 0, lengthMs = 0; };
    int addLayer (const juce::File&);                     // the slot, or -1 (full, or not audio)
    mg::Edit layerEdit (int slot) const;                  // a layer's own shaping (EDIT)
    void setLayerEdit (int slot, const mg::Edit&);
    bool layerEdited (int slot) const;
    int addSub();                                         // a generated sub layer (one at most): the slot, or -1
    bool hasSub() const;
    void removeLayer (int slot);
    LayerView layer (int slot) const;
    int numLayers() const;
    enum Field { Gain, Nudge, Tune, Flip, Mute, Part };
    void setLayer (int slot, Field, float value);
    void setLead (int slot);
    static juce::String symbolFor (const juce::String& fileName);

    // ---- the compound
    std::shared_ptr<const mg::Result> latest() const { const juce::ScopedLock l (resultLock); return result; }
    int renderCount() const { return renders.load(); }
    bool rendering() const { return dirty.load() || busy.load(); }
    void requestRender();
    void renderNow();                                    // blocking (tests)
    bool exportWav (const juce::File&) const;
    void audition (float velocity = 0.9f) { auditionVel.store (velocity); }

    juce::AudioProcessorValueTreeState apvts;
    juce::AudioFormatManager formats;
    std::atomic<float> outPeak { 0.0f };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void parameterChanged (const juce::String&, float) override { requestRender(); }
    mg::Settings settings() const;
    void doRender();
    void tidy();
    bool loadInto (mg::Layer&, const juce::File&);

    // the layers and what renders them
    mutable juce::CriticalSection layerLock;
    std::array<std::unique_ptr<mg::Layer>, mg::kMaxLayers> slots;
    class Renderer;
    std::unique_ptr<Renderer> renderer;
    std::atomic<bool> dirty { false }, busy { false };
    std::atomic<double> lastRequest { 0.0 };
    std::atomic<int> renders { 0 };
    std::atomic<double> hostRate { 48000.0 };

    mutable juce::CriticalSection resultLock;
    std::shared_ptr<const mg::Result> result;

    // the audio side: the compound being played, swapped in without blocking
    struct Sample : juce::ReferenceCountedObject { juce::AudioBuffer<float> audio; double rate = 48000; using Ptr = juce::ReferenceCountedObjectPtr<Sample>; };
    juce::SpinLock sampleLock;
    Sample::Ptr playing, pending;
    juce::ReferenceCountedArray<Sample> keep;            // every published compound, freed by the renderer once nothing plays it
    struct Voice { Sample::Ptr s; double pos = 0, step = 1; float gain = 0; bool on = false; int age = 0; };
    std::atomic<float>* pVel = nullptr;
    std::array<Voice, 16> voices;
    int ageCounter = 0;
    std::atomic<float> auditionVel { -1.0f };
    void startVoice (int note, float vel);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MergeProcessor)
};
