#include "PluginEditor.h"
#include <BinaryData.h>

namespace sui
{
using R = juce::Rectangle<float>;

Fonts::Fonts()
{
    medium = juce::Typeface::createSystemTypefaceFor (BinaryData::InterMedium_ttf, BinaryData::InterMedium_ttfSize);
    semiT  = juce::Typeface::createSystemTypefaceFor (BinaryData::InterSemiBold_ttf, BinaryData::InterSemiBold_ttfSize);
    boldT  = juce::Typeface::createSystemTypefaceFor (BinaryData::InterBold_ttf, BinaryData::InterBold_ttfSize);
    monoT  = juce::Typeface::createSystemTypefaceFor (BinaryData::JetBrainsMonoMedium_ttf, BinaryData::JetBrainsMonoMedium_ttfSize);
}

static void text (juce::Graphics& g, const juce::Font& f, const juce::String& s, R r, juce::Colour c, juce::Justification j = juce::Justification::centredLeft, float kern = 0.0f)
{
    g.setFont (kern != 0.0f ? f.withExtraKerningFactor (kern) : f); g.setColour (c); g.drawText (s, r, j, false);
}
static juce::String db (float v, int dec = 2) { return v <= -119 ? juce::String ("-") : (v > 0 ? "+" : "") + juce::String (v, dec); }

// the layout
static const R kHead (28, 18, 764, 52), kStrip (28, 86, 764, 196), kRead (28, 298, 470, 150), kCtl (514, 298, 278, 150);
R UI::rKnob (int k) const { return { kCtl.getX() + 12 + k * 84.0f, kCtl.getY() + 34, 84, 100 }; }
R UI::rLink() const { return { kCtl.getRight() - 90, kCtl.getY() + 36, 76, 26 }; }
R UI::rDelta() const { return { kCtl.getRight() - 90, kCtl.getY() + 68, 76, 26 }; }
R UI::rHelp() const { return { kHead.getRight() - 30, kHead.getY() + 10, 30, 30 }; }
R UI::rFixes() const { return { kRead.getX() + 16 + 2 * 113.5f, kRead.getY() + 34, 105, 100 }; }

UI::UI (StitchProcessor& p) : proc (p)
{
    logo = juce::ImageCache::getFromMemory (BinaryData::logoink_png, BinaryData::logoink_pngSize);
    setSize (kW, kH); startTimerHz (30);
}

void UI::timerCallback()
{
    auto& rep = proc.engine.report;
    Col c; c.inTp = rep.inTp.exchange (-120.0f); c.outTp = rep.outTp.exchange (-120.0f);
    const int f = rep.fixes.load(); c.fixes = juce::jmax (0, f - lastFixes); lastFixes = f; c.fixDb = c.fixes > 0 ? rep.lastDb.load() : 0.0f;
    hist[(size_t) head] = c; head = (head + 1) % kCols;
    if (c.inTp > inHold || ++holdAge > 60) { inHold = c.inTp; outHold = c.outTp; holdAge = 0; }       // (held for 2 s)
    outHold = juce::jmax (outHold, c.outTp);
    repaint();
}

void UI::toggle (juce::Graphics& g, R r, const juce::String& t, bool on)
{
    // light: a thin outline; on, an ink outline, ink text and a red dot
    g.setColour (on ? pal.soft : pal.card); g.fillRoundedRectangle (r, 5);
    g.setColour (on ? pal.ink : pal.line); g.drawRoundedRectangle (r.reduced (0.5f), 5, on ? 1.3f : 1.0f);
    if (on && t.length() > 1)
    {
        const float tw = fonts.semi (10.5f).withExtraKerningFactor (0.12f).getStringWidthFloat (t), x = r.getCentreX() - tw * 0.5f - 5;
        g.setColour (pal.thread); g.fillEllipse (x - 6, r.getCentreY() - 2.5f, 5, 5);
        text (g, fonts.semi (10.5f), t, r.withTrimmedLeft (10), pal.ink, juce::Justification::centred, 0.12f);
    }
    else text (g, fonts.semi (10.5f), t, r, on ? pal.ink : pal.muted, juce::Justification::centred, 0.12f);
}

void UI::readout (juce::Graphics& g, R r, const juce::String& label, const juce::String& value, const juce::String& sub, bool alarm)
{
    g.setColour (pal.card); g.fillRoundedRectangle (r, 8);
    g.setColour (pal.line); g.drawRoundedRectangle (r.reduced (0.5f), 8, 1);
    text (g, fonts.semi (10.5f), label, R (r.getX() + 12, r.getY() + 10, r.getWidth() - 20, 14), pal.muted, juce::Justification::centredLeft, 0.14f);
    text (g, fonts.mono (24.0f), value, R (r.getX() + 12, r.getY() + 34, r.getWidth() - 20, 32), alarm ? pal.thread : pal.ink);
    text (g, fonts.body (11.0f), sub, R (r.getX() + 12, r.getY() + 70, r.getWidth() - 20, 16), pal.muted);
}

void UI::knob (juce::Graphics& g, int k)
{
    const R r = rKnob (k);
    const juce::String id = k == 0 ? "ceiling" : "length";
    auto* prm = proc.apvts.getParameter (id); const float v = prm->getValue();
    const juce::Point<float> c (r.getCentreX(), r.getY() + 32); const float rad = 24;
    const float st = -juce::MathConstants<float>::pi * 0.75f, span = juce::MathConstants<float>::pi * 1.5f;     // 7:30 round to 4:30 (0 = 12 o'clock, clockwise)
    juce::Path tr; tr.addCentredArc (c.x, c.y, rad, rad, 0, st, st + span, true);
    g.setColour (pal.soft); g.strokePath (tr, juce::PathStrokeType (5, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    juce::Path vp; vp.addCentredArc (c.x, c.y, rad, rad, 0, st, st + span * juce::jmax (0.002f, v), true);
    g.setColour (pal.ink); g.strokePath (vp, juce::PathStrokeType (5, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    const float ang = st + span * v; g.setColour (pal.thread);
    g.drawLine (c.x + 9 * std::sin (ang), c.y - 9 * std::cos (ang), c.x + 19 * std::sin (ang), c.y - 19 * std::cos (ang), 2.5f);
    text (g, fonts.mono (13.0f), prm->getCurrentValueAsText(), R (r.getX(), r.getY() + 62, r.getWidth(), 16), pal.ink, juce::Justification::centred);
    text (g, fonts.semi (10.5f), k == 0 ? "CEILING" : "LENGTH", R (r.getX(), r.getY() + 80, r.getWidth(), 14), pal.muted, juce::Justification::centred, 0.14f);
}

void UI::paint (juce::Graphics& g)
{
    g.fillAll (pal.paper);
    // ---- header
    if (logo.isValid()) { const float h = 40, w = h * logo.getWidth() / logo.getHeight(); g.drawImage (logo, R (kHead.getX(), kHead.getY() + 4, w, h)); }
    text (g, fonts.semi (11.0f), "INTER-SAMPLE PEAK REPAIR", R (kHead.getX() + 188, kHead.getY() + 10, 300, 14), pal.ink, juce::Justification::centredLeft, 0.18f);
    text (g, fonts.body (11.0f), "NOISE DIVISION", R (kHead.getX() + 188, kHead.getY() + 28, 300, 14), pal.muted, juce::Justification::centredLeft, 0.18f);
    toggle (g, rHelp(), "?", help);

    // ---- the strip: the last 20 seconds
    g.setColour (pal.card); g.fillRoundedRectangle (kStrip, 10); g.setColour (pal.line); g.drawRoundedRectangle (kStrip.reduced (0.5f), 10, 1);
    text (g, fonts.semi (10.5f), "THE LAST 20 SECONDS", R (kStrip.getX() + 16, kStrip.getY() + 10, 300, 14), pal.muted, juce::Justification::centredLeft, 0.14f);
    text (g, fonts.body (11.0f), "TRUE PEAK OUT  /  STITCHES = FIXES", R (kStrip.getRight() - 316, kStrip.getY() + 10, 300, 14), pal.muted, juce::Justification::centredRight, 0.08f);
    const R plot (kStrip.getX() + 16, kStrip.getY() + 34, kStrip.getWidth() - 56, kStrip.getHeight() - 50);
    const float top = 2, bottom = -6;                                        // dBTP shown: the space near the ceiling
    auto yOf = [&] (float d) { return plot.getBottom() - (juce::jlimit (bottom, top, d) - bottom) / (top - bottom) * plot.getHeight(); };
    for (float d : { 2.0f, 0.0f, -2.0f, -4.0f, -6.0f })
    {
        g.setColour (pal.soft); g.drawHorizontalLine ((int) yOf (d), plot.getX(), plot.getRight());
        text (g, fonts.mono (9.5f), d > 0 ? "+" + juce::String ((int) d) : juce::String ((int) d), R (plot.getRight() + 4, yOf (d) - 6, 30, 12), pal.muted);
    }
    const float cw = plot.getWidth() / kCols;
    for (int i = 0; i < kCols; ++i)
    {
        const auto& c = hist[(size_t) ((head + i) % kCols)];
        const float x = plot.getX() + i * cw;
        if (c.outTp > -120) { g.setColour (pal.ink.withAlpha (0.75f)); g.fillRect (R (x, yOf (c.outTp), juce::jmax (1.0f, cw), plot.getBottom() - yOf (c.outTp))); }
        if (c.inTp > c.outTp + 0.05f && c.inTp > bottom) { g.setColour (pal.thread.withAlpha (0.35f)); g.fillRect (R (x, yOf (c.inTp), juce::jmax (1.0f, cw), juce::jmax (1.0f, yOf (c.outTp) - yOf (c.inTp)))); }
    }
    // the ceiling, as a seam; each fix a stitch across it
    const float ceil = proc.param ("ceiling"), yc = yOf (ceil);
    g.setColour (pal.thread); g.drawDashedLine (juce::Line<float> (plot.getX(), yc, plot.getRight(), yc), std::array<float, 2> { 6, 4 }.data(), 2, 1.4f);
    constexpr int kGroup = 6;                                                // one stitch for each 0.2 s
    for (int i0 = 0; i0 < kCols; i0 += kGroup)
    {
        int n = 0; float deepest = 0;
        for (int i = i0; i < i0 + kGroup; ++i) { const auto& c = hist[(size_t) ((head + i) % kCols)]; n += c.fixes; deepest = juce::jmax (deepest, c.fixDb); }
        if (n <= 0) continue;
        const float x = plot.getX() + (i0 + kGroup * 0.5f) * cw, h = 8 + juce::jmin (10.0f, deepest * 4);
        const float a = 0.35f + 0.65f * juce::jmin (1.0f, std::log2 (1.0f + n) / 5.0f);  // 1 fix faint, 31 or more full
        g.setColour (pal.thread.withAlpha (a)); g.drawLine (x - h * 0.35f, yc + h * 0.5f, x + h * 0.35f, yc - h * 0.5f, 1.8f);
    }
    {   // its label, on a patch of card so the bars behind don't run through it
        const juce::String s = "CEILING " + juce::String (ceil, 2); const float w = fonts.mono (10.0f).getStringWidthFloat (s) + 8;
        g.setColour (pal.card.withAlpha (0.92f)); g.fillRoundedRectangle (R (plot.getX() + 2, yc - 20, w, 14), 3);
        text (g, fonts.mono (10.0f), s, R (plot.getX() + 6, yc - 19, w, 12), pal.thread);
    }

    // ---- readouts
    g.setColour (pal.paper);
    {
        const float w = 105, gap = 8.5f; R r (kRead.getX() + 16, kRead.getY() + 34, w, 100);
        text (g, fonts.semi (10.5f), "THE PEAKS BETWEEN THE SAMPLES", R (kRead.getX() + 16, kRead.getY() + 8, 400, 14), pal.muted, juce::Justification::centredLeft, 0.14f);
        readout (g, r, "IN", db (inHold), "true peak, dBTP", inHold > ceil); r.translate (w + gap, 0);
        readout (g, r, "OUT", db (outHold), "true peak, dBTP", outHold > ceil + 0.01f); r.translate (w + gap, 0);
        const int fx = proc.engine.report.fixes.load();
        readout (g, r, "FIXES", juce::String (fx), "click to reset", false); r.translate (w + gap, 0);
        const float deep = proc.engine.report.deepestDb.load(); const bool hot = fx > 0 && deep > 3.0f;   // past 3 dB: the stage before is too hot
        readout (g, r, "DEEPEST", fx > 0 ? juce::String::fromUTF8 ("\xe2\x88\x92") + juce::String (deep, 2) : juce::String ("-"), hot ? "limiter too hot?" : "dB, one fix", hot);
    }
    // ---- controls
    g.setColour (pal.card); g.fillRoundedRectangle (kCtl, 10); g.setColour (pal.line); g.drawRoundedRectangle (kCtl.reduced (0.5f), 10, 1);
    text (g, fonts.semi (10.5f), "SETTINGS", R (kCtl.getX() + 16, kCtl.getY() + 10, 200, 14), pal.muted, juce::Justification::centredLeft, 0.14f);
    knob (g, 0); knob (g, 1);
    toggle (g, rLink(), "LINK", proc.param ("link") > 0.5f);
    toggle (g, rDelta(), "DELTA", proc.param ("delta") > 0.5f);
    {   // latency, read like the knobs: value, then its name
        const int lat = proc.latencyNow(); const R col (rLink().getX(), kCtl.getY() + 96, rLink().getWidth(), 16);
        text (g, fonts.mono (13.0f), juce::String (1000.0 * lat / juce::jmax (1.0, proc.sampleRateNow()), 1) + " ms", col, pal.ink, juce::Justification::centred);
        text (g, fonts.semi (10.5f), "LATENCY", col.translated (0, 18).withHeight (14), pal.muted, juce::Justification::centred, 0.14f);
        text (g, fonts.mono (9.0f), juce::String (lat) + " smp", col.translated (0, 33).withHeight (12), pal.muted.withAlpha (0.8f), juce::Justification::centred);
    }

    // ---- help
    if (help)
    {
        const R h (28, 86, 764, 362);
        g.setColour (pal.ink.withAlpha (0.96f)); g.fillRoundedRectangle (h, 10);
        // term, text; an empty term continues the line above; both empty: a gap
        const char* lines[][2] = {
            { "", "STITCH repairs the peaks that hide between the samples (true peaks) and nothing else." },
            { "", "" },
            { "", "There is no limiter: every sample passes through untouched, bit for bit, except where a peak between two" },
            { "", "samples would go over CEILING. There, the few samples around it are turned down by a short, smooth dip," },
            { "", "just deep enough for that one peak. No release, no gain riding, nothing between the fixes." },
            { "", "" },
            { "CEILING", "The highest true peak let through. It aims 0.1 dB under it, so other meters agree." },
            { "", "Streaming: -1 dBTP (-2 if the master is louder than -14 LUFS). A club master: -0.2." },
            { "LENGTH", "How long each dip is. Short: the least touched. Long: the softest dip on very dense peaks." },
            { "LINK", "Both sides get the same dip, so the stereo image never moves (on by default)." },
            { "DELTA", "Hear only what STITCH takes away." },
            { "", "" },
            { "", "Put it last on the master, after the clipping and limiting. Give the limiter the same ceiling as here," },
            { "", "and switch its own true-peak mode off: the limiter takes the sample peaks, STITCH what lies between them." },
            { "", "A club (DJ) master can skip it: club players take inter-sample peaks in their stride." },
        };
        float y = h.getY() + 22; bool inTerms = false;
        for (auto& l : lines)
        {
            const juce::String term (l[0]), body = juce::String::fromUTF8 (l[1]);
            if (term.isNotEmpty()) inTerms = true; else if (body.isEmpty()) inTerms = false;
            const float x = h.getX() + 24 + (inTerms ? 96.0f : 0.0f);
            if (term.isNotEmpty()) text (g, fonts.semi (12.0f), term, R (h.getX() + 24, y, 90, 18), pal.paper, juce::Justification::centredLeft, 0.08f);
            text (g, fonts.body (12.5f), body, R (x, y, h.getRight() - 24 - x, 18), pal.paper.withAlpha (term.isNotEmpty() || ! inTerms ? 1.0f : 0.85f));
            y += body.isEmpty() ? 12.0f : 22.0f;
        }
    }
}

void UI::mouseDown (const juce::MouseEvent& e)
{
    const auto p = e.position; down = p; dragId = {};
    if (rHelp().contains (p)) { help = ! help; repaint(); return; }
    if (help) { help = false; repaint(); return; }
    if (rLink().contains (p)) { proc.setParam ("link", proc.param ("link") > 0.5f ? 0.0f : 1.0f); return; }
    if (rDelta().contains (p)) { proc.setParam ("delta", proc.param ("delta") > 0.5f ? 0.0f : 1.0f); return; }
    if (rFixes().contains (p)) { proc.resetCount(); lastFixes = 0; repaint(); return; }
    for (int k = 0; k < 2; ++k)
        if (rKnob (k).contains (p))
        {
            dragId = k == 0 ? "ceiling" : "length";
            auto* prm = proc.apvts.getParameter (dragId); prm->beginChangeGesture(); dragStart = prm->getValue();
        }
}
void UI::mouseDrag (const juce::MouseEvent& e)
{
    if (dragId.isEmpty()) return;
    auto* prm = proc.apvts.getParameter (dragId);
    const float sens = e.mods.isShiftDown() ? 1200.0f : 240.0f;
    prm->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, dragStart + (down.y - e.position.y) / sens));
}
void UI::mouseUp (const juce::MouseEvent&) { if (dragId.isNotEmpty()) proc.apvts.getParameter (dragId)->endChangeGesture(); dragId = {}; }
void UI::mouseDoubleClick (const juce::MouseEvent& e)
{
    for (int k = 0; k < 2; ++k)
        if (rKnob (k).contains (e.position)) { auto* prm = proc.apvts.getParameter (k == 0 ? "ceiling" : "length"); prm->setValueNotifyingHost (prm->getDefaultValue()); }
}
void UI::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    for (int k = 0; k < 2; ++k)
        if (rKnob (k).contains (e.position)) { auto* prm = proc.apvts.getParameter (k == 0 ? "ceiling" : "length"); prm->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, prm->getValue() + w.deltaY * 0.05f)); }
}
}

StitchEditor::StitchEditor (StitchProcessor& p) : AudioProcessorEditor (p), view (p)
{
    addAndMakeVisible (view);
    setResizable (true, true);
    if (auto* c = getConstrainer()) { c->setFixedAspectRatio ((double) sui::UI::kW / sui::UI::kH); c->setSizeLimits (sui::UI::kW / 2, sui::UI::kH / 2, sui::UI::kW * 2, sui::UI::kH * 2); }
    setSize (sui::UI::kW, sui::UI::kH);
}
void StitchEditor::resized()
{
    const float s = (float) getWidth() / sui::UI::kW;
    view.setTransform (juce::AffineTransform::scale (s));
    view.setBounds (0, 0, sui::UI::kW, sui::UI::kH);
}
