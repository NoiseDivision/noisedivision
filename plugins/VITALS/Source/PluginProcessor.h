#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Engine.h"
#include "Reference.h"
#include "Link.h"

// VITALS: a metering suite. The audio passes through untouched.
class VitalsProcessor : public juce::AudioProcessor
{
public:
    VitalsProcessor();
    ~VitalsProcessor() override;
    void prepareToPlay (double sampleRate, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "VITALS"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}
    void updateTrackProperties (const TrackProperties& p) override { if (p.name.isNotEmpty()) vt::Link::get().setName (engine.linkId, p.name); }
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    vt::Ring ring, sideRing; vt::Meters meters; vt::HostInfo host;
    vt::Engine engine { ring, meters, host };
    juce::ValueTree state { "VITALS" };     // layout, module settings, the strip
    // the strip: a bar docked on the screen edge, always on top. It lives on when the plugin window is closed.
    void setStripOpen (bool open);
    std::function<void (bool)> onStripChanged;   // the standalone: minimise its window while the strip runs
    bool stripOpen() const { return strip != nullptr; }
    std::unique_ptr<juce::Component> strip;
    // SHOT, popped out: a 9:16 window to screen-record for TikTok, Reels and Shorts
    void setShotOpen (bool open);
    bool shotOpen() const { return shotWindow != nullptr; }
    std::unique_ptr<juce::Component> shotWindow;
    // the reference track: analysed in the background, then drawn in the modules that compare well
    void loadReference (const juce::File& f, bool askAboutLayout = true);
    void clearReference();
    vt::RefAnalyser refAnalyser; juce::String refProblem;
    std::function<void()> onReferenceReady;              // the editor asks whether to open the REFERENCE layout
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VitalsProcessor)
};
