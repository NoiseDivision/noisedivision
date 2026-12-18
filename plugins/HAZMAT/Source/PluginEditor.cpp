#include "PluginEditor.h"
#include "PresetManager.h"
#include <BinaryData.h>
#include <complex>

using namespace juce;

// ============================================================ look
static hz::Fonts* liveFonts = nullptr;

hz::Fonts::Fonts()
{
    stencil = Typeface::createSystemTypefaceFor (BinaryData::BigShouldersStencilBlack_ttf, BinaryData::BigShouldersStencilBlack_ttfSize);
    shoulders = Typeface::createSystemTypefaceFor (BinaryData::BigShouldersBlack_ttf, BinaryData::BigShouldersBlack_ttfSize);
    bold = Typeface::createSystemTypefaceFor (BinaryData::ArchivoNarrowBold_ttf, BinaryData::ArchivoNarrowBold_ttfSize);
    semi = Typeface::createSystemTypefaceFor (BinaryData::ArchivoNarrowSemiBold_ttf, BinaryData::ArchivoNarrowSemiBold_ttfSize);
    mono = Typeface::createSystemTypefaceFor (BinaryData::JetBrainsMonoBold_ttf, BinaryData::JetBrainsMonoBold_ttfSize);
    logo = ImageFileFormat::loadFrom (BinaryData::hazmat_logo_png, (size_t) BinaryData::hazmat_logo_pngSize);
    liveFonts = this;
}

hz::Fonts::~Fonts() { if (liveFonts == this) liveFonts = nullptr; }

hz::Fonts& hz::Fonts::get()
{
    jassert (liveFonts != nullptr);   // only used while an editor is open, and the editor holds them
    if (liveFonts == nullptr) { static SharedResourcePointer<Fonts>* keep = new SharedResourcePointer<Fonts>(); ignoreUnused (keep); }
    return *liveFonts;
}

void hz::stripes (Graphics& g, Rectangle<float> r, float period, float alpha)
{
    Graphics::ScopedSaveState s (g);
    g.reduceClipRegion (r.toNearestIntEdges());
    g.setColour (bg.withAlpha (alpha));
    g.fillRect (r);
    g.setColour (acc.withAlpha (alpha));
    const float hgt = r.getHeight(), half = period / 2;
    for (float x = r.getX() - hgt - period; x < r.getRight() + period; x += period)
    {
        Path p;
        p.startNewSubPath (x, r.getBottom()); p.lineTo (x + half, r.getBottom());
        p.lineTo (x + half + hgt, r.getY()); p.lineTo (x + hgt, r.getY()); p.closeSubPath();
        g.fillPath (p);
    }
}

Path hz::chamfer (Rectangle<float> r, float c)
{
    Path p;
    p.startNewSubPath (r.getX() + c, r.getY()); p.lineTo (r.getRight(), r.getY());
    p.lineTo (r.getRight(), r.getBottom() - c); p.lineTo (r.getRight() - c, r.getBottom());
    p.lineTo (r.getX(), r.getBottom()); p.lineTo (r.getX(), r.getY() + c); p.closeSubPath();
    return p;
}

void hz::warning (Graphics& g, float x, float y, float s)
{
    const float k = s / 24.f;
    Path t; t.addTriangle (x + 12 * k, y + 1 * k, x + 23 * k, y + 21 * k, x + 1 * k, y + 21 * k);
    g.setColour (acc); g.fillPath (t);
    g.setColour (bg); g.strokePath (t, PathStrokeType (1.5f * k, PathStrokeType::mitered));
    g.fillRect (x + 10.8f * k, y + 7 * k, 2.4f * k, 8 * k);
    g.fillRect (x + 10.8f * k, y + 16.6f * k, 2.4f * k, 2.4f * k);
}

void hz::bolt (Graphics& g, float x, float y, float rot)
{
    Path h;
    for (int i = 0; i < 6; ++i)
    {
        const float a = MathConstants<float>::pi / 3 * (float) i;
        const float px = x + 6 + 5.5f * std::cos (a), py = y + 6 + 5.5f * std::sin (a);
        if (i == 0) h.startNewSubPath (px, py); else h.lineTo (px, py);
    }
    h.closeSubPath();
    g.setColour (boltCol); g.fillPath (h);
    g.setColour (Colour (0xff4a4a42)); g.strokePath (h, PathStrokeType (1.f));
    Path l; l.startNewSubPath (-3, 0); l.lineTo (3, 0);
    g.setColour (bg); g.strokePath (l, PathStrokeType (1.6f), AffineTransform::rotation (rot).translated (x + 6, y + 6));
}

static void spaced (Graphics& g, const String& t, Font f, Colour c, Rectangle<float> r, Justification j = Justification::centredLeft)
{
    g.setFont (f); g.setColour (c); g.drawText (t, r, j, false);
}

static int targetIndex (const String& id) { return macros::targets().indexOf (id); }

// ============================================================ Knob
Knob::Knob (ImpactProcessor& p, const String& id, const String& l, float s, bool bip)
    : Slider (RotaryHorizontalVerticalDrag, NoTextBox), paramId (id), proc (p), label (l), size (s), bipolar (bip),
      target (targetIndex (id)), att (p.apvts, id, *this)
{
    setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
    setVelocityBasedMode (false);
    setMouseDragSensitivity (220);
    if (auto* prm = p.apvts.getParameter (id)) setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
    setPopupMenuEnabled (false);
}

void Knob::mouseDown (const MouseEvent& e)
{
    if (e.mods.isPopupMenu()) { if (onMacroMenu) onMacroMenu (paramId, *this); return; }
    Slider::mouseDown (e);
}

void Knob::updateMod()
{
    if (target < 0) return;
    const float eff = proc.effectiveNorm (target);
    if (std::abs (eff - shownMod) > 0.002f) { shownMod = eff; repaint(); }
}

