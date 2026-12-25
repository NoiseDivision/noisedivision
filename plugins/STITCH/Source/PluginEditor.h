#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

namespace sui
{
struct Pal
{
    juce::Colour paper { 0xffF2EEE4 }, card { 0xffFBF8F1 }, ink { 0xff16244A }, muted { 0xff6B7489 }, line { 0xffD9D3C4 },
                 thread { 0xffC8402F }, soft { 0xffE7E1D3 };
};
struct Fonts
{
    Fonts();
    juce::Font body (float h) const { return juce::Font (juce::FontOptions (medium).withHeight (h)); }
    juce::Font semi (float h) const { return juce::Font (juce::FontOptions (semiT).withHeight (h)); }
    juce::Font bold (float h) const { return juce::Font (juce::FontOptions (boldT).withHeight (h)); }
    juce::Font mono (float h) const { return juce::Font (juce::FontOptions (monoT).withHeight (h)); }
    juce::Typeface::Ptr medium, semiT, boldT, monoT;
};

// the whole window, drawn at 820 x 470 and scaled
class UI : public juce::Component, private juce::Timer
{
public:
    static constexpr int kW = 820, kH = 470;
    explicit UI (StitchProcessor&);
    ~UI() override { stopTimer(); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMove (const juce::MouseEvent& e) override { hover = e.position; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hover = { -1, -1 }; repaint(); }
    // for the tests: a frame of history without waiting for the timer
    void pullNow() { timerCallback(); }
    void setHelp (bool on) { help = on; repaint(); }
private:
    void timerCallback() override;
    struct Col { float outTp = -120, inTp = -120, fixDb = 0; int fixes = 0; };
    static constexpr int kCols = 600;                  // 20 s at 30 frames a second
    std::vector<Col> hist = std::vector<Col> (kCols); int head = 0;
    float inHold = -120, outHold = -120; int holdAge = 0; int lastFixes = 0;
    StitchProcessor& proc; Pal pal; Fonts fonts; juce::Image logo;
    bool help = false; juce::Point<float> hover { -1, -1 };
    juce::String dragId; float dragStart = 0; juce::Point<float> down;
    juce::Rectangle<float> rKnob (int k) const;      // 0 CEILING, 1 LENGTH
    juce::Rectangle<float> rLink() const, rDelta() const, rHelp() const, rFixes() const;
    void knob (juce::Graphics&, int k);
    void toggle (juce::Graphics&, juce::Rectangle<float>, const juce::String&, bool on);
    void readout (juce::Graphics&, juce::Rectangle<float>, const juce::String& label, const juce::String& value, const juce::String& sub, bool alarm);
};
}

class StitchEditor : public juce::AudioProcessorEditor
{
public:
    explicit StitchEditor (StitchProcessor&);
    void resized() override;
    sui::UI& ui() { return view; }
private:
    sui::UI view;
};
