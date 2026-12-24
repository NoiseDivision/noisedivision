#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginProcessor.h"
#include "ScalableEditor.h"

// CHROME look: a flat slate plate, smooth dark modules raised on it, a recessed glass display, chrome knob caps.
// One font family for all text (Rajdhani) and one for every number (JetBrains Mono).
namespace ch
{
const juce::Colour bg (0xff2b3038), plateTop (0xff1e2126), plateMid (0xff15171b), plateBot (0xff111316), glass (0xff07090b), well (0xff0f1115),
                   ink (0xfff2f4f7), text (0xffdfe3e8), soft (0xffc3c9d0), dim (0xffaab2bb), faint (0xff6b737d), track (0xff2a2f36), grid (0xff1b1f25),
                   accent (0xff8fd3ff), grey (0xff9aa3ad), live (0xfff1dcc0), steelHi (0xff3a4049), steelLo (0xff262b32), onHi (0xfff1f3f5), onLo (0xffaab1b9);

struct Fonts
{
    Fonts();
    ~Fonts();
    juce::Typeface::Ptr medium, semi, bold, mono, monoBold;
    juce::Image logo, cap, capShadow;
    static Fonts& get();
    // Rajdhani: letter-spacing is given in pixels like the design (CSS letter-spacing)
    juce::Font raj (float h, float spacingPx = 0.0f, int weight = 700) const
    {
        auto tf = weight >= 700 ? bold : weight >= 600 ? semi : medium;
        return juce::Font (juce::FontOptions (tf).withHeight (h * 1.18f)).withExtraKerningFactor (spacingPx / (h * 1.18f));
    }
    juce::Font monoF (float h, bool b = false) const { return juce::Font (juce::FontOptions (b ? monoBold : mono).withHeight (h * 1.2f)); }
};
juce::Colour sliceColour (int i);
juce::Colour lfoColour (int i);
// text lifted off the plate (a dark edge under it and a soft shadow)
void raisedText (juce::Graphics&, const juce::String&, const juce::Font&, juce::Colour, juce::Rectangle<float>, juce::Justification = juce::Justification::centredLeft);
void plate (juce::Graphics&, juce::Rectangle<float>);
void wellBox (juce::Graphics&, juce::Rectangle<float>, float radius = 4.0f);
void steel (juce::Graphics&, juce::Rectangle<float>, bool on, bool hover = false, float alpha = 1.0f);
void chromeKnob (juce::Graphics&, juce::Point<float> centre, float norm, bool bipolar, juce::Colour arc, float alpha = 1.0f);
juce::String sliceName (int axis, int numSlices, int i);
juce::String sliceShort (int axis, int numSlices, int i);
}

class ShearUI;

// knob: chrome cap on a thin arc, label and value beside it or under it
class Knob : public juce::Slider, public juce::DragAndDropTarget
{
public:
    enum Layout { Beside, Under };
    Knob (ShearProcessor&, const juce::String& id, const juce::String& label, Layout, bool bipolar = false);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragEnter (const SourceDetails&) override { dropHover = true; repaint(); }
    void itemDragExit (const SourceDetails&) override { dropHover = false; repaint(); }
    void itemDropped (const SourceDetails&) override;
    juce::Rectangle<int> valueArea() const;
    void startTyping();
    juce::Point<float> centre() const { return layout == Beside ? juce::Point<float> (24.0f, getHeight() * 0.5f) : juce::Point<float> (getWidth() * 0.5f, 24.0f); }
    bool modulated = false;
    void setLabel (const juce::String& l) { if (label != l) { label = l; repaint(); } }
    void setParam (const juce::String& id);      // re-bind (the slices' knobs follow the slice slot)
    juce::Colour colour = ch::accent;
    std::function<juce::String()> textOverride;
    juce::String paramId;
    Layout layout;
private:
    ShearProcessor& proc;
    juce::String label; bool bipolar;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
    bool dropHover = false; int ringLfo = -1; float ringStart = 0, ringY = 0;
};

// a number you drag (MOVE's DEPTH, SPEED, SMOOTH)
class DragValue : public juce::Slider, public juce::DragAndDropTarget
{
public:
    DragValue (ShearProcessor&, const juce::String& id, const juce::String& label);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragEnter (const SourceDetails&) override { dropHover = true; repaint(); }
    void itemDragExit (const SourceDetails&) override { dropHover = false; repaint(); }
    void itemDropped (const SourceDetails&) override;
    bool dropHover = false;
    void setLabel (const juce::String& l) { if (label != l) { label = l; repaint(); } }
    std::function<juce::String()> textOverride;
private:
    ShearProcessor& proc; juce::String paramId, label;
    juce::AudioProcessorValueTreeState::SliderAttachment att;
};

