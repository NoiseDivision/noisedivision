#include "PluginEditor.h"
#include <map>

using namespace look;
namespace
{
const juce::String dot = juce::String::fromUTF8 (" \xc2\xb7 ");
const juce::String times = juce::String::fromUTF8 ("\xc3\x97");
juce::String noteName (double hz)
{
    if (hz <= 0) return "--";
    static const char* n[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int m = (int) std::lround (bs::hzToMidi (hz));
    return juce::String (n[((m % 12) + 12) % 12]) + juce::String (m / 12 - 1);
}
juce::String noteNameMidi (int m) { static const char* n[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; return juce::String (n[((m % 12) + 12) % 12]) + juce::String (m / 12 - 1); }
juce::String hzText (double f) { return f >= 1000 ? juce::String (f / 1000.0, 2) + " kHz" : juce::String (juce::roundToInt (f)) + " Hz"; }
juce::String ratioText (float r) { return times + juce::String (r, r < 10 ? (std::abs (r - std::round (r)) < 0.01f ? 0 : (std::abs (r * 2 - std::round (r * 2)) < 0.01f ? 1 : 2)) : 0); }
float ratioParam (BassyncerProcessor& p, int k) { return p.param (("h" + juce::String (k + 1)).toRawUTF8()); }
void hatch (juce::Graphics& g, juce::Rectangle<float> r)
{
    juce::Graphics::ScopedSaveState s (g); g.reduceClipRegion (r.toNearestInt());
    g.setColour (juce::Colours::white.withAlpha (0.05f));
    for (float x = r.getX() - r.getHeight(); x < r.getRight(); x += 8) g.drawLine (x, r.getBottom(), x + r.getHeight(), r.getY(), 3.0f);
}
juce::Path dashed (const juce::Path& p, float on = 4, float off = 4)
{
    juce::Path d; const float dl[] = { on, off }; juce::PathStrokeType (1.5f).createDashedStroke (d, p, dl, 2); return d;
}
}

//============================================================================== controls
void Knob::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    look::knob (g, { b.getCentreX(), 38.0f }, norm(), accent, bipolar);
    text (g, title, { 0, 76, b.getWidth(), 14 }, label (12), col::label, juce::Justification::centred);
    text (g, valueText(), { 0, 90, b.getWidth(), 14 }, mono (12), col::white, juce::Justification::centred);
}
void Knob::mouseDown (const juce::MouseEvent&) { startNorm = norm(); att.beginGesture(); }
void Knob::mouseDrag (const juce::MouseEvent& e)
{
    const float sens = e.mods.isShiftDown() || e.mods.isAltDown() ? 1400.0f : 260.0f;
    att.setValueAsPartOfGesture (param.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, startNorm - (e.getDistanceFromDragStartY() - e.getDistanceFromDragStartX() * 0.3f) / sens)));
}
void Knob::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const float step = (e.mods.isShiftDown() || e.mods.isAltDown() ? 0.002f : 0.02f) * (w.deltaY > 0 ? 1.0f : -1.0f);
    att.setValueAsCompleteGesture (param.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, norm() + step)));
}

//============================================================================== MIX: the handovers
int HandoverDisplay::handoverAt (float x) const
{
    for (int k = 0; k < bs::kHandovers; ++k)
        if (proc.tele.hoActive[(size_t) k] && std::abs (xOf (proc.tele.fc[(size_t) k].load()) - x) < 7) return k;
    return -1;
}
void HandoverDisplay::mouseMove (const juce::MouseEvent& e) { setMouseCursor (handoverAt ((float) e.x) >= 0 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor); }
void HandoverDisplay::mouseDown (const juce::MouseEvent& e)
{
    // (in LINK the handovers are MAIN's to set)
    if (proc.isLink() && bs::roleLayer ((int) proc.param ("role")) != bs::kTop && proc.tele.linkHasMain.load()) { dragging = -1; return; }
    dragging = handoverAt ((float) e.x);
    if (dragging >= 0) if (auto* p = proc.apvts.getParameter ("h" + juce::String (dragging + 1))) p->beginChangeGesture();
}
void HandoverDisplay::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging < 0) return;
    const double f0 = proc.tele.f0 > 0 ? (double) proc.tele.f0.load() : 55.0;
    if (auto* p = proc.apvts.getParameter ("h" + juce::String (dragging + 1)))
        p->setValueNotifyingHost (p->convertTo0to1 ((float) (fOf ((float) e.x) / f0)));
}
void HandoverDisplay::mouseUp (const juce::MouseEvent&)
{
    if (dragging >= 0) if (auto* p = proc.apvts.getParameter ("h" + juce::String (dragging + 1))) p->endChangeGesture();
    dragging = -1;
}

void HandoverDisplay::paint (juce::Graphics& g)
{
    auto& t = proc.tele;
    const auto b = getLocalBounds().toFloat();
    const auto plot = b.withTrimmedBottom (16);
    well (g, plot);
    const double fs = t.fsNow.load();
    // the mono zone
    const float monoHz = proc.param ("monoMix");
    if (monoHz >= 20) { hatch (g, plot.withWidth (xOf (monoHz))); text (g, "MONO BELOW " + juce::String (juce::roundToInt (monoHz)) + " Hz", plot.withHeight (18).translated (8, 4), label (11), col::label); }
    g.setColour (col::grid);
    for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0 }) g.drawVerticalLine ((int) xOf (f), plot.getY(), plot.getBottom());
    for (int i = 1; i < 4; ++i) g.drawHorizontalLine ((int) (plot.getY() + plot.getHeight() * i / 4), plot.getX(), plot.getRight());
    // the layers' spectra, bottom layer first
    const int cols = (int) plot.getWidth() / 2;
    auto yOf = [&] (float dbv) { return plot.getBottom() - plot.getHeight() * juce::jlimit (0.0f, 1.0f, (dbv + 84.0f) / 84.0f) * 0.86f; };
    for (int i = 0; i < bs::kLayers; ++i)
    {
        if (! t.active[(size_t) i]) continue;
        // every track of the layer (LINK: the other tracks come from the shared board; a shared role draws them all)
        std::vector<int> srcs;
        for (int j = 0; j < bs::Telemetry::kMaxMembers; ++j) { const int m = t.linkMembers[(size_t) i][(size_t) j].load(); if (m >= 0) srcs.push_back (m); }
        if (srcs.empty()) srcs.push_back (-1);
        for (const int sl : srcs)
        {
            auto& dbv = sl >= 0 ? dbSlot[(size_t) sl] : db[(size_t) i];
            if (sl >= 0 && sl != t.linkSlot.load()) spec.analyse (proc.board().slots[(size_t) sl].scope, fs, 20.0, 2000.0, cols, dbv, 0.55f);
            else spec.analyse (t.layerScope[(size_t) i], fs, 20.0, 2000.0, cols, dbv, 0.55f);
            juce::Path line, fill; bool started = false;
            for (int c = 0; c < cols; ++c)
            {
                const float x = plot.getX() + plot.getWidth() * (c + 0.5f) / cols, y = yOf (dbv[(size_t) c]);
                if (! started) { line.startNewSubPath (x, y); fill.startNewSubPath (x, plot.getBottom()); fill.lineTo (x, y); started = true; }
                else { line.lineTo (x, y); fill.lineTo (x, y); }
            }
            fill.lineTo (plot.getRight(), plot.getBottom()); fill.closeSubPath();
            g.setColour (col::layer (i).withAlpha (i == 0 ? 0.85f : (srcs.size() > 1 ? 0.4f : 0.55f))); g.fillPath (fill);
            glowStroke (g, line, col::layerLine (i), 1.5f, 0.8f);
        }
    }
    // the harmonics of the note
    const double f0 = t.f0.load();
    if (f0 > 0)
    {
        for (int h = 1; h <= 24; ++h)
        {
            const double f = f0 * h; if (f > 2000) break;
            const float x = plot.getX() + xOf (f);
            g.setColour (juce::Colours::white.withAlpha (h == 1 ? 0.55f : 0.22f)); g.drawVerticalLine ((int) x, plot.getY() + 26, plot.getBottom());
        }
        text (g, "f0", { plot.getX() + xOf (f0) - 20, plot.getY() + 12, 40, 14 }, mono (11), col::white, juce::Justification::centred);
    }
    // the handovers: dashed, labelled, an LED for the phase (green: in phase, red: still turning, grey: no common sound)
    for (int k = 0; k < bs::kHandovers; ++k)
    {
        if (! t.hoActive[(size_t) k]) continue;
        const double fc = t.fc[(size_t) k].load(); const float x = plot.getX() + xOf (fc);
        juce::Path p; p.startNewSubPath (x, plot.getY() + 22); p.lineTo (x, plot.getBottom());
        g.setColour (juce::Colours::white.withAlpha (dragging == k ? 1.0f : 0.85f)); g.fillPath (dashed (p));
        const bool aligned = proc.param ("phaseAuto") > 0.5f;
        const float res = std::abs (t.residualDeg[(size_t) k].load()), coh = t.coherence[(size_t) k].load();
        const auto lc = coh < 0.35f ? col::dim : (res < 30.0f || ! aligned ? col::ok : col::bad);
        led (g, x, plot.getY() + 12, 4.5f, lc);
        text (g, ratioText (ratioParam (proc, k)) + dot + hzText (fc), { x + 6, plot.getY() + 22, 120, 14 }, mono (10.5f), col::white);
    }
    // the axis
    for (auto [f, s] : { std::pair { 20.0, "20" }, { 50.0, "50" }, { 100.0, "100" }, { 200.0, "200" }, { 500.0, "500" }, { 1000.0, "1k" }, { 2000.0, "2k Hz" } })
        text (g, s, { xOf (f) - (f >= 2000 ? 44.0f : f <= 20 ? 0.0f : 14.0f), plot.getBottom() + 2, 44, 13 }, mono (10), col::label, f >= 2000 ? juce::Justification::centredRight : f <= 20 ? juce::Justification::centredLeft : juce::Justification::centred);
    if (f0 <= 0 && t.pitchFrom.load() == 0)
        text (g, "NO NOTE: PLAY THE BASSES (OR SEND MIDI)", plot, label (14), col::dim, juce::Justification::centred);
}

//============================================================================== MIX: notes
void NotesView::paint (juce::Graphics& g)
{
    auto& t = proc.tele; const auto b = getLocalBounds().toFloat();
    well (g, b);
    constexpr int N = 800;                                      // 8 s at 10 ms
    std::array<float, N> nh {}, fh {}; t.noteHist.latest (nh.data(), N); t.fcHist.latest (fh.data(), N);
    float lo = 200, hi = -200;
    for (int i = 0; i < N; ++i)
    {
        if (nh[(size_t) i] > 0) { const float m = (float) bs::hzToMidi (nh[(size_t) i]); lo = std::min (lo, m); hi = std::max (hi, m); }
        if (fh[(size_t) i] > 0) { const float m = (float) bs::hzToMidi (fh[(size_t) i]); lo = std::min (lo, m); hi = std::max (hi, m); }
    }
    if (hi < lo) { text (g, "THE NOTES APPEAR AS THEY PLAY", b, label (12), col::dim, juce::Justification::centred); return; }
    lo -= 2; hi += 2; if (hi - lo < 12) { const float c = 0.5f * (lo + hi); lo = c - 6; hi = c + 6; }
    auto X = [&] (int i) { return b.getX() + 4 + (b.getWidth() - 8) * i / (float) (N - 1); };
    auto Y = [&] (float m) { return b.getBottom() - 8 - (b.getHeight() - 22) * (m - lo) / (hi - lo); };
    // the notes: runs of the same semitone
    int i = 0;
    while (i < N)
    {
        if (nh[(size_t) i] <= 0) { ++i; continue; }
        const int note = (int) std::lround (bs::hzToMidi (nh[(size_t) i])); int j = i;
        while (j < N && nh[(size_t) j] > 0 && (int) std::lround (bs::hzToMidi (nh[(size_t) j])) == note) ++j;
        const auto r = juce::Rectangle<float> (X (i), Y ((float) note) - 5, std::max (2.0f, X (j - 1) - X (i)), 10);
        g.setColour (col::ion.withAlpha (0.35f)); g.fillRoundedRectangle (r, 2); g.setColour (col::ion); g.drawRoundedRectangle (r, 2, 1);
        if (r.getWidth() > 22) text (g, noteNameMidi (note), { r.getX() + 3, r.getY() - 13, 40, 12 }, mono (10), col::text);
        i = j;
    }
    // the first handover, following
    juce::Path p; bool st = false;
    for (int k = 0; k < N; ++k)
    {
        if (fh[(size_t) k] <= 0) { st = false; continue; }
        const float x = X (k), y = Y ((float) bs::hzToMidi (fh[(size_t) k]));
        if (! st) { p.startNewSubPath (x, y); st = true; } else p.lineTo (x, y);
    }
    g.setColour (col::white); g.fillPath (dashed (p, 4, 3));
}

