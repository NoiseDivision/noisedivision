#include "PluginEditor.h"
using namespace tui;

// ---- shared drawing
void tui::setTheme (bool dark)
{
    darkTheme = dark;
    if (dark) { paper = juce::Colour (0xff0d0d0d); text = juce::Colour (0xfff4f1ea); muted = juce::Colour (0xff9a968e); soft = juce::Colour (0xffcfcabf); hair = juce::Colour (0xff2c2b28); brass = juce::Colour (0xffffd23f); brassText = juce::Colour (0xffffe27a); inset = juce::Colour (0xff050505); }
    else      { paper = juce::Colour (0xfff4f1ea); text = juce::Colour (0xff111111); muted = juce::Colour (0xff6b675f); soft = juce::Colour (0xff3a3834); hair = juce::Colour (0xffd6d1c5); brass = juce::Colour (0xfff0b400); brassText = juce::Colour (0xff8f6500); inset = juce::Colour (0xff111111); }
}
// a rectangle with its top-left and bottom-right corners cut off, like the letters of the logo
juce::Path tui::cut (juce::Rectangle<float> r, float c)
{
    juce::Path p; p.startNewSubPath (r.getX() + c, r.getY()); p.lineTo (r.getRight(), r.getY()); p.lineTo (r.getRight(), r.getBottom() - c);
    p.lineTo (r.getRight() - c, r.getBottom()); p.lineTo (r.getX(), r.getBottom()); p.lineTo (r.getX(), r.getY() + c); p.closeSubPath(); return p;
}
// the light/dark switch: a pill with a disc that sits on the sun side or the moon side
void ThemeSwitch::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().withSizeKeepingCentre (52.0f, 24.0f); const float rad = 12.0f;
    g.setColour (text.withAlpha (over ? 0.12f : 0.06f)); g.fillRoundedRectangle (r, rad); g.setColour (text.withAlpha (over ? 0.6f : 0.3f)); g.drawRoundedRectangle (r, rad, 1.0f);
    const float cy = r.getCentreY(), sunX = r.getX() + rad, moonX = r.getRight() - rad;
    auto sun = [&] (float x, juce::Colour c)
    {
        g.setColour (c); g.fillEllipse (x - 3.2f, cy - 3.2f, 6.4f, 6.4f);
        for (int i = 0; i < 8; ++i) { const float a = juce::MathConstants<float>::twoPi * (float) i / 8.0f, cs = std::cos (a), sn = std::sin (a); g.drawLine (x + cs * 5.0f, cy + sn * 5.0f, x + cs * 7.2f, cy + sn * 7.2f, 1.3f); }
    };
    auto moon = [&] (float x, juce::Colour c)
    {
        juce::Path m; m.addEllipse (x - 5.5f, cy - 5.5f, 11.0f, 11.0f); juce::Path bite; bite.addEllipse (x - 1.6f, cy - 7.6f, 10.0f, 10.0f); bite.setUsingNonZeroWinding (false); bite.addRectangle (x - 20, cy - 20, 40, 40);
        juce::Graphics::ScopedSaveState ss (g); g.reduceClipRegion (bite); g.setColour (c); g.fillPath (m);
    };
    g.setColour (text); g.fillEllipse ((darkTheme ? moonX : sunX) - 9.5f, cy - 9.5f, 19.0f, 19.0f);                 // the disc
    sun (sunX, darkTheme ? text.withAlpha (0.45f) : paper); moon (moonX, darkTheme ? paper : text.withAlpha (0.45f));
}

void Plate::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().withTrimmedBottom (3).reduced (0.5f); const auto p = cut (r, 7.0f);
    if (on) { g.setColour (text); g.fillPath (p); }
    else
    {
        g.setColour (text.withAlpha (down ? 0.16f : over ? 0.10f : 0.045f)); g.fillPath (p);
        g.setColour (text.withAlpha (over ? 0.6f : 0.3f)); g.strokePath (p, juce::PathStrokeType (1.0f));
    }
    if (keepAccent) { g.setColour (accent); g.fillRect (r.getX() + 1, r.getBottom() - 4, r.getWidth() - 9, 3.0f); }      // (the two line buttons carry their line's colour)
    g.setFont (cond (15.5f, 0.09f)); g.setColour (on ? paper : quiet ? muted : text); g.drawText (label, r.toNearestInt(), juce::Justification::centred);
}

void Screen::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (1, 3); const auto p = cut (r, 7.0f);
    g.setColour (inset); g.fillPath (p); if (darkTheme) { g.setColour (hair); g.strokePath (p, juce::PathStrokeType (1.0f)); }
    g.setFont (mono (11.5f)); g.setColour (scrText); g.drawFittedText (label, r.withTrimmedLeft (14).withTrimmedRight (30).toNearestInt(), juce::Justification::centredLeft, 1, 0.75f);       /* a long name is squeezed, and never runs under the arrow */
    juce::Path tri; tri.addTriangle (r.getRight() - 22, r.getCentreY() - 2.5f, r.getRight() - 14, r.getCentreY() - 2.5f, r.getRight() - 18, r.getCentreY() + 3); g.setColour (brass); g.fillPath (tri);
}

