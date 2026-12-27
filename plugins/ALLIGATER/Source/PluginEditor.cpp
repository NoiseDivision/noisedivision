#include "PluginEditor.h"
#include <complex>
#include "BinaryData.h"
#if defined (__GNUC__)
 #pragma GCC diagnostic ignored "-Wmissing-field-initializers"     // (the window's items are listed with only the fields they use)
#endif

namespace agui
{
constexpr int kW = 1200, kHClosed = 780, kHOpen = 940;
// the lanes as tiles across the top (signal order, left to right), the editor under them, the quick shapes under it
const R kTilesR { 28, 180, 860, 60 }, kEd { 28, 250, 860, 380 }, kPal { 28, 638, 860, 34 }, kCard { 908, 94, 264, 236 }, kGuards { 908, 342, 264, 110 }, kOutR { 908, 464, 264, 220 };
const R kMore { 28, 698, 1144, 34 }, kDrawer { 28, 746, 1144, 170 };
enum Kind { kBtn, kChip, kKnob, kVal, kRow, kPat };
static juce::String U (const char* s) { return juce::String::fromUTF8 (s); }

const Theme& Theme::get (bool light)
{
    static const Theme dark = []
    {
        Theme t; auto c = [] (juce::uint32 v) { return juce::Colour (v); };
        t.ground = c (0xff0b0c0a); t.panel = c (0xff131511); t.panel2 = c (0xff161813); t.line = c (0xff23261f); t.edge = c (0xff2e3229); t.edge2 = c (0xff3e4436);
        t.fine = c (0xff1a1c17); t.tip = c (0xff080907); t.laneSel = c (0xff1a1d16); t.laneBg = c (0xff10120e); t.chipOn = c (0xff1e2416);
        t.text = c (0xffede6cf); t.soft = c (0xffcfcbb5); t.muted = c (0xffa3a38e); t.dim = c (0xff8a8a76); t.accent = c (0xff8fb04f); t.onAccent = c (0xff0b0c0a);
        const juce::uint32 ln[] = { 0xffede6cf, 0xff9dbf5a, 0xffe3b23c, 0xff7fb8b0, 0xffd2b48c, 0xffc9805a }; for (int i = 0; i < 6; ++i) t.lane[i] = c (ln[i]);
        const juce::uint32 bd[] = { 0xffede6cf, 0xffede6cf, 0xffe3b23c, 0xffb5cf6e }; for (int i = 0; i < 4; ++i) t.band[i] = c (bd[i]);
        return t;
    }();
    static const Theme lite = []
    {
        Theme t; auto c = [] (juce::uint32 v) { return juce::Colour (v); };
        t.ground = c (0xffede7d6); t.panel = c (0xfff7f3e8); t.panel2 = c (0xfff2eddf); t.line = c (0xffd9d2be); t.edge = c (0xffcbc3ac); t.edge2 = c (0xffb5ad96);
        t.fine = c (0xffe7e1d0); t.tip = c (0xfffffdf6); t.laneSel = c (0xffe6e0ca); t.laneBg = c (0xfff2eddf); t.chipOn = c (0xffe1e7cf);
        t.text = c (0xff1a1c16); t.soft = c (0xff3e3d31); t.muted = c (0xff605f4e); t.dim = c (0xff6a6956); t.accent = c (0xff56722a); t.onAccent = c (0xffede7d6);
        const juce::uint32 ln[] = { 0xff1a1c16, 0xff4f7a23, 0xff9a6e14, 0xff2b7268, 0xff86663a, 0xff9e4f2b }; for (int i = 0; i < 6; ++i) t.lane[i] = c (ln[i]);
        const juce::uint32 bd[] = { 0xff1a1c16, 0xff1a1c16, 0xff9a6e14, 0xff4f7a23 }; for (int i = 0; i < 4; ++i) t.band[i] = c (bd[i]);
        return t;
    }();
    return light ? lite : dark;
}

Fonts::Fonts()
{
    bold = juce::Typeface::createSystemTypefaceFor (BinaryData::SpaceGroteskBold_ttf, BinaryData::SpaceGroteskBold_ttfSize);
    regular = juce::Typeface::createSystemTypefaceFor (BinaryData::InterRegular_ttf, BinaryData::InterRegular_ttfSize);
    semibold = juce::Typeface::createSystemTypefaceFor (BinaryData::InterSemiBold_ttf, BinaryData::InterSemiBold_ttfSize);
    monoFace = juce::Typeface::createSystemTypefaceFor (BinaryData::JetBrainsMonoMedium_ttf, BinaryData::JetBrainsMonoMedium_ttfSize);
}

void LookAndFeel::use (const Theme& t)
{
    th = &t;
    setColour (juce::PopupMenu::backgroundColourId, t.panel2); setColour (juce::PopupMenu::textColourId, t.text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, t.chipOn); setColour (juce::PopupMenu::highlightedTextColourId, t.accent);
    setColour (juce::PopupMenu::headerTextColourId, t.muted);
    setColour (juce::TextEditor::backgroundColourId, t.ground); setColour (juce::TextEditor::textColourId, t.text);
    setColour (juce::TextEditor::outlineColourId, t.accent); setColour (juce::TextEditor::focusedOutlineColourId, t.accent);
    setColour (juce::CaretComponent::caretColourId, t.accent); setColour (juce::TextEditor::highlightColourId, t.chipOn);
    setColour (juce::AlertWindow::backgroundColourId, t.panel2); setColour (juce::AlertWindow::textColourId, t.text); setColour (juce::AlertWindow::outlineColourId, t.edge);
    setColour (juce::TextButton::buttonColourId, t.chipOn); setColour (juce::TextButton::textColourOffId, t.text);
}
void LookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& text, int w, int h)
{
    const auto& t = th ? *th : Theme::get (false);
    g.setColour (t.panel2); g.fillRoundedRectangle (0, 0, (float) w, (float) h, 6); g.setColour (t.edge2); g.drawRoundedRectangle (0.5f, 0.5f, w - 1.0f, h - 1.0f, 6, 1);
    g.setColour (t.text); g.setFont (fonts.body (14.0f)); g.drawFittedText (text, 12, 8, w - 24, h - 16, juce::Justification::topLeft, 8, 1.0f);
}
juce::Rectangle<int> LookAndFeel::getTooltipBounds (const juce::String& text, juce::Point<int> pos, juce::Rectangle<int> area)
{
    juce::GlyphArrangement ga; ga.addFittedText (fonts.body (14.0f), text, 0, 0, 340, 400, juce::Justification::topLeft, 8, 1.0f);
    const int h = (int) ga.getBoundingBox (0, -1, true).getHeight() + 18;
    return juce::Rectangle<int> (pos.x + 14, pos.y + 18, 364, h).constrainedWithin (area);
}

static void card (juce::Graphics& g, R r, juce::Colour fill, juce::Colour border, float radius = 12)
{
    g.setColour (fill); g.fillRoundedRectangle (r, radius); g.setColour (border); g.drawRoundedRectangle (r.reduced (0.5f), radius, 1);
}
static void text (juce::Graphics& g, const juce::Font& f, const juce::String& s, R r, juce::Colour c, juce::Justification j = juce::Justification::centredLeft, float kern = 0)
{
    g.setFont (std::abs (kern) > 1e-6f ? f.withExtraKerningFactor (kern) : f); g.setColour (c); g.drawText (s, r, j, false);
}

// ---------------------------------------------------------------------------------------------------------------- the window
AlligaterUI::AlligaterUI (AlligaterProcessor& p) : proc (p)
{
    lnf.use (theme());
    setLookAndFeel (&lnf);
    logoBone = juce::ImageCache::getFromMemory (BinaryData::logobone_png, BinaryData::logobone_pngSize);
    logoInk = juce::ImageCache::getFromMemory (BinaryData::logoink_png, BinaryData::logoink_pngSize);
    setSize (kW, (bool) proc.pref ("drawer", false) ? kHOpen : kHClosed);
    setWantsKeyboardFocus (true);
    tips.setMillisecondsBeforeTipAppears ((bool) proc.pref ("help", false) ? 600 : 100000000);
    startTimerHz (30);
}
AlligaterUI::~AlligaterUI() { setLookAndFeel (nullptr); }

void AlligaterUI::timerCallback()
{
    proc.engine.scopeBand.store (band()); proc.engine.scopeLane.store (lane());
    const int n = (int) cur().pts.size();
    sel.erase (std::remove_if (sel.begin(), sel.end(), [n] (int i) { return i < 0 || i >= n; }), sel.end());
    if (primary >= n) primary = sel.empty() ? -1 : sel.back();
    if (zoomOn) clampView();
    repaint();
}
void AlligaterUI::setDrawer (bool open)
{
    proc.setPref ("drawer", open);
    setSize (kW, open ? kHOpen : kHClosed);
    if (onSizeChange) onSizeChange();
    repaint();
}

// ---------------------------------------------------------------------------------------------------------------- the grid and the view
double AlligaterUI::gridStep() const
{
    static const double notes[] = { 4, 2, 1, 0.5, 0.25, 0.125, 0.0625, 0.03125 };
    const int g = juce::jlimit (0, 7, (int) proc.pref ("grid", 4)), feel = juce::jlimit (0, 4, (int) proc.pref ("feel", 0));
    if (feel == 3) return 1.0 / 5;
    if (feel == 4) return 1.0 / juce::jlimit (2, 16, (int) proc.pref ("customN", 7));
    return notes[g] * (feel == 1 ? 2.0 / 3 : feel == 2 ? 1.5 : 1.0);
}
juce::String AlligaterUI::gridName() const
{
    static const char* notes[] = { "1/1", "1/2", "1/4", "1/8", "1/16", "1/32", "1/64", "1/128" };
    const int g = juce::jlimit (0, 7, (int) proc.pref ("grid", 4)), feel = juce::jlimit (0, 4, (int) proc.pref ("feel", 0));
    if (feel == 3) return "5 / BEAT";
    if (feel == 4) return juce::String (juce::jlimit (2, 16, (int) proc.pref ("customN", 7))) + " / BEAT";
    return juce::String (notes[g]) + (feel == 1 ? "T" : feel == 2 ? "D" : "");
}
double AlligaterUI::snapT (double t, bool free) const
{
    if (! free && (bool) proc.pref ("snap", true)) { const double st = gridStep(); t = std::round (t / st) * st; }
    return std::round (t * ag::kTicks) / ag::kTicks;
}
void AlligaterUI::clampView()
{
    const double len = cur().len;
    zl = juce::jlimit (1.0 / 16, len, zl); zs = juce::jlimit (0.0, juce::jmax (0.0, len - zl), zs);
    if (zl >= len - 1e-9) zoomOn = false;
}
float AlligaterUI::xOf (double t) const { return kEd.getX() + (float) ((t - viewStart()) / viewLen()) * kEd.getWidth(); }
double AlligaterUI::tOf (float x) const { return viewStart() + (x - kEd.getX()) / kEd.getWidth() * viewLen(); }
float AlligaterUI::yOf (float v) const { const float top = kEd.getY() + 34, bot = kEd.getBottom() - 16; return bot - v * (bot - top); }
float AlligaterUI::vOf (float y) const { const float top = kEd.getY() + 34, bot = kEd.getBottom() - 16; return juce::jlimit (0.0f, 1.0f, (bot - y) / (bot - top)); }

// ---------------------------------------------------------------------------------------------------------------- texts
juce::String AlligaterUI::valueText (const juce::String& id) const
{
    const float v = proc.param (id);
    auto pct = [v] { return juce::String (juce::roundToInt (v)) + "%"; };
    auto hz = [] (float f) { return f >= 1000 ? juce::String (f / 1000.0f, f >= 10000 ? 0 : 1) + " kHz" : juce::String (juce::roundToInt (f)) + " Hz"; };
    if (id == "clickMs") return juce::String (v, v < 10 ? 1 : 0) + " ms";
    if (id == "followReach") return juce::String (juce::roundToInt (v)) + " ms";
    if (id == "duckDepth" || id == "ghostLevel" || id == "out") return (v > 0.05f ? "+" : v < -0.05f ? U ("\xe2\x88\x92") : "") + juce::String (std::abs (v), 1) + " dB";
    if (id == "filterLo" || id == "filterHi" || id == "crushRate" || id == "lowX" || id == "highX") return hz (v);
    if (id == "crushBits") return juce::String (juce::roundToInt (v)) + " BITS";
    if (id == "midiCC") return "CC " + juce::String (juce::roundToInt (v));
    if (id == "duckTrig") return juce::roundToInt (v) == 1 ? "SIDECHAIN" : "SONG";
    if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (proc.apvts.getParameter (id))) return p->getCurrentChoiceName().toUpperCase();
    if (auto* b = dynamic_cast<juce::AudioParameterBool*> (proc.apvts.getParameter (id))) return b->get() ? "ON" : "OFF";
    return pct();
}
juce::String AlligaterUI::pointValueText (float v) const
{
    switch (lane())
    {
        case ag::Gate: { const double g = 1 - proc.param ("gateDepth") * 0.01 * (1 - v); return g <= 0.0001 ? "OFF" : (g >= 0.99995 ? "0.00 dB" : U ("\xe2\x88\x92") + juce::String (-20 * std::log10 (g), 2) + " dB"); }
        case ag::Duck: { const double d = proc.param ("duckDepth") * (1 - v); return std::abs (d) < 0.005 ? "0.00 dB" : U ("\xe2\x88\x92") + juce::String (std::abs (d), 2) + " dB"; }
        case ag::Filter: { const double lo = proc.param ("filterLo"), hi = proc.param ("filterHi"); const double f = lo * std::pow (hi / lo, (double) v); return f >= 1000 ? juce::String (f / 1000, 2) + " kHz" : juce::String (juce::roundToInt (f)) + " Hz"; }
        case ag::Time:
        {
            if (v > 0.58f) { static const char* n[] = { "REPEAT 1/4", "REPEAT 1/8", "REPEAT 1/16", "REPEAT 1/32", "REPEAT 1/64" }; return n[juce::jlimit (0, 4, (int) ((v - 0.58f) / 0.084f))]; }
            if (v < 0.42f) return v < 0.005f ? "STOPPED" : "SPEED " + juce::String (juce::roundToInt (v / 0.42f * 100)) + "%";
            return "PLAYS ON";
        }
        case ag::Width: return juce::String (juce::roundToInt ((1 + (2 * v - 1) * proc.param ("widthAmt") * 0.01) * 100)) + "% WIDE";
        default: return juce::String (juce::roundToInt (v * 100)) + "% GRIT";
    }
}

