#include "PluginEditor.h"
using namespace sui;

TarnishUI::TarnishUI (TarnishProcessor& p)
    : proc (p), coin (p),
      matchAtt (*p.apvts.getParameter ("match"), [this] (float v) { match.on = v > 0.5f; match.repaint(); })
{
    prev.glyph = 1; next.glyph = 2; adv.arrow = true; presetBtn.flat = true;
    for (auto* c : std::initializer_list<juce::Component*> { &coin, &prev, &next, &presetBtn, &ab, &help, &takeBtn, &match, &adv, &meters, &readout, &noise, &drift, &echo, &room, &hearOff, &hearOn }) addAndMakeVisible (c);
    setOpaque (true); setLookAndFeel (&look);
    static const char* mediaNames[tar::kMedia] = { "CASSETTE", "REEL", "VINYL", "VHS", "SAMPLER", "PHONE" };
    static const char* mediaTips[tar::kMedia] = {
        "CASSETTE: a home tape deck. Soft saturation, wow and flutter, a rolled-off top, hiss, the odd dropout.",
        "REEL: a studio tape machine. The cleanest of the six: weight and glue, a steady transport, little noise.",
        "VINYL: a record. Even harmonics, a slow off-centre wow, bass narrowed to the middle, crackle and rumble.",
        "VHS: the sound track of a video tape. Dull, unsteady and noisy, with frequent dropouts.",
        "SAMPLER: an early digital sampler. No wobble and no hiss: a low sample rate, 12 bits and a hard ceiling.",
        "PHONE: a telephone line. Only the middle of the sound, in mono, with the telephone's 8-bit coding." };
    for (int i = 0; i < tar::kMedia; ++i)
    {
        media[i] = std::make_unique<Pill> (mediaNames[i]); addAndMakeVisible (*media[i]); media[i]->setTooltip (juce::String (mediaTips[i]) + " Changing the medium keeps the preset's settings.");
        media[i]->onClick = [this, i] { proc.setParam ("medium", (float) i); };
    }
    for (int s = 0; s < tar::kStages; ++s) { trims[s] = std::make_unique<Trim> (p, s); addAndMakeVisible (*trims[s]); }
    prev.onClick = [this] { proc.stepPreset (-1); refreshTexts(); }; next.onClick = [this] { proc.stepPreset (1); refreshTexts(); };
    presetBtn.onClick = [this] { presetMenu(); };
    ab.onClick = [this] { proc.switchAB(); refreshTexts(); };
    takeBtn.onClick = [this] { proc.newTake(); };
    match.onClick = [this] { matchAtt.setValueAsCompleteGesture (match.on ? 0.0f : 1.0f); };
    adv.onClick = [this] { setDrawer (! drawer); if (onDrawer) onDrawer(); };
    noise.onClick = [this] { choiceMenu ("noise", noise); }; drift.onClick = [this] { choiceMenu ("drift", drift); }; echo.onClick = [this] { choiceMenu ("etime", echo); }; room.onClick = [this] { choiceMenu ("room", room); };

    readout.setJustificationType (juce::Justification::centred); readout.setFont (font (38.0f, false, 0.0f)); readout.setColour (juce::Label::textColourId, juce::Colours::white);
    readout.setColour (juce::Label::backgroundWhenEditingColourId, box); readout.setColour (juce::Label::textWhenEditingColourId, juce::Colours::white);
    readout.setEditable (false, true, false);                                                     // double-click to type
    readout.onTextChange = [this] { proc.setParam ("amount", juce::jlimit (0.0f, 100.0f, readout.getText().retainCharacters ("0123456789.").getFloatValue())); };
    matchAtt.sendInitialUpdate();
    prev.setTooltip ("Previous preset."); next.setTooltip ("Next preset.");
    presetBtn.setTooltip ("The preset: a medium, how far the knob takes each stage, and the choices under ADVANCED. Click for the list. Loading one resets the trims; the knob stays where it is.");
    ab.setTooltip ("A | B: two sets of settings to compare. Click to switch to the other one.");
    help.setTooltip ("Help is on: hover over anything to see what it does. Click to turn the pop-ups off.");
    takeBtn.setTooltip ("NEW TAKE: another variation of everything random (where the dropouts fall, how the pitch wanders, the pattern of the crackle). A take is tied to the song position: the same bar sounds the same every time you play it, and a bounce matches what you heard.");
    match.setTooltip ("LEVEL MATCH: keeps the result as loud as the untouched sound, so the knob changes the sound and not the volume. It needs a few seconds of sound to settle.");
    adv.setTooltip ("ADVANCED: a trim for each stage, and the choices for noise, drift, echo and room.");
    meters.setTooltip ("IN: the level coming in. OUT: the level going out.");
    readout.setTooltip ("The knob's value. Double-click to type a number.");
    noise.setTooltip ("NOISE: which noise the NOISE stage adds. \"The medium's own\" follows the medium; or choose tape hiss, vinyl crackle, mains hum (50 or 60 Hz) or static.");
    drift.setTooltip ("DRIFT speed: how fast the slow wow turns. Natural is the medium's own; Slow and Fast are half and double; 1 bar, 1/2 and 1/4 follow the song's tempo.");
    echo.setTooltip ("ECHO time: Slap is one short repeat; the note values follow the song's tempo.");
    room.setTooltip ("ROOM: the room the sound is played in before it reaches the medium. Six rooms from AZIMOTH, from a small live room to a scoring stage.");
    for (int s = 0; s < tar::kStages; ++s) trims[s]->setTooltip (juce::String (TarnishProcessor::stageName (s)) + " trim: more or less of this stage than the preset gives. -100 = off, +100 = twice as much (and it brings in a stage the preset leaves out). Drag sideways, double-click = 0, double-click the number to type.");
    help.onClick = [this] { setHelp (! help.on); };
    hearOff.onClick = [this] { setListen (false); }; hearOn.onClick = [this] { setListen (true); };
    hearOff.setTooltip ("Back to the normal sound.");
    hearOn.setTooltip ("Hear only what TARNISH adds or changes: the noise, the echo, the room, and the difference the medium makes. It switches itself off when you close the drawer or the window.");
    { juce::PropertiesFile::Options o; o.applicationName = "Settings"; o.filenameSuffix = ".xml"; o.folderName = "Noise Division/TARNISH"; o.osxLibrarySubFolder = "Application Support"; settings = std::make_unique<juce::PropertiesFile> (o); }
    {   // the wordmark
        juce::GlyphArrangement ga; ga.addLineOfText (font (25.0f, true, 0.14f), "TARNISH", 16.0f, 39.0f); ga.createPath (wordmark);
    }
    setHelp (settings->getBoolValue ("help", false));
    drawer = (bool) proc.apvts.state.getProperty ("advancedOpen", false); adv.open = adv.on = drawer;
    setListen (proc.listen.load() != 0); setSize (kW, kH + (drawer ? kDrawer : 0)); refreshTexts(); applyTheme ((int) proc.param ("medium"));
}