void Knob::paint (juce::Graphics& g)
{
    const float size = isBig ? 84.0f : 68.0f, cx = (float) getWidth() * 0.5f;
    {
        juce::Graphics::ScopedSaveState ss (g); g.addTransform (juce::AffineTransform::scale (size / 104.0f).translated (cx - size * 0.5f, 2.0f));
        const float a0 = juce::degreesToRadians (-135.0f), a1 = juce::degreesToRadians (135.0f), a = a0 + (a1 - a0) * juce::jlimit (0.0f, 1.0f, shown);
        juce::Path track; track.addCentredArc (52, 52, 42, 42, 0, a0, a1, true); g.setColour (text.withAlpha (0.14f)); g.strokePath (track, juce::PathStrokeType (5));
        if (shown > 0.003f) { juce::Path val; val.addCentredArc (52, 52, 42, 42, 0, a0, a, true); g.setColour (brass); g.strokePath (val, juce::PathStrokeType (5)); }
        g.setColour (text); g.fillEllipse (20, 20, 64, 64);
        juce::Path ptr; ptr.startNewSubPath (52, 42); ptr.lineTo (52, 24); ptr.applyTransform (juce::AffineTransform::rotation (a, 52, 52));
        g.setColour (paper); g.strokePath (ptr, juce::PathStrokeType (4.5f));
    }
    const auto val = prm.getCurrentValueAsText();
    if (isBig)
    {
        g.setFont (cond (19.0f)); const int tw = juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), title); g.setFont (mono (12.0f)); const int vw = juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), val);
        int x = (getWidth() - tw - 8 - vw) / 2; g.setFont (cond (19.0f)); g.setColour (text); g.drawText (title, x, 88, tw + 4, 18, juce::Justification::centredLeft);
        g.setFont (mono (12.0f)); g.setColour (brassText); g.drawText (val, x + tw + 8, 90, vw + 4, 16, juce::Justification::centredLeft);
    }
    else
    {
        g.setFont (cond (14.5f, 0.1f)); g.setColour (text); g.drawText (title, 0, 73, getWidth(), 14, juce::Justification::centred);
        g.setFont (mono (11.0f)); g.setColour (brassText); g.drawText (val, 0, 88, getWidth(), 14, juce::Justification::centred);
    }
}

