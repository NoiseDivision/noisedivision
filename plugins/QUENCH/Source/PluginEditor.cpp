#include "PluginEditor.h"
using namespace qui;

static juce::Colour ramp (float v, const float* r, const float* g, const float* b, int n)
{
    const float p = juce::jlimit (0.0f, 1.0f, v) * (float) (n - 1); const int i = juce::jmin (n - 2, (int) p); const float f = p - (float) i;
    return juce::Colour::fromFloatRGBA (r[i] + (r[i + 1] - r[i]) * f, g[i] + (g[i + 1] - g[i]) * f, b[i] + (b[i + 1] - b[i]) * f, 1.0f);
}

// ---- the furnace window
void Display::paint (juce::Graphics& g)
{
    const float w = (float) getWidth(), h = (float) getHeight(), ph = plotH();
    g.fillAll (juce::Colour (0xff070605));
    auto& H = proc.history(); const int head = H.head.load (std::memory_order_acquire), cols = 400; const float dx = w / (float) (cols - 1);
    float sumGr = 0; juce::Path in, out, line, cool; in.startNewSubPath (0, ph); out.startNewSubPath (0, ph); cool.startNewSubPath (0, 0);
    for (int i = 0; i < cols; ++i)
    {
        const int k = (head - cols + i) & (qn::History::kN - 1); const float x = (float) i * dx, yo = yOf (H.out[k]);
        in.lineTo (x, yOf (H.in[k])); out.lineTo (x, yo); if (i == 0) line.startNewSubPath (x, yo); else line.lineTo (x, yo);
        cool.lineTo (x, juce::jmin (ph, H.gr[k] * 3.2f)); if (i >= cols - 200) sumGr += H.gr[k];
    }
    avgGr = sumGr / 200.0f;
    in.lineTo (w, ph); in.closeSubPath(); out.lineTo (w, ph); out.closeSubPath(); cool.lineTo (w, 0); cool.closeSubPath();
    g.setColour (juce::Colour (0xff3a2d26)); g.fillPath (in);                                                  // coming in: dark slag
    g.setColour (hot.withAlpha (0.22f)); g.strokePath (line, juce::PathStrokeType (7.0f, juce::PathStrokeType::beveled, juce::PathStrokeType::butt));     // (a soft glow: plain joints cost far less than round ones)
    {   // going out: glowing metal
        juce::ColourGradient gr (cream, 0, 0, juce::Colour (0xff6a1c02), 0, ph, false); gr.addColour (0.22, juce::Colour (0xffffb347)); gr.addColour (0.6, juce::Colour (0xffff6a00));
        g.setGradientFill (gr); g.fillPath (out);
        g.setColour (juce::Colour (0xfffffbe8).withAlpha (0.85f)); g.strokePath (line, juce::PathStrokeType (1.3f, juce::PathStrokeType::beveled));
    }
    {   // held back: cooled steel, hanging from the top
        juce::ColourGradient gr (juce::Colour (0xff22344e), 0, 0, juce::Colour (0xffe8c15a), 0, 58.0f, false); gr.addColour (0.45, juce::Colour (0xff3a6fb8)); gr.addColour (0.78, juce::Colour (0xff8a55c0));
        g.setGradientFill (gr); g.fillPath (cool);
    }
    g.setColour (juce::Colours::black.withAlpha (0.6f)); g.fillRect (0.0f, ph, w, 1.0f);
    {   // the threshold
        const float y = yOf (shownTh); const float dash[2] = { 6, 5 };
        g.setColour (cream); g.drawDashedLine ({ 0, y, w - 14, y }, dash, 2, 1.5f); g.fillRect (w - 14, y - 7, 14.0f, 14.0f);
        const bool mine = proc.param (QuenchProcessor::autoId (qn::Thresh)) < 0.5f;
        const juce::String t = "THRESHOLD " + juce::String (shownTh, 1) + " dB, " + (mine ? "yours" : "drag"); g.setFont (mono (11.0f));
        const int tw = juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), t) + 10; const float ty = y > 30 ? y - 23 : y + 9;
        g.fillRect (w - 26 - (float) tw, ty, (float) tw, 15.0f); g.setColour (juce::Colour (0xff1a0a05)); g.drawText (t, (int) (w - 26) - tw, (int) ty, tw, 15, juce::Justification::centred);
    }
    g.setColour (cream); g.setFont (mono (11.0f)); g.drawText ("dark: in   glowing: out   blue from the top: held back", 10, (int) h - 19, 420, 14, juce::Justification::centredLeft);
    {   // how much is held back right now, and a quiet word when it is a lot for a long time
        const float now = proc.meters().gr.load(); const bool lot = avgGr > 10.0f;
        g.setColour (lot ? hot : cream); g.drawText (juce::String (lot ? "HOLDING BACK A LOT   " : "") + "-" + juce::String (now, 1) + " dB", (int) w - 230, (int) h - 19, 220, 14, juce::Justification::centredRight);
    }
    // the window is sunk into the panel: shadow along the inside edges, a little glass
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.85f), 0, 0, juce::Colours::transparentBlack, 0, 16, false)); g.fillRect (0.0f, 0.0f, w, 16.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.6f), 0, 0, juce::Colours::transparentBlack, 12, 0, false)); g.fillRect (0.0f, 0.0f, 12.0f, h);
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.6f), w, 0, juce::Colours::transparentBlack, w - 12, 0, false)); g.fillRect (w - 12, 0.0f, 12.0f, h);
    // (the glass: a fade down from the top. The diagonal fade it replaces took 40 % of this picture's time.)
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.06f), 0, 0, juce::Colours::transparentWhite, 0, h * 0.7f, false)); g.fillRect (0.0f, 0.0f, w, h * 0.7f);
}

