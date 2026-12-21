#pragma once
#include "PluginProcessor.h"
#include "BruntLogo.h"
#include <BinaryData.h>

// The BRUNT window: flat, in the colours of the logo (paper, ink, one accent). A black screen shows one hit, with two lines of dots to draw on it.
namespace tui
{
// The colours. paper: the panel. text: the ink on it. brass: the accent (yellow; deeper on the light panel so it still reads). inset: the screens. The first row changes with the theme.
inline juce::Colour paper { 0xfff4f1ea }, text { 0xff111111 }, muted { 0xff6b675f }, soft { 0xff3a3834 }, hair { 0xffd6d1c5 }, brass { 0xfff0b400 }, brassText { 0xff8f6500 }, inset { 0xff111111 };
const juce::Colour blue { 0xff4dbcff }, amber { 0xffff8f1f }, after { 0xffffd23f }, scrText { 0xffd8d3c8 }, scrMuted { 0xff8f8b83 };      // on the screens, the same in both themes
inline bool darkTheme = false;
void setTheme (bool dark);

struct Fonts
{
    juce::Typeface::Ptr semi = juce::Typeface::createSystemTypefaceFor (BinaryData::BarlowCondensedSemiBold_ttf, BinaryData::BarlowCondensedSemiBold_ttfSize);
    juce::Typeface::Ptr mono = juce::Typeface::createSystemTypefaceFor (BinaryData::IBMPlexMonoRegular_ttf, BinaryData::IBMPlexMonoRegular_ttfSize);
};
inline Fonts& fonts() { static Fonts f; return f; }
inline juce::Font mono (float h, float kern = 0.0f) { return juce::Font (juce::FontOptions (fonts().mono).withHeight (h)).withExtraKerningFactor (kern); }
inline juce::Font cond (float h, float kern = 0.14f) { return juce::Font (juce::FontOptions (fonts().semi).withHeight (h)).withExtraKerningFactor (kern); }

juce::Path cut (juce::Rectangle<float>, float corner);

// a flat push button with two cut corners: an outline at rest, solid ink when on
class Plate : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Plate (juce::String t) : label (std::move (t)) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    std::function<void()> onClick; juce::String label; bool on = false; juce::Colour accent = brass; bool keepAccent = false, quiet = false;   // keepAccent: a bar in the accent colour along the bottom (the two line buttons). quiet: a less important button, in grey.
    void set (bool v) { if (on != v) { on = v; repaint(); } }
    void setLabel (const juce::String& t) { if (label != t) { label = t; repaint(); } }
    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override { over = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { over = false; repaint(); }
    void mouseDown (const juce::MouseEvent&) override { down = true; repaint(); }
    void mouseUp (const juce::MouseEvent& e) override { down = false; repaint(); if (e.mouseWasClicked() && contains (e.getPosition()) && onClick) onClick(); }
private:
    bool over = false, down = false;
};

// the light/dark switch
class ThemeSwitch : public juce::Component, public juce::SettableTooltipClient
{
public:
    ThemeSwitch() { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    std::function<void()> onClick;
    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override { over = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { over = false; repaint(); }
    void mouseUp (const juce::MouseEvent& e) override { if (e.mouseWasClicked() && onClick) onClick(); }
private:
    bool over = false;
};

// the preset screen: a black strip with cut corners
class Screen : public juce::Component, public juce::SettableTooltipClient
{
public:
    Screen() { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    std::function<void()> onClick; juce::String label;
    void setLabel (const juce::String& t) { if (label != t) { label = t; repaint(); } }
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent& e) override { if (e.mouseWasClicked() && onClick) onClick(); }
};

// a knob for one parameter: a solid disc with a pointer, and a ring that fills with the accent
class Knob : public juce::Component, public juce::SettableTooltipClient
{
public:
    Knob (BruntProcessor& p, const char* id, juce::String name, bool big) : proc (p), prm (*p.apvts.getParameter (id)), pid (id), title (std::move (name)), isBig (big) { setMouseCursor (juce::MouseCursor::UpDownResizeCursor); }
    void tick() { const float v = prm.getValue(); if (v != shown) { shown = v; repaint(); } }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { proc.undo.beginNewTransaction(); start = prm.getValue(); prm.beginChangeGesture(); }
    void mouseDrag (const juce::MouseEvent& e) override { prm.setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, start - (float) e.getDistanceFromDragStartY() * (e.mods.isShiftDown() ? 0.001f : 0.005f))); }
    void mouseUp (const juce::MouseEvent&) override { prm.endChangeGesture(); }
    void mouseDoubleClick (const juce::MouseEvent&) override { prm.setValueNotifyingHost (prm.getDefaultValue()); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override { prm.setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, prm.getValue() + w.deltaY * 0.25f)); }
private:
    BruntProcessor& proc; juce::RangedAudioParameter& prm; juce::String pid, title; bool isBig; float shown = -1, start = 0;
};

