#include "PluginEditor.h"
#include "PresetManager.h"
#include <BinaryData.h>

using namespace juce;

// ============================================================ look
static ch::Fonts* liveFonts = nullptr;

static Image halveTo (Image src, int targetW)
{
    // downscale in halving steps, then once with high quality: sharp edges, no shimmer
    while (src.getWidth() / 2 >= targetW)
        src = src.rescaled (src.getWidth() / 2, src.getHeight() / 2, Graphics::highResamplingQuality);
    const int h = roundToInt ((double) src.getHeight() * targetW / src.getWidth());
    return src.rescaled (targetW, h, Graphics::highResamplingQuality);
}

ch::Fonts::Fonts()
{
    medium = Typeface::createSystemTypefaceFor (BinaryData::RajdhaniMedium_ttf, BinaryData::RajdhaniMedium_ttfSize);
    semi = Typeface::createSystemTypefaceFor (BinaryData::RajdhaniSemiBold_ttf, BinaryData::RajdhaniSemiBold_ttfSize);
    bold = Typeface::createSystemTypefaceFor (BinaryData::RajdhaniBold_ttf, BinaryData::RajdhaniBold_ttfSize);
    mono = Typeface::createSystemTypefaceFor (BinaryData::JetBrainsMonoRegular_ttf, BinaryData::JetBrainsMonoRegular_ttfSize);
    monoBold = Typeface::createSystemTypefaceFor (BinaryData::JetBrainsMonoBold_ttf, BinaryData::JetBrainsMonoBold_ttfSize);

    // the logo with its shadows, made once at twice the size it is shown (169 x 50), so it stays sharp up to 200 %
    {
        auto src = ImageFileFormat::loadFrom (BinaryData::shear_logo_png, (size_t) BinaryData::shear_logo_pngSize);
        auto lg = halveTo (src, 338);
        const int pad = 40;
        logo = Image (Image::ARGB, lg.getWidth() + pad * 2, lg.getHeight() + pad * 2, true);
        Graphics g (logo);
        g.setOrigin (pad, pad);
        DropShadow (Colours::black.withAlpha (0.45f), 28, { 0, 16 }).drawForImage (g, lg);
        DropShadow (Colours::black.withAlpha (0.55f), 6, { 0, 6 }).drawForImage (g, lg);
        DropShadow (Colours::black.withAlpha (0.85f), 1, { 0, 2 }).drawForImage (g, lg);
        g.drawImageAt (lg, 0, 0);
    }
    // the chrome cap: a turned-metal look (a cone of light and dark), drawn per pixel at 3.2 x its 30 px
    {
        const int S = 96; const float c = S * 0.5f, r = S * 0.5f - 0.5f;
        cap = Image (Image::ARGB, S, S, true);
        const uint32 stops[9] = { 0xfff7f9fb, 0xff8c939b, 0xffe6eaee, 0xff6a7079, 0xfff7f9fb, 0xff9aa1a9, 0xffe9ecf0, 0xff7a818a, 0xfff7f9fb };
        Image::BitmapData bd (cap, Image::BitmapData::writeOnly);
        for (int y = 0; y < S; ++y)
            for (int x = 0; x < S; ++x)
            {
                const float dx = x + 0.5f - c, dy = y + 0.5f - c, d = std::sqrt (dx * dx + dy * dy);
                const float cover = jlimit (0.0f, 1.0f, r - d + 0.5f);
                if (cover <= 0) continue;
                // CSS conic: 0 deg at the top, clockwise, starting at 20 deg
                float a = std::atan2 (dx, -dy) * 180.0f / MathConstants<float>::pi - 20.0f;
                while (a < 0) a += 360.0f;
                const float pos = a / 45.0f; const int i0 = jmin (7, (int) pos); const float fr = pos - i0;
                Colour col = Colour (stops[i0]).interpolatedWith (Colour (stops[i0 + 1]), fr);
                // a bright rim
                const float rim = jlimit (0.0f, 1.0f, 1.0f - std::abs (d - (r - 1.6f)) / 1.6f);
                col = col.interpolatedWith (Colours::white, 0.35f * rim);
                bd.setPixelColour (x, y, col.withMultipliedAlpha (cover));
            }
    }
    {
        Graphics g (cap);
        g.setColour (Colour (0xff1d2127));
        const float k = 96.0f / 30.0f;
        g.fillRoundedRectangle (14 * k, 2 * k, 2 * k, 9 * k, 1 * k);
    }
    // its shadow (does not turn with the cap)
    {
        const int S = 64; capShadow = Image (Image::ARGB, S, S, true);
        Graphics g (capShadow);
        Path p; p.addEllipse (S * 0.5f - 15 * 1.6f, S * 0.5f - 15 * 1.6f + 3.2f, 30 * 1.6f, 30 * 1.6f);
        DropShadow (Colours::black.withAlpha (0.6f), 7, {}).drawForPath (g, p);
    }
    liveFonts = this;
}

ch::Fonts::~Fonts() { if (liveFonts == this) liveFonts = nullptr; }

ch::Fonts& ch::Fonts::get()
{
    jassert (liveFonts != nullptr);
    if (liveFonts == nullptr) { static SharedResourcePointer<Fonts>* keep = new SharedResourcePointer<Fonts>(); ignoreUnused (keep); }
    return *liveFonts;
}

Colour ch::sliceColour (int i) { static const Colour c[4] = { Colour (0xff5b7bff), Colour (0xff3d9bff), Colour (0xff4cc6ff), Colour (0xff86e4ff) }; return c[jlimit (0, 3, i)]; }

static float textWidth (const Font& f, const String& s) { return GlyphArrangement::getStringWidth (f, s); }

static void drawText (Graphics& g, const String& s, const Font& f, Colour c, Rectangle<float> r, Justification j = Justification::centredLeft)
{
    g.setFont (f); g.setColour (c); g.drawText (s, r, j, false);
}

void ch::raisedText (Graphics& g, const String& s, const Font& f, Colour c, Rectangle<float> r, Justification j)
{
    g.setFont (f);
    g.setColour (Colours::black.withAlpha (0.28f)); g.drawText (s, r.translated (0, 2.0f), j, false);
    g.setColour (Colours::black.withAlpha (0.75f)); g.drawText (s, r.translated (0, 1.0f), j, false);
    g.setColour (c); g.drawText (s, r, j, false);
}

void ch::plate (Graphics& g, Rectangle<float> r)
{
    DropShadow (Colours::black.withAlpha (0.28f), 40, { 0, 22 }).drawForRectangle (g, r.toNearestInt());
    DropShadow (Colours::black.withAlpha (0.50f), 22, { 0, 10 }).drawForRectangle (g, r.toNearestInt());
    DropShadow (Colours::black.withAlpha (0.55f), 3, { 0, 2 }).drawForRectangle (g, r.reduced (2).toNearestInt());
    ColourGradient gr (plateTop, 0, r.getY(), plateBot, 0, r.getBottom(), false);
    gr.addColour (0.55, plateMid);
    g.setGradientFill (gr); g.fillRoundedRectangle (r, 8.0f);
    // the light catches the top edge, the bottom edge falls into shade
    g.setColour (Colours::white.withAlpha (0.13f)); g.drawHorizontalLine ((int) r.getY() + 1, r.getX() + 6, r.getRight() - 6);
    g.setColour (Colours::black.withAlpha (0.35f)); g.fillRect (r.getX() + 6, r.getBottom() - 3, r.getWidth() - 12, 2.0f);
    g.setColour (Colours::black.withAlpha (0.85f)); g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);
}

void ch::wellBox (Graphics& g, Rectangle<float> r, float radius)
{
    g.setColour (Colours::white.withAlpha (0.06f)); g.fillRoundedRectangle (r.translated (0, 1), radius);
    g.setColour (well); g.fillRoundedRectangle (r, radius);
    Graphics::ScopedSaveState s (g);
    Path p; p.addRoundedRectangle (r, radius); g.reduceClipRegion (p);
    ColourGradient sh (Colours::black.withAlpha (0.7f), 0, r.getY(), Colours::transparentBlack, 0, r.getY() + 4, false);
    g.setGradientFill (sh); g.fillRect (r.withHeight (4));
}

void ch::steel (Graphics& g, Rectangle<float> r, bool on, bool hover, float alpha)
{
    ColourGradient gr ((on ? onHi : steelHi.brighter (hover ? 0.12f : 0.0f)).withMultipliedAlpha (alpha), 0, r.getY(),
                       (on ? onLo : steelLo.brighter (hover ? 0.1f : 0.0f)).withMultipliedAlpha (alpha), 0, r.getBottom(), false);
    g.setGradientFill (gr);
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour ((on ? Colours::white : Colours::white.withAlpha (0.12f)).withMultipliedAlpha (alpha));
    g.drawHorizontalLine ((int) r.getY() + 1, r.getX() + 3, r.getRight() - 3);
    g.setColour (Colour (0xff0e1013).withMultipliedAlpha (alpha)); g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);
}

void ch::chromeKnob (Graphics& g, Point<float> c, float norm, bool bipolar, Colour arc, float alpha)
{
    auto& F = Fonts::get();
    const float a0 = -MathConstants<float>::pi * 0.75f, span = MathConstants<float>::pi * 1.5f;
    auto arcPath = [&] (float from, float to) { Path p; p.addCentredArc (c.x, c.y, 20, 20, 0, from, to, true); return p; };
    g.setColour (track.withMultipliedAlpha (alpha)); g.strokePath (arcPath (a0, a0 + span), PathStrokeType (3.0f));
    const float v = a0 + span * jlimit (0.0f, 1.0f, norm);
    const float from = bipolar ? 0.0f : a0;
    if (std::abs (v - from) > 0.01f)
    {
        g.setColour (arc.withMultipliedAlpha (alpha));
        g.strokePath (arcPath (jmin (from, v), jmax (from, v)), PathStrokeType (3.0f));
    }
    g.setOpacity (alpha);
    g.drawImage (F.capShadow, Rectangle<float> (c.x - 20, c.y - 20, 40, 40));
    const float k = 30.0f / (float) F.cap.getWidth();
    g.drawImageTransformed (F.cap, AffineTransform::scale (k).translated (c.x - 15, c.y - 15).rotated (v, c.x, c.y));
    g.setOpacity (1.0f);
}

String ch::sliceName (int axis, int n, int i)
{
    switch (axis)
    {
        case shr::Band:
        {
            // every entry filled: a slice index past the count (for a moment while a preset loads) must not read a null name
            static const char* names[4][4] = { { "FULL", "FULL", "FULL", "FULL" }, { "LOW", "HIGH", "HIGH", "HIGH" }, { "SUB", "BODY", "TOP", "TOP" }, { "SUB", "LOW", "MID", "TOP" } };
            const int nn = jlimit (1, 4, n);
            return names[nn - 1][jlimit (0, nn - 1, i)];
        }
        case shr::Texture: return n == 2 ? (i == 0 ? "TONE" : "NOISE") : (i == 0 ? "TONE" : i == 1 ? "NOISE" : "TRANSIENT");
        case shr::Polarity: return i == 0 ? String::fromUTF8 ("+ POSITIVE") : String::fromUTF8 ("\xe2\x88\x92 NEGATIVE");
        case shr::MidSide: return i == 0 ? "MID" : "SIDE";
        default: return n == 2 ? (i == 0 ? "HIT" : "BODY") : (i == 0 ? "HIT" : i == 1 ? "BODY" : "TAIL");
    }
}
String ch::sliceShort (int axis, int n, int i)
{
    if (axis == shr::Texture) return i == 0 ? "TONE" : i == 1 ? "NOISE" : "HITS";
    if (axis == shr::Polarity) return i == 0 ? "+" : String::fromUTF8 ("\xe2\x88\x92");
    return sliceName (axis, n, i);
}

static int activeSlices (ShearProcessor& p)
{
    const int axis = (int) p.apvts.getRawParameterValue ("axis")->load(), n = (int) p.apvts.getRawParameterValue ("slices")->load();
    if (axis == shr::Polarity || axis == shr::MidSide) return 2;
    if (axis == shr::Band) return jlimit (1, 4, n);
    return jlimit (2, 3, n);
}
static float pv (ShearProcessor& p, const String& id) { return p.apvts.getRawParameterValue (id)->load(); }
static void setPv (ShearProcessor& p, const String& id, float v)
{
    if (auto* prm = p.apvts.getParameter (id)) { prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->convertTo0to1 (v)); prm->endChangeGesture(); }
}
static String fmtHz (float hz)
{
    if (hz < 1000.0f) return String (roundToInt (hz));
    const float k = hz / 1000.0f;
    return k < 10.0f ? String (k, 1).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + "k" : String (roundToInt (k)) + "k";
}
static String noteOf (double hz)
{
    if (hz <= 0) return "-";
    const int m = (int) std::lround (69.0 + 12.0 * std::log2 (hz / 440.0));
    static const char* n[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return String (n[((m % 12) + 12) % 12]) + String (m / 12 - 1);
}
static String keyText (int tonic, bool minor)
{
    static const char* n[12] = { "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    return tonic < 0 ? String ("LISTENING") : String (n[tonic % 12]) + (minor ? " MIN" : " MAJ");
}

// ============================================================ modulation helpers
Colour ch::lfoColour (int i)
{
    // LFO 1-4, ENV 1-2, MACRO 1-4
    static const Colour c[shr::kSources] = { Colour (0xff8fd3ff), Colour (0xffffb86b), Colour (0xffc39bff), Colour (0xff7fe0b2),
                                             Colour (0xffff7fb0), Colour (0xffffd166),
                                             Colour (0xffe9edf1), Colour (0xffd0d6dd), Colour (0xffb8c0c9), Colour (0xffa0a9b3) };
    return c[jlimit (0, shr::kSources - 1, i)];
}
static String sourceName (int s)
{
    if (shr::isLfoSource (s)) return "LFO " + String (s + 1);
    if (shr::isEnvSource (s)) return "ENV " + String (s - shr::kEnvFirst + 1);
    return "MACRO " + String (s - shr::kMacroFirst + 1);
}

static int lfoFromDrag (const DragAndDropTarget::SourceDetails& d)
{
    const auto s = d.description.toString();
    return s.startsWith ("lfo:") ? s.fromFirstOccurrenceOf ("lfo:", false, false).getIntValue() : -1;
}
// a knob's value (0..1) with its LFOs on it right now
static float modulatedNorm (ShearProcessor& p, const String& id, float base)
{
    float n = base;
    for (auto& r : p.routesFor (id))
    {
        if (r.bypass) continue;
        float v;
        if (shr::isLfoSource (r.lfo))
        {
            v = p.engine.lfoOut[(size_t) r.lfo].load();
            if (pv (p, "lfo" + String (r.lfo + 1) + "bi") > 0.5f) v = 2 * v - 1;
        }
        else if (shr::isEnvSource (r.lfo)) v = p.engine.envOut[(size_t) (r.lfo - shr::kEnvFirst)].load();
        else v = pv (p, "macro" + String (r.lfo - shr::kMacroFirst + 1)) * 0.01f;
        n += r.depth * v;
    }
    return jlimit (0.0f, 1.0f, n);
}
// a parameter's value as the sound hears it right now (the knob plus its LFOs, ENVs and MACROs): what the views draw
static float mpv (ShearProcessor& p, const String& id)
{
    auto* q = p.apvts.getParameter (id);
    if (q == nullptr) return 0.0f;
    if (p.routesFor (id).empty()) return pv (p, id);
    return q->convertFrom0to1 (modulatedNorm (p, id, q->getValue()));
}
// ---- typing a value: click the value (or right-click: Type a value). Units are optional: 2.5k, 1.2 s, -3
static bool parseTyped (RangedAudioParameter& prm, String t, const String& shown, float& out)
{
    t = t.trim().replace (String::fromUTF8 ("\xe2\x88\x92"), "-").replace (",", ".").toLowerCase();
    const String num = t.initialSectionContainingOnly ("+-.0123456789");
    if (num.isEmpty() || ! num.containsAnyOf ("0123456789")) return false;
    float v = num.getFloatValue();
    const String unit = t.substring (num.length()).trim();
    const String pt = prm.getCurrentValueAsText().toLowerCase(), st = shown.toLowerCase();
    const auto& r = prm.getNormalisableRange();
    if (pt.endsWith ("hz"))
    {
        if (unit.startsWith ("k") || (unit.isEmpty() && pt.endsWith ("khz") && v < 20.0f)) v *= 1000.0f;
    }
    else if (pt.endsWith ("ms") || pt.endsWith (" s"))
    {
        if (unit == "s" || unit.startsWith ("sec") || (unit.isEmpty() && pt.endsWith (" s") && v < 20.0f)) v *= 1000.0f;
    }
    else if (st.endsWith ("%") && ! pt.endsWith ("%")) v = r.start + (r.end - r.start) * v * 0.01f;   // shown as % of its range
    out = jlimit (r.start, r.end, v);
    return true;
}

namespace
{
struct ValueEntry : public TextEditor
{
    ValueEntry (ShearProcessor& pr, const String& id, std::function<String()> shownFn) : proc (pr), paramId (id), shown (std::move (shownFn))
    {
        setFont (ch::Fonts::get().monoF (12));
        setJustification (Justification::centred);
        setSelectAllWhenFocused (true);
        setIndents (2, 1);
        setColour (TextEditor::backgroundColourId, Colour (0xff101317));
        setColour (TextEditor::outlineColourId, ch::accent);
        setColour (TextEditor::focusedOutlineColourId, ch::accent);
        setColour (TextEditor::highlightColourId, ch::accent.withAlpha (0.3f));
        setColour (TextEditor::textColourId, ch::ink);
        setColour (TextEditor::highlightedTextColourId, ch::ink);
        setColour (CaretComponent::caretColourId, ch::accent);
        if (auto* prm = proc.apvts.getParameter (paramId)) setText (shown ? shown() : prm->getCurrentValueAsText(), false);
        onReturnKey = [this] { commit(); };
        onEscapeKey = [this] { close(); };
        onFocusLost = [this] { commit(); };
    }
    void commit()
    {
        if (done) return;
        if (auto* prm = proc.apvts.getParameter (paramId))
        {
            float v;
            if (parseTyped (*prm, getText(), shown ? shown() : String(), v))
            { proc.undo.beginNewTransaction ("Type value"); prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->convertTo0to1 (v)); prm->endChangeGesture(); }
        }
        close();
    }
    void close()
    {
        if (done) return;
        done = true;
        Component::SafePointer<Component> self (this), parent (getParentComponent());
        MessageManager::callAsync ([self, parent] { if (parent != nullptr) parent->repaint(); delete self.getComponent(); });
    }
    ShearProcessor& proc; String paramId; std::function<String()> shown; bool done = false;
};
}

static void typeValue (ShearProcessor& p, const String& id, Component* host, Rectangle<int> area, std::function<String()> shown = {})
{
    if (host == nullptr || p.apvts.getParameter (id) == nullptr) return;
    area = area.withSizeKeepingCentre (jmax (area.getWidth(), 64), jmax (area.getHeight(), 18));
    area = area.constrainedWithin (host->getLocalBounds().withSizeKeepingCentre (jmax (host->getWidth(), 64), jmax (host->getHeight(), 18)));
    auto* ed = new ValueEntry (p, id, std::move (shown));
    host->addAndMakeVisible (ed);
    ed->setBounds (area);
    ed->grabKeyboardFocus();
    ed->selectAll();
}

// right-click on a control: type a value; its modulation (depth, invert, remove)
static void showModMenu (ShearProcessor& p, const String& id, Component* target, Rectangle<int> typeArea = {}, std::function<String()> shown = {})
{
    const auto routes = p.routesFor (id);
    PopupMenu m;
    const bool canType = ! typeArea.isEmpty();
    if (canType) { m.addItem (1000, "Type a value..."); m.addSeparator(); }
    if (! ShearProcessor::canModulate (id)) { if (! canType) return; }
    else if (routes.empty()) { m.addItem (-1, "Drag an LFO, ENV or MACRO here to move this control", false); }
    int item = 1;
    struct Act { int lfo; int kind; float v; };
    std::vector<Act> acts;
    for (auto& r : routes)
    {
        PopupMenu sub;
        for (float d : { 1.0f, 0.5f, 0.25f, 0.1f, -0.1f, -0.25f, -0.5f, -1.0f })
        {
            sub.addItem (item++, String (d > 0 ? "+" : "") + String (roundToInt (d * 100)) + " %", true, std::abs (r.depth - d) < 0.005f);
            acts.push_back ({ r.lfo, 0, d });
        }
        sub.addSeparator();
        sub.addItem (item++, "Bypass", true, r.bypass); acts.push_back ({ r.lfo, 2, r.bypass ? 0.0f : 1.0f });
        sub.addItem (item++, "Invert"); acts.push_back ({ r.lfo, 0, -r.depth });
        sub.addItem (item++, "Remove"); acts.push_back ({ r.lfo, 1, 0 });
        m.addSubMenu (sourceName (r.lfo) + "   " + String (r.depth > 0 ? "+" : "") + String (roundToInt (r.depth * 100)) + " %" + (r.bypass ? "   (BYPASSED)" : ""), sub);
    }
    if (routes.size() > 1) { m.addSeparator(); m.addItem (item++, "Remove all"); acts.push_back ({ -1, 1, 0 }); }
    Component::SafePointer<Component> safe (target);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (target), [&p, id, acts, safe, typeArea, shown] (int r)
    {
        if (r == 1000) { if (safe != nullptr) typeValue (p, id, safe.getComponent(), typeArea, shown); return; }
        if (r <= 0 || r > (int) acts.size()) return;
        const auto a = acts[(size_t) r - 1];
        p.undo.beginNewTransaction ("Modulation");
        if (a.kind == 1) p.removeRoute (a.lfo, id); else if (a.kind == 2) p.setRouteBypass (a.lfo, id, a.v > 0.5f); else p.setRoute (a.lfo, id, a.v);
        if (safe != nullptr) safe->repaint();
    });
}

// spectral types have no fixed curve; the scope draws a sketch of what each does to one cycle
static float typeCurve (int t, float v, float x01, float driveDb, float chr, float bias)
{
    const int fam = shr::familyOf (t);
    if (shr::isCycle (t))
    {
        // CYCLE: one sine cycle read through the warp (the live input has no cycle here: it passes as it is)
        if (std::abs (v - std::sin (MathConstants<float>::twoPi * x01)) > 1.0e-3f) return v;
        const float d = jlimit (0.0f, 1.0f, driveDb / 36.0f);
        if (t == shr::CycleSync)
        {
            const float ratio = 1.0f + 7.0f * d, ph = std::fmod (x01 * ratio, 1.0f);
            const float win = 1.0f - chr * (1.0f - (0.5f - 0.5f * std::cos (MathConstants<float>::twoPi * x01)));
            return std::sin (MathConstants<float>::twoPi * ph) * win;
        }
        return std::sin (MathConstants<float>::twoPi * (float) shr::CycleWarp::bend (x01, d, chr));
    }
    if (fam == shr::FamMod)
    {
        // a sketch: the carrier at the slice's RATIO (shown at twice the cycle) moving one sine cycle
        const float d = jlimit (0.0f, 1.0f, driveDb / 36.0f), c = std::sin (MathConstants<float>::twoPi * 2.0f * shr::modRatio (chr) * x01);
        const bool cycle = std::abs (v - std::sin (MathConstants<float>::twoPi * x01)) < 1.0e-3f;
        if (t == shr::ModAM) return v * (1 + d * c) / (1 + d);
        if (t == shr::ModRM) return v * ((1 - d) + d * c);
        if (! cycle) return v;
        const float th = MathConstants<float>::twoPi * x01;
        return t == shr::ModFM ? std::sin (th + 1.6f * d * c) : std::sin (th + 1.2f * d * std::tanh (3.0f * v) * (0.6f + 0.4f * c));
    }
    if (fam == shr::FamAnalog || fam == shr::FamShape) return shr::curves::transfer (t, v, driveDb, chr, bias);
    const float d = jlimit (0.0f, 1.0f, driveDb / 36.0f);
    switch (t)
    {
        case shr::Harmonics: { const float h = std::sin (3.0f * std::asin (jlimit (-1.0f, 1.0f, v))); const float e = std::sin (2.0f * std::asin (jlimit (-1.0f, 1.0f, v))); return (1 - 0.4f * d) * v + 0.4f * d * ((1 - chr) * e + chr * h); }
        case shr::SpecClip: { const float k = 1.0f + 6.0f * d; return std::tanh (k * v) / std::tanh (k); }
        case shr::Crush: { const float q = 2.0f + 10.0f * (1 - d); return std::round (v * q) / q; }
        case shr::Smear: return 0.75f * v + 0.25f * std::sin (std::asin (jlimit (-1.0f, 1.0f, v)) + 1.2f * d);
        case shr::Scramble: { const float n = std::sin (x01 * 97.0f) * std::sin (x01 * 41.0f + 2.0f); return v * (1 - 0.5f * d) + 0.35f * d * n; }
        case shr::Warp: return std::sin (std::asin (jlimit (-1.0f, 1.0f, v)) * (1.0f + 1.5f * d * chr));
        default: return v;
    }
}

// DRAW: a slice's own curve, as the engine plays it (drive and bias in, MIRROR blends towards the right half mirrored)
static float drawnCurve (const lfo::Shape& c, float x, float driveDb, float mirror, float bias)
{
    const float g = Decibels::decibelsToGain (driveDb), b = 0.5f * bias;
    auto look = [&c] (float u) { const float uc = jlimit (-1.0f, 1.0f, u); return 2.0f * lfo::evalDrawn (c, 0.5f * (uc + 1.0f)) - 1.0f; };
    auto f = [&] (float u)
    {
        const float uc = jlimit (-1.0f, 1.0f, u);
        const float asym = look (uc), mir = (uc < 0 ? -1.0f : 1.0f) * (2.0f * lfo::evalDrawn (c, 0.5f + 0.5f * std::abs (uc)) - 1.0f);
        return asym + (mir - asym) * mirror;
    };
    return f (x * g + b) - f (b);
}

// ============================================================ knob
Knob::Knob (ShearProcessor& p, const String& id, const String& l, Layout lay, bool bip)
    : layout (lay), proc (p), label (l), bipolar (bip)
{
    setSliderStyle (RotaryVerticalDrag);
    setTextBoxStyle (NoTextBox, false, 0, 0);
    setMouseDragSensitivity (220);
    setParam (id);
}

void Knob::setParam (const String& id)
{
    if (id == paramId) return;
    att.reset();
    paramId = id;
    att = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, *this);
    repaint();
}

