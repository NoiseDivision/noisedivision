#include "PluginEditor.h"

namespace
{
const juce::Rectangle<int> kMeter { 40, 118, 500, 290 };
juce::Colour blend3 (juce::Colour a, juce::Colour b, juce::Colour c, float t)   // t: 0 a, 1 b, 2 c
{
    t = juce::jlimit (0.0f, 2.0f, t);
    return t <= 1 ? a.interpolatedWith (b, t) : b.interpolatedWith (c, t - 1);
}
}

// ---------------------------------------------------------------- meter
void Meter::update (float dt)
{
    // the needle: VU-like ballistics on the gain reduction (300 ms, a little overshoot)
    const float target = juce::jlimit (0.0f, 20.0f, -proc.engine.grDb.load());
    const float w = 2 * juce::MathConstants<float>::pi * 2.1f, z = 0.78f;
    const float acc = w * w * (target - needleDb) - 2 * z * w * needleVel;
    needleVel += acc * dt; needleDb += needleVel * dt;
    // the glow: ANTI-PUMP's state, slowly
    const int mode = juce::roundToInt (proc.apvts.getRawParameterValue ("antipump")->load());
    const float m = mode == 0 ? 0.0f : proc.engine.pumpOut.load();       // ~ dB of audible swing
    const float want = m < 0.8f ? 0.0f : (m < 2.0f ? (m - 0.8f) / 1.2f : 1.0f + juce::jmin (1.0f, (m - 2.0f) / 0.8f));
    glow += (want - glow) * juce::jmin (1.0f, dt / 0.3f);
    repaint();
}

void Meter::mouseUp (const juce::MouseEvent& e)
{
    if (showMap && e.mods.isPopupMenu())
    {
        juce::PopupMenu m; m.addItem (1, "Clear the song map");
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [this] (int r) { if (r == 1) proc.engine.clearMap(); });
    }
}

void Meter::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    // the bezel
    g.setColour (juce::Colour (0x593c2814)); g.fillRoundedRectangle (r.translated (0, 8).reduced (4, 0), 16);
    juce::ColourGradient bz (juce::Colour (0xff2d2722), 0, 0, juce::Colour (0xff0f0c0a), 0, r.getBottom(), false);
    g.setGradientFill (bz); g.fillRoundedRectangle (r, 14);
    g.setColour (juce::Colours::white.withAlpha (0.12f)); g.drawHorizontalLine (1, 14, r.getRight() - 14);
    const auto face = r.reduced (12);
    // the face, lit from below; its colour follows ANTI-PUMP
    const auto core = blend3 (juce::Colour (0xffffe2ae), juce::Colour (0xffffc46a), juce::Colour (0xffff8a70), glow);
    const auto mid = blend3 (juce::Colour (0xff7a4418), juce::Colour (0xff8a3c08), juce::Colour (0xff8e1a0c), glow);
    const auto edge = blend3 (juce::Colour (0xff120904), juce::Colour (0xff140702), juce::Colour (0xff170302), glow);
    const auto ink = blend3 (juce::Colour (0xfffff0d6), juce::Colour (0xffffe6c2), juce::Colour (0xffffe0d8), glow);
    const auto needle = blend3 (juce::Colour (0xfffffaf0), juce::Colour (0xfffff4e2), juce::Colour (0xfffff2ee), glow);
    {
        juce::Graphics::ScopedSaveState ss (g);
        juce::Path clip; clip.addRoundedRectangle (face, 8); g.reduceClipRegion (clip);
        juce::ColourGradient fg (core, face.getCentreX(), face.getBottom() + face.getHeight() * 0.08f,
                                 edge, face.getCentreX() - face.getWidth() * 0.62f, face.getY() - face.getHeight() * 0.3f, true);
        fg.addColour (0.45, mid);
        g.setGradientFill (fg); g.fillRect (face);
        if (showMap) paintMap (g, face, ink, needle); else paintNeedle (g, face, ink, needle);
        // the glass: a soft diagonal reflection
        juce::Path refl; refl.startNewSubPath (face.getX(), face.getY()); refl.lineTo (face.getX() + face.getWidth() * 0.63f, face.getY());
        refl.lineTo (face.getX() + face.getWidth() * 0.25f, face.getBottom()); refl.lineTo (face.getX(), face.getBottom()); refl.closeSubPath();
        juce::ColourGradient gl (juce::Colours::white.withAlpha (0.16f), face.getX(), face.getY(), juce::Colours::white.withAlpha (0.0f),
                                 face.getX() + face.getWidth() * 0.5f, face.getY() + face.getHeight() * 0.7f, false);
        g.setGradientFill (gl); g.fillPath (refl);
    }
    g.setColour (juce::Colours::black.withAlpha (0.6f)); g.drawRoundedRectangle (face, 8, 1);
}

