#include "PluginEditor.h"
#include "BinaryData.h"

using namespace flui;

namespace
{
    juce::String minus() { return juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92")); }
    juce::String num (float v, int dec, bool plus = false)
    {
        const float a = std::abs (v) < (dec ? 0.05f : 0.5f) ? 0.0f : v;
        return (plus && a > 0 ? "+" : a < 0 ? minus() : juce::String()) + juce::String (std::abs (a), dec);
    }
    // the logo: steel letters with their tops shaved off at one glowing line. Drawn live (not into the cached
    // background), so it's vector-sharp at any zoom and display scale; the visible letters are centred on centreY.
    void drawLogo (juce::Graphics& g, FlatLookAndFeel& lnf, float x, float centreY, float size)
    {
        using namespace juce;
        GlyphArrangement ga; ga.addLineOfText (lnf.title (size, size * 0.06f), "SNAPLINE", 0.0f, 0.0f);
        Path tp; ga.createPath (tp);
        auto tb = tp.getBounds();
        const float cutFrac = 0.15f;
        const float visTop = tb.getY() + tb.getHeight() * cutFrac;
        const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
        auto snap = [scale] (float v) { return std::round (v * scale) / scale; };      // (on the physical pixel grid)
        const float dy = snap (centreY - (visTop + tb.getBottom()) * 0.5f), dx = snap (x - tb.getX());
        tp.applyTransform (AffineTransform::translation (dx, dy));
        tb = tp.getBounds();
        const float cut = snap (tb.getY() + tb.getHeight() * cutFrac);
        {
            Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (Rectangle<float> (tb.getX() - 4, cut, tb.getWidth() + 8, tb.getBottom() - cut + 4).toNearestIntEdges());
            g.setColour (Colour (0xff070a0b).withAlpha (0.9f));                       // a dark edge: the letters read crisp on the header
            g.strokePath (tp, PathStrokeType (1.6f, PathStrokeType::mitered));
            ColourGradient steel (Colour (0xfffbfdfd), 0, cut, Colour (0xff7c878a), 0, tb.getBottom(), false);
            steel.addColour (0.4, Colour (0xffd5dcdd));
            g.setGradientFill (steel); g.fillPath (tp);
        }
        const float x0 = tb.getX() - 8, x1 = tb.getRight() + 8;
        for (auto [h, a] : { std::pair<float, float> { 8.0f, 0.12f }, { 4.0f, 0.3f }, { 2.0f, 1.0f } })
        {
            ColourGradient cg (green.withAlpha (0.0f), x0, cut, green.withAlpha (0.0f), x1, cut, false);
            cg.addColour (0.06, green.withAlpha (a)); cg.addColour (0.5, (h < 3 ? greenHot : green).withAlpha (a)); cg.addColour (0.94, green.withAlpha (a));
            g.setGradientFill (cg); g.fillRect (x0, cut - h * 0.5f, x1 - x0, h);
        }
    }
}

//==============================================================================
FlatLookAndFeel::FlatLookAndFeel()
{
    oswald = juce::Typeface::createSystemTypefaceFor (BinaryData::OswaldSemiBold_ttf, BinaryData::OswaldSemiBold_ttfSize);
    mont = juce::Typeface::createSystemTypefaceFor (BinaryData::MontserratMedium_ttf, BinaryData::MontserratMedium_ttfSize);
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff0e1314));
    setColour (juce::PopupMenu::textColourId, text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff1d3a2a));
    setColour (juce::PopupMenu::highlightedTextColourId, green);
    setColour (juce::ComboBox::textColourId, text);
}

juce::Font FlatLookAndFeel::title (float size, float tracking) const { juce::Font f (juce::FontOptions (oswald).withHeight (size)); return f.withExtraKerningFactor (tracking / size); }
juce::Font FlatLookAndFeel::body (float size, float tracking) const { juce::Font f (juce::FontOptions (mont).withHeight (size)); return f.withExtraKerningFactor (tracking / size); }

void FlatLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& sl)
{
    using namespace juce;
    const auto b = Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const auto c = b.getCentre();
    const float r = jmin (b.getWidth(), b.getHeight()) * 0.5f - 14.0f, ring = r + 8.0f;
    const bool on = sl.isEnabled();
    const bool bip = sl.getProperties()["bipolar"];
    const float ang = a0 + pos * (a1 - a0);
    Path track; track.addCentredArc (c.x, c.y, ring, ring, 0, a0, a1, true);
    g.setColour (Colour (0xff0a0d0e)); g.strokePath (track, PathStrokeType (5.0f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour (Colour (0xff222b2d)); g.strokePath (track, PathStrokeType (2.5f, PathStrokeType::curved, PathStrokeType::rounded));
    const float from = bip ? (a0 + a1) * 0.5f : a0;
    const Colour col = on ? green : Colour (0xff3f5048);
    if (std::abs (ang - from) > 0.01f)
    {
        Path arc; arc.addCentredArc (c.x, c.y, ring, ring, 0, jmin (from, ang), jmax (from, ang), true);
        if (on) { g.setColour (col.withAlpha (0.25f)); g.strokePath (arc, PathStrokeType (7.0f, PathStrokeType::curved, PathStrokeType::rounded)); }
        g.setColour (col); g.strokePath (arc, PathStrokeType (2.6f, PathStrokeType::curved, PathStrokeType::rounded));
    }
    const auto body = Rectangle<float> (r * 2, r * 2).withCentre (c);
    g.setColour (Colours::black.withAlpha (0.55f)); g.fillEllipse (body.translated (0, 3).expanded (1));
    g.setGradientFill (ColourGradient (Colour (0xff5c686b), c.x - r * 0.4f, c.y - r * 0.8f, Colour (0xff0d1112), c.x + r * 0.5f, c.y + r, true));
    g.fillEllipse (body);
    g.setColour (Colours::white.withAlpha (0.13f)); g.drawEllipse (body.reduced (0.5f), 1.0f);
    const auto face = body.reduced (r * 0.26f);
    g.setGradientFill (ColourGradient (Colour (0xff2c3537), face.getX(), face.getY(), Colour (0xff111617), face.getRight(), face.getBottom(), false));
    g.fillEllipse (face);
    g.setColour (Colours::black.withAlpha (0.5f)); g.drawEllipse (face, 1.0f);
    const auto p0 = c.getPointOnCircumference (r * 0.3f, ang), p1 = c.getPointOnCircumference (r * 0.85f, ang);
    if (on) { g.setColour (col.withAlpha (0.3f)); g.drawLine ({ p0, p1 }, 6.0f); }
    g.setColour (on ? col : Colour (0xff55625d)); g.drawLine ({ p0, p1 }, 2.4f);
}

void FlatLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle, juce::Slider& sl)
{
    using namespace juce;
    const bool on = sl.isEnabled();
    const float cy = (float) y + (float) h * 0.5f, x0 = (float) x + 6.0f, x1 = (float) (x + w) - 6.0f;
    const Rectangle<float> track (x0, cy - 2.5f, x1 - x0, 5.0f);
    g.setColour (Colour (0xff0a0d0e)); g.fillRoundedRectangle (track.expanded (1.5f), 4.0f);
    g.setColour (Colour (0xff222b2d)); g.fillRoundedRectangle (track, 2.5f);
    const float px = jlimit (x0, x1, pos);
    if (px > x0 + 0.5f)
    {
        const Colour col = on ? green : Colour (0xff3f5048);
        const auto fill = track.withRight (px);
        if (on) { g.setColour (col.withAlpha (0.22f)); g.fillRoundedRectangle (fill.expanded (0, 2.5f), 4.0f); }
        g.setColour (col); g.fillRoundedRectangle (fill, 2.5f);
    }
    const auto thumb = Rectangle<float> (7.0f, 14.0f).withCentre ({ px, cy });
    g.setColour (Colours::black.withAlpha (0.5f)); g.fillRoundedRectangle (thumb.translated (0, 1.5f), 2.5f);
    g.setGradientFill (ColourGradient (Colour (0xff6a777a), thumb.getX(), thumb.getY(), Colour (0xff1a2022), thumb.getX(), thumb.getBottom(), false));
    g.fillRoundedRectangle (thumb, 2.5f);
    g.setColour (on && pos > x0 + 0.5f ? green : Colours::white.withAlpha (0.25f)); g.fillRect (thumb.getCentreX() - 0.5f, thumb.getY() + 3.0f, 1.0f, thumb.getHeight() - 6.0f);
}

void FlatLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    using namespace juce;
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();
    const String kind = b.getProperties()["kind"].toString();
    if (kind == "led")
    {
        const auto c = r.getCentre(); const auto d = Rectangle<float> (11, 11).withCentre (c);
        if (on) { g.setColour (green.withAlpha (0.35f)); g.fillEllipse (d.expanded (4)); }
        g.setColour (on ? green : Colour (0xff1d2a24)); g.fillEllipse (d);
        g.setColour (on ? greenHot.withAlpha (0.6f) : Colour (0xff2c3b34)); g.drawEllipse (d, 1.0f);
        return;
    }
    if (kind == "round")
    {
        // the disc sits 4 px inside the button, so the glow around it is never cut off at the button's edge
        const float side = jmin (r.getWidth(), r.getHeight()) - 8.0f;
        const auto d = Rectangle<float> (side, side).withCentre (r.getCentre());
        g.setGradientFill (ColourGradient (Colour (down ? 0xff1d2427 : 0xff2a3336), 0, d.getY(), Colour (0xff121718), 0, d.getBottom(), false));
        g.fillEllipse (d);
        g.setColour (on ? green : Colour (over ? 0xff52656a : 0xff39474a)); g.drawEllipse (d.reduced (0.5f), on ? 1.6f : 1.0f);
        if (on) for (int k = 1; k <= 4; ++k)   // a soft glow: rings fading out, all inside the button
                { g.setColour (green.withAlpha (0.22f / (float) k)); g.drawEllipse (d.expanded ((float) k - 0.25f), 1.2f); }
        return;
    }
    const bool seg = kind == "seg";
    const Colour accent = b.getProperties()["red"] ? red : green;
    if (seg && ! on) { if (over) { g.setColour (Colours::white.withAlpha (0.04f)); g.fillRoundedRectangle (r, 5); } return; }
    if (on)
    {
        g.setGradientFill (ColourGradient (accent.withMultipliedBrightness (0.35f).withMultipliedSaturation (0.7f), 0, r.getY(), accent.withMultipliedBrightness (0.18f), 0, r.getBottom(), false));
        g.fillRoundedRectangle (r, 5);
        g.setColour (accent.withAlpha (0.55f)); g.drawRoundedRectangle (r, 5, 1.0f);
        if (! seg) { g.setColour (accent.withAlpha (0.15f)); g.drawRoundedRectangle (r.expanded (2), 7, 3.0f); }
    }
    else
    {
        g.setColour (Colour (down ? 0xff0d1214 : over ? 0xff182023 : 0xff11171a)); g.fillRoundedRectangle (r, 6);
        g.setColour (line.brighter (over ? 0.3f : 0.0f)); g.drawRoundedRectangle (r, 6, 1.0f);
    }
}

void FlatLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    const juce::String kind = b.getProperties()["kind"].toString();
    if (kind == "led") return;
    const bool on = b.getToggleState();
    const float size = b.getProperties().getWithDefault ("size", 11.0f);
    g.setFont (kind == "round" ? title (17.0f) : title (size, size * 0.18f));
    const juce::Colour accent = b.getProperties()["red"] ? red : green;
    g.setColour (! b.isEnabled() ? faint : on ? accent : b.getProperties()["ready"] ? green : kind == "round" ? text : dim.brighter (0.25f));
    g.drawText (b.getButtonText(), b.getLocalBounds().translated (0, kind == "round" ? 1 : 0), juce::Justification::centred, false);
}

void FlatLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&)
{
    const auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
    g.setColour (juce::Colour (0xff0a0d0e)); g.fillRoundedRectangle (r, 6);
    g.setColour (line); g.drawRoundedRectangle (r, 6, 1.0f);
    juce::Path p; const float cx = (float) w - 16, cy = (float) h * 0.5f;
    p.addTriangle (cx - 5, cy - 3, cx + 5, cy - 3, cx, cy + 4);
    g.setColour (green); g.fillPath (p);
}
juce::Font FlatLookAndFeel::getComboBoxFont (juce::ComboBox&) { return body (13.0f); }
void FlatLookAndFeel::positionComboBoxText (juce::ComboBox& b, juce::Label& l) { l.setBounds (8, 0, b.getWidth() - 30, b.getHeight()); l.setFont (body (13.0f)); }
juce::Font FlatLookAndFeel::getPopupMenuFont() { return body (13.5f); }
void FlatLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (juce::Colour (0xff0e1314));
    g.setColour (line); g.drawRect (0, 0, w, h);
}

juce::Rectangle<int> FlatLookAndFeel::getTooltipBounds (const juce::String& t, juce::Point<int> pos, juce::Rectangle<int> parent)
{
    juce::AttributedString s; s.append (t, body (13.0f), text); s.setWordWrap (juce::AttributedString::byWord);
    juce::TextLayout tl; tl.createLayout (s, 300.0f);
    return juce::Rectangle<int> (pos.x + 12, pos.y + 18, (int) std::ceil (tl.getWidth()) + 28, (int) std::ceil (tl.getHeight()) + 20).constrainedWithin (parent);
}
void FlatLookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& t, int w, int h)
{
    g.setColour (juce::Colour (0xf00a0e0f)); g.fillRoundedRectangle (0, 0, (float) w, (float) h, 5);
    g.setColour (green.withAlpha (0.5f)); g.drawRoundedRectangle (0.5f, 0.5f, (float) w - 1, (float) h - 1, 5, 1);
    juce::AttributedString s; s.append (t, body (13.0f), text); s.setWordWrap (juce::AttributedString::byWord);
    juce::TextLayout tl; tl.createLayout (s, (float) w - 28);
    tl.draw (g, { 14, 10, (float) w - 28, (float) h - 20 });
}

//============================================================================== GAIN tank
GainTank::GainTank (juce::RangedAudioParameter& p, FlatLookAndFeel& l)
    : prm (p), lnf (l), att (p, [this] (float v) { value = v; repaint(); })
{
    att.sendInitialUpdate();
    setRepaintsOnMouseActivity (true);
    setTooltip ("GAIN: how hard the signal is pushed into the limiter. It comes after GLUE, LOW FOCUS and the CLIPPER, so set those first: turning GAIN up only adds limiting, never more clipping. Drag up or down (Shift for fine), click the arrows for 0.1 dB steps, double-click for 0 dB. TARGET's LEARN sets it for you.");
}
int GainTank::zone (const juce::MouseEvent& e) const
{
    const auto c = getLocalBounds().toFloat().getCentre(); const float r = (float) getWidth() * 0.5f - 14;
    const auto p = e.position;
    if (std::abs (p.x - c.x) < 18 && std::abs (p.y - (c.y - r * 0.55f)) < 12) return 1;
    if (std::abs (p.x - c.x) < 18 && std::abs (p.y - (c.y + r * 0.55f)) < 12) return -1;
    return 0;
}
void GainTank::nudge (float db) { att.setValueAsCompleteGesture (juce::jlimit (0.0f, 20.0f, std::round ((value + db) * 10.0f) / 10.0f)); }
void GainTank::mouseDown (const juce::MouseEvent& e)
{
    const int z = zone (e);
    if (z != 0) { nudge (0.1f * (float) z); return; }
    dragging = true; dragStart = value; att.beginGesture();
}
void GainTank::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging) return;
    const float perPx = e.mods.isShiftDown() ? 0.01f : 0.08f;
    att.setValueAsPartOfGesture (juce::jlimit (0.0f, 20.0f, std::round ((dragStart - (float) e.getDistanceFromDragStartY() * perPx) * 10.0f) / 10.0f));
}
void GainTank::mouseUp (const juce::MouseEvent&) { if (dragging) att.endGesture(); dragging = false; }
void GainTank::mouseDoubleClick (const juce::MouseEvent& e) { if (zone (e) == 0) att.setValueAsCompleteGesture (0.0f); }
void GainTank::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) { nudge (w.deltaY > 0 ? 0.5f : -0.5f); }

