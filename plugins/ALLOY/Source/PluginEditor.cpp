#include "PluginEditor.h"

using namespace alc;

namespace
{
const juce::Rectangle<int> kScreen { 66, 178, 1042, 368 }, kVu { 1136, 166, 250, 392 };
constexpr int kColTop = 572, kColH = 312, kKnob = 88;
// the five sections' widths: the two-knob bands narrower, CIRCUIT (four knobs) wider
constexpr int kColW[5] = { 270, 186, 186, 270, 360 };
juce::String fz (double f) { return f >= 1000 ? juce::String (f / 1000.0, f >= 10000 ? 0 : 1) + "k" : juce::String (juce::roundToInt (f)); }
}

//==============================================================================
Analyzer::Analyzer (AlloyProcessor& p, AlloyLookAndFeel& l) : proc (p), lnf (l)
{
    fftData.assign (2 * 8192, 0.0f); window.resize (8192); spec.assign (kPoints, -120.0f);
    for (int i = 0; i < 8192; ++i) window[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / 8191.0f);
    glass = img (BinaryData::crtglass_png, BinaryData::crtglass_pngSize);
    setTooltip ("The screen: your music's spectrum (dim), the EQ curve (bright) and its four bands. Drag 2 and 3 anywhere; "
                "drag 1 and 4 up for more BOOST, sideways for the next frequency. Double-click to add a NOTCH (up to 4): "
                "drag it, mouse wheel for its width, double-click it to remove it.");
}

juce::Rectangle<float> Analyzer::plot() const { return getLocalBounds().toFloat().withTrimmedLeft (44).withTrimmedRight (58).withTrimmedTop (36).withTrimmedBottom (34); }
float Analyzer::f2x (double f) const { const auto p = plot(); return p.getX() + p.getWidth() * (float) (std::log10 (juce::jlimit (20.0, 20000.0, f) / 20.0) / 3.0); }
double Analyzer::x2f (float x) const { const auto p = plot(); return 20.0 * std::pow (1000.0, juce::jlimit (0.0, 1.0, (double) ((x - p.getX()) / p.getWidth()))); }
float Analyzer::db2y (double db) const { const auto p = plot(); return p.getCentreY() - (float) (db / 15.0) * p.getHeight() * 0.5f; }
double Analyzer::y2db (float y) const { const auto p = plot(); return (p.getCentreY() - y) / (p.getHeight() * 0.5f) * 15.0; }

void Analyzer::update()
{
    auto& e = proc.engine;
    const int pos = e.scopePos.load();
    for (int i = 0; i < 8192; ++i) fftData[(size_t) i] = e.scope[(size_t) ((pos + i) & (al::Engine::kScope - 1))] * window[(size_t) i];
    std::fill (fftData.begin() + 8192, fftData.end(), 0.0f);
    fft.performFrequencyOnlyForwardTransform (fftData.data());
    const double fs = proc.sampleRateNow();
    for (int k = 0; k < kPoints; ++k)
    {
        const double f0 = 20.0 * std::pow (1000.0, (k - 0.5) / kPoints), f1 = 20.0 * std::pow (1000.0, (k + 0.5) / kPoints);
        const int b0 = juce::jlimit (1, 4095, (int) (f0 * 8192 / fs)), b1 = juce::jlimit (b0, 4095, (int) (f1 * 8192 / fs));
        float m = 0; for (int b = b0; b <= b1; ++b) m = std::max (m, fftData[(size_t) b]);
        const float db = juce::Decibels::gainToDecibels (m / 2048.0f, -120.0f) + 4.5f * (float) std::log2 (std::max (20.0, (f0 + f1) * 0.5) / 1000.0);
        auto& s = spec[(size_t) k];
        s = db > s ? db : s + (db - s) * 0.25f;
        if (finding)
        {
            if (longDb.size() != (size_t) kPoints) longDb.assign (kPoints, db);
            auto& L = longDb[(size_t) k]; L += (db - L) * 0.03f;            // a few seconds' average: what keeps ringing, not one note
        }
    }
    if (finding && ++frame % 15 == 0 && frame > 30) found = al::findResonances (longDb);
    repaint();
}

juce::Point<float> Analyzer::bandPoint (const al::Settings& s, int b) const
{
    double f = 0;
    switch (b)
    {
        case al::Low:     f = al::lowFreqs()[juce::jlimit (0, al::kLowSteps - 1, s.lowFreq)]; break;
        case al::LowMid:  f = s.lmFreq; break;
        case al::HighMid: f = s.hmFreq; break;
        default:          f = al::airFreqs()[juce::jlimit (0, al::kAirSteps - 1, s.airFreq)]; break;
    }
    const int lane = s.band[(size_t) b].target == al::SideOnly ? 1 : 0;
    return { f2x (f), db2y (juce::jlimit (-15.0, 15.0, (double) al::responseDb (s, lane, f, proc.sampleRateNow()))) };
}

