#pragma once
#include "PluginProcessor.h"
#include "ScalableEditor.h"
#include "BinaryData.h"

namespace tmui
{
// colours
const juce::Colour kPlate { 0xff12161b }, kPanel { 0xff07090c }, kLine { 0xff2b333d }, kText { 0xffe8eef5 }, kDim { 0xff93a1b0 }, kSoft { 0xffc4cfdb },
                   kOrange { 0xffff6a1a }, kAmber { 0xffff8a3c }, kYellow { 0xffffc21a }, kGreen { 0xff39e07a }, kRed { 0xffe53b2b };

struct Fonts
{
    Fonts();
    juce::Font stencil (float h) const { return juce::Font (juce::FontOptions (stencilTf).withHeight (h)); }
    juce::Font mono (float h) const { return juce::Font (juce::FontOptions (monoTf).withHeight (h)); }
    juce::Font semi (float h) const { return juce::Font (juce::FontOptions (semiTf).withHeight (h)); }
    juce::Font bold (float h) const { return juce::Font (juce::FontOptions (boldTf).withHeight (h)); }
    juce::Typeface::Ptr stencilTf, monoTf, semiTf, boldTf;
};

// double-click a value to type it: a small field over it; Return or clicking away sets it, Escape leaves it
inline void typeIn (juce::Component& host, juce::Rectangle<int> area, const juce::String& now, const Fonts& f, std::function<void (const juce::String&)> done)
{
    auto* ed = new juce::TextEditor();
    host.addAndMakeVisible (ed); ed->setBounds (area);
    ed->setFont (f.mono (17.0f)); ed->setJustification (juce::Justification::centred);
    ed->setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff0d1218)); ed->setColour (juce::TextEditor::textColourId, juce::Colour (0xffffc21a));
    ed->setColour (juce::TextEditor::outlineColourId, juce::Colour (0xffff8a3c)); ed->setColour (juce::TextEditor::focusedOutlineColourId, juce::Colour (0xffff8a3c));
    ed->setColour (juce::TextEditor::highlightColourId, juce::Colour (0x66ff6a1a));
    ed->setText (now, false); ed->selectAll();
    auto finished = std::make_shared<bool> (false);
    juce::Component::SafePointer<juce::TextEditor> safe (ed);
    auto finish = [safe, finished, done] (bool take)
    {
        if (*finished || safe == nullptr) return;
        *finished = true;
        const auto text = safe->getText();
        juce::MessageManager::callAsync ([safe] { delete safe.getComponent(); });
        if (take) done (text);
    };
    ed->onReturnKey = [finish] { finish (true); };
    ed->onEscapeKey = [finish] { finish (false); };
    ed->onFocusLost = [finish] { finish (true); };
    ed->grabKeyboardFocus();
}
// the number in what was typed ("72 %", "-3.5", "+24 st")
inline float typedNumber (const juce::String& t) { return t.retainCharacters ("0123456789.,-").replaceCharacter (',', '.').getFloatValue(); }

class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    explicit LookAndFeel (const Fonts& f);
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle, juce::Slider&) override;
    void drawTooltip (juce::Graphics&, const juce::String&, int w, int h) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String&, juce::Point<int>, juce::Rectangle<int>) override;
    void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;
    juce::Font getPopupMenuFont() override { return fonts.semi (17.0f); }
    const Fonts& fonts;
};

// a segmented button: lit orange when on
struct Seg : juce::TextButton { Seg (const juce::String& t = {}) : juce::TextButton (t) { setClickingTogglesState (false); } };

// the launch scene: sky, pad, gantry, rocket, flame, smoke, the count and the zero animations
class Scene : public juce::Component
{
public:
    Scene (TMinusProcessor&, const Fonts&);
    void paint (juce::Graphics&) override;
    void tick (double now);                         // the editor's timer: a new frame
    void preview (int mode) { previewMode = mode; previewStart = clock; }
    bool previewing() const { return previewStart >= 0; }
    // what the panel needs from the frame
    int modeNow = tminus::Build; double thrust = 0; bool flipped = false;
private:
    void paintRocket (juce::Graphics&, const tminus::Scene&, float baseY, float cx);
    TMinusProcessor& proc; const Fonts& fonts;
    tminus::Scene sc; std::string count = "T\xe2\x80\x93--.-", countLabel = "SET A DROP AT THE DAW'S CURSOR", status = "STANDBY", next = "NO DROPS YET";
    double clock = 0, previewStart = -1; int previewMode = 0; bool still = false;
};