// ---- the window onto one hit
juce::String View::hitText() const
{
    const int total = proc.engine.meters.hits.load(), kept = juce::jmin (total, (int) tw::kSlots);
    if (! have || kept == 0) return "waiting for a hit";
    if (average) return "average of " + juce::String (kept);
    const int at = shownNo - (total - kept); return at >= 1 ? "hit " + juce::String (at) + " of " + juce::String (kept) : "an earlier hit";
}
void View::load (int index)
{
    const int total = proc.engine.meters.hits.load(), kept = juce::jmin (total, (int) tw::kSlots); if (kept == 0) return;
    if (average)
    {
        std::vector<float> sum; float pk; int count = 0;
        for (int i = 0; i < kept; ++i) if (proc.engine.readHit (i, scratchA, pk))
        {
            if (scratchA.size() > sum.size()) sum.resize (scratchA.size(), 0.0f);
            for (size_t k = 0; k < scratchA.size(); ++k) sum[k] += scratchA[k]; ++count;
        }
        if (count == 0) return;
        for (auto& v : sum) v /= (float) count;
        hit = std::move (sum); have = true; dirty = true; return;
    }
    float pk;
    if (proc.engine.readHit (juce::jlimit (0, kept - 1, index), scratchA, pk)) { hit.swap (scratchA); have = true; dirty = true; }
}
void View::step (int by)
{
    const int total = proc.engine.meters.hits.load(), kept = juce::jmin (total, (int) tw::kSlots); if (kept == 0) return;
    frozen = true; average = false; shownNo = juce::jlimit (total - kept + 1, total, shownNo + by); load (shownNo - (total - kept) - 1);
}
void View::tick()
{
    const int total = proc.engine.meters.hits.load(), kept = juce::jmin (total, (int) tw::kSlots);
    if (total == 0 && have && ! frozen) { have = false; repaint(); }
    if (! frozen && total != seenTotal) { seenTotal = total; if (kept > 0) { shownNo = total; load (kept - 1); } }
    else if (average && dirty && ! have) load (0);
    const auto s = proc.settings();
    if (! lastValid || std::memcmp (&s.low, &last.low, sizeof (tw::Line)) != 0 || std::memcmp (&s.high, &last.high, sizeof (tw::Line)) != 0 || std::memcmp (&s.full, &last.full, sizeof (tw::Line)) != 0 || s.split != last.split || s.splitHz != last.splitHz || s.punch != last.punch || s.air != last.air) { last = s; lastValid = true; dirty = true; }
    if (dirty) { dirty = false; if (have) render(); repaint(); }
}
// the kept hit played through the lines, PUNCH and AIR as they are now, and turned into three curves
void View::render()
{
    const int n = (int) hit.size(); if (n < 8) return;
    const juce::ScopedNoDenormals noDenormals;                                    // (the shelves ring out towards zero)
    const double rate = proc.engine.captureRate(); const int pre = proc.engine.preSamples(); const size_t N = (size_t) n;
    shaped.resize (N); inLo.resize (N); inHi.resize (N); outLo.resize (N); outHi.resize (N);
    tw::renderHit (hit.data(), n, rate, pre, last, shaped.data());
    if (last.split)
    {   // two lines: the sound is never split, so before and after are taken apart here, for the LOW and HIGH views only
        tw::splitForView (hit.data(), n, rate, last.splitHz, inLo.data(), inHi.data()); tw::splitForView (shaped.data(), n, rate, last.splitHz, outLo.data(), outHi.data());
    }
    else { inLo = hit; outLo = shaped; std::fill (inHi.begin(), inHi.end(), 0.0f); std::fill (outHi.begin(), outHi.end(), 0.0f); }
    // before and after: the whole sound, or one band on its own (each view is scaled to what it shows)
    const float* b0 = shows == 2 ? inHi.data() : inLo.data(); const float* b1 = shows == 0 ? inHi.data() : nullptr;
    const float* a0 = shows == 2 ? outHi.data() : outLo.data(); const float* a1 = shows == 0 ? outHi.data() : nullptr;
    peak = 1.0e-4f; for (int i = 0; i < n; ++i) peak = juce::jmax (peak, std::abs (b0[i] + (b1 ? b1[i] : 0.0f)), 0.8f * std::abs (a0[i] + (a1 ? a1[i] : 0.0f)));
    const float mid = (float) getHeight() * 0.5f, amp = (mid - 34.0f) / peak, x0 = xOf (-(float) tw::kPreMs), x1 = xOf ((float) tw::kSpanMs);
    auto curve = [&] (juce::Path& p, const float* a, const float* b)
    {
        p.clear(); bool first = true; const int cols = juce::jmax (2, (int) ((x1 - x0) * 1.5f));
        for (int c = 0; c < cols; ++c)
        {
            const int i0 = (int) ((double) c / cols * n), i1 = juce::jmax (i0 + 1, (int) ((double) (c + 1) / cols * n)); float mn = 1e9f, mx = -1e9f;
            for (int i = i0; i < i1 && i < n; ++i) { const float v = a[i] + (b ? b[i] : 0.0f); mn = juce::jmin (mn, v); mx = juce::jmax (mx, v); }
            if (mn > mx) continue;
            const float x = x0 + (x1 - x0) * ((float) c + 0.5f) / (float) cols, ya = juce::jlimit (3.0f, (float) getHeight() - 3.0f, mid - mx * amp), yb = juce::jlimit (3.0f, (float) getHeight() - 3.0f, mid - mn * amp);
            if (first) { p.startNewSubPath (x, ya); first = false; } else p.lineTo (x, ya);
            if (yb - ya > 0.5f) p.lineTo (x, yb);
        }
    };
    curve (pRec, b0, b1); curve (pAfter, a0, a1);
}
void View::find (juce::Point<float> at, int& b, int& d) const
{
    d = -1; b = band; float best = 10.0f; const bool one = ! splitOn;
    for (int pass = 0; pass < 2; ++pass)
    {
        if (one && pass > 0) break;
        const int bb = one ? 2 : pass == 0 ? band : 1 - band; if (! one && shows > 0 && bb != shows - 1) continue;
        const auto l = proc.line (bb);
        for (int i = 0; i < l.n; ++i) { const float dist = at.getDistanceFrom ({ xOf (l.p[i].ms), yOf (l.p[i].db) }); if (dist < best) { best = dist; d = i; b = bb; } }
        if (d >= 0) return;
    }
}
void View::mouseDown (const juce::MouseEvent& e) { int b, d; find (e.position, b, d); dragDot = d; if (d >= 0) { band = b; proc.undo.beginNewTransaction(); repaint(); } }
void View::mouseDrag (const juce::MouseEvent& e)
{
    if (dragDot < 0) return;
    auto l = proc.line (band); if (dragDot >= l.n) return;
    const float lo_ = dragDot == 0 ? 0.0f : l.p[dragDot - 1].ms + 1.0f, hi_ = dragDot == 0 ? 0.0f : dragDot == l.n - 1 ? (float) tw::kSpanMs : l.p[dragDot + 1].ms - 1.0f;
    l.p[dragDot].ms = juce::jlimit (lo_, juce::jmax (lo_, hi_), std::round (msOf (e.position.x)));
    l.p[dragDot].db = juce::jlimit (-16.0f, 16.0f, std::round (((float) getHeight() * 0.5f - e.position.y) / dbPx() * 10.0f) / 10.0f);
    if (std::abs (l.p[dragDot].db) < 0.35f && ! e.mods.isShiftDown()) l.p[dragDot].db = 0;                 // (0 dB is easy to find)
    hoverDot = dragDot; hoverBand = band; proc.setLine (band, l);
}
void View::mouseDoubleClick (const juce::MouseEvent& e)
{
    int b, d; find (e.position, b, d); proc.undo.beginNewTransaction();
    if (d > 0) { auto l = proc.line (b); if (l.n <= 2) return; for (int i = d; i < l.n - 1; ++i) l.p[i] = l.p[i + 1]; --l.n; proc.setLine (b, l); band = b; return; }
    if (d == 0) return;
    auto l = proc.line (band); if (l.n >= tw::kMaxPts) return;
    const float ms = juce::jlimit (1.0f, (float) tw::kSpanMs, std::round (msOf (e.position.x))), db = juce::jlimit (-16.0f, 16.0f, std::round (((float) getHeight() * 0.5f - e.position.y) / dbPx() * 10.0f) / 10.0f);
    int at = l.n; for (int i = 0; i < l.n; ++i) if (l.p[i].ms > ms) { at = i; break; }
    for (int i = l.n; i > at; --i) l.p[i] = l.p[i - 1];
    l.p[at] = { ms, db }; ++l.n; proc.setLine (band, l);
}
void View::paint (juce::Graphics& g)
{
    const float w = (float) getWidth(), h = (float) getHeight(), mid = h * 0.5f; const bool one = ! splitOn;
    g.fillAll (inset);
    g.setColour (juce::Colours::white.withAlpha (0.055f)); for (int ms = 0; ms <= tw::kSpanMs; ms += 50) g.fillRect (xOf ((float) ms), 0.0f, 1.0f, h);      // every 50 ms
    g.setColour (juce::Colours::white.withAlpha (0.2f)); g.fillRect (0.0f, mid, w, 1.0f);
    if (have)
    {
        g.setColour (juce::Colour (0xff7d7a74)); g.strokePath (pRec, juce::PathStrokeType (1.3f));
        g.setColour (shows == 1 ? amber : shows == 2 ? blue : after); g.strokePath (pAfter, juce::PathStrokeType (1.8f));
    }
    else { g.setColour (scrText); g.setFont (mono (12.0f)); g.drawText ("Play the track: BRUNT shows the next hit here.", getLocalBounds().withTrimmedBottom (60), juce::Justification::centred); }
    for (int pass = 0; pass < 2; ++pass)
    {   // the two lines: the one being worked on last, so it is on top
        if (one && pass == 0) continue;                                                             // SPLIT OFF: the one line for the whole sound
        const int b = one ? 2 : pass == 0 ? 1 - band : band; if (! one && shows > 0 && b != shows - 1) continue;      // a band's view shows only that band's line
        const auto l = proc.line (b); const auto col = (b == 2 || shows > 0) ? juce::Colour (0xfff4f1ea) : b ? blue : amber; /* white where the waveform behind it has the band's colour */ const bool strong = inside && b == band;
        juce::Path p; p.startNewSubPath (xOf (l.p[0].ms), yOf (l.p[0].db)); for (int i = 1; i < l.n; ++i) p.lineTo (xOf (l.p[i].ms), yOf (l.p[i].db));
        const float endMs = juce::jmin ((float) tw::kSpanMs, l.p[l.n - 1].ms + 40.0f); if (endMs > l.p[l.n - 1].ms) p.lineTo (xOf (endMs), yOf ((float) l.at (endMs)));
        g.setColour (col.withAlpha (strong ? 1.0f : b == band ? 0.6f : 0.38f)); g.strokePath (p, juce::PathStrokeType (strong ? 2.4f : 1.3f, juce::PathStrokeType::curved));
        for (int i = 0; i < l.n; ++i)
        {
            const float x = xOf (l.p[i].ms), y = yOf (l.p[i].db), r = (b == hoverBand && i == hoverDot && inside) ? 6.0f : 4.5f;
            g.setColour (inset); g.fillEllipse (x - r - 1.5f, y - r - 1.5f, 2 * r + 3, 2 * r + 3); g.setColour (col.withAlpha (b == band ? 1.0f : 0.5f)); g.fillEllipse (x - r, y - r, 2 * r, 2 * r);
        }
        if (inside && b == hoverBand && hoverDot >= 0 && hoverDot < l.n)
        {
            const auto& pt = l.p[hoverDot]; const juce::String t = juce::String (b == 2 ? "" : b ? "HIGH " : "LOW ") + (pt.db > 0 ? "+" : "") + juce::String (pt.db, 1) + " dB at " + juce::String (juce::roundToInt (pt.ms)) + " ms";
            g.setFont (mono (11.0f)); const int tw_ = juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), t) + 10; const float x = juce::jlimit (4.0f, w - (float) tw_ - 4, xOf (pt.ms) + 10), y = juce::jlimit (4.0f, h - 40.0f, yOf (pt.db) - 22);
            g.setColour (inset); g.fillRect (x, y, (float) tw_, 15.0f); g.setColour (col); g.drawText (t, (int) x, (int) y, tw_, 15, juce::Justification::centred);
        }
    }
    g.setFont (mono (11.0f)); g.setColour (scrMuted); g.drawText ("0 dB", (int) w - 50, (int) mid + 4, 42, 14, juce::Justification::centredRight);
    g.drawText (juce::String (shows == 1 ? "grey: low band before   amber: after   " : shows == 2 ? "grey: high band before   blue: after   " : "grey: before   yellow: after   ") + (inside ? "drag a dot, double-click to add or remove one" : (one || shows > 0) ? "white line: the shape" : shows == 0 ? "amber line: lows   blue line: highs" : "point at the hit to work on the line"), 10, (int) h - 20, (int) w - 90, 14, juce::Justification::centredLeft);
    g.drawText ("300 ms", (int) w - 80, (int) h - 20, 58, 14, juce::Justification::centredRight);
    {   // the cut corners, and in the dark theme a hairline so the screen has an edge
        const float c = 16.0f; juce::Path a; a.addTriangle (0, 0, c, 0, 0, c); a.addTriangle (w, h, w - c, h, w, h - c); g.setColour (paper); g.fillPath (a);
        if (darkTheme) { g.setColour (hair); g.strokePath (cut (getLocalBounds().toFloat().reduced (0.5f), c), juce::PathStrokeType (1.0f)); }
    }
}