void GainTank::paint (juce::Graphics& g)
{
    using namespace juce;
    const auto c = getLocalBounds().toFloat().getCentre();
    const float r = (float) getWidth() * 0.5f - 14;
    const float frac = jlimit (0.0f, 1.0f, value / 20.0f);
    const auto disc = Rectangle<float> (r * 2, r * 2).withCentre (c);
    g.setColour (Colours::black.withAlpha (0.55f)); g.fillEllipse (disc.expanded (10).translated (0, 4));
    g.setGradientFill (ColourGradient (Colour (0xff5c686b), c.x - r * 0.4f, c.y - r, Colour (0xff0d1112), c.x + r * 0.5f, c.y + r, true));
    g.fillEllipse (disc.expanded (9));
    g.setColour (Colours::white.withAlpha (0.14f)); g.drawEllipse (disc.expanded (9), 1.0f);
    // the ring: glows with the level
    if (frac > 0.01f) { g.setColour (green.withAlpha (0.12f + 0.25f * frac)); g.drawEllipse (disc.expanded (2.5f), 6.0f); }
    g.setColour (frac > 0.01f ? green.withAlpha (0.4f + 0.6f * frac) : Colour (0xff2a3436)); g.drawEllipse (disc.expanded (1.5f), 2.5f);
    g.setColour (Colour (0xff050807)); g.fillEllipse (disc);
    {
        Graphics::ScopedSaveState ss (g);
        Path clip; clip.addEllipse (disc); g.reduceClipRegion (clip);
        const float top = disc.getBottom() - disc.getHeight() * frac;
        g.setGradientFill (ColourGradient (Colour (0xff1f6b44), 0, top, Colour (0xff0b2a1b), 0, disc.getBottom(), false));
        g.fillRect (disc.getX(), top, disc.getWidth(), disc.getBottom() - top);
        for (float y = disc.getY(); y < disc.getBottom(); y += 7.5f) { g.setColour (Colours::black.withAlpha (0.22f)); g.fillRect (disc.getX(), y, disc.getWidth(), 1.0f); }
        if (frac > 0.005f)
        {
            g.setColour (green.withAlpha (0.25f)); g.fillRect (disc.getX(), top - 3.5f, disc.getWidth(), 7.0f);
            g.setColour (green); g.fillRect (disc.getX(), top - 1.2f, disc.getWidth(), 2.4f);
        }
    }
    auto chevron = [&] (float y, bool up, bool hot)
    {
        Path p; p.startNewSubPath (c.x - 8, y + (up ? 4 : -4)); p.lineTo (c.x, y + (up ? -3 : 3)); p.lineTo (c.x + 8, y + (up ? 4 : -4));
        g.setColour ((hot ? greenHot : Colour (0xffc9d4d4)).withAlpha (hot ? 1.0f : 0.75f));
        g.strokePath (p, PathStrokeType (2.2f, PathStrokeType::curved, PathStrokeType::rounded));
    };
    chevron (c.y - r * 0.55f, true, hover == 1);
    chevron (c.y + r * 0.55f, false, hover == -1);
    // the value, with a dark edge so it reads over the surface line
    GlyphArrangement ga; ga.addJustifiedText (lnf.title (r > 50 ? 22.0f : 16.0f, 0.5f), num (value, 1, true) + " dB", c.x - r, c.y + 8, r * 2, Justification::horizontallyCentred);
    Path tp; ga.createPath (tp);
    g.setColour (Colour (0xff06120b)); g.strokePath (tp, PathStrokeType (4.0f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour (Colour (0xfff2f6f6)); g.fillPath (tp);
}

//============================================================================== the clipper's drawer
ClipDrawer::ClipDrawer (FlatlineProcessor& p, FlatLookAndFeel& l) : proc (p), lnf (l)
{
    drive.setTooltip ("CLIP DRIVE, fine: the same control as the DRIVE knob, in 0.01 dB steps. Drag; hold ALT (or SHIFT) for 20x finer moves; double-click: 1.5 dB. You can also drag the clip lines in the CLIP view.");
    driveAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "clipDrive", drive);
    drive.setDoubleClickReturnValue (true, 1.5);
    drive.onValueChange = [this] { repaint(); };
    addAndMakeVisible (drive);
    lowsBtn.getProperties().set ("size", 9.0f); lowsBtn.setClickingTogglesState (true); addAndMakeVisible (lowsBtn);
    lowsBtn.setTooltip ("LONG LOWS: short tops, long lows. Before the clipper, the lows alone are measured and the whole sound is turned down, smoothly and just enough, so the lows stay under the clip line: the clipper takes the tops' peaks and leaves the bass wave round (not squared off, no grit riding on it). A bass-heavy mix gets a little less loud from the clipper. Off: everything is clipped together, as before 1.4.");
    lowsAtt = std::make_unique<juce::ButtonParameterAttachment> (*proc.apvts.getParameter ("clipLows"), lowsBtn);
    struct D { const char* id; const char* label; bool bip; const char* tip; };
    const D defs[8] = {
        { "clipShape", "SHAPE", true, "SHAPE (PEAKSLAYER's): how the tips bend into the line. Left: a wide soft knee (warmer, more rounded). Centre: the mode's own curve (DRUMS: PEAKSLAYER's measured curve; CLEAN: half as wide). Right: a hard clip (crisper, more edge)." },
        { "clipAsym", "SPLIT", true, "SPLIT: move one line lower than the other. Left: the top is clipped deeper, right: the bottom. A lopsided clip adds even harmonics (a thicker, warmer grit); the offset it leaves is filtered out (5 Hz)." },
        { "slayShred", "SHRED", false, "SHRED (SLAY): how far under the line the moving threshold may reach. More: a coarser, louder crunch." },
        { "slayTilt", "TILT", true, "TILT (SLAY): the crunch darker (left) or brighter (right): moves the soft top of the erosion's own part (7 kHz at the centre)." },
        { "slayEdge", "EDGE", false, "EDGE (SLAY): deep inside a peak far over the line, the threshold comes back up to a clean flat top, so the crunch sits where the peak goes into and out of the clip (the corners, where aliasing is made)." },
        { "slayStereo", "STEREO", false, "STEREO (SLAY): 0%: the same noise on both sides (the crunch in the middle); 100%: each side its own (wider)." },
        { "maskHide", "HIDE", false, "HIDE (MASK): how far under the music's masking threshold the clipping distortion is kept. More: cleaner, a little less loud." },
        { "maskTilt", "TILT", true, "TILT (MASK): where the clipping's correction may go. Left: lower down (a warmer clip), right: higher up (brighter)." } };
    for (int i = 0; i < 8; ++i)
    {
        auto& q = k[(size_t) i]; q.id = defs[i].id; q.label = defs[i].label;
        q.s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        q.s.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        q.s.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        q.s.setTooltip (defs[i].tip);
        if (defs[i].bip) q.s.getProperties().set ("bipolar", true);
        q.a = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, defs[i].id, q.s);
        if (auto* prm = proc.apvts.getParameter (defs[i].id)) q.s.setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
        q.s.onValueChange = [this] { repaint(); };
        addChildComponent (q.s);
    }
    refresh();
}

void ClipDrawer::refresh()
{
    const int m = juce::roundToInt (proc.apvts.getRawParameterValue ("clipMode")->load());
    if (m == modeNow) return;
    modeNow = m;
    // 0 CLEAN, 1 SOFT, 2 HARD, 3 MASK, 4 SLAY, 5 DRUMS
    std::vector<int> ids;
    if (m == 0 || m == 5) ids = { 0, 1 };
    else if (m == 1 || m == 2) ids = { 1 };
    else if (m == 3) ids = { 6, 7 };
    else ids = { 0, 1, 2, 3, 4, 5 };
    shown.clear();
    for (int i = 0; i < 8; ++i) k[(size_t) i].s.setVisible (false);
    for (int i : ids) { shown.push_back (&k[(size_t) i]); k[(size_t) i].s.setVisible (true); }
    resized(); repaint();
}

void ClipDrawer::resized()
{
    drive.setBounds (16, 58, getWidth() - 32, 22);
    lowsBtn.setBounds (getWidth() / 2 - 30, 9, 92, 22);
    const int n = (int) shown.size(), step = 92, x0 = 16 + (getWidth() - 32 - n * step) / 2;
    for (int i = 0; i < n; ++i) shown[(size_t) i]->s.setBounds (x0 + i * step + (step - 72) / 2, 118, 72, 72);
}

void ClipDrawer::paint (juce::Graphics& g)
{
    using namespace juce;
    const auto r = getLocalBounds().toFloat();
    g.setColour (Colours::black.withAlpha (0.5f)); g.fillRoundedRectangle (r.translated (0, 3), 9);
    g.setColour (panel.brighter (0.06f)); g.fillRoundedRectangle (r, 9);
    g.setColour (green.withAlpha (0.45f)); g.drawRoundedRectangle (r.reduced (0.5f), 9, 1.0f);
    static const char* modes[6] = { "CLEAN", "SOFT", "HARD", "MASK", "SLAY", "DRUMS" };
    g.setFont (lnf.title (12.5f, 3.0f)); g.setColour (text);
    g.drawText ("CLIPPER " + String::fromUTF8 ("\xc2\xb7") + " ADVANCED", Rectangle<float> (16, 10, 260, 20), Justification::centredLeft, false);
    g.setColour (green); g.drawText (modes[jlimit (0, 5, modeNow)], Rectangle<float> (r.getWidth() - 136, 10, 120, 20), Justification::centredRight, false);
    // the fine drive
    g.setFont (lnf.title (10.5f, 2.4f)); g.setColour (text);
    g.drawText ("CLIP DRIVE", Rectangle<float> (20, 40, 120, 14), Justification::centredLeft, false);
    g.setFont (lnf.body (11.5f)); g.setColour (green);
    g.drawText ("+" + String (drive.getValue(), 2) + " dB", Rectangle<float> (140, 40, 90, 14), Justification::centredLeft, false);
    g.setFont (lnf.body (8.5f, 1.5f)); g.setColour (dim);
    g.drawText (String::fromUTF8 ("DRAG \xc2\xb7 ALT: FINE \xc2\xb7 OR DRAG THE LINES IN THE CLIP VIEW"), Rectangle<float> (r.getWidth() - 336, 40, 320, 14), Justification::centredRight, false);
    g.setColour (line); g.fillRect (16.0f, 94.0f, r.getWidth() - 32, 1.0f);
    // the knobs' names and values
    for (auto* q : shown)
    {
        const auto b = q->s.getBounds().toFloat();
        g.setFont (lnf.title (10.5f, 2.4f)); g.setColour (text);
        g.drawText (q->label, Rectangle<float> (b.getX() - 14, 102, b.getWidth() + 28, 14), Justification::centred, false);
        g.setFont (lnf.body (10.5f)); g.setColour (green);
        g.drawText (q->s.getTextFromValue (q->s.getValue()), Rectangle<float> (b.getX() - 18, b.getBottom() + 2, b.getWidth() + 36, 14), Justification::centred, false);
    }
    if (shown.empty()) { g.setFont (lnf.body (10.0f, 2.0f)); g.setColour (dim); g.drawText ("NOTHING MORE TO SET IN THIS MODE", Rectangle<float> (0, 130, r.getWidth(), 20), Justification::centred, false); }
}

//============================================================================== monitor
Monitor::Monitor (FlatlineProcessor& p, FlatLookAndFeel& l) : proc (p), lnf (l)
{
    for (auto* b : { &waveBtn, &specBtn, &snapBtn, &clipBtn })
    {
        b->getProperties().set ("kind", "seg"); b->getProperties().set ("size", 10.0f);
        b->setClickingTogglesState (false);
        addAndMakeVisible (*b);
    }
    waveBtn.setTooltip ("WAVE: the output over the last 4 seconds. Red from the top: how far the limiter turned it down. Amber marks on the ceiling: clipped. Mint from the bottom: how far UPWARD lifted it.");
    specBtn.setTooltip ("SPECTRUM: the sound going into the clipper and limiter (grey) and coming out (green). Red bars: where they work.");
    snapBtn.setTooltip ("SNAP: a test wave with a loud burst through the limiter at your settings: the ceiling, the gain reduction (red, hanging from the ceiling) and what is clipped (amber). It moves as you turn TIME, SNAP, BITE and CEILING, and opens by itself when you do.");
    clipBtn.setTooltip ("CLIP: the sound going into the clipper (before its DRIVE) and the lines it cuts at. Everything past a line is cut: red. The lines move with DRIVE (and with SECTIONS in the quiet parts); drag them to set DRIVE, hold ALT for fine moves.");
    clipBtn.onClick = [this] { setView (3, true); };
    waveBtn.onClick = [this] { setView (0, true); };
    specBtn.onClick = [this] { setView (1, true); };
    snapBtn.onClick = [this] { setView (2, true); };
    // the test wave: SAW or SINE
    for (auto* b : { &sawBtn, &sineBtn, &mixBtn })
    {
        b->getProperties().set ("kind", "seg"); b->getProperties().set ("size", 9.0f);
        b->setClickingTogglesState (false); addChildComponent (*b);
    }
    sawBtn.setButtonText ("SAW"); sineBtn.setButtonText ("SINE"); mixBtn.setButtonText ("MIX");
    mixBtn.setTooltip ("The test wave: a 55 Hz bass with 3 kHz ticks on top: where placing the gain changes well matters most.");
    mixBtn.onClick = [this] { proc.apvts.state.setProperty ("snapWave", 2, nullptr); demoKey = -1; repaint(); };
    sawBtn.setTooltip ("The test wave: a saw (all its speed is in the drop)."); sineBtn.setTooltip ("The test wave: a sine (fastest at the zero crossings).");
    sawBtn.onClick  = [this] { proc.apvts.state.setProperty ("snapWave", 0, nullptr); demoKey = -1; repaint(); };
    sineBtn.onClick = [this] { proc.apvts.state.setProperty ("snapWave", 1, nullptr); demoKey = -1; repaint(); };
    fftBuf.assign (8192, 0.0f); win.resize (4096);
    for (int i = 0; i < 4096; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) i / 4095.0f);
    specPre.assign (200, -120.0f); specPost.assign (200, -120.0f);
}
// the tooltip follows the view: only WAVE has the ceiling line, only CLIP has the clip lines
juce::String Monitor::getTooltip()
{
    switch (view())
    {
        case 0:  return "Drag the ceiling line up or down to set CEILING.";
        case 3:  return "Drag a clip line to set DRIVE (ALT: fine).";
        default: return {};
    }
}
bool Monitor::spectrum() const { return view() == 1; }
int Monitor::view() const
{
    const int v = (int) proc.apvts.state.getProperty ("view", 0);
    const bool snapStyle = juce::roundToInt (proc.apvts.getRawParameterValue ("style")->load()) == 4;
    return v == 2 && ! snapStyle ? 0 : juce::jlimit (0, 3, v);
}
void Monitor::setView (int v, bool byUser)
{
    if (byUser) autoBack = 0;
    proc.apvts.state.setProperty ("view", v, nullptr);
    repaint();
}
void Monitor::resized()
{
    clipBtn.setBounds (getWidth() - (getWidth() > 0 ? 306 : 0), 8, 60, 22);
    snapBtn.setBounds (getWidth() - 246, 8, 60, 22);
    waveBtn.setBounds (getWidth() - 186, 8, 70, 22);
    specBtn.setBounds (getWidth() - 116, 8, 104, 22);
    sawBtn.setBounds (14, getHeight() - 32, 40, 20); sineBtn.setBounds (54, getHeight() - 32, 40, 20); mixBtn.setBounds (94, getHeight() - 32, 40, 20);
}

// ---- SNAP: the test wave through a copy of the limiter
void Monitor::runSnapDemo()
{
    auto st = proc.currentSettings();
    st.style = fl::Style::Snap; st.gainDb = 0; st.upOn = false; st.clipOn = false; st.clipMask = false; st.transient = 0;
    st.truePeak = false; st.dither = 0; st.bypass = false; st.delta = false; st.link = 1.0;
    const int wave = (int) proc.apvts.state.getProperty ("snapWave", 0);
    const double key = st.snapTimeMs * 1.0e6 + st.snapAmount * 1.0e3 + st.snapBite * 10.0 + st.ceilingDb * 0.01 + wave * 1.0e9
                     + (st.snapSmart ? 3.0e10 : 0.0) + (st.snapHigh ? 1.3e11 : 0.0)
                     + (st.autoRelease ? 0.0 : st.releaseMs * 1.0e-5);
    if (key == demoKey) return;
    demoKey = key;
    const double fs = 24000.0;
    if (demo == nullptr) demo = std::make_unique<fl::Engine>();
    st.lowFocus = 0.0; st.focusPushDb = 0.0; st.sections = 0.0; demo->setSnapPath (true, st.snapHigh); demo->prepare (fs, 2);
    const int lat = demo->latency(), n = (int) (0.27 * fs);   // (HIGH: up to ~70 ms more to run through)
    const float ceil = (float) std::pow (10.0, std::clamp (st.ceilingDb, -12.0, 0.0) / 20.0);
    demoCeil = ceil;
    std::vector<float> x ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        const double t = i / fs, ph = std::fmod (t * 80.0, 1.0);
        double w = wave == 0 ? 2.0 * ph - 1.0 : std::sin (2.0 * juce::MathConstants<double>::pi * ph);
        if (wave == 2)
        {
            // a 55 Hz bass with a 3 kHz tick every 31 ms
            const double tb = std::fmod (t, 0.03125);
            w = 0.8 * std::sin (2.0 * juce::MathConstants<double>::pi * 55.0 * t) + 0.45 * std::sin (2.0 * juce::MathConstants<double>::pi * 3000.0 * tb) * std::exp (-tb * 400.0);
        }
        // a +8 dB burst from 100 to 200 ms (1 ms edges)
        const double e = 0.5 + 0.5 * std::tanh ((t - 0.1) / 0.0005) - (0.5 + 0.5 * std::tanh ((t - 0.2) / 0.0005));
        x[(size_t) i] = (float) (w * ceil * (0.55 + e * (1.4 - 0.55)));
    }
    demoY.assign ((size_t) n, 0.0f); demoG.assign ((size_t) n, 1.0f); demoPre.assign ((size_t) n, 0.0f);
    for (int i = 0; i < n + lat; ++i)
    {
        float a = i < n ? x[(size_t) i] : 0.0f, b = a;
        float* io[2] = { &a, &b };
        demo->process (io, 2, 1, st);
        const int j = i - lat;
        if (j >= 0) { demoY[(size_t) j] = a; demoG[(size_t) j] = (float) demo->dbgGain; demoPre[(size_t) j] = x[(size_t) j] * (float) demo->dbgGain; }
    }
}