void hz::drawKnob (Graphics& g, float width, float size, float norm, bool bipolar, float modNorm, const String& label, const String& text, Colour arcCol)
{
    auto& F = hz::Fonts::get();
    const float sc = size / 108.f, cx = width * 0.5f, cy = size * 0.5f;
    const bool big = size >= 70;
    const float sw = (big ? 9.f : 8.f) * sc, r = 46 * sc;
    const float a0 = -MathConstants<float>::pi * 0.75f, span = MathConstants<float>::pi * 1.5f;
    const float ang = a0 + span * norm;
    auto arc = [&] (float from, float to) { Path p; p.addCentredArc (cx, cy, r, r, 0, from, to, true); return p; };
    g.setColour (hz::track); g.strokePath (arc (a0, a0 + span), PathStrokeType (sw));
    if (! bipolar)
    {
        // redline: the top of the range, striped
        Path red = arc (degreesToRadians (95.f), degreesToRadians (135.f)), dashed;
        const float d[] = { 2.f * sc, 2.5f * sc };
        PathStrokeType (sw).createDashedStroke (dashed, red, d, 2);
        g.setColour (arcCol.withAlpha (0.55f)); g.fillPath (dashed);
    }
    g.setColour (arcCol);
    if (bipolar) { if (std::abs (ang) > 0.01f) g.strokePath (arc (jmin (0.f, ang), jmax (0.f, ang)), PathStrokeType (sw)); }
    else if (norm > 0.002f) g.strokePath (arc (a0, ang), PathStrokeType (sw));
    // macro: where the knob really is right now
    if (modNorm >= 0 && std::abs (modNorm - norm) > 0.004f)
    {
        const float m = a0 + span * modNorm;
        g.setColour (hz::ink.withAlpha (0.9f));
        g.strokePath (arc (jmin (m, ang), jmax (m, ang)), PathStrokeType (2.2f * sc + 1.f));
        g.fillEllipse (cx + (r + sw * 0.9f) * std::sin (m) - 2.5f, cy - (r + sw * 0.9f) * std::cos (m) - 2.5f, 5.f, 5.f);
    }
    auto oct = [&] (float rad)
    {
        Path p;
        for (int i = 0; i < 8; ++i)
        {
            const float a = degreesToRadians (22.5f + 45.f * (float) i);
            const float x = cx + rad * std::sin (a), y = cy - rad * std::cos (a);
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        p.closeSubPath(); return p;
    };
    auto body = oct (36 * sc);
    g.setGradientFill (ColourGradient (hz::knob.brighter (0.12f), cx, cy - 36 * sc, hz::knob.darker (0.3f), cx, cy + 36 * sc, false));
    g.fillPath (body);
    g.setColour (hz::knobEdge); g.strokePath (body, PathStrokeType (1.5f * sc + 0.5f));
    g.setColour (Colours::white.withAlpha (0.06f)); g.strokePath (oct (28 * sc), PathStrokeType (1.f));
    Path ind; ind.startNewSubPath (cx + 10 * sc * std::sin (ang), cy - 10 * sc * std::cos (ang)); ind.lineTo (cx + 33 * sc * std::sin (ang), cy - 33 * sc * std::cos (ang));
    g.setColour (hz::ink); g.strokePath (ind, PathStrokeType ((big ? 5.f : 6.f) * sc, PathStrokeType::mitered, PathStrokeType::square));
    const float ly = size + (big ? 4.f : 2.f);
    spaced (g, label, F.label (big ? 15.f : 12.5f, 0.2f), hz::ink, { 0, ly, width, 18 }, Justification::centred);
    spaced (g, text, F.monoF (big ? 15.f : 12.5f), arcCol, { 0, ly + (big ? 18.f : 16.f), width, 18 }, Justification::centred);
}

void Knob::paint (Graphics& g)
{
    auto* prm = proc.apvts.getParameter (paramId);
    const float norm = prm != nullptr ? prm->getValue() : 0.f;
    hz::drawKnob (g, (float) getWidth(), size, norm, bipolar, target >= 0 ? shownMod : -1.f, label, getTextFromValue (getValue()), arcColour);
}

// a knob for a value that is not a parameter (a part's frequency and width)
ValueKnob::ValueKnob (const String& l, float s, std::function<String (double)> fmt)
    : Slider (RotaryHorizontalVerticalDrag, NoTextBox), label (l), size (s), format (std::move (fmt))
{
    setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
    setVelocityBasedMode (false);
    setMouseDragSensitivity (220);
}

void ValueKnob::paint (Graphics& g)
{
    hz::drawKnob (g, (float) getWidth(), size, (float) valueToProportionOfLength (getValue()), false, -1.f, label, format ? format (getValue()) : String (getValue()), arcColour);
}

// ============================================================ Fader
Fader::Fader (ImpactProcessor& p, const String& id, bool bip, float th)
    : Slider (LinearHorizontal, NoTextBox), paramId (id), proc (p), bipolar (bip), trackH (th), target (targetIndex (id))
{
    att = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (p.apvts, id, *this);
    if (auto* prm = p.apvts.getParameter (id)) setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
    setSliderSnapsToMousePosition (false);
    setPopupMenuEnabled (false);
    setMouseDragSensitivity (260);
    setSliderStyle (LinearBar);
    setVelocityBasedMode (false);
}

void Fader::mouseDown (const MouseEvent& e)
{
    if (e.mods.isPopupMenu()) { if (onMacroMenu) onMacroMenu (paramId, *this); return; }
    Slider::mouseDown (e);
}

void Fader::updateMod()
{
    if (target < 0) return;
    const float eff = proc.effectiveNorm (target);
    if (std::abs (eff - shownMod) > 0.002f) { shownMod = eff; repaint(); }
}

void Fader::paint (Graphics& g)
{
    auto& F = hz::Fonts::get();
    const float w = (float) getWidth();
    spaced (g, label, F.label (12.5f, 0.18f), hz::dim, { 0, 0, w, 15 });
    spaced (g, getTextFromValue (getValue()), F.monoF (12.5f), hz::ink, { 0, 0, w, 15 }, Justification::centredRight);
    const float ty = 20, s = jmin (6.f, trackH * 0.5f);
    Rectangle<float> tr (0, ty, w, trackH);
    Path track; track.startNewSubPath (s, ty); track.lineTo (w, ty); track.lineTo (w - s, ty + trackH); track.lineTo (0, ty + trackH); track.closeSubPath();
    g.setColour (hz::track); g.fillPath (track);
    auto* prm = proc.apvts.getParameter (paramId);
    const float n = prm != nullptr ? prm->getValue() : 0.f;
    {
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (track);
        const float from = bipolar ? jmin (0.5f, n) : 0.f, to = bipolar ? jmax (0.5f, n) : n;
        g.setColour (hz::acc); g.fillRect (Rectangle<float> (w * from, ty, w * (to - from), trackH));
        if (target >= 0 && shownMod >= 0 && std::abs (shownMod - n) > 0.004f)
        {
            g.setColour (hz::ink.withAlpha (0.85f));
            g.fillRect (Rectangle<float> (w * jmin (n, shownMod), ty + trackH - 3, w * std::abs (shownMod - n), 3));
        }
        g.setColour (hz::ink); g.fillRect (Rectangle<float> (w * n - 3, ty, 6, trackH));
    }
}

// ============================================================ Seg
Seg::Seg (ImpactProcessor& p, const String& id, StringArray n, std::vector<int> w, int hh, float sl, int gp)
    : names (std::move (n)), widths (std::move (w)), h (hh), slant (sl), gap (gp),
      att (*p.apvts.getParameter (id), [this] (float v) { index = roundToInt (v); repaint(); }), param (p.apvts.getParameter (id))
{
    int total = 0; for (auto x : widths) total += x + gap;
    setSize (total - gap, h);
    att.sendInitialUpdate();
}

void Seg::paint (Graphics& g)
{
    auto& F = hz::Fonts::get();
    float x = 0;
    for (int i = 0; i < names.size(); ++i)
    {
        const float w = (float) widths[(size_t) i];
        const bool on = i == index;
        Path p;
        if (slant > 0) { p.startNewSubPath (x + slant, 0); p.lineTo (x + w, 0); p.lineTo (x + w - slant, (float) h); p.lineTo (x, (float) h); p.closeSubPath(); }
        else p.addRectangle (x, 0, w, (float) h);
        g.setColour (on ? hz::acc : hz::off); g.fillPath (p);
        if (slant <= 0) { g.setColour (on ? hz::acc : hz::line); g.strokePath (p, PathStrokeType (1.f)); }
        spaced (g, names[i], F.label (slant > 0 ? 15.f : 12.5f, slant > 0 ? 0.16f : 0.12f), on ? hz::bg : hz::dim, { x, 0, w, (float) h }, Justification::centred);
        x += w + (float) gap;
    }
}

void Seg::mouseDown (const MouseEvent& e)
{
    float x = 0;
    for (int i = 0; i < names.size(); ++i)
    {
        const float w = (float) widths[(size_t) i];
        if (e.position.x >= x && e.position.x < x + w + gap)
        {
            if (i != index)
            {
                att.setValueAsCompleteGesture ((float) i);
                if (onUserChange) onUserChange (i);
            }
            return;
        }
        x += w + (float) gap;
    }
}

// ============================================================ Toggle
Toggle::Toggle (ImpactProcessor& p, const String& id, const String& t)
    : text (t), att (*p.apvts.getParameter (id), [this] (float v) { on = v > 0.5f; repaint(); })
{
    att.sendInitialUpdate();
    setSize (roundToInt (hz::Fonts::get().label (12.5f, 0.14f).getStringWidthFloat (text)) + 38, 26);
}

void Toggle::paint (Graphics& g)
{
    auto& F = hz::Fonts::get();
    g.setColour (hz::off); g.fillRect (getLocalBounds());
    g.setColour (on ? hz::acc : hz::line); g.drawRect (getLocalBounds(), 1);
    g.setColour (on ? hz::acc : hz::track); g.fillRect (10.f, 9.5f, 7.f, 7.f);
    spaced (g, text, F.label (12.5f, 0.14f), on ? hz::ink : hz::dim, { 24, 0, (float) getWidth() - 24, (float) getHeight() });
}

void Toggle::mouseDown (const MouseEvent&) { att.setValueAsCompleteGesture (on ? 0.f : 1.f); }

// ============================================================ Display (the main screen: WAVE)
static const Colour kClipRed (0xffff3b20);
static const Colour kKick (0xfffff700), kSnare (0xffff7a1a), kHats (0xff3fd0ff), kRim (0xffff3d6e), kGhost (0xffffc48a);

Colour Display::drumColour (int drum)
{
    switch (drum)
    {
        case kit::dSnare: return kSnare;
        case kit::dHats:  return kHats;
        case kit::dRim:   return kRim;
        case kit::dGhost: return kGhost;
        default:          return kKick;
    }
}

Display::Display (ImpactProcessor& p) : proc (p) { setOpaque (true); }

void Display::refresh()
{
    const int w = proc.engine.colWrite.load (std::memory_order_acquire);
    if (w != lastWrite) { lastWrite = w; repaint(); }
}

void Display::paint (Graphics& g)
{
    auto& F = hz::Fonts::get();
    const float W = (float) getWidth(), H = (float) getHeight();
    g.fillAll (hz::bg);
    g.setColour (hz::screen); g.fillPath (hz::chamfer ({ 0, 0, W, H }, 14));
    paintWave (g);
    // WAVE (here) / KIT MAP (opens the kit page)
    g.setColour (hz::acc); g.fillRect (12.f, 10.f, 52.f, 20.f);
    spaced (g, "WAVE", F.label (11.5f, 0.12f), hz::bg, { 12, 10, 52, 20 }, Justification::centred);
    g.setColour (Colours::white.withAlpha (0.25f)); g.drawRect (Rectangle<float> (66, 10, 74, 20), 1.f);
    spaced (g, String::fromUTF8 ("KIT MAP \xe2\x86\x97"), F.label (11.5f, 0.12f), hz::ink.withAlpha (0.8f), { 66, 10, 74, 20 }, Justification::centred);
}

void Display::mouseDown (const MouseEvent& e)
{
    if (Rectangle<float> (66, 10, 74, 20).contains (e.position)) proc.apvts.state.setProperty ("view", "map", nullptr);
}

void Display::paintWave (Graphics& g)
{
    auto& F = hz::Fonts::get();
    const float W = (float) getWidth(), H = (float) getHeight();
    const float mid = 187, full = 135;       // 0 dBFS = 135 px from the centre line
    hz::stripes (g, { 0, 36, W, 16 }, 12, 0.16f);
    hz::stripes (g, { 0, 322, W, 14 }, 12, 0.16f);
    {
        const float dash[] = { 6, 4 };
        g.setColour (hz::acc.withAlpha (0.45f));
        g.drawDashedLine ({ 0, 52, W, 52 }, dash, 2);
        g.drawDashedLine ({ 0, 322, W, 322 }, dash, 2);
    }
    spaced (g, "0 dBFS", F.monoF (10.f), hz::acc.withAlpha (0.6f), { W - 70, 54, 64, 12 }, Justification::centredRight);
    g.setColour (Colours::white.withAlpha (0.08f)); g.drawHorizontalLine ((int) mid, 0, W);
    g.drawHorizontalLine (336, 0, W);

    const auto& e = proc.engine;
    const int newest = e.colWrite.load (std::memory_order_acquire);
    const int ncol = (int) ((W - 8) / 3);
    auto hgt = [&] (float pk) { return jmin (full + 12.f, full * std::pow (jmax (0.f, pk), 0.75f)); };
    struct Tag { float x; int k; };
    std::vector<Tag> tags;
    for (int i = 0; i < ncol; ++i)
    {
        const int idx = newest - ncol + i;
        if (idx < 0) continue;
        const auto c = e.cols[(size_t) (idx % imp::Engine::kCols)];
        const float x = 4.f + 3.f * (float) i;
        const float hi = hgt (c.in), ho = jmax (hi, hgt (c.out));
        g.setColour (hz::acc); g.fillRect (x, mid - ho, 2.f, 2 * ho + 1);
        g.setColour (hz::wave); g.fillRect (x, mid - hi, 2.f, 2 * hi + 1);
        if (c.clip > 0.05f)
        {
            // the clipper cut this one: a red cap on the bar, and a red tick in the danger band (taller = harder)
            const float cap = jlimit (3.f, 14.f, 3.f + c.clip * 3.f);
            g.setColour (kClipRed);
            g.fillRect (x, mid - ho, 2.f, cap); g.fillRect (x, mid + ho + 1 - cap, 2.f, cap);
            const float t = jlimit (4.f, 16.f, 4.f + c.clip * 4.f);
            g.fillRect (x, 52.f - t, 2.f, t); g.fillRect (x, 322.f, 2.f, jmin (t, 14.f));
        }
        if (c.hit) tags.push_back ({ x, c.hit });
    }
    std::vector<Tag> shown;                 // close tags: keep one, kick before snare before hats
    for (auto& t : tags)
    {
        auto pri = [] (int h) { static const int p[] = { 9, 0, 1, 2, 0, 1, 1 }; return p[jlimit (0, 6, h)]; };
        if (! shown.empty() && t.x - shown.back().x < 20) { if (pri (t.k) < pri (shown.back().k)) shown.back().k = t.k; continue; }
        shown.push_back (t);
    }
    const int mode = currentMode();
    for (auto& t : shown)
    {
        const char* l[] = { "", "K", "S", "H", "T", "R", "g" };
        const int drum[] = { 0, kit::dKick, kit::dSnare, kit::dHats, kit::dToms, kit::dRim, kit::dGhost };
        const Colour col = drumColour (drum[jlimit (0, 6, t.k)]);
        Rectangle<float> r (jlimit (2.f, W - 20, t.x - 8), 344, 18, 18);
        g.setColour (col); g.fillRect (r);
        spaced (g, l[jlimit (0, 6, t.k)], F.monoF (12.f), hz::bg, r, Justification::centred);
    }

    // legend + badge
    g.setColour (hz::wave); g.fillRect (152.f, 15.f, 10.f, 10.f);
    spaced (g, "IN", F.label (11.5f, 0.12f), Colour (0xff6d6f75), { 166, 10, 30, 20 });
    g.setColour (hz::acc); g.fillRect (190.f, 15.f, 10.f, 10.f);
    spaced (g, "HAZMAT", F.label (11.5f, 0.12f), hz::acc, { 204, 10, 70, 20 });
    const int lat = proc.getLatencySamples();
    const String badge = lat > 0 ? "OS " + String (lat) + " SMP" : String ("0 LATENCY");
    const auto bf = F.label (11.5f, 0.14f);
    const float bw = bf.getStringWidthFloat (badge) + 18;
    g.setColour (hz::acc); g.fillRect (W - 12 - bw, 10.f, bw, 20.f);
    spaced (g, badge, bf, hz::bg, { W - 12 - bw, 10, bw, 20 }, Justification::centred);

    auto rd = [&] (const String& t, const String& v, float x, Justification j)
    {
        const auto f1 = F.monoF (12.f);
        const String all = t + " " + v;
        const float tw = f1.getStringWidthFloat (t + " "), aw = f1.getStringWidthFloat (all);
        float x0 = j == Justification::centredLeft ? x : j == Justification::centred ? x - aw / 2 : x - aw;
        spaced (g, t, f1, Colour (0xff6d6f75), { x0, H - 27, tw + 2, 16 });
        spaced (g, v, f1, hz::ink, { x0 + tw, H - 27, aw - tw + 4, 16 });
    };
    auto db = [] (float v) { return (v >= 0 ? "+" : "") + String (v, 1) + " dB"; };
    rd ("FAT", db (e.readout.peakGainDb.load()), 16, Justification::centredLeft);
    rd ("CREST", db (e.readout.crestDb.load()), W * 0.37f, Justification::centred);
    {
        const float cl = e.readout.clipDb.load();
        const auto f1 = F.monoF (12.f);
        const String v = cl > 0.05f ? "-" + String (cl, 1) + " dB" : String ("0.0 dB");
        const float tw = f1.getStringWidthFloat ("CLIP "), aw = f1.getStringWidthFloat ("CLIP " + v), x0 = W * 0.64f - aw / 2;
        spaced (g, "CLIP", f1, cl > 0.05f ? kClipRed : Colour (0xff6d6f75), { x0, H - 27, tw + 2, 16 });
        spaced (g, v, f1, cl > 0.05f ? kClipRed : hz::ink, { x0 + tw, H - 27, aw - tw + 4, 16 });
    }
    if (mode == 0) rd ("TOP", db (e.readout.topDb.load()), W - 16, Justification::centredRight);
    else rd ("BODY", String (roundToInt (proc.apvts.getRawParameterValue ("bodyHz")->load())) + " Hz", W - 16, Justification::centredRight);
}


static String hzText (float f) { return f >= 1000.f ? String (f / 1000.f, 1).replace (".0", "") + "k" : String (roundToInt (f)); }
static String hzLong (float f) { return f >= 1000.f ? String (f / 1000.f, 2) + " kHz" : String (roundToInt (f)) + " Hz"; }

// ============================================================ the KIT page
static const char* kSnareIds[] = { "ghostDb", "ghostPunch", "ghostThr", "rimSense" };
static const char* kSnareNames[] = { "GHOSTS", "PUNCH", "BELOW", "RIM SENSE" };      // GHOST PUNCH, GHOST BELOW: the panel says GHOSTS

KitPage::KitPage (ImpactProcessor& p) : proc (p)
{
    setOpaque (true);
    freq = std::make_unique<ValueKnob> ("FREQ", 50.f, [] (double v) { return hzText ((float) v); });
    width = std::make_unique<ValueKnob> ("WIDTH", 50.f, [] (double v) { return v < 0.95 ? "NARROW" : v > 1.05 ? "WIDE" : "NORMAL"; });
    freq->onValueChange = [this] { if (selected >= 0 && ! syncing) proc.setPartHz (selected, (float) freq->getValue()); repaint(); };
    width->onValueChange = [this] { if (selected >= 0 && ! syncing) proc.setPartWidth (selected, (float) width->getValue()); repaint(); };
    width->setRange (0.4, 2.5); width->setSkewFactorFromMidPoint (1.0); width->setDoubleClickReturnValue (true, 1.0);
    freq->setTooltip ("Where this part sits (sideways on the curves or the lanes does the same)");
    width->setTooltip ("How wide this part's band is");
    addChildComponent (*freq); addChildComponent (*width);
    freq->placeAt (1049, 452); width->placeAt (1122, 452);
    for (auto* k : { freq.get(), width.get() }) k->setBounds (k->getBounds().withSizeKeepingCentre (76, k->getHeight()));

    for (int i = 1; i < 4; ++i)
    {
        auto* k = snareKnobs.add (new Knob (proc, kSnareIds[i], kSnareNames[i], 44, false));
        k->placeAt (966 + (i - 1) * 83, 604);
        k->arcColour = i < 3 ? kGhost : kRim;
        k->onMacroMenu = [this] (const String& id, Component& c) { if (onMacroMenu) onMacroMenu (id, c); };
        addChildComponent (k);
    }
    snareKnobs[0]->setTooltip ("GHOST PUNCH: how much PUNCH the ghost notes get (0 % = none)");
    snareKnobs[1]->setTooltip ("GHOST BELOW: how far under the accents a hit has to be to count as a ghost");
    snareKnobs[2]->setTooltip ("RIM SENSE: how easily a hit counts as a rimshot / cross-stick");
    const char* fid[] = { "bodyHz", "clickHz", "tail" };
    for (int i = 0; i < 3; ++i)
    {
        auto* k = focusKnobs.add (new Knob (proc, fid[i], i == 0 ? "BODY HZ" : i == 1 ? "CLICK" : "TAIL", 44, i == 2));
        k->placeAt (966 + i * 83, 604);
        k->onMacroMenu = [this] (const String& id, Component& c) { if (onMacroMenu) onMacroMenu (id, c); };
        addChildComponent (k);
    }
    for (auto* k : snareKnobs) k->setBounds (k->getBounds().withSizeKeepingCentre (82, k->getHeight()));
    for (auto* k : focusKnobs) k->setBounds (k->getBounds().withSizeKeepingCentre (80, k->getHeight()));
}

int KitPage::currentMode() const { return roundToInt (proc.apvts.getRawParameterValue ("mode")->load()); }

float KitPage::partDb (int part) const
{
    auto* p = proc.apvts.getParameter (String ("pg_") + kit::parts()[part].id);
    return p != nullptr ? p->convertFrom0to1 (p->getValue()) : 0.f;
}

std::vector<float> KitPage::spectrum (int mode, int drum) const
{
    std::vector<float> v;
    auto t = proc.apvts.state.getChildWithName ("KITMAP");
    if (! t.isValid()) return v;
    const auto str = t.getProperty ("spec_" + String (mode) + "_" + String (drum)).toString();
    if (str.isEmpty()) return v;
    StringArray a; a.addTokens (str, ",", {});
    if (a.size() != kit::kSpecPoints) return v;
    for (auto& x : a) v.push_back (x.getFloatValue());
    return v;
}

float KitPage::fx (float f) const { return X0 + (X1 - X0) * std::log (jlimit (20.f, 20000.f, f) / 20.f) / std::log (1000.f); }
float KitPage::yOf (float d) const { return jmin (Y1, Y0 + 8 + (-d) / 60.f * (Y1 - Y0 - 8)); }

KitPage::Lanes KitPage::lanes (int mode)
{
    if (mode == 0) return { 410.f, 42.f, 6.f };
    if (mode == 2) return { 410.f, 70.f, 12.f };
    return { 430.f, 110.f, 0.f };
}

Rectangle<float> KitPage::blockRect (int part) const
{
    const int mode = currentMode();
    const auto L = lanes (mode);
    const auto& P = kit::parts()[part];
    const float hz = proc.partHz (part), bw = 1.2f / P.q * proc.partWidth (part);
    float x0 = fx (hz * std::pow (2.f, -bw / 2)), x1 = fx (hz * std::pow (2.f, bw / 2));
    if (x1 - x0 < 84) { const float c = (x0 + x1) / 2; x0 = c - 42; x1 = c + 42; }
    x0 = jmax (X0, x0); x1 = jmin (X1, x1);
    const float y = L.y + (float) kit::rowOfDrum (mode, P.drum) * (L.rowH + L.gap) + 3;
    return { x0, y, x1 - x0, L.rowH - 6 };
}

int KitPage::blockAt (Point<float> p) const
{
    const int mode = currentMode();
    for (int k = kit::firstOf (mode); k < kit::firstOf (mode) + kit::countOf (mode); ++k)
        if (blockRect (k).contains (p)) return k;
    return -1;
}

int KitPage::markerAt (Point<float> p) const
{
    int best = -1; float bd = 14.f;
    for (auto& m : markers) { const float d = m.pos.getDistanceFrom (p); if (d < bd) { bd = d; best = m.part; } }
    return best;
}

void KitPage::select (int part)
{
    if (part == selected) return;
    selected = part;
    levelKnob.reset();
    if (part >= 0)
    {
        const auto& P = kit::parts()[part];
        levelKnob = std::make_unique<Knob> (proc, String ("pg_") + P.id, "LEVEL", 50, true);
        levelKnob->placeAt (976, 452);
        levelKnob->setBounds (levelKnob->getBounds().withSizeKeepingCentre (76, levelKnob->getHeight()));
        levelKnob->arcColour = Display::drumColour (P.drum);
        levelKnob->onMacroMenu = [this] (const String& id, Component& c) { if (onMacroMenu) onMacroMenu (id, c); };
        levelKnob->setTooltip ("This part's level, only while its drum hits. Right-click: add to a macro");
        addAndMakeVisible (*levelKnob);
        syncing = true;
        freq->setRange (P.lo, P.hi); freq->setSkewFactorFromMidPoint (std::sqrt (P.lo * P.hi));
        freq->setDoubleClickReturnValue (true, P.defHz);
        freq->setValue (proc.partHz (part), dontSendNotification);
        width->setValue (proc.partWidth (part), dontSendNotification);
        syncing = false;
        freq->arcColour = width->arcColour = Display::drumColour (P.drum);
        if (proc.listenPart.load() >= 0) proc.listenPart = part;
    }
    else proc.listenPart = -1;
    freq->setVisible (part >= 0); width->setVisible (part >= 0);
    repaint();
}

void KitPage::refresh()
{
    const int mode = currentMode();
    if (mode != lastMode)
    {
        lastMode = mode;
        if (selected >= 0 && (selected < kit::firstOf (mode) || selected >= kit::firstOf (mode) + kit::countOf (mode))) select (-1);
        const bool snare = mode == 0 || mode == 2;
        for (auto* k : snareKnobs) k->setVisible (snare);
        for (auto* k : focusKnobs) k->setVisible (! snare);
        static const char* clickName[] = { "CLICK", "CLICK", "CRACK", "SIZZLE", "STICK" };
        focusKnobs[1]->setLabel (clickName[jlimit (0, 4, mode)]);
        repaint();
    }
    if (selected >= 0 && ! freq->isMouseButtonDown() && ! width->isMouseButtonDown())
    {
        syncing = true;
        freq->setValue (proc.partHz (selected), dontSendNotification);
        width->setValue (proc.partWidth (selected), dontSendNotification);
        syncing = false;
    }
    if (levelKnob) levelKnob->updateMod();
    for (auto* k : snareKnobs) k->updateMod();
    for (auto* k : focusKnobs) k->updateMod();
    if (++tick % 3 == 0 || proc.isScanning()) repaint();
}

void KitPage::visibilityChanged()
{
    if (! isVisible()) proc.listenPart = -1;
}

void KitPage::paint (Graphics& g)
{
    auto& F = hz::Fonts::get();
    const float W = (float) getWidth(), H = (float) getHeight();
    const int mode = currentMode(), rows = kit::numRows (mode), f0 = kit::firstOf (mode), np = kit::countOf (mode);
    g.fillAll (hz::bg);
    hz::stripes (g, { 0, H - 10, W, 10 }, 20);

    // panels
    auto panel = [&] (Rectangle<float> r)
    {
        g.setColour (hz::line); g.fillPath (hz::chamfer (r, 16));
        g.setColour (hz::panel); g.fillPath (hz::chamfer (r.reduced (1), 15.5f));
    };
    panel ({ 916, 4, 266, 116 }); panel ({ 916, 132, 266, 200 }); panel ({ 916, 344, 266, 186 }); panel ({ 916, 542, 266, 122 });
    panel ({ 18, 396, 882, 268 });
    g.setColour (hz::line); g.fillPath (hz::chamfer ({ 18, 4, 882, 380 }, 16));
    g.setColour (hz::screen); g.fillPath (hz::chamfer ({ 19, 5, 880, 378 }, 15.5f));
    hz::stripes (g, { 1100, 8, 64, 8 }, 12, 0.9f);
    hz::bolt (g, 922, 102, 0.6f); hz::bolt (g, 922, 314, 1.2f); hz::bolt (g, 922, 512, 2.f); hz::bolt (g, 922, 646, 2.f); hz::bolt (g, 24, 646, 0.3f);
    auto head = [&] (float x, float y, const String& t, const String& sub)
    {
        Path p; p.addQuadrilateral (x + 2, y + 6, x + 12, y + 6, x + 10, y + 16, x, y + 16);
        g.setColour (hz::acc); g.fillPath (p);
        const auto f = F.label (14.f, 0.32f);
        spaced (g, t, f, hz::ink, { x + 18, y, 300, 22 });
        if (sub.isNotEmpty()) spaced (g, sub, F.semiF (12.f, 0.12f), hz::dim, { x + 26 + f.getStringWidthFloat (t), y + 1, 200, 22 });
    };

    // ---- tabs + legend
    {
        const Rectangle<float> t1 (34, 16, 60, 22), t2 (96, 16, 78, 22);
        g.setColour (Colours::white.withAlpha (0.25f)); g.drawRect (t1, 1.f);
        spaced (g, String::fromUTF8 ("\xe2\x86\x90 MAIN"), F.label (12.f, 0.12f), hz::ink.withAlpha (0.85f), t1, Justification::centred);
        g.setColour (hz::acc); g.fillRect (t2);
        spaced (g, "KIT MAP", F.label (12.f, 0.12f), hz::bg, t2, Justification::centred);
        float x = 196;
        for (int r = 0; r < rows; ++r)
        {
            const int d = kit::rowDrum (mode, r);
            const auto lf = F.label (11.f, 0.1f);
            const float w = lf.getStringWidthFloat (kit::drumName (d)) + 26;
            g.setColour (Display::drumColour (d)); g.fillRect (x, 22.f, 10.f, 10.f);
            spaced (g, kit::drumName (d), lf, Display::drumColour (d), { x + 15, 16, w, 22 });
            x += w + 8;
        }
        static const char* modeName[] = { "DRUM BUS", "KICK", "SNARE", "HATS", "TOMS" };
        spaced (g, String ("MODE ") + modeName[mode], F.label (12.f, 0.2f), hz::dim, { 600, 16, 284, 22 }, Justification::centredRight);
    }

    // ---- the plot
    g.setColour (Colours::white.withAlpha (0.07f));
    for (float f : { 30.f, 50.f, 100.f, 200.f, 500.f, 1000.f, 2000.f, 5000.f, 10000.f }) g.drawVerticalLine (roundToInt (fx (f)), Y0, Y1);
    for (float d : { 0.f, -12.f, -24.f, -36.f, -48.f })
    {
        g.drawHorizontalLine (roundToInt (yOf (d)), X0, X1);
        spaced (g, d == 0 ? "0" : String (roundToInt (d)), F.monoF (11.f), Colour (0xff6d6f75), { 40, yOf (d) - 7, 64, 14 }, Justification::centredRight);
    }
    const std::pair<float, const char*> fl[] = { { 30.f, "30" }, { 50.f, "50" }, { 100.f, "100" }, { 200.f, "200" }, { 500.f, "500" }, { 1000.f, "1k" }, { 2000.f, "2k" }, { 5000.f, "5k" }, { 10000.f, "10k" } };
    for (auto& [f, t] : fl) spaced (g, t, F.monoF (11.f), Colour (0xff6d6f75), { fx (f) - 24, Y1 + 8, 48, 14 }, Justification::centred);
    spaced (g, "Hz", F.monoF (11.f), Colour (0xff6d6f75), { X1 - 30, Y1 + 8, 30, 14 }, Justification::centredRight);

    if (selected >= f0 && selected < f0 + np)
    {
        const auto& P = kit::parts()[selected];
        const float hz = proc.partHz (selected), bw = 1.2f / P.q * proc.partWidth (selected);
        const float a = fx (hz * std::pow (2.f, -bw / 2)), b = fx (hz * std::pow (2.f, bw / 2));
        const Colour c = Display::drumColour (P.drum);
        g.setColour (c.withAlpha (0.08f)); g.fillRect (a, Y0, b - a, Y1 - Y0);
        const float dash[] = { 3, 3 };
        g.setColour (c.withAlpha (0.6f));
        g.drawDashedLine ({ a, Y0, a, Y1 }, dash, 2); g.drawDashedLine ({ b, Y0, b, Y1 }, dash, 2);
    }
    if (mode == 0)
        for (float f : { proc.xoLow(), proc.xoHigh() })
        {
            const float x = fx (f), dash[] = { 1, 3 };
            g.setColour (hz::ink.withAlpha (0.45f)); g.drawDashedLine ({ x, Y0, x, Y1 }, dash, 2);
            g.setColour (hz::screen); g.fillRect (x - 34, Y1 - 16, 68.f, 16.f);
            spaced (g, "SPLIT " + hzText (f), F.monoF (11.f), hz::ink.withAlpha (0.75f), { x - 34, Y1 - 16, 68, 16 }, Justification::centred);
        }

    std::vector<std::vector<float>> spec ((size_t) rows);
    float top = -1e9f;
    for (int r = 0; r < rows; ++r) { spec[(size_t) r] = spectrum (mode, kit::rowDrum (mode, r)); for (float v : spec[(size_t) r]) top = jmax (top, v); }
    const float offset = top > -1e8f ? -6.f - top : 0.f;
    auto response = [&] (int drum, float f)
    {
        std::complex<double> h (1.0, 0.0);
        for (int k = f0; k < f0 + np; ++k)
        {
            const auto& P = kit::parts()[k];
            if (P.drum != drum) continue;
            const double q = P.q / proc.partWidth (k), r = f / proc.partHz (k), gl = Decibels::decibelsToGain ((double) partDb (k)) - 1.0;
            const std::complex<double> b (0, r / q), den (1 - r * r, r / q);
            h *= 1.0 + gl * (b / den);
        }
        return (float) (20 * std::log10 (std::abs (h) + 1e-9));
    };
    markers.clear();
    bool any = false;
    struct Tag { float x, y; int drum; };
    std::vector<Tag> nameTags;
    for (int r = rows; --r >= 0;)
    {
        const int drum = kit::rowDrum (mode, r);
        const auto& sp = spec[(size_t) r];
        if (sp.empty()) continue;
        any = true;
        const Colour c = Display::drumColour (drum);
        Path before, after;
        for (int i = 0; i < kit::kSpecPoints; ++i)
        {
            const float f = kit::specHz (i), x = fx (f), d = sp[(size_t) i] + offset;
            const float yb = yOf (d), ya = yOf (d + response (drum, f));
            if (i == 0) { before.startNewSubPath (x, yb); after.startNewSubPath (x, ya); } else { before.lineTo (x, yb); after.lineTo (x, ya); }
        }
        Path fill (after); fill.lineTo (X1, Y1); fill.lineTo (X0, Y1); fill.closeSubPath();
        const bool focus = selected >= 0 && kit::parts()[selected].drum == drum;
        g.setColour (c.withAlpha (focus ? 0.14f : 0.07f)); g.fillPath (fill);
        g.setColour (c.withAlpha (0.35f)); g.strokePath (before, PathStrokeType (1.4f));
        const float sw = (drum == kit::dGhost || drum == kit::dRim ? 2.f : 2.6f) + (focus ? 0.8f : 0.f);
        if (drum == kit::dGhost)
        {
            Path dashed; const float d[] = { 6.f, 4.f };
            PathStrokeType (sw).createDashedStroke (dashed, after, d, 2);
            g.setColour (c); g.fillPath (dashed);
        }
        else { g.setColour (c); g.strokePath (after, PathStrokeType (sw, PathStrokeType::curved, PathStrokeType::rounded)); }
        auto valueAt = [&] (float f)
        {
            const float pos = std::log (f / 20.f) / std::log (1000.f) * (kit::kSpecPoints - 1);
            const int i = jlimit (0, kit::kSpecPoints - 2, (int) pos);
            const float t = jlimit (0.f, 1.f, pos - (float) i);
            return sp[(size_t) i] * (1 - t) + sp[(size_t) i + 1] * t + offset + response (drum, f);
        };
        for (int k = f0; k < f0 + np; ++k)
        {
            if (kit::parts()[k].drum != drum) continue;
            const float f = proc.partHz (k), x = fx (f), y = jmax (Y0 + 20, yOf (valueAt (f)) - 7);
            const float s = k == selected ? 7.f : 5.f;
            Path d; d.addQuadrilateral (x, y + s, x - s, y, x, y - s, x + s, y);
            g.setColour (c); g.fillPath (d);
            if (k == selected) { g.setColour (hz::ink); g.strokePath (d, PathStrokeType (1.5f)); }
            spaced (g, String (kit::parts()[k].label) + " " + hzText (f), F.monoF (10.5f), c, { x - 50, y - 22, 100, 12 }, Justification::centred);
            markers.push_back ({ { x, y }, k });
        }
        if (rows > 1)
        {
            int best = 0;
            for (int i = 1; i < kit::kSpecPoints; ++i) if (sp[(size_t) i] > sp[(size_t) best]) best = i;
            const float af = drum == kit::dHats ? jmax (kit::specHz (best), 9000.f) : kit::specHz (best);
            nameTags.push_back ({ fx (af), yOf (valueAt (af)), drum });
        }
    }
    std::vector<Rectangle<float>> placed;
    for (auto& m : markers) placed.push_back (Rectangle<float> (m.pos.x - 50, m.pos.y - 22, 100, 12));
    for (auto& t : nameTags)
    {
        const Colour c = Display::drumColour (t.drum);
        const String n = kit::drumName (t.drum);
        const auto f1 = F.label (12.f, 0.12f);
        const float w = f1.getStringWidthFloat (n) + 16, h = 18;
        const Rectangle<float> cands[] = { { t.x - w / 2, t.y - 52, w, h }, { t.x + 26, t.y - 24, w, h }, { t.x - 26 - w, t.y - 24, w, h },
                                           { t.x + 26, t.y + 6, w, h }, { t.x - w / 2, t.y + 26, w, h }, { t.x + 26, t.y - 52, w, h }, { t.x - 26 - w, t.y + 6, w, h } };
        Rectangle<float> r = cands[0];
        bool found = false;
        for (int ci = 0; ci < 7 && ! found; ++ci)
        {
            auto c2 = cands[ci];
            if (c2.getY() < Y0 + 2 || c2.getX() < X0 || c2.getRight() > X1 || c2.getBottom() > Y1) continue;
            bool clash = false;
            for (auto& q : placed) if (q.expanded (3).intersects (c2)) clash = true;
            if (! clash) { r = c2; found = true; if (ci == 0) { g.setColour (c); g.drawVerticalLine (roundToInt (t.x), r.getBottom(), t.y - 26); } }
        }
        if (! found) r = cands[0].withY (jmax (Y0 + 2, cands[0].getY())).withX (jlimit (X0, X1 - w, cands[0].getX()));
        placed.push_back (r);
        g.setColour (c); g.fillRect (r);
        spaced (g, n, f1, hz::bg, r, Justification::centred);
    }
    if (! any)
    {
        spaced (g, proc.isScanning() ? "LISTENING..." : "PRESS SCAN AND PLAY THE DRUMS", F.label (18.f, 0.24f), hz::dim, { X0, Y0 + 90, X1 - X0, 30 }, Justification::centred);
        spaced (g, "THE PARTS BELOW WORK WITHOUT A SCAN TOO", F.label (12.f, 0.2f), hz::dim.withAlpha (0.7f), { X0, Y0 + 124, X1 - X0, 20 }, Justification::centred);
    }

    // ---- lanes
    const auto L = lanes (mode);
    for (int r = 0; r < rows; ++r)
    {
        const float y = L.y + (float) r * (L.rowH + L.gap);
        const int d = kit::rowDrum (mode, r);
        const Colour c = Display::drumColour (d);
        g.setColour (Colours::white.withAlpha (0.035f)); g.fillRect (X0, y, X1 - X0, L.rowH);
        g.setColour (c); g.fillRect (30.f, y, 74.f, L.rowH);
        g.setColour (c.withAlpha (0.5f)); g.fillRect (104.f, y, 6.f, L.rowH);
        {
            auto* lp = proc.apvts.getParameter (levelId (d));
            const float ldb = lp != nullptr ? lp->convertFrom0to1 (lp->getValue()) : 0.f;
            spaced (g, kit::drumName (d), F.label (L.rowH < 50 ? 12.f : 14.f, 0.1f), hz::bg, { 30, y + L.rowH * 0.5f - (L.rowH < 50 ? 14.f : 18.f), 74, 16 }, Justification::centred);
            spaced (g, (ldb > 0.04f ? "+" : "") + String (ldb, 1) + " dB", F.monoF (L.rowH < 50 ? 10.f : 11.5f), hz::bg.withAlpha (0.8f), { 30, y + L.rowH * 0.5f + 1, 74, 14 }, Justification::centred);
        }
    }
    for (int k = f0; k < f0 + np; ++k)
    {
        const auto& P = kit::parts()[k];
        const auto r = blockRect (k);
        const Colour c = Display::drumColour (P.drum);
        const float db = partDb (k), a = jmin (1.f, std::abs (db) / 6.f);
        const bool sel = k == selected;
        if (db > 0.01f) { g.setColour (c.withAlpha (0.14f + 0.4f * a)); g.fillRect (r); }
        else if (db < -0.01f)
        {
            Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (r.toNearestIntEdges());
            g.setColour (c.withAlpha (0.18f + 0.3f * a));
            for (float x = r.getX() - r.getHeight(); x < r.getRight(); x += 9)
            {
                Path p; p.startNewSubPath (x, r.getBottom()); p.lineTo (x + 3.5f, r.getBottom()); p.lineTo (x + 3.5f + r.getHeight(), r.getY()); p.lineTo (x + r.getHeight(), r.getY()); p.closeSubPath();
                g.fillPath (p);
            }
        }
        if (sel) { g.setColour (c.withAlpha (0.12f)); g.fillRect (r); }
        g.setColour (c.withAlpha (sel ? 1.f : 0.55f)); g.drawRect (r, sel ? 3.f : 1.f);
        const float mh = (r.getHeight() - 8) * a;
        g.setColour (c); g.fillRect (r.getX() + 4, db >= 0 ? r.getBottom() - 4 - mh : r.getY() + 4, 4.f, mh);
        const String val = (db > 0.04f ? "+" : "") + String (db, 1) + " dB";
        const float cy = r.getCentreY();
        if (L.rowH < 50)
        {
            spaced (g, P.label, F.label (12.f, 0.08f), hz::ink, { r.getX() + 10, r.getY(), r.getWidth() - 12, r.getHeight() * 0.55f }, Justification::centredLeft);
            spaced (g, val, F.monoF (12.f), db > 0.04f ? c : hz::ink, { r.getX() + 10, r.getY(), r.getWidth() - 14, r.getHeight() * 0.55f }, Justification::centredRight);
            spaced (g, hzText (proc.partHz (k)), F.monoF (10.5f), hz::dim, { r.getX() + 10, r.getY() + r.getHeight() * 0.5f, r.getWidth() - 12, r.getHeight() * 0.45f }, Justification::centredLeft);
        }
        else
        {
            spaced (g, P.label, F.label (14.f, 0.12f), hz::ink, { r.getX() + 8, cy - 26, r.getWidth() - 8, 18 }, Justification::centred);
            spaced (g, val, F.monoF (14.f), db > 0.04f ? c : hz::ink, { r.getX() + 8, cy - 8, r.getWidth() - 8, 18 }, Justification::centred);
            spaced (g, hzLong (proc.partHz (k)), F.monoF (11.f), hz::dim, { r.getX() + 8, cy + 10, r.getWidth() - 8, 16 }, Justification::centred);
        }
    }
    {
        const String hint = String::fromUTF8 ("DRAG A PART: \xe2\x87\x95 LEVEL  \xe2\x87\x94 MOVE  \xc2\xb7  DOUBLE-CLICK: 0 dB  \xc2\xb7  RIGHT-CLICK: MACRO  \xc2\xb7  EACH PART ONLY MOVES WHILE ITS DRUM HITS");
        spaced (g, hint, F.semiF (11.5f, 0.1f), hz::dim, { 30, 646, 860, 14 }, Justification::centred);
    }

    // ---- SCAN panel
    head (936, 12, "SCAN", "");
    {
        const Rectangle<float> b (936, 40, 226, 32);
        const bool sc = proc.isScanning();
        const bool blink = sc && (Time::getMillisecondCounter() / 300) % 2 == 0;
        g.setColour (hz::acc); g.fillRect (b);
        g.setColour (blink ? Colour (0xffff3b20) : hz::bg); g.fillEllipse (b.getX() + 66, b.getCentreY() - 5, 10, 10);
        spaced (g, sc ? "STOP" : "SCAN", F.label (16.f, 0.24f), hz::bg, b.withTrimmedLeft (20), Justification::centred);
        auto t = proc.apvts.state.getChildWithName ("KITMAP");
        const int hits = t.isValid() ? (int) t.getProperty ("hits_" + String (mode), 0) : 0;
        const String dot = String::fromUTF8 (" \xc2\xb7 ");
        const String st = sc ? "LISTENING" + dot + String (proc.scanHits()) + " HITS" : hits > 0 ? String (hits) + " HITS" + dot + "LOCKED" : String ("NOT SCANNED YET");
        spaced (g, st, F.monoF (11.5f), sc ? hz::acc : hz::ink, { 936, 76, 226, 14 });
        float x = 936;
        for (int r = 0; r < rows; ++r)
        {
            const int d = kit::rowDrum (mode, r);
            const int n = t.isValid() ? (int) t.getProperty ("hits_" + String (mode) + "_" + String (d), 0) : 0;
            const String s2 = String (kit::drumName (d)).substring (0, 1) + " " + String (n);
            const float w = F.monoF (11.f).getStringWidthFloat (s2) + 12;
            g.setColour (Display::drumColour (d)); g.fillRect (x, 96.f, w, 16.f);
            spaced (g, s2, F.monoF (11.f), hz::bg, { x, 96, w, 16 }, Justification::centred);
            x += w + 4;
        }
    }

    // ---- DRUMS: each drum's LEVEL, ATTACK and SUSTAIN while it hits
    head (936, 140, "DRUMS", "WHILE EACH DRUM HITS");
    {
        const char* rowName[] = { "LVL", "ATK", "SUS" };
        for (int k = 0; k < 3; ++k)
            spaced (g, rowName[k], F.label (10.5f, 0.1f), hz::dim, { 936, cellRect (0, k).getY() + 12, 28, 16 });
        for (int r = 0; r < rows; ++r)
        {
            const int d = kit::rowDrum (mode, r);
            const Colour col = Display::drumColour (d);
            for (int k = 0; k < 3; ++k)
            {
                auto* prm = proc.apvts.getParameter (drumParam (d, k));
                if (prm == nullptr) continue;
                const auto c = cellRect (r, k);
                const float db = prm->convertFrom0to1 (prm->getValue());
                spaced (g, (db > 0.04f ? "+" : "") + String (db, 1), F.monoF (10.5f), std::abs (db) > 0.04f ? col : hz::ink.withAlpha (0.7f), { c.getX() - 4, c.getY(), c.getWidth() + 8, 12 }, Justification::centred);
                const Rectangle<float> tr (c.getX(), c.getY() + 16, c.getWidth(), 8);
                g.setColour (hz::track); g.fillRect (tr);
                const float n = prm->getValue(), zx = tr.getCentreX(), vx = tr.getX() + tr.getWidth() * n;
                g.setColour (col); g.fillRect (jmin (zx, vx), tr.getY(), std::abs (vx - zx), tr.getHeight());
                g.setColour (Colours::white.withAlpha (0.3f)); g.fillRect (zx - 0.5f, tr.getY() - 2, 1.f, tr.getHeight() + 4);
                g.setColour (hz::ink); g.fillRect (vx - 2, tr.getY() - 2, 4.f, tr.getHeight() + 4);
            }
            const auto c = cellRect (r, 0);
            g.setColour (col); g.fillRect (c.getX(), 304.f, c.getWidth(), 18.f);
            spaced (g, kit::drumName (d), F.label (c.getWidth() < 44 ? 9.f : 11.f, 0.04f), hz::bg, { c.getX(), 304, c.getWidth(), 18 }, Justification::centred);
        }
    }

    // ---- PART panel
    head (936, 352, "PART", "");
    if (selected >= 0)
    {
        const auto& P = kit::parts()[selected];
        const Colour c = Display::drumColour (P.drum);
        const bool lis = proc.listenPart.load() == selected;
        const Rectangle<float> lb (1030, 352, 64, 20), rb (1098, 352, 64, 20);
        g.setColour (lis ? hz::acc : hz::off); g.fillRect (lb);
        g.setColour (lis ? hz::acc : hz::line); g.drawRect (lb, 1.f);
        spaced (g, "LISTEN", F.label (10.5f, 0.12f), lis ? hz::bg : hz::ink, lb, Justification::centred);
        g.setColour (hz::off); g.fillRect (rb);
        g.setColour (hz::line); g.drawRect (rb, 1.f);
        spaced (g, "RESET", F.label (10.5f, 0.12f), hz::ink, rb, Justification::centred);
        g.setColour (c); g.fillRect (936.f, 380.f, 226.f, 22.f);
        spaced (g, String (kit::drumName (P.drum)) + String::fromUTF8 (" \xc2\xb7 ") + P.label, F.label (12.5f, 0.2f), hz::bg, { 944, 380, 214, 22 });
    }
    else
    {
        spaced (g, "CLICK A PART IN THE LANES", F.label (12.f, 0.16f), hz::dim, { 936, 430, 226, 16 }, Justification::centred);
        spaced (g, "OR A MARKER ON THE CURVES", F.label (12.f, 0.16f), hz::dim, { 936, 448, 226, 16 }, Justification::centred);
    }

    // ---- SNARE HITS / FOCUS panel
    if (mode == 0 || mode == 2)
    {
        head (936, 552, "SNARE HITS", "");
        spaced (g, String::fromUTF8 ("\xe2\x80\x94 GHOSTS \xe2\x80\x94"), F.label (10.5f, 0.2f), kGhost, { 930, 574, 170, 12 }, Justification::centred);
        spaced (g, "RIMS", F.label (10.5f, 0.2f), kRim, { 1100, 574, 62, 12 }, Justification::centred);
    }
    else
    {
        static const char* nm[] = { "", "KICK FOCUS", "", "HATS FOCUS", "TOMS FOCUS" };
        head (936, 552, nm[mode], "");
    }
}

String KitPage::levelId (int drum)
{
    switch (drum)
    {
        case kit::dKick: return "lvlKick";
        case kit::dSnare: return "lvlSnare";
        case kit::dHats: return "lvlHats";
        case kit::dRim: return "lvlRim";
        case kit::dGhost: return "ghostDb";
        default: return "lvlToms";
    }
}

String KitPage::drumParam (int drum, int kind)
{
    if (kind == 0) return levelId (drum);
    static const char* n[] = { "Kick", "Snare", "Hats", "Rim", "Ghost", "Toms" };
    return String (kind == 1 ? "atk" : "sus") + n[jlimit (0, 5, drum)];
}

Rectangle<float> KitPage::cellRect (int row, int kind) const
{
    const int n = kit::numRows (currentMode());
    const float w = jmin (120.f, 192.f / (float) n);
    const float x0 = 968 + (192 - w * (float) n) / 2;
    return { x0 + w * (float) row + 3, 166.f + 44.f * (float) kind, w - 6, 28 };
}

void KitPage::mouseDown (const MouseEvent& e)
{
    const auto p = e.position;
    if (Rectangle<float> (34, 16, 60, 22).contains (p)) { proc.apvts.state.setProperty ("view", "wave", nullptr); return; }
    if (Rectangle<float> (936, 40, 226, 32).contains (p)) { if (proc.isScanning()) proc.stopScan(); else proc.startScan(); repaint(); return; }
    // DRUMS: the level / attack / sustain cells, and the lane names (drag: the drum's level)
    {
        const int mode = currentMode();
        String id;
        for (int r = 0; r < kit::numRows (mode); ++r)
        {
            const int d = kit::rowDrum (mode, r);
            const auto L = lanes (mode);
            if (Rectangle<float> (30, L.y + (float) r * (L.rowH + L.gap), 80, L.rowH).contains (p)) id = drumParam (d, 0);
            for (int k = 0; k < 3; ++k) if (cellRect (r, k).expanded (3, 4).contains (p)) id = drumParam (d, k);
        }
        if (id.isNotEmpty())
        {
            auto* prm = proc.apvts.getParameter (id);
            if (prm == nullptr) return;
            if (e.mods.isPopupMenu()) { if (onMacroMenu) onMacroMenu (id, *this); return; }
            dragParam = id; dragStartN = prm->getValue(); prm->beginChangeGesture();
            return;
        }
    }
    if (selected >= 0 && Rectangle<float> (1030, 352, 64, 20).contains (p))
    {
        proc.listenPart = proc.listenPart.load() == selected ? -1 : selected;
        repaint(); return;
    }
    if (selected >= 0 && Rectangle<float> (1098, 352, 64, 20).contains (p))
    {
        const auto& P = kit::parts()[selected];
        if (auto* prm = proc.apvts.getParameter (String ("pg_") + P.id)) prm->setValueNotifyingHost (prm->getDefaultValue());
        proc.setPartHz (selected, P.defHz); proc.setPartWidth (selected, 1.f);
        repaint(); return;
    }
    int k = blockAt (p);
    if (k < 0) k = markerAt (p);
    if (k < 0) { if (p.y > 396 || (p.x > X0 && p.y > Y0 && p.y < Y1)) select (-1); return; }
    select (k);
    if (e.mods.isPopupMenu()) { if (onMacroMenu) onMacroMenu (String ("pg_") + kit::parts()[k].id, *this); return; }
    dragPart = k; dragDb = partDb (k); dragHz = proc.partHz (k);
    if (auto* prm = proc.apvts.getParameter (String ("pg_") + kit::parts()[k].id)) prm->beginChangeGesture();
}

void KitPage::mouseDrag (const MouseEvent& e)
{
    const float fine = e.mods.isShiftDown() ? 0.25f : 1.f;
    if (dragParam.isNotEmpty())
    {
        if (auto* prm = proc.apvts.getParameter (dragParam))
            prm->setValueNotifyingHost (jlimit (0.f, 1.f, dragStartN + (float) (e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY()) / 120.f * fine));
        repaint(); return;
    }
    if (dragPart < 0) return;
    const float db = jlimit (-12.f, 6.f, dragDb - (float) e.getDistanceFromDragStartY() / 8.f * fine);
    if (auto* prm = proc.apvts.getParameter (String ("pg_") + kit::parts()[dragPart].id)) prm->setValueNotifyingHost (prm->convertTo0to1 (std::round (db * 10.f) / 10.f));
    const float pxPerOct = (X1 - X0) / std::log2 (1000.f);
    proc.setPartHz (dragPart, dragHz * std::pow (2.f, (float) e.getDistanceFromDragStartX() / pxPerOct * fine));
    repaint();
}

void KitPage::mouseUp (const MouseEvent&)
{
    if (dragParam.isNotEmpty())
        if (auto* prm = proc.apvts.getParameter (dragParam)) prm->endChangeGesture();
    dragParam = {};
    if (dragPart >= 0)
        if (auto* prm = proc.apvts.getParameter (String ("pg_") + kit::parts()[dragPart].id)) prm->endChangeGesture();
    dragPart = -1;
}

void KitPage::mouseDoubleClick (const MouseEvent& e)
{
    {
        const int mode = currentMode();
        for (int r = 0; r < kit::numRows (mode); ++r)
        {
            const int d = kit::rowDrum (mode, r);
            const auto L = lanes (mode);
            String id;
            if (Rectangle<float> (30, L.y + (float) r * (L.rowH + L.gap), 80, L.rowH).contains (e.position)) id = drumParam (d, 0);
            for (int k = 0; k < 3; ++k) if (cellRect (r, k).expanded (3, 4).contains (e.position)) id = drumParam (d, k);
            if (id.isNotEmpty())
            {
                if (auto* prm = proc.apvts.getParameter (id)) prm->setValueNotifyingHost (prm->getDefaultValue());
                repaint(); return;
            }
        }
    }
    int k = blockAt (e.position);
    if (k < 0) k = markerAt (e.position);
    if (k < 0) return;
    if (auto* prm = proc.apvts.getParameter (String ("pg_") + kit::parts()[k].id)) prm->setValueNotifyingHost (prm->getDefaultValue());
    repaint();
}

// ============================================================ MacroCard
MacroCard::MacroCard (ImpactProcessor& p, int i)
    : proc (p), index (i), tree (p.macroTree()), att (p.apvts, "macro" + String (i + 1), value)
{
    tree.addListener (this);
    name.setFont (hz::Fonts::get().stencilF (31.f, 0.04f));
    name.setColour (Label::textColourId, hz::ink);
    name.setColour (Label::textWhenEditingColourId, hz::ink);
    name.setColour (Label::backgroundWhenEditingColourId, hz::off);
    name.setColour (Label::outlineWhenEditingColourId, hz::acc);
    name.setColour (TextEditor::highlightColourId, hz::acc.withAlpha (0.4f));
    name.setColour (CaretComponent::caretColourId, hz::acc);
    name.setEditable (false, true, false);
    name.setBorderSize ({ 0, 0, 0, 0 });
    name.setTooltip ("Double-click to rename this macro");
    name.onTextChange = [this]
    {
        auto t = name.getText().trim().toUpperCase().substring (0, 9);
        if (t.isEmpty()) t = ImpactProcessor::defaultMacroName (index);
        tree.setProperty ("name" + String (index), t, nullptr);
    };
    addAndMakeVisible (name);
    value.setSliderStyle (Slider::LinearBar);
    value.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    value.setAlpha (0.f);                 // the card draws it; the slider just takes the mouse
    value.setVelocityBasedMode (false);
    value.setDoubleClickReturnValue (true, 0.0);
    value.onValueChange = [this] { repaint(); };
    value.setTooltip ("Macro " + String (index + 1) + ": automate this in your DAW. Right-click any control to add it here.");
    addAndMakeVisible (value);
    syncName();
}

MacroCard::~MacroCard() { tree.removeListener (this); }

void MacroCard::syncName() { name.setText (tree.getProperty ("name" + String (index), ImpactProcessor::defaultMacroName (index)).toString(), dontSendNotification); }

std::vector<ValueTree> MacroCard::slots()
{
    std::vector<ValueTree> v;
    for (auto s : tree) if ((int) s.getProperty ("m", -1) == index) v.push_back (s);
    return v;
}

void MacroCard::resized()
{
    name.setBounds (40, -2, getWidth() - 40, 34);
    value.setBounds (0, 76, getWidth(), 20);
}

void MacroCard::paint (Graphics& g)
{
    auto& F = hz::Fonts::get();
    const float w = (float) getWidth();
    // tag
    const String tag = "M" + String (index + 1);
    g.setColour (hz::acc); g.fillRect (0.f, 6.f, 30.f, 19.f);
    spaced (g, tag, F.monoF (12.f), hz::bg, { 0, 6, 30, 19 }, Justification::centred);
    // value
    const int v = roundToInt (value.getValue());
    const auto big = F.monoF (34.f);
    spaced (g, String (v), big, hz::acc, { 0, 36, 120, 38 });
    spaced (g, "%", F.monoF (16.f), hz::acc.withAlpha (0.7f), { big.getStringWidthFloat (String (v)) + 2, 50, 20, 20 });
    // fader
    const float ty = 78, th = 18, s = 7;
    Path track; track.startNewSubPath (s, ty); track.lineTo (w, ty); track.lineTo (w - s, ty + th); track.lineTo (0, ty + th); track.closeSubPath();
    g.setColour (hz::track); g.fillPath (track);
    {
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (track);
        hz::stripes (g, { w * 0.8f, ty, w * 0.2f, th }, 8, 0.35f);
        const float n = (float) v / 100.f;
        g.setColour (hz::acc); g.fillRect (0.f, ty, w * n, th);
        g.setColour (hz::ink); g.fillRect (w * n - 3, ty, 6.f, th);
    }
    // targets
    auto sl = slots();
    for (int r = 0; r < (int) sl.size() && r < macros::kMaxSlots; ++r)
    {
        auto b = rowBounds (r).toFloat();
        const String id = sl[(size_t) r].getProperty ("id").toString();
        const float d = (float) sl[(size_t) r].getProperty ("depth", 0.f);
        spaced (g, macros::labelOf (id), F.label (12.f, 0.1f), hz::dim, b.withWidth (w - 84));
        Rectangle<float> bar (w - 82, b.getCentreY() - 2, 44, 4);
        g.setColour (hz::track); g.fillRect (bar);
        g.setColour (hz::acc.withAlpha (0.8f)); g.fillRect (bar.withWidth (44 * std::abs (d)));
        const int dp = roundToInt (d * 100);
        spaced (g, (dp > 0 ? "+" : "") + String (dp), F.monoF (12.f), hz::ink, { w - 36, b.getY(), 36, b.getHeight() }, Justification::centredRight);
    }
    if (sl.empty())
        spaced (g, "RIGHT-CLICK A CONTROL TO ADD", F.label (11.f, 0.1f), hz::dim.withAlpha (0.7f), rowBounds (0).toFloat());
}

void MacroCard::mouseDown (const MouseEvent& e)
{
    auto sl = slots();
    for (int r = 0; r < (int) sl.size(); ++r)
        if (rowBounds (r).contains (e.getPosition()))
        {
            if (e.mods.isPopupMenu())
            {
                PopupMenu m;
                m.addSectionHeader (macros::labelOf (sl[(size_t) r].getProperty ("id").toString()));
                m.addItem (1, "Invert depth");
                m.addItem (2, "Remove from this macro");
                auto slot = sl[(size_t) r];
                auto t = tree;
                m.showMenuAsync (PopupMenu::Options().withTargetComponent (this), [slot, t] (int res) mutable
                {
                    if (res == 1) slot.setProperty ("depth", -(float) slot.getProperty ("depth", 0.f), nullptr);
                    if (res == 2) t.removeChild (slot, nullptr);
                });
                return;
            }
            dragSlot = sl[(size_t) r];
            dragStart = (float) dragSlot.getProperty ("depth", 0.f);
            return;
        }
}

void MacroCard::mouseDrag (const MouseEvent& e)
{
    if (! dragSlot.isValid()) return;
    const float d = jlimit (-1.f, 1.f, dragStart + (float) (e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY()) / 120.f);
    dragSlot.setProperty ("depth", std::round (d * 100.f) / 100.f, nullptr);
}

void MacroCard::mouseUp (const MouseEvent&) { dragSlot = {}; }

// ============================================================ presets
void PresetBar::paint (Graphics& g)
{
    auto& F = hz::Fonts::get();
    const float W = (float) getWidth(), H = (float) getHeight();
    g.setColour (hz::screen); g.fillPath (hz::chamfer ({ 0, 0, W, H }, 8));
    g.setColour (hz::line); g.strokePath (hz::chamfer ({ 0.5f, 0.5f, W - 1, H - 1 }, 8), PathStrokeType (1.f));
    spaced (g, String::fromUTF8 ("\xe2\x97\x80"), F.monoF (12.f), hz::ink.withAlpha (0.55f), { 8, 0, 18, H }, Justification::centred);
    spaced (g, String::fromUTF8 ("\xe2\x96\xb6"), F.monoF (12.f), hz::ink.withAlpha (0.55f), { W - 26, 0, 18, H }, Justification::centred);
    spaced (g, proc.presets->getCurrentName().toUpperCase(), F.monoF (13.f), hz::ink, { 30, 0, W - 60, H }, Justification::centredLeft);
}

void PresetBar::step (int delta)
{
    StringArray all = PresetManager::getFactoryNames();
    all.addArray (PresetManager::getUserNames());
    int i = all.indexOf (proc.presets->getCurrentName());
    i = (i < 0 ? 0 : i + delta + all.size()) % all.size();
    proc.presets->load (all[i]);
    repaint();
}

void PresetBar::mouseDown (const MouseEvent& e)
{
    if (e.x < 28) step (-1);
    else if (e.x > getWidth() - 28) step (1);
    else showMenu();
}

void PresetBar::showMenu()
{
    PopupMenu m;
    const auto cur = proc.presets->getCurrentName();
    int id = 1;
    StringArray all;
    m.addSectionHeader ("FACTORY");
    for (auto& n : PresetManager::getFactoryNames()) { m.addItem (id++, n, true, n == cur); all.add (n); }
    const auto user = PresetManager::getUserNames();
    if (! user.isEmpty())
    {
        m.addSectionHeader ("YOURS");
        for (auto& n : user) { m.addItem (id++, n, true, n == cur); all.add (n); }
    }
    m.addSeparator();
    m.addItem (1000, "Save preset...");
    m.addItem (1001, "Delete \"" + cur + "\"", ! PresetManager::isFactory (cur));
    Component::SafePointer<PresetBar> safe (this);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (this).withMinimumWidth (getWidth()), [safe, this, all] (int r)
    {
        if (safe == nullptr) return;   // the plugin window was closed while the menu was open
        if (r >= 1 && r <= all.size()) { proc.presets->load (all[r - 1]); repaint(); }
        if (r == 1000) saveDialog();
        if (r == 1001) { proc.presets->remove (proc.presets->getCurrentName()); repaint(); }
    });
}