void BruntLook::apply()
{
    setColour (juce::PopupMenu::backgroundColourId, paper); setColour (juce::PopupMenu::textColourId, text); setColour (juce::PopupMenu::headerTextColourId, muted);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, text); setColour (juce::PopupMenu::highlightedTextColourId, paper);
    setColour (juce::TooltipWindow::backgroundColourId, darkTheme ? juce::Colour (0xff1c1b1a) : text); setColour (juce::TooltipWindow::textColourId, juce::Colour (0xfff4f1ea)); setColour (juce::TooltipWindow::outlineColourId, brass);
    setColour (juce::AlertWindow::backgroundColourId, paper); setColour (juce::AlertWindow::textColourId, text); setColour (juce::AlertWindow::outlineColourId, text);
    setColour (juce::TextButton::buttonColourId, text); setColour (juce::TextButton::textColourOffId, paper);
    setColour (juce::TextEditor::backgroundColourId, paper); setColour (juce::TextEditor::textColourId, text); setColour (juce::TextEditor::outlineColourId, hair); setColour (juce::TextEditor::focusedOutlineColourId, brass);
    setColour (juce::TextEditor::highlightColourId, brass.withAlpha (0.35f)); setColour (juce::CaretComponent::caretColourId, text);
}

// ---- the window
BruntUI::BruntUI (BruntProcessor& p)
    : proc (p), view (p), punch (p, "punch", "PUNCH", true), air (p, "air", "AIR", true), split (p, "split", "AT", false), sense (p, "sense", "SENSE", false), mix (p, "mix", "MIX", false), out (p, "out", "OUTPUT", false), ceiling (p, "ceiling", "CEILING", false)
{
    setOpaque (true); setLookAndFeel (&look);
    static const char* hitNames[3] = { "ALL", "LOUD", "QUIET" }; static const char* clipNames[3] = { "OFF", "SOFT", "HARD" }; static const char* soloNames[4] = { "THE HITS", "THE TAILS", "LOW BAND", "HIGH BAND" };
    static const char* hitTips[3] = { "ALL: every hit is shaped.", "LOUD: only the loud hits are shaped (within 8 dB of the loudest of the last seconds). Ghost notes are left alone.", "QUIET: only the quiet hits are shaped, to bring ghost notes up without touching the main hits." };
    static const char* clipTips[3] = { "OFF: nothing guards the peaks. Added attack can go over 0 dBFS.", "SOFT: peaks are rounded off under the CEILING, so added punch doesn't raise the peak level.", "HARD: peaks are cut flat at the CEILING." };
    static const char* soloTips[4] = { "THE HITS: hear only the first 40 ms of each hit, to check what the detector calls a hit.", "THE TAILS: hear only what comes after the first 40 ms.", "LOW BAND: hear only the low band, shaped.", "HIGH BAND: hear only the high band, shaped." };
    for (int i = 0; i < 3; ++i)
    {
        hits[i] = std::make_unique<Plate> (hitNames[i]); clips[i] = std::make_unique<Plate> (clipNames[i]); starts[i] = std::make_unique<Plate> (tw::start (i).name);
        for (auto* b : { hits[i].get(), clips[i].get(), starts[i].get() }) addAndMakeVisible (b);
        hits[i]->setTooltip (hitTips[i]); clips[i]->setTooltip (clipTips[i]);
        starts[i]->setTooltip (juce::String (tw::start (i).name) + ": a starting shape for both lines. " + (i == 0 ? "A sharper front." : i == 1 ? "A softer front, further back." : "More body after the front.") + " Then drag the dots.");
        hits[i]->onClick = [this, i] { proc.undo.beginNewTransaction(); proc.setParam ("hits", (float) i); };
        clips[i]->onClick = [this, i] { proc.undo.beginNewTransaction(); proc.setParam ("clip", (float) i); };
        starts[i]->onClick = [this, i] { proc.undo.beginNewTransaction(); if (proc.param ("twoLines") > 0.5f) proc.setLines (tw::start (i).high, tw::start (i).low); else proc.setFull (tw::start (i).high); };
    }
    for (int i = 0; i < 4; ++i)
    {
        solos[i] = std::make_unique<Plate> (soloNames[i]); addAndMakeVisible (*solos[i]); solos[i]->setTooltip (juce::String (soloTips[i]) + " Never saved; it switches off when you close the drawer or the window.");
        solos[i]->onClick = [this, i] { proc.solo = proc.solo.load() == i + 1 ? 0 : i + 1; proc.delta = 0; };
    }
    highBtn.accent = blue; lowBtn.accent = amber; highBtn.keepAccent = lowBtn.keepAccent = true;
    for (auto* c : std::initializer_list<juce::Component*> { &preset, &save, &ab, &themeBtn, &undoBtn, &deltaBtn, &help, &more, &frozenBtn, &liveBtn, &prev, &next, &avg, &relearn, &fullBtn, &highBtn, &lowBtn, &trigBtn, &aheadBtn, &matchBtn, &splitBtn, &view, &punch, &air, &split, &sense, &mix, &out, &ceiling }) addAndMakeVisible (c);
    for (auto* b : { &save, &ab, &undoBtn, &deltaBtn, &help }) b->quiet = true;

    presetPrev.onClick = [this] { stepPreset (-1); }; presetNext.onClick = [this] { stepPreset (1); }; addAndMakeVisible (presetPrev); addAndMakeVisible (presetNext);
    presetPrev.setTooltip ("The preset before this one in the list."); presetNext.setTooltip ("The next preset in the list.");
    preset.onClick = [this] { presetMenu(); }; save.onClick = [this] { savePreset(); }; ab.onClick = [this] { proc.switchAB(); }; undoBtn.onClick = [this] { proc.undo.undo(); };
    deltaBtn.onClick = [this] { proc.delta = proc.delta.load() ? 0 : 1; proc.solo = 0; };
    more.onClick = [this] { setDrawer (! drawer); if (onDrawer) onDrawer(); }; splitBtn.onClick = [this] { proc.undo.beginNewTransaction(); proc.setParam ("twoLines", proc.param ("twoLines") > 0.5f ? 0.0f : 1.0f); };
    help.onClick = [this] { setHelp (! help.on); };
    themeBtn.onClick = [this] { setDark (! darkTheme); };
    themeBtn.setTooltip ("Light or dark: switches the window between the light and the dark look. Kept for every BRUNT you open; it is not part of a preset.");
    trigBtn.onClick = [this]
    {
        juce::PopupMenu m; static const char* names[4] = { "The whole sound", "The low band only", "The high band only", "The sidechain input" }; const int now = (int) proc.param ("trigger");
        const bool sp = proc.param ("twoLines") > 0.5f;
        for (int i = 0; i < 4; ++i) m.addItem (i + 1, names[i], sp || (i != 1 && i != 2), i == now && (sp || (i != 1 && i != 2)));
        m.setLookAndFeel (&look); m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&trigBtn), [this] (int r) { if (r > 0) { proc.undo.beginNewTransaction(); proc.setParam ("trigger", (float) (r - 1)); } });
    };
    aheadBtn.onClick = [this] { proc.undo.beginNewTransaction(); proc.setParam ("ahead", proc.param ("ahead") > 0.5f ? 0.0f : 1.0f); };
    matchBtn.onClick = [this] { proc.undo.beginNewTransaction(); proc.setParam ("match", proc.param ("match") > 0.5f ? 0.0f : 1.0f); };
    trigBtn.setTooltip ("Where BRUNT looks for hits: in the whole sound, in the low band only (kicks, not hats), in the high band only, or in the sidechain input, so another track's hits shape this one. Route a track to BRUNT's sidechain in your DAW for the last one.");
    aheadBtn.setTooltip ("AHEAD: on, BRUNT looks 2 ms ahead so the line is in place when the hit arrives, and the track is 2 ms late (reported to your DAW). Off: no latency, for playing live; the very front of each hit is then shaped a moment late.");
    matchBtn.setTooltip ("MATCH: keeps the result as loud as the unshaped sound, so you judge the shape and not the volume. It needs a few seconds of sound to settle.");
    frozenBtn.onClick = [this] { view.setFrozen (true); }; liveBtn.onClick = [this] { view.setFrozen (false); };
    prev.onClick = [this] { view.step (-1); }; next.onClick = [this] { view.step (1); };
    avg.onClick = [this] { view.setAverage (! view.average); }; relearn.onClick = [this] { view.relearn(); };
    fullBtn.onClick = [this] { view.show (0); }; lowBtn.onClick = [this] { view.show (1); }; highBtn.onClick = [this] { view.show (2); };

    preset.setTooltip ("The preset: the lines, PUNCH, AIR and which hits. The ONE LINE presets shape the whole sound with one line; the others use two lines. Click for the list.");
    save.setTooltip ("SAVE: keeps the current settings as a preset of your own. It appears under YOURS in the preset list.");
    ab.setTooltip ("A / B: two sets of settings to compare. Click to switch to the other one."); undoBtn.setTooltip ("UNDO: takes back the last change, a moved dot included.");
    deltaBtn.setTooltip ("DELTA: hear only what BRUNT adds or takes away. Never saved."); help.setTooltip ("Help is on: point at anything to see what it does. Click to turn the pop-ups off.");
    more.setTooltip ("MORE: how easily a hit is detected, where the bands split, mix, output, ceiling, and four ways to listen in.");
    frozenBtn.setTooltip ("FROZEN: the window holds one hit so you can work on it. It is redrawn through the lines and knobs whenever you change them.");
    liveBtn.setTooltip ("LIVE: the window shows each new hit as it is played."); prev.setTooltip ("The hit before this one (the last 48 are kept)."); next.setTooltip ("The hit after this one.");
    avg.setTooltip ("AVERAGE: show the average of the kept hits instead of one of them."); relearn.setTooltip ("RELEARN: forget the kept hits and start collecting again.");
    fullBtn.setTooltip ("FULL: the whole sound, before (grey) and after (yellow), with both lines to drag.");
    lowBtn.setTooltip ("LOW: only the low end, before and after, with its own line (white here, amber in FULL). (The sound itself is not split; this view takes the low end out of it for the picture.)");
    highBtn.setTooltip ("HIGH: only the high band, before and after, with its own line (white here, blue in FULL).");
    splitBtn.setTooltip ("SPLIT: off (the default), one line shapes the whole sound. On, there is a line for the low end and a line for the top. The sound itself is never cut into bands: the two lines are the gains of a low shelf and a high shelf at this frequency, as in an equaliser that moves. So with nothing drawn the output is exactly the input, and equal lines are a plain level change. The two lines blend into each other over about an octave on each side of the frequency; set it with AT under MORE. Click to switch.");
    view.setTooltip ("One hit, 300 ms long. Grey: before. Yellow: after. Use FULL, LOW and HIGH to see the whole sound or one band on its own. Each line (amber for the lows, blue for the highs) says how many dB louder or quieter its band is at each moment after the hit starts. Drag a dot; double-click the line to add one, a dot to remove it.");
    punch.setTooltip ("PUNCH (from HAZMAT): holds the low end of each hit up and saturates it, for a fatter, longer thump. With SPLIT OFF it works on the whole sound, so it thickens the top as well. Double-click for 0.");
    air.setTooltip ("AIR (from HAZMAT): a top-end lift that gives the most to dull hits and quiet tails and the least to peaks that are already bright. Double-click for 0.");
    sense.setTooltip ("SENSE: how easily a rise in level counts as a hit. Higher finds softer hits; too high and it triggers on sustain. Check it with THE HITS.");
    split.setTooltip ("AT: the frequency where the low line and the high line meet. They blend into each other over about an octave on each side of it. Only used with SPLIT on."); mix.setTooltip ("MIX: blends the unshaped sound back in.");
    out.setTooltip ("OUTPUT: level after shaping, before CLIP-SAFE."); ceiling.setTooltip ("CEILING: the level CLIP-SAFE holds the peaks under.");

    { juce::PropertiesFile::Options o; o.applicationName = "Settings"; o.filenameSuffix = ".xml"; o.folderName = "Noise Division/BRUNT"; o.osxLibrarySubFolder = "Application Support"; settings = std::make_unique<juce::PropertiesFile> (o); }
    setTheme (settings->getBoolValue ("dark", false)); look.apply(); shownDark = darkTheme;
    setHelp (settings->getBoolValue ("help", false));
    drawer = (bool) proc.apvts.state.getProperty ("drawerOpen", false);
    setSize (kW, kH + (drawer ? kDrawer : 0)); tick();
}
BruntUI::~BruntUI() { proc.delta = 0; proc.solo = 0; tips = nullptr; setLookAndFeel (nullptr); }
void BruntUI::setHelp (bool on)
{
    help.set (on); tips = on ? std::make_unique<juce::TooltipWindow> (this, 400) : nullptr; if (tips) tips->setLookAndFeel (&look);
    if (settings) { settings->setValue ("help", on); settings->saveIfNeeded(); }
}
void BruntUI::setDark (bool dark)
{
    setTheme (dark); look.apply(); shownDark = dark; if (tips) tips->setLookAndFeel (&look);
    if (settings) { settings->setValue ("dark", dark); settings->saveIfNeeded(); }
    sendLookAndFeelChange(); repaint();
}
void BruntUI::setDrawer (bool open) { drawer = open; proc.apvts.state.setProperty ("drawerOpen", open, nullptr); if (! open) proc.solo = 0; setSize (kW, kH + (open ? kDrawer : 0)); resized(); repaint(); }