// the big red button: SET DROP
class BigRed : public juce::Button
{
public:
    BigRed() : juce::Button ("SET DROP") { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paintButton (juce::Graphics&, bool over, bool down) override;
    float flash = 0;
    bool altDown = false;
    void mouseDown (const juce::MouseEvent& e) override { altDown = e.mods.isAltDown(); juce::Button::mouseDown (e); }
};

class MarkerList;

// one drop marker: its bar and time; open, its MODE, HOLD and AT ZERO
class MarkerRow : public juce::Component, public juce::SettableTooltipClient
{
public:
    MarkerRow (TMinusProcessor&, const Fonts&, MarkerList&);
    void set (int index, const tminus::Marker&, bool open, const tminus::Position&, bool isNext);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    int wantedHeight() const { return open ? 128 : 38; }
private:
    TMinusProcessor& proc; const Fonts& fonts; MarkerList& list;
    int index = 0; tminus::Marker m; bool open = false, isNext = false; juce::String barText, timeText;
    Seg modeB[3], holdB[3], zeroB[3]; juce::TextButton remove { "REMOVE" };
};

class MarkerList : public juce::Component
{
public:
    MarkerList (TMinusProcessor&, const Fonts&);
    void refresh (const tminus::Position&, int nextIndex);
    void resized() override;
    void paint (juce::Graphics&) override;
    void toggle (int index);
private:
    TMinusProcessor& proc; const Fonts& fonts;
    juce::Viewport view; juce::Component content;
    juce::OwnedArray<MarkerRow> rows;
};

// the seven stages: each one's curve against THRUST and its DEPTH (drag a lane up or down; double-click: the mission's)
class Lanes : public juce::Component, public juce::SettableTooltipClient
{
public:
    Lanes (TMinusProcessor& p, const Fonts& f) : proc (p), fonts (f) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void modifierKeysChanged (const juce::ModifierKeys&) override;
    juce::String getTooltip() override;            // each stage its own help (so it also shows again moving from one stage to the next)
    double thrust = 0; int mode = 0;
    static const char* paramOf (int lane);
    static float maxOf (int lane);
    static float minOf (int lane);
private:
    int laneAt (int x) const;
    TMinusProcessor& proc; const Fonts& fonts;
    int hover = -1, dragging = -1; float dragStart = 0; bool bending = false;
};

// a readout under the right column: drag up or down to change it (KEY: click for the list)
class Readout : public juce::Component, public juce::SettableTooltipClient
{
public:
    Readout (TMinusProcessor& p, const Fonts& f, const char* id, const char* label) : proc (p), fonts (f), paramId (id), name (juce::String::fromUTF8 (label)) { setMouseCursor (paramId == "key" || paramId == "toneWave" || paramId == "slope" || paramId == "echoTime" ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::UpDownResizeCursor); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
private:
    TMinusProcessor& proc; const Fonts& fonts; juce::String paramId, name; float start = 0;
};
}

class TMinusUI : public juce::Component, private juce::Timer, private juce::ValueTree::Listener
{
public:
    explicit TMinusUI (TMinusProcessor&);
    ~TMinusUI() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    std::function<void()> onSizeChange;           // the editor around it rescales when the drawer opens or closes
private:
    void timerCallback() override;
    void setDrawer (bool open);
    juce::TextButton drawerB;
    void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree&) override { listDirty = true; }
    void valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree&, int) override { listDirty = true; }
    void valueTreePropertyChanged (juce::ValueTree& t, const juce::Identifier& id) override { if (t.hasType ("MARKER") || id == juce::Identifier ("openMarker")) listDirty = true; }
    void valueTreeRedirected (juce::ValueTree&) override { listDirty = true; }
    void setDrop();
    void showHelpMenu();
    void applyPrefs();

    TMinusProcessor& proc;
    tmui::Fonts fonts; tmui::LookAndFeel lnf { fonts };
    tmui::Scene scene; tmui::BigRed bigRed; tmui::MarkerList list; tmui::Lanes lanes;
    tmui::Readout riseR { proc, fonts, "rise", "RISE" }, keyR { proc, fonts, "key", "KEY" }, noiseR { proc, fonts, "noise", "NOISE" }, toneR { proc, fonts, "tone", "TONE" }, panR { proc, fonts, "noisePan", "PAN" }, waveR { proc, fonts, "toneWave", "WAVE" }, detuneR { proc, fonts, "detune", "DETUNE" }, slopeR { proc, fonts, "slope", "SLOPE" },
                   startR { proc, fonts, "riseStart", "RISER START" }, followR { proc, fonts, "noiseFilter", "FOLLOWS FILTER" }, echoR { proc, fonts, "echo", "ECHO" }, echoTimeR { proc, fonts, "echoTime", "ECHO TIME" };
    juce::Component missionArea;
    void showMissionMenu();
    void saveUserPreset();
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    juce::Slider thrust; std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> thrustAtt;
    juce::TextButton preview { "PREVIEW ZERO" }, prevB { "<" }, nextB { ">" }, abB { "A" }, undoB { "UNDO" }, helpB { "?" }, peakB { "PEAK GUARD" }, lowB { "LOW GUARD" }, powerB;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> peakAtt, lowAtt, powerAtt;
    juce::TooltipWindow tips { this, 700 };
    juce::String message; juce::Colour messageColour; double messageUntil = 0, flashStart = -10;
    bool listDirty = true; int lastNext = -2;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TMinusUI)
};

class TMinusEditor : public ScalableEditor<TMinusUI>
{
public:
    explicit TMinusEditor (TMinusProcessor& p) : ScalableEditor<TMinusUI> (p) {}
};