//============================================================================== MIX: waves
void WavesView::paint (juce::Graphics& g)
{
    auto& t = proc.tele; const auto b = getLocalBounds().toFloat();
    well (g, b);
    const int k = t.waveHandover.load();
    g.setColour (col::grid); g.drawHorizontalLine ((int) b.getCentreY(), b.getX(), b.getRight());
    if (! t.hoActive[(size_t) k]) { text (g, "THIS HANDOVER ISN'T IN USE (ITS LAYERS AREN'T PLAYING)", b, label (12), col::dim, juce::Justification::centred); return; }
    {   // the two layers (sidechain inputs, or linked tracks): drawn from their readings at the shared harmonic; drawn from their readings at the shared harmonic (what is compared)
        const double hz = std::max (1.0f, t.measHz[(size_t) k].load());
        const std::complex<double> zl (t.linkZ[(size_t) k][0].load(), t.linkZ[(size_t) k][1].load()), zu (t.linkZ[(size_t) k][2].load(), t.linkZ[(size_t) k][3].load());
        const int lowL = k; int upL = bs::kLayers - 1; for (int j = k + 1; j < bs::kLayers; ++j) if (t.active[(size_t) j]) { upL = j; break; }
        const int turner = upL <= bs::kTop ? lowL : upL;
        const double th = t.thetaDeg[(size_t) turner].load() * bs::kPi / 180.0;
        const auto zlB = turner == lowL ? zl * std::polar (1.0, -th) : zl, zuB = turner == upL ? zu * std::polar (1.0, -th) : zu;
        const double mx = std::max ({ std::abs (zl + zu), std::abs (zlB + zuB), std::abs (zl), std::abs (zu), 1e-12 });
        auto wave = [&] (std::complex<double> z)
        {
            juce::Path p;
            for (int i = 0; i <= 300; ++i)
            {
                const double ph = 2.5 * 2 * bs::kPi * i / 300.0; const float x = b.getX() + 4 + (b.getWidth() - 8) * i / 300.0f;
                const float y = b.getCentreY() - (float) (b.getHeight() * 0.42 * std::real (z * std::polar (1.0, ph)) / mx);
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            return p;
        };
        g.setColour (col::label); g.fillPath (dashed (wave (zlB + zuB), 4, 3));
        glowStroke (g, wave (zl), col::layerLine (lowL), 1.6f, 0.7f); glowStroke (g, wave (zu), col::layerLine (upL), 1.6f, 0.7f); glowStroke (g, wave (zl + zu), col::white, 1.8f, 0.6f);
        const double ref = std::max (std::norm (zl), std::norm (zu)) + 1e-24;
        sumDb = (float) (10 * std::log10 (std::norm (zl + zu) / ref + 1e-24)); beforeDb = (float) (10 * std::log10 (std::norm (zlB + zuB) / ref + 1e-24));
        float lx = b.getX() + 8;
        auto legend = [&] (const juce::String& s, juce::Colour c) { text (g, s, { lx, b.getY() + 4, 200, 13 }, label (11), c); lx += juce::GlyphArrangement::getStringWidth (label (11), s) * 1.35f + 18; };
        legend (bs::layerName (lowL), col::layerLine (lowL)); legend (bs::layerName (upL), col::layerLine (upL)); legend ("SUM", col::white);
        legend ("BEFORE ALIGN " + juce::String (beforeDb >= 0 ? "+" : "") + juce::String (beforeDb, 1) + " dB", col::label);
        text (g, hzText (hz) + dot + (proc.isLink() ? "LINKED TRACKS" : "INPUTS"), b.reduced (6, 4), mono (10), col::label, juce::Justification::bottomRight);
        return;
    }
    const double fs = t.fsNow.load(), fc = std::max (20.0f, t.measHz[(size_t) k].load() > 0 ? t.measHz[(size_t) k].load() : t.fc[(size_t) k].load());   // (the waves at the harmonic they're aligned on)
    const int period = std::max (4, (int) (fs / fc)), n = std::min (6000, (int) (2.5 * period)), m = std::min (8000, n + period + 4);
    std::vector<float> lo ((size_t) m), up ((size_t) m), be ((size_t) m);
    t.waveLower.latest (lo.data(), m); t.waveUpper.latest (up.data(), m); t.waveBefore.latest (be.data(), m);
    int s0 = 0; for (int i = 1; i < period + 2 && i < m; ++i) if (lo[(size_t) i - 1] < 0 && lo[(size_t) i] >= 0) { s0 = i; break; }   // start on a rising edge
    float mx = 1e-9f; double eL = 0, eU = 0, eS = 0, eB = 0;
    for (int i = s0; i < s0 + n && i < m; ++i)
    {
        const float s = lo[(size_t) i] + up[(size_t) i];
        mx = std::max ({ mx, std::abs (s), std::abs (be[(size_t) i]), std::abs (lo[(size_t) i]), std::abs (up[(size_t) i]) });
        eL += lo[(size_t) i] * lo[(size_t) i]; eU += up[(size_t) i] * up[(size_t) i]; eS += s * s; eB += be[(size_t) i] * be[(size_t) i];
    }
    const double ref = std::max (eL, eU) + 1e-18;
    sumDb = (float) (10 * std::log10 ((eS + 1e-18) / ref)); beforeDb = (float) (10 * std::log10 ((eB + 1e-18) / ref));
    auto path = [&] (auto get)
    {
        juce::Path p;
        for (int i = 0; i < n && s0 + i < m; ++i)
        {
            const float x = b.getX() + 4 + (b.getWidth() - 8) * i / (float) (n - 1), y = b.getCentreY() - (b.getHeight() * 0.42f) * get (s0 + i) / mx;
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        return p;
    };
    // which layers meet here: the handover sits above layer k; the upper one is the next layer playing
    const int lowL = k; int upL = bs::kLayers - 1; for (int j = k + 1; j < bs::kLayers; ++j) if (t.active[(size_t) j]) { upL = j; break; }
    g.setColour (col::label); g.fillPath (dashed (path ([&] (int i) { return be[(size_t) i]; }), 4, 3));
    glowStroke (g, path ([&] (int i) { return lo[(size_t) i]; }), col::layerLine (lowL), 1.6f, 0.7f);
    glowStroke (g, path ([&] (int i) { return up[(size_t) i]; }), col::layerLine (upL), 1.6f, 0.7f);
    float lx = b.getX() + 8;
    auto legend = [&] (const juce::String& s, juce::Colour c) { text (g, s, { lx, b.getY() + 4, 200, 13 }, label (11), c); lx += juce::GlyphArrangement::getStringWidth (label (11), s) * 1.35f + 18; };
    legend (bs::layerName (lowL), col::layerLine (lowL)); legend (bs::layerName (upL), col::layerLine (upL)); legend ("SUM", col::white);
    legend ("BEFORE ALIGN " + juce::String (beforeDb >= 0 ? "+" : "") + juce::String (beforeDb, 1) + " dB", col::label);
    glowStroke (g, path ([&] (int i) { return lo[(size_t) i] + up[(size_t) i]; }), col::white, 1.8f, 0.6f);
    text (g, hzText (fc) + dot + juce::String (juce::roundToInt (1000.0 * n / fs)) + " ms", b.reduced (6, 4), mono (10), col::label, juce::Justification::bottomRight);
}


//============================================================================== LINK: TUNE (one layer's tracks)
juce::Colour TuneView::memberColour (int layer, int j)
{
    // the layer's colour for the first track; the others shifted in hue and lightness so they read apart
    const auto c = col::layerLine (layer);
    switch (j % 6) { case 0: return c; case 1: return c.withRotatedHue (0.09f).brighter (0.35f); case 2: return c.withRotatedHue (-0.08f).brighter (0.15f);
                     case 3: return c.brighter (0.9f); case 4: return c.withRotatedHue (0.17f); default: return c.withRotatedHue (-0.16f).brighter (0.4f); }
}
std::vector<int> TuneView::members() const
{
    std::vector<int> m;
    for (int j = 0; j < bs::Telemetry::kMaxMembers; ++j) { const int s = proc.tele.linkMembers[(size_t) layer][(size_t) j].load(); if (s >= 0) m.push_back (s); }
    return m;
}
namespace
{
// a bell's level (dB) at f: the engine's x + (g - 1) k bp(x), as a continuous-time response
double bellDb (double f, double fc, double q, double gainDb)
{
    if (std::abs (gainDb) < 0.01 || fc <= 0) return 0.0;
    const double r = f / fc, g = std::pow (10.0, gainDb / 20.0);
    const std::complex<double> bp (0.0, r / q); const std::complex<double> den (1.0 - r * r, r / q);
    return 20.0 * std::log10 (std::abs (1.0 + (g - 1.0) * bp / den) + 1e-12);
}
double harmQ (int h, double width) { return std::max (0.3, std::max (2.0, (h + 1) / 0.8) / std::max (0.1, width)); }
}

void TuneView::paint (juce::Graphics& g)
{
    auto& B = proc.board(); auto& t = proc.tele;
    const auto b = getLocalBounds().toFloat();
    well (g, b); hits.clear(); nodes.clear(); chips.clear();
    const auto ms = members(); const int n = (int) ms.size();
    if (n == 0) { text (g, "NO TRACK HAS THIS ROLE", b, label (14), col::dim, juce::Justification::centred); return; }
    if (std::find (ms.begin(), ms.end(), sel) == ms.end()) sel = std::find (ms.begin(), ms.end(), proc.linkSlot()) != ms.end() ? proc.linkSlot() : ms[0];
    const double fs = t.fsNow.load(), f0 = t.f0.load();
    // the chips: one per track (click: edit it)
    float cx = b.getX() + 10;
    for (int j = 0; j < n; ++j)
    {
        const int s = ms[(size_t) j]; const auto c = memberColour (layer, j);
        juce::String nm = s == proc.linkSlot() && proc.isLink() ? juce::String ("THIS TRACK") : proc.linkName (s); if (nm.isEmpty()) nm = "TRACK " + juce::String (s + 1);
        const float w = juce::GlyphArrangement::getStringWidth (label (11), nm) * 1.3f + 30;
        const auto r = juce::Rectangle<float> (cx, b.getY() + 6, w, 20);
        if (s == sel) { g.setColour (c.withAlpha (0.22f)); g.fillRoundedRectangle (r, 4); g.setColour (c); g.drawRoundedRectangle (r, 4, 1.2f); }
        led (g, r.getX() + 11, r.getCentreY(), 3.5f, c);
        text (g, nm, r.withTrimmedLeft (20), label (11), s == sel ? col::white : col::label);
        chips.push_back ({ r, s }); cx += w + 6;
    }
    text (g, "NODE: DRAG GAIN" + dot + "LEFT/RIGHT, WHEEL: WIDTH" + dot + "DOUBLE-CLICK EMPTY: BAND" + dot + "RIGHT-CLICK: REMOVE", { cx + 8, b.getY() + 6, b.getRight() - 240 - cx, 20 }, label (10), col::dim, juce::Justification::centredRight);
    // the view: the layer's band and an octave either side (3 octaves at least)
    plot = juce::Rectangle<float> (b.getX() + 34, b.getY() + 34, b.getWidth() - 34 - 240, b.getHeight() - 34 - 18);
    double lowFc = 0, highFc = 0;
    { int prev = -1; for (int l = layer - 1; l >= 0; --l) if (t.active[(size_t) l]) { prev = l; break; }
      int next = -1; for (int l = layer + 1; l < bs::kLayers; ++l) if (t.active[(size_t) l]) { next = l; break; }
      if (prev >= 0) lowFc = t.fc[(size_t) std::min (prev, 3)].load(); if (next >= 0) highFc = t.fc[(size_t) std::min (layer, 3)].load(); }
    fLo = lowFc > 0 ? lowFc / 2 : (f0 > 0 ? f0 / 1.6 : 20); fHi = highFc > 0 ? highFc * 2 : std::min (20000.0, (lowFc > 0 ? lowFc : 40.0) * 32);
    if (fHi / fLo < 8) { const double c = std::sqrt (fLo * fHi); fLo = c / std::sqrt (8.0); fHi = c * std::sqrt (8.0); }
    fLo = std::max (20.0, fLo); fHi = std::min (20000.0, fHi);
    eqHalf = plot.getHeight() * 0.42f;
    g.setColour (col::grid);
    for (double f : { 20.0, 30.0, 50.0, 100.0, 200.0, 300.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
        if (f > fLo && f < fHi)
        {
            g.drawVerticalLine ((int) xOf (f), plot.getY(), plot.getBottom());
            text (g, f >= 1000 ? juce::String (f / 1000.0, 0) + "k" : juce::String ((int) f), { xOf (f) - 20, plot.getBottom() + 2, 40, 12 }, mono (9.5f), col::dim, juce::Justification::centred);
        }
    // the EQ scale (right side of the plot): 0 dB in the middle, +-12 dB
    for (int d : { -12, -6, 0, 6, 12 })
    {
        g.setColour (d == 0 ? col::faint : col::grid); g.drawHorizontalLine ((int) yEq ((float) d), plot.getX(), plot.getRight());
        text (g, (d > 0 ? "+" : "") + juce::String (d), { b.getX() + 2, yEq ((float) d) - 6, 28, 12 }, mono (9.5f), col::dim, juce::Justification::centredRight);
    }
    // the band edges: where this layer hands over
    for (double f : { lowFc, highFc })
        if (f > fLo && f < fHi) { juce::Path p; p.startNewSubPath (xOf (f), plot.getY()); p.lineTo (xOf (f), plot.getBottom()); g.setColour (col::white.withAlpha (0.7f)); g.fillPath (dashed (p)); }
    // the spectra (the selected track last, on top)
    const int cols = (int) plot.getWidth() / 2;
    float top = -200;
    std::vector<int> order; for (int s : ms) if (s != sel) order.push_back (s); order.push_back (sel);
    for (int s : ms) { spec.analyse (B.slots[(size_t) s].scope, fs, fLo, fHi, cols, db[(size_t) s], 0.55f); for (float v : db[(size_t) s]) top = std::max (top, v); }
    top = std::max (top, -60.0f) + 4; const float range = 60.0f;
    auto ySp = [&] (float v) { return plot.getBottom() - plot.getHeight() * juce::jlimit (0.0f, 1.0f, (v - (top - range)) / range); };
    auto specAt = [&] (int s, double f) { const int c = juce::jlimit (0, cols - 1, (int) ((xOf (f) - plot.getX()) / plot.getWidth() * cols)); return db[(size_t) s][(size_t) c]; };
    for (int s : order)
    {
        const int j = (int) (std::find (ms.begin(), ms.end(), s) - ms.begin()); const auto c = memberColour (layer, j); const bool on = s == sel;
        juce::Path line, fill;
        for (int k = 0; k < cols; ++k)
        {
            const float x = plot.getX() + plot.getWidth() * (k + 0.5f) / cols, y = ySp (db[(size_t) s][(size_t) k]);
            if (k == 0) { line.startNewSubPath (x, y); fill.startNewSubPath (x, plot.getBottom()); fill.lineTo (x, y); } else { line.lineTo (x, y); fill.lineTo (x, y); }
        }
        fill.lineTo (plot.getRight(), plot.getBottom()); fill.closeSubPath();
        g.setColour (c.withAlpha (on ? 0.38f : 0.16f)); g.fillPath (fill);
        glowStroke (g, line, c.withAlpha (on ? 1.0f : 0.55f), on ? 1.6f : 1.1f, on ? 0.8f : 0.3f);
    }
    // the harmonics, marked on each track's spectrum
    if (f0 > 0)
        for (int h = 0; h < bs::kHarm; ++h)
        {
            const double f = f0 * (h + 1); if (f < fLo || f > fHi) continue;
            const float x = xOf (f);
            g.setColour (col::white.withAlpha (0.10f)); g.drawVerticalLine ((int) x, plot.getY(), plot.getBottom());
            text (g, juce::String (h + 1), { x - 10, plot.getY() + 2, 20, 11 }, mono (9.5f), col::label, juce::Justification::centred);
            for (int j = 0; j < n; ++j)
            {
                const int s = ms[(size_t) j]; const float y = ySp (specAt (s, f));
                const float r = s == sel ? 3.5f : 2.5f; const auto c = memberColour (layer, j);
                g.setColour (c.withAlpha (0.3f)); g.fillEllipse (x - r * 2, y - r * 2, r * 4, r * 4);
                g.setColour (s == sel ? col::white : c); g.fillEllipse (x - r, y - r, r * 2, r * 2);
            }
        }
    // the EQ lines: the others faint, the selected one bright, with its nodes
    for (int s : order)
    {
        auto& sl = B.slots[(size_t) s]; const int j = (int) (std::find (ms.begin(), ms.end(), s) - ms.begin()); const auto c = memberColour (layer, j); const bool on = s == sel;
        juce::Path eq, eqBest;
        for (int k = 0; k <= cols; ++k)
        {
            const float x = plot.getX() + plot.getWidth() * k / cols; const double f = fOf (x);
            double d = 0, dBest = 0;
            if (f0 > 0) for (int h = sl.hLo.load(); h >= 0 && h <= sl.hHi.load(); ++h)
            {
                const double q = harmQ (h, sl.hw[(size_t) h].load());
                d += bellDb (f, f0 * (h + 1), q, sl.heq[(size_t) h].load());
                dBest += bellDb (f, f0 * (h + 1), q, sl.heq[(size_t) h].load() + sl.bestCut[(size_t) h].load());
            }
            for (int bnd = 0; bnd < bs::kFree; ++bnd) if (sl.fbOn[(size_t) bnd].load()) { const double fb = bellDb (f, sl.fbF[(size_t) bnd].load(), sl.fbQ[(size_t) bnd].load(), sl.fbG[(size_t) bnd].load()); d += fb; dBest += fb; }
            const float y = yEq ((float) juce::jlimit (-24.0, 24.0, d)), yb = yEq ((float) juce::jlimit (-24.0, 24.0, dBest));
            if (k == 0) { eq.startNewSubPath (x, y); eqBest.startNewSubPath (x, yb); } else { eq.lineTo (x, y); eqBest.lineTo (x, yb); }
        }
        if (on) { g.setColour (c.withAlpha (0.5f)); g.fillPath (dashed (eqBest, 2, 3)); glowStroke (g, eq, col::white, 1.8f, 0.6f); }
        else { g.setColour (c.withAlpha (0.35f)); g.strokePath (eq, juce::PathStrokeType (1.0f)); }
    }
    {
        auto& sl = B.slots[(size_t) sel]; const int j = (int) (std::find (ms.begin(), ms.end(), sel) - ms.begin()); const auto c = memberColour (layer, j);
        juce::String tip;
        if (f0 > 0)
            for (int h = sl.hLo.load(); h >= 0 && h <= sl.hHi.load(); ++h)
            {
                const double f = f0 * (h + 1); if (f < fLo || f > fHi) continue;
                const float gain = sl.heq[(size_t) h].load(), w = sl.hw[(size_t) h].load();
                const juce::Point<float> p (xOf (f), yEq (gain));
                const bool hot = (drag.kind == 0 && drag.idx == h) || p.getDistanceFrom (hover) < 9;
                g.setColour (c.withAlpha (0.3f)); g.fillEllipse (p.x - 9, p.y - 9, 18, 18);
                g.setColour (hot ? col::white : c); g.fillEllipse (p.x - 5.5f, p.y - 5.5f, 11, 11);
                g.setColour (juce::Colour (0xff0a0d10)); g.drawEllipse (p.x - 5.5f, p.y - 5.5f, 11, 11, 1.2f);
                nodes.push_back ({ p, 0, h });
                if (hot) tip = "H" + juce::String (h + 1) + dot + juce::String (juce::roundToInt (f)) + " Hz" + dot + (gain >= 0 ? "+" : "") + juce::String (gain, 1) + " dB" + dot + "WIDTH " + times + juce::String (w, 2)
                              + (sl.bestCut[(size_t) h].load() < -0.3f ? dot + "BEST " + juce::String (sl.bestCut[(size_t) h].load(), 1) : juce::String());
            }
        for (int bnd = 0; bnd < bs::kFree; ++bnd)
        {
            if (! sl.fbOn[(size_t) bnd].load()) continue;
            const float f = sl.fbF[(size_t) bnd].load(), gain = sl.fbG[(size_t) bnd].load();
            if (f < fLo || f > fHi) continue;
            const juce::Point<float> p (xOf (f), yEq (gain));
            const bool hot = (drag.kind == 1 && drag.idx == bnd) || p.getDistanceFrom (hover) < 9;
            juce::Path dm; dm.addPolygon (p, 4, 8.0f, juce::MathConstants<float>::pi * 0.25f);
            g.setColour (c.withAlpha (0.3f)); g.fillEllipse (p.x - 10, p.y - 10, 20, 20);
            g.setColour (hot ? col::white : col::text); g.fillPath (dm); g.setColour (c); g.strokePath (dm, juce::PathStrokeType (1.6f));
            nodes.push_back ({ p, 1, bnd });
            if (hot) tip = "BAND " + juce::String (bnd + 1) + dot + juce::String (juce::roundToInt (f)) + " Hz" + dot + (gain >= 0 ? "+" : "") + juce::String (gain, 1) + " dB" + dot + "Q " + juce::String (sl.fbQ[(size_t) bnd].load(), 2);
        }
        if (tip.isNotEmpty()) glowText (g, tip, { plot.getX() + 8, plot.getBottom() - 18, plot.getWidth() - 16, 14 }, mono (10.5f), col::white);
        if (f0 <= 0) text (g, "PLAY THE BASSES: THE HARMONICS APPEAR WITH THE NOTE", plot, label (13), col::dim, juce::Justification::centred);
    }
    // the faders: each track's BALANCE in the role, its MATCH gain, mute, EQ reset
    const auto faders = b.withTrimmedLeft (b.getWidth() - 236).reduced (6, 8).withTrimmedTop (26);
    const float fw = std::min (78.0f, faders.getWidth() / (float) n);
    for (int j = 0; j < n; ++j)
    {
        const int s = ms[(size_t) j]; auto& sl = B.slots[(size_t) s]; const auto c = memberColour (layer, j);
        const auto col0 = juce::Rectangle<float> (faders.getX() + j * fw, faders.getY(), fw - 6, faders.getHeight());
        text (g, "BALANCE", { col0.getX(), col0.getY(), col0.getWidth(), 13 }, label (9.5f), c, juce::Justification::centred);
        const auto groove = juce::Rectangle<float> (col0.getCentreX() - 3, col0.getY() + 20, 6, col0.getHeight() - 96);
        well (g, groove, 3);
        const float bal = sl.bal.load(), yb = groove.getBottom() - groove.getHeight() * (bal + 12.0f) / 24.0f;
        g.setColour (col::faint); g.drawHorizontalLine ((int) groove.getCentreY(), groove.getX() - 8, groove.getRight() + 8);
        g.setColour (c.withAlpha (0.35f)); g.fillRoundedRectangle (juce::Rectangle<float> (col0.getCentreX() - 15, yb - 7, 30, 14).expanded (3), 5);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffd5dde4), 0, yb - 6, juce::Colour (0xff5b6670), 0, yb + 6, false));
        g.fillRoundedRectangle (col0.getCentreX() - 15, yb - 6, 30, 12, 3);
        g.setColour (c); g.fillRect (col0.getCentreX() - 11, yb - 1, 22.0f, 2.0f);
        hits.push_back ({ groove.expanded (16, 10), s, 1 });
        text (g, (bal >= 0 ? "+" : "") + juce::String (bal, 1) + " dB", { col0.getX(), groove.getBottom() + 5, col0.getWidth(), 13 }, mono (10.5f), col::white, juce::Justification::centred);
        text (g, "MATCH " + juce::String (sl.matchDb.load() >= 0 ? "+" : "") + juce::String (sl.matchDb.load(), 1), { col0.getX(), groove.getBottom() + 19, col0.getWidth(), 12 }, mono (9), col::dim, juce::Justification::centred);
        const auto mk = juce::Rectangle<float> (col0.getCentreX() - 26, col0.getBottom() - 34, 24, 18), rk = juce::Rectangle<float> (col0.getCentreX() + 2, col0.getBottom() - 34, 26, 18);
        key (g, mk, "M", sl.muted.load(), false, col::bad); key (g, rk, "EQ 0", false, false);
        hits.push_back ({ mk, s, 2 }); hits.push_back ({ rk, s, 3 });
    }
}

void TuneView::mouseDown (const juce::MouseEvent& e)
{
    drag = {};
    auto& B = proc.board();
    for (auto& [r, s] : chips) if (r.contains (e.position)) { sel = s; repaint(); return; }
    for (const auto& h : hits)
        if (h.r.contains (e.position))
        {
            auto& sl = B.slots[(size_t) h.slot];
            if (h.kind == 2) { proc.setTrackValue (h.slot, "mute", sl.muted.load() ? 0.0f : 1.0f); return; }
            if (h.kind == 3)
            {
                for (int k = 1; k <= bs::kHarm; ++k) { proc.setTrackValue (h.slot, "heq" + juce::String (k), 0.0f); proc.setTrackValue (h.slot, "hw" + juce::String (k), 1.0f); }
                for (int k = 1; k <= bs::kFree; ++k) proc.setTrackValue (h.slot, "fbOn" + juce::String (k), 0.0f);
                return;
            }
            drag.kind = 2; drag.slot = h.slot; drag.g0 = sl.bal.load(); return;
        }
    if (sel < 0) return;
    auto& sl = B.slots[(size_t) sel];
    for (const auto& nd : nodes)
        if (nd.p.getDistanceFrom (e.position) < 10)
        {
            if (nd.kind == 1 && e.mods.isPopupMenu()) { proc.setTrackValue (sel, "fbOn" + juce::String (nd.idx + 1), 0.0f); return; }
            drag.kind = nd.kind; drag.idx = nd.idx; drag.slot = sel;
            if (nd.kind == 0) { drag.g0 = sl.heq[(size_t) nd.idx].load(); drag.w0 = sl.hw[(size_t) nd.idx].load(); }
            else { drag.g0 = sl.fbG[(size_t) nd.idx].load(); drag.f0 = sl.fbF[(size_t) nd.idx].load(); }
            return;
        }
    // a click near another track's spectrum: edit that one
    if (plot.contains (e.position))
    {
        const int cols = std::max (1, (int) plot.getWidth() / 2), c = juce::jlimit (0, cols - 1, (int) ((e.position.x - plot.getX()) / plot.getWidth() * cols));
        int best = -1; float bestD = 14;
        float top = -200; for (int s : members()) for (float v : db[(size_t) s]) top = std::max (top, v); top = std::max (top, -60.0f) + 4;
        for (int s : members())
        {
            if (db[(size_t) s].size() <= (size_t) c) continue;
            const float y = plot.getBottom() - plot.getHeight() * juce::jlimit (0.0f, 1.0f, (db[(size_t) s][(size_t) c] - (top - 60.0f)) / 60.0f);
            if (std::abs (y - e.position.y) < bestD) { bestD = std::abs (y - e.position.y); best = s; }
        }
        if (best >= 0) { sel = best; repaint(); }
    }
}

void TuneView::mouseDrag (const juce::MouseEvent& e)
{
    if (drag.kind < 0) return;
    const float fine = e.mods.isShiftDown() || e.mods.isAltDown() ? 0.2f : 1.0f;
    const float dy = (float) e.getDistanceFromDragStartY(), dx = (float) e.getDistanceFromDragStartX();
    auto rnd = [] (float v, float step) { return std::round (v / step) * step; };
    if (drag.kind == 2)
    {
        const float v = juce::jlimit (-12.0f, 12.0f, drag.g0 - dy * 24.0f / std::max (60.0f, getHeight() - 130.0f) * fine);
        proc.setTrackValue (drag.slot, "bal", rnd (v, 0.1f)); return;
    }
    const float gain = juce::jlimit (-12.0f, 12.0f, drag.g0 - dy * 12.0f / eqHalf * fine);
    if (drag.kind == 0)
    {
        const float w = juce::jlimit (0.25f, 4.0f, drag.w0 * std::pow (2.0f, dx / 90.0f * fine));   // left/right: the width
        proc.setTrackValue (drag.slot, "heq" + juce::String (drag.idx + 1), rnd (gain, 0.1f));
        proc.setTrackValue (drag.slot, "hw" + juce::String (drag.idx + 1), rnd (w, 0.01f));
    }
    else
    {
        const float f = (float) juce::jlimit (20.0, 4000.0, drag.f0 * std::pow (fHi / fLo, (double) dx / plot.getWidth() * fine));
        proc.setTrackValue (drag.slot, "fbG" + juce::String (drag.idx + 1), rnd (gain, 0.1f));
        proc.setTrackValue (drag.slot, "fbF" + juce::String (drag.idx + 1), rnd (f, 0.5f));
    }
}

void TuneView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (sel < 0) return;
    auto& sl = proc.board().slots[(size_t) sel]; const float step = w.deltaY > 0 ? 1.12f : 1.0f / 1.12f;
    for (const auto& nd : nodes)
        if (nd.p.getDistanceFrom (e.position) < 12)
        {
            if (nd.kind == 0) proc.setTrackValue (sel, "hw" + juce::String (nd.idx + 1), juce::jlimit (0.25f, 4.0f, sl.hw[(size_t) nd.idx].load() * step));
            else proc.setTrackValue (sel, "fbQ" + juce::String (nd.idx + 1), juce::jlimit (0.3f, 8.0f, sl.fbQ[(size_t) nd.idx].load() / step));
            return;
        }
}