void BruntUI::resized()
{
    preset.setBounds (150, 7, 231, 30); presetPrev.setBounds (385, 7, 24, 31); presetNext.setBounds (413, 7, 24, 31); save.setBounds (449, 7, 50, 31); ab.setBounds (511, 7, 56, 31); themeBtn.setBounds (579, 7, 56, 31); undoBtn.setBounds (706, 7, 50, 31); deltaBtn.setBounds (768, 7, 56, 31); help.setBounds (836, 7, 28, 31);
    frozenBtn.setBounds (16, 56, 66, 33); liveBtn.setBounds (88, 56, 54, 33); prev.setBounds (246, 56, 30, 33); next.setBounds (282, 56, 30, 33); avg.setBounds (318, 56, 72, 33); relearn.setBounds (396, 56, 72, 33);
    fullBtn.setBounds (566, 56, 56, 33); lowBtn.setBounds (628, 56, 52, 33); highBtn.setBounds (686, 56, 58, 33); splitBtn.setBounds (752, 56, 112, 33);
    view.setBounds (16, 104, 706, 258); punch.setBounds (738, 106, 126, 110); air.setBounds (738, 222, 126, 110);
    int x = 60; for (int i = 0; i < 3; ++i) { const int w = i == 0 ? 40 : i == 1 ? 48 : 54; hits[i]->setBounds (x, 393, w, 35); x += w + 6; }
    x = 306; for (int i = 0; i < 3; ++i) { const int w = i == 0 ? 40 : 48; clips[i]->setBounds (x, 393, w, 35); x += w + 6; }
    x = 520; for (int i = 0; i < 3; ++i) { const int w = i == 0 ? 48 : 62; starts[i]->setBounds (x, 393, w, 35); x += w + 6; }
    more.setBounds (798, 393, 66, 35);
    sense.setBounds (12, kH + 30, 90, 106); trigBtn.setBounds (104, kH + 36, 96, 33); aheadBtn.setBounds (104, kH + 76, 96, 33);
    split.setBounds (214, kH + 30, 90, 106); mix.setBounds (318, kH + 30, 86, 106); out.setBounds (404, kH + 30, 86, 106); ceiling.setBounds (490, kH + 30, 86, 106); matchBtn.setBounds (580, kH + 56, 66, 33);
    for (int i = 0; i < 4; ++i) { solos[i]->setBounds (670 + (i % 2) * 98, kH + 34 + (i / 2) * 40, 94, 33); solos[i]->setVisible (drawer); }
    for (auto* b : { &trigBtn, &aheadBtn, &matchBtn }) b->setVisible (drawer);
    for (auto* k : { &sense, &split, &mix, &out, &ceiling }) k->setVisible (drawer);
}