// ---- the crucible
Crucible::Crucible (QuenchProcessor& p) : proc (p)
{
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    static const float r1[] = { 0.1f, 0.5f, 1, 1, 1 }, g1[] = { 0.02f, 0.08f, 0.4f, 0.78f, 0.98f }, b1[] = { 0, 0, 0.03f, 0.22f, 0.75f };
    static const float r2[] = { 0, 0.5f, 1, 1 }, g2[] = { 0, 0.12f, 0.55f, 0.95f }, b2[] = { 0, 0, 0.08f, 0.6f };
    molten1 = juce::Image (juce::Image::RGB, 256, 256, false); molten2 = juce::Image (juce::Image::ARGB, 256, 256, true);
    for (int y = 0; y < 256; ++y) for (int x = 0; x < 256; ++x)
    {
        const float u = (float) x / 256.0f, v = (float) y / 256.0f;
        molten1.setPixelAt (x, y, ramp (3.0f * fbm (u * 6, v * 6, 4, 4, 6) - 0.95f, r1, g1, b1, 5));
        const auto c = ramp (3.4f * fbm (u * 12, v * 12, 11, 2, 12) - 1.2f, r2, g2, b2, 4);
        molten2.setPixelAt (x, y, c.withAlpha (c.getFloatRed() * 0.45f));
    }
    // the pot: a rough, crusted iron ring (2 pixels per unit of the 280-unit drawing)
    iron = juce::Image (juce::Image::ARGB, 560, 560, true);
    const float stops[] = { 0.74f, 0.8f, 0.87f, 0.94f, 1.0f }; const juce::Colour cols[] = { juce::Colour (0xffb0561c), juce::Colour (0xff7a5038), juce::Colour (0xff5a5550), juce::Colour (0xff33312f), juce::Colour (0xff141312) };
    juce::Image::BitmapData bd (iron, juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < 560; ++y) for (int x = 0; x < 560; ++x)
    {
        const float ux = (float) x * 0.5f, uy = (float) y * 0.5f;
        const float px = ux + (fbm (ux * 0.075f, uy * 0.075f, 7, 3) - 0.5f) * 13.0f, py = uy + (fbm (ux * 0.075f + 31.7f, uy * 0.075f + 11.3f, 9, 3) - 0.5f) * 13.0f;
        const float r = std::hypot (px - 140.0f, py - 140.0f), a = juce::jlimit (0.0f, 1.0f, (110.0f - r) * 1.5f) * juce::jlimit (0.0f, 1.0f, (r - 83.0f) * 1.5f);
        if (a <= 0) { bd.setPixelColour (x, y, juce::Colours::transparentBlack); continue; }
        const float tt = r / 110.0f; int i = 0; while (i < 3 && tt > stops[i + 1]) ++i;
        juce::Colour c = cols[i].interpolatedWith (cols[i + 1], juce::jlimit (0.0f, 1.0f, (tt - stops[i]) / (stops[i + 1] - stops[i])));
        if (r > 86 && r < 106)
        {   // light from the upper left
            const float d = ((px - 34.0f) + (py - 34.0f)) / 424.0f;
            c = d < 0.45f ? c.interpolatedWith (juce::Colours::white, 0.35f * (1 - d / 0.45f)) : c.interpolatedWith (juce::Colours::black, 0.45f * (d - 0.45f) / 0.55f);
        }
        const float grain = juce::jlimit (0.0f, 1.0f, 1.6f * fbm (ux * 0.4f, uy * 0.4f, 3, 3) - 0.3f), k = 1.5f * grain + 0.3f;
        bd.setPixelColour (x, y, juce::Colour::fromFloatRGBA (juce::jmin (1.0f, c.getFloatRed() * k), juce::jmin (1.0f, c.getFloatGreen() * k), juce::jmin (1.0f, c.getFloatBlue() * k), a));
    }
}
// one spark off the inner rim, thrown outwards and up
void Crucible::spark (float speed)
{
    const float a = rnd.nextFloat() * juce::MathConstants<float>::twoPi, sw = (rnd.nextFloat() - 0.5f) * 1.4f, sp = speed * (0.6f + 0.8f * rnd.nextFloat());
    sparks.push_back ({ 84.0f * std::cos (a), 84.0f * std::sin (a), sp * std::cos (a + sw), sp * std::sin (a + sw) - 30.0f, 0.0f, 0.4f + 0.6f * rnd.nextFloat() });
}

void Crucible::tick()
{
    const float dt = 1.0f / 30.0f; t += dt; amount = proc.param ("amount");
    auto& m = proc.meters();
    lvl += 0.35f * (juce::jlimit (0.0f, 1.0f, (m.in.load() + 48.0f) / 48.0f) - lvl);
    const float target = juce::jmin (12.0f, m.gr.load()), surge = target - gr; gr += (surge > 0 ? 0.3f : 0.05f) * surge;
    // heat: what is held back, and the knob being turned. It rises fast and cools slowly.
    const float turned = lastAmount < 0 ? 0.0f : std::abs (amount - lastAmount); lastAmount = amount;
    const float want = juce::jlimit (0.0f, 1.0f, gr / 9.0f + turned * 0.25f); heat += (want > heat ? 0.4f : 0.04f) * (want - heat);
    flow += dt * (1.0f + 2.5f * heat);                                           // the metal moves faster the hotter it is
    if (! still)
    {
        // sparks: a few when it works, a burst on a surge, a shower while the knob turns
        int n = 0; if (rnd.nextFloat() < 0.03f + 0.5f * heat) ++n; if (surge > 1.0f) n += 2; n += juce::jmin (6, (int) (turned * 1.5f + (turned > 0.05f ? 1.0f : 0.0f)));
        for (int i = 0; i < n && sparks.size() < 60; ++i) spark (60.0f + 90.0f * heat + juce::jmin (60.0f, turned * 20.0f));
        // bubbles of white heat coming up through the metal
        if (bubbles.size() < 10 && rnd.nextFloat() < 0.04f + 0.35f * heat)
        { const float a = rnd.nextFloat() * juce::MathConstants<float>::twoPi, r = 70.0f * std::sqrt (rnd.nextFloat()); bubbles.push_back ({ 140 + r * std::cos (a), 140 + r * std::sin (a), 5.0f + 12.0f * rnd.nextFloat(), 0.0f, 0.5f + 0.9f * rnd.nextFloat() }); }
    }
    for (auto& s : sparks) { s.life += dt; s.vy += 120.0f * dt; s.x += s.vx * dt; s.y += s.vy * dt; }
    sparks.erase (std::remove_if (sparks.begin(), sparks.end(), [] (const Spark& s) { return s.life >= s.max; }), sparks.end());
    for (auto& b : bubbles) b.life += dt;
    bubbles.erase (std::remove_if (bubbles.begin(), bubbles.end(), [] (const Bubble& b) { return b.life >= b.max; }), bubbles.end());
    // nothing coming in and the knob at rest: the metal still moves, but half as many pictures a second are enough
    const bool busy = lvl > 0.03f || heat > 0.01f || turned > 0.0f || ! sparks.empty() || ! bubbles.empty();
    if (busy || (++idle & 1)) repaint();
}

