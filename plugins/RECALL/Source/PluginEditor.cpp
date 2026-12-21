#include "PluginEditor.h"
#include "BinaryData.h"

namespace recall_ui
{
static const juce::Colour kBg (11, 13, 15), kPanel (20, 23, 27), kLine (48, 54, 62), kText (226, 228, 232), kDim (132, 140, 150), kPaper (242, 227, 198);

Look::Look()
{
    bold = juce::Typeface::createSystemTypefaceFor (BinaryData::BarlowCondensedBold_ttf, BinaryData::BarlowCondensedBold_ttfSize);
    semi = juce::Typeface::createSystemTypefaceFor (BinaryData::BarlowCondensedSemiBold_ttf, BinaryData::BarlowCondensedSemiBold_ttfSize);
    mono = juce::Typeface::createSystemTypefaceFor (BinaryData::IBMPlexMonoRegular_ttf, BinaryData::IBMPlexMonoRegular_ttfSize);
    monoBold = juce::Typeface::createSystemTypefaceFor (BinaryData::IBMPlexMonoSemiBold_ttf, BinaryData::IBMPlexMonoSemiBold_ttfSize);
    setColour (juce::Slider::textBoxTextColourId, kText); setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack); setColour (juce::Label::textColourId, kDim);
    setColour (juce::ComboBox::textColourId, kText); setColour (juce::ComboBox::backgroundColourId, kPanel); setColour (juce::ComboBox::outlineColourId, kLine);
    setColour (juce::PopupMenu::backgroundColourId, kPanel); setColour (juce::PopupMenu::textColourId, kText);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, kPaper); setColour (juce::PopupMenu::highlightedTextColourId, kBg);
    setColour (juce::TextEditor::textColourId, kText); setColour (juce::TextEditor::backgroundColourId, kPanel);
}
juce::Font Look::barlow (float h, bool heavy) const { return juce::Font (juce::FontOptions (heavy ? bold : semi).withHeight (h)); }
juce::Font Look::plex (float h, bool heavy) const { return juce::Font (juce::FontOptions (heavy ? monoBold : mono).withHeight (h)); }

void Look::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s)
{
    const auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
    const float r = juce::jmin (b.getWidth(), b.getHeight()) * 0.5f, cx = b.getCentreX(), cy = b.getCentreY(), a = a0 + pos * (a1 - a0);
    juce::Path track; track.addCentredArc (cx, cy, r - 3, r - 3, 0, a0, a1, true); g.setColour (kLine); g.strokePath (track, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    const bool bipolar = s.getMinimum() < 0; const float from = bipolar ? a0 + 0.5f * (a1 - a0) : a0;
    juce::Path val; val.addCentredArc (cx, cy, r - 3, r - 3, 0, juce::jmin (from, a), juce::jmax (from, a), true); g.setColour (s.isEnabled() ? kPaper : kDim);
    g.strokePath (val, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (kPanel.brighter (0.08f)); g.fillEllipse (cx - r + 9, cy - r + 9, 2 * (r - 9), 2 * (r - 9));
    g.setColour (kText); juce::Path tick; tick.addRoundedRectangle (-1.5f, -(r - 10), 3.0f, (r - 10) * 0.55f, 1.5f); g.fillPath (tick, juce::AffineTransform::rotation (a).translated (cx, cy));
}
void Look::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    const auto r = b.getLocalBounds().toFloat().reduced (1.0f); const bool on = b.getToggleState() || down;
    g.setColour (on ? kPaper : (over ? kPanel.brighter (0.12f) : kPanel)); g.fillRoundedRectangle (r, 5.0f);
    g.setColour (on ? kPaper : kLine); g.drawRoundedRectangle (r, 5.0f, 1.0f);
}
void Look::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool down)
{
    g.setFont (barlow (17.0f)); g.setColour ((b.getToggleState() || down) ? kBg : (b.isEnabled() ? kText : kDim));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (4, 0), juce::Justification::centred, 1);
}
juce::String Look::shortPresetName (const juce::String& text)
{
    const int colon = text.indexOf (": "); if (colon <= 0) return text;
    const auto group = text.substring (0, colon + 1);
    for (int i = 0; i < recall::kNumPresets; ++i) if (juce::String (recall::kPresets[i].name).startsWith (group)) return text.substring (colon + 2);
    return text;                                                             // (a name of the user's own with a colon in it stays whole)
}
void Look::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator, bool isActive, bool isHighlighted, bool isTicked, bool hasSubMenu,
                              const juce::String& text, const juce::String& shortcut, const juce::Drawable* icon, const juce::Colour* textColour)
{
    juce::LookAndFeel_V4::drawPopupMenuItem (g, area, isSeparator, isActive, isHighlighted, isTicked, hasSubMenu, shortPresetName (text), shortcut, icon, textColour);
}
void Look::getIdealPopupMenuItemSize (const juce::String& text, bool isSeparator, int standardHeight, int& idealWidth, int& idealHeight)
{
    juce::LookAndFeel_V4::getIdealPopupMenuItemSize (shortPresetName (text), isSeparator, standardHeight, idealWidth, idealHeight);
    if (! isSeparator) idealHeight = 22;
}
void Look::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&)
{
    const auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (1.0f); g.setColour (kPanel); g.fillRoundedRectangle (r, 5.0f); g.setColour (kLine); g.drawRoundedRectangle (r, 5.0f, 1.0f);
    juce::Path p; p.addTriangle ((float) w - 20, (float) h * 0.42f, (float) w - 10, (float) h * 0.42f, (float) w - 15, (float) h * 0.62f); g.setColour (kDim); g.fillPath (p);
}

// ---------------------------------------------------------------------------------------------- the strip
struct StyleLook { juce::Colour paper, aged, ink; };
static StyleLook styleLook (int s)
{
    switch (s)
    {
        case recall::kStudio:   return { { 246, 238, 224 }, { 232, 216, 190 }, { 40, 34, 30 } };
        case recall::kLoop:     return { { 236, 216, 178 }, { 176, 138, 88 },  { 58, 38, 22 } };
        case recall::kBucket:   return { { 96, 112, 134 },  { 38, 46, 60 },    { 214, 226, 242 } };
        case recall::kEnsemble: return { { 196, 230, 222 }, { 120, 170, 164 }, { 20, 60, 58 } };
        case recall::kRack:     return { { 18, 30, 22 },    { 12, 18, 14 },    { 120, 255, 160 } };
        case recall::kDust:     return { { 220, 200, 226 }, { 150, 132, 160 }, { 60, 30, 70 } };
        case recall::kDiffuse:  return { { 228, 234, 246 }, { 196, 206, 228 }, { 50, 60, 90 } };
        default:                return { { 238, 240, 242 }, { 226, 228, 232 }, { 26, 28, 32 } };
    }
}