// the flat panel and everything on it that never moves
void BruntUI::paintBackground (juce::Graphics& g, float)
{
    g.fillAll (paper);
    g.setColour (hair); g.fillRect (0.0f, 46.0f, 880.0f, 1.0f); g.fillRect (0.0f, 380.0f, 880.0f, 1.0f);
    // the wordmark: a plain shape, drawn in the ink colour, so it works on either panel
    // (outlines, not a picture: sharp at every window size)
    { const float h = 40.0f, k = h / kLogoH; g.setColour (text); g.fillPath (logoPath(), juce::AffineTransform::scale (k).translated (13.0f, 4.0f)); }
    g.setFont (cond (14.0f, 0.2f)); g.setColour (muted);
    g.drawText ("HITS", 16, 403, 44, 14, juce::Justification::centredLeft); g.drawText ("CLIP-SAFE", 222, 403, 84, 14, juce::Justification::centredLeft); g.drawText ("SHAPE", 466, 403, 54, 14, juce::Justification::centredLeft);
    g.setFont (mono (9.5f)); g.drawText ("v" JucePlugin_VersionString, 640, 13, 56, 20, juce::Justification::centredRight);
    if (drawer)
    {
        g.setColour (text.withAlpha (0.04f)); g.fillRect (0, kH, kW, kDrawer); g.setColour (text); g.fillRect (0, kH, kW, 2);
        g.setColour (hair); g.fillRect (208, kH + 12, 1, kDrawer - 24); g.fillRect (310, kH + 12, 1, kDrawer - 24); g.fillRect (658, kH + 12, 1, kDrawer - 24);
        g.setFont (cond (14.0f, 0.2f)); g.setColour (muted);
        g.drawText ("THE HITS", 16, kH + 12, 100, 14, juce::Justification::centredLeft); g.drawText ("THE SPLIT", 220, kH + 12, 90, 14, juce::Justification::centredLeft);
        g.drawText ("OUT", 322, kH + 12, 100, 14, juce::Justification::centredLeft); g.drawText ("HEAR ONLY", 670, kH + 12, 190, 14, juce::Justification::centredLeft);
        g.setFont (mono (10.0f)); g.drawText ("Check what counts as a hit.", 670, kH + 120, 194, 14, juce::Justification::centredLeft);
    }
}
void BruntUI::paint (juce::Graphics& g)
{
    const float scale = (float) g.getInternalContext().getPhysicalPixelScaleFactor();
    if (! back.isValid() || std::abs (scale - backScale) > 0.01f || backDrawer != drawer || backDark != darkTheme)
    {
        backScale = scale; backDrawer = drawer; backDark = darkTheme; back = juce::Image (juce::Image::RGB, juce::roundToInt ((float) getWidth() * scale), juce::roundToInt ((float) getHeight() * scale), true);
        juce::Graphics b (back); b.addTransform (juce::AffineTransform::scale (scale)); paintBackground (b, scale);
    }
    g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality); g.drawImage (back, getLocalBounds().toFloat());
    g.setFont (mono (11.0f)); g.setColour (soft); g.drawText (hitLabel, 146, 64, 98, 16, juce::Justification::centred);
    g.drawText (peakLabel, 738, 340, 126, 16, juce::Justification::centred);
}


