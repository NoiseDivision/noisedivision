#include "PluginEditor.h"
#include "BinaryData.h"
#include <complex>

namespace wui
{
constexpr int kW = 1200, kHClosed = 780, kHOpen = 966;
const R kTabs { 28, 96, 820, 44 }, kChips { 28, 152, 820, 32 }, kView { 28, 196, 820, 300 }, kKnobs { 28, 508, 820, 174 };
const R kGuards { 868, 96, 304, 262 }, kRateCard { 868, 370, 304, 72 }, kOut { 868, 454, 304, 252 }, kMore { 28, 722, 1144, 34 }, kDrawer { 28, 772, 1144, 170 };
static const char* kTypeNames[] = { "CHORUS", "HYPER / DIM", "FLANGER", "PHASER", "TREM / PAN" };

static juce::String U (const char* s) { return juce::String::fromUTF8 (s); }
static juce::String base (const juce::String& id) { return id.startsWith ("b_") ? id.substring (2) : id; }

Fonts::Fonts()
{
    bold = juce::Typeface::createSystemTypefaceFor (BinaryData::SpaceGroteskBold_ttf, BinaryData::SpaceGroteskBold_ttfSize);
    regular = juce::Typeface::createSystemTypefaceFor (BinaryData::InterRegular_ttf, BinaryData::InterRegular_ttfSize);
    semibold = juce::Typeface::createSystemTypefaceFor (BinaryData::InterSemiBold_ttf, BinaryData::InterSemiBold_ttfSize);
    monoFace = juce::Typeface::createSystemTypefaceFor (BinaryData::JetBrainsMonoMedium_ttf, BinaryData::JetBrainsMonoMedium_ttfSize);
}

LookAndFeel::LookAndFeel (const Fonts& f) : fonts (f)
{
    setColour (juce::PopupMenu::backgroundColourId, kPanel2); setColour (juce::PopupMenu::textColourId, kText);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, kChip); setColour (juce::PopupMenu::highlightedTextColourId, kMint);
    setColour (juce::PopupMenu::headerTextColourId, kMuted);
    setColour (juce::TextEditor::backgroundColourId, kGround); setColour (juce::TextEditor::textColourId, kText);
    setColour (juce::TextEditor::outlineColourId, kMint); setColour (juce::TextEditor::focusedOutlineColourId, kMint);
    setColour (juce::CaretComponent::caretColourId, kMint);
    setColour (juce::AlertWindow::backgroundColourId, kPanel2); setColour (juce::AlertWindow::textColourId, kText); setColour (juce::AlertWindow::outlineColourId, kEdge);
    setColour (juce::TextButton::buttonColourId, kChip); setColour (juce::TextButton::textColourOffId, kText);
    setDefaultSansSerifTypeface (f.regular);
}
void LookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& text, int w, int h)
{
    g.setColour (kPanel2); g.fillRoundedRectangle (0, 0, (float) w, (float) h, 6); g.setColour (kEdge2); g.drawRoundedRectangle (0.5f, 0.5f, w - 1.0f, h - 1.0f, 6, 1);
    g.setColour (kText); g.setFont (fonts.body (14.0f)); g.drawFittedText (text, 12, 8, w - 24, h - 16, juce::Justification::topLeft, 8, 1.0f);
}
juce::Rectangle<int> LookAndFeel::getTooltipBounds (const juce::String& text, juce::Point<int> pos, juce::Rectangle<int> area)
{
    juce::GlyphArrangement ga; ga.addFittedText (fonts.body (14.0f), text, 0, 0, 340, 400, juce::Justification::topLeft, 8, 1.0f);
    const int h = (int) ga.getBoundingBox (0, -1, true).getHeight() + 18;
    return juce::Rectangle<int> (pos.x + 14, pos.y + 18, 364, h).constrainedWithin (area);
}

// ---------------------------------------------------------------------------------------------------------------- the window
WaverUI::WaverUI (WaverProcessor& p) : proc (p)
{
    setLookAndFeel (&lnf);
    if (auto xml = juce::parseXML (juce::String::fromUTF8 (BinaryData::waverlogo_svg, BinaryData::waverlogo_svgSize))) logo = juce::Drawable::createFromSVG (*xml);   // vector: sharp at any size
    setSize (kW, proc.pref ("drawer", false) ? kHOpen : kHClosed);
    applyPrefs();
    startTimerHz (30);
}
WaverUI::~WaverUI() { setLookAndFeel (nullptr); }

void WaverUI::applyPrefs() { tips.setMillisecondsBeforeTipAppears (proc.pref ("help", false) ? 600 : 100000000); }
void WaverUI::setDrawer (bool open)
{
    proc.setPref ("drawer", open);
    setSize (kW, open ? kHOpen : kHClosed);
    if (onSizeChange) onSizeChange();
    repaint();
}

float WaverUI::norm (const juce::String& id) const { if (auto* p = proc.apvts.getParameter (id)) return p->getValue(); return 0; }

juce::String WaverUI::valueText (const juce::String& fullId) const
{
    const float v = proc.param (fullId); const auto id = base (fullId);
    auto pct = [v] { return juce::String (juce::roundToInt (v)) + "%"; };
    if (id == "div") return waver::divName (juce::roundToInt (v));
    if (id == "rateHz") return v < 1 ? juce::String (v, 2) + " Hz" : juce::String (v, v < 10 ? 1 : 0) + " Hz";
    if (id == "width") { const int t = type(); return t == waver::Flanger || t == waver::Phaser ? juce::String (juce::roundToInt (v * 1.8f)) + U ("\xc2\xb0") : pct(); }
    if (id == "voices" || id == "unison") return juce::String (juce::roundToInt (v));
    if (id == "delay" || id == "spread") return juce::String (v, 1) + " ms";
    if (id == "flDelay") return juce::String (v, v < 1 ? 2 : 1) + " ms";
    if (id == "phFreq" || id == "toneHz" || id == "lowHz") return v >= 1000 ? juce::String (v / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz";
    if (id == "flFeedback") return (v > 0.5f ? "+" : "") + juce::String (juce::roundToInt (v)) + "%";
    if (id == "lfoStart") return juce::String (juce::roundToInt (v)) + U ("\xc2\xb0");
    if (id == "stages") return juce::String (2 * (juce::roundToInt (v) + 1));
    if (id == "monoLimit") return U ("\xe2\x88\x92") + juce::String (v, 1) + " dB";
    if (id == "duckReturn") return juce::String (juce::roundToInt (v)) + " ms";
    if (id == "flInvert") return v > 0.5f ? "INVERTED" : "NORMAL";
    if (id == "tremShape") { static const char* n[] = { "SINE", "TRIANGLE", "SQUARE", "SAW" }; return n[juce::jlimit (0, 3, juce::roundToInt (v))]; }
    return pct();
}

// ---------------------------------------------------------------------------------------------------------------- the spectrum
// an in-place radix-2 FFT (N a power of two)
static void fft (std::vector<std::complex<float>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap (a[i], a[j]); }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const float ang = -2.0f * juce::MathConstants<float>::pi / (float) len; const std::complex<float> wl (std::cos (ang), std::sin (ang));
        for (size_t i = 0; i < n; i += len) { std::complex<float> w (1); for (size_t k = 0; k < len / 2; ++k) { const auto u = a[i + k], v = a[i + k + len / 2] * w; a[i + k] = u + v; a[i + k + len / 2] = u - v; w *= wl; } }
    }
}
void WaverUI::updateSpectrum()
{
    constexpr int N = 8192; const int pts = (int) ((kView.getWidth() - 16) / 2);   // (one value per 2 pixels from 20 Hz to 20 kHz across the view)
    const double sr = juce::jmax (8000.0, proc.sampleRate());
    std::vector<float> l (N), r (N); proc.scopeCopy (l.data(), r.data(), N);
    std::vector<std::complex<float>> a (N), b (N); float wsum = 0;
    for (int i = 0; i < N; ++i) { const float w = 0.5f - 0.5f * std::cos (2 * juce::MathConstants<float>::pi * i / (N - 1)); wsum += w; a[(size_t) i] = l[(size_t) i] * w; b[(size_t) i] = r[(size_t) i] * w; }
    fft (a); fft (b);
    if ((int) specL.size() != pts) { specL.assign ((size_t) pts, -120.0f); specR.assign ((size_t) pts, -120.0f); }
    const double dec = (kView.getWidth() - 16) / 3.0;              // pixels per decade (20 Hz .. 20 kHz)
    auto level = [&] (const std::vector<std::complex<float>>& x, int k)
    {
        const double f0 = 20.0 * std::pow (10.0, (2.0 * k - 1) / dec), f1 = 20.0 * std::pow (10.0, (2.0 * k + 1) / dec);
        const int b0 = juce::jlimit (1, N / 2 - 1, (int) std::floor (f0 * N / sr)), b1 = juce::jlimit (b0, N / 2 - 1, (int) std::ceil (f1 * N / sr));
        float best = 0; for (int i = b0; i <= b1; ++i) best = juce::jmax (best, std::abs (x[(size_t) i]));
        return 20.0f * std::log10 (juce::jmax (1e-7f, 2.0f * best / wsum));
    };
    for (int k = 0; k < pts; ++k)
        for (int c = 0; c < 2; ++c)
        {
            float& o = (c ? specR : specL)[(size_t) k]; const float v = level (c ? b : a, k);
            o += (v > o ? 0.6f : 0.18f) * (v - o);
        }
}

