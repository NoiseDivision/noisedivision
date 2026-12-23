#include "PluginEditor.h"
#include "VerdictLogo.h"
#include "BinaryData.h"

namespace
{
using R = juce::Rectangle<float>;
const R kMapCard { 20, 74, 694, 372 }, kPlot { 78, 124, 614, 262 }, kAnCard { 20, 458, 694, 64 }, kBotCard { 20, 534, 694, 210 }, kCards { 728, 98, 372, 592 };
const R kHelp { 1018, 15, 30, 30 }, kDark { 958, 16, 52, 28 }, kUndo { 890, 15, 60, 30 }, kAB { 822, 15, 60, 30 }, kNext { 784, 15, 30, 30 }, kTrack { 586, 15, 190, 30 }, kPrev { 548, 15, 30, 30 };
const R kTabMap { 462, 84, 84, 26 }, kTabSpec { 552, 84, 74, 26 }, kTabBal { 632, 84, 68, 26 }, kHear { 34, 470, 150, 40 }, kDrop { 196, 470, 318, 40 };
const R kLine { 34, 592, 300, 26 }, kLineBal { 300, 546, 222, 22 }, kBalOn { 34, 700, 150, 30 }, kBalLow { 194, 700, 170, 30 }, kRemoved { 536, 550, 164, 34 }, kCompare { 536, 592, 164, 34 }, kGuard { 536, 634, 164, 34 };
const R kBtn[4] = { { 728, 704, 88, 34 }, { 822, 704, 88, 34 }, { 916, 704, 96, 34 }, { 1018, 704, 82, 34 } };
const float kFLo = 40.0f, kFHi = 16000.0f;
// the track type drawer: opens under the track type box
const float kRowH = 34.0f; const R kDrawer { 586, 49, 330, 9 * kRowH + 10 };
const char* kTrackHint[9] = { "the whole song: cuts, and the tone against tonal balance", "only narrow things count: vowels are broad", "looks up to 3 kHz", "resonances of the instrument and the room", "resonances of the instrument and the room",
                              "expects hits: rings after them get a tail-only cut", "expects hits, from 100 Hz up", "expects hits: rings after them get a tail-only cut", "from 200 Hz up: cymbal tones and room" };
struct Knob { R r; const char* id; const char* name; float lo, hi; };
const Knob kKnobs[4] = { { { 34, 598, 232, 20 }, "balAmount", "VERDICTS", 0, 150 }, { { 290, 598, 232, 20 }, "balEase", "EASE", 0, 100 }, { { 34, 652, 232, 20 }, "balLift", "LIFT", 0, 100 }, { { 290, 652, 232, 20 }, "balTilt", "TILT", -100, 100 } };
juce::String U (const char* utf8) { return juce::String::fromUTF8 (utf8); }
juce::String hzText (double f) { return f >= 1000.0 ? juce::String (f / 1000.0, 2) + " kHz" : juce::String ((int) std::lround (f)) + " Hz"; }
juce::String noteText (double f)
{
    static const char* n[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; const double m = 69.0 + 12.0 * std::log2 (f / 440.0); const int r = (int) std::lround (m), c = (int) std::lround ((m - r) * 100.0);
    return juce::String (n[((r % 12) + 12) % 12]) + juce::String (r / 12 - 1) + (c == 0 ? juce::String() : (c > 0 ? juce::String (" +") : U (" \xe2\x88\x92")) + juce::String (std::abs (c)) + " ct");
}
juce::String clockText (double s) { const int t = (int) std::floor (std::max (0.0, s)); return juce::String (t / 60) + ":" + juce::String (t % 60).paddedLeft ('0', 2); }
juce::String dbText (double d, int places = 1) { const double k = std::pow (10.0, places), r = std::round (d * k) / k; return (r < 0 ? U ("\xe2\x88\x92") : juce::String()) + juce::String (std::abs (r), places) + " dB"; }
const char* modeName (int m) { return m == 1 ? "TAIL ONLY" : m == 2 ? "STEADY" : "WHEN IT RINGS"; }
}

VerdictEditor::VerdictEditor (VerdictProcessor& proc) : AudioProcessorEditor (proc), p (proc)
{
    tfSans[0] = juce::Typeface::createSystemTypefaceFor (BinaryData::InterMedium_ttf, BinaryData::InterMedium_ttfSize); tfSans[1] = juce::Typeface::createSystemTypefaceFor (BinaryData::InterSemiBold_ttf, BinaryData::InterSemiBold_ttfSize);
    tfSans[2] = juce::Typeface::createSystemTypefaceFor (BinaryData::InterBold_ttf, BinaryData::InterBold_ttfSize);
    tfMono[0] = juce::Typeface::createSystemTypefaceFor (BinaryData::JetBrainsMonoMedium_ttf, BinaryData::JetBrainsMonoMedium_ttfSize); tfMono[1] = juce::Typeface::createSystemTypefaceFor (BinaryData::JetBrainsMonoSemiBold_ttf, BinaryData::JetBrainsMonoSemiBold_ttfSize);
    for (int i = 0; i < verdict::kLogoParts; ++i) logo.addPath (juce::Drawable::parseSVGPath (verdict::kLogoPath[i])); logo.setUsingNonZeroWinding (false);
    fft.init (4096); fbuf.resize (4096); specIn.assign (512, -120.0f); specOut.assign (512, -120.0f);
    const double s = juce::jlimit (0.75, 2.0, (double) p.apvts.state.getProperty ("uiScale", 1.0));
    setOpaque (true); setWantsKeyboardFocus (true); setResizable (true, true); getConstrainer()->setFixedAspectRatio ((double) kW / kH); setResizeLimits (840, 570, 2240, 1520);
    setSize ((int) std::lround (kW * s), (int) std::lround (kH * s)); ready = true; view = juce::jlimit (0, 2, (int) p.apvts.state.getProperty ("view", 0)); items = p.items(); tone = p.toneItems(); startTimerHz (24);
}
VerdictEditor::~VerdictEditor() { stopTimer(); p.cutter.hear.store (0); }      // closing the window ends any listening-in
void VerdictEditor::resized() { if (ready) p.apvts.state.setProperty ("uiScale", (double) getWidth() / kW, nullptr); }

VerdictEditor::Pal VerdictEditor::pal() const
{
    using C = juce::Colour;
    return p.darkLook() ? Pal { C (0xff121210), C (0xff1c1b18), C (0xff34312b), C (0xff4a463e), C (0xffefebdf), C (0xffaba597), C (0xff161512), C (0xff2a2823), C (0xffff7466), C (0xff1a0e0c), C (0xffe3b65a) }
                        : Pal { C (0xffe9e4d8), C (0xfffbf9f3), C (0xffd3ccbc), C (0xffb9b1a0), C (0xff1c1b19), C (0xff5b564d), C (0xfff4f0e6), C (0xffddd6c7), C (0xffb3261e), C (0xffffffff), C (0xff7a4e00) };
}
juce::Font VerdictEditor::sans (float h, int w) const { return juce::Font (juce::FontOptions (tfSans[juce::jlimit (0, 2, w)]).withHeight (h)); }
juce::Font VerdictEditor::mono (float h, int w) const { return juce::Font (juce::FontOptions (tfMono[juce::jlimit (0, 1, w)]).withHeight (h)); }

std::vector<int> VerdictEditor::order() const
{
    std::vector<int> o ((size_t) items.size()); for (int i = 0; i < (int) o.size(); ++i) o[(size_t) i] = i;
    std::stable_sort (o.begin(), o.end(), [this] (int a, int b) { const bool ca = p.isCut (items[(size_t) a]), cb = p.isCut (items[(size_t) b]); return ca != cb ? ca : items[(size_t) a].e.confidence > items[(size_t) b].e.confidence; });
    return o;
}

void VerdictEditor::timerCallback()
{
    if (p.verdictCount() != seenVerdict) { seenVerdict = p.verdictCount(); items = p.items(); selected = juce::jlimit (0, std::max (0, (int) items.size() - 1), selected); selSet = { selected }; }
    else items = p.items();
    tone = p.toneItems(); toneSel = juce::jlimit (0, std::max (0, (int) tone.size() - 1), toneSel); for (auto it = toneSet.begin(); it != toneSet.end();) if (*it >= (int) tone.size()) it = toneSet.erase (it); else ++it; if (toneSet.empty()) toneSet = { toneSel };
    if (view == 1) updateSpectrum();
    repaint();
}

void VerdictEditor::updateSpectrum()
{
    const int at = p.scopePos.load(); const double sr = p.rate();
    for (int pass = 0; pass < 2; ++pass)
    {
        const float* src = pass == 0 ? p.scopeIn : p.scopeOut; auto& dst = pass == 0 ? specIn : specOut;
        for (int i = 0; i < 4096; ++i) { const float w = 0.5f - 0.5f * std::cos (6.2831853f * (float) i / 4096.0f); fbuf[(size_t) i] = { src[(at + i) & (VerdictProcessor::kScope - 1)] * w, 0.0f }; }
        fft.run (fbuf);
        for (int x = 0; x < 512; ++x)
        {
            const double f0 = kFLo * std::pow ((double) kFHi / kFLo, x / 512.0), f1 = kFLo * std::pow ((double) kFHi / kFLo, (x + 1) / 512.0), b0 = f0 * 4096.0 / sr, b1 = f1 * 4096.0 / sr; float m = 0;
            if (b1 - b0 < 1.0) { const double bc = 0.5 * (b0 + b1); const int k = juce::jlimit (1, 2046, (int) bc); const float t = (float) juce::jlimit (0.0, 1.0, bc - k); m = (1.0f - t) * std::norm (fbuf[(size_t) k]) + t * std::norm (fbuf[(size_t) k + 1]); }      // between two bins: a straight line
            else for (int k = juce::jlimit (1, 2047, (int) b0); k <= juce::jlimit (1, 2047, (int) b1); ++k) m = std::max (m, std::norm (fbuf[(size_t) k]));
            const float db = 10.0f * std::log10 (m / (1024.0f * 1024.0f) + 1e-12f);
            dst[(size_t) x] = db > dst[(size_t) x] ? db : dst[(size_t) x] + 0.25f * (db - dst[(size_t) x]);
        }
    }
}

void VerdictEditor::button (juce::Graphics& g, const Pal& c, R r, const juce::String& text, bool on, bool accent) const
{
    g.setColour (accent ? c.acc : on ? c.ink : c.card); g.fillRoundedRectangle (r, 3.0f); g.setColour (accent ? c.acc : on ? c.ink : c.edge); g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
    g.setColour (accent ? c.onAcc : on ? c.card : c.ink); g.setFont (mono (11.0f, 1)); g.drawFittedText (text, r.toNearestInt().reduced (4, 0), juce::Justification::centred, 1, 0.8f);
}

void VerdictEditor::paint (juce::Graphics& g)
{
    const auto c = pal(); g.fillAll (c.ground); const float s = (float) getWidth() / (float) kW; g.addTransform (juce::AffineTransform::scale (s));
    drawHeader (g, c);
    // the main display
    g.setColour (c.card); g.fillRoundedRectangle (kMapCard, 4.0f); g.setColour (c.line); g.drawRoundedRectangle (kMapCard.reduced (0.5f), 4.0f, 1.0f);
    g.setColour (c.muted); g.setFont (mono (11.0f, 1)); g.drawText (view == 0 ? "WHERE IT RINGS" : view == 1 ? "RIGHT NOW" : "THE BALANCE", R (34, 86, 110, 22), juce::Justification::centredLeft);
    g.setFont (sans (12.0f)); g.drawFittedText (view == 0 ? "Each bar is a resonance, where it lives in the song." : view == 1 ? "The sound now. Red is what the cuts take away." : "What the balance stage is doing to the tone now.", juce::Rectangle<int> (142, 86, 314, 22), juce::Justification::centredLeft, 1, 0.8f);
    button (g, c, kTabMap, "SONG MAP", view == 0); button (g, c, kTabSpec, "SPECTRUM", view == 1); button (g, c, kTabBal, "BALANCE", view == 2);
    if (view == 0) drawMap (g, c, kPlot); else if (view == 1) drawSpectrum (g, c, kPlot); else drawBalance (g, c, kPlot);
    // hearing the song
    g.setColour (c.card); g.fillRoundedRectangle (kAnCard, 4.0f); g.setColour (c.line); g.drawRoundedRectangle (kAnCard.reduced (0.5f), 4.0f, 1.0f);
    button (g, c, kHear, p.isHearing() ? "STOP LISTENING" : "HEAR THE SONG", false, true);
    { g.setColour (dropHover ? c.ink : c.edge); juce::Path d; d.addRoundedRectangle (kDrop.reduced (0.75f), 3.0f); const float dash[2] = { 5.0f, 4.0f }; juce::Path dd; juce::PathStrokeType (1.5f).createDashedStroke (dd, d, dash, 2); g.fillPath (dd);
      if (p.isReadingFile()) { g.setColour (c.ink.withAlpha (0.14f)); g.fillRoundedRectangle (kDrop.reduced (2.0f).withWidth ((kDrop.getWidth() - 4.0f) * p.fileProgress()), 2.0f); }
      g.setColour (c.muted); g.setFont (sans (12.0f)); g.drawText (p.isReadingFile() ? "reading the bounce..." : "or drop a bounce of the song here: most exact", kDrop, juce::Justification::centred); }
    { const auto note = p.sourceNote(); g.setColour (c.ink); g.setFont (sans (12.0f)); g.drawFittedText (note.isEmpty() ? juce::String ("Nothing heard yet.") : note, juce::Rectangle<int> (526, 466, 176, 30), juce::Justification::centredLeft, 2, 0.85f);
      g.setColour (c.muted); g.drawText (p.songLength() > 1.0 ? "The map covers " + clockText (p.songLength()) + "." : juce::String ("Play it through once."), R (526, 496, 176, 18), juce::Justification::centredLeft); }
    drawBottom (g, c); if (view == 2) drawToneCards (g, c); else drawCards (g, c);
    if (drawer) drawDrawer (g, c);
    if (help && ! drawer) drawTip (g, c);
}
void VerdictEditor::drawDrawer (juce::Graphics& g, const Pal& c)
{
    g.setColour (juce::Colours::black.withAlpha (0.18f)); g.fillRoundedRectangle (kDrawer.translated (0, 3), 5.0f);
    g.setColour (c.card); g.fillRoundedRectangle (kDrawer, 4.0f); g.setColour (c.ink); g.drawRoundedRectangle (kDrawer.reduced (0.5f), 4.0f, 1.0f);
    const auto names = VerdictProcessor::trackTypes(); const int cur = (int) p.param ("track");
    for (int i = 0; i < names.size(); ++i)
    {
        const R row (kDrawer.getX() + 5, kDrawer.getY() + 5 + kRowH * (float) i, kDrawer.getWidth() - 10, kRowH);
        if (i == cur) { g.setColour (c.ink); g.fillRoundedRectangle (row.reduced (0, 1), 3.0f); }
        g.setColour (i == cur ? c.card : c.ink); g.setFont (mono (12.0f, 1)); g.drawText (names[i], row.withTrimmedLeft (10).withWidth (96), juce::Justification::centredLeft);
        g.setColour (i == cur ? c.card.withAlpha (0.8f) : c.muted); g.setFont (sans (11.0f)); g.drawFittedText (kTrackHint[i], row.withTrimmedLeft (108).withTrimmedRight (6).toNearestInt(), juce::Justification::centredLeft, 2, 0.8f);
        if (i > 0 && i != cur && i - 1 != cur) { g.setColour (c.line); g.fillRect (R (row.getX() + 6, row.getY(), row.getWidth() - 12, 1.0f)); }
    }
}

void VerdictEditor::drawHeader (juce::Graphics& g, const Pal& c)
{
    g.setColour (c.line); g.fillRect (R (0, 59.5f, (float) kW, 1.0f));
    { const float h = 31.0f, k = h / verdict::kLogoH; g.setColour (c.ink); g.fillPath (logo, juce::AffineTransform::scale (k).translated (20.0f, 14.5f)); g.setColour (c.muted); g.setFont (mono (11.0f)); g.drawText ("CASE FILE", R (20.0f + verdict::kLogoW * k + 12.0f, 20, 90, 22), juce::Justification::centredLeft); }
    g.setColour (c.muted); g.setFont (mono (11.0f, 1)); g.drawText ("TRACK TYPE", R (430, 15, 110, 30), juce::Justification::centredRight);
    button (g, c, kPrev, "<", false); button (g, c, kNext, ">", false);
    g.setColour (c.card); g.fillRoundedRectangle (kTrack, 4.0f); g.setColour (c.line); g.drawRoundedRectangle (kTrack.reduced (0.5f), 4.0f, 1.0f); g.setColour (c.ink); g.setFont (mono (12.0f, 1)); g.drawText (VerdictProcessor::trackTypes()[(int) p.param ("track")], kTrack, juce::Justification::centred);
    { juce::Path v; const float x = kTrack.getRight() - 18, y = kTrack.getCentreY() + (drawer ? 2.0f : -2.0f), d = drawer ? -4.0f : 4.0f; v.startNewSubPath (x - 4, y); v.lineTo (x, y + d); v.lineTo (x + 4, y); g.setColour (c.muted); g.strokePath (v, juce::PathStrokeType (1.5f)); }
    button (g, c, kAB, p.onB() ? "a | B" : "A | b", false); button (g, c, kUndo, "UNDO", false); button (g, c, kHelp, "?", help);
    g.setColour (c.map); g.fillRoundedRectangle (kDark, 14.0f); g.setColour (c.edge); g.drawRoundedRectangle (kDark.reduced (0.5f), 14.0f, 1.0f); g.setColour (c.ink); g.fillEllipse (kDark.getX() + (p.darkLook() ? 28.0f : 4.0f), kDark.getY() + 4.0f, 20.0f, 20.0f);
    g.setColour (c.muted); g.setFont (mono (11.0f)); g.drawText ("v" JucePlugin_VersionString, R (1052, 15, 52, 30), juce::Justification::centredRight);
}

void VerdictEditor::drawMap (juce::Graphics& g, const Pal& c, R r)
{
    plot = r; g.setColour (c.map); g.fillRect (r); g.setColour (c.line); g.drawRect (r, 1.0f);
    auto fy = [&] (double f) { return r.getBottom() - r.getHeight() * (float) (std::log (f / kFLo) / std::log ((double) kFHi / kFLo)); };
    double len = std::max (10.0, p.songLength()); for (auto& it : items) for (auto& s : it.e.sections) len = std::max (len, (double) s.to);
    auto tx = [&] (double t) { return r.getX() + r.getWidth() * (float) (t / len); };
    g.setFont (mono (10.0f)); const double hz[8] = { 50, 100, 200, 500, 1000, 2000, 5000, 10000 }; const char* hn[8] = { "50", "100", "200", "500", "1k", "2k", "5k", "10k" };
    for (int i = 0; i < 8; ++i) { g.setColour (c.grid); g.fillRect (R (r.getX(), fy (hz[i]), r.getWidth(), 1.0f)); g.setColour (c.muted); g.drawText (hn[i], R (r.getX() - 44, fy (hz[i]) - 7, 38, 14), juce::Justification::centredRight); }
    const double step = len > 400 ? 60 : len > 150 ? 30 : len > 60 ? 15 : 5; for (double t = 0; t < len; t += step) { g.setColour (c.grid); g.fillRect (R (tx (t), r.getY(), 1.0f, r.getHeight())); g.setColour (c.muted); g.drawText (clockText (t), R (tx (t) + 3, r.getY() - 15, 50, 13), juce::Justification::centredLeft); }
    mapHits.clear(); const auto ord = order();
    for (int n = 0; n < (int) ord.size(); ++n)
    {
        const int i = ord[(size_t) n]; const auto& it = items[(size_t) i]; const bool cut = p.isCut (it); const float y = fy (it.e.freq); bool first = true;
        for (auto& s : it.e.sections)
        {
            const R b (tx (s.from), y - 4.0f, std::max (4.0f, tx (s.to) - tx (s.from)), 8.0f); mapHits.push_back ({ b.expanded (2.0f, 5.0f), i });
            if (cut) { g.setColour (c.acc.withAlpha (juce::jlimit (0.45f, 1.0f, it.e.confidence))); g.fillRoundedRectangle (b, 2.0f); }
            else { juce::Path o, d; o.addRoundedRectangle (b.reduced (0.75f), 2.0f); const float dash[2] = { 4.0f, 3.0f }; juce::PathStrokeType (1.5f).createDashedStroke (d, o, dash, 2); g.setColour (c.muted); g.fillPath (d); }
            if (isSel (i)) { g.setColour (c.ink); g.drawRoundedRectangle (b.expanded (2.5f, 3.0f), 3.0f, 1.5f); }
            if (first && (cut || isSel (i))) { const R tag (b.getX() + 2 + 16.0f * (float) (n % 8), y - 20, 14, 13); g.setColour (c.map); g.fillRect (tag); g.setColour (c.ink); g.setFont (mono (11.0f, 1)); g.drawText (juce::String::charToString ((juce::juce_wchar) ('A' + n)), tag, juce::Justification::centred); } first = false;
        }
    }
    if (items.empty()) { g.setColour (c.muted); g.setFont (sans (13.0f)); g.drawFittedText (p.verdictCount() > 0 && p.songLength() > 1.0 ? "Nothing worth cutting was found." : "No verdict yet. Press HEAR THE SONG and play it from start to end, or drop a bounce of it below.", r.reduced (60, 40).toNearestInt(), juce::Justification::centred, 3); }
    const double pos = p.positionNow(); if (pos >= 0 && pos <= len && p.songLength() > 1.0) { g.setColour (c.ink); g.fillRect (R (tx (pos) - 0.75f, r.getY() - 4, 1.5f, r.getHeight() + 8)); juce::Path t; t.addTriangle (tx (pos) - 5, r.getY() - 4, tx (pos) + 5, r.getY() - 4, tx (pos), r.getY() + 3); g.fillPath (t); }
    // legend
    const float ly = 398; g.setFont (sans (12.0f)); g.setColour (c.acc); g.fillRoundedRectangle (R (78, ly + 5, 22, 8), 2.0f); g.setColour (c.muted); g.drawText ("being cut", R (106, ly, 70, 18), juce::Justification::centredLeft);
    { juce::Path o, d; o.addRoundedRectangle (R (180.75f, ly + 5.75f, 20.5f, 6.5f), 2.0f); const float dash[2] = { 4.0f, 3.0f }; juce::PathStrokeType (1.5f).createDashedStroke (d, o, dash, 2); g.fillPath (d); }
    g.drawText ("left alone", R (208, ly, 70, 18), juce::Justification::centredLeft); g.drawText ("Fainter means less sure.", R (290, ly, 180, 18), juce::Justification::centredLeft);
    g.setFont (mono (11.0f)); g.drawText (clockText (pos) + " / " + clockText (len), R (560, ly, 132, 18), juce::Justification::centredRight);
}

void VerdictEditor::drawSpectrum (juce::Graphics& g, const Pal& c, R r)
{
    plot = r; g.setColour (c.map); g.fillRect (r); g.setColour (c.line); g.drawRect (r, 1.0f);
    auto fx = [&] (double f) { return r.getX() + r.getWidth() * (float) (std::log (f / kFLo) / std::log ((double) kFHi / kFLo)); };
    auto dy = [&] (float db) { return juce::jlimit (r.getY(), r.getBottom(), r.getY() + 44.0f + (r.getHeight() - 44.0f) * (-db - 6.0f) / 84.0f); };
    g.setFont (mono (10.0f)); const double hz[8] = { 50, 100, 200, 500, 1000, 2000, 5000, 10000 }; const char* hn[8] = { "50", "100", "200", "500", "1k", "2k", "5k", "10k" };
    for (int i = 0; i < 8; ++i) { g.setColour (c.grid); g.fillRect (R (fx (hz[i]), r.getY(), 1.0f, r.getHeight())); g.setColour (c.muted); g.drawText (hn[i], R (fx (hz[i]) - 20, r.getBottom() + 2, 40, 12), juce::Justification::centred); }
    for (float db = -20; db >= -80; db -= 20) { g.setColour (c.grid); g.fillRect (R (r.getX(), dy (db), r.getWidth(), 1.0f)); g.setColour (c.muted); g.drawText (U ("\xe2\x88\x92") + juce::String ((int) -db), R (r.getX() - 44, dy (db) - 7, 38, 14), juce::Justification::centredRight); }
    juce::Path out, removed; const float w = r.getWidth() / 512.0f;
    for (int x = 0; x < 512; ++x) { const float px = r.getX() + (x + 0.5f) * w, y = dy (specOut[(size_t) x]); if (x == 0) out.startNewSubPath (px, y); else out.lineTo (px, y); if (specIn[(size_t) x] > specOut[(size_t) x] + 0.4f) removed.addRectangle (px - w * 0.5f, dy (specIn[(size_t) x]), w + 0.3f, y - dy (specIn[(size_t) x])); }
    juce::Path fill = out; fill.lineTo (r.getRight(), r.getBottom()); fill.lineTo (r.getX(), r.getBottom()); fill.closeSubPath();
    g.setColour (c.ink.withAlpha (0.16f)); g.fillPath (fill); g.setColour (c.acc); g.fillPath (removed); g.setColour (c.ink); g.strokePath (out, juce::PathStrokeType (1.5f));
    // what the cuts are doing now, and a flag for every exhibit
    g.setColour (c.muted); g.setFont (mono (9.5f)); g.drawText ("WHAT THE CUTS ARE DOING NOW", R (r.getX() + 4, r.getY() - 15, 220, 13), juce::Justification::centredLeft);
    juce::Path curve; for (int x = 0; x <= 512; ++x) { const double f = kFLo * std::pow ((double) kFHi / kFLo, x / 512.0); double d = 0; for (int i = 0; i < (int) items.size() && i < verdict::kMaxCuts; ++i) { const double cd = -p.cutter.meters.cutDb[i].load(); if (cd > 0.05) { const double o = std::log2 (f / items[(size_t) i].e.freq) * std::min (60.0f, std::max (6.0f, items[(size_t) i].e.q)) * 1.4; d += cd / (1.0 + o * o); } } const float px = r.getX() + x * w, y = r.getY() + 12.0f + (float) d * 2.6f; if (x == 0) curve.startNewSubPath (px, y); else curve.lineTo (px, y); }
    g.setColour (c.acc); g.strokePath (curve, juce::PathStrokeType (2.0f));
    mapHits.clear(); const auto ord = order();
    for (int n = (int) ord.size() - 1; n >= 0; --n)      // the most sure on top
    {
        const int i = ord[(size_t) n]; const auto& it = items[(size_t) i]; if (it.e.freq < kFLo || it.e.freq > kFHi) continue; const bool cut = p.isCut (it), now = i < verdict::kMaxCuts && p.cutter.meters.cutDb[i].load() < -0.3f;
        const float x = fx (it.e.freq); const R flag (x - 9, r.getY() + 44, 18, 15); mapHits.push_back ({ flag.expanded (3.0f), i }); const juce::String letter = juce::String::charToString ((juce::juce_wchar) ('A' + n));
        if (now) { g.setColour (c.ink); g.fillRect (R (x - 0.5f, flag.getBottom(), 1.0f, std::max (0.0f, dy (specIn[(size_t) juce::jlimit (0, 511, (int) ((x - r.getX()) / w))]) - flag.getBottom() - 4))); g.fillRoundedRectangle (flag, 2.0f); g.setColour (c.card); }
        else { g.setColour (c.map); g.fillRoundedRectangle (flag, 2.0f); juce::Path o; o.addRoundedRectangle (flag.reduced (0.75f), 2.0f); g.setColour (c.muted); if (cut) g.strokePath (o, juce::PathStrokeType (1.5f)); else { juce::Path d; const float dash[2] = { 3.0f, 2.0f }; juce::PathStrokeType (1.5f).createDashedStroke (d, o, dash, 2); g.fillPath (d); } }
        g.setFont (mono (11.0f, 1)); g.drawText (letter, flag, juce::Justification::centred); if (isSel (i)) { g.setColour (c.ink); g.drawRoundedRectangle (flag.expanded (2.5f), 3.0f, 1.5f); }
    }
    const float ly = 398; g.setFont (sans (12.0f)); g.setColour (c.acc); g.fillRoundedRectangle (R (78, ly + 5, 22, 8), 2.0f); g.setColour (c.muted); g.drawText ("removed", R (106, ly, 70, 18), juce::Justification::centredLeft);
    g.drawText ("A filled flag: ringing and being cut now. An outlined one: not at this moment.", R (176, ly, 420, 18), juce::Justification::centredLeft);
    g.setFont (mono (11.0f)); g.drawText (clockText (p.positionNow()), R (600, ly, 92, 18), juce::Justification::centredRight);
}

void VerdictEditor::drawBottom (juce::Graphics& g, const Pal& c)
{
    g.setColour (c.card); g.fillRoundedRectangle (kBotCard, 4.0f); g.setColour (c.line); g.drawRoundedRectangle (kBotCard.reduced (0.5f), 4.0f, 1.0f);
    if (view == 2) drawBalanceControls (g, c); else
    {
    const float line = p.param ("line"); int pass = 0; for (auto& it : items) pass += p.isCut (it);
    g.setColour (c.muted); g.setFont (mono (11.0f, 1)); g.drawText ("CUT WHEN AT LEAST", R (34, 554, 180, 20), juce::Justification::centredLeft);
    g.setColour (c.ink); g.setFont (mono (16.0f, 1)); g.drawText (juce::String ((int) line) + " %", R (214, 552, 84, 22), juce::Justification::centredRight); g.setColour (c.muted); g.setFont (mono (11.0f)); g.drawText ("SURE", R (300, 554, 40, 20), juce::Justification::centredLeft);
    { const float t = (line - 30.0f) / 69.0f, x = kLine.getX() + kLine.getWidth() * t, y = kLine.getCentreY(); g.setColour (c.line); g.fillRoundedRectangle (R (kLine.getX(), y - 2, kLine.getWidth(), 4), 2.0f); g.setColour (c.ink); g.fillRoundedRectangle (R (x, y - 2, kLine.getRight() - x, 4), 2.0f); g.fillEllipse (x - 9, y - 9, 18, 18); }
    g.setColour (c.muted); g.setFont (sans (12.0f)); g.drawFittedText (items.empty() ? juce::String ("No exhibits yet.") : juce::String (pass) + " of " + juce::String ((int) items.size()) + " exhibits pass. The others are shown but not touched.", juce::Rectangle<int> (34, 626, 310, 34), juce::Justification::topLeft, 2);
    g.setFont (sans (11.5f)); g.drawFittedText ("The line is 15 points lower above 4 kHz and up to 12 higher in the low end.", juce::Rectangle<int> (34, 664, 310, 30), juce::Justification::topLeft, 2);
    g.setFont (mono (11.0f, 1)); g.drawText ("WHAT THE CUTS COST", R (366, 554, 160, 20), juce::Justification::centredLeft);
    g.setColour (c.ink); g.setFont (mono (22.0f, 1)); g.drawText (dbText (p.cutter.meters.worstCostDb.load()), R (366, 578, 160, 30), juce::Justification::centredLeft);
    g.setColour (c.muted); g.setFont (sans (12.0f)); g.drawFittedText ("of the level, at their strongest moment so far. Now: " + dbText (p.cutter.meters.totalCostDb.load()) + ".", juce::Rectangle<int> (366, 612, 156, 50), juce::Justification::topLeft, 3);
    }
    button (g, c, kRemoved, "HEAR WHAT IS REMOVED", p.cutter.hear.load() == 1); button (g, c, kCompare, "BYPASS, LEVEL-MATCHED", p.param ("compare") > 0.5f);
    const bool guard = p.param ("guard") > 0.5f; button (g, c, kGuard, guard ? "PEAK GUARD  " + dbText (p.cutter.guardWork.load(), 2) : juce::String ("PEAK GUARD: OFF"), guard);
    g.setColour (c.muted); g.setFont (sans (11.5f)); g.drawFittedText ("Peaks: in " + juce::String (juce::Decibels::gainToDecibels (p.cutter.meters.inPeak.load(), -99.0f), 1) + ", out " + juce::String (juce::Decibels::gainToDecibels (p.cutter.meters.outPeak.load(), -99.0f), 1) + " dBFS", juce::Rectangle<int> (536, 676, 164, 18), juce::Justification::centredLeft, 1);
}

void VerdictEditor::drawCards (juce::Graphics& g, const Pal& c)
{
    const auto ord = order(); int cutCount = 0; for (auto& it : items) cutCount += p.isCut (it);
    g.setColour (c.muted); g.setFont (mono (11.0f, 1)); g.drawText ("EXHIBITS", R (728, 74, 100, 18), juce::Justification::centredLeft);
    g.setFont (sans (12.0f)); g.drawText (juce::String ((int) items.size()) + U (" found \xc2\xb7 ") + juce::String (cutCount) + (selSet.size() > 1 ? U (" cut \xc2\xb7 ") + juce::String ((int) selSet.size()) + " selected" : U (" cut \xc2\xb7 most sure first")), R (828, 74, 272, 18), juce::Justification::centredRight);
    cardHits.clear(); depthHits.clear(); g.saveState(); g.reduceClipRegion (kCards.toNearestInt()); float y = kCards.getY() - scroll; bool divided = false;
    for (int n = 0; n < (int) ord.size(); ++n)
    {
        const int i = ord[(size_t) n]; const auto& it = items[(size_t) i]; const bool cut = p.isCut (it);
        if (! cut && ! divided)
        {
            divided = true; const juce::String t = "BELOW THE LINE: NOT ENOUGH EVIDENCE"; g.setFont (mono (11.0f, 1)); const float tw = 264.0f; g.setColour (c.ink);
            g.fillRect (R (728, y + 9, (372 - tw) / 2 - 6, 1.5f)); g.fillRect (R (728 + (372 + tw) / 2 + 6, y + 9, (372 - tw) / 2 - 6, 1.5f)); g.drawText (t, R (728 + (372 - tw) / 2, y, tw, 20), juce::Justification::centred); y += 26;
        }
        const bool mine = cut && it.choice == 1;         // CUT: ON: the depth is the user's to set
        const float h = mine ? 102.0f : cut ? 82.0f : 66.0f; const R r (728, y, 372, h); cardHits.push_back ({ r, i });
        if (cut) { g.setColour (c.card); g.fillRoundedRectangle (r, 3.0f); g.setColour (isSel (i) ? c.ink : c.line); g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f); }
        else { juce::Path o, d; o.addRoundedRectangle (r.reduced (0.5f), 3.0f); const float dash[2] = { 4.0f, 3.0f }; juce::PathStrokeType (1.0f).createDashedStroke (d, o, dash, 2); g.setColour (i == selected ? c.ink : c.edge); g.fillPath (d); }
        if (isSel (i)) { g.setColour (c.ink); g.fillRect (R (r.getX(), r.getY() + 2, i == selected ? 4.0f : 3.0f, h - 4)); }
        const auto main = cut ? c.ink : c.muted; g.setColour (main); g.setFont (mono (12.0f, 1)); g.drawText (juce::String::charToString ((juce::juce_wchar) ('A' + n)), R (r.getX() + 12, y + 8, 16, 18), juce::Justification::centredLeft);
        g.setFont (mono (15.0f, 1)); const juce::String f = hzText (it.e.freq); g.drawText (f, R (r.getX() + 34, y + 7, 110, 20), juce::Justification::centredLeft);
        g.setColour (c.muted); g.setFont (mono (11.0f)); g.drawText (noteText (it.e.freq), R (r.getX() + 34 + 9.2f * (float) f.length() + 8, y + 9, 100, 18), juce::Justification::centredLeft);
        const int pc = (int) std::lround (it.e.confidence * 100.0f); const juce::String word = pc >= 90 ? "SURE" : pc >= 60 ? "LIKELY" : "UNSURE"; const auto tone = ! cut ? c.muted : pc >= 90 ? c.acc : c.likely; const R st (r.getRight() - 12 - 96, y + 8, 96, 18);
        g.setColour (tone); g.drawRoundedRectangle (st.reduced (0.75f), 2.0f, 1.5f); g.setFont (mono (11.0f, 1)); g.drawText (juce::String (pc) + " % " + word, st, juce::Justification::centred);
        g.setColour (main); g.setFont (sans (12.0f)); g.drawFittedText (juce::String (juce::CharPointer_UTF8 (it.e.reason.c_str())), juce::Rectangle<int> ((int) r.getX() + 34, (int) y + 29, 326, 30), juce::Justification::topLeft, 2, 0.85f);
        if (cut)
        {
            g.setColour (c.muted); g.setFont (mono (11.0f)); g.drawText (juce::String (modeName (p.modeOf (it))) + (it.follow ? U (" \xc2\xb7 FOLLOW") : juce::String()) + (it.choice == 1 ? U (" \xc2\xb7 YOUR CHOICE") : juce::String()), R (r.getX() + 34, y + 61, 220, 16), juce::Justification::centredLeft);
            g.setColour (c.ink); g.drawText (i < verdict::kMaxCuts ? "costs " + dbText (p.cutter.meters.costDb[i].load()) : juce::String(), R (r.getRight() - 132, y + 61, 120, 16), juce::Justification::centredRight);
            if (mine)
            {   // the depth: drag up or down, double-click to type, Ctrl / Cmd-click for the verdict's own
                const R box (r.getX() + 34, y + 79, 200, 18); depthHits.push_back ({ box, i });
                const bool own = it.depth >= 0; const float d = p.depthOf (it);
                g.setColour (own ? c.ink : c.line); g.drawRoundedRectangle (box.reduced (0.5f), 2.0f, 1.0f);
                g.setColour (c.muted); g.setFont (mono (10.0f, 1)); g.drawText ("DEPTH", box.withWidth (52).translated (6, 0), juce::Justification::centredLeft);
                g.setColour (own ? c.ink : c.muted); g.setFont (mono (11.0f, 1));
                g.drawText (juce::String (d, 1) + " dB" + (own ? juce::String() : U (" \xc2\xb7 ITS OWN")), box.withTrimmedLeft (54), juce::Justification::centredLeft);
                g.setColour (c.muted); g.setFont (mono (10.0f)); g.drawText (U ("up to ") + juce::String (VerdictProcessor::maxDepth (it), 0) + " dB", R (box.getRight() + 8, y + 79, 110, 18), juce::Justification::centredLeft);
            }
        }
        else if (it.choice == 2) { g.setColour (c.muted); g.setFont (mono (11.0f)); g.drawText ("YOUR CHOICE", R (r.getRight() - 132, y + 46, 120, 16), juce::Justification::centredRight); }
        y += h + 6;
    }
    g.restoreState();
    if (items.empty()) { g.setColour (c.muted); g.setFont (sans (13.0f)); g.drawFittedText ("The exhibits appear here once the song has been heard.", kCards.reduced (30, 80).withHeight (60).toNearestInt(), juce::Justification::centred, 2); }
    // for the chosen exhibit
    const bool has = selected >= 0 && selected < (int) items.size(); const Item none; const Item& it = has ? items[(size_t) selected] : none;
    button (g, c, kBtn[0], "HEAR IT", has && p.cutter.hear.load() == 2 + selected); button (g, c, kBtn[1], it.choice == 1 ? "CUT: ON" : it.choice == 2 ? "CUT: OFF" : "CUT: AUTO", has && p.isCut (it));
    button (g, c, kBtn[2], has ? (it.mode < 0 ? juce::String ("MODE: AUTO") : juce::String (modeName (it.mode))) : juce::String ("MODE"), has && it.mode >= 0); button (g, c, kBtn[3], "FOLLOW", has && it.follow);
}

