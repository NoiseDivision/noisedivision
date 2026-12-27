#include "PluginEditor.h"
#include "TareLogo.h"
#include <BinaryData.h>

namespace tui
{
Fonts::Fonts()
{
    medium = juce::Typeface::createSystemTypefaceFor (BinaryData::InterMedium_ttf, BinaryData::InterMedium_ttfSize);
    semi   = juce::Typeface::createSystemTypefaceFor (BinaryData::InterSemiBold_ttf, BinaryData::InterSemiBold_ttfSize);
    bold   = juce::Typeface::createSystemTypefaceFor (BinaryData::InterBold_ttf, BinaryData::InterBold_ttfSize);
    mono   = juce::Typeface::createSystemTypefaceFor (BinaryData::JetBrainsMonoMedium_ttf, BinaryData::JetBrainsMonoMedium_ttfSize);
    monoSemi = juce::Typeface::createSystemTypefaceFor (BinaryData::JetBrainsMonoSemiBold_ttf, BinaryData::JetBrainsMonoSemiBold_ttfSize);
}

void Tog::paintButton (juce::Graphics& g, bool over, bool down)
{
    const auto& p = sh.pal; auto r = getLocalBounds().toFloat().reduced (0.5f); const bool on = getToggleState();
    if (getName() == "look")
    {   // the light / dark switch
        g.setColour (p.tube); g.fillRoundedRectangle (r, r.getHeight() / 2); g.setColour (p.edge); g.drawRoundedRectangle (r, r.getHeight() / 2, 1.0f);
        const float d = r.getHeight() - 6.0f; g.setColour (p.ink); g.fillEllipse (on ? r.getRight() - d - 3.0f : r.getX() + 3.0f, r.getY() + 3.0f, d, d); return;
    }
    const float rad = accent ? 10.0f : 8.0f;
    juce::Colour fill = accent ? p.acc : (on ? p.ink : p.card), text = accent ? p.onAcc : (on ? p.card : p.ink);
    if (! isEnabled()) { fill = p.card; text = p.muted.withAlpha (0.6f); }
    else if (down) fill = fill.interpolatedWith (p.muted, 0.25f); else if (over) fill = fill.interpolatedWith (p.muted, 0.10f);
    g.setColour (fill); g.fillRoundedRectangle (r, rad);
    if (! accent) { g.setColour (on && isEnabled() ? p.ink : p.edge); g.drawRoundedRectangle (r, rad, 1.0f); }
    g.setColour (text); g.setFont (accent ? sh.fonts.ui (20.0f, 2, 0.24f) : sh.fonts.ui (textSize, 1, 0.04f));
    g.drawText (getButtonText(), getLocalBounds(), juce::Justification::centred, false);
}

Field::Field (Shared& s, juce::AudioProcessorValueTreeState& st, const juce::String& id, const juce::String& lab)
    : sh (s), prm (*st.getParameter (id)), att (prm, [this] (float) { shown = prm.getCurrentValueAsText(); repaint(); }, st.undoManager), label (lab)
{ att.sendInitialUpdate(); setMouseCursor (juce::MouseCursor::UpDownResizeCursor); }

void Field::paint (juce::Graphics& g)
{
    const auto& p = sh.pal;
    if (rightAlign) { g.setColour (p.ink); g.setFont (sh.fonts.num (13.0f)); g.drawText (prefix + shown, getLocalBounds(), juce::Justification::centredRight, false); return; }
    if (big)
    {   // the one setting TARE works towards: as plain to see as the button under it
        const auto r = getLocalBounds().toFloat(); g.setColour (p.card); g.fillRoundedRectangle (r, 10.0f); g.setColour (p.acc); g.drawRoundedRectangle (r.reduced (1.0f), 10.0f, 2.0f);
        g.setFont (sh.fonts.ui (12.0f, 1, 0.12f)); g.drawText (label, 16, 0, 90, getHeight(), juce::Justification::centredLeft, false);
        g.setColour (p.ink); g.setFont (sh.fonts.num (22.0f, true)); g.drawText (shown, 90, 0, getWidth() - 124, getHeight(), juce::Justification::centredRight, false);
        juce::Path a; const float x = (float) getWidth() - 20.0f, y = (float) getHeight() * 0.5f; a.addTriangle (x - 5, y - 3, x + 5, y - 3, x, y - 9); a.addTriangle (x - 5, y + 3, x + 5, y + 3, x, y + 9); g.setColour (p.muted); g.fillPath (a); return;
    }
    const auto side = toRight ? juce::Justification::centredRight : toCentre ? juce::Justification::centred : juce::Justification::centredLeft;      // (where in its row the field sits: left, middle or right)
    g.setColour (p.muted); g.setFont (sh.fonts.ui (11.0f, 1, 0.12f)); g.drawText (label, 0, 0, getWidth(), 14, side, false);
    g.setColour (p.ink); g.setFont (sh.fonts.num (13.0f)); g.drawText (prefix + shown, 0, 15, getWidth(), 17, side, false);
}

Slide::Slide (Shared& s, juce::AudioProcessorValueTreeState& st, const juce::String& id)
    : sh (s), prm (*st.getParameter (id)), att (prm, [this] (float) { v = prm.getValue(); repaint(); }, st.undoManager)
{ att.sendInitialUpdate(); setMouseCursor (juce::MouseCursor::LeftRightResizeCursor); }

void Slide::paint (juce::Graphics& g)
{
    const auto& p = sh.pal; const float w = (float) getWidth(), cy = (float) getHeight() / 2, x = 9.0f + v * (w - 18.0f);
    g.setColour (p.line); g.fillRoundedRectangle (0.0f, cy - 2.0f, w, 4.0f, 2.0f);
    g.setColour (p.ink); const float a = fromCentre ? w / 2 : 0.0f; g.fillRoundedRectangle (juce::jmin (a, x), cy - 2.0f, std::abs (x - a), 4.0f, 2.0f);
    g.fillEllipse (x - 9.0f, cy - 9.0f, 18.0f, 18.0f);
}

// ---------------------------------------------------------------------------------------------------- the window
UI::UI (TareProcessor& pr)
    : proc (pr),
      prev (sh, "<"), presetBtn (sh, ""), next (sh, ">"), ab (sh, "A | b"), undo (sh, "UNDO"), help (sh, "?"), look (sh, ""),
      mPeak (sh, "PEAK"), mVu (sh, "VU"), mLufs (sh, "LUFS"), tareBtn (sh, "TARE"),
      modeBal (sh, "BALANCE"), modeStereo (sh, "STEREO PAN"), polL (sh, juce::String::fromUTF8 ("\xc3\x98 LEFT")), polR (sh, juce::String::fromUTF8 ("\xc3\x98 RIGHT")), swap (sh, "SWAP L / R"), mono (sh, "MONO"), mute (sh, "MUTE"), dc (sh, "DC"),
      bassOn (sh, "ON"), bSum (sh, "SUM"), bLeft (sh, "LEFT"), bRight (sh, "RIGHT"), bAligned (sh, "ALIGNED"), bShelf (sh, "SHELF"), hear (sh, "HEAR"), bandsBtn (sh, "BANDS"), treeBtn (sh, "TREE"),
      monL (sh, "LEFT"), monR (sh, "RIGHT"), monMono (sh, "MONO"), monSide (sh, "SIDE"), dim (sh, "DIM"),
      apply (sh, "APPLY"), roleOff (sh, "OFF"), roleBefore (sh, "BEFORE"), roleAfter (sh, "AFTER"), hold (sh, "HOLD"), hearDiffBtn (sh, "HEAR DIFF"), pairBtn (sh, "PAIR 1"), muteStop (sh, "OFF"),
      target (sh, pr.apvts, "target", "TARGET"), trim (sh, pr.apvts, "trim", "TRIM IN"), gain (sh, pr.apvts, "gain", "GAIN OUT"),
      bassHz (sh, pr.apvts, "bassHz", ""), bassDepth (sh, pr.apvts, "bassDepth", ""), floorF (sh, pr.apvts, "floor", "PHASE FLOOR"), lowCut (sh, pr.apvts, "lowCut", "LOW CUT"), highCut (sh, pr.apvts, "highCut", "HIGH CUT"), delay (sh, pr.apvts, "delay", "DELAY"),
      pan (sh, pr.apvts, "pan"), width (sh, pr.apvts, "width"), tree (sh, pr), peakR (sh, pr)
{
    setOpaque (true);
    { juce::String d; for (int i = 0; i < tare::kLogoParts; ++i) d << tare::kLogoPath[i]; logo = juce::Drawable::parseSVGPath (d); logo.setUsingNonZeroWinding (false); }
    for (auto* c : std::initializer_list<juce::Component*> { &prev, &presetBtn, &next, &ab, &undo, &help, &look, &mPeak, &mVu, &mLufs, &tareBtn, &modeBal, &modeStereo, &polL, &polR, &swap, &mono, &mute, &dc,
                                                             &bassOn, &bSum, &bLeft, &bRight, &bAligned, &bShelf, &hear, &bandsBtn, &treeBtn, &floorF, &tree, &peakR, &monL, &monR, &monMono, &monSide, &dim, &apply, &roleOff, &roleBefore, &roleAfter, &hearDiffBtn, &hold, &pairBtn, &muteStop,
                                                             &target, &trim, &gain, &bassHz, &bassDepth, &lowCut, &highCut, &delay, &pan, &width }) addAndMakeVisible (c);
    look.setName ("look"); tareBtn.accent = true; target.big = true; gain.toRight = true; highCut.toCentre = true; delay.toRight = true; bassHz.rightAlign = true; bassHz.prefix = "below "; bassDepth.rightAlign = true; bassDepth.prefix = "depth "; pan.fromCentre = true;
    for (auto* b : { &mPeak, &mVu, &mLufs, &modeBal, &modeStereo, &bassOn, &bSum, &bLeft, &bRight, &bAligned, &bShelf, &hear, &bandsBtn, &treeBtn }) b->textSize = 11.0f;
    floorF.rightAlign = true; floorF.prefix = "phase floor ";

    auto attach = [this] (const char* id, Tog& b) { b.setClickingTogglesState (true); atts.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, id, b)); };
    attach ("polL", polL); attach ("polR", polR); attach ("swap", swap); attach ("mono", mono); attach ("mute", mute); attach ("dc", dc); attach ("bassOn", bassOn); attach ("bands", bandsBtn); attach ("hold", hold); attach ("muteStop", muteStop);
    auto choice = [this] (const char* id, std::initializer_list<Tog*> bs) { int i = 0; for (auto* b : bs) { const int v = i++; b->onClick = [this, id, v] { proc.undo.beginNewTransaction(); proc.setParam (id, (float) v); }; } };
    choice ("meter", { &mPeak, &mVu, &mLufs }); choice ("panMode", { &modeBal, &modeStereo }); choice ("bassMode", { &bSum, &bLeft, &bRight, &bAligned, &bShelf }); choice ("role", { &roleOff, &roleBefore, &roleAfter });
    auto solo = [this] (Tog& b, int v) { b.onClick = [this, v] { proc.monitor.store (proc.monitor.load() == v ? 0 : v); }; };
    solo (monL, 1); solo (monR, 2); solo (monMono, 3); solo (monSide, 4);
    dim.onClick = [this] { proc.dim.store (! proc.dim.load()); }; hear.onClick = [this] { proc.hearLows.store (! proc.hearLows.load()); }; hearDiffBtn.onClick = [this] { proc.hearDiff.store (! proc.hearDiff.load()); };
    treeBtn.onClick = [this] { proc.undo.beginNewTransaction();
                               for (auto [id, v] : std::initializer_list<std::pair<const char*, float>> { { "bands", 1 }, { "bw1", 50 }, { "bw2", 120 }, { "bw3", 100 }, { "bw4", 125 }, { "bw5", 25 }, { "bxo1", 90 }, { "bxo2", 500 }, { "bxo3", 2000 }, { "bxo4", 10000 }, { "floor", 0 } })
                                   proc.setParam (id, v); };
    tareBtn.onClick = [this] { if (proc.isTaring()) proc.finishTare(); else proc.startTare(); };
    apply.onClick = [this] { proc.applyFlip(); };
    pairBtn.onClick = [this] { juce::PopupMenu m; const int cur = (int) proc.param ("pair"); for (int i = 1; i <= 8; ++i) m.addItem (i, "Pair " + juce::String (i), true, i == cur);
                               m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&pairBtn), [this] (int r) { if (r > 0) proc.setParam ("pair", (float) r); }); };
    prev.onClick = [this] { stepPreset (-1); }; next.onClick = [this] { stepPreset (1); }; presetBtn.onClick = [this] { presetMenu(); };
    ab.onClick = [this] { proc.switchAB(); }; undo.onClick = [this] { proc.undo.undo(); };
    help.onClick = [this] { setHelp (! helpOn); }; look.onClick = [this] { proc.setDarkLook (! proc.darkLook()); applyLook(); };
    trim.onDouble = [this] { proc.undo.beginNewTransaction(); proc.setParam ("trim", 0.0f); };

    tareBtn.setTooltip ("TARE: click, play the loudest part of the track, then click again (or stop the song). TARE weighs what it heard and sets TRIM so the track sits on the TARGET. It is a fixed gain: nothing moves afterwards. TARE again at any time: TRIM goes back to 0 first, so the track is weighed afresh.");
    mPeak.setTooltip ("PEAK: the scale reads the highest sample peak."); mVu.setTooltip ("VU: the scale reads the average level, like a VU meter. A steady tone reads its peak level.");
    mLufs.setTooltip ("LUFS: the scale reads loudness the way streaming services measure it (short-term, 3 seconds).");
    target.setTooltip ("TARGET: where the track should sit. TARE sets TRIM to reach it, and the dial shows how far off the track is. Drag up or down, or use the wheel."); trim.setTooltip ("TRIM IN: the level going in, before everything else. TARE sets it. Double-click = 0 dB.");
    gain.setTooltip ("GAIN OUT: the level going out, after everything else. The one to automate.");
    modeBal.setTooltip ("BALANCE: PAN turns the far side down. Nothing moves across."); modeStereo.setTooltip ("STEREO PAN: PAN moves the far side's sound across to the near side, so nothing is lost.");
    bandsBtn.setTooltip ("BANDS: width by band, in five bands, with gentle shelves. Only the stereo part is touched; the middle passes untouched, so a mono sound never changes. WIDTH then scales every band.");
    treeBtn.setTooltip ("TREE: the lows at half width under 90 Hz, the low mids open, the mids a little narrower, the upper mids open again and the top over 10 kHz closed, with the phase floor at 0. Made with gentle shelves on the stereo part only, so peaks hardly move.");
    peakR.setTooltip ("PEAK: how much higher TARE leaves the peaks standing over the loudness, over the last 10 seconds (true peak, oversampled the way loudness meters read it; what comes in after TRIM against what goes out before GAIN). "
                      "A level change or the loudness that width adds reads 0; peaks raised by a phase turn show. It counts BASS MONO, BANDS, the cuts, PAN and WIDTH. Red over 0.5 dB. "
                      "Look at it at every stage of the chain (a pair of TAREs with MATCH PAIR shows it for any plugins between them): where peaks rise, fix it at the source "
                      "(less width there, a gentler shape), or use a linear-phase tool where pre-ringing is no problem (never on drums).");
    floorF.setTooltip ("PHASE FLOOR: the least that left and right of a band may agree (+1 the same, 0 unrelated, -1 opposed). At 0 no band ever goes out of phase, however wide; material already below it is brought up to it. Drag down to the end for off.");
    tree.setTooltip ("Each bar is one band's width, the lows at the bottom: drag it sideways. The marks are 100 %. Drag a frequency on the left up or down to move that split. Hatched: what the phase floor is holding back. Double-click: back to the default.");
    pan.setTooltip ("PAN: left or right. Double-click = centre."); width.setTooltip ("WIDTH: 0 % is mono, 100 % as it is, 200 % is twice as wide. Double-click = 100 %.");
    polL.setTooltip ("Polarity of the left side: turned upside down."); polR.setTooltip ("Polarity of the right side: turned upside down."); swap.setTooltip ("SWAP: left becomes right and right becomes left.");
    mono.setTooltip ("MONO: both sides become their sum. This is saved, unlike MONITOR MONO."); mute.setTooltip ("MUTE: silence, with a short fade."); dc.setTooltip ("DC: removes a standing offset, gently enough that the bass keeps its phase.");
    bassOn.setTooltip ("BASS MONO: everything under the frequency becomes one signal in the middle."); bassHz.setTooltip ("The frequency under which the sound is made mono. Drag up or down.");
    bSum.setTooltip ("SUM: the stereo part (the side) under the frequency is taken away. The middle passes untouched, so mono sound is never changed."); bLeft.setTooltip ("LEFT: the left side's lows, on both sides."); bRight.setTooltip ("RIGHT: the right side's lows, on both sides.");
    bAligned.setTooltip ("ALIGNED: the sum, but lows that are opposed are turned round first and the bass keeps the level it had."); hear.setTooltip ("HEAR: only what is under the frequency. Never saved."); bShelf.setTooltip ("SHELF: the stereo part under the frequency is turned down by DEPTH instead of taken away: narrower lows that keep a little width. The middle passes untouched.");
    bassDepth.setTooltip ("DEPTH (SHELF only): how far the stereo part under the frequency is turned down. Drag up or down.");
    lowCut.setTooltip ("LOW CUT: removes what is under this frequency (12 dB per octave). All the way down = off."); highCut.setTooltip ("HIGH CUT: removes what is over this frequency (12 dB per octave). All the way up = off.");
    delay.setTooltip ("DELAY: later (+) or earlier (-). Earlier works through the DAW's delay compensation: TARE reports it as latency.");
    monL.setTooltip ("Hear only the left side, on both speakers. Never saved."); monR.setTooltip ("Hear only the right side, on both speakers. Never saved.");
    monMono.setTooltip ("Hear the mix in mono (the mid). Never saved."); monSide.setTooltip ("Hear only what differs between left and right (the side). Never saved."); dim.setTooltip ("DIM: 12 dB quieter while you check something. Never saved.");
    apply.setTooltip ("Sets the polarity and the delay to what FLIP CHECK found."); hold.setTooltip ("HOLD: keeps the matching gain where it is, for a bounce or when the level is right.");
    hearDiffBtn.setTooltip ("HEAR DIFF: only what the chain between BEFORE and AFTER changed, at equal loudness. Never saved, off when the window closes.");
    roleOff.setTooltip ("MATCH PAIR off."); roleBefore.setTooltip ("BEFORE: put this TARE in front of a chain. It tells its partner how loud the track is here.");
    roleAfter.setTooltip ("AFTER: put this TARE behind the chain. It turns the result up or down until it is as loud as BEFORE, so you compare at equal volume, and shows how much the chain raised the peaks at that loudness (the true peak over the loudness, last 10 seconds, against BEFORE). Move the pair to find the stage that adds them.");
    pairBtn.setTooltip ("Which pair this TARE belongs to. Use another number for another chain."); muteStop.setTooltip ("MUTE ON STOP: the track is silent while the song is stopped, so tails and noise stop with it.");
    prev.setTooltip ("The preset before this one."); next.setTooltip ("The next preset."); presetBtn.setTooltip ("Presets. They never change TRIM, GAIN or MATCH PAIR."); ab.setTooltip ("A | B: two settings to switch between.");
    undo.setTooltip ("UNDO: takes back the last change."); help.setTooltip ("Help: move the mouse over a control to read what it does."); look.setTooltip ("Light or dark look. Remembered for every TARE.");

    proc.flipWanted.store (true); applyLook(); setSize (kW, kH); startTimerHz (30);
}
UI::~UI() { stopTimer(); proc.flipWanted.store (false); proc.monitor.store (0); proc.dim.store (false); proc.hearLows.store (false); proc.hearDiff.store (false); }