void TuneView::mouseDoubleClick (const juce::MouseEvent& e)
{
    for (const auto& h : hits) if (h.r.contains (e.position) && h.kind == 1) { proc.setTrackValue (h.slot, "bal", 0.0f); return; }
    if (sel < 0) return;
    for (const auto& nd : nodes)
        if (nd.p.getDistanceFrom (e.position) < 10)
        {
            if (nd.kind == 0) { proc.setTrackValue (sel, "heq" + juce::String (nd.idx + 1), 0.0f); proc.setTrackValue (sel, "hw" + juce::String (nd.idx + 1), 1.0f); }
            else proc.setTrackValue (sel, "fbG" + juce::String (nd.idx + 1), 0.0f);
            return;
        }
    // empty space: a new free band there (the first one not in use)
    if (! plot.contains (e.position)) return;
    auto& sl = proc.board().slots[(size_t) sel];
    for (int bnd = 0; bnd < bs::kFree; ++bnd)
        if (! sl.fbOn[(size_t) bnd].load())
        {
            const juce::String k (bnd + 1);
            proc.setTrackValue (sel, "fbF" + k, (float) juce::jlimit (20.0, 4000.0, fOf (e.position.x)));
            proc.setTrackValue (sel, "fbG" + k, juce::jlimit (-12.0f, 12.0f, std::round ((plot.getCentreY() - e.position.y) / eqHalf * 12.0f * 10) / 10));
            proc.setTrackValue (sel, "fbQ" + k, 1.5f); proc.setTrackValue (sel, "fbOn" + k, 1.0f);
            return;
        }
}

//============================================================================== FOCUS: the low end
void LowEndDisplay::paint (juce::Graphics& g)
{
    auto& t = proc.tele; const auto b = getLocalBounds().toFloat(); const auto plot = b.withTrimmedBottom (16);
    well (g, plot);
    const double fs = t.fsNow.load();
    const float monoHz = proc.param ("monoF");
    if (monoHz >= 20) { hatch (g, plot.withWidth (xOf (std::min (500.0f, monoHz)))); text (g, "MONO BELOW " + juce::String (juce::roundToInt (monoHz)) + " Hz", plot.withHeight (18).translated (8, 4), label (11), col::label); }
    g.setColour (col::grid);
    for (double f : { 30.0, 50.0, 100.0, 200.0 }) g.drawVerticalLine ((int) xOf (f), plot.getY(), plot.getBottom());
    for (int i = 1; i < 4; ++i) g.drawHorizontalLine ((int) (plot.getY() + plot.getHeight() * i / 4), plot.getX(), plot.getRight());
    const int cols = (int) plot.getWidth() / 2;
    spec.analyse (t.inScope, fs, 20.0, 500.0, cols, dbIn, 0.6f);
    spec.analyse (t.outScope, fs, 20.0, 500.0, cols, dbOut, 0.6f);
    float top = -120; for (auto v : dbIn) top = std::max (top, v); for (auto v : dbOut) top = std::max (top, v);
    top = std::max (top, -60.0f) + 3;
    auto yOf = [&] (float v) { return plot.getBottom() - plot.getHeight() * juce::jlimit (0.0f, 1.0f, (v - (top - 60.0f)) / 60.0f) * 0.9f; };
    auto X = [&] (int c) { return plot.getX() + plot.getWidth() * (c + 0.5f) / cols; };
    juce::Path after, fill, before, mud, boost;
    for (int c = 0; c < cols; ++c)
    {
        const float x = X (c), ya = yOf (dbOut[(size_t) c]), yb = yOf (dbIn[(size_t) c]);
        if (c == 0) { after.startNewSubPath (x, ya); before.startNewSubPath (x, yb); fill.startNewSubPath (x, plot.getBottom()); fill.lineTo (x, ya); }
        else { after.lineTo (x, ya); before.lineTo (x, yb); fill.lineTo (x, ya); }
        if (dbIn[(size_t) c] - dbOut[(size_t) c] > 1.5f) mud.addRectangle (x - plot.getWidth() / cols * 0.5f, yb, plot.getWidth() / cols + 0.5f, ya - yb);
        else if (dbOut[(size_t) c] - dbIn[(size_t) c] > 1.5f) boost.addRectangle (x - plot.getWidth() / cols * 0.5f, ya, plot.getWidth() / cols + 0.5f, yb - ya);
    }
    fill.lineTo (plot.getRight(), plot.getBottom()); fill.closeSubPath();
    juce::ColourGradient ramp (col::layer (0), plot.getX(), 0, col::ion, plot.getRight(), 0, false);
    ramp.addColour (0.3, col::layer (1)); ramp.addColour (0.62, col::layer (2));
    { juce::Graphics::ScopedSaveState s (g); g.setGradientFill (ramp); g.setOpacity (0.72f); g.fillPath (fill); }
    g.setColour (col::bad.withAlpha (0.55f)); g.fillPath (mud); g.setColour (col::ok.withAlpha (0.45f)); g.fillPath (boost);
    g.setColour (col::label); g.fillPath (dashed (before, 5, 3));
    const double f0 = t.f0.load();
    if (f0 > 0)
        for (int h = 1; h <= 8; ++h)
        {
            const double f = f0 * h; if (f > 500) break;
            const float x = plot.getX() + xOf (f);
            g.setColour (juce::Colours::white.withAlpha (h == 1 ? 0.55f : 0.3f)); g.drawVerticalLine ((int) x, plot.getY() + 18, plot.getBottom());
            text (g, h == 1 ? juce::String ("f0") : juce::String (h), { x - 12, plot.getY() + 4, 24, 13 }, mono (10), col::white, juce::Justification::centred);
        }
    // the region: shaded outside, a handle at each edge (MANUAL: drag them; AUTO: dragging one switches to MANUAL)
    const bool man = proc.param ("regMode") > 0.5f;
    const float sx = plot.getX() + xOf (t.splitHz.load()), lx = plot.getX() + xOf (std::max (20.0f, t.regLoHz.load()));
    g.setColour (juce::Colours::black.withAlpha (0.28f));
    g.fillRect (juce::Rectangle<float> (sx, plot.getY(), plot.getRight() - sx, plot.getHeight()));
    if (lx > plot.getX() + 1) g.fillRect (juce::Rectangle<float> (plot.getX(), plot.getY(), lx - plot.getX(), plot.getHeight()));
    drawGainCurve (g, plot);
    for (int k = 0; k < 2; ++k)
    {
        const float x = k == 0 ? lx : sx; const bool hot = dragging == k || (dragging < 0 && hoverHandle == k);
        if (k == 0 && ! man && ! hot) continue;
        g.setColour (col::ember.withAlpha (man ? 0.85f : 0.5f)); g.drawLine (x, plot.getY(), x, plot.getBottom(), hot ? 2.0f : 1.2f);
        const auto knob = juce::Rectangle<float> (x - 6, plot.getY() + plot.getHeight() * 0.5f - 14, 12, 28);
        g.setColour (col::ember.withAlpha (man || hot ? 1.0f : 0.55f)); g.fillRoundedRectangle (knob, 3);
        g.setColour (juce::Colours::black.withAlpha (0.5f)); for (int i = -1; i <= 1; ++i) g.drawHorizontalLine ((int) (knob.getCentreY() + i * 5), knob.getX() + 3, knob.getRight() - 3);
    }
    for (auto [f, s] : { std::pair { 20.0, "20" }, { 30.0, "30" }, { 50.0, "50" }, { 100.0, "100" }, { 200.0, "200" }, { 500.0, "500 Hz" } })
        text (g, s, { xOf (f) - (f >= 500 ? 50.0f : f <= 20 ? 0.0f : 14.0f), plot.getBottom() + 2, 50, 13 }, mono (10), col::label, f >= 500 ? juce::Justification::centredRight : f <= 20 ? juce::Justification::centredLeft : juce::Justification::centred);
}

