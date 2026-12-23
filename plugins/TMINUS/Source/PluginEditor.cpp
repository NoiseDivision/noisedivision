#include "PluginEditor.h"

using namespace tmui;

namespace
{
constexpr int kW = 1200, kHClosed = 680, kHOpen = 872;           // the STAGES drawer closed or open
// the layout (in the window's own units)
const juce::Rectangle<int> kScene { 30, 84, 808, 538 }, kLanes { 30, 676, 1140, 124 }, kMore { 30, 808, 1140, 52 };      // (kMore: the riser's start and follow, and the echo, under the lanes)
constexpr int kRightX = 854, kRightW = 316;
double rnd (int i, int k) { const double v = std::sin (i * 12.9898 + k * 78.233) * 43758.5453; return v - std::floor (v); }
double frac (double x) { return x - std::floor (x); }
juce::String str (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }
juce::Typeface::Ptr tf (const char* d, int n) { return juce::Typeface::createSystemTypefaceFor (d, (size_t) n); }
}

Fonts::Fonts()
    : stencilTf (tf (BinaryData::SairaStencilOneRegular_ttf, BinaryData::SairaStencilOneRegular_ttfSize)),
      monoTf (tf (BinaryData::ShareTechMonoRegular_ttf, BinaryData::ShareTechMonoRegular_ttfSize)),
      semiTf (tf (BinaryData::BarlowCondensedSemiBold_ttf, BinaryData::BarlowCondensedSemiBold_ttfSize)),
      boldTf (tf (BinaryData::BarlowCondensedBold_ttf, BinaryData::BarlowCondensedBold_ttfSize)) {}

// ============================================================================ look and feel
tmui::LookAndFeel::LookAndFeel (const Fonts& f) : fonts (f)
{
    setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xf20c1015));
    setColour (juce::TooltipWindow::textColourId, kText);
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff10151b));
    setColour (juce::PopupMenu::textColourId, kText);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, kOrange.withAlpha (0.85f));
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colour (0xff160902));
    setColour (juce::ScrollBar::thumbColourId, kLine.brighter (0.3f));
}

void tmui::LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    if (b.getProperties().contains ("invisible")) return;
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();
    if (on)
    {
        g.setColour (kOrange.withAlpha (0.35f)); g.fillRoundedRectangle (r.expanded (2.0f), 7.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffff7a2a), 0, r.getY(), juce::Colour (0xffd9480c), 0, r.getBottom(), false));
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (juce::Colour (0xffffb066)); g.drawRoundedRectangle (r, 5.0f, 1.0f);
    }
    else
    {
        g.setColour (juce::Colour (down ? 0xff1d242d : over ? 0xff1a2028 : 0xff141920)); g.fillRoundedRectangle (r, 5.0f);
        g.setColour (kLine.brighter (over ? 0.25f : 0.0f)); g.drawRoundedRectangle (r, 5.0f, 1.0f);
    }
}

void tmui::LookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    if (b.getProperties().contains ("invisible")) return;
    const float fh = (float) b.getProperties().getWithDefault ("fh", 15.0);
    g.setFont (fonts.semi (fh).withExtraKerningFactor (0.08f));
    g.setColour (b.getToggleState() ? juce::Colour (0xff160902) : kSoft.withAlpha (b.isEnabled() ? 1.0f : 0.45f));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (3, 0), juce::Justification::centred, 1);
}

void tmui::LookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle, juce::Slider&)
{
    const float cy = y + h * 0.5f;
    g.setColour (kLine); g.fillRoundedRectangle ((float) x, cy - 3, (float) w, 6, 3);
    g.setColour (kOrange); g.fillRoundedRectangle ((float) x, cy - 3, pos - x, 6, 3);
    g.setColour (kOrange.withAlpha (0.35f)); g.fillEllipse (pos - 13, cy - 13, 26, 26);
    g.setColour (kOrange); g.fillEllipse (pos - 9, cy - 9, 18, 18);
    g.setColour (juce::Colours::white.withAlpha (0.5f)); g.fillEllipse (pos - 4, cy - 6, 6, 5);
}

void tmui::LookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& text, int w, int h)
{
    g.setColour (findColour (juce::TooltipWindow::backgroundColourId)); g.fillRoundedRectangle (0, 0, (float) w, (float) h, 6);
    g.setColour (kOrange.withAlpha (0.7f)); g.drawRoundedRectangle (0.5f, 0.5f, w - 1.0f, h - 1.0f, 6, 1);
    juce::AttributedString a; a.setWordWrap (juce::AttributedString::byWord); a.append (text, fonts.semi (16.0f), kText);
    juce::TextLayout tl; tl.createLayout (a, (float) w - 20); tl.draw (g, { 10, 8, (float) w - 20, (float) h - 16 });
}

juce::Rectangle<int> tmui::LookAndFeel::getTooltipBounds (const juce::String& text, juce::Point<int> at, juce::Rectangle<int> area)
{
    juce::AttributedString a; a.setWordWrap (juce::AttributedString::byWord); a.append (text, fonts.semi (16.0f), kText);
    juce::TextLayout tl; tl.createLayout (a, 320.0f);
    const int w = 340, h = (int) tl.getHeight() + 18;
    return juce::Rectangle<int> (at.x + 14, at.y + 18, w, h).constrainedWithin (area);
}

void tmui::LookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (findColour (juce::PopupMenu::backgroundColourId));
    g.setColour (kLine); g.drawRect (0, 0, w, h);
}

// ============================================================================ the scene
tmui::Scene::Scene (TMinusProcessor& p, const Fonts& f) : proc (p), fonts (f) { setInterceptsMouseClicks (false, true); }

void tmui::Scene::tick (double now)
{
    clock = now;
    still = proc.pref ("reducedMotion", false);
    const auto pos = proc.position();
    const auto ms = proc.markers();
    thrust = proc.param ("thrust") / 100.0;
    double z = -1; int mode = tminus::Build;
    const int passed = pos.has ? tminus::justPassed (ms, pos, z) : -1;
    const int nxt = pos.has ? tminus::nextMarker (ms, pos.ppq) : -1;
    if (previewStart >= 0)
    {
        z = now - previewStart; mode = previewMode;
        if (z > tminus::kZeroSeconds) { previewStart = -1; z = -1; }
    }
    else if (passed >= 0) mode = ms[(size_t) passed].mode;
    else if (nxt >= 0) mode = ms[(size_t) nxt].mode;
    else if (! ms.empty()) mode = ms.back().mode;
    if (still && z >= 0) z = 2.0;                       // reduced motion: the zero animation's settled frame
    modeNow = mode; flipped = mode == tminus::Fall;
    sc = tminus::scene (mode, flipped ? 1.0 - thrust : thrust, z);     // FALL: THRUST comes down as the rocket lands

    if (z >= 0) { count = "00.0"; countLabel = sc.zeroLabel; }
    else if (! pos.has) { count = "T\xe2\x80\x93--.-"; countLabel = "NO SONG POSITION FROM THE HOST"; }
    else if (nxt >= 0) { count = tminus::countText (ms[(size_t) nxt].ppq - pos.ppq, pos); countLabel = "BARS \xc2\xb7 BEATS TO DROP " + std::to_string (nxt + 1); }
    else { count = "T\xe2\x80\x93--.-"; countLabel = ms.empty() ? "SET A DROP AT THE DAW'S CURSOR" : "NO DROP AHEAD OF THE CURSOR"; }
    status = sc.status;
    // the HOLD before zero: the last 1/8 or 1/4 bar before the next marker
    if (z < 0 && pos.has && nxt >= 0 && ms[(size_t) nxt].hold != tminus::HoldOff)
    {
        const double holdQ = pos.barLen() * (ms[(size_t) nxt].hold == tminus::HoldEighth ? 0.125 : 0.25);
        if (ms[(size_t) nxt].ppq - pos.ppq <= holdQ) status = "HOLD";
    }
    next = nxt >= 0 ? "BAR " + std::to_string ((int) std::lround (pos.barNumber (ms[(size_t) nxt].ppq))) + " \xc2\xb7 " + tminus::modeName (ms[(size_t) nxt].mode) : "NO DROP AHEAD";
    repaint();
}