void UI::applyLook() { sh.pal = proc.darkLook() ? dark() : light(); look.setToggleState (proc.darkLook(), juce::dontSendNotification); repaint(); }
void UI::setHelp (bool on) { helpOn = on; help.setToggleState (on, juce::dontSendNotification); if (on) tips = std::make_unique<juce::TooltipWindow> (this, 400); else tips.reset(); }
void UI::stepPreset (int by) { proc.applyPreset ((proc.presetIndex() + by + tare::kNumPresets) % tare::kNumPresets); }
void UI::presetMenu()
{
    juce::PopupMenu m; for (int i = 0; i < tare::kNumPresets; ++i) m.addItem (i + 1, tare::kPresets[i].name, true, i == proc.presetIndex());
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetBtn), [this] (int r) { if (r > 0) proc.applyPreset (r - 1); });
}

juce::String UI::noteText() const
{
    static const char* unit[] = { "dB peak", "VU", "LUFS" }; const int mode = juce::jlimit (0, 2, (int) proc.param ("meter"));
    if (proc.isTaring()) return "Listening: " + juce::String (proc.taredSeconds(), 1) + " s, with TRIM back at 0. Click again, or stop the song, to set TRIM.";
    if (proc.tareNote() == 1) return "TRIM set. The loudest part weighed " + juce::String (proc.lastTareDb(), 1) + " " + unit[mode] + ".";
    if (proc.tareNote() == 2) return "Nothing was heard. Play the track and try again.";
    return "Play the loudest part. TARE puts TRIM back to 0, weighs the track, and sets TRIM so it sits on the target.";
}
juce::String UI::flipText() const
{
    if (! proc.sidechainHeard.load()) return "Send another track to the sidechain to compare polarity and timing with it.";
    if (! proc.flipValid.load()) return "Listening to both tracks...";
    if (proc.flipIsApplied() || proc.flipGainDb.load() < 0.05f) return "Polarity and timing already give the fullest sum.";
    const int lag = proc.flipLag.load();
    return juce::String (proc.flipFlip.load() ? "Flipped" : "Not flipped") + (lag == 0 ? juce::String (", no shift") : ", " + juce::String (std::abs (lag)) + " samples " + (lag > 0 ? "later" : "earlier"))
           + ": " + juce::String (proc.flipGainDb.load(), 1) + " dB fuller.";
}
juce::String UI::matchText() const
{
    const int role = (int) proc.param ("role"), pair = (int) proc.param ("pair"); const float m = proc.matchDb(); const juce::String db = (m > 0 ? "+" : "") + juce::String (m, 1) + " dB";
    if (role == 0) return "One TARE before a chain, one after: the second matches the loudness of the first.";
    if (role == 1) return "Telling pair " + juce::String (pair) + " how loud the track is here.";
    if (proc.matchLinked() || proc.param ("hold") > 0.5f)
    {   juce::String s = proc.param ("hold") > 0.5f ? "Held at " + db + "." : "Matching the chain to BEFORE: " + db + ".";
        if (proc.chainOk.load()) { const float c = proc.chainPeak.load(); s << "\nPeaks " << (c >= 0.05f ? "+" : (c <= -0.05f ? juce::String::fromUTF8 ("\xe2\x88\x92") : juce::String())) << juce::String (std::abs (c), 1) << " dB over BEFORE, at the same loudness."; }
        return s; }
    return "No BEFORE found on pair " + juce::String (pair) + ". Both must run in the same DAW.";
}

