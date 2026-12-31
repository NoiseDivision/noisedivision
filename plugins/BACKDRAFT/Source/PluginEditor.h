#pragma once
#include "PluginProcessor.h"

// The window: cold and dark where the air is drawn in, fire at the drop. Drawn at 940 x 640 and scaled.
class BackdraftUI : public juce::Component, public juce::FileDragAndDropTarget, public juce::SettableTooltipClient, private juce::Timer
{
public:
    static constexpr int kW = 940, kH = 640;
    explicit BackdraftUI (BackdraftProcessor&);
    ~BackdraftUI() override { stopTimer(); }
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { fileOver = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { fileOver = false; repaint(); }
    void filesDropped (const juce::StringArray&, int, int) override;
    void keepSize (double k) { proc.apvts.state.setProperty ("size", k, nullptr); }   // (saved with the project)
    void showLane (int k) { lane = k; repaint(); }
    void showFx (int k) { fx = k; repaint(); }
    void pullNow() { timerCallback(); }

private:
    using R = juce::Rectangle<float>;
    struct Knob { juce::String id; R r; const char* name; const char* tip; };
    struct Seg { juce::String id; R r; juce::StringArray names; const char* tip; };
    void timerCallback() override;
    void makePeaks();
    const Knob* knobAt (juce::Point<float>) const; const Seg* segAt (juce::Point<float>) const;
    void drawKnob (juce::Graphics&, const Knob&); void drawSeg (juce::Graphics&, const Seg&);
    void button (juce::Graphics&, R, const juce::String&, bool strong, bool enabled = true);
    float dropX() const; float laneX (float u) const; float laneY (float v) const;   // u: 0 start of the riser, 1 the drop
    // what can be grabbed on the line: 0 start, 1 drop, 10 + i a dot of the user's own, 100 + s the bend of stretch s; + kAfter: the same on the line after the drop
    static constexpr int kAfter = 1000; bool hasAfter() const; float span (bool after) const; float lineX (bool after, float u) const;   // u: 0..1 before the drop, beats after it
    int slot (bool after) const { return lane + (after ? bd::kLanes : 0); } juce::String endId (int which) const;
    bd::Lane laneNow (bool after) const; float laneU (bool after, float x) const; std::vector<int> handles() const;
    struct Stretch { float x0, a, x1, b, bend; }; Stretch stretch (const bd::Lane&, int s, float end) const;
    void addDot (juce::Point<float>); void removeDot (int which);
    juce::Point<float> handle (int which) const;
    int handleAt (juce::Point<float>) const;
    juce::String laneText (float v) const; juce::String tipAt (juce::Point<float>) const;
    void load(); void exportFile();
    void text (juce::Graphics&, const juce::Font&, const juce::String&, R, juce::Colour, juce::Justification j = juce::Justification::centredLeft);
    juce::Colour sky (float u) const;                              // dark to fire

    BackdraftProcessor& proc; juce::Typeface::Ptr monoT, monoB, headT, headM;
    juce::Font mono (float h) const { return juce::Font (juce::FontOptions (monoT).withHeight (h)); }
    juce::Font bold (float h) const { return juce::Font (juce::FontOptions (monoB).withHeight (h)); }
    juce::Font head (float h) const { return juce::Font (juce::FontOptions (headT).withHeight (h)); }
    std::vector<Knob> knobs; std::vector<Seg> segs;
    int fx = bd::Phaser;                                           // the effect the EFFECTS card shows
    juce::String fxSwap (const juce::String& id) const { return id.startsWith ("fx?") ? BackdraftProcessor::fxId (fx, id.substring (3).toRawUTF8()) : id; }
    int lane = bd::Filter, seen = -1; std::shared_ptr<const bd::Result> shown; std::shared_ptr<const BackdraftProcessor::Sample> shownSample;
    std::vector<float> peaks, small; bool fileOver = false, dragOut = false;
    std::vector<bd::Dot> dragDots;
    juce::String dragId; float dragStart = 0; int dragHandle = -1, dragTrim = -1; juce::Point<float> down, hover { -1, -1 };
    std::unique_ptr<juce::FileChooser> chooser; std::unique_ptr<juce::Drawable> logo;                           // shapes, sharp at any size
};

class BackdraftEditor : public juce::AudioProcessorEditor
{
public:
    explicit BackdraftEditor (BackdraftProcessor&);
    void resized() override;
    BackdraftUI& ui() { return view; }
private:
    bool ready = false; BackdraftUI view; juce::TooltipWindow tips { this, 600 };
};