void tmui::Scene::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    const float W = r.getWidth(), H = r.getHeight(), t = still ? 0.0f : (float) clock;
    juce::Path clip; clip.addRoundedRectangle (r, 12.0f);
    g.saveState(); g.reduceClipRegion (clip);
    // sky
    {
        juce::ColourGradient sky (juce::Colour (0xff04060a), 0, 0, juce::Colour (0xff1b2433), 0, H, false);
        sky.addColour (0.55, juce::Colour (0xff0c1220)); g.setGradientFill (sky); g.fillRect (r);
    }
    // stars
    for (int i = 0; i < 46; ++i)
    {
        const float a = sc.stars * (0.35f + 0.65f * (0.5f + 0.5f * (float) std::sin (t * (1.6 + rnd (i, 4) * 2.2) + rnd (i, 5) * 6.28)));
        const float s = 1.0f + (float) rnd (i, 1) * 2.0f;
        g.setColour (kText.withAlpha (juce::jlimit (0.0f, 1.0f, a))); g.fillEllipse ((float) rnd (i, 2) * W, (float) rnd (i, 3) * H * 0.58f, s, s);
    }
    // streaks (deep space)
    if (sc.streak > 0.01f)
        for (int i = 0; i < 40; ++i)
        {
            const double d = 0.35 + rnd (i, 12) * 0.5; const float len = 40.0f + (float) rnd (i, 11) * 90.0f;
            const float y = -120.0f + (float) frac (t / d + rnd (i, 15)) * (H + 240.0f), x = (float) rnd (i, 13) * W;
            g.setGradientFill (juce::ColourGradient (kText.withAlpha (0.0f), x, y, kText.withAlpha (0.8f * sc.streak), x, y + len, false));
            g.fillRect (x, y, 1.0f + (float) rnd (i, 14) * 1.5f, len);
        }
    if (sc.dark > 0) { g.setColour (juce::Colours::black.withAlpha (sc.dark)); g.fillRect (r); }
    // the glow over the pad
    if (sc.glow > 0)
    {
        juce::ColourGradient gl (juce::Colour (0xffff781e).withAlpha (0.7f * sc.glow), W * 0.47f, H, juce::Colour (0xffff781e).withAlpha (0.0f), W * 0.47f + W * 0.4f, H, true);
        g.setGradientFill (gl); g.fillRect (0.0f, H * 0.38f, W, H * 0.62f);
    }
    const float groundY = H - 70.0f + sc.padY, cx = W * 0.47f;
    // the pad, floodlights, smoke and gantry (they all drop away in EXIT)
    if (groundY < H + 400)
    {
        for (int side = 0; side < 2; ++side)
        {
            juce::Path beam; const float x0 = side == 0 ? -40.0f : W + 40.0f, dir = side == 0 ? 1.0f : -1.0f;
            beam.startNewSubPath (x0, groundY); beam.lineTo (x0 + dir * 54, groundY); beam.lineTo (x0 + dir * 300, groundY - 300); beam.lineTo (x0 + dir * 222, groundY - 300); beam.closeSubPath();
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xffdcebff).withAlpha (side == 0 ? 0.22f : 0.18f), x0, groundY, juce::Colour (0xffdcebff).withAlpha (0.0f), x0 + dir * 260, groundY - 300, false));
            g.fillPath (beam);
        }
        // the gantry
        const float gx = cx + 52, gy = groundY - 330;
        g.setColour (juce::Colour (0xff4a5563)); g.fillRect (gx + 22, gy, 4.0f, 330.0f); g.fillRect (gx + 48, gy, 4.0f, 330.0f);
        g.setColour (juce::Colour (0xff3a4452));
        for (int k = 0; k < 10; ++k) g.drawLine (gx + (k % 2 ? 50 : 24), gy + 10 + k * 30, gx + (k % 2 ? 24 : 50), gy + 40 + k * 30, 2.0f);
        g.setColour (juce::Colour (0xffff3b30).withAlpha (0.4f + 0.6f * (0.5f + 0.5f * (float) std::sin (t * 5.2)))); g.fillEllipse (gx + 34, gy + 1, 6, 6);
        g.setColour (juce::Colour (0xff5b6675));
        for (float ay : { 80.0f, 180.0f })
        {
            juce::Path arm; arm.addRectangle (-52.0f, -3.0f, 52.0f, 6.0f);
            g.fillPath (arm, juce::AffineTransform::rotation (juce::degreesToRadians (sc.armRot)).translated (gx + 22, gy + ay + 3));
        }
        // smoke
        if (sc.smoke > 0.01f)
            for (int i = 0; i < 16; ++i)
            {
                const double dur = 1.6 + rnd (i, 7) * 1.6; const float ph = (float) frac (t / dur + rnd (i, 10));
                const float z = 70.0f + (float) rnd (i, 6) * 90.0f, side = i % 2 ? 1.0f : -1.0f, dx = side * (90.0f + (float) rnd (i, 9) * 200.0f);
                const float sz = z * (0.35f + 1.35f * ph), op = sc.smoke * (ph < 0.2f ? ph / 0.2f : 1.0f - (ph - 0.2f) / 0.8f);
                const float px = cx + side * (float) rnd (i, 8) * 40.0f + dx * ph, py = groundY + 14 - z * 0.5f - 50.0f * ph;
                g.setGradientFill (juce::ColourGradient (juce::Colour (0xffcdd4de).withAlpha (0.6f * op), px, py, juce::Colour (0xffcdd4de).withAlpha (0.0f), px + sz * 0.34f, py, true));
                g.fillEllipse (px - sz * 0.5f, py - sz * 0.5f, sz, sz);
            }
        // dust at touchdown
        if (sc.dust >= 0)
        {
            const float sx = 0.2f + 2.6f * sc.dust, sy = 0.3f + 1.2f * sc.dust, dw = 280 * sx, dh = 60 * sy;
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xffd7dce4).withAlpha (0.85f * (1 - sc.dust)), cx, groundY - 10, juce::Colour (0xffd7dce4).withAlpha (0.0f), cx + dw * 0.35f, groundY - 10, true));
            g.fillEllipse (cx - dw / 2, groundY - 10 - dh / 2, dw, dh);
        }
        // the pad
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff262c34), 0, groundY, juce::Colour (0xff14181d), 0, groundY + 70, false));
        g.fillRect (0.0f, groundY, W, 70.0f + 500.0f);
        g.saveState(); g.reduceClipRegion (juce::Rectangle<int> (0, (int) groundY, (int) W, 8));
        for (float x = -20; x < W + 20; x += 20) { juce::Path s; s.addQuadrilateral (x, groundY + 8, x + 10, groundY + 8, x + 18, groundY, x + 8, groundY); g.setColour (kYellow); g.fillPath (s); }
        g.restoreState();
    }
    paintRocket (g, sc, H - 70.0f, cx);
    // glint (EXIT)
    if (sc.glint > 0.01f)
    {
        const float gy = H - sc.glintB;
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (sc.glint), cx, gy, juce::Colours::white.withAlpha (0.0f), cx + 30, gy, true)); g.fillEllipse (cx - 30, gy - 30, 60, 60);
        g.setColour (juce::Colours::white.withAlpha (sc.glint)); g.drawLine (cx - 30, gy, cx + 30, gy, 1.2f); g.drawLine (cx, gy - 30, cx, gy + 30, 1.2f);
    }
    // count and status
    g.setFont (fonts.semi (14.0f).withExtraKerningFactor (0.3f)); g.setColour (kDim);
    g.drawText (str (countLabel), 22, 14, 520, 18, juce::Justification::centredLeft);
    g.setFont (fonts.mono (84.0f));
    for (int k = 3; k >= 1; --k) { g.setColour (kOrange.withAlpha (0.10f)); g.drawText (str (count), 22 - k, 34 - k, 520 + 2 * k, 84 + 2 * k, juce::Justification::centredLeft); }
    g.setColour (kAmber); g.drawText (str (count), 22, 34, 520, 84, juce::Justification::centredLeft);
    g.setFont (fonts.mono (19.0f));
    const bool early = (flipped ? 1.0 - thrust : thrust) < 0.55 && sc.word.empty();
    const juce::Colour led = early ? kYellow : kGreen;
    const juce::String st = str (status);
    const float stW = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), st);
    g.setColour (led.withAlpha (still ? 1.0f : 0.4f + 0.6f * (0.5f + 0.5f * (float) std::sin (t * 6.3)))); g.fillEllipse (W - 22 - stW - 16, 22, 8, 8);
    g.setColour (kSoft); g.drawText (st, (int) W - 422, 16, 400, 20, juce::Justification::centredRight);
    g.drawText ("THRUST", (int) W - 422, 42, 352, 20, juce::Justification::centredRight);
    g.setColour (kYellow); g.drawText (juce::String (juce::roundToInt (thrust * 100)) + "%", (int) W - 70, 42, 48, 20, juce::Justification::centredRight);
    g.setColour (kSoft); g.drawText (juce::String::fromUTF8 ("NEXT \xc2\xb7"), (int) W - 422, 68, 400 - (int) juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), str (next)) - 8, 20, juce::Justification::centredRight);
    g.setColour (kYellow); g.drawText (str (next), (int) W - 422, 68, 400, 20, juce::Justification::centredRight);
    g.setFont (fonts.semi (14.0f).withExtraKerningFactor (0.24f)); g.setColour (kSoft);
    g.drawText ("THRUST", 22, (int) H - 52, 70, 32, juce::Justification::centredLeft);
    // zero: flash, shock ring, the word
    if (sc.flash > 0.005f)
    {
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xfffffaeb).withAlpha (0.9f * sc.flash), cx, H * 0.7f, juce::Colour (0xffff8c28).withAlpha (0.0f), cx + W * 0.55f, H * 0.7f, true));
        g.fillRect (r);
    }
    if (sc.ring >= 0 && sc.ring < 1)
    {
        const float rr = 110 * (0.1f + 3.1f * sc.ring);
        g.setColour (juce::Colour (0xfffff0d2).withAlpha (0.9f * (1 - sc.ring))); g.drawEllipse (cx - rr, H * 0.62f - rr, rr * 2, rr * 2, 4.0f);
    }
    if (! sc.word.empty())
    {
        const float a = juce::jlimit (0.0f, 1.0f, sc.flash * 2.2f);
        if (a > 0.005f)
        {
            g.setFont (fonts.stencil (96.0f).withExtraKerningFactor (0.12f));
            g.setColour (juce::Colour (0xffffa050).withAlpha (0.35f * a)); g.drawText (str (sc.word), r.translated (0, 3).toNearestInt(), juce::Justification::centred);
            g.setColour (juce::Colours::white.withAlpha (a)); g.drawText (str (sc.word), r.toNearestInt(), juce::Justification::centred);
        }
    }
    g.restoreState();
    g.setColour (kLine); g.drawRoundedRectangle (r.reduced (0.5f), 12.0f, 1.0f);
}

