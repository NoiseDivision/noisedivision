// SPOTLIGHT UI: the knob is the lamp's lens. It glows with the knob and flickers with the voice; the ring around it shows
// what each stage of the chain is doing; ADVANCED opens a drawer with a trim per stage.
#pragma once
#include "PluginProcessor.h"
#include <BinaryData.h>

namespace sui
{
const juce::Colour bg (0xff060607), line (0xff1c1c20), box (0xff0e0e11), boxLine (0xff26262c), text (0xffe9ecf2), dim (0xffa9aab4), accent (0xffffb877), cool (0xff8f9ad0);
struct Fonts
{
    juce::Typeface::Ptr medium = juce::Typeface::createSystemTypefaceFor (BinaryData::MontserratMedium_ttf, BinaryData::MontserratMedium_ttfSize);
    juce::Typeface::Ptr semi = juce::Typeface::createSystemTypefaceFor (BinaryData::MontserratSemiBold_ttf, BinaryData::MontserratSemiBold_ttfSize);
};
inline juce::Font font (float h, bool semiBold = true, float kern = 0.08f)
{
    juce::SharedResourcePointer<Fonts> f;
    return juce::Font (juce::FontOptions (semiBold ? f->semi : f->medium).withHeight (h)).withExtraKerningFactor (kern);
}

// the order of the chain (the ring and the drawer show the stages in this order)
constexpr int kOrder[spot::kStages] = { spot::Gate, spot::Tune, spot::Comp, spot::Tone, spot::DeEss, spot::Heat, spot::Width, spot::Space };

// a flat button: text, optional "on" state (accent outline)
struct Pill : juce::Component, juce::SettableTooltipClient
{
    juce::String label; bool on = false, arrow = false, open = false, flat = false; int glyph = 0;        // glyph: 1 = <, 2 = >
    std::function<void()> onClick;
    Pill (juce::String t = {}) : label (std::move (t)) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        if (glyph == 0 && ! flat) { g.setColour (on ? juce::Colour (0xff17171b) : box); g.fillRoundedRectangle (r, 6); g.setColour (on ? accent : (isMouseOver() ? juce::Colour (0xff3a3a44) : boxLine)); g.drawRoundedRectangle (r, 6, 1); }
        g.setColour (on || isMouseOver() ? juce::Colours::white : (glyph ? dim : text));
        if (glyph)
        {
            juce::Path p; const float cx = r.getCentreX(), cy = r.getCentreY(), s = glyph == 1 ? 1.0f : -1.0f;
            p.startNewSubPath (cx + 2.5f * s, cy - 5); p.lineTo (cx - 2.5f * s, cy); p.lineTo (cx + 2.5f * s, cy + 5);
            g.strokePath (p, juce::PathStrokeType (1.6f)); return;
        }
        g.setFont (font (11.0f));
        auto tr = getLocalBounds(); if (arrow) tr.removeFromRight (16);
        if (flat) g.drawFittedText (label, tr, juce::Justification::centred, 1, 0.75f); else g.drawText (label, tr, juce::Justification::centred);
        if (arrow)
        {
            juce::Path p; const float cx = (float) getWidth() - 17, cy = (float) getHeight() / 2, s = open ? -1.0f : 1.0f;
            p.startNewSubPath (cx - 4, cy - 2 * s); p.lineTo (cx, cy + 2 * s); p.lineTo (cx + 4, cy - 2 * s); g.strokePath (p, juce::PathStrokeType (1.6f));
        }
    }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseUp (const juce::MouseEvent& e) override { if (getLocalBounds().contains (e.getPosition()) && onClick) onClick(); }
};

