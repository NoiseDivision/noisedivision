#include "PluginEditor.h"

using namespace fvc;

namespace
{
// kTempArea: the knob, its label and the WARMTH / SATURATION / DISTORTION row under it (all repainted together)
const juce::Rectangle<int> kTempArea { 730, 128, 370, 322 };
const juce::Rectangle<int> kScreen { 30, 136, 640, 330 }, kTemp { 790, 132, 250, 250 }, kPanel { 30, 568, 850, 168 }, kMeters { 896, 568, 234, 168 };
constexpr int kColW = 135, kColX = 48;

float toDb (float g) { return juce::Decibels::gainToDecibels (g, -100.0f); }
}

//==============================================================================
void FeverScreen::update (float levelIn)
{
    level = levelIn > level ? levelIn : level + (levelIn - level) * 0.08f;
    const auto s = proc.currentSettings();
    const float g = juce::Decibels::decibelsToGain (fv::driveDb (s));
    fv::harmonics (s.style, g * juce::jmax (0.3f, level), harm);
    repaint();
}

juce::Rectangle<float> FeverScreen::plotArea (juce::Rectangle<float> r)
{
    const auto in = r.reduced (6.0f);
    return { in.getX() + 34, in.getY() + 30, in.getWidth() - 68, in.getHeight() - 30 - 104 };
}
juce::Rectangle<float> FeverScreen::stripArea (juce::Rectangle<float> r)
{
    const auto in = r.reduced (6.0f);
    return { in.getX() + 34, in.getBottom() - 66, in.getWidth() - 68, 50 };
}