void VerdictEditor::mouseDown (const juce::MouseEvent& e)
{
    const auto m = local (e); const bool has = selected >= 0 && selected < (int) items.size();
    if (drawer)
    {   // the drawer is open: a click on a row chooses it; a click anywhere else only closes the drawer
        drawer = false; if (kDrawer.contains (m)) { const int i = (int) ((m.y - kDrawer.getY() - 5) / kRowH); if (i >= 0 && i < VerdictProcessor::trackTypes().size()) p.setParam ("track", (float) i); }
        repaint(); return;
    }
    if (kTrack.contains (m)) { drawer = true; repaint(); return; }
    if (kDark.contains (m)) p.setDarkLook (! p.darkLook());
    else if (kHelp.contains (m)) help = ! help;
    else if (kUndo.contains (m)) p.undo.undo();
    else if (kAB.contains (m)) p.swapAB();
    else if (kPrev.contains (m) || kNext.contains (m)) { const int n = VerdictProcessor::trackTypes().size(); p.setParam ("track", (float) (((int) p.param ("track") + (kNext.contains (m) ? 1 : n - 1)) % n)); }
    else if (kTabMap.contains (m)) showView (0); else if (kTabSpec.contains (m)) showView (1); else if (kTabBal.contains (m)) showView (2);
    else if (kHear.contains (m)) { if (p.isHearing()) p.stopHearing(); else p.startHearing(); }
    else if (kDrop.contains (m))
    {
        chooser = std::make_unique<juce::FileChooser> ("A bounce of the song", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc) { const auto f = fc.getResult(); if (f.existsAsFile()) p.analyseFile (f); });
    }
    else if (view == 2 && (kBalOn.contains (m) || kBalLow.contains (m))) { const char* id = kBalOn.contains (m) ? "balOn" : "balLow"; p.setParam (id, p.param (id) > 0.5f ? 0.0f : 1.0f); }
    else if (view == 2 && [&] { for (auto& k : kKnobs) if (k.r.expanded (8, 10).contains (m)) { dragId = k.id; dragRect = k.r; return true; } return false; }())
    {
        if (auto* q = p.apvts.getParameter (dragId)) { if (e.getNumberOfClicks() >= 2) { q->beginChangeGesture(); q->setValueNotifyingHost (q->getDefaultValue()); q->endChangeGesture(); dragId = nullptr; } else { q->beginChangeGesture(); mouseDrag (e); } }
    }
    else if (view == 2 && kBtn[0].getUnion (kBtn[1]).contains (m)) { int lead = -1; if (toneSel >= 0 && toneSel < (int) tone.size() && tone[(size_t) toneSel].f.gainDb != 0.0f) lead = toneSel; else for (int i : toneSet) if (i < (int) tone.size() && tone[(size_t) i].f.gainDb != 0.0f) { lead = i; break; }
        if (lead >= 0) { const int next = (tone[(size_t) lead].choice + 1) % 3; for (int i : toneSet) if (i >= 0 && i < (int) tone.size() && tone[(size_t) i].f.gainDb != 0.0f) p.setToneChoice (i, next); } }
    else if (view == 2 && (kBtn[2].contains (m) || kBtn[3].contains (m))) {}
    else if (view == 2 && kCards.contains (m)) { for (auto& h : cardHits) if (h.first.contains (m)) { clickSelect (h.second, e.mods, true); break; } }
    else if (view == 2 && plot.expanded (4).contains (m)) { for (auto& h : mapHits) if (h.first.contains (m)) { clickSelect (h.second, e.mods, true); break; } }
    else if (lineRect().expanded (10, 8).contains (m)) { dragLine = true; if (auto* q = p.apvts.getParameter ("line")) q->beginChangeGesture(); mouseDrag (e); }
    else if (kRemoved.contains (m)) p.cutter.hear.store (p.cutter.hear.load() == 1 ? 0 : 1);
    else if (kCompare.contains (m)) p.setParam ("compare", p.param ("compare") > 0.5f ? 0.0f : 1.0f);
    else if (kGuard.contains (m)) { if (e.mods.isAltDown() || e.mods.isPopupMenu()) p.cutter.resetGuard(); else p.setParam ("guard", p.param ("guard") > 0.5f ? 0.0f : 1.0f); }
    else if (has && kBtn[0].contains (m)) p.cutter.hear.store (p.cutter.hear.load() == 2 + selected ? 0 : 2 + selected);
    else if (has && kBtn[1].contains (m)) { const int next = (items[(size_t) selected].choice + 1) % 3; for (int i : selSet) p.setChoice (i, next); }      // (all that are selected follow the one clicked last)
    else if (has && kBtn[2].contains (m)) { const int cur = items[(size_t) selected].mode, next = cur >= 2 ? -1 : cur + 1; for (int i : selSet) p.setMode (i, next); }
    else if (has && kBtn[3].contains (m)) { const bool next = ! items[(size_t) selected].follow; for (int i : selSet) p.setFollow (i, next); }
    else if (view != 2 && kCards.contains (m) && depthAt (m) >= 0)
    {
        const int i = depthAt (m);
        if (e.mods.isCommandDown()) p.setDepth (i, -1.0f);                                   // back to the verdict's own
        else { depthDrag = i; depthStart = p.depthOf (items[(size_t) i]); depthY = m.y; }
    }
    else if (kCards.contains (m)) { for (auto& h : cardHits) if (h.first.contains (m)) { if (p.cutter.hear.load() >= 2) p.cutter.hear.store (0); clickSelect (h.second, e.mods, false); break; } }
    else if (plot.expanded (4).contains (m)) { for (auto& h : mapHits) if (h.first.contains (m)) { clickSelect (h.second, e.mods, false); break; } }
    items = p.items(); tone = p.toneItems(); repaint();
}
int VerdictEditor::depthAt (juce::Point<float> m) const { for (auto& h : depthHits) if (h.first.contains (m) && kCards.contains (m)) return h.second; return -1; }
void VerdictEditor::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto m = local (e); const int i = view != 2 ? depthAt (m) : -1; if (i < 0 || i >= (int) items.size()) return;
    depthDrag = -1;
    R box; for (auto& h : depthHits) if (h.second == i) box = h.first;
    const float s = (float) getWidth() / (float) kW;
    auto* ed = new juce::TextEditor(); addAndMakeVisible (ed); ed->setBounds ((box.withTrimmedLeft (50) * s).toNearestInt());
    ed->setFont (juce::FontOptions (12.0f * s)); ed->setJustification (juce::Justification::centredLeft); ed->setText (juce::String (p.depthOf (items[(size_t) i]), 1), false); ed->selectAll();
    auto done = std::make_shared<bool> (false); juce::Component::SafePointer<juce::TextEditor> safe (ed); juce::Component::SafePointer<VerdictEditor> me (this);
    auto finish = [safe, me, done, i] (bool take)
    {
        if (*done || safe == nullptr) return; *done = true;
        const auto t = safe->getText().retainCharacters ("0123456789.,").replaceCharacter (',', '.');
        juce::MessageManager::callAsync ([safe] { delete safe.getComponent(); });
        if (take && me != nullptr && t.isNotEmpty()) { me->p.setDepth (i, t.getFloatValue()); me->items = me->p.items(); me->repaint(); }
    };
    ed->onReturnKey = [finish] { finish (true); }; ed->onEscapeKey = [finish] { finish (false); }; ed->onFocusLost = [finish] { finish (true); };
    ed->grabKeyboardFocus();
}
void VerdictEditor::mouseDrag (const juce::MouseEvent& e)
{
    if (depthDrag >= 0 && depthDrag < (int) items.size())
    {   // 8 pixels a dB (Alt: a quarter of that), in tenths
        const auto m = local (e); const float step = e.mods.isAltDown() ? 32.0f : 8.0f;
        p.setDepth (depthDrag, std::round ((depthStart - (m.y - depthY) / step) * 10.0f) / 10.0f); items = p.items(); repaint(); return;
    }
    if (dragId != nullptr)
    {
        const auto m = local (e); if (auto* q = p.apvts.getParameter (dragId)) { const auto range = p.apvts.getParameterRange (dragId); const float v = range.start + (range.end - range.start) * juce::jlimit (0.0f, 1.0f, (m.x - dragRect.getX()) / dragRect.getWidth()); q->setValueNotifyingHost (q->convertTo0to1 (std::abs (v) < 3.0f && range.start < 0 ? 0.0f : std::round (v))); }
        repaint(); return;
    }
    if (! dragLine) return; const auto m = local (e); const R lr = lineRect(); const float v = 30.0f + 69.0f * juce::jlimit (0.0f, 1.0f, (m.x - lr.getX()) / lr.getWidth());
    if (auto* q = p.apvts.getParameter ("line")) q->setValueNotifyingHost (q->convertTo0to1 (std::round (v))); repaint();
}
void VerdictEditor::mouseUp (const juce::MouseEvent&) { depthDrag = -1; if (dragId != nullptr) { if (auto* q = p.apvts.getParameter (dragId)) q->endChangeGesture(); dragId = nullptr; } if (dragLine) { dragLine = false; if (auto* q = p.apvts.getParameter ("line")) q->endChangeGesture(); } }
void VerdictEditor::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (! kCards.contains (local (e))) return; float total = 26.0f; if (view == 2) total += 102.0f * (float) tone.size(); else for (auto& it : items) total += (p.isCut (it) ? (it.choice == 1 ? 108.0f : 88.0f) : 72.0f);
    scroll = juce::jlimit (0.0f, std::max (0.0f, total - kCards.getHeight()), scroll - w.deltaY * 120.0f); repaint();
}