void Knob::paint (Graphics& g)
{
    auto& F = ch::Fonts::get();
    auto* prm = proc.apvts.getParameter (paramId);
    const float n = prm != nullptr ? prm->getValue() : 0.0f;
    const String val = textOverride ? textOverride() : (prm != nullptr ? prm->getCurrentValueAsText() : String());
    const float alpha = isEnabled() ? 1.0f : 0.35f;
    const auto c = centre();
    ch::chromeKnob (g, c, n, bipolar, colour, alpha);
    // LFOs on this knob: a ring per LFO from the knob's value to where its depth takes it, and a dot where it is now
    const auto routes = proc.routesFor (paramId);
    modulated = ! routes.empty();
    const float a0 = -MathConstants<float>::pi * 0.75f, span = MathConstants<float>::pi * 1.5f;
    const int hov = proc.hoverSource;
    bool lit = false;
    for (size_t k = 0; k < routes.size(); ++k)
    {
        const auto& r = routes[k];
        const bool hot = r.lfo == hov;
        lit |= hot;
        const float rad = 23.5f;
        const float e = jlimit (0.0f, 1.0f, n + r.depth);
        Path ring; ring.addCentredArc (c.x, c.y, rad, rad, 0, a0 + span * jmin (n, e), a0 + span * jmax (n, e), true);
        if (r.bypass)
        {
            // kept, but off: a faint dashed ring
            Path dashed; const float dl[] = { 2.5f, 3.0f };
            PathStrokeType (1.4f).createDashedStroke (dashed, ring, dl, 2);
            g.setColour (ch::lfoColour (r.lfo).withMultipliedAlpha (alpha * (hot ? 0.9f : 0.4f))); g.fillPath (dashed);
            continue;
        }
        const float dim = hov >= 0 ? (hot ? 1.0f : 0.3f) : (routes.size() > 1 && r.lfo != proc.selectedLfo ? 0.55f : 1.0f);
        g.setColour (ch::lfoColour (r.lfo).withMultipliedAlpha (alpha * dim));
        g.strokePath (ring, PathStrokeType (hot ? 3.2f : 2.2f, PathStrokeType::curved, PathStrokeType::rounded));
    }
    if (lit)
    {
        // the source under the mouse moves this knob: a halo around it
        const Colour hc = ch::lfoColour (hov);
        g.setColour (hc.withAlpha (0.18f)); g.drawEllipse (c.x - 28, c.y - 28, 56, 56, 4.0f);
        g.setColour (hc.withAlpha (0.7f)); g.drawEllipse (c.x - 27, c.y - 27, 54, 54, 1.2f);
    }
    bool anyOn = false; for (auto& r : routes) anyOn |= ! r.bypass;
    if (anyOn)
    {
        const float m = modulatedNorm (proc, paramId, n), ang = a0 + span * m;
        const Point<float> d (c.x + 20.0f * std::sin (ang), c.y - 20.0f * std::cos (ang));
        g.setColour (Colours::black.withAlpha (0.6f)); g.fillEllipse (d.x - 3.5f, d.y - 3.5f, 7, 7);
        int first = routes.front().lfo; for (auto& r : routes) if (! r.bypass) { first = r.lfo; break; }
        g.setColour (ch::lfoColour (first).brighter (0.3f)); g.fillEllipse (d.x - 2.5f, d.y - 2.5f, 5, 5);
    }
    if (dropHover) { g.setColour (Colours::white.withAlpha (0.55f)); g.drawEllipse (c.x - 24, c.y - 24, 48, 48, 1.5f); }
    if (layout == Beside)
    {
        const float y = getHeight() * 0.5f;
        drawText (g, label, F.raj (12, 1), ch::soft.withMultipliedAlpha (alpha), { 55, y - 15, (float) getWidth() - 55, 15 }, Justification::bottomLeft);
        drawText (g, val, F.monoF (12), colour.withMultipliedAlpha (alpha), { 55, y + 1, (float) getWidth() - 55, 15 }, Justification::topLeft);
    }
    else
    {
        drawText (g, label, F.raj (12, 1), ch::soft.withMultipliedAlpha (alpha), { 0, 48, (float) getWidth(), 15 }, Justification::centred);
        drawText (g, val, F.monoF (11), colour.withMultipliedAlpha (alpha), { 0, 63, (float) getWidth(), 14 }, Justification::centred);
    }
}

void Knob::mouseDown (const MouseEvent& e)
{
    ringLfo = -1;
    if (e.mods.isPopupMenu()) { showModMenu (proc, paramId, this, valueArea(), textOverride); return; }
    const float d = e.position.getDistanceFrom (centre());
    const auto routes = proc.routesFor (paramId);
    if (! routes.empty() && d >= 21.0f && d <= 28.0f)
    {
        // drag the ring: the depth of the chosen LFO (or the first one on this knob)
        ringLfo = routes.front().lfo; ringStart = routes.front().depth;
        for (auto& r : routes) if (r.lfo == proc.selectedLfo) { ringLfo = r.lfo; ringStart = r.depth; }
        ringY = e.position.y;
        return;
    }
    Slider::mouseDown (e);
}
void Knob::mouseDrag (const MouseEvent& e)
{
    if (ringLfo >= 0) { proc.setRoute (ringLfo, paramId, jlimit (-1.0f, 1.0f, ringStart + (ringY - e.position.y) / (e.mods.isShiftDown() ? 600.0f : 150.0f))); repaint(); return; }
    Slider::mouseDrag (e);
}
void Knob::mouseUp (const MouseEvent& e)
{
    if (ringLfo >= 0) { ringLfo = -1; return; }
    Slider::mouseUp (e);
    // a click on the value (no drag): type it
    if (e.mouseWasClicked() && ! e.mods.isPopupMenu() && valueArea().expanded (0, 2).contains (e.getMouseDownPosition()) && isEnabled())
        typeValue (proc, paramId, this, valueArea(), textOverride);
}
void Knob::startTyping() { typeValue (proc, paramId, this, valueArea(), textOverride); }
Rectangle<int> Knob::valueArea() const
{
    if (layout == Beside) { const int y = getHeight() / 2; return { 52, y, getWidth() - 52, 16 }; }
    return { 0, 62, getWidth(), 16 };
}
bool Knob::isInterestedInDragSource (const SourceDetails& d) { return lfoFromDrag (d) >= 0 && ShearProcessor::canModulate (paramId); }
void Knob::itemDropped (const SourceDetails& d)
{
    const int l = lfoFromDrag (d);
    dropHover = false;
    if (l < 0) return;
    bool had = false; for (auto& r : proc.routesFor (paramId)) had |= r.lfo == l;
    if (! had) proc.setRoute (l, paramId, 0.5f);
    proc.selectedLfo = l;
    repaint();
}

DragValue::DragValue (ShearProcessor& p, const String& id, const String& l) : proc (p), paramId (id), label (l), att (p.apvts, id, *this)
{
    setSliderStyle (LinearBarVertical);
    setTextBoxStyle (NoTextBox, false, 0, 0);
    setMouseDragSensitivity (200);
    setSliderSnapsToMousePosition (false);
    setMouseCursor (MouseCursor::UpDownResizeCursor);
}

void DragValue::paint (Graphics& g)
{
    auto& F = ch::Fonts::get();
    auto* prm = proc.apvts.getParameter (paramId);
    const String val = textOverride ? textOverride() : prm->getCurrentValueAsText();
    const float a = isEnabled() ? 1.0f : 0.35f;
    drawText (g, label, F.raj (12, 1), ch::dim.withMultipliedAlpha (a), getLocalBounds().toFloat().withHeight (15), Justification::centred);
    drawText (g, val, F.monoF (12, true), ch::accent.withMultipliedAlpha (a), getLocalBounds().toFloat().withTrimmedTop (16).withHeight (16), Justification::centred);
    // LFOs on it: a thin bar under the value, from where it sits to where it is now
    const auto routes = proc.routesFor (paramId);
    if (! routes.empty())
    {
        const float base = prm->getValue(), now = modulatedNorm (proc, paramId, base), w = (float) getWidth() - 16;
        g.setColour (ch::track); g.fillRect (8.0f, (float) getHeight() - 2, w, 2.0f);
        g.setColour (ch::lfoColour (routes.front().lfo).withMultipliedAlpha (proc.hoverSource >= 0 && proc.hoverSource != routes.front().lfo ? 0.35f : 1.0f));
        g.fillRect (8 + w * jmin (base, now), (float) getHeight() - 2, jmax (2.0f, w * std::abs (now - base)), proc.hoverSource == routes.front().lfo ? 3.0f : 2.0f);
    }
    if (dropHover) { g.setColour (Colours::white.withAlpha (0.5f)); g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1), 4, 1.2f); }
}
void DragValue::mouseDown (const MouseEvent& e) { if (e.mods.isPopupMenu()) { showModMenu (proc, paramId, this, getLocalBounds().withTrimmedTop (15).withHeight (18), textOverride); return; } Slider::mouseDown (e); }
void DragValue::mouseUp (const MouseEvent& e)
{
    Slider::mouseUp (e);
    if (e.mouseWasClicked() && ! e.mods.isPopupMenu() && isEnabled()) typeValue (proc, paramId, this, getLocalBounds().withTrimmedTop (15).withHeight (18), textOverride);
}
bool DragValue::isInterestedInDragSource (const SourceDetails& d) { return lfoFromDrag (d) >= 0 && ShearProcessor::canModulate (paramId); }
void DragValue::itemDropped (const SourceDetails& d)
{
    const int l = lfoFromDrag (d); dropHover = false;
    if (l < 0) return;
    bool had = false; for (auto& r : proc.routesFor (paramId)) had |= r.lfo == l;
    if (! had) proc.setRoute (l, paramId, 0.25f);
    proc.selectedLfo = l; repaint();
}

// ============================================================ step bar (octaves)
StepBar::StepBar (ShearProcessor& p, const String& id, const String& l) : proc (p), paramId (id), label (l), att (p.apvts, id, *this)
{
    setSliderStyle (LinearHorizontal);
    setTextBoxStyle (NoTextBox, false, 0, 0);
    setSliderSnapsToMousePosition (true);
    setMouseCursor (MouseCursor::LeftRightResizeCursor);
}
void StepBar::paint (Graphics& g)
{
    auto& F = ch::Fonts::get();
    auto* prm = proc.apvts.getParameter (paramId);
    drawText (g, label, F.raj (12, 2, 600), ch::dim, { 0, 0, 44, (float) getHeight() });
    drawText (g, prm->getCurrentValueAsText(), F.monoF (11, true), ch::accent, { (float) getWidth() - 56, 0, 56, (float) getHeight() }, Justification::centredRight);
    const auto t = track();
    ch::wellBox (g, t, 3);
    const int steps = 9;
    const int cur = roundToInt (prm->convertFrom0to1 (prm->getValue())) + 4;
    const float now = modulatedNorm (proc, paramId, prm->getValue());
    for (int k = 0; k < steps; ++k)
    {
        const float x = t.getX() + 6 + (t.getWidth() - 12) * k / (steps - 1);
        const bool on = k == cur;
        g.setColour (on ? ch::accent : k == 4 ? ch::soft.withAlpha (0.6f) : Colour (0xff3a414a));
        g.fillRoundedRectangle (x - (on ? 3.0f : 1.0f), t.getY() + (on ? 3.0f : 6.0f), on ? 6.0f : 2.0f, t.getHeight() - (on ? 6.0f : 12.0f), 1.5f);
    }
    const auto routes = proc.routesFor (paramId);
    if (! routes.empty())
    {
        const float x = t.getX() + 6 + (t.getWidth() - 12) * now;
        g.setColour (ch::lfoColour (routes.front().lfo)); g.fillEllipse (x - 2.5f, t.getBottom() - 6, 5, 5);
    }
}
void StepBar::mouseDown (const MouseEvent& e) { if (e.mods.isPopupMenu()) { showModMenu (proc, paramId, this); return; } Slider::mouseDown (e); }
bool StepBar::isInterestedInDragSource (const SourceDetails& d) { return lfoFromDrag (d) >= 0; }
void StepBar::itemDropped (const SourceDetails& d)
{
    const int l = lfoFromDrag (d);
    if (l < 0) return;
    bool had = false; for (auto& r : proc.routesFor (paramId)) had |= r.lfo == l;
    if (! had) proc.setRoute (l, paramId, 0.25f);
    proc.selectedLfo = l; repaint();
}

// ============================================================ buttons
PButton::PButton (ShearProcessor& p, const String& id, int v, const String& t, float px, bool m)
    : paramId (id), value (v), proc (p), text (t), fontPx (px), mono (m)
{
    setMouseCursor (MouseCursor::PointingHandCursor);
}

bool PButton::isOn() const
{
    if (onOverride) return onOverride();
    auto* prm = proc.apvts.getParameter (paramId);
    if (prm == nullptr) return false;
    if (value < 0) return prm->getValue() > 0.5f;
    return roundToInt (prm->convertFrom0to1 (prm->getValue())) == value;
}

void PButton::paint (Graphics& g)
{
    auto& F = ch::Fonts::get();
    const bool on = isOn();
    const float a = enabledLook ? 1.0f : 0.35f;
    ch::steel (g, getLocalBounds().toFloat(), on, isMouseOver() && enabledLook, a);
    const Font f = mono ? F.monoF (fontPx, true) : F.raj (fontPx, fontPx >= 13 ? 2.0f : 1.0f);
    drawText (g, text, f, (on ? Colour (0xff14171b) : Colour (0xffaeb5bd)).withMultipliedAlpha (a), getLocalBounds().toFloat().translated (0, mono ? 0.0f : 0.5f), Justification::centred);
}

void PButton::mouseDown (const MouseEvent&)
{
    if (! enabledLook) return;
    if (onClick) { onClick(); repaint(); return; }
    auto* prm = proc.apvts.getParameter (paramId);
    if (prm == nullptr) return;
    prm->beginChangeGesture();
    if (value < 0) prm->setValueNotifyingHost (prm->getValue() > 0.5f ? 0.0f : 1.0f);
    else prm->setValueNotifyingHost (prm->convertTo0to1 ((float) value));
    prm->endChangeGesture();
    if (auto* p = getParentComponent()) p->repaint();
}

// ============================================================ level bar, heat band
LevelBar::LevelBar (ShearProcessor& p, const String& id) : proc (p)
{
    setSliderStyle (LinearBar);
    setTextBoxStyle (NoTextBox, false, 0, 0);
    setSliderSnapsToMousePosition (false);
    setMouseCursor (MouseCursor::LeftRightResizeCursor);
    setParam (id);
}
void LevelBar::setParam (const String& id) { if (id == paramId) return; att.reset(); paramId = id; att = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, *this); }

void LevelBar::paint (Graphics& g)
{
    auto& F = ch::Fonts::get();
    auto* prm = proc.apvts.getParameter (paramId);
    const float H = (float) getHeight(), W = (float) getWidth();
    const float a = isEnabled() ? 1.0f : 0.35f;
    drawText (g, "LEVEL", F.raj (13, 2, 600), ch::dim.withMultipliedAlpha (a), { 0, 0, 52, H });
    const String val = prm->getCurrentValueAsText();
    drawText (g, val, F.monoF (12), ch::dim.withMultipliedAlpha (a), { W - 62, 0, 62, H }, Justification::centredRight);
    Rectangle<float> tr (54, H * 0.5f - 3, W - 54 - 66, 6);
    g.setColour (ch::well); g.fillRoundedRectangle (tr, 3);
    g.setColour (Colours::black.withAlpha (0.8f)); g.drawHorizontalLine ((int) tr.getY(), tr.getX() + 2, tr.getRight() - 2);
    // 0 dB sits at two thirds (-24 .. +12)
    const float n = prm->getValue(), z = prm->convertTo0to1 (0.0f);
    g.setColour (colour.withMultipliedAlpha (a));
    g.fillRoundedRectangle (tr.withWidth (tr.getWidth() * n), 3);
    g.setColour (ch::faint); g.fillRect (tr.getX() + tr.getWidth() * z - 0.5f, tr.getY() - 2, 1.0f, tr.getHeight() + 4);
    // LFOs on the level: where it is now
    const auto routes = proc.routesFor (paramId);
    if (! routes.empty())
    {
        const float m = modulatedNorm (proc, paramId, n);
        g.setColour (ch::lfoColour (routes.front().lfo)); g.fillRoundedRectangle (tr.getX() + tr.getWidth() * m - 2, tr.getY() - 3, 4, tr.getHeight() + 6, 2);
    }
    if (dropHover) { g.setColour (Colours::white.withAlpha (0.55f)); g.drawRoundedRectangle (tr.expanded (3), 4, 1.2f); }
}
void LevelBar::mouseDown (const MouseEvent& e)
{
    const Rectangle<int> va (getWidth() - 64, 0, 64, getHeight());
    if (e.mods.isPopupMenu()) { showModMenu (proc, paramId, this, va); return; }
    if (va.contains (e.getPosition())) { typeValue (proc, paramId, this, va); return; }
    Slider::mouseDown (e);
}
bool LevelBar::isInterestedInDragSource (const SourceDetails& d) { return lfoFromDrag (d) >= 0; }
void LevelBar::itemDropped (const SourceDetails& d)
{
    const int l = lfoFromDrag (d); dropHover = false;
    if (l < 0) return;
    bool had = false; for (auto& r : proc.routesFor (paramId)) had |= r.lfo == l;
    if (! had) proc.setRoute (l, paramId, 0.3f);
    proc.selectedLfo = l; repaint();
}

HeatBand::HeatBand (ShearProcessor& p) : proc (p), lo (p.apvts.getParameter ("heatLo")), hi (p.apvts.getParameter ("heatHi"))
{
    setMouseCursor (MouseCursor::LeftRightResizeCursor);
}
float HeatBand::xOf (float hz) const { return 3.0f + (getWidth() - 6.0f) * std::log (hz / 20.0f) / std::log (1000.0f); }
float HeatBand::hzAt (float x) const { return 20.0f * std::pow (1000.0f, jlimit (0.0f, 1.0f, (x - 3.0f) / (getWidth() - 6.0f))); }

void HeatBand::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (ch::well); g.fillRoundedRectangle (r, 3);
    g.setColour (Colours::black.withAlpha (0.8f)); g.drawHorizontalLine (0, 3, r.getRight() - 3);
    const float l = lo->convertFrom0to1 (lo->getValue()), h = hi->convertFrom0to1 (hi->getValue());
    const float x0 = xOf (l), x1 = xOf (jmax (h, l * 1.2f));
    g.setColour (ch::accent.withAlpha (0.45f)); g.fillRoundedRectangle (x0, 3, jmax (2.0f, x1 - x0), r.getHeight() - 6, 2);
    g.setColour (ch::soft);
    g.fillRoundedRectangle (x0 - 1.5f, 1, 3, r.getHeight() - 2, 1.5f);
    g.fillRoundedRectangle (x1 - 1.5f, 1, 3, r.getHeight() - 2, 1.5f);
}

void HeatBand::mouseDown (const MouseEvent& e)
{
    const float x0 = xOf (lo->convertFrom0to1 (lo->getValue())), x1 = xOf (hi->convertFrom0to1 (hi->getValue()));
    dragging = std::abs (e.position.x - x0) <= std::abs (e.position.x - x1) ? 0 : 1;
    (dragging == 0 ? lo : hi)->beginChangeGesture();
    mouseDrag (e);
}
void HeatBand::mouseDrag (const MouseEvent& e)
{
    if (dragging < 0) return;
    auto* p = dragging == 0 ? lo : hi;
    float hz = hzAt (e.position.x);
    if (dragging == 0) hz = jmin (hz, hi->convertFrom0to1 (hi->getValue()) / 1.2f);
    else hz = jmax (hz, lo->convertFrom0to1 (lo->getValue()) * 1.2f);
    p->setValueNotifyingHost (p->convertTo0to1 (hz));
    repaint(); if (auto* par = getParentComponent()) par->repaint();
}
void HeatBand::mouseUp (const MouseEvent&) { if (dragging >= 0) (dragging == 0 ? lo : hi)->endChangeGesture(); dragging = -1; }
void HeatBand::mouseDoubleClick (const MouseEvent&)
{
    for (auto* p : { lo, hi }) { p->beginChangeGesture(); p->setValueNotifyingHost (p->getDefaultValue()); p->endChangeGesture(); }
    repaint(); if (auto* par = getParentComponent()) par->repaint();
}

#ifdef JucePlugin_VersionString
 #define SHEAR_VERSION_TEXT JucePlugin_VersionString
#else
 #define SHEAR_VERSION_TEXT "1.2.0"
#endif
// the date and time this was compiled, so a test build can be told apart from an older one
static String buildStamp()
{
    const String d (__DATE__), t (__TIME__);      // "Dec  8 2026", "10:45:12"
    const auto months = StringArray::fromTokens ("Jan Feb Mar Apr May Jun Jul Aug Sep Oct Nov Dec", false);
    const int m = months.indexOf (d.substring (0, 3)) + 1;
    return String (d.substring (4, 6).trim().getIntValue()).paddedLeft ('0', 2) + "." + String (m).paddedLeft ('0', 2) + "." + d.substring (7) + " " + t.substring (0, 5);
}

// ============================================================ slices
Rectangle<float> SlicePanel::menuRect() const { return { (float) getWidth() - 16 - 48 - 30, 14, 26, 20 }; }

void SlicePanel::showSliceMenu()
{
    const int axis = (int) pv (proc, "axis"), n = activeSlices (proc);
    const String me = ch::sliceName (axis, n, index);
    PopupMenu m, to, swap;
    m.addSectionHeader (me);
    m.addItem (1, "Copy settings");
    m.addItem (2, "Paste settings" + (proc.sliceClipboard != nullptr ? String() : String (" (copy one first)")), proc.sliceClipboard != nullptr);
    for (int j = 0; j < n; ++j)
        if (j != index) { to.addItem (10 + j, ch::sliceName (axis, n, j)); swap.addItem (20 + j, ch::sliceName (axis, n, j)); }
    if (n > 2) { to.addSeparator(); to.addItem (30, "All the others"); }
    m.addSubMenu ("Copy to", to, n > 1);
    m.addSubMenu ("Swap with", swap, n > 1);
    m.addSeparator();
    m.addItem (3, "Reset (clean)");
    Component::SafePointer<SlicePanel> safe (this);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (menuRect().toNearestInt())),
                     [safe, n] (int r)
    {
        if (safe == nullptr || r <= 0) return;
        auto& p = safe->proc; const int i = safe->index;
        if (r == 1) p.sliceClipboard = std::make_unique<ShearProcessor::SliceData> (p.getSlice (i));
        else if (r == 2 && p.sliceClipboard != nullptr) { p.undo.beginNewTransaction ("Paste slice"); p.setSlice (i, *p.sliceClipboard, false); }
        else if (r == 3) { p.undo.beginNewTransaction ("Reset slice"); p.setSlice (i, ShearProcessor::cleanSlice(), false); }
        else if (r >= 10 && r < 14) p.copySliceTo (i, r - 10);
        else if (r >= 20 && r < 24) p.swapSlices (i, r - 20);
        else if (r == 30) { p.undo.beginNewTransaction ("Copy slice"); const auto d = p.getSlice (i); for (int j = 0; j < n; ++j) if (j != i) p.setSlice (j, d, false); }
        if (auto* par = safe->getParentComponent()) par->repaint();
    });
}

SlicePanel::SlicePanel (ShearProcessor& p, int i)
    : index (i), proc (p),
      drive (p, ShearProcessor::sid ("drive", i), "DRIVE", Knob::Beside),
      chr (p, ShearProcessor::sid ("char", i), "CHARACTER", Knob::Beside),
      bias (p, ShearProcessor::sid ("bias", i), "BIAS", Knob::Beside, true),
      mix (p, ShearProcessor::sid ("smix", i), "MIX", Knob::Beside),
      level (p, ShearProcessor::sid ("level", i)),
      solo (p, ShearProcessor::sid ("solo", i), -1, "S", 11, true),
      mute (p, ShearProcessor::sid ("mute", i), -1, "M", 11, true)
{
    for (auto* c : std::initializer_list<Component*> { &drive, &chr, &bias, &mix, &level, &solo, &mute }) addAndMakeVisible (c);
    solo.setTooltip ("Solo: hear only this slice"); mute.setTooltip ("Mute this slice");
    for (auto* k : { &drive, &chr, &bias, &mix }) k->colour = ch::sliceColour (i);
    level.colour = ch::sliceColour (i);
    refresh();
}

void SlicePanel::resized()
{
    const bool narrow = getWidth() < 250;
    const float W = (float) getWidth();
    solo.setBounds ((int) W - 16 - 48, 14, 23, 20);
    mute.setBounds ((int) W - 16 - 23, 14, 23, 20);
    typeBox = { 16, narrow ? 42.0f : 44.0f, W - 32, narrow ? 40.0f : 52.0f };
    const int top = (int) typeBox.getBottom() + (narrow ? 8 : 12);
    Knob* ks[4] = { &drive, &chr, &bias, &mix };
    if (! narrow)
    {
        const int colW = (int) (W - 32 - 6) / 2;
        for (int k = 0; k < 4; ++k) { ks[k]->layout = Knob::Beside; ks[k]->setBounds (14 + (k % 2) * (colW + 6), top + (k / 2) * 56 - 1, colW, 50); }
    }
    else
    {
        const int colW = (int) (W - 32) / 2;
        for (int k = 0; k < 4; ++k) { ks[k]->layout = Knob::Under; ks[k]->setBounds (16 + (k % 2) * colW, top + (k / 2) * 76 - 2, colW, 78); }
    }
    level.setBounds (16, getHeight() - 14 - 16, (int) W - 32, 16);
}

void SlicePanel::refresh()
{
    const int axis = (int) pv (proc, "axis"), n = activeSlices (proc), type = (int) pv (proc, ShearProcessor::sid ("type", index));
    String range;
    if (axis == shr::Band)
    {
        float edges[5] = { 20, pv (proc, "xo1"), pv (proc, "xo2"), pv (proc, "xo3"), 20000 };
        for (int k = 2; k <= 3; ++k) edges[k] = jmax (edges[k], edges[k - 1] * 1.15f);
        const float a = edges[index], b = index == n - 1 ? 20000.0f : edges[index + 1];
        range = (a >= 1000 || b >= 1000) ? fmtHz (a) + String::fromUTF8 ("\xe2\x80\x93") + fmtHz (b) + " Hz" : String (roundToInt (a)) + String::fromUTF8 ("\xe2\x80\x93") + String (roundToInt (b)) + " Hz";
        range = range.replace ("k Hz", " kHz").replace ("k\xe2\x80\x93", "\xe2\x80\x93");
    }
    else if (axis == shr::Time)
    {
        const int h = roundToInt (pv (proc, "cutHit")), b = roundToInt (jmax (pv (proc, "cutBody"), pv (proc, "cutHit") + 4));
        range = index == 0 ? "0" + String::fromUTF8 ("\xe2\x80\x93") + String (h) + " ms"
              : (index == 1 && n == 3) ? String (h) + String::fromUTF8 ("\xe2\x80\x93") + String (b) + " ms"
              : String (index == 1 ? h : b) + String::fromUTF8 (" ms \xe2\x86\x92");
    }
    else if (axis == shr::Texture) range = index == 0 ? "the notes" : index == 1 ? (n == 2 ? "noise, attacks" : "fizz, breath") : "the attacks";
    else if (axis == shr::MidSide) range = index == 0 ? "the centre" : "the width";
    else range = index == 0 ? "upper half" : "lower half";

    const int fam = shr::familyOf (type);
    drive.setLabel (type == shr::Bits ? "RATE" : fam == shr::FamMod ? "DEPTH" : type == shr::CycleBend ? "BEND" : type == shr::CycleSync ? "SYNC" : "DRIVE");
    drive.setTooltip ({});
    if (type == shr::Draw) chr.setTooltip ("MIRROR: 0 plays your whole curve, 100 mirrors its right half (symmetric)"); else chr.setTooltip ({});
    if (fam == shr::FamMod)
    {
        drive.textOverride = [this] { return String (roundToInt (pv (proc, ShearProcessor::sid ("drive", index)) / 36.0f * 100.0f)) + " %"; };
        chr.textOverride = [this] { return shr::modRatioText (pv (proc, ShearProcessor::sid ("char", index)) * 0.01f); };
    }
    else if (shr::isCycle (type))
    {
        // BEND: how far; SYNC: the re-read ratio. CHARACTER: BEND's direction, SYNC's window
        drive.textOverride = [this, type]
        {
            const float d = pv (proc, ShearProcessor::sid ("drive", index)) / 36.0f;
            return type == shr::CycleSync ? String::fromUTF8 ("\xc3\x97") + String (1.0f + 7.0f * jlimit (0.0f, 1.0f, d), 2) : String (roundToInt (d * 100.0f)) + " %";
        };
        chr.textOverride = type == shr::CycleBend ? std::function<String()> ([this]
        {
            const float c = pv (proc, ShearProcessor::sid ("char", index)) * 0.01f;
            return c < 0.4f ? String::fromUTF8 ("\xe2\x88\x92 END") : c > 0.6f ? String ("+ START") : String::fromUTF8 ("\xc2\xb1 MIDDLE");
        }) : std::function<String()> ([this] { return String (roundToInt (pv (proc, ShearProcessor::sid ("char", index)))) + " %"; });
        drive.setTooltip (type == shr::CycleBend ? "BEND: how far each cycle of the sound is bent. For one-note pitched sounds (808, bass, leads)"
                                                 : "SYNC: each cycle re-read up to 8x faster, restarting with every real cycle (hard sync). For one-note pitched sounds");
        chr.setTooltip (type == shr::CycleBend ? "Which way: left bends towards the end of the cycle, middle towards its centre, right towards its start"
                                               : "WINDOW: 0 is hard sync (bright, buzzy), 100 fades each cycle in and out (soft, vocal)");
    }
    else { drive.textOverride = nullptr; chr.textOverride = nullptr; }
    chr.setLabel (String::fromUTF8 (shr::characterName (type)));
    for (auto* k : { &drive, &chr, &bias, &mix }) k->setEnabled (type != shr::Clean);
    bias.setEnabled (fam == shr::FamAnalog || (fam == shr::FamShape && type != shr::Bits && type != shr::Slew && type != shr::Dropout));
    if (fam == shr::FamMod || shr::isCycle (type)) bias.setEnabled (false);
    if (type != shownType || axis != shownAxis || n != shownN || range != shownRange)
    {
        shownType = type; shownAxis = axis; shownN = n; shownRange = range;
        repaint();
    }
}