TarnishUI::~TarnishUI() { proc.listen = 0; tips = nullptr; setLookAndFeel (nullptr); }

// the medium sets the colours of the whole window
void TarnishUI::applyTheme (int medium)
{
    medium = juce::jlimit (0, (int) tar::kMedia - 1, medium); shownMedium = medium; const juce::Colour accent (kThemes[medium].accent), cool (kThemes[medium].cool);
    for (auto* b : { &prev, &next, &presetBtn, &ab, &help, &takeBtn, &match, &adv, &hearOff, &hearOn }) b->accent = accent;
    for (int i = 0; i < tar::kMedia; ++i) { media[i]->accent = accent; media[i]->on = i == medium; }
    for (auto& t : trims) { t->accent = accent; t->num.setColour (juce::Label::outlineWhenEditingColourId, accent); }
    meters.accent = accent; meters.cool = cool; look.setAccent (accent); readout.setColour (juce::Label::outlineWhenEditingColourId, accent);
    coin.medium = medium; repaint();
}

// hear only what is added. It is never saved and never left on: closing the drawer or the window switches it off.
void TarnishUI::setListen (bool on) { proc.listen = on ? 1 : 0; hearOff.on = ! on; hearOn.on = on; hearOff.repaint(); hearOn.repaint(); }

void TarnishUI::setHelp (bool on)
{
    help.on = on; help.repaint();
    tips = on ? std::make_unique<juce::TooltipWindow> (this, 400) : nullptr;
    if (tips) tips->setLookAndFeel (&look);
    if (settings) { settings->setValue ("help", on); settings->saveIfNeeded(); }
}

void TarnishUI::setDrawer (bool open)
{
    drawer = open; adv.open = adv.on = open; proc.apvts.state.setProperty ("advancedOpen", open, nullptr); if (! open) setListen (false);
    setSize (kW, kH + (open ? kDrawer : 0)); repaint();
}