void PresetBar::saveDialog()
{
    dialog = std::make_unique<AlertWindow> ("SAVE PRESET", "Name and an optional description", MessageBoxIconType::NoIcon, this);
    const auto cur = proc.presets->getCurrentName();
    dialog->addTextEditor ("name", PresetManager::isFactory (cur) ? String() : cur, "Name");
    dialog->addTextEditor ("description", {}, "Description");
    dialog->addButton ("SAVE", 1, KeyPress (KeyPress::returnKey));
    dialog->addButton ("CANCEL", 0, KeyPress (KeyPress::escapeKey));
    Component::SafePointer<PresetBar> safe (this);
    dialog->enterModalState (true, ModalCallbackFunction::create ([safe, this] (int r)
    {
        if (safe == nullptr) return;
        if (r == 1 && dialog != nullptr)
            proc.presets->save (dialog->getTextEditorContents ("name"), dialog->getTextEditorContents ("description"));
        dialog.reset();
        repaint();
    }), false);
}

// ============================================================ help
void HelpOverlay::paint (Graphics& g)
{
    auto& F = hz::Fonts::get();
    g.fillAll (Colours::black.withAlpha (0.9f));
    hz::stripes (g, { 0, 0, (float) getWidth(), 10 }, 20);
    hz::stripes (g, { 0, (float) getHeight() - 10, (float) getWidth(), 10 }, 20);
    struct B { int x, y; const char* head; const char* body; };
    const B blocks[] = {
        { 40, 40, "CORE", "PUNCH fattens the low end: the body and tail of the kick are held up and saturated (the snare's band gets a lighter share, the top none). CRISP brings out the top of the hits and adds fresh harmonics up high. AIR lifts the very top: quiet tails and dull hits get the most, bright peaks the least. "
                          "GLUE is a gentle bus compressor. BOOM adds a tuned low ring under the kick (HZ = its note, DECAY = how long). DARKNESS tilts the tone: right = darker, left = brighter." },
        { 40, 170, "BUS / DRUM MODES", "BUS: the kit is split in three; kick, snare and hats each get their own detector. BALANCE decides how much PUNCH and CRISP each one gets. "
                                       "KICK / SNARE / HATS / TOMS: one drum. BODY Hz is where the hit's weight sits, CLICK where its edge starts, TAIL makes the ring longer or shorter." },
        { 40, 320, "ZERO LATENCY", "Everything runs with no look-ahead, so the drums never move in time. Mixing dry and wet never combs." },
        { 620, 40, "PARALLEL", "COMP and DIST run beside the drums; COMP BLEND and DIST BLEND set how much of each is added on top. ORDER: SIDE BY SIDE (both fed from the drums), "
                               "COMP > DIST (the distortion gets the compressed drums) or DIST > COMP. "
                               "DIST: TAPE, TUBE, FUZZ, CRUSH. Its level follows itself, so DRIVE changes the colour, not the volume. 1x / 2x / 4x oversamples the distortion: less aliasing at high drive, "
                               "but it adds latency (everything else is delayed to match, and the host is told). HP / LP filter the parallel returns." },
        { 620, 190, "MACROS", "Four macros you can automate. Right-click any control to add it to a macro. On a macro, drag a row left/right to set how far it moves; "
                              "right-click a row to invert or remove it. Double-click a macro's name to rename it." },
        { 620, 340, "OUTPUT", "LEVEL MATCH keeps the loudness of the input, so you judge the shape, not the volume. CLIP catches peaks at -0.1 dBFS: SOFT is gentle, HARD is a hard ceiling, "
                              "PUNCH clips late and keeps the snap. Red caps on the screen's bars, the red light over OUT and CLIP under the screen show where and how much it clips. "
                              "DELTA plays only what HAZMAT changes." },
        { 620, 470, "KIT MAP", "KIT MAP (on the screen) opens the kit page; its MAIN tab comes back. Press SCAN and play the drums: HAZMAT finds each drum's parts (BODY, BOX, CLICK, RING, CRACK...). "
                               "Click a part to tune it in PART: LEVEL, FREQ, WIDTH, and LISTEN to hear only its band. "
                               "Drag a part up/down for its level, sideways to move it. A part only acts while its own drum hits. In BUS the scan also moves the band splits. "
                               "Snare hits are sorted into SNARE, RIM (rimshot / cross-stick) and GHOST: GHOSTS sets the ghost notes' level, GHOST PUNCH how much PUNCH they get, "
                               "GHOST BELOW how quiet a ghost is, RIM SENSE how easily a hit counts as a rim." },
        { 40, 470, "CONTROLS", "Drag up/down or left/right. Double-click: default. Shift-drag: fine. Drag the window's corner to resize; double-click the corner for 100 %." },
    };
    for (auto& b : blocks)
    {
        hz::warning (g, (float) b.x, (float) b.y, 18);
        spaced (g, b.head, F.label (16.f, 0.24f), hz::acc, { (float) b.x + 26, (float) b.y - 2, 500, 22 });
        g.setFont (F.semiF (15.f, 0.02f)); g.setColour (hz::ink);
        g.drawFittedText (b.body, b.x, b.y + 26, 540, 150, Justification::topLeft, 9, 1.f);
    }
    spaced (g, "CLICK ANYWHERE TO CLOSE", F.label (13.f, 0.24f), hz::dim, { 0, (float) getHeight() - 50, (float) getWidth(), 20 }, Justification::centred);
}