// ---------------------------------------------------------------------------------------------------------- the balance view
juce::Rectangle<float> VerdictEditor::lineRect() const { return view == 2 ? kLineBal : kLine; }
std::vector<int> VerdictEditor::toneOrder() const
{
    std::vector<int> o ((size_t) tone.size()); for (int i = 0; i < (int) o.size(); ++i) o[(size_t) i] = i;
    std::stable_sort (o.begin(), o.end(), [this] (int a, int b) { const bool ma = p.isMade (tone[(size_t) a]), mb = p.isMade (tone[(size_t) b]); return ma != mb ? ma : tone[(size_t) a].f.confidence > tone[(size_t) b].f.confidence; });
    return o;
}
void VerdictEditor::slider (juce::Graphics& g, const Pal& c, R r, const juce::String& name, const juce::String& value, float t, bool fromCentre) const
{
    g.setColour (c.muted); g.setFont (mono (11.0f, 1)); g.drawText (name, R (r.getX(), r.getY() - 20, 120, 16), juce::Justification::centredLeft);
    g.setColour (c.ink); g.setFont (mono (13.0f, 1)); g.drawText (value, R (r.getRight() - 90, r.getY() - 21, 90, 18), juce::Justification::centredRight);
    const float y = r.getCentreY(), x = r.getX() + r.getWidth() * juce::jlimit (0.0f, 1.0f, t), x0 = fromCentre ? r.getCentreX() : r.getX();
    g.setColour (c.line); g.fillRoundedRectangle (R (r.getX(), y - 2, r.getWidth(), 4), 2.0f); g.setColour (c.ink); g.fillRoundedRectangle (R (std::min (x0, x), y - 2, std::abs (x - x0), 4), 2.0f);
    if (fromCentre) g.fillRect (R (r.getCentreX() - 0.5f, y - 6, 1.0f, 12)); g.fillEllipse (x - 8, y - 8, 16, 16);
}

