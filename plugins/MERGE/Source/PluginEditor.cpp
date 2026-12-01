#include "PluginEditor.h"

using namespace mgc;

namespace
{
const juce::Rectangle<int> kList { 20, 86, 330, 476 }, kChamber { 366, 86, 578, 476 }, kCompound { 960, 86, 300, 476 },
                           kAssay { 20, 580, 700, 280 }, kShaper { 736, 580, 316, 280 }, kKnobs { 1068, 580, 192, 280 };
constexpr float kPlotX0 = 38.0f, kPlotW = 664.0f, kPlotY = 612.0f, kPlotH = 118.0f, kBarY = 738.0f, kBarH = 24.0f;
const juce::Rectangle<int> kEnv { 752, 610, 284, 72 };   // the master shaper's picture

juce::String roleOf (const juce::String& sym)
{
    const std::pair<const char*, const char*> m[] = { { "Kk", "KICK" }, { "Sb", "SUB" }, { "Sn", "SNARE" }, { "Cl", "CLAP" }, { "Rm", "RIM" }, { "Ht", "HAT" },
                                                      { "Tm", "TOM" }, { "Nz", "NOISE" }, { "Cr", "CRASH" }, { "Rd", "RIDE" }, { "Sh", "SHAKER" }, { "Pc", "PERC" } };
    for (const auto& [a, b] : m) if (sym == a) return b;
    return "HIT";
}
juce::String ms (float v, int dec = 2) { return (v > 0.0005f ? "+" : "") + juce::String (std::abs (v) < 0.0005f ? 0.0f : v, dec) + " ms"; }
juce::String dbs (double v) { return (v > 0.05 ? "+" : "") + juce::String (std::abs (v) < 0.05 ? 0.0 : v, 1); }
juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }
}

//==============================================================================
double FineSlider::getValueFromText (const juce::String& text)
{
    const auto t = text.trim().replaceCharacter (',', '.').toLowerCase();
    if (t.contains ("full") || t.contains ("max")) return getMaximum();
    if (! t.containsAnyOf ("0123456789")) return getValue();
    return juce::jlimit (getMinimum(), getMaximum(), t.retainCharacters ("0123456789.-+").getDoubleValue());
}

void FineSlider::mouseDown (const juce::MouseEvent& e)
{
    if (typing != nullptr) return;
    juce::Slider::mouseDown (e);          // the host's gesture starts here; Alt-click resets
    dragging = ! e.mods.isAltDown() && ! e.mods.isPopupMenu();
    acc = getValue(); lastY = e.position.y;
}

void FineSlider::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging || ! isEnabled()) return;
    const float dy = lastY - e.position.y; lastY = e.position.y;
    const double perPx = (getMaximum() - getMinimum()) / pixelsForRange * (e.mods.isShiftDown() ? 0.1 : 1.0);
    acc = juce::jlimit (getMinimum(), getMaximum(), acc + dy * perPx);
    setValue (acc, juce::sendNotificationSync);
}

void FineSlider::mouseUp (const juce::MouseEvent& e)
{
    dragging = false;
    juce::Slider::mouseUp (e);
}

void FineSlider::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (! isEnabled() || typing != nullptr) return;
    const double step = juce::jmax (getInterval(), (getMaximum() - getMinimum()) * 0.01) * (e.mods.isShiftDown() ? 0.1 : 1.0);
    const float d = std::abs (w.deltaY) > std::abs (w.deltaX) ? w.deltaY : -w.deltaX;
    if (d != 0) setValue (getValue() + (d > 0 ? step : -step) * (w.isReversed ? -1 : 1), juce::sendNotificationSync);
}

void FineSlider::mouseDoubleClick (const juce::MouseEvent&)
{
    if (! doubleClickResets) { startTyping(); return; }
    acc = def; dragging = false;
    setValue (def, juce::sendNotificationSync);
}

void FineSlider::startTyping (juce::Component* host, juce::Rectangle<int> area)
{
    if (! isEnabled() || typing != nullptr) return;
    typing = std::make_unique<juce::TextEditor>();
    auto& t = *typing;
    if (auto* l = dynamic_cast<MergeLookAndFeel*> (&getLookAndFeel())) t.setFont (l->labSemi (11.5f));
    t.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff050505));
    t.setColour (juce::TextEditor::textColourId, acid);
    t.setColour (juce::TextEditor::highlightColourId, acidDeep);
    t.setColour (juce::TextEditor::highlightedTextColourId, acid);
    t.setColour (juce::CaretComponent::caretColourId, acid);
    t.setColour (juce::TextEditor::outlineColourId, acid);
    t.setColour (juce::TextEditor::focusedOutlineColourId, acid);
    t.setJustification (juce::Justification::centred);
    t.setIndents (2, 0); t.setBorder ({});
    t.setText (getTextFromValue (getValue()).upToFirstOccurrenceOf (" ", false, false), false);
    if (host != nullptr) { t.setBounds (area); host->addAndMakeVisible (t); }
    else { t.setBounds (getLocalBounds()); addAndMakeVisible (t); }
    t.onReturnKey = [this] { finishTyping (true); };
    t.onEscapeKey = [this] { finishTyping (false); };
    t.onFocusLost = [this] { finishTyping (true); };
    t.grabKeyboardFocus(); t.selectAll();
}

void FineSlider::finishTyping (bool apply)
{
    if (typing == nullptr || ! typing->isVisible()) return;
    const auto text = typing->getText();
    typing->setVisible (false);
    if (apply) setValue (getValueFromText (text), juce::sendNotificationSync);
    juce::Component::SafePointer<FineSlider> safe (this);
    juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->typing.reset(); });
}

//==============================================================================
SpecimenRow::SpecimenRow (MergeProcessor& p, MergeLookAndFeel& l, int s)
    : proc (p), lnf (l), slot (s),
      gain ("GAIN", -36, 12, 0.1, 0, [] (double v) { return dbs (v); }),
      tune ("TUNE", -12, 12, 0.01, 0, [] (double v) { return (v > 0.005 ? "+" : "") + juce::String (std::abs (v) < 0.005 ? 0.0 : v, 2); }),
      nudge ("NUDGE", -5, 5, 0.01, 0, [] (double v) { return (v > 0.005 ? "+" : "") + juce::String (std::abs (v) < 0.005 ? 0.0 : v, 2); })
{
    for (auto* b : { &flip, &mute, &remove }) { b->getProperties().set ("kind", "mini"); addAndMakeVisible (*b); }
    flip.setTooltip (u8 ("\xc3\x98: flips this layer's polarity. MERGE picks the polarity that keeps the most weight; this turns its choice around."));
    mute.setTooltip ("M: leave this layer out of the compound.");
    remove.setTooltip ("Remove this layer.");
    flip.onClick = [this] { proc.setLayer (slot, MergeProcessor::Flip, view.flipInvert ? 0.0f : 1.0f); };
    mute.onClick = [this] { proc.setLayer (slot, MergeProcessor::Mute, view.mute ? 0.0f : 1.0f); };
    remove.onClick = [this] { proc.removeLayer (slot); };
    gain.setTooltip ("GAIN: this layer's level in the compound, in dB. Drag up or down (Shift: finer), double-click to type, Alt-click for 0.");
    tune.setTooltip ("TUNE: this layer's pitch, in semitones. Tune layers to each other so they don't beat.");
    nudge.setTooltip ("NUDGE: moves this layer by hand after MERGE has aligned it, in ms.");
    gain.onValueChange = [this] { proc.setLayer (slot, MergeProcessor::Gain, (float) gain.getValue()); };
    tune.onValueChange = [this] { proc.setLayer (slot, MergeProcessor::Tune, (float) tune.getValue()); };
    nudge.onValueChange = [this] { proc.setLayer (slot, MergeProcessor::Nudge, (float) nudge.getValue()); };
    for (auto* d : { &gain, &tune, &nudge }) addAndMakeVisible (*d);
    setTooltip ("A specimen: one layer. Click its tile to make it the LEAD, the layer the others are aligned to.");
}