void UI::timerCallback()
{
    const auto& mt = proc.engine.meters; const int mode = juce::jlimit (0, 2, (int) proc.param ("meter"));
    const float lvl = mode == 0 ? mt.weighPeakDb.load() : (mode == 1 ? mt.weighVuDb.load() : mt.weighLufs.load());
    shownLevel = lvl; const float off = lvl > -100.0f ? juce::jlimit (-12.0f, 12.0f, lvl - proc.param ("target")) : -12.0f;
    needle += 0.3f * (off - needle);
    levL = mt.outL.load(); levR = mt.outR.load(); const float tilt = (levL > -90.0f || levR > -90.0f) ? juce::jlimit (-1.0f, 1.0f, (levL - levR) / 12.0f) : 0.0f; tiltNow += 0.2f * (tilt - tiltNow);
    bubble += 0.25f * (mt.corr.load() - bubble);
    // the spirit level: in the middle when left and right agree; the less they agree the further out, towards the louder side
    if (levL > levR + 0.5f) lean = -1.0f; else if (levR > levL + 0.5f) lean = 1.0f;      // (it changes sides only when the other side is clearly louder)
    bubbleX += 0.25f * (lean * juce::jlimit (0.0f, 1.0f, (0.9f - bubble) / 1.9f) - bubbleX);      // in the middle from +0.9 up: a stereo track that is safe in mono reads level
    auto bar = [] (float lin) { return juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (lin, -60.0f) + 60.0f) / 60.0f); }; inBar = bar (mt.inPeak.load()); outBar = bar (mt.outPeak.load());

    auto sel = [] (std::initializer_list<Tog*> bs, int v) { int i = 0; for (auto* b : bs) b->setToggleState (i++ == v, juce::dontSendNotification); };
    sel ({ &mPeak, &mVu, &mLufs }, mode); sel ({ &modeBal, &modeStereo }, (int) proc.param ("panMode")); sel ({ &bSum, &bLeft, &bRight, &bAligned, &bShelf }, (int) proc.param ("bassMode")); bassDepth.setVisible ((int) proc.param ("bassMode") == 4);
    const int role = (int) proc.param ("role"); sel ({ &roleOff, &roleBefore, &roleAfter }, role);
    sel ({ &monL, &monR, &monMono, &monSide }, proc.monitor.load() - 1); dim.setToggleState (proc.dim.load(), juce::dontSendNotification); hear.setToggleState (proc.hearLows.load(), juce::dontSendNotification);
    tareBtn.setButtonText (proc.isTaring() ? "SET" : "TARE"); muteStop.setButtonText (proc.param ("muteStop") > 0.5f ? "ON" : "OFF");
    pairBtn.setButtonText ("PAIR " + juce::String ((int) proc.param ("pair"))); hold.setEnabled (role == 2); pairBtn.setEnabled (role != 0); hearDiffBtn.setEnabled (role == 2); hearDiffBtn.setToggleState (proc.hearDiff.load(), juce::dontSendNotification);
    apply.setEnabled (proc.sidechainHeard.load() && proc.flipValid.load() && ! proc.flipIsApplied() && proc.flipGainDb.load() >= 0.05f);
    ab.setButtonText (proc.isB() ? "a | B" : "A | b"); undo.setEnabled (proc.undo.canUndo());
    if (proc.presetIndex() != shownPreset) { shownPreset = proc.presetIndex(); presetBtn.setButtonText (tare::kPresets[juce::jlimit (0, tare::kNumPresets - 1, shownPreset)].name); }
    if (look.getToggleState() != proc.darkLook()) applyLook();
    { const bool b = proc.param ("bands") > 0.5f; tree.setVisible (b); treeBtn.setVisible (b); floorF.setVisible (b); }
    repaint();
}

