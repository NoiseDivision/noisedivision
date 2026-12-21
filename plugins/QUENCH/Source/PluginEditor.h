#pragma once
#include "PluginProcessor.h"
#include <BinaryData.h>

// The QUENCH window: a cast-iron panel, a furnace window that shows the track, and the crucible that is the AMOUNT knob.
namespace qui
{
const juce::Colour text { 0xffefe6d8 }, muted { 0xffb9ab9c }, hot { 0xffff8a2a }, hotText { 0xffffd9a8 }, value { 0xffffb066 }, inset { 0xff0b0908 }, cream { 0xfffff1c4 };

struct Fonts
{
    juce::Typeface::Ptr semi = juce::Typeface::createSystemTypefaceFor (BinaryData::BarlowCondensedSemiBold_ttf, BinaryData::BarlowCondensedSemiBold_ttfSize);
    juce::Typeface::Ptr bold = juce::Typeface::createSystemTypefaceFor (BinaryData::BarlowCondensedBold_ttf, BinaryData::BarlowCondensedBold_ttfSize);
    juce::Typeface::Ptr mono = juce::Typeface::createSystemTypefaceFor (BinaryData::IBMPlexMonoRegular_ttf, BinaryData::IBMPlexMonoRegular_ttfSize);
    juce::Typeface::Ptr monoM = juce::Typeface::createSystemTypefaceFor (BinaryData::IBMPlexMonoMedium_ttf, BinaryData::IBMPlexMonoMedium_ttfSize);
};
inline Fonts& fonts() { static Fonts f; return f; }
inline juce::Font mono (float h, bool medium = false, float kern = 0.0f) { return juce::Font (juce::FontOptions (medium ? fonts().monoM : fonts().mono).withHeight (h)).withExtraKerningFactor (kern); }
inline juce::Font cond (float h, bool bold = false, float kern = 0.1f) { return juce::Font (juce::FontOptions (bold ? fonts().bold : fonts().semi).withHeight (h)).withExtraKerningFactor (kern); }

// value noise that repeats every `period` cells (0 = never), and a few octaves of it
inline float hash2 (int x, int y, int seed) { juce::uint32 h = (juce::uint32) x * 374761393u + (juce::uint32) y * 668265263u + (juce::uint32) seed * 2246822519u; h = (h ^ (h >> 13)) * 1274126177u; h ^= h >> 16; return (float) (h & 0xffffff) / 16777215.0f; }
inline float vnoise (float x, float y, int seed, int period = 0)
{
    const int xi = (int) std::floor (x), yi = (int) std::floor (y); float fx = x - (float) xi, fy = y - (float) yi; fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
    auto at = [&] (int a, int b) { if (period > 0) { a = ((a % period) + period) % period; b = ((b % period) + period) % period; } return hash2 (a, b, seed); };
    const float a = at (xi, yi), b = at (xi + 1, yi), c = at (xi, yi + 1), d = at (xi + 1, yi + 1);
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}
inline float fbm (float x, float y, int seed, int octaves, int period = 0)
{
    float s = 0, a = 1, t = 0; for (int o = 0; o < octaves; ++o) { s += a * vnoise (x, y, seed + o * 17, period); t += a; a *= 0.5f; x *= 2; y *= 2; period *= 2; } return s / t;
}

// the raised iron frame a sunken screen sits in, and the glass over it (shadow along the inside edges, two reflection streaks, a sheen)
inline void drawFrame (juce::Graphics& g, juce::Rectangle<float> r, float t)
{
    g.setColour (juce::Colours::black.withAlpha (0.5f)); g.fillRect (r.expanded (t + 2).translated (0, 4));
    g.setColour (juce::Colours::black); g.fillRect (r.expanded (t + 1)); g.setColour (juce::Colour (0xff2b2420)); g.fillRect (r.expanded (t));
    g.setColour (juce::Colours::white.withAlpha (0.11f)); g.fillRect (r.getX() - t, r.getBottom() + t - 1, r.getWidth() + 2 * t, 1.0f);
    g.setColour (juce::Colours::black.withAlpha (0.7f)); g.fillRect (r.getX() - t, r.getY() - t, r.getWidth() + 2 * t, 1.0f);
}
inline void drawGlass (juce::Graphics& g, juce::Rectangle<float> r, float d)
{
    juce::Graphics::ScopedSaveState ss (g); g.reduceClipRegion (r.toNearestInt());
    const float x = r.getX(), y = r.getY(), w = r.getWidth(), h = r.getHeight();
    auto streak = [&] (float a, float b, float alpha)
    {
        const float lean = h * 0.47f; juce::Path p; p.startNewSubPath (x + w * a, y); p.lineTo (x + w * b, y); p.lineTo (x + w * b - lean, y + h); p.lineTo (x + w * a - lean, y + h); p.closeSubPath();
        g.setGradientFill (juce::ColourGradient (juce::Colour (255, 235, 210).withAlpha (alpha), x + w * a, y, juce::Colour (255, 235, 210).withAlpha (alpha * 0.2f), x + w * b, y, false)); g.fillPath (p);
    };
    streak (0.50f, 0.62f, 0.07f); streak (0.70f, 0.75f, 0.04f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (255, 240, 220).withAlpha (0.12f), x, y, juce::Colours::transparentWhite, x + w * 0.12f, y + h * 0.75f, false)); g.fillRect (r);
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.92f), 0, y, juce::Colours::transparentBlack, 0, y + d * 1.6f, false)); g.fillRect (x, y, w, d * 1.6f);
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.6f), 0, y + h, juce::Colours::transparentBlack, 0, y + h - d * 0.8f, false)); g.fillRect (x, y + h - d * 0.8f, w, d * 0.8f);
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.7f), x, 0, juce::Colours::transparentBlack, x + d * 1.2f, 0, false)); g.fillRect (x, y, d * 1.2f, h);
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.7f), x + w, 0, juce::Colours::transparentBlack, x + w - d * 1.2f, 0, false)); g.fillRect (x + w - d * 1.2f, y, d * 1.2f, h);
}