void SpecimenRow::refresh (const MergeProcessor::LayerView& v, const mg::Result* r, bool isLead, bool rx)
{
    view = v; lead = isLead; react = rx;
    gain.setValue (v.gainDb, juce::dontSendNotification);
    tune.setValue (v.tune, juce::dontSendNotification);
    nudge.setValue (v.nudgeMs, juce::dontSendNotification);
    nudge.setEnabled (rx);
    flip.setToggleState (v.flipInvert, juce::dontSendNotification);
    mute.setToggleState (v.mute, juce::dontSendNotification);
    if (r != nullptr && slot < (int) r->layers.size() && r->layers[(size_t) slot].active)
    { wave = r->layers[(size_t) slot].wave; offsetMs = r->layers[(size_t) slot].offsetMs; flipped = r->layers[(size_t) slot].flipped; }
    else { wave.clear(); offsetMs = 0; flipped = false; }
    repaint();
}

juce::Rectangle<int> SpecimenRow::tileArea() const { const int t = juce::jmin (46, getHeight() - 10); return { 10, (getHeight() - t) / 2, 40, t }; }

void SpecimenRow::resized()
{
    const int h = getHeight(), x = 62, right = getWidth() - 26;
    remove.setBounds (getWidth() - 22, 5, 16, 16);
    const int cy = h - 24;
    flip.setBounds (x, cy, 22, 18);
    mute.setBounds (x + 26, cy, 22, 18);
    const int dw = (right - (x + 52)) / 3;
    gain.setBounds (x + 52, cy, dw - 3, 18);
    tune.setBounds (x + 52 + dw, cy, dw - 3, 18);
    nudge.setBounds (x + 52 + 2 * dw, cy, dw - 3, 18);
}

void SpecimenRow::mouseUp (const juce::MouseEvent& e)
{
    if (tileArea().expanded (4).contains (e.getPosition()) && ! e.mouseWasDraggedSinceMouseDown()) proc.setLead (slot);
}

void SpecimenRow::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (panel); g.fillRoundedRectangle (r, 8.0f);
    g.setColour (lead ? acid : line); g.drawRoundedRectangle (r, 8.0f, 1.0f);
    const auto col = layer (slot);
    // the element tile
    const auto t = tileArea().toFloat();
    g.setColour (lead ? acidDeep : juce::Colour (0xff0f0f0f)); g.fillRoundedRectangle (t, 3.0f);
    g.setColour (lead ? acid : juce::Colour (0xff55554f)); g.drawRoundedRectangle (t, 3.0f, 1.0f);
    g.setColour (lead ? acid : col);
    g.setFont (lnf.lab (8.5f)); g.drawText (juce::String (slot + 1).paddedLeft ('0', 2), t.reduced (3, 1), juce::Justification::topLeft);
    g.setFont (lnf.head (t.getHeight() > 40 ? 18.0f : 15.0f)); g.drawText (view.sym, t.withTrimmedTop (8), juce::Justification::centred);
    if (view.mute) { g.setColour (juce::Colour (0xb0141414)); g.fillRoundedRectangle (t, 3.0f); }

    // name, status, file
    const int x = 62, w = getWidth() - x - 30;
    g.setFont (lnf.head (13.0f)); g.setColour (view.mute ? faint : text);
    g.drawText (lead ? "LEAD" : roleOf (view.sym), x, 5, w, 16, juce::Justification::centredLeft);
    juce::String st = view.missing ? "MISSING" : (view.mute ? "MUTED" : (lead ? (react ? "REFERENCE" : "RAW") : (react ? ms (offsetMs) : "RAW")));
    if (flipped && ! view.missing && ! view.mute) st << "  " << u8 ("\xc3\x98");
    g.setFont (lnf.lab (10.0f)); g.setColour (view.missing ? juce::Colour (0xffff6b5e) : (lead ? acid : dim));
    g.drawText (st, x, 5, w, 16, juce::Justification::centredRight);
    g.setColour (dim); g.setFont (lnf.lab (10.0f));
    g.drawText (view.name, x, 20, w, 13, juce::Justification::centredLeft, true);
    // the waveform, as placed
    const int wy = 34, wh = getHeight() - 24 - wy - 3;
    if (wh >= 8 && ! wave.empty())
    {
        float pk = 1e-6f; for (auto v : wave) pk = std::max (pk, std::abs (v));
        juce::Path p;
        for (size_t i = 0; i < wave.size(); ++i)
        {
            const float px = (float) x + (float) w * (float) i / (float) (wave.size() - 1), py = (float) wy + wh * 0.5f - wave[i] / pk * wh * 0.45f;
            if (i == 0) p.startNewSubPath (px, py); else p.lineTo (px, py);
        }
        g.setColour (view.mute ? faint.withAlpha (0.4f) : col); g.strokePath (p, juce::PathStrokeType (1.1f));
    }
    // the vial: the gain
    const auto vial = juce::Rectangle<float> ((float) getWidth() - 20, 26, 12, (float) getHeight() - 34);
    juce::Path tube; tube.startNewSubPath (vial.getX(), vial.getY()); tube.lineTo (vial.getX(), vial.getBottom() - 6);
    tube.addCentredArc (vial.getCentreX(), vial.getBottom() - 6, 6, 6, 0, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, false);
    tube.lineTo (vial.getRight(), vial.getY());
    const float lvl = juce::jlimit (0.03f, 1.0f, (view.gainDb + 36.0f) / 48.0f);
    auto liquid = vial.reduced (2.5f, 0).withTrimmedTop ((vial.getHeight() - 4) * (1.0f - lvl));
    liquid.removeFromBottom (1.5f);
    g.setColour (lead ? acid : faint); g.fillRoundedRectangle (liquid, 3.5f);
    g.setColour (line2); g.strokePath (tube, juce::PathStrokeType (1.2f));
}