void Meter::paintNeedle (juce::Graphics& g, juce::Rectangle<float> f, juce::Colour ink, juce::Colour needleCol)
{
    const float sx = f.getWidth() / 476.0f;
    const auto pivot = juce::Point<float> (f.getCentreX(), f.getY() + 318 * sx);
    auto rot = [&] (float deg, float r) { const float a = juce::degreesToRadians (deg); return juce::Point<float> (pivot.x + r * std::sin (a), pivot.y - r * std::cos (a)); };
    const float R0 = (318 - 84) * sx, R1 = (318 - 104) * sx, Rm = (318 - 92) * sx, Rn = (318 - 74 + 6) * sx;
    auto bloomLine = [&] (juce::Line<float> l, float th)
    {
        g.setColour (ink.withAlpha (0.22f)); g.drawLine (l, th + 3);
        g.setColour (ink); g.drawLine (l, th);
    };
    const char* nums[] = { "0", "4", "8", "12", "16", "20" };
    for (int i = 0; i < 6; ++i)
    {
        const float a = -48 + 19.2f * (float) i;
        bloomLine ({ rot (a, R0), rot (a, R1) }, 2.4f * sx);
        // the numbers, turned with the scale
        juce::Graphics::ScopedSaveState ss (g);
        const auto p = rot (a, Rn);
        g.addTransform (juce::AffineTransform::rotation (juce::degreesToRadians (a), p.x, p.y));
        lnf.glowText (g, nums[i], juce::Rectangle<float> (p.x - 30, p.y - 16 * sx, 60, 22 * sx), lnf.font (22 * sx, 500), juce::Justification::centred, ink);
    }
    for (int i = 0; i < 5; ++i) { const float a = -38.4f + 19.2f * (float) i; bloomLine ({ rot (a, Rm), rot (a, R1) }, 1.4f * sx); }
    lnf.glowText (g, "dB", juce::Rectangle<float> (f.getCentreX() - 40, f.getY() + 162 * sx, 80, 22 * sx), lnf.font (18 * sx, 700), juce::Justification::centred, ink);
    lnf.glowText (g, "COMPRESSION", juce::Rectangle<float> (f.getCentreX() - 120, f.getY() + 186 * sx, 240, 20 * sx),
                  lnf.font (15 * sx, 600).withExtraKerningFactor (0.17f), juce::Justification::centred, ink);
    // the needle
    const float a = -48 + 96 * juce::jlimit (-0.03f, 1.05f, needleDb / 20.0f);
    const auto tip = rot (a, (318 - 88) * sx), base = rot (a, (318 - 250) * sx);
    g.setColour (needleCol.withAlpha (0.25f)); g.drawLine ({ base, tip }, 6 * sx);
    g.setColour (needleCol); g.drawLine ({ base, tip }, 2.6f * sx);
}

