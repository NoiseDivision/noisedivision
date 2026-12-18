#pragma once
// LINKED TRACKS: a drawer over the stage that lists every track in this room (this one first). Click a track to edit it from
// here: the panel on the right then turns that track's knobs.
#include "Widgets.h"

class TrackDrawer : public juce::Component, private juce::Timer
{
public:
    explicit TrackDrawer (AzimothProcessor& p) : proc (p) { startTimerHz (10); }
    std::function<void (int)> onSelect;      // a track's slot
    std::function<void()> onClose;
    int selectedSlot = -1;

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xf2080a10)); g.fillRoundedRectangle (r, 10);
        g.setColour (theme::line2); g.drawRoundedRectangle (r.reduced (0.5f), 10, 1);
        r = r.reduced (14, 12);
        auto head = r.removeFromTop (20);
        const int room = (int) proc.param ("link");
        theme::caps (g, room > 0 ? "Linked tracks" : "Not linked", head, juce::Justification::centredLeft, 11.5f, theme::ink, true);
        if (room > 0) theme::caps (g, "Room " + juce::String (room), head, juce::Justification::centredRight, 11, theme::blue);
        r.removeFromTop (10);
        rows.clear();
        for (auto& t : list())
        {
            auto row = r.removeFromTop (46);
            rows.push_back ({ row, t.slot });
            const bool sel = t.slot == selectedSlot || (selectedSlot < 0 && t.me);
            if (sel) { g.setColour (juce::Colour (0xff10141e)); g.fillRoundedRectangle (row, 7); g.setColour (t.me ? theme::amber : theme::blue); g.drawRoundedRectangle (row.reduced (0.5f), 7, 1); }
            else if (row.contains (mouse)) { g.setColour (juce::Colour (0xff0c0f17)); g.fillRoundedRectangle (row, 7); }
            auto c = row.reduced (10, 6);
            const auto dotC = t.me ? theme::amber : theme::blue;
            const float lvl = juce::jlimit (0.0f, 1.0f, (t.level + 60.0f) / 45.0f);
            g.setColour (dotC.withAlpha (0.15f + 0.3f * lvl)); g.fillEllipse (juce::Rectangle<float> (18, 18).withCentre ({ c.getX() + 9, c.getCentreY() }));
            g.setColour (dotC); g.fillEllipse (juce::Rectangle<float> (8, 8).withCentre ({ c.getX() + 9, c.getCentreY() }));
            c.removeFromLeft (26);
            auto top = c.removeFromTop (c.getHeight() * 0.5f);
            theme::caps (g, t.name, top, juce::Justification::centredLeft, 12, t.me ? juce::Colour (0xffffd796) : theme::ink, true, 0.1f);
            if (t.me) theme::caps (g, "this track", top, juce::Justification::centredRight, 10, theme::amber, false, 0.1f);
            g.setFont (theme::label (11)); g.setColour (theme::dim);
            g.drawText (juce::String (juce::roundToInt (t.az)) + juce::String (juce::CharPointer_UTF8 ("\xc2\xb0  \xc2\xb7  ")) + juce::String (t.dist, 1) + " m"
                        + juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  ")) + juce::String::formatted ("%+.0f dB", t.send), c, juce::Justification::centredLeft);
            // its level
            const auto bar = juce::Rectangle<float> (c.getRight() - 50, c.getCentreY() - 2, 50, 4);
            g.setColour (theme::line); g.fillRoundedRectangle (bar, 2);
            g.setColour (dotC.withAlpha (0.8f)); g.fillRoundedRectangle (bar.withWidth (50 * lvl), 2);
            r.removeFromTop (4);
            if (r.getHeight() < 50) break;
        }
        if (room > 0 && list().size() == 1)
        {
            g.setFont (theme::text (12)); g.setColour (theme::dim);
            g.drawFittedText ("Put AZIMOTH on more tracks: copies on ROOM " + juce::String (room) + " show up here.", r.removeFromTop (40).toNearestInt(), juce::Justification::topLeft, 3);
        }
    }
    void mouseMove (const juce::MouseEvent& e) override { mouse = e.position; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { mouse = { -1, -1 }; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        for (auto& row : rows) if (row.first.contains (e.position)) { if (onSelect) onSelect (row.second); return; }
    }

private:
    struct T { int slot; bool me; juce::String name; float az, dist, send, level; };
    AzimothProcessor& proc;
    std::vector<std::pair<juce::Rectangle<float>, int>> rows;
    juce::Point<float> mouse { -1, -1 };
    std::vector<T> list() const
    {
        std::vector<T> v;
        auto& B = az::Board::get();
        auto name = [&] (int i) { char nm[24]; B.nameOf (i, nm); auto n = juce::String::fromUTF8 (nm); return n.isEmpty() || n == "TRACK" ? "TRACK " + juce::String (i + 1) : n; };
        const int me = proc.slot();
        if (me >= 0) v.push_back ({ me, true, name (me), proc.param ("az"), proc.param ("dist"), proc.param ("send"), B.slots[(size_t) me].levelDb.load() });
        const int room = (int) proc.param ("link");
        if (room < 1) return v;
        const auto now = az::nowMs();
        for (int i = 0; i < az::kSlots; ++i)
        {
            auto& s = B.slots[(size_t) i];
            if (i == me || ! az::Board::fresh (s, now) || s.room.load() != room || s.classic.load()) continue;
            v.push_back ({ i, false, name (i), s.az.load(), s.dist.load(), s.send.load(), s.levelDb.load() });
        }
        return v;
    }
    int uiTick = 0;
    void timerCallback() override { if (azui::frameDue (*this, uiTick)) repaint(); }
};