juce::Rectangle<float> Strip::photoBounds (int n) const
{
    const float w = (float) getWidth(), h = (float) getHeight(), pw = 104.0f, ph = 128.0f, x0 = 26.0f, per = (w - 2 * x0 - pw) / 6.2f;
    const float swing = proc.apvts.getRawParameterValue ("swing")->load() * 0.01f; const bool pp = proc.apvts.getRawParameterValue ("pingpong")->load() > 0.5f;
    const float pos = n == 0 ? 0.0f : (float) n + ((n & 1) ? swing : 0.0f);
    float y = (h - ph) * 0.5f - 6.0f; if (pp && n > 0) y += (n & 1) ? -16.0f : 16.0f;
    if (n > 0 && full()) y += rep (n, "pan") * 0.16f;                      // its own pan: left is up, right is down
    return { x0 + pos * per, y, pw, ph };
}

void Strip::drawPhoto (juce::Graphics& g, int n, float level, int style) const
{
    const auto sl = styleLook (style); const float age = n == 0 ? 0.0f : juce::jlimit (0.0f, 1.0f, (float) n / 6.0f);
    auto b = photoBounds (n); const float fade = n == 0 ? 1.0f : juce::jlimit (0.10f, 1.0f, 1.0f + juce::Decibels::gainToDecibels (juce::jmax (level, 1.0e-4f)) / 42.0f);
    const float cut = n == 0 ? 0.0f : juce::jlimit (0.0f, 1.0f, -proc.clearNow.load() / 9.0f);      // CLEAR is ducking: the copies dim
    const bool own = n > 0 && full(), muted = own && rep (n, "mute") > 0.5f; const float ownDb = own ? rep (n, "gain") : 0.0f;
    const float alpha = muted ? 0.16f : juce::jlimit (0.10f, 1.0f, (inspecting() ? 0.86f : fade * (1.0f - 0.55f * cut)) + ownDb / 42.0f);   // in INSPECT every copy is shown as clearly as it is played
    juce::Graphics::ScopedSaveState save (g);
    const float tilt = n == 0 ? 0.0f : ((n & 1) ? -0.035f : 0.04f) * (0.5f + age);
    g.addTransform (juce::AffineTransform::rotation (tilt, b.getCentreX(), b.getCentreY()));
    g.setOpacity (alpha);
    g.setColour ((n == 0 ? juce::Colour (238, 240, 242) : sl.paper.interpolatedWith (sl.aged, age)).withAlpha (alpha)); g.fillRoundedRectangle (b, 4.0f);
    auto pic = b.reduced (7.0f).withTrimmedBottom (20.0f);
    g.setColour ((n == 0 ? juce::Colour (26, 28, 32) : sl.ink).withAlpha (0.10f * alpha)); g.fillRect (pic);

    // the picture: the snapshot of the sound, aged
    float v[kPoints]; for (int i = 0; i < kPoints; ++i) v[i] = haveShot ? shot[i] : 0.35f * std::sin (i * 0.42f) * std::exp (-i * 0.03f);
    if (n > 0)
    {
        int smooth = 0; if (style == recall::kLoop) smooth = n; if (style == recall::kBucket) smooth = 2 * n; if (style == recall::kStudio) smooth = n / 2; if (style == recall::kDiffuse) smooth = 3 * n; if (style == recall::kEnsemble) smooth = n;
        for (int k = 0; k < smooth; ++k) { float prev = v[0]; for (int i = 1; i < kPoints - 1; ++i) { const float cur = v[i]; v[i] = 0.25f * prev + 0.5f * cur + 0.25f * v[i + 1]; prev = cur; } }
        if (style == recall::kDust) { const int blk = 2 + n / 2; for (int i = 0; i < kPoints; ++i) v[i] = std::round (v[i - i % blk] * 5.0f) / 5.0f; }
        if (style == recall::kRack) for (int i = 0; i < kPoints; ++i) v[i] = std::round (v[i] * 14.0f) / 14.0f;
        const float amp = juce::jlimit (0.15f, 1.0f, fade); for (auto& x : v) x *= amp;
        if ((n & 1) && proc.apvts.getRawParameterValue ("reverse")->load() > 0.5f) std::reverse (v, v + kPoints);      // backwards, and forwards again on the next pass
    }
    auto line = [&] (float dy, float a, float thick)
    {
        juce::Path p; for (int i = 0; i < kPoints; ++i) { const float x = pic.getX() + pic.getWidth() * (float) i / (kPoints - 1), y = pic.getCentreY() + dy - v[i] * pic.getHeight() * 0.46f; if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y); }
        g.setColour ((n == 0 ? juce::Colour (26, 28, 32) : sl.ink).withAlpha (a * alpha)); g.strokePath (p, juce::PathStrokeType (thick));
    };
    if (n > 0 && style == recall::kEnsemble) { line (-2.5f, 0.55f, 1.4f); line (2.5f, 0.55f, 1.4f); }
    else if (n > 0 && style == recall::kDiffuse) { for (int k = -2; k <= 2; ++k) line ((float) k * (1.0f + age * 3.0f), 0.30f, 1.3f); }
    else line (0.0f, 0.95f, n > 0 && style == recall::kLoop ? 1.6f + age : 1.6f);

    g.setColour ((n == 0 ? juce::Colour (26, 28, 32) : sl.ink).withAlpha (0.8f * alpha)); g.setFont (look.plex (12.0f, true));
    juce::String tag = n == 0 ? "NOW" : juce::String (n);
    if (n > 0 && proc.apvts.getRawParameterValue ("pingpong")->load() > 0.5f) tag << ((n & 1) ? "  L" : "  R");
    if (muted) tag << "  MUTED";
    else if (own) { if (std::abs (ownDb) > 0.05f) tag << "  " << (ownDb > 0 ? "+" : "") << juce::String (ownDb, 1); const int pn = juce::roundToInt (rep (n, "pan")); if (pn != 0) tag << (pn < 0 ? "  L" : "  R") << std::abs (pn); }
    if (inspecting() && proc.engine.playingNow.load() == n) { g.setOpacity (1.0f); g.setColour (juce::Colour (238, 240, 242)); g.drawRoundedRectangle (b.expanded (3.0f), 6.0f, 2.0f); }
    g.drawText (tag, b.withTop (b.getBottom() - 24.0f).reduced (8.0f, 0), juce::Justification::centredLeft);
}