// a plate button: iron at rest, lit from inside when on
class Plate : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Plate (juce::String t, bool tab = false) : label (std::move (t)), isTab (tab) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    std::function<void()> onClick; juce::String label; bool on = false, isTab = false, sunk = false, leftText = false; juce::Colour textColour = muted;
    void set (bool v) { if (on != v) { on = v; repaint(); } }
    void setLabel (const juce::String& t) { if (label != t) { label = t; repaint(); } }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        if (sunk)
        {   // the preset screen: sunk into the panel, behind glass
            const auto sc = getLocalBounds().toFloat().reduced (4); drawFrame (g, sc, 3); g.setColour (juce::Colour (0xff070605)); g.fillRect (sc);
            g.setFont (mono (11.0f)); g.setColour (hot.withAlpha (0.3f)); g.drawText (label, sc.reduced (9, 0).translated (0, 1).toNearestInt(), juce::Justification::centredLeft);
            g.setColour (hotText); g.drawText (label, sc.reduced (9, 0).toNearestInt(), juce::Justification::centredLeft); drawGlass (g, sc, 4); return;
        }
        else if (on)
        {
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4a2408), 0, 0, juce::Colour (0xff241004), 0, r.getHeight(), false)); g.fillRect (r);
            g.setGradientFill (juce::ColourGradient (juce::Colour (0x00ff7814), r.getCentreX(), r.getCentreY(), juce::Colour (0x66ff7814), r.getCentreX(), 0, false)); g.fillRect (r);
            g.setColour (hot); g.drawRect (r, 1);
        }
        else
        {
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2b2521), 0, 0, juce::Colour (0xff181412), 0, r.getHeight(), false)); g.fillRect (r);
            g.setColour (juce::Colour (0xff453a32)); g.drawRect (r, 1); g.setColour (juce::Colours::white.withAlpha (over ? 0.14f : 0.06f)); g.fillRect (r.reduced (1).withHeight (1));
        }
        g.setColour (on ? hotText : sunk ? hotText : (isTab ? text : textColour)); g.setFont (isTab ? cond (18.0f, false, 0.12f) : mono (12.0f));
        g.drawText (label, getLocalBounds().reduced (leftText ? 10 : 2, 0), leftText ? juce::Justification::centredLeft : juce::Justification::centred, true);
    }
    void mouseEnter (const juce::MouseEvent&) override { over = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { over = false; repaint(); }
    void mouseUp (const juce::MouseEvent& e) override { if (e.mouseWasClicked() && contains (e.getPosition()) && onClick) onClick(); }
private:
    bool over = false;
};

// the furnace window: the level coming in (dark), going out (glowing), what is held back (cooled steel, from the top), the threshold
class Display : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Display (QuenchProcessor& p) : proc (p) { setOpaque (true); }
    void tick() { const auto c = proc.history().count.load(); const float th = proc.inUse (qn::Thresh); if (c != seen || th != shownTh) { seen = c; shownTh = th; repaint(); } }
    float avgGr = 0;                                      // what is held back, averaged over the last two seconds
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent& e) override { drag (e); }
    void mouseDrag (const juce::MouseEvent& e) override { drag (e); }
    void mouseDoubleClick (const juce::MouseEvent&) override { proc.handBack (qn::Thresh); }
    void mouseMove (const juce::MouseEvent& e) override { setMouseCursor (std::abs ((float) e.y - yOf (shownTh)) < 12 ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor); }
    static constexpr float kFloor = -54.0f;