// the gain curve: what FOCUS does to each frequency right now - the region's gain through its edges (the same filter
// design as the band itself) and the CLEAN MUD notches - filled down to 0 dB. Its own scale: 0 dB in the middle,
// +-9 dB to the top and bottom.
void LowEndDisplay::drawGainCurve (juce::Graphics& g, juce::Rectangle<float> plot)
{
    auto& t = proc.tele;
    const float hi = t.splitHz.load(), lo = t.regLoHz.load(), edge = t.curveEdgeOct.load(), fsL = t.curveFsL.load();
    if (std::abs (hi - keyHi) > 0.002f * hi || std::abs (lo - keyLo) > 0.01f || edge != keyEdge || fsL != keyFsL)
    {
        bs::LinBand::designLP (hHi, hi * bs::LinBand::softShift (edge), fsL, edge);   // (exactly as the band: setBand)
        if (lo > 21.0f) bs::LinBand::designLP (hLo, lo / bs::LinBand::softShift (edge), fsL, edge); else hLo.assign ((size_t) bs::LinBand::kTaps, 0.0);
        keyHi = hi; keyLo = lo; keyEdge = edge; keyFsL = fsL;
    }
    const double gain = t.curveGain.load(), clean = t.curveClean.load();
    const float zeroY = plot.getCentreY(), half = plot.getHeight() * 0.42f;
    auto yOf = [&] (double db) { return zeroY - (float) juce::jlimit (-1.1, 1.1, db / 9.0) * half; };
    juce::Path line, area; bool any = false;
    const int n = (int) plot.getWidth() / 3;
    for (int i = 0; i <= n; ++i)
    {
        const float x = plot.getX() + plot.getWidth() * i / n;
        const double f = 20.0 * std::pow (25.0, (double) i / n);
        const double H = bs::LinBand::responseLP (hHi, f, fsL) - bs::LinBand::responseLP (hLo, f, fsL);
        double gf = gain;
        for (int k = 0; k < 4; ++k)
        {
            const double fn = t.curveNotchHz[(size_t) k].load(); if (fn <= 0 || clean <= 0) continue;
            const double r = f / fn, a = 1 - r * r, nm = std::abs (a) / std::sqrt (a * a + (r / 3.0) * (r / 3.0));
            gf *= 1 + clean * (nm - 1);
        }
        const double G = 1 + (gf - 1) * H;
        const double db = 20 * std::log10 (std::max (1e-3, std::abs (G)));
        any = any || std::abs (db) > 0.05;
        const float y = yOf (db);
        if (i == 0) { line.startNewSubPath (x, y); area.startNewSubPath (x, zeroY); area.lineTo (x, y); } else { line.lineTo (x, y); area.lineTo (x, y); }
    }
    area.lineTo (plot.getRight(), zeroY); area.closeSubPath();
    // 0 dB and the scale
    g.setColour (juce::Colours::white.withAlpha (0.16f)); g.drawHorizontalLine ((int) zeroY, plot.getX(), plot.getRight());
    for (auto [db, s] : { std::pair { 6.0, "+6" }, { 0.0, "0" }, { -6.0, "-6" } })
        text (g, s, { plot.getRight() - 30, yOf (db) - 7, 24, 14 }, mono (9.5f), col::label.withAlpha (0.8f), juce::Justification::centredRight);
    text (g, "GAIN dB", { plot.getRight() - 62, plot.getY() + 4, 56, 13 }, mono (9.5f), col::ember.withAlpha (0.9f), juce::Justification::centredRight);
    if (! any) { g.setColour (col::ember.withAlpha (0.55f)); g.strokePath (line, juce::PathStrokeType (1.4f)); return; }
    {   // fill: strongest at the curve, fading toward 0 dB (both ways)
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (plot.toNearestInt());
        const auto bb = line.getBounds();
        const float far = std::abs (bb.getY() - zeroY) > std::abs (bb.getBottom() - zeroY) ? bb.getY() : bb.getBottom();
        juce::ColourGradient cg (col::ember.withAlpha (0.55f), 0, far, col::ember.withAlpha (0.04f), 0, zeroY, false);
        g.setGradientFill (cg); g.fillPath (area);
    }
    g.setColour (col::ember.withAlpha (0.25f)); g.strokePath (line, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (juce::Colour (0xffffd2b0)); g.strokePath (line, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

// the region's handles: 0 = low, 1 = high
int LowEndDisplay::handleAt (juce::Point<float> p) const
{
    auto& t = proc.tele; const float sx = xOf (t.splitHz.load()), lx = xOf (std::max (20.0f, t.regLoHz.load()));
    if (std::abs (p.x - sx) < 9) return 1;
    if (std::abs (p.x - lx) < 9 && (proc.param ("regMode") > 0.5f || lx > 2)) return 0;
    if (proc.param ("regMode") < 0.5f && p.x < 9) return 0;
    return -1;
}
void LowEndDisplay::mouseMove (const juce::MouseEvent& e) { const int h2 = handleAt (e.position); if (h2 != hoverHandle) { hoverHandle = h2; repaint(); } setMouseCursor (h2 >= 0 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor); }
void LowEndDisplay::mouseDown (const juce::MouseEvent& e)
{
    dragging = handleAt (e.position); if (dragging < 0) return;
    auto set = [&] (const char* id, float v) { if (auto* q = proc.apvts.getParameter (id)) { q->beginChangeGesture(); q->setValueNotifyingHost (q->convertTo0to1 (v)); q->endChangeGesture(); } };
    if (proc.param ("regMode") < 0.5f)
    {   // from AUTO: start MANUAL where AUTO is now
        set ("regLo", 20.0f); set ("regHi", juce::jlimit (25.0f, 300.0f, proc.tele.splitHz.load())); set ("regMode", 1.0f);
    }
    if (auto* q = proc.apvts.getParameter (dragging == 0 ? "regLo" : "regHi")) q->beginChangeGesture();
}
void LowEndDisplay::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging < 0) return;
    const double f = juce::jlimit (20.0, 300.0, 20.0 * std::pow (25.0, juce::jlimit (0.0, 1.0, (double) e.position.x / getWidth())));
    const float lo = proc.param ("regLo"), hi = proc.param ("regHi");
    const float v = dragging == 0 ? (float) std::min (f, hi / 1.25) : (float) std::max (f, lo * 1.25);
    if (auto* q = proc.apvts.getParameter (dragging == 0 ? "regLo" : "regHi")) q->setValueNotifyingHost (q->convertTo0to1 (v));
    repaint();
}
void LowEndDisplay::mouseUp (const juce::MouseEvent&) { if (dragging >= 0) if (auto* q = proc.apvts.getParameter (dragging == 0 ? "regLo" : "regHi")) q->endChangeGesture(); dragging = -1; }

void EvenNotesView::paint (juce::Graphics& g)
{
    auto& t = proc.tele; const auto b = getLocalBounds().toFloat(); const auto plot = b.withTrimmedBottom (16);
    well (g, plot);
    std::vector<int> notes; for (int i = 6; i >= 0; --i) { const int n = t.recentNotes[(size_t) i].load(); if (n >= 0) notes.push_back (n); }
    if (notes.empty()) { text (g, "THE NOTES' LEVELS APPEAR AS THE BASS PLAYS", plot, label (12), col::dim, juce::Justification::centred); return; }
    float lo = 0, hi = -200, mean = 0; int cnt = 0;
    for (int n : notes)
    {
        const float a = t.noteBefore[(size_t) n].load(), c = t.noteAfter[(size_t) n].load();
        if (a > -100) { hi = std::max (hi, a); lo = std::min (lo, a); mean += a; ++cnt; }
        if (c > -100) { hi = std::max (hi, c); lo = std::min (lo, c); }
    }
    mean = cnt > 0 ? mean / cnt : -40; hi += 2; lo = hi - std::max (18.0f, hi - lo + 4);
    auto Y = [&] (float v) { return plot.getBottom() - (plot.getHeight() - 14) * juce::jlimit (0.0f, 1.0f, (v - lo) / (hi - lo)); };
    const float slot = plot.getWidth() / 7.0f;
    for (size_t i = 0; i < notes.size(); ++i)
    {
        const int n = notes[i]; const float x = plot.getX() + slot * (float) i + slot * 0.5f;
        const float a = t.noteBefore[(size_t) n].load(), c = t.noteAfter[(size_t) n].load();
        if (a > -100) { g.setColour (col::faint); g.fillRect (juce::Rectangle<float> (x - 24, Y (a), 22, plot.getBottom() - Y (a))); }
        if (c > -100) { g.setColour (col::ember.withAlpha (0.25f)); g.fillRect (juce::Rectangle<float> (x + 0, Y (c), 22, plot.getBottom() - Y (c)).expanded (2, 0)); g.setColour (col::ember); g.fillRect (juce::Rectangle<float> (x + 1, Y (c), 20, plot.getBottom() - Y (c))); }
        text (g, noteNameMidi (n), { x - 30, plot.getBottom() + 2, 60, 13 }, mono (10), col::text, juce::Justification::centred);
    }
    juce::Path tl; tl.startNewSubPath (plot.getX(), Y (mean)); tl.lineTo (plot.getRight(), Y (mean));
    g.setColour (col::white.withAlpha (0.6f)); g.fillPath (dashed (tl, 4, 3));
    text (g, "TARGET", { plot.getRight() - 70, Y (mean) - 15, 64, 13 }, mono (10), col::text, juce::Justification::centredRight);
}

void PunchView::paint (juce::Graphics& g)
{
    auto& t = proc.tele; const auto b = getLocalBounds().toFloat(); const auto plot = b.withTrimmedBottom (16);
    well (g, plot);
    if (t.hits.load() == 0) { text (g, "THE LOW END'S HITS APPEAR AS THEY PLAY", plot, label (12), col::dim, juce::Justification::centred); return; }
    std::array<float, 500> a {}, o {};
    float mx = 1e-9f; for (int i = 0; i < 500; ++i) { a[(size_t) i] = t.envIn[(size_t) i].load(); o[(size_t) i] = t.envOut[(size_t) i].load(); mx = std::max ({ mx, a[(size_t) i], o[(size_t) i] }); }
    auto P = [&] (const std::array<float, 500>& e, bool closed)
    {
        juce::Path p;
        for (int i = 0; i < 500; ++i)
        {
            const float x = plot.getX() + plot.getWidth() * i / 499.0f, y = plot.getBottom() - (plot.getHeight() - 16) * e[(size_t) i] / mx;
            if (i == 0) { if (closed) { p.startNewSubPath (x, plot.getBottom()); p.lineTo (x, y); } else p.startNewSubPath (x, y); } else p.lineTo (x, y);
        }
        if (closed) { p.lineTo (plot.getRight(), plot.getBottom()); p.closeSubPath(); }
        return p;
    };
    g.setColour (col::ember.withAlpha (0.3f)); g.fillPath (P (o, true));
    glowStroke (g, P (o, false), col::ember, 1.5f, 0.7f);
    g.setColour (col::label); g.fillPath (dashed (P (a, false), 5, 3));
    // the punch (the first 30 ms) and how much sooner the tail falls 20 dB under the peak
    float pa = 0, po = 0; int ia = 0, io = 0;
    for (int i = 0; i < 30; ++i) { pa = std::max (pa, a[(size_t) i]); po = std::max (po, o[(size_t) i]); }
    for (int i = 499; i >= 0; --i) if (a[(size_t) i] > pa * 0.1f) { ia = i; break; }
    for (int i = 499; i >= 0; --i) if (o[(size_t) i] > po * 0.1f) { io = i; break; }
    const float punchDb = (float) juce::Decibels::gainToDecibels (po / std::max (1e-9f, pa));
    text (g, (punchDb >= 0 ? "+" : "") + juce::String (punchDb, 1) + " dB PUNCH", { plot.getX() + 40, plot.getY() + 4, 160, 13 }, mono (10), col::text);
    text (g, "TAIL " + juce::String (io - ia >= 0 ? "+" : juce::String::fromUTF8 ("\xe2\x88\x92")) + juce::String (std::abs (io - ia)) + " ms", { plot.getRight() - 170, plot.getY() + plot.getHeight() * 0.5f, 160, 13 }, mono (10), col::text, juce::Justification::centredRight);
    for (auto [ms, s] : { std::pair { 0, "0" }, { 250, "250" }, { 500, "500 ms" } })
        text (g, s, { plot.getX() + plot.getWidth() * ms / 500.0f - (ms == 500 ? 60.0f : ms == 0 ? 0.0f : 20.0f), plot.getBottom() + 2, 60, 13 }, mono (10), col::label, ms == 500 ? juce::Justification::centredRight : ms == 0 ? juce::Justification::centredLeft : juce::Justification::centred);
}

//============================================================================== the UI
BassyncerUI::BassyncerUI (BassyncerProcessor& p) : proc (p), handover (p), notes (p), waves (p), tune (p), lowEnd (p), evenView (p), punch (p)
{
    logo = juce::ImageFileFormat::loadFrom (BinaryData::bassyncer_logo_png, BinaryData::bassyncer_logo_pngSize);   // (kept by this editor, not a cache that outlives it)
    modeMix = std::make_unique<Key> (p, "mode", "MIX", 0, col::ion, true); modeFocus = std::make_unique<Key> (p, "mode", "FOCUS", 1, col::ion, true);
    live = std::make_unique<Key> (p, "hq", "LIVE", 0, col::ion, true); hq = std::make_unique<Key> (p, "hq", "HQ", 1, col::ion, true);
    srcSc = std::make_unique<Key> (p, "source", "SC", 0, col::ion, true); srcLink = std::make_unique<Key> (p, "source", "LINK", 1, col::ion, true);
    for (auto* k : { modeMix.get(), modeFocus.get(), live.get(), hq.get(), srcSc.get(), srcLink.get() }) addAndMakeVisible (k);
    // MIX
    for (auto* c : std::initializer_list<juce::Component*> { &handover, &notes, &waves }) addAndMakeVisible (c);
    addChildComponent (tune);
    mixKnobs.push_back (std::make_unique<Knob> (p, "h1", "HANDOVER", col::white));
    mixKnobs.push_back (std::make_unique<Knob> (p, "glide", "GLIDE", col::layer (4)));
    mixKnobs.push_back (std::make_unique<Knob> (p, "monoMix", "MONO BELOW", col::layer (4)));
    mixKnobs.push_back (std::make_unique<Knob> (p, "even", "EVEN", col::layer (2)));
    mixKnobs.push_back (std::make_unique<Knob> (p, "lvl0", "SUB TRIM", col::layer (1)));
    for (int i = 0; i < bs::kLayers; ++i) { levelKnobs[(size_t) i] = std::make_unique<Knob> (p, "lvl" + juce::String (i), i == 0 ? juce::String ("SUB TRIM") : juce::String (bs::layerName (i)) + " LEVEL", col::layer (i == 0 ? 1 : i)); addChildComponent (*levelKnobs[(size_t) i]); }
    mixKnobs.push_back (std::make_unique<Knob> (p, "outMix", "OUTPUT", col::ion));
    mixKnobs.push_back (std::make_unique<Knob> (p, "glue", "GLUE", col::layer (2)));
    for (auto& k : mixKnobs) addAndMakeVisible (*k);
    const char* styles[] = { "SUBTLE", "MEDIUM", "PUNCH" };
    for (int i = 0; i < 3; ++i)
    {
        glueKeys[(size_t) i] = std::make_unique<Key> (p, "glueStyle", styles[i], i, col::layer (2), true); addAndMakeVisible (*glueKeys[(size_t) i]);
        glueFKeys[(size_t) i] = std::make_unique<Key> (p, "glueFStyle", styles[i], i, col::layer (2), true); addAndMakeVisible (*glueFKeys[(size_t) i]);
    }
    lMatch = std::make_unique<ValueField> (p, "lmatch", col::text); lBest = std::make_unique<ValueField> (p, "lbest", col::text);
    addChildComponent (*lMatch); addChildComponent (*lBest);
    phaseAuto = std::make_unique<Key> (p, "phaseAuto", "PHASE AUTO", -1, col::ion, true); evenOn = std::make_unique<Key> (p, "evenOn", "EVEN NOTES", -1, col::ion, true);
    addAndMakeVisible (*phaseAuto); addAndMakeVisible (*evenOn);
    for (int i = 0; i < bs::kLayers; ++i)
    {
        const juce::String id (i);
        solo[(size_t) i] = std::make_unique<Key> (p, "solo" + id, "S", -1, col::layer (2)); mute[(size_t) i] = std::make_unique<Key> (p, "mute" + id, "M", -1, col::bad);
        flip[(size_t) i] = std::make_unique<Key> (p, "flip" + id, juce::String::fromUTF8 ("\xc3\x98"), -1, col::ion);
        level[(size_t) i] = std::make_unique<ValueField> (p, "lvl" + id, col::text); follow[(size_t) i] = std::make_unique<ValueField> (p, "fol" + id, col::text);
        for (juce::Component* c : { (juce::Component*) solo[(size_t) i].get(), (juce::Component*) mute[(size_t) i].get(), (juce::Component*) flip[(size_t) i].get(), (juce::Component*) level[(size_t) i].get(), (juce::Component*) follow[(size_t) i].get() }) addAndMakeVisible (c);
        if (i == bs::kTop) follow[(size_t) i]->setVisible (false);
    }
    // FOCUS
    for (auto* c : std::initializer_list<juce::Component*> { &lowEnd, &evenView, &punch }) addAndMakeVisible (c);
    punchy = std::make_unique<Key> (p, "style", "PUNCHY", 0, col::ember, true); smooth = std::make_unique<Key> (p, "style", "SMOOTH", 1, col::ember, true);
    focusKnobs.push_back (std::make_unique<Knob> (p, "contrast", "CONTRAST", col::ember));
    focusKnobs.push_back (std::make_unique<Knob> (p, "lgain", "GAIN", col::ember));
    focusKnobs.push_back (std::make_unique<Knob> (p, "tighten", "TIGHTEN", col::ember));
    focusKnobs.push_back (std::make_unique<Knob> (p, "transF", "TRANSIENT", col::layer (2)));
    focusKnobs.push_back (std::make_unique<Knob> (p, "susF", "SUSTAIN", col::layer (1)));
    focusKnobs.push_back (std::make_unique<Knob> (p, "evenF", "EVEN NOTES", col::layer (2)));
    focusKnobs.push_back (std::make_unique<Knob> (p, "clean", "CLEAN MUD", col::bad));
    focusKnobs.push_back (std::make_unique<Knob> (p, "monoF", "MONO BELOW", col::layer (4)));
    focusKnobs.push_back (std::make_unique<Knob> (p, "outF", "OUTPUT", col::ion));
    focusKnobs.push_back (std::make_unique<Knob> (p, "glueF", "GLUE", col::layer (2)));
    for (int i : { 0, 1, 3, 4 }) focusKnobs[(size_t) i]->bipolar = true;
    regAuto = std::make_unique<Key> (p, "regMode", "AUTO", 0, col::ember, true); regManual = std::make_unique<Key> (p, "regMode", "MANUAL", 1, col::ember, true);
    edgeSharp = std::make_unique<Key> (p, "edgeF", "SHARP", 0, col::ember, true); edgeSoft = std::make_unique<Key> (p, "edgeF", "SOFT", 1, col::ember, true);
    regSolo = std::make_unique<Key> (p, "soloF", "SOLO", -1, col::ember, false);
    for (auto* k : { regAuto.get(), regManual.get(), regSolo.get(), edgeSharp.get(), edgeSoft.get() }) addAndMakeVisible (k);
    for (auto& k : focusKnobs) addAndMakeVisible (*k);
    gainMatch = std::make_unique<Key> (p, "match", "GAIN MATCH", -1, col::ion, true); delta = std::make_unique<Key> (p, "delta", "DELTA", -1, col::ion, true);
    for (auto* k : { punchy.get(), smooth.get(), gainMatch.get(), delta.get() }) addAndMakeVisible (k);
    setSize (1280, 800);
    layout();
    applyTips();
    {
        juce::PropertiesFile::Options o; o.applicationName = "BASSYNCER"; o.folderName = "BASSYNCER"; o.filenameSuffix = ".settings"; o.osxLibrarySubFolder = "Application Support";
        settings = std::make_unique<juce::PropertiesFile> (o);
        setHelp (settings->getBoolValue ("showHelp", false));
    }
    startTimerHz (30);
}

//============================================================================== HELP
void BassyncerUI::setHelp (bool on)
{
    helpOn = on;
    tips = on ? std::make_unique<juce::TooltipWindow> (this, 500) : nullptr;
    if (tips != nullptr) tips->setLookAndFeel (&tipLook);
    if (settings != nullptr) { settings->setValue ("showHelp", on); settings->saveIfNeeded(); }
    repaint();
}

juce::TextLayout BassyncerUI::TipLook::layoutOf (const juce::String& t, float width) const
{
    juce::AttributedString a; a.setJustification (juce::Justification::topLeft); a.setWordWrap (juce::AttributedString::byWord);
    const auto colon = t.indexOfChar (':');
    if (colon > 0 && colon < 40) { a.append (t.substring (0, colon + 1), look::title (13.0f), look::col::white); a.append (t.substring (colon + 1), look::label (13.0f), look::col::text); }
    else a.append (t, look::label (13.0f), look::col::text);
    juce::TextLayout tl; tl.createLayout (a, width); return tl;
}

juce::Rectangle<int> BassyncerUI::TipLook::getTooltipBounds (const juce::String& t, juce::Point<int> at, juce::Rectangle<int> area)
{
    const auto tl = layoutOf (t, 320.0f);
    const int w = (int) std::ceil (tl.getWidth()) + 24, h = (int) std::ceil (tl.getHeight()) + 18;
    return juce::Rectangle<int> (at.x > area.getCentreX() ? at.x - (w + 12) : at.x + 14, at.y + 18 + h > area.getBottom() ? at.y - (h + 10) : at.y + 18, w, h).constrainedWithin (area);
}

void BassyncerUI::TipLook::drawTooltip (juce::Graphics& g, const juce::String& t, int w, int h)
{
    const auto r = juce::Rectangle<float> ((float) w, (float) h);
    g.setColour (look::col::bg0.withAlpha (0.96f)); g.fillRoundedRectangle (r, 5.0f);
    g.setColour (look::col::ember.withAlpha (0.55f)); g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.0f);
    layoutOf (t, (float) w - 24.0f).draw (g, r.reduced (12.0f, 9.0f));
}