// ---------------------------------------------------------------------------------------------------------------- the layout
void AlligaterUI::layout()
{
    its.clear();
    auto add = [this] (Item it) { its.push_back (std::move (it)); };
    auto toggle = [this] (const juce::String& id) { return [this, id] { proc.setParam (id, proc.param (id) > 0.5f ? 0.0f : 1.0f); }; };
    auto cycle = [this] (const juce::String& id) { return [this, id] { if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (proc.apvts.getParameter (id))) proc.setParam (id, (float) ((p->getIndex() + 1) % p->choices.size())); }; };
    auto isOn = [this] (const juce::String& id) { return [this, id] { return proc.param (id) > 0.5f; }; };

    // ---- header
    add ({ kBtn, R (632, 32, 40, 40), U ("\xe2\x80\xb9"), nullptr, nullptr, [this] { const int n = (int) ag::presets().size(); proc.applyPreset ((proc.presetIndex() + n - 1) % n); sel.clear(); }, {}, "The previous preset." });
    add ({ kPat, R (680, 32, 260, 40), "PRESET", nullptr, nullptr, [this] { presetMenu(); }, {}, "Presets by kind. Your own presets, Save and Delete are in the list too." });
    add ({ kBtn, R (948, 32, 40, 40), U ("\xe2\x80\xba"), nullptr, nullptr, [this] { const int n = (int) ag::presets().size(); proc.applyPreset ((proc.presetIndex() + 1) % n); sel.clear(); }, {}, "The next preset." });
    add ({ kBtn, R (996, 32, 52, 40), "A | B", nullptr, [this] { return proc.isB(); }, [this] { proc.switchAB(); sel.clear(); }, {}, "Two versions to compare: click to switch between A and B." });
    add ({ kBtn, R (1054, 32, 64, 40), "UNDO", nullptr, nullptr, [this] { proc.undo.undo(); }, {}, "Undo the last change (right-click: redo).", [this] { proc.undo.redo(); } });
    add ({ kBtn, R (1124, 32, 48, 40), (bool) proc.pref ("light", false) ? "DARK" : "LIGHT", nullptr, nullptr, [this] { setLight (! (bool) proc.pref ("light", false)); }, {}, "Dark or light." });
    add ({ kBtn, R (588, 32, 36, 40), "?", nullptr, [this] { return (bool) proc.pref ("help", false); }, [this] { proc.setPref ("help", ! (bool) proc.pref ("help", false)); tips.setMillisecondsBeforeTipAppears ((bool) proc.pref ("help", false) ? 600 : 100000000); }, {}, "Help: hover over anything to see what it does." });

    // ---- row 1: patterns, where the lanes play from, bands
    for (int p = 0; p < 4; ++p)
        add ({ kChip, R (104 + p * 42.0f, 95, 36, 34), juce::String::charToString ((juce::juce_wchar) ('A' + p)), nullptr, [this, p] { return pattern() == p; }, [this, p] { proc.setParam ("pattern", (float) p); sel.clear(); }, {},
               "Pattern " + juce::String::charToString ((juce::juce_wchar) ('A' + p)) + ": every lane and band has its own curves in each pattern. MIDI notes C1 to D#1 switch them. Right-click: copy, paste, clear.", [this, p] { patternMenu (p); } });
    const char* trig[] = { "SONG", "MIDI", "NOTES" };
    const char* trigTip[] = { "The lanes follow the song's position.", "Every MIDI note starts the lanes again from their beginning.", "The lanes start again on every note the sound plays." };
    for (int k = 0; k < 3; ++k)
        add ({ kChip, R (378 + k * 70.0f, 95, k == 2 ? 70.0f : 62.0f, 34), trig[k], nullptr, [this, k] { return juce::roundToInt (proc.param ("trigger")) == k; }, [this, k] { proc.setParam ("trigger", (float) k); }, {}, trigTip[k] });
    const char* bands[] = { "ALL", "LOW", "MID", "HIGH" };
    for (int b = 0; b < 4; ++b)
        add ({ kChip, R (640 + b * 48.0f, 95, 44, 34), bands[b], nullptr, [this, b] { return band() == b && ! overview(); }, [this, b] { selectBand (b); setOverview (false); }, {},
               b == 0 ? "The lanes on the whole sound." : "This band's own lanes. They play under the ALL lanes; a band with nothing on passes untouched." });
    add ({ kChip, R (834, 95, 54, 34), "BANDS", nullptr, [this] { return overview(); }, [this] { setOverview (! overview()); }, {}, "The three bands side by side, and where they split." });

    // ---- row 2: tools and grid
    const char* tools[] = { "POINT", "DRAW", "STEP", "LINE", "SHAPES", "ERASE" };
    const char* toolTip[] = { "Click to add a point, drag points, drag a diamond to bend its segment, drag on empty space to select. Alt: fine. Shift: off the grid.",
                              "Drag to draw: one point per grid step.", "Drag to paint flat steps, one per grid step.", "Drag a straight line; what is under it is replaced.",
                              "Ready-made shapes for this lane.", "Drag across points to remove them." };
    float x = 28;
    for (int k = 0; k < 6; ++k)
    {
        const float w = k == 4 ? 70.0f : 60.0f;
        add ({ kChip, R (x, 138, w, 30), tools[k], nullptr, [this, k] { return k != 4 && tool() == k; }, [this, k] { if (k == 4) shapesMenu(); else setTool (k); }, {}, toolTip[k] });
        x += w + 6;
    }
    add ({ kVal, R (540, 138, 102, 30), "GRID", [this] { return "GRID " + gridName(); }, [] { return true; }, [this] { gridMenu(); }, {}, "How finely points snap: 1/1 to 1/128, straight, triplet, dotted, 5 per beat or your own number per beat." });
    add ({ kVal, R (648, 138, 56, 30), "SNAP", [] { return juce::String ("SNAP"); }, [this] { return (bool) proc.pref ("snap", true); }, [this] { proc.setPref ("snap", ! (bool) proc.pref ("snap", true)); }, {}, "Points land on the grid (hold Shift to place one off it)." });
    add ({ kVal, R (710, 138, 92, 30), "SWING", [this] { return "SWING " + juce::String (juce::roundToInt (proc.param ("swing"))) + "%"; }, [] { return false; }, nullptr, "swing", "Every second 16th later, for every lane. Drag, or double-click to type." });
    add ({ kVal, R (808, 138, 80, 30), "LENGTH", [this] { const double l = cur().len; return l >= 4 ? juce::String (l / 4, std::abs (std::fmod (l, 4.0)) < 1e-9 ? 0 : 2) + (std::abs (l - 4) < 1e-9 ? " BAR" : " BARS") : juce::String (l, 2) + " BEATS"; }, [] { return false; }, [this] { lengthMenu(); }, {}, "This lane's length: 1 beat to 64 bars. Lanes can have different lengths." });

    // ---- the lanes (tiles): on/off squares, and the tile itself selects
    for (int l = 0; l < ag::kLanes; ++l)
    {
        const R row = tileOf (l);
        const bool can = ag::laneInBand (band(), l);
        add ({ kRow, row.withWidth (28).withHeight (28), "", nullptr, [this, l] { return ag::laneInBand (band(), l) && proc.param (AlligaterProcessor::onId (band(), l)) > 0.5f; },
               can ? toggle (AlligaterProcessor::onId (band(), l)) : std::function<void()> (nullptr), {}, can ? "This lane on or off (in this band)." : "TIME works on the whole sound only." });
        add ({ kRow, row.withTrimmedLeft (28), "", nullptr, nullptr, [this, l] { selectLane (l); zoomOn = false; }, {}, "Edit this lane below. The % is the curve's average. Right-click: copy, paste, clear.", [this, l] { selectLane (l); laneMenu(); } });
    }

    // ---- the right column
    if (sel.empty())
    {
        struct K { juce::String id; const char* label; }; const juce::String sm = AlligaterProcessor::smId (band(), lane());
        std::vector<K> knobs; std::vector<std::pair<const char*, const char*>> rows;   // (id, text)
        switch (lane())
        {
            case ag::Gate:   knobs = { { "gateDepth", "DEPTH" }, { sm, "SMOOTH" }, { "mixGate", "MIX" } }; rows = { { "follow", "Steps snap to note starts" }, { "ghost", "Cut parts echo softly" } }; break;
            case ag::Duck:   knobs = { { "duckDepth", "DEPTH" }, { sm, "SMOOTH" }, { "mixDuck", "MIX" } }; rows = { { "duckTrig", "The song, or the sidechain" }, { "levelGuard", "As loud as the dry sound" } }; break;
            case ag::Filter: knobs = { { "filterLo", "LOW" }, { "filterHi", "HIGH" }, { "filterRes", "RES" }, { sm, "SMOOTH" } }; rows = { { "filterType", "24 dB per octave" }, { "mixFilter", "Filtered against dry" } }; break;
            case ag::Time:   knobs = { { "mixTime", "MIX" }, { sm, "SMOOTH" }, { "swing", "SWING" } }; rows = { { "", "Up: repeats 1/4 to 1/64" }, { "", "Down: slows down; 0 stops" } }; break;
            case ag::Width:  knobs = { { "widthAmt", "AMOUNT" }, { "panAmt", "PAN" }, { sm, "SMOOTH" }, { "mixWidth", "MIX" } }; rows = { { "widthMode", "Width, pan or both" }, { "lowsMono", "Below 120 Hz stays centred" } }; break;
            default:         knobs = { { "crushBits", "BITS" }, { "crushRate", "RATE" }, { "crushDrive", "DRIVE" }, { sm, "SMOOTH" } }; rows = { { "mixCrush", "Crushed against dry" }, { "", "The curve sets how much" } }; break;
        }
        static const std::map<juce::String, juce::String> tipsFor {
            { "gateDepth", "How far the gate closes: 100% is silence." }, 
            { "duckDepth", "How far the duck goes down at the bottom of its curve." }, { "clickMs", "CLICK GUARD: the shortest any jump may take, so nothing clicks. No delay." },
            { "filterLo", "The cutoff at the bottom of the curve." }, { "filterHi", "The cutoff at the top of the curve." }, { "filterRes", "The filter's resonance." },
            { "widthAmt", "How much wider and narrower the curve makes the sound." }, { "panAmt", "How far the curve pans." }, { "crushBits", "The bit depth at full crush." },
            { "crushRate", "The sample rate at full crush." }, { "crushDrive", "Drive into the crush." }, { "swing", "Every second 16th later, for every lane." },
            { "follow", "FOLLOW THE NOTES: a gate step waits for a late note or opens early for an early one (up to REACH)." }, { "ghost", "GHOST: what the gate cuts away plays as a soft echo under the gaps." },
            { "duckTrig", "DUCK plays with the other lanes, or the kick on the sidechain restarts it." }, { "levelGuard", "LEVEL GUARD: as loud as the dry sound, never with higher peaks." },
            { "filterType", "Low-pass, high-pass or band-pass." }, { "widthMode", "The curve changes the width, the panning, or both." }, { "lowsMono", "Keeps the lows in the middle." } };
        auto tipOf = [] (const juce::String& id) { if (id.startsWith ("sm_")) return juce::String ("SMOOTH: rounds the corners of this lane's curve, in time with the song. 0 % plays it exactly as drawn; the thin line is what you drew, the full one what plays.");
                                                   auto it = tipsFor.find (id); return it != tipsFor.end() ? it->second : (id.startsWith ("mix") ? juce::String ("This lane against the sound without it.") : juce::String()); };
        const float kw = knobs.size() > 3 ? 55.0f : 72.0f, kgap = knobs.size() > 3 ? 4.0f : 8.0f;      // (three knobs or four in the card's width)
        for (size_t k = 0; k < knobs.size(); ++k)
            add ({ kKnob, R (kCard.getX() + 16 + k * (kw + kgap), kCard.getY() + 36, kw, 96), knobs[k].label, nullptr, nullptr, nullptr, knobs[k].id, tipOf (knobs[k].id) });
        for (size_t k = 0; k < rows.size(); ++k)
        {
            const juce::String id = rows[k].first; const R r (kCard.getX() + 16, kCard.getY() + 144 + k * 44.0f, kCard.getWidth() - 32, 38);
            if (id.isEmpty()) { add ({ kRow, r, rows[k].second, nullptr, nullptr, nullptr, {}, {} }); continue; }
            static const std::map<juce::String, juce::String> names { { "follow", "FOLLOW THE NOTES" }, { "ghost", "GHOST" }, { "duckTrig", "PLAYS FROM" }, { "levelGuard", "LEVEL GUARD" },
                { "filterType", "TYPE" }, { "mixFilter", "MIX" }, { "widthMode", "MODE" }, { "lowsMono", "LOWS MONO" }, { "mixCrush", "MIX" } };
            auto* prm = proc.apvts.getParameter (id);
            const bool isBool = dynamic_cast<juce::AudioParameterBool*> (prm) != nullptr, isChoice = dynamic_cast<juce::AudioParameterChoice*> (prm) != nullptr;
            add ({ kRow, r, names.at (id), [this, id] { return valueText (id); }, isBool ? std::function<bool()> (isOn (id)) : [] { return true; },
                   isBool ? std::function<void()> (toggle (id)) : isChoice ? std::function<void()> (cycle (id)) : std::function<void()> (nullptr), isBool || isChoice ? juce::String() : id, tipOf (id), nullptr, rows[k].second });
        }
    }
    // the guards
    add ({ kRow, R (kGuards.getX() + 16, kGuards.getY() + 30, kGuards.getWidth() - 32, 36), "LEVEL GUARD", [this] { return proc.param ("levelGuard") > 0.5f ? juce::String (proc.engine.guardDb.load() >= 0 ? "+" : U ("\xe2\x88\x92")) + juce::String (std::abs (proc.engine.guardDb.load()), 1) + " dB" : juce::String ("OFF"); },
           isOn ("levelGuard"), toggle ("levelGuard"), {}, "As loud as the dry sound, never with higher peaks: a fair A / B. Click to switch it off or on.", nullptr, "As loud as the dry sound" });
    add ({ kRow, R (kGuards.getX() + 16, kGuards.getY() + 70, kGuards.getWidth() - 32, 36), "CLICK GUARD", [this] { return valueText ("clickMs"); }, [] { return true; }, nullptr, "clickMs", "The shortest any jump may take, so hard edges never click. No delay. Drag, or double-click to type.", nullptr, "Smooth edges, no delay" });
    // the output card: the chain
    add ({ kChip, R (kOutR.getX() + 16, kOutR.getY() + 96, 70, 26), "CHAIN", nullptr, isOn ("chainOn"), toggle ("chainOn"), {}, "CHAIN: the patterns play in this order (following the song)." });
    add ({ kVal, R (kOutR.getX() + 178, kOutR.getY() + 96, 70, 26), "STEP", [this] { return valueText ("chainBars"); }, [] { return false; }, cycle ("chainBars"), {}, "How long each pattern in the chain plays." });
    for (int k = 0; k < 4; ++k)
    {
        const juce::String id = "chain" + juce::String (k + 1);
        add ({ kPat, R (kOutR.getX() + 16 + k * 60.0f, kOutR.getY() + 130, 52, 32), "", [this, id] { return valueText (id); }, [this, k] { return (bool) (proc.param ("chainOn") > 0.5f) && k == 0; }, cycle (id), {}, "Click to change this step's pattern." });
    }
    add ({ kVal, R (kOutR.getX() + 16, kOutR.getY() + 174, 112, 32), "MIX", [this] { return "MIX " + valueText ("mix"); }, [] { return false; }, nullptr, "mix", "Everything against the dry sound." });
    add ({ kVal, R (kOutR.getX() + 136, kOutR.getY() + 174, 112, 32), "OUT", [this] { return "OUT " + valueText ("out"); }, [] { return false; }, nullptr, "out", "The output level." });

    // ---- MORE and the drawer
    add ({ kBtn, kMore, "MORE", nullptr, [this] { return (bool) proc.pref ("drawer", false); }, [this] { setDrawer (! (bool) proc.pref ("drawer", false)); }, {}, "More settings: variation, ghost, follow the notes, sidechain and MIDI out, the band splits." });
    if ((bool) proc.pref ("drawer", false))
    {
        const float cw = (kDrawer.getWidth() - 36) / 4;
        struct V { const char* id; const char* label; };
        const std::vector<std::vector<V>> cards {
            { { "varEvery", "EVERY" }, { "varMode", "DOES" } },
            { { "ghost", "GHOST" }, { "ghostTime", "TIME" }, { "ghostLevel", "LEVEL" }, { "ghostFb", "FEEDBACK" } },
            { { "follow", "FOLLOW" }, { "followReach", "REACH" }, { "followListen", "LISTEN" } },
            { { "duckTrig", "DUCK FROM" }, { "midiLane", "MIDI LANE" }, { "midiCC", "SENDS" }, { "lowX", "LOW / MID" }, { "highX", "MID / HIGH" } } };
        for (size_t c = 0; c < cards.size(); ++c)
        {
            const R cr (kDrawer.getX() + c * (cw + 12), kDrawer.getY(), cw, kDrawer.getHeight());
            const int n = (int) cards[c].size(); const int cols = n > 3 ? 3 : n; const float vw = (cw - 32 - (cols - 1) * 6) / cols;
            for (int k = 0; k < n; ++k)
            {
                const juce::String id = cards[c][(size_t) k].id; auto* prm = proc.apvts.getParameter (id);
                const bool isBool = dynamic_cast<juce::AudioParameterBool*> (prm) != nullptr, isChoice = dynamic_cast<juce::AudioParameterChoice*> (prm) != nullptr;
                const int row = k / cols, col = k % cols; const bool two = n > 3;
                add ({ kVal, R (cr.getX() + 16 + col * (vw + 6), cr.getY() + (two ? 70.0f : 104.0f) + row * 46.0f, vw, 40), cards[c][(size_t) k].label, [this, id] { return valueText (id); },
                       isBool ? std::function<bool()> (isOn (id)) : [] { return false; }, isBool ? std::function<void()> (toggle (id)) : isChoice ? std::function<void()> (cycle (id)) : std::function<void()> (nullptr),
                       isBool || isChoice ? juce::String() : id, {} });
            }
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------- painting
void AlligaterUI::paint (juce::Graphics& g)
{
    layout();
    const auto& t = theme();
    g.fillAll (t.ground);
    drawHeader (g);
    if (overview()) drawOverview (g); else drawEditor (g);
    drawLanes (g);
    if (! overview()) drawPalette (g);
    drawRight (g);
    if ((bool) proc.pref ("drawer", false)) drawDrawer (g);
    for (auto& it : its) drawItem (g, it);
}

void AlligaterUI::drawHeader (juce::Graphics& g)
{
    const auto& t = theme();
    const auto& logo = (bool) proc.pref ("light", false) ? logoInk : logoBone;
    if (logo.isValid()) g.drawImage (logo, R (28, 27, 50.0f * logo.getWidth() / logo.getHeight(), 50), juce::RectanglePlacement::stretchToFit);
    const float lx = 28 + 50.0f * (logo.isValid() ? (float) logo.getWidth() / logo.getHeight() : 3) + 16;
    g.setColour (t.edge); g.drawLine (lx, 34, lx, 70, 1);
    text (g, fonts.semi (11.0f), U ("LFO TOOL \xc2\xb7 RHYTHM SHAPER"), R (lx + 14, 36, 220, 16), t.muted, juce::Justification::centredLeft, 0.18f);
    text (g, fonts.semi (11.0f), "NOISE DIVISION", R (lx + 14, 54, 220, 16), t.muted, juce::Justification::centredLeft, 0.18f);
    // row labels
    text (g, fonts.semi (12.0f), "PATTERN", R (28, 95, 70, 34), t.muted, juce::Justification::centredLeft, 0.1f);
    text (g, fonts.semi (12.0f), "PLAYS FROM", R (282, 95, 92, 34), t.muted, juce::Justification::centredLeft, 0.1f);
    text (g, fonts.semi (12.0f), "BAND", R (598, 95, 40, 34), t.muted, juce::Justification::centredLeft, 0.1f);
    // the pattern being heard (MIDI or the chain may differ from the one being edited)
    const int playingP = proc.engine.playingPattern.load();
    g.setColour (t.accent); g.fillEllipse (104 + playingP * 42.0f + 15, 131, 6, 6);
}

void AlligaterUI::drawItem (juce::Graphics& g, const Item& it)
{
    const auto& t = theme();
    const bool hot = it.r.contains (mouse()) && (it.click || it.dragId.isNotEmpty() || it.right);
    const bool on = it.on ? it.on() : false;
    switch (it.kind)
    {
        case kBtn:
        {
            if (it.label == "MORE")
            {
                card (g, it.r, t.panel, on ? t.accent : (hot ? t.edge2 : t.line), 8);
                text (g, fonts.semi (12.0f), on ? U ("LESS  \xe2\x96\xb4") : U ("MORE  \xe2\x96\xbe   VARIATION \xc2\xb7 GHOST \xc2\xb7 FOLLOW THE NOTES \xc2\xb7 SIDECHAIN \xc2\xb7 MIDI OUT \xc2\xb7 BAND SPLITS"), it.r, t.soft, juce::Justification::centred, 0.2f);
                break;
            }
            card (g, it.r, on ? t.chipOn : t.panel2, on ? t.accent : (hot ? t.edge2 : t.edge), 8);
            text (g, it.label.length() <= 2 ? fonts.semi (16.0f) : fonts.semi (12.0f), it.label, it.r, on ? t.accent : t.text, juce::Justification::centred, 0.12f);
            break;
        }
        case kPat:
        {
            if (it.label == "PRESET")
            {
                card (g, it.r, t.panel, hot ? t.edge2 : t.edge, 8);
                const auto& list = ag::presets(); const int pi = proc.presetIndex();
                const juce::String user = proc.userPresetName();
                text (g, fonts.mono (13.0f), "PRESET", it.r.withTrimmedLeft (14), t.muted);
                text (g, fonts.mono (13.0f), user.isNotEmpty() ? user : juce::String (list[(size_t) juce::jlimit (0, (int) list.size() - 1, pi)].name), it.r.withTrimmedLeft (78).withTrimmedRight (36), t.text);
                if (user.isEmpty()) text (g, fonts.mono (13.0f), juce::String (pi + 1).paddedLeft ('0', 2), it.r.withTrimmedRight (14), t.dim, juce::Justification::centredRight);
                break;
            }
            card (g, it.r, on ? t.accent : t.panel2, on ? t.accent : (hot ? t.edge2 : t.edge), 6);
            text (g, fonts.head (14.0f), it.text ? it.text() : it.label, it.r, on ? t.onAccent : t.text, juce::Justification::centred);
            break;
        }
        case kChip:
        {
            const bool pat = it.label.length() == 1;
            if (pat) { card (g, it.r, on ? t.accent : juce::Colours::transparentBlack, on ? t.accent : (hot ? t.edge2 : t.edge), 8); text (g, fonts.head (14.0f), it.label, it.r, on ? t.onAccent : t.soft, juce::Justification::centred); break; }
            const float rad = it.r.getHeight() <= 30 ? 6.0f : it.r.getHeight() / 2;
            card (g, it.r, on ? t.chipOn : juce::Colours::transparentBlack, on ? t.accent : (hot ? t.edge2 : t.edge), rad);
            text (g, fonts.semi (it.r.getHeight() <= 30 ? 11.0f : 12.0f), it.label, it.r, on ? t.accent : t.soft, juce::Justification::centred, 0.12f);
            break;
        }
        case kVal:
        {
            const bool box = it.r.getHeight() >= 40;
            card (g, it.r, box ? t.ground : juce::Colours::transparentBlack, on ? t.accent : (hot ? t.edge2 : (box ? t.line : t.edge)), box ? 8.0f : 6.0f);
            if (box)
            {
                text (g, fonts.mono (13.0f), it.text ? it.text() : "", R (it.r.getX() + 8, it.r.getY() + 4, it.r.getWidth() - 12, 18), on ? t.accent : t.text);
                text (g, fonts.semi (10.0f), it.label, R (it.r.getX() + 8, it.r.getY() + 22, it.r.getWidth() - 12, 14), t.muted, juce::Justification::centredLeft, 0.12f);
            }
            else text (g, fonts.mono (12.0f), it.text ? it.text() : it.label, it.r, on ? t.accent : (it.label == "GRID" ? t.text : t.muted), juce::Justification::centred);
            break;
        }
        case kKnob:
        {
            card (g, it.r, t.ground, hot ? t.edge2 : t.line, 10);
            const juce::Point<float> c (it.r.getCentreX(), it.r.getY() + 30); const float rad = 18;
            float v = 0; if (auto* p = proc.apvts.getParameter (it.dragId)) v = p->getValue();
            const float a0 = -juce::MathConstants<float>::pi * 0.75f, span = juce::MathConstants<float>::pi * 1.5f;
            juce::Path tr; tr.addCentredArc (c.x, c.y, rad, rad, 0, a0, a0 + span, true);
            g.setColour (t.line); g.strokePath (tr, juce::PathStrokeType (4, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            juce::Path vp; vp.addCentredArc (c.x, c.y, rad, rad, 0, a0, a0 + span * juce::jmax (0.001f, v), true);
            g.setColour (t.lane[lane()] == t.text ? t.accent : t.lane[lane()]); g.strokePath (vp, juce::PathStrokeType (4, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            text (g, fonts.mono (it.r.getWidth() < 60 ? 11.0f : 12.5f), valueText (it.dragId), R (it.r.getX(), it.r.getY() + 54, it.r.getWidth(), 18), t.text, juce::Justification::centred);
            text (g, fonts.semi (10.0f), it.label, R (it.r.getX(), it.r.getY() + 72, it.r.getWidth(), 16), t.muted, juce::Justification::centred, 0.12f);
            break;
        }
        case kRow:
        {
            if (it.r.getWidth() <= 28 && it.label.isEmpty())   // a lane's on / off square
            {
                const int l = laneOfTile (it.r.getX()); const bool can = it.click != nullptr;
                const R sq (it.r.getX() + 10, it.r.getY() + 10, 12, 12);
                if (on) { g.setColour (t.lane[l]); g.fillRoundedRectangle (sq, 3); }
                else { g.setColour (can ? t.lane[l].withAlpha (0.6f) : t.edge); g.drawRoundedRectangle (sq.reduced (0.5f), 3, 1.5f); }
                break;
            }
            if (it.label.isEmpty()) break;          // (a lane row: drawn by drawLanes)
            const bool hasValue = it.text != nullptr;
            const bool guard = it.r.getX() > kGuards.getX() && it.r.getY() >= kGuards.getY() && it.r.getY() < kGuards.getBottom();
            if (! hasValue) { text (g, fonts.body (12.5f), it.label, it.r, t.muted); break; }
            text (g, fonts.semi (13.0f), it.label, R (it.r.getX(), it.r.getY() + 2, 170, 16), t.text, juce::Justification::centredLeft, 0.06f);
            text (g, fonts.body (12.0f), it.sub, R (it.r.getX(), it.r.getY() + 19, 170, 15), t.muted);
            if (hasValue)
            {
                const juce::String v = it.text(); const float w = juce::jmax (52.0f, juce::GlyphArrangement::getStringWidth (fonts.semi (11.0f), v) + 20);
                const R pill (it.r.getRight() - w, it.r.getCentreY() - 13, w, 26);
                const juce::Colour fillC = lane() == ag::Gate || guard ? t.accent : t.lane[lane()];
                if (on) { g.setColour (fillC); g.fillRoundedRectangle (pill, 6); }
                else { g.setColour (hot ? t.edge2 : t.edge); g.drawRoundedRectangle (pill.reduced (0.5f), 6, 1); }
                text (g, fonts.semi (11.0f), v, pill, on ? t.onAccent : t.soft, juce::Justification::centred, 0.06f);
            }
            break;
        }
        default: break;
    }
}

juce::Path AlligaterUI::curvePath (const ag::Shape& s, R area, double v0, double vl, bool fill, double poleBeats) const
{
    juce::Path p; int hint = -1;
    const int steps = juce::jmax (1, (int) area.getWidth());
    auto y = [&] (float v) { return area.getBottom() - v * area.getHeight(); };
    // SMOOTH: the same two lags as the sound, run from well before the view (so they have settled), in steps fine enough for the lag
    double s1 = 0, s2 = 0; int sub = 1; double h = vl / steps, a = 1;
    if (poleBeats > 1e-9)
    {
        sub = juce::jlimit (1, 64, (int) std::ceil (h / (poleBeats / 4))); h /= sub; a = 1 - std::exp (-h / poleBeats);
        double t0 = v0 - 12 * poleBeats; const int pre = juce::jmin (200000, (int) std::ceil ((v0 - t0) / h)); t0 = v0 - pre * h;
        s1 = s2 = ag::valueAt (s, ag::wrap (t0, s.len), hint);
        for (int k = 1; k <= pre; ++k) { const float u = ag::valueAt (s, ag::wrap (t0 + k * h, s.len), hint); s1 += a * (u - s1); s2 += a * (s1 - s2); }
    }
    for (int i = 0; i <= steps; ++i)
    {
        const double tt = v0 + vl * i / steps;
        float v;
        if (poleBeats > 1e-9)
        {
            if (i > 0) for (int k = sub - 1; k >= 0; --k) { const float u = ag::valueAt (s, ag::wrap (tt - k * h, s.len), hint); s1 += a * (u - s1); s2 += a * (s1 - s2); }
            v = (float) s2;
        }
        // (exact at points that jump: take the value just before and just after)
        else v = ag::valueAt (s, ag::wrap (tt, s.len) < 1e-12 && tt > 0 ? s.len - 1e-9 : ag::wrap (tt, s.len), hint);
        const float x = area.getX() + (float) i;
        if (i == 0) p.startNewSubPath (x, y (v)); else p.lineTo (x, y (v));
    }
    // the jumps inside the view, drawn straight
    if (fill) { p.lineTo (area.getRight(), area.getBottom()); p.lineTo (area.getX(), area.getBottom()); p.closeSubPath(); }
    return p;
}

void AlligaterUI::drawEditor (juce::Graphics& g)
{
    const auto& t = theme(); const auto& s = cur(); const int l = lane();
    card (g, kEd, t.panel, t.line);
    juce::Graphics::ScopedSaveState ss (g); g.reduceClipRegion (kEd.reduced (1).toNearestInt());
    const double v0 = viewStart(), vl = viewLen();
    const R plot (kEd.getX(), kEd.getY() + 34, kEd.getWidth(), kEd.getHeight() - 50);
    // the grid: fine steps, beats, bars
    const double st = gridStep();
    if (kEd.getWidth() * st / vl >= 5)
        for (double gt = std::ceil (v0 / st) * st; gt <= v0 + vl; gt += st) { g.setColour (t.fine); g.drawVerticalLine ((int) xOf (gt), kEd.getY(), kEd.getBottom()); }
    for (double b = std::ceil (v0); b <= v0 + vl; b += 1) { const bool bar = std::abs (std::fmod (b, 4.0)) < 1e-9; g.setColour (bar ? t.edge2 : t.edge); g.drawVerticalLine ((int) xOf (b), kEd.getY(), kEd.getBottom()); }
    g.setColour (t.fine); for (float v : { 0.25f, 0.5f, 0.75f }) g.drawHorizontalLine ((int) yOf (v), kEd.getX(), kEd.getRight());
    drawScope (g, plot, v0, vl);
    // the curve
    const juce::Colour lc = t.lane[l];
    const double pole = poleOf (band(), l);
    g.setColour (lc.withAlpha (0.12f)); g.fillPath (curvePath (s, plot, v0, vl, true, pole));
    if (pole > 1e-9)   // SMOOTH on: what you drew stays as a thin line, what plays is the full one
    {
        g.setColour (lc.withAlpha (0.4f)); g.strokePath (curvePath (s, plot, v0, vl, false), juce::PathStrokeType (1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (lc); g.strokePath (curvePath (s, plot, v0, vl, false, pole), juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    else { g.setColour (lc); g.strokePath (curvePath (s, plot, v0, vl, false), juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); }
    // the box being dragged
    if (drag == Box) { const R b = R (down, mouse()).getIntersection (kEd); g.setColour (t.text.withAlpha (0.05f)); g.fillRect (b); g.setColour (t.text.withAlpha (0.5f)); g.drawDashedLine (juce::Line<float> (b.getTopLeft(), b.getTopRight()), std::array<float, 2> { 4, 4 }.data(), 2); g.drawRect (b, 1); }
    if (drag == Line) { g.setColour (t.text.withAlpha (0.7f)); g.drawLine (juce::Line<float> (down, mouse()), 1.5f); }
    // the segments' handles and the points
    const int n = (int) s.pts.size();
    for (int i = 0; i < n; ++i)
    {
        const auto& a = s.pts[(size_t) i]; const double tb = i + 1 < n ? s.pts[(size_t) i + 1].t : s.len;
        const float xa = xOf (a.t), xb = xOf (tb);
        if (a.s != ag::Hold && xb - xa > 18 && xb > kEd.getX() && xa < kEd.getRight())
        {
            const float vb = i + 1 < n ? s.pts[(size_t) i + 1].v : s.pts[0].v;
            const bool countType = a.s == ag::Step || a.s == ag::Sine || a.s == ag::Triangle || a.s == ag::Noise;
            if (std::abs (vb - a.v) > 0.01f || countType)
            {
                const float hv = countType ? juce::jmax (a.v, vb) : ag::segment (a, vb, 0.5, (uint32_t) i);
                const juce::Point<float> hp ((xa + xb) / 2, countType ? yOf (hv) - 8 : yOf (hv));
                juce::Path d; d.addRectangle (-4.0f, -4.0f, 8.0f, 8.0f); d.applyTransform (juce::AffineTransform::rotation (juce::MathConstants<float>::pi / 4).translated (hp));
                g.setColour (t.panel); g.fillPath (d); g.setColour (handleSeg == i && drag == Handle ? t.text : t.accent); g.strokePath (d, juce::PathStrokeType (1.6f));
            }
        }
        const float x = xOf (a.t); if (x < kEd.getX() - 8 || x > kEd.getRight() + 8) continue;
        const bool on = std::find (sel.begin(), sel.end(), i) != sel.end();
        const float sz = i == primary && on ? 12.0f : (on ? 9.0f : (kEd.getWidth() / juce::jmax (1.0f, (float) n * (float) (viewLen() / s.len)) < 10 ? 5.0f : 8.0f));
        const R pr (x - sz / 2, yOf (a.v) - sz / 2, sz, sz);
        g.setColour (on ? t.text : t.panel); g.fillEllipse (pr); g.setColour (lc); g.drawEllipse (pr, 1.8f);
    }
    // where the lane is playing
    const double pos = proc.engine.lanePos[band()][l].load();
    if (pos >= v0 && pos <= v0 + vl) { g.setColour (t.text.withAlpha (0.85f)); g.drawVerticalLine ((int) xOf (pos), kEd.getY(), kEd.getBottom()); }
    // labels
    text (g, fonts.mono (11.0f), ag::laneName (l), R (kEd.getX() + 12, kEd.getY() + 8, 70, 14), lc.withAlpha (1.0f));
    const char* unit[] = { "VOLUME", "VOLUME", "BRIGHTNESS", "PLAYBACK", "STEREO", "GRIT" };
    const juce::String b = band() == 0 ? "" : juce::String (U (" \xc2\xb7 ")) + (band() == 1 ? "LOW BAND" : band() == 2 ? "MID BAND" : "HIGH BAND");
    text (g, fonts.mono (11.0f), juce::String (unit[l]) + b + (zoomOn ? U (" \xc2\xb7 ZOOM ") + juce::String (juce::roundToInt (s.len / vl * 100)) + "%" : juce::String()), R (kEd.getX() + 70, kEd.getY() + 8, 400, 14), t.muted);
    text (g, fonts.body (11.0f), U ("ALT FINE \xc2\xb7 SHIFT OFF GRID \xc2\xb7 DOUBLE-CLICK DELETES \xc2\xb7 WHEEL ZOOMS"), R (kEd.getRight() - 412, kEd.getY() + 8, 400, 14), t.dim, juce::Justification::centredRight, 0.05f);
    // the selected point's readout
    if (primary >= 0 && primary < n && drag != Box)
    {
        const auto& a = s.pts[(size_t) primary];
        const long long tk = std::llround (a.t * ag::kTicks);
        const juce::String at = juce::String (tk / 3840 + 1) + "." + juce::String ((tk % 3840) / 960 + 1) + "." + juce::String ((tk % 960) / 240 + 1) + " +" + juce::String (tk % 240).paddedLeft ('0', 3);
        const juce::String lines[] = { "AT " + at, "VALUE " + pointValueText (a.v), "CURVE " + juce::String (juce::roundToInt (a.c * 100)) + "% " + ag::segName (a.s) };
        float bx = xOf (a.t) + 14, by = yOf (a.v) - 28;
        if (bx + 214 > kEd.getRight() - 6) bx = xOf (a.t) - 228;
        by = juce::jlimit (kEd.getY() + 26, kEd.getBottom() - 70, by);
        const R box (bx, by, 214, 62);
        card (g, box, t.tip, t.accent, 8);
        for (int k = 0; k < 3; ++k) text (g, fonts.mono (12.0f), lines[k], R (box.getX() + 10, box.getY() + 6 + k * 17.0f, box.getWidth() - 16, 16), k == 0 ? t.text : t.soft);
    }
}

// the sound behind the curve: what went in (grey) and what came out (the lane's colour), slice by slice along the lane,
// as the last pass played it. Centred on the editor's middle; its height follows the loudest slice.
void AlligaterUI::drawScope (juce::Graphics& g, R plot, double v0, double vl)
{
    const auto& t = theme(); auto& e = proc.engine; constexpr int K = ag::Engine::kScopeBins;
    const double len = cur().len; if (len <= 0) return;
    float pk = 0; for (int k = 0; k < K; ++k) pk = std::max ({ pk, std::abs (e.scopeInLo[k].load()), std::abs (e.scopeInHi[k].load()) });
    const float want = pk > 1.0e-4f ? 1.0f / pk : scopeScale; scopeScale += (want > scopeScale ? 0.08f : 0.3f) * (want - scopeScale);
    const float cy = plot.getCentreY(), half = plot.getHeight() * 0.46f * scopeScale;
    auto layer = [&] (const std::atomic<float>* lo, const std::atomic<float>* hi, juce::Colour c)
    {
        juce::Path p; bool started = false; std::vector<juce::Point<float>> low;
        for (int k = 0; k < K; ++k)
        {
            const double tm = (k + 0.5) / K * len; if (tm < v0 - len / K || tm > v0 + vl + len / K) continue;
            float a = lo[k].load(), b = hi[k].load(); if (a > b) { a = b = 0; }
            const float x = xOf (tm), yt = cy - juce::jlimit (-1.2f, 1.2f, b) * half, yb = cy - juce::jlimit (-1.2f, 1.2f, a) * half;
            if (! started) { p.startNewSubPath (x, yt); started = true; } else p.lineTo (x, yt);
            low.push_back ({ x, std::max (yb, yt + 0.6f) });
        }
        if (! started) return;
        for (auto it = low.rbegin(); it != low.rend(); ++it) p.lineTo (*it);
        p.closeSubPath(); g.setColour (c); g.fillPath (p);
    };
    layer (e.scopeInLo, e.scopeInHi, t.muted.withAlpha (0.14f));
    layer (e.scopeOutLo, e.scopeOutHi, t.lane[lane()].withAlpha (0.45f));
}

// the spectrum behind the band splits: what goes in (grey, filled) and what comes out (a line, in each band's colour)
void AlligaterUI::drawSpectrum (juce::Graphics& g, R strip)
{
    const auto& t = theme(); auto& e = proc.engine; constexpr int N = ag::Engine::kSpecN; const double sr = proc.sampleRate() > 0 ? proc.sampleRate() : 48000;
    auto& a = specA; auto& b = specB; a.resize ((size_t) N); b.resize ((size_t) N); const int w = e.specW.load();      // (kept between paints: no allocation each time)
    for (int i = 0; i < N; ++i) { const double win = 0.5 - 0.5 * std::cos (2 * juce::MathConstants<double>::pi * i / N); const int j = (w + i) & (N - 1); a[(size_t) i] = win * e.specIn[j]; b[(size_t) i] = win * e.specOut[j]; }
    auto fft = [] (std::vector<std::complex<double>>& v) { const size_t n = v.size(); for (size_t i = 1, j = 0; i < n; ++i) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap (v[i], v[j]); }
        for (size_t len = 2; len <= n; len <<= 1) { const double ang = -2 * juce::MathConstants<double>::pi / (double) len; const std::complex<double> wl (std::cos (ang), std::sin (ang));
            for (size_t i = 0; i < n; i += len) { std::complex<double> ww (1); for (size_t j = 0; j < len / 2; ++j) { auto u = v[i + j], x = v[i + j + len / 2] * ww; v[i + j] = u + x; v[i + j + len / 2] = u - x; ww *= wl; } } } };
    fft (a); fft (b);
    const int cols = (int) strip.getWidth() / 3; if ((int) specInDb.size() != cols) { specInDb.assign ((size_t) cols, -120.0f); specOutDb.assign ((size_t) cols, -120.0f); }
    for (int c = 0; c < cols; ++c)
    {   const double f0 = 20 * std::pow (1000.0, (double) c / cols), f1 = 20 * std::pow (1000.0, (double) (c + 1) / cols);
        // the mean power over the column; a column narrower than a bin reads between the two nearest bins
        auto power = [&] (const std::vector<std::complex<double>>& v) {
            const double b0 = f0 * N / sr, b1 = f1 * N / sr;
            if (b1 - b0 < 1.0) { const double bc = 0.5 * (b0 + b1); const int k = std::clamp ((int) bc, 1, N / 2 - 1); const double fr = bc - k; return (1 - fr) * std::norm (v[(size_t) k]) + fr * std::norm (v[(size_t) (k + 1)]); }
            const int k0 = std::max (1, (int) std::ceil (b0)), k1 = std::min (N / 2, std::max (k0 + 1, (int) std::ceil (b1))); double e = 0; for (int k = k0; k < k1; ++k) e += std::norm (v[(size_t) k]); return e / (k1 - k0); };
        const double tilt = 3.0 * std::log2 (std::max (20.0, std::sqrt (f0 * f1)) / 1000.0);      // (3 dB an octave, so music reads about level)
        const float da = (float) (10 * std::log10 (power (a) / (N * N / 16.0) + 1e-12) + tilt), db = (float) (10 * std::log10 (power (b) / (N * N / 16.0) + 1e-12) + tilt);
        auto follow = [] (float& v, float target) { v = v < -110.0f ? target : v + (target > v ? 0.6f : 0.12f) * (target - v); };   // (rises fast, falls slowly; the first look lands at once)
        follow (specInDb[(size_t) c], da); follow (specOutDb[(size_t) c], db); }
    auto yOfDb = [&] (float d) { return strip.getBottom() - juce::jlimit (0.0f, 1.0f, (d + 66.0f) / 60.0f) * (strip.getHeight() - 4); };
    juce::Path in; in.startNewSubPath (strip.getX(), strip.getBottom());
    for (int c = 0; c < cols; ++c) in.lineTo (strip.getX() + (c + 0.5f) * strip.getWidth() / cols, yOfDb (specInDb[(size_t) c]));
    in.lineTo (strip.getRight(), strip.getBottom()); in.closeSubPath(); g.setColour (t.muted.withAlpha (0.18f)); g.fillPath (in);
    const float x1 = strip.getX() + (float) (std::log10 (proc.param ("lowX") / 20) / 3.0) * strip.getWidth(), x2 = strip.getX() + (float) (std::log10 (proc.param ("highX") / 20) / 3.0) * strip.getWidth();
    for (int bnd = 1; bnd < 4; ++bnd)
    {   juce::Path out; bool st = false;
        for (int c = 0; c < cols; ++c) { const float x = strip.getX() + (c + 0.5f) * strip.getWidth() / cols; const int bb = x < x1 ? 1 : (x < x2 ? 2 : 3); if (bb != bnd) continue;
            const float y = yOfDb (specOutDb[(size_t) c]); if (! st) { out.startNewSubPath (x, y); st = true; } else out.lineTo (x, y); }
        if (st) { g.setColour (t.band[bnd].withAlpha (0.9f)); g.strokePath (out, juce::PathStrokeType (1.4f)); } }
}

void AlligaterUI::drawOverview (juce::Graphics& g)
{
    const auto& t = theme(); const int l = lane();
    card (g, kEd, t.panel, t.line);
    // the split: the spectrum, with the two handles over it
    const R strip = ovStrip();
    auto xf = [&] (double f) { return strip.getX() + (float) (std::log10 (f / 20) / 3.0) * strip.getWidth(); };
    const float x1 = xf (proc.param ("lowX")), x2 = xf (proc.param ("highX"));
    g.setColour (t.band[1].withAlpha (0.07f)); g.fillRect (R (strip.getX(), strip.getY(), x1 - strip.getX(), strip.getHeight()));
    g.setColour (t.band[3].withAlpha (0.07f)); g.fillRect (R (x2, strip.getY(), strip.getRight() - x2, strip.getHeight()));
    g.setColour (t.fine); for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 }) g.drawVerticalLine ((int) xf (f), strip.getY(), strip.getBottom());
    drawSpectrum (g, strip);
    for (int k = 0; k < 2; ++k) { const float x = k ? x2 : x1; g.setColour (k ? t.band[3] : t.band[1]); g.fillRect (R (x - 1, strip.getY(), 2, strip.getHeight())); g.fillRoundedRectangle (R (x - 6, strip.getCentreY() - 10, 12, 20), 3); }
    text (g, fonts.mono (11.0f), "LOW", R (strip.getX() + 6, strip.getY() + 2, 60, 14), t.band[1]);
    text (g, fonts.mono (11.0f), "MID", R (x1 + 10, strip.getY() + 2, 60, 14), t.band[2]);
    text (g, fonts.mono (11.0f), "HIGH", R (x2 + 10, strip.getY() + 2, 60, 14), t.band[3]);
    text (g, fonts.mono (11.0f), valueText ("lowX"), R (x1 + 10, strip.getY() + 16, 80, 14), t.text);
    text (g, fonts.mono (11.0f), valueText ("highX"), R (x2 + 10, strip.getY() + 16, 80, 14), t.text);
    text (g, fonts.mono (10.0f), U ("IN \xc2\xb7 OUT"), R (strip.getRight() - 70, strip.getBottom() - 15, 64, 12), t.dim, juce::Justification::centredRight);
    // the three bands' curves for this lane
    for (int b = 1; b < 4; ++b)
    {
        const R row = ovRow (b);
        const bool can = ag::laneInBand (b, l), on = can && proc.param (AlligaterProcessor::onId (b, l)) > 0.5f;
        card (g, row, row.contains (mouse()) ? t.laneSel : t.laneBg, t.line, 8);
        const char* bn[] = { "", "LOW", "MID", "HIGH" };
        text (g, fonts.head (13.0f), bn[b], R (row.getX() + 12, row.getY() + 8, 60, 16), t.band[b]);
        text (g, fonts.mono (10.5f), can ? (on ? juce::String (ag::laneName (l)) + " ON" : juce::String (ag::laneName (l)) + " OFF") : juce::String ("WHOLE SOUND ONLY"), R (row.getX() + 12, row.getY() + 26, 110, 14), t.muted);
        if (! can) continue;
        const auto& s = proc.curve (ag::slotOf (pattern(), b, l));
        const R area (row.getX() + 124, row.getY() + 8, row.getWidth() - 134, row.getHeight() - 16);
        g.setColour (t.band[b].withAlpha (on ? 0.12f : 0.04f)); g.fillPath (curvePath (s, area, 0, s.len, true, poleOf (b, l)));
        g.setColour (t.band[b].withAlpha (on ? 1.0f : 0.35f)); g.strokePath (curvePath (s, area, 0, s.len, false, poleOf (b, l)), juce::PathStrokeType (1.6f));
        if (on) { const double p = proc.engine.lanePos[b][l].load(); g.setColour (t.text.withAlpha (0.6f)); g.drawVerticalLine ((int) (area.getX() + p / s.len * area.getWidth()), area.getY(), area.getBottom()); }
    }
}

void AlligaterUI::drawLanes (juce::Graphics& g)
{
    const auto& t = theme();
    for (int l = 0; l < ag::kLanes; ++l)
    {
        const R row = tileOf (l);
        const bool selL = l == lane(), can = ag::laneInBand (band(), l), on = can && proc.param (AlligaterProcessor::onId (band(), l)) > 0.5f;
        card (g, row, selL ? t.laneSel : t.laneBg, selL ? t.lane[l] : (row.contains (mouse()) ? t.edge2 : t.line), 8);
        text (g, fonts.head (12.5f), ag::laneName (l), R (row.getX() + 28, row.getY() + 6, 70, 16), can ? t.text : t.dim, juce::Justification::centredLeft, 0.1f);
        const R area (row.getX() + 10, row.getY() + 28, row.getWidth() - 20, row.getHeight() - 34);
        if (can)
        {
            const auto& s = proc.curve (ag::slotOf (pattern(), band(), l));
            g.setColour (t.lane[l].withAlpha (on ? 0.10f : 0.03f)); g.fillPath (curvePath (s, area, 0, s.len, true, poleOf (band(), l)));
            g.setColour (t.lane[l].withAlpha (on ? (selL ? 1.0f : 0.8f) : 0.3f)); g.strokePath (curvePath (s, area, 0, s.len, false, poleOf (band(), l)), juce::PathStrokeType (1.3f));
            if (on) { const double p = proc.engine.lanePos[band()][l].load(); g.setColour (t.text.withAlpha (0.6f)); g.drawVerticalLine ((int) (area.getX() + p / s.len * area.getWidth()), area.getY(), area.getBottom()); }
            // the average of the curve, as the tile's number
            double sum = 0; int h = -1; for (int k = 0; k < 128; ++k) sum += ag::valueAt (s, (k + 0.5) / 128.0 * s.len, h);
            text (g, fonts.mono (11.0f), juce::String (juce::roundToInt (sum / 128.0 * 100.0)) + "%", R (row.getRight() - 50, row.getY() + 6, 40, 16), on ? t.muted : t.dim, juce::Justification::centredRight);
        }
        else text (g, fonts.body (10.5f), "whole sound only", area, t.dim, juce::Justification::centredLeft);
    }
}

// the quick shapes under the editor: each one's curve, one click puts it in the lane
void AlligaterUI::drawPalette (juce::Graphics& g)
{
    const auto& t = theme(); const juce::Colour lc = t.lane[lane()];
    for (int k = 0; k < kShapes; ++k)
    {
        const R r = palOf (k); const bool over = r.contains (mouse());
        card (g, r, over ? t.laneSel : t.laneBg, over ? lc : t.line, 6);
        const auto s = shapeFor (k, 4.0, true);
        const R a = r.reduced (5, 5);
        g.setColour (lc.withAlpha (0.10f)); g.fillPath (curvePath (s, a, 0, s.len, true));
        g.setColour (lc.withAlpha (over ? 1.0f : 0.75f)); g.strokePath (curvePath (s, a, 0, s.len, false), juce::PathStrokeType (1.2f));
    }
}

void AlligaterUI::drawRight (juce::Graphics& g)
{
    const auto& t = theme();
    if (sel.empty())
    {
        card (g, kCard, t.panel, t.line);
        const juce::String b = band() == 0 ? "" : (band() == 1 ? U (" \xc2\xb7 LOW") : band() == 2 ? U (" \xc2\xb7 MID") : U (" \xc2\xb7 HIGH"));
        text (g, fonts.semi (11.0f), juce::String (ag::laneName (lane())) + " LANE" + b, R (kCard.getX() + 16, kCard.getY() + 12, 220, 14), t.lane[lane()] == t.text ? t.accent : t.lane[lane()], juce::Justification::centredLeft, 0.2f);
    }
    else drawInspector (g, kCard);
    card (g, kGuards, t.panel, t.line);
    text (g, fonts.semi (11.0f), "GUARDS", R (kGuards.getX() + 16, kGuards.getY() + 12, 200, 14), t.muted, juce::Justification::centredLeft, 0.2f);
    drawOutput (g, kOutR);
}

void AlligaterUI::drawInspector (juce::Graphics& g, R r)
{
    const auto& t = theme(); const auto& s = cur();
    card (g, r, t.panel, t.line);
    if (primary < 0 || primary >= (int) s.pts.size()) return;
    const auto& a = s.pts[(size_t) primary];
    text (g, fonts.semi (11.0f), sel.size() > 1 ? juce::String ((int) sel.size()) + " POINTS SELECTED" : juce::String ("SELECTED POINT"), R (r.getX() + 16, r.getY() + 12, 220, 14), t.accent, juce::Justification::centredLeft, 0.2f);
    const long long tk = std::llround (a.t * ag::kTicks);
    const juce::String f[] = { juce::String (tk / 3840 + 1), juce::String ((tk % 3840) / 960 + 1), juce::String ((tk % 960) / 240 + 1), "+" + juce::String (tk % 240).paddedLeft ('0', 3) };
    const char* fl[] = { "BAR", "BEAT", "16TH", "TICKS" };
    for (int k = 0; k < 4; ++k)
    {
        const R box (r.getX() + 16 + k * 59.0f, r.getY() + 46, 53, 28);
        text (g, fonts.semi (9.5f), fl[k], box.translated (0, -14).withHeight (12), t.muted, juce::Justification::centredLeft, 0.1f);
        card (g, box, t.ground, box.contains (mouse()) ? t.edge2 : t.edge, 6); text (g, fonts.mono (12.5f), f[k], box, t.text, juce::Justification::centred);
    }
    const juce::String f2[] = { pointValueText (a.v), juce::String (juce::roundToInt (a.c * 100)) + "%" };
    const char* fl2[] = { "VALUE", "CURVE AFTER IT" };
    for (int k = 0; k < 2; ++k)
    {
        const R box (r.getX() + 16 + k * 118.0f, r.getY() + 100, 112, 28);
        text (g, fonts.semi (9.5f), fl2[k], box.translated (0, -14).withHeight (12), t.muted, juce::Justification::centredLeft, 0.1f);
        card (g, box, t.ground, box.contains (mouse()) ? t.edge2 : t.edge, 6); text (g, fonts.mono (12.5f), f2[k], box, t.text, juce::Justification::centred);
    }
    text (g, fonts.semi (9.5f), "SEGMENT", R (r.getX() + 16, r.getY() + 138, 100, 12), t.muted, juce::Justification::centredLeft, 0.1f);
    float x = r.getX() + 16, y = r.getY() + 154;
    for (int k = 0; k < ag::kSegs; ++k)
    {
        const float w = juce::GlyphArrangement::getStringWidth (fonts.semi (10.5f), ag::segName (k)) + 18;
        if (x + w > r.getRight() - 12) { x = r.getX() + 16; y += 30; }
        const R chip (x, y, w, 24); const bool on = a.s == k;
        card (g, chip, on ? t.chipOn : juce::Colours::transparentBlack, on ? t.accent : (chip.contains (mouse()) ? t.edge2 : t.edge), 12);
        text (g, fonts.semi (10.5f), ag::segName (k), chip, on ? t.accent : t.soft, juce::Justification::centred, 0.06f);
        x += w + 6;
    }
}

void AlligaterUI::drawOutput (juce::Graphics& g, R r)
{
    const auto& t = theme();
    card (g, r, t.panel, t.line);
    text (g, fonts.semi (11.0f), "OUTPUT", R (r.getX() + 16, r.getY() + 12, 100, 14), t.muted, juce::Justification::centredLeft, 0.2f);
    const double beats = proc.engine.songBeats.load();
    text (g, fonts.semi (11.0f), "BAR " + juce::String (std::floor (beats / 4) + 1, 0) + "." + juce::String ((int) std::floor (std::fmod (std::max (0.0, beats), 4.0)) + 1), R (r.getRight() - 116, r.getY() + 12, 100, 14), t.accent, juce::Justification::centredRight, 0.2f);
    for (int c = 0; c < 2; ++c)
    {
        const float y = r.getY() + 38 + c * 20.0f; const float pk = c ? proc.engine.peakR.load() : proc.engine.peakL.load();
        text (g, fonts.semi (11.0f), c ? "R" : "L", R (r.getX() + 16, y - 4, 14, 16), t.muted);
        const R bar (r.getX() + 36, y, r.getWidth() - 52, 8); g.setColour (t.fine); g.fillRoundedRectangle (bar, 4);
        const float frac = juce::jlimit (0.0f, 1.0f, (20 * std::log10 (juce::jmax (1e-5f, pk)) + 60) / 60);
        g.setColour (t.accent); g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * frac), 4);
    }
    text (g, fonts.semi (10.5f), proc.sidechainOn() ? "SIDECHAIN IN" : "NO SIDECHAIN", R (r.getX() + 96, r.getY() + 96, 76, 26), proc.sidechainOn() ? t.accent : t.dim, juce::Justification::centred);
}

void AlligaterUI::drawDrawer (juce::Graphics& g)
{
    const auto& t = theme();
    const float cw = (kDrawer.getWidth() - 36) / 4;
    const juce::String titles2[] = { "VARIATION", "GHOST", "FOLLOW THE NOTES", U ("SIDECHAIN \xc2\xb7 MIDI \xc2\xb7 SPLITS") };
    const char* info[] = { "Every few bars, a fill or dropped steps in the last bar.", "What the gate cuts out plays as a soft echo under the gaps.",
                           "Gate steps move to the nearest note start, up to REACH.", "" };
    for (int c = 0; c < 4; ++c)
    {
        const R cr (kDrawer.getX() + c * (cw + 12), kDrawer.getY(), cw, kDrawer.getHeight());
        card (g, cr, t.panel, t.line);
        text (g, fonts.semi (11.0f), titles2[c], R (cr.getX() + 16, cr.getY() + 12, cw - 32, 14), t.accent, juce::Justification::centredLeft, 0.2f);
        if (info[c][0]) { g.setFont (fonts.body (12.0f)); g.setColour (t.muted); g.drawFittedText (info[c], R (cr.getX() + 16, cr.getY() + 32, cw - 32, 34).toNearestInt(), juce::Justification::topLeft, 2, 1.0f); }
    }
}

// ---------------------------------------------------------------------------------------------------------------- the mouse
juce::String AlligaterUI::getTooltip()
{
    const auto m = mouse();
    for (auto& it : its) if (it.r.contains (m)) return it.tip;
    if (kPal.contains (m) && ! overview()) for (int k = 0; k < kShapes; ++k) if (palOf (k).contains (m)) return juce::String (shapeName (k)) + ": click to put it in the lane.";
    if (kEd.contains (m)) return overview() ? "The spectrum going in (grey) and coming out (lines), with the splits: drag a handle to move one. Click a band to edit it." : "The selected lane's curve, over the sound going in (grey) and coming out (in colour). Right-click a point for its segment type.";
    return {};
}

int AlligaterUI::pointAt (juce::Point<float> p) const
{
    const auto& s = cur(); int best = -1; float bd = 9;
    for (int i = 0; i < (int) s.pts.size(); ++i) { const float d = p.getDistanceFrom ({ xOf (s.pts[(size_t) i].t), yOf (s.pts[(size_t) i].v) }); if (d < bd) { bd = d; best = i; } }
    return best;
}
int AlligaterUI::handleAt (juce::Point<float> p) const
{
    const auto& s = cur(); const int n = (int) s.pts.size();
    for (int i = 0; i < n; ++i)
    {
        const auto& a = s.pts[(size_t) i]; if (a.s == ag::Hold) continue;
        const double tb = i + 1 < n ? s.pts[(size_t) i + 1].t : s.len; const float xa = xOf (a.t), xb = xOf (tb); if (xb - xa <= 18) continue;
        const float vb = i + 1 < n ? s.pts[(size_t) i + 1].v : s.pts[0].v;
        const bool countType = a.s == ag::Step || a.s == ag::Sine || a.s == ag::Triangle || a.s == ag::Noise;
        if (! countType && std::abs (vb - a.v) <= 0.01f) continue;
        const float hv = countType ? juce::jmax (a.v, vb) : ag::segment (a, vb, 0.5, (uint32_t) i);
        const juce::Point<float> hp ((xa + xb) / 2, countType ? yOf (hv) - 8 : yOf (hv));
        if (p.getDistanceFrom (hp) < 8) return i;
    }
    return -1;
}

void AlligaterUI::mouseDown (const juce::MouseEvent& e)
{
    grabKeyboardFocus();
    layout();      // (the items as they are now, even before the next paint)
    const auto p = e.position;
    // the inspector's fields and segment chips
    if (! sel.empty() && kCard.contains (p))
    {
        for (int k = 0; k < 4; ++k) if (R (kCard.getX() + 16 + k * 59.0f, kCard.getY() + 46, 53, 28).contains (p)) { typePoint (k); return; }
        for (int k = 0; k < 2; ++k) if (R (kCard.getX() + 16 + k * 118.0f, kCard.getY() + 100, 112, 28).contains (p)) { typePoint (4 + k); return; }
        float x = kCard.getX() + 16, y = kCard.getY() + 154;
        for (int k = 0; k < ag::kSegs; ++k)
        {
            const float w = juce::GlyphArrangement::getStringWidth (fonts.semi (10.5f), ag::segName (k)) + 18;
            if (x + w > kCard.getRight() - 12) { x = kCard.getX() + 16; y += 30; }
            if (R (x, y, w, 24).contains (p)) { ag::Shape s = cur(); proc.undo.beginNewTransaction ("Segment"); for (int i : sel) if (i < (int) s.pts.size()) s.pts[(size_t) i].s = k; proc.setCurve (slot(), s); return; }
            x += w + 6;
        }
        return;
    }
    for (auto& it : its)
        if (it.r.contains (p))
        {
            if (e.mods.isPopupMenu()) { if (it.right) it.right(); return; }
            if ((e.mods.isCommandDown() || e.mods.isCtrlDown()) && it.dragId.isNotEmpty()) { proc.setParam (it.dragId, proc.defaultValue (it.dragId)); return; }
            if (it.dragId.isNotEmpty() && ! it.click) { drag = Param; dragId = it.dragId; if (auto* prm = proc.apvts.getParameter (dragId)) { dragStart = prm->getValue(); prm->beginChangeGesture(); } down = p; return; }
            if (it.click) it.click();
            return;
        }
    if (kPal.contains (p) && ! overview()) { for (int k = 0; k < kShapes; ++k) if (palOf (k).contains (p)) { applyShape (k); return; } return; }
    if (kEd.contains (p)) { if (overview()) { const R st = ovStrip(); const float x1 = st.getX() + (float) (std::log10 (proc.param ("lowX") / 20) / 3.0) * st.getWidth(), x2 = st.getX() + (float) (std::log10 (proc.param ("highX") / 20) / 3.0) * st.getWidth();
                                                if (p.y < st.getBottom() + 4) { drag = Xover; dragId = std::abs (p.x - x1) < std::abs (p.x - x2) ? "lowX" : "highX"; if (auto* prm = proc.apvts.getParameter (dragId)) prm->beginChangeGesture(); return; }
                                                for (int b = 1; b < 4; ++b) if (ovRow (b).contains (p)) { selectBand (b); setOverview (false); return; }
                                                return; }
                            editorDown (e); }
}
void AlligaterUI::mouseDrag (const juce::MouseEvent& e)
{
    if (drag == Param)
    {
        if (auto* prm = proc.apvts.getParameter (dragId))
        {
            const float sens = e.mods.isAltDown() ? 0.0005f : 0.005f;
            prm->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, dragStart + (down.y - e.position.y) * sens));
        }
        return;
    }
    if (drag == Xover)
    {
        const double f = 20 * std::pow (10.0, juce::jlimit (0.0, 1.0, (double) (e.position.x - ovStrip().getX()) / ovStrip().getWidth()) * 3.0);
        if (auto* prm = proc.apvts.getParameter (dragId)) prm->setValueNotifyingHost (prm->convertTo0to1 ((float) f));
        return;
    }
    if (drag != None) editorDrag (e);
}
void AlligaterUI::mouseUp (const juce::MouseEvent& e)
{
    if (drag == Param || drag == Xover) { if (auto* prm = proc.apvts.getParameter (dragId)) prm->endChangeGesture(); drag = None; return; }
    if (drag != None) editorUp (e);
    drag = None;
}
void AlligaterUI::mouseDoubleClick (const juce::MouseEvent& e)
{
    layout();
    const auto p = e.position;
    for (auto& it : its) if (it.r.contains (p) && it.dragId.isNotEmpty()) { typeParam (it); return; }
    if (kEd.contains (p) && ! overview())
    {
        const int i = pointAt (p);
        if (i >= 0) { if (i > 0) { selectPoints ({ i }); deleteSelected(); } return; }      // a double-clicked point goes (the first one stays: it holds the start)
        if (zoomOn) zoomOn = false; else zoomTo (juce::jmax (0.0, std::floor (tOf (p.x))), 1.0);
        clampView();
    }
}
void AlligaterUI::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (! kEd.contains (e.position) || overview()) return;
    const double len = cur().len;
    if (e.mods.isShiftDown()) { if (zoomOn) { zs -= (w.deltaY + w.deltaX) * zl * 0.5; clampView(); } return; }
    const double at = tOf (e.position.x), f = std::exp (-w.deltaY * 1.2);
    double nl = juce::jlimit (1.0 / 16, len, viewLen() * f);
    const double frac = (at - viewStart()) / viewLen();
    zoomOn = true; zl = nl; zs = at - frac * nl; clampView();
}

// ---- the editor itself
void AlligaterUI::editorDown (const juce::MouseEvent& e)
{
    const auto p = e.position; down = p; orig = cur(); work = orig;
    proc.undo.beginNewTransaction ("Edit");
    if (e.mods.isPopupMenu())
    {
        const int i = pointAt (p);
        if (i >= 0) { if (std::find (sel.begin(), sel.end(), i) == sel.end()) selectPoints ({ i }); pointMenu (i); } else laneMenu();
        return;
    }
    const int tl = tool();
    if (tl == 0)
    {
        const int h = pointAt (p);
        if (h >= 0)
        {
            if (e.mods.isShiftDown()) { auto it = std::find (sel.begin(), sel.end(), h); if (it == sel.end()) sel.push_back (h); else { sel.erase (it); primary = sel.empty() ? -1 : sel.back(); return; } }
            else if (std::find (sel.begin(), sel.end(), h) == sel.end()) sel = { h };
            primary = h; downT = orig.pts[(size_t) h].t; downV = orig.pts[(size_t) h].v; drag = Points; return;
        }
        const int hs = handleAt (p);
        if (hs >= 0)
        {
            handleSeg = hs; handleC0 = orig.pts[(size_t) hs].c; const int n = (int) orig.pts.size();
            handleRising = (hs + 1 < n ? orig.pts[(size_t) hs + 1].v : orig.pts[0].v) >= orig.pts[(size_t) hs].v; drag = Handle; return;
        }
        drag = Pending; return;
    }
    if (tl == 1 || tl == 2) { drag = Paint; editorDrag (e); return; }
    if (tl == 3) { drag = Line; return; }
    if (tl == 5) { drag = Erase; editorDrag (e); return; }
}
void AlligaterUI::editorDrag (const juce::MouseEvent& e)
{
    const auto p = e.position; const bool fine = e.mods.isAltDown(), free = e.mods.isShiftDown() || fine;      // (fine moves leave the grid: to the tick)
    if (drag == Pending && p.getDistanceFrom (down) > 4) { drag = Box; if (! e.mods.isShiftDown()) sel.clear(); primary = -1; }
    if (drag == Points && primary >= 0)
    {
        work = orig; const int n = (int) work.pts.size();
        double dt = snapT (downT + (tOf (p.x) - tOf (down.x)) * (fine ? 0.1 : 1.0), free) - downT;
        float dv = (vOf (p.y) - vOf (down.y)) * (fine ? 0.1f : 1.0f);
        std::vector<int> s = sel; std::sort (s.begin(), s.end());
        auto isSel = [&] (int i) { return std::binary_search (s.begin(), s.end(), i); };
        double lo = -1e9, hi = 1e9;
        for (int i : s)
        {
            if (i == 0) { lo = hi = 0; continue; }
            int pv = i - 1; while (pv >= 0 && isSel (pv)) --pv;
            int nx = i + 1; while (nx < n && isSel (nx)) ++nx;
            lo = juce::jmax (lo, (pv >= 0 ? orig.pts[(size_t) pv].t : 0.0) - orig.pts[(size_t) i].t);
            hi = juce::jmin (hi, (nx < n ? orig.pts[(size_t) nx].t : orig.len - 1.0 / ag::kTicks) - orig.pts[(size_t) i].t);
            dv = juce::jlimit (-orig.pts[(size_t) i].v, 1.0f - orig.pts[(size_t) i].v, dv);
        }
        if (std::find (s.begin(), s.end(), 0) != s.end()) for (int i : s) dv = juce::jlimit (-orig.pts[(size_t) i].v, 1.0f - orig.pts[(size_t) i].v, dv);
        dt = juce::jlimit (lo, juce::jmax (lo, hi), dt);
        for (int i : s) { work.pts[(size_t) i].t += dt; work.pts[(size_t) i].v += dv; }
        proc.liveCurve (slot(), work);
        return;
    }
    if (drag == Handle && handleSeg >= 0)
    {
        work = orig; auto& a = work.pts[(size_t) handleSeg];
        const float dy = (p.y - down.y) * (fine ? 0.1f : 1.0f);
        const bool countType = a.s == ag::Step || a.s == ag::Sine || a.s == ag::Triangle || a.s == ag::Noise;
        a.c = juce::jlimit (-1.0f, 1.0f, handleC0 + (countType ? -dy / 120.0f : (handleRising ? dy : -dy) / 120.0f));
        proc.liveCurve (slot(), work);
        return;
    }
    if (drag == Paint)
    {
        const double st = (bool) proc.pref ("snap", true) && ! free ? gridStep() : juce::jmax (1.0 / ag::kTicks, viewLen() / 200);
        const double t0 = juce::jlimit (0.0, work.len - st * 0.5, std::floor (tOf (p.x) / st) * st), t1 = juce::jmin (work.len, t0 + st);
        const float v = vOf (p.y);
        auto& pts = work.pts;
        pts.erase (std::remove_if (pts.begin(), pts.end(), [&] (const ag::Point& q) { return q.t >= t0 - 1e-9 && q.t < t1 - 1e-9; }), pts.end());
        pts.push_back ({ t0, v, 0, tool() == 2 ? (int) ag::Hold : (int) ag::Curve });
        ag::tidy (work); proc.liveCurve (slot(), work);
        return;
    }
    if (drag == Erase)
    {
        const double a = juce::jmin (tOf (down.x), tOf (p.x)), b = juce::jmax (tOf (down.x), tOf (p.x));
        work = orig; auto& pts = work.pts;
        pts.erase (std::remove_if (pts.begin() + 1, pts.end(), [&] (const ag::Point& q) { return q.t >= a - 1e-6 && q.t <= b + 1e-6; }), pts.end());
        proc.liveCurve (slot(), work);
        return;
    }
}
void AlligaterUI::editorUp (const juce::MouseEvent& e)
{
    const auto p = e.position;
    if (drag == Pending)        // a click on empty space: a new point
    {
        ag::Shape s = cur();
        const double t = juce::jlimit (0.0, s.len - 1.0 / ag::kTicks, snapT (tOf (p.x), e.mods.isShiftDown()));
        ag::Point np; np.t = t; np.v = vOf (p.y);
        int before = 0; for (int i = 0; i < (int) s.pts.size(); ++i) if (s.pts[(size_t) i].t <= t) before = i;
        np.s = s.pts[(size_t) before].s; np.c = s.pts[(size_t) before].c;
        s.pts.push_back (np); ag::tidy (s); proc.setCurve (slot(), s);
        const auto& c = cur(); int found = -1;
        for (int i = 0; i < (int) c.pts.size(); ++i) if (std::abs (c.pts[(size_t) i].t - t) < 1e-9 && std::abs (c.pts[(size_t) i].v - np.v) < 1e-4) found = i;
        selectPoints (found >= 0 ? std::vector<int> { found } : std::vector<int> {});
        return;
    }
    if (drag == Box)
    {
        const R b = R (down, p); const auto& s = cur();
        for (int i = 0; i < (int) s.pts.size(); ++i) if (b.contains (xOf (s.pts[(size_t) i].t), yOf (s.pts[(size_t) i].v)) && std::find (sel.begin(), sel.end(), i) == sel.end()) sel.push_back (i);
        primary = sel.empty() ? -1 : sel.back();
        return;
    }
    if (drag == Line)
    {
        ag::Shape s = cur(); double a = snapT (tOf (down.x), e.mods.isShiftDown()), b = snapT (tOf (p.x), e.mods.isShiftDown());
        float va = vOf (down.y), vb = vOf (p.y); if (b < a) { std::swap (a, b); std::swap (va, vb); }
        a = juce::jlimit (0.0, s.len, a); b = juce::jlimit (0.0, s.len - 1.0 / ag::kTicks, b);
        if (b > a)
        {
            s.pts.erase (std::remove_if (s.pts.begin(), s.pts.end(), [&] (const ag::Point& q) { return q.t >= a - 1e-9 && q.t <= b + 1e-9; }), s.pts.end());
            s.pts.push_back ({ a, va, 0, ag::Curve }); s.pts.push_back ({ b, vb, 0, ag::Curve });
            ag::tidy (s); proc.setCurve (slot(), s);
        }
        return;
    }
    if (drag == Points || drag == Handle || drag == Paint || drag == Erase) commit();
    handleSeg = -1;
}
void AlligaterUI::commit() { proc.setCurve (slot(), cur()); }

void AlligaterUI::deleteSelected()
{
    if (sel.empty()) return;
    ag::Shape s = cur(); std::vector<int> d = sel; std::sort (d.rbegin(), d.rend());
    proc.undo.beginNewTransaction ("Delete");
    for (int i : d) if (i > 0 && i < (int) s.pts.size()) s.pts.erase (s.pts.begin() + i);
    proc.setCurve (slot(), s); sel.clear(); primary = -1;
}
void AlligaterUI::nudge (double dt, float dv)
{
    if (sel.empty()) return;
    ag::Shape s = cur(); const int n = (int) s.pts.size();
    proc.undo.beginNewTransaction ("Nudge");
    for (int i : sel)
    {
        if (i >= n || (i <= 0 && std::abs (dt) > 1e-12)) continue;
        const double lo = i > 0 ? s.pts[(size_t) i - 1].t : 0, hi = i + 1 < n ? s.pts[(size_t) i + 1].t : s.len - 1.0 / ag::kTicks;
        s.pts[(size_t) i].t = juce::jlimit (lo, hi, s.pts[(size_t) i].t + dt); s.pts[(size_t) i].v = juce::jlimit (0.0f, 1.0f, s.pts[(size_t) i].v + dv);
    }
    proc.setCurve (slot(), s);
}
bool AlligaterUI::keyPressed (const juce::KeyPress& k)
{
    const bool cmd = k.getModifiers().isCommandDown() || k.getModifiers().isCtrlDown(), sh = k.getModifiers().isShiftDown();
    if (cmd && k.getKeyCode() == 'Z') { if (sh) proc.undo.redo(); else proc.undo.undo(); return true; }
    if (cmd && k.getKeyCode() == 'A') { std::vector<int> a; for (int i = 0; i < (int) cur().pts.size(); ++i) a.push_back (i); selectPoints (a); return true; }
    if (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) { deleteSelected(); return true; }
    if (k == juce::KeyPress::escapeKey) { sel.clear(); primary = -1; return true; }
    if (k.getKeyCode() == 'Z' && ! cmd) { zoomOn = ! zoomOn; if (zoomOn) { zl = 1; zs = primary >= 0 && primary < (int) cur().pts.size() ? std::floor (cur().pts[(size_t) primary].t) : 0; } clampView(); return true; }
    const double tick = 1.0 / ag::kTicks;
    if (k.getKeyCode() == juce::KeyPress::leftKey) { nudge (sh ? -gridStep() : -tick, 0); return true; }
    if (k.getKeyCode() == juce::KeyPress::rightKey) { nudge (sh ? gridStep() : tick, 0); return true; }
    if (k.getKeyCode() == juce::KeyPress::upKey) { nudge (0, sh ? 0.1f : 0.01f); return true; }
    if (k.getKeyCode() == juce::KeyPress::downKey) { nudge (0, sh ? -0.1f : -0.01f); return true; }
    return false;
}

// ---------------------------------------------------------------------------------------------------------------- menus and typing
void AlligaterUI::pointMenu (int idx)
{
    juce::PopupMenu m; juce::PopupMenu seg;
    for (int k = 0; k < ag::kSegs; ++k) seg.addItem (100 + k, ag::segName (k), true, idx < (int) cur().pts.size() && cur().pts[(size_t) idx].s == k);
    m.addItem (3, "Type its value...", sel.size() <= 1);
    m.addSubMenu ("Segment after it", seg);
    m.addItem (2, "Straighten (curve 0%)");
    m.addItem (1, sel.size() > 1 ? "Delete the selected points" : "Delete", idx > 0 || sel.size() > 1);
    juce::Component::SafePointer<AlligaterUI> me (this);
    m.showMenuAsync (juce::PopupMenu::Options(), [me, idx] (int r)
    {
        if (me == nullptr || r == 0) return;
        if (r == 1) { me->deleteSelected(); return; }
        if (r == 3) { me->typePointValue (idx); return; }
        ag::Shape s = me->cur(); me->proc.undo.beginNewTransaction ("Segment");
        for (int i : me->sel) if (i < (int) s.pts.size()) { if (r == 2) s.pts[(size_t) i].c = 0; else s.pts[(size_t) i].s = r - 100; }
        me->proc.setCurve (me->slot(), s);
    });
}
void AlligaterUI::laneMenu()
{
    juce::PopupMenu m;
    m.addItem (1, "Copy this lane"); m.addItem (2, "Paste", juce::SystemClipboard::getTextFromClipboard().contains ("|"));
    m.addItem (3, "Clear (back to neutral)"); m.addItem (4, "Flip upside down"); m.addItem (5, "Reverse");
    juce::Component::SafePointer<AlligaterUI> me (this);
    m.showMenuAsync (juce::PopupMenu::Options(), [me] (int r)
    {
        if (me == nullptr || r == 0) return;
        auto& p = me->proc; ag::Shape s = me->cur(); p.undo.beginNewTransaction ("Lane");
        if (r == 1) { juce::SystemClipboard::copyTextToClipboard ("ALLIGATER " + juce::String (ag::toText (s))); return; }
        if (r == 2) { ag::Shape c; if (ag::fromText (juce::SystemClipboard::getTextFromClipboard().fromFirstOccurrenceOf ("ALLIGATER ", false, false).toStdString(), c)) p.setCurve (me->slot(), c); }
        if (r == 3) p.setCurve (me->slot(), ag::laneStart (me->lane()));
        if (r == 4) { for (auto& q : s.pts) q.v = 1 - q.v; p.setCurve (me->slot(), s); }
        if (r == 5)
        {
            ag::Shape o = s; o.pts.clear(); const int n = (int) s.pts.size();
            for (int i = 0; i < n; ++i) { const double tb = i + 1 < n ? s.pts[(size_t) i + 1].t : s.len; ag::Point q = s.pts[(size_t) i]; q.t = std::fmod (s.len - tb + s.len, s.len); q.v = i + 1 < n ? s.pts[(size_t) i + 1].v : s.pts[0].v; q.c = -q.c; o.pts.push_back (q); }
            ag::tidy (o); p.setCurve (me->slot(), o);
        }
        me->sel.clear();
    });
}
const char* AlligaterUI::shapeName (int k)
{
    static const char* names[] = { "Gate 1/16", "Gate 1/8", "Trance gate", "Off-beats", "Pump 1/4", "Pump 1/8", "Sine 1/4", "Sine 1 bar", "Triangle 1/4", "Saw up 1/4", "Saw down 1/4", "Square 1/8", "Random steps (grid)", "Flat top", "Flat middle", "Flat bottom" };
    return names[juce::jlimit (0, kShapes - 1, k)];
}
ag::Shape AlligaterUI::shapeFor (int k, double len, bool preview) const
{
    switch (k)
    {
        case 0: return ag::gates ({ 2 }, 0.25, 0.7, 0, len);
        case 1: return ag::gates ({ 2 }, 0.5, 0.6, 0.3f, len);
        case 2: return ag::gates ({ 2,0,1,1, 0,1,0,1, 2,0,1,1, 0,1,1,0 }, 0.25, 0.82, 0.5f, len);
        case 3: return ag::gates ({ 0, 2 }, 0.5, 0.5, 0.5f, len);
        case 4: return ag::pump (1, 0.55, 0.45f, len);
        case 5: return ag::pump (0.5, 0.55, 0.45f, len);
        case 6: return ag::wave (0, 1, 0, 1, len);
        case 7: return ag::wave (0, 4, 0, 1, len);
        case 8: return ag::wave (1, 1, 0, 1, len);
        case 9: return ag::wave (2, 1, 0, 1, len);
        case 10: return ag::wave (3, 1, 0, 1, len);
        case 11: return ag::wave (4, 0.5, 0, 1, len);
        case 12: return ag::randomSteps (preview ? 0.25 : gridStep(), 0, 1, preview ? 7u : (uint32_t) juce::Time::getMillisecondCounter(), len);
        case 13: return ag::flat (1, len);
        case 14: return ag::flat (0.5f, len);
        default: return ag::flat (0, len);
    }
}
void AlligaterUI::shapesMenu()
{
    juce::PopupMenu m;
    for (int i = 0; i < kShapes; ++i) m.addItem (1 + i, shapeName (i));
    juce::Component::SafePointer<AlligaterUI> me (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (juce::Rectangle<int> (292, 138, 70, 30))), [me] (int r) { if (me != nullptr && r > 0) me->applyShape (r - 1); });
}
void AlligaterUI::applyShape (int k)
{
    const ag::Shape s = shapeFor (k, cur().len, false);
    proc.undo.beginNewTransaction ("Shape"); proc.setCurve (slot(), s); sel.clear();
}
void AlligaterUI::gridMenu()
{
    juce::PopupMenu m; const char* notes[] = { "1/1", "1/2", "1/4", "1/8", "1/16", "1/32", "1/64", "1/128" };
    m.addSectionHeader ("STEP");
    for (int i = 0; i < 8; ++i) m.addItem (1 + i, notes[i], true, (int) proc.pref ("grid", 4) == i && (int) proc.pref ("feel", 0) < 3);
    m.addSectionHeader ("FEEL");
    const char* feels[] = { "Straight", "Triplet", "Dotted", "5 per beat" };
    for (int i = 0; i < 4; ++i) m.addItem (20 + i, feels[i], true, (int) proc.pref ("feel", 0) == i);
    juce::PopupMenu custom; for (int n = 2; n <= 16; ++n) custom.addItem (40 + n, juce::String (n) + " per beat", true, (int) proc.pref ("feel", 0) == 4 && (int) proc.pref ("customN", 7) == n);
    m.addSubMenu ("Your own", custom);
    juce::Component::SafePointer<AlligaterUI> me (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (juce::Rectangle<int> (540, 138, 102, 30))), [me] (int r)
    {
        if (me == nullptr || r == 0) return;
        if (r >= 1 && r <= 8) { me->proc.setPref ("grid", r - 1); if ((int) me->proc.pref ("feel", 0) >= 3) me->proc.setPref ("feel", 0); }
        else if (r >= 20 && r < 24) me->proc.setPref ("feel", r - 20);
        else if (r >= 42) { me->proc.setPref ("feel", 4); me->proc.setPref ("customN", r - 40); }
    });
}
void AlligaterUI::lengthMenu()
{
    juce::PopupMenu m; const double beats[] = { 1, 2, 4, 8, 16, 32, 64, 128, 256 };
    const char* names[] = { "1 beat", "2 beats", "1 bar", "2 bars", "4 bars", "8 bars", "16 bars", "32 bars", "64 bars" };
    for (int i = 0; i < 9; ++i) m.addItem (1 + i, names[i], true, std::abs (cur().len - beats[i]) < 1e-9);
    juce::Component::SafePointer<AlligaterUI> me (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (juce::Rectangle<int> (808, 138, 80, 30))), [me, beats] (int r) { if (me != nullptr && r > 0) me->setLength (beats[r - 1]); });
}
void AlligaterUI::setLength (double beats)
{
    ag::Shape s = cur(); const double old = s.len;
    if (beats > old)      // longer: the pattern repeats to fill it
    {
        const auto base = s.pts;
        for (double off = old; off < beats - 1e-9; off += old) for (auto q : base) { q.t += off; if (q.t < beats) s.pts.push_back (q); }
    }
    s.len = beats; ag::tidy (s);
    proc.undo.beginNewTransaction ("Length"); proc.setCurve (slot(), s); sel.clear(); zoomOn = false;
}
void AlligaterUI::typeIn (R box, juce::String now, std::function<void (juce::String)> done)
{
    auto* ed = new juce::TextEditor(); addAndMakeVisible (ed);
    ed->setBounds (box.toNearestInt()); ed->setFont (fonts.mono (14.0f)); ed->setJustification (juce::Justification::centred);
    ed->setText (now, false); ed->selectAll();
    auto fin = std::make_shared<bool> (false);
    juce::Component::SafePointer<juce::TextEditor> safe (ed);
    auto finish = [safe, fin, done] (bool take)
    {
        if (*fin || safe == nullptr) return;
        *fin = true; const auto t = safe->getText();
        juce::MessageManager::callAsync ([safe] { delete safe.getComponent(); });
        if (take) done (t);
    };
    ed->onReturnKey = [finish] { finish (true); }; ed->onEscapeKey = [finish] { finish (false); }; ed->onFocusLost = [finish] { finish (true); };
    ed->grabKeyboardFocus();
}
void AlligaterUI::typeParam (const Item& it)
{
    const juce::String id = it.dragId;
    const R box = it.kind == kKnob ? R (it.r.getX() + 4, it.r.getY() + 52, it.r.getWidth() - 8, 24) : it.r.reduced (2);
    juce::Component::SafePointer<AlligaterUI> me (this);
    typeIn (box, juce::String (proc.param (id), 2), [me, id] (juce::String s)
    {
        if (me == nullptr) return;
        const auto t = s.replaceCharacter (',', '.').retainCharacters ("-0123456789."); if (t.isEmpty()) return;
        float v = t.getFloatValue(); if (s.containsIgnoreCase ("k")) v *= 1000.0f;
        const auto r = me->proc.apvts.getParameterRange (id); me->proc.setParam (id, juce::jlimit (r.start, r.end, v));
    });
}
void AlligaterUI::typePoint (int field)
{
    if (primary < 0 || primary >= (int) cur().pts.size()) return;
    const auto& a = cur().pts[(size_t) primary];
    const long long tk = std::llround (a.t * ag::kTicks);
    const juce::String now[] = { juce::String (tk / 3840 + 1), juce::String ((tk % 3840) / 960 + 1), juce::String ((tk % 960) / 240 + 1), juce::String (tk % 240),
                                 lane() == ag::Gate || lane() == ag::Duck || lane() == ag::Filter ? pointValueText (a.v).retainCharacters ("-0123456789.k") : juce::String (juce::roundToInt (a.v * 100)), juce::String (juce::roundToInt (a.c * 100)) };
    const R box = field < 4 ? R (kCard.getX() + 16 + field * 59.0f, kCard.getY() + 46, 53, 28) : R (kCard.getX() + 16 + (field - 4) * 118.0f, kCard.getY() + 100, 112, 28);
    juce::Component::SafePointer<AlligaterUI> me (this); const int idx = primary;
    typeIn (box, now[field], [me, field, idx, tk] (juce::String s)
    {
        if (me == nullptr) return;
        ag::Shape sh = me->cur(); if (idx >= (int) sh.pts.size()) return;
        auto& p = sh.pts[(size_t) idx];
        const auto txt = s.replaceCharacter (',', '.').replace (juce::String::fromUTF8 ("\xe2\x88\x92"), "-").retainCharacters ("-0123456789.");
        if (txt.isEmpty()) return;
        const double x = txt.getDoubleValue();
        if (field < 4)
        {
            long long bar = tk / 3840, beat = (tk % 3840) / 960, six = (tk % 960) / 240, tick = tk % 240;
            if (field == 0) bar = (long long) x - 1; else if (field == 1) beat = (long long) x - 1; else if (field == 2) six = (long long) x - 1; else tick = (long long) x;
            if (idx > 0) p.t = juce::jmax (0.0, (double) (bar * 3840 + beat * 960 + six * 240 + tick) / ag::kTicks);
        }
        else if (field == 4)
        {
            const int l = me->lane();
            if (l == ag::Gate) { const double depth = juce::jmax (0.01, me->proc.param ("gateDepth") * 0.01), g = std::pow (10.0, -std::abs (x) / 20); p.v = (float) juce::jlimit (0.0, 1.0, 1 - (1 - g) / depth); }
            else if (l == ag::Duck) { const double d = me->proc.param ("duckDepth"); p.v = (float) juce::jlimit (0.0, 1.0, 1 - (-std::abs (x)) / juce::jmin (-0.01, d)); }
            else if (l == ag::Filter) { const double lo = me->proc.param ("filterLo"), hi = std::abs (me->proc.param ("filterHi") - lo) < 1 ? lo * 1.01 : (double) me->proc.param ("filterHi"); const double f = s.containsIgnoreCase ("k") ? x * 1000 : x; p.v = (float) juce::jlimit (0.0, 1.0, std::log (juce::jmax (1.0, f) / lo) / std::log (hi / lo)); }
            else p.v = (float) juce::jlimit (0.0, 1.0, x / 100);
        }
        else p.c = (float) juce::jlimit (-1.0, 1.0, x / 100);
        me->proc.undo.beginNewTransaction ("Type"); me->proc.setCurve (me->slot(), sh);
    });
}
void AlligaterUI::presetMenu()
{
    juce::PopupMenu m; juce::String section; const auto& list = ag::presets();
    for (int i = 0; i < (int) list.size(); ++i)
    {
        if (section != list[(size_t) i].group) { section = list[(size_t) i].group; m.addSectionHeader (section); }
        m.addItem (1 + i, list[(size_t) i].name, true, proc.userPresetName().isEmpty() && proc.presetIndex() == i);
    }
    const auto users = proc.userPresets();
    m.addSectionHeader ("YOUR PRESETS");
    juce::PopupMenu del;
    for (int i = 0; i < users.size(); ++i) { m.addItem (1000 + i, users[i], true, proc.userPresetName() == users[i]); del.addItem (2000 + i, users[i]); }
    m.addItem (3000, U ("Save as\xe2\x80\xa6"));
    if (users.size() > 0) m.addSubMenu ("Delete", del);
    juce::Component::SafePointer<AlligaterUI> me (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (juce::Rectangle<int> (680, 32, 260, 40))), [me, users] (int r)
    {
        if (me == nullptr || r == 0) return;
        auto& p = me->proc; me->sel.clear();
        if (r >= 1 && r <= 999) p.applyPreset (r - 1);
        else if (r >= 1000 && r < 2000) p.loadUser (users[r - 1000]);
        else if (r >= 2000 && r < 3000) p.deleteUser (users[r - 2000]);
        else if (r == 3000)
        {
            auto* w = new juce::AlertWindow ("SAVE PRESET", "A name for your preset:", juce::MessageBoxIconType::NoIcon, me.getComponent());
            w->addTextEditor ("name", p.userPresetName()); w->addButton ("SAVE", 1, juce::KeyPress (juce::KeyPress::returnKey)); w->addButton ("CANCEL", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            w->enterModalState (true, juce::ModalCallbackFunction::create ([me, w] (int res) { if (res == 1 && me != nullptr) me->proc.saveUser (w->getTextEditorContents ("name")); }), true);
        }
    });
}
void AlligaterUI::patternMenu (int pt)
{
    juce::PopupMenu m; juce::PopupMenu copyTo;
    for (int q = 0; q < 4; ++q) if (q != pt) copyTo.addItem (10 + q, juce::String::charToString ((juce::juce_wchar) ('A' + q)));
    m.addSubMenu ("Copy to", copyTo); m.addItem (1, "Clear this pattern");
    juce::Component::SafePointer<AlligaterUI> me (this);
    m.showMenuAsync (juce::PopupMenu::Options(), [me, pt] (int r)
    {
        if (me == nullptr || r == 0) return;
        me->proc.undo.beginNewTransaction ("Pattern");
        if (r == 1) me->proc.clearPattern (pt); else me->proc.copyPattern (pt, r - 10);
    });
}
} // namespace agui