// ============================================================ the UI
ImpactUI::ImpactUI (ImpactProcessor& p) : proc (p), display (p), kitPage (p), presetBar (p)
{
    setSize (1200, 760);
    setOpaque (true);

    auto knob = [this] (const char* id, const char* label, float size, bool bip, int cx, int cy, const char* tip)
    {
        auto* k = knobs.add (new Knob (proc, id, label, size, bip));
        k->placeAt (cx, cy);
        k->setTooltip (tip);
        k->onMacroMenu = [this] (const String& i, Component& c) { macroMenu (i, c); };
        addAndMakeVisible (k);
    };
    knob ("punch", "PUNCH", 86, false, 79, 170, "PUNCH: a fatter low end. The kick's body and tail are held up and saturated; the highs stay clean");
    knob ("crisp", "CRISP", 86, false, 201, 170, "CRISP: the top of each hit, plus new harmonics up high");
    knob ("air", "AIR", 86, false, 323, 170, "AIR: a dynamic top-end lift. Quiet tails and dull hits get the most air, bright peaks the least");
    knob ("glue", "GLUE", 60, false, 62, 318, "GLUE: gentle bus compression that holds the kit together");
    knob ("boom", "BOOM", 60, false, 142, 318, "BOOM: a tuned low resonator that rings under the kick (tune it with HZ, length with DECAY)");
    knob ("boomHz", "HZ", 40, false, 206, 318, "BOOM HZ: the note BOOM rings at");
    knob ("boomDecay", "DECAY", 40, false, 258, 318, "BOOM DECAY: how long BOOM rings");
    knob ("boomKey", "KEY", 40, false, 206, 318, "BOOM KEY: the song's key note for BOOM (C1 to B2)");
    knob ("dark", "DARKNESS", 60, true, 330, 318, "DARKNESS: right = darker, left = brighter");
    {
        const int w[] = { 74, 74, 54, 56, 58, 90 };
        const int idx[] = { 3, 4, 5, 6, 7, 8 };       // glue, boom, hz, decay, key, dark
        for (int i = 0; i < 3; ++i) { auto* k = knobs[i]; k->setBounds (k->getBounds().withSizeKeepingCentre (118, k->getHeight())); }   // punch, crisp, air
        for (int i = 0; i < 6; ++i) { auto* k = knobs[idx[i]]; k->setBounds (k->getBounds().withSizeKeepingCentre (w[i], k->getHeight())); }
        knobs[7]->setVisible (false);
    }
    knob ("cThresh", "THRESH", 50, false, 866, 156, "Parallel comp threshold");
    knob ("cRatio", "RATIO", 50, false, 950, 156, "Parallel comp ratio");
    knob ("cAttack", "ATTACK", 50, false, 1034, 156, "Parallel comp attack");
    knob ("cRelease", "RELEASE", 50, false, 1118, 156, "Parallel comp release");
    knob ("drive", "DRIVE", 54, false, 866, 336, "DIST drive (its level follows itself)");
    knob ("tone", "TONE", 54, true, 950, 336, "DIST tone: left darker, right brighter");
    knob ("hp", "HP", 54, false, 1034, 336, "High-pass on the parallel return");
    knob ("lp", "LP", 54, false, 1118, 336, "Low-pass on the parallel return");
    knob ("mix", "MIX", 62, false, 876, 632, "Dry / wet");
    knob ("out", "OUTPUT", 62, true, 996, 632, "Output level (before the clipper)");

    auto fader = [this] (const char* id, bool bip, float th, Rectangle<int> r, const char* label, const char* tip)
    {
        auto* f = faders.add (new Fader (proc, id, bip, th));
        f->setBounds (r); f->setLabel (label); f->setTooltip (tip);
        f->onMacroMenu = [this] (const String& i, Component& c) { macroMenu (i, c); };
        addAndMakeVisible (f);
    };
    fader ("balKick", true, 10, { 38, 436, 100, 32 }, "KICK", "How much PUNCH (fat) the kick gets");
    fader ("balSnare", true, 10, { 150, 436, 100, 32 }, "SNARE", "How much PUNCH (fat) the snare gets");
    fader ("balHats", true, 10, { 262, 436, 104, 32 }, "HATS", "How much CRISP the hats get");
    fader ("bodyHz", false, 10, { 38, 436, 100, 32 }, "BODY HZ", "Where the weight of the hit sits. PUNCH fattens up to about 2.5 x this");
    fader ("clickHz", false, 10, { 150, 436, 100, 32 }, "CLICK", "Where the hit's edge starts (CRISP works from here up)");
    fader ("tail", true, 10, { 262, 436, 104, 32 }, "TAIL", "Longer (+) or shorter (-) ring after the hit");
    fader ("compBlend", false, 14, { 836, 422, 158, 36 }, "COMP BLEND", "How much of the parallel compressor is added on top");
    fader ("dirtBlend", false, 14, { 1006, 422, 158, 36 }, "DIST BLEND", "How much of the parallel distortion is added on top");

    mode = std::make_unique<Seg> (proc, "mode", StringArray { "BUS", "KICK", "SNARE", "HATS", "TOMS" }, std::vector<int> { 54, 54, 64, 54, 54 }, 38, 8.f, 4);
    mode->setTopLeftPosition (514, 18);
    mode->onUserChange = [this] (int m)
    {
        float b, c; ImpactProcessor::modeDefaults (m, b, c);
        for (auto [id, v] : { std::pair<const char*, float> { "bodyHz", b }, { "clickHz", c } })
            if (auto* prm = proc.apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (v));
    };
    mode->setTooltip ("BUS for the whole kit; KICK SNARE HATS TOMS for one drum");
    addAndMakeVisible (*mode);
    order = std::make_unique<Seg> (proc, "order", StringArray { "SIDE BY SIDE", String::fromUTF8 ("COMP \xe2\x80\xba DIST"), String::fromUTF8 ("DIST \xe2\x80\xba COMP") }, std::vector<int> { 92, 92, 92 }, 22);
    order->setTopLeftPosition (836, 226); addAndMakeVisible (*order);
    dirt = std::make_unique<Seg> (proc, "dirtType", StringArray { "TAPE", "TUBE", "FUZZ", "CRUSH" }, std::vector<int> { 42, 42, 42, 46 }, 24, 0.f, 2);
    dirt->setTopLeftPosition (1000, 266); addAndMakeVisible (*dirt);
    dirtOs = std::make_unique<Seg> (proc, "dirtOs", StringArray { String::fromUTF8 ("1\xc3\x97"), String::fromUTF8 ("2\xc3\x97"), String::fromUTF8 ("4\xc3\x97") }, std::vector<int> { 22, 22, 22 }, 24, 0.f, 2);
    dirtOs->setTopLeftPosition (926, 266); addAndMakeVisible (*dirtOs);
    dirtOs->setTooltip ("DIST oversampling: cleaner at high drive, but adds latency (2x about 1 ms, 4x about 1.3 ms). 1x = zero latency");
    clip = std::make_unique<Seg> (proc, "clip", StringArray { "SOFT", "HARD", "PUNCH" }, std::vector<int> { 56, 56, 56 }, 26);
    clip->setTopLeftPosition (894, 548); addAndMakeVisible (*clip);
    clip->setTooltip ("The clipper at -0.1 dBFS: SOFT gentle, HARD a hard ceiling, PUNCH clips late and keeps the snap");

    levelMatch = std::make_unique<Toggle> (proc, "levelMatch", "LEVEL MATCH");
    levelMatch->setTopLeftPosition (836, 702); addAndMakeVisible (*levelMatch);
    delta = std::make_unique<Toggle> (proc, "delta", "DELTA");
    delta->setTopLeftPosition (990, 702); addAndMakeVisible (*delta);

    display.setBounds (398, 90, 404, 388);
    kitPage.onMacroMenu = [this] (const String& i, Component& c) { macroMenu (i, c); };
    addAndMakeVisible (display);

    for (int m = 0; m < macros::kNumMacros; ++m)
    {
        auto* c = cards.add (new MacroCard (proc, m));
        c->setBounds (38 + m * 192, 510, 162, 222);
        addAndMakeVisible (c);
    }
    presetBar.setBounds (836, 18, 236, 38);
    presetBar.setTooltip ("Presets: click for the list, arrows to step through");
    addAndMakeVisible (presetBar);

    kitPage.setBounds (0, 84, 1200, 676);
    kitPage.setComponentID ("kit");
    addChildComponent (kitPage);
    help.setBounds (getLocalBounds());
    addChildComponent (help);

    updateModeView();
    startTimerHz (30);
}