void FeverScreen::paint (juce::Graphics& g)
{
    const auto s = proc.currentSettings();
    auto r = getLocalBounds().toFloat();
    // the chrome bezel
    {
        juce::ColourGradient bez (juce::Colour (0xffe9ecff), r.getX(), r.getY(), juce::Colour (0xff2c1a4d), r.getRight(), r.getBottom(), false);
        bez.addColour (0.35, juce::Colour (0xff6e6a9c)); bez.addColour (0.5, juce::Colour (0xff1c1433)); bez.addColour (0.7, juce::Colour (0xffc06bd0));
        g.setGradientFill (bez); g.fillRoundedRectangle (r, 14.0f);
    }
    const auto in = r.reduced (6.0f);
    juce::Path clip; clip.addRoundedRectangle (in, 10.0f);
    g.saveState();
    g.reduceClipRegion (clip);
    {
        juce::ColourGradient bg (juce::Colour (0xff1b0b3a), in.getCentreX(), in.getY() + in.getHeight() * 0.4f, juce::Colour (0xff07030f), in.getX(), in.getBottom(), true);
        g.setGradientFill (bg); g.fillRect (in);
    }
    const auto plot = plotArea (r);
    g.setColour (cyan.withAlpha (0.12f));
    for (int i = 0; i <= 8; ++i) g.drawVerticalLine ((int) (plot.getX() + plot.getWidth() * i / 8), plot.getY(), plot.getBottom());
    for (int i = 0; i <= 4; ++i) g.drawHorizontalLine ((int) (plot.getY() + plot.getHeight() * i / 4), plot.getX(), plot.getRight());
    {
        juce::Path d; d.startNewSubPath (plot.getBottomLeft()); d.lineTo (plot.getTopRight());
        juce::Path dashed; const float dl[] = { 6.0f, 6.0f };
        juce::PathStrokeType (1.5f).createDashedStroke (dashed, d, dl, 2);
        g.setColour (dim.withAlpha (0.5f)); g.fillPath (dashed);
    }
    // the curve: the input (full scale, before TEMPERATURE) against what comes out, normalised to the plot
    const float gain = juce::Decibels::decibelsToGain (fv::driveDb (s));
    const float norm = juce::jmax (std::abs (fv::curve (s.style, gain)), std::abs (fv::curve (s.style, -gain)), 1e-6f);
    auto at = [&] (float u) { return juce::Point<float> (plot.getCentreX() + u * plot.getWidth() * 0.5f, plot.getCentreY() - fv::curve (s.style, u * gain) / norm * plot.getHeight() * 0.5f); };
    juce::Path c;
    for (int i = 0; i <= 160; ++i) { const auto p = at (-1.0f + 2.0f * i / 160.0f); if (i == 0) c.startNewSubPath (p); else c.lineTo (p); }
    FeverLookAndFeel::neon (g, c, pink, 3.0f, 1.6f);
    g.setColour (juce::Colour (0xffffd3f3));
    g.strokePath (c, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    if (level > 0.0005f)
    {
        const auto p = at (juce::jmin (1.0f, level));
        g.setColour (cyan.withAlpha (0.3f)); g.fillEllipse (juce::Rectangle<float> (22, 22).withCentre (p));
        g.setColour (cyan); g.fillEllipse (juce::Rectangle<float> (12, 12).withCentre (p));
    }
    // what the heat adds: harmonics 2..10, bottom right
    {
        auto hb = juce::Rectangle<float> (plot.getRight() - 196, plot.getBottom() - 62, 188, 54);
        g.setColour (juce::Colour (0xc0070310)); g.fillRoundedRectangle (hb.expanded (8, 6), 6.0f);
        g.setFont (lnf.value (10.0f)); g.setColour (dim);
        g.drawText ("WHAT THE HEAT ADDS", hb.removeFromTop (12), juce::Justification::centredLeft);
        hb.removeFromTop (4);
        const float bw = hb.getWidth() / 9.0f;
        for (int h = 2; h <= 10; ++h)
        {
            const float v = juce::jlimit (0.0f, 1.0f, (harm[(size_t) h - 1] + 80.0f) / 80.0f);
            auto bar = juce::Rectangle<float> (hb.getX() + (h - 2) * bw + 2, hb.getBottom() - 10 - (hb.getHeight() - 12) * v, bw - 4, (hb.getHeight() - 12) * v);
            const auto col = (h % 2 == 0) ? cyan : pink;
            g.setColour (col.withAlpha (0.25f)); g.fillRect (bar.expanded (2, 0));
            g.setColour (col); g.fillRect (bar);
            g.setColour (dim.withAlpha (0.8f)); g.setFont (lnf.value (9.0f));
            g.drawText (juce::String (h), juce::Rectangle<float> (hb.getX() + (h - 2) * bw, hb.getBottom() - 10, bw, 10), juce::Justification::centred);
        }
    }
    // labels
    g.setFont (lnf.value (12.5f));
    g.setColour (cyan);
    g.drawText (juce::String::fromUTF8 ("TRANSFER \xc2\xb7 ") + fv::styleName (s.style) + juce::String::fromUTF8 (" \xc2\xb7 +") + juce::String (fv::driveDb (s) - fv::kBaseDb, 1) + " dB",
                juce::Rectangle<float> (in.getX() + 16, in.getY() + 8, 360, 18), juce::Justification::centredLeft);
    auto hd = [&] (int h) { const float v = harm[(size_t) h - 1]; return v < -99.0f ? juce::String ("NONE") : juce::String (juce::roundToInt (v)) + " dB"; };
    g.setColour (pinkSoft);
    g.drawText ("2ND " + hd (2) + juce::String::fromUTF8 (" \xc2\xb7 3RD ") + hd (3), juce::Rectangle<float> (in.getRight() - 296, in.getY() + 8, 280, 18), juce::Justification::centredRight);

    // the strip: EQ before / after the heat, and the HEAT BAND
    {
        const auto st = stripArea (r);
        auto fx = [&] (float f) { return st.getX() + st.getWidth() * std::log (f / 20.0f) / std::log (1000.0f); };
        const float lo = s.bandLo > fv::kBandMin + 0.5f ? s.bandLo : fv::kBandMin, hi = s.bandHi < fv::kBandMax - 0.5f ? s.bandHi : fv::kBandMax;
        const bool limited = lo > fv::kBandMin || hi < fv::kBandMax;
        g.setColour (juce::Colour (0xc0070310)); g.fillRoundedRectangle (st.expanded (6, 16).withTrimmedBottom (-2), 6.0f);
        // the heated band glows; outside it is clean
        const auto heat = juce::Rectangle<float> (fx (lo), st.getY(), fx (hi) - fx (lo), st.getHeight());
        {
            juce::ColourGradient hg (pink.withAlpha (0.26f), 0, heat.getY(), pink.withAlpha (0.06f), 0, heat.getBottom(), false);
            g.setGradientFill (hg); g.fillRect (heat);
        }
        if (limited)
        {
            g.setColour (cyan.withAlpha (0.05f));
            g.fillRect (st.withRight (heat.getX())); g.fillRect (st.withLeft (heat.getRight()));
            g.setFont (lnf.value (9.0f)); g.setColour (cyan.withAlpha (0.7f));
            if (heat.getX() - st.getX() > 46) g.drawText ("CLEAN", st.withRight (heat.getX()), juce::Justification::centred);
            if (st.getRight() - heat.getRight() > 46) g.drawText ("CLEAN", st.withLeft (heat.getRight()), juce::Justification::centred);
        }
        g.setColour (cyan.withAlpha (0.12f));
        for (float f : { 100.0f, 1000.0f, 10000.0f }) g.drawVerticalLine ((int) fx (f), st.getY(), st.getBottom());
        // 0 dB, and the EQ: LOW CUT (+BUMP), TILT, HIGH CUT. +-12 dB over the strip's height
        const float mid = st.getCentreY();
        {
            juce::Path z; z.startNewSubPath (st.getX(), mid); z.lineTo (st.getRight(), mid);
            juce::Path dz; const float dl[] = { 4.0f, 4.0f }; juce::PathStrokeType (1.0f).createDashedStroke (dz, z, dl, 2);
            g.setColour (dim.withAlpha (0.45f)); g.fillPath (dz);
        }
        // +-6 dB over the strip's height, so TILT's slope reads clearly; the area to 0 dB is shaded
        juce::Path eq, area;
        area.startNewSubPath (st.getX(), mid);
        for (int i = 0; i <= 120; ++i)
        {
            const float f = 20.0f * std::pow (1000.0f, (float) i / 120.0f);
            const float y = mid - juce::jlimit (-1.0f, 1.0f, fv::responseDb (s, f) / 6.0f) * st.getHeight() * 0.5f;
            if (i == 0) eq.startNewSubPath (st.getX(), y); else eq.lineTo (fx (f), y);
            area.lineTo (fx (f), y);
        }
        area.lineTo (st.getRight(), mid); area.closeSubPath();
        g.setColour (cyan.withAlpha (0.14f)); g.fillPath (area);
        FeverLookAndFeel::neon (g, eq, cyan, 2.0f, 0.9f);
        if (std::abs (s.tiltDb) > 0.05f)
        {   // DARK and BRIGHT at the ends, on the side that's up
            g.setFont (lnf.value (8.5f)); g.setColour (cyan.withAlpha (0.8f));
            const bool bright = s.tiltDb > 0;
            g.drawText (bright ? "BRIGHT" : "DARK", juce::Rectangle<float> (st.getRight() - 64, st.getY() + 2, 60, 10), juce::Justification::centredRight);
            g.drawText (bright ? "DARK" : "BRIGHT", juce::Rectangle<float> (st.getX() + 4, st.getBottom() - 12, 60, 10), juce::Justification::centredLeft);
        }
        // the labels: what the EQ does (TILT first), and the band
        g.setFont (lnf.value (10.0f));
        const float t = s.tiltDb;
        juce::String eqText = std::abs (t) < 0.05f ? juce::String ("TILT 0") : "TILT " + juce::String (t > 0 ? "+" : "") + juce::String (t, 1) + " dB " + (t > 0 ? "BRIGHT" : "DARK");
        if (s.lowCut > 10.5f) eqText << juce::String::fromUTF8 (" \xc2\xb7 LOW CUT ") << juce::String (juce::roundToInt (s.lowCut));
        if (s.highCut < 21000.0f) eqText << juce::String::fromUTF8 (" \xc2\xb7 HIGH CUT ") << (s.highCut >= 1000 ? juce::String (s.highCut / 1000.0f, 1) + "k" : juce::String (juce::roundToInt (s.highCut)));
        g.setColour (cyan);
        g.drawText ("EQ  " + eqText, juce::Rectangle<float> (st.getX(), st.getY() - 15, st.getWidth() * 0.62f, 13), juce::Justification::centredLeft);
        auto fz = [] (float f) { return f >= 1000 ? juce::String (f / 1000.0f, f >= 10000 ? 0 : 1) + "k" : juce::String (juce::roundToInt (f)); };
        g.setColour (pinkSoft);
        g.drawText (limited ? "HEAT " + fz (lo) + juce::String::fromUTF8 (" \xe2\x80\x93 ") + fz (hi) + " Hz" : juce::String ("HEAT: EVERYTHING"),
                    juce::Rectangle<float> (st.getX() + st.getWidth() * 0.62f, st.getY() - 15, st.getWidth() * 0.38f, 13), juce::Justification::centredRight);
        g.setFont (lnf.value (8.5f)); g.setColour (dim.withAlpha (0.7f));
        const char* fl[] = { "20", "100", "1k", "10k", "20k" }; const float fv2[] = { 20, 100, 1000, 10000, 20000 };
        for (int i = 0; i < 5; ++i)
            g.drawText (fl[i], juce::Rectangle<float> (fx (fv2[i]) - (i == 0 ? 0.0f : (i == 4 ? 30.0f : 15.0f)), st.getBottom() + 1, 30, 10),
                        i == 0 ? juce::Justification::centredLeft : (i == 4 ? juce::Justification::centredRight : juce::Justification::centred));
    }

    // scanlines, cached at the screen's pixel scale
    const float sc = g.getInternalContext().getPhysicalPixelScaleFactor();
    if (scan.isNull() || std::abs (sc - scanScale) > 0.01f)
    {
        scanScale = sc;
        scan = juce::Image (juce::Image::ARGB, juce::jmax (1, (int) (in.getWidth() * sc)), juce::jmax (1, (int) (in.getHeight() * sc)), true, juce::SoftwareImageType());
        juce::Graphics sg (scan);
        sg.setColour (juce::Colours::black.withAlpha (0.22f));
        for (float y = 0; y < scan.getHeight(); y += 3.0f * sc) sg.fillRect (0.0f, y, (float) scan.getWidth(), sc);
    }
    g.setOpacity (1.0f);
    g.drawImage (scan, in);
    g.restoreState();
}

//==============================================================================
FeverUI::FeverUI (FeverProcessor& p) : proc (p)
{
    setLookAndFeel (&lnf);
    logo = juce::ImageCache::getFromMemory (BinaryData::fever_logo_png, BinaryData::fever_logo_pngSize);
    juce::PropertiesFile::Options o; o.applicationName = "Settings"; o.filenameSuffix = ".xml"; o.folderName = "Noise Division/FEVER";
    o.osxLibrarySubFolder = "Application Support";
    settings = std::make_unique<juce::PropertiesFile> (o);

    addAndMakeVisible (screen);
    screen.setTooltip ("The screen: the circuit's curve at this TEMPERATURE (the dashed line is clean). The dot is your signal. "
                       "Right: the harmonics the heat adds, even in cyan, odd in pink. Bottom: the EQ (LOW CUT, TILT, HIGH CUT) and the HEAT BAND.");

    // HEAT BAND: two handles over the strip; the slider works in the parameters' 0..1 (a log frequency axis)
    band.setSliderStyle (juce::Slider::TwoValueHorizontal);
    band.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    band.setRange (0.0, 1.0, 0.0);
    band.setMinAndMaxValues (0.0, 1.0, juce::dontSendNotification);
    band.setTooltip ("HEAT BAND: only the frequencies between the two handles get the heat. Below and above pass clean: "
                     "drag the left one up to keep the sub clean, the right one down to keep the top clean. Double-click: everything.");
    addAndMakeVisible (band);
    {
        auto* lo = proc.apvts.getParameter ("bandlo"); auto* hi = proc.apvts.getParameter ("bandhi");
        bandLoA = std::make_unique<juce::ParameterAttachment> (*lo, [this, lo] (float v) { band.setMinValue (lo->convertTo0to1 (v), juce::dontSendNotification, true); screen.repaint(); });
        bandHiA = std::make_unique<juce::ParameterAttachment> (*hi, [this, hi] (float v) { band.setMaxValue (hi->convertTo0to1 (v), juce::dontSendNotification, true); screen.repaint(); });
        bandLoA->sendInitialUpdate(); bandHiA->sendInitialUpdate();
        band.onDragStart = [this] { bandLoA->beginGesture(); bandHiA->beginGesture(); };
        band.onDragEnd = [this] { bandLoA->endGesture(); bandHiA->endGesture(); };
        band.onDoubleClick = [this] { bandLoA->setValueAsCompleteGesture (fv::kBandMin); bandHiA->setValueAsCompleteGesture (fv::kBandMax); };
        band.onValueChange = [this, lo, hi]
        {
            bandLoA->setValueAsPartOfGesture (lo->convertFrom0to1 ((float) band.getMinValue()));
            bandHiA->setValueAsPartOfGesture (hi->convertFrom0to1 ((float) band.getMaxValue()));
            screen.repaint();
        };
    }

    auto knob = [this] (Knob& k, const char* id, const char* name, const char* ring, const char* tip)
    {
        k.id = id; k.name = name;
        k.s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        k.s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        k.s.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        k.s.getProperties().set ("ring", ring);
        k.s.setTooltip (tip);
        k.s.setPopupDisplayEnabled (false, false, nullptr);
        addAndMakeVisible (k.s);
        k.a = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, k.s);
        k.s.setDoubleClickReturnValue (true, proc.apvts.getParameterRange (id).convertFrom0to1 (proc.apvts.getParameter (id)->getDefaultValue()));
        // the value under each knob is painted by the window: repaint it when the knob moves (from the mouse or the host)
        k.s.onValueChange = [this] { repaint (kPanel); repaint (kTempArea); screen.repaint(); };
    };
    knob (temp, "temp", "TEMPERATURE", "big", "TEMPERATURE: how much heat. Up to about 60 % it's warmth: a few harmonics, the sound stays clean. From there it saturates, and near 100 % it distorts. With AUTO on, the level stays put: you hear the colour change, not the volume.");
    temp.s.getProperties().set ("big", true);
    knob (lowcut, "lowcut", "LOW CUT", "cyan", "LOW CUT: takes lows out before the heat, so the bass doesn't get flabby. All the way down is off.");
    knob (tilt, "tilt", "TILT", "cyan", "TILT: darker or brighter before the heat. It changes which part of the sound saturates first.");
    knob (highcut, "highcut", "HIGH CUT", "pink", "HIGH CUT: tames the fizz after the heat. All the way up is off.");
    knob (mix, "mix", "MIX", "pink", "MIX: blend in the dry signal for parallel saturation. The hits keep their snap.");
    knob (output, "output", "OUTPUT", "pink", "OUTPUT: the final level.");

    auto toggle = [this] (juce::TextButton& b, const char* kind, const char* ring, const char* tip)
    {
        b.getProperties().set ("kind", kind); b.getProperties().set ("ring", ring);
        b.setClickingTogglesState (true); b.setTooltip (tip);
        addAndMakeVisible (b);
    };
    toggle (bump, "led", "cyan", "BUMP: a few dB of boost right at the LOW CUT frequency, like tape's head bump.");
    toggle (steep, "led", "pink", "STEEP: HIGH CUT at 30 dB per octave instead of 6. Around 4 to 5 kHz it sounds like a guitar speaker.");
    toggle (autoBtn, "led", "pink", "AUTO: keeps the level the same as what went in, whatever the TEMPERATURE. Turn it off to drive the level too.");
    bumpA = std::make_unique<juce::ButtonParameterAttachment> (*proc.apvts.getParameter ("bump"), bump);
    steepA = std::make_unique<juce::ButtonParameterAttachment> (*proc.apvts.getParameter ("steep"), steep);
    autoA = std::make_unique<juce::ButtonParameterAttachment> (*proc.apvts.getParameter ("auto"), autoBtn);

    const char* styleTips[] = {
        "TAPE: smooth and warm, like a tape machine's electronics. The top softens as you push it. The safe choice for almost anything.",
        "IRON: a transformer. The lows saturate first and get heavier; the top stays open. Great on buses and drums.",
        "GERM: a germanium transistor stage. Weighty lows, focused mids, a softer rough edge. Tames harsh, bright sounds.",
        "TRIODE: a triode valve. Rich even harmonics; loud hits bloom. Thickens snares, vocals and anything thin.",
        "PENTODE: a pentode valve. A harder edge and odd harmonics: helps bass and synths cut through." };
    for (int i = 0; i < fv::kStyles; ++i)
    {
        auto& b = styleBtns[i];
        b.setButtonText (fv::styleName (i));
        b.getProperties().set ("kind", "radio"); b.getProperties().set ("num", juce::String (i + 1));
        b.setTooltip (styleTips[i]);
        b.onClick = [this, i] { if (styleA) styleA->setValueAsCompleteGesture ((float) i); };
        addAndMakeVisible (b);
    }
    styleA = std::make_unique<juce::ParameterAttachment> (*proc.apvts.getParameter ("style"),
        [this] (float v) { for (int i = 0; i < fv::kStyles; ++i) styleBtns[i].setToggleState (juce::roundToInt (v) == i, juce::dontSendNotification); screen.repaint(); });
    styleA->sendInitialUpdate();

    const char* chanNames[] = { "STEREO", "M / S", "MID" };
    const char* chanTips[] = { "STEREO: left and right, each through the circuit.",
                               "M / S: the middle and the sides, each through the circuit.",
                               "MID: only the middle gets the heat. The sides stay clean, so the stereo image doesn't get smeared." };
    for (int i = 0; i < 3; ++i)
    {
        auto& b = chanBtns[i];
        b.setButtonText (chanNames[i]); b.getProperties().set ("kind", "mini"); b.setTooltip (chanTips[i]);
        b.onClick = [this, i] { if (chanA) chanA->setValueAsCompleteGesture ((float) i); };
        addAndMakeVisible (b);
    }
    chanA = std::make_unique<juce::ParameterAttachment> (*proc.apvts.getParameter ("channels"),
        [this] (float v) { for (int i = 0; i < 3; ++i) chanBtns[i].setToggleState (juce::roundToInt (v) == i, juce::dontSendNotification); });
    chanA->sendInitialUpdate();

    // ---- header
    addAndMakeVisible (presetBox);
    presetBox.setTooltip ("Presets: pick one, or step through them with the arrows. SAVE keeps your own.");
    presetBox.onChange = [this]
    {
        const auto name = presetBox.getText();
        if (name.isNotEmpty() && name != proc.presets.getCurrentName()) proc.presets.load (name);
    };
    for (auto* b : { &prevBtn, &nextBtn, &abBtn, &deltaBtn, &osBtn, &saveBtn, &helpBtn }) addAndMakeVisible (*b);
    prevBtn.onClick = [this] { stepPreset (-1); };
    nextBtn.onClick = [this] { stepPreset (1); };
    prevBtn.setTooltip ("The previous preset."); nextBtn.setTooltip ("The next preset.");
    abBtn.setTooltip ("A / B: two settings to compare. Click to switch; right-click to copy this one to the other.");
    abBtn.onClick = [this]
    {
        if (juce::ModifierKeys::currentModifiers.isPopupMenu())
        {
            juce::PopupMenu m; m.addItem (1, abBtn.getToggleState() ? "Copy B to A" : "Copy A to B");
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (abBtn), [this] (int r) { if (r == 1) proc.copyToOther(); });
            return;
        }
        proc.toggleAB();
    };
    deltaBtn.setClickingTogglesState (true);
    deltaBtn.setTooltip ("DELTA: hear only what FEVER adds: the harmonics, without the original.");
    deltaA = std::make_unique<juce::ButtonParameterAttachment> (*proc.apvts.getParameter ("delta"), deltaBtn);
    osBtn.setTooltip ("Oversampling: 2x is lightest, 8x is cleanest when TEMPERATURE is high. 4x is the default.");
    osBtn.onClick = [this] { showOsMenu(); };
    osA = std::make_unique<juce::ParameterAttachment> (*proc.apvts.getParameter ("os"),
        [this] (float v) { osBtn.setButtonText (juce::String (2 << juce::jlimit (0, 2, juce::roundToInt (v))) + "x"); });
    osA->sendInitialUpdate();
    saveBtn.setTooltip ("Save your settings as a preset, or delete one of yours.");
    saveBtn.onClick = [this] { showSaveMenu(); };
    helpBtn.setTooltip ("Help is on: hover over anything to see what it does. Click to turn the pop-ups off.");
    helpBtn.onClick = [this] { setHelp (! helpBtn.getToggleState()); };
    setHelp (settings->getBoolValue ("help", false));

    refreshPresets();
    setSize (kW, kH);
    startTimerHz (30);
}