// ---------------------------------------------------------------------------------------------------------------- the layout
void WaverUI::layout()
{
    ctls.clear();
    const int t = type();
    auto add = [this] (Ctl c) { ctls.push_back (std::move (c)); };
    auto toggle = [this] (const juce::String& id) { const auto q = pid (id); return [this, q] { proc.setParam (q, proc.param (q) > 0.5f ? 0.0f : 1.0f); }; };

    // the header
    add ({ "", "PREV", R (520, 32, 40, 40), false, nullptr, [this] { const int i = proc.presetIndex(); proc.applyPreset (i <= 0 ? waver::kNumPresets - 1 : i - 1); }, "The previous preset." });
    add ({ "", "PRESET", R (566, 32, 300, 40), false, nullptr, [this] { presetMenu(); }, "Presets by effect, the lightest first. Your own presets, Save and Delete are in the menu too." });
    add ({ "", "NEXT", R (872, 32, 40, 40), false, nullptr, [this] { const int i = proc.presetIndex(); proc.applyPreset ((i + 1) % waver::kNumPresets); }, "The next preset." });
    add ({ "", "A | B", R (924, 32, 64, 40), false, nullptr, [this] { proc.switchAB(); }, "A / B: two settings to compare. Click to swap them." });
    add ({ "", "UNDO", R (996, 32, 76, 40), false, nullptr, [this] { proc.undo.undo(); }, "Undo the last change." });
    add ({ "", "?", R (1080, 32, 40, 40), false, nullptr, [this] { proc.setPref ("help", ! proc.pref ("help", false)); applyPrefs(); }, "Help: with ? on, everything explains itself under the mouse." });

    // the effect tabs
    for (int i = 0; i < waver::kTypes; ++i)
        add ({ "", kTypeNames[i], R (kTabs.getX() + i * (kTabs.getWidth() + 6) / 5, kTabs.getY(), (kTabs.getWidth() - 24) / 5, kTabs.getHeight()), false, nullptr,
               [this, i] { proc.undo.beginNewTransaction ("Effect"); proc.setParam (pid ("type"), (float) i); },
               i == 0 ? "CHORUS: voices that drift a little in time, left and right, for width and movement."
             : i == 1 ? "HYPER / DIMENSION: HYPER stacks drifting unison voices for thickness; DIMENSION widens with four short delays."
             : i == 2 ? "FLANGER: a very short delay that sweeps, for the jet sound."
             : i == 3 ? "PHASER: notches that sweep up and down the sound."
                      : "TREM / PAN: the level moves (tremolo), the sound moves between the sides (auto-pan), or both." });

    // the style chips and the side value
    {
        const char* chipId = t == waver::Chorus ? "chStyle" : t == waver::Flanger ? "flStyle" : t == waver::Phaser ? "phStyle" : t == waver::TremPan ? "tremMode" : nullptr;
        juce::StringArray names = t == waver::Chorus ? juce::StringArray { "ENSEMBLE", "TAPE", "ANALOG", "CLEAN", "CLASSIC" } : t == waver::HyperDim ? juce::StringArray { "HYPER", "DIMENSION" }
                                : t == waver::Flanger ? juce::StringArray { "TAPE", "JET", "THROUGH-ZERO", "CLEAN", "CLASSIC" } : t == waver::Phaser ? juce::StringArray { "VINTAGE", "SMOOTH", "DEEP", "SPIRAL", "CLASSIC" }
                                : juce::StringArray { "TREMOLO", "AUTO-PAN", "BOTH" };
        float x = kChips.getX() + 62;
        for (int i = 0; i < names.size(); ++i)
        {
            const float w = 26.0f + 8.6f * (float) names[i].length();
            Ctl c { "", names[i], R (x, kChips.getY(), w, 32), false, nullptr, nullptr, "" };
            if (chipId != nullptr) { const juce::String id (pid (chipId)); c.click = [this, id, i] { proc.setParam (id, (float) i); }; c.id = "chip:" + id + ":" + juce::String (i); }
            else { const char* id = i == 0 ? "hyperOn" : "dimOn"; c.click = toggle (id); c.id = juce::String ("chip:") + id; }
            c.tip = t == waver::HyperDim ? (i == 0 ? "HYPER on or off: the unison stage." : "DIMENSION on or off: the widening stage. Both can run together, HYPER first.")
                  : t == waver::TremPan ? "TREMOLO moves the level, AUTO-PAN moves the sound between the sides, BOTH does the two."
                  : names[i] == "CLASSIC" ? "CLASSIC: the familiar synth-effect sound, matched sample by sample to reference renders (the default)."
                  : "The style: the character of the effect.";
            add (c); x += w + 8;
        }
        const R slot (kChips.getRight() - 96, kChips.getY(), 96, 32);
        if (t == waver::Chorus) add ({ pid ("voices"), "VOICES", slot, false, nullptr, nullptr, "VOICES: how many chorus voices, alternately left and right (CLASSIC always uses two each side). Drag up or down; double-click to type." });
        if (t == waver::HyperDim) add ({ pid ("unison"), "UNISON", slot, false, nullptr, nullptr, "UNISON: how many HYPER voices. Drag up or down; double-click to type." });
        if (t == waver::Flanger) add ({ pid ("flDelay"), "DELAY", slot, false, nullptr, nullptr, "DELAY: CLASSIC: the shortest delay of the sweep (0.14 ms as standard); other styles: the longest. It sets where the comb sits. Drag up or down; double-click to type." });
        if (t == waver::Phaser) add ({ pid ("phFreq"), "FREQ", slot, false, nullptr, nullptr, "FREQ: CLASSIC: where the sweep starts, as the classic knob reads; other styles: the middle of the sweep. Drag up or down; double-click to type." });
        if (t == waver::TremPan) add ({ pid ("tremShape"), "SHAPE", slot, false, nullptr, nullptr, "SHAPE: the movement's shape. Drag up or down, or click through." });
    }

    // the main knobs
    {
        struct K { const char* id; const char* label; const char* tip; };
        std::vector<std::vector<K>> groups;
        const char* rateTip = "RATE: the speed of the movement. In Hz, or with BPM on (under the knob) in note values locked to the song's tempo, the same on every playback.";
        if (t == waver::HyperDim)
            groups = { { { "rate", "RATE", rateTip }, { "depth", "DETUNE", "DETUNE: how far the HYPER voices drift apart." }, { "hyperMix", "MIX", "HYPER's mix." } },
                       { { "size", "SIZE", "SIZE: how big the DIMENSION's space is." }, { "dimMix", "MIX", "DIMENSION's mix." } } };
        else
            groups = { { { "rate", "RATE", rateTip }, { "depth", "DEPTH", "DEPTH: how far the effect moves." },
                         { "width", "WIDTH", t == waver::Flanger || t == waver::Phaser ? "WIDTH: how far apart the left and right sweeps are, up to 180 degrees."
                                            : t == waver::TremPan ? "WIDTH: how far the sound moves between the sides (AUTO-PAN), or how far apart the sides move (TREMOLO)."
                                                                  : "WIDTH: how far apart the voices are panned." },
                         { "mix", "MIX", "MIX: how much of the effect. 0 gives the input back exactly." } } };
        float x = kKnobs.getX(); const float gap = 12.0f, kg = 10.0f; R rateR;
        int total = 0; for (auto& g : groups) total += (int) g.size();
        const float avail = kKnobs.getWidth() - gap * (float) (groups.size() - 1);
        for (auto& g : groups)
        {
            const float gw = avail * (float) g.size() / (float) total, kw = (gw - kg * (float) (g.size() - 1)) / (float) g.size();
            for (size_t k = 0; k < g.size(); ++k)
            {
                Ctl c { g[k].id, g[k].label, R (x + (float) k * (kw + kg), kKnobs.getY() + 24, kw, 150), true, nullptr, nullptr, g[k].tip };
                if (juce::String (g[k].id) == "rate") rateR = c.r;
                c.id = c.id == "rate" ? rateId() : pid (c.id);
                add (c);
            }
            x += gw + gap;
        }
        // BPM in the RATE knob's top-left corner: on, RATE is in note values locked to the song; off, in Hz
        add ({ "", "SYNC", R (rateR.getX() + 8, rateR.getY() + 8, 42, 20), false, nullptr, toggle ("sync"),
               "BPM: on, RATE is in note values locked to the song's tempo (1/4, 1/8 ...). Off, RATE is free, in Hz." });
    }

    // the guards
    {
        const float x = kGuards.getX() + 16, w = kGuards.getWidth() - 32;
        add ({ "", "LOW GUARD", R (x, kGuards.getY() + 36, w, 40), false, nullptr, toggle ("lowGuard"), "LOW GUARD: the lows go round the effect, dry and centred, so the bass and kick stay solid. Its frequency is in MORE." });
        add ({ "", "MONO GUARD", R (x, kGuards.getY() + 90, w, 52), false, nullptr, toggle ("monoGuard"), "MONO GUARD: turns the effect's width down when the sound would lose more than the limit in mono (club systems and phones). The bar shows the loss now against the limit." });
        add ({ "", "PEAK GUARD", R (x, kGuards.getY() + 156, w, 40), false, nullptr, toggle ("peakGuard"), "PEAK GUARD: the output's peaks are never higher than the input's: everything goes down together, 12 dB at most." });
        add ({ "", "DUCK ON HITS", R (x, kGuards.getY() + 208, w, 40), false, nullptr, toggle ("duck"), "DUCK ON HITS: the effect steps back while a hit passes and returns after it, so drums and plucks stay clean. Its amount and return are in MORE." });
    }
    // the SECOND EFFECT card: add one; then choose which slot the window edits, or take it away
    if (proc.param ("bOn") < 0.5f)
        add ({ "", "ADD2", R (kRateCard.getX() + 16, kRateCard.getY() + 28, kRateCard.getWidth() - 32, 32), false, nullptr,
               [this] { proc.undo.beginNewTransaction ("Second effect"); proc.setParam ("bOn", 1); proc.setPref ("editB", true); },
               "SECOND EFFECT: a second effect after the first, with all its own controls (a phaser after a chorus, a flanger after HYPER). The guards look after both." });
    else
    {
        const float x = kRateCard.getX() + 16, w = (kRateCard.getWidth() - 32 - 40 - 12) / 2;
        add ({ "", "SLOT1", R (x, kRateCard.getY() + 28, w, 32), false, nullptr, [this] { proc.setPref ("editB", false); }, "Edit the first effect." });
        add ({ "", "SLOT2", R (x + w + 6, kRateCard.getY() + 28, w, 32), false, nullptr, [this] { proc.setPref ("editB", true); }, "Edit the second effect (it plays after the first)." });
        add ({ "", "REMOVE2", R (kRateCard.getRight() - 16 - 40, kRateCard.getY() + 28, 40, 32), false, nullptr,
               [this] { proc.undo.beginNewTransaction ("Second effect"); proc.setParam ("bOn", 0); proc.setPref ("editB", false); }, "Take the second effect away (its settings are kept)." });
    }

    // the drawer bar and the drawer
    add ({ "", "MORE", kMore, false, nullptr, [this] { setDrawer (! drawerOpen()); }, "MORE: the fine settings for this effect and for the guards." });
    if (drawerOpen())
    {
        struct F { const char* id; const char* label; const char* tip; };
        std::vector<F> fine;
        if (t == waver::Chorus) fine = { { "chFeedback", "FEEDBACK", "FEEDBACK: some of the voices back into the delays." }, { "delay", "DELAY", "DELAY: the voices' shortest delay." }, { "spread", "SPREAD", "SPREAD: how much longer each further voice is." }, { "toneHz", "TONE", "TONE: a filter on the voices (LPF or HPF, below)." }, { "lfoStart", "LFO START", "LFO START: where in its cycle the movement is at the start of each cycle of the song." } };
        if (t == waver::HyperDim) fine = { { "hyperWidth", "HYPER WIDTH", "HYPER WIDTH: how far the unison voices spread across the sides." }, { "toneHz", "TONE", "TONE: a filter on the HYPER voices." }, { "lfoStart", "LFO START", "LFO START: where in its cycle the movement starts." } };
        if (t == waver::Flanger) fine = { { "flFeedback", "FEEDBACK", "FEEDBACK: + or -: more ringing; minus sounds hollower." }, { "toneHz", "TONE", "TONE: a filter on the flanged sound." }, { "flInvert", "POLARITY", "POLARITY: the delayed sound upside down, for a hollow, thinner flange." }, { "lfoStart", "LFO START", "LFO START: where in its cycle the sweep starts." } };
        if (t == waver::Phaser) fine = { { "phFeedback", "FEEDBACK", "FEEDBACK: more pronounced, ringing notches." }, { "stages", "STAGES", "STAGES: 2 to 24 (CLASSIC; the other styles up to 12). Every 2 stages make one notch." }, { "stageSpread", "STAGE SPREAD", "STAGE SPREAD: the stages apart in frequency, for a wider, softer sweep (CLASSIC: up to an octave per step)." }, { "lfoStart", "LFO START", "LFO START: where in its cycle the sweep starts." } };
        if (t == waver::TremPan) fine = { { "smooth", "SMOOTH", "SMOOTH: rounds the edges of the movement (no clicks on SQUARE)." }, { "lfoStart", "LFO START", "LFO START: where in its cycle the movement starts." } };
        const float fx = kDrawer.getX() + 16, fw = (820 - 32 - 40) / 5.0f;
        for (size_t i = 0; i < fine.size(); ++i)
        {
            Ctl c { pid (fine[i].id), fine[i].label, R (fx + (float) i * (fw + 10), kDrawer.getY() + 34, fw, 74), false, nullptr, nullptr, fine[i].tip };
            if (c.id == "flInvert") c.click = toggle ("flInvert");
            add (c);
        }
        if (t != waver::TremPan)
        {
            static const char* shapes[] = { "SINE", "TRIANGLE", "RANDOM", "SMOOTH RANDOM" };
            float x = fx + 84;
            for (int i = 0; i < 4; ++i) { const float w = 30.0f + 8.0f * (float) std::strlen (shapes[i]); add ({ "chip:" + pid ("lfoShape") + ":" + juce::String (i), shapes[i], R (x, kDrawer.getY() + 122, w, 30), false, nullptr, [this, i] { proc.setParam (pid ("lfoShape"), (float) i); }, "LFO SHAPE: sine, triangle, random steps or smooth random. With RANDOM, every voice wanders on its own." }); x += w + 8; }
        }
        if (t == waver::Chorus || t == waver::HyperDim || t == waver::Flanger)
        {
            add ({ "chip:" + pid ("toneMode") + ":0", "LPF", R (kDrawer.getX() + 820 - 16 - 104, kDrawer.getY() + 122, 48, 30), false, nullptr, [this] { proc.setParam (pid ("toneMode"), 0); }, "TONE as a low-pass: the voices darker." });
            add ({ "chip:" + pid ("toneMode") + ":1", "HPF", R (kDrawer.getX() + 820 - 16 - 52, kDrawer.getY() + 122, 48, 30), false, nullptr, [this] { proc.setParam (pid ("toneMode"), 1); }, "TONE as a high-pass: the voices thinner." });
        }
        const float gx = kDrawer.getX() + 840 + 16, gw = (304 - 32 - 8) / 2.0f;
        add ({ "monoLimit", "MONO LIMIT", R (gx, kDrawer.getY() + 34, gw, 56), false, nullptr, nullptr, "MONO LIMIT: how much more than the input the result may lose in mono before MONO GUARD steps in." });
        add ({ "lowHz", "LOW GUARD FREQ", R (gx + gw + 8, kDrawer.getY() + 34, gw, 56), false, nullptr, nullptr, "LOW GUARD's frequency: below it the sound goes round the effect." });
        add ({ "duckAmount", "DUCK AMOUNT", R (gx, kDrawer.getY() + 98, gw, 56), false, nullptr, nullptr, "DUCK AMOUNT: how far the effect steps back on a hit." });
        add ({ "duckReturn", "DUCK RETURN", R (gx + gw + 8, kDrawer.getY() + 98, gw, 56), false, nullptr, nullptr, "DUCK RETURN: how fast the effect comes back after a hit." });
    }
}

