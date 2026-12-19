// TARNISH UI: the knob is a coin. It starts polished; each of the eight stages owns a sector, and tarnish creeps in from the rim
// of that sector as the stage works harder, so the clean metal left in the middle is a picture of the sound. The medium sets the metal.
#pragma once
#include "PluginProcessor.h"
#include <BinaryData.h>

namespace sui
{
const juce::Colour bg (0xff060607), line (0xff1c1c20), box (0xff0e0e11), boxLine (0xff26262c), text (0xffe9ecf2), dim (0xffa9aab4);
struct Theme { juce::uint32 hi, metal, lo, tarIn, tarOut, accent, cool; };
// cassette: copper. reel: gold. vinyl: silver, violet tarnish. VHS: steel blue. sampler: brass, verdigris. phone: grey.
constexpr Theme kThemes[tar::kMedia] = {
    { 0xfffff3e2, 0xffe2a468, 0xff7a4a22, 0xff5a3a22, 0xff1c110a, 0xfff0a860, 0xff5fb8a0 },
    { 0xfffff6df, 0xffd9b86a, 0xff6e5320, 0xff57431c, 0xff191308, 0xffecc470, 0xff5fb8a0 },
    { 0xffffffff, 0xffc9ccd6, 0xff5c5f6c, 0xff3a3148, 0xff0b0a10, 0xffd8dbe6, 0xff9a8cf0 },
    { 0xfff2f7ff, 0xffa9bbd6, 0xff3e4f6c, 0xff2c3d5c, 0xff0a0f18, 0xffb9cdf0, 0xffe07a9a },
    { 0xfffffbe0, 0xffd6c66e, 0xff6a5f24, 0xff2f7a66, 0xff0a1a16, 0xffe6d67a, 0xff5fd0b0 },
    { 0xfff6f6f6, 0xffb9b9bf, 0xff4a4a52, 0xff404048, 0xff0c0c0e, 0xffd0d0d8, 0xff7ab0e8 } };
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

// a flat button: text, optional "on" state (accent outline)
struct Pill : juce::Component, juce::SettableTooltipClient
{
    juce::String label; bool on = false, arrow = false, open = false, flat = false; int glyph = 0;        // glyph: 1 = <, 2 = >
    std::function<void()> onClick; juce::Colour accent { 0xfff0a860 };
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


// the coin: the big knob. The metal, the tarnish texture and the grain are drawn once into images (per medium and window scale);
// a frame only cuts the tarnish to its present shape and lays it on. Nothing is redrawn while nothing changes.
struct Coin : juce::Component, juce::TooltipClient
{
    TarnishProcessor& proc; juce::ParameterAttachment att; juce::RangedAudioParameter& prm;
    float amount = 0.35f, act[tar::kStages] = {}, speed = 0, drop = 0, dragStart = 0, cacheScale = 0; bool dragging = false; juce::uint64 lastSig = 0;
    int medium = 0, take = 0, cacheMedium = -1, cacheTake = -1, frame = 0, grainStep = 0; float cacheAmount = -1;
    juce::Image under, disc, tarn, grain, streak, halo; juce::GlyphArrangement labels[tar::kStages]; float wobble[360] = {};
    static constexpr float cx = 260, cy = 206, RC = 120, RR = 138;
    Coin (TarnishProcessor& p) : proc (p), att (*p.apvts.getParameter ("amount"), [this] (float v) { amount = v / 100.0f; repaint(); }), prm (*p.apvts.getParameter ("amount"))
    {
        setOpaque (true); att.sendInitialUpdate();
        for (int k = 0; k < tar::kStages; ++k)
        {
            const auto l = pt ((float) k * 45 + 22.5f, 168); const auto f = font (11.0f); const juce::String name = TarnishProcessor::stageName (k);
            const float w = juce::GlyphArrangement::getStringWidth (f, name);
            labels[k].addLineOfText (f, name, l.x - w / 2, l.y + 4.0f);
        }
    }
    const Theme& th() const { return kThemes[juce::jlimit (0, (int) tar::kMedia - 1, medium)]; }
    float radius (juce::Point<float> p) const { return p.getDistanceFrom ({ cx, cy }); }
    bool hitTest (int x, int y) override { return radius ({ (float) x, (float) y }) <= 190.0f; }
    juce::String getTooltip() override
    {
        const auto p = getMouseXYRelative().toFloat();
        if (radius (p) <= RC + 2) return "TARNISH: how far the sound has aged. Drag up or down (Shift = fine), or use the wheel. Double-click = default. At 0 the sound is untouched. The tarnish on the coin shows which stages are working, and how hard.";
        float deg = juce::radiansToDegrees (std::atan2 (p.x - cx, cy - p.y)); if (deg < 0) deg += 360;
        static const char* tips[tar::kStages] = {
            "DRIVE: the medium's saturation. Highs saturate first, as on tape; loud passages are squeezed and thickened. It follows the track's level, so it works the same on a quiet or a loud track.",
            "DRIFT: the transport is never quite steady. Slow wow and fast flutter bend the pitch, and the two channels move a little against each other. The hiss wobbles with the music, because it is on the same tape.",
            "BAND: what the medium can carry. The top rolls off, the deep bass goes, tape adds its bump in the lows, a record narrows the bass to the middle, a phone keeps only the middle.",
            "CRUSH: the sound of an early converter: a low sample rate that folds the highs back down as grit, and few steps for the level. A phone uses the telephone's own 8-bit companding.",
            "WEAR: dropouts (the level dips and the sound dulls for a moment, sometimes on one side only), a level that wanders, channels that drift apart.",
            "NOISE: hiss, crackle, rumble, hum. It is generated, not a loop, so it never repeats; tape hiss rises under loud passages, and a record's rumble thumps once per turn. Choose another kind under ADVANCED.",
            "ECHO: a delay inside the medium: every repeat is recorded and played back again, so each one comes back duller, wobblier and more worn. Set the time under ADVANCED.",
            "ROOM: the sound played in a real room before it reaches the medium. The rooms come from AZIMOTH. Choose one under ADVANCED." };
        return tips[juce::jlimit (0, 7, (int) (deg / 45))];
    }
    void mouseDown (const juce::MouseEvent& e) override { if (radius (e.position) > RC + 2) return; dragging = true; dragStart = amount * 100; att.beginGesture(); }
    void mouseDrag (const juce::MouseEvent& e) override { if (dragging) att.setValueAsPartOfGesture (juce::jlimit (0.0f, 100.0f, dragStart - (float) e.getDistanceFromDragStartY() * (e.mods.isShiftDown() ? 0.08f : 0.45f))); }
    void mouseUp (const juce::MouseEvent&) override { if (dragging) att.endGesture(); dragging = false; }
    void mouseDoubleClick (const juce::MouseEvent& e) override { if (radius (e.position) <= RC + 2) att.setValueAsCompleteGesture (prm.convertFrom0to1 (prm.getDefaultValue())); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override { att.setValueAsCompleteGesture (juce::jlimit (0.0f, 100.0f, amount * 100 + (w.deltaY > 0 ? 1.0f : -1.0f) * (std::abs (w.deltaY) > 0.2f ? 4.0f : 1.0f))); }
    void tick()
    {
        auto& m = proc.meters(); ++frame;
        for (int s = 0; s < tar::kStages; ++s) { const float v = m.act[s].load(); act[s] += (v > act[s] ? 0.5f : 0.22f) * (v - act[s]); if (act[s] < 0.004f) act[s] = 0; }
        const float sp = juce::jlimit (-1.0f, 1.0f, m.speed.load() * 2.5f); speed += 0.5f * (sp - speed); const float dr = m.drop.load(); drop += (dr > drop ? 0.8f : 0.3f) * (dr - drop);
        if (act[tar::Noise] > 0.03f && frame % 3 == 0) ++grainStep;                       // the grain shimmers, at 10 frames a second
        // redraw only when what is on screen would change
        juce::uint64 sig = (juce::uint64) juce::roundToInt (amount * 1000) | ((juce::uint64) (grainStep & 255) << 12) | ((juce::uint64) juce::roundToInt ((speed + 1) * 20) << 20) | ((juce::uint64) juce::roundToInt (drop * 12) << 28) | ((juce::uint64) (medium * 1000 + take) << 34);
        for (int s = 0; s < tar::kStages; ++s) sig = sig * 131 + (juce::uint64) juce::roundToInt (act[s] * 90);
        if (sig != lastSig) { lastSig = sig; repaint (70, 16, 380, 380); }
    }
    static juce::Point<float> pt (float deg, float r) { const float k = juce::degreesToRadians (deg); return { cx + r * std::sin (k), cy - r * std::cos (k) }; }
    static float hashf (int a, int b) { return (float) tar::hashU ((juce::uint64) a, b); }
    static float vn (int stream, float x, float y)
    {   // smooth 2-D noise, 0 to 1
        const int xi = (int) std::floor (x), yi = (int) std::floor (y); float fx = x - (float) xi, fy = y - (float) yi; fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
        auto h = [stream] (int a, int b) { return hashf (stream, a * 7919 + b * 104729); };
        const float a = h (xi, yi), b = h (xi + 1, yi), c = h (xi, yi + 1), d = h (xi + 1, yi + 1); return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
    }
    void build (float scale)
    {
        cacheScale = scale; cacheMedium = medium; cacheTake = take; const auto& t = th();
        const juce::Colour hi (t.hi), metal (t.metal), lo (t.lo), tarIn (t.tarIn), tarOut (t.tarOut), accent (t.accent), cool (t.cool);
        const int D = juce::roundToInt (248 * scale);
        {   // the edge of the tarnish is never a clean arc: one fixed wobble per take
            float mx = 0.001f;
            for (int i = 0; i < 360; ++i) { float v = 0; for (int j = 3; j <= 41; ++j) v += std::sin (juce::degreesToRadians ((float) (i * j)) + 6.283f * hashf (900 + take * 31 + medium, j)) / (j < 20 ? std::sqrt ((float) j) : (float) j * 0.35f); wobble[i] = v; mx = std::max (mx, std::abs (v)); }
            for (auto& v : wobble) v /= mx;
        }
        disc = juce::Image (juce::Image::ARGB, D, D, true);
        {
            juce::Graphics g (disc); g.addTransform (juce::AffineTransform::translation (-(cx - 124), -(cy - 124)).scaled (scale));
            juce::ColourGradient gr (hi, cx - 34, cy - 48, lo, cx + 96, cy + 110, true); gr.addColour (0.45, metal);
            g.setGradientFill (gr); g.fillEllipse (cx - RC, cy - RC, 2 * RC, 2 * RC);
            for (float r : { 104.0f, 44.0f }) { g.setColour (juce::Colours::white.withAlpha (0.16f)); g.drawEllipse (cx - r, cy - r, 2 * r, 2 * r, 1); g.setColour (juce::Colours::black.withAlpha (0.25f)); g.drawEllipse (cx - r + 3, cy - r + 3, 2 * r - 6, 2 * r - 6, 1); }
        }
        // the tarnish, as it would look with the whole coin covered: mottled, darker at the rim, with patches of the medium's oxide colour
        tarn = juce::Image (juce::Image::ARGB, D, D, true);
        {
            juce::Image::BitmapData bd (tarn, juce::Image::BitmapData::writeOnly); const float c0 = (float) D / 2, k = 1.0f / scale;
            for (int y = 0; y < D; ++y) for (int x = 0; x < D; ++x)
            {
                const float dx = ((float) x - c0) * k, dy = ((float) y - c0) * k, r = std::sqrt (dx * dx + dy * dy); if (r > RC + 1.5f) { bd.setPixelColour (x, y, juce::Colours::transparentBlack); continue; }
                const float n1 = vn (11 + medium, dx * 0.035f + 40, dy * 0.035f + 40), n2 = vn (23 + medium, dx * 0.11f + 90, dy * 0.11f + 90), n3 = vn (37 + take, dx * 0.02f + 20, dy * 0.02f + 20);
                const float rim = juce::jlimit (0.0f, 1.0f, r / RC), shade = juce::jlimit (0.0f, 1.0f, 0.25f + 0.55f * rim * rim + 0.3f * (n1 - 0.5f) + 0.18f * (n2 - 0.5f));
                auto col = tarIn.interpolatedWith (tarOut, shade);
                const float ox = juce::jlimit (0.0f, 1.0f, (n3 - 0.56f) * 5.0f) * (0.35f + 0.4f * n2); col = col.interpolatedWith (cool.withMultipliedBrightness (0.55f), ox);
                bd.setPixelColour (x, y, col.withAlpha (juce::jlimit (0.0f, 1.0f, (0.86f + 0.14f * n2) * juce::jlimit (0.0f, 1.0f, RC + 1.5f - r))));
            }
        }
        grain = juce::Image (juce::Image::ARGB, D, D, true);
        {
            juce::Image::BitmapData bd (grain, juce::Image::BitmapData::writeOnly); juce::Random rnd (99);
            for (int y = 0; y < D; ++y) for (int x = 0; x < D; ++x) { const float v = rnd.nextFloat(); bd.setPixelColour (x, y, v > 0.72f ? juce::Colours::white.withAlpha ((v - 0.72f) * 2.2f) : (v < 0.2f ? juce::Colours::black.withAlpha ((0.2f - v) * 2.0f) : juce::Colours::transparentBlack)); }
        }
                {   // the reflection: a soft band of light across the coin (kept inside the rim, so it can sway)
            streak = juce::Image (juce::Image::ARGB, D, D, true); juce::Graphics g (streak); g.addTransform (juce::AffineTransform::scale ((float) D / 248.0f));
            juce::ColourGradient s (juce::Colours::white.withAlpha (0.0f), 40, 40, juce::Colours::white.withAlpha (0.0f), 215, 215, false); s.addColour (0.42, juce::Colours::white.withAlpha (0.62f)); s.addColour (0.55, juce::Colours::white.withAlpha (0.10f)); s.addColour (0.3, juce::Colours::white.withAlpha (0.0f));
            g.setGradientFill (s); g.fillEllipse (24, 24, 200, 200);
            halo = juce::Image (juce::Image::ARGB, 196, 196, true); juce::Graphics h (halo);
            juce::ColourGradient hg (accent.withAlpha (0.0f), 98, 98, accent.withAlpha (0.0f), 196, 98, true); hg.addColour (0.58, accent.withAlpha (0.36f)); h.setGradientFill (hg); h.fillEllipse (0, 0, 196, 196);
        }
        cacheAmount = -1;
    }
    // everything under the tarnish that only changes with the knob: background, glow, ring, labels, the bare coin. One opaque picture.
    void buildUnder (float scale)
    {
        cacheAmount = amount; const float a = amount;
        under = juce::Image (juce::Image::RGB, juce::roundToInt (380 * scale), juce::roundToInt (380 * scale), false);
        juce::Graphics g (under); g.addTransform (juce::AffineTransform::translation (-(cx - 190), -(cy - 190)).scaled (scale)); g.fillAll (bg);
        if (a > 0.01f) { g.setOpacity (juce::jlimit (0.0f, 1.0f, 0.15f + 0.75f * a)); g.drawImage (halo, juce::Rectangle<float> (cx - 190, cy - 190, 380, 380)); g.setOpacity (1.0f); }
        for (int k = 0; k < tar::kStages; ++k)
        {
            juce::Path track; track.addCentredArc (cx, cy, RR, RR, 0, juce::degreesToRadians ((float) k * 45 + 3), juce::degreesToRadians ((float) k * 45 + 42), true);
            g.setColour (juce::Colour (0xff1f1f25)); g.strokePath (track, juce::PathStrokeType (5));
            g.setColour (dim); labels[k].draw (g);
        }
        g.setColour (juce::Colours::black.withAlpha (0.6f)); g.fillEllipse (cx - 122, cy - 118, 244, 244);            // the coin's shadow
        g.setOpacity (1.0f); g.drawImage (disc, juce::Rectangle<float> (cx - 124, cy - 124, 248, 248));
    }
    // the inner edge of the tarnish, as a radius for each of 360 degrees (RC = clean to the rim)
    float edge (int deg) const
    {
        const float pos = (float) deg / 45.0f - 0.5f; const int k0 = (int) std::floor (pos); float f = pos - (float) k0; f = juce::jlimit (0.0f, 1.0f, (f - 0.22f) / 0.56f); f = f * f * (3 - 2 * f);
        auto rs = [this] (int k) { const float a = act[((k % 8) + 8) % 8]; return a < 0.02f ? RC + 3.0f : RC - 4.0f - 108.0f * std::pow (a, 0.8f); };
        const float r = rs (k0) + (rs (k0 + 1) - rs (k0)) * f, in = RC - r;
        return in <= 0 ? r : std::max (5.0f, r - wobble[((deg % 360) + 360) % 360] * std::min (1.0f, in / 10.0f) * (5.0f + in * 0.2f));
    }
    void paint (juce::Graphics& g) override
    {
        const float scale = (float) g.getInternalContext().getPhysicalPixelScaleFactor();
        if (std::abs (scale - cacheScale) > 0.01f || ! under.isValid() || cacheMedium != medium || cacheTake != take) build (scale);
        if (std::abs (amount - cacheAmount) > 0.003f) buildUnder (scale);
        const auto& t = th(); const juce::Colour accent (t.accent), cool (t.cool); const float a = amount;
        g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
        g.fillAll (bg); g.drawImage (under, juce::Rectangle<float> (cx - 190, cy - 190, 380, 380));
        float sum = 0; for (float v : act) sum += v; const float avg = sum / 8.0f;
        for (int k = 0; k < tar::kStages; ++k)
        {   // the thin ring: the same levels as plain meters
            const float x = juce::jlimit (0.0f, 1.0f, act[k]), d0 = juce::degreesToRadians ((float) k * 45 + 3), d1 = juce::degreesToRadians ((float) k * 45 + 42);
            if (x > 0.02f) { juce::Path on; on.addCentredArc (cx, cy, RR, RR, 0, d0, d0 + (d1 - d0) * x, true); g.setColour (accent.withAlpha (0.5f + 0.5f * x)); g.strokePath (on, juce::PathStrokeType (5)); }
            if (x > 0.15f) { g.setColour (juce::Colours::white); labels[k].draw (g); }
        }
        const juce::Rectangle<float> box (cx - 124, cy - 124, 248, 248);
        juce::Path coin; coin.addEllipse (cx - RC, cy - RC, 2 * RC, 2 * RC);
        {   // the reflection sways with the transport, and dims as the coin tarnishes
            const float o = juce::jlimit (0.0f, 1.0f, 0.95f * (1 - 0.8f * avg) * (1 - 0.45f * a));
            if (o > 0.02f) { g.setOpacity (o); g.drawImage (streak, box.translated (std::round (speed * 14.0f * act[tar::Drift] * scale) / scale, 0)); }
        }
        bool any = false; for (float v : act) any = any || v >= 0.02f;
        if (any)
        {
            juce::Path inner; for (int d = 0; d < 360; d += 2) { const auto p = pt ((float) d, edge (d)); if (d == 0) inner.startNewSubPath (p); else inner.lineTo (p); } inner.closeSubPath();
            juce::Path region; region.addEllipse (cx - RC - 1, cy - RC - 1, 2 * RC + 2, 2 * RC + 2); region.addPath (inner); region.setUsingNonZeroWinding (false);
            { juce::Graphics::ScopedSaveState ss (g); g.reduceClipRegion (region); g.setOpacity (1.0f); g.drawImage (tarn, box); }
            juce::Graphics::ScopedSaveState ss (g); g.reduceClipRegion (coin);
            g.setColour (juce::Colours::black.withAlpha (0.35f)); g.strokePath (inner, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved));      // a soft shadow under the oxide's edge
            g.setColour (cool.withAlpha (0.75f)); g.strokePath (inner, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved));                       // the bright front where the oxide is still growing
            if (act[tar::Noise] > 0.03f)
            {   // grain over everything, for the noise
                g.setOpacity (juce::jlimit (0.0f, 0.42f, act[tar::Noise] * 0.45f));
                const int o = grainStep % 4; g.drawImage (grain, box.translated ((float) ((o * 37) % 9 - 4), (float) ((o * 53) % 9 - 4)));
            }
            if (act[tar::Wear] > 0.03f)
                for (int i = 0; i < 9; ++i)
                {   // scratches; they flash when a dropout passes
                    const float r1 = hashf (500 + take, i), r2 = hashf (600 + take, i), x = cx - 100 + 200 * r1, y = cy - 96 + 190 * r2, len = 20 + 50 * r2, ang = -0.5f + r1;
                    g.setColour (juce::Colours::white.withAlpha (juce::jlimit (0.0f, 0.8f, act[tar::Wear] * (0.15f + 0.3f * r2) + (i % 3 == 0 ? drop * 0.5f : 0.0f))));
                    g.drawLine (x, y, x + len * std::cos (ang), y + len * std::sin (ang), 0.8f);
                }
        }
        g.setOpacity (1.0f);
        g.setColour (juce::Colours::black.withAlpha (0.55f)); g.drawEllipse (cx - RC, cy - RC, 2 * RC, 2 * RC, 2); g.setColour (juce::Colours::white.withAlpha (0.22f)); g.drawEllipse (cx - 117, cy - 117, 234, 234, 1);
        const juce::Line<float> ptr (pt (-135 + 270 * a, 106), pt (-135 + 270 * a, 117));
        g.setColour (juce::Colours::black); g.drawLine (ptr, 6); g.setColour (juce::Colours::white); g.drawLine (ptr, 3);
    }
};

// a trim in the drawer: drag sideways, double-click = 0, double-click the number to type
struct Trim : juce::Component, juce::SettableTooltipClient
{
    juce::String name; juce::ParameterAttachment att; float value = 0, start = 0; juce::Label num; juce::Colour accent { 0xfff0a860 };
    Trim (TarnishProcessor& p, int stage) : name (TarnishProcessor::stageName (stage)), att (*p.apvts.getParameter (TarnishProcessor::trimId (stage)), [this] (float v) { value = v; num.setText ((v > 0 ? "+" : "") + juce::String (juce::roundToInt (v)), juce::dontSendNotification); repaint(); })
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
    float in = 0, out = 0; int shownIn = -1, shownOut = -1; juce::Colour accent { 0xfff0a860 }, cool { 0xff5fb8a0 };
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

// tooltips (the "?" help) and menus in the plugin's own look
struct Look : juce::LookAndFeel_V4
{
    juce::Colour accent { 0xfff0a860 };
    void setAccent (juce::Colour c) { accent = c; setColour (juce::PopupMenu::headerTextColourId, c); }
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

class TarnishUI : public juce::Component
{
public:
    explicit TarnishUI (TarnishProcessor&);
    ~TarnishUI() override;
    void setListen (bool on);
    void paint (juce::Graphics&) override;
    void resized() override;
    void tick();
    void setDrawer (bool open);
    bool drawerOpen() const { return drawer; }
    juce::Component& coinComponent() { return coin; }
    void setHelp (bool on);
    void demoTip (juce::Point<int> at, juce::Component& over) { if (tips) if (auto* c = dynamic_cast<juce::TooltipClient*> (&over)) tips->displayTip (localPointToGlobal (at), c->getTooltip()); }
    juce::Component& takeButton() { return takeBtn; }
    std::function<void()> onDrawer;
    static constexpr int kW = 520, kH = 680, kDrawer = 160;
private:
    void presetMenu(); void choiceMenu (const char* id, sui::Choice&); void refreshTexts(); void applyTheme (int medium);
    void paintBackground (juce::Graphics&);
    TarnishProcessor& proc; juce::Image back; float backScale = 0; bool backDrawer = false; int backMedium = -1; juce::Path wordmark;
    sui::Look look; std::unique_ptr<juce::TooltipWindow> tips; std::unique_ptr<juce::PropertiesFile> settings; sui::Pill help { "?" }, hearOff { "OFF" }, hearOn { "ON" };
    sui::Coin coin; sui::Pill prev, next, presetBtn, ab { "A | B" }, takeBtn { "NEW TAKE" }, match { "LEVEL MATCH" }, adv { "ADVANCED" };
    std::unique_ptr<sui::Pill> media[tar::kMedia];
    sui::Meters meters; juce::Label readout;
    std::unique_ptr<sui::Trim> trims[tar::kStages]; sui::Choice noise { "NOISE" }, drift { "DRIFT" }, echo { "ECHO" }, room { "ROOM" };
    juce::ParameterAttachment matchAtt; bool drawer = false; int shownPreset = -1, shownMedium = -1, shownTake = -1;
};

class TarnishEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit TarnishEditor (TarnishProcessor&);
    void resized() override;
    void refresh() { ui.tick(); }                           // (the screenshot tool calls this)
    TarnishUI& content() { return ui; }
private:
    void timerCallback() override { ui.tick(); }
    void fit (double scale);
    TarnishProcessor& proc; TarnishUI ui; bool ready = false;
    static constexpr double kMin = 0.6, kMax = 2.0;
};