juce::String BassyncerUI::getTooltip()
{
    if (! helpOn) return {};
    const auto p = getMouseXYRelative().toFloat();
    if (rHelp.contains (p)) return "HELP is on: hover over any control to see what it does. Click to turn the pop-ups off.";
    if (! isMix() && rStat[3].contains (p)) return "HEADROOM GAINED: how much lower FOCUS leaves the peaks than they came in. PEAK ADDED: how much higher it leaves the peaks over the loudness, over the last 10 seconds (0 = none). If it goes over 0.5 dB, a phase turn is lining harmonics up: try less TIGHTEN or CONTRAST.";
    if (rPitch.contains (p)) return "PITCH: where the bass note comes from, and the note. AUTO: MIDI when notes come in, otherwise tracked from the audio (the lowest bass). Click to force MIDI or AUDIO.";
    if (rName.contains (p)) return "PRESETS: click for the list (MIX and FOCUS presets, yours, save and delete). A FOCUS preset switches to FOCUS.";
    if (rPrev.contains (p) || rNext.contains (p)) return "The previous or next preset.";
    if (rAB.contains (p)) return "A/B: two settings to compare. Click to switch between them; changes go to the one you hear.";
    if (linkMode() && rRole.contains (p)) return "ROLE: this track's part of the stack. MAIN is the reference bass (mids and character); SUB, LOW, BODY and AIR take the bands under and over it. Several tracks can share a role.";
    if (linkMode() && rGroup.contains (p)) return "GROUP: the same number on every track of one stack (1-8, for several stacks in a song).";
    if (isMix() && rWaveTabs.contains (p)) return "Which handover HANDOVER WAVES shows.";
    if (isMix() && std::any_of (rTuneBtn.begin(), rTuneBtn.end(), [&] (auto& r2) { return r2.contains (p); })) return "TUNE: open this layer's tracks in the big display: each track's spectrum, its BALANCE in the role, an EQ that follows the note (drag the circles on the harmonics) and free bands.";
    return {};
}

void BassyncerUI::applyTips()
{
    const std::map<juce::String, juce::String> knob {
        { "h1", "HANDOVER: where SUB hands over to the next layer, as a multiple of the note (x1.5: half-way to its 2nd harmonic). It moves with every note. The other handovers are the dashed lines in the display." },
        { "glide", "GLIDE: how quickly the handovers follow a new note (0: at once). Longer for slides and 808 glides." },
        { "monoMix", "MONO BELOW: everything under this frequency is made mono. 0: off." },
        { "even", "EVEN: how far EVEN NOTES evens the lowest layer from note to note (quiet notes up to +4 dB, loud ones down to -9 dB)." },
        { "outMix", "OUTPUT: the level out of BASSYNCER." },
        { "glue", "GLUE: a gentle bus compressor on the whole stack, so every layer moves together (0 = off). Its threshold follows the material's own level; half the reduction is given back, so the level holds." },
        { "contrast", "CONTRAST: the region's level against its own recent average. +: what's loudest stays and everything under it falls away (clearer, more focused). -: the quieter parts come up toward the loud ones (denser, fuller)." },
        { "lgain", "GAIN: the whole region up or down, after the rest. With GAIN MATCH on, the output's loudness stays the same: switch it off to hear GAIN itself." },
        { "tighten", "TIGHTEN: shorter tails: each note's ring is pulled down sooner after its peak." },
        { "transF", "TRANSIENT: the front of each hit in the region, up or down." },
        { "susF", "SUSTAIN: what rings on after each hit in the region, up or down." },
        { "evenF", "EVEN NOTES: the same weight on every note: quiet notes come up a little, loud ones down more." },
        { "clean", "CLEAN MUD: notches between the note's harmonics, where the mud sits. They follow the note." },
        { "monoF", "MONO BELOW: everything under this frequency is made mono. 0: off." },
        { "outF", "OUTPUT: the level out of BASSYNCER, after GAIN MATCH." },
        { "glueF", "GLUE: a gentle compressor on the low end only, with the other FOCUS processing (0 = off). Its threshold follows the material's own level." },
    };
    for (auto* ks : { &mixKnobs, &focusKnobs }) for (auto& k : *ks) { auto it = knob.find (k->param.paramID); if (it != knob.end()) k->setTooltip (it->second); }
    for (auto& k : levelKnobs) k->setTooltip (k->param.paramID == "lvl0" ? "SUB TRIM: the SUB layer's level." : "LEVEL: this track's level in the stack.");
    modeMix->setTooltip ("MIX: bring several basses together: each gets its own band, moving with the note, and their phases are aligned where they meet.");
    modeFocus->setTooltip ("FOCUS: the low end of a mix or master: contrast, gain, transients and more, in a region of the low end only.");
    live->setTooltip ("LIVE: no look-ahead (FOCUS keeps its 47 ms split).");
    hq->setTooltip ("HQ: 40 ms look-ahead, so the handovers move exactly on the note when the pitch comes from audio. Your DAW compensates the latency.");
    srcSc->setTooltip ("SC: one BASSYNCER on the main bass; the other basses come in as sidechains (up to four), each with its own role.");
    srcLink->setTooltip ("LINK: one BASSYNCER on each bass track, nothing to route. Set ROLE and GROUP on each; set the stack on MAIN.");
    phaseAuto->setTooltip ("PHASE AUTO: every layer but MAIN turns its phase, continuously, so it adds up with its neighbour where they meet.");
    evenOn->setTooltip ("EVEN NOTES: evens the lowest layer's level from note to note (the amount: EVEN).");
    for (auto& k : glueKeys) k->setTooltip ("GLUE style: SUBTLE (1.5:1, slow), MEDIUM (2:1), PUNCH (4:1, lets each hit's front through).");
    for (auto& k : glueFKeys) k->setTooltip ("GLUE style: SUBTLE (1.5:1, slow), MEDIUM (2:1), PUNCH (4:1, lets each hit's front through).");
    lMatch->setTooltip ("MATCH (shared roles): evens the energy of tracks that share a role, keeping the layer's total. Drag up or down.");
    lBest->setTooltip ("BEST (shared roles): at each harmonic, the tracks that are weaker there step back, so each keeps the part where it has the most character. Drag up or down.");
    for (int i = 0; i < bs::kLayers; ++i)
    {
        solo[(size_t) i]->setTooltip ("S: hear this layer alone."); mute[(size_t) i]->setTooltip ("M: mute this layer.");
        flip[(size_t) i]->setTooltip (juce::String::fromUTF8 ("Ã: flip this layer's polarity."));
        level[(size_t) i]->setTooltip ("LEVEL: this layer's level. Drag up or down; double-click to reset.");
        follow[(size_t) i]->setTooltip ("FOLLOW: puts MAIN's envelope on this layer (wubs, gates and plucks carry into the sub). Drag up or down.");
    }
    punchy->setTooltip ("PUNCHY: CONTRAST follows the hits (fast).");
    smooth->setTooltip ("SMOOTH: CONTRAST follows the sustained notes (slow).");
    gainMatch->setTooltip ("GAIN MATCH: the same loudness out as in (a 3 s average), for a fair comparison. Switch it off to hear GAIN itself.");
    delta->setTooltip ("DELTA: hear only what FOCUS changes. With SOLO: only what it changes in the region.");
    regAuto->setTooltip ("REGION AUTO: below three times the bass note (its first two harmonics). It moves with every note.");
    regManual->setTooltip ("REGION MANUAL: between the two handles you drag in the display (20-300 Hz). Dragging a handle in AUTO switches to MANUAL.");
    regSolo->setTooltip ("SOLO: hear only the region, as FOCUS leaves it. Everything outside it is muted. Turn it off before you bounce.");
    edgeSharp->setTooltip ("EDGES SHARP: the region ends at the handles (edges about 50 Hz wide).");
    edgeSoft->setTooltip ("EDGES SOFT: the region keeps its full processing up to each handle and fades over about an octave beyond it, like Ozone's Low End Focus.");
    handover.setTooltip ("THE HANDOVERS: the layers' spectra and where each hands over to the next. Drag a dashed line to move a handover.");
    notes.setTooltip ("The notes, and the first handover following them.");
    waves.setTooltip ("HANDOVER WAVES: the two layers at one handover, their sum, and the sum without the alignment.");
    lowEnd.setTooltip ("The low end before and after. The region is shaded outside; the orange curve is what FOCUS does to each frequency right now. Drag the handles to set the region (MANUAL).");
    evenView.setTooltip ("EVEN NOTES: each note's usual level, before and after.");
    punch.setTooltip ("The hits in the region: before and after TRANSIENT, SUSTAIN and TIGHTEN.");
}