ImpactUI::~ImpactUI() { stopTimer(); proc.listenPart = -1; }

void ImpactUI::updateModeView()
{
    const int m = roundToInt (proc.apvts.getRawParameterValue ("mode")->load());
    lastMode = m;
    for (int i = 0; i < 3; ++i) faders[i]->setVisible (m == 0);
    for (int i = 3; i < 6; ++i) faders[i]->setVisible (m != 0);
    static const char* clickName[] = { "CLICK", "CLICK", "CRACK", "SIZZLE", "STICK" };
    faders[4]->setLabel (clickName[jlimit (0, 4, m)]);
    repaint (18, 88, 366, 392);
}

void ImpactUI::macroMenu (const String& id, Component& from)
{
    auto tree = proc.macroTree();
    PopupMenu menu;
    menu.addSectionHeader (macros::labelOf (id) + String::fromUTF8 (" \xe2\x80\xba MACRO"));
    for (int m = 0; m < macros::kNumMacros; ++m)
    {
        ValueTree found; int used = 0;
        for (auto s : tree)
            if ((int) s.getProperty ("m", -1) == m) { ++used; if (s.getProperty ("id").toString() == id) found = s; }
        const String nm = "M" + String (m + 1) + " " + tree.getProperty ("name" + String (m), ImpactProcessor::defaultMacroName (m)).toString();
        if (found.isValid()) menu.addItem (200 + m, "Remove from " + nm);
        else menu.addItem (100 + m, "Add to " + nm, used < macros::kMaxSlots);
    }
    menu.addSeparator();
    menu.addItem (300, "Reset to default");
    Component::SafePointer<ImpactUI> safe (this);
    menu.showMenuAsync (PopupMenu::Options().withTargetComponent (&from), [safe, this, id] (int r)
    {
        if (safe == nullptr || r == 0) return;
        auto t = proc.macroTree();
        if (r >= 100 && r < 100 + macros::kNumMacros)
        {
            ValueTree s ("SLOT");
            s.setProperty ("m", r - 100, nullptr); s.setProperty ("id", id, nullptr); s.setProperty ("depth", 0.5f, nullptr);
            t.appendChild (s, nullptr);
        }
        else if (r >= 200 && r < 200 + macros::kNumMacros)
        {
            for (int i = t.getNumChildren(); --i >= 0;)
                if ((int) t.getChild (i).getProperty ("m", -1) == r - 200 && t.getChild (i).getProperty ("id").toString() == id) t.removeChild (i, nullptr);
        }
        else if (r == 300)
        {
            if (auto* prm = proc.apvts.getParameter (id)) prm->setValueNotifyingHost (prm->getDefaultValue());
        }
    });
}