void Analyzer::paint (juce::Graphics& g)
{
    const auto s = proc.currentSettings();
    const auto r = getLocalBounds().toFloat();
    {
        juce::ColourGradient bg (juce::Colour (0xff2c1709), r.getCentreX(), r.getCentreY() * 0.9f, juce::Colour (0xff060302), r.getX(), r.getBottom(), true);
        bg.addColour (0.6, juce::Colour (0xff130904));
        g.setGradientFill (bg); g.fillRect (r);
    }
    const auto p = plot();
    g.setColour (orange.withAlpha (0.08f));
    for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 }) g.drawVerticalLine ((int) f2x (f), p.getY(), p.getBottom());
    for (double d : { -12.0, -6.0, 6.0, 12.0 }) g.drawHorizontalLine ((int) db2y (d), p.getX(), p.getRight());
    {
        juce::Path z; z.startNewSubPath (p.getX(), db2y (0)); z.lineTo (p.getRight(), db2y (0));
        juce::Path dz; const float dl[] = { 4.0f, 6.0f }; juce::PathStrokeType (1.0f).createDashedStroke (dz, z, dl, 2);
        g.setColour (orange.withAlpha (0.28f)); g.fillPath (dz);
    }
    // the spectrum: -84 .. -6 dB (tilted 4.5 dB per octave, so a balanced mix reads flat) over the plot
    {
        juce::Path sp; sp.startNewSubPath (p.getX(), p.getBottom());
        for (int k = 0; k < kPoints; ++k)
        {
            const float x = p.getX() + p.getWidth() * ((float) k + 0.5f) / kPoints;
            const float y = p.getBottom() - p.getHeight() * juce::jlimit (0.0f, 1.0f, (spec[(size_t) k] + 84.0f) / 78.0f);
            sp.lineTo (x, y);
        }
        sp.lineTo (p.getRight(), p.getBottom()); sp.closeSubPath();
        g.setColour (orange.withAlpha (0.07f)); g.fillPath (sp);
        g.setColour (juce::Colour (0xffc2702a).withAlpha (0.45f)); g.strokePath (sp, juce::PathStrokeType (1.2f));
    }
    // the EQ: the mid curve bright; the side curve dashed when a band works on the side only
    const double fs = proc.sampleRateNow();
    bool sideDiff = false;
    for (const auto& b : s.band) sideDiff = sideDiff || b.target != al::Both;
    for (int lane = sideDiff ? 1 : 0; lane >= 0; --lane)
    {
        juce::Path c;
        for (int i = 0; i <= 360; ++i)
        {
            const double f = 20.0 * std::pow (1000.0, i / 360.0);
            const float y = db2y (juce::jlimit (-16.0, 16.0, (double) al::responseDb (s, lane, f, fs)));
            if (i == 0) c.startNewSubPath (p.getX(), y); else c.lineTo (f2x (f), y);
        }
        if (lane == 1)
        {
            juce::Path d; const float dl[] = { 6.0f, 5.0f }; juce::PathStrokeType (1.8f).createDashedStroke (d, c, dl, 2);
            g.setColour (amber.withAlpha (0.7f)); g.fillPath (d);
            g.setFont (lnf.display (17.0f)); g.drawText ("- - SIDE", juce::Rectangle<float> (p.getRight() - 90, p.getY() + 2, 90, 16), juce::Justification::centredRight);
        }
        else
        {
            for (int i = 3; i >= 1; --i) { g.setColour (orange.withAlpha (0.10f)); g.strokePath (c, juce::PathStrokeType (2.5f + (float) i * 3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); }
            g.setColour (amberHot); g.strokePath (c, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }
    // band points 1-4
    g.setFont (lnf.display (20.0f));
    for (int b = 0; b < al::kBands; ++b)
    {
        const auto pt = bandPoint (s, b);
        const bool on = al::bandActive (s, b), hot = (hover.kind == 1 && hover.index == b) || (drag.kind == 1 && drag.index == b);
        const auto c = juce::Rectangle<float> (26, 26).withCentre (pt);
        if (s.band[(size_t) b].dyn && on)
        {
            const float a = proc.engine.dynAmount[(size_t) b].load();
            g.setColour (amber.withAlpha (0.15f + 0.5f * a)); g.drawEllipse (c.expanded (4 + 5 * a), 1.5f);
        }
        g.setColour (crt); g.fillEllipse (c);
        g.setColour (on ? (hot ? amberHot : amber) : amber.withAlpha (0.4f)); g.drawEllipse (c, hot ? 2.5f : 2.0f);
        g.drawText (juce::String (b + 1), c.translated (0, 1), juce::Justification::centred);
    }
    // notches
    for (int k = 0; k < al::kNotches; ++k)
    {
        const auto& n = s.notch[(size_t) k];
        if (! n.on) continue;
        const juce::Point<float> pt (f2x (n.freq), db2y (juce::jlimit (-16.0, 16.0, (double) al::responseDb (s, 0, n.freq, fs))));
        const bool hot = (hover.kind == 2 && hover.index == k) || (drag.kind == 2 && drag.index == k);
        g.setColour (white); g.fillEllipse (juce::Rectangle<float> (hot ? 12.0f : 9.0f, hot ? 12.0f : 9.0f).withCentre (pt));
        if (hot)
        {
            g.setFont (lnf.display (19.0f));
            g.drawText ("NOTCH " + fz (n.freq) + " " + juce::String (n.gain, 1) + " Q " + juce::String (n.q, 1),
                        juce::Rectangle<float> (pt.x + 12, pt.y + 4, 220, 18), juce::Justification::centredLeft);
        }
    }
    // the resonance finder's marks: diamonds above the spectrum; click one for a notch
    if (finding)
    {
        g.setFont (lnf.display (19.0f)); g.setColour (amberHot);
        g.drawText (found.empty() ? juce::String ("FIND: LISTENING...") : "FIND: " + juce::String ((int) found.size()) + (found.size() == 1 ? " RESONANCE" : " RESONANCES") + " - CLICK TO NOTCH",
                    juce::Rectangle<float> (p.getX(), p.getBottom() - 22, 420, 18), juce::Justification::centredLeft);
        for (size_t i = 0; i < found.size(); ++i)
        {
            const auto pt = resPoint (found[i]);
            const bool hot = hover.kind == 3 && hover.index == (int) i;
            juce::Path d; const float h = hot ? 10.0f : 8.0f;
            d.addQuadrilateral (pt.x, pt.y - h, pt.x + h, pt.y, pt.x, pt.y + h, pt.x - h, pt.y);
            g.setColour (orange.withAlpha (0.25f)); g.strokePath (d, juce::PathStrokeType (6.0f));
            g.setColour (crt); g.fillPath (d);
            g.setColour (hot ? white : amberHot); g.strokePath (d, juce::PathStrokeType (2.0f));
            g.drawVerticalLine ((int) pt.x, pt.y + h + 2, p.getBottom());
            g.drawText (fz (found[i].freq) + " +" + juce::String (juce::roundToInt (found[i].contrast)) + " dB", juce::Rectangle<float> (pt.x - 60, pt.y - h - 20, 120, 18), juce::Justification::centred);
        }
    }
    // labels
    g.setFont (lnf.display (17.0f)); g.setColour (juce::Colour (0xffc08a50).withAlpha (0.85f));
    for (double f : { 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0 })
        g.drawText (fz (f), juce::Rectangle<float> (f2x (f) - 20, p.getBottom() + 6, 40, 16), juce::Justification::centred);
    for (int d : { 12, 0, -12 })
        g.drawText ((d > 0 ? "+" : "") + juce::String (d), juce::Rectangle<float> (p.getRight() + 8, db2y (d) - 8, 44, 16), juce::Justification::centredLeft);
    g.setFont (lnf.display (19.0f)); g.setColour (amber);
    g.drawText (juce::String::fromUTF8 ("ANALYZER \xc2\xb7 POST"), juce::Rectangle<float> (p.getX(), 10, 300, 18), juce::Justification::centredLeft);
    const char* cn[] = { "IRON", "VALVE", "CLEAN" };
    juce::String info = juce::String ("CIRCUIT ") + cn[juce::jlimit (0, 2, s.circuit)];
    if (s.circuit != al::Clean) info << juce::String::fromUTF8 (" \xc2\xb7 DRIVE ") << juce::roundToInt (s.drive) << "%";
    if (proc.engine.linearActive()) info << juce::String::fromUTF8 (" \xc2\xb7 LIN ") << juce::roundToInt (proc.engine.latency() * 1000.0 / fs) << " MS";
    g.drawText (info, juce::Rectangle<float> (p.getRight() - 460, 10, 460 + 50, 18), juce::Justification::centredRight);

    // scanlines (cached at the screen's pixel scale), then the glass
    const float sc = g.getInternalContext().getPhysicalPixelScaleFactor();
    if (scan.isNull() || std::abs (sc - scanScale) > 0.01f)
    {
        scanScale = sc;
        scan = juce::Image (juce::Image::ARGB, juce::jmax (1, (int) (r.getWidth() * sc)), juce::jmax (1, (int) (r.getHeight() * sc)), true, juce::SoftwareImageType());
        juce::Graphics sg (scan);
        sg.setColour (juce::Colours::black.withAlpha (0.2f));
        for (float y = 0; y < (float) scan.getHeight(); y += 3.0f * sc) sg.fillRect (0.0f, y, (float) scan.getWidth(), sc);
    }
    g.setOpacity (1.0f); g.drawImage (scan, r); g.drawImage (glass, r);
}

juce::Point<float> Analyzer::resPoint (const al::Resonance& r) const
{
    const auto p = plot();
    const int k = juce::jlimit (0, kPoints - 1, (int) std::lround (std::log (r.freq / 20.0) / std::log (1000.0) * kPoints - 0.5));
    const float lvl = longDb.empty() ? spec[(size_t) k] : longDb[(size_t) k];
    return { f2x (r.freq), juce::jmax (p.getY() + 30, p.getBottom() - p.getHeight() * juce::jlimit (0.0f, 1.0f, (lvl + 84.0f) / 78.0f) - 18) };
}

void Analyzer::addNotchAt (const al::Resonance& r)
{
    const auto s = proc.currentSettings();
    int slot = -1;
    for (int k = 0; k < al::kNotches && slot < 0; ++k) if (! s.notch[(size_t) k].on) slot = k;
    if (slot < 0)                                                         // all four in use: move the one nearest
    {
        slot = 0;
        for (int k = 1; k < al::kNotches; ++k)
            if (std::abs (std::log (s.notch[(size_t) k].freq / r.freq)) < std::abs (std::log (s.notch[(size_t) slot].freq / r.freq))) slot = k;
    }
    const juce::String i (slot + 1);
    for (auto id : { "n" + i + "f", "n" + i + "g", "n" + i + "q", "n" + i + "on" }) gesture (id, true);
    setParam ("n" + i + "f", (float) r.freq); setParam ("n" + i + "g", -juce::jmin (12.0f, r.contrast));
    setParam ("n" + i + "q", r.q); setParam ("n" + i + "on", 1);
    for (auto id : { "n" + i + "f", "n" + i + "g", "n" + i + "q", "n" + i + "on" }) gesture (id, false);
    found.clear(); longDb.clear(); frame = 0;                             // listen again, with the notch in
    repaint();
}

Analyzer::Hit Analyzer::hitAt (juce::Point<float> m) const
{
    if (finding)
        for (size_t i = 0; i < found.size(); ++i)
            if (m.getDistanceFrom (resPoint (found[i])) < 12) return { 3, (int) i };
    const auto s = proc.currentSettings();
    const double fs = proc.sampleRateNow();
    for (int k = 0; k < al::kNotches; ++k)
        if (s.notch[(size_t) k].on && m.getDistanceFrom ({ f2x (s.notch[(size_t) k].freq), db2y (juce::jlimit (-16.0, 16.0, (double) al::responseDb (s, 0, s.notch[(size_t) k].freq, fs))) }) < 10)
            return { 2, k };
    for (int b = 0; b < al::kBands; ++b)
        if (m.getDistanceFrom (bandPoint (s, b)) < 16) return { 1, b };
    return {};
}

void Analyzer::setParam (const juce::String& id, float v)
{
    if (auto* p = proc.apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v));
}
void Analyzer::gesture (const juce::String& id, bool begin)
{
    if (auto* p = proc.apvts.getParameter (id)) { if (begin) p->beginChangeGesture(); else p->endChangeGesture(); }
}

void Analyzer::mouseMove (const juce::MouseEvent& e)
{
    const auto h = hitAt (e.position);
    if (h.kind != hover.kind || h.index != hover.index) { hover = h; setMouseCursor (h.kind ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::CrosshairCursor); repaint(); }
}

void Analyzer::mouseDown (const juce::MouseEvent& e)
{
    drag = hitAt (e.position); dragIds.clear();
    if (drag.kind == 3) { addNotchAt (found[(size_t) drag.index]); drag = {}; hover = {}; return; }
    if (drag.kind == 1)
    {
        const char* ids[4][2] = { { "lowFreq", "lowBoost" }, { "lmFreq", "lmGain" }, { "hmFreq", "hmGain" }, { "airFreq", "airBoost" } };
        dragIds.add (ids[drag.index][0]); dragIds.add (ids[drag.index][1]);
    }
    else if (drag.kind == 2) { const juce::String i (drag.index + 1); dragIds.add ("n" + i + "f"); dragIds.add ("n" + i + "g"); }
    for (auto& id : dragIds) gesture (id, true);
}

void Analyzer::mouseDrag (const juce::MouseEvent& e)
{
    if (dragIds.isEmpty()) return;
    const double f = x2f (e.position.x), db = juce::jlimit (-24.0, 15.0, y2db (e.position.y));
    if (drag.kind == 1)
    {
        switch (drag.index)
        {
            case al::Low:
            {
                int best = 0; for (int i = 1; i < al::kLowSteps; ++i) if (std::abs (std::log (f / al::lowFreqs()[i])) < std::abs (std::log (f / al::lowFreqs()[best]))) best = i;
                setParam ("lowFreq", (float) best); setParam ("lowBoost", (float) juce::jlimit (0.0, 10.0, db / 1.5)); break;
            }
            case al::LowMid:  setParam ("lmFreq", (float) juce::jlimit (100.0, 1500.0, f)); setParam ("lmGain", (float) juce::jlimit (-15.0, 15.0, db)); break;
            case al::HighMid: setParam ("hmFreq", (float) juce::jlimit (800.0, 8000.0, f)); setParam ("hmGain", (float) juce::jlimit (-15.0, 15.0, db)); break;
            default:
            {
                int best = 0; for (int i = 1; i < al::kAirSteps; ++i) if (std::abs (std::log (f / al::airFreqs()[i])) < std::abs (std::log (f / al::airFreqs()[best]))) best = i;
                setParam ("airFreq", (float) best); setParam ("airBoost", (float) juce::jlimit (0.0, 10.0, db / 1.5)); break;
            }
        }
    }
    else if (drag.kind == 2)
    {
        const juce::String i (drag.index + 1);
        setParam ("n" + i + "f", (float) f); setParam ("n" + i + "g", (float) juce::jlimit (-24.0, 6.0, db));
    }
    repaint();
}

void Analyzer::mouseUp (const juce::MouseEvent&)
{
    for (auto& id : dragIds) gesture (id, false);
    dragIds.clear(); drag = {};
}

void Analyzer::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto h = hitAt (e.position);
    if (h.kind == 2) { const juce::String i (h.index + 1); gesture ("n" + i + "on", true); setParam ("n" + i + "on", 0); gesture ("n" + i + "on", false); return; }
    if (h.kind == 1) return;
    const auto s = proc.currentSettings();
    for (int k = 0; k < al::kNotches; ++k)
        if (! s.notch[(size_t) k].on)
        {
            const juce::String i (k + 1);
            double db = y2db (e.position.y); if (std::abs (db) < 2.0) db = -6.0;
            for (auto id : { "n" + i + "f", "n" + i + "g", "n" + i + "q", "n" + i + "on" }) gesture (id, true);
            setParam ("n" + i + "f", (float) x2f (e.position.x)); setParam ("n" + i + "g", (float) juce::jlimit (-24.0, 6.0, db));
            setParam ("n" + i + "q", 8.0f); setParam ("n" + i + "on", 1);
            for (auto id : { "n" + i + "f", "n" + i + "g", "n" + i + "q", "n" + i + "on" }) gesture (id, false);
            return;
        }
}