void tmui::Scene::paintRocket (juce::Graphics& g, const tminus::Scene& s, float baseY, float cx)
{
    if (s.scale < 0.005f) return;
    const float t = still ? 0.0f : (float) clock, a = still ? 0.0f : s.shake;
    const float jx = a * (float) std::sin (t * 69.0), jy = a * 0.7f * (float) std::cos (t * 83.0);
    // rocket units: 64 wide, 320 tall, bottom centre at (32, 320)
    const auto T = juce::AffineTransform::translation (-32.0f, -320.0f).scaled (s.scale).translated (cx + jx, baseY + s.rocketY + jy);
    // the re-entry glow and the flame, under the rocket
    if (s.reGlow > 0.01f)
    {
        const auto c = juce::Point<float> (32, 302).transformedBy (T);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffffaa5a).withAlpha (0.95f * s.reGlow), c.x, c.y, juce::Colour (0xffff3c14).withAlpha (0.0f), c.x + 62 * s.scale, c.y, true));
        g.fillEllipse (c.x - 62 * s.scale, c.y - 40 * s.scale, 124 * s.scale, 80 * s.scale);
    }
    if (s.flameH > 0.5f)
    {
        const float fl = still ? 1.0f : 1.0f + 0.1f * (float) std::sin (t * 52.0) + 0.05f * (float) std::sin (t * 91.0);
        const float h = s.flameH * fl, w = s.flameW * (2.0f - fl), top = s.flameTop;
        juce::Path f; f.startNewSubPath (32 - w / 2, top); f.cubicTo (32 - w / 2, top + h * 0.35f, 32 - w * 0.2f, top + h * 0.8f, 32, top + h);
        f.cubicTo (32 + w * 0.2f, top + h * 0.8f, 32 + w / 2, top + h * 0.35f, 32 + w / 2, top); f.closeSubPath();
        const auto p0 = juce::Point<float> (32, top).transformedBy (T), p1 = juce::Point<float> (32, top + h).transformedBy (T);
        juce::ColourGradient fg (juce::Colour (0xfffffdf2), p0.x, p0.y, juce::Colour (0x00ff4614), p1.x, p1.y, false);
        fg.addColour (0.18, juce::Colour (0xffffe27a)); fg.addColour (0.48, juce::Colour (0xffff8a2a));
        g.setColour (juce::Colour (0xffff8c28).withAlpha (0.25f)); g.fillPath (f, juce::AffineTransform::scale (1.5f, 1.15f, 32, top).followedBy (T));
        g.setGradientFill (fg); g.fillPath (f, T);
    }
    auto fill = [&] (const juce::Path& p, juce::Colour c, const juce::AffineTransform& extra = {}) { g.setColour (c); g.fillPath (p, extra.followedBy (T)); };
    // the upper stage (its own small engine shows once the booster has gone)
    { juce::Path p; p.startNewSubPath (24, 150); p.lineTo (40, 150); p.lineTo (43, 160); p.lineTo (21, 160); p.closeSubPath(); fill (p, juce::Colour (0xff59636f)); }
    { juce::Path p; p.startNewSubPath (32, 0); p.cubicTo (46, 22, 50, 48, 50, 70); p.lineTo (14, 70); p.cubicTo (14, 48, 18, 22, 32, 0); p.closeSubPath(); fill (p, juce::Colour (0xffe9edf2)); }
    { juce::Path p; p.addRectangle (14, 70, 36, 82); fill (p, juce::Colour (0xffdfe4ea)); }
    { juce::Path p; p.addRectangle (14, 70, 10, 82); fill (p, juce::Colour (0xffc3cad3)); }
    { juce::Path p; p.addRectangle (14, 128, 36, 16); fill (p, kOrange); }
    // the booster, with its fins, engine, name and landing legs
    if (s.bOp > 0.01f)
    {
        const auto B = juce::AffineTransform::rotation (juce::degreesToRadians (s.bRot), 32, 215).translated (0, s.bDrop);
        g.saveState(); g.setOpacity (s.bOp);
        { juce::Path p; p.addRectangle (14, 150, 36, 130); fill (p, juce::Colour (0xffdfe4ea), B); }
        { juce::Path p; p.addRectangle (14, 150, 10, 130); fill (p, juce::Colour (0xffc3cad3), B); }
        { juce::Path p; p.addRectangle (14, 150, 36, 3); fill (p, juce::Colour (0xff9aa4b0), B); }
        { juce::Path p; p.startNewSubPath (14, 230); p.lineTo (0, 290); p.lineTo (14, 280); p.closeSubPath(); p.startNewSubPath (50, 230); p.lineTo (64, 290); p.lineTo (50, 280); p.closeSubPath(); fill (p, kOrange, B); }
        { juce::Path p; p.startNewSubPath (20, 280); p.lineTo (44, 280); p.lineTo (48, 302); p.lineTo (16, 302); p.closeSubPath(); fill (p, juce::Colour (0xff59636f), B); }
        {
            juce::GlyphArrangement ga; ga.addFittedText (fonts.stencil (13.0f), juce::String::fromUTF8 ("T\xe2\x80\x93MINUS"), 0, 0, 80, 14, juce::Justification::centred, 1);
            juce::Path p; ga.createPath (p);
            fill (p, juce::Colour (0xff1a1f26), juce::AffineTransform::translation (-40, -7).rotated (-juce::MathConstants<float>::halfPi).translated (32, 215).followedBy (B));
        }
        for (int side = 0; side < 2; ++side)
        {
            const float x = side == 0 ? 15.0f : 49.0f, rot = juce::degreesToRadians (side == 0 ? s.legRot : -s.legRot);
            juce::Path leg; leg.addRoundedRectangle (x - 2.5f, 238, 5, 80, 2.5f);
            fill (leg, juce::Colour (0xff6f7a88), juce::AffineTransform::rotation (rot, x, 238).followedBy (B));
        }
        g.restoreState();
    }
}

// ============================================================================ the big red button
void tmui::BigRed::paintButton (juce::Graphics& g, bool over, bool down)
{
    const auto r = getLocalBounds().toFloat();
    const float cx = r.getCentreX(), cy = r.getCentreY(), R = juce::jmin (r.getWidth(), r.getHeight()) * 0.5f;
    // the glow when a marker is set
    if (flash > 0.01f)
    {
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffff5a3c).withAlpha (0.85f * flash), cx, cy, juce::Colour (0x00ff3c1e), cx + R, cy, true));
        g.fillEllipse (r);
    }
    // the hazard ring
    const float ring = R * 0.84f;
    for (int k = 0; k < 24; ++k)
    {
        juce::Path seg; seg.addPieSegment (cx - ring, cy - ring, ring * 2, ring * 2, k * juce::MathConstants<float>::twoPi / 24, (k + 1) * juce::MathConstants<float>::twoPi / 24, 0.85f);
        g.setColour (k % 2 ? juce::Colour (0xff14171c) : kYellow); g.fillPath (seg);
    }
    // the socket
    const float sock = ring * 0.85f;
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a414b), cx, cy - sock * 0.3f, juce::Colour (0xff14181d), cx, cy + sock, true));
    g.fillEllipse (cx - sock, cy - sock, sock * 2, sock * 2);
    g.setColour (juce::Colours::black.withAlpha (0.6f)); g.drawEllipse (cx - sock, cy - sock, sock * 2, sock * 2, 2.0f);
    // the dome: it sinks into the socket when pressed
    const float d = sock * 0.82f, travel = down ? d * 0.12f : 0.0f, depth = down ? d * 0.03f : d * 0.17f;
    const float dy = cy - depth * 0.5f + travel;
    g.setColour (juce::Colour (0xff4a0602)); g.fillEllipse (cx - d, dy - d + depth, d * 2, d * 2);
    juce::ColourGradient dome (juce::Colour (0xffff9a8a), cx - d * 0.24f, dy - d * 0.44f, juce::Colour (0xff5e0703), cx + d * 0.6f, dy + d, true);
    dome.addColour (0.18, juce::Colour (0xffff4a36)); dome.addColour (0.48, juce::Colour (0xffd81e10)); dome.addColour (0.78, juce::Colour (0xff8f0e06));
    g.setGradientFill (dome); g.fillEllipse (cx - d, dy - d, d * 2, d * 2);
    if (over && ! down) { g.setColour (juce::Colours::white.withAlpha (0.06f)); g.fillEllipse (cx - d, dy - d, d * 2, d * 2); }
    if (flash > 0.01f)
    {
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xfffff6e8).withAlpha (flash), cx, dy, juce::Colour (0x00ff785a), cx + d, dy, true));
        g.fillEllipse (cx - d, dy - d, d * 2, d * 2);
    }
    // the shine
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.75f), cx, dy - d * 0.8f, juce::Colours::white.withAlpha (0.0f), cx, dy - d * 0.25f, false));
    g.fillEllipse (cx - d * 0.45f, dy - d * 0.8f, d * 0.85f, d * 0.5f);
}

