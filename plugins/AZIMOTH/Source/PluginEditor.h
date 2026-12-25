#pragma once
// AZIMOTH's window (1280 x 820, scales with the corner): the stage on the left, this track / the room / the reverb EQ on the
// right, the tail over the dry sound and the output along the bottom. The big EQ view opens over it from the REVERB EQ panel.
#include "DelayPanel.h"
#include "PluginProcessor.h"
#include "Theme.h"
#include "Widgets.h"
#include "Stage.h"
#include "TailStrip.h"
#include "EqDisplay.h"
#include "EqOverlay.h"
#include "TrackDrawer.h"
#include "PresetBrowser.h"

class AzimothEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    static constexpr int W = 1280, H = 820;

    explicit AzimothEditor (AzimothProcessor& p) : juce::AudioProcessorEditor (p), proc (p), main (p, *this)
    {
        setLookAndFeel (&look);
        addAndMakeVisible (main);
        setResizable (true, true);
        setResizeLimits (W * 3 / 4, H * 3 / 4, W * 3 / 2, H * 3 / 2);
        getConstrainer()->setFixedAspectRatio ((double) W / H);
        setSize (W, H);
        startTimerHz (4);
        ++azui::openEditors(); azui::activeEditor() = this;           // (the newest window is the one in use)
        addMouseListener (this, true);
    }
    void mouseEnter (const juce::MouseEvent&) override { azui::activeEditor() = this; }
    void mouseDown (const juce::MouseEvent&) override { azui::activeEditor() = this; }
    ~AzimothEditor() override
    {
        removeMouseListener (this);
        --azui::openEditors(); juce::Component* me = this; azui::activeEditor().compare_exchange_strong (me, nullptr);
        proc.setTest (false); setLookAndFeel (nullptr);
    }   // (the moth stops when the window closes)
    void resized() override
    {
        main.setBounds (0, 0, W, H);
        main.setTransform (juce::AffineTransform::scale ((float) getWidth() / W));
    }
    void paint (juce::Graphics& g) override { g.fillAll (theme::bg0); }

    // (the tests use these)
    void refreshAnalysers() { main.eqMini.refreshNow(); main.overlay.display().refreshNow(); }
    void openEq (bool open) { main.showEq (open); }
    void editTrackForTest (int slot) { main.editTrack (slot); }
    int editingSlotForTest() const { return main.editSlot; }
    void toggleTracksForTest() { main.tracksB.onClick(); }
    void setStripViewForTest (int v, bool drawer = false) { main.tail.setView (v); main.tail.openDrawerForTest (drawer); }
    void openClassicStripForTest() { main.viewsB.onClick(); for (int i = 0; i < 40; ++i) main.stepClassicStrip(); }
    void set3dForTest (bool on, bool mats) { main.stage.set3d (on); main.stage.setMaterials (mats); main.refreshEdit(); }
    void updateMicsForTest() { main.updateMics(); }
    void openBrowserForTest() { main.browser.open(); }
    PresetBrowser& browserForTest() { return main.browser; }
    void applyModeForTest() { main.applyMode(); }
    void stepPresetForTest (int d) { main.stepPreset (d); }
    void showDelayForTest (bool on) { main.showDelay (on); }
    int overlayRefreshesForTest() const { return main.overlay.refreshes; }
    void setEditingForTest (bool on) { main.stage.setEditing (on); main.refreshEdit(); }