void Analyzer::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const auto h = hitAt (e.position);
    if (h.kind != 2) return;
    const juce::String id = "n" + juce::String (h.index + 1) + "q";
    const float q = proc.apvts.getRawParameterValue (id)->load() * std::pow (1.15f, w.deltaY > 0 ? 1.0f : -1.0f);
    gesture (id, true); setParam (id, juce::jlimit (1.0f, 24.0f, q)); gesture (id, false);
}

//==============================================================================
VuMeters::VuMeters()
{
    bridge = img (BinaryData::vubridge_jpg, BinaryData::vubridge_jpgSize);
    glassImg = img (BinaryData::vuglass2_png, BinaryData::vuglass2_pngSize);
    setTooltip ("VU meters, IN and OUT: the average level, as a VU meter shows it (0 VU = -18 dBFS RMS). With AUTO GAIN on they read the same.");
}

void VuMeters::setLevels (float inRms, float outRms, float dt)
{
    const float lv[2] = { inRms, outRms };
    const float k = 1.0f - std::exp (-dt / 0.065f);           // a VU needle: about 300 ms to settle
    bool moved = false;
    for (int i = 0; i < 2; ++i)
    {
        const float vu = juce::Decibels::gainToDecibels (lv[i], -100.0f) + 18.0f;
        const float target = juce::jlimit (0.0f, 1.55f, std::pow (10.0f, vu / 20.0f));
        const float np = pos[i] + (target - pos[i]) * k;
        moved = moved || std::abs (np - pos[i]) > 0.0005f;
        pos[i] = np;
    }
    if (moved) repaint();
}