void Crucible::paint (juce::Graphics& g)
{
    const float unit = (float) getWidth() / 280.0f, phys = g.getInternalContext().getPhysicalPixelScaleFactor() * unit;      // screen pixels per unit of the 280-unit drawing
    if (std::abs (phys - cacheScale) > 0.001f)
    {   // what never changes is drawn once, at the size it has on screen: the iron ring, and the glow on the panel at full heat
        cacheScale = phys; const int n = juce::jmax (8, juce::roundToInt (280.0f * phys));
        ironAt = juce::Image (juce::Image::ARGB, n, n, true); { juce::Graphics ig (ironAt); ig.setImageResamplingQuality (juce::Graphics::highResamplingQuality); ig.drawImage (iron, juce::Rectangle<float> (0, 0, (float) n, (float) n)); }
        haloAt = juce::Image (juce::Image::ARGB, n, n, true);
        {
            juce::Graphics hg (haloAt); hg.addTransform (juce::AffineTransform::scale ((float) n / 280.0f));
            juce::ColourGradient halo (juce::Colour (0xffff7a1a).withAlpha (0.40f), 140, 140, juce::Colour (0x00ff6a00), 140, 280, true); halo.addColour (0.75, juce::Colour (0xffff6a00).withAlpha (0.17f));
            hg.setGradientFill (halo); hg.fillEllipse (0, 0, 280, 280);
        }
        if (! potAt.isValid()) potAt = juce::Image (juce::Image::ARGB, 184, 184, true);
    }
    g.addTransform (juce::AffineTransform::scale (unit));
    const float glow = juce::jlimit (0.0f, 1.0f, 0.5f + 0.3f * lvl + 0.3f * heat), core = juce::jlimit (0.0f, 1.0f, (lvl - 0.25f) * 0.9f + 0.7f * heat), lip = juce::jlimit (0.0f, 1.0f, 0.25f + 0.45f * lvl + 0.5f * heat);
    auto ease = [] (float period, float time) { float p = std::fmod (time / period, 2.0f); if (p > 1) p = 2 - p; return p * p * (3 - 2 * p); };
    const float p1 = ease (9.0f, flow), p2 = ease (6.5f, flow);
    const int o1x = juce::roundToInt (-130 * p1), o1y = juce::roundToInt (70 * p1), o2x = juce::roundToInt (-40 + 110 * p2), o2y = juce::roundToInt (30 - 140 * p2);
    g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
    g.setOpacity ((0.10f + 0.3f * heat) / 0.40f); g.drawImage (haloAt, juce::Rectangle<float> (0, 0, 280, 280));                // the heat it throws on the panel around it
    {   // the molten metal in the pot. It is soft everywhere, so it is drawn small (one pixel per unit, where the two textures
        // need no resampling) and enlarged to the size on screen; its edge is under the iron ring.
        potAt.clear (potAt.getBounds());
        juce::Graphics pg (potAt); pg.setOrigin (-48, -48); juce::Path pot; pot.addEllipse (48, 48, 184, 184); pg.reduceClipRegion (pot);
        pg.setColour (juce::Colours::black); pg.fillRect (48, 48, 184, 184);
        pg.setTiledImageFill (molten1, o1x, o1y, glow); pg.fillRect (48, 48, 184, 184);
        pg.setTiledImageFill (molten2, o2x, o2y, glow); pg.fillRect (48, 48, 184, 184);
        for (auto& b : bubbles)
        {   // a bubble swells, whitens and goes
            const float k = b.life / b.max, r = b.r * (0.4f + 0.9f * k), a = std::sin (k * juce::MathConstants<float>::pi) * (0.35f + 0.5f * heat);
            juce::ColourGradient bg (juce::Colour (0xfffffbe8).withAlpha (a), b.x, b.y, juce::Colour (0x00ffb347), b.x, b.y + r, true); bg.addColour (0.5, juce::Colour (0xffffd27a).withAlpha (a * 0.6f));
            pg.setGradientFill (bg); pg.fillEllipse (b.x - r, b.y - r, 2 * r, 2 * r);
        }
        juce::ColourGradient c (juce::Colour (0xfffff6d8).withAlpha (0.75f * core), 140, 140, juce::Colour (0x00ff6a00), 140, 228, true); c.addColour (0.55, juce::Colour (0xffffb347).withAlpha (0.35f * core));
        pg.setGradientFill (c); pg.fillEllipse (52, 52, 176, 176);
        juce::ColourGradient wall (juce::Colours::transparentBlack, 140, 140, juce::Colours::black.withAlpha (0.9f), 140, 232, true);
        wall.addColour (0.72, juce::Colours::transparentBlack); wall.addColour (0.95, juce::Colour (0xff1a0500).withAlpha (0.75f - 0.3f * heat)); pg.setGradientFill (wall); pg.fillRect (48, 48, 184, 184);
    }
    g.setOpacity (1.0f); g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality); g.drawImage (potAt, juce::Rectangle<float> (48, 48, 184, 184));
    g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality); g.drawImage (ironAt, juce::Rectangle<float> (0, 0, 280, 280));
    for (int i = 0; i < 4; ++i) { g.setColour (juce::Colour (0xffff7a1a).withAlpha (lip * (0.36f - 0.08f * (float) i))); g.drawEllipse (55, 55, 170, 170, 3.0f + 4.0f * (float) i); }
    if (heat > 0.02f) { g.setColour (juce::Colour (0xffffe9a8).withAlpha (0.5f * heat)); g.drawEllipse (56.5f, 56.5f, 167, 167, 1.5f); }      // the rim itself starts to glow
    for (auto& s : sparks)
    {
        const float a = std::atan2 (s.vy, s.vx), x = 140 + s.x, y = 140 + s.y, k = 1 - s.life / s.max, len = 5.0f + 6.0f * k;
        g.setColour (juce::Colour (0xffff8a2a).withAlpha (0.35f * k)); g.drawLine (x, y, x - len * 1.6f * std::cos (a), y - len * 1.6f * std::sin (a), 2.6f);
        g.setColour (juce::Colour (0xfffff3c8).withAlpha (0.95f * k)); g.drawLine (x, y, x - len * std::cos (a), y - len * std::sin (a), 1.4f);
    }
    {   // the tick on the rim is the amount
        juce::Path tick; tick.startNewSubPath (140, 35); tick.lineTo (140, 50);
        tick.applyTransform (juce::AffineTransform::rotation (juce::degreesToRadians (-135.0f + 2.7f * amount), 140, 140));
        g.setColour (juce::Colours::black.withAlpha (0.6f)); g.strokePath (tick, juce::PathStrokeType (7.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (juce::Colour (0xfffff6d8)); g.strokePath (tick, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
}

// ---- the drawer's knobs
void SetKnob::paint (juce::Graphics& g)
{
    const float cx = (float) getWidth() * 0.5f;
    {
        juce::Graphics::ScopedSaveState ss (g); g.addTransform (juce::AffineTransform::scale (68.0f / 104.0f).translated (cx - 34.0f, 0.0f));
        const float a0 = juce::degreesToRadians (-135.0f), a1 = juce::degreesToRadians (135.0f), a = a0 + (a1 - a0) * juce::jlimit (0.0f, 1.0f, norm (shown));
        juce::Path track; track.addCentredArc (52, 52, 43, 43, 0, a0, a1, true); g.setColour (juce::Colour (0xff070605)); g.strokePath (track, juce::PathStrokeType (5, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        juce::Path val; val.addCentredArc (52, 52, 43, 43, 0, a0, juce::jmax (a0 + 0.01f, a), true);
        g.setColour (hot.withAlpha (isAuto ? 0.14f : 0.28f)); g.strokePath (val, juce::PathStrokeType (8, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (isAuto ? hot.withAlpha (0.6f) : hot); g.strokePath (val, juce::PathStrokeType (3, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.8f), 54, 60, juce::Colours::transparentBlack, 54, 100, true)); g.fillEllipse (14, 20, 80, 80);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a302a), 0, 20, juce::Colour (0xff0b0908), 0, 88, false)); g.fillEllipse (18, 19.5f, 68, 68);
        juce::ColourGradient rim (juce::Colour (0xffffd9a8), 22, 22, juce::Colour (0xff2e1606), 82, 82, false); rim.addColour (0.3, juce::Colour (0xffc9742a)); rim.addColour (0.6, juce::Colour (0xff7a3e12));
        g.setGradientFill (rim); g.fillEllipse (19, 19, 66, 66);
        g.setColour (juce::Colour (0xff1e0e04).withAlpha (0.7f));
        for (int i = 0; i < 48; ++i) { const float t = juce::MathConstants<float>::twoPi * (float) i / 48.0f, sn = std::sin (t), c = std::cos (t); g.drawLine (52 + 30.0f * sn, 52 + 30.0f * c, 52 + 32.8f * sn, 52 + 32.8f * c, 1.5f); }
        g.setColour (juce::Colour (0xff0b0908)); g.fillEllipse (23.5f, 23.5f, 57, 57);
        juce::ColourGradient cap (juce::Colour (0xff8a7a6c), 45, 40, juce::Colour (0xff0b0908), 45, 86, true); cap.addColour (0.35, juce::Colour (0xff4a3e36)); cap.addColour (0.75, juce::Colour (0xff241d19));
        g.setGradientFill (cap); g.fillEllipse (24.5f, 23.5f, 55, 55);
        {
            juce::Graphics::ScopedSaveState s2 (g); juce::Path clip; clip.addEllipse (24.5f, 23.5f, 55, 55); g.reduceClipRegion (clip);
            g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.3f), 0, 22, juce::Colours::transparentWhite, 0, 50, false)); g.fillEllipse (27, 20, 50, 30);
        }
        g.setColour (juce::Colours::white.withAlpha (0.1f)); g.drawEllipse (24.5f, 23.5f, 55, 55, 1);
        juce::Path ptr; ptr.startNewSubPath (52, 45); ptr.lineTo (52, 27); ptr.applyTransform (juce::AffineTransform::rotation (a, 52, 52));
        g.setColour (juce::Colours::black.withAlpha (0.6f)); g.strokePath (ptr, juce::PathStrokeType (7, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (hot); g.strokePath (ptr, juce::PathStrokeType (4.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (juce::Colour (0xffffe3c0).withAlpha (0.8f)); g.strokePath (ptr, juce::PathStrokeType (1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), juce::AffineTransform::translation (-0.9f, 0));
    }
    g.setFont (mono (11.0f, false, 0.06f)); g.setColour (text); g.drawText (QuenchProcessor::settingName (s), 0, 71, getWidth(), 14, juce::Justification::centred);
    g.setColour (value); g.drawText (QuenchProcessor::settingText (s, shown), 0, 86, getWidth(), 14, juce::Justification::centred);
    const auto tb = tagBox(); const auto c = isAuto ? muted : value; g.setColour (c); g.drawRect (tb, 1); g.drawText (isAuto ? "AUTO" : "YOURS", tb, juce::Justification::centred);
}

void Ear::paint (juce::Graphics& g)
{
    const float w = (float) getWidth(), h = (float) getHeight();
    g.fillAll (inset); g.setColour (juce::Colour (0xff34373c)); g.fillRect (0.0f, h * 0.5f, w, 1.0f);
    juce::Path p;
    for (int x = 0; x <= getWidth(); x += 2)
    {
        const double f = 20.0 * std::pow (1000.0, (double) x / w); const float y = juce::jlimit (1.0f, h - 1, yOf ((float) qn::listenCurveDb (f, lo, hz, db, hc)));
        if (x == 0) p.startNewSubPath (0, y); else p.lineTo ((float) x, y);
    }
    g.setColour (value); g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved));
    g.fillEllipse (xOf (lo) - 5, juce::jlimit (5.0f, h - 5, yOf (-3.0f)) - 5, 10, 10); g.fillEllipse (xOf (hz) - 5, yOf (db) - 5, 10, 10);
    const bool cutOn = hc < 19000; g.setColour (cutOn ? value : value.withAlpha (0.45f)); g.fillEllipse (xOf (juce::jmin (hc, 19000.0f)) - 5, yOf (cutOn ? -3.0f : 0.0f) - 5, 10, 10);
    g.setColour (juce::Colours::black); g.drawRect (getLocalBounds(), 1);
}

// ---- the window
QuenchUI::QuenchUI (QuenchProcessor& p) : proc (p), display (p), knob (p), ear (p)
{
    setOpaque (true); setLookAndFeel (&look);
    logo = juce::ImageCache::getFromMemory (BinaryData::quenchlogo_png, BinaryData::quenchlogo_pngSize);
    static const char* jobTips[qn::kJobs] = {
        "LEVEL: evens out a performance. The loud parts come down, medium ratio, soft knee, and it recovers between phrases. For vocals, bass, anything played unevenly.",
        "PUNCH: lets the front of each hit through and squeezes what follows, so drums and plucks hit harder.",
        "TAME: catches only the peaks, fast, and looks 1 ms ahead to do it. For spiky hits and notes that jump out.",
        "UP FRONT: dense and close. It works deep under the loud parts with a low ratio, and the make-up brings the quiet detail up.",
        "GLUE: slow and gentle. Holds a group or a whole mix together without changing its shape." };
    for (int i = 0; i < qn::kJobs; ++i)
    {
        jobs[i] = std::make_unique<Plate> (QuenchProcessor::jobName (i), true); addAndMakeVisible (*jobs[i]);
        jobs[i]->setTooltip (juce::String (jobTips[i]) + " Picking a job hands every setting back to AUTO.");
        jobs[i]->onClick = [this, i] { proc.undo.beginNewTransaction(); proc.pickJob (i); };
    }
    static const char* charNames[qn::kCharacters] = { "CLEAN", "WARM", "GRIT" };
    static const char* charTips[qn::kCharacters] = {
        "CLEAN: transparent. It reacts to peaks and adds no colour.",
        "WARM: smooth and thick. It reacts to the average level, holds deep reduction a little longer, and adds gentle harmonics.",
        "GRIT: fast and aggressive. Quicker attack and release, and a harder edge of harmonics." };
    for (int i = 0; i < qn::kCharacters; ++i)
    {
        chars[i] = std::make_unique<Plate> (charNames[i]); chars[i]->textColour = text; addAndMakeVisible (*chars[i]); chars[i]->setTooltip (charTips[i]);
        chars[i]->onClick = [this, i] { proc.undo.beginNewTransaction(); proc.setParam ("character", (float) i); };
    }
    for (int s = 0; s < qn::kSettings; ++s) { knobs[s] = std::make_unique<SetKnob> (p, s); addAndMakeVisible (*knobs[s]); }
    presetBtn.sunk = true; for (auto* b : { &extIn, &listenBtn, &linkBtn, &more, &beatBtn }) b->textColour = text;
    for (auto* c : std::initializer_list<juce::Component*> { &presetBtn, &save, &ab, &undoBtn, &deltaBtn, &help, &more, &extIn, &listenBtn, &linkBtn, &lockBtn, &safeBtn, &qualityBtn, &beatBtn, &display, &knob, &readout, &ear }) addAndMakeVisible (c);

    presetPrev.onClick = [this] { stepPreset (-1); }; presetNext.onClick = [this] { stepPreset (1); }; addAndMakeVisible (presetPrev); addAndMakeVisible (presetNext);
    presetPrev.setTooltip ("The preset before this one in the list."); presetNext.setTooltip ("The next preset in the list.");
    presetBtn.onClick = [this] { presetMenu(); }; save.onClick = [this] { savePreset(); };
    ab.onClick = [this] { proc.switchAB(); }; undoBtn.onClick = [this] { proc.undo.undo(); };
    deltaBtn.onClick = [this] { proc.delta = proc.delta.load() ? 0 : 1; if (proc.delta.load()) proc.listen = 0; };
    listenBtn.onClick = [this] { proc.listen = proc.listen.load() ? 0 : 1; if (proc.listen.load()) proc.delta = 0; };
    extIn.onClick = [this] { proc.undo.beginNewTransaction(); proc.setParam ("ext", proc.param ("ext") > 0.5f ? 0.0f : 1.0f); };
    linkBtn.onClick = [this] { proc.undo.beginNewTransaction(); proc.setParam ("link", proc.param ("link") > 0.5f ? 0.0f : 1.0f); };
    more.onClick = [this] { setDrawer (! drawer); if (onDrawer) onDrawer(); };
    lockBtn.onClick = [this] { proc.setParam ("lock", proc.param ("lock") > 0.5f ? 0.0f : 1.0f); };
    safeBtn.onClick = [this] { proc.undo.beginNewTransaction(); proc.setParam ("safe", proc.param ("safe") > 0.5f ? 0.0f : 1.0f); };
    qualityBtn.onClick = [this] { proc.setParam ("quality", (float) (((int) proc.param ("quality") + 1) % 4)); };
    beatBtn.onClick = [this]
    {
        juce::PopupMenu m; static const char* names[6] = { "Off: a sound drives it", "Every bar", "Every 1/2", "Every 1/4", "Every 1/8", "Every 1/16" }; const int now = (int) proc.param ("beat");
        for (int i = 0; i < 6; ++i) m.addItem (i + 1, names[i], true, i == now);
        m.setLookAndFeel (&look); m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&beatBtn), [this] (int r) { if (r > 0) { proc.undo.beginNewTransaction(); proc.setParam ("beat", (float) (r - 1)); } });
    };
    lockBtn.setTooltip ("LOCK: QUENCH stops learning. The threshold, attack and release it worked out stay as they are, so a quiet verse and a loud chorus are treated by the same settings. Picking a job unlocks it.");
    safeBtn.setTooltip ("SAFE: a soft ceiling at -0.1 dBFS on the way out, so make-up can never push the track into clipping.");
    qualityBtn.setTooltip ("QUALITY: runs the compressor at 2, 4 or 8 times the sample rate. Fast attacks and the WARM and GRIT colours come out cleaner in the top end. It costs CPU and adds a little delay (31 to 41 samples at 48 kHz, reported to your DAW). Click to step through.");
    beatBtn.setTooltip ("BEAT: the song's beat drives the compressor instead of a sound: the track ducks on every bar, 1/2, 1/4, 1/8 or 1/16 while the song plays, for a pumping effect without routing a kick. AMOUNT sets how deep.");
    help.onClick = [this] { setHelp (! help.on); };

    readout.setFont (cond (38.0f, true, 0.02f)); readout.setJustificationType (juce::Justification::centredLeft); readout.setColour (juce::Label::textColourId, hotText);
    readout.setColour (juce::Label::backgroundWhenEditingColourId, inset); readout.setColour (juce::Label::textWhenEditingColourId, hotText); readout.setColour (juce::Label::outlineWhenEditingColourId, hot);
    readout.setEditable (false, true, false);
    readout.onTextChange = [this] { proc.setParam ("amount", juce::jlimit (0.0f, 100.0f, readout.getText().retainCharacters ("0123456789.").getFloatValue())); };

    presetBtn.setTooltip ("The preset: a job, how far AMOUNT is turned and a character. Everything else is worked out from your track. Click for the list.");
    save.setTooltip ("SAVE: keeps the current settings as a preset of your own, with the values you set by hand. It appears under YOURS in the preset list.");
    ab.setTooltip ("A / B: two sets of settings to compare. Click to switch to the other one.");
    undoBtn.setTooltip ("UNDO: takes back the last change.");
    deltaBtn.setTooltip ("DELTA: hear only what QUENCH is holding back. It is never saved and switches off when you close the window.");
    help.setTooltip ("Help is on: point at anything to see what it does. Click to turn the pop-ups off.");
    more.setTooltip ("MORE: the compressor itself. Threshold, ratio, attack, release, knee, look-ahead, mix and make-up, already set to what QUENCH chose, plus what it listens to.");
    display.setTooltip ("The track over the last four seconds. Dark: the level coming in. Glowing: the level going out. Blue from the top: how much is held back. Drag the dashed line to set the threshold yourself; double-click to hand it back.");
    knob.setTooltip ("AMOUNT: how much compression. The metal glows with the level coming in; it gets hotter, bubbles and throws sparks as more is held back. Drag up or down (Shift for fine), double-click for 50.");
    readout.setTooltip ("AMOUNT. Double-click to type a number.");
    ear.setTooltip ("What QUENCH listens to when it decides. Left dot: a low cut, so bass doesn't drive the compression. Middle dot: a bell, to make it more or less sensitive around one frequency. Right dot: a high cut, so cymbals and hiss don't drive it (double-click to switch it off). This filters only the listening, never the sound.");
    extIn.setTooltip ("EXT IN: listen to the sidechain input instead of the track, so another track decides when this one is held back. Route a track to QUENCH's sidechain in your DAW first.");
    listenBtn.setTooltip ("LISTEN: hear what the detector hears, through the low cut and the bell. Never saved.");
    linkBtn.setTooltip ("LINK (stereo link): on, left and right are held back by the same amount, so the image stays put. Off, each side is treated on its own.");
    static const char* setTips[qn::kSettings] = {
        "THRESH: the level above which the sound is held back.", "RATIO: how firmly. 2 : 1 is gentle, 10 : 1 is close to a limiter.", "ATTACK: how quickly it grabs. Short catches the front of a hit, long lets it through.",
        "RELEASE: how quickly it lets go again.", "KNEE: how gradually it starts around the threshold.", "AHEAD: look-ahead. It starts holding back this long before the sound arrives (0 to 20 ms), and the track is delayed by as much (reported to your DAW).",
        "MIX: blends the untouched sound back in, for parallel compression.", "MAKE-UP: gain after the compressor. On AUTO it makes the result as loud as the untouched sound, without letting the peaks rise more than 3 dB.",
        "RANGE: the most it may ever hold back. Turn it down to keep heavy compression from flattening the loudest moments completely.", "HOLD: how long it waits at full reduction before it starts to let go. Stops the level fluttering between close hits." };
    for (int s = 0; s < qn::kSettings; ++s) knobs[s]->setTooltip (juce::String (setTips[s]) + " AUTO: QUENCH sets it from the track and the job. Drag the knob or click the tag to make it YOURS; it then stays until you click the tag again, double-click the knob or pick a job.");

    { juce::PropertiesFile::Options o; o.applicationName = "Settings"; o.filenameSuffix = ".xml"; o.folderName = "Noise Division/QUENCH"; o.osxLibrarySubFolder = "Application Support"; settings = std::make_unique<juce::PropertiesFile> (o); }
    setHelp (settings->getBoolValue ("help", false));
    drawer = (bool) proc.apvts.state.getProperty ("drawerOpen", false);
    setSize (kW, kH + (drawer ? kDrawer : 0)); tick();
}
QuenchUI::~QuenchUI() { proc.delta = 0; proc.listen = 0; tips = nullptr; setLookAndFeel (nullptr); }