void VerdictEditor::drawBalance (juce::Graphics& g, const Pal& c, R r)
{
    plot = r; g.setColour (c.map); g.fillRect (r); g.setColour (c.line); g.drawRect (r, 1.0f); mapHits.clear();
    const R top = r.withHeight (150.0f), low = r.withTop (r.getY() + 168.0f); const double sr = p.rate();
    auto fx = [&] (double f) { return r.getX() + r.getWidth() * (float) (std::log (f / kFLo) / std::log ((double) kFHi / kFLo)); };
    auto gy = [&] (double db) { return top.getCentreY() - (float) juce::jlimit (-6.0, 6.0, db) * (top.getHeight() * 0.5f - 6.0f) / 6.0f; };
    g.setFont (mono (10.0f)); const double hz[8] = { 50, 100, 200, 500, 1000, 2000, 5000, 10000 }; const char* hn[8] = { "50", "100", "200", "500", "1k", "2k", "5k", "10k" };
    for (int i = 0; i < 8; ++i) { g.setColour (c.grid); g.fillRect (R (fx (hz[i]), r.getY(), 1.0f, r.getHeight())); g.setColour (c.muted); g.drawText (hn[i], R (fx (hz[i]) - 20, r.getBottom() + 2, 40, 12), juce::Justification::centred); }
    for (int d = -6; d <= 6; d += 3) { g.setColour (d == 0 ? c.edge : c.grid); g.fillRect (R (r.getX(), gy (d), r.getWidth(), 1.0f)); g.setColour (c.muted); g.drawText (d == 0 ? juce::String ("0 dB") : (d > 0 ? juce::String ("+") : U ("\xe2\x88\x92")) + juce::String (std::abs (d)), R (r.getX() - 44, gy (d) - 7, 38, 14), juce::Justification::centredRight); }
    g.setColour (c.line); g.fillRect (R (r.getX(), top.getBottom() + 9, r.getWidth(), 1.0f));
    if (p.param ("balLow") > 0.5f) { g.setColour (c.grid.withAlpha (0.55f)); g.fillRect (R (r.getX() + 1, top.getY() + 1, fx (150.0) - r.getX() - 1, top.getHeight() - 2)); g.setColour (c.muted); g.setFont (mono (9.5f)); g.drawText ("LOW END KEPT", R (r.getX() + 6, top.getBottom() - 16, 110, 12), juce::Justification::centredLeft); }
    // what the verdicts ask for (all their parts at once), dashed; what is being done now, solid
    const float amount = p.param ("balAmount") * 0.01f; const bool on = p.param ("balOn") > 0.5f; const int N = 240; juce::Path ask, now, cut, liftP; float gains[verdict::kBalBands]; for (int b = 0; b < verdict::kBalBands; ++b) gains[b] = p.cutter.balance.meters.gainDb[b].load();
    for (int i = 0; i <= N; ++i)
    {
        const double f = kFLo * std::pow ((double) kFHi / kFLo, (double) i / N); double a = 0, d = 0;
        for (auto& t : tone) if (p.isMade (t)) { const double o = std::log2 (f / t.f.hz) / std::max (0.35, 0.5 * (double) t.f.widthOct); a += amount * t.f.gainDb * std::exp (-0.5 * o * o); }
        for (int b = 0; b < verdict::kBalBands; ++b) d += verdict::bellDb (f, p.cutter.balance.bandHz (b), gains[b], sr);
        const float x = r.getX() + r.getWidth() * (float) i / N, w = r.getWidth() / N + 0.4f; if (i == 0) { ask.startNewSubPath (x, gy (a)); now.startNewSubPath (x, gy (d)); } else { ask.lineTo (x, gy (a)); now.lineTo (x, gy (d)); }
        if (d < -0.03) cut.addRectangle (x - w * 0.5f, gy (0), w, gy (d) - gy (0)); else if (d > 0.03) liftP.addRectangle (x - w * 0.5f, gy (d), w, gy (0) - gy (d));
    }
    g.setColour (c.acc.withAlpha (0.38f)); g.fillPath (cut); g.setColour (c.likely.withAlpha (0.38f)); g.fillPath (liftP);
    if (on) { juce::Path d; const float dash[2] = { 5.0f, 4.0f }; juce::PathStrokeType (1.2f).createDashedStroke (d, ask, dash, 2); g.setColour (c.muted); g.fillPath (d); }
    g.setColour (c.ink); g.strokePath (now, juce::PathStrokeType (2.0f));
    g.setColour (c.muted); g.setFont (mono (9.5f)); g.drawText (on ? "WHAT THE BALANCE DOES NOW" : "THE BALANCE IS OFF", R (r.getX() + 4, r.getY() - 15, 220, 13), juce::Justification::centredLeft);
    // the verdicts with a move: a flag where each sits
    const auto ord = toneOrder();
    for (int n = (int) ord.size() - 1; n >= 0; --n)
    {
        const int i = ord[(size_t) n]; const auto& t = tone[(size_t) i]; if (t.f.gainDb == 0.0f) continue; const bool made = p.isMade (t); const R flag (fx (juce::jlimit ((double) kFLo * 1.05, (double) kFHi * 0.95, t.f.hz)) - 9, top.getY() + 5, 18, 15); mapHits.push_back ({ flag.expanded (3.0f), i });
        if (made) { g.setColour (c.ink); g.fillRoundedRectangle (flag, 2.0f); g.setColour (c.card); } else { g.setColour (c.map); g.fillRoundedRectangle (flag, 2.0f); juce::Path o, d; o.addRoundedRectangle (flag.reduced (0.75f), 2.0f); const float dash[2] = { 3.0f, 2.0f }; juce::PathStrokeType (1.5f).createDashedStroke (d, o, dash, 2); g.setColour (c.muted); g.fillPath (d); }
        g.setFont (mono (11.0f, 1)); g.drawText (juce::String::charToString ((juce::juce_wchar) ('A' + n)), flag, juce::Justification::centred); if (isToneSel (i)) { g.setColour (c.ink); g.drawRoundedRectangle (flag.expanded (2.5f), 3.0f, 1.5f); }
    }
    // below: the song in third octaves against the range
    std::array<float, verdict::kToneBands> cv; const bool has = p.toneCurve (cv) && (int) p.param ("track") == 0;
    auto zy = [&] (double z) { return low.getBottom() - 4.0f - (float) (juce::jlimit (-12.0, 20.0, z) + 12.0) / 32.0f * (low.getHeight() - 8.0f); };
    g.setColour (c.muted); g.setFont (mono (9.5f)); g.drawText ("THE SONG AGAINST TONAL BALANCE", R (r.getX() + 4, low.getY() - 1, 260, 12), juce::Justification::centredLeft);
    {
        juce::Path band; for (int i = verdict::kToneFirst; i <= verdict::kToneLast; ++i) { const float x = fx (verdict::kToneHz[i]); if (i == verdict::kToneFirst) band.startNewSubPath (x, zy (verdict::kRangeHi[i])); else band.lineTo (x, zy (verdict::kRangeHi[i])); }
        for (int i = verdict::kToneLast; i >= verdict::kToneFirst; --i) band.lineTo (fx (verdict::kToneHz[i]), zy (verdict::kRangeLo[i])); band.closeSubPath(); g.setColour (c.grid); g.fillPath (band);
    }
    if (has)
    {
        juce::Path line; for (int i = verdict::kToneFirst; i <= verdict::kToneLast; ++i) { const float x = fx (verdict::kToneHz[i]), y = zy (cv[(size_t) i]); if (i == verdict::kToneFirst) line.startNewSubPath (x, y); else line.lineTo (x, y);
            const float z = cv[(size_t) i], e = z > verdict::kRangeHi[i] ? verdict::kRangeHi[i] : z < verdict::kRangeLo[i] ? verdict::kRangeLo[i] : z; if (e != z) { g.setColour (c.acc); g.fillRect (R (x - 3, std::min (y, zy (e)), 6, std::abs (zy (e) - y))); } }
        g.setColour (c.ink); g.strokePath (line, juce::PathStrokeType (1.5f));
    }
    else { g.setColour (c.muted); g.setFont (sans (12.0f)); g.drawText ((int) p.param ("track") != 0 ? "The range is for a full mix. For a single track: the parts, and the controls." : "Not heard yet: press HEAR THE SONG, or drop a bounce.", low.reduced (10, 0), juce::Justification::centred); }
    const float ly = 398; g.setFont (sans (12.0f)); g.setColour (c.acc.withAlpha (0.6f)); g.fillRoundedRectangle (R (78, ly + 5, 22, 8), 2.0f); g.setColour (c.muted); g.drawText ("turned down", R (106, ly, 80, 18), juce::Justification::centredLeft);
    g.setColour (c.likely.withAlpha (0.6f)); g.fillRoundedRectangle (R (190, ly + 5, 22, 8), 2.0f); g.setColour (c.muted); g.drawText ("turned up", R (218, ly, 70, 18), juce::Justification::centredLeft); g.drawText ("Dashed: what the verdicts ask for.", R (292, ly, 230, 18), juce::Justification::centredLeft);
    g.setFont (mono (11.0f)); g.drawText (clockText (p.positionNow()), R (600, ly, 92, 18), juce::Justification::centredRight);
}