void Strip::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat(); g.setColour (kPanel); g.fillRoundedRectangle (r, 8.0f);
    auto v = [this] (const char* id) { return proc.apvts.getRawParameterValue (id)->load(); };
    const int style = (int) v ("style"); const float fb = v ("feedback") * 0.01f, acc = v ("accent") * 0.01f; const bool freeze = v ("freeze") > 0.5f;
    // the grid: one line per repeat time
    for (int n = 0; n <= kRepeats; ++n) { auto b = photoBounds (n); const float swing = v ("swing") * 0.01f, per = (r.getWidth() - 52.0f - 104.0f) / 6.2f; const float gx = b.getCentreX() - ((n & 1) ? swing * per : 0.0f);
        g.setColour (kLine.withAlpha (n == 0 ? 0.9f : 0.5f)); g.drawLine (gx, 10.0f, gx, r.getHeight() - 30.0f, 1.0f); }
    const float gO = 1.0f + juce::jlimit (-1.0f, 0.0f, acc) * 0.75f, gE = 1.0f - juce::jlimit (0.0f, 1.0f, acc) * 0.75f;
    for (int n = kRepeats; n >= 1; --n) drawPhoto (g, n, std::pow (freeze ? 1.0f : juce::jmin (fb, 1.0f), (float) (n - 1)) * ((n & 1) ? gO : gE), style);
    drawPhoto (g, 0, 1.0f, style);

    // the read-outs under the strip
    g.setFont (look.plex (13.0f)); g.setColour (kDim);
    const float t = proc.timeNow.load(); juce::String s;
    if (v ("sync") > 0.5f) s << recall::kDivisions[juce::jlimit (0, recall::kNumDivisions - 1, (int) v ("division"))].name << "  at " << juce::String (proc.bpmNow.load(), 1) << " BPM  =  ";
    s << juce::String (t * 1000.0f, t < 0.1f ? 1 : 0) << " ms";
    { static const char* const rr[] = { "", "1/2", "2/3", "3/4", "4/3", "3/2", "2" }; const int ri = juce::jlimit (0, 6, (int) v ("right")); if (ri > 0 && v ("pingpong") < 0.5f) s << "     RIGHT x " << rr[ri]; }
    if (v ("reverse") > 0.5f) s << "     REVERSE"; if (v ("send") > 0.5f) s << "     SEND MODE: ECHOES ONLY";
    g.drawText (s, r.withTop (r.getBottom() - 26.0f).reduced (16.0f, 0), juce::Justification::centredLeft);
    juce::String right; const int thr = (int) v ("throw");
    if (thr == 1) right << (proc.gateNow.load() > 0.5f ? "THROW: CAUGHT A PHRASE END" : "THROW: WAITING FOR A PHRASE TO END");
    else if (thr == 2) right << (proc.gateNow.load() > 0.5f ? "THROW: SENDING" : "THROW: HOLD THE BUTTON TO SEND");
    if (v ("clear") > 0.5f) { if (right.isNotEmpty()) right << "     "; right << "CLEAR " << juce::String (proc.clearNow.load(), 1) << " dB" << (proc.hasKey.load() ? "  (+ SIDECHAIN)" : ""); }
    g.drawText (right, r.withTop (r.getBottom() - 26.0f).reduced (16.0f, 0), juce::Justification::centredRight);
    g.setColour (kDim.withAlpha (inspecting() ? 1.0f : 0.7f)); g.setFont (look.plex (11.0f));
    g.drawText (inspecting() ? (proc.engine.snipPeak.load() > 0.0005f ? "CLICK A COPY TO HEAR IT, HOLD TO LOOP.  DRAG: UP AND DOWN ITS LEVEL, SIDEWAYS ITS PAN.  RIGHT-CLICK MUTES, DOUBLE-CLICK RESETS"
                                                                          : "NOTHING WAS PLAYING. SWITCH INSPECT OFF, PLAY SOME SOUND, THEN PRESS IT AGAIN")
                             : "DRAG A COPY: SIDEWAYS FOR TIME, UP AND DOWN FOR REPEATS", r.withHeight (22.0f).reduced (16.0f, 0).withTrimmedLeft (96.0f), juce::Justification::centredRight);
    if (inspecting()) { g.setColour (juce::Colour (238, 240, 242).withAlpha (0.5f)); g.drawRoundedRectangle (r.reduced (1.0f), 8.0f, 1.5f); }
}

void Strip::refresh()
{
    if (inspecting())
    {   // the picture is the captured sound
        const int len = proc.engine.snipLenNow.load();
        if (len != seenSnip || ! haveShot)
        {
            seenSnip = len; for (int i = 0; i < kPoints; ++i) shot[i] = proc.engine.snipShape[i];
            haveShot = true;
        }
    }
    else if (proc.inLevel.load() > 0.003f)
    {
        seenSnip = -1;
        const int pos = proc.scopePos.load(), span = 2048, step = span / kPoints; float pk = 1.0e-4f, tmp[kPoints];
        for (int i = 0; i < kPoints; ++i) { float best = 0; for (int k = 0; k < step; ++k) { const float x = proc.scope[(pos - span + i * step + k) & (RecallProcessor::kScope - 1)]; if (std::abs (x) > std::abs (best)) best = x; } tmp[i] = best; pk = juce::jmax (pk, std::abs (best)); }
        for (int i = 0; i < kPoints; ++i) shot[i] = tmp[i] / pk;
        haveShot = true;
    }
    repaint();
}