void UI::resized()
{
    prev.setBounds (366, 16, 32, 32); presetBtn.setBounds (404, 16, 232, 32); next.setBounds (642, 16, 32, 32); ab.setBounds (682, 16, 56, 32); undo.setBounds (746, 16, 60, 32); look.setBounds (816, 18, 52, 28); help.setBounds (878, 16, 32, 32);
    mPeak.setBounds (156, 94, 46, 26); mVu.setBounds (206, 94, 34, 26); mLufs.setBounds (244, 94, 46, 26);
    target.setBounds (32, 338, 258, 46); tareBtn.setBounds (32, 392, 258, 52); trim.setBounds (32, 612, 125, 32); gain.setBounds (165, 612, 125, 32);
    bandsBtn.setBounds (436, 94, 62, 26); modeBal.setBounds (504, 94, 72, 26); modeStereo.setBounds (580, 94, 82, 26);
    treeBtn.setBounds (338, 122, 56, 24); floorF.setBounds (548, 118, 114, 30); tree.setBounds (330, 150, 340, 100); peakR.setBounds (32, 528, 258, 18);
    pan.setBounds (424, 262, 188, 20); width.setBounds (424, 290, 188, 20);
    { Tog* bs[] = { &polL, &polR, &swap, &mono, &mute, &dc }; for (int i = 0; i < 6; ++i) bs[i]->setBounds (338 + (i % 3) * 110, 404 + (i / 3) * 38, 104, 32); }
    bassDepth.setBounds (410, 520, 112, 26); bassHz.setBounds (522, 520, 88, 26); bassOn.setBounds (618, 520, 44, 26);
    { Tog* bs[] = { &bSum, &bLeft, &bRight, &bAligned, &bShelf, &hear }; const int w[] = { 44, 48, 54, 66, 52, 50 }; int x = 338; for (int i = 0; i < 6; ++i) { bs[i]->setBounds (x, 554, w[i], 32); x += w[i] + 2; } }
    lowCut.setBounds (338, 606, 100, 32); highCut.setBounds (450, 606, 100, 32); delay.setBounds (562, 606, 100, 32);
    monL.setBounds (710, 134, 68, 32); monR.setBounds (785, 134, 68, 32); monMono.setBounds (860, 134, 68, 32); monSide.setBounds (710, 172, 105, 32); dim.setBounds (823, 172, 105, 32);
    apply.setBounds (710, 312, 218, 36);
    pairBtn.setBounds (862, 366, 66, 24); roleOff.setBounds (710, 398, 68, 32); roleBefore.setBounds (785, 398, 68, 32); roleAfter.setBounds (860, 398, 68, 32); hold.setBounds (710, 490, 105, 30); hearDiffBtn.setBounds (823, 490, 105, 30);
    muteStop.setBounds (872, 606, 56, 30);
}

