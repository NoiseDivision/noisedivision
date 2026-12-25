#include "PluginEditor.h"
using namespace sui;

SpotlightUI::SpotlightUI (SpotlightProcessor& p)
    : proc (p), lens (p),
      matchAtt (*p.apvts.getParameter ("match"), [this] (float v) { match.on = v > 0.5f; match.repaint(); }),
      liveAtt (*p.apvts.getParameter ("live"), [this] (float v) { live.on = v > 0.5f; live.repaint(); }),
      speedAtt (*p.apvts.getParameter ("speed"), [this] (float v) { speedVal = v; speed.set (juce::String (juce::roundToInt (v)) + " ms"); }),
      dlevelAtt (*p.apvts.getParameter ("dlevel"), [this] (float v) { dlevelVal = v; dlevel.set (v < 0.5f ? juce::String ("Off") : juce::String (juce::roundToInt (v)) + " %"); })
{
    logo = juce::ImageCache::getFromMemory (BinaryData::spotlightlogo_png, BinaryData::spotlightlogo_pngSize);
    prev.glyph = 1; next.glyph = 2; adv.arrow = true; presetBtn.flat = true;
    for (auto* c : std::initializer_list<juce::Component*> { &lens, &prev, &next, &presetBtn, &ab, &help, &live, &match, &adv, &meters, &peakR, &readout, &key, &speed, &dly, &dstyle, &dlevel, &space, &hearOff, &hearEss, &hearRes }) addAndMakeVisible (c);
    setOpaque (true); setLookAndFeel (&look);
    for (int s = 0; s < spot::kStages; ++s) { trims[s] = std::make_unique<Trim> (p, kOrder[s]); addAndMakeVisible (*trims[s]); }
    prev.onClick = [this] { proc.stepPreset (-1); refreshTexts(); }; next.onClick = [this] { proc.stepPreset (1); refreshTexts(); };
    presetBtn.onClick = [this] { presetMenu(); };
    ab.onClick = [this] { proc.switchAB(); refreshTexts(); };
    match.onClick = [this] { matchAtt.setValueAsCompleteGesture (match.on ? 0.0f : 1.0f); };
    live.onClick = [this] { liveAtt.setValueAsCompleteGesture (live.on ? 0.0f : 1.0f); };
    adv.onClick = [this] { setDrawer (! drawer); if (onDrawer) onDrawer(); };
    key.onClick = [this] { keyMenu(); }; dly.onClick = [this] { choiceMenu ("dtime", dly); }; dstyle.onClick = [this] { choiceMenu ("dstyle", dstyle); }; space.onClick = [this] { choiceMenu ("stype", space); };
    speed.onDrag = [this] (float d) { if (std::abs (d) < 1.5f) speedFrom = speedVal; speedAtt.setValueAsCompleteGesture (juce::jlimit (0.0f, 200.0f, std::round (speedFrom + d * 0.5f))); };
    speed.onDouble = [this] { speedAtt.setValueAsCompleteGesture (proc.apvts.getParameter ("speed")->convertFrom0to1 (proc.apvts.getParameter ("speed")->getDefaultValue())); };
    speed.setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    dlevel.onDrag = [this] (float d) { if (std::abs (d) < 1.5f) dlevelFrom = dlevelVal; dlevelAtt.setValueAsCompleteGesture (juce::jlimit (0.0f, 150.0f, std::round (dlevelFrom + d * 0.5f))); };
    dlevel.onDouble = [this] { dlevelAtt.setValueAsCompleteGesture (std::round (spot::factory()[(size_t) juce::jlimit (0, (int) spot::factory().size() - 1, proc.presetIndex())].v.dlySend * 100.0f)); };
    dlevel.setMouseCursor (juce::MouseCursor::UpDownResizeCursor);

    readout.setJustificationType (juce::Justification::centred); readout.setFont (font (38.0f, false, 0.0f)); readout.setColour (juce::Label::textColourId, juce::Colours::white);
    readout.setColour (juce::Label::backgroundWhenEditingColourId, box); readout.setColour (juce::Label::textWhenEditingColourId, juce::Colours::white); readout.setColour (juce::Label::outlineWhenEditingColourId, accent);
    readout.setEditable (false, true, false);                                                     // double-click to type
    readout.onTextChange = [this] { proc.setParam ("amount", juce::jlimit (0.0f, 100.0f, readout.getText().retainCharacters ("0123456789.").getFloatValue())); };
    matchAtt.sendInitialUpdate(); liveAtt.sendInitialUpdate(); speedAtt.sendInitialUpdate(); dlevelAtt.sendInitialUpdate();
    // the "?" button: hover help for everything. Its state is remembered for all SPOTLIGHTs on this computer.
    prev.setTooltip ("Previous preset."); next.setTooltip ("Next preset.");
    presetBtn.setTooltip ("The preset: the character of every stage, and how far the knob takes each one. Click for the list. Loading one resets the trims; the knob stays where it is.");
    ab.setTooltip ("A | B: two sets of settings to compare. Click to switch to the other one.");
    help.setTooltip ("Help is on: hover over anything to see what it does. Click to turn the pop-ups off.");
    live.setTooltip ("LIVE: no latency, for recording through the plugin. TUNE and the limiter's look-ahead are off. Without LIVE the latency is 16 ms, and the host compensates for it.");
    match.setTooltip ("LEVEL MATCH: keeps the processed voice as loud as the untouched one, so the knob changes the sound and not the volume. It needs a few seconds of singing to settle.");
    adv.setTooltip ("ADVANCED: a trim for each stage, and the settings for tune, delay and space.");
    peakR.setTooltip ("PEAK: how much higher the chain leaves the voice's peaks standing over its loudness, over the last 10 seconds (true peak, measured before the safety limiter). "
                      "A level change reads 0; compression and limiting read below 0; peaks raised by the low cut or the EQ turning the phase read above. Red over 0.5 dB. "
                      "If it rises, take back the stage that does it (TONE, AIR), or leave LIVE off so the low cut runs in linear phase.");
    meters.setTooltip ("IN: the level coming in. OUT: the level going out (the limiter keeps it under -1 dBFS).");
    readout.setTooltip ("The knob's value. Double-click to type a number.");
    key.setTooltip ("KEY for TUNE. Auto listens to the voice and finds the key after a few phrases; choose the key and Major / Minor yourself if it guesses wrong. Chromatic = nearest semitone.");
    speed.setTooltip ("SPEED: how fast TUNE pulls a note to pitch. Under 10 ms is the hard, robotic sound; 20 to 50 ms is natural. Drag up or down, double-click = the preset's default.");
    dlevel.setTooltip ("DELAY LEVEL: how loud the echoes are, on their own. The SPACE trim moves the reverb and the delay together; this moves only the delay, and can bring one in on a preset that has none. Off to 150 %. Drag up or down, double-click = the preset's level.");
    dstyle.setTooltip ("DELAY STYLE: the machine the echo comes from. Clean; Studio (a fast tape, best for slap); Loop (a dark, wobbly tape loop); Bucket (dark analogue chips); Ensemble (bright chips with chorus); Rack and Dust (early digital); Diffuse (each repeat smears further). Every repeat goes through the machine again.");
    dly.setTooltip ("DELAY time: Slap is one short repeat in the middle; the note values follow the song's tempo and bounce left and right.");
    space.setTooltip ("SPACE: the reverb. Plate is smooth and bright, Room is short, Hall is long. The STUDIOS are rooms from AZIMOTH, heard through a pair of mics with the singer standing where a singer would: quieter than a reverb, more like the room the voice was recorded in.");
    for (int s = 0; s < spot::kStages; ++s) trims[s]->setTooltip (juce::String (SpotlightProcessor::stageName (kOrder[s])) + " trim: more or less of this stage than the preset gives. -100 = off, +100 = twice as much (and it brings in a stage the preset leaves out). Drag sideways, double-click = 0, double-click the number to type.");
    help.onClick = [this] { setHelp (! help.on); };
    hearOff.onClick = [this] { setListen (0); }; hearEss.onClick = [this] { setListen (1); }; hearRes.onClick = [this] { setListen (2); };
    hearOff.setTooltip ("Back to the normal sound.");
    hearEss.setTooltip ("Hear only what the de-esser takes away (made 12 dB louder). You should hear S's and nothing else: if words or notes come through, turn the DE-ESS trim down.");
    hearRes.setTooltip ("Hear only what the resonance suppressor takes away (made 12 dB louder): the narrow rings and whistles it found in this voice, room and microphone. It needs a few seconds of singing to find them.");
    { juce::PropertiesFile::Options o; o.applicationName = "Settings"; o.filenameSuffix = ".xml"; o.folderName = "Noise Division/SPOTLIGHT"; o.osxLibrarySubFolder = "Application Support"; settings = std::make_unique<juce::PropertiesFile> (o); }
    setHelp (settings->getBoolValue ("help", false));
    drawer = (bool) proc.apvts.state.getProperty ("advancedOpen", false); adv.open = adv.on = drawer;
    setListen (proc.listen.load()); setSize (kW, kH + (drawer ? kDrawer : 0)); refreshTexts();
}