// steel button: sets a choice parameter to one value, or toggles a bool
class PButton : public juce::Component, public juce::SettableTooltipClient
{
public:
    PButton (ShearProcessor&, const juce::String& id, int value, const juce::String& text, float fontPx = 14.0f, bool mono = false);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    bool isOn() const;
    void setText (const juce::String& t) { if (text != t) { text = t; repaint(); } }
    bool enabledLook = true;
    std::function<void()> onClick;            // used instead of the parameter when set
    std::function<bool()> onOverride;
    juce::String paramId; int value;
private:
    ShearProcessor& proc; juce::String text; float fontPx; bool mono;
};

// a stepped strip: -4 .. +4 octaves, drag sideways or click a step
class StepBar : public juce::Slider, public juce::DragAndDropTarget
{
public:
    StepBar (ShearProcessor&, const juce::String& id, const juce::String& label);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDropped (const SourceDetails&) override;
private:
    juce::Rectangle<float> track() const { return { 44, 4, (float) getWidth() - 44 - 58, (float) getHeight() - 8 }; }
    ShearProcessor& proc; juce::String paramId, label;
    juce::AudioProcessorValueTreeState::SliderAttachment att;
};

// level strip in a slice: drag sideways
class LevelBar : public juce::Slider, public juce::DragAndDropTarget
{
public:
    LevelBar (ShearProcessor&, const juce::String& id);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragEnter (const SourceDetails&) override { dropHover = true; repaint(); }
    void itemDragExit (const SourceDetails&) override { dropHover = false; repaint(); }
    void itemDropped (const SourceDetails&) override;
    bool dropHover = false;
    void setParam (const juce::String& id);
    juce::Colour colour = ch::accent;
private:
    ShearProcessor& proc; juce::String paramId;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
};

// the HEAT BAND: two handles on one strip
class HeatBand : public juce::Component
{
public:
    explicit HeatBand (ShearProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
private:
    float xOf (float hz) const;
    float hzAt (float x) const;
    ShearProcessor& proc; juce::RangedAudioParameter *lo, *hi; int dragging = -1;
};

// one slice: name, its type (click for the list), four knobs, level
class SlicePanel : public juce::Component
{
public:
    SlicePanel (ShearProcessor&, int index);
    std::function<void (int)> onEditCurve;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void refresh();
    void mouseMove (const juce::MouseEvent&) override { repaint (menuRect().toNearestInt().expanded (2)); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    int index;
private:
    juce::Rectangle<float> menuRect() const;
    void showSliceMenu();
    juce::Rectangle<float> typeBox;
    ShearProcessor& proc;
    Knob drive, chr, bias, mix;
    LevelBar level;
    PButton solo, mute;
    int shownType = -1, shownAxis = -1, shownN = -1; juce::String shownRange;
};

// the glass display: the split (by axis) on the left, the scope on the right
class Display : public juce::Component, public juce::DragAndDropTarget
{
public:
    explicit Display (ShearProcessor&);
    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragMove (const SourceDetails& d) override { hoverCut = cutAt (d.localPosition.toFloat()); repaint(); }
    void itemDragExit (const SourceDetails&) override { hoverCut = -1; repaint(); }
    void itemDropped (const SourceDetails&) override;
    bool editorOpen = false;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void tick();                 // called by the UI timer: takes the newest audio
private:
    void paintBand (juce::Graphics&, juce::Rectangle<float>);
    void paintTexture (juce::Graphics&, juce::Rectangle<float>);
    void paintPolarity (juce::Graphics&, juce::Rectangle<float>);
    void paintTime (juce::Graphics&, juce::Rectangle<float>);
    void paintScope (juce::Graphics&, juce::Rectangle<float>);
    float bandX (float hz) const;
    float timeX (float ms) const;
    int cutAt (juce::Point<float>) const;
    juce::String cutParam (int cut) const;
    float modCut (const juce::String& param) const;   // where an LFO has moved a cut to (its value)
    juce::Rectangle<float> tabRect (int i) const;
    int numTabs() const;