// DIFFERENCE: how much the chain between BEFORE and AFTER changed the sound, at the same loudness
void UI::drawDiff (juce::Graphics& g) const
{
    const auto& p = sh.pal; const auto& m = *proc.diff; const int role = (int) proc.param ("role");
    label (g, "DIFFERENCE", 710, 530);
    g.setFont (sh.fonts.ui (12.0f, 0)); g.setColour (p.muted);
    auto minus = [] (float v, int dec) { return (v < 0 ? juce::String::fromUTF8 ("\xe2\x88\x92") : juce::String()) + (dec == 0 ? juce::String (juce::roundToInt (std::abs (v))) : juce::String (std::abs (v), dec)); };
    if (role != 2) { g.drawFittedText ("On AFTER: how much the chain changed the sound.", 710, 548, 218, 32, juce::Justification::topLeft, 2, 1.0f); return; }
    if (! proc.matchLinked()) { g.drawFittedText ("Needs a BEFORE on the same pair.", 710, 548, 218, 32, juce::Justification::topLeft, 2, 1.0f); return; }
    if (m.seconds.load() <= 0.0f) { g.drawFittedText (m.valid.load() ? "Comparing..." : "Lining up with BEFORE: play the song.", 710, 548, 218, 32, juce::Justification::topLeft, 2, 1.0f); return; }
    auto signedDb = [&minus] (float v) { return (v >= 0.05f ? "+" : "") + minus (std::abs (v) < 0.05f ? 0.0f : v, 1); };
    // 1. loudness: how much louder the chain made it (K-weighted, like LUFS)
    const float lo = m.louderDb(); g.setColour (p.ink); g.setFont (sh.fonts.num (22.0f));
    g.drawText (std::abs (lo) < 0.05f ? juce::String ("SAME LOUDNESS") : (lo > 0 ? "LOUDER " : "QUIETER ") + signedDb (lo) + " dB", 710, 546, 218, 26, juce::Justification::centredLeft, false);
    // 2. tone: each band up or down, at the same loudness
    g.setFont (sh.fonts.ui (11.0f, 0)); g.setColour (p.ink);
    juce::String bands; const char* names[] = { "LOWS ", "MIDS ", "TOP " };
    for (int i = 0; i < 3; ++i) bands << names[i] << signedDb (m.toneDb[i].load()) << (i < 2 ? "   " : "");
    g.drawText (bands, 710, 574, 218, 14, juce::Justification::centredLeft, false);
    // 3. everything else it changed (limiting, compression, saturation, width): what is left after the subtraction, in % of the level
    const float d = m.diffDb.load(); g.setColour (p.muted);
    const float pc = 100.0f * std::pow (10.0f, d / 20.0f);
    g.drawText ((d < -60.0f ? juce::String ("unchanged") : "changed " + juce::String (pc, pc < 10.0f ? 1 : 0) + " %") + ", over " + juce::String ((int) m.seconds.load()) + " s", 710, 588, 218, 14, juce::Justification::centredLeft, false);
}