// ============================================================================ the markers
MarkerRow::MarkerRow (TMinusProcessor& p, const Fonts& f, MarkerList& l) : proc (p), fonts (f), list (l)
{
    for (int k = 0; k < 3; ++k)
    {
        modeB[k].setButtonText (tminus::modeName (k)); holdB[k].setButtonText (tminus::holdName (k)); zeroB[k].setButtonText (tminus::zeroName (k));
        modeB[k].onClick = [this, k] { proc.setMarkerField (index, "mode", k); };
        holdB[k].onClick = [this, k] { proc.setMarkerField (index, "hold", k); };
        zeroB[k].onClick = [this, k] { proc.setMarkerField (index, "zero", k); };
        for (auto* b : { &modeB[k], &holdB[k], &zeroB[k] }) { b->getProperties().set ("fh", 14.0); addChildComponent (b); }
    }
    modeB[0].setTooltip ("BUILD: the climb into this drop. THRUST up, then liftoff at the drop.");
    modeB[1].setTooltip ("EXIT: send the track out into deep space, for the way out of a section. At the drop it's gone.");
    modeB[2].setTooltip ("FALL: bring it back down after a drop. The marker is where the landing ends.");
    for (int k = 0; k < 3; ++k) holdB[k].setTooltip ("HOLD: a breath of silence right before the drop: off, the last 1/8 or the last 1/4 of the bar.");
    zeroB[0].setTooltip (juce::String::fromUTF8 ("AT ZERO \xc2\xb7 CUT: everything T-MINUS adds stops on the downbeat, even if the automation comes down late."));
    zeroB[1].setTooltip (juce::String::fromUTF8 ("AT ZERO \xc2\xb7 WASH: the dry sound stops at the drop; the space and the rise ring on."));
    zeroB[2].setTooltip (juce::String::fromUTF8 ("AT ZERO \xc2\xb7 CARRY: nothing happens at the drop; THRUST decides."));
    remove.getProperties().set ("fh", 13.0); remove.setTooltip ("Remove this drop marker (UNDO brings it back).");
    remove.onClick = [this] { proc.removeMarker (index); };
    addChildComponent (remove);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void MarkerRow::set (int i, const tminus::Marker& mk, bool o, const tminus::Position& pos, bool nxt)
{
    index = i; m = mk; open = o; isNext = nxt;
    barText = "BAR " + juce::String (juce::roundToInt (pos.barNumber (m.ppq)));
    if (std::abs (pos.barNumber (m.ppq) - std::round (pos.barNumber (m.ppq))) > 1e-3) barText = "BAR " + juce::String (pos.barNumber (m.ppq), 2);
    timeText = str (tminus::clockText (m.ppq * pos.secondsPerQuarter()));
    for (int k = 0; k < 3; ++k)
    {
        modeB[k].setToggleState (m.mode == k, juce::dontSendNotification); holdB[k].setToggleState (m.hold == k, juce::dontSendNotification); zeroB[k].setToggleState (m.zero == k, juce::dontSendNotification);
        modeB[k].setVisible (open); holdB[k].setVisible (open); zeroB[k].setVisible (open);
    }
    remove.setVisible (open);
    setTooltip (open ? juce::String() : juce::String ("Click to open this drop's settings."));
    resized(); repaint();
}

void MarkerRow::resized()
{
    auto r = getLocalBounds().reduced (10, 0).withTrimmedTop (36).withTrimmedBottom (10);     // three rows of 24 with 5 between: inside the frame
    if (! open) return;
    auto row = [&] (Seg* b, int lead)
    {
        auto line = r.removeFromTop (24); r.removeFromTop (5); line.removeFromLeft (lead);
        const int w = (line.getWidth() - 10) / 3;
        for (int k = 0; k < 3; ++k) b[k].setBounds (line.getX() + k * (w + 5), line.getY(), w, 24);
    };
    row (modeB, 0); row (holdB, 46); row (zeroB, 46);
    remove.setBounds (getWidth() - 10 - 70, 8, 70, 22);
}

void MarkerRow::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (juce::Colour (open ? 0xff151b23 : 0xff0d1117)); g.fillRoundedRectangle (r, 8);
    g.setColour (open ? kAmber : kLine); g.drawRoundedRectangle (r, 8, 1);
    const float cy = 19;
    g.setColour (open ? kOrange : kLine); g.fillEllipse (10, cy - 11, 22, 22);
    g.setFont (fonts.mono (14.0f)); g.setColour (open ? juce::Colour (0xff160902) : kSoft); g.drawText (juce::String (index + 1), 10, (int) cy - 11, 22, 22, juce::Justification::centred);
    g.setFont (fonts.mono (17.0f)); g.setColour (kText); g.drawText (barText, 40, (int) cy - 10, 100, 20, juce::Justification::centredLeft);
    if (isNext) { g.setColour (kGreen); g.fillEllipse (130, cy - 3, 6, 6); }
    if (open)
    {
        g.setFont (fonts.mono (14.0f)); g.setColour (kDim); g.drawText (timeText, 142, (int) cy - 10, 90, 20, juce::Justification::centredLeft);
        g.setFont (fonts.semi (12.0f).withExtraKerningFactor (0.16f));
        g.drawText ("HOLD", 10, 36 + 29, 44, 24, juce::Justification::centredLeft);
        g.drawText ("AT 0", 10, 36 + 58, 44, 24, juce::Justification::centredLeft);
    }
    else
    {
        g.setFont (fonts.mono (14.0f)); g.setColour (kYellow);
        g.drawText (juce::String (tminus::modeName (m.mode)) + juce::String::fromUTF8 (" \xc2\xb7 ") + tminus::holdName (m.hold) + juce::String::fromUTF8 (" \xc2\xb7 ") + tminus::zeroName (m.zero),
                    getWidth() - 200, (int) cy - 10, 190, 20, juce::Justification::centredRight);
    }
}

void MarkerRow::mouseUp (const juce::MouseEvent& e)
{
    if (e.y < 38 && ! e.mouseWasDraggedSinceMouseDown()) list.toggle (index);
}

MarkerList::MarkerList (TMinusProcessor& p, const Fonts& f) : proc (p), fonts (f)
{
    view.setViewedComponent (&content, false); view.setScrollBarsShown (true, false); view.setScrollBarThickness (6);
    addAndMakeVisible (view);
    for (int i = 0; i < tminus::kMaxMarkers; ++i) content.addChildComponent (rows.add (new MarkerRow (proc, fonts, *this)));
}

void MarkerList::toggle (int index) { proc.setOpenMarker (proc.openMarker() == index ? -1 : index); }

void MarkerList::refresh (const tminus::Position& pos, int nextIndex)
{
    const auto ms = proc.markers(); const int open = proc.openMarker();
    int y = 0;
    for (int i = 0; i < tminus::kMaxMarkers; ++i)
    {
        auto* r = rows[i];
        if (i < (int) ms.size())
        {
            r->set (i, ms[(size_t) i], i == open, pos, i == nextIndex);
            r->setBounds (0, y, view.getWidth() - (ms.size() > 4 ? 10 : 0), r->wantedHeight()); r->setVisible (true);
            y += r->wantedHeight() + 6;
        }
        else r->setVisible (false);
    }
    content.setSize (view.getWidth(), juce::jmax (1, y));
    repaint();
}

void MarkerList::resized() { view.setBounds (getLocalBounds()); }

void MarkerList::paint (juce::Graphics& g)
{
    if (proc.markers().empty())
    {
        g.setColour (kLine); g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f).withHeight (70), 8, 1);
        g.setFont (fonts.semi (15.0f)); g.setColour (kDim);
        g.drawFittedText ("NO DROPS YET. PUT THE DAW'S CURSOR ON A DROP AND PRESS THE RED BUTTON.", getLocalBounds().withHeight (70).reduced (14, 6), juce::Justification::centred, 3);
    }
}

// ============================================================================ the stages
const char* Lanes::paramOf (int lane) { static const char* p[] = { "filter", "roll", "pitch", "space", "width", "grit", "rise", "dryFade", "dim", "phaser", "flanger" }; return p[lane]; }
float Lanes::minOf (int lane) { return lane == 4 ? -100.0f : 0.0f; }     // WIDTH goes below 0: towards mono
float Lanes::maxOf (int lane) { return lane == 1 ? 4.0f : lane == 2 ? 60.0f : 100.0f; }

int Lanes::laneAt (int x) const
{
    const int w = (getWidth() - 28 - 10 * (tminus::kStages - 1)) / tminus::kStages;
    const int i = (x - 14) / (w + 10);
    return x >= 14 && i >= 0 && i < tminus::kStages ? i : -1;
}