//==============================================================================
MergeUI::MergeUI (MergeProcessor& p) : proc (p)
{
    setLookAndFeel (&lnf);
    logo = juce::ImageCache::getFromMemory (BinaryData::merge_logo_png, BinaryData::merge_logo_pngSize);
    juce::PropertiesFile::Options o; o.applicationName = "Settings"; o.filenameSuffix = ".xml"; o.folderName = "Noise Division/MERGE"; o.osxLibrarySubFolder = "Application Support";
    settingsFile = std::make_unique<juce::PropertiesFile> (o);

    for (int i = 0; i < mg::kMaxLayers; ++i) { rows.add (new SpecimenRow (proc, lnf, i)); addChildComponent (rows.getLast()); }
    addBtn.setButtonText (u8 ("+ ADD SPECIMEN \xc2\xb7 DROP A SAMPLE"));
    addBtn.getProperties().set ("kind", "dashed");
    addBtn.setTooltip ("Add drum samples (WAV, AIFF, FLAC, MP3), up to 8. Or drop them anywhere on MERGE.");
    addBtn.onClick = [this] { addFiles(); };
    react.getProperties().set ("kind", "primary"); react.setClickingTogglesState (true);
    react.setTooltip ("REACT: on, the layers are aligned, phase-matched, focused and shaped into one hit. Off, they're just stacked, as a DAW would: click to compare.");
    reactA = std::make_unique<juce::ButtonParameterAttachment> (*proc.apvts.getParameter ("react"), react);
    exportBtn.getProperties().set ("kind", "big"); dragBtn.getProperties().set ("kind", "big"); testBtn.getProperties().set ("kind", "big");
    exportBtn.setTooltip ("Save the compound as a 24-bit WAV.");
    dragBtn.setTooltip ("Drag this into your DAW (or a sampler) to drop the compound there as a WAV.");
    testBtn.setTooltip ("Play the compound. MIDI plays it too: C3 at its own pitch, other notes higher or lower.");
    exportBtn.onClick = [this] { exportFile(); };
    testBtn.onClick = [this] { proc.audition (0.9f); };
    dragBtn.addMouseListener (this, false);
    helpBtn.getProperties().set ("kind", "mini");
    helpBtn.onClick = [this] { setHelp (! helpBtn.getToggleState()); };
    for (auto* b : { &addBtn, &react, &exportBtn, &dragBtn, &testBtn, &helpBtn }) addAndMakeVisible (*b);

    auto knob = [this] (Knob& k, const char* id, const char* name, const char* tip)
    {
        k.name = name;
        k.s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        k.s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        k.s.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        k.s.setTooltip (tip);
        k.s.pixelsForRange = 500.0f;
        k.s.doubleClickResets = true;
        addAndMakeVisible (k.s);
        k.valueSpot.setTooltip ("Double-click to type a value.");
        k.valueSpot.setMouseCursor (juce::MouseCursor::IBeamCursor);
        k.valueSpot.onDoubleClick = [this, &k] { k.s.startTyping (this, k.valueSpot.getBounds().withSizeKeepingCentre (juce::jmax (64, k.valueSpot.getWidth()), 20)); };
        addAndMakeVisible (k.valueSpot);
        k.a = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, k.s);
        auto* prm = proc.apvts.getParameter (id);
        k.s.setDefault (prm->convertFrom0to1 (prm->getDefaultValue()));
        k.s.onValueChange = [this] { repaint (kKnobs); repaint (kShaper); };
    };
    knob (catalyst, "catalyst", "CATALYST", "CATALYST: how far each layer's phase is turned toward the lead's, in the bands they share. 0 % aligns the attacks only.");
    knob (focus, "focus", "FOCUS", "FOCUS: how far the layers that don't own a band are turned down in it. 0 %: every layer everywhere; 100 %: each band only from its owner.");
    knob (tail, "tail", "TAIL", "TAIL: how long the compound lasts. It fades out over the last part. FULL keeps the longest layer.");
    knob (output, "output", "OUTPUT", "OUTPUT: the compound's level. With CLIP on, it drives into the clipper.");
    knob (mAtk, "mAtk", "ATTACK", "ATTACK: more or less of the whole hit's front, in dB.");
    knob (mPump, "mPump", "PUMP", "PUMP: more or less of the body right after the front (where the hit turns into its ring), in dB.");
    knob (mSus, "mSus", "SUSTAIN", "SUSTAIN: more or less of what rings after the hit, in dB.");
    knob (mSpeed, "mSpeed", "SPEED", "SPEED: how quickly the shaper follows the hit. Faster: a shorter front and body; slower: longer ones.");
    clipBtn.getProperties().set ("kind", "mini"); clipBtn.setClickingTogglesState (true);
    clipBtn.setTooltip ("CLIP: a clipper at the very end (after OUTPUT): it shaves the peaks off at the ceiling. 4x oversampled.");
    clipA = std::make_unique<juce::ButtonParameterAttachment> (*proc.apvts.getParameter ("clip"), clipBtn);
    addAndMakeVisible (clipBtn);
    clipCeil = std::make_unique<DragValue> ("CEIL", -18, 0, 0.1, -0.3, [] (double v) { return dbs (v); });
    clipSoft = std::make_unique<DragValue> ("SOFT", 0, 100, 1, 30, [] (double v) { return juce::String (juce::roundToInt (v)) + "%"; });
    clipCeil->setTooltip ("CEIL: the clipper's ceiling, in dB. Nothing goes over it.");
    clipSoft->setTooltip ("SOFT: 0 % is a hard clip; higher bends the peaks into the ceiling more gently, starting lower.");
    addAndMakeVisible (*clipCeil); addAndMakeVisible (*clipSoft);
    clipCeilA = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "clipCeil", *clipCeil);
    clipSoftA = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "clipSoft", *clipSoft);

    keyBtn.getProperties().set ("kind", "big");
    keyBtn.setTooltip ("KEY: tunes the compound to a note (to the nearest octave, at most 6 semitones away), for TEST HIT, MIDI, EXPORT and DRAG TO DAW. MERGE finds the hit's own pitch first.");
    keyBtn.onClick = [this] { showKeyMenu(); };
    for (auto* b : { &assayReset, &shaperReset }) { b->getProperties().set ("kind", "mini"); addAndMakeVisible (*b); }
    assayReset.setTooltip ("Reset the assay: crossovers, band owners, ATTACK and SUSTAIN.");
    shaperReset.setTooltip ("Reset the master shaper: ATTACK, PUMP, SUSTAIN and SPEED.");
    assayReset.onClick = [this] { resetParams ({ "x1", "x2", "x3", "own0", "own1", "own2", "own3", "atk0", "atk1", "atk2", "atk3", "sus0", "sus1", "sus2", "sus3" }); };
    shaperReset.onClick = [this] { resetParams ({ "mAtk", "mPump", "mSus", "mSpeed" }); };
    addAndMakeVisible (keyBtn);

    for (int b = 0; b < mg::kBands; ++b)
    {
        atk[b] = std::make_unique<DragValue> ("ATK", -12, 12, 0.1, 0, [] (double v) { return dbs (v); });
        sus[b] = std::make_unique<DragValue> ("SUS", -12, 12, 0.1, 0, [] (double v) { return dbs (v); });
        atk[b]->setTooltip (juce::String (mg::bandName (b)) + " ATTACK: more or less of the hit's front in this band, in dB.");
        sus[b]->setTooltip (juce::String (mg::bandName (b)) + " SUSTAIN: more or less of what rings after the hit in this band, in dB.");
        addAndMakeVisible (*atk[b]); addAndMakeVisible (*sus[b]);
        atkA[b] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "atk" + juce::String (b), *atk[b]);
        susA[b] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "sus" + juce::String (b), *sus[b]);
    }

    // a hexagon grid, drawn once, behind the reaction chamber
    hex = juce::Image (juce::Image::ARGB, kChamber.getWidth() * 2, (kChamber.getHeight() - 26) * 2, true, juce::SoftwareImageType());
    {
        juce::Graphics hg (hex); hg.addTransform (juce::AffineTransform::scale (2.0f));
        hg.setColour (acid.withAlpha (0.06f));
        for (float y = 0; y < hex.getHeight() / 2 + 50; y += 48.5f)
            for (float x = 0; x < hex.getWidth() / 2 + 30; x += 28.0f)
            {
                juce::Path h; h.startNewSubPath (x + 14, y); h.lineTo (x + 28, y + 8.08f); h.lineTo (x + 28, y + 24.25f); h.lineTo (x + 14, y + 32.33f);
                h.lineTo (x, y + 24.25f); h.lineTo (x, y + 8.08f); h.closeSubPath(); h.startNewSubPath (x + 14, y + 32.33f); h.lineTo (x + 14, y + 48.5f);
                hg.strokePath (h, juce::PathStrokeType (1.0f));
            }
    }

    setHelp (settingsFile->getBoolValue ("help", false));
    setSize (kW, kH);
    timerCallback();
    startTimerHz (20);
}

MergeUI::~MergeUI()
{
    stopTimer();
    dragBtn.removeMouseListener (this);
    tips.reset();
    setLookAndFeel (nullptr);
}

void MergeUI::setHelp (bool on)
{
    helpBtn.setToggleState (on, juce::dontSendNotification);
    helpBtn.setTooltip (on ? "Help is on: hover over anything. Click to turn it off." : "Help: explanations pop up when you hover. Click to turn them on.");
    tips = on ? std::make_unique<juce::TooltipWindow> (this, 500) : nullptr;
    if (tips) tips->setLookAndFeel (&lnf);
    settingsFile->setValue ("help", on);
}

float MergeUI::hzToX (float f) const { return kPlotX0 + kPlotW * std::log10 (juce::jlimit (20.0f, 20000.0f, f) / 20.0f) / 3.0f; }
float MergeUI::xToHz (float x) const { return 20.0f * std::pow (10.0f, 3.0f * juce::jlimit (0.0f, 1.0f, (x - kPlotX0) / kPlotW)); }

void MergeUI::layoutRows()
{
    int n = 0; for (int i = 0; i < mg::kMaxLayers; ++i) if (proc.layer (i).used) ++n;
    const int top = kList.getY() + 24, bottom = kList.getBottom() - (n < mg::kMaxLayers ? 46 : 0);
    const int gap = 6, h = n > 0 ? juce::jlimit (50, 78, (bottom - top - (n - 1) * gap) / n) : 0;
    int y = top;
    for (int i = 0; i < mg::kMaxLayers; ++i)
    {
        const bool used = i < n;
        rows[i]->setVisible (used);
        if (used) { rows[i]->setBounds (kList.getX(), y, kList.getWidth(), h); y += h + gap; }
    }
    addBtn.setVisible (n < mg::kMaxLayers);
    addBtn.setBounds (kList.getX(), n == 0 ? kList.getY() + 24 : juce::jmin (y, kList.getBottom() - 40), kList.getWidth(), n == 0 ? kList.getHeight() - 24 : 40);
}