void ImpactUI::timerCallback()
{
    {
        const bool kitView = proc.apvts.state.getProperty ("view", "wave").toString() == "map";
        if (kitView != kitPage.isVisible()) kitPage.setVisible (kitView);
        if (kitView) kitPage.refresh(); else display.refresh();
    }
    for (auto* k : knobs) k->updateMod();
    for (auto* f : faders) f->updateMod();
    const int m = roundToInt (proc.apvts.getRawParameterValue ("mode")->load());
    if (m != lastMode) updateModeView();
    if (++slowTick % 10 == 0) repaint (18, 400, 366, 34);       // the SET BY SCAN tag
    {
        const bool byKey = proc.apvts.getRawParameterValue ("boomKey")->load() > 0.5f;
        if (byKey != knobs[7]->isVisible()) { knobs[7]->setVisible (byKey); knobs[5]->setVisible (! byKey); repaint (176, 272, 64, 22); }
    }

    const auto& r = proc.engine.readout;
    const float v[4] = { r.inPeakL.load(), r.inPeakR.load(), r.outPeakL.load(), r.outPeakR.load() };
    bool changed = false;
    for (int i = 0; i < 4; ++i)
    {
        const float db = jlimit (0.f, 1.f, (Decibels::gainToDecibels (v[i], -60.f) + 60.f) / 60.f);
        const float nv = jmax (db, meterVals[i] - 0.025f);
        if (std::abs (nv - meterVals[i]) > 0.002f) { meterVals[i] = nv; changed = true; }
    }
    if (changed) repaint (1120, 524, 60, 188);
    {
        const bool lit = proc.engine.readout.clipDb.load() > 0.05f;
        if (lit || lit != clipLit) { clipLit = lit; repaint (1146, 525, 30, 15); }
    }
    const float gr = r.compGrDb.load();
    if (std::abs (gr - grShown) > 0.05f) { grShown = gr; repaint (1036, 96, 140, 20); }
    if (proc.presets->getCurrentName() != lastPreset) { lastPreset = proc.presets->getCurrentName(); presetBar.repaint(); }
}

