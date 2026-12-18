#pragma once
// THE DELAY's view (the output panel's DELAY tab): ON, NORMAL / PING-PONG, its presets, MS / SYNC and LINK on top; the left and
// right times (ms, or notes when synced), FEEDBACK, the band-pass (FREQ, Q), DRIVE, DUCK (and its RELEASE) and MIX below.
#include "PluginProcessor.h"
#include "Theme.h"
#include "Widgets.h"

class DelayPanel : public juce::Component, private juce::Timer
{
public:
    explicit DelayPanel (AzimothProcessor& p)
        : proc (p), modeRow (p, "dlyMode", theme::amber, 10.5f),
          tL (p, "dlyTimeL", "Time L", theme::amber, 46, false), tR (p, "dlyTimeR", "Time R", theme::amber, 46, false),
          nL (p, "dlyNoteL", "Time L", theme::amber, 46, false), nR (p, "dlyNoteR", "Time R", theme::amber, 46, false),
          fbK (p, "dlyFb", "Feedback", theme::amber, 46, false), freqK (p, "dlyFreq", "Freq", theme::amber, 46, false),
          qK (p, "dlyQ", "Q", theme::amber, 46, false), driveK (p, "dlyDrive", "Drive", theme::amber, 46, false),
          mixK (p, "dlyMix", "Mix", theme::amber, 46, false),
          duckK (p, "dlyDuck", "Duck", theme::amber, 46, false), relK (p, "dlyDuckRel", "Release", theme::amber, 46, false)
    {
        for (juce::Component* c : { (juce::Component*) &onB, (juce::Component*) &modeRow, (juce::Component*) &prevB, (juce::Component*) &presetB,
                                    (juce::Component*) &nextB, (juce::Component*) &syncB, (juce::Component*) &linkB, (juce::Component*) &tL, (juce::Component*) &tR,
                                    (juce::Component*) &nL, (juce::Component*) &nR, (juce::Component*) &fbK, (juce::Component*) &freqK, (juce::Component*) &qK,
                                    (juce::Component*) &driveK, (juce::Component*) &duckK, (juce::Component*) &relK, (juce::Component*) &mixK })
            addAndMakeVisible (c);
        stylePill (onB, 10.5f, theme::dim); onB.setButtonText ("ON"); onB.setClickingTogglesState (true);
        onAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "dlyOn", onB);
        stylePill (syncB, 10, theme::dim); syncB.setButtonText ("SYNC"); syncB.setClickingTogglesState (true);
        syncB.setTooltip ("SYNC: the times are notes at the song's tempo; off: milliseconds");
        syncAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "dlySync", syncB);
        stylePill (linkB, 10, theme::dim); linkB.setButtonText ("LINK"); linkB.setClickingTogglesState (true);
        linkB.setTooltip ("LINK: the right repeats with the left's time");
        linkAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "dlyLink", linkB);
        for (auto* b : { &prevB, &nextB, &presetB }) stylePill (*b, 10.5f, theme::ink);
        prevB.setButtonText ("<"); nextB.setButtonText (">");
        prevB.onClick = [this] { step (-1); }; nextB.onClick = [this] { step (1); };
        presetB.onClick = [this] { menu(); };
        presetB.setTooltip ("The delay's presets: NORMAL, PING-PONG and DUB (they set only the delay)");
        startTimerHz (10); timerCallback();
    }
    void resized() override
    {
        auto r = getLocalBounds();
        const bool roomy = r.getHeight() > 140;
        auto top = r.removeFromTop (roomy ? 26 : 18);
        onB.setBounds (top.removeFromLeft (40)); top.removeFromLeft (6);
        modeRow.setBounds (top.removeFromLeft (156)); top.removeFromLeft (10);
        linkB.setBounds (top.removeFromRight (46)); top.removeFromRight (4);
        syncB.setBounds (top.removeFromRight (48)); top.removeFromRight (10);
        prevB.setBounds (top.removeFromLeft (24)); nextB.setBounds (top.removeFromRight (24));
        presetB.setBounds (top.reduced (3, 0));
        r.removeFromTop (roomy ? 14 : 2);
        const int ks = roomy ? 52 : juce::jmin (44, r.getHeight() - 35), h = Knob::heightFor (ks);
        const juce::Rectangle<int> row = r.withHeight (h).withY (r.getY() + juce::jmax (0, (r.getHeight() - h) / 2));
        Knob* ks7[] = { &tL, &tR, &fbK, &freqK, &qK, &driveK, &duckK, &relK, &mixK };
        const int w = row.getWidth() / 9;
        for (int i = 0; i < 9; ++i) { ks7[i]->setKnobSize (ks); ks7[i]->setBounds (row.getX() + i * w, row.getY(), w, h); }
        nL.setKnobSize (ks); nR.setKnobSize (ks); nL.setBounds (tL.getBounds()); nR.setBounds (tR.getBounds());
    }

private:
    void timerCallback() override
    {
        const bool sync = proc.param ("dlySync") > 0.5f, link = proc.param ("dlyLink") > 0.5f;
        tL.setVisible (! sync); nL.setVisible (sync); tR.setVisible (! sync); nR.setVisible (sync);
        tR.setEnabled (! link); nR.setEnabled (! link); tR.setAlpha (link ? 0.35f : 1.0f); nR.setAlpha (link ? 0.35f : 1.0f);
        auto n = proc.delayPresetName(); if (n.isEmpty()) n = "PRESETS";
        const auto t = n + juce::String (juce::CharPointer_UTF8 ("  \xe2\x96\xbe"));
        if (presetB.getButtonText() != t) presetB.setButtonText (t);
        const bool ducking = proc.param ("dlyDuck") > 0.5f; relK.setAlpha (ducking ? 1.0f : 0.35f);
    }
    void step (int d)
    {
        const auto& P = az::delayPresets(); const int nP = (int) P.size(); int i = -1;
        for (int k = 0; k < nP; ++k) if (az::delayPresetName (P[(size_t) k]) == proc.delayPresetName()) i = k;
        i = ((i < 0 ? (d > 0 ? -1 : 0) : i) + d + nP) % nP;
        proc.loadDelayPreset (az::delayPresetName (P[(size_t) i]));
    }
    void menu()
    {   // grouped as their names start: Normal, Ping-Pong, Dub
        juce::PopupMenu m; juce::String group; const auto& P = az::delayPresets();
        for (int k = 0; k < (int) P.size(); ++k)
        {
            const auto nm = az::delayPresetName (P[(size_t) k]), g = nm.upToFirstOccurrenceOf (juce::String (juce::CharPointer_UTF8 (" \xc2\xb7")), false, false);
            if (g != group) { m.addSectionHeader (g.toUpperCase()); group = g; }
            m.addItem (k + 1, nm, true, nm == proc.delayPresetName());
        }
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetB),
                         [this] (int r) { if (r > 0) proc.loadDelayPreset (az::delayPresetName (az::delayPresets()[(size_t) (r - 1)])); });
    }
    AzimothProcessor& proc;
    juce::TextButton onB, syncB, linkB, prevB, nextB, presetB;
    PillRow modeRow;
    Knob tL, tR, nL, nR, fbK, freqK, qK, driveK, mixK, duckK, relK;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> onAttach, syncAttach, linkAttach;
};