void Lanes::mouseMove (const juce::MouseEvent& e)
{
    const int h = laneAt (e.x);
    if (h != hover) { hover = h; repaint(); setMouseCursor (h >= 0 ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor); }
}
juce::String Lanes::getTooltip()
{
    static const char* help[] = {
        "FILTER: a high-pass that climbs with THRUST and thins the track out (FALL: a low-pass that closes; EXIT: both). Depth: how high it climbs, up to 20 kHz.",
        "ROLL: beat repeats from your track, mixed under it: every two beats the first slice repeats, faster as THRUST rises. Depth: the fastest repeat. Needs the host's tempo; off in EXIT.",
        "PITCH: how far the riser's sine glides up as THRUST rises (FALL: down), in semitones. Your track itself is never pitched.",
        "SPACE: a reverb and a dotted-eighth ping-pong delay, fed from the build and kept out of the lows. Depth: how much.",
        "WIDTH: the sides turned up, above 150 Hz only. Depth: how much wider. Below 0 (drag down past zero, or type a minus value) it narrows the build towards mono instead, a classic move before a drop.",
        "GRIT: soft saturation, mixed in under the track. Depth: how much drive.",
        "RISE: the riser T-MINUS adds, white noise and a gliding sine (NOISE, TONE, PAN and KEY beside the markers), filtered with your track and following its level. Depth: how loud it gets at the top.",
        "DRY: your dry track turned down late in the build, up to 30 dB, while the space keeps going. Depth: how far down.",
        "DIM: the whole build turned down as THRUST rises, track and room together, like volume automation. Depth: how far down at the top, up to 24 dB. Bend it with Shift-drag.",
        "PHASER: a six-stage phaser on your track, sweeping in time with the song and faster as THRUST rises. The lows stay out of it with LOW GUARD. Depth: how much.",
        "FLANGER: a jet flanger on your track, sweeping in time and faster as THRUST rises. The lows stay out of it with LOW GUARD. Depth: how much." };
    const int i = laneAt (getMouseXYRelative().x);
    if (i < 0) return {};
    return juce::String (help[i]) + "  Drag: depth. Shift-drag: curve. Alt: finer. Double-click: type it. Ctrl / Cmd-click: the mission's.";
}
void Lanes::modifierKeysChanged (const juce::ModifierKeys&) { if (hover >= 0 || dragging >= 0) repaint(); }
// drag: the depth; Shift-drag: the bend (up: earlier, down: later); Alt: finer
void Lanes::mouseDown (const juce::MouseEvent& e)
{
    dragging = laneAt (e.x); if (dragging < 0) return;
    if (e.mods.isCommandDown())          // Ctrl / Cmd-click: back to the mission's (or the user preset's) depth and curve
    {
        proc.setParam (paramOf (dragging), proc.missionValue (paramOf (dragging)));
        proc.setParam (tminus::curveParamOf (dragging), proc.missionValue (tminus::curveParamOf (dragging)));
        dragging = -1; repaint(); return;
    }
    bending = e.mods.isShiftDown();
    const char* id = bending ? tminus::curveParamOf (dragging) : paramOf (dragging);
    dragStart = proc.param (id);
    if (auto* p = proc.apvts.getParameter (id)) p->beginChangeGesture();
}
void Lanes::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging < 0) return;
    const float fine = e.mods.isAltDown() ? 0.15f : 1.0f, dy = (float) e.getDistanceFromDragStartY() / 90.0f * fine;
    const char* id = bending ? tminus::curveParamOf (dragging) : paramOf (dragging);
    float v;
    if (bending) v = juce::jlimit ((float) tminus::kCurveMin, (float) tminus::kCurveMax, dragStart + dy * 6.0f);
    else { const float range = maxOf (dragging); v = juce::jlimit (minOf (dragging), range, dragStart - dy * range); if (dragging == 1) v = std::round (v); }
    if (auto* p = proc.apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v));
    repaint();
}
void Lanes::mouseUp (const juce::MouseEvent&)
{
    if (dragging >= 0) if (auto* p = proc.apvts.getParameter (bending ? tminus::curveParamOf (dragging) : paramOf (dragging))) p->endChangeGesture();
    dragging = -1; bending = false; repaint();
}
// double-click: type the depth (Shift: the curve, -6 earlier .. 6 later)
void Lanes::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int i = laneAt (e.x); if (i < 0) return;
    dragging = -1;
    const bool curve = e.mods.isShiftDown();
    const int w = (getWidth() - 28 - 10 * (tminus::kStages - 1)) / tminus::kStages;
    const auto area = juce::Rectangle<int> (14 + i * (w + 10), 6, w, 26);
    juce::String now;
    if (curve) now = juce::String (proc.param (tminus::curveParamOf (i)), 1);
    else if (i == 1) { static const char* r[] = { "OFF", "1/4", "1/8", "1/16", "1/32" }; now = r[juce::jlimit (0, 4, juce::roundToInt (proc.param ("roll")))]; }
    else now = juce::String (juce::roundToInt (proc.param (paramOf (i))));
    juce::Component::SafePointer<Lanes> me (this);
    typeIn (*this, area, now, fonts, [me, i, curve] (const juce::String& t)
    {
        if (me == nullptr) return;
        auto& p = me->proc;
        if (curve) p.setParam (tminus::curveParamOf (i), juce::jlimit ((float) tminus::kCurveMin, (float) tminus::kCurveMax, typedNumber (t)));
        else if (i == 1)
        {
            const auto s = t.trim().toLowerCase(); int v = juce::roundToInt (typedNumber (t));
            if (s.startsWith ("off")) v = 0; else if (s == "1/4") v = 1; else if (s == "1/8") v = 2; else if (s == "1/16") v = 3; else if (s == "1/32") v = 4;
            p.setParam ("roll", (float) juce::jlimit (0, 4, v));
        }
        else p.setParam (paramOf (i), juce::jlimit (minOf (i), maxOf (i), typedNumber (t)));
        me->repaint();
    });
}

void Lanes::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (kPanel); g.fillRoundedRectangle (r, 10); g.setColour (kLine); g.drawRoundedRectangle (r.reduced (0.5f), 10, 1);
    auto in = getLocalBounds().reduced (14, 10);
    const int gap = 10, w = (in.getWidth() - gap * (tminus::kStages - 1)) / tminus::kStages;
    const int rollMax = juce::roundToInt (proc.param ("roll")); tminus::Shape sh; for (int k = 0; k < tminus::kStages; ++k) sh.k[k] = proc.param (tminus::curveParamOf (k)); sh.riseStart = proc.param ("riseStart") / 100.0;
    const bool shift = juce::ModifierKeys::currentModifiers.isShiftDown();
    for (int i = 0; i < tminus::kStages; ++i)
    {
        const double depth = proc.param (paramOf (i)) / maxOf (i);
        auto lane = juce::Rectangle<int> (in.getX() + i * (w + gap), in.getY(), w, in.getHeight());
        auto head = lane.removeFromTop (18); lane.removeFromTop (4);
        const bool showDepth = hover == i || dragging == i;
        g.setFont (fonts.mono (tminus::kStages > 9 ? 12.0f : 14.0f)); g.setColour (kDim); g.drawText (tminus::stageName (i), head, juce::Justification::centredLeft);
        g.setColour (showDepth ? kText : kYellow);
        const double kc = sh.k[i];
        const juce::String val = (showDepth && (bending || (shift && dragging < 0))) ? (std::abs (kc) < 0.05 ? juce::String ("CURVE EVEN") : juce::String (kc > 0 ? "LATER " : "EARLIER ") + juce::String (std::abs (kc), 1))
                               : showDepth ? (i == 1 ? juce::String ("UP TO ") + str (tminus::stageText (1, 1.0, 1.0, tminus::Build, rollMax))
                                                     : i == 2 ? juce::String (juce::roundToInt (proc.param ("pitch"))) + " st" : juce::String (juce::roundToInt (depth * 100)) + "%")
                                           : str (tminus::stageText (i, thrust, depth, mode, rollMax, sh));
        g.drawText (val, head, juce::Justification::centredRight);
        auto box = lane.toFloat();
        g.setColour (juce::Colour (showDepth ? 0xff121a22 : 0xff0d1218)); g.fillRoundedRectangle (box, 4);
        g.setColour (kDim.withAlpha (0.08f)); for (float x = box.getX() + 20; x < box.getRight(); x += 20) g.drawVerticalLine ((int) x, box.getY(), box.getBottom());
        juce::Path c;
        for (int k = 0; k <= 60; ++k)
        {
            const double x = k / 60.0, v = tminus::stageAmount (i, x, depth, rollMax, sh);
            const float px = box.getX() + (float) x * box.getWidth(), py = box.getBottom() - 4 - (float) std::abs (v) * (box.getHeight() - 10);     // (WIDTH towards mono draws as its size)
            if (k == 0) c.startNewSubPath (px, py); else c.lineTo (px, py);
        }
        juce::Path f (c); f.lineTo (box.getRight(), box.getBottom()); f.lineTo (box.getX(), box.getBottom()); f.closeSubPath();
        g.setColour (kOrange.withAlpha (0.14f)); g.fillPath (f);
        g.setColour (kAmber); g.strokePath (c, juce::PathStrokeType (2.0f));
        if (showDepth) { g.setColour (kAmber.withAlpha (0.5f)); g.drawRoundedRectangle (box, 4, 1); }
        const float hx = box.getX() + (float) thrust * box.getWidth();
        g.setColour (kText); g.drawLine (hx, box.getY(), hx, box.getBottom(), 1.5f);
    }
}