void SlicePanel::paint (Graphics& g)
{
    auto& F = ch::Fonts::get();
    const int axis = (int) pv (proc, "axis"), n = activeSlices (proc), type = (int) pv (proc, ShearProcessor::sid ("type", index));
    const Colour col = ch::sliceColour (index);
    // header: light, name, range
    const bool selected = proc.selectedSlice() == index + 1;
    if (selected)
    {
        g.setGradientFill (ColourGradient (col.withAlpha (0.45f), 20, 26, col.withAlpha (0.0f), 31, 26, true)); g.fillEllipse (9, 15, 22, 22);
        g.setColour (col); g.fillEllipse (14, 20, 12, 12);
        g.setColour (Colours::white.withAlpha (0.75f)); g.fillEllipse (17, 22, 4, 3);
    }
    else
    {
        g.setColour (Colours::black.withAlpha (0.6f)); g.fillEllipse (14, 20, 12, 12);
        g.setColour (col.withAlpha (0.28f)); g.fillEllipse (15.5f, 21.5f, 9, 9);
        g.setColour (col.withAlpha (0.55f)); g.drawEllipse (14.5f, 20.5f, 11, 11, 1.0f);
    }
    const auto name = ch::sliceName (axis, n, index);
    const Font nf = F.raj (18, 2);
    ch::raisedText (g, name, nf, ch::ink, { 32, 14, 200, 22 });
    const float nw = textWidth (nf, name), room = (float) getWidth() - 16 - 52 - 30 - (32 + nw + 8);
    {
        const auto mr = menuRect();
        ch::steel (g, mr, false, isMouseOver (true) && mr.contains (getMouseXYRelative().toFloat()));
        g.setColour (ch::soft);
        for (int k = -1; k <= 1; ++k) g.fillEllipse (mr.getCentreX() + k * 5.0f - 1.3f, mr.getCentreY() - 1.3f, 2.6f, 2.6f);
    }
    // the range: smaller if it does not fit, left out if it still does not
    for (float px : { 14.0f, 12.0f })
        if (textWidth (F.raj (px, 0, 500), shownRange) <= room) { drawText (g, shownRange, F.raj (px, 0, 500), ch::dim, { 32 + nw + 8, 15, room, 22 }); break; }

    // the type box: a small curve, the type and its family; click for the list
    ch::wellBox (g, typeBox);
    const float ih = typeBox.getHeight() < 50 ? 30.0f : 36.0f;
    Rectangle<float> mini (typeBox.getX() + 12, typeBox.getCentreY() - ih * 0.5f, 56, ih);
    const lfo::Shape drawShape = type == shr::Draw ? proc.getCurve (index) : lfo::Shape();
    if (type == shr::Draw) { g.setColour (ch::sliceColour (index).withAlpha (0.12f)); g.fillRoundedRectangle (mini.expanded (4, 2), 3); }
    g.setColour (Colour (0xff2c323a)); g.drawHorizontalLine ((int) mini.getCentreY(), mini.getX(), mini.getRight());
    {
        Path p;
        const float dr = mpv (proc, ShearProcessor::sid ("drive", index)), cc = mpv (proc, ShearProcessor::sid ("char", index)) * 0.01f, bb = mpv (proc, ShearProcessor::sid ("bias", index)) * 0.01f;
        for (int x = 0; x <= 56; ++x)
        {
            const float v = std::sin (MathConstants<float>::twoPi * x / 56.0f);
            const float y = jlimit (-1.1f, 1.1f, type == shr::Draw ? drawnCurve (drawShape, v, dr, cc, bb) : typeCurve (type, v, x / 56.0f, dr, cc, bb));
            const float py = mini.getCentreY() - y * (ih * 0.42f);
            if (x == 0) p.startNewSubPath (mini.getX() + x, py); else p.lineTo (mini.getX() + x, py);
        }
        g.setColour (col); g.strokePath (p, PathStrokeType (1.6f));
    }
    const bool narrow = getWidth() < 250;
    const Rectangle<float> tx (mini.getRight() + 10, typeBox.getY(), typeBox.getRight() - mini.getRight() - 34, typeBox.getHeight());
    if (narrow)
    {
        float px = 17.0f;
        while (px > 11.0f && textWidth (F.raj (px, 1.5f), shr::typeName (type)) > tx.getWidth()) px -= 1.0f;
        drawText (g, shr::typeName (type), F.raj (px, px < 14 ? 0.5f : 1.5f), ch::ink, tx);
    }
    else
    {
        drawText (g, shr::typeName (type), F.raj (21, 2), ch::ink, tx.withTrimmedBottom (tx.getHeight() * 0.42f).translated (0, 2), Justification::bottomLeft);
        // under the type: its family, or for SHAPE its category; tighter if it does not fit
        String fam = type == shr::Draw ? String ("DRAW ") + String::fromUTF8 ("\xc2\xb7 CLICK THE CURVE TO EDIT") : shr::familyOf (type) == shr::FamMod ? String ("MOD ") + String::fromUTF8 ("\xc2\xb7 CARRIER \xc3\x97") + shr::modRatioText (pv (proc, ShearProcessor::sid ("char", index)) * 0.01f).substring (1)
                   : shr::isCycle (type) ? String ("CYCLE ") + String::fromUTF8 ("\xc2\xb7 ONE-NOTE SOUNDS")
                   : shr::familyOf (type) == shr::FamShape ? String ("SHAPE ") + String::fromUTF8 ("\xc2\xb7 ") + shr::shapeGroupName (shr::shapeGroupOf (type)) : String (shr::familyName (shr::familyOf (type)));
        if (textWidth (F.raj (12, 1.5f, 600), fam) > tx.getWidth()) fam = shr::shapeGroupName (shr::shapeGroupOf (type));
        Font famF = F.raj (12, 3, 600);
        for (float sp : { 3.0f, 1.5f, 0.5f }) { famF = F.raj (12, sp, 600); if (textWidth (famF, fam) <= tx.getWidth()) break; }
        drawText (g, fam, famF, ch::faint, tx.withTrimmedTop (tx.getHeight() * 0.6f).translated (0, -1), Justification::topLeft);
    }
    drawText (g, String::fromUTF8 ("\xe2\x96\xbe"), F.raj (14), ch::faint, { typeBox.getRight() - 24, typeBox.getY(), 16, typeBox.getHeight() }, Justification::centred);
}

void SlicePanel::mouseDown (const MouseEvent& e)
{
    if (menuRect().contains (e.position) || (e.mods.isPopupMenu() && e.position.y < 40)) { showSliceMenu(); return; }
    if (proc.selectedSlice() != index + 1) { proc.setSelectedSlice (index + 1); if (auto* par = getParentComponent()) par->repaint(); }
    const bool drawType = (int) pv (proc, ShearProcessor::sid ("type", index)) == shr::Draw;
    if (drawType && Rectangle<float> (typeBox.getX(), typeBox.getY(), 80, typeBox.getHeight()).contains (e.position))
    {
        if (onEditCurve) onEditCurve (index);
        return;
    }
    if (typeBox.contains (e.position))
    {
        PopupMenu m;
        const int cur = (int) pv (proc, ShearProcessor::sid ("type", index));
        m.addItem (1, "CLEAN", true, cur == shr::Clean);
        m.addSectionHeader ("ANALOG");
        for (int t = 0; t < shr::kTypes; ++t) if (shr::familyOf (t) == shr::FamAnalog) m.addItem (t + 1, shr::typeName (t), true, cur == t);
        // SHAPE: one sub-list per category
        m.addSectionHeader ("SHAPE");
        for (int g = 0; g < shr::kShapeGroups; ++g)
        {
            PopupMenu sub;
            for (int t : shr::shapeGroupTypes (g)) sub.addItem (t + 1, shr::typeName (t), true, cur == t);
            m.addSubMenu (shr::shapeGroupName (g), sub, true, nullptr, shr::shapeGroupOf (cur) == g);
        }
        m.addSectionHeader ("SPECTRAL");
        for (int t = 0; t < shr::kTypes; ++t) if (shr::familyOf (t) == shr::FamSpectral) m.addItem (t + 1, shr::typeName (t), true, cur == t);
        m.addSectionHeader ("MOD (CARRIER TAB)");
        const char* modText[] = { "FM   phase / frequency mod", "AM   amplitude mod", "RM   ring mod", "PD   phase distortion" };
        for (int t = shr::ModFM; t <= shr::ModPD; ++t) m.addItem (t + 1, modText[t - shr::ModFM], true, cur == t);
        SafePointer<SlicePanel> safe (this);
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (typeBox.toNearestInt())), [safe] (int r)
        {
            if (safe == nullptr || r <= 0) return;
            setPv (safe->proc, ShearProcessor::sid ("type", safe->index), (float) (r - 1));
            safe->refresh(); safe->repaint();
            if (r - 1 == shr::Draw && safe->onEditCurve) safe->onEditCurve (safe->index);
        });
        return;
    }
    proc.setSelectedSlice (index + 1);   // a click on the slice shows it on the scope
}