void VuMeters::paint (juce::Graphics& g)
{
    g.setOpacity (1.0f);
    g.drawImage (bridge, getLocalBounds().toFloat());
    const juce::Rectangle<float> win[2] = { { 12, 14, 226, 156 }, { 12, 206, 226, 156 } };
    for (int i = 0; i < 2; ++i)
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (win[i].toNearestInt());
        const float a = juce::degreesToRadians (-38.0f + 76.0f * pos[i] / 1.4125f);
        const juce::Point<float> pv (win[i].getX() + 113, win[i].getY() + 216);
        auto tip = [&] (float len, float dx) { return juce::Point<float> (pv.x + dx + len * std::sin (a), pv.y - len * std::cos (a)); };
        g.setColour (juce::Colours::black.withAlpha (0.22f)); g.drawLine (juce::Line<float> (pv.translated (3, -2), tip (185, 3)), 3.0f);
        g.setColour (juce::Colour (0xff140e0a)); g.drawLine (juce::Line<float> (pv, tip (188, 0)), 1.8f);
        g.drawLine (juce::Line<float> (pv, tip (96, 0)), 3.0f);
        g.drawImage (glassImg, win[i]);
    }
}

//==============================================================================
void PresetDisplay::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    AlloyLookAndFeel::well (g, r, 6.0f, 0.0f);
    juce::ColourGradient bg (juce::Colour (0xff1e0f06), r.getCentreX(), r.getCentreY() * 0.8f, juce::Colour (0xff070302), r.getX(), r.getBottom(), true);
    g.setGradientFill (bg); g.fillRoundedRectangle (r.reduced (2), 5.0f);
    auto t = r.reduced (18, 0);
    const auto f = lnf.display (36.0f);
    auto glow = [&] (const juce::String& s, juce::Rectangle<float> rr, juce::Justification j, juce::Colour c, const juce::Font& ft)
    {
        g.setFont (ft);
        for (float d : { 2.0f, 1.0f })
        {
            g.setColour (c.withAlpha (0.12f));
            for (auto o : { juce::Point<float> (d, 0), juce::Point<float> (-d, 0), juce::Point<float> (0, d), juce::Point<float> (0, -d) })
                g.drawText (s, rr.translated (o.x, o.y), j, false);
        }
        g.setColour (c); g.drawText (s, rr, j, false);
    };
    glow (juce::String (idx).paddedLeft ('0', 2), t, juce::Justification::centredRight, juce::Colour (0xffa86f2c), lnf.display (24.0f));
    glow (name, t.withTrimmedRight (40), juce::Justification::centredLeft, amber, f);
}