FeverUI::~FeverUI()
{
    stopTimer();
    tips.reset();
    setLookAndFeel (nullptr);
}

void FeverUI::setHelp (bool on)
{
    helpBtn.setToggleState (on, juce::dontSendNotification);
    tips = on ? std::make_unique<juce::TooltipWindow> (this, 500) : nullptr;
    if (tips) tips->setLookAndFeel (&lnf);
    settings->setValue ("help", on);
}

void FeverUI::refreshPresets()
{
    presetBox.clear (juce::dontSendNotification);
    int id = 1;
    for (const auto& n : PresetManager::getFactoryNames()) presetBox.addItem (n, id++);
    const auto mine = PresetManager::getUserNames();
    if (! mine.isEmpty())
    {
        presetBox.addSeparator();
        presetBox.addSectionHeading ("YOURS");
        for (const auto& n : mine) presetBox.addItem (n, id++);
    }
    lastPreset = proc.presets.getCurrentName();
    presetBox.setText (lastPreset, juce::dontSendNotification);
}

void FeverUI::stepPreset (int d)
{
    const auto all = PresetManager::getAllNames();
    if (all.isEmpty()) return;
    const int i = all.indexOf (proc.presets.getCurrentName());
    const int n = ((i < 0 ? 0 : i + d) % all.size() + all.size()) % all.size();
    proc.presets.load (all[n]);
}