void VerdictEditor::drawBalanceControls (juce::Graphics& g, const Pal& c)
{
    const float line = p.param ("line"); int made = 0, moves = 0; for (auto& t : tone) { made += p.isMade (t); moves += t.f.gainDb != 0.0f; }
    g.setColour (c.muted); g.setFont (mono (11.0f, 1)); g.drawText ("MOVE WHEN AT LEAST", R (34, 548, 150, 20), juce::Justification::centredLeft);
    g.setColour (c.ink); g.setFont (mono (16.0f, 1)); g.drawText (juce::String ((int) line) + " %", R (176, 546, 66, 22), juce::Justification::centredRight); g.setColour (c.muted); g.setFont (mono (11.0f)); g.drawText ("SURE", R (246, 548, 40, 20), juce::Justification::centredLeft);
    { const R r = kLineBal; const float t = (line - 30.0f) / 69.0f, x = r.getX() + r.getWidth() * t, y = r.getCentreY(); g.setColour (c.line); g.fillRoundedRectangle (R (r.getX(), y - 2, r.getWidth(), 4), 2.0f); g.setColour (c.ink); g.fillRoundedRectangle (R (x, y - 2, r.getRight() - x, 4), 2.0f); g.fillEllipse (x - 8, y - 8, 16, 16); }
    for (auto& k : kKnobs)
    {
        const float v = p.param (k.id); const bool tilt = k.lo < 0;
        slider (g, c, k.r, k.name, tilt ? (std::abs (v) < 0.5f ? juce::String ("0") : (v > 0 ? juce::String ("BRIGHTER ") : juce::String ("DARKER ")) + juce::String ((int) std::abs (v)) + " %") : juce::String ((int) v) + " %", (v - k.lo) / (k.hi - k.lo), tilt);
    }
    button (g, c, kBalOn, p.param ("balOn") > 0.5f ? "BALANCE: ON" : "BALANCE: OFF", p.param ("balOn") > 0.5f); button (g, c, kBalLow, p.param ("balLow") > 0.5f ? "KEEP LOW END: ON" : "KEEP LOW END: OFF", p.param ("balLow") > 0.5f);
    g.setColour (c.muted); g.setFont (sans (11.5f)); g.drawFittedText (tone.empty() ? juce::String ("No verdicts on the tone yet.") : juce::String (made) + " of " + juce::String (moves) + " moves made. Cost now: " + dbText (p.cutter.meters.totalCostDb.load()) + ".", juce::Rectangle<int> (374, 700, 150, 30), juce::Justification::centredLeft, 2);
}