void Monitor::paintSnap (juce::Graphics& g)
{
    using namespace juce;
    runSnapDemo();
    const auto r = getLocalBounds().toFloat();
    const float top = 40.0f, bottom = r.getHeight() - 42.0f, cy = 0.5f * (top + bottom), half = 0.5f * (bottom - top);
    const float yScale = half * 0.86f / jmax (0.05f, demoCeil * 1.4f);   // the burst's peak just inside the frame
    const int n = (int) demoY.size(); if (n < 2) return;
    const int i0 = (int) (0.06 * 24000.0), i1 = jmin (n - 1, (int) (0.24 * 24000.0));
    auto X = [&] (int i) { return 14.0f + (float) (i - i0) / (float) (i1 - i0) * (r.getWidth() - 28.0f); };
    auto Y = [&] (float v) { return cy - v * yScale; };
    // grid
    g.setColour (line.withAlpha (0.6f)); g.fillRect (14.0f, cy, r.getWidth() - 28.0f, 1.0f);
    // gain reduction: hangs from the ceiling lines inward (the ceiling times the gain)
    Path grT, grB;
    grT.startNewSubPath (X (i0), Y (demoCeil)); grB.startNewSubPath (X (i0), Y (-demoCeil));
    for (int i = i0; i <= i1; ++i) { grT.lineTo (X (i), Y (demoCeil * demoG[(size_t) i])); grB.lineTo (X (i), Y (-demoCeil * demoG[(size_t) i])); }
    grT.lineTo (X (i1), Y (demoCeil)); grT.closeSubPath(); grB.lineTo (X (i1), Y (-demoCeil)); grB.closeSubPath();
    g.setColour (red.withAlpha (0.28f)); g.fillPath (grT); g.fillPath (grB);
    g.setColour (red.withAlpha (0.8f)); g.strokePath (grT, PathStrokeType (1.0f)); g.strokePath (grB, PathStrokeType (1.0f));
    // the ceiling
    g.setColour (green.withAlpha (0.9f));
    g.fillRect (14.0f, Y (demoCeil) - 0.5f, r.getWidth() - 28.0f, 1.2f); g.fillRect (14.0f, Y (-demoCeil) - 0.5f, r.getWidth() - 28.0f, 1.2f);
    // the output: green, amber where it had to be clipped (the gain didn't get there in time)
    Path wave; wave.startNewSubPath (X (i0), Y (demoY[(size_t) i0]));
    for (int i = i0 + 1; i <= i1; ++i) wave.lineTo (X (i), Y (demoY[(size_t) i]));
    g.setColour (mint.withAlpha (0.9f)); g.strokePath (wave, PathStrokeType (1.3f));
    g.setColour (amber);
    for (int i = i0 + 1; i <= i1; ++i)
        if (std::abs (demoPre[(size_t) i]) > demoCeil * 1.002f || std::abs (demoPre[(size_t) i - 1]) > demoCeil * 1.002f)
            g.drawLine (X (i - 1), Y (demoY[(size_t) i - 1]), X (i), Y (demoY[(size_t) i]), 2.4f);
    // tags
    g.setFont (lnf.body (9.0f, 2.0f));
    g.setColour (red); g.drawText (String::fromUTF8 ("SNAP TEST  \xc2\xb7  GAIN REDUCTION"), Rectangle<float> (14, 12, 300, 12), Justification::centredLeft, false);
    g.setColour (dim);
    const auto st = proc.currentSettings();
    g.drawText (String ("TIME ") + (st.snapTimeMs < 0.01 ? String ("CLIP") : String (st.snapTimeMs, 1) + " MS") + "   SNAP " + String (roundToInt (st.snapAmount * 100)) + "%   BITE "
                + String (roundToInt (st.snapBite * 100)) + "%", Rectangle<float> (142, r.getHeight() - 29, 360, 14), Justification::centredLeft, false);
    g.setColour (green); g.fillRect (r.getWidth() - 270.0f, r.getHeight() - 23.0f, 14.0f, 2.0f);
    g.setColour (dim); g.drawText ("CEILING", Rectangle<float> (r.getWidth() - 252, r.getHeight() - 29, 70, 14), Justification::centredLeft, false);
    g.setColour (red.withAlpha (0.6f)); g.fillRect (r.getWidth() - 190.0f, r.getHeight() - 27.0f, 10.0f, 8.0f);
    g.setColour (dim); g.drawText ("REDUCTION", Rectangle<float> (r.getWidth() - 176, r.getHeight() - 29, 80, 14), Justification::centredLeft, false);
    g.setColour (amber); g.fillRect (r.getWidth() - 96.0f, r.getHeight() - 24.0f, 14.0f, 3.0f);
    g.setColour (dim); g.drawText ("CLIPPED", Rectangle<float> (r.getWidth() - 78, r.getHeight() - 29, 70, 14), Justification::centredLeft, false);
}

void Monitor::update()
{
    // SNAP style: its tab; turning one of its knobs opens the test view, and it goes back 4 s after the last turn
    const bool snapStyle = juce::roundToInt (proc.apvts.getRawParameterValue ("style")->load()) == 4;
    snapBtn.setVisible (snapStyle);
    clipBtn.setBounds (getWidth() - (snapStyle ? 306 : 246), 8, 60, 22);
    if (snapStyle)
    {
        const double key = proc.apvts.getRawParameterValue ("snapTime")->load() * 1.0e6 + proc.apvts.getRawParameterValue ("snapAmount")->load() * 1.0e3
                         + proc.apvts.getRawParameterValue ("snapBite")->load();
        if (key != lastKnobs)
        {
            if (lastKnobs >= 0.0 && view() != 2) { prevView = view(); setView (2, false); autoBack = juce::Time::getMillisecondCounter() + 4000; }
            else if (autoBack != 0) autoBack = juce::Time::getMillisecondCounter() + 4000;
            lastKnobs = key;
        }
        if (autoBack != 0 && juce::Time::getMillisecondCounter() > autoBack) { autoBack = 0; setView (prevView, false); }
    }
    const int v = view();
    snapBtn.setToggleState (v == 2, juce::dontSendNotification);
    waveBtn.setToggleState (v == 0, juce::dontSendNotification);
    specBtn.setToggleState (v == 1, juce::dontSendNotification);
    clipBtn.setToggleState (v == 3, juce::dontSendNotification);
    const int wave = (int) proc.apvts.state.getProperty ("snapWave", 0);
    sawBtn.setVisible (v == 2); sineBtn.setVisible (v == 2); mixBtn.setVisible (v == 2);
    sawBtn.setToggleState (wave == 0, juce::dontSendNotification); sineBtn.setToggleState (wave == 1, juce::dontSendNotification); mixBtn.setToggleState (wave == 2, juce::dontSendNotification);
    if (v == 2) { repaint(); return; }
    auto& e = proc.engine();
    const int w = e.colWrite.load (std::memory_order_acquire);
    const int n = juce::jmin (getWidth(), fl::Engine::kCols - 8, w);
    cols.resize ((size_t) n);
    for (int i = 0; i < n; ++i) cols[(size_t) i] = e.cols[(size_t) ((w - n + i) % fl::Engine::kCols)];
    if (spectrum())
    {
        const int sw = e.scopeWrite.load (std::memory_order_acquire);
        const double fs = proc.rate.load();
        auto analyse = [&] (const std::array<float, fl::Engine::kScope>& src, std::vector<float>& out)
        {
            std::fill (fftBuf.begin(), fftBuf.end(), 0.0f);
            for (int i = 0; i < 4096; ++i) fftBuf[(size_t) i] = src[(size_t) ((sw - 4096 + i + fl::Engine::kScope * 4) % fl::Engine::kScope)] * win[(size_t) i];
            fft.performFrequencyOnlyForwardTransform (fftBuf.data());
            for (int b = 0; b < 200; ++b)
            {
                const double f0 = 20.0 * std::pow (1000.0, b / 200.0), f1 = 20.0 * std::pow (1000.0, (b + 1) / 200.0);
                const double b0 = f0 / fs * 4096, b1 = f1 / fs * 4096;
                float m = 0;
                if (b1 - b0 < 1.0)
                {
                    // narrower than one FFT bin: read between bins, so the low end is a curve, not steps
                    const double bc = 0.5 * (b0 + b1); const int k = juce::jlimit (1, 2046, (int) bc); const float t = (float) (bc - k);
                    m = fftBuf[(size_t) k] * (1 - t) + fftBuf[(size_t) k + 1] * t;
                }
                else for (int k = juce::jmax (1, (int) b0); k < juce::jmin ((int) b1 + 1, 2048); ++k) m = juce::jmax (m, fftBuf[(size_t) k]);
                const float db = juce::Decibels::gainToDecibels (m / 1024.0f, -120.0f) + 3.0f * (float) std::log2 (juce::jmax (1.0, f0 / 1000.0));   // a +3 dB/oct tilt, so a mix reads level
                out[(size_t) b] = db > out[(size_t) b] ? 0.5f * out[(size_t) b] + 0.5f * db : juce::jmax (db, out[(size_t) b] - 1.5f);
            }
        };
        analyse (e.scopePre, specPre);
        analyse (e.scopePost, specPost);
    }
    repaint();
}