// ============================================================================ the readouts
static const int kSlopes[] = { 6, 12, 18, 24, 36, 48 };
static const char* kEchoTimes[] = { "OFF", "1/16", "1/8", "3/16", "1/4" };
static bool isMenu (const juce::String& id) { return id == "key" || id == "toneWave" || id == "slope" || id == "echoTime"; }
static const char* kKeys[] = { "C", "D\xe2\x99\xad", "D", "E\xe2\x99\xad", "E", "F", "F\xe2\x99\xaf", "G", "A\xe2\x99\xad", "A", "B\xe2\x99\xad", "B" };
static float topOf (const juce::String& id) { return id == "riseStart" ? 90.0f : 100.0f; }      // (RISER START stops at 90 %)
void Readout::paint (juce::Graphics& g)
{
    const juce::String v = paramId == "key" ? juce::String::fromUTF8 (kKeys[juce::jlimit (0, 11, juce::roundToInt (proc.param ("key")))])
                         : paramId == "toneWave" ? juce::String (juce::roundToInt (proc.param ("toneWave")) == 1 ? "SAW" : "SINE")
                         : paramId == "slope" ? juce::String (kSlopes[juce::jlimit (0, 5, juce::roundToInt (proc.param ("slope")))]) + " dB"
                         : paramId == "echoTime" ? juce::String (kEchoTimes[juce::jlimit (0, 4, juce::roundToInt (proc.param ("echoTime")))])
                         : juce::String (juce::roundToInt (proc.param (paramId))) + "%";
    g.setFont (fonts.mono (24.0f)); g.setColour (kYellow); g.drawText (v, 0, 0, getWidth(), 28, juce::Justification::centred);
    g.setFont (fonts.semi (13.0f).withExtraKerningFactor (0.16f)); g.setColour (isMouseOverOrDragging() ? kText : kSoft);
    g.drawText (name, 0, 28, getWidth(), 16, juce::Justification::centred);
}
void Readout::mouseDown (const juce::MouseEvent&)
{
    if (paramId == "slope")
    {
        juce::PopupMenu m; m.addSectionHeader ("THE FILTER'S SLOPE (DB PER OCTAVE)");
        const int cur = juce::roundToInt (proc.param ("slope"));
        for (int i = 0; i < 6; ++i) m.addItem (i + 1, juce::String (kSlopes[i]) + " dB" + (i == 3 ? "  (default)" : ""), true, i == cur);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [this] (int r) { if (r > 0) { proc.setParam ("slope", (float) (r - 1)); repaint(); } });
        return;
    }
    if (paramId == "echoTime")
    {
        juce::PopupMenu m; m.addSectionHeader ("THE ECHO'S TIME");
        const int cur = juce::roundToInt (proc.param ("echoTime"));
        for (int i = 0; i < 5; ++i) m.addItem (i + 1, kEchoTimes[i], true, i == cur);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [this] (int r) { if (r > 0) { proc.setParam ("echoTime", (float) (r - 1)); repaint(); } });
        return;
    }
    if (paramId == "toneWave")
    {
        juce::PopupMenu m; m.addSectionHeader ("THE RISER'S TONE");
        const int cur = juce::roundToInt (proc.param ("toneWave"));
        m.addItem (1, "SINE", true, cur == 0); m.addItem (2, "SAW", true, cur == 1);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [this] (int r) { if (r > 0) { proc.setParam ("toneWave", (float) (r - 1)); repaint(); } });
        return;
    }
    if (paramId == "key")
    {
        juce::PopupMenu m; m.addSectionHeader ("THE RISE LAYER'S KEY");
        const int cur = juce::roundToInt (proc.param ("key"));
        for (int i = 0; i < 12; ++i) m.addItem (i + 1, juce::String::fromUTF8 (kKeys[i]), true, i == cur);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [this] (int r) { if (r > 0) proc.setParam ("key", (float) (r - 1)); });
        return;
    }
    if (juce::ModifierKeys::currentModifiers.isCommandDown()) { proc.setParam (paramId, proc.missionValue (paramId)); start = -1; return; }
    start = proc.param (paramId);
    if (auto* p = proc.apvts.getParameter (paramId)) p->beginChangeGesture();
}
void Readout::mouseDrag (const juce::MouseEvent& e)
{
    if (isMenu (paramId) || start < 0) return;
    if (auto* p = proc.apvts.getParameter (paramId)) p->setValueNotifyingHost (p->convertTo0to1 (juce::jlimit (0.0f, topOf (paramId), start - (float) e.getDistanceFromDragStartY() * (e.mods.isShiftDown() ? 0.1f : 0.6f))));
    repaint();
}
void Readout::mouseUp (const juce::MouseEvent&) { if (! isMenu (paramId) && start >= 0) if (auto* p = proc.apvts.getParameter (paramId)) p->endChangeGesture(); repaint(); }
// double-click: type the value (Ctrl / Cmd-click: back to the mission's)
void Readout::mouseDoubleClick (const juce::MouseEvent&)
{
    if (isMenu (paramId)) return;
    juce::Component::SafePointer<Readout> me (this);
    typeIn (*this, getLocalBounds().withHeight (28).reduced (2, 0), juce::String (juce::roundToInt (proc.param (paramId))), fonts, [me] (const juce::String& t)
    {
        if (me != nullptr) { me->proc.setParam (me->paramId, juce::jlimit (0.0f, topOf (me->paramId), typedNumber (t))); me->repaint(); }
    });
}

// ============================================================================ the window
TMinusUI::TMinusUI (TMinusProcessor& p) : proc (p), scene (p, fonts), list (p, fonts), lanes (p, fonts)
{
    setLookAndFeel (&lnf);
    setSize (kW, proc.pref ("drawer", false) ? kHOpen : kHClosed);
    addAndMakeVisible (scene); addAndMakeVisible (bigRed); addAndMakeVisible (list); addAndMakeVisible (lanes);

    thrust.setSliderStyle (juce::Slider::LinearHorizontal); thrust.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    thrustAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "thrust", thrust);
    thrust.setTooltip ("THRUST: how far into the build you are. Automate it up towards each drop marker in your DAW; the stages, the rising layer and the launch follow it. Double-click to type it.");
    thrust.setDoubleClickReturnValue (false, 0.0); thrust.addMouseListener (this, false);     // double-click: type THRUST
    addAndMakeVisible (thrust);

    preview.setTooltip ("PREVIEW ZERO: see the open marker's zero animation (liftoff, deep space or touchdown) without playing the song.");
    preview.onClick = [this] { const auto ms = proc.markers(); const int o = proc.openMarker(); scene.preview (o >= 0 && o < (int) ms.size() ? ms[(size_t) o].mode : scene.modeNow); };
    preview.getProperties().set ("fh", 14.0);
    addAndMakeVisible (preview);

    bigRed.setTooltip ("SET DROP: put the DAW's cursor on a drop and press. The marker snaps to the nearest bar (hold Alt: exactly at the cursor). Up to 8 markers.");
    bigRed.onClick = [this] { setDrop(); };

    prevB.setTooltip ("The previous mission."); nextB.setTooltip ("The next mission.");
    prevB.onClick = [this] { proc.applyPreset ((proc.presetIndex() + tminus::kNumPresets - 1) % tminus::kNumPresets); };
    nextB.onClick = [this] { proc.applyPreset ((proc.presetIndex() + 1) % tminus::kNumPresets); };
    abB.setTooltip ("A / B: two sets of sound settings to compare (the drop markers stay).");
    abB.onClick = [this] { proc.switchAB(); };
    missionArea.setMouseCursor (juce::MouseCursor::PointingHandCursor);
    missionArea.addMouseListener (this, false);
    addAndMakeVisible (missionArea);
    addAndMakeVisible (drawerB); drawerB.onClick = [this] { setDrawer (! proc.pref ("drawer", false)); };
    drawerB.setTooltip ("The stages behind THRUST: open to set each one's depth and curve. Closed, THRUST is the one control.");
    lanes.setVisible (proc.pref ("drawer", false));
    drawerB.setButtonText (juce::String::fromUTF8 (proc.pref ("drawer", false) ? "STAGES  \xe2\x96\xb4" : "STAGES  \xe2\x96\xbe"));
    riseR.setTooltip ("RISE: how loud the rising layer gets at the top of the build, under your track. Drag up or down; double-click: type it; Ctrl / Cmd-click: the mission's.");
    keyR.setTooltip ("KEY: the note the rising layer is built on. Click to choose.");
    noiseR.setTooltip ("NOISE: how loud the riser's white noise is. Drag up or down; double-click: type it; Ctrl / Cmd-click: the mission's.");
    toneR.setTooltip ("TONE: how loud the riser's sine is, gliding up PITCH semitones from the key under the noise. Drag up or down; double-click: type it; Ctrl / Cmd-click: the mission's.");
    slopeR.setTooltip ("SLOPE: how steep FILTER is, from a gentle 6 dB to a sharp 48 dB per octave (24 is the default). Flat up to the cutoff. Click to choose.");
    waveR.setTooltip ("WAVE: the riser's tone as a sine (soft) or a saw (brighter, buzzier). Click to choose.");
    detuneR.setTooltip ("DETUNE: how far the tone's seven voices spread. Higher is thicker but beats (pulsates); 0 is one steady voice. Drag up or down; double-click: type it; Ctrl / Cmd-click: the mission's.");
    panR.setTooltip ("PAN: how far the riser's white noise swings between the sides, once a quarter note. Only the noise moves. Drag up or down; double-click: type it; Ctrl / Cmd-click: the mission's.");
    for (auto* rd : { &riseR, &keyR, &noiseR, &toneR, &panR, &waveR, &detuneR, &slopeR }) addAndMakeVisible (rd);
    startR.setTooltip ("RISER START: how far into THRUST the rising layer stays silent before it comes in (0: from the start). Drag up or down; double-click: type it; Ctrl / Cmd-click: the mission's.");
    followR.setTooltip ("FOLLOWS FILTER: how far the rising layer (noise and tone) follows FILTER's cutoff (100: the same as the track; 0: it stays open). Drag up or down; double-click: type it; Ctrl / Cmd-click: the mission's.");
    echoR.setTooltip ("ECHO: how loud the ping-pong echo is that feeds SPACE (it needs an ECHO TIME). Drag up or down; double-click: type it; Ctrl / Cmd-click: the mission's.");
    echoTimeR.setTooltip ("ECHO TIME: the echo's step, in time with the song, or OFF. A WASH throw uses dotted eighths when this is OFF. Click to choose.");
    for (auto* rd : { &startR, &followR, &echoR, &echoTimeR }) { addChildComponent (rd); rd->setVisible (proc.pref ("drawer", false)); }
    undoB.setTooltip ("UNDO: the last change (markers and settings). Right-click: redo.");
    undoB.onClick = [this] { if (juce::ModifierKeys::currentModifiers.isPopupMenu()) proc.undo.redo(); else proc.undo.undo(); };
    helpB.setTooltip ("Help: hover help, the SET DROP click, reduced motion.");
    helpB.onClick = [this] { showHelpMenu(); };
    peakB.setTooltip ("PEAK GUARD: the build never sends peaks higher than the track's own (a steady trim, never a limiter).");
    lowB.setTooltip ("LOW GUARD: below 150 Hz nothing is delayed or widened, so the low end stays tight through the build.");
    powerB.setTooltip ("POWER: T-MINUS in or out.");
    peakB.setClickingTogglesState (true); lowB.setClickingTogglesState (true); powerB.setClickingTogglesState (true);
    peakAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "peakGuard", peakB);
    lowAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "lowGuard", lowB);
    powerAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "power", powerB);
    for (auto* b : { &prevB, &nextB, &abB, &undoB, &helpB, &peakB, &lowB }) addAndMakeVisible (b);
    powerB.setButtonText ({}); powerB.getProperties().set ("invisible", true);
    addAndMakeVisible (powerB);

    proc.apvts.state.addListener (this);
    applyPrefs();
    startTimerHz (30);
}