WaverUI::Ctl* WaverUI::at (juce::Point<float> p)
{
    layout();
    for (auto it = ctls.rbegin(); it != ctls.rend(); ++it) if (it->r.contains (p)) return &*it;
    return nullptr;
}

juce::String WaverUI::getTooltip()
{
    if (auto* c = at (mouse())) return c->tip;
    if (kView.contains (mouse())) return "The live view: what the effect is doing right now. IN MONO: what the result loses in mono beyond the input.";
    if (kOut.contains (mouse())) return "OUTPUT: the peaks, how alike the two sides are (STEREO: 1 the same, 0 unrelated, below 0 cancelling in mono) and the LFO over one bar of the song.";
    return {};
}

// ---------------------------------------------------------------------------------------------------------------- the mouse
void WaverUI::mouseDown (const juce::MouseEvent& e)
{
    auto* c = at (e.position);
    if (c == nullptr) return;
    if (c->id.isNotEmpty() && ! c->id.startsWith ("chip:") && c->click == nullptr)
    {
        if (e.mods.isCommandDown()) { proc.setParam (c->id, proc.presetValue (c->id)); return; }      // back to the preset's
        if (base (c->id) == "lfoShape" || base (c->id) == "tremShape")                                    // click through
        { auto* p = proc.apvts.getParameter (c->id); const int n = p->getNumSteps(); const int v = juce::roundToInt (proc.param (c->id)); proc.setParam (c->id, (float) ((v + (e.mods.isRightButtonDown() ? n - 1 : 1)) % n)); return; }
        dragId = c->id; dragStart = norm (c->id); dragY = e.position.y;
        if (auto* p = proc.apvts.getParameter (dragId)) p->beginChangeGesture();
        return;
    }
    if (c->click) c->click();
    repaint();
}
void WaverUI::mouseDrag (const juce::MouseEvent& e)
{
    if (dragId.isEmpty()) return;
    if (auto* p = proc.apvts.getParameter (dragId))
    {
        const float sens = e.mods.isAltDown() ? 0.0008f : 0.004f;
        p->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, dragStart - (e.position.y - dragY) * sens));
    }
    repaint();
}
void WaverUI::mouseUp (const juce::MouseEvent&) { if (dragId.isNotEmpty()) if (auto* p = proc.apvts.getParameter (dragId)) p->endChangeGesture(); dragId.clear(); }
void WaverUI::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    auto* c = at (e.position);
    if (c == nullptr || c->id.isEmpty() || c->id.startsWith ("chip:") || c->click != nullptr) return;
    if (auto* p = proc.apvts.getParameter (c->id))
    {
        const int steps = p->getNumSteps(); const float step = steps > 1 && steps < 200 ? 1.0f / (float) (steps - 1) : 0.01f;
        p->beginChangeGesture(); p->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, p->getValue() + (w.deltaY > 0 ? step : -step))); p->endChangeGesture();
    }
}
void WaverUI::mouseDoubleClick (const juce::MouseEvent& e)
{
    auto* c = at (e.position);
    if (c == nullptr || c->id.isEmpty() || c->id.startsWith ("chip:") || c->click != nullptr || base (c->id) == "div" || base (c->id) == "lfoShape" || base (c->id) == "tremShape" || base (c->id) == "stages") return;
    typeIn (*c);
}