void Monitor::showClipView (bool on)
{
    if (on) { if (view() != 3) beforeClip = view(); setView (3, false); }
    else if (view() == 3) setView (beforeClip == 3 ? 0 : beforeClip, false);
}
void Monitor::mouseMove (const juce::MouseEvent& e)
{
    const bool onLine = view() == 3 ? (std::abs (e.position.y - lineTopY) < 8 || std::abs (e.position.y - lineBotY) < 8)
                                    : (view() == 0 && std::abs (e.position.y - ceilY) < 8);
    setMouseCursor (onLine ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
}
void Monitor::mouseDown (const juce::MouseEvent& e)
{
    if (view() == 3)
    {
        // grab a clip line: dragging it sets DRIVE (the line at ceiling / drive); ALT: fine
        dragLine = std::abs (e.position.y - lineTopY) < 10 ? 1 : std::abs (e.position.y - lineBotY) < 10 ? -1 : 0;
        if (dragLine != 0) { dragStartDrive = proc.apvts.getRawParameterValue ("clipDrive")->load(); lastDragY = e.position.y; if (auto* p = proc.apvts.getParameter ("clipDrive")) p->beginChangeGesture(); }
        return;
    }
    if (view() != 0 || std::abs (e.position.y - ceilY) > 10) return;
    dragCeil = true; dragStartDb = proc.apvts.getRawParameterValue ("ceiling")->load();
    if (auto* p = proc.apvts.getParameter ("ceiling")) p->beginChangeGesture();
}
void Monitor::mouseDrag (const juce::MouseEvent& e)
{
    if (dragLine != 0)
    {
        // a line moving away from the middle = less drive. dB per pixel from the view's scale (ALT: 20x finer)
        const float dy = e.position.y - lastDragY; lastDragY = e.position.y;
        const float lineLin = juce::jmax (0.02f, (dragLine > 0 ? (clipMid - lineTopY) : (lineBotY - clipMid)) / juce::jmax (1.0f, clipAmp) * clipScale);
        const float dbPerPx = 20.0f / std::log (10.0f) / juce::jmax (1.0f, clipAmp) * clipScale / lineLin * (e.mods.isAltDown() || e.mods.isShiftDown() ? 0.05f : 1.0f);
        dragStartDrive = juce::jlimit (0.0f, 12.0f, dragStartDrive + dy * (float) dragLine * dbPerPx);
        if (auto* p = proc.apvts.getParameter ("clipDrive")) p->setValueNotifyingHost (p->convertTo0to1 (dragStartDrive));
        return;
    }
    if (! dragCeil) return;
    if (auto* p = proc.apvts.getParameter ("ceiling"))
        p->setValueNotifyingHost (p->convertTo0to1 (juce::jlimit (-3.0f, 0.0f, std::round ((dragStartDb - (float) e.getDistanceFromDragStartY() * 0.02f) * 10.0f) / 10.0f)));
}
void Monitor::mouseUp (const juce::MouseEvent&)
{
    if (dragLine != 0) { if (auto* p = proc.apvts.getParameter ("clipDrive")) p->endChangeGesture(); dragLine = 0; }
    if (dragCeil) if (auto* p = proc.apvts.getParameter ("ceiling")) p->endChangeGesture();
    dragCeil = false;
}

void Monitor::paint (juce::Graphics& g)
{
    using namespace juce;
    const auto r = getLocalBounds().toFloat();
    g.setColour (screen); g.fillRoundedRectangle (r, 8);
    {
        Graphics::ScopedSaveState ss (g);
        Path clip; clip.addRoundedRectangle (r, 8); g.reduceClipRegion (clip);
        if (view() == 2) paintSnap (g); else if (view() == 3) paintClip (g); else if (spectrum()) paintSpectrum (g); else paintWave (g);
        // scanlines
        for (float y = 0; y < r.getHeight(); y += 3) { g.setColour (Colours::black.withAlpha (0.22f)); g.fillRect (0.0f, y, r.getWidth(), 1.0f); }
        g.setGradientFill (ColourGradient (Colours::transparentBlack, r.getCentreX(), r.getCentreY(), Colours::black.withAlpha (0.35f), 0, 0, true));
        g.fillRect (r);
    }
    // a solid well behind WAVE / SPECTRUM, so no line runs under the buttons
    {
        const float wx = (float) clipBtn.getX();
        const auto well = Rectangle<float> (wx - 4, (float) waveBtn.getY() - 3, (float) specBtn.getRight() - wx + 8, (float) waveBtn.getHeight() + 6);
        g.setColour (screen); g.fillRoundedRectangle (well, 7);
        g.setColour (line); g.drawRoundedRectangle (well.reduced (0.5f), 7, 1.0f);
    }
    g.setColour (line); g.drawRoundedRectangle (r.reduced (0.5f), 8, 1.0f);
}

void Monitor::paintWave (juce::Graphics& g)
{
    using namespace juce;
    const float W = (float) getWidth(), H = (float) getHeight();
    const float grTop = 22.0f, grH = 34.0f;          // the gain reduction lane (0..12 dB)
    ceilY = grTop + grH + 12.0f;
    const float liftH = 30.0f, bottom = H - liftH, cy = (ceilY + bottom) * 0.5f, amp = cy - ceilY;
    const float ceilLin = Decibels::decibelsToGain (proc.apvts.getRawParameterValue ("ceiling")->load());
    // grid
    g.setColour (Colour (0xff12201a));
    for (float y = ceilY; y < bottom; y += 38) g.fillRect (0.0f, y, W, 1.0f);
    for (float x = 0; x < W; x += W / 8) g.fillRect (x, grTop, 1.0f, bottom - grTop);
    g.setColour (Colour (0xff18302a)); g.fillRect (0.0f, cy, W, 1.0f);
    g.setColour (green.withAlpha (0.3f));
    for (float x = 0; x < W; x += 9) g.fillRect (x, 2 * cy - ceilY, 4.0f, 1.0f);
    const int n = (int) cols.size();
    const float x0 = W - (float) n;
    // the output trace
    if (n > 1)
    {
        Path hi, lo, band;
        for (int i = 0; i < n; ++i)
        {
            const auto& c = cols[(size_t) i];
            const float x = x0 + (float) i;
            const float yh = cy - jlimit (-1.2f, 1.2f, c.hi / ceilLin) * amp, yl = cy - jlimit (-1.2f, 1.2f, c.lo / ceilLin) * amp;
            if (i == 0) { hi.startNewSubPath (x, yh); lo.startNewSubPath (x, yl); } else { hi.lineTo (x, yh); lo.lineTo (x, yl); }
        }
        band = hi; for (int i = n - 1; i >= 0; --i) { const auto& c = cols[(size_t) i]; band.lineTo (x0 + (float) i, cy - jlimit (-1.2f, 1.2f, c.lo / ceilLin) * amp); } band.closeSubPath();
        g.setColour (green.withAlpha (0.16f)); g.fillPath (band);
        for (auto* p : { &hi, &lo })
        {
            g.setColour (green.withAlpha (0.25f)); g.strokePath (*p, PathStrokeType (3.5f));
            g.setColour (green.withAlpha (0.9f)); g.strokePath (*p, PathStrokeType (1.2f));
        }
    }
    // gain reduction lane, hanging from the top
    g.setColour (screen); g.fillRect (0.0f, 0.0f, W, grTop);
    g.setColour (Colour (0xff2a1416)); g.fillRect (0.0f, grTop, W, 1.0f);
    if (n > 1)
    {
        Path grP; grP.startNewSubPath (x0, grTop);
        for (int i = 0; i < n; ++i) grP.lineTo (x0 + (float) i, grTop + jmin (1.0f, cols[(size_t) i].gr / 12.0f) * grH);
        grP.lineTo (W, grTop); grP.closeSubPath();
        g.setColour (red.withAlpha (0.22f)); g.fillPath (grP);
        Path grL; for (int i = 0; i < n; ++i) { const float y = grTop + jmin (1.0f, cols[(size_t) i].gr / 12.0f) * grH; if (i == 0) grL.startNewSubPath (x0, y); else grL.lineTo (x0 + (float) i, y); }
        g.setColour (red); g.strokePath (grL, PathStrokeType (1.5f));
        // clip marks on the ceiling line
        for (int i = 0; i < n; ++i) if (cols[(size_t) i].clip > 0.05f) { g.setColour (amber.withAlpha (jmin (1.0f, 0.4f + cols[(size_t) i].clip))); g.fillRect (x0 + (float) i - 1, ceilY - 2.5f, 3.0f, 5.0f); }
        // lift lane at the bottom
        g.setColour (screen); g.fillRect (0.0f, bottom, W, liftH);
        g.setColour (Colour (0xff14301f)); g.fillRect (0.0f, bottom, W, 1.0f);
        Path lf; lf.startNewSubPath (x0, H);
        for (int i = 0; i < n; ++i) lf.lineTo (x0 + (float) i, H - 2 - jmin (1.0f, cols[(size_t) i].lift / 8.0f) * (liftH - 6));
        lf.lineTo (W, H); lf.closeSubPath();
        g.setColour (mint.withAlpha (0.16f)); g.fillPath (lf);
        Path ll; for (int i = 0; i < n; ++i) { const float y = H - 2 - jmin (1.0f, cols[(size_t) i].lift / 8.0f) * (liftH - 6); if (i == 0) ll.startNewSubPath (x0, y); else ll.lineTo (x0 + (float) i, y); }
        g.setColour (mint); g.strokePath (ll, PathStrokeType (1.3f));
    }
    // the ceiling
    g.setColour (green.withAlpha (0.12f)); g.fillRect (0.0f, ceilY - 6, W, 12.0f);
    g.setColour (green.withAlpha (0.35f)); g.fillRect (0.0f, ceilY - 2.5f, W, 5.0f);
    g.setColour (green); g.fillRect (0.0f, ceilY - 1.2f, W, 2.4f);
    const auto tab = Rectangle<float> (W - 128, ceilY + 7, 116, 22);
    g.setColour (Colour (0xff0f2a1c)); g.fillRoundedRectangle (tab, 4);
    g.setColour (dragCeil ? greenHot : green); g.drawRoundedRectangle (tab, 4, 1.0f);
    g.setFont (lnf.title (12.5f, 1.0f)); g.setColour (greenHot);
    g.drawText ("CEILING " + num (proc.apvts.getRawParameterValue ("ceiling")->load(), 1) + (proc.apvts.getRawParameterValue ("truePeak")->load() > 0.5f ? " dBTP" : " dB"), tab, Justification::centred, false);
    // labels
    g.setFont (lnf.body (9.0f, 2.0f));
    g.setColour (red); g.drawText ("LIMITER " + String::fromUTF8 ("\xc2\xb7") + " GAIN REDUCTION", Rectangle<float> (12, 4, 260, 14), Justification::centredLeft, false);
    g.setColour (amber); g.drawText (String::fromUTF8 ("\xe2\x96\xac") + " CLIPPED", Rectangle<float> (250, 4, 120, 14), Justification::centredLeft, false);
    g.setColour (dim); g.drawText ("0 / " + minus() + "6 / " + minus() + "12 dB", Rectangle<float> (W - 400, 4, 190, 14), Justification::centredRight, false);
    g.setColour (mint); g.drawText ("UPWARD " + String::fromUTF8 ("\xc2\xb7") + " LIFT", Rectangle<float> (12, bottom + 3, 200, 14), Justification::centredLeft, false);
    if (n < 4) { g.setColour (dim); g.setFont (lnf.body (11.0f, 3.0f)); g.drawText ("PLAY SOMETHING THROUGH SNAPLINE", getLocalBounds(), Justification::centred, false); }
}

// CLIP: the clipper's input (before DRIVE) with its lines. Drawn from the display columns (one per pixel: peak and
// trough), batched into three rectangle lists, so it costs about what the WAVE view does
void Monitor::paintClip (juce::Graphics& g)
{
    using namespace juce;
    const float W = (float) getWidth(), H = (float) getHeight();
    const float top = 40.0f, bottom = H - 30.0f;
    clipMid = (top + bottom) * 0.5f; clipAmp = (bottom - top) * 0.5f;
    const int n = (int) cols.size();
    const float x0 = W - (float) n;
    const bool on = proc.apvts.getRawParameterValue ("clipOn")->load() > 0.5f;
    // the scale: the loudest of the lines and the peaks in view, eased so it doesn't jump
    float want = 0.2f;
    for (const auto& c : cols) want = jmax (jmax (want, c.inHi, -c.inLo), jmax (c.lnTop, c.lnBot));
    want *= 1.12f;
    clipScale = want > clipScale ? want : clipScale + (want - clipScale) * 0.05f;
    auto Y = [&] (float v) { return clipMid - v / clipScale * clipAmp; };
    // grid
    g.setColour (Colour (0xff12201a));
    for (float x = 0; x < W; x += W / 8) g.fillRect (x, top, 1.0f, bottom - top);
    g.setColour (Colour (0xff18302a)); g.fillRect (0.0f, clipMid, W, 1.0f);
    // the wave: the part under the lines (green, brighter the closer it gets) and the part cut (red)
    RectangleList<float> calm, near, core;
    std::array<RectangleList<float>, 4> cut;   // by how much of the column was cut: a single peak .. most of it
    int cutCols = 0, live = 0; float deepest = 0.0f, nowDb = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const auto& c = cols[(size_t) i];
        const float x = x0 + (float) i, lt = jmax (1.0e-4f, c.lnTop), lb = jmax (1.0e-4f, c.lnBot);
        const float hiIn = jmin (c.inHi, lt), loIn = jmax (c.inLo, -lb);
        if (hiIn > loIn) ((jmax (c.inHi / lt, -c.inLo / lb) > 0.8f) ? near : calm).addWithoutMerging ({ x, Y (hiIn), 1.0f, jmax (1.0f, Y (loIn) - Y (hiIn)) });
        const float rm = jmin (c.inRms, jmin (lt, lb));   // the column's loudness: a brighter core inside the peaks
        if (rm > 1.0e-4f) core.addWithoutMerging ({ x, Y (rm), 1.0f, jmax (1.0f, Y (-rm) - Y (rm)) });
        const float over = jmax (c.inHi / lt, -c.inLo / lb);
        auto& cl = cut[(size_t) jlimit (0, 3, (int) (std::sqrt (c.cutFrac) * 4.0f))];
        if (c.inHi > lt) cl.addWithoutMerging ({ x, Y (c.inHi), 1.0f, Y (lt) - Y (c.inHi) });
        if (c.inLo < -lb) cl.addWithoutMerging ({ x, Y (-lb), 1.0f, Y (c.inLo) - Y (-lb) });
        if (c.inHi > 1.0e-4f || c.inLo < -1.0e-4f) ++live;
        if (over > 1.0f) { ++cutCols; deepest = jmax (deepest, 20.0f * std::log10 (over)); }
        if (i >= n - 12) nowDb = jmax (nowDb, over > 1.0f ? 20.0f * std::log10 (over) : 0.0f);
    }
    g.setColour (green.withAlpha (0.22f)); g.fillRectList (calm);
    g.setColour (green.withAlpha (0.42f)); g.fillRectList (near);
    g.setColour (greenHot.withAlpha (0.75f)); g.fillRectList (core);
    for (int k = 0; k < 4; ++k) { g.setColour (red.withAlpha ((on ? 0.35f + 0.2f * (float) k : 0.2f))); g.fillRectList (cut[(size_t) k]); }
    // the lines, as they were (they move with DRIVE, and with SECTIONS in the quiet parts)
    if (n > 1)
    {
        Path pt, pb;
        for (int i = 0; i < n; ++i)
        {
            const auto& c = cols[(size_t) i];
            const float x = x0 + (float) i;
            if (i == 0) { pt.startNewSubPath (x, Y (c.lnTop)); pb.startNewSubPath (x, Y (-c.lnBot)); }
            else { pt.lineTo (x, Y (c.lnTop)); pb.lineTo (x, Y (-c.lnBot)); }
        }
        const Colour lc = on ? red.brighter (0.2f) : dim;
        for (auto* p : { &pt, &pb }) { g.setColour (lc.withAlpha (0.25f)); g.strokePath (*p, PathStrokeType (5.0f)); g.setColour (lc); g.strokePath (*p, PathStrokeType (1.6f)); }
        lineTopY = Y (cols.back().lnTop); lineBotY = Y (-cols.back().lnBot);
        // the line's tab: where it cuts now (dB of the clipper's input) and how deep it has cut
        const float lDb = 20.0f * std::log10 (jmax (1.0e-4f, cols.back().lnTop));
        const auto tab = Rectangle<float> (W - 238, jlimit (top, bottom - 22, lineTopY - 26), 226, 20);
        g.setColour (Colour (0xff2a1214)); g.fillRoundedRectangle (tab, 4);
        g.setColour (dragLine != 0 ? red.brighter (0.5f) : red); g.drawRoundedRectangle (tab, 4, 1.0f);
        g.setFont (lnf.title (11.5f, 1.0f)); g.setColour (Colour (0xfff2d6d6));
        g.drawText (String ("LINE ") + num (lDb, 1) + " dB  " + String::fromUTF8 ("\xc2\xb7") + "  DRIVE " + num (proc.apvts.getRawParameterValue ("clipDrive")->load(), 2, true), tab, Justification::centred, false);
    }
    // the readout
    g.setFont (lnf.body (9.0f, 2.0f));
    g.setColour (red); g.drawText ("CLIPPER " + String::fromUTF8 ("\xc2\xb7") + " WHERE IT CUTS", Rectangle<float> (12, 12, 260, 14), Justification::centredLeft, false);
    g.setColour (text);
    const String stat = ! on ? String ("CLIPPER OFF: THE LINES SHOW WHERE IT WOULD CUT")
                             : (live > 0 ? "CUTS " + String (roundToInt (100.0f * (float) cutCols / (float) live)) + "% OF THE TIME  " + String::fromUTF8 ("\xc2\xb7") + "  DEEPEST " + String (deepest, 1)
                                           + " DB  " + String::fromUTF8 ("\xc2\xb7") + "  NOW " + String (nowDb, 1) + " DB" : String());
    g.drawText (stat, Rectangle<float> (12, bottom + 8, W - 24, 14), Justification::centredLeft, false);
    if (n < 4) { g.setColour (dim); g.setFont (lnf.body (11.0f, 3.0f)); g.drawText ("PLAY SOMETHING THROUGH SNAPLINE", getLocalBounds(), Justification::centred, false); }
}

void Monitor::paintSpectrum (juce::Graphics& g)
{
    using namespace juce;
    const float W = (float) getWidth(), H = (float) getHeight();
    const float l = 20, rgt = W - 30, top = 40, bot = H - 40;
    auto fx = [&] (double f) { return l + (float) (std::log (f / 20.0) / std::log (1000.0)) * (rgt - l); };
    auto dy = [&] (float d) { return top + (-d / 72.0f) * (bot - top); };
    g.setFont (lnf.body (9.0f));
    for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
    {
        g.setColour (Colour (0xff12201a)); g.fillRect (fx (f), top - 10, 1.0f, bot - top + 10);
        g.setColour (Colour (0xff5d6a6c)); g.drawText (f >= 1000 ? String ((int) (f / 1000)) + "k" : String ((int) f), Rectangle<float> (fx (f) - 20, bot + 8, 40, 12), Justification::centred, false);
    }
    for (float d = 0; d >= -60; d -= 12)
    {
        g.setColour (Colour (0xff12201a)); g.fillRect (l, dy (d), rgt - l, 1.0f);
        g.setColour (Colour (0xff4b5759)); g.drawText (d == 0 ? "0" : minus() + String ((int) -d), Rectangle<float> (rgt + 2, dy (d) - 6, 26, 12), Justification::centredLeft, false);
    }
    auto curve = [&] (const std::vector<float>& v)
    {
        Path p;
        for (int b = 0; b < 200; ++b) { const float x = l + (rgt - l) * ((float) b + 0.5f) / 200.0f, y = jlimit (top - 8, bot, dy (v[(size_t) b])); if (b == 0) p.startNewSubPath (x, y); else p.lineTo (x, y); }
        return p;
    };
    const auto pre = curve (specPre), post = curve (specPost);
    Path fill = post; fill.lineTo (rgt, bot); fill.lineTo (l, bot); fill.closeSubPath();
    g.setGradientFill (ColourGradient (green.withAlpha (0.28f), 0, top, green.withAlpha (0.02f), 0, bot, false)); g.fillPath (fill);
    g.setColour (Colour (0xff8b9698).withAlpha (0.75f)); g.strokePath (pre, PathStrokeType (1.3f));
    g.setColour (green.withAlpha (0.3f)); g.strokePath (post, PathStrokeType (4.0f));
    g.setColour (green); g.strokePath (post, PathStrokeType (1.6f));
    // where the clipper and limiter work: the drop from before to after, per band
    for (int b = 0; b < 200; b += 4)
    {
        float d = 0; for (int k = b; k < b + 4; ++k) d = jmax (d, specPre[(size_t) k] - specPost[(size_t) k]);
        if (d < 0.3f || specPre[(size_t) b] < -80) continue;
        const float x = l + (rgt - l) * ((float) b + 2.0f) / 200.0f, h = jmin (40.0f, d * 6.0f);
        g.setColour (red.withAlpha (0.8f)); g.fillRect (x - 1.6f, bot - h, 3.2f, h);
    }
    g.setFont (lnf.body (9.0f, 2.0f));
    g.setColour (Colour (0xff8b9698)); g.fillRect (16.0f, 14.0f, 14.0f, 2.5f);
    g.setColour (dim); g.drawText ("BEFORE", Rectangle<float> (36, 9, 80, 12), Justification::centredLeft, false);
    g.setColour (green); g.fillRect (106.0f, 14.0f, 14.0f, 2.5f);
    g.setColour (dim); g.drawText ("AFTER", Rectangle<float> (126, 9, 80, 12), Justification::centredLeft, false);
    g.setColour (red); g.fillRect (186.0f, 10.0f, 4.0f, 8.0f);
    g.setColour (dim); g.drawText ("WHERE IT WORKS", Rectangle<float> (196, 9, 160, 12), Justification::centredLeft, false);
    // under 120 Hz: LOW FOCUS; above it, in SNAP: what SMART (or the knobs) set
    {
        auto& e = proc.engine();
        const float xb = fx (120.0);
        g.setColour (Colour (0xff12201a).withAlpha (0.8f)); g.fillRect (xb, top - 10, 1.5f, bot - top + 10);
        g.setFont (lnf.body (9.0f, 1.5f));
        const float fv = proc.apvts.getRawParameterValue ("lowFocus")->load();
        const float pv = proc.apvts.getRawParameterValue ("focusPush")->load();
        const bool fOn = std::abs (fv) >= 0.5f, pOn = pv >= 0.005f;
        g.setColour (fOn || pOn ? amber : dim);
        g.drawText (fOn || pOn ? String ("LOW FOCUS ") + (fOn ? (fv > 0 ? "TIGHT " : "DENSE ") + String (roundToInt (std::abs (fv))) : String()) + (pOn ? " PUSH +" + String (pv, 1) : String())
                                 + "  " + String ((fOn ? e.focusNowDb.load() : 0.0f) + (pOn ? e.focusPushNowDb.load() : 0.0f), 1) + " DB"
                               : String ("LOW FOCUS: OFF"), Rectangle<float> (l + 4, top - 2, xb - l - 8, 12), Justification::centredLeft, true);
        if (roundToInt (proc.apvts.getRawParameterValue ("style")->load()) == 4)
        {
            const bool smart = proc.apvts.getRawParameterValue ("snapSmart")->load() > 0.5f;
            g.setColour (smart ? mint : dim);
            g.drawText ((smart ? String ("SMART  ") : String ("SNAP  ")) + "TIME " + String (e.smartTimeMs.load(), 1) + String::fromUTF8 (" MS  \xc2\xb7  BITE ") + String (roundToInt (e.smartBite.load() * 100.0f)) + "%",
                        Rectangle<float> (xb + 8, top - 2, 320, 12), Justification::centredLeft, false);
        }
    }
}