void MergeUI::resized()
{
    layoutRows();
    const int cx = kCompound.getX(), cw = kCompound.getWidth();
    react.setBounds (cx, 364, cw, 58);
    exportBtn.setBounds (cx, 432, cw / 2 - 4, 40);
    dragBtn.setBounds (cx + cw / 2 + 4, 432, cw / 2 - 4, 40);
    testBtn.setBounds (cx, 480, cw - 112, 36);
    keyBtn.setBounds (cx + cw - 104, 480, 104, 36);
    assayReset.setBounds (kAssay.getRight() - 18 - 52, kAssay.getY() + 9, 52, 18);
    shaperReset.setBounds (kShaper.getRight() - 16 - 52, kShaper.getY() + 9, 52, 18);
    helpBtn.setBounds (kW - 20 - 32, 16, 32, 32);
    Knob* ks[] = { &catalyst, &focus, &tail, &output };
    for (int i = 0; i < 4; ++i) ks[i]->s.setBounds (kKnobs.getX() + 16 + (i % 2) * 80 + 10, kKnobs.getY() + 18 + (i / 2) * 112, 60, 60);
    Knob* ms[] = { &mAtk, &mPump, &mSus, &mSpeed };
    const int mw = kEnv.getWidth() / 4;
    for (int i = 0; i < 4; ++i) ms[i]->s.setBounds (kEnv.getX() + i * mw + (mw - 52) / 2, kEnv.getBottom() + 12, 52, 52);
    for (auto* k : { &catalyst, &focus, &tail, &output })
    { const auto b = k->s.getBounds(); k->valueSpot.setBounds (b.getX() - 10, b.getBottom() + 17, b.getWidth() + 20, 16); }
    for (auto* k : { &mAtk, &mPump, &mSus, &mSpeed })
    { const auto b = k->s.getBounds(); k->valueSpot.setBounds (b.getX() - 8, b.getBottom() + 14, b.getWidth() + 16, 15); }
    clipBtn.setBounds (kEnv.getX(), kShaper.getBottom() - 70, 56, 24);
    clipCeil->setBounds (kEnv.getX() + 62, kShaper.getBottom() - 70, 106, 24);
    clipSoft->setBounds (kEnv.getX() + 174, kShaper.getBottom() - 70, kEnv.getWidth() - 174, 24);
    timerCallback();
}

void MergeUI::timerCallback()
{
    const bool changed = proc.renderCount() != seenRender;
    if (changed) { seenRender = proc.renderCount(); res = proc.latest(); }
    int n = 0; for (int i = 0; i < mg::kMaxLayers; ++i) if (proc.layer (i).used) ++n;
    int shown = 0; for (auto* r : rows) if (r->isVisible()) ++shown;
    if (n != shown) layoutRows();
    const int lead = res != nullptr ? res->lead : -1;
    const bool rx = proc.apvts.getRawParameterValue ("react")->load() > 0.5f;
    for (int i = 0; i < mg::kMaxLayers; ++i) if (rows[i]->isVisible()) rows[i]->refresh (proc.layer (i), res.get(), i == lead, rx);
    // the bands' transient controls sit under their part of the band bar
    std::array<float, 3> xo; for (int i = 0; i < 3; ++i) xo[(size_t) i] = proc.apvts.getRawParameterValue ("x" + juce::String (i + 1))->load();
    std::sort (xo.begin(), xo.end());
    for (int b = 0; b < mg::kBands; ++b)
    {
        const float a = b == 0 ? kPlotX0 : hzToX (xo[(size_t) b - 1]), e = b == 3 ? kPlotX0 + kPlotW : hzToX (xo[(size_t) b]);
        // ATTACK over SUSTAIN, as wide as the band (but never narrower than they can be read, nor off the plot)
        const float w = juce::jlimit (64.0f, 120.0f, e - a - 6);
        const float x = juce::jmin (a + 3, kPlotX0 + kPlotW - w);
        atk[b]->setBounds (juce::roundToInt (x), (int) (kBarY + kBarH + 6), juce::roundToInt (w), 20);
        sus[b]->setBounds (juce::roundToInt (x), (int) (kBarY + kBarH + 30), juce::roundToInt (w), 20);
    }
    { const bool c = proc.apvts.getRawParameterValue ("clip")->load() > 0.5f; clipCeil->setEnabled (c); clipSoft->setEnabled (c); }
    {
        const int key = juce::roundToInt (proc.apvts.getRawParameterValue ("key")->load());
        keyBtn.setButtonText (key == 0 ? juce::String ("KEY: OFF") : "KEY: " + proc.apvts.getParameter ("key")->getCurrentValueAsText());
        keyBtn.setToggleState (key != 0, juce::dontSendNotification);
    }
    exportBtn.setEnabled (res != nullptr && res->active > 0);
    dragBtn.setEnabled (exportBtn.isEnabled()); testBtn.setEnabled (exportBtn.isEnabled());
    keyBtn.setEnabled (exportBtn.isEnabled());
    if (changed || proc.rendering()) repaint();
}

// ---- painting
void MergeUI::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    // header and the hazard stripe
    g.setColour (panel2); g.fillRect (0, 0, kW, 64);
    g.setColour (line); g.drawHorizontalLine (63, 0, (float) kW);
    if (logo.isValid())
    {
        const float h = 32.0f, w = h * logo.getWidth() / logo.getHeight();
        g.setOpacity (1.0f); g.drawImage (logo, juce::Rectangle<float> (20, 9, w, h));
    }
    g.setFont (lnf.lab (10.0f)); g.setColour (dim);
    g.drawText ("LAYER FUSION LAB", 20, 44, 200, 12, juce::Justification::centredLeft);
    {   // the readout: what the compound is
        const auto box = juce::Rectangle<float> ((float) kW / 2 - 300, 12, 600, 40);
        g.setColour (deep); g.fillRoundedRectangle (box, 4.0f); g.setColour (line); g.drawRoundedRectangle (box, 4.0f, 1.0f);
        const bool has = res != nullptr && res->active > 0;
        if (proc.rendering() || ! has)
        {
            g.setFont (lnf.lab (13.0f)); g.setColour (proc.rendering() ? acid : dim);
            g.drawText (proc.rendering() ? u8 ("REACTING\xe2\x80\xa6") : juce::String ("NO SPECIMENS YET"), box, juce::Justification::centred);
        }
        else
        {
            const juce::String pitch = res->pitchHz > 0 ? mg::noteName (res->pitchHz * std::pow (2.0f, res->tunedSemis / 12.0f)) : juce::String ("NOISE");
            const std::pair<juce::String, juce::String> cells[] = {
                { "LAYERS", juce::String (res->active) }, { "LENGTH", juce::String (juce::roundToInt (res->lengthMs)) + " ms" },
                { "PEAK", dbs (res->peakDb) + " dB" }, { "RMS 100 MS", dbs (res->rmsDb) + " dB" },
                { "CREST", juce::String (res->crestDb, 1) + " dB" }, { "PITCH", pitch } };
            const float cw = box.getWidth() / 6.0f;
            for (int i = 0; i < 6; ++i)
            {
                const auto c = juce::Rectangle<float> (box.getX() + cw * i, box.getY(), cw, box.getHeight());
                if (i > 0) { g.setColour (line); g.drawVerticalLine ((int) c.getX(), c.getY() + 8, c.getBottom() - 8); }
                g.setFont (lnf.lab (8.5f)); g.setColour (dim);
                g.drawText (cells[i].first, c.withHeight (19).withTrimmedTop (6), juce::Justification::centred);
                const bool hot = (i == 2 && res->peakDb > -0.05f) || (i == 5 && std::abs (res->tunedSemis) > 0.005f);
                g.setFont (lnf.labSemi (12.5f)); g.setColour (hot ? acid : text);
                g.drawText (cells[i].second, c.withTrimmedTop (18).withTrimmedBottom (4), juce::Justification::centred);
            }
        }
    }
    g.setFont (lnf.lab (10.5f)); g.setColour (dim);
    g.drawText ("VERSION " JucePlugin_VersionString, kW - 20 - 32 - 130, 16, 120, 32, juce::Justification::centredRight);
    for (int x = -20; x < kW + 20; x += 20)
    {
        juce::Path p; p.addQuadrilateral ((float) x, 64, (float) x + 10, 64, (float) x + 16, 70, (float) x + 6, 70);
        g.setColour (acid); g.fillPath (p);
    }

    // section titles
    auto title = [&] (juce::Rectangle<int> r, const juce::String& l, const juce::String& rt, bool acidRight = false)
    {
        g.setFont (lnf.lab (11.0f)); g.setColour (dim);
        g.drawText (l, r.getX(), r.getY(), r.getWidth(), 16, juce::Justification::centredLeft);
        g.setColour (acidRight ? acid : dim);
        g.drawText (rt, r.getX(), r.getY(), r.getWidth(), 16, juce::Justification::centredRight);
    };
    int n = 0; for (int i = 0; i < mg::kMaxLayers; ++i) if (proc.layer (i).used) ++n;
    title (kList, "SPECIMENS", juce::String (n) + " / 8");
    const bool rx = proc.apvts.getRawParameterValue ("react")->load() > 0.5f;
    title (kChamber, "REACTION CHAMBER", res == nullptr || res->active < 2 ? juce::String() : (rx ? u8 ("ALIGNED \xc2\xb7 ") + juce::String (res->active) + " LAYERS" : u8 ("RAW STACK \xc2\xb7 NOT REACTED")), rx);
    title (kCompound, "COMPOUND", res != nullptr && res->active > 0 ? juce::String (juce::roundToInt (res->lengthMs)) + " MS" : juce::String());
    paintChamber (g);
    paintCompound (g);
    paintAssay (g);

    // knobs
    g.setColour (panel2); g.fillRoundedRectangle (kKnobs.toFloat(), 10.0f);
    g.setColour (line); g.drawRoundedRectangle (kKnobs.toFloat().reduced (0.5f), 10.0f, 1.0f);
    for (auto* k : { &catalyst, &focus, &tail, &output })
    {
        const auto b = k->s.getBounds();
        g.setFont (lnf.head (12.5f)); g.setColour (text);
        g.drawText (k->name, b.getX() - 20, b.getBottom() + 2, b.getWidth() + 40, 16, juce::Justification::centred);
        g.setFont (lnf.lab (10.5f)); g.setColour (dim);
        g.drawText (k->s.getTextFromValue (k->s.getValue()), b.getX() - 20, b.getBottom() + 18, b.getWidth() + 40, 14, juce::Justification::centred);
    }
    g.setColour (line); g.drawHorizontalLine (kKnobs.getBottom() - 46, (float) kKnobs.getX() + 16, (float) kKnobs.getRight() - 16);
    g.setFont (lnf.lab (9.5f)); g.setColour (faint);
    g.drawFittedText (u8 ("DRAG \xc2\xb7 SHIFT FINER \xc2\xb7 DOUBLE-CLICK\nRESETS \xc2\xb7 DOUBLE-CLICK A VALUE TO TYPE"),
                      kKnobs.getX() + 12, kKnobs.getBottom() - 42, kKnobs.getWidth() - 24, 30, juce::Justification::centred, 2, 1.0f);
    paintShaper (g);

    if (dropping)
    {
        g.setColour (acid.withAlpha (0.08f)); g.fillRect (getLocalBounds());
        g.setColour (acid); g.drawRect (getLocalBounds().reduced (4), 2);
        g.setFont (lnf.head (28.0f)); g.drawText ("DROP TO ADD SPECIMENS", getLocalBounds(), juce::Justification::centred);
    }
}

