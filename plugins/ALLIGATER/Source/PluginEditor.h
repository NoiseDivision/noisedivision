#pragma once
#include "PluginProcessor.h"
#include "ScalableEditor.h"
#include <functional>
#include <complex>

namespace agui
{
using R = juce::Rectangle<float>;

// the two looks: near-black with bone curves, and warm bone with ink curves (alligator greens and gold in both)
struct Theme
{
    juce::Colour ground, panel, panel2, line, edge, edge2, fine, tip, laneSel, laneBg, chipOn, text, soft, muted, dim, accent, onAccent;
    juce::Colour lane[ag::kLanes], band[ag::kBands];
    static const Theme& get (bool light);
};

struct Fonts
{
    Fonts();
    juce::Font head (float h) const { return juce::Font (juce::FontOptions (bold).withHeight (h)); }
    juce::Font body (float h) const { return juce::Font (juce::FontOptions (regular).withHeight (h)); }
    juce::Font semi (float h) const { return juce::Font (juce::FontOptions (semibold).withHeight (h)); }
    juce::Font mono (float h) const { return juce::Font (juce::FontOptions (monoFace).withHeight (h)); }
    juce::Typeface::Ptr bold, regular, semibold, monoFace;
};

class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    explicit LookAndFeel (const Fonts& f) : fonts (f) { setDefaultSansSerifTypeface (f.regular); }
    void use (const Theme&);
    juce::Font getPopupMenuFont() override { return fonts.body (15.0f); }
    void drawTooltip (juce::Graphics&, const juce::String&, int w, int h) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String&, juce::Point<int>, juce::Rectangle<int>) override;
private:
    const Fonts& fonts; const Theme* th = nullptr;
};