void VerdictEditor::drawToneCards (juce::Graphics& g, const Pal& c)
{
    const auto ord = toneOrder(); int made = 0; for (auto& t : tone) made += p.isMade (t);
    g.setColour (c.muted); g.setFont (mono (11.0f, 1)); g.drawText ("THE TONE", R (728, 74, 100, 18), juce::Justification::centredLeft);
    g.setFont (sans (12.0f)); g.drawText (juce::String ((int) tone.size()) + U (" verdicts \xc2\xb7 ") + juce::String (made) + (made == 1 ? " move made" : " moves made") + (toneSet.size() > 1 ? U (" \xc2\xb7 ") + juce::String ((int) toneSet.size()) + " selected" : juce::String()), R (828, 74, 272, 18), juce::Justification::centredRight);
    cardHits.clear(); g.saveState(); g.reduceClipRegion (kCards.toNearestInt()); float y = kCards.getY() - scroll; bool divided = false;
    for (int n = 0; n < (int) ord.size(); ++n)
    {
        const int i = ord[(size_t) n]; const auto& t = tone[(size_t) i]; const bool on = p.isMade (t), note = t.f.gainDb == 0.0f;
        if (! on && ! divided)
        {
            divided = true; const float tw = 250.0f; g.setFont (mono (11.0f, 1)); g.setColour (c.ink); g.fillRect (R (728, y + 9, (372 - tw) / 2 - 6, 1.5f)); g.fillRect (R (728 + (372 + tw) / 2 + 6, y + 9, (372 - tw) / 2 - 6, 1.5f));
            g.drawText ("NO MOVE: BELOW THE LINE, OR A NOTE", R (728 + (372 - tw) / 2, y, tw, 20), juce::Justification::centred); y += 26;
        }
        const float h = 96.0f; const R r (728, y, 372, h); cardHits.push_back ({ r, i });
        if (on) { g.setColour (c.card); g.fillRoundedRectangle (r, 3.0f); g.setColour (isToneSel (i) ? c.ink : c.line); g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f); }
        else { juce::Path o, d; o.addRoundedRectangle (r.reduced (0.5f), 3.0f); const float dash[2] = { 4.0f, 3.0f }; juce::PathStrokeType (1.0f).createDashedStroke (d, o, dash, 2); g.setColour (i == toneSel ? c.ink : c.edge); g.fillPath (d); }
        if (isToneSel (i)) { g.setColour (c.ink); g.fillRect (R (r.getX(), r.getY() + 2, i == toneSel ? 4.0f : 3.0f, h - 4)); }
        const auto main = on ? c.ink : c.muted; g.setColour (main); g.setFont (mono (12.0f, 1)); g.drawText (juce::String::charToString ((juce::juce_wchar) ('A' + n)), R (r.getX() + 12, y + 8, 16, 18), juce::Justification::centredLeft);
        g.setFont (mono (12.5f, 1)); g.drawFittedText (juce::String (t.f.title), juce::Rectangle<int> ((int) r.getX() + 34, (int) y + 7, 222, 20), juce::Justification::centredLeft, 1, 0.7f);
        const int pc = (int) std::lround (t.f.confidence * 100.0f); const juce::String word = pc >= 90 ? "SURE" : pc >= 60 ? "LIKELY" : "UNSURE"; const auto colr = ! on ? c.muted : pc >= 90 ? c.acc : c.likely; const R st (r.getRight() - 12 - 96, y + 8, 96, 18);
        g.setColour (colr); g.drawRoundedRectangle (st.reduced (0.75f), 2.0f, 1.5f); g.setFont (mono (11.0f, 1)); g.drawText (juce::String (pc) + " % " + word, st, juce::Justification::centred);
        g.setColour (main); g.setFont (sans (12.0f)); g.drawFittedText (juce::String (t.f.reason) + (t.f.advice.empty() ? juce::String() : " " + juce::String (t.f.advice)), juce::Rectangle<int> ((int) r.getX() + 34, (int) y + 29, 326, 44), juce::Justification::topLeft, 3, 0.85f);
        g.setFont (mono (11.0f)); g.setColour (on ? c.ink : c.muted);
        juce::String what = note ? juce::String ("A NOTE: NOTHING AN EQUALISER SHOULD DO") : dbText (t.f.gainDb) .replace ("dB", "dB AROUND ") + hzText (t.f.hz).toUpperCase() + U (" \xc2\xb7 ") + (t.f.whole ? juce::String ("ALL SONG") : t.f.sections.empty() ? juce::String ("IN ITS PART") : clockText (t.f.sections.front().from) + U ("\xe2\x80\x93") + clockText (t.f.sections.back().to));
        if (! note && t.f.gainDb > 0) what = "+" + what; if (t.choice != 0 && ! note) what << U (" \xc2\xb7 YOUR CHOICE");
        g.drawFittedText (what, juce::Rectangle<int> ((int) r.getX() + 34, (int) y + 76, 326, 16), juce::Justification::centredLeft, 1, 0.8f);
        y += h + 6;
    }
    g.restoreState();
    if (tone.empty()) { g.setColour (c.muted); g.setFont (sans (13.0f)); g.drawFittedText ("The verdicts on the tone appear here once the song has been heard.", kCards.reduced (30, 80).withHeight (60).toNearestInt(), juce::Justification::centred, 2); }
    const bool has = toneSel >= 0 && toneSel < (int) tone.size() && tone[(size_t) toneSel].f.gainDb != 0.0f; const int ch = has ? tone[(size_t) toneSel].choice : 0;
    button (g, c, kBtn[1].withX (kBtn[0].getX()).withWidth (182), ! has ? "MOVE" : ch == 1 ? "MOVE: ON" : ch == 2 ? "MOVE: OFF" : "MOVE: AUTO", has && p.isMade (tone[(size_t) toneSel]));
}