void Strip::mouseDown (const juce::MouseEvent& e)
{
    dragging = -1; moved = false;
    for (int n = inspecting() ? 0 : 1; n <= kRepeats; ++n) if (photoBounds (n).expanded (4.0f).contains (e.position)) dragging = n;
    if (inspecting())
    {
        if (dragging < 0) return;
        if (e.mods.isPopupMenu()) { if (dragging > 0) proc.setParam ("r" + juce::String (dragging) + "mute", rep (dragging, "mute") > 0.5f ? 0.0f : 1.0f); dragging = -1; return; }
        proc.engine.audHold.store (true); proc.engine.audition (dragging);          // once; again and again while the button stays down
        if (dragging > 0) { startGain = rep (dragging, "gain"); startPan = rep (dragging, "pan"); for (auto* w : { "gain", "pan" }) proc.apvts.getParameter ("r" + juce::String (dragging) + w)->beginChangeGesture(); }
        return;
    }
    startTime = proc.apvts.getRawParameterValue ("time")->load(); startFb = proc.apvts.getRawParameterValue ("feedback")->load(); startDiv = (int) proc.apvts.getRawParameterValue ("division")->load();
    if (dragging > 0) for (auto* id : { "time", "division", "feedback" }) proc.apvts.getParameter (id)->beginChangeGesture();
}
void Strip::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging < 1) return;
    auto set = [this] (const juce::String& id, float val) { auto* p = proc.apvts.getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 (val)); };
    if (inspecting())
    {
        if (! moved && e.getDistanceFromDragStart() < 4) return;
        moved = true; const juce::String n (dragging);
        set ("r" + n + "gain", juce::jlimit (-24.0f, 12.0f, startGain - (float) e.getDistanceFromDragStartY() * 0.15f));
        set ("r" + n + "pan", juce::jlimit (-100.0f, 100.0f, startPan + (float) e.getDistanceFromDragStartX() * 0.8f));
        return;
    }
    const float dx = (float) e.getDistanceFromDragStartX() / (float) dragging, dy = (float) e.getDistanceFromDragStartY();
    if (proc.apvts.getRawParameterValue ("sync")->load() > 0.5f) set ("division", (float) juce::jlimit (0, recall::kNumDivisions - 1, startDiv + juce::roundToInt (dx / 26.0f)));
    else set ("time", juce::jlimit (5.0f, 2000.0f, startTime * std::exp (dx / 110.0f)));
    set ("feedback", juce::jlimit (0.0f, 105.0f, startFb - dy * 0.35f));
}
void Strip::mouseUp (const juce::MouseEvent&)
{
    if (inspecting()) { proc.engine.audHold.store (false); if (dragging > 0) for (auto* w : { "gain", "pan" }) proc.apvts.getParameter ("r" + juce::String (dragging) + w)->endChangeGesture(); dragging = -1; return; }
    if (dragging > 0) for (auto* id : { "time", "division", "feedback" }) proc.apvts.getParameter (id)->endChangeGesture();
    dragging = -1;
}
void Strip::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (! inspecting()) return;
    for (int n = 1; n <= kRepeats; ++n) if (photoBounds (n).expanded (4.0f).contains (e.position)) { const juce::String k (n); proc.setParam ("r" + k + "gain", 0.0f); proc.setParam ("r" + k + "pan", 0.0f); proc.setParam ("r" + k + "mute", 0.0f); }
}

// ---------------------------------------------------------------------------------------------- the window
void UI::addKnob (Knob& k, const char* id, const char* name, bool big)
{
    if (auto* prm = dynamic_cast<juce::AudioParameterFloat*> (proc.apvts.getParameter (id)))
    {   // whole numbers where a decimal says nothing, and the unit after the number
        const juce::String unit = prm->getLabel(); const bool whole = unit == "Hz" || unit == "ms";
        k.slider.textFromValueFunction = [unit, whole] (double v) { return juce::String (v, whole ? 0 : 1) + " " + unit; };
        k.slider.valueFromTextFunction = [] (const juce::String& t) { return t.getDoubleValue(); };
    }
    k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag); k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, big ? 96 : 72, 18);
    k.slider.setLookAndFeel (&look); addAndMakeVisible (k.slider);
    auto tf = k.slider.textFromValueFunction; auto vf = k.slider.valueFromTextFunction;
    k.att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, k.slider);
    if (tf) { k.slider.textFromValueFunction = tf; k.slider.valueFromTextFunction = vf; k.slider.updateText(); }
    k.label.setText (name, juce::dontSendNotification); k.label.setJustificationType (juce::Justification::centred); k.label.setFont (look.barlow (big ? 18.0f : 15.0f)); k.label.setColour (juce::Label::textColourId, big ? kText : kDim);
    addAndMakeVisible (k.label);
}