TMinusUI::~TMinusUI() { proc.apvts.state.removeListener (this); setLookAndFeel (nullptr); }

void TMinusUI::setDrawer (bool open)
{
    proc.setPref ("drawer", open);
    lanes.setVisible (open); for (auto* rd : { &startR, &followR, &echoR, &echoTimeR }) rd->setVisible (open);
    drawerB.setButtonText (juce::String::fromUTF8 (open ? "STAGES  \xe2\x96\xb4" : "STAGES  \xe2\x96\xbe"));
    setSize (kW, open ? kHOpen : kHClosed);
    if (onSizeChange) onSizeChange();
}

void TMinusUI::applyPrefs()
{
    tips.setMillisecondsBeforeTipAppears (proc.pref ("hoverHelp", false) ? 700 : 100000000);
}

void TMinusUI::showHelpMenu()
{
    juce::PopupMenu m;
    m.addSectionHeader ("T-MINUS");
    m.addItem (1, "Hover help", true, proc.pref ("hoverHelp", false));
    m.addItem (2, "Click sound on SET DROP", true, proc.pref ("clickSound", true));
    m.addItem (3, "Reduced motion", true, proc.pref ("reducedMotion", false));
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&helpB), [this] (int r)
    {
        if (r == 1) proc.setPref ("hoverHelp", ! proc.pref ("hoverHelp", false));
        if (r == 2) proc.setPref ("clickSound", ! proc.pref ("clickSound", true));
        if (r == 3) proc.setPref ("reducedMotion", ! proc.pref ("reducedMotion", false));
        applyPrefs();
    });
}

void TMinusUI::showMissionMenu()
{
    juce::PopupMenu m; const int cur = proc.presetIndex();
    m.addItem (1, "INIT", true, cur == 0);
    for (int sct = 0; sct < 4; ++sct)
    {
        m.addSectionHeader (juce::String (tminus::kSections[sct]) + juce::String::fromUTF8 ("  \xc2\xb7  ") + tminus::sectionNote (sct));
        for (int i = 1; i < tminus::kNumPresets; ++i)
            if (juce::String (tminus::kPresets[i].section) == tminus::kSections[sct]) m.addItem (i + 1, tminus::kPresets[i].name, true, cur == i);
    }
    // the user's own
    const auto mine = proc.userPresets(); const auto curUser = proc.userPresetName();
    m.addSectionHeader ("USER PRESETS");
    for (int i = 0; i < mine.size(); ++i) m.addItem (1000 + i, mine[i], true, mine[i] == curUser);
    m.addItem (900, juce::String::fromUTF8 ("Save current as\xe2\x80\xa6"));
    if (! mine.isEmpty()) { juce::PopupMenu del; for (int i = 0; i < mine.size(); ++i) del.addItem (2000 + i, mine[i]); m.addSubMenu ("Delete", del); }
    m.addItem (901, "Show the presets folder");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&missionArea), [this, mine] (int r)
    {
        if (r >= 2000 && r - 2000 < mine.size()) { proc.deleteUser (mine[r - 2000]); repaint(); }
        else if (r >= 1000 && r - 1000 < mine.size()) { proc.loadUser (mine[r - 1000]); repaint(); }
        else if (r == 900) saveUserPreset();
        else if (r == 901) { const auto d = TMinusProcessor::userFolder(); d.createDirectory(); d.revealToUser(); }
        else if (r > 0 && r < 900) proc.applyPreset (r - 1);
    });
}

void TMinusUI::saveUserPreset()
{
    auto* w = new juce::AlertWindow ("Save preset", "A name for these settings (the stages, the riser and the guards; not the drops or THRUST):", juce::MessageBoxIconType::NoIcon, this);
    const auto cur = proc.userPresetName();
    w->addTextEditor ("name", cur.isNotEmpty() ? cur : juce::String ("MY MISSION"));
    w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey)); w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<TMinusUI> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int r)
    {
        if (r == 1 && safe != nullptr)
        {
            if (! safe->proc.saveUser (w->getTextEditorContents ("name"))) { safe->message = "COULD NOT SAVE THE PRESET"; safe->messageColour = kOrange; safe->messageUntil = juce::Time::getMillisecondCounterHiRes() / 1000.0 + 3; }
            safe->repaint();
        }
    }), true);
}

void TMinusUI::mouseUp (const juce::MouseEvent& e)
{
    if (e.eventComponent == &missionArea) showMissionMenu();
}
void TMinusUI::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.eventComponent != &thrust) return;
    juce::Component::SafePointer<TMinusUI> me (this);
    typeIn (*this, thrust.getBounds().withSizeKeepingCentre (96, 30), juce::String (proc.param ("thrust"), 1), fonts, [me] (const juce::String& t)
    {
        if (me != nullptr) me->proc.setParam ("thrust", juce::jlimit (0.0f, 100.0f, typedNumber (t)));
    });
}

void TMinusUI::setDrop()
{
    double where = 0;
    const auto res = proc.setDropAtCursor (! bigRed.altDown, &where);
    const auto pos = proc.position();
    const double now = juce::Time::getMillisecondCounterHiRes() / 1000.0;
    proc.playClick();
    flashStart = now; messageUntil = now + 2.2;
    switch (res)
    {
        case TMinusProcessor::SetResult::Added:      message = juce::String::fromUTF8 ("MARKER SET \xc2\xb7 BAR ") + juce::String (pos.barNumber (where), std::abs (pos.barNumber (where) - std::round (pos.barNumber (where))) > 1e-3 ? 2 : 0); messageColour = kGreen; break;
        case TMinusProcessor::SetResult::Taken:      message = "THAT BAR HAS A MARKER ALREADY"; messageColour = kYellow; break;
        case TMinusProcessor::SetResult::Full:       message = "ALL 8 MARKERS ARE IN USE"; messageColour = kYellow; break;
        case TMinusProcessor::SetResult::NoPosition: message = "NO SONG POSITION: PRESS PLAY FOR A MOMENT"; messageColour = kYellow; break;
    }
    listDirty = true;
}

void TMinusUI::timerCallback()
{
    const double now = juce::Time::getMillisecondCounterHiRes() / 1000.0;
    scene.tick (now);
    lanes.thrust = scene.thrust; lanes.mode = scene.modeNow; lanes.repaint();
    abB.setButtonText (proc.isB() ? "B" : "A");
    for (auto* rd : { &riseR, &keyR, &noiseR, &toneR, &panR, &waveR, &detuneR, &slopeR, &startR, &followR, &echoR, &echoTimeR }) rd->repaint();
    repaint (562, 29, 316, 42);
    const bool still = proc.pref ("reducedMotion", false);
    const float f = still ? 0.0f : (float) juce::jlimit (0.0, 1.0, 1.0 - (now - flashStart) / 0.6);
    if (std::abs (f - bigRed.flash) > 1e-3) { bigRed.flash = f; bigRed.repaint(); }
    const auto pos = proc.position();
    const int nxt = pos.has ? tminus::nextMarker (proc.markers(), pos.ppq) : -1;
    if (listDirty || nxt != lastNext) { listDirty = false; lastNext = nxt; list.refresh (pos, nxt); }
    if (messageUntil > 0 && now > messageUntil) messageUntil = 0;
    repaint (kRightX, 84, kRightW, 128);
    powerB.repaint();
}