//============================================================================== content
FlatContent::FlatContent (FlatlineProcessor& p, FlatLookAndFeel& l)
    : proc (p), lnf (l), monitor (p, l), tank (*p.apvts.getParameter ("gain"), l)
{
    setSize (kW, kH);
    addAndMakeVisible (monitor);
    addAndMakeVisible (tank);

    struct Def { Knob* k; const char* id; const char* label; int x, y; const char* tip; bool bip; };
    const Def defs[] = {
        { &ceiling, "ceiling", "CEILING", 526, 584, "CEILING: the highest the output may go. By default SNAPLINE limits sample peaks (louder); switch to true peak in ADVANCED, with -1.0, when the track goes through MP3 or streaming encoders. You can also drag the line on the display.", false },
        { &release, "release", "RELEASE", 620, 584, "RELEASE: how fast the limiter lets go, from 1 ms to 10 s. With AUTO on (the default) STYLE picks a fast and a slow release and blends them with the music; turn AUTO off to set it yourself.", false },
        { &link, "link", "LINK", 714, 584, "LINK: how much the two sides are limited together. 100% keeps the stereo image still; lower is a little louder but can shift the image on hard peaks.", false },
        { &transient, "transient", "TRANSIENTS", 812, 584, "TRANSIENTS: turns up the attack of every hit before the limiter, so drums keep their snap even when you push hard. Costs a little loudness: the limiter has more peak to catch.", false },
        { &upAmount, "upAmount", "AMOUNT", 916, 584, "UPWARD AMOUNT: the most the quiet parts are lifted. The peaks aren't touched, so the song gets denser and louder without losing punch.", false },
        { &upBelow, "upBelow", "BELOW", 1006, 584, "BELOW: how far under the recent peaks a sound has to be to count as quiet. Lower lifts more of the music.", false },
        { &clipDrive, "clipDrive", "DRIVE", 1130, 584, "CLIPPER DRIVE: how hard the signal hits the clipper (4x oversampled) before the limiter. It shaves the very tips of the transients, so the limiter has less to do: louder, with a crisper edge.", false },
        { &snapTime, "snapTime", "TIME", 620, 584, "TIME (SNAP): how far ahead the limiter sees, from CLIP (0: the gain jumps sample by sample, a hard clip) to 20 ms (smooth limiting). Longer is cleaner and a little quieter; to catch a bass note's own steep moments, it needs about half its cycle (10-15 ms).", false },
        { &snapAmt, "snapAmount", "SNAP", 714, 584, "SNAP: where each change of gain happens. 0%: spread evenly over TIME (a normal limiter). 100%: gathered into the moments where the wave moves fastest (a saw's drop, a sine's zero crossings, the front of a hit), where a change of level bends the wave least and the hit itself covers it.", false },
        { &focus, "lowFocus", "LOW END", 415, 584, "LOW FOCUS: the contrast of the low end (under about 120 Hz), by how loud the bass is against the bass around it, not against a threshold. Right (TIGHT): the tails of 808s, the boom between kicks and the mud under a bass line go down, the hits stay: a tighter, clearer low end, and the limiter has less to do, so it can go louder. Left (DENSE): loud and quiet bass come closer together, for a fuller, steadier low end. It picks its own timing: quick on kicks (PUNCHY), slower on bass notes (SMOOTH). The split has no phase shift: at 0 nothing changes. Under it, PUSH lifts the lows where the limiter has room. 15 ms latency (always).", true },
        { &glue, "glue", "AMOUNT", 280, 584, "GLUE: a bus compressor before everything else, dialled in from nothing (0%) to the full sound of the type below it. LOUD, MEDIUM and SUBTLE are SOLID's Loud master bus, Classic center and Subtle glue; CLEAN WIDE is MASTERFUSE's main knob (its multiband glue, width and air) in its CLEAN way, without its limiter. Use it on a mix that isn't already squashed: on a finished loud master it mostly turns things down.", false },
        { &snapBite, "snapBite", "BITE", 812, 584, "BITE: how quickly the limiter lets go between peaks, set by the music's own pitch. 0%: the normal release. 100%: within about two cycles, so the highs are handled almost like a clip (louder, keeps the body up) while bass stays smooth. Listen for grit as you turn it up.", false },
    };
    for (const auto& d : defs)
    {
        auto& k = *d.k; k.id = d.id; k.label = d.label; k.c = { d.x, d.y };
        k.s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        k.s.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        k.s.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        k.s.setTooltip (d.tip);
        k.a = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, d.id, k.s);
        if (auto* prm = proc.apvts.getParameter (d.id)) k.s.setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
        k.s.onValueChange = [this] { repaint (200, 600, 1180, 100); };
        if (d.bip) k.s.getProperties().set ("bipolar", true);
        addAndMakeVisible (k.s);
    }

    // LOW FOCUS PUSH: a slider (it saves space), ALT for fine moves
    pushSlider.setTooltip ("PUSH: lifts the lows (under ~120 Hz) by up to this much, but only where the limiter has room: between the hits and under the peak it is already holding down. On the hits the lift steps aside, so the limiter never has to catch it. On a track that's thin in the low end it gives real loudness (a thin reese track: +0.8 LU at +6 dB, cleaner than an EQ boost); where the bass already fills the peaks it does little, by design. Drag; hold ALT (or SHIFT) for fine moves; double-click: off.");
    pushAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "focusPush", pushSlider);
    pushSlider.setDoubleClickReturnValue (true, 0.0);
    pushSlider.onValueChange = [this] { repaint (350, 500, 120, 204); };
    addAndMakeVisible (pushSlider);
    // SECTIONS: under GAIN (it rides the push into the clipper/limiter by the song's parts)
    sectionsSlider.setTooltip ("SECTIONS: the intro and the breakdown aren't pushed into the limiter like the drop. Click CALIBRATE (on the right) and play the loudest part (the drop) until it says DONE (~9 s). From then on, a part that sits under the drop in both loudness and low end gets less push into the clipper and limiter: at 100%, 2.5 dB less for every dB it sits more than 1 dB under the drop, up to 10 dB. In those parts it also eases the clipper and keeps SMART on its cleaner path. Only real part changes: it waits ~2 s before easing and is back to full push ~150 ms after the music gets loud. The drop is never touched. The same scale as PEAKSLAYER's SECTIONS. The session remembers the calibration. Drag; ALT for fine moves; double-click: off.");
    sectionsAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "sections", sectionsSlider);
    sectionsSlider.setDoubleClickReturnValue (true, 0.0);
    sectionsSlider.onValueChange = [this] { repaint (20, 660, 190, 44); };
    addChildComponent (sectionsSlider);                 // (SECTIONS is the song's parts now: no amount)

    // STYLE
    const char* names[5] = { "TRANSPARENT", "PUNCH", "DENSE", "SAFE", "SNAP" };
    const char* tips[5] = { "TRANSPARENT: 4 ms lookahead and a release that follows the music. The cleanest; the default.",
                            "PUNCH: a short lookahead lets the front of each hit through, and a fast release brings it back. Livelier, a little louder.",
                            "DENSE: quick in, quick out. The loudest and thickest; listen for distortion on bass.",
                            "SAFE: long lookahead and a slow release. The least distortion; gentle on acoustic and dynamic music.",
                            "SNAP: the gain changes where the wave moves fastest (the front of a hit, a bass note's steepest moments), where you hear it least. Its own knobs: TIME, SNAP, BITE (LINK and TRANSIENTS are in ADVANCED while it's on). Up to 15 ms more latency." };
    auto* styleP = proc.apvts.getParameter ("style");
    for (int i = 0; i < 5; ++i)
    {
        auto& b = styleBtn[i]; b.setButtonText (names[i]); b.getProperties().set ("kind", "seg"); b.getProperties().set ("size", 11.0f);
        b.setTooltip (tips[i]);
        b.onClick = [styleP, i] { styleP->setValueNotifyingHost (styleP->convertTo0to1 ((float) i)); };
        addAndMakeVisible (b);
    }
    atts.push_back (std::make_unique<juce::ParameterAttachment> (*styleP, [this] (float v) { for (int i = 0; i < 5; ++i) styleBtn[i].setToggleState (juce::roundToInt (v) == i, juce::dontSendNotification); showStyleKnobs(); }));
    atts.back()->sendInitialUpdate();

    auto toggle = [&] (juce::TextButton& b, const char* kind, float size, const char* tip)
    {
        b.getProperties().set ("kind", kind); b.getProperties().set ("size", size);
        b.setClickingTogglesState (true); b.setTooltip (tip); addAndMakeVisible (b);
    };
    toggle (limLowsBtn, "", 9.0f, "LONG LOWS: short tops, long lows. The part of the limiting the lows alone need is held for a bass cycle and let go slowly, so a bass wave or a kick is turned down, not squared off by the gain moving inside it; what the tops add on top is still caught fast. Costs almost no loudness. Off: everything is limited as fast as the style says, as before 1.4.");
    limLowsAtt = std::make_unique<juce::ButtonParameterAttachment> (*proc.apvts.getParameter ("limLows"), limLowsBtn);
    for (auto* b : { &meterBtn, &loadBtn }) { b->getProperties().set ("kind", "seg"); b->getProperties().set ("size", 7.5f); addAndMakeVisible (*b); }
    meterBtn.setTooltip ("METERS: integrated loudness, true peak, limiting, clipping, lift, punch and CLEAN.");
    loadBtn.setTooltip ("LOAD: what fills the limiter, band by band. Red bar: the band's share of the limiting. Dashed outline: its share of the loudness. "
                        "A band whose red bar is longer than its outline takes more headroom than it gives loudness: it glows, with how much more (x2.0) and how much "
                        "less the limiter would work with that band 3 dB lower at the source. Below: whether held bass notes or hits (kicks) fill the limiter, and "
                        "whether the lows are too wide. Measured over the song; click the panel to start again. Metering only: the sound isn't changed.");
    addChildComponent (loadHover);
    loadHover.tip = [this] (juce::Point<int> pt) { return loadTip (pt); };
    loadHover.click = [this] { proc.engine().load.resetReq.store (true); };
    meterBtn.onClick = [this] { setLoadView (false); };
    loadBtn.onClick = [this] { setLoadView (true); };
    setLoadView ((int) proc.apvts.state.getProperty ("meterView", 0) == 1);
    toggle (autoBtn, "", 9.0f, "AUTO RELEASE: STYLE picks the release and blends a fast and a slow one with the music. Off: RELEASE sets it.");
    toggle (upLed, "led", 9.0f, "UPWARD on or off: lifts the quiet parts before the clipper and limiter.");
    toggle (clipLed, "led", 9.0f, "CLIPPER on or off: a 4x oversampled clipper before the limiter.");
    toggle (bypassBtn, "", 10.5f, "BYPASS: the untouched sound at the same loudness, so you hear what SNAPLINE does, not just that it is louder.");
    toggle (deltaBtn, "", 12.0f, "DELTA: hear only what the clipper and limiter take away. If it sounds like the music, they are working too hard.");
    deltaBtn.getProperties().set ("red", true);
    autoAtt = std::make_unique<juce::ButtonParameterAttachment> (*proc.apvts.getParameter ("autoRelease"), autoBtn);
    upAtt = std::make_unique<juce::ButtonParameterAttachment> (*proc.apvts.getParameter ("upOn"), upLed);
    clipAtt = std::make_unique<juce::ButtonParameterAttachment> (*proc.apvts.getParameter ("clipOn"), clipLed);
    bypassAtt = std::make_unique<juce::ButtonParameterAttachment> (*proc.apvts.getParameter ("bypass"), bypassBtn);
    deltaAtt = std::make_unique<juce::ButtonParameterAttachment> (*proc.apvts.getParameter ("delta"), deltaBtn);

    // the clipper's mode: CLEAN / SOFT / HARD / MASK / SLAY
    auto* modeP = proc.apvts.getParameter ("clipMode");
    juce::TextButton* modeBtns[6] = { &cleanBtn, &softBtn, &hardBtn, &maskBtn, &slayBtn, &drumsBtn };
    for (int i = 0; i < 6; ++i)
    {
        auto* b = modeBtns[i];
        b->getProperties().set ("kind", "seg"); b->getProperties().set ("size", 8.5f); addAndMakeVisible (*b);
        b->onClick = [modeP, i] { modeP->setValueNotifyingHost (modeP->convertTo0to1 ((float) i)); };
    }
    cleanBtn.setTooltip ("CLEAN: a tight knee into the ceiling, 4x oversampled: the most transparent clip (the default).");
    softBtn.setTooltip ("SOFT: rounds the tips off over a wide knee: smooth and warm.");
    hardBtn.setTooltip ("HARD: cuts them flat: crisper and more aggressive.");
    maskBtn.setTooltip ("MASK: clips like HARD, then moves the distortion to where the music itself covers it, band by band, so you hear far less of it. You can push much harder before it sounds distorted. Adds about 21 ms of latency while it's on.");
    drumsBtn.setTooltip ("DRUMS: PEAKSLAYER's original curve (its measured knee), 4x oversampled: punchy drum clipping. SHAPE in the drawer bends it softer or harder.");
    slayBtn.setTooltip ("SLAY: PEAKSLAYER's erosion clipper: under the ceiling a second threshold moves with noise (SHRED: 3 dB by default), so the clip's corners turn into a fine grainy crunch instead of repeating aliasing tones. The crunch is kept out of the lows and soft in the top.");
    atts.push_back (std::make_unique<juce::ParameterAttachment> (*modeP, [this, modeBtns] (float v)
    {
        for (int i = 0; i < 6; ++i) modeBtns[i]->setToggleState (juce::roundToInt (v) == i, juce::dontSendNotification);
        if (drawer != nullptr) drawer->refresh();
        repaint();
    }));
    atts.back()->sendInitialUpdate();

    // the clipper's drawer (PEAKSLAYER's curves, the fine drive)
    drawer = std::make_unique<ClipDrawer> (proc, lnf);
    addChildComponent (*drawer);
    drawerBtn.getProperties().set ("kind", "seg"); drawerBtn.getProperties().set ("size", 8.5f);
    drawerBtn.setClickingTogglesState (true);
    drawerBtn.setButtonText (juce::String::fromUTF8 ("\xe2\x97\x82 MORE"));
    drawerBtn.setTooltip ("MORE: the clipper's drawer: a fine DRIVE slider and PEAKSLAYER's curve controls (SHAPE, SPLIT and each mode's own). The monitor switches to the CLIP view while it's open.");
    drawerBtn.onClick = [this] { setDrawer (drawerBtn.getToggleState()); };
    drawerBtn.setComponentID ("drawerBtn"); addAndMakeVisible (drawerBtn);
    if ((bool) proc.apvts.state.getProperty ("clipDrawer", false)) juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<FlatContent> (this)] { if (sp != nullptr) sp->setDrawer (true); });

    // GLUE's type: LOUD / MEDIUM / SUBTLE / CLEAN WIDE
    auto* glueP = proc.apvts.getParameter ("glueType");
    const char* glueNames[4] = { "LOUD", "MEDIUM", "SUBTLE", "CLEAN WIDE" };
    const char* glueTips[4] = { "LOUD: SOLID's Loud master bus: 2:1, 1 ms attack, AUTO release, +7.3 dB makeup: dense and loud, the peaks caught.",
                                "MEDIUM: SOLID's Classic center: 2:1, 30 ms attack, 0.1 s release: barely touching, the centre firmer.",
                                "SUBTLE: SOLID's Subtle glue: 2:1, 10 ms attack, AUTO release: a few dB that hold the mix together.",
                                "CLEAN WIDE: MASTERFUSE's main knob in its CLEAN way, without its limiter: three-band glue that doesn't turn the phase of the bands against each other (less for the limiter to catch), a wider top and some air." };
    for (int i = 0; i < 4; ++i)
    {
        auto& b = glueBtn[i];
        b.setButtonText (glueNames[i]); b.setTooltip (glueTips[i]);
        b.getProperties().set ("kind", "seg"); b.getProperties().set ("size", 8.5f); addAndMakeVisible (b);
        b.onClick = [glueP, i] { glueP->setValueNotifyingHost (glueP->convertTo0to1 ((float) i)); };
    }
    // SNAP's SMART / HIGH LAT (under TIME, SNAP and BITE while SNAP is on)
    {
        struct T { juce::TextButton* b; const char* id; const char* tip; };
        const T ts[] = {
            { &smartBtn, "snapSmart", "SMART: SNAPLINE reads what's coming (the look-ahead) and sets TIME and BITE moment by moment: a long, clean ramp where it's bass-heavy and steady, a short, punchy one on hits in the mids and top, a quicker release right after hits (where you don't hear it). The knobs show what it picked. Measured on your track at the same loudness: much less audible distortion than a fixed TIME." },
            { &highBtn, "snapHigh", "HIGH LAT: more look-ahead for SNAP: TIME up to 60 ms (SMART uses 40), about 80 ms of latency in all: for mastering and bouncing, not for playing live." } };
        for (auto& t : ts)
        {
            t.b->getProperties().set ("kind", "seg"); t.b->getProperties().set ("size", 8.5f); t.b->setTooltip (t.tip);
            addChildComponent (*t.b);
            auto* prm = proc.apvts.getParameter (t.id);
            auto* btn = t.b;
            btn->onClick = [prm, btn] { prm->setValueNotifyingHost (btn->getToggleState() ? 0.0f : 1.0f); };
            atts.push_back (std::make_unique<juce::ParameterAttachment> (*prm, [this, btn] (float v) { btn->setToggleState (v > 0.5f, juce::dontSendNotification); repaint(); }));
            atts.back()->sendInitialUpdate();
        }
    }

    atts.push_back (std::make_unique<juce::ParameterAttachment> (*glueP, [this] (float v)
    {
        for (int i = 0; i < 4; ++i) glueBtn[i].setToggleState (juce::roundToInt (v) == i, juce::dontSendNotification);
    }));
    atts.back()->sendInitialUpdate();
    for (const char* id : { "upOn", "clipOn", "clipMode", "autoRelease", "ceiling", "target", "gain", "glue" })
        atts.push_back (std::make_unique<juce::ParameterAttachment> (*proc.apvts.getParameter (id), [this] (float) { repaint(); }));

    // ADVANCED: a menu
    advBtn.getProperties().set ("size", 12.0f);
    advBtn.setTooltip ("ADVANCED: true-peak detection, lookahead and dither.");
    advBtn.onClick = [this]
    {
        juce::PopupMenu m;
        m.setLookAndFeel (&lnf);
        const bool tpOn = proc.apvts.getRawParameterValue ("truePeak")->load() > 0.5f;
        const int dith = juce::roundToInt (proc.apvts.getRawParameterValue ("dither")->load());
        m.addSectionHeader ("TRUE PEAK");
        m.addItem (2, "Sample peak (louder; the default)", true, ! tpOn);
        m.addItem (1, "True peak (8x: safest for MP3 / streaming encoders)", true, tpOn);
        const int look = juce::roundToInt (proc.apvts.getRawParameterValue ("lookahead")->load());
        const char* lookNames[8] = { "Auto (set by STYLE)", "0.5 ms", "1 ms", "1.5 ms", "2 ms", "3 ms", "4 ms", "5 ms" };
        m.addSectionHeader ("LOOKAHEAD (shorter: punchier, longer: cleaner)");
        for (int i = 0; i < 8; ++i) m.addItem (20 + i, lookNames[i], true, look == i);
        if (juce::roundToInt (proc.apvts.getRawParameterValue ("style")->load()) == 4)
        {
            // SNAP's knobs take LINK's and TRANSIENTS' places: here they are
            const int lk = juce::roundToInt (proc.apvts.getRawParameterValue ("link")->load());
            const int tr = juce::roundToInt (proc.apvts.getRawParameterValue ("transient")->load());
            m.addSectionHeader ("LINK (SNAP)");
            for (int v : { 100, 80, 60, 40, 0 }) m.addItem (100 + v, juce::String (v) + "%", true, lk == v);
            m.addSectionHeader ("TRANSIENTS (SNAP)");
            for (int v : { 0, 15, 30, 50, 75 }) m.addItem (300 + v, juce::String (v) + "%", true, tr == v);
        }
        m.addSectionHeader ("DITHER (last plugin before a fixed-point export)");
        m.addItem (10, "Off", true, dith == 0);
        m.addItem (11, "24-bit", true, dith == 1);
        m.addItem (12, "16-bit", true, dith == 2);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (advBtn), [this] (int r)
        {
            auto set = [this] (const char* id, float v) { if (auto* p = proc.apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v)); };
            if (r >= 300) set ("transient", (float) (r - 300)); else if (r >= 100) set ("link", (float) (r - 100));
            else if (r == 1) set ("truePeak", 1); else if (r == 2) set ("truePeak", 0);
            else if (r >= 20) set ("lookahead", (float) (r - 20));
            else if (r >= 10) set ("dither", (float) (r - 10));
            repaint();
        });
    };
    addAndMakeVisible (advBtn);

    // TARGET + LEARN
    learnBtn.getProperties().set ("size", 10.0f);
    learnBtn.setTooltip ("LEARN: 1) set CLIPPER (and the rest) until you hear no distortion. 2) Play the loudest part of the song: CALIBRATING fills up over about 10 seconds. "
                         "3) When it reads LEARN, click it: SNAPLINE sets GAIN so the loudest moment hits TARGET, then checks once more. Changing a setting starts the calibration again.");
    learnBtn.onClick = [this] { if (learning) { learning = false; learnMsg = {}; } else startLearn(); };
    addAndMakeVisible (learnBtn);
    // SECTIONS - MANUAL: the song's parts (the button in the GAIN panel, where SECTIONS is)
    partsBtn.setTooltip ("PARTS: the song's parts - where each starts (bars or time, or SET at the DAW's cursor), its GAIN, its FADE in, and its GLUE / LOW FOCUS / clipper DRIVE. While a part plays, the knobs move to its values; one it leaves empty goes back to your own setting.");
    partsBtn.onClick = [this] { openParts(); };
    addAndMakeVisible (partsBtn);
    if (std::getenv ("FL_SHOW_PARTS") || proc.partsOpen) juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<FlatContent> (this)] { if (sp) sp->openParts(); });   // (test host)
    auto* targetP = proc.apvts.getParameter ("target");
    for (auto* b : { &tMinus, &tPlus }) { b->getProperties().set ("size", 13.0f); addAndMakeVisible (*b); }
    tMinus.setButtonText (minus()); tMinus.setTooltip ("TARGET: the loudness to aim for (short-term LUFS)."); tPlus.setTooltip (tMinus.getTooltip());
    tMinus.onClick = [targetP] { targetP->setValueNotifyingHost (targetP->convertTo0to1 (targetP->convertFrom0to1 (targetP->getValue()) - 0.5f)); };
    tPlus.onClick = [targetP] { targetP->setValueNotifyingHost (targetP->convertTo0to1 (targetP->convertFrom0to1 (targetP->getValue()) + 0.5f)); };

    // presets
    for (auto* b : { &prevBtn, &nextBtn }) { b->getProperties().set ("size", 13.0f); addAndMakeVisible (*b); }
    prevBtn.setButtonText (juce::String::fromUTF8 ("\xe2\x80\xb9")); nextBtn.setButtonText (juce::String::fromUTF8 ("\xe2\x80\xba"));
    refreshPresetBox();
    presetBox.onChange = [this] { const int i = presetBox.getSelectedId() - 1; if (i >= 0 && i != proc.currentPreset) { proc.loadPreset (i); repaint(); } };
    prevBtn.onClick = [this] { const int n = (int) FlatlineProcessor::presets().size(); proc.loadPreset ((proc.currentPreset + n - 1) % n); refreshPresetBox(); repaint(); };
    nextBtn.onClick = [this] { const int n = (int) FlatlineProcessor::presets().size(); proc.loadPreset ((proc.currentPreset + 1) % n); refreshPresetBox(); repaint(); };
    addAndMakeVisible (presetBox);

    // HELP
    {
        juce::PropertiesFile::Options o;
        o.applicationName = "SNAPLINE"; o.folderName = "SNAPLINE"; o.filenameSuffix = ".settings"; o.osxLibrarySubFolder = "Application Support";
        settings = std::make_unique<juce::PropertiesFile> (o);
    }
    helpBtn.getProperties().set ("kind", "round"); helpBtn.setClickingTogglesState (true);
    helpBtn.onClick = [this] { setHelp (helpBtn.getToggleState()); };
    addAndMakeVisible (helpBtn);
    setHelp (settings->getBoolValue ("showHelp", false));

    resized();
    startTimerHz (30);
}