SpotlightUI::~SpotlightUI() { proc.listen = 0; tips = nullptr; setLookAndFeel (nullptr); }

// hear only what is removed. It is never saved and never left on: closing the drawer or the window switches it off.
void SpotlightUI::setListen (int what)
{
    proc.listen = what; hearOff.on = what == 0; hearEss.on = what == 1; hearRes.on = what == 2;
    hearOff.repaint(); hearEss.repaint(); hearRes.repaint();
}

void SpotlightUI::setHelp (bool on)
{
    help.on = on; help.repaint();
    tips = on ? std::make_unique<juce::TooltipWindow> (this, 400) : nullptr;
    if (tips) tips->setLookAndFeel (&look);
    if (settings) { settings->setValue ("help", on); settings->saveIfNeeded(); }
}

void SpotlightUI::setDrawer (bool open)
{
    drawer = open; adv.open = adv.on = open; proc.apvts.state.setProperty ("advancedOpen", open, nullptr); if (! open) setListen (0);
    setSize (kW, kH + (open ? kDrawer : 0)); repaint();
}

void SpotlightUI::resized()
{
    prev.setBounds (172, 16, 28, 28); next.setBounds (378, 16, 28, 28); presetBtn.setBounds (200, 16, 178, 28); ab.setBounds (416, 14, 46, 32); help.setBounds (470, 14, 34, 32);
    lens.setBounds (0, 60, kW, 460); readout.setBounds (190, 522, 140, 40);
    meters.setBounds (50, 620, 116, 30); peakR.setBounds (16, 591, 150, 16); live.setBounds (178, 611, 56, 44); match.setBounds (244, 611, 116, 44); adv.setBounds (370, 611, 134, 44);
    const int w = (kW - 32 - 7 * 8) / 8;
    for (int s = 0; s < spot::kStages; ++s) { trims[s]->setBounds (16 + s * (w + 8), kH + 14, w, 58); trims[s]->setVisible (drawer); }
    const int c3 = (kW - 32 - 2 * 8) / 3; int i = 0;                   // tune and space on one row, the delay on the next
    for (auto* c : { &key, &speed, &space }) { c->setBounds (16 + i++ * (c3 + 8), kH + 110, c3, 36); c->setVisible (drawer); }
    i = 0; for (auto* c : { &dly, &dstyle, &dlevel }) { c->setBounds (16 + i++ * (c3 + 8), kH + 154, c3, 36); c->setVisible (drawer); }
    hearOff.setBounds (206, kH + 78, 52, 22); hearEss.setBounds (264, kH + 78, 100, 22); hearRes.setBounds (370, kH + 78, 134, 22);
    for (auto* c : { &hearOff, &hearEss, &hearRes }) c->setVisible (drawer);
}