// ============================================================ display
Display::Display (ShearProcessor& p) : proc (p)
{
    for (int i = 0; i < kFft; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (MathConstants<float>::twoPi * i / kFft);
}

float Display::bandX (float hz) const { return 560.0f * std::log (jmax (20.0f, hz) / 20.0f) / std::log (1000.0f); }
float Display::timeX (float ms) const { return 560.0f * std::sqrt (jlimit (0.0f, 1000.0f, ms) / 1000.0f); }

int Display::numTabs() const { return 1 + activeSlices (proc); }
Rectangle<float> Display::tabRect (int i) const
{
    auto& F = ch::Fonts::get();
    const int axis = (int) pv (proc, "axis"), n = activeSlices (proc);
    float x = 840 - 12;
    for (int k = numTabs() - 1; k >= 0; --k)
    {
        const String t = k == 0 ? String ("FULL") : ch::sliceShort (axis, n, k - 1);
        const float w = textWidth (F.raj (11, 1), t) + 14;
        x -= w;
        if (k == i) return { x, 8, w, 22 };
        x -= 2;
    }
    return {};
}

void Display::tick()
{
    auto& e = proc.engine;
    const int pos = e.ringPos.load (std::memory_order_relaxed);
    for (int i = 0; i < shr::Engine::kRing; ++i)
    {
        const int k = (pos + i) % shr::Engine::kRing;
        inSnap[(size_t) i] = e.ringIn[(size_t) k]; outSnap[(size_t) i] = e.ringOut[(size_t) k];
    }
    // levels
    double si = 0, so = 0; const int N = 4800;
    for (int i = shr::Engine::kRing - N; i < shr::Engine::kRing; ++i) { si += inSnap[(size_t) i] * inSnap[(size_t) i]; so += outSnap[(size_t) i] * outSnap[(size_t) i]; }
    auto toDb = [] (double ms) { return (float) (10.0 * std::log10 (ms + 1e-12)); };
    inDb = 0.8f * inDb + 0.2f * toDb (si / N); outDb = 0.8f * outDb + 0.2f * toDb (so / N);
    // the columns
    const int w = e.cols.write.load();
    for (int i = 0; i < shr::Columns::kN; ++i)
    {
        const size_t k = (size_t) ((w + i) % shr::Columns::kN);
        cols[(size_t) i] = { e.cols.inMax[k].load(), e.cols.outMax[k].load(), e.cols.outMin[k].load(), e.cols.s0[k].load(), e.cols.s1[k].load(), e.cols.s2[k].load(), e.cols.hit[k].load() };
    }
    // spectra (BAND)
    if ((int) pv (proc, "axis") == shr::Band)
    {
        const double fs = proc.sampleRateNow();
        for (int which = 0; which < 2; ++which)
        {
            auto& src = which == 0 ? inSnap : outSnap;
            auto& dst = which == 0 ? specIn : specOut;
            std::fill (fftBuf.begin(), fftBuf.end(), 0.0f);
            for (int i = 0; i < kFft; ++i) fftBuf[(size_t) i] = src[(size_t) (shr::Engine::kRing - kFft + i)] * win[(size_t) i];
            fft.performFrequencyOnlyForwardTransform (fftBuf.data(), true);
            for (int x = 0; x < 560; ++x)
            {
                const double f0 = 20.0 * std::pow (1000.0, x / 560.0), f1 = 20.0 * std::pow (1000.0, (x + 1) / 560.0);
                const double bf0 = f0 * kFft / fs, bf1 = f1 * kFft / fs;
                float m = 0;
                if (bf1 - bf0 < 1.0)
                {
                    const double bc = jlimit (1.0, kFft / 2.0 - 2.0, 0.5 * (bf0 + bf1));
                    const int bi = (int) bc; const float fr = (float) (bc - bi);
                    m = fftBuf[(size_t) bi] * (1 - fr) + fftBuf[(size_t) bi + 1] * fr;
                }
                else { const int b0 = jlimit (1, kFft / 2 - 1, (int) bf0), b1 = jlimit (b0, kFft / 2 - 1, (int) bf1); for (int b = b0; b <= b1; ++b) m = jmax (m, fftBuf[(size_t) b]); }
                const float db = 20.0f * std::log10 (m * 4.0f / kFft + 1e-9f) + 4.5f * (float) std::log2 (jmax (1.0, f0 / 100.0)) * 0.5f;   // a gentle tilt: bass and top read alike
                tmpDb[(size_t) x] = db;
            }
            for (int x = 0; x < 560; ++x)
            {
                float acc = 0, wsum = 0;
                for (int k = -4; k <= 4; ++k) { const int j = jlimit (0, 559, x + k); const float w = 1.0f - std::abs (k) / 5.0f; acc += tmpDb[(size_t) j] * w; wsum += w; }
                const float db = acc / wsum;
                auto& d = dst[(size_t) x];
                d = db > d ? 0.5f * d + 0.5f * db : 0.85f * d + 0.15f * db;
            }
        }
        // the view's range follows the loudest part: up at once, down slowly, so loud sounds never go off the top
        float mx = -120.0f;
        for (int x = 0; x < 560; ++x) mx = jmax (mx, specIn[(size_t) x], specOut[(size_t) x]);
        const float want = jlimit (-48.0f, 24.0f, mx + 4.0f);
        specTop = want > specTop ? want : specTop + 0.02f * (want - specTop);
    }
}

void Display::paint (Graphics& g)
{
    auto& F = ch::Fonts::get();
    const auto r = getLocalBounds().toFloat();
    {
        Graphics::ScopedSaveState s (g);
        Path clip; clip.addRoundedRectangle (r, 8); g.reduceClipRegion (clip);
        g.fillAll (ch::glass);
        const int axis = (int) pv (proc, "axis");
        Rectangle<float> left (0, 0, 560, 210);
        if (! editorOpen) switch (axis)
        {
            case shr::Band: paintBand (g, left); break;
            case shr::Texture: paintTexture (g, left); break;
            case shr::Polarity: paintPolarity (g, left); break;
            case shr::MidSide: paintTexture (g, left); break;
            default: paintTime (g, left); break;
        }
        paintScope (g, { 560, 0, 280, 210 });
        // the glass: deep at the top
        ColourGradient sh (Colours::black.withAlpha (0.9f), 0, 0, Colours::transparentBlack, 0, 16, false);
        g.setGradientFill (sh); g.fillRect (r.withHeight (16));
        // info line
        const String io = "IN " + (inDb < -90 ? String::fromUTF8 ("\xe2\x88\x92\xe2\x88\x9e") : String (inDb, 1).replace ("-", String::fromUTF8 ("\xe2\x88\x92")))
                        + String::fromUTF8 (" \xc2\xb7 OUT ") + (outDb < -90 ? String::fromUTF8 ("\xe2\x88\x92\xe2\x88\x9e") : String (outDb, 1).replace ("-", String::fromUTF8 ("\xe2\x88\x92"))) + " dB RMS";
        if (! editorOpen) drawText (g, io, F.monoF (11), ch::faint, { 14, 186, 300, 16 });
        static const char* hints[] = { "DRAG A CUT TO MOVE IT", "TONE, NOISE AND ATTACKS, PULLED APART", "DRAG THE CENTRE LINE: BIAS", "DRAG A CUT TO MOVE IT", "THE CENTRE AND THE WIDTH, APART" };
        if (! editorOpen) drawText (g, hints[jlimit (0, 4, axis)], F.monoF (11), ch::faint, { 240, 186, 306, 16 }, Justification::centredRight);
    }
}

void Display::paintBand (Graphics& g, Rectangle<float>)
{
    auto& F = ch::Fonts::get();
    const int n = activeSlices (proc), sel = proc.selectedSlice();
    float e[5] = { 0, 0, 0, 0, 560 };
    float xo[3] = { pv (proc, "xo1"), pv (proc, "xo2"), pv (proc, "xo3") };
    for (int k = 1; k < 3; ++k) xo[k] = jmax (xo[k], xo[k - 1] * 1.15f);
    for (int k = 1; k < n; ++k) e[k] = bandX (xo[k - 1]);
    e[n] = 560;
    for (int i = 0; i < n; ++i)
    {
        const Colour c = ch::sliceColour (i);
        g.setColour (c.withAlpha (i == sel - 1 ? 0.13f : 0.06f));
        g.fillRect (e[i], 0.0f, e[i + 1] - e[i], 210.0f);
    }
    // grid
    g.setColour (ch::grid);
    for (float hz : { 30.f, 100.f, 300.f, 1000.f, 3000.f, 10000.f }) g.drawVerticalLine ((int) bandX (hz), 30, 178);
    auto spec = [&] (const std::vector<float>& s) { Path p; for (int x = 0; x < 560; x += 2) { const float y = jlimit (34.0f, 178.0f, 34.0f + (specTop - s[(size_t) x]) * (144.0f / 78.0f)); if (x == 0) p.startNewSubPath ((float) x, y); else p.lineTo ((float) x, y); } return p; };
    g.setColour (Colour (0xff3a414a)); g.strokePath (spec (specIn), PathStrokeType (1.2f));
    g.setColour (ch::ink); g.strokePath (spec (specOut), PathStrokeType (1.8f));
    // the cuts: a slanted blade with a handle
    for (int k = 1; k < n; ++k)
    {
        Path cut; cut.startNewSubPath (e[k] + 9, 0); cut.lineTo (e[k] - 9, 210);
        g.setColour (Colour (0xffcfd5dc).withAlpha (hoverCut == k - 1 || dragCut == k - 1 ? 1.0f : 0.85f)); g.strokePath (cut, PathStrokeType (1.5f));
        g.fillRoundedRectangle (e[k] - 8, 90, 16, 30, 3);
        g.setColour (Colour (0xff6b737d)); for (int j = 0; j < 3; ++j) g.fillRect (e[k] - 4, 98.0f + j * 6, 8.0f, 1.0f);
    }
    for (int k = 1; k < n; ++k)
    {
        const auto prm = "xo" + String (k);
        const auto rs = proc.routesFor (prm);
        if (rs.empty()) continue;
        const float x = bandX (modCut (prm));
        Path p; p.startNewSubPath (x + 9, 0); p.lineTo (x - 9, 210);
        Path d; const float ds[] = { 4, 3 }; PathStrokeType (1.4f).createDashedStroke (d, p, ds, 2);
        g.setColour (ch::lfoColour (rs.front().lfo)); g.fillPath (d);
    }
    // labels
    for (int i = 0; i < n; ++i)
    {
        const auto name = ch::sliceName (shr::Band, n, i);
        const Font f = F.raj (14, 3);
        drawText (g, name, f, ch::sliceColour (i), { e[i] + 14, 8, 200, 18 });
    }
    // the axis
    const char* ticks[] = { "30", "100", "300", "1k", "3k", "10k Hz" };
    const float hz[] = { 30, 100, 300, 1000, 3000, 10000 };
    for (int i = 0; i < 6; ++i) drawText (g, ticks[i], F.monoF (10), Colour (0xff4f5761), { bandX (hz[i]) + 3, 166, 60, 12 });
}

void Display::paintTexture (Graphics& g, Rectangle<float>)
{
    auto& F = ch::Fonts::get();
    const int n = activeSlices (proc), sel = proc.selectedSlice();
    const float laneH = 180.0f / n;
    const int axisNow = (int) pv (proc, "axis");
    const bool ms = axisNow == shr::MidSide;
    const char* sub[3] = { ms ? "the centre" : "the notes", ms ? "the width" : (n == 2 ? "noise, attacks" : "fizz, breath"), "the attacks" };
    float peak = 1e-4f;
    for (auto& c : cols) peak = jmax (peak, c.s0, c.s1, c.s2);
    for (int s = 0; s < n; ++s)
    {
        const float y0 = s * laneH, mid = y0 + laneH * 0.5f + 8;
        if (s > 0) { g.setColour (ch::grid); g.drawHorizontalLine ((int) y0, 0, 560); }
        if (s == sel - 1) { g.setColour (ch::sliceColour (s).withAlpha (0.06f)); g.fillRect (0.0f, y0, 560.0f, laneH); }
        Path p, fill;
        const float amp = laneH * 0.36f;
        for (int i = 0; i < shr::Columns::kN; ++i)
        {
            const auto& c = cols[(size_t) i];
            float v = s == 0 ? c.s0 : s == 1 ? c.s1 : c.s2;
            if (n == 2 && s == 1 && ! ms) v = jmax (c.s1, c.s2);
            const float a = std::sqrt (v / peak) * amp;
            const float x = 560.0f * i / (shr::Columns::kN - 1);
            if (i == 0) { p.startNewSubPath (x, mid - a); fill.startNewSubPath (x, mid - a); } else { p.lineTo (x, mid - a); fill.lineTo (x, mid - a); }
        }
        for (int i = shr::Columns::kN - 1; i >= 0; --i)
        {
            const auto& c = cols[(size_t) i];
            float v = s == 0 ? c.s0 : s == 1 ? c.s1 : c.s2;
            if (n == 2 && s == 1 && ! ms) v = jmax (c.s1, c.s2);
            fill.lineTo (560.0f * i / (shr::Columns::kN - 1), mid + std::sqrt (v / peak) * amp);
        }
        fill.closeSubPath();
        const Colour col = ch::sliceColour (s);
        g.setColour (col.withAlpha (0.14f)); g.fillPath (fill);
        g.setColour (col); g.strokePath (p, PathStrokeType (s == 1 ? 1.2f : 1.8f));
        const auto name = ch::sliceName (axisNow, n, s);
        const Font f = F.raj (14, 3);
        drawText (g, name, f, col, { 14, y0 + 8, 200, 18 });
        drawText (g, sub[s], F.raj (14, 0, 500), ch::faint, { 14 + textWidth (f, name) + 6, y0 + 8, 200, 18 });
    }
}

void Display::paintPolarity (Graphics& g, Rectangle<float>)
{
    auto& F = ch::Fonts::get();
    const double fs = proc.sampleRateNow();
    const int W = (int) (0.045 * fs), end = shr::Engine::kRing - 8;
    // start the window at a rising zero crossing of the input, so a steady note stands still
    int start = end - W;
    for (int i = end - W; i > end - W - (int) (0.03 * fs) && i > 1; --i)
        if (inSnap[(size_t) i - 1] < 0 && inSnap[(size_t) i] >= 0) { start = i; break; }
    float pk = 1e-3f;
    for (int i = start; i < start + W; ++i) pk = jmax (pk, std::abs (inSnap[(size_t) i]), std::abs (outSnap[(size_t) i]));
    polEnvShown = 0.85f * polEnvShown + 0.15f * pk;
    const float sc = 74.0f / jmax (0.05f, polEnvShown);
    const float bias = pv (proc, "polBias") * 0.01f;
    const float cy = 100.0f, lineY = cy - jlimit (-90.0f, 90.0f, bias * 0.8f * polEnvShown * sc);
    Path dry, pos, neg, posF, negF;
    for (int x = 0; x <= 560; x += 2)
    {
        const int i = start + (int) ((double) x / 560.0 * W);
        const float yi = cy - inSnap[(size_t) i] * sc, yo = cy - outSnap[(size_t) i] * sc;
        const float yp = jmin (yo, lineY), yn = jmax (yo, lineY);
        if (x == 0) { dry.startNewSubPath (0, yi); pos.startNewSubPath (0, yp); neg.startNewSubPath (0, yn); posF.startNewSubPath (0, lineY); negF.startNewSubPath (0, lineY); }
        else { dry.lineTo ((float) x, yi); pos.lineTo ((float) x, yp); neg.lineTo ((float) x, yn); }
        posF.lineTo ((float) x, yp); negF.lineTo ((float) x, yn);
    }
    posF.lineTo (560, lineY); posF.closeSubPath(); negF.lineTo (560, lineY); negF.closeSubPath();
    const Colour cp = ch::sliceColour (0), cn = ch::sliceColour (1);
    g.setColour (cp.withAlpha (0.10f)); g.fillPath (posF);
    g.setColour (cn.withAlpha (0.16f)); g.fillPath (negF);
    {
        Path dashed; const float d[] = { 3, 3 };
        PathStrokeType (1.0f).createDashedStroke (dashed, dry, d, 2);
        g.setColour (Colour (0xff3a414a)); g.fillPath (dashed);
    }
    g.setColour (cp); g.strokePath (pos, PathStrokeType (1.8f));
    g.setColour (cn); g.strokePath (neg, PathStrokeType (1.8f));
    g.setColour (Colour (0xffcfd5dc).withAlpha (dragCut == 0 || hoverCut == 0 ? 1.0f : 0.85f));
    g.drawLine (0, lineY, 560, lineY, 1.5f);
    g.fillRoundedRectangle (272, lineY - 7, 16, 14, 3);
    const auto t0 = shr::typeName ((int) pv (proc, "type1")), t1 = shr::typeName ((int) pv (proc, "type2"));
    const Font f = F.raj (14, 3);
    const auto n0 = ch::sliceName (shr::Polarity, 2, 0), n1 = ch::sliceName (shr::Polarity, 2, 1);
    drawText (g, n0, f, cp, { 14, 8, 200, 18 }); drawText (g, t0, F.raj (14, 0, 500), ch::faint, { 14 + textWidth (f, n0) + 6, 8, 200, 18 });
    drawText (g, n1, f, cn, { 14, 160, 200, 18 }); drawText (g, t1, F.raj (14, 0, 500), ch::faint, { 14 + textWidth (f, n1) + 6, 160, 200, 18 });
}

void Display::paintTime (Graphics& g, Rectangle<float>)
{
    auto& F = ch::Fonts::get();
    const int n = activeSlices (proc), sel = proc.selectedSlice();
    const float hit = pv (proc, "cutHit"), body = jmax (pv (proc, "cutBody"), hit + 4);
    // from the newest hit on (each column is 2.5 ms); with no hit, the last second
    int from = 0;
    for (int i = shr::Columns::kN - 1; i >= 0; --i) if (cols[(size_t) i].hit) { from = i; break; }
    float pk = 1e-3f; for (int i = from; i < shr::Columns::kN; ++i) pk = jmax (pk, cols[(size_t) i].in, cols[(size_t) i].mx, -cols[(size_t) i].mn);
    const float sc = 90.0f / pk, cy = 105.0f;
    const float cuts[2] = { timeX (hit), timeX (body) };
    for (int s = 0; s < n; ++s)
    {
        const float x0 = s == 0 ? 0.0f : cuts[s - 1], x1 = s == n - 1 ? 560.0f : cuts[s];
        if (s == sel - 1) { g.setColour (ch::sliceColour (s).withAlpha (0.07f)); g.fillRect (x0, 0.0f, x1 - x0, 210.0f); }
    }
    g.setColour (Colour (0xff252a31)); g.drawHorizontalLine ((int) cy, 0, 560);
    // the input (faint) and the output, coloured by the slice each moment belongs to
    Path dry;
    for (int i = from; i < shr::Columns::kN; ++i)
    {
        const float x = timeX ((i - from) * 2.5f), a = cols[(size_t) i].in * sc * 0.6f;
        if (i == from) dry.startNewSubPath (x, cy - a); else dry.lineTo (x, cy - a);
    }
    g.setColour (Colour (0xff2b3139)); g.strokePath (dry, PathStrokeType (1.0f));
    for (int s = 0; s < n; ++s)
    {
        Path p;
        bool started = false;
        for (int i = from; i < shr::Columns::kN; ++i)
        {
            const float ms = (i - from) * 2.5f;
            const int seg = ms < hit ? 0 : (n == 3 && ms >= body) ? 2 : 1;
            if (seg != s && ! (seg == s + 1 && started)) { if (started && seg > s) break; continue; }
            const float x = timeX (ms);
            const auto& c = cols[(size_t) i];
            if (! started) { p.startNewSubPath (x, cy - c.mx * sc); started = true; } else p.lineTo (x, cy - c.mx * sc);
            p.lineTo (x, cy - c.mn * sc);
            if (seg != s) break;
        }
        g.setColour (ch::sliceColour (s)); g.strokePath (p, PathStrokeType (1.4f));
    }
    for (int k = 0; k < n - 1; ++k)
    {
        const float x = cuts[k];
        Path cut; cut.startNewSubPath (x + 6, 0); cut.lineTo (x - 6, 210);
        g.setColour (Colour (0xffcfd5dc).withAlpha (hoverCut == k || dragCut == k ? 1.0f : 0.85f)); g.strokePath (cut, PathStrokeType (1.5f));
        g.fillRoundedRectangle (x - 8, 90, 16, 30, 3);
        g.setColour (Colour (0xff6b737d)); for (int j = 0; j < 3; ++j) g.fillRect (x - 4, 98.0f + j * 6, 8.0f, 1.0f);
    }
    for (int k = 0; k < n - 1; ++k)
    {
        const String prm = k == 0 ? "cutHit" : "cutBody";
        const auto rs = proc.routesFor (prm);
        if (rs.empty()) continue;
        const float x = timeX (modCut (prm));
        Path p; p.startNewSubPath (x + 6, 0); p.lineTo (x - 6, 210);
        Path d; const float ds[] = { 4, 3 }; PathStrokeType (1.4f).createDashedStroke (d, p, ds, 2);
        g.setColour (ch::lfoColour (rs.front().lfo)); g.fillPath (d);
    }
    const Font f = F.raj (14, 3);
    for (int s = 0; s < n; ++s)
    {
        const float x0 = s == 0 ? 14.0f : cuts[s - 1] + 12;
        const auto name = ch::sliceName (shr::Time, n, s);
        drawText (g, name, f, ch::sliceColour (s), { x0, 10, 200, 18 });
    }
    for (float ms : { 10.f, 50.f, 100.f, 250.f, 500.f })
        drawText (g, String ((int) ms) + (ms == 500 ? " ms" : ""), F.monoF (10), Colour (0xff4f5761), { timeX (ms) + 3, 166, 60, 12 });
}

void Display::paintScope (Graphics& g, Rectangle<float> r)
{
    auto& F = ch::Fonts::get();
    g.setColour (Colour (0xff252a31)); g.drawVerticalLine ((int) r.getX(), 0, r.getBottom());
    drawText (g, "SCOPE", F.raj (15, 2), ch::ink, { r.getX() + 14, 10, 80, 18 });
    const int axis = (int) pv (proc, "axis"), n = activeSlices (proc);
    const int sel = jlimit (0, n, proc.selectedSlice());
    for (int i = 0; i < numTabs(); ++i)
    {
        const auto tr = tabRect (i);
        ch::steel (g, tr, i == sel);
        drawText (g, i == 0 ? String ("FULL") : ch::sliceShort (axis, n, i - 1), F.raj (11, 1), i == sel ? Colour (0xff14171b) : Colour (0xffaeb5bd), tr.translated (0, 0.5f), Justification::centred);
    }
    const Rectangle<float> v (r.getX() + 14, 40, 252, 150);
    const float cy = v.getCentreY(), A = 62.0f;
    g.setColour (Colour (0xff3a414a)); g.drawHorizontalLine ((int) cy, v.getX(), v.getRight());
    const Colour col = sel == 0 ? ch::accent : ch::sliceColour (sel - 1);
    auto dashedLine = [&] (const Path& p) { Path d; const float ds[] = { 3, 3 }; PathStrokeType (1.0f).createDashedStroke (d, p, ds, 2); g.setColour (Colour (0xff3a414a)); g.fillPath (d); };
    String caption;
    Path line, live;
    // the live sound, small, along the centre line
    const int liveN = 2048;
    if (sel == 0)
    {
        // FULL: one cycle of the output, found from the input's pitch
        const int end = shr::Engine::kRing - 8;
        // the pitch: rising zero crossings of the input, low-passed (so hats and clicks do not count) and with a little hysteresis
        const int from = end - 6000;
        std::vector<float> lp ((size_t) (end - from + 1));
        { float z = 0, pk = 1e-4f; const float a = 1.0f - std::exp (-MathConstants<float>::twoPi * 500.0f / (float) proc.sampleRateNow());
          for (int i = from; i <= end; ++i) { z += a * (inSnap[(size_t) i] - z); lp[(size_t) (i - from)] = z; pk = jmax (pk, std::abs (z)); }
          for (auto& v : lp) v /= pk; }
        int z1 = -1, z0 = -1; bool armed = false;
        for (int i = end; i > from + 1; --i)
        {
            const float a = lp[(size_t) (i - from)], b = lp[(size_t) (i - 1 - from)];
            if (a > 0.15f) armed = true;
            if (armed && b < 0 && a >= 0) { armed = false; if (z1 < 0) z1 = i; else if (i < z1 - 20) { z0 = i; break; } }
        }
        if (z0 < 0 || z1 - z0 > 4800) { z1 = end; z0 = end - 1024; }
        float pk = 1e-3f; for (int i = z0; i <= z1; ++i) pk = jmax (pk, std::abs (inSnap[(size_t) i]), std::abs (outSnap[(size_t) i]));
        Path dry;
        for (int x = 0; x <= 252; x += 2)
        {
            const int i = z0 + (int) ((double) x / 252.0 * (z1 - z0));
            const float yo = cy - jlimit (-1.2f, 1.2f, outSnap[(size_t) i] / pk) * A, yi = cy - inSnap[(size_t) i] / pk * A;
            if (x == 0) { line.startNewSubPath (v.getX(), yo); dry.startNewSubPath (v.getX(), yi); } else { line.lineTo (v.getX() + x, yo); dry.lineTo (v.getX() + x, yi); }
        }
        dashedLine (dry);
        const double hz = proc.sampleRateNow() / jmax (1, z1 - z0);
        caption = (z1 - z0 == 1024 ? String ("NO STEADY NOTE YET") : "ONE CYCLE OF THE OUTPUT " + String::fromUTF8 ("\xc2\xb7 ") + noteOf (hz));
        for (int x = 0; x <= 252; x += 2)
        {
            const int i = shr::Engine::kRing - liveN + (int) ((double) x / 252.0 * liveN) - 1;
            const float y = cy - jlimit (-1.0f, 1.0f, outSnap[(size_t) i]) * 18.0f;
            if (x == 0) live.startNewSubPath (v.getX(), y); else live.lineTo (v.getX() + x, y);
        }
    }
    else
    {
        // a slice: one cycle through its type, as set; the live input runs through the same curve
        const int s = sel - 1;
        const int t = (int) pv (proc, ShearProcessor::sid ("type", s));
        const float dr = mpv (proc, ShearProcessor::sid ("drive", s)), cc = mpv (proc, ShearProcessor::sid ("char", s)) * 0.01f, bb = mpv (proc, ShearProcessor::sid ("bias", s)) * 0.01f;
        const lfo::Shape drawShape = t == shr::Draw ? proc.getCurve (s) : lfo::Shape();
        auto curveAt = [&] (float v, float x01) { return t == shr::Draw ? drawnCurve (drawShape, v, dr, cc, bb) : typeCurve (t, v, x01, dr, cc, bb); };
        Path dry;
        for (int x = 0; x <= 252; ++x)
        {
            const float sv = std::sin (MathConstants<float>::twoPi * x / 252.0f);
            const float y = cy - jlimit (-1.2f, 1.2f, curveAt (sv, x / 252.0f)) * A;
            if (x == 0) { line.startNewSubPath (v.getX(), y); dry.startNewSubPath (v.getX(), cy - sv * A); } else { line.lineTo (v.getX() + x, y); dry.lineTo (v.getX() + x, cy - sv * A); }
        }
        dashedLine (dry);
        caption = t == shr::Clean ? String ("CLEAN: PASSES UNTOUCHED")
                : t == shr::CycleBend ? "ONE CYCLE THROUGH BEND" + String::fromUTF8 (" \xc2\xb7 ") + String (roundToInt (dr / 36.0f * 100.0f)) + " %"
                : t == shr::CycleSync ? "ONE CYCLE THROUGH SYNC" + String::fromUTF8 (" \xc2\xb7 \xc3\x97") + String (1.0f + 7.0f * jlimit (0.0f, 1.0f, dr / 36.0f), 2)
                : "ONE CYCLE THROUGH " + String (shr::typeName (t)) + String::fromUTF8 (" \xc2\xb7 +") + String (roundToInt (dr)) + " dB";
        for (int x = 0; x <= 252; x += 2)
        {
            const int i = shr::Engine::kRing - liveN + (int) ((double) x / 252.0 * liveN) - 1;
            const float in = jlimit (-1.0f, 1.0f, inSnap[(size_t) i]);
            const float y = cy - jlimit (-1.2f, 1.2f, curveAt (in, x / 252.0f)) * 18.0f;
            if (x == 0) live.startNewSubPath (v.getX(), y); else live.lineTo (v.getX() + x, y);
        }
    }
    Path fill (line); fill.lineTo (v.getRight(), cy); fill.lineTo (v.getX(), cy); fill.closeSubPath();
    g.setColour (col.withAlpha (0.16f)); g.fillPath (fill);
    g.setColour (col); g.strokePath (line, PathStrokeType (2.0f));
    g.setColour (ch::live.withAlpha (0.9f)); g.strokePath (live, PathStrokeType (1.4f));
    drawText (g, caption, F.monoF (10), ch::faint, { v.getX(), 190, 252, 14 });
}

int Display::cutAt (Point<float> p) const
{
    const int axis = (int) pv (proc, "axis"), n = activeSlices (proc);
    if (p.x >= 560) return -1;
    if (axis == shr::Band)
    {
        float xo[3] = { pv (proc, "xo1"), pv (proc, "xo2"), pv (proc, "xo3") };
        for (int k = 1; k < 3; ++k) xo[k] = jmax (xo[k], xo[k - 1] * 1.15f);
        for (int k = 0; k < n - 1; ++k)
        {
            const float x = bandX (xo[k]) + 9.0f - 18.0f * p.y / 210.0f;
            if (std::abs (p.x - x) < 9) return k;
        }
    }
    else if (axis == shr::Time)
    {
        const float hit = pv (proc, "cutHit"), body = jmax (pv (proc, "cutBody"), hit + 4);
        const float c[2] = { timeX (hit), timeX (body) };
        for (int k = 0; k < n - 1; ++k) if (std::abs (p.x - (c[k] + 6.0f - 12.0f * p.y / 210.0f)) < 9) return k;
    }
    else if (axis == shr::Polarity) return 0;
    return -1;
}

String Display::cutParam (int cut) const
{
    const int axis = (int) pv (proc, "axis");
    if (cut < 0) return {};
    return axis == shr::Band ? "xo" + String (cut + 1) : axis == shr::Time ? (cut == 0 ? String ("cutHit") : String ("cutBody")) : axis == shr::Polarity ? String ("polBias") : String();
}
float Display::modCut (const String& param) const
{
    auto* p = proc.apvts.getParameter (param);
    if (p == nullptr) return 0.0f;
    return p->convertFrom0to1 (modulatedNorm (proc, param, p->getValue()));
}
bool Display::isInterestedInDragSource (const SourceDetails& d) { return lfoFromDrag (d) >= 0 && ! editorOpen; }
void Display::itemDropped (const SourceDetails& d)
{
    const int l = lfoFromDrag (d);
    const auto prm = cutParam (cutAt (d.localPosition.toFloat()));
    hoverCut = -1;
    if (l < 0 || prm.isEmpty()) return;
    bool had = false; for (auto& r : proc.routesFor (prm)) had |= r.lfo == l;
    if (! had) proc.setRoute (l, prm, 0.15f);
    proc.selectedLfo = l; repaint();
}

void Display::mouseMove (const MouseEvent& e)
{
    const int c = cutAt (e.position);
    const int axis = (int) pv (proc, "axis");
    if (c != hoverCut) { hoverCut = c; repaint(); }
    setMouseCursor (c >= 0 ? (axis == shr::Polarity ? MouseCursor::UpDownResizeCursor : MouseCursor::LeftRightResizeCursor) : MouseCursor::NormalCursor);
}

void Display::mouseDown (const MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        const auto prm = cutParam (cutAt (e.position));
        if (prm.isNotEmpty()) showModMenu (proc, prm, this, Rectangle<int> (0, 0, 76, 20).withCentre (e.getPosition()));
        return;
    }
    // scope tabs
    for (int i = 0; i < numTabs(); ++i) if (tabRect (i).translated (560 * 0, 0).contains (e.position)) { proc.setSelectedSlice (i); repaint(); return; }
    dragCut = cutAt (e.position);
    const int axis = (int) pv (proc, "axis"), n = activeSlices (proc);
    if (dragCut >= 0)
    {
        const String id = axis == shr::Band ? "xo" + String (dragCut + 1) : axis == shr::Time ? (dragCut == 0 ? "cutHit" : "cutBody") : String ("polBias");
        if (auto* p = proc.apvts.getParameter (id)) p->beginChangeGesture();
        mouseDrag (e);
        return;
    }
    if (e.position.x < 560)
    {
        // a click on a region shows that slice on the scope
        int s = 0;
        if (axis == shr::Band)
        {
            float xo[3] = { pv (proc, "xo1"), pv (proc, "xo2"), pv (proc, "xo3") };
            for (int k = 1; k < 3; ++k) xo[k] = jmax (xo[k], xo[k - 1] * 1.15f);
            for (int k = 0; k < n - 1; ++k) if (e.position.x > bandX (xo[k])) s = k + 1;
        }
        else if (axis == shr::Texture) s = jlimit (0, n - 1, (int) (e.position.y / (180.0f / n)));
        else if (axis == shr::Time)
        {
            const float hit = pv (proc, "cutHit"), body = jmax (pv (proc, "cutBody"), hit + 4);
            s = e.position.x < timeX (hit) ? 0 : (n == 3 && e.position.x >= timeX (body)) ? 2 : 1;
        }
        proc.setSelectedSlice (s + 1);
        repaint();
    }
}

void Display::mouseDrag (const MouseEvent& e)
{
    if (dragCut < 0) return;
    const int axis = (int) pv (proc, "axis");
    if (axis == shr::Band)
    {
        const float x = e.position.x - 9.0f + 18.0f * e.position.y / 210.0f;
        float hz = 20.0f * std::pow (1000.0f, jlimit (0.0f, 1.0f, x / 560.0f));
        const float lo = dragCut > 0 ? pv (proc, "xo" + String (dragCut)) * 1.15f : 30.0f;
        const float hi = dragCut < 2 ? pv (proc, "xo" + String (dragCut + 2)) / 1.15f : 16000.0f;
        const int n = activeSlices (proc);
        hz = jlimit (lo, dragCut < n - 2 ? hi : 16000.0f, hz);
        if (auto* p = proc.apvts.getParameter ("xo" + String (dragCut + 1))) p->setValueNotifyingHost (p->convertTo0to1 (hz));
    }
    else if (axis == shr::Time)
    {
        const float x = jlimit (0.0f, 560.0f, e.position.x - 6.0f + 12.0f * e.position.y / 210.0f);
        float ms = 1000.0f * (x / 560.0f) * (x / 560.0f);
        if (dragCut == 0) ms = jmin (ms, pv (proc, "cutBody") - 4.0f);
        else ms = jmax (ms, pv (proc, "cutHit") + 4.0f);
        if (auto* p = proc.apvts.getParameter (dragCut == 0 ? "cutHit" : "cutBody")) p->setValueNotifyingHost (p->convertTo0to1 (ms));
    }
    else
    {
        const float sc = 74.0f / jmax (0.05f, polEnvShown);
        const float b = (100.0f - e.position.y) / (0.8f * jmax (0.05f, polEnvShown) * sc);
        if (auto* p = proc.apvts.getParameter ("polBias")) p->setValueNotifyingHost (p->convertTo0to1 (jlimit (-100.0f, 100.0f, b * 100.0f)));
    }
    repaint();
}

void Display::mouseUp (const MouseEvent&)
{
    if (dragCut < 0) return;
    const int axis = (int) pv (proc, "axis");
    const String id = axis == shr::Band ? "xo" + String (dragCut + 1) : axis == shr::Time ? (dragCut == 0 ? "cutHit" : "cutBody") : String ("polBias");
    if (auto* p = proc.apvts.getParameter (id)) p->endChangeGesture();
    dragCut = -1;
}

// ============================================================ FILTER
FilterPanel::FilterPanel (ShearProcessor& p)
    : proc (p),
      hz (p, "fKey", 0, "HZ", 12), key (p, "fKey", 1, "KEY", 12), pre (p, "fPost", 0, "PRE", 12), post (p, "fPost", 1, "POST", 12),
      on { { p, "fSlice", 0, "ALL", 11 }, { p, "fSlice", 1, "1", 11 }, { p, "fSlice", 2, "2", 11 }, { p, "fSlice", 3, "3", 11 }, { p, "fSlice", 4, "4", 11 } },
      cutoff (p, "cutoff", "CUTOFF", Knob::Under), morph (p, "morph", "MORPH", Knob::Under), spread (p, "spread", "SPREAD", Knob::Under, true),
      res (p, "res", "RES", Knob::Under), drive (p, "fDrive", "DRIVE", Knob::Under), mix (p, "fMix", "MIX", Knob::Under)
{
    for (auto* c : std::initializer_list<Component*> { &hz, &key, &pre, &post, &cutoff, &morph, &spread, &res, &drive, &mix }) addAndMakeVisible (c);
    for (auto& b : on) addAndMakeVisible (b);
    hz.setTooltip ("CUTOFF in Hz"); key.setTooltip ("CUTOFF snaps to the notes of the key");
    pre.setTooltip ("The filter before the distortion"); post.setTooltip ("The filter after the distortion");
    cutoff.textOverride = [this]
    {
        const float c = pv (proc, "cutoff");
        if (pv (proc, "fKey") > 0.5f) return noteOf (shr::snapToKey (c, proc.keyTonic(), proc.keyMinor())) + " KEY";
        return fmtHz (c) + " Hz";
    };
    morph.textOverride = [this]
    {
        const int t = (int) pv (proc, "fType"); const float m = pv (proc, "morph") * 0.01f;
        if (t == shr::FVowel) { const char* v = "AEIOU"; const float pos = m * 4; const int i0 = jmin (3, (int) pos); return String::charToString (v[i0]) + String::fromUTF8 (" \xe2\x80\xba ") + String::charToString (v[i0 + 1]) + " " + String (roundToInt ((pos - i0) * 100)) + "%"; }
        if (t == shr::FClassic) return String (m < 0.5f ? "LP" : "BP") + String::fromUTF8 (" \xe2\x80\xba ") + (m < 0.5f ? "BP" : "HP") + " " + String (roundToInt (std::fmod (m * 2, 1.0f) * 100)) + "%";
        if (t == shr::FNotchPeak || t == shr::FComb) return String (roundToInt ((m * 2 - 1) * 100)) + "%";
        if (t == shr::FReject) return String (0.2f + 3.8f * m, 1) + " OCT";
        if (t == shr::FDiffuser) return String (shr::diffuserStages (m)) + " ST";
        return String (roundToInt (m * 100)) + "%";
    };
}

void FilterPanel::resized()
{
    const int W = getWidth();
    key.setBounds (W - 14 - 44, 12, 44, 26); hz.setBounds (W - 14 - 44 - 2 - 40, 12, 40, 26);
    typeBox = { 14, 48, (float) W - 28, 32 };
    pre.setBounds (14, 90, 42, 26); post.setBounds (58, 90, 46, 26);
    view = { 14, 126, (float) W - 28, 136 };
    Knob* ks[6] = { &cutoff, &morph, &spread, &res, &drive, &mix };
    const int cw = (W - 28) / 3;
    for (int k = 0; k < 6; ++k) ks[k]->setBounds (14 + (k % 3) * cw, 270 + (k / 3) * 84, cw, 78);
    refresh();
}

void FilterPanel::refresh()
{
    auto& F = ch::Fonts::get();
    const int axis = (int) pv (proc, "axis"), n = activeSlices (proc);
    int x = getWidth() - 14;
    for (int i = n; i >= 0; --i)
    {
        const String t = i == 0 ? String ("ALL") : ch::sliceShort (axis, n, i - 1);
        on[i].setText (t);
        const int w = (int) textWidth (F.raj (11, 1), t) + (n >= 4 ? 10 : 14);
        x -= w; on[i].setBounds (x, 90, w, 26); x -= 2;
        on[i].setVisible (true);
    }
    for (int i = n + 1; i < 5; ++i) on[i].setVisible (false);
    onLeft = x;
    const bool en = pv (proc, "fMix") > 0.0f || pv (proc, "fb") > 0.0f;
    ignoreUnused (en);
    const int fs = (int) pv (proc, "fSlice");
    if (fs > n) for (auto& b : on) b.repaint();
    computeResponse();
}

void FilterPanel::computeResponse()
{
    const int type = (int) pv (proc, "fType");
    float cut = mpv (proc, "cutoff");
    if (pv (proc, "fKey") > 0.5f) cut = (float) shr::snapToKey (cut, proc.keyTonic(), proc.keyMinor());
    // rounded a little, so an LFO sweeping it redraws often enough to look smooth but not on every tiny step
    auto q = [] (float v, float st) { return String (std::round (v / st) * st); };
    const String sig = String (type) + "|" + q (std::log2 (jmax (1.0f, cut)), 0.01f) + "|" + q (mpv (proc, "morph"), 0.5f) + "|" + q (mpv (proc, "spread"), 0.05f) + "|" + q (mpv (proc, "res"), 0.5f) + "|" + q (mpv (proc, "fDrive"), 0.25f);
    if (sig == respFor) return;
    const bool typeChanged = ! respFor.startsWith (String (type) + "|");
    respFor = sig;
    if (typeChanged) repaint();       // the type's name and its morph text too (a preset, undo, automation)
    // the response: an impulse through the same filter, then its spectrum
    const double fs = proc.sampleRateNow();
    if (type == shr::FDiffuser)
    {
        // an all-pass is flat in level: show what it does in time instead. A saw through it, one cycle once it has
        // settled, the cycle as long as a synth's wavetable frame (2048 samples at 44.1 kHz): the edge becomes a chirp
        shr::MorphFilter d; d.prepare (fs);
        d.set (type, cut, mpv (proc, "morph") * 0.01, 0.0, mpv (proc, "res") * 0.01, 0.0);
        const double per = fs * 2048.0 / 44100.0;
        const int settle = (int) std::min (fs * 2.0, per * 60.0), len = (int) std::lround (per);
        std::vector<float> one ((size_t) len);
        for (int i = 0; i < settle + len; ++i)
        {
            const double ph = std::fmod (i / per, 1.0);
            const float y = d.process (0, (float) (0.5 * (1.0 - 2.0 * ph)));
            if (i >= settle) one[(size_t) (i - settle)] = y;
        }
        float pk = 1e-6f; for (float v : one) pk = std::max (pk, std::abs (v));
        wave.assign (232, 0.0f);
        for (int x = 0; x < 232; ++x) wave[(size_t) x] = one[(size_t) std::min (len - 1, x * len / 232)] / pk;
        respL.assign (232, 0.0f); respR.assign (232, 0.0f);
        repaint();
        return;
    }
    wave.clear();
    shr::MorphFilter f; f.prepare (fs);
    f.set (type, cut, mpv (proc, "morph") * 0.01, mpv (proc, "spread"), mpv (proc, "res") * 0.01, 0.0);
    constexpr int N = 8192;
    dsp::FFT fft (13);
    respL.assign (232, 0); respR.assign (232, 0);
    for (int c = 0; c < 2; ++c)
    {
        std::vector<float> buf ((size_t) N * 2, 0.0f);
        for (int i = 0; i < N; ++i) buf[(size_t) i] = f.process (c, i == 0 ? 0.01f : 0.0f) * 100.0f;
        fft.performFrequencyOnlyForwardTransform (buf.data(), true);
        auto& dst = c == 0 ? respL : respR;
        for (int x = 0; x < 232; ++x)
        {
            const double hzv = 20.0 * std::pow (1000.0, x / 231.0);
            const int b = jlimit (1, N / 2 - 1, (int) std::lround (hzv * N / fs));
            dst[(size_t) x] = 20.0f * std::log10 (buf[(size_t) b] + 1e-6f);
        }
    }
    repaint();
}