void QuenchUI::setHelp (bool on)
{
    help.set (on); tips = on ? std::make_unique<juce::TooltipWindow> (this, 400) : nullptr; if (tips) tips->setLookAndFeel (&look);
    if (settings) { settings->setValue ("help", on); settings->saveIfNeeded(); }
}
void QuenchUI::setDrawer (bool open)
{
    drawer = open; proc.apvts.state.setProperty ("drawerOpen", open, nullptr); if (! open) proc.listen = 0;
    setSize (kW, kH + (open ? kDrawer : 0)); resized(); repaint();
}

void QuenchUI::resized()
{
    presetBtn.setBounds (207, 7, 252, 30); presetPrev.setBounds (463, 8, 24, 28); presetNext.setBounds (491, 8, 24, 28); save.setBounds (523, 8, 50, 28); ab.setBounds (585, 8, 56, 28); qualityBtn.setBounds (653, 8, 96, 28);
    help.setBounds (956, 8, 28, 28); deltaBtn.setBounds (888, 8, 56, 28); undoBtn.setBounds (826, 8, 50, 28);
    for (int i = 0; i < qn::kJobs; ++i) jobs[i]->setBounds (16 + juce::roundToInt ((float) i * 123.2f), 58, 117, 34);
    display.setBounds (16, 100, 610, 258);
    knob.setBounds (643, 26, 340, 340); readout.setBounds (826, 332, 80, 40);
    for (int i = 0; i < qn::kCharacters; ++i) chars[i]->setBounds (110 + i * 66, 394, 60, 32);
    more.setBounds (918, 394, 66, 32); lockBtn.setBounds (786, 394, 56, 32); safeBtn.setBounds (848, 394, 56, 32);
    static const int order[qn::kSettings] = { qn::Thresh, qn::Ratio, qn::Attack, qn::Release, qn::Knee, qn::Hold, qn::Range, qn::Ahead, qn::Mix, qn::Makeup };
    for (int i = 0; i < qn::kSettings; ++i) knobs[order[i]]->setBounds ((i < 7 ? 12 : 22) + i * 70, kH + 28, 70, 128);
    ear.setBounds (740, kH + 32, 244, 76); extIn.setBounds (740, kH + 118, 56, 28); listenBtn.setBounds (800, kH + 118, 56, 28); linkBtn.setBounds (860, kH + 118, 42, 28); beatBtn.setBounds (906, kH + 118, 78, 28);
    for (auto& k : knobs) k->setVisible (drawer);
    for (auto* c : std::initializer_list<juce::Component*> { &ear, &extIn, &listenBtn, &linkBtn, &beatBtn }) c->setVisible (drawer);
}