void Meter::paintMap (juce::Graphics& g, juce::Rectangle<float> f, juce::Colour ink, juce::Colour needleCol)
{
    const float sx = f.getWidth() / 476.0f;
    const auto plot = juce::Rectangle<float> (f.getX() + 16 * sx, f.getY() + 54 * sx, f.getWidth() - 32 * sx, f.getHeight() - 70 * sx);
    auto& e = proc.engine;
    const int n = e.mapMax.load() + 1;
    lnf.glowText (g, "SONG MAP  -  GAIN REDUCTION", juce::Rectangle<float> (f.getX() + 16 * sx, f.getY() + 8 * sx, 300 * sx, 20 * sx),
                  lnf.font (13 * sx, 600).withExtraKerningFactor (0.18f), juce::Justification::centredLeft, ink);
    const float target = proc.apvts.getRawParameterValue ("target")->load();
    lnf.glowText (g, "TARGET " + juce::String (target, 1) + " dB", juce::Rectangle<float> (f.getRight() - 216 * sx, f.getY() + 8 * sx, 200 * sx, 20 * sx),
                  lnf.font (13 * sx, 600), juce::Justification::centredRight, ink);
    // the scale: 0 .. 6 dB, or deeper when the song compresses more
    float deepest = target;
    for (int i = 0; i < n; ++i) if (e.mapSet[(size_t) i].load()) deepest = juce::jmax (deepest, -e.map[(size_t) i].load());
    const float dbSpan = juce::jmax (6.0f, 2.0f * std::ceil (deepest * 1.1f / 2.0f));
    const int stepDb = dbSpan > 12 ? 4 : 2;
    auto yOf = [&] (float grDb) { return plot.getY() + plot.getHeight() * juce::jlimit (0.0f, 1.0f, -grDb / dbSpan); };
    // the scale and the target line
    g.setFont (lnf.font (11 * sx, 500));
    for (int d = 0; d <= (int) dbSpan; d += stepDb)
    {
        g.setColour (ink.withAlpha (0.12f)); g.drawHorizontalLine ((int) yOf ((float) -d), plot.getX(), plot.getRight());
        g.setColour (ink.withAlpha (0.7f)); g.drawText (juce::String (d), juce::Rectangle<float> (plot.getRight() - 20, yOf ((float) -d) - 7, 20, 14), juce::Justification::centredRight);
    }
    {
        juce::Path t; t.startNewSubPath (plot.getX(), yOf (-target)); t.lineTo (plot.getRight(), yOf (-target));
        const float dash[] = { 5 * sx, 5 * sx }; juce::Path d; juce::PathStrokeType (1.2f).createDashedStroke (d, t, dash, 2);
        g.setColour (ink.withAlpha (0.75f)); g.fillPath (d);
    }
    if (n < 2)
    {
        lnf.glowText (g, "PLAY YOUR SONG: THE MAP DRAWS ITSELF", plot, lnf.font (15 * sx, 600).withExtraKerningFactor (0.1f), juce::Justification::centred, ink.withAlpha (0.8f));
        return;
    }
    // the gain reduction through the song, and its sections (where the average jumps)
    std::vector<float> v ((size_t) n, 0.0f); std::vector<bool> has ((size_t) n, false);
    for (int i = 0; i < n; ++i) { has[(size_t) i] = e.mapSet[(size_t) i].load(); v[(size_t) i] = e.map[(size_t) i].load(); }
    juce::Path p; bool started = false;
    juce::Path fill; fill.startNewSubPath (plot.getX(), plot.getY());
    const int cols = juce::jmax (2, (int) plot.getWidth());
    std::vector<float> colGr ((size_t) cols, 0.0f); std::vector<bool> colHas ((size_t) cols, false);
    for (int c = 0; c < cols; ++c)
    {
        const int i0 = c * n / cols, i1 = juce::jmax (i0 + 1, (c + 1) * n / cols);
        float sum = 0; int cnt = 0;
        for (int i = i0; i < i1 && i < n; ++i) if (has[(size_t) i]) { sum += v[(size_t) i]; ++cnt; }
        if (cnt) { colGr[(size_t) c] = sum / (float) cnt; colHas[(size_t) c] = true; }
    }
    for (int c = 0; c < cols; ++c)
    {
        if (! colHas[(size_t) c]) { started = false; continue; }
        const float x = plot.getX() + (float) c, y = yOf (colGr[(size_t) c]);
        if (! started) { p.startNewSubPath (x, y); started = true; } else p.lineTo (x, y);
        fill.lineTo (x, y);
    }
    fill.lineTo (plot.getRight(), plot.getY()); fill.closeSubPath();
    g.setColour (ink.withAlpha (0.1f)); g.fillPath (fill);
    g.setColour (needleCol.withAlpha (0.25f)); g.strokePath (p, juce::PathStrokeType (5 * sx));
    g.setColour (needleCol); g.strokePath (p, juce::PathStrokeType (2.0f * sx));
    // sections: a 4 s average that moves by more than 1 dB
    {
        const int win = 40; int lastCut = 0, sec = 1;
        auto avg = [&] (int a, int b) { float s = 0; int c = 0; for (int i = juce::jmax (0, a); i < juce::jmin (n, b); ++i) if (has[(size_t) i]) { s += v[(size_t) i]; ++c; } return c ? s / (float) c : 0.0f; };
        g.setFont (lnf.font (11 * sx, 600));
        auto label = [&] (int at, int num)
        {
            const float x = plot.getX() + plot.getWidth() * (float) at / (float) n;
            g.setColour (ink.withAlpha (0.85f)); g.drawText (juce::String (num), juce::Rectangle<float> (x + 4, f.getY() + 32 * sx, 30, 14), juce::Justification::centredLeft);
        };
        label (0, sec);
        for (int i = win; i < n - win; i += 5)
            if (i - lastCut > 2 * win && std::abs (avg (i - win, i) - avg (i, i + win)) > 1.0f)
            {
                const float x = plot.getX() + plot.getWidth() * (float) i / (float) n;
                for (float yy = f.getY() + 30 * sx; yy < plot.getBottom(); yy += 6) { g.setColour (ink.withAlpha (0.3f)); g.drawVerticalLine ((int) x, yy, yy + 2); }
                lastCut = i; label (i, ++sec);
            }
    }
    // the playhead
    const int now = e.mapNow.load();
    if (now >= 0)
    {
        const float x = plot.getX() + plot.getWidth() * (float) now / (float) n;
        g.setColour (needleCol.withAlpha (0.8f)); g.drawVerticalLine ((int) x, f.getY() + 30 * sx, plot.getBottom());
    }
}