// the window onto one hit
class View : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit View (BruntProcessor& p) : proc (p) { setOpaque (true); }
    void tick();
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent& e) override { const int was = hoverDot, wb = hoverBand; find (e.position, hoverBand, hoverDot); if (! inside || was != hoverDot || wb != hoverBand) { inside = true; repaint(); } }
    void mouseEnter (const juce::MouseEvent&) override { inside = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { inside = false; hoverDot = -1; repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { dragDot = -1; }
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void setFrozen (bool f) { frozen = f; if (! f) seenTotal = -1; }
    void step (int by);
    void setAverage (bool a) { average = a; seenTotal = -1; dirty = true; }
    void relearn() { proc.engine.forget(); have = false; seenTotal = -1; shownNo = 0; repaint(); }
    bool frozen = false, average = false; int band = 0;     // band: the line being worked on (0 low, 1 high)
    int shows = 0;                                          // what is drawn: 0 the whole sound, 1 the low band, 2 the high band (each before and after)
    void show (int what) { shows = what; if (what > 0) band = what - 1; dirty = true; repaint(); }
    void setSplit (bool on) { splitOn = on; shows = 0; band = on ? 0 : 2; hoverDot = dragDot = -1; dirty = true; repaint(); }   // off: one line (band 2) for the whole sound
    juce::String hitText() const;
private:
    float xOf (float ms) const { return 8.0f + (ms + (float) tw::kPreMs) / (float) (tw::kSpanMs + tw::kPreMs) * ((float) getWidth() - 16.0f); }
    float msOf (float x) const { return (x - 8.0f) / ((float) getWidth() - 16.0f) * (float) (tw::kSpanMs + tw::kPreMs) - (float) tw::kPreMs; }
    float yOf (float db) const { return (float) getHeight() * 0.5f - db * dbPx(); }
    float dbPx() const { return ((float) getHeight() * 0.5f - 24.0f) / 16.0f; }
    void find (juce::Point<float>, int& b, int& d) const;
    void load (int index);
    void render();
    BruntProcessor& proc; std::vector<float> hit, shaped, inLo, inHi, outLo, outHi, scratchA;   /* the kept hit and its redraw (whole), and both taken apart for the views */  bool have = false, dirty = false, inside = false, splitOn = true; float peak = 1;     // (splitOn: set from the parameter on the first tick)
    int seenTotal = -1, shownNo = 0, hoverDot = -1, hoverBand = 0, dragDot = -1; tw::Settings last; bool lastValid = false;
    juce::Path pRec, pAfter;
};
} // namespace tui

struct BruntLook : juce::LookAndFeel_V4
{
    BruntLook() { apply(); }
    void apply();                                           // takes the colours of the current theme
    juce::Font getPopupMenuFont() override { return tui::mono (13.0f); }
    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override { return tui::fonts().mono; }
};

class BruntUI : public juce::Component
{
public:
    explicit BruntUI (BruntProcessor&);
    ~BruntUI() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void tick();
    void setDrawer (bool open);
    void setHelp (bool on);
    void setDark (bool dark);
    std::function<void()> onDrawer;
    tui::View& hitView() { return view; }
    static constexpr int kW = 880, kH = 440, kDrawer = 150;
private:
    void paintBackground (juce::Graphics&, float scale);
    void presetMenu(); void stepPreset (int by);
    void savePreset();
    BruntProcessor& proc; BruntLook look; juce::Image back; float backScale = 0; bool backDrawer = false, backDark = false, shownDark = false, shownSplit = true, drawer = false;
    tui::Screen preset; tui::ThemeSwitch themeBtn;
    tui::Plate save { "SAVE" }, ab { "A / B" }, undoBtn { "UNDO" }, deltaBtn { "DELTA" }, help { "?" }, more { "MORE" }, frozenBtn { "FROZEN" }, liveBtn { "LIVE" }, prev { "<" }, next { ">" }, presetPrev { "<" }, presetNext { ">" }, avg { "AVERAGE" }, relearn { "RELEARN" },
               fullBtn { "FULL" }, lowBtn { "LOW" }, highBtn { "HIGH" }, trigBtn { "IN: ALL" }, aheadBtn { "AHEAD 2 ms" }, matchBtn { "MATCH" }, splitBtn { "SPLIT 180 Hz" };
    std::unique_ptr<tui::Plate> hits[3], clips[3], starts[3], solos[4];
    tui::View view; tui::Knob punch, air, split, sense, mix, out, ceiling;
    std::unique_ptr<juce::TooltipWindow> tips; std::unique_ptr<juce::PropertiesFile> settings;
    juce::String hitLabel, peakLabel; int quiet = 0;
};

class BruntEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit BruntEditor (BruntProcessor&);
    void resized() override;
    void refresh() { ui.tick(); }
    BruntUI& content() { return ui; }
private:
    void timerCallback() override { ui.tick(); }
    void fit (double scale);
    BruntProcessor& proc; BruntUI ui; bool ready = false;
    static constexpr double kMin = 0.6, kMax = 2.0;
};