// the cast-iron panel and everything on it that never moves
void QuenchUI::paintBackground (juce::Graphics& g, float scale)
{
    const int W = back.getWidth(), Hh = back.getHeight();
    {
        juce::Image::BitmapData bd (back, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < Hh; ++y) for (int x = 0; x < W; ++x)
        {
            const float ux = (float) x / scale, uy = (float) y / scale;
            const float v = 0.55f * hash2 (x, y, 5) + 0.6f * fbm (ux * 0.012f, uy * 0.012f, 9, 3) - 0.12f;
            bd.setPixelColour (x, y, juce::Colour::fromFloatRGBA (juce::jlimit (0.0f, 1.0f, 0.30f * v + 0.035f), juce::jlimit (0.0f, 1.0f, 0.25f * v + 0.03f), juce::jlimit (0.0f, 1.0f, 0.21f * v + 0.027f), 1.0f));
        }
    }
    const float H = (float) getHeight();
    {   // the light of the fire on the panel, and darker corners
        juce::ColourGradient fire (juce::Colour (0xffff7a1a).withAlpha (0.22f), 813, 196, juce::Colour (0x00ff6a00), 813, 526, true); fire.addColour (0.45, juce::Colour (0xffff6a00).withAlpha (0.07f));
        g.setGradientFill (fire); g.fillRect (0.0f, 0.0f, 1000.0f, 440.0f);
        juce::ColourGradient vig (juce::Colours::transparentBlack, 500, H * 0.5f, juce::Colours::black.withAlpha (0.6f), 500, H * 0.5f + 620, true); vig.addColour (0.5, juce::Colours::transparentBlack);
        g.setGradientFill (vig); g.fillRect (0.0f, 0.0f, 1000.0f, H);
    }
    auto seam = [&g] (float y) { g.setColour (juce::Colours::black); g.fillRect (0.0f, y, 1000.0f, 1.0f); g.setColour (juce::Colours::white.withAlpha (0.05f)); g.fillRect (0.0f, y + 1, 1000.0f, 1.0f); };
    seam (43); seam (380);
    {   // the wordmark, with a little of its own heat around it
        g.setColour (juce::Colours::black.withAlpha (0.55f)); g.setOpacity (0.5f); g.drawImage (logo, juce::Rectangle<float> (16, 6, 171, 36)); g.setOpacity (1.0f);
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality); g.drawImage (logo, juce::Rectangle<float> (16, 4, 171, 36));
    }
    {   // the frame the furnace window sits in
        const juce::Rectangle<float> r (16, 100, 610, 258);
        g.setColour (juce::Colours::black.withAlpha (0.55f)); g.fillRect (r.expanded (6).translated (0, 4));
        g.setColour (juce::Colours::black); g.fillRect (r.expanded (5)); g.setColour (juce::Colour (0xff2b2420)); g.fillRect (r.expanded (4));
        g.setColour (juce::Colours::white.withAlpha (0.09f)); g.fillRect (r.getX() - 4, r.getBottom() + 3, r.getWidth() + 8, 1.0f); g.setColour (juce::Colours::black.withAlpha (0.6f)); g.fillRect (r.getX() - 4, r.getY() - 4, r.getWidth() + 8, 1.0f);
    }
    g.setFont (mono (11.0f, false, 0.16f)); g.setColour (muted);
    g.drawText ("AMOUNT", 720, 345, 96, 14, juce::Justification::centredRight);
    g.drawText ("CHARACTER", 16, 403, 90, 14, juce::Justification::centredLeft);
    g.setColour (juce::Colour (0xff6f655c)); g.setFont (mono (9.5f)); g.drawText ("v" JucePlugin_VersionString, 756, 12, 60, 20, juce::Justification::centredRight);
    if (drawer)
    {
        g.setColour (juce::Colours::black.withAlpha (0.25f)); g.fillRect (0, kH, kW, kDrawer); g.setColour (hot); g.fillRect (0, kH, kW, 2);
        g.setColour (juce::Colours::black); g.fillRect (507, kH + 12, 1, kDrawer - 24); g.fillRect (727, kH + 12, 1, kDrawer - 24);
        g.setFont (mono (11.0f, false, 0.16f)); g.setColour (muted);
        g.drawText ("THE COMPRESSOR", 16, kH + 10, 300, 14, juce::Justification::centredLeft); g.drawText ("BLEND", 520, kH + 10, 200, 14, juce::Justification::centredLeft);
        g.drawText ("WHAT IT LISTENS TO", 740, kH + 10, 244, 14, juce::Justification::centredLeft);
    }
}