    ShearProcessor& proc;
    static constexpr int kFft = 4096;
    juce::dsp::FFT fft { 12 };
    std::vector<float> inSnap = std::vector<float> (shr::Engine::kRing), outSnap = std::vector<float> (shr::Engine::kRing);
    std::vector<float> fftBuf = std::vector<float> (kFft * 2), win = std::vector<float> (kFft);
    std::vector<float> specIn = std::vector<float> (560, -120.0f), specOut = std::vector<float> (560, -120.0f), tmpDb = std::vector<float> (560, -120.0f);
    float specTop = -6.0f;   // the BAND view's top in dB: follows the loudest part of the spectrum so it always fits
    struct Col { float in, mx, mn, s0, s1, s2; int hit; };
    std::vector<Col> cols = std::vector<Col> (shr::Columns::kN);
    int colsWrite = 0;
    float inDb = -120, outDb = -120;
    int dragCut = -1, hoverCut = -1;
    float polEnvShown = 0.0f;
};

class FilterPanel : public juce::Component
{
public:
    explicit FilterPanel (ShearProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void refresh();
private:
    void computeResponse();
    ShearProcessor& proc;
    PButton hz, key, pre, post, on[5];
    Knob cutoff, morph, spread, res, drive, mix;
    juce::Rectangle<float> typeBox, view;
    std::vector<float> respL, respR, wave;
    juce::String respFor;
    int onLeft = 200;
};

class ResonatePanel : public juce::Component
{
public:
    explicit ResonatePanel (ShearProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void refresh();
private:
    juce::Rectangle<float> tabRect (int i) const { return { 14.0f + i * 102.0f, 13, 100, 24 }; }
    ShearProcessor& proc;
    Knob feedback, decay, tone, pitch;
    PButton autoKey, midi, free, thru;
    // CARRIER (for the MOD types)
    PButton cSrc[5], cShape[4], cSide[2], wType[5], wPlace[2];
    StepBar oct;
    DragValue semi, fine, hz, wDepth, wRatio;
    juce::Rectangle<float> keyBox;
    juce::String shownKey;
public:
    int tab = 0;     // 0 RESONATE, 1 CARRIER
    void showTab (int t);
};

class OutputPanel : public juce::Component
{
public:
    explicit OutputPanel (ShearProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    ShearProcessor& proc;
    PButton match, linear, clip;
    HeatBand heat;
    Knob tilt, dyn, glue, mix, out;
    PButton glueBus, glueOtt;
};

// the modulation sources: LFO (four, with shapes), ENV (two envelope followers), MACRO (four knobs).
// Drag a tab or a handle onto any control.
class LfoPanel : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit LfoPanel (ShearProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void showSourceMenu (int src);
    void refresh();
    void showView (int v);
    std::function<void (bool)> onEditor;   // open / close the LFO editor
    bool editorOpen = false;
    int view = 0;                          // 0 LFO, 1 ENV, 2 MACRO
private:
    juce::Rectangle<float> tabRect (int i) const;        // LFO tabs
    juce::Rectangle<float> envRect (int e) const;
    juce::Rectangle<float> macroHandle (int k) const;
    juce::Rectangle<float> viewTab (int v) const { return { 14.0f + v * 62.0f, 13, 60, 24 }; }
    int sourceAt (juce::Point<float>) const;              // which source a press starts a drag from (-1: none)
    ShearProcessor& proc;
    struct Ctl
    {
        Ctl (ShearProcessor&, int i);
        PButton beats, hz, free, sync, retrig, one, bi;
        DragValue div, rate, phase, smooth;
    };
    std::unique_ptr<Ctl> ctl[lfo::kLfos];
    struct EnvCtl
    {
        EnvCtl (ShearProcessor&, int e);
        PButton input, side;
        DragValue att, rel, gain;
    };
    std::unique_ptr<EnvCtl> envCtl[shr::kEnvs];
    std::unique_ptr<Knob> macro[shr::kMacros];
    int downSource = -1; bool dragging = false;
};

// the shape editor: opens over the display
// the EQ: four points on a curve over the display (low shelf, two bells, high shelf). Drag a point: frequency and
// gain; wheel on a bell: its width; double-click: back to 0 dB. PRE boosts what goes into the distortion, POST shapes the result
class EqEditor : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit EqEditor (ShearProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    std::function<void()> onClose;
    static bool active (ShearProcessor&);      // ON, and some band away from 0 dB
private:
    juce::Rectangle<float> area() const { return { 14, 40, (float) getWidth() - 28, 140 }; }
    juce::Rectangle<float> closeBox() const { return { (float) getWidth() - 14 - 26, 9, 26, 22 }; }
    float xOf (float hz) const;
    float hzOf (float x) const;
    float yOf (float db) const;
    float dbOf (float y) const;
    juce::Point<float> nodePos (int k) const;
    int nodeAt (juce::Point<float>) const;
    ShearProcessor& proc;
    PButton on, pre, post;
    int drag = -1, hover = -1;
};

class LfoEditor : public juce::Component
{
public:
    explicit LfoEditor (ShearProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void tick();
    std::function<void()> onClose;
    void editLfo();                // shape editor for the LFOs
    void editCurve (int slice);    // the same editor for a slice's DRAW curve
    bool curveMode = false; int curveSlice = 0;
private:
    lfo::Shape getTarget() const;
    void setTarget (const lfo::Shape&);
    juce::Rectangle<float> area() const { return { 14, 40, (float) getWidth() - 28, 138 }; }
    juce::Point<float> toScreen (float x, float y) const { auto a = area(); return { a.getX() + x * a.getWidth(), a.getBottom() - y * a.getHeight() }; }
    juce::Point<float> toShape (juce::Point<float> p) const { auto a = area(); return { juce::jlimit (0.0f, 1.0f, (p.x - a.getX()) / a.getWidth()), juce::jlimit (0.0f, 1.0f, (a.getBottom() - p.y) / a.getHeight()) }; }
    int pointAt (juce::Point<float>) const;
    int segmentAt (juce::Point<float>) const;
    float snapX (float x, bool free) const;
    float snapY (float y, bool free) const;
    void commit();
    void showShapeMenu();
    void saveShapeDialog();
    void tool (int which);
    float evalShown (float x) const;
    juce::Rectangle<float> tabBox (int i) const { return { 14.0f + i * 26.0f, 9, 24, 22 }; }
    juce::Rectangle<float> nameBox() const { return { 124, 9, 186, 22 }; }
    juce::Rectangle<float> toolBox (int i) const { return { 318.0f + i * 48.0f, 9, 46, 22 }; }
    juce::Rectangle<float> closeBox() const { return { (float) getWidth() - 36, 9, 22, 22 }; }
    juce::Rectangle<float> gridBox() const { return { 52, 185, 74, 20 }; }
    juce::Rectangle<float> freezeBox() const { return { (float) getWidth() - 96, 185, 82, 20 }; }

    ShearProcessor& proc;
    lfo::Shape shape; int shownSerial = -1, shownLfo = -1;
    lfo::RandomGen shownGen; int genSerial = -1;
    int dragPoint = -1, bendSeg = -1, hoverPoint = -1; float bendStart = 0, bendY = 0;
    std::unique_ptr<juce::AlertWindow> dialog;
};

class PresetBox : public juce::Component
{
public:
    explicit PresetBox (ShearProcessor&);
    ~PresetBox() override { if (dialog != nullptr) dialog->setLookAndFeel (nullptr); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
private:
    void step (int delta);
    void showMenu();
    void saveDialog();
    ShearProcessor& proc;
    std::unique_ptr<juce::AlertWindow> dialog;
};

class HelpOverlay : public juce::Component
{
public:
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { setVisible (false); }
};

// menus, tooltips and dialogs in the same fonts and colours as the rest
class ShearLook : public juce::LookAndFeel_V4
{
public:
    ShearLook();
    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;
    juce::Font getPopupMenuFont() override;
    juce::Font getAlertWindowTitleFont() override;
    juce::Font getAlertWindowMessageFont() override;
    juce::Font getAlertWindowFont() override;
    juce::Font getTextButtonFont (juce::TextButton&, int) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String&, juce::Point<int>, juce::Rectangle<int>) override;
    void drawTooltip (juce::Graphics&, const juce::String&, int w, int h) override;
};

class ShearUI : public juce::Component, public juce::DragAndDropContainer, private juce::Timer
{
public:
    explicit ShearUI (ShearProcessor&);
    ~ShearUI() override;
    bool keyPressed (const juce::KeyPress&) override;
    void mouseDown (const juce::MouseEvent&) override;   // (heard from every child: starts an undo step)
    void openCurve (int slice);
    void drawBackdrop (juce::Graphics&);
    void resized() override;
private:
    void timerCallback() override;
    void layoutSlices();
    juce::SharedResourcePointer<ch::Fonts> fonts;    // first: the fonts outlive everything that draws with them
    ShearLook look;
    ShearProcessor& proc;
    PresetBox preset;
    PButton abA, abB, os2, os4, os8, osLow, delta, help, undoB, redoB, dice;
    PButton axisBtn[shr::kAxes];
    PButton sliceBtn[4];
    Display display;
    std::unique_ptr<SlicePanel> slices[shr::kMaxSlices];
    FilterPanel filter;
    ResonatePanel resonate;
    OutputPanel output;
    LfoPanel move;
    LfoEditor lfoEditor;
    EqEditor eqEditor;
    PButton eqB;
    std::vector<Knob*> allKnobs;
    int shownModSerial = -1;
    HelpOverlay helpOverlay;
    juce::TooltipWindow tips { this, 700 };
    int shownAxis = -1, shownN = -1;
    int slowTick = 0;   // this window's own count (a shared one let one of two open windows skip its slow updates for good)
    juce::String shownPreset;
    int shownSel = -1;
};

class ShearEditor : public ScalableEditor<ShearUI>
{
public:
    explicit ShearEditor (ShearProcessor& p) : ScalableEditor<ShearUI> (p) {}
};
