#pragma once
#include "PluginProcessor.h"
#include "MergeLookAndFeel.h"
#include "ScalableEditor.h"

// a value you drag (slowly: the whole range takes ~600 px, Shift for 10x finer), type in, or reset
// (Alt-click). The small value boxes type on double-click; the knobs reset on double-click and type
// when their value under them is double-clicked.
class FineSlider : public juce::Slider
{
public:
    FineSlider() { setVelocityBasedMode (false); setSliderSnapsToMousePosition (false); }
    void setDefault (double d) { def = d; setDoubleClickReturnValue (true, d, juce::ModifierKeys::altModifier); getProperties().set ("default", d); }
    void setFormat (std::function<juce::String (double)> f) { format = std::move (f); }
    juce::String getTextFromValue (double v) override { return format ? format (v) : juce::Slider::getTextFromValue (v); }
    double getValueFromText (const juce::String&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void startTyping (juce::Component* host = nullptr, juce::Rectangle<int> area = {});   // host: where the box goes (default: on the slider)
    float pixelsForRange = 600.0f;
    bool doubleClickResets = false;
private:
    void finishTyping (bool apply);
    std::function<juce::String (double)> format;
    std::unique_ptr<juce::TextEditor> typing;
    double def = 0, acc = 0; float lastY = 0; bool dragging = false;
};

// a small labelled value (the layers' GAIN / TUNE / NUDGE, the bands' ATTACK / SUSTAIN)
class DragValue : public FineSlider
{
public:
    DragValue (const juce::String& label, double lo, double hi, double step, double d, std::function<juce::String (double)> fmt)
    {
        setSliderStyle (juce::Slider::LinearBarVertical);
        setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        setRange (lo, hi, step);
        setValue (d, juce::dontSendNotification);
        setDefault (d); setFormat (std::move (fmt));
        getProperties().set ("label", label);
    }
};

// a spot that turns a double-click into an action (the value under a knob: type it in)
class DoubleClickSpot : public juce::Component, public juce::SettableTooltipClient
{
public:
    std::function<void()> onDoubleClick;
    void mouseDoubleClick (const juce::MouseEvent&) override { if (onDoubleClick) onDoubleClick(); }
};

class MergeUI;

// one specimen (a layer) in the list on the left
class SpecimenRow : public juce::Component, public juce::SettableTooltipClient
{
public:
    SpecimenRow (MergeProcessor&, MergeLookAndFeel&, int slot);
    void refresh (const MergeProcessor::LayerView&, const mg::Result*, bool isLead, bool react);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
private:
    MergeProcessor& proc; MergeLookAndFeel& lnf; const int slot;
    MergeProcessor::LayerView view; bool lead = false, react = true;
    std::vector<float> wave; float offsetMs = 0; bool flipped = false;
    juce::TextButton flip { juce::String::fromUTF8 ("\xc3\x98") }, mute { "M" }, remove { "x" };
    DragValue gain, tune, nudge;
    juce::Rectangle<int> tileArea () const;
};

class MergeUI : public juce::Component, public juce::FileDragAndDropTarget, public juce::DragAndDropContainer, private juce::Timer
{
public:
    explicit MergeUI (MergeProcessor&);
    ~MergeUI() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dropping = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dropping = false; repaint(); }

    static constexpr int kW = 1280, kH = 880;

private:
    void timerCallback() override;
    void layoutRows();
    void addFiles();
    void exportFile();
    void showOwnerMenu (int band);
    void showKeyMenu();
    void resetParams (std::initializer_list<juce::String> ids);
    void setHelp (bool on);
    void paintChamber (juce::Graphics&);
    void paintCompound (juce::Graphics&);
    void paintAssay (juce::Graphics&);
    void paintShaper (juce::Graphics&);
    float xToHz (float x) const; float hzToX (float f) const;

    MergeProcessor& proc;
    MergeLookAndFeel lnf;
    juce::Image logo, hex;
    std::unique_ptr<juce::TooltipWindow> tips;
    std::unique_ptr<juce::PropertiesFile> settingsFile;
    std::unique_ptr<juce::FileChooser> chooser;

    juce::OwnedArray<SpecimenRow> rows;
    juce::TextButton addBtn { "+ ADD SPECIMEN \xc2\xb7 DROP A SAMPLE" }, react { "REACT" }, exportBtn { "EXPORT WAV" }, dragBtn { "DRAG TO DAW" },
                     testBtn { "TEST HIT" }, helpBtn { "?" }, keyBtn { "KEY" }, assayReset { "RESET" }, shaperReset { "RESET" };
    std::unique_ptr<juce::ButtonParameterAttachment> reactA;
    struct Knob { FineSlider s; DoubleClickSpot valueSpot; std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> a; juce::String name; };
    Knob catalyst, focus, tail, output, mAtk, mPump, mSus, mSpeed;
    juce::TextButton clipBtn { "CLIP" };
    std::unique_ptr<juce::ButtonParameterAttachment> clipA;
    std::unique_ptr<DragValue> clipCeil, clipSoft;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> clipCeilA, clipSoftA;
    std::unique_ptr<DragValue> atk[mg::kBands], sus[mg::kBands];
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> atkA[mg::kBands], susA[mg::kBands];

    std::shared_ptr<const mg::Result> res;
    int seenRender = -1, dragMarker = -1, hoverMarker = -1;
    bool dropping = false, dragOut = false;
    juce::String status;
};

class MergeEditor : public ScalableEditor<MergeUI>
{
public:
    explicit MergeEditor (MergeProcessor& p) : ScalableEditor (p) {}
};