private:
    struct Main : public juce::Component
    {
        juce::Image backdrop; float backdropScale = 0;
        Main (AzimothProcessor& p, AzimothEditor& e)
            : proc (p), stage (p), tail (p), overlay (p), link (p, "link", 12.0f), modes (p, "mode"),
              walls (p, "walls"), floor (p, "floor"), ceiling (p, "ceiling"), shapeBox (p, "shape"), micBox (p, "micSetup", 10.5f), micTypeBox (p, "micType", 10.5f),
              micSpaceV (p, "micSpace", "SPACING"), micHeightV (p, "micHeight", "HEIGHT", 0.1f),
              mixMainV (p, "micMain", "MAIN", 0.5f, " dB", 1, -59.9f), mixOutV (p, "micOut", "OUTRIG", 0.5f, " dB", 1, -59.9f),
              mixAmbV (p, "micAmb", "AMBIENT", 0.5f, " dB", 1, -59.9f), mixCloseV (p, "micClose", "CLOSE", 0.5f, " dB", 1, -59.9f),
              azK (p, "az", "Azimuth", theme::amber), elK (p, "el", "Elevation", theme::amber), distK (p, "dist", "Distance", theme::amber), sendK (p, "send", "Send", theme::amber),
              sizeK (p, "size", "Size", theme::blue, 52), decayK (p, "decay", "Decay", theme::blue, 92), preK (p, "predelay", "Pre-delay", theme::blue, 52), preNoteK (p, "preNote", "Pre-delay", theme::blue, 52),
              brightK (p, "bright", "Brightness", theme::blue, 52),
              diffK (p, "diffusion", "Diffusion", theme::blue, 52), twangK (p, "twang", "Twang", theme::blue, 52), eraK (p, "era", "Era", theme::blue, 52),
              duckK (p, "duck", "Duck", theme::amber, 46, false), gateK (p, "gate", "Gate", theme::amber, 46, false), closeK (p, "gateRel", "Close", theme::amber, 46, false), heatK (p, "heat", "Heat", theme::amber, 46, false), tailK (p, "tail", "Tail", theme::amber, 46, false),
              monoK (p, "mono", "Mono <", theme::amber, 46, false), treeK (p, "treeAmt", "Tree", theme::amber, 46, false), widthK (p, "width", "Width", theme::amber, 46, false), mixK (p, "mix", "Mix", theme::amber, 84, false),
              outK (p, "out", "Output", theme::amber, 46, false), modK (p, "mod", "Mod", theme::blue, 52), levelK (p, "rlevel", "Level", theme::blue, 52), drawer (p),
              placeRow (p, "place", theme::amber, 11.5f), renderRow (p, "render", theme::blue, 10.5f), useRow (p, "roomUse", theme::amber, 10.5f), bigEq (p), browser (p), delayPanel (p),
              rAz (RemoteKnob::Az, "Azimuth", theme::blue), rEl (RemoteKnob::El, "Elevation", theme::blue), rDist (RemoteKnob::Dist, "Distance", theme::blue),
              rSend (RemoteKnob::Send, "Send", theme::blue), eqMini (p)
        {
            logo = juce::ImageCache::getFromMemory (BinaryData::azimothlogo_png, BinaryData::azimothlogo_pngSize);
            juce::ignoreUnused (e);
            for (juce::Component* c : { (juce::Component*) &stage, (juce::Component*) &tail, (juce::Component*) &link, (juce::Component*) &modes,
                                        (juce::Component*) &walls, (juce::Component*) &floor, (juce::Component*) &ceiling,
                                        (juce::Component*) &azK, (juce::Component*) &elK, (juce::Component*) &distK, (juce::Component*) &sendK,
                                        (juce::Component*) &sizeK, (juce::Component*) &decayK, (juce::Component*) &preK, (juce::Component*) &diffK,
                                        (juce::Component*) &twangK, (juce::Component*) &eraK,
                                        (juce::Component*) &duckK, (juce::Component*) &heatK, (juce::Component*) &tailK, (juce::Component*) &monoK, (juce::Component*) &treeK, (juce::Component*) &treeB,
                                        (juce::Component*) &widthK, (juce::Component*) &mixK, (juce::Component*) &outK, (juce::Component*) &eqMini,
                                        (juce::Component*) &openEqB, (juce::Component*) &sidesB, (juce::Component*) &aB, (juce::Component*) &bB,
                                        (juce::Component*) &helpB, (juce::Component*) &brightK, (juce::Component*) &tracksB,
                                        (juce::Component*) &modK, (juce::Component*) &levelK, (juce::Component*) &preNoteK, (juce::Component*) &syncB, (juce::Component*) &ecoB, (juce::Component*) &gateK, (juce::Component*) &closeK, (juce::Component*) &irB, (juce::Component*) &placeRow, (juce::Component*) &renderRow,
                                        (juce::Component*) &freezeB, (juce::Component*) &scB, (juce::Component*) &undoB, (juce::Component*) &redoB,
                                        (juce::Component*) &useRow, (juce::Component*) &shapeBox, (juce::Component*) &editB, (juce::Component*) &view3dB, (juce::Component*) &matsB, (juce::Component*) &viewsB, (juce::Component*) &micBox, (juce::Component*) &micTypeBox, (juce::Component*) &micSpaceV, (juce::Component*) &micHeightV, (juce::Component*) &mixMainV, (juce::Component*) &mixOutV, (juce::Component*) &mixAmbV, (juce::Component*) &mixCloseV })
                addAndMakeVisible (c);
            preNoteK.setVisible (proc.param ("preSync") > 0.5f); preK.setVisible (proc.param ("preSync") < 0.5f);
            addChildComponent (bigEq);
            for (juce::Component* c : { (juce::Component*) &rAz, (juce::Component*) &rEl, (juce::Component*) &rDist, (juce::Component*) &rSend,
                                        (juce::Component*) &backB, (juce::Component*) &drawer })
                addChildComponent (c);
            decayK.big = true; mixK.big = true;
            stylePill (tracksB, 11, theme::ink); tracksB.setButtonText ("TRACKS"); tracksB.setTooltip ("The linked tracks: pick one to edit it from here");
            tracksB.setClickingTogglesState (false);
            tracksB.onClick = [this] { drawer.setVisible (! drawer.isVisible()); if (drawer.isVisible()) drawer.toFront (false); tracksB.setToggleState (drawer.isVisible(), juce::dontSendNotification); };   // (over TEST IT and the mic controls)
            tracksB.setColour (juce::TextButton::buttonOnColourId, theme::blue);
            stylePill (backB, 10.5f, theme::amber); backB.setButtonText ("BACK TO THIS TRACK"); backB.onClick = [this] { editTrack (-1); };
            stylePill (keepB, 10.5f, theme::dim); keepB.setButtonText ("KEEP LEVEL"); keepB.setClickingTogglesState (true);
            keepB.setTooltip ("Keep this track as loud wherever you place it: far away sounds far through the room, not quieter");
            keepAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "keepLevel", keepB);
            addAndMakeVisible (keepB);
            // presets (the room)
            for (auto* b : { &prevB, &nextB, &presetB, &saveB }) { stylePill (*b, 12, theme::ink); addAndMakeVisible (b); }
            prevB.setButtonText ("<"); nextB.setButtonText (">"); saveB.setButtonText ("SAVE");
            prevB.setTooltip ("Previous preset"); nextB.setTooltip ("Next preset"); presetB.setTooltip ("Presets: the room for every linked track (where each track sits stays)");
            saveB.setTooltip ("Save the room as a preset");
            prevB.onClick = [this] { stepPreset (-1); }; nextB.onClick = [this] { stepPreset (1); };
            presetB.onClick = [this] { browser.open(); }; saveB.onClick = [this] { savePreset(); };
            browser.onSave = [this] { savePreset(); };
            browser.onLoaded = [this] { repaint(); };
            // FREEZE (this track), the DUCK key, undo / redo
            stylePill (freezeB, 10.5f, theme::dim); freezeB.setButtonText ("FREEZE"); freezeB.setClickingTogglesState (true);
            freezeB.setColour (juce::TextButton::buttonOnColourId, theme::blue);
            freezeB.setTooltip ("Hold the reverb's tail as it is (it takes in nothing new) until you let go");
            freezeAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "freeze", freezeB);
            stylePill (scB, 9.5f, theme::dim); scB.setButtonText ("SC"); scB.setClickingTogglesState (true);
            scB.setTooltip ("DUCK listens to the sidechain (another track, routed to AZIMOTH's sidechain input) instead of this track");
            scAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "duckKey", scB);
            stylePill (treeB, 9.5f, theme::dim); treeB.setButtonText ("TREE"); treeB.setClickingTogglesState (true);
            treeB.setTooltip ("TREE: the reverb's width shaped like TARE's TREE: the low mids and upper mids opened, the top closed (it smears on small speakers), the mids as they are. The TREE knob beside the pill sets how much. Only the reverb's sides change, so its mono sum stays the same; off in every preset");
            treeAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "tree", treeB);
            stylePill (syncB, 9.5f, theme::dim); syncB.setButtonText ("SYNC"); syncB.setClickingTogglesState (true);
            syncB.setColour (juce::TextButton::buttonOnColourId, theme::blue);
            syncB.setTooltip ("PRE-DELAY as a note value at the song's tempo (1/64 to 1/2, D = dotted, T = triplet), up to 500 ms");
            syncAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "preSync", syncB);
            stylePill (ecoB, 10.5f, theme::dim); ecoB.setButtonText ("ECO"); ecoB.setClickingTogglesState (true);
            ecoB.setColour (juce::TextButton::buttonOnColourId, theme::blue);
            ecoB.setTooltip ("ECO: fewer reflections (up to the 2nd order) for about 40% less CPU, on every track linked to this room (the whole session in one click). For big sessions, also try EARLY on the tracks and one AZIMOTH set to TAIL on a send");
            ecoAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "eco", ecoB);
            stylePill (irB, 10.5f, theme::ink); irB.onClick = [this] { chooseIr(); }; refreshIrButton();
            stylePill (delayB, 9.5f, theme::dim); delayB.setButtonText ("DELAY");
            delayB.setTooltip ("The delay: NORMAL or PING-PONG echoes on this track's way out, with its own presets (click again for the output)");
            delayB.onClick = [this] { showDelay (! delayView); };
            addAndMakeVisible (delayB); addChildComponent (delayPanel);
            stylePill (testB, 7.5f, theme::ink); testB.setButtonText ("TEST IT");
            testB.setTooltip ("A moth flutters through this track's placement only (no room): drag it round the head to hear where it is. Click again to stop");
            testB.onClick = [this] { proc.setTest (! proc.testing()); };
            addAndMakeVisible (testB);
            stylePill (undoB, 13); undoB.setButtonText (juce::String (juce::CharPointer_UTF8 ("\xe2\x86\xb6"))); undoB.setTooltip ("Undo");
            stylePill (redoB, 13); redoB.setButtonText (juce::String (juce::CharPointer_UTF8 ("\xe2\x86\xb7"))); redoB.setTooltip ("Redo");
            undoB.onClick = [this] { proc.undo.undo(); repaint(); }; redoB.onClick = [this] { proc.undo.redo(); repaint(); };
            placeRow.setTooltip ("PLACE: this track placed in the room. CLASSIC: a traditional reverb (the track as it is, plus a true-stereo reverb): for sends, buses, any track");
            renderRow.setTooltip ("How you listen: HEADPHONES uses ear cues (3D on headphones); SPEAKERS pans without them (nothing coloured on monitors); MICS hears the room through a stereo mic setup where the listener stands (shared by the linked tracks)");
            micBox.setTooltip ("The mic setup: XY and BLUMLEIN (one spot, level differences only: focused, safe in mono), ORTF and NOS (a little apart: natural), AB (spaced omnis: wide and roomy), DECCA TREE (three omnis, the film and orchestra standard)");
            micTypeBox.setTooltip ("The mics' type: IDEAL (the pattern exactly as drawn, flat), or an estimate of a classic model from its published curves: its tone, how its pattern changes from lows to highs, proximity effect up close, tube colour. Estimates, not captures of real mics");
            micSpaceV.setTooltip ("AB and DECCA TREE: how far apart the outer mics are (drag up / down, double-click: 2 m)");
            micHeightV.setTooltip ("How high the mics are (drag up / down, double-click: 2 m)");
            mixMainV.setTooltip ("MAIN: the setup above (drag up / down; double-click: 0 dB; all the way down: off)");
            mixOutV.setTooltip ("OUTRIGGERS: two omnis 2 m outside the main pair, for width (all the way down: off, no CPU)");
            mixAmbV.setTooltip ("AMBIENT: two cardioids 6 m behind and 2 m above, facing away: mostly the room (all the way down: off, no CPU)");
            mixCloseV.setTooltip ("CLOSE: each track's own spot mic, dry and panned where it sits (all the way down: off)");
            placeRow.onChange = [this] (int) { applyMode(); };
            useRow.setTooltip ("How much of the room this track gets: ROOM (reflections and tail), EARLY (the first reflections only: near and far without a wash), DRY (placement only, the lightest on CPU; KEEP LEVEL stands aside)");
            useRow.onChange = [this] (int) { keepB.setEnabled (proc.param ("roomUse") < 1.5f); repaint(); };
            bigEq.onSelect = [] {};
            addMouseListener (this, true);       // every click starts a new step to undo
            presetB.setButtonText (proc.presetName() + juce::String (juce::CharPointer_UTF8 ("  \xe2\x96\xbe")));
            drawer.onSelect = [this] (int slot) { editTrack (slot); };
            stage.onSelectTrack = [this] (int slot) { editTrack (slot); };
            addChildComponent (overlay);
            addChildComponent (help);
            addChildComponent (browser);

            eqMini.mini = true;
            eqMini.onOpen = [this] { showEq (true); };
            overlay.onClose = [this] { showEq (false); };
            stylePill (openEqB, 11, theme::ink); openEqB.setButtonText ("OPEN EQ VIEW"); openEqB.onClick = [this] { showEq (true); };
            stylePill (sidesB, 11, theme::dim); sidesB.setButtonText ("SIDES"); sidesB.setTooltip ("A different material on each wall");
            sidesB.onClick = [this] { openSides(); };
            stylePill (aB, 12); aB.setButtonText ("A"); aB.onClick = [this] { proc.switchAB (0); };
            stylePill (bB, 12); bB.setButtonText ("B"); bB.onClick = [this] { proc.switchAB (1); };
            aB.setTooltip ("Two settings to compare: A and B"); bB.setTooltip ("Two settings to compare: A and B");
            stylePill (helpB, 13); helpB.setButtonText ("?"); helpB.onClick = [this] { help.setVisible (! help.isVisible()); help.toFront (false); };
            for (auto* cb : { &walls, &floor, &ceiling }) cb->setTooltip ("The material: how it soaks up lows, mids and highs, and how rough it is");
            // VINTAGE shown next to ROOM (the parameter keeps its values: sessions and presets stay as they were)
            modes.setOrder ({ az::Room, az::Vintage, az::Chamber, az::Hall, az::PlateM, az::SpringM, az::Gated, az::BloomM, az::SwellM, az::ReverseM, az::IRM });
            stylePill (editB, 10.5f, theme::ink); editB.setButtonText ("EDIT");
            editB.setColour (juce::TextButton::buttonOnColourId, theme::amber);
            editB.setTooltip ("Draw the room: drag its corners, add and remove them, give each wall a material. Starting from a shape copies it into CUSTOM");
            editB.onClick = [this] { if (stage.is3d()) stage.set3d (false); stage.setEditing (! stage.isEditing()); refreshEdit(); };
            stylePill (view3dB, 10.5f, theme::ink); view3dB.setButtonText ("3D");
            view3dB.setColour (juce::TextButton::buttonOnColourId, theme::blue);
            view3dB.setTooltip ("The room in 3D: drag to orbit, drag the moth to move this track, shift-drag for its height, scroll to zoom, double-click to reset the camera");
            view3dB.onClick = [this] { if (stage.isEditing()) stage.setEditing (false); stage.set3d (! stage.is3d()); refreshEdit(); };
            stylePill (viewsB, 10, theme::ink);
            viewsB.setButtonText (juce::String (juce::CharPointer_UTF8 ("VIEWS \xe2\x96\xb4")));
            viewsB.setColour (juce::TextButton::buttonOnColourId, theme::blue);
            viewsB.setTooltip ("CLASSIC: slide up the strip (echogram, decay, room load, masking, stereo, tail) over the reverb's shape");
            viewsB.onClick = [this]
            {
                stripTarget = stripTarget > 0.5f ? 0.0f : 1.0f;
                viewsB.setToggleState (stripTarget > 0.5f, juce::dontSendNotification);
                viewsB.setButtonText (juce::String (juce::CharPointer_UTF8 (stripTarget > 0.5f ? "VIEWS \xe2\x96\xbe" : "VIEWS \xe2\x96\xb4")));
                tail.setVisible (true); tail.toFront (false); viewsB.toFront (false);
            };
            stylePill (matsB, 10.5f, theme::ink); matsB.setButtonText ("MATERIALS");
            matsB.setColour (juce::TextButton::buttonOnColourId, theme::blue);
            matsB.setTooltip ("3D: draw each surface's material on it (wood planks, brick, tile, carpet...)");
            matsB.onClick = [this] { stage.setMaterials (! stage.materialsShown()); refreshEdit(); };
            shapeBox.setTooltip ("The room's floor plan: SHOEBOX, FAN, HORSESHOE (opera), VINEYARD, ARENA (oval), DOME (round), L-SHAPE, CROSS (church). The shape changes where every reflection comes from");
            link.setTooltip ("Copies on the same ROOM share one space; OFF keeps this track on its own");
            modes.onChange = [this] (int) { contextKnob(); refreshEdit(); };
            contextKnob();
            applyMode();
        }

        // edit another linked track from here (or this one: -1 / its own slot)
        int editSlot = -1;
        void editTrack (int slot)
        {
            if (slot == proc.slot()) slot = -1;
            editSlot = slot;
            stage.selectedSlot = drawer.selectedSlot = slot;
            const bool other = slot >= 0;
            for (auto* k : { &rAz, &rEl, &rDist, &rSend }) { k->setSlot (slot); k->setVisible (other); }
            for (auto* k : { &azK, &elK, &distK, &sendK }) k->setVisible (! other);
            backB.setVisible (other); keepB.setVisible (! other); freezeB.setVisible (! other); useRow.setVisible (! other);
            stage.setEditSlot (slot);
            refreshEdit();
            repaint (trackR.toNearestInt());
        }
        // PLACE or CLASSIC: CLASSIC has no stage (the room's decay and EQ, big, in its place), no placement and no ear cues
        void applyMode()
        {
            const bool classic = proc.isClassic();
            if (classic && editSlot >= 0) editTrack (-1);
            stage.setVisible (! classic); bigEq.setVisible (classic); tracksB.setVisible (! classic); testB.setVisible (! classic);
            if (classic) proc.setTest (false);
            if (classic) { drawer.setVisible (false); tracksB.setToggleState (false, juce::dontSendNotification); }
            renderRow.setVisible (! classic && proc.outChannels() == 2);
            for (auto* k : { &azK, &elK }) k->setVisible (! classic && editSlot < 0);
            keepB.setVisible (! classic && editSlot < 0);
            for (juce::Component* c : { (juce::Component*) &eqMini, (juce::Component*) &openEqB }) c->setVisible (! classic);
            tail.setVisible (! classic || stripOpen > 0.01f);             // (CLASSIC: a drawer over the reverb's shape, from its VIEWS tab)
            viewsB.setVisible (classic); if (classic) viewsB.toFront (false);
            bigEq.showLabels = ! classic;
            refreshEdit();
            // colours: the room's knobs blue, the track's and the output's in the moth's amber (HEAT and TAIL sit with the room in CLASSIC)
            for (auto* k : { &heatK, &tailK }) k->setAccent (classic ? theme::blue : theme::amber);
            freezeB.getProperties().set ("size", classic ? 10.5f : 9.5f);
            brightK.setTitle (classic ? "Bright" : "Brightness");
            // sizes: CLASSIC's rows under the EQ are all one size (52), the two big ones alike; PLACE's as they were
            for (auto* k : { &duckK, &heatK, &tailK, &monoK, &treeK, &widthK, &outK, &gateK, &closeK }) k->setKnobSize (classic ? 52 : 46);
            for (auto* k : { &distK, &sendK }) k->setKnobSize (classic ? 52 : 64);
            mixK.setKnobSize (classic ? 92 : 84);
            modes.setTextSize (classic ? 11.5f : 9.0f);
            resized(); repaint();
            if (delayView) { for (auto* c : outKnobs()) c->setVisible (false); delayPanel.setVisible (true); }
        }
        void mouseDown (const juce::MouseEvent&) override { proc.undo.beginNewTransaction(); }
        // the output panel: its knobs, or the delay
        std::vector<juce::Component*> outKnobs()
        {
            if (proc.isClassic()) return { &distK, &sendK, &duckK, &gateK, &closeK, &mixK, &widthK, &monoK, &treeK, &treeB, &outK, &scB };
            return { &duckK, &gateK, &closeK, &heatK, &tailK, &mixK, &monoK, &treeK, &treeB, &widthK, &outK, &scB };
        }
        void showDelay (bool on)
        {
            delayView = on; delayB.setToggleState (on, juce::dontSendNotification);
            if (on) for (auto* c : outKnobs()) c->setVisible (false);
            else for (juce::Component* c : { (juce::Component*) &duckK, (juce::Component*) &gateK, (juce::Component*) &closeK, (juce::Component*) &heatK,
                                             (juce::Component*) &tailK, (juce::Component*) &mixK, (juce::Component*) &monoK, (juce::Component*) &treeK, (juce::Component*) &treeB, (juce::Component*) &widthK,
                                             (juce::Component*) &outK, (juce::Component*) &scB, (juce::Component*) &distK, (juce::Component*) &sendK })
                c->setVisible (true);
            delayPanel.setVisible (on);
            if (! on) { applyMode(); if (editSlot >= 0) editTrack (editSlot); }
            repaint();
        }
        // EDIT: there in PLACE with a room to draw (not PLATE / SPRING); DONE while drawing
        void refreshEdit()
        {
            const int m = (int) proc.param ("mode");
            const bool can = ! proc.isClassic() && ! az::roomless (m) && editSlot < 0;
            if (! can && stage.isEditing()) stage.setEditing (false);
            editB.setVisible (can);
            editB.setButtonText (stage.isEditing() ? "DONE" : "EDIT"); editB.setToggleState (stage.isEditing(), juce::dontSendNotification);
            const bool place = ! proc.isClassic();
            if (! place && stage.is3d()) stage.set3d (false);
            view3dB.setVisible (place); view3dB.setToggleState (stage.is3d(), juce::dontSendNotification);
            matsB.setVisible (place && stage.is3d() && ! az::roomless (m)); matsB.setToggleState (stage.materialsShown(), juce::dontSendNotification);
        }
        juce::String slotName (int slot) const
        {
            char nm[24] = {}; az::Board::get().nameOf (slot, nm);
            const auto n = juce::String::fromUTF8 (nm);
            return n.isEmpty() || n == "TRACK" ? "TRACK " + juce::String (slot + 1) : n;
        }

        void stepPreset (int d)
        {   // within the browser's category (ALL: every preset)
            auto names = az::presetsInTag (proc, proc.browseTag());
            if (names.isEmpty()) names = az::presetsInTag (proc, "ALL");
            int i = names.indexOf (proc.presetName());
            i = ((i < 0 ? 0 : i + d) % names.size() + names.size()) % names.size();
            proc.loadPreset (names[i]); repaint();
        }
        void savePreset()
        {
            auto* w = new juce::AlertWindow ("Save the room", "A name for this preset (the room, its materials and EQs):", juce::MessageBoxIconType::NoIcon, this);
            w->addTextEditor ("name", proc.isUserPreset (proc.presetName()) ? proc.presetName() : juce::String());
            w->addButton ("SAVE", 1, juce::KeyPress (juce::KeyPress::returnKey)); w->addButton ("CANCEL", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w] (int r)
            {
                if (r == 1 && ! proc.saveUserPreset (w->getTextEditorContents ("name")))
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Not saved", "Pick another name (the factory names are taken).");
                repaint();
            }), true);
        }

        void showEq (bool open)
        {
            overlay.setVisible (open);
            if (open) { overlay.toFront (true); overlay.grabKeyboardFocus(); }
        }
        void contextKnob()
        {   // the 4th room knob: TWANG on SPRING, ERA on VINTAGE, DIFFUSION otherwise
            const int m = (int) proc.param ("mode");
            twangK.setVisible (m == az::SpringM); eraK.setVisible (m == az::Vintage); diffK.setVisible (m != az::SpringM && m != az::Vintage);
            // IR: the file in place of the surfaces; SWELL / REVERSE / IR: DECAY sets the length
            const bool ir = m == az::IRM;
            for (juce::Component* c : { (juce::Component*) &walls, (juce::Component*) &floor, (juce::Component*) &ceiling, (juce::Component*) &sidesB }) c->setVisible (! ir);
            irB.setVisible (ir);
            decayK.setTitle (az::convMode (m) ? "Length" : "Decay");
            repaint();
        }
        void chooseIr()
        {
            chooser = std::make_unique<juce::FileChooser> ("An impulse response for the room", juce::File (proc.irPath()).getParentDirectory(), "*.wav;*.aif;*.aiff;*.flac");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& fc) { const auto f = fc.getResult(); if (f.existsAsFile()) { proc.setIrPath (f.getFullPathName()); refreshIrButton(); } });
        }
        void refreshIrButton()
        {
            const auto p = proc.irPath();
            const auto t = p.isEmpty() ? juce::String ("LOAD AN IMPULSE RESPONSE...") : (proc.irMissing() ? "MISSING: " : "IR: ") + juce::File (p).getFileName();
            if (irB.getButtonText() != t) { irB.setButtonText (t); irB.setTooltip (p.isEmpty() ? juce::String ("WAV, AIFF or FLAC, mono or stereo, up to 30 s") : p + "  (click for another)"); }
        }
        void openSides()
        {   // a material for each wall (AS WALLS: the WALLS menu's)
            struct Owner : juce::Component { ~Owner() override { setLookAndFeel (nullptr); deleteAllChildren(); } };
            auto holder = std::make_unique<Owner>();
            holder->setSize (300, 148);
            holder->setLookAndFeel (&getLookAndFeel());
            const char* ids[] = { "wallL", "wallR", "wallB", "wallF" };
            const char* names[] = { "LEFT", "RIGHT", "BACK", "FRONT" };
            for (int i = 0; i < 4; ++i)
            {
                auto* cb = new ChoiceBox (proc, ids[i]);
                cb->setBounds (80, 6 + i * 34, 212, 28);
                holder->addAndMakeVisible (cb);
                auto* l = new juce::Label ({}, names[i]);
                l->setFont (theme::label (11).withExtraKerningFactor (0.16f)); l->setColour (juce::Label::textColourId, theme::dim);
                l->setBounds (6, 6 + i * 34, 70, 28);
                holder->addAndMakeVisible (l);
            }
            juce::CallOutBox::launchAsynchronously (std::move (holder), sidesB.getScreenBounds(), nullptr);
        }

        void paint (juce::Graphics& g) override
        {
            {   // the backdrop's gradient, worked out once at the screen's pixel density (a radial gradient is slow to fill, and every
                // view that redraws over it fills it again under itself)
                const float sc = juce::jmax (1.0f, (float) g.getInternalContext().getPhysicalPixelScaleFactor());
                if (! backdrop.isValid() || backdropScale != sc)
                {
                    backdropScale = sc;
                    backdrop = juce::Image (juce::Image::RGB, juce::roundToInt (W * sc), juce::roundToInt (H * sc), false);
                    juce::Graphics bg (backdrop); bg.addTransform (juce::AffineTransform::scale (sc));
                    bg.setGradientFill (juce::ColourGradient (theme::glow, W * 0.38f, H * 0.30f, theme::bg0, W * 1.05f, H * 1.1f, true));
                    bg.fillAll();
                }
                g.drawImageTransformed (backdrop, juce::AffineTransform::scale (1.0f / sc));
            }
            // top bar
            if (logo.isValid())
            {   // drawn from a 4x image, smoothed: sharp at every window size
                const float h = 40, w = h * logo.getWidth() / (float) logo.getHeight();
                g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
                g.drawImage (logo, { 18, 9, w, h }, juce::RectanglePlacement::centred);
            }
            g.setColour (theme::edge); g.drawHorizontalLine (58, 0, (float) W);
            const int room = (int) proc.param ("link");
            const auto lb = link.getBounds().toFloat();
            g.setColour (juce::Colour (0xff06080d)); g.fillRoundedRectangle (lb.withX (lb.getX() - 26).withRight (lb.getRight() + kLinkLabel), 6);
            g.setColour (theme::line2); g.drawRoundedRectangle (lb.withX (lb.getX() - 26).withRight (lb.getRight() + kLinkLabel).reduced (0.5f), 6, 1);
            const juce::Point<float> dot (lb.getX() - 13, lb.getCentreY());
            g.setColour ((room > 0 ? theme::blue : theme::dim2).withAlpha (0.35f)); g.fillEllipse (juce::Rectangle<float> (14, 14).withCentre (dot));
            g.setColour (room > 0 ? theme::blue : theme::dim2); g.fillEllipse (juce::Rectangle<float> (8, 8).withCentre (dot));
            const int n = room > 0 ? az::Board::get().others (room, proc.slot()) + 1 : 1;
            theme::caps (g, room > 0 ? juce::String (n) + (n == 1 ? " TRACK" : " TRACKS") + " LINKED" : juce::String ("THIS TRACK ONLY"),
                         lb.withX (lb.getRight() + 8).withWidth ((float) kLinkLabel - 12), juce::Justification::centredLeft, 11, theme::ink, false, 0.08f);
            if (proc.isClassic()) { paintClassic (g, room); return; }

            // stage header: how it's heard, where the edited track sits
            {
                if (proc.outChannels() != 2)
                    theme::caps (g, proc.layoutName().upToFirstOccurrenceOf (" ", false, false).toUpperCase() + juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 speakers")), { 20, 74, 200, 22 }, juce::Justification::centredLeft, 10.5f, theme::blue, false, 0.12f);
                float a = proc.param ("az"), e = proc.param ("el"), d = proc.param ("dist");
                if (editSlot >= 0) { auto& sl = az::Board::get().slots[(size_t) editSlot]; a = sl.az.load(); e = sl.el.load(); d = sl.dist.load(); }
                theme::caps (g, (editSlot >= 0 ? slotName (editSlot) + "  " : juce::String()) + juce::String::formatted ("%+.0f", a) + juce::String (juce::CharPointer_UTF8 ("\xc2\xb0  \xc2\xb7  ")) + juce::String::formatted ("%+.0f", e)
                             + juce::String (juce::CharPointer_UTF8 ("\xc2\xb0 up  \xc2\xb7  ")) + juce::String (d, 1) + " m",
                             { 424, 74, 134, 22 }, juce::Justification::centredRight, 11, editSlot >= 0 ? theme::blue : theme::amber, false, 0.08f);
                // CPU: this copy's share of one core (the room, its reflections, the delay)
                const float cpu = proc.cpuPercent();
                theme::caps (g, "CPU " + (cpu < 10 ? juce::String (cpu, 1) : juce::String (juce::roundToInt (cpu))) + " %", { 356, 74, 66, 22 }, juce::Justification::centredLeft, 9.5f,
                             cpu > 20 ? juce::Colour (0xffe07a5f) : theme::dim2, false, 0.08f);
            }

            // panels
            theme::panelBox (g, trackR); theme::panelBox (g, roomR); theme::panelBox (g, eqR); theme::panelBox (g, outR);
            if (editSlot >= 0)
            {
                theme::caps (g, "Editing", trackR.reduced (16, 14).withHeight (18), juce::Justification::centredLeft, 11, theme::blue);
                theme::caps (g, juce::String (juce::CharPointer_UTF8 ("\xc2\xb7 ")) + slotName (editSlot), trackR.reduced (16, 14).withHeight (18).withTrimmedLeft (72), juce::Justification::centredLeft, 11, theme::ink, true);
            }
            else
            {
                theme::caps (g, "This track", trackR.reduced (16, 14).withHeight (18), juce::Justification::centredLeft, 11, theme::amber);
                char nm[24] = {}; if (proc.slot() >= 0) az::Board::get().nameOf (proc.slot(), nm);
                const auto tn = juce::String::fromUTF8 (nm);
                if (tn.isNotEmpty() && tn != "TRACK") theme::caps (g, juce::String (juce::CharPointer_UTF8 ("\xc2\xb7 ")) + tn, trackR.reduced (16, 14).withHeight (18).withTrimmedLeft (98), juce::Justification::centredLeft, 11, theme::dim);
            }
            theme::caps (g, room > 0 ? "Room " + juce::String (room) : juce::String ("The room"), roomR.reduced (16, 14).withHeight (18), juce::Justification::centredLeft, 11, theme::blue);
            theme::caps (g, room > 0 ? juce::String (juce::CharPointer_UTF8 ("\xc2\xb7 shared by every linked track")) : juce::String (juce::CharPointer_UTF8 ("\xc2\xb7 this track only")),
                         roomR.reduced (16, 14).withHeight (18).withTrimmedLeft (70), juce::Justification::centredLeft, 11, theme::dim);
            for (auto* cb : { &walls, &floor, &ceiling }) if (cb->isVisible())
                theme::caps (g, cb == &walls ? "Walls" : cb == &floor ? "Floor" : "Ceiling", cb->getBounds().toFloat().translated (-62, 0).withWidth (58), juce::Justification::centredRight, 10.5f, theme::dim, false, 0.12f);
            // reverb EQ header and footer
            auto eh = eqR.reduced (16, 12).withHeight (28);
            theme::caps (g, "Reverb EQ", eh, juce::Justification::centredLeft, 11, theme::ink);
            theme::caps (g, juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x94 decay")), eh.withTrimmedLeft (90), juce::Justification::centredLeft, 11, theme::moon);
            theme::caps (g, juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x94 eq")), eh.withTrimmedLeft (170), juce::Justification::centredLeft, 11, theme::amber);
            auto ef = eqR.reduced (16, 10).removeFromBottom (14);
            const float lc = proc.param ("lowcut"), hc = proc.param ("hicut");
            auto hz = [] (float f) { return f >= 1000 ? juce::String (f / 1000.0f, f >= 10000 ? 1 : 2) + " KHZ" : juce::String (juce::roundToInt (f)) + " HZ"; };
            theme::caps (g, lc <= 20.5f ? juce::String ("LOW CUT OFF") : "LOW CUT " + hz (lc), ef, juce::Justification::centredLeft, 10.5f, theme::amber, false, 0.12f);
            theme::caps (g, eqMini.decayLabel(), ef, juce::Justification::centred, 10.5f, theme::moon, false, 0.12f);
            theme::caps (g, hc >= 19900 ? juce::String ("HIGH CUT OFF") : "HIGH CUT " + hz (hc), ef, juce::Justification::centredRight, 10.5f, theme::amber, false, 0.12f);
        }
        // CLASSIC: the room strip on top, the reverb's shape (decay + EQ) across the whole window, the knobs underneath
        static constexpr int kLinkLabel = 128;
        const juce::Rectangle<float> stripR { 20, 72, 1240, 92 }, shapeR { 20, 176, 1240, 380 }, roomKR { 20, 568, 682, 232 }, outKR { 714, 568, 546, 232 };
        void paintClassic (juce::Graphics& g, int room)
        {
            for (auto r : { stripR, shapeR, roomKR, outKR }) theme::panelBox (g, r);
            theme::caps (g, room > 0 ? "Room " + juce::String (room) : juce::String ("Room"), { 38, 86, 64, 30 }, juce::Justification::centredLeft, 11, theme::blue);
            theme::caps (g, irB.isVisible() ? "Impulse" : "Surfaces", { 38, 124, 64, 28 }, juce::Justification::centredLeft, 10, theme::dim, false, 0.12f);
            for (auto* cb : { &walls, &floor, &ceiling }) if (cb->isVisible())
                theme::caps (g, cb == &walls ? "Walls" : cb == &floor ? "Floor" : "Ceiling", cb->getBounds().toFloat().translated (-62, 0).withWidth (58), juce::Justification::centredRight, 10, theme::dim, false, 0.12f);
            {   // the room's size, as it is built
                const int m = (int) proc.param ("mode");
                double rw, rl, rh; proc.roomDims (rw, rl, rh);
                auto f = [] (double v) { return v < 10 ? juce::String (v, 1) : juce::String (juce::roundToInt (v)); };
                const auto x = juce::String (juce::CharPointer_UTF8 (" \xc3\x97 "));
                const auto t = (az::roomless (m) ? juce::String (az::modeName (m)) : f (rw) + x + f (rl) + x + f (rh) + " m") + juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 true stereo"));
                theme::caps (g, "Shape", { 838 - 54, 124, 48, 28 }, juce::Justification::centredRight, 10, theme::dim, false, 0.12f);
                juce::ignoreUnused (t);
            }
            // the shape's header
            g.setColour (theme::edge); g.drawHorizontalLine ((int) shapeR.getY() + 40, shapeR.getX() + 1, shapeR.getRight() - 1);
            const auto hr = shapeR.withHeight (40).reduced (18, 0);
            theme::caps (g, "Reverb shape", hr, juce::Justification::centredLeft, 11, theme::ink);
            theme::caps (g, juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x94 ")) + bigEq.decayLabel(), hr.withTrimmedLeft (150), juce::Justification::centredLeft, 10.5f, theme::moon, false, 0.12f);
            theme::caps (g, juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x94 eq")), hr.withTrimmedLeft (410), juce::Justification::centredLeft, 10.5f, theme::amber, false, 0.12f);
            const float lc = proc.param ("lowcut"), hc = proc.param ("hicut");
            auto hz = [] (float fq) { return fq >= 1000 ? juce::String (fq / 1000.0f, fq >= 10000 ? 1 : 2) + " KHZ" : juce::String (juce::roundToInt (fq)) + " HZ"; };
            theme::caps (g, hc >= 19900 ? juce::String ("HIGH CUT OFF") : "HIGH CUT " + hz (hc), hr, juce::Justification::centredRight, 10.5f, theme::amber, false, 0.12f);
            theme::caps (g, lc <= 20.5f ? juce::String ("LOW CUT OFF") : "LOW CUT " + hz (lc), hr.withTrimmedRight (150), juce::Justification::centredRight, 10.5f, theme::amber, false, 0.12f);
            theme::caps (g, juce::String (juce::CharPointer_UTF8 ("double-click: add a dot \xc2\xb7 right-click: its type")), hr.withTrimmedRight (300), juce::Justification::centredRight, 10, theme::dim, false, 0.1f);
            // the knob panels' headers
            theme::caps (g, room > 0 ? "Room " + juce::String (room) : juce::String ("The room"), roomKR.reduced (18, 14).withHeight (18), juce::Justification::centredLeft, 11, theme::blue);
            theme::caps (g, room > 0 ? juce::String (juce::CharPointer_UTF8 ("\xc2\xb7 shared by every linked track")) : juce::String (juce::CharPointer_UTF8 ("\xc2\xb7 this track only")),
                         roomKR.reduced (18, 14).withHeight (18).withTrimmedLeft (74), juce::Justification::centredLeft, 11, theme::dim);
            theme::caps (g, juce::String (juce::CharPointer_UTF8 (delayView ? "This track \xc2\xb7 delay" : "This track \xc2\xb7 out")), outKR.reduced (18, 14).withHeight (18), juce::Justification::centredLeft, 11, theme::amber);
            if (! delayView) theme::caps (g, "duck key", outKR.reduced (18, 14).withHeight (18), juce::Justification::centredRight, 9.5f, theme::dim, false, 0.12f);
        }
        void layoutClassic()
        {
            modes.setBounds (104, 86, 1028, 30);
            freezeB.setBounds (1146, 86, 96, 30);
            walls.setBounds (168, 124, 120, 28); floor.setBounds (358, 124, 120, 28); ceiling.setBounds (568, 124, 120, 28); sidesB.setBounds (700, 124, 64, 28);
            irB.setBounds (106, 124, 658, 28);
            useRow.setBounds (1006, 124, 236, 28);
            shapeBox.setBounds (838, 124, 140, 28);
            bigEq.setBounds (shapeR.toNearestInt().reduced (1).withTrimmedTop (40));
            placeClassicStrip();
            auto place = [] (std::initializer_list<Knob*> ks, Knob* bigK, juce::Rectangle<int> area, int bigW)
            {   // a row of knobs, the big one where it falls, all centred in the height
                const int n = (int) ks.size() - 1, small = (area.getWidth() - bigW) / n;
                int x = area.getX();
                for (auto* k : ks)
                {
                    const int w = k == bigK ? bigW : small;
                    const int h = Knob::heightFor (k->knobSize()) + (k == bigK ? 4 : 0);
                    k->setBounds (x, area.getY() + (area.getHeight() - juce::jmin (h, area.getHeight())) / 2, w, juce::jmin (h, area.getHeight()));
                    x += w;
                }
            };
            const auto ra = roomKR.toNearestInt().reduced (18, 0).withTrimmedTop (40).withTrimmedBottom (14);
            place ({ &sizeK, &preK, &decayK, &brightK, &modK, &diffK, &levelK, &heatK, &tailK }, &decayK, ra, 124);
            twangK.setBounds (diffK.getBounds()); eraK.setBounds (diffK.getBounds());
            preNoteK.setBounds (preK.getBounds());
            syncB.setBounds (preK.getBounds().getCentreX() - 20, preK.getY() - 20, 40, 16);
            const auto oa = outKR.toNearestInt().reduced (18, 0).withTrimmedTop (40).withTrimmedBottom (14);
            place ({ &distK, &sendK, &duckK, &gateK, &closeK, &mixK, &widthK, &monoK, &treeK, &outK }, &mixK, oa, 112);
            treeB.setBounds (treeK.getBounds().getCentreX() - 22, treeK.getY() - 18, 44, 16);
            scB.setBounds ((int) outKR.getRight() - 18 - 62 - 34, (int) outKR.getY() + 13, 30, 20);
            ecoB.setBounds (scB.getX() - 12 - 44, (int) outKR.getY() + 13, 44, 20);
            delayB.setBounds (ecoB.getX() - 10 - 64, (int) outKR.getY() + 13, 64, 20);
            delayPanel.setBounds (oa);
            overlay.setBounds (getLocalBounds()); help.setBounds (getLocalBounds()); browser.setBounds (getLocalBounds());
        }
        void resized() override
        {
            helpB.setBounds (W - 20 - 34, 13, 34, 32);
            bB.setBounds (helpB.getX() - 16 - 34, 13, 34, 32);
            aB.setBounds (bB.getX() - 4 - 34, 13, 34, 32);
            redoB.setBounds (aB.getX() - 12 - 34, 13, 34, 32);
            undoB.setBounds (redoB.getX() - 4 - 34, 13, 34, 32);
            link.setBounds (undoB.getX() - 16 - kLinkLabel - 104, 15, 104, 28);
            placeRow.setBounds (196, 15, 156, 28);
            prevB.setBounds (372, 13, 34, 32); presetB.setBounds (410, 13, 240, 32); nextB.setBounds (654, 13, 34, 32); saveB.setBounds (696, 13, 64, 32);
            renderRow.setBounds (20, 72, 270, 26);
            ecoB.setBounds (296, 72, 52, 26);
            if (proc.isClassic()) { layoutClassic(); return; }

            stage.setBounds (20, 104, 640, 566);
            bigEq.setBounds (stage.getBounds());
            const int x = 676, w = W - 20 - x;
            trackR = { (float) x, 74, (float) w, 142 };
            roomR = { (float) x, 230, (float) w, 250 };
            eqR = { (float) x, 494, (float) w, 176 };
            outR = { (float) x, 684, (float) w, 120 };
            tail.setBounds (20, 684, 640, 120);

            auto row = [] (std::initializer_list<juce::Component*> cs, juce::Rectangle<int> r)
            {
                const int n = (int) cs.size(); int i = 0;
                for (auto* c : cs) { c->setBounds (r.getX() + r.getWidth() * i / n, r.getY(), r.getWidth() / n, r.getHeight()); ++i; }
            };
            if (proc.isClassic())
                row ({ &distK, &sendK }, trackR.toNearestInt().reduced (16, 0).withTrimmedTop (40).withHeight (Knob::heightFor (64)).reduced (trackR.toNearestInt().getWidth() / 6, 0));
            else
                row ({ &azK, &elK, &distK, &sendK }, trackR.toNearestInt().reduced (16, 0).withTrimmedTop (40).withHeight (Knob::heightFor (64)));
            row ({ &rAz, &rEl, &rDist, &rSend }, trackR.toNearestInt().reduced (16, 0).withTrimmedTop (40).withHeight (Knob::heightFor (64)));
            backB.setBounds ((int) trackR.getRight() - 16 - 150, (int) trackR.getY() + 10, 150, 26);
            keepB.setBounds ((int) trackR.getRight() - 16 - 110, (int) trackR.getY() + 10, 110, 26);
            freezeB.setBounds ((int) outR.getRight() - 10 - 60, (int) outR.getY() + 3, 60, 16);       // (a small pill, as SC)
            delayB.setBounds (freezeB.getX() - 8 - 64, (int) outR.getY() + 3, 64, 16);
            delayPanel.setBounds (outR.toNearestInt().reduced (12, 0).withTrimmedTop (22).withTrimmedBottom (2));
            useRow.setBounds (keepB.getX() - 10 - 216, (int) trackR.getY() + 10, 216, 26);
            tracksB.setBounds (568, 72, 92, 26);
            shapeBox.setBounds (stage.getRight() - 52 - 150, stage.getY() + 10, 150, 26);
            editB.setBounds (shapeBox.getX() - 8 - 64, stage.getY() + 10, 64, 26);
            view3dB.setBounds (editB.getX() - 6 - 40, stage.getY() + 10, 40, 26);
            matsB.setBounds (view3dB.getX() - 6 - 92, stage.getY() + 10, 92, 26);
            testB.setBounds (stage.getX() + 16, stage.getY() + 32, 38, 13);   // half size, under the stage's top-left text
            micBox.setBounds (stage.getX() + 16, stage.getY() + 52, 112, 22);           // MICS: the setup, its spacing and height
            micTypeBox.setBounds (micBox.getRight() + 6, stage.getY() + 52, 138, 22);
            micSpaceV.setBounds (micTypeBox.getRight() + 6, stage.getY() + 52, 108, 22);
            micHeightV.setBounds (micSpaceV.getRight() + 6, stage.getY() + 52, 104, 22);
            {   // the positions' faders, a row below
                const int y = stage.getY() + 80, w = 112;
                mixMainV.setBounds (stage.getX() + 16, y, w, 22); mixOutV.setBounds (mixMainV.getRight() + 6, y, w, 22);
                mixAmbV.setBounds (mixOutV.getRight() + 6, y, w, 22); mixCloseV.setBounds (mixAmbV.getRight() + 6, y, w, 22);
            }
            drawer.setBounds (stage.getX() + 10, stage.getY() + 10, 270, stage.getHeight() - 20);
            modes.setBounds (roomR.toNearestInt().reduced (16, 0).withTrimmedTop (40).withHeight (30));
            {
                auto r = roomR.toNearestInt().reduced (16, 0).withTrimmedTop (78).withHeight (26);
                walls.setBounds (r.getX() + 52, r.getY(), 112, 26);
                floor.setBounds (walls.getRight() + 58, r.getY(), 104, 26);
                ceiling.setBounds (floor.getRight() + 66, r.getY(), 100, 26);
                sidesB.setBounds (r.getRight() - 60, r.getY(), 60, 26);
                irB.setBounds (r);
            }
            {   // DECAY big in the middle, the others round it
                const auto kr = roomR.toNearestInt().reduced (16, 0).withTrimmedTop (110).withHeight (Knob::heightFor (92) + 4);
                const int cw = kr.getWidth(), big = 140, small = (cw - big) / 6;
                const int sy = kr.getY() + (kr.getHeight() - Knob::heightFor (52)) / 2 + 6;
                sizeK.setBounds (kr.getX(), sy, small, Knob::heightFor (52));
                preK.setBounds (kr.getX() + small, sy, small, Knob::heightFor (52));
                decayK.setBounds (kr.getX() + 2 * small, kr.getY(), big, kr.getHeight());
                brightK.setBounds (kr.getX() + 2 * small + big, sy, small, Knob::heightFor (52));
                modK.setBounds (kr.getX() + 3 * small + big, sy, small, Knob::heightFor (52));
                diffK.setBounds (kr.getX() + 4 * small + big, sy, small, Knob::heightFor (52));
                levelK.setBounds (kr.getX() + 5 * small + big, sy, small, Knob::heightFor (52));
                preNoteK.setBounds (preK.getBounds());
                syncB.setBounds (preK.getBounds().getCentreX() - 20, sy - 20, 40, 16);
            }
            twangK.setBounds (diffK.getBounds()); eraK.setBounds (diffK.getBounds());
            openEqB.setBounds ((int) eqR.getRight() - 16 - 128, (int) eqR.getY() + 12, 128, 28);
            eqMini.setBounds (eqR.toNearestInt().reduced (16, 0).withTrimmedTop (46).withTrimmedBottom (30));
            {   // MIX big in the middle, the others either side
                const auto orr = outR.toNearestInt().reduced (10, 0);
                const int big = 120, small = (orr.getWidth() - big) / 9, sy = orr.getY() + (orr.getHeight() - Knob::heightFor (46)) / 2;
                int x = orr.getX();
                for (auto* k : { &duckK, &gateK, &closeK, &heatK, &tailK }) { k->setBounds (x, sy, small, Knob::heightFor (46)); x += small; }
                scB.setBounds (duckK.getRight() - 30, orr.getY() + 3, 28, 16);
                mixK.setBounds (x, orr.getY() + 6, big, orr.getHeight() - 10); x += big;
                for (auto* k : { &monoK, &treeK, &widthK, &outK }) { k->setBounds (x, sy, small, Knob::heightFor (46)); x += small; }
                treeB.setBounds (treeK.getBounds().getCentreX() - 20, (int) outR.getBottom() - 19, 40, 15);      // (under its value: the pills above are taken)
            }
            overlay.setBounds (getLocalBounds());
            help.setBounds (getLocalBounds());
            browser.setBounds (getLocalBounds());
        }

        // a sheet that says what is where
        struct Help : public juce::Component
        {
            void paint (juce::Graphics& g) override
            {
                g.fillAll (juce::Colour (0xd8020308));
                auto r = getLocalBounds().toFloat().reduced (170, 60);
                g.setColour (theme::panel); g.fillRoundedRectangle (r, 12); g.setColour (theme::line2); g.drawRoundedRectangle (r, 12, 1);
                r = r.reduced (34, 28);
                theme::caps (g, "AZIMOTH", r.removeFromTop (24), juce::Justification::centredLeft, 16, theme::amber, true, 0.2f);
                r.removeFromTop (10);
                const char* lines[] = {
                    "PLACE / CLASSIC|PLACE puts this track in the room (the stage). CLASSIC is a traditional reverb: the track as it is plus a true-stereo reverb, for sends, buses or any track. HEADPHONES / SPEAKERS / MICS: ear cues for 3D on headphones, plain panning for monitors (surround outputs pan over the speakers), or a stereo mic setup in the room (XY, ORTF, NOS, AB, BLUMLEIN, DECCA TREE; set SPACING and HEIGHT, drag the setup like the head). MIC TYPE: IDEAL, or estimates of classic models (large tube, large smooth, small condenser, omni sphere, ribbon, dynamic). MAIN / OUTRIG / AMBIENT / CLOSE: faders for the mic positions (all the way down: off). 3D: the room in perspective (drag: orbit, drag the moth: move, shift-drag: height); MATERIALS draws each surface's material on it.",
                    "THE STAGE|SHAPE picks the floor plan; EDIT draws your own (drag corners, double-click a wall for a corner, right-click a corner to remove it, click a wall for its material). Drag the moth to place this track around you (the strip on the right: up and down). Blue lights are the other tracks in the same room: drag one to move that track.",
                    "THIS TRACK|Where it sits (azimuth, elevation, distance) and how much of it goes into the room. ROOM / EARLY / DRY / TAIL: the full room, its first reflections only, placement only, or the tail only (no direct sound: for one AZIMOTH on a send, with the tracks on EARLY, so the room's tail runs once). ECO (top left): fewer reflections, about 40% less CPU, for every track in the room at once. Click another track on the stage, or pick it under TRACKS, to edit that track from here.",
                    "ROOM|Mode (SWELL: the room rises after each hit; REVERSE: it rises into the hit, the track arriving LENGTH later; IR: your own impulse response file), size, decay (AUTO: from the materials; LENGTH in SWELL, REVERSE and IR), pre-delay (SYNC: a note value at the song's tempo), brightness, MOD (a moving, chorus-like tail), LEVEL (the reverb's own level; presets set it, the direct sound doesn't move), and what the walls, floor and ceiling are made of (SIDES: a material per wall). SHAPE (on the stage): the floor plan. Every track on the same ROOM number shares these.",
                    "REVERB EQ|Blue: how long the room rings at each frequency. Amber: the EQ on the reverb. Click the panel or OPEN EQ VIEW to shape them; double-click to add dots.",
                    "OUTPUT|DELAY (the pill) swaps these knobs for the delay: NORMAL or PING-PONG, times in ms or notes (SYNC), LINK, FEEDBACK, the band-pass FREQ and Q, DRIVE (dub), MIX, and its own presets. DUCK dips this track's reverb while it plays (SC: while the sidechain plays). GATE cuts the reverb when the track (or the sidechain) drops below its threshold; CLOSE sets how fast. FREEZE (the small pill) holds the tail. HEAT warms the reverb. TAIL locks the decay to the song's bars. MONO < keeps the reverb's lows in mono. TREE (the pill by its knob) shapes the reverb's width like TARE's TREE: the low and upper mids opened, the top closed; the knob sets how much. WIDTH, MIX and OUTPUT as usual.",
                    "ROOM LINK|Top bar: copies of AZIMOTH on the same ROOM share one space. OFF keeps this track on its own.",
                    "A / B, UNDO|Two settings to compare; undo and redo every change. PRESETS: search, tags and favourites; a preset is the room, so MIX, OUTPUT, DUCK and where the track sits stay as they are." };
                for (auto* l : lines)
                {
                    const auto parts = juce::StringArray::fromTokens (l, "|", "");
                    auto row = r.removeFromTop (54);
                    theme::caps (g, parts[0], row.removeFromLeft (130).withHeight (18), juce::Justification::centredLeft, 11.5f, theme::moon, true);
                    g.setFont (theme::text (13)); g.setColour (theme::ink);
                    g.drawFittedText (parts[1], row.toNearestInt(), juce::Justification::topLeft, 3, 1.0f);
                }
                theme::caps (g, "click anywhere to close", r.removeFromBottom (16), juce::Justification::centredRight, 10.5f, theme::dim);
            }
            void mouseDown (const juce::MouseEvent&) override { setVisible (false); }
        };

        AzimothProcessor& proc;
        Stage stage; TailStrip tail; EqOverlay overlay; Help help;
        ChoiceBox link; PillRow modes; ChoiceBox walls, floor, ceiling, shapeBox, micBox, micTypeBox; DragValue micSpaceV, micHeightV, mixMainV, mixOutV, mixAmbV, mixCloseV;
        // CLASSIC: the strip as a drawer sliding up over the reverb's shape (the VIEWS tab opens and closes it)
        float stripOpen = 0, stripTarget = 0;
        void placeClassicStrip()
        {
            const int h = 132, bottom = 556 - 1, y = bottom - (int) std::round (h * stripOpen);
            tail.setBounds (21, y, 1238, h);
            viewsB.setBounds (1260 - 18 - 96, juce::jmin (y, bottom) - 26, 96, 22);
            if (stripOpen > 0.01f) tail.toFront (false);
            viewsB.toFront (false);                                      // (the tab: always over the reverb's shape)
            tail.setVisible (proc.isClassic() ? stripOpen > 0.01f : true);
        }
        void stepClassicStrip()
        {
            if (! proc.isClassic() || std::abs (stripOpen - stripTarget) < 0.001f) return;
            stripOpen += (stripTarget - stripOpen) * 0.35f; if (std::abs (stripOpen - stripTarget) < 0.01f) stripOpen = stripTarget;
            placeClassicStrip();
        }
        void updateMics()
        {   // the mic controls: in MICS only (stereo out, PLACE); SPACING only where it counts (AB, DECCA TREE)
            const bool on = proc.param ("render") > 1.5f && proc.outChannels() == 2 && ! proc.isClassic();
            for (juce::Component* c : { (juce::Component*) &micBox, (juce::Component*) &micTypeBox, (juce::Component*) &micSpaceV, (juce::Component*) &micHeightV,
                                       (juce::Component*) &mixMainV, (juce::Component*) &mixOutV, (juce::Component*) &mixAmbV, (juce::Component*) &mixCloseV }) if (c->isVisible() != on) c->setVisible (on);
            const int su = (int) proc.param ("micSetup"); micSpaceV.setEnabled (su == az::MicAB || su == az::MicDecca);
            if (on && drawer.isVisible()) drawer.toFront (false);
        }
        Knob azK, elK, distK, sendK, sizeK, decayK, preK, brightK, diffK, twangK, eraK, duckK, heatK, tailK, monoK, treeK, widthK, mixK, outK, modK, levelK, preNoteK, gateK, closeK;
        TrackDrawer drawer;
        PillRow placeRow, renderRow, useRow;
        EqDisplay bigEq;
        PresetBrowser browser;
        RemoteKnob rAz, rEl, rDist, rSend;
        EqDisplay eqMini;
        juce::TextButton openEqB, sidesB, aB, bB, helpB, tracksB, backB, keepB, prevB, nextB, presetB, saveB, freezeB, scB, treeB, undoB, redoB, editB, syncB, ecoB, irB, delayB, testB, view3dB, matsB, viewsB;
        DelayPanel delayPanel; bool delayView = false;
        std::unique_ptr<juce::FileChooser> chooser;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> keepAttach, freezeAttach, scAttach, syncAttach, ecoAttach, treeAttach;
        juce::Image logo;
        juce::Rectangle<float> trackR, roomR, eqR, outR;
    };

    AzimothProcessor& proc;
    theme::Look look;
    juce::TooltipWindow tips { this, 600 };
    Main main;

    void timerCallback() override
    {
        main.repaint (0, 0, W, 104);                         // linked count, position readout, CPU
        main.updateMics(); main.stepClassicStrip();
        main.repaint (main.eqR.toNearestInt().removeFromBottom (26));
        main.repaint (main.trackR.toNearestInt().removeFromTop (34));
        main.repaint (main.roomR.toNearestInt().removeFromTop (34));
        if (main.editSlot >= 0)
        {
            auto& s = az::Board::get().slots[(size_t) main.editSlot];
            if (! az::Board::fresh (s, az::nowMs()) || s.room.load() != (int) proc.param ("link") || (int) proc.param ("link") == 0) main.editTrack (-1);
        }
        {
            const auto t = proc.presetName() + juce::String (juce::CharPointer_UTF8 ("  \xe2\x96\xbe"));
            if (main.presetB.getButtonText() != t) main.presetB.setButtonText (t);
        }
        main.undoB.setEnabled (proc.undo.canUndo()); main.redoB.setEnabled (proc.undo.canRedo());
        {   const auto tag = proc.browseTag(), tip = tag == "ALL" ? juce::String ("every preset") : tag == "FAVOURITES" ? juce::String ("your favourites") : tag + " presets";
            if (main.nextB.getTooltip() != "Next of " + tip) { main.prevB.setTooltip ("Previous of " + tip); main.nextB.setTooltip ("Next of " + tip); } }
        main.scB.setEnabled (proc.hasSidechain() || proc.param ("duckKey") > 0.5f);
        {   const bool t = proc.testing(); main.testB.setToggleState (t, juce::dontSendNotification);
            if (main.testB.getButtonText() != (t ? "STOP" : "TEST IT")) main.testB.setButtonText (t ? "STOP" : "TEST IT"); }
        if (main.irB.isVisible()) main.refreshIrButton();
        {   const auto t = juce::String (proc.param ("dlyOn") > 0.5f ? juce::String (juce::CharPointer_UTF8 ("DELAY \xe2\x97\x8f")) : juce::String ("DELAY"));
            if (main.delayB.getButtonText() != t) main.delayB.setButtonText (t); }
        if (main.irB.isVisible() != ((int) proc.param ("mode") == az::IRM)) main.contextKnob();
        {   const bool sync = proc.param ("preSync") > 0.5f;
            if (main.preNoteK.isVisible() != sync || main.preK.isVisible() == sync) { main.preNoteK.setVisible (sync); main.preK.setVisible (! sync); } }
        main.aB.setToggleState (proc.abSlot() == 0, juce::dontSendNotification);
        main.bB.setToggleState (proc.abSlot() == 1, juce::dontSendNotification);
    }
};