// the lens: the big knob. Everything that doesn't move is drawn once into images (per window scale); a frame only draws
// the light: haze, rays, the lit parts of the ring, the glow. Nothing is redrawn while nothing changes.
struct Lens : juce::Component, juce::TooltipClient
{
    SpotlightProcessor& proc; juce::ParameterAttachment att; juce::RangedAudioParameter& prm;
    float amount = 0.35f, act[spot::kStages] = {}, voice = 0, t = 0, dragStart = 0, cacheScale = 0; bool dragging = false; juce::uint64 lastSig = 0;
    juce::Image under, glass, haze, glow; juce::GlyphArrangement labels[spot::kStages];
    static constexpr float cx = 260, cy = 230;
    Lens (SpotlightProcessor& p) : proc (p), att (*p.apvts.getParameter ("amount"), [this] (float v) { amount = v / 100.0f; repaint(); }), prm (*p.apvts.getParameter ("amount"))
    {
        setOpaque (true); att.sendInitialUpdate();
        for (int k = 0; k < spot::kStages; ++k)
        {
            const auto l = pt ((float) k * 45 + 22.5f, 176); const auto f = font (11.0f); const juce::String name = SpotlightProcessor::stageName (kOrder[k]);
            const float w = juce::GlyphArrangement::getStringWidth (f, name);
            labels[k].addLineOfText (f, name, l.x - w / 2, l.y + 4.0f);
        }
    }
    float radius (juce::Point<float> p) const { return p.getDistanceFrom ({ cx, cy }); }
    bool hitTest (int x, int y) override { return radius ({ (float) x, (float) y }) <= 200.0f; }
    juce::String getTooltip() override
    {
        const auto p = getMouseXYRelative().toFloat();
        if (radius (p) <= 140) return "AMOUNT: how much of the whole chain you get. Drag up or down (Shift = fine), or use the wheel. Double-click = default. At 0 the voice is untouched.";
        float deg = juce::radiansToDegrees (std::atan2 (p.x - cx, cy - p.y)); if (deg < 0) deg += 360;
        static const char* tips[spot::kStages] = {
            "GATE: turns the gaps between phrases down, and takes the edge off breaths. Lights up when it is closing.",
            "TUNE: pulls each note to the nearest note of the key (set KEY and SPEED under ADVANCED). Lights up by how far it is correcting. Off in LIVE.",
            "DE-ESS: finds the real S sounds (hiss with no pitch, not just a bright note), sees them coming, and turns down only what sticks out, in the band they live in (around 7 kHz). Soft S's and the air are left alone. Flashes on each one it touches.",
            "COMP: first the level is ridden like a fader (quiet phrases up, loud ones down), then a fast compressor catches the peaks and a slow one evens out the rest. Some presets tuck a hard-squeezed copy underneath (parallel compression). Shows how much they turn down.",
            "TONE: cleans up first (low rumble, pops on P and B, mud or harshness when it sticks out, and narrow resonances from the room or the microphone, which it finds by itself), then adds body, presence and air on top.",
            "HEAT: saturation, for warmth and grit. Shows how hard the voice is driving it.",
            "WIDTH: a doubler. Two slightly detuned, delayed copies, one on each side; the voice itself stays in the middle.",
            "SPACE: reverb and delay. They duck while the voice is there and bloom in the gaps, which is what the light shows." };
        return tips[kOrder[juce::jlimit (0, 7, (int) (deg / 45))]];
    }
    void mouseDown (const juce::MouseEvent& e) override { if (radius (e.position) > 140) return; dragging = true; dragStart = amount * 100; att.beginGesture(); }
    void mouseDrag (const juce::MouseEvent& e) override { if (dragging) att.setValueAsPartOfGesture (juce::jlimit (0.0f, 100.0f, dragStart - (float) e.getDistanceFromDragStartY() * (e.mods.isShiftDown() ? 0.08f : 0.45f))); }
    void mouseUp (const juce::MouseEvent&) override { if (dragging) att.endGesture(); dragging = false; }
    void mouseDoubleClick (const juce::MouseEvent& e) override { if (radius (e.position) <= 140) att.setValueAsCompleteGesture (prm.convertFrom0to1 (prm.getDefaultValue())); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override { att.setValueAsCompleteGesture (juce::jlimit (0.0f, 100.0f, amount * 100 + (w.deltaY > 0 ? 1.0f : -1.0f) * (std::abs (w.deltaY) > 0.2f ? 4.0f : 1.0f))); }
    void tick()
    {
        auto& m = proc.meters(); t += 1.0f / 30.0f;
        for (int s = 0; s < spot::kStages; ++s) { const float v = m.act[s].load(); act[s] += (v > act[s] ? 0.7f : 0.35f) * (v - act[s]); if (act[s] < 0.004f) act[s] = 0; }
        const float v = m.voice.load(); voice += (v > voice ? 0.7f : 0.3f) * (v - voice); if (voice < 0.004f) voice = 0;
        // redraw only when what is on screen would change
        juce::uint64 sig = (juce::uint64) juce::roundToInt (amount * 1000) | ((juce::uint64) juce::roundToInt (voice * 100) << 12);
        for (int s = 0; s < spot::kStages; ++s) sig = sig * 131 + (juce::uint64) juce::roundToInt (act[s] * 80);
        const bool raysMove = amount * voice > 0.02f;
        if (sig != lastSig || raysMove) { lastSig = sig; repaint (55, 25, 410, 410); }
    }
    static juce::Point<float> pt (float deg, float r) { const float k = juce::degreesToRadians (deg); return { cx + r * std::sin (k), cy - r * std::cos (k) }; }
    void build (float scale)
    {
        cacheScale = scale;                                    // (only the squares around the ring and around the glass, not the whole area)
        under = juce::Image (juce::Image::ARGB, juce::roundToInt (320 * scale), juce::roundToInt (320 * scale), true); glass = juce::Image (juce::Image::ARGB, juce::roundToInt (244 * scale), juce::roundToInt (244 * scale), true);
        {
            juce::Graphics g (under); g.addTransform (juce::AffineTransform::translation (-(cx - 160), -(cy - 160)).scaled (scale));
            for (int k = 0; k < spot::kStages; ++k)
            {
                juce::Path track; track.addCentredArc (cx, cy, 150, 150, 0, juce::degreesToRadians ((float) k * 45 + 3), juce::degreesToRadians ((float) k * 45 + 42), true);
                g.setColour (juce::Colour (0xff1f1f25)); g.strokePath (track, juce::PathStrokeType (10));
            }
            g.setColour (juce::Colour (0xff131316)); g.fillEllipse (cx - 138, cy - 138, 276, 276);
            g.setColour (juce::Colour (0xff2a2a31)); g.drawEllipse (cx - 138, cy - 138, 276, 276, 1);
            g.setColour (juce::Colour (0xff09090b)); g.fillEllipse (cx - 118, cy - 118, 236, 236);
        }
        {
            juce::Graphics g (glass); g.addTransform (juce::AffineTransform::translation (-(cx - 122), -(cy - 122)).scaled (scale));
            g.setColour (juce::Colours::white.withAlpha (0.10f)); for (float r : { 100.0f, 82.0f, 64.0f, 46.0f, 28.0f }) g.drawEllipse (cx - r, cy - r, 2 * r, 2 * r, 1);
            juce::Path hl; hl.addCentredArc (cx, cy, 94, 94, 0, juce::degreesToRadians (-48.0f), juce::degreesToRadians (-5.0f), true);
            g.setColour (juce::Colours::white.withAlpha (0.22f)); g.strokePath (hl, juce::PathStrokeType (5, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (juce::Colour (0xff07080b)); g.drawEllipse (cx - 118, cy - 118, 236, 236, 3);
        }
        if (! haze.isValid())
        {   // the two soft lights, drawn once and then only scaled and faded
            haze = juce::Image (juce::Image::ARGB, 206, 206, true);
            { juce::Graphics g (haze); juce::ColourGradient h (cool.withAlpha (0.0f), 103, 103, cool.withAlpha (0.0f), 206, 103, true); h.addColour (0.5, cool.withAlpha (0.34f)); g.setGradientFill (h); g.fillEllipse (0, 0, 206, 206); }
            glow = juce::Image (juce::Image::ARGB, 240, 240, true);
            { juce::Graphics g (glow); juce::ColourGradient gl (juce::Colours::white, 120, 120, accent.withAlpha (0.0f), 240, 120, true); gl.addColour (0.35, accent); g.setGradientFill (gl); g.fillEllipse (0, 0, 240, 240); }
        }
    }
    void paint (juce::Graphics& g) override
    {
        const float scale = (float) g.getInternalContext().getPhysicalPixelScaleFactor();
        if (std::abs (scale - cacheScale) > 0.01f || ! under.isValid()) build (scale);
        const float a = amount, v = voice;
        g.fillAll (bg);
        g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
        const float ho = a * (0.6f + 0.4f * v);
        if (ho > 0.01f)
        {   // (not under the lamp itself: that part is covered anyway)
            juce::Graphics::ScopedSaveState ss (g); g.excludeClipRegion (juce::Rectangle<int> ((int) cx - 97, (int) cy - 97, 194, 194));
            g.setOpacity (ho); g.drawImage (haze, juce::Rectangle<float> (cx - 205, cy - 205, 410, 410));
        }
        if (a * v > 0.02f)
            for (int i = 0; i < 32; ++i)
            {   // rays: they shoot out with the voice
                const float n = 0.5f + 0.5f * std::sin (t * 6.0f + (float) i * 2.4f), len = 4 + 36 * a * v * n;
                g.setColour (accent.withAlpha (juce::jlimit (0.0f, 1.0f, 0.75f * a * v * (0.4f + 0.6f * n))));
                g.drawLine ({ pt ((float) i * 11.25f, 192), pt ((float) i * 11.25f, 192 + len) }, 1.5f);
            }
        g.setOpacity (1.0f); g.drawImage (under, juce::Rectangle<float> (cx - 160, cy - 160, 320, 320));
        for (int k = 0; k < spot::kStages; ++k)
        {   // the lit part of each ring segment, in the order the voice passes the stages
            const float x = juce::jlimit (0.0f, 1.0f, act[kOrder[k]]), d0 = juce::degreesToRadians ((float) k * 45 + 3), d1 = juce::degreesToRadians ((float) k * 45 + 42);
            if (x > 0.02f) { juce::Path on; on.addCentredArc (cx, cy, 150, 150, 0, d0, d0 + (d1 - d0) * x, true); g.setColour (accent.withAlpha (0.45f + 0.55f * x)); g.strokePath (on, juce::PathStrokeType (10)); }
            g.setColour (x > 0.15f ? juce::Colours::white : dim); labels[k].draw (g);
        }
        {   // the glow and the white-hot core
            const float r = 34 + 84 * a * (0.86f + 0.14f * v), o = juce::jlimit (0.0f, 1.0f, 0.12f + 0.88f * a * (0.8f + 0.2f * v));
            g.setOpacity (o); g.drawImage (glow, juce::Rectangle<float> (cx - r, cy - r, 2 * r, 2 * r));
            const float cr = 6 + 46 * a * (0.8f + 0.2f * v);
            g.setColour (juce::Colours::white.withAlpha (juce::jlimit (0.0f, 1.0f, 0.1f + 0.9f * a))); g.fillEllipse (cx - cr, cy - cr, 2 * cr, 2 * cr);
        }
        g.setOpacity (1.0f); g.drawImage (glass, juce::Rectangle<float> (cx - 122, cy - 122, 244, 244));
        g.setColour (juce::Colours::white); g.drawLine ({ pt (-135 + 270 * a, 123), pt (-135 + 270 * a, 135) }, 3);
    }
};

// a trim in the drawer: drag sideways, double-click = 0, double-click the number to type
struct Trim : juce::Component, juce::SettableTooltipClient
{
    juce::String name; juce::ParameterAttachment att; float value = 0, start = 0; juce::Label num;
    Trim (SpotlightProcessor& p, int stage) : name (SpotlightProcessor::stageName (stage)), att (*p.apvts.getParameter (SpotlightProcessor::trimId (stage)), [this] (float v) { value = v; num.setText ((v > 0 ? "+" : "") + juce::String (juce::roundToInt (v)), juce::dontSendNotification); repaint(); })
    {
        addAndMakeVisible (num); num.setJustificationType (juce::Justification::centred); num.setFont (font (12.0f, false, 0.0f)); num.setColour (juce::Label::textColourId, text);
        num.setColour (juce::Label::backgroundWhenEditingColourId, box); num.setColour (juce::Label::textWhenEditingColourId, juce::Colours::white); num.setColour (juce::Label::outlineWhenEditingColourId, accent);
        num.setEditable (false, true, false); num.onTextChange = [this] { att.setValueAsCompleteGesture (juce::jlimit (-100.0f, 100.0f, num.getText().retainCharacters ("-0123456789.").getFloatValue())); att.sendInitialUpdate(); };
        num.setInterceptsMouseClicks (true, true); att.sendInitialUpdate();
    }
    void resized() override { num.setBounds (0, 38, getWidth(), 18); }
    void paint (juce::Graphics& g) override
    {
        g.setColour (dim); g.setFont (font (10.5f, true, 0.05f)); g.drawText (name, 0, 0, getWidth(), 14, juce::Justification::centred);
        const float w = (float) getWidth(), y = 26; g.setColour (juce::Colour (0xff2a2a31)); g.fillRect (0.0f, y - 1, w, 2.0f);
        g.setColour (juce::Colour (0xff4e4e58)); g.fillRect (w / 2 - 0.5f, y - 5, 1.0f, 10.0f);
        const float x = w / 2 + value / 100.0f * (w / 2 - 3);
        g.setColour (accent.withAlpha (0.35f)); g.fillRect (juce::Rectangle<float>::leftTopRightBottom (std::min (x, w / 2), y - 1, std::max (x, w / 2), y + 1));
        g.setColour (accent); g.fillRoundedRectangle (x - 3, y - 6, 6, 12, 2);
    }
    void mouseDown (const juce::MouseEvent& e) override { if (e.y < 36) { start = value; att.beginGesture(); } }
    void mouseDrag (const juce::MouseEvent& e) override { if (e.getMouseDownY() < 36) att.setValueAsPartOfGesture (juce::jlimit (-100.0f, 100.0f, std::round (start + (float) e.getDistanceFromDragStartX() * (e.mods.isShiftDown() ? 0.5f : 200.0f / (float) getWidth())))); }
    void mouseUp (const juce::MouseEvent& e) override { if (e.getMouseDownY() < 36) att.endGesture(); }
    void mouseDoubleClick (const juce::MouseEvent& e) override { if (e.y < 36) att.setValueAsCompleteGesture (0); }
};

// a labelled value box in the drawer: click for a menu (or drag, for SPEED)
struct Choice : juce::Component, juce::SettableTooltipClient
{
    juce::String label, value; std::function<void()> onClick; std::function<void (float)> onDrag; std::function<void()> onDouble; float dragFrom = 0;
    Choice (juce::String l) : label (std::move (l)) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void set (const juce::String& v) { if (v != value) { value = v; repaint(); } }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f); g.setColour (juce::Colour (0xff131316)); g.fillRoundedRectangle (r, 6); g.setColour (isMouseOver() ? juce::Colour (0xff3a3a44) : boxLine); g.drawRoundedRectangle (r, 6, 1);
        g.setColour (dim); g.setFont (font (10.5f)); g.drawText (label, getLocalBounds().reduced (10, 0), juce::Justification::centredLeft);
        g.setColour (juce::Colours::white); g.setFont (font (11.5f, false, 0.0f)); g.drawText (value, getLocalBounds().reduced (10, 0), juce::Justification::centredRight);
    }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDrag (const juce::MouseEvent& e) override { if (onDrag) onDrag ((float) -e.getDistanceFromDragStartY()); }
    void mouseUp (const juce::MouseEvent& e) override { if (! e.mouseWasDraggedSinceMouseDown() && onClick) onClick(); }
    void mouseDoubleClick (const juce::MouseEvent&) override { if (onDouble) onDouble(); }
};

struct Meters : juce::Component, juce::SettableTooltipClient
{
    float in = 0, out = 0; int shownIn = -1, shownOut = -1;
    Meters() { setOpaque (true); }
    static float pos (float lin) { return juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (lin, -60.0f) + 48.0f) / 48.0f); }
    void set (float i, float o)
    {
        in += 0.5f * (i - in); out += 0.5f * (o - out);
        const int a = juce::roundToInt (in * (float) getWidth()), b = juce::roundToInt (out * (float) getWidth());
        if (a != shownIn || b != shownOut) { shownIn = a; shownOut = b; repaint(); }
    }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (bg);
        for (int i = 0; i < 2; ++i)
        {
            juce::Rectangle<float> tr (0, i == 0 ? 2.0f : 22.0f, (float) getWidth(), 6); g.setColour (juce::Colour (0xff18181c)); g.fillRoundedRectangle (tr, 3);
            g.setColour (i == 0 ? cool : accent); g.fillRoundedRectangle (tr.withWidth (std::max (3.0f, tr.getWidth() * (i == 0 ? in : out))), 3);
        }
    }
};