UI::UI (RecallProcessor& p) : proc (p), strip (p, look)
{
    setLookAndFeel (&look); addAndMakeVisible (strip);
    for (int i = 0; i < recall::kStyles; ++i) { auto& b = styleBtn[i]; b.setButtonText (recall::kStyleNames[i]); b.setClickingTogglesState (false); b.onClick = [this, i] { proc.setParam ("style", (float) i); }; addAndMakeVisible (b); }
    static const char* const tn[3] = { "T: OFF", "AUTO", "HOLD" };
    for (int i = 0; i < 3; ++i) { auto& b = throwBtn[i]; b.setButtonText (tn[i]); b.onClick = [this, i] { proc.setParam ("throw", (float) i); }; addAndMakeVisible (b); }
    for (auto* b : { &syncBtn, &pingBtn, &freezeBtn, &revBtn, &sendBtn }) { b->setClickingTogglesState (true); addAndMakeVisible (*b); }
    tapBtn.onClick = [this] { tap(); }; addAndMakeVisible (tapBtn);
    revAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "reverse", revBtn);
    sendAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "send", sendBtn);
    syncAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "sync", syncBtn);
    pingAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "pingpong", pingBtn);
    freezeAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "freeze", freezeBtn);
    holdBtn.onStateChange = [this] { const bool d = holdBtn.isDown(); if (d != (proc.apvts.getRawParameterValue ("hold")->load() > 0.5f)) proc.setParam ("hold", d ? 1.0f : 0.0f); };
    addAndMakeVisible (holdBtn);
    // LEARN: a click starts listening, another ends it (so does stopping the song). A right-click forgets what was learned.
    learnBtn.onClick = [this] { if (learnRight) { learnRight = false; return; } if (proc.isLearning()) proc.stopLearn(); else proc.startLearn(); };
    learnBtn.addMouseListener (this, false); addAndMakeVisible (learnBtn);
    cutBtn.setClickingTogglesState (true); addAndMakeVisible (cutBtn);
    killBtn.setTriggeredOnMouseDown (true); killBtn.onClick = [this] { proc.kill(); }; addAndMakeVisible (killBtn);
    cutAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "cut", cutBtn);
    addKnob (time, "time", "TIME", true); addKnob (division, "division", "TIME", true); addKnob (repeats, "feedback", "REPEATS", true); addKnob (wet, "wet", "WET", true); addKnob (clear, "clear", "CLEAR", true); addKnob (age, "age", "AGE", true);
    addKnob (dry, "dry", "DRY", false); addKnob (right, "right", "RIGHT TIME", false); addKnob (mod, "mod", "MOD", false);
    addKnob (swing, "swing", "SWING", false); addKnob (feel, "feel", "FEEL", false); addKnob (accent, "accent", "ACCENT", false); addKnob (width, "width", "WIDTH", false); addKnob (lowcut, "lowcut", "LOW CUT", false);
    addKnob (highcut, "highcut", "HIGH CUT", false); addKnob (drive, "drive", "DRIVE", false); addKnob (under, "under", "UNDER", false); addKnob (ring, "ring", "RING", false); addKnob (gap, "gap", "GAP", false); addKnob (level, "level", "LEVEL", false);
    presetBox.onChange = [this]
    {
        const int id = presetBox.getSelectedId();
        if (id >= 1000) proc.loadUserPreset (presetBox.getText());
        else if (id >= 1 && (id - 1 != proc.presetIndex() || proc.presetName() != presetBox.getText())) proc.applyPreset (id - 1);
    };
    addAndMakeVisible (presetBox);
    prevBtn.onClick = [this] { stepPreset (-1); }; nextBtn.onClick = [this] { stepPreset (1); }; addAndMakeVisible (prevBtn); addAndMakeVisible (nextBtn);
    saveBtn.onClick = [this] { savePreset(); };
    abBtn.onClick = [this] { proc.toggleAB(); };
    copyBtn.onClick = [this] { proc.copyToOther(); };
    undoBtn.onClick = [this] { proc.undo.undo(); };
    redoBtn.onClick = [this] { proc.undo.redo(); };
    deltaBtn.setClickingTogglesState (true); deltaBtn.onClick = [this] { proc.listen.store (deltaBtn.getToggleState()); };
    helpBtn.setClickingTogglesState (true); helpBtn.onClick = [this] { setHelp (helpBtn.getToggleState()); };
    ecoBtn.setClickingTogglesState (true); ecoAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "eco", ecoBtn);
    inspectBtn.setClickingTogglesState (true); inspectBtn.onClick = [this] { setInspect (inspectBtn.getToggleState()); };
    for (auto* b : { &saveBtn, &abBtn, &copyBtn, &undoBtn, &redoBtn, &deltaBtn, &helpBtn, &ecoBtn, &inspectBtn }) addAndMakeVisible (*b);
    inspectBtn.setToggleState (proc.inspect.load(), juce::dontSendNotification);
    tip (ecoBtn, "ECO: the light engine, about a third of the processor load. The repeats can no longer be shaped one by one, and INSPECT is not available. The sound is otherwise the same.");
    tip (inspectBtn, "INSPECT: stops the delay and keeps the last sound that came in. Click a copy to hear that repeat alone (hold to loop). Drag it up or down for its level, sideways for its pan; right-click mutes it, double-click resets it. Each copy is played at the first repeat's level so you can hear it. Switch INSPECT off and the delay runs again with your changes.");
    deltaBtn.setToggleState (proc.listen.load(), juce::dontSendNotification);

    // HELP: what each control does, in a sentence or two
    tip (strip, "The sound now, and six repeats as copies that age the way the style ages them. Drag a copy sideways to set the time, up or down for the repeats. Copies dim while CLEAR is holding them back.");
    static const char* const st[recall::kStyles] = {
        "CLEAN: a modern digital delay. An exact copy that only gets quieter.",
        "STUDIO: a fast studio tape machine. Nearly full range, a little warmth, almost no wobble. For slap and doubling.",
        "LOOP: a slow tape-loop echo. Dark, thick and wobbly; each repeat is duller than the last. For dub and old-sounding throws.",
        "BUCKET: dark analogue chips. The darkest style, warm and slightly squashed. It sits behind the sound by itself.",
        "ENSEMBLE: bright analogue chips with their own chorus. Repeats get wider and shimmer as they fade.",
        "RACK: an early 12-bit rack delay. Clear and a little hard; the top halves on long times, like the real units.",
        "DUST: an early 12-bit sampler. Fairly clean at AGE 100 %; turn AGE up for 8-bit grit.",
        "DIFFUSE: each repeat smears further until the echoes become a wash, close to a reverb." };
    for (int i = 0; i < recall::kStyles; ++i) tip (styleBtn[i], st[i]);
    tip (time.slider, "TIME: the gap between repeats, in milliseconds. With SYNC on this knob picks a note length instead.");
    tip (division.slider, "TIME: the gap between repeats as a note length at the song's tempo. T is a triplet, D is dotted.");
    tip (repeats.slider, "REPEATS: how loud each repeat is against the one before. Above 100 % the echoes build up and sing; they can never get dangerously loud.");
    tip (wet.slider, "WET: the level of the echoes.");
    tip (clear.slider, "CLEAR: the echoes step back, only in the frequencies where the sound is playing, and return in the gaps. A track routed to the sidechain is also given room.");
    tip (age.slider, "AGE: how worn the machine is. 100 % is the style as tuned, 0 % is nearly new, 200 % is worn out: more wobble, hiss and drive, a duller top, fewer bits.");
    tip (syncBtn, "SYNC: the time follows the song's tempo. Off: the time is set in milliseconds.");
    tip (tapBtn, "TAP: click in time with the music. The average of your last taps becomes the time, and SYNC goes off.");
    tip (revBtn, "REVERSE: each pass plays what it holds backwards. The first repeat is backwards, the second forwards again. With SYNC on it turns round on the beat.");
    tip (pingBtn, "PING-PONG: the repeats alternate left and right.");
    tip (freezeBtn, "FREEZE: holds what is in the delay and repeats it for as long as it is on. Nothing new comes in.");
    tip (sendBtn, "SEND: for a send or a bus. Only the echoes come out, at full level. Presets leave this switch alone.");
    tip (throwBtn[0], "THROW OFF: everything is echoed.");
    tip (throwBtn[1], "THROW AUTO: only the end of each phrase is echoed. Best after LEARN. Without it the plugin has to wait for a gap before it knows a phrase has ended, so it sends less of the word and can take a breath for an ending.");
    tip (learnBtn, "LEARN (THROW AUTO): click, play the song through this track, then click again or stop. The plugin notes where each phrase ends and sets GAP. After that the whole last word is thrown, on time, and breaths are left alone. Learn again if the track is moved or edited. Right-click to forget.");
    tip (cutBtn, "CUT (THROW AUTO): the echoes of a throw stop when the singing starts again. Off: they ring on under the next phrase.");
    tip (throwBtn[2], "THROW HOLD: nothing is echoed until you hold the THROW button (or automate Throw Hold). With REPEATS over 100 % the echoes build while you hold and die away when you let go.");
    tip (holdBtn, "THROW: in HOLD mode, hold this down to send the sound into the delay. Let go and the echoes ring out.");
    tip (killBtn, "KILL: stops the echoes at once. Whatever is in the delay is emptied; what you play next is echoed as usual. Can be automated (Kill).");
    tip (moreBtn, "MORE: opens the drawer with the detail controls.");
    tip (swing.slider, "SWING: moves every other repeat late (right) or early (left).");
    tip (feel.slider, "FEEL: all repeats arrive a little early (left, rushed) or late (right, dragged).");
    tip (accent.slider, "ACCENT: makes the odd repeats (right) or the even repeats (left) louder than the others.");
    tip (width.slider, "WIDTH: the stereo width of the echoes. 0 % is mono, 100 % as they are, 200 % extra wide.");
    tip (mod.slider, "MOD: a slow chorus on the repeats, in any style.");
    tip (lowcut.slider, "LOW CUT: removes lows inside the loop, so each repeat is thinner than the last.");
    tip (highcut.slider, "HIGH CUT: removes highs inside the loop, so each repeat is darker than the last.");
    tip (drive.slider, "DRIVE: pushes the sound harder into the machine. Most audible on STUDIO, LOOP and BUCKET. The level is made up afterwards.");
    tip (dry.slider, "DRY: the level of the sound itself.");
    tip (right.slider, "RIGHT TIME: the right side's time against the left's. 'x 3/2' with an eighth note gives eighth left, dotted eighth right. Ignored in PING-PONG.");
    tip (level.slider, "LEVEL (THROW AUTO): how loud the thrown ending goes into the delay. Turn it down when the throw jumps out over the echoes UNDER the phrase. WET sets both together.");
    tip (under.slider, "UNDER (THROW AUTO): how much still goes to the delay while a phrase is running. 0 % = only the endings are echoed.");
    tip (ring.slider, "RING (THROW AUTO): how much longer a thrown ending repeats than the rest. It lets go when the next phrase begins.");
    tip (gap.slider, "GAP (THROW AUTO): how long a silence must be to count as the end of a phrase. LEARN sets it for the track. Raise it if breaths between words get thrown.");
    tip (prevBtn, "The preset before this one, in the order of the menu."); tip (nextBtn, "The next preset, in the order of the menu. After the last one it starts again.");
    tip (presetBox, "Presets: the factory ones by job, then your own.");
    tip (saveBtn, "SAVE: keeps the current settings as one of your presets.");
    tip (abBtn, "A / B: two settings to switch between. Click to go to the other one.");
    tip (copyBtn, "Copies the current settings to the other of A and B.");
    tip (undoBtn, "UNDO: takes back the last change."); tip (redoBtn, "REDO: brings it back.");
    tip (deltaBtn, "DELTA: hear only the echoes, at the level they have in the mix. It is never saved and switches off when the window closes.");
    tip (helpBtn, "HELP: move the mouse over a control to read what it does. Click again to switch help off.");
    addMouseListener (this, true);
    moreBtn.onClick = [this] { setDrawer (! drawer); if (onDrawer) onDrawer(); }; addAndMakeVisible (moreBtn);
    drawer = (bool) proc.apvts.state.getProperty ("drawerOpen", false); moreBtn.setToggleState (drawer, juce::dontSendNotification);
    setSize (kW, kH + (drawer ? kDrawer : 0)); timerCallback(); startTimerHz (30);
}
UI::~UI() { stopTimer(); removeMouseListener (this); proc.listen.store (false); proc.inspect.store (false); for (auto* k : { &time, &division, &repeats, &wet, &clear, &age, &swing, &feel, &accent, &width, &mod, &lowcut, &highcut, &drive, &dry, &right, &under, &ring, &gap, &level }) k->slider.setLookAndFeel (nullptr); setLookAndFeel (nullptr); }