void BassyncerUI::layout()
{
    const bool mix = isMix(); lastMode = mix ? 0 : 1;
    const bool lk = linkMode(), owner = stackOwner(); const int own = ownLayer();
    lastLinkState = (lk ? 1 : 0) + (owner ? 2 : 0) + own * 4 + (tuneLayer + 1) * 32;
    for (juce::Component* c : std::initializer_list<juce::Component*> { &handover, &notes, &waves, phaseAuto.get(), evenOn.get() }) c->setVisible (mix);
    if (! mix) tuneLayer = -1;
    tune.layer = std::max (0, tuneLayer); tune.setVisible (mix && tuneLayer >= 0); handover.setVisible (mix && ! tune.isVisible());
    for (size_t i = 0; i < mixKnobs.size(); ++i) mixKnobs[i]->setVisible (mix && i != 4 && (owner || i == 5));     // (in LINK the stack's settings live on MAIN)
    for (auto& k : glueKeys) k->setVisible (mix && owner);
    for (auto& k : glueFKeys) k->setVisible (! mix);
    phaseAuto->setVisible (mix && owner); evenOn->setVisible (mix && owner);
    lMatch->setVisible (mix && owner); lBest->setVisible (mix && owner);
    for (int i = 0; i < bs::kLayers; ++i) levelKnobs[(size_t) i]->setVisible (mix && i == (lk ? own : 0));
    srcSc->setVisible (mix); srcLink->setVisible (mix);
    for (int i = 0; i < bs::kLayers; ++i)
    {
        const bool mine = ! lk || i == own;                                    // (in LINK only this track's layer has controls here)
        solo[(size_t) i]->setVisible (mix && ! lk); mute[(size_t) i]->setVisible (mix && mine); flip[(size_t) i]->setVisible (mix && mine);
        level[(size_t) i]->setVisible (mix && mine); follow[(size_t) i]->setVisible (mix && mine && i != bs::kTop);
    }
    for (juce::Component* c : std::initializer_list<juce::Component*> { &lowEnd, &evenView, &punch, punchy.get(), smooth.get(), gainMatch.get(), delta.get(), regAuto.get(), regManual.get(), regSolo.get(), edgeSharp.get(), edgeSoft.get() }) c->setVisible (! mix);
    for (auto& k : focusKnobs) k->setVisible (! mix);
    resized(); repaint();
}

void BassyncerUI::resized()
{
    if (delta == nullptr) return;                       // (still being built)
    rHeader = { 20, 16, 1240, 52 };
    // header: logo, mode, pitch, quality, latency ... preset, A/B
    rModeSeg = { 316, 28, 128, 28 };
    modeMix->setBounds (rModeSeg.reduced (2).withWidth (60).toNearestInt()); modeFocus->setBounds (rModeSeg.reduced (2).withTrimmedLeft (62).toNearestInt());
    rSrcSeg = { 452, 28, 108, 28 };
    srcSc->setBounds (rSrcSeg.reduced (2).withWidth (44).toNearestInt()); srcLink->setBounds (rSrcSeg.reduced (2).withTrimmedLeft (46).toNearestInt());
    rPitch = { 568, 28, 236, 28 };
    rQualSeg = { 812, 28, 104, 28 };
    live->setBounds (rQualSeg.reduced (2).withWidth (50).toNearestInt()); hq->setBounds (rQualSeg.reduced (2).withTrimmedLeft (52).toNearestInt());
    rRole = { 520, 86, 120, 20 }; rGroup = { 646, 86, 92, 20 };
    rAB = { 1164, 28, 44, 28 }; rNext = { 1128, 28, 30, 28 }; rName = { 964, 28, 158, 28 }; rPrev = { 928, 28, 30, 28 }; rHelp = { 1216, 27, 30, 30 };
    // the right column
    rRight = { 960, 80, 300, isMix() ? 516.0f : 616.0f };
    // three knobs a row; GLUE first on the third row, its style and its meter beside it
    auto knobGrid = [&] (std::vector<std::unique_ptr<Knob>>& ks, float y0, float rowH = 106)
    {
        for (size_t i = 0; i < ks.size(); ++i)
            ks[i]->setBounds (juce::Rectangle<float> (rRight.getX() + 6 + (float) (i % 3) * 96, y0 + (float) (i / 3) * rowH, 96, 106).toNearestInt());
    };
    auto glueRow = [&] (std::array<std::unique_ptr<Key>, 3>& keys, float y0, juce::Rectangle<float>& area, int row = 2, float rowH = 106)
    {
        area = { rRight.getX() + 106, y0 + row * rowH + 12, 176, 66 };
        for (int i = 0; i < 3; ++i) keys[(size_t) i]->setBounds (juce::Rectangle<float> (area.getX() + 2 + i * 57.5f, area.getY() + 2, 56, 22).toNearestInt());
    };
    // MIX
    rDisplay = { 20, 80, 928, 364 };
    handover.setBounds (juce::Rectangle<float> (34, 106, 900, 328).toNearestInt());
    tune.setBounds (handover.getBounds()); rBack = { 870, 86, 64, 20 };
    for (int i = 0; i < bs::kLayers; ++i) rTuneBtn[(size_t) i] = { 20.0f + i * 250.0f + 84, 624, 48, 20 };
    rNotes = { 20, 456, 458, 140 }; rWaves = { 490, 456, 458, 140 };
    notes.setBounds (juce::Rectangle<float> (34, 482, 430, 104).toNearestInt());
    waves.setBounds (juce::Rectangle<float> (504, 482, 430, 104).toNearestInt());
    rWaveTabs = { 640, 461, 112, 20 };
    knobGrid (mixKnobs, 112); glueRow (glueKeys, 112, rGlue);
    for (auto& k : levelKnobs) k->setBounds (mixKnobs[4]->getBounds());
    if (! stackOwner())
    {   // (in LINK, not MAIN: this track's level and output under the note)
        for (auto& k : levelKnobs) k->setBounds (juce::Rectangle<float> (rRight.getX() + 54, 330, 96, 106).toNearestInt());
        mixKnobs[5]->setBounds (juce::Rectangle<float> (rRight.getX() + 150, 330, 96, 106).toNearestInt());
    }
    lMatch->setBounds (juce::Rectangle<float> (rRight.getX() + 186, 548, 52, 18).toNearestInt());
    lBest->setBounds (juce::Rectangle<float> (rRight.getX() + 186, 568, 52, 18).toNearestInt());
    phaseAuto->setBounds (juce::Rectangle<float> (rRight.getX() + 20, 448, 128, 24).toNearestInt());
    evenOn->setBounds (juce::Rectangle<float> (rRight.getX() + 152, 448, 128, 24).toNearestInt());
    for (int i = 0; i < bs::kLayers; ++i)
    {
        rStrip[(size_t) i] = { 20.0f + i * 250.0f, 608, 240, 176 };
        const auto s = rStrip[(size_t) i];
        flip[(size_t) i]->setBounds (juce::Rectangle<float> (s.getRight() - 92, s.getY() + 16, 24, 20).toNearestInt());
        solo[(size_t) i]->setBounds (juce::Rectangle<float> (s.getRight() - 64, s.getY() + 16, 24, 20).toNearestInt());
        mute[(size_t) i]->setBounds (juce::Rectangle<float> (s.getRight() - 36, s.getY() + 16, 24, 20).toNearestInt());
        level[(size_t) i]->setBounds (juce::Rectangle<float> (s.getRight() - 110, s.getY() + 84, 96, 18).toNearestInt());
        follow[(size_t) i]->setBounds (juce::Rectangle<float> (s.getRight() - 110, s.getY() + 128, 96, 18).toNearestInt());
    }
    // FOCUS
    lowEnd.setBounds (juce::Rectangle<float> (34, 106, 900, 262).toNearestInt());
    rLow = { 20, 80, 928, 300 }; rEven = { 20, 392, 458, 304 }; rPunch = { 490, 392, 458, 304 };
    evenView.setBounds (juce::Rectangle<float> (34, 418, 430, 266).toNearestInt());
    punch.setBounds (juce::Rectangle<float> (504, 418, 430, 266).toNearestInt());
    punchy->setBounds (juce::Rectangle<float> (rRight.getX() + 20, 110, 128, 26).toNearestInt());
    smooth->setBounds (juce::Rectangle<float> (rRight.getX() + 152, 110, 128, 26).toNearestInt());
    knobGrid (focusKnobs, 142, 100); glueRow (glueFKeys, 142, rGlueF, 3, 100);
    gainMatch->setBounds (juce::Rectangle<float> (rRight.getX() + 20, 588, 128, 26).toNearestInt());
    delta->setBounds (juce::Rectangle<float> (rRight.getX() + 152, 588, 128, 26).toNearestInt());
    regAuto->setBounds (juce::Rectangle<float> (rRight.getX() + 86, 630, 64, 24).toNearestInt());
    regManual->setBounds (juce::Rectangle<float> (rRight.getX() + 152, 630, 70, 24).toNearestInt());
    regSolo->setBounds (juce::Rectangle<float> (rRight.getX() + 228, 629, 54, 26).toNearestInt());
    edgeSharp->setBounds (juce::Rectangle<float> (rRight.getX() + 86, 662, 96, 24).toNearestInt());
    edgeSoft->setBounds (juce::Rectangle<float> (rRight.getX() + 184, 662, 96, 24).toNearestInt());
    for (int i = 0; i < 6; ++i) rStat[(size_t) i] = { 20.0f + i * (1190.0f / 6.0f + 10.0f), 708, 1190.0f / 6.0f, 76 };
}

void BassyncerUI::timerCallback()
{
    const int ls = (linkMode() ? 1 : 0) + (stackOwner() ? 2 : 0) + ownLayer() * 4 + (tuneLayer + 1) * 32;
    if ((isMix() ? 0 : 1) != lastMode || ls != lastLinkState) layout();
    repaint();
}

void BassyncerUI::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (col::bg1, 640, -80, col::bg0, 640, 900, true)); g.fillAll();
    paintHeader (g);
    if (isMix()) paintMix (g); else paintFocus (g);
}

void BassyncerUI::paintHeader (juce::Graphics& g)
{
    auto& t = proc.tele;
    plate (g, rHeader);
    drawLogo (g);
    segBack (g, rModeSeg); segBack (g, rQualSeg); if (isMix()) segBack (g, rSrcSeg);
    // the pitch: where it comes from and the note (click: AUTO, MIDI only, audio only)
    well (g, rPitch);
    const int src = (int) proc.param ("pitchSrc"), from = t.pitchFrom.load(); const float f0 = t.f0.load();
    text (g, src == 0 ? "PITCH" : src == 1 ? "PITCH: MIDI" : "PITCH: AUDIO", rPitch.withTrimmedLeft (10).withWidth (90), label (12), col::label);
    glowText (g, from == 1 ? "MIDI" : from == 2 ? (isMix() ? "AUDIO" : "TRACKED") : "--", rPitch.withTrimmedLeft (src == 0 ? 56 : 96).withWidth (60), mono (12), from > 0 && f0 > 0 ? col::ok : col::dim);
    text (g, f0 > 0 ? noteName (f0) + dot + juce::String (f0, 1) + " Hz" : juce::String ("--"), rPitch.withTrimmedRight (10), mono (12), col::text, juce::Justification::centredRight);
    // presets
    key (g, rPrev, juce::String::fromUTF8 ("\xe2\x80\xb9"), false, false); key (g, rNext, juce::String::fromUTF8 ("\xe2\x80\xba"), false, false);
    well (g, rName); text (g, proc.currentPreset().toUpperCase(), rName.reduced (12, 0), label (12.5f), col::text);
    text (g, juce::String::fromUTF8 ("\xe2\x96\xbe"), rName.reduced (10, 0), label (12), col::ion, juce::Justification::centredRight);
    key (g, rAB, proc.showingB() ? "B" : "A/B", proc.showingB(), false);
    {   // HELP: a round key; its glow stays inside the header
        const auto d = rHelp.reduced (1.5f); const bool over = rHelp.contains (getMouseXYRelative().toFloat());
        g.setColour (juce::Colour (0xff0b1016)); g.fillEllipse (d);
        if (helpOn) for (int k = 1; k <= 3; ++k) { g.setColour (col::ion.withAlpha (0.20f / (float) k)); g.drawEllipse (d.expanded ((float) k - 0.5f), 1.2f); }
        g.setColour (helpOn ? col::ion : over ? col::label : col::faint); g.drawEllipse (d.reduced (0.5f), helpOn ? 1.6f : 1.0f);
        text (g, "?", d.translated (0, 0.5f), title (15), helpOn ? col::ion : col::label, juce::Justification::centred);
    }
}