// PEAK: how much higher the chain leaves the voice's peaks over its loudness (last 10 s, before the safety limiter)
struct PeakReadout : juce::Component, juce::SettableTooltipClient
{
    bool ok = false; float db = 0; juce::String shown;
    void set (bool o, float d) { ok = o; db = d; const juce::String s = text(); if (s != shown) { shown = s; repaint(); } }
    juce::String text() const { return ! ok ? juce::String ("--.-") : (db >= 0.05f ? "+" : (db <= -0.05f ? juce::String::fromUTF8 ("\xe2\x88\x92") : juce::String())) + juce::String (std::abs (db), 1) + " dB"; }
    void paint (juce::Graphics& g) override
    {   g.setColour (dim); g.setFont (font (10.5f)); g.drawText ("PEAK", 0, 0, 40, getHeight(), juce::Justification::centredLeft, false);
        g.setColour (ok && db > 0.5f ? accent : text_); g.setFont (font (10.5f, false)); g.drawText (shown, 40, 0, getWidth() - 40, getHeight(), juce::Justification::centredRight, false); }
    static inline const juce::Colour text_ { 0xffe9ecf2 };
};

// tooltips (the "?" help) and menus in the plugin's own look
struct Look : juce::LookAndFeel_V4
{
    Look()
    {
        setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff101013)); setColour (juce::PopupMenu::textColourId, text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff26262c)); setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
        setColour (juce::PopupMenu::headerTextColourId, accent);
    }
    juce::Font getPopupMenuFont() override { return font (13.0f, false, 0.0f); }
    juce::TextLayout layout (const juce::String& t) const
    {
        juce::AttributedString a; a.setJustification (juce::Justification::centredLeft); a.append (t, font (12.5f, false, 0.0f), text);
        juce::TextLayout l; l.createLayout (a, 250.0f); return l;
    }
    juce::Rectangle<int> getTooltipBounds (const juce::String& t, juce::Point<int> pos, juce::Rectangle<int> area) override
    {
        const auto l = layout (t); const int w = (int) l.getWidth() + 20, h = (int) l.getHeight() + 14;
        return juce::Rectangle<int> (pos.x > area.getCentreX() ? pos.x - (w + 12) : pos.x + 18, pos.y > area.getCentreY() ? pos.y - (h + 8) : pos.y + 18, w, h).constrainedWithin (area);
    }
    void drawTooltip (juce::Graphics& g, const juce::String& t, int w, int h) override
    {
        juce::Rectangle<float> r (0, 0, (float) w, (float) h); g.setColour (juce::Colour (0xf2101013)); g.fillRoundedRectangle (r, 6); g.setColour (accent.withAlpha (0.7f)); g.drawRoundedRectangle (r.reduced (0.5f), 6, 1);
        layout (t).draw (g, r.reduced (10, 7));
    }
};
}