void TMinusUI::resized()
{
    scene.setBounds (kScene);
    thrust.setBounds (kScene.getX() + 100, kScene.getBottom() - 52, 520, 32);
    preview.setBounds (kScene.getRight() - 22 - 140, kScene.getBottom() - 54, 140, 36);
    drawerB.setBounds (30, 636, 1140, 28);
    lanes.setBounds (kLanes);
    // the header
    prevB.setBounds (514, 30, 40, 40); nextB.setBounds (892, 30, 40, 40); abB.setBounds (946, 30, 44, 40); undoB.setBounds (1004, 30, 68, 40); helpB.setBounds (1086, 30, 40, 40); powerB.setBounds (1134, 24, 40, 40);
    // the right column
    bigRed.setBounds (kRightX - 6, 82, 132, 132);
    list.setBounds (kRightX, 240, kRightW, 222);
    peakB.setBounds (kRightX, 590, 155, 32); lowB.setBounds (kRightX + 161, 590, 155, 32);
    missionArea.setBounds (562, 29, 316, 42);
    // the riser, in two rows: its level, key, noise and pan; its tone, wave and detune
    { int i = 0; for (auto* rd : { &riseR, &keyR, &noiseR, &panR }) rd->setBounds (kRightX + i++ * kRightW / 4, 476, kRightW / 4, 46); }
    { int i = 0; for (auto* rd : { &slopeR, &toneR, &waveR, &detuneR }) rd->setBounds (kRightX + i++ * kRightW / 4, 530, kRightW / 4, 46); }
    // in the drawer, under the lanes: the riser's start and how it follows FILTER; the echo
    { int i = 0; for (auto* rd : { &startR, &followR }) rd->setBounds (kMore.getX() + 150 + i++ * 160, kMore.getY() + 4, 160, 46); }
    { int i = 0; for (auto* rd : { &echoR, &echoTimeR }) rd->setBounds (kMore.getX() + 700 + i++ * 160, kMore.getY() + 4, 160, 46); }
}

void TMinusUI::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff171b21), 0, 0, juce::Colour (0xff0c0f13), 0, (float) getHeight(), false)); g.fillAll();
    // the hazard stripe along the top
    for (int x = -24; x < kW + 24; x += 24) { juce::Path s; s.addQuadrilateral ((float) x, 6, (float) x + 12, 6, (float) x + 18, 0, (float) x + 6, 0); g.setColour (kYellow); g.fillPath (s); }
    // the name
    // the name, bigger, with the tagline beside it in two lines
    {
        const auto f = fonts.stencil (54.0f).withExtraKerningFactor (0.08f); g.setFont (f);
        const juce::String t ("T"), dash = juce::String::fromUTF8 ("\xe2\x80\x93"), rest ("MINUS");
        const float tw = juce::GlyphArrangement::getStringWidth (f, t), dw = juce::GlyphArrangement::getStringWidth (f, dash);
        g.setColour (juce::Colour (0xfff2f5f8)); g.drawText (t, 30, 22, 60, 56, juce::Justification::centredLeft);
        g.setColour (kOrange); g.drawText (dash, 30 + (int) tw, 22, 60, 56, juce::Justification::centredLeft);
        g.setColour (juce::Colour (0xfff2f5f8)); g.drawText (rest, 30 + (int) (tw + dw), 22, 300, 56, juce::Justification::centredLeft);
        const int tx = 30 + (int) juce::GlyphArrangement::getStringWidth (f, t + dash + rest) + 18;
        g.setColour (kLine); g.drawVerticalLine (tx - 9, 34.0f, 66.0f);
        g.setFont (fonts.semi (12.0f).withExtraKerningFactor (0.2f)); g.setColour (kDim);
        g.drawText ("LAUNCH CONTROL FOR BUILD-UPS", tx, 34, 230, 15, juce::Justification::centredLeft);
        g.drawText ("NOISE DIVISION", tx, 51, 230, 15, juce::Justification::centredLeft);
    }
    // the mission display
    {
        auto d = juce::Rectangle<float> (562, 29, 316, 42);
        g.setColour (kPanel); g.fillRoundedRectangle (d, 5); g.setColour (kLine); g.drawRoundedRectangle (d, 5, 1);
        g.setFont (fonts.mono (17.0f)); g.setColour (kAmber);
        const int pi = juce::jlimit (0, tminus::kNumPresets - 1, proc.presetIndex()); const auto& pr = tminus::kPresets[pi];
        const auto user = proc.userPresetName();
        g.drawText (user.isNotEmpty() ? juce::String::fromUTF8 ("USER \xc2\xb7 ") + user : pi == 0 ? juce::String::fromUTF8 ("MISSION \xc2\xb7 INIT") : juce::String (pr.section) + juce::String::fromUTF8 (" \xc2\xb7 ") + pr.name,
                    d.reduced (14, 0).withTrimmedRight (30).toNearestInt(), juce::Justification::centredLeft, true);
        g.setColour (kDim); g.drawText (user.isNotEmpty() ? juce::String ("--") : juce::String (pi + 1).paddedLeft ('0', 2), d.reduced (14, 0).toNearestInt(), juce::Justification::centredRight);
    }
    // POWER lamp
    {
        const bool on = proc.param ("power") > 0.5f; auto c = powerB.getBounds().toFloat().reduced (2);
        if (on) { g.setColour (kGreen.withAlpha (0.35f)); g.fillEllipse (c.expanded (4)); }
        g.setGradientFill (juce::ColourGradient (on ? juce::Colour (0xffd9ffe6) : juce::Colour (0xff4a525c), c.getX() + c.getWidth() * 0.4f, c.getY() + c.getHeight() * 0.35f,
                                                 on ? juce::Colour (0xff127a3c) : juce::Colour (0xff1a1f25), c.getRight(), c.getBottom(), true));
        g.fillEllipse (c); g.setColour (kLine); g.drawEllipse (c, 3);
        g.setFont (fonts.semi (11.0f).withExtraKerningFactor (0.2f)); g.setColour (on ? kSoft : kDim);
        g.drawText ("POWER", powerB.getX() - 12, powerB.getBottom() + 2, powerB.getWidth() + 24, 13, juce::Justification::centred);
    }
    // the right column's words
    const auto pos = proc.position();
    const int tx = kRightX + 136;
    g.setFont (fonts.bold (26.0f).withExtraKerningFactor (0.12f)); g.setColour (juce::Colour (0xfff2f5f8)); g.drawText ("SET DROP", tx, 102, 180, 26, juce::Justification::centredLeft);
    g.setFont (fonts.semi (13.0f).withExtraKerningFactor (0.22f)); g.setColour (kDim); g.drawText ("AT THE DAW'S CURSOR", tx, 130, 180, 16, juce::Justification::centredLeft);
    g.setFont (fonts.mono (17.0f)); g.setColour (kYellow);
    g.drawText (pos.has ? "CURSOR BAR " + juce::String (pos.barNumber (pos.ppq), 2) : juce::String ("NO CURSOR FROM THE HOST"), tx, 152, 180, 20, juce::Justification::centredLeft);
    if (messageUntil > 0) { g.setFont (fonts.mono (14.0f)); g.setColour (messageColour); g.drawFittedText (message, tx, 174, 180, 34, juce::Justification::topLeft, 2); }
    else { g.setFont (fonts.semi (12.0f).withExtraKerningFactor (0.1f)); g.setColour (kDim); g.drawText (juce::String::fromUTF8 ("SNAPS TO THE BAR \xc2\xb7 ALT: NO SNAP"), tx, 176, 180, 16, juce::Justification::centredLeft); }
    g.setFont (fonts.semi (13.0f).withExtraKerningFactor (0.28f)); g.setColour (kDim);
    g.setColour (kGreen); g.fillEllipse ((float) kRightX, 222, 8, 8);
    g.setColour (kDim); g.drawText ("DROP MARKERS", kRightX + 15, 216, 200, 18, juce::Justification::centredLeft);
    g.setFont (fonts.mono (14.0f)); g.drawText (juce::String ((int) proc.markers().size()) + " / 8", kRightX + kRightW - 60, 216, 60, 18, juce::Justification::centredRight);
    g.setColour (kLine); g.drawHorizontalLine (469, (float) kRightX, (float) kRightX + kRightW);
    if (proc.pref ("drawer", false))
    {   // the row under the lanes
        const auto r = kMore.toFloat(); g.setColour (kPanel); g.fillRoundedRectangle (r, 10); g.setColour (kLine); g.drawRoundedRectangle (r.reduced (0.5f), 10, 1);
        g.setFont (fonts.semi (13.0f).withExtraKerningFactor (0.28f)); g.setColour (kDim);
        g.drawText ("RISER", kMore.getX() + 24, kMore.getY(), 180, kMore.getHeight(), juce::Justification::centredLeft);
        g.drawText ("ECHO", kMore.getX() + 600, kMore.getY(), 180, kMore.getHeight(), juce::Justification::centredLeft);
        g.setColour (kLine); g.drawVerticalLine (kMore.getX() + 570, r.getY() + 10, r.getBottom() - 10);
    }
}