private:
    float plotH() const { return (float) getHeight() - 22.0f; }
    float yOf (float db) const { return plotH() * juce::jlimit (0.0f, 1.0f, db / kFloor); }
    void drag (const juce::MouseEvent& e) { proc.takeOver (qn::Thresh, juce::jlimit (-60.0f, 0.0f, kFloor * (float) e.y / plotH())); }
    QuenchProcessor& proc; juce::uint32 seen = 0; float shownTh = 0;
};

// the crucible: AMOUNT
class Crucible : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Crucible (QuenchProcessor& p);
    void tick();
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { start = proc.param ("amount"); proc.undo.beginNewTransaction(); if (auto* prm = proc.apvts.getParameter ("amount")) prm->beginChangeGesture(); }
    void mouseDrag (const juce::MouseEvent& e) override { proc.setParam ("amount", juce::jlimit (0.0f, 100.0f, start - (float) e.getDistanceFromDragStartY() * (e.mods.isShiftDown() ? 0.08f : 0.45f))); }
    void mouseUp (const juce::MouseEvent&) override { if (auto* prm = proc.apvts.getParameter ("amount")) prm->endChangeGesture(); }
    void mouseDoubleClick (const juce::MouseEvent&) override { proc.setParam ("amount", 50.0f); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override { proc.setParam ("amount", juce::jlimit (0.0f, 100.0f, proc.param ("amount") + w.deltaY * 40.0f)); }
    bool hitTest (int x, int y) override { const float dx = (float) x - (float) getWidth() * 0.5f, dy = (float) y - (float) getHeight() * 0.5f; return dx * dx + dy * dy < (float) (getWidth() * getWidth()) * 0.16f; }
    float amount = 50; bool still = false;                 // (still: for screenshots, nothing random)
private:
    struct Spark { float x, y, vx, vy, life, max; }; struct Bubble { float x, y, r, life, max; };
    void spark (float speed);
    QuenchProcessor& proc; juce::Image molten1, molten2, iron; juce::Random rnd { 11 };
    juce::Image ironAt, haloAt, potAt; float cacheScale = 0; int idle = 0;      // the ring and the glow at the size on screen; the pot's small picture
    std::vector<Spark> sparks; std::vector<Bubble> bubbles; float t = 0, flow = 0, lvl = 0.4f, gr = 0, heat = 0, lastAmount = -1, start = 0;
};

// a small knob in the drawer, with its value and the AUTO | YOURS tag
class SetKnob : public juce::Component, public juce::SettableTooltipClient
{
public:
    SetKnob (QuenchProcessor& p, int setting) : proc (p), s (setting) {}
    void tick() { const bool a = proc.param (QuenchProcessor::autoId (s)) > 0.5f; const float v = a ? proc.inUse (s) : proc.param (QuenchProcessor::settingId (s)); if (a != isAuto || std::abs (v - shown) > 0.004f) { isAuto = a; shown = v; repaint(); } }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent& e) override
    {
        proc.undo.beginNewTransaction(); onTag = tagBox().contains (e.getPosition());
        if (onTag) { if (isAuto) proc.takeOver (s, shown); else proc.handBack (s); return; }
        if (isAuto) proc.takeOver (s, shown);
        start = norm (shown);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (onTag) return;
        auto* prm = proc.apvts.getParameter (QuenchProcessor::settingId (s));
        proc.takeOver (s, prm->convertFrom0to1 (juce::jlimit (0.0f, 1.0f, start - (float) e.getDistanceFromDragStartY() * (e.mods.isShiftDown() ? 0.0012f : 0.006f))));
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override { if (! tagBox().contains (e.getPosition())) proc.handBack (s); }
private:
    float norm (float v) const { return proc.apvts.getParameter (QuenchProcessor::settingId (s))->convertTo0to1 (v); }
    juce::Rectangle<int> tagBox() const { return { getWidth() / 2 - 24, 104, 48, 20 }; }
    QuenchProcessor& proc; int s; bool isAuto = true, onTag = false; float shown = -999, start = 0;
};