// ---------------------------------------------------------------------------------------------------------- selecting several
// As in a file list: a click selects one; Ctrl (Cmd on a Mac) adds or removes one; Shift takes everything between the last one clicked
// and this one, in the order shown; Ctrl+Shift adds that stretch to what is selected. The one clicked last leads: the buttons show its state.
void VerdictEditor::clickSelect (int index, const juce::ModifierKeys& mods, bool toneList)
{
    auto& set = toneList ? toneSet : selSet; int& lead = toneList ? toneSel : selected; int& anc = toneList ? toneAnchor : anchor; const auto ord = toneList ? toneOrder() : order();
    int pos = 0; for (int n = 0; n < (int) ord.size(); ++n) if (ord[(size_t) n] == index) pos = n; const bool ctrl = mods.isCommandDown() || mods.isCtrlDown();
    if (mods.isShiftDown())
    {
        if (! ctrl) set.clear(); const int a = juce::jlimit (0, std::max (0, (int) ord.size() - 1), std::min (anc, pos)), b = juce::jlimit (0, std::max (0, (int) ord.size() - 1), std::max (anc, pos));
        for (int n = a; n <= b && n < (int) ord.size(); ++n) set.insert (ord[(size_t) n]); lead = index;
    }
    else if (ctrl)
    {
        if (set.count (index) && set.size() > 1) { set.erase (index); if (lead == index) lead = *set.begin(); } else { set.insert (index); lead = index; } anc = pos;
    }
    else { set = { index }; lead = index; anc = pos; }
}
bool VerdictEditor::keyPressed (const juce::KeyPress& k)
{
    const bool toneList = view == 2;
    if (k == juce::KeyPress ('a', juce::ModifierKeys::commandModifier, 0)) { auto& set = toneList ? toneSet : selSet; const int n = toneList ? (int) tone.size() : (int) items.size(); for (int i = 0; i < n; ++i) set.insert (i); repaint(); return true; }
    if (k == juce::KeyPress::escapeKey) { if (drawer) drawer = false; else if (toneList) toneSet = { toneSel }; else selSet = { selected }; repaint(); return true; }
    return false;
}