void ImpactUI::mouseDown (const MouseEvent& e)
{
    const auto p = e.getPosition();
    // BOOM: by Hz or by the song's key
    if (Rectangle<int> (182, 276, 24, 15).contains (p) || Rectangle<int> (206, 276, 28, 15).contains (p))
    {
        const bool toKey = p.x >= 206;
        auto* keyP = proc.apvts.getParameter ("boomKey");
        auto* hzP = proc.apvts.getParameter ("boomHz");
        const int key = roundToInt (keyP->convertFrom0to1 (keyP->getValue()));
        if (toKey && key == 0) keyP->setValueNotifyingHost (keyP->convertTo0to1 ((float) ImpactProcessor::nearestKey (hzP->convertFrom0to1 (hzP->getValue()))));
        if (! toKey && key > 0)
        {
            hzP->setValueNotifyingHost (hzP->convertTo0to1 ((float) ImpactProcessor::noteHz (key)));
            keyP->setValueNotifyingHost (keyP->convertTo0to1 (0.f));
        }
        return;
    }
    if (Rectangle<int> (1080, 18, 30, 38).contains (p)) { proc.switchAB (0); repaint(); }
    else if (Rectangle<int> (1114, 18, 30, 38).contains (p)) { proc.switchAB (1); repaint(); }
    else if (Rectangle<int> (1148, 18, 30, 38).contains (p)) { help.setVisible (true); help.toFront (false); }
}