void QuenchUI::paint (juce::Graphics& g)
{
    const float scale = (float) g.getInternalContext().getPhysicalPixelScaleFactor();
    if (! back.isValid() || std::abs (scale - backScale) > 0.01f || backDrawer != drawer)
    {
        backScale = scale; backDrawer = drawer; back = juce::Image (juce::Image::RGB, juce::roundToInt ((float) getWidth() * scale), juce::roundToInt ((float) getHeight() * scale), true);
        juce::Graphics b (back); b.addTransform (juce::AffineTransform::scale (scale)); paintBackground (b, scale);
    }
    g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality); g.drawImage (back, getLocalBounds().toFloat());
    // what it set: the four values people look for first
    g.setFont (mono (12.0f)); int x = 322; static const char* names[4] = { "RATIO ", "ATTACK ", "RELEASE ", "MAKE-UP " };
    for (int i = 0; i < 4; ++i)
    {
        const int w1 = juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), names[i]), w2 = juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), setText[i]);
        g.setColour (text); g.drawText (names[i], x, 402, w1 + 2, 16, juce::Justification::centredLeft); g.setColour (value); g.drawText (setText[i], x + w1, 402, w2 + 2, 16, juce::Justification::centredLeft);
        x += w1 + juce::jmax (w2, i == 0 ? 50 : i == 3 ? 58 : 44) + 12;
    }
}