// ---------------------------------------------------------------- small parts
void PresetDisplay::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    SolidLookAndFeel::vfdWindow (g, r);
    auto t = r.reduced (14, 0);
    SolidLookAndFeel::glowText (g, juce::String (idx).paddedLeft ('0', 2), t.removeFromRight (30), lnf.display (20), juce::Justification::centredRight, sc::vfdDim);
    float h = 25;                                               // long names: a smaller size, so they fit
    while (h > 17 && lnf.display (h).getStringWidthFloat (name) > t.getWidth()) h -= 1;
    SolidLookAndFeel::glowText (g, name, t, lnf.display (h), juce::Justification::centredLeft);
}

void Readout::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    SolidLookAndFeel::vfdWindow (g, r);
    auto t = r.reduced (12, 6);
    const auto lr = juce::Rectangle<float> (r.getRight() - 24, r.getCentreY() - 6, 12, 12);
    if (on) { g.setColour (lamp.withAlpha (0.35f)); g.fillEllipse (lr.expanded (4)); }
    juce::ColourGradient lg (on ? lamp.brighter (0.8f) : juce::Colour (0xff4a3a2a), lr.getX() + 3, lr.getY() + 3, on ? lamp.darker (0.3f) : juce::Colour (0xff2a2018), lr.getRight(), lr.getBottom(), true);
    g.setGradientFill (lg); g.fillEllipse (lr);
    g.setFont (lnf.font (11, 700).withExtraKerningFactor (0.22f)); g.setColour (sc::vfdDim);
    g.drawText (label, t.removeFromTop (14), juce::Justification::centredLeft, false);
    SolidLookAndFeel::glowText (g, value, t, lnf.display (26), juce::Justification::centredLeft);
}