// The whole window at its design size (1200 x 780; 940 with the MORE drawer open). ScalableEditor scales it.
class AlligaterUI : public juce::Component, public juce::TooltipClient, private juce::Timer
{
public:
    explicit AlligaterUI (AlligaterProcessor&);
    ~AlligaterUI() override;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMove (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    bool keyPressed (const juce::KeyPress&) override;
    juce::String getTooltip() override;
    std::function<void()> onSizeChange;

    // ---- for the tests and the pictures
    void setDrawer (bool open);
    void setLight (bool light) { proc.setPref ("light", light); lnf.use (theme()); repaint(); }
    void selectLane (int l) { proc.setPref ("lane", l); sel.clear(); repaint(); }
    void selectBand (int b) { proc.setPref ("band", b); sel.clear(); repaint(); }
    void setOverview (bool on) { proc.setPref ("overview", on); repaint(); }
    void setTool (int t) { proc.setPref ("tool", t); }
    void typePointValue (int idx) { if (idx >= 0 && idx < (int) cur().pts.size()) { selectPoints ({ idx }); typePoint (4); } }   // (the point menu's "Type its value")
    void selectPoints (std::vector<int> idx) { sel = std::move (idx); primary = sel.empty() ? -1 : sel.back(); repaint(); }
    void zoomTo (double start, double length) { zoomOn = true; zs = start; zl = length; repaint(); }
    const std::vector<int>& selection() const { return sel; }
    int slot() const { return ag::slotOf (pattern(), band(), lane()); }
    // the editor's geometry (design pixels), so tests can click on points
    R editorArea() const { return { 28, 250, 860, 380 }; }
    static R tileOf (int lane) { const float w = (860.0f - 5 * 8.0f) / 6.0f; return { 28 + lane * (w + 8.0f), 180, w, 60 }; }
    static int laneOfTile (float x) { return juce::jlimit (0, 5, (int) ((x - 28) / ((860.0f - 5 * 8.0f) / 6.0f + 8.0f))); }
    static constexpr int kShapes = 16;
    static R palOf (int k) { const float w = (860.0f - 15 * 4.0f) / 16.0f; return { 28 + k * (w + 4.0f), 638, w, 34 }; }
    static R ovStrip() { return { 38, 258, 840, 110 }; }                                   // BANDS: the splits over the spectrum
    static R ovRow (int b) { return { 38, 376 + (b - 1) * 84.0f, 840, 78 }; }            // BANDS: a band's curve
    float xOf (double t) const; float yOf (float v) const; double tOf (float x) const; float vOf (float y) const;

    struct Item { int kind = 0; R r; juce::String label; std::function<juce::String()> text; std::function<bool()> on; std::function<void()> click; juce::String dragId, tip; std::function<void()> right; juce::String sub; };
    const std::vector<Item>& items() { layout(); return its; }

private:
    void timerCallback() override;
    void layout();
    const Theme& theme() const { return Theme::get ((bool) proc.pref ("light", false)); }
    int lane() const { return juce::jlimit (0, ag::kLanes - 1, (int) proc.pref ("lane", 0)); }
    int band() const { int b = juce::jlimit (0, ag::kBands - 1, (int) proc.pref ("band", 0)); return b; }
    int pattern() const { return juce::roundToInt (proc.param ("pattern")); }
    int tool() const { return juce::jlimit (0, 5, (int) proc.pref ("tool", 0)); }
    bool overview() const { return (bool) proc.pref ("overview", false); }
    const ag::Shape& cur() const { return proc.curve (slot()); }
    double gridStep() const;
    juce::String gridName() const;
    double snapT (double t, bool free) const;
    double viewStart() const { return zoomOn ? zs : 0.0; }
    double viewLen() const { return zoomOn ? zl : cur().len; }
    void clampView();

    // drawing
    void drawHeader (juce::Graphics&);
    void drawItem (juce::Graphics&, const Item&);
    void drawEditor (juce::Graphics&);
    void drawOverview (juce::Graphics&);
    void drawLanes (juce::Graphics&);
    void drawPalette (juce::Graphics&);
    void drawScope (juce::Graphics&, R plot, double v0, double vl);
    void drawSpectrum (juce::Graphics&, R strip);
    static const char* shapeName (int k);
    ag::Shape shapeFor (int k, double len, bool preview) const;
    void drawRight (juce::Graphics&);
    void drawInspector (juce::Graphics&, R);
    void drawOutput (juce::Graphics&, R);
    void drawDrawer (juce::Graphics&);
    juce::Path curvePath (const ag::Shape&, R area, double v0, double vl, bool fill, double poleBeats = 0) const;   // (poleBeats > 0: as SMOOTH plays it)
    double poleOf (int band, int lane) const { return ag::laneInBand (band, lane) ? ag::smoothPoleBeats (proc.param (AlligaterProcessor::smId (band, lane))) : 0.0; }
    juce::String valueText (const juce::String& id) const;
    juce::String pointValueText (float v) const;

    // the editor
    int pointAt (juce::Point<float>) const;
    int handleAt (juce::Point<float>) const;
    void editorDown (const juce::MouseEvent&);
    void editorDrag (const juce::MouseEvent&);
    void editorUp (const juce::MouseEvent&);
    void commit();
    void deleteSelected();
    void nudge (double dt, float dv);
    void pointMenu (int idx);
    void laneMenu();
    void shapesMenu();
    void gridMenu();
    void lengthMenu();
    void setLength (double beats);
    void applyShape (int which);
    void typeIn (R box, juce::String now, std::function<void (juce::String)> done);
    void typeParam (const Item&);
    void typePoint (int field);
    void presetMenu();
    void patternMenu (int p);

    AlligaterProcessor& proc;
    Fonts fonts;
    LookAndFeel lnf { fonts };
    juce::TooltipWindow tips { this, 700 };
    juce::Image logoBone, logoInk;
    std::vector<Item> its;

    // editing
    std::vector<int> sel; int primary = -1;
    enum Drag { None, Points, Handle, Box, Paint, Line, Erase, Param, Xover, Pending } drag = None;
    ag::Shape orig, work;
    juce::Point<float> down; double downT = 0; float downV = 0; int handleSeg = -1; float handleC0 = 0; bool handleRising = true;
    juce::String dragId; float dragStart = 0;
    bool zoomOn = false; double zs = 0, zl = 8;
    juce::Point<float> mouse() const { return getMouseXYRelative().toFloat(); }
    float scopeScale = 1.0f;                               // the scope's height: follows the loudest slice
    std::vector<float> specInDb, specOutDb;                // the spectrum, smoothed over time
    std::vector<std::complex<double>> specA, specB;        // its working buffers
};
} // namespace agui

class AlligaterEditor : public ScalableEditor<agui::AlligaterUI>
{
public:
    explicit AlligaterEditor (AlligaterProcessor& p) : ScalableEditor<agui::AlligaterUI> (p) {}
};