void UI::setDrawer (bool open)
{
    drawer = open; moreBtn.setToggleState (open, juce::dontSendNotification); proc.apvts.state.setProperty ("drawerOpen", open, nullptr);
    setSize (kW, kH + (open ? kDrawer : 0)); resized(); repaint();
}

void UI::tip (juce::Component& c, const char* text) { tips[&c] = text; }
void UI::setInspect (bool on) { proc.inspect.store (on); inspectBtn.setToggleState (on, juce::dontSendNotification); strip.refresh(); }
void UI::setHelp (bool on, juce::Component* over)
{
    help = on; helpBtn.setToggleState (on, juce::dontSendNotification);
    helpText = on && over != nullptr && tips.count (over) ? tips[over] : juce::String(); repaint();
}
void UI::mouseDown (const juce::MouseEvent& ev)
{
    if (ev.eventComponent == &learnBtn && ev.mods.isPopupMenu()) { learnRight = true; proc.forgetLearn(); }
}
void UI::mouseMove (const juce::MouseEvent& ev)
{
    if (! help) return;
    juce::String t; for (auto* c = ev.eventComponent; c != nullptr && c != this; c = c->getParentComponent()) { auto it = tips.find (c); if (it != tips.end()) { t = it->second; break; } }
    if (t != helpText) { helpText = t; repaint(); }
}
void UI::paintOverChildren (juce::Graphics& g)
{
    if (! help) return;
    const auto box = juce::Rectangle<float> (28.0f, 222.0f, (float) getWidth() - 56.0f, 56.0f);
    g.setColour (juce::Colour (238, 240, 242)); g.fillRoundedRectangle (box, 6.0f);
    g.setColour (kBg); g.setFont (look.plex (13.5f));
    g.drawFittedText (helpText.isNotEmpty() ? helpText : juce::String ("HELP IS ON. Move the mouse over a control to read what it does. Click ? again to switch it off."), box.reduced (14.0f, 6.0f).toNearestInt(), juce::Justification::centredLeft, 3);
}