// ---------------------------------------------------------------- the UI
SolidUI::SolidUI (SolidProcessor& p) : proc (p)
{
    setLookAndFeel (&lnf);
    plate = sc::img (BinaryData::plate_jpg, BinaryData::plate_jpgSize);
    juce::PropertiesFile::Options o; o.applicationName = "Settings"; o.filenameSuffix = ".xml"; o.folderName = "Noise Division/SOLID"; o.osxLibrarySubFolder = "Application Support";
    settings = std::make_unique<juce::PropertiesFile> (o);

    addAndMakeVisible (meter); addAndMakeVisible (display); addAndMakeVisible (punch); addAndMakeVisible (pump);
    meter.showMap = settings->getBoolValue ("map", false);
    display.setTooltip ("The preset. Click for the list, to save your own or to delete one of yours. The arrows step through them.");
    display.onClick = [this] { showPresetMenu(); };
    for (auto* b : { &prevBtn, &nextBtn, &abBtn, &undoBtn, &deltaBtn, &osBtn, &helpBtn, &lessBtn, &moreBtn, &tempoBtn })
    { b->getProperties().set ("fh", 13.0); addAndMakeVisible (*b); }
    prevBtn.getProperties().set ("fh", 17.0); nextBtn.getProperties().set ("fh", 17.0); lessBtn.getProperties().set ("fh", 17.0); moreBtn.getProperties().set ("fh", 17.0);
    prevBtn.onClick = [this] { stepPreset (-1); }; nextBtn.onClick = [this] { stepPreset (1); };
    prevBtn.setTooltip ("The previous preset."); nextBtn.setTooltip ("The next preset.");
    abBtn.setTooltip ("A / B: two settings to compare. Click to switch; right-click to copy this one to the other.");
    abBtn.onClick = [this]
    {
        if (juce::ModifierKeys::currentModifiers.isPopupMenu())
        {
            juce::PopupMenu m; m.addItem (1, lastAb == 1 ? "Copy B to A" : "Copy A to B");
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (abBtn), [this] (int r) { if (r == 1) proc.copyToOther(); });
            return;
        }
        proc.toggleAB();
    };
    undoBtn.setTooltip ("UNDO the last change. Right-click: redo.");
    undoBtn.onClick = [this] { if (juce::ModifierKeys::currentModifiers.isPopupMenu()) proc.undo.redo(); else proc.undo.undo(); };
    deltaBtn.getProperties().set ("lamp", true);
    deltaBtn.setTooltip ("DELTA: hear only what the compressor takes away. Useful to hear what the attack and release are doing.");
    deltaBtn.onClick = [this] { setParam ("delta", param ("delta") > 0.5f ? 0.0f : 1.0f); };
    osBtn.setTooltip ("OVERSAMPLING for ANALOG and PEAK CLIP: OFF, 2x or 4x. Higher is cleaner (no aliasing) and costs a little CPU and latency.");
    osBtn.onClick = [this] { setParam ("os", (float) ((juce::roundToInt (param ("os")) + 1) % 3)); };
    helpBtn.setTooltip ("Help is on: hover over anything to see what it does. Click to turn the pop-ups off.");
    helpBtn.onClick = [this] { setHelp (! helpBtn.getToggleState()); };

    // the meter's two views
    for (auto* b : { &needleBtn, &mapBtn }) { b->getProperties().set ("kind", "seg"); b->getProperties().set ("fh", 13.0); addAndMakeVisible (*b); }
    needleBtn.onClick = [this] { meter.showMap = false; settings->setValue ("map", false); refresh(); };
    mapBtn.onClick = [this] { meter.showMap = true; settings->setValue ("map", true); refresh(); };
    needleBtn.setTooltip ("The needle: how much it is compressing now.");
    mapBtn.setTooltip ("SONG MAP: the gain reduction through the whole song, drawn as it plays, with the TARGET line. Right-click it to clear.");
    meter.setTooltip ("The gain reduction. The glow follows ANTI-PUMP: warm when clean, amber at the edge, red when the compression pumps audibly.");
    punch.setTooltip ("PUNCH: how much less the hits stand out than before (the peak-to-loudness change, over the last 10 s). "
                      "Under 1 dB the punch is there; over 2 dB it's getting flat.");
    pump.setTooltip ("ANTI-PUMP: watches the gain for audible breathing on sustained sounds. Click: OFF, WARN (the lamp and the meter glow) "
                     "or FIX (with AUTO release, lengthens the release just enough to stop it).");
    pump.onClick = [this] { setParam ("antipump", (float) ((juce::roundToInt (param ("antipump")) + 1) % 3)); };

    // AUTO release flavours, TEMPO, TARGET, LEARN
    const char* flavTips[] = { "CLASSIC: the console's AUTO release: quick after short peaks, slow after long loud parts.",
                               "SMOOTH: leans on the slow part, for masters and gentle glue.",
                               "PUNCH: quick back after the hits, still slow on sustained parts. For drum buses." };
    for (int i = 0; i < 3; ++i)
    {
        flav[i].getProperties().set ("kind", "seg"); flav[i].getProperties().set ("fh", 13.0); addAndMakeVisible (flav[i]);
        flav[i].setTooltip (flavTips[i]);
        flav[i].onClick = [this, i] { setParam ("flavour", (float) i); };
    }
    tempoBtn.getProperties().set ("lamp", true);
    tempoBtn.setTooltip ("TEMPO: the release rounded to your song's note lengths, so the gain is back up before the next beat.");
    tempoBtn.onClick = [this] { setParam ("tempo", param ("tempo") > 0.5f ? 0.0f : 1.0f); };
    lessBtn.onClick = [this] { setParam ("target", juce::jmax (0.5f, param ("target") - 0.5f)); };
    moreBtn.onClick = [this] { setParam ("target", juce::jmin (8.0f, param ("target") + 0.5f)); };
    lessBtn.setTooltip ("TARGET: less."); moreBtn.setTooltip ("TARGET: more.");
    learnBtn.getProperties().set ("kind", "square");
    addAndMakeVisible (learnBtn);
    learnBtn.setTooltip ("LEARN: press, play the loudest part (or the whole song), press again. THRESHOLD is set so the loudest part gets the TARGET gain reduction.");
    learnBtn.onClick = [this] { proc.learnToggle(); };

    inBtn.getProperties().set ("kind", "in"); addAndMakeVisible (inBtn);
    inBtn.setTooltip ("IN: switch SOLID in and out. Out, the sound passes through untouched, at the same latency, so you can compare fairly.");
    inBtn.onClick = [this] { setParam ("power", param ("power") > 0.5f ? 0.0f : 1.0f); };

    // knobs
    addKnob ("threshold", "THRESHOLD", {}, "-15|+15", "THRESHOLD: lower it for more compression. For the mix bus, a few dB of gain reduction on the loudest parts is the classic glue.");
    addKnob ("ratio", "RATIO", "1.5|2|4|10", {}, "RATIO: 1.5 and 2 for gentle glue with a very soft knee, 4 for control, 10 to catch everything.");
    addKnob ("attack", "ATTACK", ".1|.3|1|3|10|30", {}, "ATTACK in ms. 30 lets the transients through (punch); 0.1 catches them (smooth, dense).");
    addKnob ("release", "RELEASE", ".1|.3|.6|1.2|AUTO", {}, "RELEASE in seconds, or AUTO: quick after short peaks, slow after long loud parts. AUTO is the classic choice.");
    addKnob ("makeup", "MAKEUP", {}, "-5|+15", "MAKEUP: gain after the compressor. With LUFS MATCH on, this is on top of the automatic level match.");
    addKnob ("range", "RANGE", {}, "1|OFF", "RANGE: the most it will ever compress. Glue that can't turn into squash.");
    addKnob ("scHpf", "SC HPF", {}, "OFF|250", "SIDECHAIN HPF: the low end stops driving the compressor, so the kick and bass don't pump the mix.");
    addKnob ("mix", "MIX", {}, "DRY|WET", "MIX: parallel compression. Below 100 %, the uncompressed sound is blended back in, perfectly aligned.");

    // the square switches
    addSwitch ("link", "LINK", "LINK: both channels compressed the same (the louder one decides). Off: each side on its own.");
    addSwitch ("ms", "M / S", "M / S: the middle and the sides compressed separately: glue the centre, keep the width open.");
    addSwitch ("analog", "ANALOG", "ANALOG: OFF, ON (a little VCA colour, more as it compresses) or ON + NOISE (with a faint hiss). Click to step through.");
    addSwitch ("lufs", "LUFS MATCH", "LUFS MATCH: the output stays as loud as the input (measured as LUFS), so IN / OUT and A / B judge the sound, not the level.");
    addSwitch ("tone", "TONE LOCK", "TONE LOCK: compression changes the tonal balance a little. This measures it and gently corrects it, so only the dynamics change.");
    addSwitch ("extsc", "EXT SC", "EXT SC: the compressor listens to the external sidechain input (set it up in your DAW).");
    addSwitch ("peakclip", "PEAK CLIP", "PEAK CLIP: a smooth clipper after the compressor that catches the peaks it lets through. Oversampled.");
    addSwitch ("lookahead", "LOOKAHEAD", "LOOKAHEAD: the compressor sees 2 ms ahead, so even the first transient is caught. Adds 2 ms of latency.");
    addSwitch ("mixlock", "MIX LOCK", "MIX LOCK: presets don't change MIX.");

    setHelp (settings->getBoolValue ("help", false));
    setSize (kW, kH);
    refresh();
    startTimerHz (30);
}