// what the detector listens to: a low cut and a bell, each a dot to drag
class Ear : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Ear (QuenchProcessor& p) : proc (p) {}
    void tick() { const float a = proc.param ("scLow"), b = proc.param ("scHz"), c = proc.param ("scDb"), d = proc.param ("scHigh"); if (a != lo || b != hz || c != db || d != hc) { lo = a; hz = b; db = c; hc = d; repaint(); } }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent& e) override
    {
        proc.undo.beginNewTransaction(); const float x = (float) e.x, d0 = std::abs (x - xOf (lo)), d1 = std::abs (x - xOf (hz)), d2 = std::abs (x - xOf (juce::jmin (hc, 19000.0f)));
        which = d0 <= d1 && d0 <= d2 ? 0 : d1 <= d2 ? 1 : 2; mouseDrag (e);
    }
    void mouseDoubleClick (const juce::MouseEvent&) override { if (which == 2) proc.setParam ("scHigh", 20000.0f); else if (which == 1) proc.setParam ("scDb", 0.0f); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        const float f = 20.0f * std::pow (1000.0f, juce::jlimit (0.0f, 1.0f, (float) e.x / (float) getWidth()));
        if (which == 0) proc.setParam ("scLow", juce::jlimit (20.0f, 500.0f, f));
        else if (which == 2) proc.setParam ("scHigh", juce::jlimit (1000.0f, 20000.0f, f));
        else { proc.setParam ("scHz", juce::jlimit (500.0f, 8000.0f, f)); proc.setParam ("scDb", juce::jlimit (-12.0f, 12.0f, (0.5f - (float) e.y / (float) getHeight()) * 36.0f)); }
    }
private:
    float xOf (float f) const { return (float) getWidth() * std::log (f / 20.0f) / std::log (1000.0f); }
    float yOf (float d) const { return (float) getHeight() * (0.5f - d / 36.0f); }
    QuenchProcessor& proc; float lo = 0, hz = 0, db = 99, hc = 0; int which = 0;
};

struct Look : juce::LookAndFeel_V4
{
    Look()
    {
        setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff181412)); setColour (juce::PopupMenu::textColourId, text); setColour (juce::PopupMenu::headerTextColourId, muted);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff4a2408)); setColour (juce::PopupMenu::highlightedTextColourId, hotText);
        setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xff181412)); setColour (juce::TooltipWindow::textColourId, text); setColour (juce::TooltipWindow::outlineColourId, hot);
        setColour (juce::AlertWindow::backgroundColourId, juce::Colour (0xff181412)); setColour (juce::AlertWindow::textColourId, text); setColour (juce::AlertWindow::outlineColourId, hot);
        setColour (juce::TextButton::buttonColourId, juce::Colour (0xff2b2521)); setColour (juce::TextButton::textColourOffId, text);
        setColour (juce::TextEditor::backgroundColourId, inset); setColour (juce::TextEditor::textColourId, text); setColour (juce::TextEditor::outlineColourId, juce::Colour (0xff453a32)); setColour (juce::TextEditor::focusedOutlineColourId, hot);
    }
    juce::Font getPopupMenuFont() override { return mono (13.0f); }
    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override { return fonts().mono; }
};
} // namespace qui

class QuenchUI : public juce::Component
{
public:
    explicit QuenchUI (QuenchProcessor&);
    ~QuenchUI() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void tick();
    void setDrawer (bool open);
    void setHelp (bool on);
    std::function<void()> onDrawer;
    qui::Crucible& crucible() { return knob; }
    static constexpr int kW = 1000, kH = 440, kDrawer = 160;

private:
    void paintBackground (juce::Graphics&, float scale);
    void presetMenu(); void stepPreset (int by);
    void savePreset();
    QuenchProcessor& proc; qui::Look look;
    juce::Image back, logo; float backScale = 0; bool backDrawer = false;
    qui::Plate presetBtn { "DEFAULT" }, save { "SAVE" }, ab { "A / B" }, undoBtn { "UNDO" }, deltaBtn { "DELTA" }, help { "?" }, more { "MORE" }, extIn { "EXT IN" }, listenBtn { "LISTEN" }, linkBtn { "LINK" }, lockBtn { "LOCK" }, safeBtn { "SAFE" }, qualityBtn { "QUALITY 1x" }, beatBtn { "BEAT OFF" }, presetPrev { "<" }, presetNext { ">" };
    std::unique_ptr<qui::Plate> jobs[qn::kJobs], chars[qn::kCharacters];
    qui::Display display; qui::Crucible knob; juce::Label readout; qui::Ear ear;
    std::unique_ptr<qui::SetKnob> knobs[qn::kSettings];
    std::unique_ptr<juce::TooltipWindow> tips; std::unique_ptr<juce::PropertiesFile> settings;
    bool drawer = false; juce::String setText[4]; int quiet = 0;
};

class QuenchEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit QuenchEditor (QuenchProcessor&);
    void resized() override;
    void refresh() { ui.tick(); }                           // (the screenshot tool calls this)
    QuenchUI& content() { return ui; }
private:
    void timerCallback() override { ui.tick(); }
    void fit (double scale);
    QuenchProcessor& proc; QuenchUI ui; bool ready = false;
    static constexpr double kMin = 0.6, kMax = 2.0;
};
