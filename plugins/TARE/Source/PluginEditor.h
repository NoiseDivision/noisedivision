#pragma once
#include "PluginProcessor.h"

namespace tui
{
struct Palette { juce::Colour ground, card, line, edge, ink, muted, tube, acc, onAcc, disp, warn; };
inline Palette light() { return { juce::Colour (0xffEFEDE8), juce::Colour (0xffFFFFFF), juce::Colour (0xffDEDAD2), juce::Colour (0xffCFCAC0), juce::Colour (0xff1B1D1F), juce::Colour (0xff5C6168),
                                  juce::Colour (0xffF7F6F2), juce::Colour (0xffD2451E), juce::Colour (0xffFFFFFF), juce::Colour (0xff1B1D1F), juce::Colour (0xffFFB59E) }; }
inline Palette dark()  { return { juce::Colour (0xff101113), juce::Colour (0xff1A1C1F), juce::Colour (0xff2D3035), juce::Colour (0xff3D4148), juce::Colour (0xffF1EFEA), juce::Colour (0xffA6ABB2),
                                  juce::Colour (0xff23262A), juce::Colour (0xffFF7A4D), juce::Colour (0xff141516), juce::Colour (0xff0A0B0C), juce::Colour (0xffFFB59E) }; }

struct Fonts
{
    juce::Typeface::Ptr medium, semi, bold, mono, monoSemi;
    Fonts();
    juce::Font ui (float h, int weight = 1, float kern = 0.0f) const { return juce::Font (juce::FontOptions (weight == 2 ? bold : (weight == 1 ? semi : medium)).withHeight (h)).withExtraKerningFactor (kern); }
    juce::Font num (float h, bool heavy = false) const { return juce::Font (juce::FontOptions (heavy ? monoSemi : mono).withHeight (h)); }
};

struct Shared { Palette pal = light(); Fonts fonts; };

// A flat button: outlined when off, filled with the ink colour when on.
struct Tog : juce::Button
{
    Shared& sh; float textSize = 12.0f; bool accent = false;
    Tog (Shared& s, const juce::String& text) : juce::Button (text), sh (s) { setButtonText (text); setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paintButton (juce::Graphics&, bool over, bool down) override;
};

// A named value you drag up and down. Double-click: its default. Shift: fine steps.
struct Field : juce::Component, juce::SettableTooltipClient
{
    Shared& sh; juce::RangedAudioParameter& prm; juce::ParameterAttachment att; juce::String label, shown, prefix; float from = 0; std::function<void()> onDouble; bool rightAlign = false, big = false, toRight = false, toCentre = false;
    Field (Shared& s, juce::AudioProcessorValueTreeState& st, const juce::String& id, const juce::String& lab);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { from = prm.getValue(); att.beginGesture(); }
    void mouseDrag (const juce::MouseEvent& e) override { att.setValueAsPartOfGesture (prm.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, from - (float) e.getDistanceFromDragStartY() * (e.mods.isShiftDown() ? 0.0008f : 0.004f)))); }
    void mouseUp (const juce::MouseEvent&) override { att.endGesture(); }
    void mouseDoubleClick (const juce::MouseEvent&) override { if (onDouble) onDouble(); else att.setValueAsCompleteGesture (prm.convertFrom0to1 (prm.getDefaultValue())); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override { att.setValueAsCompleteGesture (prm.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, prm.getValue() + (w.deltaY > 0 ? 0.01f : -0.01f)))); }
};

// A thin track with a round thumb.
struct Slide : juce::Component, juce::SettableTooltipClient
{
    Shared& sh; juce::RangedAudioParameter& prm; juce::ParameterAttachment att; float v = 0; bool fromCentre = false;
    Slide (Shared& s, juce::AudioProcessorValueTreeState& st, const juce::String& id);
    void paint (juce::Graphics&) override;
    void set (const juce::MouseEvent& e) { att.setValueAsPartOfGesture (prm.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, ((float) e.x - 9.0f) / juce::jmax (1.0f, (float) getWidth() - 18.0f)))); }
    void mouseDown (const juce::MouseEvent& e) override { att.beginGesture(); set (e); }
    void mouseDrag (const juce::MouseEvent& e) override { set (e); }
    void mouseUp (const juce::MouseEvent&) override { att.endGesture(); }
    void mouseDoubleClick (const juce::MouseEvent&) override { att.setValueAsCompleteGesture (prm.convertFrom0to1 (prm.getDefaultValue())); }
};