void UI::fillPresets()
{
    presetBox.clear (juce::dontSendNotification);
    // one submenu a job (VOCAL, DRUMS ...), in the order the jobs first appear; then the user's own
    auto* root = presetBox.getRootMenu(); juce::StringArray groups; std::vector<juce::PopupMenu> menus;
    for (int i = 0; i < recall::kNumPresets; ++i)
    {
        const juce::String name (recall::kPresets[i].name); const int colon = name.indexOf (": ");
        if (colon <= 0) { root->addItem (i + 1, name); continue; }
        const auto group = name.substring (0, colon); int at = groups.indexOf (group);
        if (at < 0) { groups.add (group); menus.emplace_back(); at = groups.size() - 1; }
        menus[(size_t) at].addItem (i + 1, name);
    }
    if (groups.size() > 0) root->addSeparator();
    for (int i = 0; i < groups.size(); ++i) root->addSubMenu (groups[i], menus[(size_t) i]);
    const auto mine = RecallProcessor::userPresetNames(); userCount = mine.size();
    if (userCount > 0) { juce::PopupMenu own; for (int i = 0; i < userCount; ++i) own.addItem (1000 + i, mine[i]); root->addSeparator(); root->addSubMenu ("YOUR OWN", own); }
    presetOrder.clear(); for (juce::PopupMenu::MenuItemIterator it (*root, true); it.next();) if (it.getItem().itemID > 0) presetOrder.add (it.getItem().itemID);
    shownName = {};
}

// the arrows: one preset back or on, through the groups in the order of the menu and then the user's own, round and round
void UI::stepPreset (int by)
{
    if (userCount < 0) fillPresets();
    const int count = presetOrder.size(); if (count == 0) return;
    const int at = presetOrder.indexOf (presetBox.getSelectedId());
    const int to = at < 0 ? (by > 0 ? 0 : count - 1) : ((at + by) % count + count) % count;
    presetBox.setSelectedId (presetOrder[to], juce::sendNotificationSync);
}
void UI::savePreset()
{
    auto* w = new juce::AlertWindow ("Save preset", "A name for these settings:", juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("name", proc.presetIndex() < 0 ? proc.presetName() : juce::String(), {}); w->addButton ("SAVE", 1, juce::KeyPress (juce::KeyPress::returnKey)); w->addButton ("CANCEL", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<UI> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int result)
    {
        if (result == 1 && safe != nullptr) { if (safe->proc.saveUserPreset (w->getTextEditorContents ("name"))) safe->fillPresets(); }
    }), true);
}

void UI::tap()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (tapCount > 0 && now - taps[tapCount - 1] > 2500.0) tapCount = 0;             // a long pause starts a new count
    if (tapCount == 5) { for (int i = 0; i < 4; ++i) taps[i] = taps[i + 1]; tapCount = 4; }
    taps[tapCount++] = now;
    if (tapCount >= 2)
    {
        const double ms = (taps[tapCount - 1] - taps[0]) / (double) (tapCount - 1);  // the average of up to four gaps
        if (ms >= 5.0 && ms <= 2000.0) { proc.setParam ("sync", 0.0f); proc.setParam ("time", (float) ms); }
    }
}

void UI::timerCallback()
{
    auto v = [this] (const char* id) { return proc.apvts.getRawParameterValue (id)->load(); };
    const int st = (int) v ("style"), th = (int) v ("throw"); const bool sy = v ("sync") > 0.5f;
    { const bool send = v ("send") > 0.5f; if (wet.slider.isEnabled() == send) { wet.slider.setEnabled (! send); dry.slider.setEnabled (! send); } }
    if (st != shownStyle) { shownStyle = st; for (int i = 0; i < recall::kStyles; ++i) styleBtn[i].setToggleState (i == st, juce::dontSendNotification); }
    if (th != shownThrow) { shownThrow = th; for (int i = 0; i < 3; ++i) throwBtn[i].setToggleState (i == th, juce::dontSendNotification); holdBtn.setEnabled (th == 2); learnBtn.setEnabled (th == 1); cutBtn.setEnabled (th == 1); for (auto* k : { &under, &ring, &gap, &level }) k->slider.setEnabled (th == 1); }
    {   // LEARN says what it is doing: listening (and how much it has heard), or how many endings it knows
        const int throws = proc.mapThrows(); const bool on = proc.isLearning();
        const juce::String text = on ? "HEARD " + juce::String (proc.learnedRuns()) : (throws > 0 ? juce::String (throws) + " ENDS" : juce::String ("LEARN"));
        if (text != shownLearn) { shownLearn = text; learnBtn.setButtonText (text); learnBtn.setToggleState (on || throws > 0, juce::dontSendNotification); }
    }
    if (sy != shownSync || ! time.slider.isVisible() == ! division.slider.isVisible()) { shownSync = sy; time.slider.setVisible (! sy); time.label.setVisible (! sy); division.slider.setVisible (sy); division.label.setVisible (sy); }
    if (userCount < 0) fillPresets();
    if (proc.presetName() != shownName)
    {
        shownName = proc.presetName(); const int idx = proc.presetIndex();
        if (idx >= 0) presetBox.setSelectedId (idx + 1, juce::dontSendNotification);
        else { const int at = RecallProcessor::userPresetNames().indexOf (shownName); if (at >= 0) presetBox.setSelectedId (1000 + at, juce::dontSendNotification); else presetBox.setText (shownName, juce::dontSendNotification); }
    }
    if (proc.abSlot() != shownAB) { shownAB = proc.abSlot(); abBtn.setButtonText (shownAB == 0 ? "A" : "B"); copyBtn.setButtonText (shownAB == 0 ? "A > B" : "B > A"); }
    // UNDO goes back one move at a time: a new step begins whenever the mouse has been let go for a moment
    if (++undoTick >= 12) { undoTick = 0; if (! juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown()) proc.undo.beginNewTransaction(); }
    undoBtn.setEnabled (proc.undo.canUndo()); redoBtn.setEnabled (proc.undo.canRedo());
    { const bool eco = v ("eco") > 0.5f; if (inspectBtn.isEnabled() == eco) { inspectBtn.setEnabled (! eco); if (eco) setInspect (false); } }
    strip.refresh();
}