void MergeUI::paintChamber (juce::Graphics& g)
{
    const auto area = kChamber.withTrimmedTop (24).toFloat();
    g.setColour (juce::Colour (0xff0d0f08)); g.fillRoundedRectangle (area, 10.0f);
    {
        juce::Graphics::ScopedSaveState ss (g);
        juce::Path clip; clip.addRoundedRectangle (area, 10.0f); g.reduceClipRegion (clip);
        juce::ColourGradient glow (acid.withAlpha (0.05f), area.getCentreX(), area.getCentreY(), juce::Colours::transparentBlack, area.getX(), area.getY(), true);
        g.setGradientFill (glow); g.fillRect (area);
        g.setOpacity (1.0f); g.drawImage (hex, area);
    }
    g.setColour (line); g.drawRoundedRectangle (area.reduced (0.5f), 10.0f, 1.0f);
    if (res == nullptr || res->active == 0)
    {
        g.setFont (lnf.head (20.0f)); g.setColour (dim);
        g.drawText ("DROP 2 TO 8 DRUM SAMPLES", area, juce::Justification::centred);
        g.setFont (lnf.lab (11.0f));
        g.drawText ("snare layers, kick + sub, claps... anything that should hit as one", area.withTrimmedTop (60), juce::Justification::centred);
        return;
    }
    const auto plot = area.reduced (24, 30);
    const float cy = plot.getCentreY();
    g.setColour (line); g.drawHorizontalLine ((int) cy, plot.getX(), plot.getRight());
    float pk = 1e-6f;
    for (auto v : res->wave) pk = std::max (pk, std::abs (v));
    for (auto& l : res->layers) for (auto v : l.wave) pk = std::max (pk, std::abs (v));
    auto path = [&] (const std::vector<float>& w)
    {
        juce::Path p;
        for (size_t i = 0; i < w.size(); ++i)
        {
            const float x = plot.getX() + plot.getWidth() * (float) i / (float) (w.size() - 1), y = cy - w[i] / pk * plot.getHeight() * 0.48f;
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        return p;
    };
    // T0: the attack
    const float t0 = plot.getX() + plot.getWidth() * res->onsetMs / std::max (1.0f, res->viewMs);
    {
        juce::Path d; d.startNewSubPath (t0, plot.getY() - 14); d.lineTo (t0, plot.getBottom() + 6);
        juce::Path dd; const float dl[] = { 3.0f, 5.0f }; juce::PathStrokeType (1.0f).createDashedStroke (dd, d, dl, 2);
        g.setColour (acid.withAlpha (0.6f)); g.fillPath (dd);
        g.setFont (lnf.lab (10.0f)); g.setColour (acid);
        g.drawText (u8 ("T0 \xc2\xb7 ATTACK"), (int) t0 + 6, (int) plot.getY() - 18, 120, 14, juce::Justification::centredLeft);
    }
    for (int k = 0; k < (int) res->layers.size(); ++k)
    {
        const auto& l = res->layers[(size_t) k];
        if (! l.active || l.wave.empty()) continue;
        g.setColour (layer (k).withAlpha (0.75f)); g.strokePath (path (l.wave), juce::PathStrokeType (1.1f));
    }
    const auto cp = path (res->wave);
    g.setColour (acid.withAlpha (0.16f)); g.strokePath (cp, juce::PathStrokeType (7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (acid); g.strokePath (cp, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setFont (lnf.lab (10.0f));
    g.setColour (acid); g.drawText (u8 ("\xe2\x94\x81 COMPOUND"), (int) area.getRight() - 130, (int) area.getY() + 10, 116, 13, juce::Justification::centredRight);
    g.setColour (dim); g.drawText (u8 ("\xe2\x94\x80 SPECIMENS"), (int) area.getRight() - 130, (int) area.getY() + 24, 116, 13, juce::Justification::centredRight);
    g.drawText (u8 ("0 \xe2\x94\x80\xe2\x94\x80 ") + juce::String (juce::roundToInt (res->viewMs)) + " MS", (int) area.getRight() - 160, (int) area.getBottom() - 20, 146, 13, juce::Justification::centredRight);
}

void MergeUI::paintCompound (juce::Graphics& g)
{
    const int x = kCompound.getX(), w = kCompound.getWidth();
    const auto tile = juce::Rectangle<float> ((float) x, 110, (float) w, 150);
    const bool has = res != nullptr && res->active > 0;
    juce::ColourGradient tg (has ? acidDeep : panel, tile.getX(), tile.getY(), bg, tile.getRight(), tile.getBottom(), false);
    g.setGradientFill (tg); g.fillRoundedRectangle (tile, 6.0f);
    g.setColour (has ? acid : line); g.drawRoundedRectangle (tile.reduced (1.0f), 6.0f, 2.0f);
    const juce::String leadSym = has && res->lead >= 0 ? proc.layer (res->lead).sym : juce::String ("Mg");
    g.setFont (lnf.lab (11.0f)); g.setColour (has ? acid : dim);
    g.drawText ("COMPOUND", tile.reduced (14, 10), juce::Justification::topLeft);
    g.drawText (has ? juce::String (res->active) + " LAYERS" : juce::String(), tile.reduced (14, 10), juce::Justification::topRight);
    g.setFont (lnf.head (58.0f));
    const float sw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), leadSym);
    g.drawText (leadSym, juce::Rectangle<float> (tile.getX() + 14, tile.getY() + 22, sw + 4, 66), juce::Justification::centredLeft);
    if (has) { g.setFont (lnf.head (26.0f)); g.drawText (juce::String (res->active), juce::Rectangle<float> (tile.getX() + 18 + sw, tile.getY() + 58, 40, 30), juce::Justification::centredLeft); }
    g.setFont (lnf.head (13.0f)); g.setColour (text);
    g.drawText (has ? "MERGED " + roleOf (leadSym) : juce::String ("NOTHING TO MERGE YET"), tile.getX() + 14, tile.getY() + 92, tile.getWidth() - 28, 16, juce::Justification::centredLeft);
    juce::String formula;
    if (has) for (int k = 0; k < (int) res->layers.size(); ++k) if (res->layers[(size_t) k].active) formula << (formula.isEmpty() ? "" : u8 (" \xc2\xb7 ")) << proc.layer (k).sym;
    g.setFont (lnf.lab (10.5f)); g.setColour (dim);
    g.drawText (formula, tile.getX() + 14, tile.getY() + 112, tile.getWidth() - 28, 14, juce::Justification::centredLeft);
    if (has) g.drawText ("PEAK " + dbs (res->peakDb) + " dB", tile.getX() + 14, tile.getY() + 126, tile.getWidth() - 28, 14, juce::Justification::centredLeft);

    // coherence: how much of the layers' weight survives when they're summed
    const auto cb = juce::Rectangle<float> ((float) x, 272, (float) w, 80);
    g.setColour (panel); g.fillRoundedRectangle (cb, 8.0f); g.setColour (line); g.drawRoundedRectangle (cb.reduced (0.5f), 8.0f, 1.0f);
    const float raw = has ? res->cohRaw : 0.0f, rea = has ? res->cohReact : 0.0f;
    g.setFont (lnf.lab (10.0f)); g.setColour (dim);
    g.drawText ("COHERENCE", cb.reduced (14, 10), juce::Justification::topLeft);
    g.setColour (acid); g.drawText (has ? juce::String (juce::roundToInt (rea * 100)) + " %" : juce::String ("-"), cb.reduced (14, 10), juce::Justification::topRight);
    const auto bar = juce::Rectangle<float> (cb.getX() + 14, cb.getY() + 32, cb.getWidth() - 28, 14);
    juce::ColourGradient gr (juce::Colour (0xff3a3a3a), bar.getX(), 0, acid, bar.getRight(), 0, false);
    gr.addColour (0.4, juce::Colour (0xff6b6b52)); gr.addColour (0.75, juce::Colour (0xffa8c82a));
    g.setGradientFill (gr); g.fillRoundedRectangle (bar, 3.0f);
    if (has)
    {
        g.setColour (dim); g.fillRect (bar.getX() + bar.getWidth() * raw - 1, bar.getY() - 4, 2.0f, bar.getHeight() + 8);
        g.setColour (acid.withAlpha (0.4f)); g.fillRect (bar.getX() + bar.getWidth() * rea - 4, bar.getY() - 6, 8.0f, bar.getHeight() + 12);
        g.setColour (juce::Colours::white); g.fillRect (bar.getX() + bar.getWidth() * rea - 2, bar.getY() - 5, 4.0f, bar.getHeight() + 10);
    }
    g.setFont (lnf.lab (10.0f)); g.setColour (dim);
    g.drawText ("RAW " + (has ? juce::String (juce::roundToInt (raw * 100)) + " %" : juce::String ("-")), (int) cb.getX() + 14, (int) cb.getBottom() - 22, 120, 14, juce::Justification::centredLeft);
    g.setColour (acid);
    g.drawText ("REACTED " + (has ? juce::String (juce::roundToInt (rea * 100)) + " %" : juce::String ("-")), (int) cb.getRight() - 134, (int) cb.getBottom() - 22, 120, 14, juce::Justification::centredRight);
    g.setFont (lnf.lab (10.0f)); g.setColour (dim);
    juce::String note = "Plays from MIDI: C3 is the compound at its own pitch.";
    if (has && res->pitchHz > 0)
    {
        note = "Its pitch: " + juce::String (juce::roundToInt (res->pitchHz)) + " Hz, " + mg::noteName (res->pitchHz) + ".";
        if (std::abs (res->tunedSemis) > 0.005f) note << " KEY moves it " << (res->tunedSemis > 0 ? "+" : "") << juce::String (res->tunedSemis, 2) << " st to " << mg::noteName (res->pitchHz * std::pow (2.0f, res->tunedSemis / 12.0f)) << ".";
        note << " MIDI C3 plays it as shown.";
    }
    else if (has) note = "No clear pitch (noisy): KEY has nothing to tune. MIDI C3 plays it as it is.";
    g.drawFittedText (note, x, 524, w, 30, juce::Justification::topLeft, 2, 1.0f);
}

void MergeUI::paintShaper (juce::Graphics& g)
{
    g.setColour (panel2); g.fillRoundedRectangle (kShaper.toFloat(), 10.0f);
    g.setColour (line); g.drawRoundedRectangle (kShaper.toFloat().reduced (0.5f), 10.0f, 1.0f);
    g.setFont (lnf.lab (11.0f)); g.setColour (dim);
    g.drawText (u8 ("MASTER SHAPER \xc2\xb7 WHOLE SOUND"), kShaper.getX() + 16, kShaper.getY() + 10, 260, 16, juce::Justification::centredLeft);
    auto v = [this] (const char* id) { return proc.apvts.getRawParameterValue (id)->load(); };
    const float a = v ("mAtk"), pu = v ("mPump"), su = v ("mSus"), sp = v ("mSpeed");
    const bool on = std::abs (a) > 0.05f || std::abs (pu) > 0.05f || std::abs (su) > 0.05f;
    g.setColour (on ? acid : faint);
    g.drawText (on ? "ACTIVE" : "BYPASSED", kShaper.getRight() - 16 - 60 - 100, kShaper.getY() + 10, 100, 16, juce::Justification::centredRight);

    // the picture: a plain hit's envelope before (grey) and after (lime), split into its front, body and ring
    const auto env = kEnv.toFloat();
    g.setColour (deep); g.fillRoundedRectangle (env, 4.0f);
    const auto pv = mg::masterPreview (a, pu, su, sp);
    const int n = (int) pv.dry.size();
    float top = 1.0f; for (auto w : pv.wet) top = std::max (top, w);
    const auto plot = env.reduced (6, 6).withTrimmedTop (12);
    // time runs on a square-root scale, so the few ms of the front get room next to the long ring
    auto px = [&] (int i) { return plot.getX() + plot.getWidth() * std::sqrt ((float) i / (float) (n - 1)); };
    auto py = [&] (float y) { return plot.getBottom() - plot.getHeight() * y / (top * 1.04f); };
    // where the parts change
    int cut1 = n - 1, cut2 = n - 1;
    for (int i = 1; i < n; ++i) { if (cut1 == n - 1 && pv.part[(size_t) i] >= 1 && pv.dry[(size_t) i] > 0.05f) cut1 = i; if (pv.part[(size_t) i] == 2) { cut2 = i; break; } }
    cut1 = juce::jmin (cut1, cut2);
    const float xs[] = { plot.getX(), px (cut1), px (cut2), plot.getRight() };
    const char* names[] = { "ATK", "PUMP", "SUSTAIN" };
    const float gains[] = { a, pu, su };
    for (int k = 0; k < 3; ++k)
    {
        const auto seg = juce::Rectangle<float> (xs[k], env.getY(), xs[k + 1] - xs[k], env.getHeight());
        if (std::abs (gains[k]) > 0.05f) { g.setColour (acid.withAlpha (0.06f)); g.fillRect (seg.reduced (0, 1)); }
        if (k > 0) { g.setColour (line2); g.drawVerticalLine ((int) xs[k], env.getY() + 3, env.getBottom() - 3); }
        g.setFont (lnf.lab (8.5f)); g.setColour (std::abs (gains[k]) > 0.05f ? acid : faint);
        if (seg.getWidth() > 18) g.drawText (names[k], seg.reduced (3, 2), juce::Justification::topLeft, false);
    }
    juce::Path dry, wet, fill;
    for (int i = 0; i < n; ++i)
    {
        const float x = px (i);
        if (i == 0) { dry.startNewSubPath (x, py (pv.dry[0])); wet.startNewSubPath (x, py (pv.wet[0])); fill.startNewSubPath (x, plot.getBottom()); }
        else { dry.lineTo (x, py (pv.dry[(size_t) i])); wet.lineTo (x, py (pv.wet[(size_t) i])); }
        fill.lineTo (x, py (pv.wet[(size_t) i]));
    }
    fill.lineTo (plot.getRight(), plot.getBottom()); fill.closeSubPath();
    g.setColour (acid.withAlpha (0.12f)); g.fillPath (fill);
    g.setColour (dim.withAlpha (0.7f)); g.strokePath (dry, juce::PathStrokeType (1.0f));
    g.setColour (acid); g.strokePath (wet, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (line); g.drawRoundedRectangle (env.reduced (0.5f), 4.0f, 1.0f);

    // the stems from ATTACK, PUMP and SUSTAIN up to their part of the picture
    Knob* ms[] = { &mAtk, &mPump, &mSus, &mSpeed };
    for (int k = 0; k < 3; ++k)
    {
        const auto b = ms[k]->s.getBounds().toFloat();
        const float kx = b.getCentreX(), sx = juce::jlimit (xs[k] + 2, xs[k + 1] - 2, (xs[k] + xs[k + 1]) * 0.5f), my = env.getBottom() + 6;
        juce::Path st; st.startNewSubPath (kx, b.getY() + 2); st.lineTo (kx, my); st.lineTo (sx, my); st.lineTo (sx, env.getBottom());
        g.setColour (std::abs (gains[k]) > 0.05f ? acid.withAlpha (0.7f) : line2); g.strokePath (st, juce::PathStrokeType (1.0f));
    }
    for (auto* k : ms)
    {
        const auto b = k->s.getBounds();
        g.setFont (lnf.head (11.5f)); g.setColour (text);
        g.drawText (k->name, b.getX() - 14, b.getBottom() + 1, b.getWidth() + 28, 14, juce::Justification::centred);
        g.setFont (lnf.lab (10.0f)); g.setColour (dim);
        g.drawText (k->s.getTextFromValue (k->s.getValue()), b.getX() - 14, b.getBottom() + 15, b.getWidth() + 28, 13, juce::Justification::centred);
    }

    // the clipper, and the chain
    g.setColour (line); g.drawHorizontalLine (kShaper.getBottom() - 82, (float) kShaper.getX() + 16, (float) kShaper.getRight() - 16);
    g.setFont (lnf.lab (9.5f)); g.setColour (faint);
    g.drawText (u8 ("SHAPE \xe2\x86\x92 OUTPUT \xe2\x86\x92 CLIP"), kEnv.getX(), kShaper.getBottom() - 36, 180, 14, juce::Justification::centredLeft);
    const bool clipOn = v ("clip") > 0.5f;
    if (clipOn && res != nullptr && res->active > 0)
    {
        g.setColour (res->shavedDb > 0.05f ? acid : dim);
        g.drawText (res->shavedDb > 0.05f ? "SHAVED " + juce::String (res->shavedDb, 1) + " dB" : juce::String ("UNDER THE CEILING"),
                    kEnv.getRight() - 140, kShaper.getBottom() - 36, 140, 14, juce::Justification::centredRight);
    }
}

void MergeUI::paintAssay (juce::Graphics& g)
{
    g.setColour (panel2); g.fillRoundedRectangle (kAssay.toFloat(), 10.0f);
    g.setColour (line); g.drawRoundedRectangle (kAssay.toFloat().reduced (0.5f), 10.0f, 1.0f);
    g.setFont (lnf.lab (11.0f)); g.setColour (dim);
    g.drawText (u8 ("SPECTRAL ASSAY \xc2\xb7 WHO OWNS EACH BAND \xc2\xb7 HOW IT HITS"), kAssay.getX() + 18, kAssay.getY() + 10, 600, 16, juce::Justification::centredLeft);
    g.drawText (u8 ("DRAG THE MARKERS \xc2\xb7 CLICK A BAND FOR ITS OWNERS"), kAssay.getRight() - 18 - 60 - 360, kAssay.getY() + 10, 360, 16, juce::Justification::centredRight);
    const auto plot = juce::Rectangle<float> (kPlotX0, kPlotY, kPlotW, kPlotH);
    g.setColour (line);
    for (float f : { 100.0f, 1000.0f, 10000.0f }) g.drawVerticalLine ((int) hzToX (f), plot.getY(), plot.getBottom());
    g.drawHorizontalLine ((int) plot.getBottom(), plot.getX(), plot.getRight());
    if (res != nullptr && res->active > 0 && ! res->spectrum.empty())
    {
        float top = -200; for (auto v : res->spectrum) top = std::max (top, v);
        for (auto& l : res->layers) for (auto v : l.spectrum) top = std::max (top, v);
        auto path = [&] (const std::vector<float>& s)
        {
            juce::Path p;
            for (size_t i = 0; i < s.size(); ++i)
            {
                const float f = 20.0f * std::pow (1000.0f, ((float) i + 0.5f) / (float) s.size());
                const float y = plot.getBottom() - plot.getHeight() * juce::jlimit (0.0f, 1.0f, (s[i] - (top - 60.0f)) / 60.0f);
                if (i == 0) p.startNewSubPath (hzToX (f), y); else p.lineTo (hzToX (f), y);
            }
            return p;
        };
        for (int k = 0; k < (int) res->layers.size(); ++k)
            if (res->layers[(size_t) k].active) { g.setColour (layer (k).withAlpha (0.55f)); g.strokePath (path (res->layers[(size_t) k].spectrum), juce::PathStrokeType (1.1f)); }
        g.setColour (acid); g.strokePath (path (res->spectrum), juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    // the band bar and the markers
    std::array<float, 3> xo; for (int i = 0; i < 3; ++i) xo[(size_t) i] = proc.apvts.getRawParameterValue ("x" + juce::String (i + 1))->load();
    std::sort (xo.begin(), xo.end());
    for (int b = 0; b < mg::kBands; ++b)
    {
        const float a = b == 0 ? kPlotX0 : hzToX (xo[(size_t) b - 1]), e = b == 3 ? kPlotX0 + kPlotW : hzToX (xo[(size_t) b]);
        const auto seg = juce::Rectangle<float> (a, kBarY, e - a, kBarH);
        // its owners (the ones still loaded): one colour each, side by side
        const int mask = juce::roundToInt (proc.apvts.getRawParameterValue ("own" + juce::String (b))->load());
        juce::Array<int> own; juce::String syms;
        for (int k = 0; k < mg::kMaxLayers; ++k)
            if ((mask >> k) & 1) if (proc.layer (k).used) { own.add (k); syms << (syms.isEmpty() ? "" : "+") << proc.layer (k).sym; }
        const bool owned = ! own.isEmpty();
        const auto inner = seg.reduced (b == 0 ? 0.0f : 1.0f, 0);
        if (! owned) { g.setColour (juce::Colour (0xff1c1c1c)); g.fillRect (inner); }
        else for (int j = 0; j < own.size(); ++j)
        {
            const float w0 = inner.getWidth() / own.size();
            g.setColour (layer (own[j])); g.fillRect (inner.getX() + w0 * j, inner.getY(), w0 + (j < own.size() - 1 ? 0.5f : 0.0f), inner.getHeight());
        }
        g.setFont (lnf.labSemi (11.0f)); g.setColour (owned ? bg : dim);
        g.drawText ((owned ? syms : juce::String ("ALL")) + u8 (" \xc2\xb7 ") + mg::bandName (b), seg.reduced (8, 0), juce::Justification::centredLeft, true);
        if (res != nullptr && res->active > 1)
        {
            g.setFont (lnf.lab (9.5f)); g.setColour (owned ? bg.withAlpha (0.7f) : faint);
            g.drawText (juce::String (juce::roundToInt (res->bandReact[(size_t) b] * 100)) + " %", seg.reduced (6, 0), juce::Justification::centredRight);
        }
    }
    for (int i = 0; i < 3; ++i)
    {
        const float mx = hzToX (xo[(size_t) i]);
        const bool hot = hoverMarker == i || dragMarker == i;
        g.setColour (acid.withAlpha (hot ? 1.0f : 0.85f)); g.fillRect (mx - (hot ? 2.0f : 1.5f), plot.getY(), hot ? 4.0f : 3.0f, kBarY + kBarH - plot.getY());
        if (hot) { g.setFont (lnf.lab (10.0f)); g.drawText (proc.apvts.getParameter ("x" + juce::String (i + 1))->getCurrentValueAsText(), (int) mx + 6, (int) plot.getY(), 80, 12, juce::Justification::centredLeft); }
    }
    g.setFont (lnf.lab (10.0f)); g.setColour (dim);
    const char* fl[] = { "20 Hz", "100", "1 k", "10 k", "20 kHz" }; const float fv[] = { 20, 100, 1000, 10000, 20000 };
    for (int i = 0; i < 5; ++i)
        g.drawText (fl[i], (int) hzToX (fv[i]) - (i == 0 ? 0 : (i == 4 ? 60 : 30)), kAssay.getBottom() - 22, 60, 12,
                    i == 0 ? juce::Justification::centredLeft : (i == 4 ? juce::Justification::centredRight : juce::Justification::centred));
}

// ---- mouse: the crossover markers and the band owners
void MergeUI::mouseMove (const juce::MouseEvent& e)
{
    if (e.eventComponent != this) return;
    int h = -1;
    if (e.position.y >= kPlotY && e.position.y <= kBarY + kBarH)
        for (int i = 0; i < 3; ++i) if (std::abs (e.position.x - hzToX (proc.apvts.getRawParameterValue ("x" + juce::String (i + 1))->load())) < 6) h = i;
    if (h != hoverMarker) { hoverMarker = h; setMouseCursor (h >= 0 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor); repaint (kAssay); }
}

void MergeUI::mouseDown (const juce::MouseEvent& e)
{
    if (e.eventComponent == &dragBtn) { dragOut = false; return; }
    if (e.eventComponent != this) return;
    dragMarker = hoverMarker;
    if (dragMarker >= 0) proc.apvts.getParameter ("x" + juce::String (dragMarker + 1))->beginChangeGesture();
}

void MergeUI::mouseDrag (const juce::MouseEvent& e)
{
    if (e.eventComponent == &dragBtn)
    {
        if (dragOut || e.getDistanceFromDragStart() < 6 || ! dragBtn.isEnabled()) return;
        dragOut = true;
        auto r = proc.latest(); if (r == nullptr) return;
        const auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("MERGE " + proc.layer (juce::jmax (0, r->lead)).sym + " compound.wav");
        if (proc.exportWav (f)) performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this);
        return;
    }
    if (e.eventComponent != this || dragMarker < 0) return;
    auto* p = proc.apvts.getParameter ("x" + juce::String (dragMarker + 1));
    p->setValueNotifyingHost (p->convertTo0to1 (xToHz (e.position.x)));
    repaint (kAssay);
}

void MergeUI::mouseUp (const juce::MouseEvent& e)
{
    if (e.eventComponent != this) return;
    if (dragMarker >= 0) { proc.apvts.getParameter ("x" + juce::String (dragMarker + 1))->endChangeGesture(); dragMarker = -1; return; }
    if (e.position.y >= kBarY && e.position.y <= kBarY + kBarH && e.position.x >= kPlotX0 && e.position.x <= kPlotX0 + kPlotW && ! e.mouseWasDraggedSinceMouseDown())
    {
        const float f = xToHz (e.position.x);
        std::array<float, 3> xo; for (int i = 0; i < 3; ++i) xo[(size_t) i] = proc.apvts.getRawParameterValue ("x" + juce::String (i + 1))->load();
        std::sort (xo.begin(), xo.end());
        int b = 0; while (b < 3 && f > xo[(size_t) b]) ++b;
        showOwnerMenu (b);
    }
}

namespace
{
// one line of the owners menu: a tick box that stays open, so several owners can be picked in one go
class OwnerItem : public juce::PopupMenu::CustomComponent
{
public:
    OwnerItem (MergeProcessor& p, MergeLookAndFeel& l, int b, int k, juce::String t)
        : juce::PopupMenu::CustomComponent (false), proc (p), lnf (l), band (b), slot (k), label (std::move (t)) {}
    void getIdealSize (int& w, int& h) override { w = 300; h = 26; }
    int mask() const { return juce::roundToInt (proc.apvts.getRawParameterValue ("own" + juce::String (band))->load()); }
    bool ticked() const { return slot < 0 ? mask() == 0 : ((mask() >> slot) & 1) != 0; }
    void paint (juce::Graphics& g) override
    {
        if (isItemHighlighted()) { g.setColour (acidDeep); g.fillRect (getLocalBounds()); }
        const auto box = juce::Rectangle<float> (12, (float) getHeight() / 2 - 7, 14, 14);
        const bool on = ticked();
        g.setColour (on ? acid : line2); g.drawRoundedRectangle (box, 3.0f, 1.2f);
        if (on) { g.setColour (acid); g.fillRoundedRectangle (box.reduced (3.5f), 1.5f); }
        if (slot >= 0) { g.setColour (layer (slot)); g.fillRect (34.0f, (float) getHeight() / 2 - 5, 4.0f, 10.0f); }
        g.setFont (lnf.lab (13.0f)); g.setColour (isItemHighlighted() || on ? acid : mgc::text);
        g.drawText (label, 46, 0, getWidth() - 52, getHeight(), juce::Justification::centredLeft, true);
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! getLocalBounds().contains (e.getPosition())) return;
        int m = mask();
        if (slot < 0) m = 0; else m ^= (1 << slot);
        auto* p = proc.apvts.getParameter ("own" + juce::String (band));
        p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 ((float) m)); p->endChangeGesture();
        if (auto* w = getParentComponent()) if (auto* menu = w->getParentComponent()) menu->repaint();
        if (auto* w = getParentComponent()) w->repaint();
    }
private:
    MergeProcessor& proc; MergeLookAndFeel& lnf; const int band, slot; const juce::String label;
};
}

void MergeUI::showOwnerMenu (int band)
{
    juce::PopupMenu m;
    m.addSectionHeader (juce::String (mg::bandName (band)) + ": WHO OWNS IT (ONE OR MORE)");
    m.addCustomItem (1, std::make_unique<OwnerItem> (proc, lnf, band, -1, "All layers"), nullptr, "All layers");
    for (int i = 0; i < mg::kMaxLayers; ++i)
    {
        const auto v = proc.layer (i);
        if (v.used) m.addCustomItem (i + 2, std::make_unique<OwnerItem> (proc, lnf, band, i, juce::String (i + 1) + "  " + v.sym + u8 ("  \xc2\xb7  ") + v.name), nullptr, v.name);
    }
    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (juce::Rectangle<int> ((int) hzToX (20), (int) kBarY, 10, (int) kBarH))));
}