void UI::card (juce::Graphics& g, juce::Rectangle<int> r) const { g.setColour (sh.pal.card); g.fillRoundedRectangle (r.toFloat(), 14.0f); g.setColour (sh.pal.line); g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 14.0f, 1.0f); }
void UI::label (juce::Graphics& g, const juce::String& t, int x, int y, int w) const { g.setColour (sh.pal.muted); g.setFont (sh.fonts.ui (11.0f, 1, 0.12f)); g.drawText (t, x, y, w, 14, juce::Justification::centredLeft, false); }

void UI::drawDial (juce::Graphics& g, juce::Rectangle<float> r) const
{
    const auto& p = sh.pal; const float cx = r.getCentreX(), cy = r.getBottom() - 8.0f, rad = 108.0f, pi = juce::MathConstants<float>::pi;
    juce::Path arc; arc.addCentredArc (cx, cy, rad, rad, 0.0f, -pi / 2, pi / 2, true); g.setColour (p.line); g.strokePath (arc, juce::PathStrokeType (10.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    juce::Path zone; zone.addCentredArc (cx, cy, rad, rad, 0.0f, -0.34f, 0.34f, true); g.setColour (p.ink); g.strokePath (zone, juce::PathStrokeType (10.0f));
    g.setColour (p.muted); for (float a : { 0.0f, -0.55f, 0.55f, -1.1f, 1.1f }) { const float s = std::sin (a), c = -std::cos (a); g.drawLine (cx + s * 96.0f, cy + c * 96.0f, cx + s * 86.0f, cy + c * 86.0f, 1.5f); }
    g.setFont (sh.fonts.ui (10.0f, 1, 0.1f)); g.drawText ("TARGET", (int) cx - 40, (int) cy - 78, 80, 12, juce::Justification::centred, false);
    g.setFont (sh.fonts.ui (10.0f, 0)); g.drawText (juce::String::fromUTF8 ("\xe2\x88\x92" "12"), (int) cx - 90, (int) cy - 12, 30, 12, juce::Justification::centredLeft, false); g.drawText ("+12", (int) cx + 60, (int) cy - 12, 30, 12, juce::Justification::centredRight, false);
    const float a = needle / 12.0f * 1.40f; g.setColour (p.acc); g.drawLine (juce::Line<float> (cx, cy, cx + std::sin (a) * 94.0f, cy - std::cos (a) * 94.0f), 3.0f);
    g.setColour (p.ink); g.fillEllipse (cx - 6.0f, cy - 6.0f, 12.0f, 12.0f);
}

void UI::drawBalance (juce::Graphics& g, juce::Rectangle<float> r) const
{
    const auto& p = sh.pal; const float cx = r.getCentreX(), top = r.getY() + 20.0f, a = tiltNow * 0.14f, half = 120.0f;
    g.setColour (p.ink); g.drawLine (cx, top - 2.0f, cx, top + 90.0f, 2.0f); g.drawLine (cx - 40.0f, top + 94.0f, cx + 40.0f, top + 94.0f, 2.0f);
    const juce::Point<float> l (cx - half * std::cos (a), top + 4.0f + half * std::sin (a)), rr (cx + half * std::cos (a), top + 4.0f - half * std::sin (a));
    g.drawLine (juce::Line<float> (l, rr), 2.0f);
    auto pan = [&] (juce::Point<float> e, const juce::String& t)
    {
        const float y = e.y + 54.0f; g.setColour (p.ink); g.drawLine (e.x, e.y, e.x - 24.0f, y, 1.2f); g.drawLine (e.x, e.y, e.x + 24.0f, y, 1.2f);
        juce::Path d; d.startNewSubPath (e.x - 30.0f, y); d.lineTo (e.x + 30.0f, y); d.addCentredArc (e.x, y, 30.0f, 14.0f, 0.0f, juce::MathConstants<float>::halfPi, juce::MathConstants<float>::pi * 1.5f, false); d.closeSubPath();
        g.setColour (p.ground); g.fillPath (d); g.setColour (p.ink); g.strokePath (d, juce::PathStrokeType (2.0f));
        g.setFont (sh.fonts.ui (12.0f, 1)); g.drawText (t, (int) e.x - 50, (int) r.getY() + 100, 100, 16, juce::Justification::centred, false);
    };
    auto txt = [] (float db) { return db > -90.0f ? juce::String (db, 1).replaceCharacter ('-', juce::juce_wchar (0x2212)) : juce::String::fromUTF8 ("\xe2\x88\x92\xe2\x88\x9e"); };
    pan (l, "L " + txt (levL)); pan (rr, "R " + txt (levR));
    g.setColour (p.acc); g.fillEllipse (cx - 5.0f, top - 3.0f, 10.0f, 10.0f);
}

void TreeView::paint (juce::Graphics& g)
{
    const auto& p = sh.pal; const float h = (float) getHeight();
    g.setColour (p.line); for (float x : { kCx - kUnit, kCx + kUnit }) for (float y = 0; y < h; y += 6.0f) g.fillRect (x - 0.5f, y, 1.0f, 3.0f);    // the 100 % marks
    g.setColour (p.line); g.fillRect (kCx - 0.5f, 0.0f, 1.0f, h);
    for (int k = 0; k < tw::kBands; ++k)
    {
        const float top = rowTop (k), want = prm ("bw" + juce::String (k + 1))->convertFrom0to1 (prm ("bw" + juce::String (k + 1))->getValue()) / 100.0f * (float) proc.param ("width") / 100.0f;
        const float held = juce::jlimit (0.0f, want, proc.engine.meters.bandHeld[k].load()), got = want - held;
        const float hw = juce::jlimit (0.0f, 2.0f, want) * kUnit, gw = juce::jlimit (0.0f, 2.0f, got) * kUnit;
        const juce::Rectangle<float> bar (kCx - hw, top + 3.0f, 2.0f * hw, kRow - 8.0f), real (kCx - gw, top + 3.0f, 2.0f * gw, kRow - 8.0f);
        if (hw < 1.5f) { g.setColour (p.ink); g.fillRect (kCx - 1.5f, top + 3.0f, 3.0f, kRow - 8.0f); }        // mono: a line in the middle
        else
        {
            if (held > 0.005f)
            {   g.setColour (p.acc); g.drawRoundedRectangle (bar.reduced (0.5f), 3.0f, 1.0f);
                juce::Path hatch; for (float x = bar.getX() - kRow; x < bar.getRight(); x += 5.0f) { hatch.startNewSubPath (x, bar.getBottom()); hatch.lineTo (x + bar.getHeight(), bar.getY()); }
                g.saveState(); g.reduceClipRegion (bar.toNearestInt()); g.strokePath (hatch, juce::PathStrokeType (1.0f)); g.restoreState(); }
            g.setColour (p.ink); g.fillRoundedRectangle (real, 3.0f);
        }
        g.setColour (p.ink); g.setFont (sh.fonts.num (12.0f));
        g.drawText (juce::String (juce::roundToInt (want * 100.0f)) + " %", 268, (int) top, 64, (int) kRow - 2, juce::Justification::centredRight, false);
    }
    g.setColour (p.muted); g.setFont (sh.fonts.num (11.0f));
    for (int s = 0; s < tw::kBands - 1; ++s)
    {   auto* x = prm ("bxo" + juce::String (s + 1)); const float y = rowTop (s) - 1.0f;
        g.fillRect (8.0f, y, 44.0f, 1.0f); g.drawText (x->getCurrentValueAsText(), 8, (int) y - 13, 52, 12, juce::Justification::centredLeft, false); }
}
void TreeView::mouseDown (const juce::MouseEvent& e)
{
    proc.undo.beginNewTransaction(); dragBand = dragSplit = -1;
    if (e.x < 64)
    {   int best = -1; float bd = 1e9f; for (int s = 0; s < tw::kBands - 1; ++s) { const float d = std::abs ((float) e.y - (rowTop (s) - 7.0f)); if (d < bd) { bd = d; best = s; } }
        dragSplit = best; auto* x = prm ("bxo" + juce::String (best + 1)); splitFrom = x->getValue(); x->beginChangeGesture(); }
    else { dragBand = bandAt ((float) e.y); prm ("bw" + juce::String (dragBand + 1))->beginChangeGesture(); mouseDrag (e); }
}
void TreeView::mouseDrag (const juce::MouseEvent& e)
{
    if (dragSplit >= 0) { auto* x = prm ("bxo" + juce::String (dragSplit + 1)); x->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, splitFrom - (float) e.getDistanceFromDragStartY() * (e.mods.isShiftDown() ? 0.001f : 0.005f))); }
    else if (dragBand >= 0)
    {   const float scale = juce::jmax (0.05f, (float) proc.param ("width") / 100.0f);       // the bar shows the band times WIDTH: drag sets the band
        auto* w = prm ("bw" + juce::String (dragBand + 1)); w->setValueNotifyingHost (w->convertTo0to1 (juce::jlimit (0.0f, 200.0f, std::abs ((float) e.x - kCx) / kUnit / scale * 100.0f))); }
}
void TreeView::mouseUp (const juce::MouseEvent&)
{
    if (dragSplit >= 0) prm ("bxo" + juce::String (dragSplit + 1))->endChangeGesture();
    if (dragBand >= 0) prm ("bw" + juce::String (dragBand + 1))->endChangeGesture();
    dragBand = dragSplit = -1;
}
void TreeView::mouseDoubleClick (const juce::MouseEvent& e)
{
    auto* x = e.x < 64 ? prm ("bxo" + juce::String (juce::jlimit (0, tw::kBands - 2, bandAt ((float) e.y + 12.0f) - 1) + 1)) : prm ("bw" + juce::String (bandAt ((float) e.y) + 1));
    x->beginChangeGesture(); x->setValueNotifyingHost (x->getDefaultValue()); x->endChangeGesture();
}