void SpotlightUI::paintBackground (juce::Graphics& g)
{
    g.fillAll (bg);
    g.setColour (juce::Colours::black); g.fillRect (0, 0, kW, 60);
    g.drawImage (logo, juce::Rectangle<float> (10, 12, 146, 46), juce::RectanglePlacement::stretchToFit);
    g.setColour (line); g.fillRect (0, 60, kW, 1);
    {   // the preset bar
        juce::Rectangle<float> r (172, 14, 234, 32); g.setColour (box); g.fillRoundedRectangle (r, 6); g.setColour (boxLine); g.drawRoundedRectangle (r.reduced (0.5f), 6, 1);
    }
    g.setColour (dim); g.setFont (font (11.0f, true, 0.18f)); g.drawText ("AMOUNT", 0, 562, kW, 14, juce::Justification::centred);
    g.setColour (juce::Colour (0xff6a6b75)); g.setFont (font (9.5f, false, 0.05f)); g.drawText ("v" JucePlugin_VersionString, kW - 136, 564, 120, 12, juce::Justification::centredRight);
    g.setColour (line); g.fillRect (0, 586, kW, 1);
    g.setColour (dim); g.setFont (font (10.5f)); g.drawText ("IN", 16, 616, 30, 14, juce::Justification::centredLeft); g.drawText ("OUT", 16, 636, 30, 14, juce::Justification::centredLeft);
    if (drawer)
    {
        g.setColour (juce::Colour (0xff0b0b0d)); g.fillRect (0, kH, kW, kDrawer); g.setColour (boxLine); g.fillRect (0, kH, kW, 1);
        g.setColour (dim); g.setFont (font (10.5f)); g.drawText ("HEAR WHAT IS REMOVED", 16, kH + 78, 186, 22, juce::Justification::centredLeft);
    }
}