SolidUI::~SolidUI() { stopTimer(); tips.reset(); setLookAndFeel (nullptr); }

void SolidUI::setParam (const juce::String& id, float v)
{
    if (auto* p = proc.apvts.getParameter (id)) { p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (v)); p->endChangeGesture(); }
    refresh();
}

void SolidUI::addKnob (const juce::String& id, const juce::String& name, const juce::String& steps, const juce::String& ends, const juce::String& tip)
{
    auto* k = knobs.add (new Knob());
    k->id = id; k->name = name;
    k->s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k->s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    k->s.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    k->s.getProperties().set ("steps", steps); k->s.getProperties().set ("ends", ends); k->s.getProperties().set ("d", 88.0);
    k->s.setTooltip (tip);
    k->s.pixelsForRange = steps.isNotEmpty() ? 160.0f : 500.0f;
    k->s.doubleClickResets = true;
    addAndMakeVisible (k->s);
    k->a = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, k->s);
    auto* prm = proc.apvts.getParameter (id);
    k->s.setDefault (prm->convertFrom0to1 (prm->getDefaultValue()));
    k->s.onValueChange = [this] { repaint(); };
}

void SolidUI::addSwitch (const juce::String& id, const juce::String& label, const juce::String& tip)
{
    auto* w = switches.add (new Switch());
    w->id = id; w->label = label;
    w->b.getProperties().set ("kind", "square");
    w->b.setTooltip (tip);
    w->b.onClick = [this, w]
    {
        if (w->id == "analog") setParam ("analog", (float) ((juce::roundToInt (param ("analog")) + 1) % 3));
        else setParam (w->id, param (w->id) > 0.5f ? 0.0f : 1.0f);
    };
    addAndMakeVisible (w->b);
}

void SolidUI::refresh()
{
    for (auto* w : switches)
    {
        const float v = param (w->id);
        w->b.setToggleState (v > 0.5f, juce::dontSendNotification);
        if (w->id == "extsc") w->b.setEnabled (proc.hasExtSc.load() || v > 0.5f);
    }
    needleBtn.setToggleState (! meter.showMap, juce::dontSendNotification); mapBtn.setToggleState (meter.showMap, juce::dontSendNotification);
    const int fl = juce::roundToInt (param ("flavour")); const bool autoRel = juce::roundToInt (param ("release")) == 4;
    for (int i = 0; i < 3; ++i) { flav[i].setToggleState (i == fl, juce::dontSendNotification); flav[i].setEnabled (autoRel); }
    tempoBtn.setToggleState (param ("tempo") > 0.5f, juce::dontSendNotification);
    deltaBtn.setToggleState (param ("delta") > 0.5f, juce::dontSendNotification);
    const int os = juce::roundToInt (param ("os")); osBtn.setButtonText (os == 0 ? "OS OFF" : (os == 1 ? "OS 2x" : "OS 4x"));
    inBtn.setToggleState (param ("power") > 0.5f, juce::dontSendNotification);
    repaint();
}