FlatContent::~FlatContent() { stopTimer(); }

void FlatContent::refreshPresetBox()
{
    presetBox.clear (juce::dontSendNotification);
    int id = 1; for (const auto& pr : FlatlineProcessor::presets()) presetBox.addItem (pr.name, id++);
    presetBox.setSelectedId (proc.currentPreset + 1, juce::dontSendNotification);
    presetBox.setTooltip (FlatlineProcessor::presets()[(size_t) juce::jlimit (0, (int) FlatlineProcessor::presets().size() - 1, proc.currentPreset)].desc);
}

void FlatContent::setHelp (bool on)
{
    helpBtn.setToggleState (on, juce::dontSendNotification);
    tooltips = on ? std::make_unique<juce::TooltipWindow> (this, 500) : nullptr;
    if (tooltips) tooltips->setLookAndFeel (&lnf);
    helpBtn.setTooltip ("Help is on: hover over any control to see what it does. Click to turn the pop-ups off.");
    settings->setValue ("showHelp", on); settings->saveIfNeeded();
}

void FlatContent::setDrawer (bool open)
{
    drawerBtn.setToggleState (open, juce::dontSendNotification);
    proc.apvts.state.setProperty ("clipDrawer", open, nullptr);   // (the session remembers it)
    drawerBtn.setButtonText (juce::String::fromUTF8 (open ? "\xe2\x96\xb8 LESS" : "\xe2\x97\x82 MORE"));
    drawer->refresh(); drawer->setVisible (open); if (open) drawer->toFront (false);
    monitor.showClipView (open);
}

void FlatContent::showStyleKnobs()
{
    const bool snap = juce::roundToInt (proc.apvts.getRawParameterValue ("style")->load()) == 4;
    for (auto* k : { &release, &link, &transient }) k->s.setVisible (! snap);
    for (auto* k : { &snapTime, &snapAmt, &snapBite }) k->s.setVisible (snap);
    for (auto* b : { &smartBtn, &highBtn }) b->setVisible (snap);
    autoBtn.setVisible (! snap);
    repaint();
}

void FlatContent::openParts()
{
    nd::PartsLook lk { juce::Colour (0xff111618), panel, line, text, dim, green, greenHot, amber,
                       [this] (float s) { return lnf.title (s, s * 0.12f); }, [this] (float s) { return lnf.body (s); } };
    std::array<nd::PartSetting, 3> sets { nd::PartSetting { "glue", "GLUE", 0.0f, 100.0f, 1.0f, 0, "%" },
                                          nd::PartSetting { "lowFocus", "LOW FOCUS", -100.0f, 100.0f, 1.0f, 0, "%" },
                                          nd::PartSetting { "clipDrive", "CLIP DRIVE", 0.0f, 12.0f, 1.0f, 1, "dB" } };
    if (partsPanel != nullptr) { partsPanel->toFront (true); return; }
    partsPanel = std::make_unique<nd::PartsPanel> (proc.partsModel, proc.parts, sets, lk);
    proc.partsOpen = true;
    partsPanel->onClose = [self = juce::Component::SafePointer<FlatContent> (this)] { if (self) self->proc.partsOpen = false; juce::MessageManager::callAsync ([sp = self] { if (sp) sp->partsPanel.reset(); }); };
    addAndMakeVisible (*partsPanel); partsPanel->setBounds (getLocalBounds()); partsPanel->toFront (true);
}

void FlatContent::resized()
{
    partsBtn.setBounds (150, 487, 52, 20);
    if (partsPanel != nullptr) partsPanel->setBounds (getLocalBounds());
    monitor.setBounds (20, 86, 1060, 330);
    tank.setBounds (115 - 76, 594 - 76, 152, 152);
    for (auto* k : knobs) k->s.setBounds (k->c.x - 42, k->c.y - 42, 84, 84);
    int x = 956; const int w[5] = { 98, 60, 58, 50, 52 };
    for (int i = 0; i < 5; ++i) { styleBtn[i].setBounds (x, 20, w[i], 28); x += w[i]; }
    prevBtn.setBounds (394, 20, 28, 28); presetBox.setBounds (428, 18, 204, 32); nextBtn.setBounds (638, 20, 28, 28);
    helpBtn.setBounds (1322, 15, 40, 40);
    meterBtn.setBounds (1262, 240, 46, 15); loadBtn.setBounds (1310, 240, 40, 15); loadHover.setBounds (1096, 258, 264, 204);
    autoBtn.setBounds (595, 664, 50, 20); limLowsBtn.setBounds (674, 664, 84, 20);
    smartBtn.setBounds (590, 664, 60, 20); highBtn.setBounds (780, 664, 64, 20);
    upLed.setBounds (878, 486, 20, 20); clipLed.setBounds (1068, 486, 20, 20);
    cleanBtn.setBounds (1066, 662, 44, 19); drumsBtn.setBounds (1110, 662, 46, 19); softBtn.setBounds (1156, 662, 38, 19);
    hardBtn.setBounds (1066, 682, 42, 19); maskBtn.setBounds (1108, 682, 42, 19); slayBtn.setBounds (1150, 682, 44, 19);
    drawerBtn.setBounds (1152, 487, 44, 18);
    if (drawer != nullptr) drawer->setBounds (480, 476, 574, 228);
    glueBtn[0].setBounds (226, 662, 54, 19); glueBtn[1].setBounds (280, 662, 54, 19);
    glueBtn[2].setBounds (226, 682, 54, 19); glueBtn[3].setBounds (280, 682, 54, 19);
    bypassBtn.setBounds (1222, 494, 136, 40); deltaBtn.setBounds (1222, 542, 136, 40); advBtn.setBounds (1222, 590, 136, 40);
    pushSlider.setBounds (358, 669, 104, 18);
    sectionsSlider.setBounds (28, 684, 174, 18);
    learnBtn.setBounds (1108, 190, 116, 26); tMinus.setBounds (1232, 190, 26, 26); tPlus.setBounds (1322, 190, 26, 26);
}

void FlatContent::mouseDown (const juce::MouseEvent& e)
{
    // click the INTEGRATED box to start measuring again
    if (loadView && juce::Rectangle<int> (1096, 236, 264, 226).contains (e.getPosition())) proc.engine().load.resetReq.store (true);
    else if (juce::Rectangle<int> (1096, 236, 264, 70).contains (e.getPosition())) { proc.engine().resetMeters.store (true); learnMsg = {}; }
    // click SECTIONS' readout: CALIBRATE (then play the loudest part until DONE); again: calibrate again
    if (juce::Rectangle<int> (30, 666, 176, 22).contains (e.getPosition())) openParts();
}

void FlatContent::startLearn()
{
    learning = true; learnTicks = 0; learnGood = 0; learnMsg = "LISTENING";
}