// everything that never moves is drawn once into an image (again when the window's scale or the drawer changes)
void SpotlightUI::paint (juce::Graphics& g)
{
    const float scale = (float) g.getInternalContext().getPhysicalPixelScaleFactor();
    if (! back.isValid() || std::abs (scale - backScale) > 0.01f || backDrawer != drawer)
    {
        backScale = scale; backDrawer = drawer; back = juce::Image (juce::Image::RGB, juce::roundToInt ((float) getWidth() * scale), juce::roundToInt ((float) getHeight() * scale), true);
        juce::Graphics b (back); b.addTransform (juce::AffineTransform::scale (scale)); paintBackground (b);
    }
    g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
    g.drawImage (back, getLocalBounds().toFloat());
}

void SpotlightUI::refreshTexts()
{
    const int idx = proc.presetIndex(); shownPreset = idx;
    presetBtn.label = spot::factory()[(size_t) idx].name; presetBtn.glyph = 0; presetBtn.repaint();
    ab.label = proc.abSlot() == 0 ? "A | b" : "a | B"; ab.repaint();
}

void SpotlightUI::tick()
{
    if (proc.presetIndex() != shownPreset) refreshTexts();
    lens.tick();
    auto& m = proc.meters(); meters.set (Meters::pos (m.in.load()), Meters::pos (m.out.load())); peakR.set (m.peakOk.load(), m.peakDb.load());
    if (! readout.isBeingEdited()) readout.setText (juce::String (juce::roundToInt (lens.amount * 100)), juce::dontSendNotification);
    if (drawer)
    {
        key.set (proc.keyText());
        static const char* d[] = { "Slap", "1/16", "1/8", "1/8 dot", "1/4" }; static const char* sp[] = { "Plate", "Room", "Hall", "Live Rm", "Rock Rm", "Wood Rm", "Chamber", "Chapel", "Scoring" };
        static const char* ds[] = { "Clean", "Studio", "Loop", "Bucket", "Ensemble", "Rack", "Dust", "Diffuse" };
        dly.set (d[juce::jlimit (0, 4, (int) proc.param ("dtime"))]); dstyle.set (ds[juce::jlimit (0, 7, (int) proc.param ("dstyle"))]); space.set (sp[juce::jlimit (0, 8, (int) proc.param ("stype"))]);
    }
}