void QuenchUI::tick()
{
    const int job = (int) proc.param ("job"), ch = (int) proc.param ("character");
    for (int i = 0; i < qn::kJobs; ++i) jobs[i]->set (i == job);
    for (int i = 0; i < qn::kCharacters; ++i) chars[i]->set (i == ch);
    presetBtn.setLabel (proc.presetName()); ab.setLabel (proc.abSlot() == 0 ? "A / b" : "a / B");
    deltaBtn.set (proc.delta.load() != 0); listenBtn.set (proc.listen.load() != 0); extIn.set (proc.param ("ext") > 0.5f); linkBtn.set (proc.param ("link") > 0.5f); more.set (drawer);
    lockBtn.set (proc.param ("lock") > 0.5f); safeBtn.set (proc.param ("safe") > 0.5f);
    { const int q = (int) proc.param ("quality"), b = (int) proc.param ("beat"); static const char* bn[6] = { "BEAT OFF", "BEAT 1 BAR", "BEAT 1/2", "BEAT 1/4", "BEAT 1/8", "BEAT 1/16" };
      qualityBtn.setLabel ("QUALITY " + juce::String (1 << q) + "x"); qualityBtn.set (q > 0); beatBtn.setLabel (bn[juce::jlimit (0, 5, b)]); beatBtn.set (b > 0); }
    display.tick(); knob.tick();
    if (! readout.isBeingEdited()) readout.setText (juce::String (juce::roundToInt (proc.param ("amount"))), juce::dontSendNotification);
    static const int which[4] = { qn::Ratio, qn::Attack, qn::Release, qn::Makeup }; bool changed = false;
    for (int i = 0; i < 4; ++i) { const auto t = QuenchProcessor::settingText (which[i], proc.inUse (which[i])); if (t != setText[i]) { setText[i] = t; changed = true; } }
    if (changed) repaint (316, 396, 466, 30);
    if (drawer) { for (auto& k : knobs) k->tick(); ear.tick(); }
    // changes made in one go count as one step for UNDO
    if (juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown()) quiet = 0; else if (++quiet == 12) proc.undo.beginNewTransaction();
}