void TarnishUI::resized()
{
    prev.setBounds (172, 16, 28, 28); next.setBounds (378, 16, 28, 28); presetBtn.setBounds (200, 16, 178, 28); ab.setBounds (416, 14, 46, 32); help.setBounds (470, 14, 34, 32);
    for (int i = 0; i < tar::kMedia; ++i) media[i]->setBounds (16 + juce::roundToInt ((float) i * 82.4f), 70, 76, 30);
    coin.setBounds (0, 104, kW, 414); readout.setBounds (190, 520, 140, 40);
    meters.setBounds (50, 620, 100, 30); takeBtn.setBounds (162, 611, 104, 44); match.setBounds (274, 611, 112, 44); adv.setBounds (394, 611, 110, 44);
    const int w = (kW - 32 - 7 * 8) / 8;
    for (int s = 0; s < tar::kStages; ++s) { trims[s]->setBounds (16 + s * (w + 8), kH + 14, w, 58); trims[s]->setVisible (drawer); }
    const int cw = (kW - 32 - 3 * 8) / 4; int i = 0;
    for (auto* c : { &noise, &drift, &echo, &room }) { c->setBounds (16 + i++ * (cw + 8), kH + 110, cw, 36); c->setVisible (drawer); }
    hearOff.setBounds (392, kH + 78, 52, 22); hearOn.setBounds (450, kH + 78, 54, 22);
    for (auto* c : { &hearOff, &hearOn }) c->setVisible (drawer);
}

void TarnishUI::paintBackground (juce::Graphics& g)
{
    const auto& t = kThemes[juce::jlimit (0, (int) tar::kMedia - 1, shownMedium)];
    g.fillAll (bg);
    g.setColour (juce::Colours::black); g.fillRect (0, 0, kW, 60);
    {   // the wordmark: polished on the left, tarnished towards the right
        const auto b = wordmark.getBounds(); juce::ColourGradient gr (juce::Colour (t.hi), b.getX(), 0, juce::Colour (t.cool), b.getRight(), 0, false);
        gr.addColour (0.45, juce::Colour (t.accent)); gr.addColour (0.72, juce::Colour (t.metal).interpolatedWith (juce::Colour (t.lo), 0.45f)); g.setGradientFill (gr); g.fillPath (wordmark);
    }
    g.setColour (line); g.fillRect (0, 60, kW, 1);
    {   // the preset bar
        juce::Rectangle<float> r (172, 14, 234, 32); g.setColour (box); g.fillRoundedRectangle (r, 6); g.setColour (boxLine); g.drawRoundedRectangle (r.reduced (0.5f), 6, 1);
    }
    g.setColour (dim); g.setFont (font (11.0f, true, 0.18f)); g.drawText ("TARNISH", 0, 560, kW, 14, juce::Justification::centred);
    g.setColour (juce::Colour (0xff6a6b75)); g.setFont (font (9.5f, false, 0.05f)); g.drawText ("v" JucePlugin_VersionString, kW - 136, 562, 120, 12, juce::Justification::centredRight);
    g.setColour (line); g.fillRect (0, 586, kW, 1);
    g.setColour (dim); g.setFont (font (10.5f)); g.drawText ("IN", 16, 616, 30, 14, juce::Justification::centredLeft); g.drawText ("OUT", 16, 636, 30, 14, juce::Justification::centredLeft);
    if (drawer)
    {
        g.setColour (juce::Colour (0xff0b0b0d)); g.fillRect (0, kH, kW, kDrawer); g.setColour (boxLine); g.fillRect (0, kH, kW, 1);
        g.setColour (dim); g.setFont (font (10.5f)); g.drawText ("HEAR ONLY WHAT TARNISH ADDS", 16, kH + 78, 300, 22, juce::Justification::centredLeft);
    }
}

// everything that never moves is drawn once into an image (again when the window's scale, the drawer or the medium changes)
void TarnishUI::paint (juce::Graphics& g)
{
    const float scale = (float) g.getInternalContext().getPhysicalPixelScaleFactor();
    if (! back.isValid() || std::abs (scale - backScale) > 0.01f || backDrawer != drawer || backMedium != shownMedium)
    {
        backScale = scale; backDrawer = drawer; backMedium = shownMedium; back = juce::Image (juce::Image::RGB, juce::roundToInt ((float) getWidth() * scale), juce::roundToInt ((float) getHeight() * scale), true);
        juce::Graphics b (back); b.addTransform (juce::AffineTransform::scale (scale)); paintBackground (b);
    }
    g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
    g.drawImage (back, getLocalBounds().toFloat());
}