void FilterPanel::paint (Graphics& g)
{
    auto& F = ch::Fonts::get();
    ch::raisedText (g, "FILTER", F.raj (17, 2), ch::ink, { 14, 14, 120, 22 });
    // the type: arrows step, the middle opens the list
    ch::wellBox (g, typeBox);
    const int t = (int) pv (proc, "fType");
    drawText (g, String::fromUTF8 ("\xe2\x97\x82"), F.raj (15), ch::faint, typeBox.withWidth (24), Justification::centred);
    drawText (g, String::fromUTF8 ("\xe2\x96\xb8"), F.raj (15), ch::faint, typeBox.withTrimmedLeft (typeBox.getWidth() - 24), Justification::centred);
    const Font nf = F.raj (15, 2);
    const String name = String::fromUTF8 (shr::filterName (t));
    drawText (g, name, nf, ch::ink, typeBox.withTrimmedLeft (24).withTrimmedRight (24));
    drawText (g, String::fromUTF8 (shr::filterMorphText (t)), F.raj (15, 2, 500), ch::faint, typeBox.withTrimmedLeft (24 + textWidth (nf, name) + 8).withTrimmedRight (24));
    drawText (g, "ON", F.raj (12, 2, 600), ch::dim, { (float) onLeft - 26, 90, 24, 26 }, Justification::centredRight);

    // the response, both sides (SPREAD moves them apart)
    g.setColour (Colour (0xff0b0d10)); g.fillRoundedRectangle (view, 4);
    {
        Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (view.toNearestInt());
        ColourGradient sh (Colours::black.withAlpha (0.9f), 0, view.getY(), Colours::transparentBlack, 0, view.getY() + 6, false);
        g.setGradientFill (sh); g.fillRect (view.withHeight (6));
        const float cy = view.getCentreY();
        g.setColour (ch::grid); g.drawHorizontalLine ((int) cy, view.getX(), view.getRight());
        auto curve = [&] (const std::vector<float>& d) { Path p; for (int x = 0; x < (int) d.size(); ++x) { const float px = view.getX() + view.getWidth() * x / 231.0f, py = jlimit (view.getY() + 4, view.getBottom() - 4, cy - d[(size_t) x] * 2.2f); if (x == 0) p.startNewSubPath (px, py); else p.lineTo (px, py); } return p; };
        if ((int) pv (proc, "fType") == shr::FRing)
        {
            // ring modulation has no fixed curve: show the carrier (its shape follows MORPH)
            const float mo = mpv (proc, "morph") * 0.01f;
            Path p;
            for (int x = 0; x <= 232; ++x)
            {
                const float sn = std::sin (MathConstants<float>::twoPi * 4.0f * x / 232.0f), sq = std::tanh (sn * (1 + 20 * mo)) / std::tanh (1 + 20 * mo);
                const float px = view.getX() + view.getWidth() * x / 232.0f, py = cy - (sn + (sq - sn) * mo) * view.getHeight() * 0.32f;
                if (x == 0) p.startNewSubPath (px, py); else p.lineTo (px, py);
            }
            g.setColour (ch::accent); g.strokePath (p, PathStrokeType (1.8f));
            const float c = mpv (proc, "cutoff");
            drawText (g, "CARRIER " + fmtHz (c) + " Hz", F.monoF (10), ch::faint, { view.getX() + 8, view.getY() + 6, 160, 12 });
        }
        else if ((int) pv (proc, "fType") == shr::FDiffuser && ! wave.empty())
        {
            // DIFFUSER: one cycle of a saw after it, filled to the middle (the chirp is the edge spread out in time)
            const bool active = pv (proc, "fMix") > 0.0f;
            const float a = active ? 1.0f : 0.4f, h = view.getHeight() * 0.40f;
            Path p, fp;
            for (int x = 0; x < (int) wave.size(); ++x)
            {
                const float px = view.getX() + view.getWidth() * x / 231.0f, py = cy - wave[(size_t) x] * h;
                if (x == 0) { p.startNewSubPath (px, py); fp.startNewSubPath (px, cy); }
                p.lineTo (px, py); fp.lineTo (px, py);
            }
            fp.lineTo (view.getRight(), cy); fp.closeSubPath();
            g.setColour (ch::accent.withAlpha (0.16f * a)); g.fillPath (fp);
            g.setColour (ch::accent.withAlpha (a)); g.strokePath (p, PathStrokeType (1.6f));
            const int stages = shr::diffuserStages (mpv (proc, "morph") * 0.01);
            drawText (g, String (stages) + (stages == 1 ? " STAGE" : " STAGES") + String::fromUTF8 ("  \xc2\xb7  A SAW THROUGH IT"), F.monoF (10), ch::faint, { view.getX() + 8, view.getY() + 6, 220, 12 });
        }
        else if (! respL.empty())
        {
            const bool active = pv (proc, "fMix") > 0.0f || (pv (proc, "fb") > 0.0f && pv (proc, "rThru") > 0.5f);
            const float a = active ? 1.0f : 0.4f;
            Path l = curve (respL), r = curve (respR);
            Path fl (l); fl.lineTo (view.getRight(), view.getBottom()); fl.lineTo (view.getX(), view.getBottom()); fl.closeSubPath();
            g.setColour (ch::accent.withAlpha (0.14f * a)); g.fillPath (fl);
            if (std::abs (pv (proc, "spread")) > 0.05f) { g.setColour (ch::soft.withAlpha (0.7f * a)); g.strokePath (r, PathStrokeType (1.3f)); }
            g.setColour (ch::accent.withAlpha (a)); g.strokePath (l, PathStrokeType (1.8f));
        }
        drawText (g, std::abs (pv (proc, "spread")) > 0.05f ? String::fromUTF8 ("L \xe2\x94\x81  R \xe2\x94\x81") : String ("L + R"), F.monoF (10), ch::faint, { view.getX() + 8, view.getBottom() - 17, 100, 12 });
        if (pv (proc, "fb") > 0.0f && pv (proc, "rThru") > 0.5f)
            drawText (g, String::fromUTF8 ("FEEDBACK \xe2\x86\xba RUNS THROUGH"), F.monoF (10), ch::faint, { view.getRight() - 168, view.getBottom() - 17, 160, 12 }, Justification::centredRight);
        if (pv (proc, "fMix") <= 0.0f) drawText (g, "MIX AT 0: FILTER OFF", F.monoF (10), ch::faint, { view.getRight() - 168, view.getY() + 6, 160, 12 }, Justification::centredRight);
    }
}

void FilterPanel::mouseDown (const MouseEvent& e)
{
    if (! typeBox.contains (e.position)) return;
    const int t = (int) pv (proc, "fType");
    const auto& order = shr::filterOrder();
    int at = 0; for (int i = 0; i < (int) order.size(); ++i) if (order[(size_t) i] == t) at = i;
    const int nOrd = (int) order.size();
    if (e.position.x < typeBox.getX() + 26) { setPv (proc, "fType", (float) order[(size_t) ((at + nOrd - 1) % nOrd)]); }
    else if (e.position.x > typeBox.getRight() - 26) { setPv (proc, "fType", (float) order[(size_t) ((at + 1) % nOrd)]); }
    else
    {
        PopupMenu m;
        String group;
        for (int i : order)
        {
            if (group != shr::filterGroup (i)) { group = shr::filterGroup (i); m.addSectionHeader (group); }
            m.addItem (i + 1, String::fromUTF8 (shr::filterName (i)) + "   " + String::fromUTF8 (shr::filterMorphText (i)), true, i == t);
        }
        SafePointer<FilterPanel> safe (this);
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (typeBox.toNearestInt())), [safe] (int r)
        { if (safe != nullptr && r > 0) { setPv (safe->proc, "fType", (float) (r - 1)); safe->refresh(); safe->repaint(); } });
        return;
    }
    refresh(); repaint();
}

// ============================================================ RESONATE
ResonatePanel::ResonatePanel (ShearProcessor& p)
    : proc (p),
      feedback (p, "fb", "FEEDBACK", Knob::Under), decay (p, "decay", "DECAY", Knob::Under), tone (p, "rTone", "TONE", Knob::Under, true), pitch (p, "rPitch", "PITCH", Knob::Under),
      autoKey (p, "rMode", 0, "KEY", 13), midi (p, "rMode", 1, "MIDI", 13), free (p, "rMode", 2, "FREE HZ", 13), thru (p, "rThru", -1, String::fromUTF8 ("\xe2\x86\xba THROUGH FILTER"), 13),
      cSrc { { p, "carSrc", 0, "TRACK", 11 }, { p, "carSrc", 1, "MIDI", 11 }, { p, "carSrc", 2, "KEY", 11 }, { p, "carSrc", 3, "FREE", 11 }, { p, "carSrc", 4, "SIDE", 11 } },
      cShape { { p, "carShape", 0, "SINE", 11 }, { p, "carShape", 1, "TRI", 11 }, { p, "carShape", 2, "SAW", 11 }, { p, "carShape", 3, "SQUARE", 11 } },
      cSide { { p, "carSide", 0, "ITS PITCH", 11 }, { p, "carSide", 1, "ITS SOUND", 11 } },
      wType { { p, "wmType", 0, "OFF", 11 }, { p, "wmType", 1, "FM", 11 }, { p, "wmType", 2, "AM", 11 }, { p, "wmType", 3, "RM", 11 }, { p, "wmType", 4, "PD", 11 } },
      wPlace { { p, "wmPost", 0, "PRE", 11 }, { p, "wmPost", 1, "POST", 11 } },
      oct (p, "carOct", "OCT"),
      semi (p, "carSemi", "SEMI"), fine (p, "carFine", "FINE"), hz (p, "carHz", "HZ"), wDepth (p, "wmDepth", "DEPTH"), wRatio (p, "wmRatio", "RATIO")
{
    for (auto& b : cSrc) addChildComponent (b);
    for (auto& b : cShape) addChildComponent (b);
    for (auto& b : cSide) addChildComponent (b);
    for (auto& b : wType) addChildComponent (b);
    for (auto& b : wPlace) addChildComponent (b);
    for (auto* c : std::initializer_list<Component*> { &oct, &semi, &fine, &hz, &wDepth, &wRatio }) addChildComponent (c);
    wType[0].setTooltip ("No MOD on the whole sound"); wType[1].setTooltip ("FM on the whole sound"); wType[2].setTooltip ("AM on the whole sound");
    wType[3].setTooltip ("RM on the whole sound"); wType[4].setTooltip ("PD on the whole sound");
    wPlace[0].setTooltip ("Before the split: the slices distort the modulated sound"); wPlace[1].setTooltip ("After the slices: the distorted sound gets modulated");
    cSrc[0].setTooltip ("Follows the pitch of the sound itself (single notes)"); cSrc[1].setTooltip ("Follows the MIDI notes sent to SHEAR");
    cSrc[2].setTooltip ("The home note of the key"); cSrc[3].setTooltip ("Any frequency (HZ)"); cSrc[4].setTooltip ("Another track, sent to SHEAR's sidechain input");
    wRatio.textOverride = [this] { return shr::modRatioText (pv (proc, "wmRatio") * 0.01f); };
    cSide[0].setTooltip ("The carrier follows the sidechain's pitch"); cSide[1].setTooltip ("The sidechain's sound itself is the carrier");
    for (auto* c : std::initializer_list<Component*> { &feedback, &decay, &tone, &pitch, &autoKey, &midi, &free, &thru }) addAndMakeVisible (c);
    autoKey.setTooltip ("Rings on the home note of the key"); midi.setTooltip ("Rings on the last MIDI note sent to SHEAR"); free.setTooltip ("Rings at any pitch");
    thru.setTooltip ("The ring runs through the FILTER on every pass");
    pitch.textOverride = [this]
    {
        const int mode = (int) pv (proc, "rMode");
        const float pp = pv (proc, "rPitch");
        if (mode == shr::FreeHz) return fmtHz (30.0f * std::pow (2000.0f / 30.0f, pp)) + " Hz";
        const int oct = roundToInt (pp * 4.0f) - 2;
        const String o = oct == 0 ? String ("0 oct") : (oct > 0 ? "+" : String::fromUTF8 ("\xe2\x88\x92")) + String (std::abs (oct)) + " oct";
        if (mode == shr::MidiNote && proc.lastMidiNote() < 0) return String ("NO NOTE ") + o;
        return noteOf (proc.engine.resHz.load()) + " " + String::fromUTF8 ("\xc2\xb7 ") + o;
    };
}

void ResonatePanel::showTab (int t)
{
    tab = t;
    for (auto* c : std::initializer_list<Component*> { &feedback, &decay, &tone, &pitch, &autoKey, &midi, &free, &thru }) c->setVisible (t == 0);
    for (auto& b : cSrc) b.setVisible (t == 1);
    for (auto& b : cShape) b.setVisible (t == 1);
    for (auto& b : wType) b.setVisible (t == 1);
    for (auto& b : wPlace) b.setVisible (t == 1);
    for (auto* c : std::initializer_list<Component*> { &oct, &semi, &fine, &hz, &wDepth, &wRatio }) c->setVisible (t == 1);
    refresh();
    repaint();
}

void ResonatePanel::resized()
{
    const int W = getWidth();
    {
        const int bw = (W - 28 - 8) / 5;
        for (int i = 0; i < 5; ++i) cSrc[i].setBounds (14 + i * (bw + 2), 44, i == 4 ? W - 14 - (14 + 4 * (bw + 2)) : bw, 24);
        const int sw = (W - 28 - 6) / 4;
        for (int i = 0; i < 4; ++i) cShape[i].setBounds (14 + i * (sw + 2), 72, i == 3 ? W - 14 - (14 + 3 * (sw + 2)) : sw, 24);
        oct.setBounds (14, 102, W - 28, 24);
        const int cw = (W - 28) / 3;
        semi.setBounds (14, 130, cw, 34); fine.setBounds (14 + cw, 130, cw, 34); hz.setBounds (14 + 2 * cw, 130, cw, 34);
        const int hw = (W - 28 - 2 - 96) / 2;
        cSide[0].setBounds (14 + 96, 168, hw, 22); cSide[1].setBounds (14 + 96 + hw + 2, 168, W - 14 - (14 + 96 + hw + 2), 22);
        // MOD on the whole sound
        for (int i = 0; i < 5; ++i) wType[i].setBounds (14 + i * (bw + 2), 214, i == 4 ? W - 14 - (14 + 4 * (bw + 2)) : bw, 24);
        const int vw = (W - 28 - 96) / 2;
        wDepth.setBounds (14, 246, vw, 34); wRatio.setBounds (14 + vw, 246, vw, 34);
        wPlace[0].setBounds (W - 14 - 94, 250, 46, 24); wPlace[1].setBounds (W - 14 - 46, 250, 46, 24);
    }
    keyBox = { 14 + 40.0f, 46, (float) W - 28 - 40, 30 };
    Knob* ks[4] = { &feedback, &decay, &tone, &pitch };
    const int cw = (W - 28) / 4;
    for (int k = 0; k < 4; ++k) ks[k]->setBounds (14 + k * cw, 86, cw, 78);
    const int bw = (W - 28 - 4) / 3;
    autoKey.setBounds (14, 176, bw, 28); midi.setBounds (14 + bw + 2, 176, bw, 28); free.setBounds (14 + 2 * (bw + 2), 176, W - 28 - 2 * (bw + 2), 28);
    thru.setBounds (14, 210, W - 28, 28);
}

void ResonatePanel::refresh()
{
    const bool sideSrc = (int) pv (proc, "carSrc") == shr::CarSide;
    for (auto& b : cSide) b.setVisible (tab == 1 && sideSrc);
    hz.setEnabled ((int) pv (proc, "carSrc") == shr::CarFree);
    const bool wOn = (int) pv (proc, "wmType") > 0;
    wDepth.setEnabled (wOn); wRatio.setEnabled (wOn);
    for (auto& b : wPlace) b.enabledLook = wOn;
    if (tab == 1) { repaint (0, 0, getWidth(), 40); repaint (0, 160, getWidth(), 56); }
    const String k = keyText (proc.keyTonic(), proc.keyMinor()) + (proc.keyDetected() ? "A" : "L");
    if (k != shownKey) { shownKey = k; repaint(); }
    pitch.repaint();
}

void ResonatePanel::paint (Graphics& g)
{
    auto& F = ch::Fonts::get();
    // tabs: RESONATE | CARRIER
    for (int i = 0; i < 2; ++i)
    {
        const auto r = tabRect (i);
        if (i == tab) ch::raisedText (g, i == 0 ? "RESONATE" : "CARRIER", F.raj (17, 2), ch::ink, r, Justification::centredLeft);
        else drawText (g, i == 0 ? "RESONATE" : "CARRIER", F.raj (17, 2), ch::faint, r, Justification::centredLeft);
    }
    g.setColour (ch::accent); g.fillRect (tabRect (tab).getX(), tabRect (tab).getBottom() + 1, tab == 0 ? 92.0f : 80.0f, 2.0f);
    if (tab == 1)
    {
        // the carrier: what the MOD slices (FM AM RM PD) are moved by
        const double hzv = proc.engine.carrierHz.load();
        const int src = (int) pv (proc, "carSrc");
        String state;
        if (src == shr::CarTrack) state = proc.engine.trackVoiced.load() ? "TRACKING" : "LISTENING";
        else if (src == shr::CarMidi) state = proc.lastMidiNote() >= 0 ? "MIDI" : "NO NOTE YET: TRACKING";
        else if (src == shr::CarKey) state = proc.keyTonic() >= 0 ? keyText (proc.keyTonic(), proc.keyMinor()) : "NO KEY YET: TRACKING";
        else if (src == shr::CarSide) state = proc.engine.sideActive.load() ? (pv (proc, "carSide") > 0.5f ? "SIDECHAIN SOUND" : "SIDECHAIN PITCH") : "NO SIDECHAIN: TRACKING";
        else state = "FREE";
        drawText (g, noteOf (hzv) + String::fromUTF8 (" \xc2\xb7 ") + fmtHz ((float) hzv) + " Hz", F.monoF (11), ch::accent, { (float) getWidth() - 160, 14, 146, 22 }, Justification::centredRight);
        if (src == shr::CarSide) drawText (g, "SIDECHAIN AS", F.raj (11, 2, 600), ch::dim, { 14, 168, 96, 22 });
        else drawText (g, state, F.monoF (10), ch::faint, { 14, 168, (float) getWidth() - 28, 22 });
        // MOD on the whole sound
        g.setColour (Colour (0xff2a2f36)); g.fillRect (14.0f, 196.0f, (float) getWidth() - 28, 1.0f);
        drawText (g, "WHOLE SOUND", F.raj (12, 2.5f), ch::soft, { 14, 198, 140, 14 });
        drawText (g, (int) pv (proc, "wmType") > 0 ? "MOD ON EVERYTHING" : "SLICES ONLY", F.monoF (9.5f), ch::faint, { (float) getWidth() - 174, 198, 160, 14 }, Justification::centredRight);
        return;
    }
    const double hz = proc.engine.resHz.load();
    const bool on = pv (proc, "fb") > 0.0f;
    drawText (g, on ? String ("RINGS AT ") + fmtHz ((float) hz) + " Hz" : String ("FEEDBACK 0: OFF"), F.monoF (11), on ? ch::accent : ch::faint, { (float) getWidth() - 160, 14, 146, 22 }, Justification::centredRight);
    drawText (g, "KEY", F.raj (12, 2, 600), ch::dim, { 14, keyBox.getY(), 40, keyBox.getHeight() });
    ch::wellBox (g, keyBox);
    drawText (g, String::fromUTF8 ("\xe2\x97\x82"), F.raj (15), ch::faint, keyBox.withWidth (24), Justification::centred);
    drawText (g, String::fromUTF8 ("\xe2\x96\xb8"), F.raj (15), ch::faint, keyBox.withTrimmedLeft (keyBox.getWidth() - 24), Justification::centred);
    const bool det = proc.keyDetected();
    const String kt = keyText (proc.keyTonic(), proc.keyMinor());
    const Font kf = F.monoF (13, true);
    drawText (g, kt, kf, ch::ink, keyBox.withTrimmedLeft (26));
    drawText (g, det ? "AUTO" : "LOCKED", F.raj (12, 2, 600), det ? ch::accent : ch::dim, keyBox.withTrimmedRight (28), Justification::centredRight);
    drawText (g, "CUTOFF KEY, the ring and the carrier's KEY follow this key.", F.raj (12, 0, 500), ch::faint, { 14, 246, (float) getWidth() - 28, 18 });
}

void ResonatePanel::mouseDown (const MouseEvent& e)
{
    for (int i = 0; i < 2; ++i) if (tabRect (i).contains (e.position)) { showTab (i); return; }
    if (tab != 0 || ! keyBox.contains (e.position)) return;
    const int cur = (int) pv (proc, "key");
    if (e.position.x < keyBox.getX() + 26) setPv (proc, "key", (float) ((cur + 24) % 25));
    else if (e.position.x > keyBox.getRight() - 26) setPv (proc, "key", (float) ((cur + 1) % 25));
    else
    {
        PopupMenu m, maj, mn;
        static const char* n[12] = { "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
        m.addItem (1, "AUTO (listens to the sound)", true, cur == 0);
        for (int i = 0; i < 12; ++i) { maj.addItem (2 + i, String (n[i]) + " MAJOR", true, cur == 1 + i); mn.addItem (14 + i, String (n[i]) + " MINOR", true, cur == 13 + i); }
        m.addSubMenu ("MAJOR", maj); m.addSubMenu ("MINOR", mn);
        SafePointer<ResonatePanel> safe (this);
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (keyBox.toNearestInt())), [safe] (int r)
        { if (safe != nullptr && r > 0) { setPv (safe->proc, "key", (float) (r - 1)); safe->repaint(); } });
    }
    repaint();
}

// ============================================================ OUTPUT, MOVE
OutputPanel::OutputPanel (ShearProcessor& p)
    : proc (p), match (p, "lvlMatch", -1, "LEVEL MATCH", 12), linear (p, "linear", -1, "LINEAR PHASE", 12), clip (p, "clip", -1, String::fromUTF8 ("CLIP \xe2\x88\x92" "0.1"), 12), heat (p),
      tilt (p, "tilt", "TILT", Knob::Under, true), dyn (p, "dyn", "DYNAMICS", Knob::Under, true), glue (p, "glue", "GLUE", Knob::Under),
      mix (p, "mix", "MIX", Knob::Under), out (p, "out", "OUTPUT", Knob::Under, true),
      glueBus (p, "glueMode", 0, "BUS", 10), glueOtt (p, "glueMode", 1, "OTT", 10)
{
    for (auto* c : std::initializer_list<Component*> { &match, &linear, &clip, &heat, &tilt, &dyn, &glue, &mix, &out, &glueBus, &glueOtt }) addAndMakeVisible (c);
    glue.setTooltip ("Holds the distorted sound together. BUS: one compressor. OTT: three bands, each squeezed from above and lifted from below; GLUE is how deep");
    glueBus.setTooltip ("GLUE as a bus compressor: one gentle squeeze on everything");
    glueOtt.setTooltip ("GLUE as OTT: three bands, loud parts pulled down, quiet parts lifted up. Dense, loud, in your face");
    glue.textOverride = [this]
    {
        const int a = roundToInt (pv (proc, "glue"));
        const float gr = proc.engine.glueReduction.load();
        if (a == 0) return String ("OFF");
        if ((int) pv (proc, "glueMode") == 1)
        {
            const float up = proc.engine.glueLift.load();
            return (gr > 0.5f || up > 0.5f) ? String::fromUTF8 ("\xe2\x88\x92") + String (roundToInt (gr)) + " +" + String (roundToInt (up)) + " dB" : String (a) + " %";
        }
        return gr > 0.1f ? String::fromUTF8 ("\xe2\x88\x92") + String (gr, 1) + " dB" : String (a) + " %";
    };
    match.setTooltip ("Keeps the loudness of the input, so you judge the sound, not the volume");
    clip.setTooltip ("Catches peaks at -0.1 dBFS");
    linear.setTooltip ("SHEAR BY BAND: the cuts in linear phase. Nothing in the split turns the phase, so no peaks are raised for nothing before a limiter. Adds about 53 ms of latency (the host makes up for it)");
    for (auto* k : { &tilt, &dyn, &glue, &mix, &out }) k->colour = ch::accent;
    tilt.textOverride = [this] { const float t = pv (proc, "tilt"); return std::abs (t) < 0.5f ? String ("0") : (t > 0 ? "+" : String::fromUTF8 ("\xe2\x88\x92")) + String (std::abs (t) * 0.06f, 1) + " dB"; };
}

void OutputPanel::resized()
{
    const int W = getWidth();
    auto& F = ch::Fonts::get();
    const int cw = (int) textWidth (F.raj (12, 2), String::fromUTF8 ("CLIP \xe2\x88\x92" "0.1")) + 24, mw = (int) textWidth (F.raj (12, 2), "LEVEL MATCH") + 24;
    const int lw = (int) textWidth (F.raj (12, 2), "LINEAR PHASE") + 24;
    clip.setBounds (W - 16 - cw, 12, cw, 28); match.setBounds (W - 16 - cw - 6 - mw, 12, mw, 28); linear.setBounds (W - 16 - cw - 6 - mw - 6 - lw, 12, lw, 28);
    heat.setBounds (16, 104, 170, 14);
    Knob* ks[5] = { &tilt, &dyn, &glue, &mix, &out };
    const int x0 = 16 + 170 + 12, kw = (W - 16 - x0) / 5;
    for (int k = 0; k < 5; ++k) ks[k]->setBounds (x0 + k * kw, 70, kw, 78);
    const int gx = glue.getX() + (kw - 64) / 2;
    glueBus.setBounds (gx, 154, 31, 20); glueOtt.setBounds (gx + 33, 154, 31, 20);
}

void OutputPanel::paint (Graphics& g)
{
    auto& F = ch::Fonts::get();
    ch::raisedText (g, "OUTPUT", F.raj (17, 2), ch::ink, { 16, 14, 120, 24 });
    drawText (g, "HEAT BAND", F.raj (13, 2, 600), ch::dim, { 16, 80, 120, 18 });
    const float lo = pv (proc, "heatLo"), hi = pv (proc, "heatHi");
    const bool full = lo <= 20.5f && hi >= 19900.0f;
    const String range = full ? String ("FULL RANGE") : fmtHz (lo) + String::fromUTF8 (" \xe2\x80\x93 ") + fmtHz (hi);
    drawText (g, range.replace ("k", " kHz").replace (" \xe2\x80\x93", " Hz \xe2\x80\x93") + (range.endsWithChar ('k') || full ? "" : " Hz"), F.monoF (11), ch::accent, { 16, 80, 170, 18 }, Justification::centredRight);
    g.setFont (F.raj (12, 0, 500)); g.setColour (ch::dim);
    g.drawFittedText (full ? "Drag the ends: only the band in between is hit." : "The lows and highs outside stay clean.", 16, 124, 176, 32, Justification::topLeft, 2, 1.0f);
}