//==============================================================================
AlloyUI::AlloyUI (AlloyProcessor& p) : proc (p)
{
    setLookAndFeel (&lnf);
    plate = img (BinaryData::plate_jpg, BinaryData::plate_jpgSize);
    ear = img (BinaryData::ear_jpg, BinaryData::ear_jpgSize);
    screw = img (BinaryData::screw_png, BinaryData::screw_pngSize);
    nameplate = img (BinaryData::nameplate_png, BinaryData::nameplate_pngSize);
    juce::PropertiesFile::Options o; o.applicationName = "Settings"; o.filenameSuffix = ".xml"; o.folderName = "Noise Division/ALLOY"; o.osxLibrarySubFolder = "Application Support";
    settings = std::make_unique<juce::PropertiesFile> (o);

    addAndMakeVisible (analyzer); addAndMakeVisible (vu); addAndMakeVisible (display);
    display.setTooltip ("The preset. Click for the list, to save your own or to delete one of yours. The arrows step through them.");
    display.onClick = [this] { showPresetMenu(); };
    for (auto* b : { &prevBtn, &nextBtn, &abBtn, &undoBtn, &helpBtn, &findBtn }) { b->getProperties().set ("fh", 20.0); addAndMakeVisible (*b); }
    addAndMakeVisible (power);
    findBtn.getProperties().set ("lamp", true); findBtn.getProperties().set ("fh", 17.0);
    findBtn.setTooltip ("FIND: the resonance finder. Play your track: the frequencies that ring out above their surroundings are marked "
                        "on the screen. Click a mark to put a NOTCH on it.");
    findBtn.onClick = [this] { analyzer.setFinding (! analyzer.isFinding()); findBtn.setToggleState (analyzer.isFinding(), juce::dontSendNotification); };
    helpBtn.getProperties().set ("round", true);
    prevBtn.onClick = [this] { stepPreset (-1); }; nextBtn.onClick = [this] { stepPreset (1); };
    prevBtn.setTooltip ("The previous preset."); nextBtn.setTooltip ("The next preset.");
    abBtn.setTooltip ("A / B: two settings to compare. Click to switch; right-click to copy this one to the other.");
    abBtn.onClick = [this]
    {
        if (juce::ModifierKeys::currentModifiers.isPopupMenu())
        {
            juce::PopupMenu m; m.addItem (1, abBtn.getButtonText() == "B" ? "Copy B to A" : "Copy A to B");
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (abBtn), [this] (int r) { if (r == 1) proc.copyToOther(); });
            return;
        }
        proc.toggleAB();
    };
    undoBtn.setTooltip ("UNDO the last change. Right-click: redo.");
    undoBtn.onClick = [this] { if (juce::ModifierKeys::currentModifiers.isPopupMenu()) proc.undo.redo(); else proc.undo.undo(); };
    helpBtn.setTooltip ("Help is on: hover over anything to see what it does. Click to turn the pop-ups off.");
    helpBtn.onClick = [this] { setHelp (! helpBtn.getToggleState()); };

    // the five columns
    addKnob ("lowFreq", "FREQ", 0, "20|30|60|100", "LOW FREQ: where the low end works: 20, 30, 60 or 100 Hz.");
    addKnob ("lowBoost", "BOOST", 0, {}, "LOW BOOST: a resonant shelf. With ATTEN at the same time: the classic trick, more weight with a dip above it.");
    addKnob ("lowAtten", "ATTEN", 0, {}, "LOW ATTEN: a wider cut, a little above the boost.");
    addKnob ("lmFreq", "FREQ", 1, {}, "LOW MID FREQ: 100 Hz to 1.5 kHz.");
    addKnob ("lmGain", "GAIN", 1, {}, "LOW MID GAIN: +-15 dB. Proportional Q: small moves are wide, big ones get narrower.");
    addKnob ("hmFreq", "FREQ", 2, {}, "HIGH MID FREQ: 800 Hz to 8 kHz.");
    addKnob ("hmGain", "GAIN", 2, {}, "HIGH MID GAIN: +-15 dB, proportional Q.");
    addKnob ("airFreq", "FREQ", 3, "5k|8k|10k|12k|16k|20k", "AIR FREQ: 5, 8, 10, 12, 16 or 20 kHz.");
    addKnob ("airBoost", "BOOST", 3, {}, "AIR BOOST: a resonant high shelf, silky.");
    addKnob ("airAtten", "ATTEN", 3, {}, "AIR ATTEN: a wider cut below it. With BOOST: air without harshness.");
    addKnob ("input", "INPUT", 4, {}, "INPUT: gain staging. The level into the EQ and the circuit: aim the IN meter at about 0 VU. With AUTO on, the output stays where it was.");
    addKnob ("circuit", "TYPE", 4, "IRON|VALVE|CLEAN", "CIRCUIT: IRON (transformers: weight in the lows), VALVE (even harmonics, a little bloom) or CLEAN (none).");
    addKnob ("drive", "DRIVE", 4, {}, "DRIVE: how hard the circuit is pushed. Quiet parts keep their level; the peaks get the colour.");
    addKnob ("output", "OUTPUT", 4, {}, "OUTPUT: the final level.");
    const char* dynTip = "DYN: this band only acts when its part of the sound gets louder than usual (a cut that tames the mud only when it builds up).";
    const char* msTip = "Which channels this band works on: ST (both), MID (the centre) or SIDE (the width). Click to change.";
    const char* linTip = "LIN: linear phase: this band moves no phase at all (the low end stays locked). Adds about 85 ms of latency, which your DAW compensates. Not with DYN.";
    for (int b = 0; b < al::kBands; ++b)
    {
        const juce::String i (b);
        addToggle ("dyn" + i, "DYN", b, 0, dynTip);
        addToggle ("ms" + i, "ST", b, 1, msTip);
        addToggle ("lin" + i, "LIN", b, 0, linTip);
    }
    addToggle ("post", "PRE", 4, 2, "PRE: the circuit before the EQ, so the EQ shapes its colour.");
    addToggle ("post", "POST", 4, 3, "POST: the circuit after the EQ, so your boosts drive it harder, like hardware.");
    addToggle ("auto", "AUTO", 4, 0, "AUTO GAIN: the output stays as loud as the input, so you hear the EQ's shape, not just louder.");

    setHelp (settings->getBoolValue ("help", false));
    setSize (kW, kH);
    refreshToggles();
    startTimerHz (30);
}