void TarnishUI::refreshTexts()
{
    const int idx = proc.presetIndex(); shownPreset = idx;
    presetBtn.label = tar::factory()[(size_t) idx].name; presetBtn.glyph = 0; presetBtn.repaint();
    ab.label = proc.abSlot() == 0 ? "A | b" : "a | B"; ab.repaint();
}

void TarnishUI::tick()
{
    if (proc.presetIndex() != shownPreset) refreshTexts();
    const int med = (int) proc.param ("medium"); if (med != shownMedium) applyTheme (med);
    const int take = (int) proc.param ("take"); if (take != shownTake) { shownTake = take; coin.take = take; coin.repaint(); }
    coin.tick();
    auto& m = proc.meters(); meters.set (Meters::pos (m.in.load()), Meters::pos (m.out.load()));
    if (! readout.isBeingEdited()) readout.setText (juce::String (juce::roundToInt (coin.amount * 100)), juce::dontSendNotification);
    if (drawer)
    {
        static const char* nz[] = { "Own", "Hiss", "Crackle", "Hum 50", "Hum 60", "Static" }; static const char* dr[] = { "Natural", "Slow", "Fast", "1 bar", "1/2", "1/4" };
        static const char* d[] = { "Slap", "1/16", "1/8", "1/8 dot", "1/4" }; static const char* rm[] = { "Live Rm", "Rock Rm", "Wood Rm", "Chamber", "Chapel", "Scoring" };
        noise.set (nz[juce::jlimit (0, 5, (int) proc.param ("noise"))]); drift.set (dr[juce::jlimit (0, 5, (int) proc.param ("drift"))]);
        echo.set (d[juce::jlimit (0, 4, (int) proc.param ("etime"))]); room.set (rm[juce::jlimit (0, 5, (int) proc.param ("room"))]);
    }
}

void TarnishUI::presetMenu()
{
    juce::PopupMenu m; juce::String cat; int i = 0;
    for (auto& f : tar::factory()) { if (cat != f.cat) { cat = f.cat; m.addSectionHeader (cat); } m.addItem (i + 1, f.name, true, i == proc.presetIndex()); ++i; }   // (ids start at 1)
    m.setLookAndFeel (&look); m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetBtn).withMinimumWidth (214), [this] (int r) { if (r > 0) { proc.loadPreset (r - 1); refreshTexts(); } });
}
void TarnishUI::choiceMenu (const char* id, Choice& c)
{
    juce::PopupMenu m; auto* prm = dynamic_cast<juce::AudioParameterChoice*> (proc.apvts.getParameter (id)); if (prm == nullptr) return;
    for (int i = 0; i < prm->choices.size(); ++i) m.addItem (1 + i, prm->choices[i], true, i == prm->getIndex());
    const juce::String pid (id);
    m.setLookAndFeel (&look); m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&c), [this, pid] (int r) { if (r > 0) proc.setParam (pid, (float) (r - 1)); });
}

// ---- the window: the UI keeps its design size and is drawn scaled (60 to 200 %); the drawer makes it taller
TarnishEditor::TarnishEditor (TarnishProcessor& p) : AudioProcessorEditor (&p), proc (p), ui (p)
{
    addAndMakeVisible (ui);
    ui.onDrawer = [this] { fit ((double) getWidth() / TarnishUI::kW); };
    setResizable (true, true);
    fit (juce::jlimit (kMin, kMax, (double) p.apvts.state.getProperty ("uiScale", 1.0)));
    ready = true; startTimerHz (30);
}
void TarnishEditor::fit (double scale)
{
    const int w = TarnishUI::kW, h = ui.getHeight();
    getConstrainer()->setFixedAspectRatio ((double) w / h);
    setResizeLimits (juce::roundToInt (w * kMin), juce::roundToInt (h * kMin), juce::roundToInt (w * kMax), juce::roundToInt (h * kMax));
    setSize (juce::roundToInt (w * scale), juce::roundToInt (h * scale));
}
void TarnishEditor::resized()
{
    const float scale = (float) getWidth() / (float) TarnishUI::kW;
    ui.setTransform (juce::AffineTransform::scale (scale)); ui.setTopLeftPosition (0, 0);
    if (ready) proc.apvts.state.setProperty ("uiScale", scale, nullptr);
}