// ============================================================ LFO panel
LfoPanel::Ctl::Ctl (ShearProcessor& p, int i)
    : beats (p, "lfo" + String (i + 1) + "sync", 0, "BEATS", 11), hz (p, "lfo" + String (i + 1) + "sync", 1, "HZ", 11),
      free (p, "lfo" + String (i + 1) + "trig", 0, "FREE", 11), sync (p, "lfo" + String (i + 1) + "trig", 1, "SYNC", 11),
      retrig (p, "lfo" + String (i + 1) + "trig", 2, "RETRIG", 11), one (p, "lfo" + String (i + 1) + "trig", 3, "ONE", 11),
      bi (p, "lfo" + String (i + 1) + "bi", -1, "UNI", 11),
      div (p, "lfo" + String (i + 1) + "div", "RATE"), rate (p, "lfo" + String (i + 1) + "hz", "RATE"),
      phase (p, "lfo" + String (i + 1) + "phase", "PHASE"), smooth (p, "lfo" + String (i + 1) + "smooth", "SMOOTH")
{
    beats.setTooltip ("Rate in beats, following the song's tempo"); hz.setTooltip ("Rate in Hz");
    free.setTooltip ("Runs on its own"); sync.setTooltip ("Locked to the song position: the same every playback");
    retrig.setTooltip ("Starts over on every hit or MIDI note"); one.setTooltip ("Runs once on every hit or MIDI note, then holds: an envelope");
    bi.setTooltip ("UNI moves one way from the knob, BI both ways");
}

LfoPanel::EnvCtl::EnvCtl (ShearProcessor& p, int e)
    : input (p, "env" + String (e + 1) + "src", 0, "INPUT", 11), side (p, "env" + String (e + 1) + "src", 1, "SIDECHAIN", 11),
      att (p, "env" + String (e + 1) + "att", "ATTACK"), rel (p, "env" + String (e + 1) + "rel", "RELEASE"), gain (p, "env" + String (e + 1) + "gain", "GAIN")
{
    input.setTooltip ("Follows how loud the sound coming into SHEAR is"); side.setTooltip ("Follows the sidechain (another track)");
    gain.setTooltip ("Raise it if the envelope barely moves, lower it if it sits at the top");
}

LfoPanel::LfoPanel (ShearProcessor& p) : proc (p)
{
    for (int i = 0; i < lfo::kLfos; ++i)
    {
        ctl[i] = std::make_unique<Ctl> (p, i);
        auto& c = *ctl[i];
        for (auto* comp : std::initializer_list<Component*> { &c.beats, &c.hz, &c.free, &c.sync, &c.retrig, &c.one, &c.bi, &c.div, &c.rate, &c.phase, &c.smooth })
            addChildComponent (comp);
    }
    for (int e = 0; e < shr::kEnvs; ++e)
    {
        envCtl[e] = std::make_unique<EnvCtl> (p, e);
        for (auto* comp : std::initializer_list<Component*> { &envCtl[e]->input, &envCtl[e]->side, &envCtl[e]->att, &envCtl[e]->rel, &envCtl[e]->gain }) addChildComponent (comp);
    }
    for (int k = 0; k < shr::kMacros; ++k)
    {
        macro[k] = std::make_unique<Knob> (p, "macro" + String (k + 1), "MACRO " + String (k + 1), Knob::Under);
        macro[k]->colour = ch::lfoColour (shr::kMacroFirst + k);
        addChildComponent (*macro[k]);
    }
    showView (0);
}

Rectangle<float> LfoPanel::tabRect (int i) const
{
    const float w = (getWidth() - 28 - 3 * 4) / 4.0f;
    return { 14 + i * (w + 4), 42, w, 54 };
}
Rectangle<float> LfoPanel::envRect (int e) const
{
    const float w = (getWidth() - 28 - 4) / 2.0f;
    return { 14 + e * (w + 4), 42, w, 54 };
}
Rectangle<float> LfoPanel::macroHandle (int k) const
{
    const float w = (getWidth() - 28) / 4.0f;
    return { 14 + k * w + w * 0.5f - 26, 126, 52, 20 };
}

void LfoPanel::resized()
{
    const int W = getWidth();
    for (auto& cp : ctl)
    {
        auto& c = *cp;
        c.beats.setBounds (14, 104, 46, 24); c.hz.setBounds (62, 104, 30, 24);
        const int x0 = 98, bw = (W - 14 - x0 - 6) / 4;
        c.free.setBounds (x0, 104, bw, 24); c.sync.setBounds (x0 + bw + 2, 104, bw, 24); c.retrig.setBounds (x0 + 2 * (bw + 2), 104, bw, 24); c.one.setBounds (x0 + 3 * (bw + 2), 104, W - 14 - (x0 + 3 * (bw + 2)), 24);
        const int cw = (W - 28 - 46) / 3;
        c.div.setBounds (14, 140, cw, 34); c.rate.setBounds (14, 140, cw, 34);
        c.phase.setBounds (14 + cw, 140, cw, 34); c.smooth.setBounds (14 + 2 * cw, 140, cw, 34);
        c.bi.setBounds (W - 14 - 42, 145, 42, 24);
    }
    for (auto& ep : envCtl)
    {
        auto& e = *ep;
        e.input.setBounds (14, 104, 60, 24); e.side.setBounds (76, 104, 84, 24);
        const int cw = (W - 28) / 3;
        e.att.setBounds (14, 140, cw, 34); e.rel.setBounds (14 + cw, 140, cw, 34); e.gain.setBounds (14 + 2 * cw, 140, cw, 34);
    }
    const int mw = (W - 28) / 4;
    for (int k = 0; k < shr::kMacros; ++k) macro[k]->setBounds (14 + k * mw, 42, mw, 80);
}

void LfoPanel::showView (int v)
{
    view = v;
    if (v != 0 && editorOpen && onEditor) onEditor (false);
    refresh();
    repaint();
}

void LfoPanel::refresh()
{
    const int sel = proc.selectedLfo;
    for (int i = 0; i < lfo::kLfos; ++i)
    {
        auto& c = *ctl[i];
        const bool on = view == 0 && i == sel, hzMode = pv (proc, "lfo" + String (i + 1) + "sync") > 0.5f;
        for (auto* comp : std::initializer_list<Component*> { &c.beats, &c.hz, &c.free, &c.sync, &c.retrig, &c.one, &c.bi, &c.phase, &c.smooth }) comp->setVisible (on);
        c.div.setVisible (on && ! hzMode); c.rate.setVisible (on && hzMode);
        c.bi.setText (pv (proc, "lfo" + String (i + 1) + "bi") > 0.5f ? "BI" : "UNI");
        if (on) for (auto* b : { &c.beats, &c.hz, &c.free, &c.sync, &c.retrig, &c.one, &c.bi }) b->repaint();
    }
    for (int e = 0; e < shr::kEnvs; ++e)
    {
        const bool on = view == 1 && e == proc.selectedEnv;
        for (auto* comp : std::initializer_list<Component*> { &envCtl[e]->input, &envCtl[e]->side, &envCtl[e]->att, &envCtl[e]->rel, &envCtl[e]->gain }) comp->setVisible (on);
        if (on) { envCtl[e]->input.repaint(); envCtl[e]->side.repaint(); }
    }
    for (auto& m : macro) m->setVisible (view == 2);
}

void LfoPanel::paint (Graphics& g)
{
    auto& F = ch::Fonts::get();
    static const char* names[] = { "LFO", "ENV", "MACRO" };
    for (int v = 0; v < 3; ++v)
    {
        const auto r = viewTab (v);
        if (v == view) ch::raisedText (g, names[v], F.raj (17, 2), ch::ink, r); else drawText (g, names[v], F.raj (17, 2), ch::faint, r);
    }
    g.setColour (ch::accent); g.fillRect (viewTab (view).getX(), viewTab (view).getBottom() + 1, view == 2 ? 58.0f : 36.0f, 2.0f);
    const auto routes = proc.getRoutes();
    auto count = [&routes] (int src) { int n = 0; for (auto& x : routes) if (x.lfo == src) ++n; return n; };
    if (view == 0)
    {
        for (int i = 0; i < lfo::kLfos; ++i)
        {
            const auto r = tabRect (i);
            const Colour col = ch::lfoColour (i);
            const bool sel = i == proc.selectedLfo;
            g.setColour (ch::well); g.fillRoundedRectangle (r, 4);
            g.setColour (sel ? col.withAlpha (0.9f) : Colour (0xff2a2f36)); g.drawRoundedRectangle (r.reduced (0.5f), 4, sel ? 1.5f : 1.0f);
            drawText (g, String (i + 1), F.raj (12, 1), col, { r.getX() + 5, r.getY() + 2, 20, 14 });
            if (const int n = count (i)) drawText (g, String::fromUTF8 ("\xe2\x86\x92") + String (n), F.monoF (9.5f), ch::dim, { r.getRight() - 30, r.getY() + 2, 26, 14 }, Justification::centredRight);
            const auto a = r.reduced (6, 0).withTrimmedTop (18).withTrimmedBottom (6);
            const auto sh = proc.getShape (i);
            lfo::RandomGen gen;
            if (sh.random != 0)
            {
                auto& rs = proc.engine.randShown[(size_t) i];
                gen.kind = sh.random; gen.steps = jlimit (2, lfo::kMaxSteps, rs.steps.load());
                for (size_t k = 0; k < gen.v.size(); ++k) gen.v[k] = rs.v[k].load();
            }
            Path p;
            for (int x = 0; x <= 40; ++x)
            {
                const float t = x / 40.0f, y = sh.random != 0 ? gen.eval (t) : lfo::evalDrawn (sh, t);
                const float px = a.getX() + t * a.getWidth(), py = a.getBottom() - y * a.getHeight();
                if (x == 0) p.startNewSubPath (px, py); else p.lineTo (px, py);
            }
            g.setColour (col.withAlpha (0.85f)); g.strokePath (p, PathStrokeType (1.3f));
            const float pos = proc.engine.lfoPos[(size_t) i].load(), out = sh.random != 0 ? gen.eval (pos) : lfo::evalDrawn (sh, pos);
            g.setColour (Colours::white); g.fillEllipse (a.getX() + pos * a.getWidth() - 2.5f, a.getBottom() - out * a.getHeight() - 2.5f, 5, 5);
        }
    }
    else if (view == 1)
    {
        for (int e = 0; e < shr::kEnvs; ++e)
        {
            const auto r = envRect (e);
            const int src = shr::kEnvFirst + e;
            const Colour col = ch::lfoColour (src);
            const bool sel = e == proc.selectedEnv;
            g.setColour (ch::well); g.fillRoundedRectangle (r, 4);
            g.setColour (sel ? col.withAlpha (0.9f) : Colour (0xff2a2f36)); g.drawRoundedRectangle (r.reduced (0.5f), 4, sel ? 1.5f : 1.0f);
            drawText (g, "ENV " + String (e + 1), F.raj (12, 1), col, { r.getX() + 6, r.getY() + 2, 60, 14 });
            if (const int n = count (src)) drawText (g, String::fromUTF8 ("\xe2\x86\x92") + String (n), F.monoF (9.5f), ch::dim, { r.getRight() - 30, r.getY() + 2, 26, 14 }, Justification::centredRight);
            // a live meter of the envelope
            const float v = proc.engine.envOut[(size_t) e].load();
            const auto m = r.reduced (8, 0).withTrimmedTop (22).withTrimmedBottom (10);
            g.setColour (Colour (0xff1b1f25)); g.fillRoundedRectangle (m, 3);
            g.setColour (col); g.fillRoundedRectangle (m.withWidth (jmax (2.0f, m.getWidth() * v)), 3);
            const bool side = pv (proc, "env" + String (e + 1) + "src") > 0.5f;
            drawText (g, side ? (proc.engine.sideActive.load() ? "SIDECHAIN" : "NO SIDECHAIN") : "INPUT", F.monoF (9), ch::faint, m.withY (r.getY() + 2).withHeight (14).withTrimmedLeft (40), Justification::centredLeft);
        }
    }
    else
    {
        for (int k = 0; k < shr::kMacros; ++k)
        {
            const auto h = macroHandle (k);
            const Colour col = ch::lfoColour (shr::kMacroFirst + k);
            ch::steel (g, h, false);
            const int n = count (shr::kMacroFirst + k);
            drawText (g, n > 0 ? String::fromUTF8 ("\xe2\x86\x92 ") + String (n) : String::fromUTF8 ("\xe2\x87\xa2 DRAG"), F.raj (10.5f, 1), col, h, Justification::centred);
        }
        g.setFont (F.raj (12, 0, 500)); g.setColour (ch::faint);
        g.drawFittedText ("A macro moves every control it is dragged onto, each by its own ring. Turn the macro to move them all.", 14, 152, getWidth() - 28, 34, Justification::topLeft, 2, 1.0f);
    }
}

int LfoPanel::sourceAt (Point<float> p) const
{
    if (view == 0) { for (int i = 0; i < lfo::kLfos; ++i) if (tabRect (i).contains (p)) return i; }
    else if (view == 1) { for (int e = 0; e < shr::kEnvs; ++e) if (envRect (e).contains (p)) return shr::kEnvFirst + e; }
    else for (int k = 0; k < shr::kMacros; ++k) if (macroHandle (k).contains (p)) return shr::kMacroFirst + k;
    return -1;
}

// a control's name for menus and tooltips: slice controls get their slice's name
static String targetName (ShearProcessor& p, const String& id)
{
    static const std::pair<const char*, const char*> sl[] = { { "type", "TYPE" }, { "drive", "DRIVE" }, { "char", "CHARACTER" }, { "bias", "BIAS" }, { "smix", "MIX" }, { "level", "LEVEL" } };
    const int axis = (int) pv (p, "axis"), n = activeSlices (p);
    for (auto& [b, label] : sl)
        if (id.startsWith (b) && id.length() == (int) strlen (b) + 1 && CharacterFunctions::isDigit (id.getLastCharacter()))
            return String (label) + String::fromUTF8 (" \xc2\xb7 ") + ch::sliceName (axis, n, id.getTrailingIntValue() - 1);
    if (auto* prm = p.apvts.getParameter (id)) return prm->getName (40).toUpperCase();
    return id.toUpperCase();
}

void LfoPanel::mouseMove (const MouseEvent& e)
{
    const int s = sourceAt (e.position);
    if (s != proc.hoverSource)
    {
        proc.hoverSource = s;
        String tip;
        if (s >= 0)
        {
            StringArray t;
            for (auto& r : proc.getRoutes()) if (r.lfo == s) t.add (targetName (proc, r.param) + (r.bypass ? " (bypassed)" : ""));
            tip = t.isEmpty() ? sourceName (s) + ": drag it onto a knob to move it" : sourceName (s) + String::fromUTF8 (" \xe2\x86\x92 ") + t.joinIntoString (", ") + ". Right-click: bypass or remove";
        }
        setTooltip (tip);
        if (auto* top = getTopLevelComponent()) top->repaint();
    }
}

void LfoPanel::mouseExit (const MouseEvent&)
{
    if (proc.hoverSource >= 0) { proc.hoverSource = -1; if (auto* top = getTopLevelComponent()) top->repaint(); }
}

void LfoPanel::showSourceMenu (int src)
{
    const auto routes = proc.getRoutes();
    PopupMenu m;
    m.addSectionHeader (sourceName (src));
    int item = 1;
    struct Act { String param; int kind; };          // 0 toggle bypass, 1 remove, 2 bypass all, 3 enable all, 4 remove all
    std::vector<Act> acts;
    int count = 0, bypassed = 0;
    for (auto& r : routes)
    {
        if (r.lfo != src) continue;
        ++count; bypassed += r.bypass ? 1 : 0;
        PopupMenu sub;
        sub.addItem (item++, "Bypass", true, r.bypass); acts.push_back ({ r.param, 0 });
        sub.addItem (item++, "Remove"); acts.push_back ({ r.param, 1 });
        m.addSubMenu (targetName (proc, r.param) + "   " + String (r.depth > 0 ? "+" : "") + String (roundToInt (r.depth * 100)) + " %" + (r.bypass ? "   (BYPASSED)" : ""), sub);
    }
    if (count == 0) m.addItem (-1, "Not on anything yet: drag it onto a knob", false);
    else
    {
        m.addSeparator();
        if (bypassed < count) { m.addItem (item++, "Bypass all"); acts.push_back ({ {}, 2 }); }
        if (bypassed > 0) { m.addItem (item++, "Enable all"); acts.push_back ({ {}, 3 }); }
        m.addItem (item++, "Remove all"); acts.push_back ({ {}, 4 });
    }
    Component::SafePointer<LfoPanel> safe (this);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (Desktop::getMousePosition().getX() > 0 ? Rectangle<int> (Desktop::getMousePosition(), Desktop::getMousePosition()).expanded (1) : getScreenBounds()),
                     [safe, src, acts, routes] (int r)
    {
        if (safe == nullptr || r <= 0 || r > (int) acts.size()) return;
        auto& p = safe->proc;
        const auto a = acts[(size_t) r - 1];
        p.undo.beginNewTransaction ("Modulation");
        if (a.kind == 0) { for (auto& x : routes) if (x.lfo == src && x.param == a.param) p.setRouteBypass (src, a.param, ! x.bypass); }
        else if (a.kind == 1) p.removeRoute (src, a.param);
        else if (a.kind == 2) p.setRouteBypass (src, {}, true);
        else if (a.kind == 3) p.setRouteBypass (src, {}, false);
        else p.removeSource (src);
        if (auto* top = safe->getTopLevelComponent()) top->repaint();
    });
}

void LfoPanel::mouseDown (const MouseEvent& e)
{
    for (int v = 0; v < 3; ++v) if (viewTab (v).contains (e.position)) { showView (v); downSource = -1; return; }
    if (e.mods.isPopupMenu()) { const int s = sourceAt (e.position); downSource = -1; if (s >= 0) showSourceMenu (s); return; }
    downSource = sourceAt (e.position); dragging = false;
}

void LfoPanel::mouseDrag (const MouseEvent& e)
{
    if (downSource < 0 || dragging || e.getDistanceFromDragStart() < 5) return;
    dragging = true;
    if (auto* c = DragAndDropContainer::findParentDragContainerFor (this))
    {
        Image img (Image::ARGB, 72, 24, true);
        { Graphics g (img); g.setColour (ch::lfoColour (downSource)); g.fillRoundedRectangle (0, 0, 72, 24, 5);
          drawText (g, sourceName (downSource), ch::Fonts::get().raj (13, 1), Colour (0xff14171b), { 0, 0, 72, 24 }, Justification::centred); }
        c->startDragging ("lfo:" + String (downSource), this, ScaledImage (img), true);
    }
}

void LfoPanel::mouseUp (const MouseEvent&)
{
    if (downSource >= 0 && ! dragging)
    {
        if (shr::isLfoSource (downSource))
        {
            const bool same = downSource == proc.selectedLfo;
            proc.selectedLfo = downSource;
            if (onEditor) onEditor (! (same && editorOpen));
        }
        else if (shr::isEnvSource (downSource)) proc.selectedEnv = downSource - shr::kEnvFirst;
        refresh(); repaint();
    }
    downSource = -1; dragging = false;
}

// ============================================================ LFO editor
LfoEditor::LfoEditor (ShearProcessor& p) : proc (p) { setMouseCursor (MouseCursor::NormalCursor); }

lfo::Shape LfoEditor::getTarget() const { return curveMode ? proc.getCurve (curveSlice) : proc.getShape (proc.selectedLfo); }
void LfoEditor::setTarget (const lfo::Shape& sh) { if (curveMode) proc.setCurve (curveSlice, sh); else proc.setShape (proc.selectedLfo, sh); }
void LfoEditor::editLfo() { curveMode = false; shownLfo = -1; tick(); }
void LfoEditor::editCurve (int slice) { curveMode = true; curveSlice = jlimit (0, 3, slice); shownLfo = -1; tick(); }

float LfoEditor::evalShown (float x) const { return shape.random != 0 ? shownGen.eval (x) : lfo::evalDrawn (shape, x); }

void LfoEditor::tick()
{
    const int sel = proc.selectedLfo;
    const int who = curveMode ? 100 + curveSlice : sel;
    // while a point or a bend is being dragged the editor owns the shape: our own edits must not reload it
    const bool dragging = dragPoint >= 0 || bendSeg >= 0;
    if (who != shownLfo) { shape = getTarget(); shownLfo = who; shownSerial = proc.modSerial.load(); dragPoint = bendSeg = -1; }
    else if (proc.modSerial.load() != shownSerial) { shownSerial = proc.modSerial.load(); if (! dragging) shape = getTarget(); }
    if (shape.random != 0)
    {
        auto& rs = proc.engine.randShown[(size_t) sel];
        if (rs.serial.load() != genSerial)
        {
            genSerial = rs.serial.load();
            shownGen.kind = shape.random; shownGen.steps = jlimit (2, lfo::kMaxSteps, rs.steps.load());
            for (size_t k = 0; k < shownGen.v.size(); ++k) shownGen.v[k] = rs.v[k].load();
        }
    }
    repaint();
}

float LfoEditor::snapX (float x, bool free) const { return (shape.grid > 0 && ! free) ? std::round (x * shape.grid) / shape.grid : x; }
float LfoEditor::snapY (float y, bool free) const { const float q = shape.grid > 0 && shape.grid <= 4 ? 4.0f : 8.0f; return (shape.grid > 0 && ! free) ? std::round (y * q) / q : y; }

int LfoEditor::pointAt (Point<float> p) const
{
    if (shape.random != 0) return -1;
    for (int i = 0; i < shape.n; ++i) if (toScreen (shape.p[(size_t) i].x, shape.p[(size_t) i].y).getDistanceFrom (p) < 8) return i;
    return -1;
}
int LfoEditor::segmentAt (Point<float> p) const
{
    if (shape.random != 0 || ! area().expanded (4).contains (p)) return -1;
    const float x = toShape (p).x;
    for (int i = 0; i < shape.n - 1; ++i)
    {
        const auto& a = shape.p[(size_t) i]; const auto& b = shape.p[(size_t) i + 1];
        if (x >= a.x && x <= b.x && b.x - a.x > 1e-4f)
        {
            const float y = lfo::evalDrawn (shape, x);
            if (std::abs (toScreen (x, y).y - p.y) < 14) return i;
        }
    }
    return -1;
}

void LfoEditor::commit()
{
    shape.name = shape.name.startsWith ("CUSTOM") || shape.name.isEmpty() ? String ("CUSTOM") : shape.name.endsWith ("*") ? shape.name : shape.name + " *";
    setTarget (shape);
    shownSerial = proc.modSerial.load();
}

// ============================================================ EQ
namespace
{
const char* const eqFId[4] = { "eqLoF", "eqB1F", "eqB2F", "eqHiF" };
const char* const eqGId[4] = { "eqLoG", "eqB1G", "eqB2G", "eqHiG" };
const char* const eqQId[4] = { "", "eqB1Q", "eqB2Q", "" };
const char* const eqName[4] = { "LOW SHELF", "BELL 1", "BELL 2", "HIGH SHELF" };
const char* const eqTag[4] = { "L", "1", "2", "H" };
constexpr float kEqRange = 20.0f;      // the view: +/- 20 dB
}

EqEditor::EqEditor (ShearProcessor& p)
    : proc (p), on (p, "eqOn", -1, "ON", 11), pre (p, "eqPost", 0, "PRE", 11), post (p, "eqPost", 1, "POST", 11)
{
    for (auto* b : { &on, &pre, &post }) addAndMakeVisible (b);
    on.setTooltip ("The EQ in or out (its points stay)");
    pre.setTooltip ("PRE: before the split. Boost what you want the distortion to bite on; the dry sound stays as it is");
    post.setTooltip ("POST: on the distorted sound, before GLUE. Shape the result");
    setTooltip ("Drag a point: frequency and gain. Wheel on a bell: width. Double-click: back to 0 dB");
}

bool EqEditor::active (ShearProcessor& p)
{
    if (pv (p, "eqOn") < 0.5f) return false;
    for (auto* id : eqGId) if (std::abs (pv (p, id)) > 0.05f) return true;
    return false;
}

void EqEditor::resized()
{
    on.setBounds (54, 9, 40, 22); pre.setBounds (104, 9, 42, 22); post.setBounds (148, 9, 48, 22);
}

float EqEditor::xOf (float hz) const { const auto a = area(); return a.getX() + a.getWidth() * std::log (jlimit (20.0f, 20000.0f, hz) / 20.0f) / std::log (1000.0f); }
float EqEditor::hzOf (float x) const { const auto a = area(); return 20.0f * std::pow (1000.0f, jlimit (0.0f, 1.0f, (x - a.getX()) / a.getWidth())); }
float EqEditor::yOf (float db) const { const auto a = area(); return a.getCentreY() - db / kEqRange * a.getHeight() * 0.5f; }
float EqEditor::dbOf (float y) const { const auto a = area(); return jlimit (-18.0f, 18.0f, (a.getCentreY() - y) / (a.getHeight() * 0.5f) * kEqRange); }
juce::Point<float> EqEditor::nodePos (int k) const { return { xOf (pv (proc, eqFId[k])), yOf (pv (proc, eqGId[k])) }; }

int EqEditor::nodeAt (juce::Point<float> p) const
{
    int best = -1; float bd = 12.0f;
    for (int k = 0; k < 4; ++k) { const float d = nodePos (k).getDistanceFrom (p); if (d < bd) { bd = d; best = k; } }
    return best;
}