AlloyUI::~AlloyUI() { stopTimer(); tips.reset(); setLookAndFeel (nullptr); }

void AlloyUI::addKnob (const juce::String& id, const juce::String& name, int col, const juce::String& steps, const juce::String& tip)
{
    auto* k = knobs.add (new Knob());
    k->id = id; k->name = name; k->column = col;
    k->s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k->s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    k->s.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    k->s.getProperties().set ("steps", steps);
    k->s.setTooltip (tip);
    k->s.pixelsForRange = steps.isNotEmpty() ? 160.0f : 500.0f;
    k->s.doubleClickResets = true;
    addAndMakeVisible (k->s);
    k->a = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, k->s);
    auto* prm = proc.apvts.getParameter (id);
    k->s.setDefault (prm->convertFrom0to1 (prm->getDefaultValue()));
    k->s.onValueChange = [this, col] { repaint (column (col)); analyzer.repaint(); };
}

void AlloyUI::addToggle (const juce::String& id, const juce::String& text, int col, int kind, const juce::String& tip)
{
    auto* t = toggles.add (new Toggle());
    t->id = id; t->kind = kind;
    t->b.setButtonText (text); t->b.getProperties().set ("lamp", true); t->b.getProperties().set ("fh", 15.0);
    t->b.setTooltip (tip);
    t->b.getProperties().set ("col", col);
    t->b.onClick = [this, t]
    {
        auto* p = proc.apvts.getParameter (t->id);
        const float v = proc.apvts.getRawParameterValue (t->id)->load();
        float nv = 0;
        switch (t->kind)
        {
            case 1:  nv = (float) ((juce::roundToInt (v) + 1) % 3); break;
            case 2:  nv = 0; break;
            case 3:  nv = 1; break;
            default: nv = v > 0.5f ? 0.0f : 1.0f; break;
        }
        p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (nv)); p->endChangeGesture();
        refreshToggles();
    };
    addAndMakeVisible (t->b);
}