void FlatContent::timerCallback()
{
    auto& e = proc.engine();
    auto ease = [] (float& v, float t, float k) { v += (t - v) * k; };
    lufsS = e.lufsS.load(); lufsI = e.lufsI.load(); tp = e.tpMax.load();
    const float g = e.grNow.load(); gr = g > gr ? g : gr + (g - gr) * 0.25f;
    grMax = e.grMax.load();
    const float c = e.clipNow.load(); clip = c > clip ? c : clip + (c - clip) * 0.2f;
    ease (lift, e.liftNow.load(), 0.3f);
    ease (clean, e.clean.load(), 0.2f);
    plr = (tp > -100 && lufsI > -70) ? tp - lufsI : 0.0f;
    {   // LOAD
        auto& L = e.load;
        for (int i = 0; i < 6; ++i) { ease (ldLim[(size_t) i], L.limShare[(size_t) i].load(), 0.15f); ease (ldLoud[(size_t) i], L.loudShare[(size_t) i].load(), 0.15f); ease (ldSave[(size_t) i], L.saveDb[(size_t) i].load(), 0.15f); }
        ease (ldHeld, L.heldFrac.load(), 0.15f); ldSide = L.sideDb.load(); ldLimited = L.limitedFrac.load();
        for (int i = 0; i < 6; ++i)
        {
            const auto u = (size_t) i;
            ldLufs[u] = L.bandLufs[u].load(); ldPeak[u] = L.bandPeakDb[u].load(); ldCrest[u] = L.bandCrest[u].load();
            ldFreq[u] = L.bandFreq[u].load(); ldBHeld[u] = L.bandHeld[u].load(); ldBSide[u] = L.bandSideDb[u].load();
        }
    }
    // alarm states
    monitor.alarm = (gr > 9.0f || (clean < 70.0f && lufsS > -60)) ? 2 : (gr > 4.5f || (clean < 88.0f && lufsS > -60)) ? 1 : 0;
    monitor.update();

    // CALIBRATING: the last 10 s of short-term loudness at the current settings. Any change to the sound (GAIN, CLIPPER,
    // STYLE...) starts it again: short-term needs 3 s to show the change, so it waits that long, then remembers up to 10 s.
    {
        float sig = 0;
        for (const char* id : { "gain", "ceiling", "style", "autoRelease", "release", "link", "transient", "upOn", "upAmount", "upBelow",
                                "clipOn", "clipDrive", "clipMode", "glueType", "glue", "truePeak", "lookahead", "bypass", "delta",
                                "snapTime", "snapAmount", "snapBite", "snapSmart", "lowFocus", "focusPush", "sections", "snapHigh" })
            sig = sig * 1.37f + proc.apvts.getRawParameterValue (id)->load();
        if (std::abs (sig - lastGain) > 1e-4f * (1.0f + std::abs (sig))) { lastGain = sig; hist.clear(); settle = 95; if (! learning && learnMsg == "TARGET HIT") learnMsg = {}; }
        if (settle > 0) --settle;
        else if (lufsS > -60.0f) { hist.push_back (lufsS); if (hist.size() > 300) hist.erase (hist.begin()); }
    }
    // LEARN: aims the loudest moment of what it has heard at TARGET. Press it after the loud part has played a moment
    // and it sets GAIN at once; then it listens 1 s more (after the 3 s settle) to fine-tune.
    if (learning && hist.size() >= 30)
    {
        const float target = proc.apvts.getRawParameterValue ("target")->load();
        const float loudest = *std::max_element (hist.begin(), hist.end());
        const float diff = target - loudest;
        auto* gp = proc.apvts.getParameter ("gain");
        const float gain = gp->convertFrom0to1 (gp->getValue());
        if (std::abs (diff) < 0.5f) { learning = false; learnMsg = "TARGET HIT"; }
        else
        {
            // the limiter gives back less than the GAIN added, so each step aims a touch past and then checks
            const float ng = juce::jlimit (0.0f, 20.0f, std::round ((gain + juce::jlimit (-8.0f, 8.0f, diff * (diff > 0 ? 1.15f : 1.0f))) * 10.0f) / 10.0f);
            if (std::abs (ng - gain) < 0.05f) { learning = false; learnMsg = diff > 0 ? "GAIN AT MAX" : "GAIN AT 0"; }
            else { gp->setValueNotifyingHost (gp->convertTo0to1 (ng)); learnMsg = "ADJUSTING"; }
            if (++learnTicks > 8) { learning = false; learnMsg = {}; }   // safety: never loops forever on music that won't settle
        }
    }
    const bool ready = hist.size() >= 300;
    learnBtn.setButtonText (learning ? (learnMsg == "ADJUSTING" ? "ADJUSTING..." : "LISTENING...")
                            : learnMsg == "TARGET HIT" ? "TARGET HIT" : ready ? "LEARN" : "CALIBRATING");
    learnBtn.setToggleState (learning || learnMsg == "TARGET HIT", juce::dontSendNotification);
    learnBtn.getProperties().set ("ready", ready);
    calib = (float) hist.size() / 300.0f;

    if (autoBtn.isVisible() == (juce::roundToInt (proc.apvts.getRawParameterValue ("style")->load()) == 4)) showStyleKnobs();
    if (proc.apvts.getRawParameterValue ("snapSmart")->load() > 0.5f && snapTime.s.isVisible()) repaint (570, 620, 300, 40);
    const bool autoRel = proc.apvts.getRawParameterValue ("autoRelease")->load() > 0.5f;
    release.s.setEnabled (! autoRel);
    upAmount.s.setEnabled (upLed.getToggleState()); upBelow.s.setEnabled (upLed.getToggleState());
    clipDrive.s.setEnabled (clipLed.getToggleState());
    for (auto* b : { &cleanBtn, &softBtn, &hardBtn, &maskBtn, &slayBtn, &drumsBtn }) b->setEnabled (clipLed.getToggleState());
    repaint (0, 70, kW, 400);
    if (std::abs (proc.apvts.getRawParameterValue ("lowFocus")->load()) >= 0.5f || proc.apvts.getRawParameterValue ("focusPush")->load() >= 0.005f)
        repaint (350, 500, 120, 204);   // the LOW FOCUS meters
    if (proc.apvts.getRawParameterValue ("sections")->load() >= 0.05f) repaint (20, 660, 190, 44);
}

void FlatContent::renderBackground (float scale)
{
    using namespace juce;
    bgScale = scale;
    bg = Image (Image::RGB, roundToInt (kW * scale), roundToInt (kH * scale), false);
    Graphics g (bg);
    g.addTransform (AffineTransform::scale (scale));
    g.setGradientFill (ColourGradient (Colour (0xff141a1b), 0, 0, Colour (0xff0b0e0f), 0, (float) kH, false)); g.fillAll();
    for (int x = 0; x < kW; x += 3) { g.setColour (Colours::white.withAlpha (0.012f)); g.fillRect ((float) x, 0.0f, 1.0f, (float) kH); }
    // header
    g.setGradientFill (ColourGradient (Colour (0xff1a2022), 0, 0, Colour (0xff121718), 0, 70, false)); g.fillRect (0, 0, kW, 70);
    g.setColour (line); g.fillRect (0, 70, kW, 1);
    g.setFont (lnf.body (10.0f, 3.0f)); g.setColour (dim);
    g.drawText ("CLEAN LOUDNESS", Rectangle<float> (220, 28, 150, 14), Justification::centredLeft, false);
    // STYLE well
    g.setColour (Colour (0xff0a0d0e)); g.fillRoundedRectangle (952, 16, 326, 36, 7);
    g.setColour (line); g.drawRoundedRectangle (952.5f, 16.5f, 325, 35, 7, 1);
    // panels
    auto box = [&] (Rectangle<float> r)
    {
        g.setColour (Colours::black.withAlpha (0.4f)); g.fillRoundedRectangle (r.translated (0, 2), 9);
        g.setColour (panel); g.fillRoundedRectangle (r, 9);
        g.setColour (line); g.drawRoundedRectangle (r.reduced (0.5f), 9, 1);
    };
    box ({ 20, 426, 1060, 36 });
    box ({ 20, 476, 190, 228 }); box ({ 220, 476, 120, 228 }); box ({ 350, 476, 120, 228 }); box ({ 480, 476, 380, 228 }); box ({ 870, 476, 180, 228 }); box ({ 1060, 476, 140, 228 }); box ({ 1210, 476, 160, 228 });
    auto screenBox = [&] (Rectangle<float> r)
    {
        g.setColour (screen); g.fillRoundedRectangle (r, 7);
        g.setColour (line); g.drawRoundedRectangle (r.reduced (0.5f), 7, 1);
    };
    screenBox ({ 1096, 86, 264, 142 }); screenBox ({ 1096, 236, 264, 70 }); screenBox ({ 1096, 314, 264, 70 }); screenBox ({ 1096, 392, 264, 70 });
    // section heads
    g.setFont (lnf.title (12.5f, 3.0f)); g.setColour (text);
    g.drawText ("GAIN", Rectangle<float> (34, 486, 100, 20), Justification::centredLeft, false);
    g.drawText ("GLUE", Rectangle<float> (234, 486, 100, 20), Justification::centredLeft, false);
    g.drawText ("LOW FOCUS", Rectangle<float> (364, 486, 104, 20), Justification::centredLeft, false);
    g.drawText ("LIMITER", Rectangle<float> (516, 486, 120, 20), Justification::centredLeft, false);
    g.drawText ("UPWARD", Rectangle<float> (904, 486, 120, 20), Justification::centredLeft, false);
    g.drawText ("CLIPPER", Rectangle<float> (1094, 486, 100, 20), Justification::centredLeft, false);
    // the limiter's light is always on
    { const auto d = Rectangle<float> (11, 11).withCentre ({ 502, 496 }); g.setColour (green.withAlpha (0.35f)); g.fillEllipse (d.expanded (4)); g.setColour (green); g.fillEllipse (d); }
}

void FlatContent::paint (juce::Graphics& g)
{
    using namespace juce;
    const float ps = g.getInternalContext().getPhysicalPixelScaleFactor();
    if (! bg.isValid() || std::abs (ps - bgScale) > 0.01f) renderBackground (ps);
    g.drawImage (bg, Rectangle<float> (0, 0, (float) kW, (float) kH), RectanglePlacement::stretchToFit);
    drawLogo (g, lnf, 24.0f, 35.0f, 46.0f);                                    // (live: sharp, centred in the header strip)
    const String dot = String::fromUTF8 ("\xc2\xb7");
    auto lab = [&] (const String& s, float x, float y, float w, Colour c = dim, Justification j = Justification::centredLeft)
    { g.setFont (lnf.body (9.0f, 2.0f)); g.setColour (c); g.drawText (s, Rectangle<float> (x, y, w, 12), j, false); };
    auto big = [&] (const String& v, const String& unit, float x, float y, float size, Colour c, bool glow = false)
    {
        GlyphArrangement ga; ga.addLineOfText (lnf.title (size, 0.3f), v, x, y);
        Path p; ga.createPath (p);
        if (glow) { g.setColour (c.withAlpha (0.25f)); g.strokePath (p, PathStrokeType (4.0f)); }
        g.setColour (c); g.fillPath (p);
        g.setFont (lnf.title (size * 0.3f, 0.5f)); g.setColour (dim);
        g.drawText (unit, Rectangle<float> (p.getBounds().getRight() + 5, y - size * 0.32f, 60, size * 0.32f), Justification::bottomLeft, false);
    };
    const bool live = lufsS > -70.0f;
    const float target = proc.apvts.getRawParameterValue ("target")->load();
    const Colour state = monitor.alarm == 2 ? red : monitor.alarm == 1 ? amber : green;

    // ---- loudness box
    lab ("SHORT-TERM", 1108, 96, 120);
    lab ("TARGET", 1240, 96, 108, mint, Justification::centredRight);
    big (live ? num (lufsS, 1) : String::fromUTF8 ("\xe2\x80\x94"), "LUFS", 1108, 160, 50, live ? state : dim, live);
    {
        const Rectangle<float> bar (1108, 172, 240, 4);
        g.setColour (Colour (0xff0c1312)); g.fillRoundedRectangle (bar, 2);
        auto pos = [&] (float l) { return bar.getX() + bar.getWidth() * jlimit (0.0f, 1.0f, (l + 30.0f) / 26.0f); };
        if (live) { g.setGradientFill (ColourGradient (Colour (0xff1c5a38), bar.getX(), 0, state, pos (lufsS), 0, false)); g.fillRoundedRectangle (bar.withRight (pos (lufsS)), 2); }
        g.setColour (greenHot); g.fillRect (pos (target) - 1, bar.getY() - 4, 2.0f, 12.0f);
    }
    {
        const Rectangle<float> pb (1110, 217, 112, 2);
        g.setColour (Colour (0xff0c1312)); g.fillRect (pb);
        g.setColour (calib >= 1.0f ? green : green.withAlpha (0.55f)); g.fillRect (pb.withWidth (pb.getWidth() * jlimit (0.0f, 1.0f, calib)));
    }
    g.setFont (lnf.title (14.0f, 0.5f)); g.setColour (text);
    g.drawText (num (target, std::abs (target - std::round (target)) > 0.01f ? 1 : 0), Rectangle<float> (1258, 190, 64, 26), Justification::centred, false);

    if (loadView) paintLoad (g); else {
    // ---- integrated / true peak
    lab ("INTEGRATED " + dot + " TP MAX", 1108, 244, 240);
    big (lufsI > -70 ? num (lufsI, 1) : String::fromUTF8 ("\xe2\x80\x94"), "LUFS", 1108, 292, 26, text);
    big (tp > -100 ? num (tp, 1) : String::fromUTF8 ("\xe2\x80\x94"), "dBTP", 1260, 292, 26, tp <= proc.apvts.getRawParameterValue ("ceiling")->load() + 0.05f ? text
                                                                                         : proc.apvts.getRawParameterValue ("truePeak")->load() > 0.5f ? red : amber);   // sample peak mode: inter-sample peaks over the ceiling are expected
    // ---- limit / clip / lift
    lab ("LIMIT " + dot + " CLIP " + dot + " LIFT", 1108, 322, 240);
    big (num (-gr, 1), "dB", 1108, 370, 24, red);
    big (num (-clip, 1), "dB", 1200, 370, 24, proc.apvts.getRawParameterValue ("clipOn")->load() > 0.5f ? amber : faint);
    big (num (lift, 1, true), "dB", 1282, 370, 24, proc.apvts.getRawParameterValue ("upOn")->load() > 0.5f ? mint : faint);
    // ---- PLR / clean
    lab ("PUNCH LEFT (PLR) " + dot + " CLEAN", 1108, 400, 240);
    big (plr > 0 ? num (plr, 1) : String::fromUTF8 ("\xe2\x80\x94"), "dB", 1108, 448, 24, text);
    big (live ? String (roundToInt (clean)) : String::fromUTF8 ("\xe2\x80\x94"), "%", 1280, 448, 24, live ? state : dim);
    }

    // ---- streaming
    lab ("STREAMING TURNS IT DOWN", 34, 438, 200);
    struct P { const char* n; float ref; };
    const P plats[] = { { "SPOTIFY", -14 }, { "APPLE", -16 }, { "YOUTUBE", -14 }, { "TIDAL", -14 }, { "DEEZER", -15 } };
    float x = 250;
    const float ref = lufsI > -70 ? lufsI : lufsS;
    for (const auto& pl : plats)
    {
        lab (pl.n, x, 438, 80);
        const float d = (ref > -70) ? jmin (0.0f, pl.ref - ref) : 0.0f;
        g.setFont (lnf.title (14.0f, 0.5f)); g.setColour (ref > -70 ? (d < -6 ? amber : text) : faint);
        g.drawText (ref > -70 ? num (d, 1) : String::fromUTF8 ("\xe2\x80\x94"), Rectangle<float> (x + (float) GlyphArrangement::getStringWidthInt (lnf.body (9.0f, 2.0f), pl.n) + 8, 434, 50, 20), Justification::centredLeft, false);
        x += 166;
    }

    // ---- knob names and values
    for (auto* k : knobs)
    {
        if (! k->s.isVisible()) continue;
        const bool on = k->s.isEnabled();
        g.setFont (lnf.title (11.5f, 2.6f)); g.setColour (on ? text : dim);
        g.drawText (k->label, Rectangle<float> ((float) k->c.x - 50, 626, 100, 14), Justification::centred, false);
        g.setFont (lnf.body (11.5f)); g.setColour (on ? green : dim);
        String v = (k == &release && ! on) ? String ("AUTO") : k->s.getTextFromValue (k->s.getValue());
        const bool smart = proc.apvts.getRawParameterValue ("snapSmart")->load() > 0.5f;
        auto& e = proc.engine();
        if (smart && k == &snapTime) v = "AUTO " + String (e.smartTimeMs.load(), 1) + " ms";
        else if (smart && k == &snapAmt) v = "AUTO";
        else if (smart && k == &snapBite) v = "AUTO " + String (roundToInt (e.smartBite.load() * 100.0f)) + "%";
        else if (k == &snapTime && proc.apvts.getRawParameterValue ("snapHigh")->load() < 0.5f && k->s.getValue() > 20.0) v = "20 ms (HIGH: " + v + ")";
        g.drawText (v, Rectangle<float> ((float) k->c.x - 50, 642, 100, 14), Justification::centred, false);
    }
    lab ("LIFTS THE QUIET PARTS", 886, 668, 160, dim);
    // ---- SECTIONS (under GAIN)
    {
        auto& e = proc.engine();
        g.setFont (lnf.title (10.5f, 2.4f)); g.setColour (text);
        g.drawText ("SECTIONS", Rectangle<float> (34, 671, 80, 12), Justification::centredLeft, false);
        // the part that plays; click: the PARTS panel
        const auto& ps = proc.partsModel.parts; const int cur = proc.parts.current.load();
        if (ps.empty()) lab ("OFF", 96, 671, 106, dim, Justification::centredRight);
        else
        {
            // (the part's GAIN shows on the GAIN knob itself: here only which part plays)
            const String name = cur >= 0 && cur < (int) ps.size() ? (ps[(size_t) cur].name.isNotEmpty() ? ps[(size_t) cur].name : "PART " + String (cur + 1)) : String ("BEFORE PART 1");
            lab (name.substring (0, 16), 96, 671, 106, mint, Justification::centredRight);
        }
    }
    // ---- LOW FOCUS panel
    {
        auto& e = proc.engine();
        const float fv = proc.apvts.getRawParameterValue ("lowFocus")->load(), pv = proc.apvts.getRawParameterValue ("focusPush")->load();
        const bool fOn = std::abs (fv) >= 0.5f, pOn = pv >= 0.005f;
        lab ("UNDER 120 HZ", 364, 508, 100, dim);
        const float t = e.focusTiming.load();
        // what it does to the lows right now (the shaping and the lift together): centred, down red, up mint, +-12 dB
        const float shape = fOn ? e.focusNowDb.load() : 0.0f, lift = pOn ? e.focusPushNowDb.load() : 0.0f, d = shape + lift;
        const Rectangle<float> mb (364, 526, 40, 4);
        g.setColour (Colour (0xff0c1312)); g.fillRoundedRectangle (mb, 2);
        g.setColour (line); g.fillRect (mb.getCentreX() - 0.5f, mb.getY() - 3, 1.0f, mb.getHeight() + 6);
        const float w = jlimit (-1.0f, 1.0f, d / 12.0f) * mb.getWidth() * 0.5f;
        if (std::abs (w) > 0.5f) { g.setColour (w < 0 ? red : mint); g.fillRect (w < 0 ? mb.getCentreX() + w : mb.getCentreX(), mb.getY(), std::abs (w), mb.getHeight()); }
        g.setFont (lnf.body (8.5f, 1.2f)); g.setColour (dim);
        g.drawText ("DENSE", Rectangle<float> (354, 613, 44, 11), Justification::centredLeft, false);
        g.drawText ("TIGHT", Rectangle<float> (422, 613, 44, 11), Justification::centredRight, false);
        // PUSH: name and value over the slider, what it is lifting now under it
        g.setFont (lnf.title (10.5f, 2.4f)); g.setColour (text);
        g.drawText ("PUSH", Rectangle<float> (364, 657, 50, 12), Justification::centredLeft, false);
        g.setFont (lnf.body (10.5f)); g.setColour (pOn ? green : dim);
        g.drawText (pOn ? "+" + String (pv, 2) + " dB" : String ("OFF"), Rectangle<float> (396, 657, 60, 12), Justification::centredRight, false);
        lab ((fOn || pOn) ? num (d, 1, true) + " DB" : String ("0 DB"), 404, 522, 54, (fOn || pOn) ? text : faint, Justification::centredRight);
        lab (fOn ? "TIMING " + (t > 0.6f ? String ("PUNCHY") : t < 0.4f ? String ("SMOOTH") : String ("MIXED")) : String ("TIMING AUTO"), 364, 690, 96, fOn ? mint : faint);
    }
    // right panel info
    g.setFont (lnf.body (8.5f, 1.5f)); g.setColour (dim);
    const double fs = proc.rate.load();
    const int dith = roundToInt (proc.apvts.getRawParameterValue ("dither")->load());
    auto lookText = [this]
    {
        static const float styleLook[4] = { 4.0f, 2.0f, 1.5f, 5.0f }, looks[8] = { 0, 0.5f, 1, 1.5f, 2, 3, 4, 5 };
        const int l = roundToInt (proc.apvts.getRawParameterValue ("lookahead")->load());
        const int st = jlimit (0, 4, roundToInt (proc.apvts.getRawParameterValue ("style")->load()));
        if (st == 4)
        {
            if (proc.apvts.getRawParameterValue ("snapSmart")->load() > 0.5f) return String ("SNAP: SMART") + (proc.apvts.getRawParameterValue ("snapHigh")->load() > 0.5f ? " + HIGH LAT" : "");
            const float t = proc.apvts.getRawParameterValue ("snapTime")->load();
            return t < 0.01f ? String ("SNAP: CLIP") : "SNAP LOOKAHEAD " + String (t, t < 10.0f ? 1 : 0) + " MS";
        }
        const float ms = l == 0 ? styleLook[st] : looks[l];
        return "LOOKAHEAD " + String (ms, ms == std::floor (ms) ? 0 : 1) + " MS" + (l == 0 ? " (AUTO)" : "");
    };
    const String info[4] = { String (proc.engine().latency() * 1000.0 / fs, 1) + " MS LATENCY",
                             String ("TRUE PEAK ") + (proc.apvts.getRawParameterValue ("truePeak")->load() > 0.5f ? "8X" : "OFF") + " " + dot + " CLIP " + (roundToInt (proc.apvts.getRawParameterValue ("clipMode")->load()) == 3 ? String ("MASK") : String ("4X")),
                             String ("DITHER ") + (dith == 0 ? "OFF" : dith == 1 ? "24-BIT" : "16-BIT"),
                             lookText() };
    for (int i = 0; i < 4; ++i) g.drawText (info[i], Rectangle<float> (1224, 640.0f + 14.0f * (float) i, 140, 12), Justification::centredLeft, false);
}