void EqEditor::paint (Graphics& g)
{
    auto& F = ch::Fonts::get();
    const auto r = getLocalBounds().toFloat();
    { Path bg; bg.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight(), 8, 8, true, false, true, false); g.setColour (ch::glass); g.fillPath (bg); }
    const bool isOn = pv (proc, "eqOn") > 0.5f;
    drawText (g, "EQ", F.raj (15, 3), ch::ink, { 14, 9, 40, 22 });
    ch::steel (g, closeBox(), false);
    drawText (g, String::fromUTF8 ("\xe2\x9c\x95"), F.raj (13), Colour (0xffaeb5bd), closeBox(), Justification::centred);
    // the readout: the point under the mouse (or being moved)
    const int shown = drag >= 0 ? drag : hover;
    if (shown >= 0)
    {
        const float gdb = pv (proc, eqGId[shown]);
        String t = String (eqName[shown]) + "   " + fmtHz (pv (proc, eqFId[shown])) + " Hz   " + (gdb >= 0 ? "+" : String::fromUTF8 ("\xe2\x88\x92")) + String (std::abs (gdb), 1) + " dB";
        if (shown == 1 || shown == 2) t << "   Q " << String (pv (proc, eqQId[shown]), 2);
        drawText (g, t, F.monoF (11), ch::accent, { 206, 9, (float) getWidth() - 206 - 48, 22 }, Justification::centredRight);
    }
    else drawText (g, pv (proc, "eqPost") > 0.5f ? "ON THE DISTORTED SOUND" : "INTO THE DISTORTION, THE DRY UNTOUCHED", F.monoF (10), ch::faint,
                   { 206, 9, (float) getWidth() - 206 - 48, 22 }, Justification::centredRight);

    // the grid
    const auto a = area();
    g.setColour (Colour (0xff0b0d10)); g.fillRect (a.expanded (2));
    g.setColour (ch::grid);
    for (float hz : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f }) g.drawVerticalLine (roundToInt (xOf (hz)), a.getY(), a.getBottom());
    for (float db : { -12.0f, -6.0f, 6.0f, 12.0f }) g.drawHorizontalLine (roundToInt (yOf (db)), a.getX(), a.getRight());
    g.setColour (Colour (0xff2a2f36)); g.drawHorizontalLine (roundToInt (yOf (0)), a.getX(), a.getRight());
    g.drawRect (a.expanded (2), 1.0f);
    for (float hz : { 100.0f, 1000.0f, 10000.0f }) drawText (g, fmtHz (hz), F.monoF (9), ch::faint, { xOf (hz) + 3, a.getBottom() - 13, 40, 11 });
    for (float db : { -12.0f, 12.0f }) drawText (g, (db > 0 ? "+" : String::fromUTF8 ("\xe2\x88\x92")) + String (roundToInt (std::abs (db))), F.monoF (9), ch::faint, { a.getX() + 3, yOf (db) - 12, 30, 11 });

    // the curve
    const double fs = proc.getSampleRate() > 0 ? proc.getSampleRate() : 48000.0;
    std::array<float, 4> Fr, G, Q { 0.7f, 1.0f, 1.0f, 0.7f };
    for (int k = 0; k < 4; ++k) { Fr[(size_t) k] = pv (proc, eqFId[k]); G[(size_t) k] = pv (proc, eqGId[k]); if (k == 1 || k == 2) Q[(size_t) k] = pv (proc, eqQId[k]); }
    Path line;
    const int N = (int) a.getWidth();
    for (int i = 0; i <= N; ++i)
    {
        const float x = a.getX() + i, hz = hzOf (x);
        const float y = jlimit (a.getY(), a.getBottom(), yOf ((float) shr::Eq4::responseDb (fs, Fr, G, Q, hz)));
        if (i == 0) line.startNewSubPath (x, y); else line.lineTo (x, y);
    }
    const Colour col = isOn ? ch::accent : ch::grey;
    Path fill (line); fill.lineTo (a.getRight(), yOf (0)); fill.lineTo (a.getX(), yOf (0)); fill.closeSubPath();
    g.setColour (col.withAlpha (isOn ? 0.16f : 0.06f)); g.fillPath (fill);
    g.setColour (col.withAlpha (isOn ? 1.0f : 0.45f)); g.strokePath (line, PathStrokeType (2.0f));

    // the points
    for (int k = 0; k < 4; ++k)
    {
        const auto c = nodePos (k);
        const bool hot = k == drag || k == hover;
        const bool flat = std::abs (G[(size_t) k]) <= 0.05f;
        const float rad = hot ? 9.0f : 7.5f;
        g.setColour (Colours::black.withAlpha (0.6f)); g.fillEllipse (c.x - rad - 1, c.y - rad + 1, rad * 2 + 2, rad * 2 + 2);
        g.setColour (flat ? Colour (0xff20252c) : col.withAlpha (isOn ? 1.0f : 0.5f)); g.fillEllipse (c.x - rad, c.y - rad, rad * 2, rad * 2);
        g.setColour (hot ? ch::ink : col.withAlpha (0.8f)); g.drawEllipse (c.x - rad, c.y - rad, rad * 2, rad * 2, 1.2f);
        drawText (g, eqTag[k], F.raj (11, 0), flat ? ch::soft : Colour (0xff0b0d10), { c.x - rad, c.y - rad, rad * 2, rad * 2 }, Justification::centred);
    }
    drawText (g, String::fromUTF8 ("DRAG A POINT \xc2\xb7 WHEEL: WIDTH \xc2\xb7 DOUBLE-CLICK: 0 dB"), F.monoF (10), ch::faint, { 14, 186, (float) getWidth() - 28, 14 }, Justification::centredRight);
}

void EqEditor::mouseDown (const MouseEvent& e)
{
    if (closeBox().contains (e.position)) { if (onClose) onClose(); return; }
    drag = nodeAt (e.position);
    if (drag < 0) return;
    for (auto* id : { eqFId[drag], eqGId[drag] }) if (auto* prm = proc.apvts.getParameter (id)) prm->beginChangeGesture();
    repaint();
}

void EqEditor::mouseDrag (const MouseEvent& e)
{
    if (drag < 0) return;
    if (auto* prm = proc.apvts.getParameter (eqFId[drag])) prm->setValueNotifyingHost (prm->convertTo0to1 (hzOf (e.position.x)));
    if (auto* prm = proc.apvts.getParameter (eqGId[drag]))
    {
        float db = dbOf (e.position.y);
        if (std::abs (db) < 0.4f) db = 0.0f;                                   // a small catch at 0 dB
        prm->setValueNotifyingHost (prm->convertTo0to1 (db));
    }
    repaint();
}

void EqEditor::mouseUp (const MouseEvent&)
{
    if (drag < 0) return;
    for (auto* id : { eqFId[drag], eqGId[drag] }) if (auto* prm = proc.apvts.getParameter (id)) prm->endChangeGesture();
    drag = -1; repaint();
}

void EqEditor::mouseMove (const MouseEvent& e)
{
    const int h = nodeAt (e.position);
    if (h != hover) { hover = h; repaint(); }
    setMouseCursor (h >= 0 ? MouseCursor::DraggingHandCursor : closeBox().contains (e.position) ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
}

void EqEditor::mouseDoubleClick (const MouseEvent& e)
{
    const int k = nodeAt (e.position);
    if (k >= 0) { setPv (proc, eqGId[k], 0.0f); repaint(); }
}

void EqEditor::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    const int k = nodeAt (e.position);
    if (k != 1 && k != 2) return;
    if (auto* prm = proc.apvts.getParameter (eqQId[k]))
    {
        const float q = jlimit (0.2f, 12.0f, prm->convertFrom0to1 (prm->getValue()) * std::pow (1.25f, (w.deltaY > 0 ? 1.0f : -1.0f) * (w.isReversed ? -1.0f : 1.0f)));
        prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->convertTo0to1 (q)); prm->endChangeGesture();
    }
    repaint();
}

void LfoEditor::paint (Graphics& g)
{
    auto& F = ch::Fonts::get();
    const auto r = getLocalBounds().toFloat();
    { Path bg; bg.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight(), 8, 8, true, false, true, false); g.setColour (ch::glass); g.fillPath (bg); }
    const int sel = proc.selectedLfo;
    const Colour col = curveMode ? ch::sliceColour (curveSlice) : ch::lfoColour (sel);
    // tabs: the LFOs, or (DRAW) the slices
    const int nTabs = curveMode ? activeSlices (proc) : lfo::kLfos;
    for (int i = 0; i < nTabs; ++i)
    {
        const auto b = tabBox (i);
        const bool on = curveMode ? i == curveSlice : i == sel;
        const bool drawType = curveMode && (int) pv (proc, ShearProcessor::sid ("type", i)) == shr::Draw;
        ch::steel (g, b, on, false, curveMode && ! drawType && ! on ? 0.45f : 1.0f);
        drawText (g, String (i + 1), F.raj (13, 1), on ? Colour (0xff14171b) : (curveMode ? ch::sliceColour (i) : ch::lfoColour (i)), b, Justification::centred);
    }
    // the shape's name: click for the list
    ch::wellBox (g, nameBox());
    const String nm = shape.name.isEmpty() ? String ("CUSTOM") : shape.name;
    drawText (g, nm, F.raj (13, 1.5f), ch::ink, nameBox().reduced (8, 0));
    drawText (g, String::fromUTF8 ("\xe2\x96\xbe"), F.raj (13), ch::faint, nameBox().withTrimmedLeft (nameBox().getWidth() - 18), Justification::centred);
    static const char* tools[] = { "FLIP", "INVERT", "MIRROR", "CLEAR" };
    for (int i = 0; i < 4; ++i)
    {
        const auto b = toolBox (i);
        ch::steel (g, b, false, false, shape.random != 0 ? 0.35f : 1.0f);
        drawText (g, tools[i], F.raj (10.5f, 1), Colour (0xffaeb5bd).withMultipliedAlpha (shape.random != 0 ? 0.35f : 1.0f), b, Justification::centred);
    }
    ch::steel (g, closeBox(), false);
    drawText (g, String::fromUTF8 ("\xe2\x9c\x95"), F.raj (13), Colour (0xffaeb5bd), closeBox(), Justification::centred);

    // the grid
    const auto a = area();
    g.setColour (Colour (0xff0b0d10)); g.fillRect (a.expanded (2));
    g.setColour (ch::grid);
    if (shape.grid > 0) for (int k = 1; k < shape.grid; ++k) g.drawVerticalLine ((int) (a.getX() + a.getWidth() * k / shape.grid), a.getY(), a.getBottom());
    for (float y : { 0.25f, 0.5f, 0.75f }) g.drawHorizontalLine ((int) (a.getBottom() - y * a.getHeight()), a.getX(), a.getRight());
    g.setColour (Colour (0xff2a2f36)); g.drawRect (a.expanded (2), 1.0f);

    // the shape, filled
    Path line;
    const int N = 400;
    for (int k = 0; k <= N; ++k)
    {
        const float x = k / (float) N;
        const auto pt = toScreen (x, evalShown (x));
        if (k == 0) line.startNewSubPath (pt); else line.lineTo (pt);
    }
    Path fill (line); fill.lineTo (a.getRight(), a.getBottom()); fill.lineTo (a.getX(), a.getBottom()); fill.closeSubPath();
    g.setColour (col.withAlpha (0.14f)); g.fillPath (fill);
    g.setColour (col); g.strokePath (line, PathStrokeType (2.0f));
    // points and the bend handles
    if (shape.random == 0)
    {
        for (int i = 0; i < shape.n - 1; ++i)
        {
            const auto& p0 = shape.p[(size_t) i]; const auto& p1 = shape.p[(size_t) i + 1];
            if (p1.x - p0.x < 0.02f) continue;
            const float mx = 0.5f * (p0.x + p1.x);
            const auto h = toScreen (mx, lfo::evalDrawn (shape, mx));
            g.setColour (bendSeg == i ? ch::ink : col.withAlpha (0.55f));
            Path d; d.addPolygon (h, 4, 3.4f, MathConstants<float>::pi / 4); g.strokePath (d, PathStrokeType (1.2f));
        }
        for (int i = 0; i < shape.n; ++i)
        {
            const auto pt = toScreen (shape.p[(size_t) i].x, shape.p[(size_t) i].y);
            const bool hot = i == hoverPoint || i == dragPoint;
            g.setColour (Colours::black); g.fillEllipse (pt.x - 5, pt.y - 5, 10, 10);
            g.setColour (hot ? ch::ink : Colour (0xffcfd5dc)); g.fillEllipse (pt.x - (hot ? 4.5f : 3.5f), pt.y - (hot ? 4.5f : 3.5f), hot ? 9.0f : 7.0f, hot ? 9.0f : 7.0f);
        }
    }
    if (curveMode)
    {
        // a transfer curve: input left to right (-1 .. +1), output bottom to top; the centre lines are silence
        g.setColour (Colour (0xff3a414a)); g.drawVerticalLine ((int) a.getCentreX(), a.getY(), a.getBottom()); g.drawHorizontalLine ((int) a.getCentreY(), a.getX(), a.getRight());
        const float lvl = jmin (1.0f, proc.engine.sliceLevel[(size_t) curveSlice].load());
        g.setColour (col.withAlpha (0.25f));
        g.fillRect (a.getCentreX() - lvl * a.getWidth() * 0.5f, a.getBottom() - 3, lvl * a.getWidth(), 3.0f);
    }
    else
    {
        // where it is now
        // the dot rides the drawn curve (the output itself trails it by SMOOTH, which would lift it off the line)
        const float pos = proc.engine.lfoPos[(size_t) sel].load();
        g.setColour (col.withAlpha (0.35f)); g.drawVerticalLine ((int) (a.getX() + pos * a.getWidth()), a.getY(), a.getBottom());
        const auto dot = toScreen (pos, evalShown (pos));
        g.setColour (Colours::white); g.fillEllipse (dot.x - 4, dot.y - 4, 8, 8);
    }

    // bottom row: grid (or steps), hints
    drawText (g, shape.random != 0 ? "STEPS" : "GRID", F.raj (11, 2, 600), ch::dim, { 14, 185, 40, 20 });

    ch::wellBox (g, gridBox(), 3);
    drawText (g, String::fromUTF8 ("\xe2\x97\x82"), F.raj (12), ch::faint, gridBox().withWidth (16), Justification::centred);
    drawText (g, String::fromUTF8 ("\xe2\x96\xb8"), F.raj (12), ch::faint, gridBox().withTrimmedLeft (gridBox().getWidth() - 16), Justification::centred);
    drawText (g, shape.grid > 0 ? String (shape.grid) : String ("OFF"), F.monoF (11, true), ch::ink, gridBox(), Justification::centred);
    if (shape.random != 0)
    {
        drawText (g, "A NEW RANDOM CYCLE EVERY TIME ROUND", F.monoF (9.5f), ch::faint, { 140, 185, 300, 20 });
        ch::steel (g, freezeBox(), false);
        drawText (g, "FREEZE", F.raj (11, 2), Colour (0xffaeb5bd), freezeBox(), Justification::centred);
    }
    else if (curveMode && (int) pv (proc, ShearProcessor::sid ("type", curveSlice)) != shr::Draw)
        drawText (g, "THIS SLICE IS NOT ON DRAW: PICK DRAW IN ITS TYPE LIST", F.monoF (9.5f), ch::live, { 140, 185, (float) getWidth() - 154, 20 }, Justification::centredRight);
    else
        drawText (g, String::fromUTF8 ("DOUBLE-CLICK ADDS \xc2\xb7 RIGHT-CLICK DELETES \xc2\xb7 DRAG \xe2\x97\x87 BENDS \xc2\xb7 SHIFT: NO SNAP"), F.monoF (9.5f), ch::faint, { 140, 185, (float) getWidth() - 154, 20 }, Justification::centredRight);
}

void LfoEditor::mouseMove (const MouseEvent& e)
{
    const int h = pointAt (e.position);
    if (h != hoverPoint) { hoverPoint = h; repaint(); }
    setMouseCursor (h >= 0 ? MouseCursor::DraggingHandCursor : segmentAt (e.position) >= 0 ? MouseCursor::UpDownResizeCursor : MouseCursor::NormalCursor);
}

void LfoEditor::mouseDown (const MouseEvent& e)
{
    dragPoint = bendSeg = -1;
    for (int i = 0; i < (curveMode ? activeSlices (proc) : lfo::kLfos); ++i)
        if (tabBox (i).contains (e.position))
        {
            if (curveMode) curveSlice = i; else proc.selectedLfo = i;
            tick(); if (auto* p = getParentComponent()) p->repaint(); return;
        }
    if (closeBox().contains (e.position)) { if (onClose) onClose(); return; }
    if (nameBox().contains (e.position)) { showShapeMenu(); return; }
    for (int i = 0; i < 4; ++i) if (toolBox (i).contains (e.position)) { if (shape.random == 0) tool (i); return; }
    if (gridBox().contains (e.position))
    {
        const auto& gs = lfo::gridSizes();
        int k = 0; for (int i = 0; i < (int) gs.size(); ++i) if (gs[(size_t) i] == shape.grid) k = i;
        if (e.position.x < gridBox().getCentreX()) k = jmax (shape.random != 0 ? 1 : 0, k - 1); else k = jmin ((int) gs.size() - 1, k + 1);
        shape.grid = gs[(size_t) k];
        setTarget (shape); shownSerial = proc.modSerial.load();
        repaint(); return;
    }
    if (shape.random != 0 && freezeBox().contains (e.position))
    {
        // the cycle on screen becomes an editable drawn shape
        lfo::Shape s; s.n = 0; s.grid = shape.grid;
        const int steps = jlimit (2, lfo::kMaxSteps, shownGen.steps);
        const bool stepped = shape.random == lfo::RSteps || shape.random == lfo::RDice;
        if (stepped && steps * 2 <= lfo::kMaxPts)
            for (int k = 0; k < steps; ++k) { const float y = shownGen.eval ((k + 0.5f) / steps); s.p[(size_t) s.n++] = { (float) k / steps, y, 0 }; s.p[(size_t) s.n++] = { (float) (k + 1) / steps, y, 0 }; }
        else
            for (int k = 0; k <= 48; ++k) s.p[(size_t) s.n++] = { k / 48.0f, evalShown (jmin (k / 48.0f, 0.9999f)), 0 };
        s.name = "FROZEN " + String (lfo::randomName (shape.random));
        shape = s; setTarget (shape); shownSerial = proc.modSerial.load();
        repaint(); return;
    }
    if (shape.random != 0) return;
    const int pt = pointAt (e.position);
    if (e.mods.isPopupMenu())
    {
        if (pt > 0 && pt < shape.n - 1)
        {
            for (int i = pt; i < shape.n - 1; ++i) shape.p[(size_t) i] = shape.p[(size_t) i + 1];
            --shape.n; commit(); repaint();
        }
        return;
    }
    if (pt >= 0) { dragPoint = pt; return; }
    bendSeg = segmentAt (e.position);
    if (bendSeg >= 0) { bendStart = shape.p[(size_t) bendSeg].c; bendY = e.position.y; }
}

void LfoEditor::mouseDrag (const MouseEvent& e)
{
    const bool free = e.mods.isShiftDown();
    if (dragPoint >= 0)
    {
        auto q = toShape (e.position);
        auto& p = shape.p[(size_t) dragPoint];
        p.y = jlimit (0.0f, 1.0f, snapY (q.y, free));
        if (dragPoint > 0 && dragPoint < shape.n - 1)
            p.x = jlimit (shape.p[(size_t) dragPoint - 1].x, shape.p[(size_t) dragPoint + 1].x, snapX (q.x, free));
        commit(); repaint();
    }
    else if (bendSeg >= 0)
    {
        const auto& a = shape.p[(size_t) bendSeg]; const auto& b = shape.p[(size_t) bendSeg + 1];
        const float up = (bendY - e.position.y) / 110.0f;
        shape.p[(size_t) bendSeg].c = jlimit (-1.0f, 1.0f, bendStart - up * (b.y >= a.y ? 1.0f : -1.0f));
        commit(); repaint();
    }
}

void LfoEditor::mouseUp (const MouseEvent&) { dragPoint = bendSeg = -1; }

void LfoEditor::mouseDoubleClick (const MouseEvent& e)
{
    if (shape.random != 0 || ! area().expanded (4).contains (e.position)) return;
    const int pt = pointAt (e.position);
    if (pt >= 0)
    {
        if (pt > 0 && pt < shape.n - 1) { for (int i = pt; i < shape.n - 1; ++i) shape.p[(size_t) i] = shape.p[(size_t) i + 1]; --shape.n; commit(); repaint(); }
        return;
    }
    if (shape.n >= lfo::kMaxPts) return;
    const bool free = e.mods.isShiftDown();
    auto q = toShape (e.position);
    q.x = snapX (q.x, free); q.y = snapY (q.y, free);
    int at = 1;
    while (at < shape.n - 1 && shape.p[(size_t) at].x <= q.x) ++at;
    if (q.x <= 0.0f || q.x >= 1.0f) return;
    for (int i = shape.n; i > at; --i) shape.p[(size_t) i] = shape.p[(size_t) i - 1];
    shape.p[(size_t) at] = { q.x, q.y, 0 };
    ++shape.n;
    dragPoint = at;
    commit(); repaint();
}

void LfoEditor::tool (int which)
{
    lfo::Shape s = shape;
    if (which == 0)        // FLIP: back to front
    {
        for (int i = 0; i < shape.n; ++i)
        {
            const auto& src = shape.p[(size_t) (shape.n - 1 - i)];
            s.p[(size_t) i] = { 1.0f - src.x, src.y, 0 };
        }
        for (int i = 0; i < shape.n - 1; ++i) s.p[(size_t) i].c = -shape.p[(size_t) (shape.n - 2 - i)].c;
    }
    else if (which == 1)   // INVERT: upside down
        for (int i = 0; i < s.n; ++i) s.p[(size_t) i].y = 1.0f - s.p[(size_t) i].y;
    else if (which == 2)   // MIRROR: the shape, then the shape backwards, in one cycle
    {
        if (shape.n * 2 - 1 > lfo::kMaxPts) return;
        s.n = 0;
        for (int i = 0; i < shape.n; ++i) s.p[(size_t) s.n++] = { shape.p[(size_t) i].x * 0.5f, shape.p[(size_t) i].y, shape.p[(size_t) i].c };
        for (int i = shape.n - 2; i >= 0; --i) s.p[(size_t) s.n++] = { 1.0f - shape.p[(size_t) i].x * 0.5f, shape.p[(size_t) i].y, 0 };
        for (int i = shape.n - 1; i < s.n - 1; ++i) { const int src = shape.n - 2 - (i - (shape.n - 1)); s.p[(size_t) i].c = -shape.p[(size_t) src].c; }
    }
    else { s.n = 2; s.p[0] = { 0, 0, 0 }; s.p[1] = { 1, 0, 0 }; }
    s.name = "CUSTOM";
    shape = s; setTarget (shape); shownSerial = proc.modSerial.load();
    repaint();
}

static File lfoShapeDir (bool curves = false)
{
    if (curves)
    {
        auto base = File::getSpecialLocation (File::userApplicationDataDirectory);
       #if JUCE_MAC
        base = base.getChildFile ("Application Support");
       #endif
        return base.getChildFile ("SHEAR").getChildFile ("Curves");
    }
    auto base = File::getSpecialLocation (File::userApplicationDataDirectory);
   #if JUCE_MAC
    base = base.getChildFile ("Application Support");
   #endif
    return base.getChildFile ("SHEAR").getChildFile ("LFO Shapes");
}

void LfoEditor::showShapeMenu()
{
    PopupMenu m;
    std::map<String, PopupMenu> groups; StringArray order;
    int id = 1;
    StringArray names;
    for (auto& f : (curveMode ? lfo::curveFactory() : lfo::factory()))
    {
        if (! order.contains (f.group)) order.add (f.group);
        groups[f.group].addItem (id++, f.name, true, shape.name == f.name);
        names.add (f.name);
    }
    for (auto& grp : order) m.addSubMenu (grp, groups[grp], true, nullptr, false);
    const auto user = lfoShapeDir (curveMode).findChildFiles (File::findFiles, false, "*.shearlfo");
    std::vector<File> userFiles;
    if (! user.isEmpty())
    {
        PopupMenu yours;
        for (auto& f : user) { yours.addItem (1000 + (int) userFiles.size(), f.getFileNameWithoutExtension(), true, shape.name == f.getFileNameWithoutExtension()); userFiles.push_back (f); }
        m.addSubMenu ("YOURS", yours);
    }
    m.addSeparator();
    m.addItem (900, "Save shape...", shape.random == 0);
    bool isUser = false; for (auto& f : userFiles) isUser |= f.getFileNameWithoutExtension() == shape.name;
    m.addItem (901, "Delete \"" + shape.name + "\"", isUser);
    SafePointer<LfoEditor> safe (this);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (nameBox().toNearestInt())), [safe, names, userFiles] (int r)
    {
        if (safe == nullptr || r <= 0) return;
        auto& self = *safe;
        if (r <= names.size()) { self.shape = self.curveMode ? lfo::curveShape (names[r - 1]) : lfo::factoryShape (names[r - 1]); }
        else if (r >= 1000 && r - 1000 < (int) userFiles.size())
        {
            if (auto xml = parseXML (userFiles[(size_t) r - 1000]))
            {
                lfo::Shape s; lfo::fromString (s, xml->getStringAttribute ("points"));
                s.grid = xml->getIntAttribute ("grid", 8); s.random = 0; s.name = userFiles[(size_t) r - 1000].getFileNameWithoutExtension();
                self.shape = s;
            }
        }
        else if (r == 900) { self.saveShapeDialog(); return; }
        else if (r == 901) { lfoShapeDir (self.curveMode).getChildFile (self.shape.name + ".shearlfo").deleteFile(); return; }
        self.setTarget (self.shape); self.shownSerial = self.proc.modSerial.load();
        self.repaint();
    });
}

void LfoEditor::saveShapeDialog()
{
    dialog = std::make_unique<AlertWindow> (curveMode ? "SAVE CURVE" : "SAVE SHAPE", curveMode ? "A name for this curve" : "A name for this LFO shape", MessageBoxIconType::NoIcon, this);
    dialog->setLookAndFeel (&getLookAndFeel());
    dialog->addTextEditor ("name", shape.name.trimCharactersAtEnd (" *") == "CUSTOM" ? String() : shape.name.trimCharactersAtEnd (" *"), "Name");
    dialog->addButton ("SAVE", 1, KeyPress (KeyPress::returnKey));
    dialog->addButton ("CANCEL", 0, KeyPress (KeyPress::escapeKey));
    SafePointer<LfoEditor> safe (this);
    dialog->enterModalState (true, ModalCallbackFunction::create ([safe] (int r)
    {
        if (safe == nullptr) return;
        if (r == 1 && safe->dialog != nullptr)
        {
            const auto name = File::createLegalFileName (safe->dialog->getTextEditorContents ("name").trim());
            if (name.isNotEmpty() && lfoShapeDir (safe->curveMode).createDirectory().wasOk())
            {
                XmlElement x ("ShearLfoShape");
                x.setAttribute ("points", lfo::toString (safe->shape)); x.setAttribute ("grid", safe->shape.grid);
                x.writeTo (lfoShapeDir (safe->curveMode).getChildFile (name + ".shearlfo"));
                safe->shape.name = name; safe->setTarget (safe->shape); safe->shownSerial = safe->proc.modSerial.load();
            }
        }
        if (safe->dialog != nullptr) safe->dialog->setLookAndFeel (nullptr);
        safe->dialog.reset();
        safe->repaint();
    }), false);
}

// ============================================================ presets
PresetBox::PresetBox (ShearProcessor& p) : proc (p) { setMouseCursor (MouseCursor::PointingHandCursor); }

void PresetBox::paint (Graphics& g)
{
    auto& F = ch::Fonts::get();
    const auto r = getLocalBounds().toFloat();
    ch::wellBox (g, r);
    drawText (g, String::fromUTF8 ("\xe2\x97\x82"), F.raj (15), ch::faint, r.withWidth (26), Justification::centred);
    drawText (g, String::fromUTF8 ("\xe2\x96\xb8"), F.raj (15), ch::faint, r.withTrimmedLeft (r.getWidth() - 26), Justification::centred);
    drawText (g, proc.presets->getCurrentName().toUpperCase(), F.monoF (13), Colour (0xffe9edf2), r.withTrimmedLeft (28).withTrimmedRight (28));
}

void PresetBox::step (int delta)
{
    const auto all = PresetManager::getAllNames();
    int i = all.indexOf (proc.presets->getCurrentName());
    i = (i < 0 ? 0 : i + delta + all.size()) % all.size();
    proc.presets->load (all[i]);
    repaint();
}

void PresetBox::mouseDown (const MouseEvent& e)
{
    if (e.x < 28) step (-1);
    else if (e.x > getWidth() - 28) step (1);
    else showMenu();
}