void AlloyUI::refreshToggles()
{
    for (auto* t : toggles)
    {
        const float v = proc.apvts.getRawParameterValue (t->id)->load();
        switch (t->kind)
        {
            case 1: { const int m = juce::roundToInt (v); t->b.setButtonText (m == 0 ? "ST" : (m == 1 ? "MID" : "SIDE")); t->b.setToggleState (m != 0, juce::dontSendNotification); break; }
            case 2: t->b.setToggleState (v < 0.5f, juce::dontSendNotification); break;
            case 3: t->b.setToggleState (v > 0.5f, juce::dontSendNotification); break;
            default: t->b.setToggleState (v > 0.5f, juce::dontSendNotification); break;
        }
        if (t->id.startsWith ("lin"))
        {
            const bool dyn = proc.apvts.getRawParameterValue ("dyn" + t->id.substring (3))->load() > 0.5f;
            t->b.setEnabled (! dyn);
        }
    }
}

juce::Rectangle<int> AlloyUI::column (int c) const
{
    int x = 54; for (int i = 0; i < c; ++i) x += kColW[i] + 12;
    return { x, kColTop, kColW[c], kColH };
}

void AlloyUI::setHelp (bool on)
{
    helpBtn.setToggleState (on, juce::dontSendNotification);
    tips = on ? std::make_unique<juce::TooltipWindow> (this, 500) : nullptr;
    if (tips) tips->setLookAndFeel (&lnf);
    settings->setValue ("help", on);
}

void AlloyUI::stepPreset (int d)
{
    const auto all = PresetManager::getAllNames();
    if (all.isEmpty()) return;
    const int i = all.indexOf (proc.presets.getCurrentName());
    proc.presets.load (all[((i < 0 ? 0 : i + d) % all.size() + all.size()) % all.size()]);
}

void AlloyUI::showPresetMenu()
{
    juce::PopupMenu m;
    const auto cur = proc.presets.getCurrentName();
    const auto fac = PresetManager::getFactoryNames();
    juce::String group;
    int id = 1;
    for (const auto& n : fac)
    {
        const auto g = n.upToFirstOccurrenceOf (juce::String::fromUTF8 (" \xc2\xb7"), false, false);
        if (g != group && id > 1) m.addSeparator();
        group = g;
        m.addItem (id++, n, true, n == cur);
    }
    const auto mine = PresetManager::getUserNames();
    if (! mine.isEmpty()) { m.addSectionHeader ("YOURS"); for (const auto& n : mine) m.addItem (id++, n, true, n == cur); }
    m.addSeparator();
    m.addItem (1000, "Save as a new preset...");
    m.addItem (1001, "Delete \"" + cur + "\"", ! PresetManager::isFactory (cur) && mine.contains (cur));
    m.addItem (1002, "Show the presets folder");
    juce::Component::SafePointer<AlloyUI> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (display), [safe, fac, mine, cur] (int r)
    {
        if (safe == nullptr || r <= 0) return;
        if (r < 1000)
        {
            juce::StringArray all (fac); all.addArray (mine);
            if (r - 1 < all.size()) safe->proc.presets.load (all[r - 1]);
        }
        else if (r == 1000)
        {
            safe->dialog = std::make_unique<juce::AlertWindow> ("SAVE PRESET", "A name for your preset:", juce::MessageBoxIconType::NoIcon, safe.getComponent());
            safe->dialog->setLookAndFeel (&safe->lnf);
            safe->dialog->addTextEditor ("name", PresetManager::isFactory (cur) ? juce::String() : cur);
            safe->dialog->addButton ("SAVE", 1, juce::KeyPress (juce::KeyPress::returnKey));
            safe->dialog->addButton ("CANCEL", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            safe->dialog->enterModalState (true, juce::ModalCallbackFunction::create ([safe] (int res)
            {
                if (safe == nullptr || safe->dialog == nullptr) return;
                if (res == 1) safe->proc.presets.save (safe->dialog->getTextEditorContents ("name"));
                safe->dialog.reset();
            }), false);
        }
        else if (r == 1001) safe->proc.presets.remove (cur);
        else if (r == 1002) { PresetManager::getUserDir().createDirectory(); PresetManager::getUserDir().startAsProcess(); }
    });
}

void AlloyUI::timerCallback()
{
    auto& e = proc.engine;
    const int cnt = e.sqCount.exchange (0);
    const float si = e.inSq.exchange (0), so = e.outSq.exchange (0);
    if (cnt > 0) { lastIn = std::sqrt (si / (float) cnt); lastOut = std::sqrt (so / (float) cnt); }
    vu.setLevels (lastIn, lastOut, 1.0f / 30.0f);
    analyzer.update();
    // one undo step per gesture: a new transaction whenever no mouse button is held
    if (! juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown()) proc.undo.beginNewTransaction();
    undoBtn.setEnabled (proc.undo.canUndo());
    const auto name = proc.presets.getCurrentName();
    const auto all = PresetManager::getAllNames();
    display.set (name, all.indexOf (name) + 1);
    if (proc.abSlot() != lastAb) { lastAb = proc.abSlot(); abBtn.setButtonText (lastAb == 1 ? "B" : "A"); abBtn.setToggleState (lastAb == 1, juce::dontSendNotification); }
    refreshToggles();
    power.repaint();
}