//============================================================================== editor
FlatlineEditor::FlatlineEditor (FlatlineProcessor& p) : AudioProcessorEditor (p), content (p, lnf)
{
    // read the remembered width first: setting the limits below resizes the window, and resized() would overwrite it
    const int w = juce::jlimit (FlatContent::kW * 6 / 10, FlatContent::kW * 2, (int) p.apvts.state.getProperty ("uiSize", FlatContent::kW));
    setLookAndFeel (&lnf);
    content.setComponentID ("content"); addAndMakeVisible (content);
    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio ((double) FlatContent::kW / FlatContent::kH);
    setResizeLimits (FlatContent::kW * 6 / 10, FlatContent::kH * 6 / 10, FlatContent::kW * 2, FlatContent::kH * 2);
    setSize (w, juce::roundToInt ((double) w * FlatContent::kH / FlatContent::kW));
    ready = true;
}
FlatlineEditor::~FlatlineEditor() { setLookAndFeel (nullptr); }
void FlatlineEditor::resized()
{
    if (ready) if (auto* pp = dynamic_cast<FlatlineProcessor*> (&processor)) pp->apvts.state.setProperty ("uiSize", getWidth(), nullptr);
    content.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) FlatContent::kW));
    content.setBounds (0, 0, FlatContent::kW, FlatContent::kH);
}


void FlatContent::setLoadView (bool on)
{
    loadView = on;
    meterBtn.setToggleState (! on, juce::dontSendNotification); loadBtn.setToggleState (on, juce::dontSendNotification);
    loadHover.setVisible (on);
    proc.apvts.state.setProperty ("meterView", on ? 1 : 0, nullptr);
    repaint (1090, 230, 276, 240);
}

// LOAD: the meter column's lower part, one panel: six bands from the top (high) to the sub, a red bar for the share of the
// limiting over a dashed outline for the share of the loudness; the costly ones glow with a badge and what 3 dB less
// would save; below, held notes against hits in the lows, and the lows' width
void FlatContent::paintLoad (juce::Graphics& g)
{
    using namespace juce;
    const Rectangle<float> box (1096, 236, 264, 226);
    g.setColour (screen); g.fillRoundedRectangle (box, 7);
    g.setColour (line); g.drawRoundedRectangle (box.reduced (0.5f), 7, 1);
    auto lab = [&] (const String& t, float x, float y, float w, Colour c, Justification j = Justification::centredLeft, float size = 9.0f)
    { g.setFont (lnf.body (size, 2.0f)); g.setColour (c); g.drawText (t, Rectangle<float> (x, y, w, 12), j, false); };
    lab ("LIMITER LOAD", 1108, 244, 150, dim);
    // legend
    g.setColour (red); g.fillRoundedRectangle (1108, 263, 8, 8, 2); lab ("LIMIT", 1120, 261, 40, faint, Justification::centredLeft, 8.0f);
    { Path d; d.addRoundedRectangle (1166.5f, 263.5f, 8, 8, 2); float dl[] = { 2, 2 }; Path o; PathStrokeType (1).createDashedStroke (o, d, dl, 2); g.setColour (dim); g.fillPath (o); }
    lab ("LOUD", 1178, 261, 40, faint, Justification::centredLeft, 8.0f);
    const bool any = ldLimited > 0.001f;
    if (! any) lab ("NOT LIMITING YET", 1220, 261, 128, faint, Justification::centredRight, 8.0f);
    static const char* names[6] = { "TOP", "HI MID", "MID", "LO MID", "BASS", "SUB" };
    const float x0 = 1158, k = 250.0f, rowH = 22.0f;
    for (int r = 0; r < 6; ++r)
    {
        const int i = 5 - r;   // the bands come high to low
        const float y = 280 + r * rowH, lim = ldLim[(size_t) i], loud = ldLoud[(size_t) i];
        const float cost = loud > 0.005f ? lim / loud : 0.0f;
        const bool hot = any && cost >= 1.2f && lim >= 0.05f;
        lab (names[r], 1108, y + 4, 48, hot ? text : dim);
        const float wl = jmin (150.0f, loud * k), wm = jmin (150.0f, lim * k);
        { Path d; d.addRoundedRectangle (x0 + 0.5f, y + 3.5f, jmax (2.0f, wl), 14, 3); float dl[] = { 3, 3 }; Path o; PathStrokeType (1).createDashedStroke (o, d, dl, 2); g.setColour (dim.withAlpha (0.8f)); g.fillPath (o); }
        if (any) { g.setColour (red.withAlpha (hot ? 1.0f : 0.35f)); g.fillRoundedRectangle (x0 + 1, y + 6.5f, jmax (1.0f, wm - 2), 8, 2); }
        if (hot)
        {
            const Rectangle<float> b (1314, y + 3, 36, 15);
            g.setColour (amber.withAlpha (0.16f)); g.fillRoundedRectangle (b, 4);
            g.setColour (amber); g.drawRoundedRectangle (b.reduced (0.5f), 4, 1);
            g.setFont (lnf.title (10.5f, 0.3f)); g.drawText (String::fromUTF8 ("\xc3\x97") + String (cost, 1), b, Justification::centred, false);
            lab (String::fromUTF8 ("\xe2\x86\x93") + String (ldSave[(size_t) i], 1), jmin (1278.0f, x0 + jmax (wl, wm) + 4), y + 4, 34, faint, Justification::centredLeft, 8.0f);
        }
    }
    // held notes against hits (the lows' share of the limiting)
    {
        const Rectangle<float> st (1108, 416, 172, 36);
        Path w; w.startNewSubPath (1110, 430); for (int q = 0; q <= 24; ++q) w.lineTo (1110 + q, 430 - 5.0f * std::sin (q / 24.0f * MathConstants<float>::twoPi));
        g.setColour (red.withAlpha (any ? 1.0f : 0.35f)); g.strokePath (w, PathStrokeType (1.6f));
        const Rectangle<float> bar (1142, 427, 106, 6);
        g.setColour (line); g.fillRoundedRectangle (bar, 3);
        if (any) { g.setColour (red); g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * jlimit (0.0f, 1.0f, ldHeld)), 3); }
        g.setColour (dim); g.drawEllipse (1258, 423, 14, 14, 1.6f); g.fillEllipse (1263, 428, 4, 4);
        lab (any ? String (roundToInt (ldHeld * 100)) + "% HELD" : String ("HELD"), 1108, 438, 90, faint, Justification::centredLeft, 8.0f);
        lab ("HITS", 1230, 438, 50, faint, Justification::centredRight, 8.0f);
    }
    // the lows' width: fine, wide, too wide
    {
        const Colour c = ldSide > -8.0f ? red : ldSide > -15.0f ? amber : green;
        g.setColour (dim);
        Path a; a.startNewSubPath (1298, 428); a.lineTo (1338, 428);
        a.startNewSubPath (1298, 428); a.lineTo (1304, 424); a.startNewSubPath (1298, 428); a.lineTo (1304, 432);
        a.startNewSubPath (1338, 428); a.lineTo (1332, 424); a.startNewSubPath (1338, 428); a.lineTo (1332, 432);
        g.strokePath (a, PathStrokeType (1.5f));
        if (ldSide > -99.0f)
        {
            g.setColour (c);
            if (ldSide <= -15.0f) { Path t; t.startNewSubPath (1310, 441); t.lineTo (1315, 446); t.lineTo (1326, 435); g.strokePath (t, PathStrokeType (2.0f)); }
            else { g.setFont (lnf.title (13.0f, 0.3f)); g.drawText ("!", Rectangle<float> (1310, 434, 16, 14), Justification::centred, false); }
        }
    }
}


// the hover readout: a band's row gives everything measured about it; the strip below, the lows' hits and width
juce::String FlatContent::loadTip (juce::Point<int> p) const
{
    using juce::String;
    const String nl ("\n"), dot = String::fromUTF8 (" \xc2\xb7 "), minus = String::fromUTF8 ("\xe2\x88\x92");
    auto num = [&] (float v, int dec) { return (v < 0 ? minus : String()) + String (std::abs (v), dec); };
    auto hz = [] (float f) { return f >= 1000.0f ? String (f / 1000.0f, f < 10000.0f ? 1 : 0) + " kHz" : String (juce::roundToInt (f)) + " Hz"; };
    const auto& L = proc.engine().load;
    if (ldLimited <= 0.001f)
        return "LIMITER LOAD: nothing has been limited yet. Play the loudest part of the song with GAIN where you want it; the bands fill in as the limiter works.";
    if (p.y >= 280 && p.y < 280 + 6 * 22)
    {
        const int r = (p.y - 280) / 22, i = 5 - r; const auto u = (size_t) i;
        static const char* names[6] = { "SUB", "BASS", "LOW MIDS", "MIDS", "HIGH MIDS", "TOP" };
        const float lo = L.edgesHz[u], hi = L.edgesHz[u + 1];
        String t = String (names[i]) + dot + (i == 0 ? "under " + hz (hi) : i == 5 ? "over " + hz (lo) : hz (lo) + String::fromUTF8 ("\xe2\x80\x93") + hz (hi)) + nl;
        const float lim = ldLim[u], loud = ldLoud[u], cost = loud > 0.005f ? lim / loud : 0.0f;
        t << "Limiting: " << juce::roundToInt (lim * 100) << "% of it" << dot << "loudness: " << juce::roundToInt (loud * 100) << "%" << nl;
        t << (cost >= 1.2f ? "Takes " + String (cost, 1) + String::fromUTF8 ("\xc3\x97") + " more headroom than the loudness it gives: turning it down at the source pays"
                           : cost >= 0.8f ? String ("Takes about as much headroom as the loudness it gives") : String ("Gives more loudness than the headroom it takes: not the one to turn down")) << nl;
        if (ldFreq[u] > 0.0f) t << "Pushes the limiter around " << hz (ldFreq[u]) << nl;
        {   // its own level, against the ceiling (after GAIN, where the limiter reads it) and against the whole mix
            const float over = ldPeak[u] - proc.apvts.getRawParameterValue ("ceiling")->load(), under = loud > 0.0005f ? -10.0f * std::log10 (loud) : 99.0f;
            t << "Alone it " << (over > 0 ? "peaks " + String (over, 1) + " dB over the ceiling" : "stays " + String (-over, 1) + " dB under the ceiling")
              << dot << String (under, 1) << " LU under the whole mix" << dot << "crest " << String (ldCrest[u], 1) << " dB" << nl;
        }
        if (cost >= 1.2f || lim >= 0.25f)   // what to do, for the bands that load the limiter
            t << (ldCrest[u] < 13.0f ? "Steady energy (low crest): EQ it or compress it slowly at the source"
                : ldCrest[u] < 19.0f ? "Steady and peaky both: EQ first, then a dynamic EQ for what's left"
                : "Sharp peaks (high crest): a transient shaper or a dynamic EQ at the source, or let the clipper take them") << nl;
        if (ldBHeld[u] >= 0.0f) t << "Its part of the limiting: held notes " << juce::roundToInt (ldBHeld[u] * 100) << "%" << dot << "hits " << juce::roundToInt ((1.0f - ldBHeld[u]) * 100) << "%" << nl;
        if (ldBSide[u] > -99.0f) t << "Width: side " << num (ldBSide[u], 1) << " dB under the middle" << (i <= 1 ? (ldBSide[u] > -8 ? " (too wide for the lows)" : ldBSide[u] > -15 ? " (wide for the lows)" : " (fine)") : String()) << nl;
        const float dLu = 10.0f * std::log10 (std::max (1e-6f, 1.0f - 0.4988f * loud));
        t << "3 dB less here: the limiter works " << String (ldSave[u], 2) << " dB less on average" << dot << "the loudness reading " << num (dLu, 1) << " LU";
        return t;
    }
    if (p.y >= 414)
    {
        if (p.x < 1290)
            return "THE LOWS (under " + hz (L.edgesHz[2]) + "): of their part of the limiting, " + String (juce::roundToInt (ldHeld * 100)) + "% comes from held notes (the bassline, a long 808) and "
                 + String (juce::roundToInt ((1.0f - ldHeld) * 100)) + "% from hits (kicks). Held: EQ or compress the bass. Hits: shape the kick (its click or its body).";
        return "WIDTH OF THE LOWS (under " + hz (L.edgesHz[2]) + "): the side is " + num (ldSide, 1) + " dB under the middle. " + (ldSide > -8 ? String ("Too wide: on a mono club system or a phone it changes, and it costs headroom on one side. Narrow the lows.")
                 : ldSide > -15 ? String ("Wide: worth checking in mono.") : String ("Fine: the lows are close to mono."));
    }
    return const_cast<juce::TextButton&> (loadBtn).getTooltip();
}