void PresetBox::showMenu()
{
    PopupMenu m;
    const auto cur = proc.presets->getCurrentName();
    StringArray all;
    int id = 1;
    std::map<String, PopupMenu> groups; StringArray order;
    for (auto& n : PresetManager::getFactoryNames())
    {
        const auto grp = PresetManager::groupOf (n);
        all.add (n);
        if (grp.isEmpty()) { m.addItem (id++, n, true, n == cur); continue; }
        if (! order.contains (grp)) order.add (grp);
        groups[grp].addItem (id++, n.fromFirstOccurrenceOf (String::fromUTF8 ("\xc2\xb7 "), false, false), true, n == cur);
    }
    for (auto& grp : order) m.addSubMenu (grp, groups[grp], true, nullptr, PresetManager::groupOf (cur) == grp);
    const auto user = PresetManager::getUserNames();
    if (! user.isEmpty())
    {
        m.addSectionHeader ("YOURS");
        for (auto& n : user) { m.addItem (id++, n, true, n == cur); all.add (n); }
    }
    m.addSeparator();
    m.addItem (1000, "Save preset...");
    m.addItem (1001, "Delete \"" + cur + "\"", ! PresetManager::isFactory (cur));
    SafePointer<PresetBox> safe (this);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (this).withMinimumWidth (getWidth()), [safe, all] (int r)
    {
        if (safe == nullptr) return;
        if (r >= 1 && r <= all.size()) { safe->proc.presets->load (all[r - 1]); safe->repaint(); }
        if (r == 1000) safe->saveDialog();
        if (r == 1001) { safe->proc.presets->remove (safe->proc.presets->getCurrentName()); safe->repaint(); }
    });
}

void PresetBox::saveDialog()
{
    dialog = std::make_unique<AlertWindow> ("SAVE PRESET", "Name and an optional description", MessageBoxIconType::NoIcon, this);
    const auto cur = proc.presets->getCurrentName();
    dialog->setLookAndFeel (&getLookAndFeel());
    dialog->addTextEditor ("name", PresetManager::isFactory (cur) ? String() : cur, "Name");
    dialog->addTextEditor ("description", {}, "Description");
    dialog->addButton ("SAVE", 1, KeyPress (KeyPress::returnKey));
    dialog->addButton ("CANCEL", 0, KeyPress (KeyPress::escapeKey));
    SafePointer<PresetBox> safe (this);
    dialog->enterModalState (true, ModalCallbackFunction::create ([safe] (int r)
    {
        if (safe == nullptr) return;
        if (r == 1 && safe->dialog != nullptr)
            safe->proc.presets->save (safe->dialog->getTextEditorContents ("name"), safe->dialog->getTextEditorContents ("description"));
        safe->dialog.reset();
        safe->repaint();
    }), false);
}

// ============================================================ help
void HelpOverlay::paint (Graphics& g)
{
    auto& F = ch::Fonts::get();
    g.fillAll (Colour (0xf20b0d10));
    struct B { int x, y; const char* head; const char* body; };
    const B blocks[] = {
        { 40, 36, "SHEAR BY", "SHEAR cuts the sound into slices and distorts each one its own way. BAND: by frequency (drag the cuts on the display). "
                              "TEXTURE: the tones, the noise (fizz, breath) and the attacks, pulled apart. POLARITY: the upper and lower halves of the wave. "
                              "TIME: the first milliseconds of each hit, its body and its tail (drag the cuts). MID/SIDE: the centre and the width. SLICES sets how many. EQ opens a four-point EQ over the display: PRE boosts what goes into the distortion (the dry stays), POST shapes the result." },
        { 40, 176, "A SLICE", "Click the type for the list. ANALOG: five circuits with memory (tape, transformer, germanium, two tubes); CHARACTER makes them darker or brighter. "
                             "SHAPE: 35 wave shapers in six groups, and DRAW (your own curve: click it to edit; MIRROR makes it symmetric); CHARACTER changes the curve (its name says how). SPECTRAL: six effects on the sound's spectrum; they add a little latency. MOD: FM, AM, RM, PD (see CARRIER). "
                             "DRIVE pushes the slice into the type; its level is kept, so DRIVE changes the colour, not the volume. BIAS makes the curve lopsided (more even harmonics). "
                             "S solos, M mutes. Click a slice or its part of the display to see it on the SCOPE." },
        { 40, 356, "SCOPE", "One cycle of a sine through the slice's type, the dashed line is the clean cycle. The thin warm line along the middle is your sound, live, through the same curve. "
                            "FULL shows one cycle of what comes out." },
        { 40, 456, "LFO / ENV / MACRO", "Modulation sources: four LFOs, two envelope followers (ENV: the input's or the sidechain's loudness; ATTACK, RELEASE, GAIN) and four MACRO knobs. Four LFOs. Drag a tab (or a macro's handle) onto any knob (or a cut on the display, or a slice's LEVEL): a ring shows how far it moves it; drag the ring to change that, right-click the knob to change or remove it. Click a tab to edit its shape over the display: presets (incl. shark fins and 11 random ones), points, bends, grid. BEATS or HZ; FREE, SYNC (to the song), RETRIG (on hits and MIDI notes), ONE (runs once: an envelope)." },
        { 620, 36, "FILTER", "Thirteen filters. CLASSIC: CLASSIC (LP to BP to HP), LADDER (12 to 24 dB), NOTCH to PEAK, REJECT (a band taken out, a peak on each edge: MORPH spreads them apart, RES makes them higher). CHARACTER: VOWEL (A E I O U), SCREAM, SHEAR (two peaks that split apart). TONAL: COMB, PHASER, FLANGER, DIFFUSER, REVERB, RING. MORPH moves through each one. "
                             "SPREAD moves left and right apart (in semitones). KEY snaps CUTOFF to the notes of the key. PRE filters before the distortion, POST after. "
                             "ON picks what it filters: everything, or one slice. MIX at 0 turns it off." },
        { 620, 196, "RESONATE / CARRIER", "A tuned ring the sound sets off, like a string. KEY: on the home note of the key (AUTO listens and finds it, or pick one). MIDI: on the last note you send to SHEAR. "
                                "FREE HZ: anywhere. PITCH moves it by octaves (or Hz). FEEDBACK is how much ring, DECAY how long, TONE darker or brighter. "
                                "THROUGH FILTER sends the ring through the FILTER on every pass. CARRIER (the second tab) is the wave the MOD slices use: from the sound's own pitch (TRACK), MIDI, the KEY, any Hz, or a SIDECHAIN (its pitch or its sound); OCT, SEMI, FINE, shape. Each MOD slice sets its DEPTH and RATIO. WHOLE SOUND: one more MOD on everything, PRE (before the split) or POST (after the slices)." },
        { 620, 376, "OUTPUT", "HEAT BAND: only the frequencies between the two ends are distorted; the lows and highs outside pass clean (great for keeping the sub). "
                              "TILT: darker or brighter. DYNAMICS: more (+) or less (-) of the attacks. GLUE: holds the distorted sound together, as one bus compressor (BUS) or three bands squeezed from above and lifted from below (OTT); its value shows the squeeze. LEVEL MATCH keeps the loudness of the input. "
                              "CLIP catches peaks at -0.1 dBFS. DELTA plays only what SHEAR changes. 2x / 4x / 8x oversamples the ANALOG and SHAPE types." },
        { 620, 536, "CONTROLS", "Drag up/down. Double-click: default. Undo / redo: the arrows or Ctrl/Cmd + Z (+ Shift). The dice randomizes (slices, filter, LFOs or everything). Drag the window's corner to resize. A / B: two settings to compare." },
    };
    for (auto& b : blocks)
    {
        ch::raisedText (g, b.head, F.raj (16, 3), ch::accent, { (float) b.x, (float) b.y, 500, 22 });
        g.setFont (F.raj (15, 0, 500)); g.setColour (ch::text);
        g.drawFittedText (b.body, b.x, b.y + 26, 540, 150, Justification::topLeft, 9, 1.0f);
    }
    drawText (g, "CLICK ANYWHERE TO CLOSE", F.raj (13, 3), ch::faint, { 0, (float) getHeight() - 50, (float) getWidth(), 20 }, Justification::centred);
}

// ============================================================ menus, tooltips, dialogs
ShearLook::ShearLook()
{
    setColourScheme ({ 0xff1a1d22, 0xff15171b, 0xff1e2126, 0xff3a4049, 0xffdfe3e8, 0xff8fd3ff, 0xff14171b, 0xff0f1115, 0xffdfe3e8 });
    setColour (PopupMenu::backgroundColourId, Colour (0xff15171b));
    setColour (PopupMenu::textColourId, ch::text);
    setColour (PopupMenu::headerTextColourId, ch::faint);
    setColour (PopupMenu::highlightedBackgroundColourId, ch::accent.withAlpha (0.22f));
    setColour (PopupMenu::highlightedTextColourId, ch::ink);
    setColour (TooltipWindow::backgroundColourId, Colour (0xff0f1115));
    setColour (TooltipWindow::textColourId, ch::text);
    setColour (TooltipWindow::outlineColourId, Colour (0xff3a4049));
    setColour (AlertWindow::backgroundColourId, Colour (0xff1a1d22));
    setColour (AlertWindow::textColourId, ch::text);
    setColour (TextEditor::backgroundColourId, ch::well);
    setColour (TextEditor::textColourId, ch::ink);
    setColour (TextEditor::outlineColourId, Colour (0xff3a4049));
    setColour (TextEditor::focusedOutlineColourId, ch::accent);
    setColour (TextButton::buttonColourId, ch::steelLo);
    setColour (TextButton::textColourOffId, Colour (0xffaeb5bd));
}
Typeface::Ptr ShearLook::getTypefaceForFont (const Font& f)
{
    auto& F = ch::Fonts::get();
    if (f.getTypefaceName() == Font::getDefaultMonospacedFontName()) return F.mono;
    return f.isBold() ? F.bold : F.semi;
}
Font ShearLook::getPopupMenuFont() { return ch::Fonts::get().raj (15, 1, 600); }
Font ShearLook::getAlertWindowTitleFont() { return ch::Fonts::get().raj (17, 2); }
Font ShearLook::getAlertWindowMessageFont() { return ch::Fonts::get().raj (15, 0, 500); }
Font ShearLook::getAlertWindowFont() { return ch::Fonts::get().raj (15, 0, 600); }
Font ShearLook::getTextButtonFont (TextButton&, int) { return ch::Fonts::get().raj (14, 2); }
Rectangle<int> ShearLook::getTooltipBounds (const String& tip, Point<int> pos, Rectangle<int> parent)
{
    const int w = (int) textWidth (ch::Fonts::get().raj (14, 0, 600), tip) + 22, h = 26;
    return Rectangle<int> (pos.x > parent.getCentreX() ? pos.x - (w + 12) : pos.x + 24, pos.y > parent.getCentreY() ? pos.y - (h + 6) : pos.y + 6, w, h).constrainedWithin (parent);
}
void ShearLook::drawTooltip (Graphics& g, const String& text, int w, int h)
{
    g.setColour (Colour (0xff0f1115)); g.fillRoundedRectangle (0, 0, (float) w, (float) h, 4);
    g.setColour (Colour (0xff3a4049)); g.drawRoundedRectangle (0.5f, 0.5f, w - 1.0f, h - 1.0f, 4, 1);
    drawText (g, text, ch::Fonts::get().raj (14, 0, 600), ch::text, { 0, 0, (float) w, (float) h }, Justification::centred);
}

// ============================================================ the UI
namespace
{
struct Backdrop : public Component
{
    std::function<void (Graphics&)> draw;
    Backdrop() { setInterceptsMouseClicks (false, false); setBufferedToImage (true); }
    void paint (Graphics& g) override { if (draw) draw (g); }
};
}
static Backdrop* backdropOf (Component& c) { for (auto* ch : c.getChildren()) if (auto* b = dynamic_cast<Backdrop*> (ch)) return b; return nullptr; }

ShearUI::ShearUI (ShearProcessor& p)
    : proc (p), preset (p),
      abA (p, "", 0, "A"), abB (p, "", 1, "B"),
      os2 (p, "os", 0, String::fromUTF8 ("2\xc3\x97"), 12, true), os4 (p, "os", 1, String::fromUTF8 ("4\xc3\x97"), 12, true), os8 (p, "os", 2, String::fromUTF8 ("8\xc3\x97"), 12, true), osLow (p, "os", shr::kOsLow, "LOW", 12, true),
      delta (p, "delta", -1, "DELTA"), help (p, "", 0, "?"),
      undoB (p, "", 0, String::fromUTF8 ("\xe2\x86\xb6"), 16), redoB (p, "", 0, String::fromUTF8 ("\xe2\x86\xb7"), 16), dice (p, "", 0, String::fromUTF8 ("\xe2\x9a\x84"), 18),
      axisBtn { { p, "axis", 0, "BAND" }, { p, "axis", 1, "TEXTURE" }, { p, "axis", 2, "POLARITY" }, { p, "axis", 3, "TIME" }, { p, "axis", 4, "MID/SIDE" } },
      sliceBtn { { p, "slices", 1, "1", 14 }, { p, "slices", 2, "2", 14 }, { p, "slices", 3, "3", 14 }, { p, "slices", 4, "4", 14 } },
      display (p), filter (p), resonate (p), output (p), move (p), lfoEditor (p), eqEditor (p), eqB (p, "", 0, "EQ")
{
    auto* bd = new Backdrop();
    bd->draw = [this] (Graphics& g) { drawBackdrop (g); };
    addAndMakeVisible (bd);
    addAndMakeVisible (preset);
    for (auto* b : { &abA, &abB, &osLow, &os2, &os4, &os8, &delta, &help, &undoB, &redoB, &dice }) addAndMakeVisible (b);
    undoB.setTooltip ("Undo (Ctrl/Cmd + Z)"); redoB.setTooltip ("Redo (Ctrl/Cmd + Shift + Z)"); dice.setTooltip ("Randomize: pick what to shake up");
    undoB.onOverride = [] { return false; }; redoB.onOverride = [] { return false; }; dice.onOverride = [] { return false; };
    undoB.onClick = [this] { proc.undo.undo(); }; redoB.onClick = [this] { proc.undo.redo(); };
    dice.onClick = [this]
    {
        PopupMenu m;
        m.addSectionHeader ("RANDOMIZE");
        m.addItem (1, "Smart: slices and filter"); m.addItem (2, "Slices only"); m.addItem (3, "Filter only"); m.addItem (4, "LFOs and their routes"); m.addItem (5, "Everything (also SHEAR BY)");
        m.addSeparator(); m.addItem (9, "Undo it: Ctrl/Cmd + Z", false);
        SafePointer<ShearUI> safe (this);
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (&dice), [safe] (int r)
        {
            if (safe == nullptr || r < 1 || r > 5) return;
            static const int what[] = { 0, ShearProcessor::RandSmart, ShearProcessor::RandSlices, ShearProcessor::RandFilter, ShearProcessor::RandMod, ShearProcessor::RandAll };
            safe->proc.randomize (what[r]);
            safe->layoutSlices(); safe->repaint();
        });
    };
    addMouseListener (this, true);
    setWantsKeyboardFocus (true);
    for (auto& b : axisBtn) addAndMakeVisible (b);
    for (auto& b : sliceBtn) addAndMakeVisible (b);
    addAndMakeVisible (display);
    for (int i = 0; i < shr::kMaxSlices; ++i)
    {
        slices[i] = std::make_unique<SlicePanel> (p, i); addChildComponent (*slices[i]);
        slices[i]->onEditCurve = [this] (int s) { openCurve (s); };
    }
    for (auto* c : std::initializer_list<Component*> { &filter, &resonate, &output, &move }) addAndMakeVisible (c);
    addChildComponent (lfoEditor);
    addChildComponent (eqEditor);
    addAndMakeVisible (eqB);
    addChildComponent (helpOverlay);
    eqB.onOverride = [this] { return eqEditor.isVisible(); };
    eqB.setTooltip ("EQ: boost or cut before the distortion (PRE) or after it (POST)");
    eqB.onClick = [this]
    {
        const bool open = ! eqEditor.isVisible();
        if (open && lfoEditor.isVisible()) { lfoEditor.setVisible (false); move.editorOpen = false; move.repaint(); }
        eqEditor.setVisible (open); display.editorOpen = open; display.repaint();
    };
    eqEditor.onClose = [this] { eqEditor.setVisible (false); display.editorOpen = false; display.repaint(); eqB.repaint(); };
    auto openEditor = [this] (bool open)
    {
        if (open && eqEditor.isVisible()) { eqEditor.setVisible (false); eqB.repaint(); }
        lfoEditor.setVisible (open); display.editorOpen = open; move.editorOpen = open;
        if (open) lfoEditor.editLfo();
        display.repaint(); move.repaint();
    };
    move.onEditor = openEditor;
    lfoEditor.onClose = [openEditor] { openEditor (false); };
    // every knob, for the LFO rings
    std::function<void (Component&)> collect = [this, &collect] (Component& c) { for (auto* ch : c.getChildren()) { if (auto* k = dynamic_cast<Knob*> (ch)) allKnobs.push_back (k); collect (*ch); } };
    collect (*this);

    abA.onOverride = [this] { return proc.abSlot == 0; }; abB.onOverride = [this] { return proc.abSlot == 1; };
    abA.onClick = [this] { proc.switchAB (0); repaint(); }; abB.onClick = [this] { proc.switchAB (1); repaint(); };
    abA.setTooltip ("Two settings to compare: A"); abB.setTooltip ("Two settings to compare: B");
    help.onOverride = [this] { return helpOverlay.isVisible(); };
    help.onClick = [this] { helpOverlay.setVisible (! helpOverlay.isVisible()); helpOverlay.toFront (false); };
    delta.setTooltip ("Hear only what SHEAR changes");
    os2.setTooltip ("Oversampling for ANALOG and SHAPE: less aliasing, more CPU and latency"); os4.setTooltip (os2.getTooltip()); os8.setTooltip (os2.getTooltip());
    osLow.setTooltip ("LOW LATENCY: 2x oversampling with fast filters, only a few samples late (about 0.1 ms). For drums, tracking and live playing");
    for (int i = 0; i < 4; ++i)
    {
        sliceBtn[i].setTooltip ("How many slices. In BAND, new bands come in clean at the low end (the others keep their sound)");
        sliceBtn[i].onClick = [this, i] { proc.setSliceCount (i + 1); };
    }

    setLookAndFeel (&look);
    setSize (1200, 860);
    startTimerHz (30);
}

ShearUI::~ShearUI() { stopTimer(); removeMouseListener (this); PopupMenu::dismissAllActiveMenus(); setLookAndFeel (nullptr); }

bool ShearUI::keyPressed (const KeyPress& k)
{
    if (k.getModifiers().isCommandDown() && (k.getKeyCode() == 'Z' || k.getKeyCode() == 'z'))
    {
        if (k.getModifiers().isShiftDown()) proc.undo.redo(); else proc.undo.undo();
        return true;
    }
    if (k.getModifiers().isCommandDown() && (k.getKeyCode() == 'Y' || k.getKeyCode() == 'y')) { proc.undo.redo(); return true; }
    return false;
}

// every press anywhere in the window starts a new undo step (so one drag is one undo)
void ShearUI::mouseDown (const MouseEvent& e)
{
    if (e.eventComponent != &undoB && e.eventComponent != &redoB) proc.undo.beginNewTransaction();
}

void ShearUI::openCurve (int slice)
{
    move.showView (0);
    lfoEditor.editCurve (slice);
    if (eqEditor.isVisible()) { eqEditor.setVisible (false); eqB.repaint(); }
    lfoEditor.setVisible (true); display.editorOpen = true; move.editorOpen = false;
    display.repaint(); move.repaint();
}

void ShearUI::resized()
{
    auto& F = ch::Fonts::get();
    if (auto* bd = backdropOf (*this)) bd->setBounds (getLocalBounds());
    helpOverlay.setBounds (getLocalBounds());
    // top bar (right to left)
    help.setBounds (1140, 17, 40, 38);
    const int dw = (int) textWidth (F.raj (14, 2), "DELTA") + 26;
    delta.setBounds (1124 - dw, 17, dw, 38);
    int x = 1124 - dw - 16;
    os8.setBounds (x - 40, 17, 40, 38); os4.setBounds (x - 82, 17, 40, 38); os2.setBounds (x - 124, 17, 40, 38); osLow.setBounds (x - 172, 17, 46, 38);
    x -= 172 + 14;
    abB.setBounds (x - 40, 17, 40, 38); abA.setBounds (x - 40 - 10 - 40, 17, 40, 38);
    x -= 90 + 16;
    preset.setBounds (x - 236, 17, 236, 38);
    x -= 236 + 8;
    dice.setBounds (x - 38, 17, 38, 38); x -= 38 + 8;
    redoB.setBounds (x - 34, 17, 34, 38); undoB.setBounds (x - 34 - 2 - 34, 17, 34, 38);
    // SHEAR BY row
    x = 20 + (int) textWidth (F.raj (14, 4), "SHEAR BY") + 10;
    for (auto& b : axisBtn)
    {
        const int w = (int) textWidth (F.raj (14, 2), b.paramId == "axis" ? StringArray { "BAND", "TEXTURE", "POLARITY", "TIME", "MID/SIDE" }[b.value] : String()) + 24;
        b.setBounds (x, 85, w, 30); x += w + 4;
    }
    for (int i = 0; i < 4; ++i) sliceBtn[i].setBounds (860 - (4 - i) * 30 - (3 - i) * 2, 86, 30, 28);
    {
        const int ew = (int) textWidth (F.raj (14, 2), String ("EQ ON")) + 24;
        eqB.setBounds (sliceBtn[0].getX() - 10 - (int) textWidth (F.raj (14, 4), "SLICES") - 4 - 22 - ew, 85, ew, 30);
    }
    display.setBounds (20, 126, 840, 210);
    layoutSlices();
    output.setBounds (20, 642, 548, 198);
    move.setBounds (580, 642, 280, 198);
    lfoEditor.setBounds (20, 126, 560, 210);
    eqEditor.setBounds (20, 126, 560, 210);
    filter.setBounds (876, 84, 304, 452);
    resonate.setBounds (876, 548, 304, 292);
}

void ShearUI::layoutSlices()
{
    const int n = activeSlices (proc);
    const int gap = 12, w = (840 - gap * (n - 1)) / n;
    for (int i = 0; i < shr::kMaxSlices; ++i)
    {
        slices[i]->setVisible (i < n);
        if (i < n) slices[i]->setBounds (20 + i * (w + gap), 348, i == n - 1 ? 840 - i * (w + gap) : w, 282);
    }
    shownN = n; shownAxis = (int) pv (proc, "axis");
    if (auto* bd = backdropOf (*this)) bd->repaint();
}

void ShearUI::drawBackdrop (Graphics& g)
{
    auto& F = ch::Fonts::get();
    g.fillAll (ch::bg);
    // the logo (its shadows are part of the image) and the tagline, lifted the same way
    const float lk = 169.0f / 338.0f;
    g.drawImageTransformed (F.logo, AffineTransform::scale (lk).translated (20 - 40 * lk, 11 - 40 * lk));
    ch::raisedText (g, "SPLIT DISTORTION", F.raj (13, 4), Colour (0xffe9edf1), { 205, 19, 300, 17 });
    ch::raisedText (g, "NOISE DIVISION", F.raj (12, 4, 600), ch::dim, { 205, 37, 300, 16 });
    drawText (g, "v" + String (SHEAR_VERSION_TEXT) + "  build " + buildStamp(), F.monoF (9), ch::faint, { 205, 55, 300, 12 });
    // SHEAR BY / SLICES
    ch::raisedText (g, "SHEAR BY", F.raj (14, 4), ch::soft, { 20, 84, 120, 32 });
    const float sw = textWidth (F.raj (14, 4), "SLICES");
    ch::raisedText (g, "SLICES", F.raj (14, 4), ch::soft, { (float) sliceBtn[0].getX() - 10 - sw, 84, sw + 4, 32 });
    // the display sits in the plate: a steel bezel around dark glass
    const auto d = display.getBounds().toFloat();
    g.setColour (Colours::white.withAlpha (0.16f)); g.fillRoundedRectangle (d.expanded (3).translated (0, 1), 10);
    g.setColour (Colours::black.withAlpha (0.55f)); g.fillRoundedRectangle (d.expanded (3).translated (0, -1), 10);
    g.setColour (Colour (0xff20242a)); g.fillRoundedRectangle (d.expanded (3), 10);
    // modules
    for (int i = 0; i < shr::kMaxSlices; ++i) if (slices[i]->isVisible()) ch::plate (g, slices[i]->getBounds().toFloat());
    for (auto* c : std::initializer_list<Component*> { &filter, &resonate, &output, &move }) ch::plate (g, c->getBounds().toFloat());
}

void ShearUI::timerCallback()
{
    display.tick(); display.repaint();
    move.repaint();
    if (lfoEditor.isVisible()) lfoEditor.tick();
    eqB.setText (EqEditor::active (proc) ? String ("EQ ON") : String ("EQ"));
    // knobs with an LFO on them move every frame
    const int ms = proc.modSerial.load();
    for (auto* k : allKnobs) if (k->modulated || ms != shownModSerial) k->repaint();
    if (proc.selectedSlice() != shownSel) { shownSel = proc.selectedSlice(); for (int i = 0; i < shr::kMaxSlices; ++i) slices[i]->repaint(); }
    if (ms != shownModSerial) { shownModSerial = ms; for (int i = 0; i < shr::kMaxSlices; ++i) slices[i]->repaint(); }
    for (int i = 0; i < shr::kMaxSlices; ++i)
        if (slices[i]->isVisible())
            for (auto* id : { "level", "drive", "char", "bias" })
                if (! proc.routesFor (ShearProcessor::sid (id, i)).empty()) { slices[i]->repaint(); break; }
    // the filter view follows its LFOs every frame (it only recomputes when the value has really moved)
    {
        bool moving = false;
        for (auto* id : { "cutoff", "morph", "spread", "res", "fDrive" }) if (! proc.routesFor (id).empty()) { moving = true; break; }
        if (moving) filter.refresh();
    }
    // the slice count and mode are checked every frame (cheap), so the panels always match the view
    const int n = activeSlices (proc), axis = (int) pv (proc, "axis");
    if (n != shownN || axis != shownAxis) { layoutSlices(); filter.refresh(); }
    if (++slowTick % 4 != 0) return;
    for (int i = 0; i < n; ++i) slices[i]->refresh();
    filter.refresh(); resonate.refresh();
    for (auto* b : { &abA, &abB, &osLow, &os2, &os4, &os8, &delta, &help }) b->repaint();
    undoB.enabledLook = proc.undo.canUndo(); redoB.enabledLook = proc.undo.canRedo(); undoB.repaint(); redoB.repaint();
    for (auto& b : axisBtn) b.repaint();
    for (int i = 0; i < 4; ++i)
    {
        const int v = i + 1;
        const bool ok = axis == shr::Band || ((axis == shr::Polarity || axis == shr::MidSide) ? v == 2 : (v == 2 || v == 3));
        sliceBtn[i].enabledLook = ok;
        sliceBtn[i].onOverride = [this, v] { return activeSlices (proc) == v; };
        sliceBtn[i].repaint();
    }
    if (proc.presets->getCurrentName() != shownPreset) { shownPreset = proc.presets->getCurrentName(); preset.repaint(); }
    move.refresh(); output.repaint();
}