void AlloyUI::resized()
{
    analyzer.setBounds (kScreen);
    vu.setBounds (kVu);
    prevBtn.setBounds (532, 57, 44, 44);
    display.setBounds (584, 50, 410, 58);
    nextBtn.setBounds (1002, 57, 44, 44);
    findBtn.setBounds (1058, 57, 92, 44);
    abBtn.setBounds (1158, 57, 50, 44);
    undoBtn.setBounds (1216, 57, 72, 44);
    helpBtn.setBounds (1296, 57, 44, 44);
    power.setBounds (1350, 54, 40, 40);
    std::array<int, 5> perCol {}, idx {};
    for (auto* k : knobs) ++perCol[(size_t) k->column];
    for (auto* k : knobs)
    {
        const auto c = column (k->column);
        const int n = perCol[(size_t) k->column], i = idx[(size_t) k->column]++;
        const int cx = c.getX() + (int) (c.getWidth() * (i + 0.5f) / n);
        k->s.setBounds (cx - kKnob / 2, kColTop + 40, kKnob, kKnob);
        k->s.getProperties().set ("valueY", kColTop + 40 + kKnob + 22);
    }
    std::array<int, 5> tCol {}, tIdx {};
    for (auto* t : toggles) ++tCol[(size_t) (int) t->b.getProperties()["col"]];
    for (auto* t : toggles)
    {
        const int col = (int) t->b.getProperties()["col"];
        const auto c = column (col);
        const int n = tCol[(size_t) col], i = tIdx[(size_t) col]++;
        const float w = ((float) c.getWidth() - 24.0f - 6.0f * (float) (n - 1)) / (float) n;
        t->b.setBounds ((int) ((float) c.getX() + 12 + (float) i * (w + 6)), kColTop + kColH - 44, (int) w + (col == 4 && i == 2 ? 0 : 0), 34);
    }
}

void AlloyUI::paint (juce::Graphics& g)
{
    g.setOpacity (1.0f);
    g.drawImage (plate, getLocalBounds().toFloat());
    // the rack ears and their screws
    g.drawImage (ear, juce::Rectangle<float> (0, 0, 34, (float) kH));
    g.drawImageTransformed (ear, juce::AffineTransform::scale (-34.0f / (float) ear.getWidth(), (float) kH / (float) ear.getHeight()).translated ((float) kW, 0));
    for (float x : { 0.0f, (float) kW - 34 })
    {
        g.setColour (juce::Colours::black.withAlpha (0.6f)); g.drawVerticalLine ((int) (x == 0 ? 34 : x), 0, (float) kH);
        g.drawImage (screw, juce::Rectangle<float> (x + 2, 55, 30, 30));
        g.drawImageTransformed (screw, juce::AffineTransform::scale (30.0f / (float) screw.getWidth()).rotated (0.6f, 15, 15).translated (x + 2, 815));
    }
    g.drawImage (nameplate, juce::Rectangle<float> (54, 16, 410, 125));
    AlloyLookAndFeel::engraved (g, "POWER", juce::Rectangle<float> (1330, 96, 80, 14), lnf.labelBold (13.0f), juce::Justification::centred, 0.2f);
    g.setColour (juce::Colours::black.withAlpha (0.8f)); g.drawHorizontalLine (152, 52, (float) kW - 52);
    g.setColour (juce::Colour (0x14ffebd2)); g.drawHorizontalLine (153, 52, (float) kW - 52);
    // the screen's bezel
    {
        const auto b = kScreen.toFloat().expanded (12);
        AlloyLookAndFeel::bevel (g, b, 18.0f, false, false);
        AlloyLookAndFeel::well (g, kScreen.toFloat().expanded (1), 12.0f, 0.9f);
    }
    // the VU bridge's shadow
    g.setColour (juce::Colours::black.withAlpha (0.7f)); g.fillRoundedRectangle (kVu.toFloat().translated (0, 3).expanded (1), 7.0f);
    // the five sections
    const char* names[] = { "LOW", "LOW MID", "HIGH MID", "AIR", "CIRCUIT" };
    const auto s = proc.currentSettings();
    const char* cn[] = { "IRON", "VALVE", "CLEAN" };
    const juce::String tags[] = { juce::String::fromUTF8 ("1 \xc2\xb7 PROGRAM"), juce::String::fromUTF8 ("2 \xc2\xb7 PROP Q"), juce::String::fromUTF8 ("3 \xc2\xb7 PROP Q"),
                                  juce::String::fromUTF8 ("4 \xc2\xb7 SHELF"), juce::String (cn[juce::jlimit (0, 2, s.circuit)]) + (s.post ? juce::String::fromUTF8 (" \xc2\xb7 POST") : juce::String::fromUTF8 (" \xc2\xb7 PRE")) };
    for (int c = 0; c < 5; ++c)
    {
        const auto r = column (c).toFloat();
        AlloyLookAndFeel::well (g, r, 10.0f);
        AlloyLookAndFeel::engraved (g, names[c], juce::Rectangle<float> (r.getX() + 14, r.getY() + 10, r.getWidth() * 0.5f, 22), lnf.labelBold (21.0f), juce::Justification::centredLeft, 0.18f);
        AlloyLookAndFeel::engraved (g, tags[c], juce::Rectangle<float> (r.getRight() - 14 - r.getWidth() * 0.5f, r.getY() + 12, r.getWidth() * 0.5f, 20), lnf.label (15.0f), juce::Justification::centredRight, 0.14f);
    }
    for (auto* k : knobs)
    {
        const auto b = k->s.getBounds().toFloat();
        AlloyLookAndFeel::engraved (g, k->name, juce::Rectangle<float> (b.getX() - 20, b.getBottom() + 2, b.getWidth() + 40, 18), lnf.labelBold (17.0f), juce::Justification::centred, 0.14f);
        AlloyLookAndFeel::engraved (g, (k->s.getProperties()["steps"].toString().isNotEmpty() ? k->s.getTextFromValue (k->s.getValue()).toUpperCase() : k->s.getTextFromValue (k->s.getValue())), juce::Rectangle<float> (b.getX() - 30, b.getBottom() + 22, b.getWidth() + 60, 18),
                                    lnf.label (17.0f), juce::Justification::centred, 0.06f);
    }
}