void FeverUI::showOsMenu()
{
    juce::PopupMenu m;
    const int cur = juce::roundToInt (proc.apvts.getRawParameterValue ("os")->load());
    m.addSectionHeader ("OVERSAMPLING");
    m.addItem (1, "2x: lightest on the CPU", true, cur == 0);
    m.addItem (2, "4x: the default", true, cur == 1);
    m.addItem (3, "8x: cleanest when driven hard", true, cur == 2);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (osBtn), [this] (int r) { if (r > 0 && osA) osA->setValueAsCompleteGesture ((float) (r - 1)); });
}

void FeverUI::showSaveMenu()
{
    const auto cur = proc.presets.getCurrentName();
    juce::PopupMenu m;
    m.addItem (1, "Save as a new preset...");
    m.addItem (2, "Delete \"" + cur + "\"", ! PresetManager::isFactory (cur) && PresetManager::getUserNames().contains (cur));
    m.addSeparator();
    m.addItem (3, "Show the presets folder");
    juce::Component::SafePointer<FeverUI> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (saveBtn), [safe, cur] (int r)
    {
        if (safe == nullptr) return;
        if (r == 1)
        {
            safe->dialog = std::make_unique<juce::AlertWindow> ("SAVE PRESET", "A name for your preset:", juce::MessageBoxIconType::NoIcon, safe.getComponent());
            safe->dialog->setLookAndFeel (&safe->lnf);
            safe->dialog->addTextEditor ("name", PresetManager::isFactory (cur) ? juce::String() : cur);
            safe->dialog->addButton ("SAVE", 1, juce::KeyPress (juce::KeyPress::returnKey));
            safe->dialog->addButton ("CANCEL", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            safe->dialog->enterModalState (true, juce::ModalCallbackFunction::create ([safe] (int res)
            {
                if (safe == nullptr || safe->dialog == nullptr) return;
                if (res == 1) { safe->proc.presets.save (safe->dialog->getTextEditorContents ("name")); safe->refreshPresets(); }
                safe->dialog.reset();
            }), false);
        }
        else if (r == 2) { safe->proc.presets.remove (cur); safe->refreshPresets(); }
        else if (r == 3) { PresetManager::getUserDir().createDirectory(); PresetManager::getUserDir().startAsProcess(); }
    });
}