void MergeUI::showKeyMenu()
{
    juce::PopupMenu m;
    m.addSectionHeader (res != nullptr && res->pitchHz > 0 ? "ITS PITCH: " + mg::noteName (res->pitchHz) : juce::String ("NO CLEAR PITCH"));
    auto* p = proc.apvts.getParameter ("key");
    const int cur = juce::roundToInt (proc.apvts.getRawParameterValue ("key")->load());
    m.addItem (1, "Off: as it is", true, cur == 0);
    m.addSeparator();
    static const char* nn[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    for (int i = 0; i < 12; ++i) m.addItem (i + 2, nn[i], res == nullptr || res->pitchHz > 0, cur == i + 1);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&keyBtn), [p] (int r)
    {
        if (r <= 0) return;
        p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 ((float) (r - 1))); p->endChangeGesture();
    });
}

void MergeUI::resetParams (std::initializer_list<juce::String> ids)
{
    for (auto& id : ids)
        if (auto* p = proc.apvts.getParameter (id))
        { p->beginChangeGesture(); p->setValueNotifyingHost (p->getDefaultValue()); p->endChangeGesture(); }
    repaint();
}

// ---- files
bool MergeUI::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files) if (proc.formats.findFormatForFileExtension (juce::File (f).getFileExtension()) != nullptr) return true;
    return false;
}