void UI::paint (juce::Graphics& g)
{
    const auto& p = sh.pal; g.fillAll (p.ground);
    g.setColour (p.line); g.fillRect (0, 63, kW, 1);
    g.setColour (p.ink); g.fillPath (logo, juce::AffineTransform::scale (40.0f / tare::kLogoH).translated (20.0f, 12.0f));
    g.setColour (p.muted); g.setFont (sh.fonts.num (11.0f)); g.drawText ("v" JucePlugin_VersionString, 912, 16, 40, 32, juce::Justification::centredRight, false);

    // WEIGH
    card (g, { 16, 80, 290, 572 }); label (g, "WEIGH", 32, 100);
    drawDial (g, { 33.0f, 132.0f, 256.0f, 118.0f });
    {
        const juce::Rectangle<float> d (32.0f, 262.0f, 258.0f, 64.0f); g.setColour (p.disp); g.fillRoundedRectangle (d, 10.0f); g.setColour (p.line); g.drawRoundedRectangle (d.reduced (0.5f), 10.0f, 1.0f);
        const bool live = shownLevel > -100.0f; const float off = shownLevel - proc.param ("target"); static const char* unit[] = { "PEAK dBFS", "VU dBFS", "LUFS" };
        g.setColour (juce::Colours::white); g.setFont (sh.fonts.num (40.0f, true));
        g.drawText (live ? juce::String (shownLevel, 1).replaceCharacter ('-', juce::juce_wchar (0x2212)) : juce::String ("--.-"), 48, 268, 160, 52, juce::Justification::centredLeft, false);
        g.setFont (sh.fonts.num (12.0f)); g.setColour (juce::Colour (0xffC9CDD2)); g.drawText (unit[juce::jlimit (0, 2, (int) proc.param ("meter"))], 180, 284, 96, 14, juce::Justification::centredRight, false);
        g.setColour (p.warn); g.drawText (! live ? juce::String ("no signal") : (std::abs (off) < 0.5f ? juce::String ("on target") : juce::String (std::abs (off), 1) + (off < 0 ? " under" : " over")), 160, 301, 116, 14, juce::Justification::centredRight, false);
    }
    g.setColour (p.muted); g.setFont (sh.fonts.ui (12.0f, 0)); g.drawFittedText (noteText(), 32, 452, 258, 62, juce::Justification::topLeft, 4, 1.0f);
    auto meter = [&] (const char* name, int y, float v, juce::Colour c, float lin)
    {
        label (g, name, 32, y - 7, 34); g.setColour (p.line); g.fillRoundedRectangle (74.0f, (float) y - 3.0f, 154.0f, 6.0f, 3.0f); g.setColour (c); g.fillRoundedRectangle (74.0f, (float) y - 3.0f, 154.0f * v, 6.0f, 3.0f);
        g.setColour (p.ink); g.setFont (sh.fonts.num (12.0f)); const float db = juce::Decibels::gainToDecibels (lin, -120.0f);
        g.drawText (db > -100.0f ? juce::String (db, 1).replaceCharacter ('-', juce::juce_wchar (0x2212)) : juce::String ("--.-"), 232, y - 8, 58, 16, juce::Justification::centredRight, false);
    };
    meter ("IN", 562, inBar, p.muted, proc.engine.meters.inPeak.load()); meter ("OUT", 584, outBar, p.ink, proc.engine.meters.outPeak.load());
    g.setColour (p.line); g.fillRect (32, 600, 258, 1);

    // BALANCE
    card (g, { 322, 80, 356, 412 }); label (g, "BALANCE", 338, 100);
    if (! bandsBtn.getToggleState()) drawBalance (g, { 330.0f, 116.0f, 340.0f, 128.0f });
    label (g, "PAN", 338, 265, 80); label (g, "WIDTH", 338, 293, 80); label (g, "IN PHASE", 338, 323, 80);
    g.setColour (p.ink); g.setFont (sh.fonts.num (13.0f));
    g.drawText (pan.prm.getCurrentValueAsText(), 616, 262, 46, 20, juce::Justification::centredRight, false); g.drawText (width.prm.getCurrentValueAsText(), 606, 290, 56, 20, juce::Justification::centredRight, false);
    {
        const juce::Rectangle<float> t (424.0f, 319.0f, 188.0f, 22.0f); g.setColour (p.tube); g.fillRoundedRectangle (t, 11.0f); g.setColour (p.edge); g.drawRoundedRectangle (t.reduced (0.5f), 11.0f, 1.0f);
        g.setColour (p.muted); g.fillRect (t.getCentreX() - 11.5f, t.getY() + 3.0f, 1.0f, 16.0f); g.fillRect (t.getCentreX() + 10.5f, t.getY() + 3.0f, 1.0f, 16.0f);      // the two marks of a level: the bubble between them
        g.setColour (p.acc); g.fillEllipse (t.getCentreX() + bubbleX * 82.0f - 8.0f, t.getY() + 3.0f, 16.0f, 16.0f);
        g.setColour (p.ink); g.setFont (sh.fonts.num (13.0f)); g.drawText ((bubble >= 0 ? "+" : juce::String::fromUTF8 ("\xe2\x88\x92")) + juce::String (std::abs (bubble), 2), 606, 320, 56, 20, juce::Justification::centredRight, false);
    }
    g.setColour (p.muted); g.setFont (sh.fonts.ui (12.0f, 0)); g.drawFittedText ("A spirit level for mono: bubble between the marks (+0.9 and up), left and right agree. The further out, the less they agree; at the end they cancel. It leans to the louder side.", 338, 350, 324, 48, juce::Justification::topLeft, 3, 0.9f);

    // BASS MONO, filters, delay
    card (g, { 322, 508, 356, 144 }); label (g, "BASS MONO", 338, 526);
    g.setColour (p.line); g.fillRect (338, 596, 324, 1);

    // MONITOR, FLIP CHECK, MATCH PAIR
    card (g, { 694, 80, 250, 572 }); label (g, "MONITOR", 710, 96); g.setColour (p.muted); g.setFont (sh.fonts.ui (12.0f, 0)); g.drawText ("Never saved, never bounced.", 710, 112, 218, 16, juce::Justification::centredLeft, false);
    g.setColour (p.line); g.fillRect (710, 218, 218, 1); label (g, "FLIP CHECK", 710, 232);
    g.setColour (p.ink); g.setFont (sh.fonts.ui (12.0f, 0)); g.drawFittedText (flipText(), 710, 254, 218, 52, juce::Justification::topLeft, 3, 1.0f);
    g.setColour (p.line); g.fillRect (710, 358, 218, 1); label (g, "MATCH PAIR", 710, 371);
    g.setColour (p.ink); g.setFont (sh.fonts.ui (12.0f, 0)); g.drawFittedText (matchText(), 710, 438, 218, 48, juce::Justification::topLeft, 3, 1.0f);
    drawDiff (g);
    label (g, "MUTE ON STOP", 710, 614);
}
}

// ---------------------------------------------------------------------------------------------------- the editor: the window, scaled
TareEditor::TareEditor (TareProcessor& p) : juce::AudioProcessorEditor (p), ui (p), proc (p)
{
    addAndMakeVisible (ui); setResizable (true, true);
    const float scale = juce::jlimit (0.6f, 2.0f, (float) (double) proc.apvts.state.getProperty ("uiScale", 1.0));
    getConstrainer()->setFixedAspectRatio ((double) tui::UI::kW / tui::UI::kH);
    setResizeLimits ((int) (tui::UI::kW * 0.6f), (int) (tui::UI::kH * 0.6f), tui::UI::kW * 2, tui::UI::kH * 2);
    setSize (juce::roundToInt (tui::UI::kW * scale), juce::roundToInt (tui::UI::kH * scale)); ready = true;
}
TareEditor::~TareEditor() {}
void TareEditor::resized()
{
    const float scale = (float) getWidth() / (float) tui::UI::kW;
    ui.setTransform (juce::AffineTransform::scale (scale)); ui.setTopLeftPosition (0, 0);
    if (ready) proc.apvts.state.setProperty ("uiScale", scale, nullptr);
}