void FeverUI::timerCallback()
{
    const float in = proc.inPeak.exchange (0.0f), out = proc.outPeak.exchange (0.0f);
    const float dt = 1.0f / 30.0f;
    auto meter = [dt] (float& v, float& hold, int& holdT, float db)
    {
        v = db > v ? db : std::max (db, v - 24.0f * dt);
        if (db >= hold) { hold = db; holdT = 30; } else if (--holdT < 0) hold = std::max (-100.0f, hold - 30.0f * dt);
    };
    meter (inDb, inHold, holdIn, toDb (in));
    meter (outDb, outHold, holdOut, toDb (out));
    levelIn = in;
    screen.update (in);
    repaint (kMeters);

    if (proc.presets.getCurrentName() != lastPreset) refreshPresets();
    if (proc.abSlot() != lastAb) { lastAb = proc.abSlot(); abBtn.setToggleState (lastAb == 1, juce::dontSendNotification); abBtn.setButtonText (lastAb == 1 ? "B" : "A"); }
}

void FeverUI::resized()
{
    screen.setBounds (kScreen);
    temp.s.setBounds (kTemp);
    band.setBounds (FeverScreen::stripArea (kScreen.toFloat().withPosition (0, 0)).translated ((float) kScreen.getX(), (float) kScreen.getY())
                        .expanded (8.0f, 0.0f).getSmallestIntegerContainer());
    const float w = (1100.0f - 4 * 12.0f) / 5.0f;
    for (int i = 0; i < fv::kStyles; ++i) styleBtns[i].setBounds (juce::roundToInt (30 + i * (w + 12)), 488, juce::roundToInt (w), 50);

    Knob* ks[] = { &lowcut, &tilt, &highcut, &mix, &output };
    for (int i = 0; i < 5; ++i) ks[i]->s.setBounds (kColX + i * kColW + (kColW - 84) / 2, 578, 84, 84);
    bump.setBounds (kColX + 0 * kColW, 702, kColW, 20);
    steep.setBounds (kColX + 2 * kColW, 702, kColW, 20);
    autoBtn.setBounds (kColX + 4 * kColW, 702, kColW, 20);
    for (int i = 0; i < 3; ++i) chanBtns[i].setBounds (kColX + 5 * kColW + 12, 590 + i * 32, kColW - 24, 26);

    prevBtn.setBounds (808, 26, 30, 30);
    presetBox.setBounds (846, 26, 250, 30);
    nextBtn.setBounds (1104, 26, 30, 30);
    abBtn.setBounds (858, 66, 48, 26);
    deltaBtn.setBounds (914, 66, 66, 26);
    osBtn.setBounds (988, 66, 40, 26);
    saveBtn.setBounds (1036, 66, 62, 26);
    helpBtn.setBounds (1106, 66, 28, 26);
}