void SpotlightUI::presetMenu()
{
    juce::PopupMenu m; juce::String cat; int i = 0;
    for (auto& f : spot::factory()) { if (cat != f.cat) { cat = f.cat; m.addSectionHeader (cat); } m.addItem (i + 1, f.name, true, i == proc.presetIndex()); ++i; }   // (ids start at 1)
    m.setLookAndFeel (&look); m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetBtn).withMinimumWidth (214), [this] (int r) { if (r > 0) { proc.loadPreset (r - 1); refreshTexts(); } });
}
void SpotlightUI::keyMenu()
{
    juce::PopupMenu m; const int k = (int) proc.param ("key"), sc = (int) proc.param ("scale");
    static const char* names[] = { "Auto (listens to the voice)", "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    for (int i = 0; i < 13; ++i) m.addItem (1 + i, names[i], true, i == k);
    m.addSeparator(); m.addItem (101, "Major", true, sc == 0); m.addItem (102, "Minor", true, sc == 1); m.addItem (103, "Chromatic (nearest semitone)", true, sc == 2);
    m.setLookAndFeel (&look); m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&key), [this] (int r) { if (r >= 101) proc.setParam ("scale", (float) (r - 101)); else if (r > 0) proc.setParam ("key", (float) (r - 1)); });
}
static bool pidIs (const char* a, const char* b) { return juce::String (a) == b; }
void SpotlightUI::choiceMenu (const char* id, Choice& c)
{
    juce::PopupMenu m; auto* prm = dynamic_cast<juce::AudioParameterChoice*> (proc.apvts.getParameter (id)); if (prm == nullptr) return;
    for (int i = 0; i < prm->choices.size(); ++i)
    {
        if (pidIs (id, "stype") && i == 0) m.addSectionHeader ("REVERBS");
        if (pidIs (id, "stype") && i == spot::LiveRoomSp) m.addSectionHeader ("STUDIOS (from AZIMOTH)");
        m.addItem (1 + i, prm->choices[i], true, i == prm->getIndex());
    }
    const juce::String pid (id);
    m.setLookAndFeel (&look); m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&c), [this, pid] (int r) { if (r > 0) proc.setParam (pid, (float) (r - 1)); });
}

// ---- the window: the UI keeps its design size and is drawn scaled (60 to 200 %); the drawer makes it taller
SpotlightEditor::SpotlightEditor (SpotlightProcessor& p) : AudioProcessorEditor (&p), proc (p), ui (p)
{
    addAndMakeVisible (ui);
    ui.onDrawer = [this] { fit ((double) getWidth() / SpotlightUI::kW); };
    setResizable (true, true);
    fit (juce::jlimit (kMin, kMax, (double) p.apvts.state.getProperty ("uiScale", 1.0)));
    ready = true; startTimerHz (30);
}
void SpotlightEditor::fit (double scale)
{
    const int w = SpotlightUI::kW, h = ui.getHeight();
    getConstrainer()->setFixedAspectRatio ((double) w / h);
    setResizeLimits (juce::roundToInt (w * kMin), juce::roundToInt (h * kMin), juce::roundToInt (w * kMax), juce::roundToInt (h * kMax));
    setSize (juce::roundToInt (w * scale), juce::roundToInt (h * scale));
}
void SpotlightEditor::resized()
{
    const float scale = (float) getWidth() / (float) SpotlightUI::kW;
    ui.setTransform (juce::AffineTransform::scale (scale)); ui.setTopLeftPosition (0, 0);
    if (ready) proc.apvts.state.setProperty ("uiScale", scale, nullptr);
}