void BassyncerUI::paintMix (juce::Graphics& g)
{
    auto& t = proc.tele;
    // the handovers
    plate (g, rDisplay);
    if (tune.isVisible())
    {
        int cnt = 0; for (int j = 0; j < bs::Telemetry::kMaxMembers; ++j) if (t.linkMembers[(size_t) tuneLayer][(size_t) j].load() >= 0) ++cnt;
        text (g, "TUNE " + juce::String (tuneLayer == bs::kTop ? "MAIN" : bs::layerName (tuneLayer)), { 34, 88, 120, 16 }, title (13), col::layerLine (tuneLayer));
        text (g, juce::String (cnt) + (cnt == 1 ? " TRACK" : " TRACKS") + dot + "EACH ITS COLOUR" + dot + "CLICK ONE TO EQ IT", { 130, 88, 380, 16 }, label (11.5f), col::label);
        key (g, rBack, "BACK", false, rBack.contains (getMouseXYRelative().toFloat()));
    }
    else
    {
    text (g, "THE HANDOVERS", { 34, 88, 140, 16 }, title (13), col::text);
    text (g, "MOVE WITH EVERY NOTE", { 168, 88, 200, 16 }, label (12), col::label);
    }
    if (linkMode())
    {
        for (auto [rr, lab, val] : { std::tuple { rRole, "ROLE", juce::String (bs::roleName ((int) proc.param ("role"))) }, { rGroup, "GROUP", juce::String ((int) proc.param ("group") + 1) } })
        {
            well (g, rr); text (g, lab, rr.reduced (8, 0), label (11), col::label);
            text (g, val + juce::String::fromUTF8 (" \xe2\x96\xbe"), rr.reduced (8, 0), label (12), col::ion, juce::Justification::centredRight);
        }
        juce::String warn;
        if (! t.linkHasMain.load()) warn = "NO MAIN IN GROUP " + juce::String ((int) proc.param ("group") + 1) + ": SET ONE INSTANCE TO MAIN";
        else if (! t.linkSynced.load()) warn = "PLAY THE SONG TO ALIGN (STOPPED: THE ALIGNMENT HOLDS)";
        if (warn.isNotEmpty()) glowText (g, warn, { 300, 112, 630, 16 }, label (12), col::layer (2), juce::Justification::centredRight);
    }
    if (! tune.isVisible())
    {
        led (g, 770, 96, 4, col::ok); text (g, "IN PHASE", { 780, 88, 70, 16 }, label (12), col::label);
        led (g, 858, 96, 4, col::bad); text (g, "ALIGNING", { 868, 88, 70, 16 }, label (12), col::label);
    }
    // notes and waves
    plate (g, rNotes);
    text (g, "NOTES", { 34, 462, 60, 16 }, title (13), col::text);
    text (g, "LAST 8 S" + dot + "DASHED: HANDOVER 1", { 84, 462, 220, 16 }, label (12), col::label);
    text (g, "GLIDE " + juce::String (juce::roundToInt (proc.param ("glide"))) + " ms", { 360, 462, 104, 16 }, label (12), col::label, juce::Justification::centredRight);
    plate (g, rWaves);
    text (g, "HANDOVER WAVES", { 504, 462, 130, 16 }, title (13), col::text);
    segBack (g, rWaveTabs);
    const int shown = t.waveHandover.load();
    for (int k = 0; k < 4; ++k)
    {
        const auto r = juce::Rectangle<float> (rWaveTabs.getX() + 2 + k * 27, rWaveTabs.getY() + 2, 26, 16);
        if (k == shown) key (g, r, juce::String (k + 1), true, false);
        else text (g, juce::String (k + 1), r, label (11), t.hoActive[(size_t) k] ? col::label : col::faint, juce::Justification::centred);
    }
    const float res = t.residualDeg[(size_t) shown].load();
    if (t.hoActive[(size_t) shown])
    {
        const bool good = std::abs (res) < 30;
        glowText (g, (res >= 0 ? "+" : "") + juce::String (juce::roundToInt (res)) + juce::String::fromUTF8 ("\xc2\xb0"), { 762, 462, 50, 16 }, mono (11), good ? col::ok : col::bad, juce::Justification::centredRight);
        text (g, "SUM " + juce::String (waves.sumDb >= 0 ? "+" : "") + juce::String (waves.sumDb, 1) + " dB", { 816, 462, 118, 16 }, mono (11), col::text, juce::Justification::centredRight);
    }
    // the right column
    plate (g, rRight);
    text (g, "GLOBAL", { rRight.getX() + 20, 90, 100, 16 }, title (13), col::text);
    if (stackOwner()) { segBack (g, { rRight.getX() + 18, 446, 264, 28 }); paintGlue (g, rGlue); }
    else
    {
        const auto box = juce::Rectangle<float> (rRight.getX() + 18, 118, 264, 200);
        well (g, box);
        g.setFont (label (13)); g.setColour (col::label);
        g.drawFittedText ("THE STACK'S SETTINGS\n(HANDOVERS, GLIDE, MONO, EVEN, PHASE)\nARE SET ON THE MAIN INSTANCE.\n\nHERE: THIS TRACK'S LEVEL, FOLLOW,\nPOLARITY, MUTE AND OUTPUT.", box.reduced (12).toNearestInt(), juce::Justification::centred, 8);
    }
    if (isMix())
    {
        const auto box = juce::Rectangle<float> (rRight.getX() + 18, 540, 264, 50);
        well (g, box);
        text (g, "SHARED ROLES", { box.getX() + 10, box.getY() + 5, 120, 14 }, label (11), col::text);
        if (stackOwner())
        {
            text (g, "MATCH", { box.getX() + 128, box.getY() + 8, 50, 18 }, label (11), col::label);
            text (g, "BEST", { box.getX() + 128, box.getY() + 28, 50, 18 }, label (11), col::label);
        }
        else text (g, "SET ON MAIN", { box.getX() + 128, box.getY() + 5, 120, 14 }, label (11), col::dim);
        // this track's part: its MATCH gain and its deepest BEST cut
        text (g, juce::String (t.linkMatchDb.load() >= 0 ? "+" : "") + juce::String (t.linkMatchDb.load(), 1) + " / " + juce::String (t.linkBestDb.load(), 1) + " dB", { box.getX() + 10, box.getY() + 28, 112, 14 }, mono (10), col::dim);
    }
    text (g, "LATENCY " + juce::String (juce::roundToInt (1000.0 * proc.getLatencySamples() / std::max (1.0, (double) t.fsNow.load()))) + " ms", { rRight.getX() + 100, 486, 80, 14 }, label (11), col::dim);
    // output meters
    const float pk = std::max (t.peakL.load(), t.peakR.load());
    text (g, "OUTPUT", { rRight.getX() + 20, 486, 80, 14 }, label (12), col::label);
    text (g, juce::String (juce::Decibels::gainToDecibels (pk, -120.0f), 1) + " dB", { rRight.getX() + 160, 486, 120, 14 }, mono (11.5f), col::text, juce::Justification::centredRight);
    for (int c = 0; c < 2; ++c)
    {
        const auto r = juce::Rectangle<float> (rRight.getX() + 20, 504.0f + c * 12, 260, 8);
        well (g, r, 2);
        const float v = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (c == 0 ? t.peakL.load() : t.peakR.load(), -60.0f) + 60.0f) / 60.0f);
        if (v > 0)
        {
            const auto f = r.reduced (1).withWidth ((r.getWidth() - 2) * v);
            g.setColour (col::ion.withAlpha (0.3f)); g.fillRect (f.expanded (0, 2));
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1a5fb0), f.getX(), 0, col::ionLight, r.getRight(), 0, false)); g.fillRect (f);
        }
    }
    // the layer strips (SIDECHAIN: one per input, each with its role)
    for (int i = 0; i < bs::kLayers; ++i)
    {
        if (! linkMode()) { paintStripSc (g, i); continue; }
        const auto s = rStrip[(size_t) i]; const auto c = col::layer (i);
        plate (g, s, false);
        const bool connected = proc.layerConnected (i), active = t.active[(size_t) i];
        const auto bar = juce::Rectangle<float> (s.getX() + 14, s.getY() + 1, s.getWidth() - 28, 3);
        g.setColour (c.withAlpha (active ? 0.3f : 0.1f)); g.fillRect (bar.expanded (0, 3)); g.setColour (active ? c : c.withAlpha (0.35f)); g.fillRect (bar);
        if (active) led (g, s.getX() + 20, s.getY() + 26, 4, c); else { g.setColour (c.withAlpha (0.4f)); g.fillRect (s.getX() + 16, s.getY() + 22, 8.0f, 8.0f); }
        text (g, bs::layerName (i), { s.getX() + 32, s.getY() + 17, 80, 18 }, title (14), active ? col::white : col::label);
        juce::String src = i == bs::kTop ? juce::String ("MAIN INPUT") : proc.layerInputName (i) + (! connected ? juce::String (dot + "OFF") : ! active ? dot + "NO SIGNAL" : juce::String());
        const bool lk = linkMode(), mine = ! lk || i == ownLayer();
        if (lk)
        {
            const int sl = t.linkSlotOf[(size_t) i].load();
            int count = 0; juce::StringArray names;
            for (int j = 0; j < bs::Telemetry::kMaxMembers; ++j)
            {
                const int m = t.linkMembers[(size_t) i][(size_t) j].load(); if (m < 0) continue; ++count;
                names.add (m == t.linkSlot.load() ? juce::String ("THIS") : (proc.linkName (m).isNotEmpty() ? proc.linkName (m) : "TRACK " + juce::String (m + 1)));
            }
            if (count > 1) src = juce::String (count) + " TRACKS: " + names.joinIntoString (" + ");
            else src = mine ? juce::String ("THIS TRACK") : sl < 0 ? juce::String ("NOT IN THE GROUP") : (proc.linkName (sl).isNotEmpty() ? proc.linkName (sl) : juce::String ("ANOTHER TRACK")) + (active ? juce::String() : dot + "NO SIGNAL");
            if (i == bs::kTop && count <= 1) src = (mine ? juce::String ("THIS TRACK") : src) + dot + "MAIN";
        }
        text (g, src, { s.getX() + 16, s.getY() + 42, s.getWidth() - 32, 14 }, label (11.5f), col::dim);
        // what it owns: from the handover under it to the one over it
        int below = -1, above = -1;
        for (int j = i - 1; j >= 0; --j) if (t.active[(size_t) j]) { below = j; break; }
        for (int j = i + 1; j < bs::kLayers; ++j) if (t.active[(size_t) j]) { above = j; break; }
        juce::String owns = ! active ? juce::String ("--")
                          : (below < 0 ? juce::String ("f0") : ratioText (ratioParam (proc, std::min (below, 3)))) + juce::String::fromUTF8 (" \xe2\x86\x92 ") + (above < 0 ? juce::String() : ratioText (ratioParam (proc, std::min (i, 3))));
        const float rowY[] = { 62, 84, 106, 128 }; const char* rows[] = { "OWNS", "LEVEL", "PHASE", "FOLLOW" };
        for (int r = 0; r < 4; ++r) text (g, rows[r], { s.getX() + 16, s.getY() + rowY[r], 80, 18 }, label (12), col::label);
        text (g, owns, { s.getX() + 90, s.getY() + 62, s.getWidth() - 106, 18 }, mono (11.5f), active ? col::layerLine (i).brighter (0.2f) : col::dim, juce::Justification::centredRight);
        juce::String ph; juce::Colour pc = col::text;
        if (! active) { ph = "--"; pc = col::dim; }
        else if (i == bs::kTop) { ph = "REFERENCE"; pc = col::text; }
        else
        {
            const int k = std::min (i < bs::kTop ? i : below, 3);
            const float res = t.residualDeg[(size_t) k].load(), th = t.thetaDeg[(size_t) i].load(), coh = t.coherence[(size_t) k].load();
            if (proc.param ("phaseAuto") < 0.5f) { ph = "AUTO OFF"; pc = col::dim; }
            else if (coh < 0.35f) { ph = "WAITING"; pc = col::dim; }
            else { const bool good = std::abs (res) < 30; ph = (good ? "ALIGNED " : "ALIGNING ") + juce::String (th >= 0 ? "+" : juce::String::fromUTF8 ("\xe2\x88\x92")) + juce::String (std::abs (juce::roundToInt (th))) + juce::String::fromUTF8 ("\xc2\xb0"); pc = good ? col::ok : col::bad; }
        }
        glowText (g, ph, { s.getX() + 90, s.getY() + 106, s.getWidth() - 106, 18 }, mono (11.5f), pc, juce::Justification::centredRight);
        if (i == bs::kTop) text (g, "--", { s.getX() + 90, s.getY() + 128, s.getWidth() - 106, 18 }, mono (11.5f), col::dim, juce::Justification::centredRight);
        if (! mine)
        {   // another track's layer: its values, set on that track
            const bool there = t.linkSlotOf[(size_t) i].load() >= 0;
            text (g, there ? juce::String (t.linkLvl[(size_t) i].load(), 1) + " dB" : juce::String ("--"), { s.getX() + 90, s.getY() + 84, s.getWidth() - 106, 18 }, mono (11.5f), col::dim, juce::Justification::centredRight);
            if (i != bs::kTop) text (g, there ? juce::String (juce::roundToInt (t.linkFol[(size_t) i].load())) + " %" : juce::String ("--"), { s.getX() + 90, s.getY() + 128, s.getWidth() - 106, 18 }, mono (11.5f), col::dim, juce::Justification::centredRight);
            (void) there;
        }
        if (lk && active) key (g, rTuneBtn[(size_t) i], "TUNE", tuneLayer == i, false, col::layer (i == 0 ? 1 : i));
        // the layer's level meter
        const auto m = juce::Rectangle<float> (s.getX() + 16, s.getY() + 154, s.getWidth() - 32, 6);
        well (g, m, 2);
        const float v = juce::jlimit (0.0f, 1.0f, (t.levelDb[(size_t) i].load() + 60.0f) / 60.0f);
        if (active && v > 0) { g.setColour (c.withAlpha (0.3f)); g.fillRect (m.reduced (1).withWidth ((m.getWidth() - 2) * v).expanded (0, 1.5f)); g.setColour (c); g.fillRect (m.reduced (1).withWidth ((m.getWidth() - 2) * v)); }
    }
}

// GLUE's style keys' back, and its gain reduction
void BassyncerUI::paintGlue (juce::Graphics& g, juce::Rectangle<float> area)
{
    segBack (g, area.withHeight (26));
    const float gr = proc.tele.glueGrDb.load();
    const auto m = juce::Rectangle<float> (area.getX() + 2, area.getY() + 36, area.getWidth() - 4, 7);
    well (g, m, 2);
    const float v = juce::jlimit (0.0f, 1.0f, -gr / 12.0f);
    if (v > 0.002f)
    {
        const auto f = m.reduced (1).withLeft (m.getRight() - 1 - (m.getWidth() - 2) * v);    // (from the right: reduction)
        g.setColour (col::layer (2).withAlpha (0.3f)); g.fillRect (f.expanded (0, 2)); g.setColour (col::layer (2)); g.fillRect (f);
    }
    text (g, "GR", { area.getX() + 2, area.getY() + 46, 40, 14 }, label (11), col::label);
    text (g, juce::String (gr, 1) + " dB", { area.getX() + 40, area.getY() + 46, area.getWidth() - 42, 14 }, mono (11), gr < -0.05f ? col::layer (2) : col::dim, juce::Justification::centredRight);
}

int BassyncerUI::scLayerOf (int i) const
{
    if (i == bs::kTop) return bs::kTop;
    return bs::roleLayer ((int) proc.param (("sc" + juce::String (BassyncerProcessor::busOfLayer (i)) + "role").toRawUTF8()));
}