// the presets in the list's order (the factory ones, then yours), one step forwards or back, around the ends
void QuenchUI::stepPreset (int by)
{
    juce::StringArray all; for (auto& f : qn::factory()) all.add (f.name);
    const int nf = all.size(); all.addArray (proc.userPresets()); if (all.isEmpty()) return;
    const int at = all.indexOf (proc.presetName()), to = at < 0 ? (by > 0 ? 0 : all.size() - 1) : (at + by + all.size()) % all.size();
    if (to < nf) proc.loadPreset (to); else proc.loadUser (all[to]);
}
void QuenchUI::presetMenu()
{
    juce::PopupMenu m; juce::String cat; int i = 0; const auto now = proc.presetName();
    for (auto& f : qn::factory()) { if (cat != f.cat) { cat = f.cat; m.addSectionHeader (cat); } m.addItem (i + 1, f.name, true, now == f.name); ++i; }
    const auto mine = proc.userPresets();
    if (! mine.isEmpty()) { m.addSectionHeader ("YOURS"); for (int k = 0; k < mine.size(); ++k) m.addItem (1000 + k, mine[k], true, now == mine[k]); }
    m.setLookAndFeel (&look);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetBtn).withMinimumWidth (300), [this, mine] (int r)
    {
        if (r >= 1000) proc.loadUser (mine[r - 1000]); else if (r > 0) proc.loadPreset (r - 1);
    });
}
void QuenchUI::savePreset()
{
    auto* w = new juce::AlertWindow ("Save preset", "A name for these settings:", juce::MessageBoxIconType::NoIcon, this);
    w->setLookAndFeel (&look); w->addTextEditor ("name", proc.presetName()); w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey)); w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<QuenchUI> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int r) { if (r == 1 && safe != nullptr) safe->proc.saveUser (w->getTextEditorContents ("name")); }), true);
}

// ---- the window: the UI keeps its design size and is drawn scaled (60 to 200 %); the drawer makes it taller
QuenchEditor::QuenchEditor (QuenchProcessor& p) : AudioProcessorEditor (&p), proc (p), ui (p)
{
    addAndMakeVisible (ui);
    ui.onDrawer = [this] { fit ((double) getWidth() / QuenchUI::kW); };
    setResizable (true, true);
    fit (juce::jlimit (kMin, kMax, (double) p.apvts.state.getProperty ("uiScale", 1.0)));
    ready = true; startTimerHz (30);
}
void QuenchEditor::fit (double scale)
{
    const int w = QuenchUI::kW, h = ui.getHeight();
    getConstrainer()->setFixedAspectRatio ((double) w / h);
    setResizeLimits (juce::roundToInt (w * kMin), juce::roundToInt (h * kMin), juce::roundToInt (w * kMax), juce::roundToInt (h * kMax));
    setSize (juce::roundToInt (w * scale), juce::roundToInt (h * scale));
}
void QuenchEditor::resized()
{
    const float scale = (float) getWidth() / (float) QuenchUI::kW;
    ui.setTransform (juce::AffineTransform::scale (scale)); ui.setTopLeftPosition (0, 0);
    if (ready) proc.apvts.state.setProperty ("uiScale", scale, nullptr);
}