// BANDS: the tree. Five bars, the lows at the bottom and the top on top, each as wide as its band. Drag a bar sideways for
// its width; drag the frequency between two bars up or down to move that split. What the phase floor holds back is hatched.
struct TreeView : juce::Component, juce::SettableTooltipClient
{
    Shared& sh; TareProcessor& proc; int dragBand = -1, dragSplit = -1; float splitFrom = 0;
    TreeView (Shared& s, TareProcessor& p) : sh (s), proc (p) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    static constexpr float kCx = 170.0f, kUnit = 46.0f, kRow = 20.0f;           // kUnit: half the bar at 100 %
    float rowTop (int band) const { return (float) getHeight() - (float) (band + 1) * kRow + 1.0f; }
    int bandAt (float y) const { return juce::jlimit (0, tw::kBands - 1, (int) (((float) getHeight() - y) / kRow)); }
    juce::RangedAudioParameter* prm (const juce::String& id) const { return proc.apvts.getParameter (id); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent& e) override { setMouseCursor (e.x < 64 ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::LeftRightResizeCursor); }
};

// PEAK: how much higher TARE leaves the peaks over the loudness, last 10 s (what comes in after TRIM against what goes out
// before GAIN; see PeakChange.h). It counts BASS MONO, BANDS, the cuts, PAN, WIDTH and the rest. Red over 0.5 dB.
struct PeakReadout : juce::Component, juce::SettableTooltipClient
{
    Shared& sh; TareProcessor& proc; explicit PeakReadout (Shared& s, TareProcessor& p) : sh (s), proc (p) {}
    void paint (juce::Graphics& g) override
    {   const bool ok = proc.engine.meters.peakOk.load(); const float d = proc.engine.meters.peakDb.load();
        g.setColour (sh.pal.muted); g.setFont (sh.fonts.ui (11.0f, 1, 0.12f)); g.drawText ("PEAK", 0, 0, 60, getHeight(), juce::Justification::centredLeft, false);
        const juce::String v = ! ok ? juce::String ("--.-") : (d >= 0.05f ? "+" : (d <= -0.05f ? juce::String::fromUTF8 ("\xe2\x88\x92") : juce::String())) + juce::String (std::abs (d), 1) + " dB";
        g.setColour (ok && d > 0.5f ? sh.pal.warn : sh.pal.ink); g.setFont (sh.fonts.num (12.0f)); g.drawText (v, 60, 0, getWidth() - 60, getHeight(), juce::Justification::centredRight, false); }
};

// Everything in the window, drawn at 960 x 668 and scaled as a whole.
class UI : public juce::Component, private juce::Timer
{
public:
    static constexpr int kW = 960, kH = 668;
    explicit UI (TareProcessor&);
    ~UI() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void setHelp (bool on);
    juce::String noteText() const;                 // (also read by the tests)
    juce::String flipText() const;
    juce::String matchText() const;
    void drawDiff (juce::Graphics&) const;
    Shared sh;
private:
    void timerCallback() override;
    void applyLook();
    void presetMenu();
    void stepPreset (int by);
    void card (juce::Graphics&, juce::Rectangle<int>) const;
    void label (juce::Graphics&, const juce::String&, int x, int y, int w = 200) const;
    void drawDial (juce::Graphics&, juce::Rectangle<float>) const;
    void drawBalance (juce::Graphics&, juce::Rectangle<float>) const;

    TareProcessor& proc; juce::Path logo;
    Tog prev, presetBtn, next, ab, undo, help, look;
    Tog mPeak, mVu, mLufs, tareBtn;
    Tog modeBal, modeStereo, polL, polR, swap, mono, mute, dc;
    Tog bassOn, bSum, bLeft, bRight, bAligned, bShelf, hear, bandsBtn, treeBtn;
    Tog monL, monR, monMono, monSide, dim;
    Tog apply, roleOff, roleBefore, roleAfter, hold, hearDiffBtn, pairBtn, muteStop;
    Field target, trim, gain, bassHz, bassDepth, lowCut, highCut, delay, floorF;
    Slide pan, width;
    TreeView tree; PeakReadout peakR;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> atts;
    std::unique_ptr<juce::TooltipWindow> tips;
    float needle = 0, shownLevel = -120, tiltNow = 0, bubble = 0, bubbleX = 0, lean = -1, inBar = 0, outBar = 0, levL = -120, levR = -120; bool helpOn = false; int shownPreset = -1;
};
}

class TareEditor : public juce::AudioProcessorEditor
{
public:
    explicit TareEditor (TareProcessor&);
    ~TareEditor() override;
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (ui.sh.pal.ground); }
    tui::UI ui;
private:
    TareProcessor& proc; bool ready = false;
};