// SIDECHAIN: input i's strip: its role (click to change), where it comes from, what it owns, its level, phase, follow
void BassyncerUI::paintStripSc (juce::Graphics& g, int i)
{
    auto& t = proc.tele; auto& sl = proc.board().slots[(size_t) i];
    const auto s = rStrip[(size_t) i];
    const int role = i == bs::kTop ? 0 : (int) proc.param (("sc" + juce::String (BassyncerProcessor::busOfLayer (i)) + "role").toRawUTF8());
    const int L = bs::roleLayer (role);
    int pos = 0, cnt = 0;
    for (int j = 0; j < bs::Telemetry::kMaxMembers; ++j) { const int m = t.linkMembers[(size_t) L][(size_t) j].load(); if (m < 0) continue; if (m == i) pos = cnt; ++cnt; }
    const auto c = pos == 0 ? col::layer (L) : TuneView::memberColour (L, pos);
    plate (g, s, false);
    const bool connected = proc.layerConnected (i), active = connected && sl.on.load() && sl.layer.load() >= 0;   // (this plugin's own board: an input that stops is unpublished)
    const auto bar = juce::Rectangle<float> (s.getX() + 14, s.getY() + 1, s.getWidth() - 28, 3);
    g.setColour (c.withAlpha (active ? 0.3f : 0.1f)); g.fillRect (bar.expanded (0, 3)); g.setColour (active ? c : c.withAlpha (0.35f)); g.fillRect (bar);
    if (active) led (g, s.getX() + 20, s.getY() + 26, 4, c); else { g.setColour (c.withAlpha (0.4f)); g.fillRect (s.getX() + 16, s.getY() + 22, 8.0f, 8.0f); }
    rRoleSc[(size_t) i] = { s.getX() + 30, s.getY() + 16, 52, 20 };
    text (g, bs::roleName (role), rRoleSc[(size_t) i].withTrimmedLeft (2), title (14), active ? col::white : col::label);
    if (i != bs::kTop) text (g, juce::String::fromUTF8 ("\xe2\x96\xbe"), rRoleSc[(size_t) i], label (11), col::ion, juce::Justification::centredRight);
    juce::String src = i == bs::kTop ? juce::String ("MAIN INPUT") : "SIDECHAIN " + juce::String (BassyncerProcessor::busOfLayer (i));
    if (! connected) src << dot << "OFF"; else if (! active) src << dot << "NO SIGNAL"; else if (cnt > 1) src << dot << (pos == 0 ? "LEADS " : "") << cnt << " IN ROLE";
    text (g, src, { s.getX() + 16, s.getY() + 42, s.getWidth() - 32, 14 }, label (11.5f), col::dim);
    int below = -1, above = -1;
    for (int j = L - 1; j >= 0; --j) if (t.active[(size_t) j]) { below = j; break; }
    for (int j = L + 1; j < bs::kLayers; ++j) if (t.active[(size_t) j]) { above = j; break; }
    const juce::String owns = ! active ? juce::String ("--")
        : (below < 0 ? juce::String ("f0") : ratioText (ratioParam (proc, std::min (below, 3)))) + juce::String::fromUTF8 (" \xe2\x86\x92 ") + (above < 0 ? juce::String() : ratioText (ratioParam (proc, std::min (L, 3))));
    const float rowY[] = { 62, 84, 106, 128 }; const char* rows[] = { "OWNS", "LEVEL", "PHASE", "FOLLOW" };
    for (int r2 = 0; r2 < 4; ++r2) text (g, rows[r2], { s.getX() + 16, s.getY() + rowY[r2], 80, 18 }, label (12), col::label);
    text (g, owns, { s.getX() + 90, s.getY() + 62, s.getWidth() - 106, 18 }, mono (11.5f), active ? c.brighter (0.2f) : col::dim, juce::Justification::centredRight);
    juce::String ph; juce::Colour pc = col::text;
    const float th = sl.thetaDeg.load();
    auto deg = [&] (float v) { return juce::String (v >= 0 ? "+" : juce::String::fromUTF8 ("\xe2\x88\x92")) + juce::String (std::abs (juce::roundToInt (v))) + juce::String::fromUTF8 ("\xc2\xb0"); };
    if (! active) { ph = "--"; pc = col::dim; }
    else if (i == bs::kTop) ph = "REFERENCE";
    else if (proc.param ("phaseAuto") < 0.5f) { ph = "AUTO OFF"; pc = col::dim; }
    else if (sl.follows.load()) { const float res = sl.residualDeg.load(); const bool good = std::abs (res) < 30; ph = (good ? "WITH LEADER " : "MATCHING ") + deg (th); pc = good ? col::ok : col::bad; }
    else
    {
        const int k = std::min (L < bs::kTop ? L : std::max (0, below), 3);
        const float res = t.residualDeg[(size_t) k].load(), coh = t.coherence[(size_t) k].load();
        if (coh < 0.35f) { ph = "WAITING"; pc = col::dim; }
        else { const bool good = std::abs (res) < 30; ph = (good ? "ALIGNED " : "ALIGNING ") + deg (th); pc = good ? col::ok : col::bad; }
    }
    glowText (g, ph, { s.getX() + 90, s.getY() + 106, s.getWidth() - 106, 18 }, mono (11.5f), pc, juce::Justification::centredRight);
    if (i == bs::kTop) text (g, "--", { s.getX() + 90, s.getY() + 128, s.getWidth() - 106, 18 }, mono (11.5f), col::dim, juce::Justification::centredRight);
    if (active) key (g, rTuneBtn[(size_t) i], "TUNE", tuneLayer == L, false, col::layer (L == 0 ? 1 : L));
    const auto m = juce::Rectangle<float> (s.getX() + 16, s.getY() + 154, s.getWidth() - 32, 6);
    well (g, m, 2);
    const float v = juce::jlimit (0.0f, 1.0f, (sl.levelDb.load() + 60.0f) / 60.0f);
    if (active && v > 0) { g.setColour (c.withAlpha (0.3f)); g.fillRect (m.reduced (1).withWidth ((m.getWidth() - 2) * v).expanded (0, 1.5f)); g.setColour (c); g.fillRect (m.reduced (1).withWidth ((m.getWidth() - 2) * v)); }
}

void BassyncerUI::paintFocus (juce::Graphics& g)
{
    auto& t = proc.tele;
    plate (g, rLow);
    text (g, "THE LOW END", { 34, 88, 120, 16 }, title (13), col::text);
    {
        const bool man = proc.param ("regMode") > 0.5f; const float rl = t.regLoHz.load();
        const juce::String reg = man ? "REGION " + juce::String (juce::roundToInt (rl)) + juce::String::fromUTF8 ("\xe2\x80\x93") + juce::String (juce::roundToInt (t.splitHz.load())) + " Hz" + dot + "DRAG THE HANDLES"
                                     : "REGION BELOW " + juce::String (juce::roundToInt (t.splitHz.load())) + " Hz (3 x THE NOTE)" + dot + "DRAG A HANDLE FOR MANUAL";
        text (g, reg, { 140, 88, 520, 16 }, label (12), col::label);
    }
    // legend
    g.setColour (col::label); g.fillRect (652.0f, 95.0f, 14.0f, 2.0f); text (g, "BEFORE", { 670, 88, 60, 16 }, label (12), col::label);
    g.setColour (col::ember); g.fillRect (734.0f, 92.0f, 14.0f, 8.0f); text (g, "AFTER", { 752, 88, 50, 16 }, label (12), col::label);
    g.setColour (col::bad.withAlpha (0.6f)); g.fillRect (816.0f, 92.0f, 14.0f, 8.0f); text (g, "CUT", { 834, 88, 40, 16 }, label (12), col::label);
    g.setColour (col::ok.withAlpha (0.6f)); g.fillRect (872.0f, 92.0f, 14.0f, 8.0f); text (g, "BOOST", { 890, 88, 50, 16 }, label (12), col::label);
    plate (g, rEven);
    text (g, "EVEN NOTES", { 34, 398, 120, 16 }, title (13), col::text);
    text (g, "SUB LEVEL PER NOTE", { 300, 398, 164, 16 }, label (12), col::label, juce::Justification::centredRight);
    plate (g, rPunch);
    text (g, "PUNCH AND TAIL", { 504, 398, 140, 16 }, title (13), col::text);
    text (g, "LOW-END ENVELOPE", { 770, 398, 164, 16 }, label (12), col::label, juce::Justification::centredRight);
    plate (g, rRight);
    text (g, "FOCUS", { rRight.getX() + 20, 90, 100, 16 }, title (13), col::text);
    segBack (g, { rRight.getX() + 18, 108, 264, 30 });
    segBack (g, { rRight.getX() + 18, 586, 264, 30 });
    segBack (g, { rRight.getX() + 84, 628, 140, 28 });
    text (g, "REGION", { rRight.getX() + 20, 632, 64, 20 }, label (12), col::label);
    segBack (g, { rRight.getX() + 84, 660, 198, 28 });
    text (g, "EDGES", { rRight.getX() + 20, 664, 64, 20 }, label (12), col::label);
    paintGlue (g, rGlueF);
    // the readouts
    const juce::String minus = juce::String::fromUTF8 ("\xe2\x88\x92");
    auto dbs = [&] (float v, int dp = 1) { return (v < 0 ? minus : juce::String (v > 0.05f ? "+" : "")) + juce::String (std::abs (v), dp); };
    const float hr = t.headroomDb.load();
    const struct { const char* name; juce::String val; juce::Colour c; } st[6] = {
        { "IN", dbs (t.lufsIn.load()) + " LUFS", col::text },
        { proc.param ("match") > 0.5f ? "OUT (MATCHED)" : "OUT", dbs (t.lufsOut.load()) + " LUFS", col::white },
        { "LOW-END PEAK", dbs (t.lowPeakDb.load()) + " dB", col::ember },
        { "HEADROOM GAINED", dbs (hr) + " dB", hr >= 0 ? col::ok : col::bad },
        { "LOW CREST", juce::String (t.lowCrestDb.load(), 1) + " dB", col::text },
        { "", juce::String (juce::roundToInt (t.monoPct.load())) + " %", col::layer (4) } };
    for (int i = 0; i < 6; ++i)
    {
        const auto r = rStat[(size_t) i];
        plate (g, r, false);
        text (g, i == 5 ? "MONO < " + juce::String (juce::roundToInt (proc.param ("monoF"))) + " Hz" : juce::String (st[i].name), { r.getX() + 16, r.getY() + 12, r.getWidth() - 24, 14 }, label (12), col::label);
        glowText (g, st[i].val, { r.getX() + 16, r.getY() + 34, r.getWidth() - 24, 28 }, mono (20), st[i].c);
        if (i == 3)
        {   // PEAK: how much higher FOCUS leaves the peaks over the loudness (last 10 s), beside the headroom it gains
            const bool ok = t.peakOk.load(); const float pk = t.peakDb.load();
            text (g, "PEAK ADDED " + (ok ? dbs (pk) : juce::String ("--.-")), { r.getX() + 16, r.getBottom() - 18, r.getWidth() - 24, 12 }, label (10), ok && pk > 0.5f ? col::bad : col::label);
        }
    }
}

void BassyncerUI::mouseUp (const juce::MouseEvent& e)
{
    const auto p = e.position;
    if (rPitch.contains (p))
    {
        if (auto* prm = proc.apvts.getParameter ("pitchSrc")) prm->setValueNotifyingHost (prm->convertTo0to1 ((float) (((int) proc.param ("pitchSrc") + 1) % 3)));
    }
    else if (rName.contains (p)) presetMenu();
    else if (rPrev.contains (p) || rNext.contains (p))
    {
        juce::StringArray all; for (const auto& f : BassyncerProcessor::factoryPresets()) all.add (f.name); all.addArray (proc.userPresetNames());
        const int i = all.indexOf (proc.currentPreset()), n = all.size();
        proc.loadPreset (all[((i < 0 ? 0 : i) + (rNext.contains (p) ? 1 : n - 1)) % n]);
    }
    else if (rAB.contains (p)) proc.toggleAB();
    else if (rHelp.contains (p)) setHelp (! helpOn);
    else if (linkMode() && rRole.contains (p)) choiceMenu ("role", rRole);
    else if (isMix() && tuneLayer >= 0 && rBack.contains (p)) { tuneLayer = -1; layout(); }
    else if (isMix() && std::any_of (rTuneBtn.begin(), rTuneBtn.end(), [&] (auto& r2) { return r2.contains (p); }))
    {
        for (int i = 0; i < bs::kLayers; ++i)
            if (rTuneBtn[(size_t) i].contains (p))
            {
                const int L = linkMode() ? i : scLayerOf (i);                  // (SIDECHAIN: the input's role's layer)
                if (proc.tele.active[(size_t) L]) { tuneLayer = tuneLayer == L ? -1 : L; layout(); }
            }
    }
    else if (isMix() && ! linkMode() && std::any_of (rRoleSc.begin(), rRoleSc.end(), [&] (auto& r2) { return r2.contains (p); }))
    {
        for (int i = 0; i < bs::kLayers; ++i)
            if (i != bs::kTop && rRoleSc[(size_t) i].contains (p)) choiceMenu (("sc" + juce::String (BassyncerProcessor::busOfLayer (i)) + "role").toRawUTF8(), rRoleSc[(size_t) i]);
    }
    else if (linkMode() && rGroup.contains (p)) choiceMenu ("group", rGroup);
    else if (isMix() && rWaveTabs.contains (p))
        proc.tele.waveHandover = juce::jlimit (0, 3, (int) ((p.x - rWaveTabs.getX() - 2) / 27));
    repaint();
}

void BassyncerUI::choiceMenu (const char* id, juce::Rectangle<float> at)
{
    auto* prm = dynamic_cast<juce::AudioParameterChoice*> (proc.apvts.getParameter (id)); if (prm == nullptr) return;
    juce::PopupMenu m;
    for (int i = 0; i < prm->choices.size(); ++i) m.addItem (i + 1, (juce::String (id) == "group" ? "GROUP " : "") + prm->choices[i], true, prm->getIndex() == i);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (at.toNearestInt())), [prm] (int r) { if (r > 0) prm->setValueNotifyingHost (prm->convertTo0to1 ((float) (r - 1))); });
}

void BassyncerUI::presetMenu()
{
    juce::PopupMenu m;
    const auto& f = BassyncerProcessor::factoryPresets();
    m.addSectionHeader ("MIX"); for (int i = 0; i < (int) f.size(); ++i) if (f[(size_t) i].mode == "MIX") m.addItem (1 + i, f[(size_t) i].name, true, f[(size_t) i].name == proc.currentPreset());
    m.addSectionHeader ("FOCUS"); for (int i = 0; i < (int) f.size(); ++i) if (f[(size_t) i].mode == "FOCUS") m.addItem (1 + i, f[(size_t) i].name, true, f[(size_t) i].name == proc.currentPreset());
    const auto user = proc.userPresetNames();
    if (! user.isEmpty()) { m.addSectionHeader ("YOURS"); for (int i = 0; i < user.size(); ++i) m.addItem (100 + i, user[i], true, user[i] == proc.currentPreset()); }
    m.addSeparator();
    m.addItem (900, "Save as...");
    const bool isUser = user.contains (proc.currentPreset());
    m.addItem (901, "Delete \"" + proc.currentPreset() + "\"", isUser);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (rName.toNearestInt())), [this, user] (int r)
    {
        if (r <= 0) return;
        const auto& fp = BassyncerProcessor::factoryPresets();
        if (r <= (int) fp.size()) proc.loadPreset (fp[(size_t) r - 1].name);
        else if (r >= 100 && r < 900) proc.loadPreset (user[r - 100]);
        else if (r == 900)
        {
            auto* w = new juce::AlertWindow ("Save preset", "A name for this setting:", juce::MessageBoxIconType::NoIcon);
            w->addTextEditor ("name", proc.currentPreset() == "Default" ? juce::String() : proc.currentPreset());
            w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey)); w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            juce::Component::SafePointer<BassyncerUI> safe (this);
            w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int res) { if (res == 1 && safe != nullptr) safe->proc.saveUserPreset (w->getTextEditorContents ("name")); }), true);
        }
        else if (r == 901) { proc.deleteUserPreset (proc.currentPreset()); proc.loadPreset ("Default"); }
        repaint();
    });
}

// The logo, sharp at any zoom and display scaling: it's drawn 1:1 on the screen's pixels from a copy made for exactly
// that many pixels - from the pre-filtered size just above (Lanczos + a light sharpen, made offline: 30..90 px tall),
// so the screen never resamples it. Remade when the scale changes.
void BassyncerUI::drawLogo (juce::Graphics& g)
{
    const float ps = g.getInternalContext().getPhysicalPixelScaleFactor();
    const int hPx = juce::jmax (8, juce::roundToInt (30.0f * ps));
    if (! logoPx.isValid() || std::abs (ps - logoPxScale) > 0.001f)
    {
        struct S { int h; const char* d; int n; };
        const S sizes[] = { { 30, BinaryData::logo_30_png, BinaryData::logo_30_pngSize }, { 38, BinaryData::logo_38_png, BinaryData::logo_38_pngSize },
                            { 45, BinaryData::logo_45_png, BinaryData::logo_45_pngSize }, { 53, BinaryData::logo_53_png, BinaryData::logo_53_pngSize },
                            { 60, BinaryData::logo_60_png, BinaryData::logo_60_pngSize }, { 75, BinaryData::logo_75_png, BinaryData::logo_75_pngSize },
                            { 90, BinaryData::logo_90_png, BinaryData::logo_90_pngSize } };
        juce::Image src;
        for (const auto& s : sizes) if (s.h >= hPx) { src = juce::ImageFileFormat::loadFrom (s.d, (size_t) s.n); break; }
        if (! src.isValid()) src = logo;
        if (src.isValid())
        {
            const int wPx = juce::roundToInt ((float) src.getWidth() * hPx / src.getHeight());
            logoPx = src.getHeight() == hPx ? src : src.rescaled (wPx, hPx, juce::Graphics::highResamplingQuality);
            logoPx = logoPx.convertedToFormat (juce::Image::ARGB);
        }
        logoPxScale = ps;
    }
    if (! logoPx.isValid()) return;
    // on the pixel grid: the top-left rounded to a whole screen pixel, the size exactly the image's pixels
    const float x = std::round (40.0f * ps) / ps, y = std::round ((27.0f + 15.0f) * ps - hPx * 0.5f) / ps;
    juce::Graphics::ScopedSaveState ss (g);
    g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
    g.drawImage (logoPx, juce::Rectangle<float> (x, y, logoPx.getWidth() / ps, logoPx.getHeight() / ps), juce::RectanglePlacement::stretchToFit);
}

juce::AudioProcessorEditor* BassyncerProcessor::createEditor() { return new BassyncerEditor (*this); }