void BruntUI::tick()
{
    const int h = (int) proc.param ("hits"), c = (int) proc.param ("clip"), so = proc.solo.load();
    for (int i = 0; i < 3; ++i) { hits[i]->set (i == h); clips[i]->set (i == c); }
    for (int i = 0; i < 4; ++i) solos[i]->set (so == i + 1);
    if (shownDark != darkTheme) { look.apply(); shownDark = darkTheme; repaint(); }            // (another BRUNT window switched the look)
    preset.setLabel (proc.presetName()); ab.setLabel (proc.abSlot() == 0 ? "A / b" : "a / B"); deltaBtn.set (proc.delta.load() != 0); more.set (drawer);
    frozenBtn.set (view.frozen); liveBtn.set (! view.frozen); avg.set (view.average); fullBtn.set (view.shows == 0); lowBtn.set (view.shows == 1); highBtn.set (view.shows == 2);
    const bool sp = proc.param ("twoLines") > 0.5f;
    if (sp != shownSplit)
    {   // SPLIT switched: the band views, AT and the two band listen buttons belong to the split
        shownSplit = sp; view.setSplit (sp);
        for (auto* b : { &fullBtn, &lowBtn, &highBtn }) b->setVisible (sp);
        split.setEnabled (sp); split.setAlpha (sp ? 1.0f : 0.3f);
        for (int i = 2; i < 4; ++i) { solos[i]->setEnabled (sp); solos[i]->setAlpha (sp ? 1.0f : 0.3f); }
        if (! sp && proc.solo.load() >= 3) proc.solo = 0;
    }
    splitBtn.setLabel (sp ? "SPLIT " + juce::String (juce::roundToInt (proc.param ("split"))) + " Hz" : "SPLIT OFF"); splitBtn.set (sp);
    { static const char* tn[4] = { "IN: ALL", "IN: LOWS", "IN: HIGHS", "IN: EXT" }; int tr = juce::jlimit (0, 3, (int) proc.param ("trigger")); if (! sp && (tr == 1 || tr == 2)) tr = 0; trigBtn.setLabel (tn[tr]); trigBtn.set (tr > 0);
      const bool ah = proc.param ("ahead") > 0.5f; aheadBtn.setLabel (ah ? "AHEAD 2 ms" : "AHEAD OFF"); aheadBtn.set (ah); matchBtn.set (proc.param ("match") > 0.5f); }
    view.tick(); punch.tick(); air.tick(); if (drawer) for (auto* k : { &sense, &split, &mix, &out, &ceiling }) k->tick();
    const auto ht = view.hitText(); const float pk = proc.engine.meters.peak.load(); const juce::String pt = pk < -90 ? juce::String ("PEAK  -  dBFS") : "PEAK " + juce::String (pk, 1) + " dBFS";
    if (ht != hitLabel) { hitLabel = ht; repaint (146, 60, 98, 24); } if (pt != peakLabel) { peakLabel = pt; repaint (738, 336, 126, 24); }
    if (juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown()) quiet = 0; else if (++quiet == 12) proc.undo.beginNewTransaction();
}