class SpotlightUI : public juce::Component
{
public:
    explicit SpotlightUI (SpotlightProcessor&);
    ~SpotlightUI() override;
    void setListen (int what);
    void paint (juce::Graphics&) override;
    void resized() override;
    void tick();
    void setDrawer (bool open);
    bool drawerOpen() const { return drawer; }
    juce::Component& lensComponent() { return lens; }
    void setHelp (bool on);
    void demoTip (juce::Point<int> at, juce::Component& over) { if (tips) if (auto* c = dynamic_cast<juce::TooltipClient*> (&over)) tips->displayTip (localPointToGlobal (at), c->getTooltip()); }
    juce::Component& helpButton() { return help; }
    juce::Component& matchButton() { return match; }
    std::function<void()> onDrawer;
    static constexpr int kW = 520, kH = 680, kDrawer = 204;
private:
    void presetMenu(); void keyMenu(); void choiceMenu (const char* id, sui::Choice&); void refreshTexts();
    void paintBackground (juce::Graphics&);
    SpotlightProcessor& proc; juce::Image logo, back; float backScale = 0; bool backDrawer = false;
    sui::Look look; std::unique_ptr<juce::TooltipWindow> tips; std::unique_ptr<juce::PropertiesFile> settings; sui::Pill help { "?" }, hearOff { "OFF" }, hearEss { "S SOUNDS" }, hearRes { "RESONANCES" };
    sui::Lens lens; sui::Pill prev, next, presetBtn, ab { "A | B" }, live { "LIVE" }, match { "LEVEL MATCH" }, adv { "ADVANCED" };
    sui::Meters meters; sui::PeakReadout peakR; juce::Label readout;
    std::unique_ptr<sui::Trim> trims[spot::kStages]; sui::Choice key { "KEY" }, speed { "SPEED" }, dly { "DELAY" }, dstyle { "DELAY STYLE" }, dlevel { "DELAY LEVEL" }, space { "SPACE" };
    juce::ParameterAttachment matchAtt, liveAtt, speedAtt, dlevelAtt; float speedVal = 25, speedFrom = 25, dlevelVal = 0, dlevelFrom = 0; bool drawer = false; int shownPreset = -1;
};

class SpotlightEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit SpotlightEditor (SpotlightProcessor&);
    void resized() override;
    void refresh() { ui.tick(); }                           // (the screenshot tool calls this)
    SpotlightUI& content() { return ui; }
private:
    void timerCallback() override { ui.tick(); }
    void fit (double scale);
    SpotlightProcessor& proc; SpotlightUI ui; bool ready = false;
    static constexpr double kMin = 0.6, kMax = 2.0;
};