void UI::paint (juce::Graphics& g)
{
    g.fillAll (kBg);
    {   // the name: the last L comes back three more times, fainter each time
        const juce::Colour white (238, 240, 242); const auto f = look.barlow (36.0f); g.setFont (f);
        juce::GlyphArrangement ga; ga.addLineOfText (f, "RECA", 0.0f, 0.0f); float x = 22.0f; const float wReca = ga.getBoundingBox (0, -1, true).getRight();
        g.setColour (white); g.drawText ("RECA", (int) x, 8, 160, 40, juce::Justification::centredLeft); x += wReca + 2.0f;
        juce::GlyphArrangement gl; gl.addLineOfText (f, "L", 0.0f, 0.0f); const float wL = gl.getBoundingBox (0, -1, true).getRight();
        const float fade[4] = { 1.0f, 0.60f, 0.34f, 0.16f };
        for (int k = 0; k < 4; ++k) { g.setColour (kBg.interpolatedWith (white, fade[k])); g.drawText ("L", (int) x, 8, 40, 40, juce::Justification::centredLeft); x += wL - 1.0f; }
    }
    g.setColour (kDim); g.setFont (look.plex (11.0f)); g.drawText ("v" JucePlugin_VersionString, getWidth() - 76, 8, 58, 40, juce::Justification::centredRight);
    g.setFont (look.barlow (15.0f)); g.drawText ("STYLE", 22, 300, 60, 34, juce::Justification::centredLeft); 
    if (drawer)
    {
        g.setColour (juce::Colour (8, 9, 11)); g.fillRect (0, kH, kW, kDrawer); g.setColour (kLine); g.fillRect (0, kH, kW, 1);
        // the last four knobs belong to THROW AUTO
        const int sw = (getWidth() - 44) / 14, x0 = 22 + 10 * sw; g.setColour (kDim); g.setFont (look.plex (11.0f)); g.drawText ("THROW AUTO", x0, kH + 5, 4 * sw, 14, juce::Justification::centred);
        g.setColour (kLine); g.fillRect (x0 + 6, kH + 12, sw + 8, 1); g.fillRect (x0 + 3 * sw - 14, kH + 12, sw + 8, 1);
    }
}

void UI::resized()
{
    presetBox.setBounds (236, 12, 234, 32); prevBtn.setBounds (474, 14, 24, 28); nextBtn.setBounds (500, 14, 24, 28);
    saveBtn.setBounds (530, 14, 50, 28); abBtn.setBounds (586, 14, 32, 28); copyBtn.setBounds (622, 14, 54, 28); undoBtn.setBounds (684, 14, 50, 28); redoBtn.setBounds (738, 14, 50, 28);
    deltaBtn.setBounds (798, 14, 58, 28); ecoBtn.setBounds (862, 14, 46, 28); helpBtn.setBounds (914, 14, 28, 28);
    inspectBtn.setBounds (28, 62, 84, 24);
    strip.setBounds (16, 56, getWidth() - 32, 232);
    { const int x0 = 84, w = (getWidth() - x0 - 22 - 7 * 6) / 8; for (int i = 0; i < recall::kStyles; ++i) styleBtn[i].setBounds (x0 + i * (w + 6), 300, w, 34); }
    auto big = [] (Knob& k, int x) { k.label.setBounds (x, 346, 110, 20); k.slider.setBounds (x + 5, 364, 100, 84); };
    big (time, 16); big (division, 16); big (repeats, 126); big (wet, 236); big (clear, 346); big (age, 456);
    syncBtn.setBounds (584, 356, 92, 28); tapBtn.setBounds (584, 388, 92, 28); revBtn.setBounds (584, 420, 92, 28);
    pingBtn.setBounds (682, 356, 104, 28); freezeBtn.setBounds (682, 388, 104, 28); sendBtn.setBounds (682, 420, 104, 28);
    for (int i = 0; i < 3; ++i) throwBtn[i].setBounds (800 + i * 60, 356, 56, 28);
    holdBtn.setBounds (800, 388, 86, 28); learnBtn.setBounds (890, 388, 86, 28);
    cutBtn.setBounds (800, 420, 56, 28); killBtn.setBounds (860, 420, 56, 28); moreBtn.setBounds (920, 420, 56, 28);
    Knob* small[] = { &swing, &feel, &accent, &width, &mod, &lowcut, &highcut, &drive, &dry, &right, &level, &under, &ring, &gap }; const int sw = (getWidth() - 44) / 14;
    for (int i = 0; i < 14; ++i) { small[i]->label.setBounds (22 + i * sw, kH + 22, sw, 18); small[i]->slider.setBounds (22 + i * sw + (sw - 66) / 2, kH + 38, 66, 78); small[i]->label.setVisible (drawer); small[i]->slider.setVisible (drawer); }
}
} // namespace recall_ui

RecallEditor::RecallEditor (RecallProcessor& p) : AudioProcessorEditor (&p), proc (p), ui (p)
{
    addAndMakeVisible (ui);
    ui.onDrawer = [this] { fit ((double) getWidth() / recall_ui::UI::kW); };
    setResizable (true, true);
    fit (juce::jlimit (kMin, kMax, (double) p.apvts.state.getProperty ("uiScale", 0.85)));
    ready = true;
}
void RecallEditor::fit (double scale)
{
    const int w = recall_ui::UI::kW, h = ui.getHeight();
    getConstrainer()->setFixedAspectRatio ((double) w / h);
    setResizeLimits (juce::roundToInt (w * kMin), juce::roundToInt (h * kMin), juce::roundToInt (w * kMax), juce::roundToInt (h * kMax));
    setSize (juce::roundToInt (w * scale), juce::roundToInt (h * scale));
}
void RecallEditor::resized()
{
    const float scale = (float) getWidth() / (float) recall_ui::UI::kW;
    ui.setTransform (juce::AffineTransform::scale (scale)); ui.setTopLeftPosition (0, 0);
    if (ready) proc.apvts.state.setProperty ("uiScale", scale, nullptr);
}