void FeverUI::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    {
        juce::ColourGradient bgr (juce::Colour (0xff1a0f33), r.getCentreX(), 0, juce::Colour (0xff06040d), r.getCentreX(), r.getBottom() * 1.1f, true);
        bgr.addColour (0.55, bg);
        g.setGradientFill (bgr); g.fillRect (r);
    }
    // header
    {
        juce::ColourGradient hg (juce::Colour (0xff0d0820), 0, 0, bgDeep, 0, 110, false);
        g.setGradientFill (hg); g.fillRect (0.0f, 0.0f, r.getWidth(), 110.0f);
        if (logo.isValid())
        {
            const float lw = 430.0f, lh = lw * (float) logo.getHeight() / (float) logo.getWidth();
            g.setOpacity (1.0f);
            g.drawImage (logo, juce::Rectangle<float> (12.0f, 55.0f - lh * 0.5f, lw, lh), juce::RectanglePlacement::centred);
        }
        juce::ColourGradient ng (cyan, 0, 0, pink, r.getWidth(), 0, false); ng.addColour (0.5, violet);
        for (int i = 3; i >= 1; --i) { g.setGradientFill (ng); g.setOpacity (0.12f); g.fillRect (0.0f, 110.0f - (float) i * 2, r.getWidth(), 3.0f + (float) i * 4); }
        g.setOpacity (1.0f); g.setGradientFill (ng); g.fillRect (0.0f, 110.0f, r.getWidth(), 3.0f);
    }
    // TEMPERATURE label
    g.setColour (text); g.setFont (lnf.label (19.0f));
    g.drawText ("TEMPERATURE", juce::Rectangle<int> (kTemp.getX() - 40, 384, kTemp.getWidth() + 80, 26), juce::Justification::centred);
    {   // what this much heat does: WARMTH, SATURATION, DISTORTION
        const float t = (float) temp.s.getValue();
        const char* zones[] = { "WARMTH", "SATURATION", "DISTORTION" };
        const int z = t < 60.0f ? 0 : (t < 85.0f ? 1 : 2);
        const float zw = 110.0f, x0 = (float) kTemp.getCentreX() - zw * 1.5f;
        g.setFont (lnf.value (11.0f));
        for (int i = 0; i < 3; ++i)
        {
            const auto zr = juce::Rectangle<float> (x0 + zw * (float) i, 418.0f, zw - 6.0f, 24.0f);
            const auto col = i == 0 ? cyan : (i == 1 ? violet : pink);
            g.setColour (i == z ? col.withAlpha (0.18f) : juce::Colour (0x00000000)); g.fillRoundedRectangle (zr, 4.0f);
            g.setColour (i == z ? col : line2); g.drawRoundedRectangle (zr.reduced (0.5f), 4.0f, 1.0f);
            g.setColour (i == z ? col : dim.withAlpha (0.6f)); g.drawText (zones[i], zr, juce::Justification::centred);
        }
    }

    // the bottom panel and the meters' panel
    for (auto p : { kPanel, kMeters })
    {
        g.setColour (juce::Colour (0xcc0b0718)); g.fillRoundedRectangle (p.toFloat(), 12.0f);
        g.setColour (line); g.drawRoundedRectangle (p.toFloat().reduced (0.5f), 12.0f, 1.0f);
    }
    Knob* ks[] = { &lowcut, &tilt, &highcut, &mix, &output };
    for (int i = 0; i < 5; ++i)
    {
        const auto col = juce::Rectangle<int> (kColX + i * kColW, 0, kColW, 0);
        g.setColour (text); g.setFont (lnf.label (13.0f));
        g.drawText (ks[i]->name, col.getX(), 662, col.getWidth(), 18, juce::Justification::centred);
        g.setColour (dim); g.setFont (lnf.value (11.0f));
        g.drawText (ks[i]->s.getTextFromValue (ks[i]->s.getValue()), col.getX(), 681, col.getWidth(), 16, juce::Justification::centred);
    }
    g.setColour (text); g.setFont (lnf.label (13.0f));
    g.drawText ("CHANNELS", kColX + 5 * kColW, 690, kColW, 18, juce::Justification::centred);
}