// ---------------------------------------------------------------------------------------------------------- help: what is under the mouse
void VerdictEditor::showView (int v) { view = juce::jlimit (0, 2, v); scroll = 0; p.apvts.state.setProperty ("view", view, nullptr); repaint(); }      // remembered: the window opens where it was left
void VerdictEditor::mouseMove (const juce::MouseEvent& e) { hover = local (e); hovering = true; if (help) repaint(); }
void VerdictEditor::mouseExit (const juce::MouseEvent&) { hovering = false; if (help) repaint(); }

juce::String VerdictEditor::tipAt (juce::Point<float> m) const
{
    if (kHelp.contains (m)) return "Help is on: move the mouse over anything to read what it does. Click to switch it off.";
    if (kPrev.contains (m)) return "The track type before this one."; if (kNext.contains (m)) return "The next track type.";
    if (kTrack.contains (m)) return "TRACK TYPE: how the analysis listens. FULL MIX also judges the tone against tonal balance. Click for the list.";
    if (kAB.contains (m)) return "A | B: two settings to switch between."; if (kUndo.contains (m)) return "UNDO: takes back the last change to a control.";
    if (kDark.contains (m)) return "Light or dark look. Remembered for every VERDICT.";
    if (kTabMap.contains (m)) return "SONG MAP: the song from start to end, with every resonance where it lives.";
    if (kTabSpec.contains (m)) return "SPECTRUM: the sound at the playhead, and what the cuts take away from it.";
    if (kTabBal.contains (m)) return "BALANCE: the broad, slow equaliser after the cuts. What it does to the tone now, and the song against tonal balance.";
    if (kHear.contains (m)) return "HEAR THE SONG: press it, play the song from start to end, then stop. VERDICT keeps where each resonance lives and judges the tone. Listening ends by itself when the song stops.";
    if (kDrop.contains (m)) return "Drop a bounce of the song here, or click to choose one: faster and more exact than listening. The file must start where the song starts.";
    if (kRemoved.contains (m)) return "HEAR WHAT IS REMOVED: plays only the difference between what comes in and what goes out.";
    if (kCompare.contains (m)) return "BYPASS, LEVEL-MATCHED: the untouched sound at the loudness of the result, for a fair comparison.";
    if (kGuard.contains (m)) return "PEAK GUARD: a cut or a lift can raise a sample peak. The guard turns the whole output down by exactly that much, once it has seen the peak. Alt-click: forget what it has learned.";
    if (lineRect().expanded (10, 26).contains (m)) return "The line: a verdict is acted on only when it is at least this sure. Above 4 kHz the line is 15 points lower, below 1 kHz 7 points higher and below 200 Hz 12: a wrong cut up high costs a little air, down low it costs the bass.";
    if (view == 2)
    {
        static const char* knob[4] = { "VERDICTS: how much of the verdicts' moves is made. 100 % as found, up to 150 %. Double-click to reset.",
            "EASE: evens the song out as it plays. Heavy bands come down, the bands under them come up, which opens the top end. The level is held. Double-click to reset.",
            "LIFT: brings up what is buried, most around 3 kHz. The level is held. Double-click to reset.", "TILT: darker or brighter around 1 kHz, 0.6 dB an octave at the ends. Double-click to reset." };
        for (int i = 0; i < 4; ++i) if (kKnobs[i].r.expanded (8, 0).withTop (kKnobs[i].r.getY() - 24).contains (m)) return knob[i];
        if (kBalOn.contains (m)) return "BALANCE: the balance stage on or off. Off, the tone is not touched at all.";
        if (kBalLow.contains (m)) return "KEEP LOW END: nothing below 150 Hz is equalised. Switched off, 1.5 dB at most.";
        if (kBtn[0].getUnion (kBtn[1]).contains (m)) return "MOVE: AUTO follows the line. ON and OFF are your own decision. With several verdicts selected it sets them all. A note has no move.";
        if (kCards.contains (m)) return "A verdict on the tone: what was seen, how sure that is, and the move it asks for. Click to select; Ctrl-click adds or removes one, Shift-click takes all between.";
        if (kPlot.contains (m)) return m.y < kPlot.getY() + 160 ? "What the balance stage does now: red turned down, amber turned up. Dashed: what the verdicts ask for. The flags are the verdicts with a move."
                                                                 : "The song in third octaves against tonal balance (the grey band, modelled on the EDM range). Red where the song is outside it.";
    }
    else
    {
        if (kBtn[0].contains (m)) return "HEAR IT: plays only this exhibit's band, so you can hear what it is.";
        if (kBtn[1].contains (m)) return "CUT: AUTO follows the line. ON and OFF are your own decision and stay when the line moves. With several exhibits selected it sets them all.";
        if (kBtn[2].contains (m)) return "MODE: WHEN IT RINGS opens the cut only while its band stands above its neighbours. TAIL ONLY shuts it while a hit passes. STEADY is a fixed cut in the exhibit's parts of the song. AUTO chooses.";
        if (kBtn[3].contains (m)) return "FOLLOW: the cut rides a tone that drifts, up to 120 cents either way.";
        if (depthAt (m) >= 0) return "DEPTH: the most this cut takes away (with CUT: ON). Drag up or down (Alt: finer), double-click to type, Ctrl / Cmd-click for the verdict's own depth.";
        if (kCards.contains (m)) return "An exhibit: a resonance that was found, how sure that is, and why. Click to select; Ctrl-click adds or removes one, Shift-click takes all between.";
        if (juce::Rectangle<float> (356, 548, 170, 120).contains (m)) return "WHAT THE CUTS COST: how much of the level has been taken, at the strongest moment so far.";
        if (kPlot.contains (m)) return view == 0 ? "Each bar is a resonance, where it lives in the song. Red: being cut. Dashed: left alone. Fainter means less sure. Click a bar to select its exhibit."
                                                 : "The sound now. Red is what the cuts take away. A filled flag: ringing and being cut at this moment. Click a flag to select its exhibit.";
    }
    return {};
}

void VerdictEditor::drawTip (juce::Graphics& g, const Pal& c)
{
    if (! hovering) return; const auto text = tipAt (hover); if (text.isEmpty()) return;
    juce::AttributedString a; a.setText (text); a.setFont (sans (12.5f)); a.setColour (c.card); a.setLineSpacing (2.0f); juce::TextLayout tl; tl.createLayout (a, 300.0f);
    const float w = std::min (300.0f, tl.getWidth()) + 24.0f, h = tl.getHeight() + 18.0f; float x = hover.x + 14.0f, y = hover.y + 18.0f;
    if (x + w > (float) kW - 8.0f) x = hover.x - w - 10.0f; if (y + h > (float) kH - 8.0f) y = hover.y - h - 12.0f; x = juce::jlimit (8.0f, (float) kW - w - 8.0f, x); y = juce::jlimit (8.0f, (float) kH - h - 8.0f, y);
    const R box (x, y, w, h); g.setColour (juce::Colours::black.withAlpha (0.2f)); g.fillRoundedRectangle (box.translated (0, 3), 5.0f); g.setColour (c.ink); g.fillRoundedRectangle (box, 4.0f);
    tl.draw (g, box.reduced (12.0f, 9.0f));
}