void SolidUI::setHelp (bool on)
{
    helpBtn.setToggleState (on, juce::dontSendNotification);
    tips = on ? std::make_unique<juce::TooltipWindow> (this, 500) : nullptr;
    if (tips) tips->setLookAndFeel (&lnf);
    settings->setValue ("help", on);
}

void SolidUI::stepPreset (int d)
{
    const auto all = PresetManager::getAllNames();
    if (all.isEmpty()) return;
    const int i = all.indexOf (proc.presets.getCurrentName());
    proc.presets.load (all[((i < 0 ? 0 : i + d) % all.size() + all.size()) % all.size()]);
    refresh();
}

void SolidUI::showPresetMenu()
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
    juce::Component::SafePointer<SolidUI> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (display), [safe, fac, mine, cur] (int r)
    {
        if (safe == nullptr || r <= 0) return;
        if (r < 1000)
        {
            juce::StringArray all (fac); all.addArray (mine);
            if (r - 1 < all.size()) safe->proc.presets.load (all[r - 1]);
            safe->refresh();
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

void SolidUI::timerCallback()
{
    meter.update (1.0f / 30.0f);
    auto& e = proc.engine;
    const float pd = e.punchOut.load();
    punch.set ((pd >= -0.05f ? "0.0" : juce::String (pd, 1)) + " dB", pd < -2.0f ? juce::Colour (0xffff5a48) : juce::Colour (0xffffb547), true);
    const int mode = juce::roundToInt (param ("antipump"));
    const float m = e.pumpOut.load();
    if (mode == 0) pump.set ("OFF", juce::Colour (0xff8d8271), false);
    else
    {
        const juce::String st = m < 1.0f ? "CLEAN" : (m < 2.0f ? "EDGE" : "PUMPING");
        pump.set (st + (mode == 2 ? "  FIX" : ""), m < 1.0f ? juce::Colour (0xffffb547) : (m < 2.0f ? juce::Colour (0xffff9a3c) : juce::Colour (0xffff5a48)), true);
    }
    // one undo step per gesture
    if (! juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown()) proc.undo.beginNewTransaction();
    undoBtn.setEnabled (proc.undo.canUndo());
    const auto name = proc.presets.getCurrentName();
    const auto all = PresetManager::getAllNames();
    display.set (name, all.indexOf (name) + 1);
    if (proc.abSlot() != lastAb) { lastAb = proc.abSlot(); abBtn.setButtonText (lastAb == 1 ? "B" : "A"); }
    // LEARN blinks while it listens
    if (++frame % 12 == 0) learnBlink = ! learnBlink;
    learnBtn.setToggleState (proc.isLearning() && learnBlink, juce::dontSendNotification);
    if (frame % 6 == 0) refresh();
}

void SolidUI::resized()
{
    // header, right-aligned to x = 1160
    int x = 501;
    auto place = [&] (juce::Component& c, int w) { c.setBounds (x, 30, w, 44); x += w + 7; };
    place (prevBtn, 36); place (display, 250); place (nextBtn, 36); place (abBtn, 56); place (undoBtn, 64); place (deltaBtn, 74); place (osBtn, 62); place (helpBtn, 40);
    meter.setBounds (kMeter);
    needleBtn.setBounds (40, 424, 84, 54); mapBtn.setBounds (124, 424, 84, 54);
    punch.setBounds (220, 424, 154, 54); pump.setBounds (386, 424, 154, 54);
    // the six switches under the meter
    for (int i = 0; i < 6; ++i) switches[i]->b.setBounds (40 + (int) (i * 83.3f) + 10, 494, 64, 64);
    // auto release row
    for (int i = 0; i < 3; ++i) flav[i].setBounds (142 + i * 96, 600, 96, 40);
    tempoBtn.setBounds (440, 598, 100, 44);
    // target row
    lessBtn.setBounds (142, 664, 36, 44); moreBtn.setBounds (392, 664, 36, 44);
    learnBtn.setBounds (448, 656, 84, 60);
    // knobs
    const int kx[4] = { 560, 710, 860, 1010 };
    for (int i = 0; i < knobs.size(); ++i) knobs[i]->s.setBounds (kx[i % 4], i < 4 ? 108 : 344, 150, 160);
    // lower switches and IN
    const int lx[3] = { 597, 740, 883 };
    for (int i = 0; i < 3; ++i) switches[6 + i]->b.setBounds (lx[i], 584, 72, 72);
    inBtn.setBounds (1035, 560, 100, 100);
}

void SolidUI::paint (juce::Graphics& g)
{
    g.drawImage (plate, getLocalBounds().toFloat());
    // the light of the lit buttons, spilling onto the panel in their own rounded shape
    auto lit = [&] (juce::Button& b, float inset, float corner, juce::Colour c, float strength, int radius)
    {
        if (b.isVisible() && b.getToggleState())
            SolidLookAndFeel::glow (g, b.getBounds().toFloat().reduced (inset), corner, c, strength, radius);
    };
    for (auto* w : switches) lit (w->b, 6, 8, juce::Colour (0xffe8913d), 0.85f, 18);
    lit (learnBtn, 6, 8, juce::Colour (0xffe8913d), 0.85f, 18);
    lit (inBtn, 8, 10, juce::Colour (0xffff5a3c), 0.95f, 26);
    // header: SOLID, a red jewel, the subtitles
    lnf.raised (g, "SOLID", { 40, 18, 290, 68 }, lnf.font (58, 700), juce::Justification::centredLeft, 0.26f, juce::Colour (0xff8a8077), juce::Colour (0xff3a332c), juce::Colour (0xff15110e), 1.0f);
    {
        const juce::Rectangle<float> j (318, 30, 13, 13);
        g.setColour (juce::Colour (0x80501e0a)); g.fillEllipse (j.translated (0, 2));
        juce::ColourGradient jg (juce::Colour (0xffffd0c6), j.getX() + 4, j.getY() + 3, juce::Colour (0xff6e150b), j.getRight(), j.getBottom(), true);
        jg.addColour (0.3, juce::Colour (0xffe65a48)); jg.addColour (0.7, sc::red);
        g.setGradientFill (jg); g.fillEllipse (j);
    }
    lnf.raisedSoft (g, "BUS COMPRESSOR", { 340, 36, 160, 18 }, lnf.font (14, 700), juce::Justification::centredLeft, 0.3f);
    lnf.raised (g, "NOISE DIVISION", { 340, 56, 160, 16 }, lnf.font (12, 600), juce::Justification::centredLeft, 0.3f,
                juce::Colour (0xffc2b5a2), juce::Colour (0xff8b7f6d), juce::Colour (0xff64584a), 0.7f);
    g.setColour (sc::ink.withAlpha (0.45f)); g.drawHorizontalLine (96, 40, 1160);
    g.setColour (juce::Colours::white.withAlpha (0.6f)); g.drawHorizontalLine (97, 40, 1160);

    // the switches' labels
    for (auto* w : switches)
    {
        auto r = w->b.getBounds().toFloat();
        juce::String t = w->label;
        if (w->id == "analog") { const int a = juce::roundToInt (param ("analog")); if (a == 2) t = "ANALOG + N"; }
        lnf.raised (g, t, { r.getCentreX() - 60, r.getBottom() + 2, 120, 16 }, lnf.font (w->id == "peakclip" || w->id == "lookahead" || w->id == "mixlock" ? 13.0f : 12.0f, 700),
                    juce::Justification::centred, 0.12f);
    }
    // AUTO REL and TARGET rows
    lnf.raisedSoft (g, "AUTO REL", { 40, 600, 100, 40 }, lnf.font (13, 700), juce::Justification::centredLeft, 0.18f);
    lnf.raisedSoft (g, "TARGET GR", { 40, 664, 100, 44 }, lnf.font (13, 700), juce::Justification::centredLeft, 0.18f);
    {
        const juce::Rectangle<float> t (186, 664, 198, 44);
        SolidLookAndFeel::vfdWindow (g, t);
        SolidLookAndFeel::glowText (g, juce::String (param ("target"), 1) + " dB", t.reduced (12, 0), lnf.display (25), juce::Justification::centredLeft);
        SolidLookAndFeel::glowText (g, proc.isLearning() ? "LISTENING" : "LOUDEST PART", t.reduced (12, 0), lnf.display (18), juce::Justification::centredRight, sc::vfdDim);
    }
    lnf.raised (g, "LEARN", { 448, 712, 84, 16 }, lnf.font (12, 700), juce::Justification::centred, 0.14f);
    // knob labels and values
    for (auto* k : knobs)
    {
        const auto r = k->s.getBounds().toFloat();
        lnf.raised (g, k->name, { r.getX(), r.getY() + 162, r.getWidth(), 20 }, lnf.font (15, 700), juce::Justification::centred, 0.2f);
        auto* prm = proc.apvts.getParameter (k->id);
        lnf.raisedRed (g, prm->getCurrentValueAsText(), { r.getX(), r.getY() + 184, r.getWidth(), 22 }, lnf.display (21), juce::Justification::centred, 0.02f);
    }
    lnf.raised (g, "POWER", { 1035, 666, 100, 20 }, lnf.font (15, 700), juce::Justification::centred, 0.2f);
}