void FeverUI::paintOverChildren (juce::Graphics& g)
{
    // meters: LED segments, IN and OUT
    const auto m = kMeters.toFloat();
    auto column = [&] (float x, float db, float hold, const juce::String& name, juce::Colour labelCol)
    {
        constexpr int n = 12;
        for (int i = 0; i < n; ++i)
        {
            const float segDb = -48.0f + 48.0f * (float) i / (n - 1);        // the level a segment lights at
            const auto seg = juce::Rectangle<float> (x, m.getBottom() - 40 - (float) i * 10.0f, 30, 7);
            const bool lit = db >= segDb - 0.01f || (hold > segDb - 2.0f && hold < segDb + 2.0f);
            const auto c = i >= n - 1 ? pink : cyan.interpolatedWith (violet, (float) i / (n - 2)).interpolatedWith (pink, i > n - 4 ? 0.5f : 0.0f);
            g.setColour (lit ? c : juce::Colour (0xff2a1d4a));
            g.fillRoundedRectangle (seg, 2.0f);
            if (lit && i >= n - 2) { g.setColour (c.withAlpha (0.3f)); g.fillRoundedRectangle (seg.expanded (2), 3.0f); }
        }
        g.setColour (labelCol); g.setFont (lnf.label (12.0f));
        g.drawText (name, juce::Rectangle<float> (x - 10, m.getBottom() - 28, 50, 16), juce::Justification::centred);
        g.setFont (lnf.value (10.5f)); g.setColour (dim);
        g.drawText (db < -60 ? juce::String ("-inf") : juce::String (db, 1), juce::Rectangle<float> (x - 14, m.getBottom() - 16, 58, 12), juce::Justification::centred);
    };
    column (m.getX() + 64, inDb, inHold, "IN", dim);
    column (m.getX() + 140, outDb, outHold, "OUT", pinkSoft);
}

//==============================================================================