void ImpactUI::paint (Graphics& g)
{
    const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
    if (bgCache.isNull() || std::abs (scale - bgScale) > 0.01f)
    {
        bgScale = scale;
        bgCache = Image (Image::RGB, roundToInt (1200 * scale), roundToInt (760 * scale), true);
        Graphics ig (bgCache);
        ig.addTransform (AffineTransform::scale (scale));
        drawBackground (ig);
    }
    g.drawImage (bgCache, getLocalBounds().toFloat());

    auto& F = hz::Fonts::get();
    // the BALANCE / FOCUS heading changes with the mode
    const int m = jmax (0, lastMode);
    g.setColour (hz::acc); { Path p; p.addQuadrilateral (40, 416, 50, 416, 48, 426, 38, 426); g.fillPath (p); }
    static const char* focus[] = { "BALANCE", "KICK FOCUS", "SNARE FOCUS", "HATS FOCUS", "TOMS FOCUS" };
    spaced (g, focus[jlimit (0, 4, m)], F.label (14.f, 0.32f), hz::ink, { 56, 410, 220, 22 });
    if (m != 0)
    {
        auto kt = proc.apvts.state.getChildWithName ("KITMAP");
        const auto snap = kt.isValid() ? kt.getProperty ("snap_" + String (m)).toString() : String();
        if (snap.isNotEmpty() && std::abs (snap.upToFirstOccurrenceOf (",", false, false).getFloatValue() - proc.apvts.getRawParameterValue ("bodyHz")->load()) < 1.f)
            spaced (g, String::fromUTF8 ("â SET BY SCAN"), F.semiF (12.f, 0.12f), hz::dim, { 64 + F.label (14.f, 0.32f).getStringWidthFloat (focus[jlimit (0, 4, m)]), 411, 140, 22 });
    }
    if (m == 0) spaced (g, "LEAN", F.semiF (12.f, 0.12f), hz::dim, { 64 + F.label (14.f, 0.32f).getStringWidthFloat ("BALANCE"), 411, 80, 22 });
    static const char* core[] = { "DRUM BUS", "KICK", "SNARE", "HATS", "TOMS" };
    spaced (g, core[jlimit (0, 4, m)], F.semiF (12.f, 0.12f), hz::dim, { 64 + F.label (14.f, 0.32f).getStringWidthFloat ("CORE"), 102, 120, 20 });

    // BOOM: HZ | KEY
    {
        const bool byKey = proc.apvts.getRawParameterValue ("boomKey")->load() > 0.5f;
        const Rectangle<float> a (182, 276, 24, 15), b (206, 276, 28, 15);
        g.setColour (byKey ? hz::off : hz::acc); g.fillRect (a);
        g.setColour (byKey ? hz::acc : hz::off); g.fillRect (b);
        g.setColour (hz::line); g.drawRect (a.getUnion (b), 1.f);
        spaced (g, "HZ", F.label (10.f, 0.08f), byKey ? hz::dim : hz::bg, a, Justification::centred);
        spaced (g, "KEY", F.label (10.f, 0.08f), byKey ? hz::bg : hz::dim, b, Justification::centred);
    }
    // comp gain reduction
    {
        const float x = 1040, y = 102;
        spaced (g, "GR", F.monoF (12.f), hz::dim, { x, y, 20, 14 });
        g.setColour (hz::track); g.fillRect (x + 22, y + 3, 64.f, 8.f);
        const float frac = jlimit (0.f, 1.f, grShown / 18.f);
        g.setColour (hz::acc); g.fillRect (x + 22 + 64 * (1 - frac), y + 3, 64 * frac, 8.f);
        spaced (g, grShown < 0.05f ? String ("0.0") : String (-grShown, 1), F.monoF (12.f), hz::ink, { x + 90, y, 36, 14 }, Justification::centredRight);
    }
    // meters
    for (int i = 0; i < 4; ++i)
    {
        const float x = (float) (1126 + (i == 0 ? 0 : i == 1 ? 12 : i == 2 ? 26 : 38)), y = 540, h = 168;
        g.setColour (hz::track); g.fillRect (x, y, 8.f, h);
        const float fh = h * meterVals[i];
        g.setGradientFill (ColourGradient (hz::acc, 0, y + h, hz::ink, 0, y, false));
        g.fillRect (x, y + h - fh, 8.f, fh);
    }
    // CLIP light over the OUT meters: lit while the clipper is working, then fades
    {
        const float cl = proc.engine.readout.clipDb.load();
        const Rectangle<float> r (1150, 529, 22, 7);
        g.setColour (cl > 0.05f ? kClipRed.withAlpha (jlimit (0.35f, 1.f, 0.35f + cl * 0.4f)) : hz::track);
        g.fillRect (r);
        if (cl > 0.05f) { g.setColour (kClipRed.withAlpha (0.25f)); g.fillRect (r.expanded (2)); }
    }
    // A / B / ?
    for (int i = 0; i < 3; ++i)
    {
        Rectangle<float> r ((float) (1080 + i * 34), 18, 30, 38);
        const bool on = i < 2 && proc.abSlot == i;
        g.setColour (on ? hz::acc : hz::off); g.fillRect (r);
        g.setColour (on ? hz::acc : hz::line); g.drawRect (r, 1.f);
        spaced (g, i == 0 ? "A" : i == 1 ? "B" : "?", F.label (15.f, 0.1f), on ? hz::bg : hz::dim, r, Justification::centred);
    }
}

void ImpactUI::paintOverChildren (Graphics&) {}

void ImpactUI::drawBackground (Graphics& g)
{
    auto& F = hz::Fonts::get();
    g.fillAll (hz::bg);

    // panels: a 1 px line, then the panel
    const Rectangle<float> panels[] = { { 18, 88, 366, 392 }, { 816, 88, 366, 392 }, { 18, 494, 784, 248 }, { 816, 494, 366, 248 } };
    for (auto r : panels)
    {
        g.setColour (hz::line); g.fillPath (hz::chamfer (r, 16));
        g.setColour (hz::panel); g.fillPath (hz::chamfer (r.reduced (1), 15.5f));
    }
    // hazard tape
    hz::stripes (g, { 0, 0, 1200, 6 }, 20);
    hz::stripes (g, { 0, 750, 1200, 10 }, 20);
    const Rectangle<float> tapes[] = { { 290, 92, 64, 8 }, { 1088, 92, 64, 8 }, { 690, 498, 80, 8 }, { 1088, 498, 64, 8 } };
    for (auto t : tapes) hz::stripes (g, t, 12, 0.9f);
    for (auto r : panels)
    {
        hz::bolt (g, r.getX() + 6, r.getBottom() - 18, (r.getX() * 7 + r.getY() * 3) * 0.0174f);
        hz::bolt (g, r.getRight() - 18, r.getY() + 6, (r.getRight() * 5 + r.getY()) * 0.0174f);
    }

    // headings
    auto head = [&] (float x, float y, const String& t, const String& sub)
    {
        Path p; p.addQuadrilateral (x + 2, y + 6, x + 12, y + 6, x + 10, y + 16, x, y + 16);
        g.setColour (hz::acc); g.fillPath (p);
        const auto f = F.label (14.f, 0.32f);
        spaced (g, t, f, hz::ink, { x + 18, y, 300, 22 });
        if (sub.isNotEmpty()) spaced (g, sub, F.semiF (12.f, 0.12f), hz::dim, { x + 26 + f.getStringWidthFloat (t), y + 1, 200, 22 });
    };
    head (38, 101, "CORE", {});
    head (836, 101, "COMP", "PARALLEL");
    head (836, 269, "DIST", {});
    head (836, 507, "OUTPUT", {});
    hz::warning (g, 904, 271, 16);
    spaced (g, "CLIP", F.label (12.5f, 0.2f), hz::dim, { 836, 552, 40, 20 });
    hz::warning (g, 872, 553, 16);
    spaced (g, String::fromUTF8 ("\xe2\x96\xb2 DANGER ZONE"), F.label (11.5f, 0.2f), hz::acc, { 1004, 578, 120, 16 });
    spaced (g, "IN", F.label (11.f, 0.05f), hz::dim, { 1122, 712, 20, 14 });
    spaced (g, "OUT", F.label (11.f, 0.05f), hz::dim, { 1148, 712, 30, 14 });
    spaced (g, String::fromUTF8 ("RIGHT-CLICK ANY CONTROL \xe2\x80\xba ADD TO A MACRO \xc2\xb7 ALL FOUR AUTOMATABLE"), F.semiF (12.f, 0.16f), hz::dim, { 38, 708, 740, 20 });

    // logo: hazard tape letters
    {
        const Image& logo = fonts->logo;
        const float bx = 18, lh = 74, lw = lh * (float) logo.getWidth() / (float) jmax (1, logo.getHeight());
        // sharp at any size: shrunk to the exact pixels it covers, in halving steps (one big bilinear step blurs and aliases)
        Image px = logo;
        const int tw = jmax (1, roundToInt (lw * bgScale)), th = jmax (1, roundToInt (lh * bgScale));
        while (px.getWidth() >= tw * 2) px = px.rescaled (px.getWidth() / 2, px.getHeight() / 2, Graphics::highResamplingQuality);
        if (px.getWidth() != tw) px = px.rescaled (tw, th, Graphics::highResamplingQuality);
        g.drawImage (px, Rectangle<float> (bx, 9, lw, lh), RectanglePlacement::stretchToFit);
        spaced (g, "DRUM ENHANCER", F.label (14.f, 0.3f), hz::ink, { bx + lw + 18, 25, 170, 18 });
        spaced (g, "NOISE DIVISION", F.semiF (12.f, 0.3f), hz::dim, { bx + lw + 18, 44, 170, 16 });
    }
    spaced (g, "MODE", F.label (12.f, 0.24f), hz::dim, { 466, 28, 50, 18 });
}