void WaverUI::typeIn (const Ctl& c)
{
    auto* ed = new juce::TextEditor(); addAndMakeVisible (ed);
    const R box = c.knob ? R (c.r.getX() + 8, c.r.getY() + 88, c.r.getWidth() - 16, 30) : c.r.reduced (6, 10);
    ed->setBounds (box.toNearestInt()); ed->setFont (fonts.mono (16.0f)); ed->setJustification (juce::Justification::centred);
    ed->setText (juce::String (proc.param (c.id), 2), false); ed->selectAll();
    const juce::String id = c.id; auto done = std::make_shared<bool> (false);
    juce::Component::SafePointer<juce::TextEditor> safe (ed); juce::Component::SafePointer<WaverUI> me (this);
    auto finish = [safe, me, done, id] (bool take)
    {
        if (*done || safe == nullptr) return;
        *done = true;
        const auto t = safe->getText().replaceCharacter (',', '.').retainCharacters ("-0123456789.");
        juce::MessageManager::callAsync ([safe] { delete safe.getComponent(); });
        if (take && me != nullptr && t.isNotEmpty())
        {
            float v = t.getFloatValue(); if (base (id) == "width" && (me->type() == waver::Flanger || me->type() == waver::Phaser)) v /= 1.8f;   // (typed in degrees)
            if (base (id) == "phFreq" || base (id) == "toneHz" || id == "lowHz") if (safe != nullptr && safe->getText().containsIgnoreCase ("k")) v *= 1000.0f;
            if (auto* p = me->proc.apvts.getParameter (id)) { const auto r = me->proc.apvts.getParameterRange (id); me->proc.setParam (id, juce::jlimit (r.start, r.end, v)); juce::ignoreUnused (p); }
        }
    };
    ed->onReturnKey = [finish] { finish (true); }; ed->onEscapeKey = [finish] { finish (false); }; ed->onFocusLost = [finish] { finish (true); };
    ed->grabKeyboardFocus();
}

void WaverUI::presetMenu()
{
    juce::PopupMenu m; juce::String section;
    for (int i = 0; i < waver::kNumPresets; ++i)
    {
        const auto& p = waver::kPresets[i];
        if (section != p.section) { section = p.section; m.addSectionHeader (section); }
        m.addItem (1 + i, p.name, true, proc.userPresetName().isEmpty() && proc.presetIndex() == i);
    }
    const auto users = proc.userPresets();
    m.addSectionHeader ("YOUR PRESETS");
    juce::PopupMenu del;
    for (int i = 0; i < users.size(); ++i) { m.addItem (1000 + i, users[i], true, proc.userPresetName() == users[i]); del.addItem (2000 + i, users[i]); }
    m.addItem (3000, U ("Save as\xe2\x80\xa6"));
    if (users.size() > 0) m.addSubMenu ("Delete", del);
    juce::Component::SafePointer<WaverUI> me (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (juce::Rectangle<int> (566, 32, 300, 40))), [me, users] (int r)
    {
        if (me == nullptr || r == 0) return;
        auto& p = me->proc;
        if (r >= 1 && r <= waver::kNumPresets) p.applyPreset (r - 1);
        else if (r >= 1000 && r < 2000) p.loadUser (users[r - 1000]);
        else if (r >= 2000 && r < 3000) p.deleteUser (users[r - 2000]);
        else if (r == 3000)
        {
            auto* w = new juce::AlertWindow ("SAVE PRESET", "A name for your preset:", juce::MessageBoxIconType::NoIcon, me.getComponent());
            w->addTextEditor ("name", p.userPresetName()); w->addButton ("SAVE", 1, juce::KeyPress (juce::KeyPress::returnKey)); w->addButton ("CANCEL", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            w->enterModalState (true, juce::ModalCallbackFunction::create ([me, w] (int res) { if (res == 1 && me != nullptr) me->proc.saveUser (w->getTextEditorContents ("name")); if (me != nullptr) me->repaint(); }), true);
        }
        me->repaint();
    });
}

// ---------------------------------------------------------------------------------------------------------------- drawing
static void card (juce::Graphics& g, R r, juce::Colour fill = kPanel, juce::Colour line = kLine, float rad = 12) { g.setColour (fill); g.fillRoundedRectangle (r, rad); g.setColour (line); g.drawRoundedRectangle (r.reduced (0.5f), rad, 1); }
static void label (juce::Graphics& g, const Fonts& f, const juce::String& t, R r, juce::Colour c = kMuted, juce::Justification j = juce::Justification::centredLeft, float h = 11.5f)
{ g.setColour (c); g.setFont (f.semi (h).withExtraKerningFactor (0.2f)); g.drawText (t, r, j, false); }

