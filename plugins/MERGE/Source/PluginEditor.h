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

// one of a layer's envelopes, drawn over the layer's own loudness: a line through points you add (double-click), drag,
// and remove (double-click). Time runs on a square-root scale, so the first milliseconds get room.
class EnvView : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit EnvView (MergeLookAndFeel& l) : lnf (l) {}
    // (a dot that is being dragged stays held while the same line is shown again, which happens after every change)
    void set (mg::Env* e, float restValue, int kindOf, bool live) { if (e != env || kindOf != kind || ! live) grab = -1; env = e; rest = restValue; kind = kindOf; active = live; repaint(); }
    void setShape (const std::vector<float>& s, float ms) { shape = s; span = juce::jlimit (60.0f, 4000.0f, ms); repaint(); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { grab = -1; repaint(); }
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent& e) override { const int h = pointAt (e.position); if (h != hover) { hover = h; repaint(); } }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    std::function<void()> onChange;
    juce::String valueText (float v) const;
    juce::String hint() const;
private:
    juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().reduced (8, 8); }
    float xOf (float ms) const { const auto p = plot(); return p.getX() + p.getWidth() * std::sqrt (juce::jlimit (0.0f, 1.0f, ms / span)); }
    float yOf (float v) const { const auto p = plot(); return p.getBottom() - p.getHeight() * juce::jlimit (0.0f, 1.0f, v); }
    float msOf (float x) const { const auto p = plot(); const float u = juce::jlimit (0.0f, 1.0f, (x - p.getX()) / p.getWidth()); return u * u * span; }
    float vOf (float y) const { const auto p = plot(); return juce::jlimit (0.0f, 1.0f, (p.getBottom() - y) / p.getHeight()); }
    int pointAt (juce::Point<float>) const;
    MergeLookAndFeel& lnf; mg::Env* env = nullptr; float rest = 1.0f, span = 600.0f; int kind = 0, grab = -1, hover = -1; bool active = true;
    std::vector<float> shape;
};

// EDIT: one layer's own shaping, in place of the lower panels while it is open
class LayerEditor : public juce::Component
{
public:
    LayerEditor (MergeProcessor&, MergeLookAndFeel&);
    void open (int slot);
    int slot() const { return layer; }
    void refresh (const mg::Result*);
    void paint (juce::Graphics&) override;
    void resized() override;
    std::function<void()> onClose;
private:
    void load(); void push(); void showTab (int);
    MergeProcessor& proc; MergeLookAndFeel& lnf; int layer = -1, tab = 0; mg::Edit e; MergeProcessor::LayerView view;
    EnvView env;
    juce::TextButton tabs[4], filtType, distType, clearEnv { "CLEAR LINE" }, resetAll { "RESET" }, done { "DONE" };
    std::unique_ptr<DragValue> pan, cutoff, reso, drive, eqLow, eqMid, eqHigh, atk, pump, sus, speed;
};

// one specimen (a layer) in the list on the left
class SpecimenRow : public juce::Component, public juce::SettableTooltipClient
{
public:
    SpecimenRow (MergeProcessor&, MergeLookAndFeel&, int slot);
    void refresh (const MergeProcessor::LayerView&, const mg::Result*, bool isLead, bool react);
    std::function<void (int)> onEdit; bool editing = false;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
private:
    MergeProcessor& proc; MergeLookAndFeel& lnf; const int slot;
    MergeProcessor::LayerView view; bool lead = false, react = true;
    std::vector<float> wave; float offsetMs = 0, matched = 0; bool flipped = false;
    juce::TextButton flip { juce::String::fromUTF8 ("\xc3\x98") }, mute { "M" }, remove { "x" }, part { "ALL" }, edit { "EDIT" };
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
    LayerEditor layerEd { proc, lnf }; juce::String editPath;
    void editLayer (int slot);
    juce::TextButton addBtn { "+ ADD SPECIMEN \xc2\xb7 DROP A SAMPLE" }, react { "REACT" }, exportBtn { "EXPORT WAV" }, dragBtn { "DRAG TO DAW" },
                     testBtn { "TEST HIT" }, helpBtn { "?" }, keyBtn { "KEY" }, assayReset { "RESET" }, shaperReset { "RESET" }, subBtn { "+ SUB" }, matchBtn { "TUNE TO LEAD" };
    std::unique_ptr<juce::ButtonParameterAttachment> matchA;
    std::unique_ptr<DragValue> hand, vel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> handA, velA;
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
