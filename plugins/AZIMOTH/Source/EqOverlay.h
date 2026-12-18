#pragma once
// The big EQ view, opened from the REVERB EQ panel: it lies over the window (which dims behind it) until CLOSE, Esc or a click
// outside. Below the view: every dot as a chip (+ adds one), and the selected dot's type, width, reset and remove.
#include "EqDisplay.h"
#include "Widgets.h"

class EqOverlay : public juce::Component, private juce::Timer
{
public:
    int refreshes = 0;                                       // (the tests count them: a refresh must never set off another)
    using Ref = EqDisplay::Ref;
    explicit EqOverlay (AzimothProcessor& p) : proc (p), view (p)
    {
        view.showLabels = false;
        view.onSelect = [this] { refresh (true); };
        addAndMakeVisible (view);
        stylePill (close, 12, theme::ink); close.setButtonText ("CLOSE");
        close.onClick = [this] { if (onClose) onClose(); };
        addAndMakeVisible (close);
        for (auto* b : { &addDecay, &addEq }) { stylePill (*b, 15, theme::ink); b->setButtonText ("+"); addAndMakeVisible (b); }
        addDecay.setTooltip ("Add a decay dot (or double-click the blue line)"); addEq.setTooltip ("Add an EQ dot (or double-click near the amber line)");
        addDecay.onClick = [this] { if (! view.addDot (0, 1000)) flash ("All 6 decay dots are in use"); };
        addEq.onClick = [this] { if (! view.addDot (1, 1000)) flash ("All 8 EQ dots are in use"); };
        const char* tn[] = { "LOW SHELF", "BELL", "HIGH SHELF" };
        for (int i = 0; i < 3; ++i)
        {
            auto* b = typeB.add (new juce::TextButton (tn[i]));
            stylePill (*b, 11, theme::dim);
            b->onClick = [this, i] { view.setType (view.selected, i); refresh (true); };
            addAndMakeVisible (b);
        }
        for (auto* b : { &qDown, &qUp, &reset, &remove }) { stylePill (*b, 12, theme::ink); addAndMakeVisible (b); }
        qDown.setButtonText (juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92"))); qUp.setButtonText ("+");
        reset.setButtonText ("RESET"); remove.setButtonText ("REMOVE");
        qDown.setTooltip ("Wider"); qUp.setTooltip ("Narrower");
        qDown.onClick = [this] { view.scaleQ (view.selected, 1.0f / 1.2f); };
        qUp.onClick = [this] { view.scaleQ (view.selected, 1.2f); };
        reset.onClick = [this] { view.resetDot (view.selected); };
        remove.onClick = [this] { view.removeDot (view.selected); refresh (true); };
        setWantsKeyboardFocus (true);
        startTimerHz (15);
        refresh (true);
    }
    std::function<void()> onClose;
    EqDisplay& display() { return view; }

    bool keyPressed (const juce::KeyPress& k) override
    {
        if (k == juce::KeyPress::escapeKey) { if (onClose) onClose(); return true; }
        if (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) { view.removeDot (view.selected); return true; }
        return false;
    }
    void mouseDown (const juce::MouseEvent& e) override { if (! panel().contains (e.position)) if (onClose) onClose(); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xb8020308));
        const auto r = panel();
        g.setColour (juce::Colours::black.withAlpha (0.5f)); g.fillRoundedRectangle (r.translated (0, 14).expanded (10), 18);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff0a0d14), 0, r.getY(), juce::Colour (0xff05070c), 0, r.getBottom(), false));
        g.fillRoundedRectangle (r, 12);
        g.setColour (theme::line2); g.drawRoundedRectangle (r.reduced (0.5f), 12, 1);
        // header
        auto h = r.withHeight (52).reduced (18, 0);
        theme::caps (g, "Reverb EQ", h.removeFromLeft (110), juce::Justification::centredLeft, 14, theme::amber, true, 0.18f);
        const int mode = (int) proc.param ("mode"), room = (int) proc.param ("link"), walls = (int) proc.param ("walls");
        theme::caps (g, (room > 0 ? "ROOM " + juce::String (room) : juce::String ("NOT LINKED")) + juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 ")) + az::modeName (mode)
                     + (walls > 0 ? juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 ")) + az::materials()[walls - 1].name : juce::String())
                     + (proc.param ("bright") != 0 ? juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  ")) + juce::String::formatted ("BRIGHTNESS %+.0f", proc.param ("bright")) : juce::String()),
                     h.removeFromLeft (380), juce::Justification::centredLeft, 11, theme::dim);
        h.removeFromRight (130);
        auto legend = [&] (const juce::String& t, juce::Colour c, bool box, float w)
        {
            auto a = h.removeFromRight (w);
            g.setColour (c.withAlpha (box ? 0.35f : 1.0f));
            if (box) g.fillRect (a.getX(), a.getCentreY() - 4, 14.0f, 8.0f); else g.fillRect (a.getX(), a.getCentreY() - 1, 16.0f, 2.0f);
            theme::caps (g, t, a.withTrimmedLeft (22), juce::Justification::centredLeft, 11, box ? juce::Colour (0xffa7b0cc) : c, false, 0.14f);
        };
        legend ("Reverb out", theme::amber.withAlpha (0.7f), false, 120);
        legend ("Track in", juce::Colour (0xffcfd6ee), true, 100);
        legend ("Reverb EQ", theme::amber, false, 116);
        legend (view.decayLabel(), theme::moon, false, 236);
        g.setColour (theme::edge); g.drawHorizontalLine ((int) r.getY() + 52, r.getX(), r.getRight());
        // the two rows below the view
        const auto s = strip();
        g.drawHorizontalLine ((int) s.getY(), r.getX(), r.getRight());
        theme::caps (g, "Decay", { r.getX() + 18, s.getY() + 8, 60, 30 }, juce::Justification::centredLeft, 11, theme::moon, true);
        theme::caps (g, "EQ", { eqLabelX, s.getY() + 8, 30, 30 }, juce::Justification::centredLeft, 11, theme::amber, true);
        const auto sel = view.selected;
        const bool band = sel.kind == 0 || sel.kind == 1;
        theme::caps (g, sel.kind == 0 ? "Decay dot" : sel.kind == 1 ? "EQ dot" : sel.kind == 2 ? "Low cut" : sel.kind == 3 ? "High cut" : "",
                     { r.getX() + 18, s.getY() + 44, 110, 30 }, juce::Justification::centredLeft, 11, sel.kind == 0 ? theme::moon : theme::amber, true);
        if (band && view.hasQ (sel))
        {
            theme::caps (g, "Width", qDown.getBounds().toFloat().translated (-62, 0).withWidth (58), juce::Justification::centredRight, 11, theme::dim);
            g.setFont (theme::label (12)); g.setColour (theme::ink);
            g.drawText ("Q " + juce::String (view.q (sel), 2), qDown.getBounds().toFloat().withX ((float) qDown.getRight()).withWidth ((float) (qUp.getX() - qDown.getRight())), juce::Justification::centred);
        }
        if (message.isNotEmpty()) theme::caps (g, message, { r.getRight() - 420, s.getY() + 44, 200, 30 }, juce::Justification::centredRight, 11, theme::amber);
        // help line
        auto help = r.withTrimmedTop (r.getHeight() - 30);
        g.setColour (theme::black); g.fillRect (help.reduced (1, 0).withTrimmedBottom (1));
        g.setFont (theme::text (11.5f)); g.setColour (juce::Colour (0xff9aa3bf));
        g.drawText ("Drag a dot: sideways = frequency, up/down = amount. Double-click an empty spot: a new dot on the nearer line. Double-click a dot or Delete: remove it. "
                    "Right-click: its type. Wheel on a bell: its width.", help.reduced (18, 0), juce::Justification::centredLeft, true);
    }
    void resized() override
    {
        const auto r = panel().toNearestInt();
        close.setBounds (r.getRight() - 18 - 96, r.getY() + 10, 96, 32);
        view.setBounds (r.getX() + 1, r.getY() + 53, r.getWidth() - 2, 520);
        layoutChips();
        const int y2 = (int) strip().getY() + 44;
        int x = r.getX() + 18 + 120;
        for (auto* b : typeB) { b->setBounds (x, y2, 104, 30); x += 110; }
        qDown.setBounds (x + 76, y2, 30, 30); qUp.setBounds (qDown.getRight() + 64, y2, 30, 30);
        remove.setBounds (r.getRight() - 18 - 96, y2, 96, 30);
        reset.setBounds (remove.getX() - 8 - 84, y2, 84, 30);
    }
    void visibilityChanged() override { if (isVisible()) { grabKeyboardFocus(); refresh (true); } }

private:
    AzimothProcessor& proc;
    EqDisplay view;
    juce::TextButton close, addDecay, addEq, qDown, qUp, reset, remove;
    juce::OwnedArray<juce::TextButton> chips, typeB;
    std::vector<Ref> shownDots; Ref shownSel; juce::StringArray shownText; juce::String shownLabel, message; int messageAge = 0;
    float eqLabelX = 0;

    juce::Rectangle<float> panel() const { return juce::Rectangle<float> (20, 66, (float) getWidth() - 40, (float) getHeight() - 66 - 64); }
    juce::Rectangle<float> strip() const { const auto r = panel(); return { r.getX(), r.getY() + 573, r.getWidth(), 82 }; }
    void flash (const juce::String& m) { message = m; messageAge = 0; repaint(); }

    // where the row of chips ends, for these dots with these names (the same steps layoutChips takes)
    int rowEnd (const std::vector<Ref>& ds, const juce::StringArray& texts) const
    {
        int x = panel().toNearestInt().getX() + 18 + 66; bool eqStarted = false;
        for (size_t i = 0; i < ds.size(); ++i)
        {
            if (! eqStarted && ds[i].kind != 0) { x += 30 + 26 + 36; eqStarted = true; }
            x += juce::jmax (58, juce::roundToInt (theme::label (11.0f).withExtraKerningFactor (0.12f).getStringWidthFloat (texts[(int) i]) + 20)) + 5;
        }
        return x + 30;
    }
    void layoutChips()
    {
        const auto r = panel().toNearestInt();
        const int y = (int) strip().getY() + 8;
        int x = r.getX() + 18 + 66;
        bool eqStarted = false;
        for (int i = 0; i < chips.size(); ++i)
        {
            const auto d = shownDots[(size_t) i];
            if (! eqStarted && d.kind != 0)
            {   // the decay "+", then the EQ group
                addDecay.setBounds (x, y, 30, 30); x += 30 + 26;
                eqLabelX = (float) x; x += 36; eqStarted = true;
            }
            const int w = juce::jmax (58, juce::roundToInt (theme::label (11.0f).withExtraKerningFactor (0.12f).getStringWidthFloat (chips[i]->getButtonText()) + 20));
            chips[i]->setBounds (x, y, w, 30);
            x += w + 5;
        }
        addEq.setBounds (x, y, 30, 30);
    }
    bool compact = false;
    void refresh (bool force)
    {
        ++refreshes;
        const auto ds = view.dots();
        {   // too many dots for the row with full names: the chips drop their type names (the type is in the row below). Decided
            // from the full names' width alone, so it can't flip back and forth
            juce::StringArray full; for (auto& d : ds) full.add (view.chipText (d, false));
            compact = rowEnd (ds, full) > panel().toNearestInt().getRight() - 18;
        }
        juce::StringArray texts; for (auto& d : ds) texts.add (view.chipText (d, compact));
        const bool setChanged = ds != shownDots;
        if (setChanged)
        {
            chips.clear();
            for (auto& d : ds)
            {
                auto* b = chips.add (new juce::TextButton());
                stylePill (*b, 11.0f, juce::Colour (0xffcfd6ee));
                b->setColour (juce::TextButton::buttonOnColourId, d.kind == 0 ? theme::moon : theme::amber);
                b->onClick = [this, d] { view.select (d); };
                addAndMakeVisible (b);
            }
            shownDots = ds;
        }
        bool layout = setChanged;
        for (int i = 0; i < chips.size(); ++i)
        {
            if (chips[i]->getButtonText() != texts[i]) { chips[i]->setButtonText (texts[i]); layout = true; }
            chips[i]->setToggleState (ds[(size_t) i] == view.selected, juce::dontSendNotification);
        }
        if (layout) layoutChips();
        const auto sel = view.selected;
        const bool band = sel.kind == 0 || sel.kind == 1;
        for (int i = 0; i < typeB.size(); ++i)
        {
            typeB[i]->setVisible (band);
            typeB[i]->setColour (juce::TextButton::buttonOnColourId, sel.kind == 0 ? theme::moon : theme::amber);
            typeB[i]->setToggleState (band && view.type (sel) == i, juce::dontSendNotification);
        }
        qDown.setVisible (band && view.hasQ (sel)); qUp.setVisible (band && view.hasQ (sel));
        remove.setButtonText (band ? "REMOVE" : "OFF");
        if (message.isNotEmpty() && ++messageAge > 40) { message.clear(); force = true; }
        const auto label = view.decayLabel();
        if (force || layout || ! (sel == shownSel) || label != shownLabel) { shownSel = sel; shownLabel = label; repaint(); }
    }
    int uiTick = 0;
    void timerCallback() override { if (isVisible() && azui::frameDue (*this, uiTick)) refresh (false); }
};