void WaverUI::drawKnob (juce::Graphics& g, const Ctl& c) const
{
    const bool hot = c.r.contains (mouse());
    card (g, c.r, kPanel, hot ? kEdge2 : kLine);
    const juce::Point<float> ctr (c.r.getCentreX(), c.r.getY() + 50); const float rad = 30;
    const float a0 = -juce::MathConstants<float>::pi * 0.75f, span = juce::MathConstants<float>::pi * 1.5f, v = norm (c.id);      // (0 is twelve o'clock: from bottom left to bottom right)
    juce::Path track; track.addCentredArc (ctr.x, ctr.y, rad, rad, 0, a0, a0 + span, true);
    g.setColour (kLine); g.strokePath (track, juce::PathStrokeType (6, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    juce::Path val; val.addCentredArc (ctr.x, ctr.y, rad, rad, 0, a0, a0 + span * juce::jmax (0.001f, v), true);
    g.setColour (kMint); g.strokePath (val, juce::PathStrokeType (6, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (kWell); g.fillEllipse (ctr.x - 20, ctr.y - 20, 40, 40);
    g.setColour (kText); g.setFont (fonts.mono (18.0f)); g.drawText (valueText (c.id), R (c.r.getX(), c.r.getY() + 90, c.r.getWidth(), 24), juce::Justification::centred);
    label (g, fonts, c.label, R (c.r.getX(), c.r.getY() + 116, c.r.getWidth(), 16), kMuted, juce::Justification::centred, 11.0f);
}

void WaverUI::drawLfo (juce::Graphics& g, R r) const
{
    const auto s = proc.fx (slot());
    const double cyclesPerBar = s.sync ? 4.0 / waver::divQuarters (s.div) : 1.0;
    g.setColour (kLine); for (int i = 1; i < 4; ++i) g.drawVerticalLine ((int) (r.getX() + r.getWidth() * (float) i / 4), r.getY(), r.getBottom());
    g.drawHorizontalLine ((int) r.getCentreY(), r.getX(), r.getRight());
    juce::Path p; const int n = 120;
    for (int i = 0; i <= n; ++i)
    {
        const double ph = cyclesPerBar * i / n + s.lfoStart;
        const double u = ph - std::floor (ph);
        const double y = s.type == waver::TremPan ? (s.tremShape == waver::TremTriangle ? (u < 0.5 ? 4 * u - 1 : 3 - 4 * u) : s.tremShape == waver::TremSquare ? (u < 0.5 ? 1.0 : -1.0) : s.tremShape == waver::TremSaw ? 1 - 2 * u : std::sin (2 * waver::kPi * u))
                                                  : waver::shapeOf (s.lfoShape == waver::LfoTriangle ? waver::LfoTriangle : waver::LfoSine, u, 0, 0);
        const float px = r.getX() + r.getWidth() * (float) i / n, py = r.getCentreY() - (float) y * r.getHeight() * 0.4f;
        if (i == 0) p.startNewSubPath (px, py); else p.lineTo (px, py);
    }
    g.setColour (kMint); g.strokePath (p, juce::PathStrokeType (2.2f));
    if (s.sync && proc.hostPlaying())
    {
        const double inBar = std::fmod (proc.hostPpq(), 4.0) / 4.0;
        const float x = r.getX() + r.getWidth() * (float) inBar; g.setColour (kText); g.drawVerticalLine ((int) x, r.getY(), r.getBottom());
    }
}

void WaverUI::drawView (juce::Graphics& g, R r) const
{
    const auto all = proc.settings(); const auto s = proc.fx (slot()); const auto& m = proc.engine.meters; const auto& um = proc.engine.units[(size_t) slot()].meters;
    card (g, r);
    juce::Graphics::ScopedSaveState ss (g); g.reduceClipRegion (r.reduced (1).toNearestInt());
    const float X0 = r.getX() + 8, X1 = r.getRight() - 8;          // 20 Hz .. 20 kHz across the whole view
    const double dec = (X1 - X0) / 3.0;
    auto fOf = [&] (float x) { return 20.0 * std::pow (10.0, (x - X0) / dec); };
    auto xOf = [&] (double f) { return (float) (X0 + std::log10 (f / 20.0) * dec); };
    const bool trem = s.type == waver::TremPan;
    // the grid
    g.setColour (kLine);
    for (int i = 1; i < 4; ++i) g.drawHorizontalLine ((int) (r.getY() + r.getHeight() * (float) i / 4), r.getX(), r.getRight());
    if (! trem) for (double f : { 100.0, 1000.0, 10000.0 }) g.drawVerticalLine ((int) xOf (f), r.getY(), r.getBottom());
    g.setFont (fonts.mono (11.0f)); g.setColour (kDim);
    if (! trem) { for (auto [f, t] : { std::pair<double, const char*> { 50, "50" }, { 100, "100" }, { 300, "300" }, { 1000, "1k" }, { 3000, "3k" }, { 10000, "10k Hz" } }) g.drawText (t, R (xOf (f) + 4, r.getBottom() - 20, 60, 16), juce::Justification::centredLeft); }
    else for (int b = 0; b < 4; ++b) g.drawText (b == 0 ? "BEAT 1" : juce::String (b + 1), R (r.getX() + 8 + r.getWidth() * (float) b / 4, r.getBottom() - 20, 60, 16), juce::Justification::centredLeft);
    // LOW GUARD's band
    if (! trem && all.lowGuard)
    {
        const float gx = juce::jlimit (r.getX(), X1, xOf (all.lowHz));
        g.setColour (kMint.withAlpha (0.07f)); g.fillRect (R (r.getX(), r.getY(), gx - r.getX(), r.getHeight()));
        g.setColour (kMint.withAlpha (0.5f)); for (float y = r.getY(); y < r.getBottom(); y += 8) g.drawLine (gx, y, gx, y + 4, 1);
        label (g, fonts, "LOW GUARD", R (r.getX() + 14, r.getY() + 10, 120, 14), kMint, juce::Justification::centredLeft, 11.0f);
        label (g, fonts, "DRY BELOW " + juce::String (juce::roundToInt (all.lowHz)) + " Hz", R (r.getX() + 14, r.getY() + 24, 160, 14), kMuted, juce::Justification::centredLeft, 11.0f);
    }
    const float top = r.getY() + 60, bot = r.getBottom() - 26;
    // the output's spectrum (both sides together; on HYPER / DIM each side on its own)
    if (! trem && specL.size() > 2)
    {
        auto specPath = [&] (const std::vector<float>& sp, bool closed)
        {
            juce::Path p; const float y0 = r.getBottom() - 1;
            for (size_t k = 0; k < sp.size(); ++k)
            {
                const float x = X0 + 2.0f * (float) k, y = juce::jlimit (r.getY() + 40, y0, y0 - (sp[k] + 84.0f) / 84.0f * (r.getHeight() - 50));
                if (k == 0) { if (closed) { p.startNewSubPath (X0, y0); p.lineTo (x, y); } else p.startNewSubPath (x, y); } else p.lineTo (x, y);
            }
            if (closed) { p.lineTo (X0 + 2.0f * (float) (sp.size() - 1), y0); p.closeSubPath(); }
            return p;
        };
        if (s.type == waver::HyperDim)
        {
            g.setColour (kText.withAlpha (0.55f)); g.strokePath (specPath (specR, false), juce::PathStrokeType (1.4f));
            g.setColour (kMint); g.strokePath (specPath (specL, false), juce::PathStrokeType (1.6f));
        }
        else
        {
            std::vector<float> mid (specL.size()); for (size_t k = 0; k < mid.size(); ++k) mid[k] = 0.5f * (specL[k] + specR[k]);
            g.setColour (kText.withAlpha (0.05f)); g.fillPath (specPath (mid, true));
            g.setColour (kText.withAlpha (0.14f)); g.strokePath (specPath (mid, false), juce::PathStrokeType (1.0f));
        }
    }
    auto yDb = [&] (double db) { return (float) juce::jlimit ((double) top, (double) bot, top - db * 6.0); };
    auto curve = [&] (std::function<double (double)> magDb, juce::Colour col, float w)
    {
        const double guardHz = all.lowGuard ? all.lowHz : 0.0;          // under LOW GUARD the lows pass dry
        juce::Path p; p.startNewSubPath (r.getX(), yDb (guardHz > 20 ? 0.0 : magDb (20.0)));
        for (float x = X0; x <= X1; x += 2) { const double f = fOf (x); p.lineTo (x, yDb (f < guardHz ? 0.0 : magDb (f))); }
        p.lineTo (r.getRight(), yDb (magDb (20000.0)));
        g.setColour (col); g.strokePath (p, juce::PathStrokeType (w));
    };
    const double ph = um.phase.load(), sr = proc.engine.sampleRate();
    juce::String la = "LEFT", lb = "RIGHT";
    if (s.type == waver::Phaser)
    {
        const int S = juce::jlimit (2, s.style == waver::kClassic ? 24 : 12, s.stages);
        auto ph1 = [S] (double fc) { return [S, fc] (double f) { return 20 * std::log10 (juce::jmax (0.01, std::abs (std::cos (-S * std::atan (f / juce::jmax (20.0, fc)))))); }; };
        curve (ph1 (um.sweepR.load()), kText.withAlpha (0.75f), 2.0f); curve (ph1 (um.sweepL.load()), kMint, 2.5f);
        la = "LEFT NOTCHES"; lb = "RIGHT NOTCHES";
    }
    else if (s.type == waver::Flanger)
    {
        auto fl = [&s] (double dms) { return [&s, dms] (double f) { const double gg = juce::jlimit (0.3, 0.95, std::abs (s.flFeedback) + 0.3), w = 2 * waver::kPi * f * dms / 1000.0 * (s.flInvert ? -1 : 1);
                                                                   return 20 * std::log10 (juce::jmax (0.01, std::sqrt (1 + gg * gg + 2 * gg * std::cos (w)) / (1 + gg))); }; };
        curve (fl (juce::jmax (0.02f, um.sweepR.load())), kText.withAlpha (0.75f), 2.0f); curve (fl (juce::jmax (0.02f, um.sweepL.load())), kMint, 2.5f);
        la = "LEFT COMB"; lb = "RIGHT COMB";
    }
    else if (s.type == waver::Chorus)
    {
        const int N = juce::jlimit (1, 8, s.voices);
        for (int v = 0; v < N; ++v)
        {
            juce::Path p; const bool left = (v & 1) == 0; bool first = true;
            for (float x = X0; x <= X1; x += 3)
            {
                const double u = (x - X0) / (X1 - X0), ww = 2 * waver::kPi * (u * (1.5 + 0.4 * v) + ph + (double) v / N);
                const float y = r.getCentreY() - (float) (std::sin (ww) * (20 + 80 * s.depth) * (v < 2 ? 1.0 : 0.6)) + (left ? -6.0f : 6.0f) * (float) s.width;
                if (first) { p.startNewSubPath (x, y); first = false; } else p.lineTo (x, y);
            }
            g.setColour ((left ? kMint : kText).withAlpha (v < 2 ? 0.95f : 0.45f)); g.strokePath (p, juce::PathStrokeType (v < 2 ? 2.4f : 1.5f));
        }
        la = "LEFT VOICES"; lb = "RIGHT VOICES";
    }
    else if (s.type == waver::HyperDim)
    {
        la = "LEFT OUTPUT"; lb = "RIGHT OUTPUT";
    }
    else
    {
        const double cyc = s.sync ? 4.0 / waver::divQuarters (s.div) : 2.0;
        auto shape = [&s] (double p) { p -= std::floor (p); switch (s.tremShape) { case 1: return p < 0.5 ? 4 * p - 1 : 3 - 4 * p; case 2: return p < 0.5 ? 1.0 : -1.0; case 3: return 1 - 2 * p; default: return std::sin (2 * waver::kPi * p); } };
        for (int c = 1; c >= 0; --c)
        {
            juce::Path p; bool first = true;
            for (float x = r.getX(); x <= r.getRight(); x += 2)
            {
                const double u = (x - r.getX()) / r.getWidth() * cyc + s.lfoStart;
                double gL = 1, gR = 1;
                if (s.tremMode != 1) { gL *= 1 - s.depth * (0.5 - 0.5 * shape (u)); gR *= 1 - s.depth * (0.5 - 0.5 * shape (u + (s.tremMode == 0 ? 0.5 * s.width : 0))); }
                if (s.tremMode != 0) { const double a = s.depth * s.width * shape (u + (s.tremMode == 2 ? 0.25 : 0)); gL *= juce::jmin (1.0, 1 - a); gR *= juce::jmin (1.0, 1 + a); }
                const float y = bot - (float) (c ? gR : gL) * (bot - top - 10);
                if (first) { p.startNewSubPath (x, y); first = false; } else p.lineTo (x, y);
            }
            g.setColour (c ? kText.withAlpha (0.75f) : kMint); g.strokePath (p, juce::PathStrokeType (c ? 2.0f : 2.5f));
        }
        if (s.sync && proc.hostPlaying()) { const float x = r.getX() + r.getWidth() * (float) (std::fmod (proc.hostPpq(), 4.0) / 4.0); g.setColour (kText.withAlpha (0.5f)); g.drawVerticalLine ((int) x, r.getY(), r.getBottom()); }
        la = "LEFT LEVEL"; lb = "RIGHT LEVEL";
    }
    juce::ignoreUnused (sr);
    // the legend and IN MONO
    g.setFont (fonts.semi (11.0f).withExtraKerningFactor (0.15f));
    const float lw = 160;
    g.setColour (kMint); g.fillRect (R (r.getRight() - 2 * lw - 10, r.getY() + 17, 14, 3)); label (g, fonts, la, R (r.getRight() - 2 * lw + 10, r.getY() + 10, lw - 20, 16), kMuted, juce::Justification::centredLeft, 11.0f);
    g.setColour (kText); g.fillRect (R (r.getRight() - lw, r.getY() + 17, 14, 3)); label (g, fonts, lb, R (r.getRight() - lw + 20, r.getY() + 10, lw - 30, 16), kMuted, juce::Justification::centredLeft, 11.0f);
    const R mono (r.getRight() - 154, r.getBottom() - 64, 140, 32);
    card (g, mono, kGround, kEdge, 8);
    g.setFont (fonts.mono (12.0f)); g.setColour (kMuted); g.drawText ("IN MONO", mono.withTrimmedLeft (12), juce::Justification::centredLeft);
    const float loss = m.monoLossDb.load();
    g.setColour (loss < -all.monoLimitDb ? kWarn : kMint); g.drawText ((loss > -0.05f ? U ("\xc2\xb1") + "0.0" : U ("\xe2\x88\x92") + juce::String (-loss, 1)) + " dB", mono.withTrimmedRight (12), juce::Justification::centredRight);
}

void WaverUI::paint (juce::Graphics& g)
{
    layout();
    const auto all = proc.settings(); const auto s = proc.fx (slot()); const auto& m = proc.engine.meters; const auto mp = mouse();
    g.fillAll (kGround);
    // the header
    constexpr float kLogoAspect = 4800.0f / 1300.0f;                   // the traced logo's proportions
    if (logo != nullptr) logo->drawWithin (g, R (28, 34, 36.0f * kLogoAspect, 36), juce::RectanglePlacement::stretchToFit, 1.0f);
    const float lx = 28 + 36.0f * kLogoAspect + 14;
    g.setColour (kEdge); g.drawVerticalLine ((int) lx, 36, 70);
    label (g, fonts, "MODULATION", R (lx + 14, 38, 200, 14), kMuted, juce::Justification::centredLeft, 11.0f);
    label (g, fonts, "NOISE DIVISION", R (lx + 14, 54, 200, 14), kMuted, juce::Justification::centredLeft, 11.0f);
    for (auto& c : ctls)
    {
        const bool hot = c.r.contains (mp);
        if (c.label == "PREV" || c.label == "NEXT" || c.label == "A | B" || c.label == "UNDO" || c.label == "?")
        {
            const bool on = (c.label == "?" && proc.pref ("help", false)) || (c.label == "A | B" && proc.isB());
            card (g, c.r, on ? kChip : kPanel2, on ? kMint : (hot ? kEdge2 : kEdge), 8);
            g.setColour (kText); g.setFont (c.label.length() > 1 && c.label != "PREV" && c.label != "NEXT" ? fonts.semi (12.5f).withExtraKerningFactor (0.12f) : fonts.semi (16.0f));
            g.drawText (c.label == "PREV" ? U ("\xe2\x80\xb9") : c.label == "NEXT" ? U ("\xe2\x80\xba") : c.label, c.r, juce::Justification::centred);
        }
        else if (c.label == "PRESET")
        {
            card (g, c.r, kPanel, hot ? kEdge2 : kEdge, 8);
            g.setFont (fonts.mono (13.0f)); g.setColour (kMuted); g.drawText ("PRESET", c.r.withTrimmedLeft (14), juce::Justification::centredLeft);
            const auto user = proc.userPresetName(); const int pi = proc.presetIndex();
            g.setColour (kText); g.drawText (user.isNotEmpty() ? user : juce::String (waver::kPresets[juce::jlimit (0, waver::kNumPresets - 1, pi)].name), c.r.withTrimmedLeft (78).withTrimmedRight (40), juce::Justification::centredLeft);
            g.setColour (kDim); g.drawText (user.isNotEmpty() ? "USER" : juce::String (pi + 1).paddedLeft ('0', 2), c.r.withTrimmedRight (14), juce::Justification::centredRight);
        }
    }
    // the tabs
    for (int i = 0; i < waver::kTypes; ++i)
    {
        const auto& c = ctls[(size_t) (6 + i)]; const bool on = s.type == i;
        card (g, c.r, on ? kMint : kPanel2, on ? kMint : (c.r.contains (mp) ? kEdge2 : kEdge), 8);
        g.setColour (on ? kGround : kSoft); g.setFont (fonts.head (14.5f).withExtraKerningFactor (0.1f)); g.drawText (c.label, c.r, juce::Justification::centred);
    }
    // the chips row
    label (g, fonts, s.type == waver::HyperDim ? "STAGES" : s.type == waver::TremPan ? "MOVE" : "STYLE", R (kChips.getX(), kChips.getY(), 60, 32), kMuted, juce::Justification::centredLeft, 12.0f);
    for (auto& c : ctls)
    {
        if (c.id.startsWith ("chip:") && c.r.getY() < 200)
        {
            bool on = false;
            if (c.id == "chip:hyperOn") on = s.hyperOn; else if (c.id == "chip:dimOn") on = s.dimOn;
            else { const auto parts = juce::StringArray::fromTokens (c.id, ":", ""); on = juce::roundToInt (proc.param (parts[1])) == parts[2].getIntValue(); }
            g.setColour (on ? kChip : juce::Colours::transparentBlack); g.fillRoundedRectangle (c.r, 16);
            g.setColour (on ? kMint : (c.r.contains (mp) ? kEdge2 : kEdge)); g.drawRoundedRectangle (c.r.reduced (0.5f), 16, 1);
            g.setColour (on ? kMint : kSoft); g.setFont (fonts.semi (12.5f).withExtraKerningFactor (0.1f)); g.drawText (c.label, c.r, juce::Justification::centred);
        }
        else if (! c.knob && std::abs (c.r.getY() - kChips.getY()) < 0.5f && c.id.isNotEmpty())
        {
            label (g, fonts, c.label, R (c.r.getX() - 74, c.r.getY(), 66, 32), kMuted, juce::Justification::centredRight, 12.0f);
            card (g, c.r.reduced (0, 2), kPanel, c.r.contains (mp) ? kMint : kEdge2, 6);
            g.setColour (kText); g.setFont (fonts.mono (14.0f)); g.drawText (valueText (c.id), c.r, juce::Justification::centred);
        }
    }
    // the live view
    drawView (g, kView);
    // the knobs, with the group names on HYPER / DIM
    if (s.type == waver::HyperDim)
    {
        label (g, fonts, "HYPER", R (kKnobs.getX(), kKnobs.getY(), 200, 16), s.hyperOn ? kMint : kDim);
        for (auto& c : ctls) if (c.id == "size") label (g, fonts, "DIMENSION", R (c.r.getX(), kKnobs.getY(), 200, 16), s.dimOn ? kMint : kDim);
    }
    for (auto& c : ctls) if (c.knob) drawKnob (g, c);
    for (auto& c : ctls) if (c.label == "SYNC")
    {   // the BPM switch: lit when RATE follows the song
        const bool on = s.sync, hot = c.r.contains (mp);
        if (on) { g.setColour (kMint); g.fillRoundedRectangle (c.r, 5); g.setColour (kGround); }
        else { g.setColour (hot ? kMuted : kEdge2); g.drawRoundedRectangle (c.r.reduced (0.5f), 5, 1); g.setColour (kSoft); }
        g.setFont (fonts.semi (10.0f).withExtraKerningFactor (0.08f)); g.drawText ("BPM", c.r, juce::Justification::centred);
    }
    // the guards
    card (g, kGuards);
    label (g, fonts, "GUARDS", R (kGuards.getX() + 16, kGuards.getY() + 12, 200, 16));
    auto guardRow = [&] (const Ctl& c, const juce::String& name, const juce::String& line, bool on, const juce::String& pill)
    {
        g.setColour (kText); g.setFont (fonts.semi (13.5f).withExtraKerningFactor (0.06f)); g.drawText (name, R (c.r.getX(), c.r.getY(), 200, 18), juce::Justification::centredLeft);
        g.setColour (kMuted); g.setFont (fonts.body (12.5f)); g.drawText (line, R (c.r.getX(), c.r.getY() + 18, 210, 16), juce::Justification::centredLeft);
        const R p (c.r.getRight() - 64, c.r.getY() + 4, 64, 26);
        if (on) { g.setColour (kMint); g.fillRoundedRectangle (p, 6); g.setColour (kGround); }
        else { g.setColour (c.r.contains (mp) ? kMuted : kEdge2); g.drawRoundedRectangle (p.reduced (0.5f), 6, 1); g.setColour (kSoft); }
        g.setFont (fonts.semi (11.5f).withExtraKerningFactor (0.1f)); g.drawText (on ? pill : "OFF", p, juce::Justification::centred);
    };
    for (auto& c : ctls)
    {
        if (c.label == "LOW GUARD") guardRow (c, "LOW GUARD", "Lows stay dry and centred", all.lowGuard, juce::String (juce::roundToInt (all.lowHz)) + " Hz");
        if (c.label == "MONO GUARD")
        {
            guardRow (c, "MONO GUARD", U ("Loses at most ") + juce::String (all.monoLimitDb, 1) + " dB in mono", all.monoGuard, "ON");
            const R bar (c.r.getX(), c.r.getY() + 42, c.r.getWidth(), 6); g.setColour (kLine); g.fillRoundedRectangle (bar, 3);
            const float f = juce::jlimit (0.0f, 1.0f, -m.monoLossDb.load() / (float) juce::jmax (0.5, all.monoLimitDb));
            g.setColour (f >= 1 ? kWarn : kMint); g.fillRoundedRectangle (bar.withWidth (juce::jmax (3.0f, bar.getWidth() * f)), 3);
        }
        if (c.label == "PEAK GUARD") guardRow (c, "PEAK GUARD", "No peaks above the input", all.peakGuard, m.guardDb.load() < -0.1f ? juce::String (m.guardDb.load(), 1) + " dB" : juce::String ("ON"));
        if (c.label == "DUCK ON HITS") guardRow (c, "DUCK ON HITS", "Steps back on drums", all.duck, m.duckDb.load() < -0.5f ? juce::String (m.duckDb.load(), 0) + " dB" : juce::String ("ON"));
    }
    // the SECOND EFFECT card
    card (g, kRateCard, kPanel, proc.param ("bOn") > 0.5f ? kLine : kEdge2);
    label (g, fonts, "SECOND EFFECT", R (kRateCard.getX() + 16, kRateCard.getY() + 8, 200, 16));
    for (auto& c : ctls)
    {
        if (c.label == "ADD2")
        {
            const bool hot = c.r.contains (mp);
            g.setColour (hot ? kMint : kText); g.setFont (fonts.head (14.0f).withExtraKerningFactor (0.1f)); g.drawText ("+  ADD AN EFFECT", c.r, juce::Justification::centredLeft);
            label (g, fonts, "AFTER THE FIRST", c.r, kMuted, juce::Justification::centredRight, 11.0f);
        }
        if (c.label == "SLOT1" || c.label == "SLOT2")
        {
            const int k = c.label == "SLOT1" ? 0 : 1; const bool on = slot() == k;
            const int t = juce::jlimit (0, waver::kTypes - 1, juce::roundToInt (proc.param (k == 0 ? "type" : "b_type")));
            card (g, c.r, on ? kMint : kPanel2, on ? kMint : (c.r.contains (mp) ? kEdge2 : kEdge), 6);
            g.setColour (on ? kGround : kSoft); g.setFont (fonts.head (12.0f).withExtraKerningFactor (0.06f));
            g.drawText (juce::String (k + 1) + U ("  \xc2\xb7  ") + kTypeNames[t], c.r, juce::Justification::centred);
        }
        if (c.label == "REMOVE2")
        {
            card (g, c.r, kPanel2, c.r.contains (mp) ? kWarn : kEdge, 6);
            g.setColour (c.r.contains (mp) ? kWarn : kMuted); g.setFont (fonts.semi (15.0f)); g.drawText (U ("\xc3\x97"), c.r, juce::Justification::centred);
        }
    }
    // the output
    card (g, kOut);
    label (g, fonts, "OUTPUT", R (kOut.getX() + 16, kOut.getY() + 12, 200, 16));
    auto meter = [&] (float y, const char* n, float pk)
    {
        label (g, fonts, n, R (kOut.getX() + 16, y - 4, 14, 16), kMuted, juce::Justification::centredLeft, 11.0f);
        const R bar (kOut.getX() + 36, y, kOut.getWidth() - 52, 8); g.setColour (kWell); g.fillRoundedRectangle (bar, 4);
        const float db = 20 * std::log10 (juce::jmax (1e-5f, pk)); const float f = juce::jlimit (0.0f, 1.0f, (db + 48) / 48);
        g.setColour (db > -0.3f ? kWarn : kMint); g.fillRoundedRectangle (bar.withWidth (juce::jmax (2.0f, bar.getWidth() * f)), 4);
    };
    meter (kOut.getY() + 40, "L", m.peakL.load()); meter (kOut.getY() + 58, "R", m.peakR.load());
    {
        const float corr = juce::jlimit (-1.0f, 1.0f, m.corr.load());
        label (g, fonts, "STEREO", R (kOut.getX() + 16, kOut.getY() + 76, 70, 16), kMuted, juce::Justification::centredLeft, 11.0f);
        const R bar (kOut.getX() + 86, kOut.getY() + 80, kOut.getWidth() - 150, 8); g.setColour (kWell); g.fillRoundedRectangle (bar, 4);
        const float cx = bar.getX() + bar.getWidth() * (corr + 1) / 2, mid = bar.getCentreX();
        g.setColour (corr < 0.1f ? kWarn : kText.withAlpha (0.6f)); g.fillRoundedRectangle (R (juce::jmin (cx, mid), bar.getY(), juce::jmax (3.0f, std::abs (cx - mid)), 8), 4);
        g.setColour (kText); g.setFont (fonts.mono (12.0f)); g.drawText ((corr >= 0 ? "+" : "") + juce::String (corr, 2), R (kOut.getRight() - 60, kOut.getY() + 76, 44, 16), juce::Justification::centredRight);
    }
    g.setColour (kLine); g.drawHorizontalLine ((int) kOut.getY() + 104, kOut.getX() + 16, kOut.getRight() - 16);
    label (g, fonts, s.sync ? "LFO  LOCKED TO THE BAR" : "LFO  FREE", R (kOut.getX() + 16, kOut.getY() + 112, 220, 16), kMuted, juce::Justification::centredLeft, 11.0f);
    if (proc.hostPlaying()) label (g, fonts, "BAR " + juce::String (std::floor (proc.hostPpq() / 4) + 1 + std::fmod (proc.hostPpq(), 4.0) / 4.0, 1), R (kOut.getRight() - 96, kOut.getY() + 112, 80, 16), kMint, juce::Justification::centredRight, 11.0f);
    drawLfo (g, R (kOut.getX() + 16, kOut.getY() + 136, kOut.getWidth() - 32, 90));
    g.setFont (fonts.mono (11.0f)); g.setColour (kDim);
    for (int b = 0; b < 4; ++b) g.drawText (juce::String (b + 1), R (kOut.getX() + 16 + (kOut.getWidth() - 32) * (float) b / 4, kOut.getY() + 228, 20, 14), juce::Justification::centredLeft);
    // MORE and the drawer
    for (auto& c : ctls) if (c.label == "MORE")
    {
        card (g, c.r, kPanel, drawerOpen() ? kMint : (c.r.contains (mp) ? kEdge2 : kLine), 8);
        juce::String t = drawerOpen() ? U ("LESS  \xe2\x96\xb4") : U ("MORE  \xe2\x96\xbe   ");
        if (! drawerOpen())
        {
            const char* hints[] = { "FEEDBACK  \xc2\xb7  DELAY  \xc2\xb7  SPREAD  \xc2\xb7  TONE", "HYPER WIDTH  \xc2\xb7  TONE", "FEEDBACK  \xc2\xb7  TONE  \xc2\xb7  POLARITY", "FEEDBACK  \xc2\xb7  STAGES  \xc2\xb7  STAGE SPREAD", "SMOOTH" };
            t += U (hints[juce::jlimit (0, 4, s.type)]) + U ("  \xc2\xb7  GUARD SETTINGS");
        }
        label (g, fonts, t, c.r, kSoft, juce::Justification::centred, 12.0f);
    }
    if (drawerOpen())
    {
        const R left (kDrawer.getX(), kDrawer.getY(), 820, kDrawer.getHeight()), right (kDrawer.getX() + 840, kDrawer.getY(), 304, kDrawer.getHeight());
        card (g, left); card (g, right);
        label (g, fonts, juce::String (kTypeNames[s.type]) + U ("  \xc2\xb7  MORE"), R (left.getX() + 16, left.getY() + 10, 300, 16), kMint);
        label (g, fonts, U ("DRAG  \xc2\xb7  DOUBLE-CLICK TO TYPE  \xc2\xb7  CTRL-CLICK RESETS"), R (left.getRight() - 416, left.getY() + 10, 400, 16), kMuted, juce::Justification::centredRight);
        label (g, fonts, "GUARD SETTINGS", R (right.getX() + 16, right.getY() + 10, 200, 16));
        if (s.type != waver::TremPan) label (g, fonts, "LFO SHAPE", R (left.getX() + 16, left.getY() + 122, 80, 30), kMuted, juce::Justification::centredLeft, 12.0f);
        if (s.type == waver::Chorus || s.type == waver::HyperDim || s.type == waver::Flanger) label (g, fonts, "TONE FILTER", R (left.getRight() - 16 - 104 - 110, left.getY() + 122, 104, 30), kMuted, juce::Justification::centredRight, 12.0f);
        for (auto& c : ctls)
        {
            if (c.r.getY() < kDrawer.getY()) continue;
            if (c.id.startsWith ("chip:"))
            {
                const auto parts = juce::StringArray::fromTokens (c.id, ":", ""); const bool on = juce::roundToInt (proc.param (parts[1])) == parts[2].getIntValue();
                if (on) { g.setColour (c.id.contains ("toneMode") ? kMint : kChip); g.fillRoundedRectangle (c.r, c.id.contains ("toneMode") ? 6.0f : 15.0f); }
                g.setColour (on ? kMint : (c.r.contains (mp) ? kEdge2 : kEdge)); g.drawRoundedRectangle (c.r.reduced (0.5f), c.id.contains ("toneMode") ? 6.0f : 15.0f, 1);
                g.setColour (on ? (c.id.contains ("toneMode") ? kGround : kMint) : kSoft); g.setFont (fonts.semi (12.0f).withExtraKerningFactor (0.08f)); g.drawText (c.label, c.r, juce::Justification::centred);
                continue;
            }
            card (g, c.r, kGround, c.r.contains (mp) ? kEdge2 : kLine, 10);
            const bool big = c.r.getHeight() > 60;
            g.setColour (kText); g.setFont (fonts.mono (big ? 18.0f : 15.0f));
            g.drawText (valueText (c.id), big ? R (c.r.getX(), c.r.getY() + 14, c.r.getWidth(), 24) : R (c.r.getX() + 12, c.r.getY() + 8, c.r.getWidth() - 20, 20), big ? juce::Justification::centred : juce::Justification::centredLeft);
            label (g, fonts, c.label, big ? R (c.r.getX(), c.r.getY() + 44, c.r.getWidth(), 16) : R (c.r.getX() + 12, c.r.getY() + 30, c.r.getWidth() - 20, 16), kMuted, big ? juce::Justification::centred : juce::Justification::centredLeft, 11.0f);
        }
    }
}
} // namespace wui