// the presets in the list's order (the factory ones, then yours), one step forwards or back, around the ends
void BruntUI::stepPreset (int by)
{
    juce::StringArray all; for (auto& f : tw::factory()) all.add (f.name);
    const int nf = all.size(); all.addArray (proc.userPresets()); if (all.isEmpty()) return;
    const int at = all.indexOf (proc.presetName()), to = at < 0 ? (by > 0 ? 0 : all.size() - 1) : (at + by + all.size()) % all.size();
    if (to < nf) proc.loadPreset (to); else proc.loadUser (all[to]);
}
void BruntUI::presetMenu()
{
    juce::PopupMenu m; juce::String cat; int i = 0; const auto now = proc.presetName();
    for (auto& f : tw::factory())
    {   // the ONE LINE group shapes the whole sound; the others use two lines
        if (cat != f.cat) { cat = f.cat; m.addSectionHeader (cat == "ONE LINE" ? juce::String ("ONE LINE (SPLIT OFF)") : cat); }
        m.addItem (i + 1, f.name, true, now == f.name); ++i;
    }
    const auto mine = proc.userPresets();
    if (! mine.isEmpty()) { m.addSectionHeader ("YOURS"); for (int k = 0; k < mine.size(); ++k) m.addItem (1000 + k, mine[k], true, now == mine[k]); }
    m.setLookAndFeel (&look);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&preset).withMinimumWidth (260), [this, mine] (int r) { if (r >= 1000) proc.loadUser (mine[r - 1000]); else if (r > 0) proc.loadPreset (r - 1); });
}
void BruntUI::savePreset()
{
    auto* w = new juce::AlertWindow ("Save preset", "A name for these settings:", juce::MessageBoxIconType::NoIcon, this);
    w->setLookAndFeel (&look); w->addTextEditor ("name", proc.presetName()); w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey)); w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<BruntUI> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int r) { if (r == 1 && safe != nullptr) safe->proc.saveUser (w->getTextEditorContents ("name")); }), true);
}

BruntEditor::BruntEditor (BruntProcessor& p) : AudioProcessorEditor (&p), proc (p), ui (p)
{
    addAndMakeVisible (ui); ui.onDrawer = [this] { fit ((double) getWidth() / BruntUI::kW); };
    setResizable (true, true); fit (juce::jlimit (kMin, kMax, (double) p.apvts.state.getProperty ("uiScale", 1.0)));
    ready = true; startTimerHz (30);
}
void BruntEditor::fit (double scale)
{
    const int w = BruntUI::kW, h = ui.getHeight(); getConstrainer()->setFixedAspectRatio ((double) w / h);
    setResizeLimits (juce::roundToInt (w * kMin), juce::roundToInt (h * kMin), juce::roundToInt (w * kMax), juce::roundToInt (h * kMax)); setSize (juce::roundToInt (w * scale), juce::roundToInt (h * scale));
}
void BruntEditor::resized()
{
    const float scale = (float) getWidth() / (float) BruntUI::kW; ui.setTransform (juce::AffineTransform::scale (scale)); ui.setTopLeftPosition (0, 0);
    if (ready) proc.apvts.state.setProperty ("uiScale", scale, nullptr);
}