void MergeUI::filesDropped (const juce::StringArray& files, int, int)
{
    dropping = false;
    for (auto& f : files) proc.addLayer (juce::File (f));
    layoutRows(); repaint();
}

void MergeUI::addFiles()
{
    chooser = std::make_unique<juce::FileChooser> ("Add specimens", juce::File(), proc.formats.getWildcardForAllFormats());
    juce::Component::SafePointer<MergeUI> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
                          [safe] (const juce::FileChooser& fc)
                          {
                              if (safe == nullptr) return;
                              for (auto& f : fc.getResults()) safe->proc.addLayer (f);
                              safe->layoutRows(); safe->repaint();
                          });
}

void MergeUI::exportFile()
{
    auto r = proc.latest(); if (r == nullptr) return;
    const auto def = juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("MERGE " + proc.layer (juce::jmax (0, r->lead)).sym + " compound.wav");
    chooser = std::make_unique<juce::FileChooser> ("Export the compound", def, "*.wav");
    juce::Component::SafePointer<MergeUI> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                          [safe] (const juce::FileChooser& fc)
                          {
                              if (safe == nullptr || fc.getResult() == juce::File()) return;
                              auto f = fc.getResult(); if (! f.hasFileExtension ("wav")) f = f.withFileExtension ("wav");
                              safe->proc.exportWav (f);
                          });
}
