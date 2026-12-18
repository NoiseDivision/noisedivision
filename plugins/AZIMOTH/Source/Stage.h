#pragma once
// THE STAGE, seen from above: the room's walls to scale, the listener, this track (the moth at the light) and every other
// track linked to the same room. Drag the moth to place this track; drag another track's light to move that track (its own
// copy of AZIMOTH applies the move); click one to edit it from here. Scroll to zoom (double-click an empty spot: auto zoom).
// The strip on the right sets this track's height. 3D: the same room in perspective (drag to orbit), optionally with each
// surface's material drawn on it.
#include "Widgets.h"

class Stage : public juce::Component, private juce::Timer
{
public:
    explicit Stage (AzimothProcessor& p) : proc (p)
    {
        height.setSliderStyle (juce::Slider::LinearVertical);
        height.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        height.setColour (juce::Slider::thumbColourId, theme::amber);
        heightAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.apvts, "el", height);
        height.setDoubleClickReturnValue (true, 0.0);
        height.setTooltip ("Height of this track: up above you, down below");
        addAndMakeVisible (height);
        juce::Random rnd (11);
        for (auto& s : stars) s = { rnd.nextFloat(), rnd.nextFloat(), 0.25f + 0.6f * rnd.nextFloat() };
        startTimerHz (30);
    }
    void resized() override { height.setBounds (getWidth() - 40, 34, 28, getHeight() - 68); }

    // the strip follows the track being edited: this one (its own parameter) or another linked track (asked through the link)
    void setEditSlot (int slot)
    {
        if (slot == editSlot) return;
        editSlot = slot;
        height.onValueChange = nullptr;
        if (slot < 0)
        {
            heightAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "el", height);
            height.setColour (juce::Slider::thumbColourId, theme::amber);
            height.setTooltip ("Height of this track: up above you, down below");
        }
        else
        {
            heightAttach.reset();
            height.setRange (-90.0, 90.0, 0.1);
            height.setDoubleClickReturnValue (true, 0.0);
            height.setValue (az::Board::get().slots[(size_t) slot].el.load(), juce::dontSendNotification);
            height.onValueChange = [this] { if (editSlot >= 0) az::Board::get().slots[(size_t) editSlot].reqEl = (float) height.getValue(); };
            height.setColour (juce::Slider::thumbColourId, theme::blue);
            height.setTooltip ("Height of the track you're editing");
        }
        repaint();
    }

    // the parts that only change with the room, the zoom or the size (cached), or (3D, editing) the whole picture: returns true then
    bool paintStatic (juce::Graphics& g)
    {
        const auto box = getLocalBounds().toFloat();
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff0b0e16), box.getCentreX(), box.getHeight() * 0.54f, theme::bg1, box.getRight(), box.getBottom(), true));
        g.fillRoundedRectangle (box, 10);
        g.setColour (theme::edge); g.drawRoundedRectangle (box.reduced (0.5f), 10, 1);
        for (auto& s : stars) { g.setColour (juce::Colour (0xffcfd8f5).withAlpha (s[2] * 0.6f)); g.fillEllipse (s[0] * box.getWidth(), s[1] * box.getHeight(), 1.6f, 1.6f); }
        if (view3d && ! editing) { paint3d (g, box); return true; }

        const auto m = map();
        const int mode = (int) proc.param ("mode");
        const bool noRoom = az::roomless (mode);
        juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (box.reduced (2).toNearestInt());
        // walls
        if (! noRoom && ! editing)
        {
            juce::Path walls;
            const int shape = (int) proc.param ("shape");
            if (shape == az::ShoeBox) walls.addRoundedRectangle (m.room, 6);
            else
            {   // the floor plan, to scale (front at the top)
                const auto o = proc.currentOutline().pts;
                for (size_t i = 0; i < o.size(); ++i)
                {
                    const juce::Point<float> p (m.room.getX() + (float) (o[i].x * m.W * m.s), m.room.getBottom() - (float) (o[i].y * m.L * m.s));
                    if (i == 0) walls.startNewSubPath (p); else walls.lineTo (p);
                }
                walls.closeSubPath();
                g.setColour (juce::Colour (0x0a6aa8ff)); g.fillPath (walls);
            }
            juce::Path dashed; const float dl[] = { 6, 6 };
            juce::PathStrokeType (1.5f).createDashedStroke (dashed, walls, dl, 2);
            g.setColour (theme::line2); g.fillPath (dashed);
            auto f = [] (double v) { return v < 10 ? juce::String (v, 1) : juce::String (juce::roundToInt (v)); };
            theme::caps (g, juce::String (az::modeName (mode)) + ((int) proc.param ("shape") != az::ShoeBox ? juce::String (" ") + az::shapeName ((int) proc.param ("shape")) : juce::String()) + "  " + juce::String (juce::CharPointer_UTF8 ("\xc2\xb7")) + "  " + f (m.W) + juce::String (juce::CharPointer_UTF8 (" \xc3\x97 ")) + f (m.L) + " m",
                         (box.contains (m.room.getTopLeft()) ? m.room.reduced (10, 8) : box.reduced (16, 12)).withHeight (14), juce::Justification::centredLeft, 11.0f, theme::dim2, false, 0.18f);
        }
        else if (noRoom) theme::caps (g, juce::String (az::modeName (mode)) + "  -  no room, only placement", box.reduced (16, 12).withHeight (14), juce::Justification::centredLeft, 11.0f, theme::dim2);
        if (editing) { drawEditor (g, m); return true; }
        // distance rings
        for (double r : { 1.0, 2.0, 5.0, 10.0, 20.0, 40.0 })
        {
            const float px = (float) (r * m.s);
            if (px < 22 || px > 0.9f * juce::jmax (box.getWidth(), box.getHeight())) continue;
            g.setColour (juce::Colour (0xff1b2130)); g.drawEllipse (juce::Rectangle<float> (px * 2, px * 2).withCentre (m.lis), 1);
            g.setFont (theme::label (10)); g.setColour (juce::Colour (0xff7f8bb0));
            g.drawText (juce::String ((int) r) + " m", juce::Rectangle<float> (40, 12).withPosition (m.lis.x + px * 0.72f + 4, m.lis.y + px * 0.69f - 2), juce::Justification::centredLeft);
        }
        // the compass round the listener
        const float cr = juce::jmin (150.0f, juce::jmin (m.lis.y - 30, box.getBottom() - m.lis.y - 30, m.lis.x - 40));
        g.setColour (theme::line2);
        for (int a = 0; a < 4; ++a)
        {
            const auto dir = juce::Point<float> (std::sin (a * juce::MathConstants<float>::halfPi), -std::cos (a * juce::MathConstants<float>::halfPi));
            g.drawLine ({ m.lis + dir * (cr - 6), m.lis + dir * (cr + 6) }, 1);
        }
        theme::caps (g, juce::String (juce::CharPointer_UTF8 ("0\xc2\xb0 FRONT")), juce::Rectangle<float> (120, 14).withCentre (m.lis.translated (0, -cr - 16)), juce::Justification::centred, 11, theme::dim, false, 0.12f);
        theme::caps (g, juce::String (juce::CharPointer_UTF8 ("180\xc2\xb0")), juce::Rectangle<float> (80, 14).withCentre (m.lis.translated (0, cr + 16)), juce::Justification::centred, 11, theme::dim, false, 0.12f);
        theme::caps (g, juce::String (juce::CharPointer_UTF8 ("90\xc2\xb0 R")), juce::Rectangle<float> (60, 14).withPosition (m.lis.x + cr + 10, m.lis.y - 7), juce::Justification::centredLeft, 11, theme::dim, false, 0.12f);
        theme::caps (g, juce::String (juce::CharPointer_UTF8 ("L 90\xc2\xb0")), juce::Rectangle<float> (60, 14).withPosition (m.lis.x - cr - 70, m.lis.y - 7), juce::Justification::centredRight, 11, theme::dim, false, 0.12f);

        // legend
        const int room = (int) proc.param ("link");
        auto lg = box.reduced (14, 10).withTrimmedRight (46).removeFromBottom (14);
        theme::caps (g, juce::String (juce::CharPointer_UTF8 ("\xe2\x97\x8f  this track")), lg.removeFromLeft (110), juce::Justification::centredLeft, 10.5f, theme::amber, false, 0.12f);
        theme::caps (g, room > 0 ? juce::String (juce::CharPointer_UTF8 ("\xe2\x97\x8f  linked tracks \xc2\xb7 room ")) + juce::String (room) : juce::String ("not linked"),
                     lg.removeFromLeft (175), juce::Justification::centredLeft, 10.5f, theme::blue, false, 0.12f);
        theme::caps (g, (manualZoom ? juce::String ("zoom ") + juce::String (juce::roundToInt (viewR)) + " m" : juce::String ("auto zoom")) + juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  scroll: zoom  \xc2\xb7  head: drag / scroll")),
                     lg, juce::Justification::centredRight, 10.5f, theme::dim2, false, 0.12f);
        theme::caps (g, "UP", juce::Rectangle<float> (box.getRight() - 46, 14, 40, 14), juce::Justification::centred, 9, theme::dim, false, 0.08f);
        theme::caps (g, "DOWN", juce::Rectangle<float> (box.getRight() - 46, box.getBottom() - 30, 40, 14), juce::Justification::centred, 9, theme::dim, false, 0.08f);
        return false;
    }

    void paint (juce::Graphics& g) override
    {
        if (view3d || editing) { paintStatic (g); return; }
        // the still layer, from the cache (drawn again only when what it shows changes)
        const float scale = juce::jmax (1.0f, (float) g.getInternalContext().getPhysicalPixelScaleFactor());
        const auto m = map();
        juce::String sig; sig << getWidth() << 'x' << getHeight() << '@' << scale << '|' << m.room.toString() << '|' << m.lis.toString() << '|' << m.s << '|' << m.W << '|' << m.L
                              << '|' << (int) proc.param ("mode") << '|' << (int) proc.param ("shape") << '|' << (int) proc.param ("link") << '|' << (int) manualZoom << '|' << juce::roundToInt (viewR);
        { const auto o = proc.currentOutline(); for (auto& q : o.pts) sig << ',' << q.x << ';' << q.y; }
        if (sig != stillSig || ! still.isValid())
        {
            stillSig = sig;
            still = juce::Image (juce::Image::ARGB, juce::jmax (1, juce::roundToInt (getWidth() * scale)), juce::jmax (1, juce::roundToInt (getHeight() * scale)), true);
            juce::Graphics sg (still); sg.addTransform (juce::AffineTransform::scale (scale));
            paintStatic (sg);
        }
        g.drawImageTransformed (still, juce::AffineTransform::scale (1.0f / scale));
        // what moves: the tracks, the listener
        juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (getLocalBounds().reduced (2));
        // the tracks
        const auto tracks = gather();
        for (auto& t : tracks)
            if (! t.me) drawOther (g, m, t);
        for (auto& t : tracks)
            if (t.me) drawMe (g, m, t);
        drawListener (g, m.ear, m.yaw, micsShown() ? (int) proc.param ("micSetup") : -1, proc.param ("micSpace"), (float) m.s, micPositions());

    }
    juce::Image still; juce::String stillSig;

    // ------------------------------------------------------------------ mouse
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (editing) { editDown (e); return; }
        if (view3d) { down3d (e); return; }
        dragSlot = -1; dragMe = false; dragEar = false;
        const auto m = map();
        for (auto& t : gather())
            if (pos (m, t).getDistanceFrom (e.position) < 18) { if (t.me) { dragMe = true; break; } dragSlot = t.slot; }
        if (dragMe) for (auto* id : { "az", "dist" }) proc.apvts.getParameter (id)->beginChangeGesture();
        else if (dragSlot < 0 && onEar (m, e.position)) { dragEar = true; for (auto* id : { "lisX", "lisY" }) proc.apvts.getParameter (id)->beginChangeGesture(); }
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (editing) { editDrag (e); return; }
        if (view3d) { drag3d (e); return; }
        if (dragEar)
        {   // the listener, anywhere in the room
            const auto m = map();
            set ("lisX", juce::jlimit (3.0f, 97.0f, (float) ((e.position.x - m.room.getX()) / (m.W * m.s) * 100.0)));
            set ("lisY", juce::jlimit (3.0f, 97.0f, (float) ((m.room.getBottom() - e.position.y) / (m.L * m.s) * 100.0)));
            repaint(); return;
        }
        if (! dragMe && dragSlot < 0) return;
        const auto m = map();
        const auto d = (e.position - m.lis) / (float) m.s;                 // metres: x right, y down (= behind)
        const float az = juce::radiansToDegrees (std::atan2 (d.x, -d.y));
        if (dragMe)
        {
            const float el = proc.param ("el");
            const float dist = juce::jlimit (0.5f, 30.0f, d.getDistanceFromOrigin() / juce::jmax (0.2f, std::cos (juce::degreesToRadians (el))));
            set ("az", az); set ("dist", dist);
        }
        else
        {
            auto& s = az::Board::get().slots[(size_t) dragSlot];
            const float el = s.el.load();
            const float dist = juce::jlimit (0.5f, 30.0f, d.getDistanceFromOrigin() / juce::jmax (0.2f, std::cos (juce::degreesToRadians (el))));
            s.reqAz = az; s.reqDist = dist;
            ghost = { dragSlot, az, dist };
        }
        repaint();
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (editing) { editUp (e); return; }
        if (view3d) { up3d (e); return; }
        if (e.getDistanceFromDragStart() < 4 && onSelectTrack)
        {   // a click (no drag): edit that track
            if (dragMe) onSelectTrack (proc.slot());
            else if (dragSlot >= 0) onSelectTrack (dragSlot);
        }
        if (dragMe) for (auto* id : { "az", "dist" }) proc.apvts.getParameter (id)->endChangeGesture();
        if (dragEar) for (auto* id : { "lisX", "lisY" }) proc.apvts.getParameter (id)->endChangeGesture();
        dragMe = false; dragEar = false; dragSlot = -1; ghost.slot = -1;
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (editing) { editDouble (e); return; }
        if (view3d) { camYaw = -18; camPitch = 32; manualZoom = false; repaint(); return; }      // 3D: the camera back where it started
        const auto m = map();
        bool onTrack = false;
        for (auto& t : gather()) onTrack = onTrack || pos (m, t).getDistanceFrom (e.position) < 18;
        if (! onTrack && onEar (m, e.position))
        {   // the listener back to its usual spot, facing the front
            for (auto* id : { "lisX", "lisY", "lisTurn" }) { auto* p = proc.apvts.getParameter (id); p->beginChangeGesture(); p->setValueNotifyingHost (p->getDefaultValue()); p->endChangeGesture(); }
            repaint(); return;
        }
        if (! onTrack) { manualZoom = false; return; }
        for (auto& t : gather())
            if (t.me && pos (m, t).getDistanceFrom (e.position) < 18)
                for (auto* id : { "az", "dist" }) { auto* p = proc.apvts.getParameter (id); p->beginChangeGesture(); p->setValueNotifyingHost (p->getDefaultValue()); p->endChangeGesture(); }
    }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        if (editing)
        {   // over a wall: bend it (up: out, down: in); anywhere else: zoom
            const auto m = map(); const int wi = wallAt (m, e.position);
            if (wi >= 0)
            {
                auto o = proc.customOutline(); o.bends = o.bendsOr0();
                float b = o.bends[(size_t) wi] + w.deltaY * 0.3f;
                b = juce::jlimit (-0.5f, 0.5f, std::round (b * 200.0f) / 200.0f); if (std::abs (b) < 0.01f) b = 0;
                o.bends[(size_t) wi] = b; apply (o); bendShown = wi;
                return;
            }
        }
        if (view3d)
        {   // 3D: scroll zooms
            viewR = juce::jlimit (1.5, 60.0, viewR * std::pow (1.15, -w.deltaY * 6.0)); manualZoom = true; repaint(); return;
        }
        if (const auto m = map(); onEar (m, e.position))
        {   // over the listener: turn it (5 degrees a notch)
            auto* p = proc.apvts.getParameter ("lisTurn");
            const float t = juce::jlimit (-180.0f, 180.0f, std::round ((proc.param ("lisTurn") + (w.deltaY > 0 ? 5.0f : -5.0f) * (w.isReversed ? -1.0f : 1.0f)) / 5.0f) * 5.0f);
            p->beginChangeGesture(); set ("lisTurn", t); p->endChangeGesture(); repaint(); return;
        }
        viewR = juce::jlimit (1.5, 60.0, viewR * std::pow (1.15, -w.deltaY * 6.0));
        manualZoom = true;
        repaint();
    }
    void mouseMagnify (const juce::MouseEvent&, float k) override { viewR = juce::jlimit (1.5, 60.0, viewR / k); manualZoom = true; repaint(); }
    void mouseMove (const juce::MouseEvent& e) override
    {
        if (editing)
        {
            const auto m = map(); const int c = cornerAt (m, e.position), h = c < 0 ? handleAt (m, e.position) : -1, w = c < 0 ? wallAt (m, e.position) : -1;
            if (c != hoverCorner || w != hoverWall || h != hoverHandle) { hoverCorner = c; hoverWall = w; hoverHandle = h; bendShown = h >= 0 ? h : w; repaint(); }
            setMouseCursor (c >= 0 || h >= 0 ? juce::MouseCursor::DraggingHandCursor : w >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
            return;
        }
        const auto m = map(); bool over = false;
        for (auto& t : gather()) over = over || pos (m, t).getDistanceFrom (e.position) < 18;
        setMouseCursor (over ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
    }

    // 3D: the room in perspective (the editor's 3D button); MATERIALS: each surface's material drawn on it
    void set3d (bool on) { view3d = on; repaint(); }
    bool is3d() const { return view3d; }
    void setMaterials (bool on) { showMats = on; repaint(); }
    bool materialsShown() const { return showMats; }
private:
    struct Track { int slot; bool me; juce::String name; float az, el, dist; juce::Colour colour; };
    struct Map { juce::Rectangle<float> room; juce::Point<float> lis, ear; double s, W, L; float yaw = 0; };   // lis: the stage's centre (the tracks are placed from it); ear: the listener
    struct Ghost { int slot = -1; float az = 0, dist = 0; } ghost;
    AzimothProcessor& proc;
    juce::Slider height;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> heightAttach;
    std::array<std::array<float, 3>, 60> stars {};
    bool dragMe = false, dragEar = false; int dragSlot = -1;
    bool onEar (const Map& m, juce::Point<float> p) const { return ! proc.isClassic() && m.ear.getDistanceFrom (p) < 20; }   // (every mode: PLATE / SPRING / IR too, in their 14 m box)

    void set (const char* id, float v) { auto* p = proc.apvts.getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 (p->getNormalisableRange().snapToLegalValue (v))); }
    int uiTick = 0;
    void timerCallback() override
    {
        if (! azui::frameDue (*this, uiTick)) return;
        if (editSlot >= 0 && ! height.isMouseButtonDown())
        {
            const float v = az::Board::get().slots[(size_t) editSlot].el.load();
            if (std::abs (v - (float) height.getValue()) > 0.05f) { auto cb = std::move (height.onValueChange); height.setValue (v, juce::dontSendNotification); height.onValueChange = std::move (cb); }
        }   // how far out to show: a little beyond the farthest track (held still while dragging)
        if (! dragMe && ! dragEar && dragSlot < 0 && (! manualZoom || editing))
        {   // auto zoom: a little beyond the farthest track; a small room is shown whole
            float far = 2.0f;
            for (auto& t : gather()) far = juce::jmax (far, t.dist * std::cos (juce::degreesToRadians (t.el)));
            double W, L, H; proc.roomDims (W, L, H);
            const double extent = juce::jmax (W * 0.5, L * 0.58) + 0.6;
            double target = far * 1.35 + 1.5;
            const int md = (int) proc.param ("mode");
            const bool shaped = (int) proc.param ("shape") != az::ShoeBox && ! az::roomless (md);
            if (extent < 12 || shaped || editing) target = juce::jmax (target, extent);
            if (! proc.isClassic())
            {   // keep the listener in view when it is moved away from the stage
                const double bw = az::roomless (md) ? 14.0 : W, bl = az::roomless (md) ? 14.0 : L;
                const double ex = (proc.param ("lisX") / 100.0 - 0.5) * bw, ey = (proc.param ("lisY") / 100.0 - 0.42) * bl;
                target = juce::jmax (target, std::sqrt (ex * ex + ey * ey) * 1.15 + 1.5 + (micsShown() && (micPositions() & 4) ? 6.5 : 0.0));   // (AMBIENT: its pair 6 m behind)
            }
            if (editing) target = extent;         // (a shaped room: its whole plan, the shape is the point)
            target = juce::jlimit (3.0, 40.0, target);
            viewR += (target - viewR) * 0.12;
            if (std::abs (target - viewR) < 1e-3) viewR = target;          // (settled exactly: the stage's still layer stays cached)
        }
        repaint();
    }
    double viewR = 8.0; bool manualZoom = false; int editSlot = -1;
    bool editing = false; int hoverCorner = -1, hoverWall = -1, hoverHandle = -1, dragCorner = -1, dragBend = -1, downWall = -1, bendShown = -1; juce::String editNote;
    // plan (unit square) <-> screen
    static juce::Point<float> toScreen (const Map& m, az::P2 p) { return { m.room.getX() + (float) (p.x * m.W * m.s), m.room.getBottom() - (float) (p.y * m.L * m.s) }; }
    static az::P2 toPlan (const Map& m, juce::Point<float> q) { return { (q.x - m.room.getX()) / (m.W * m.s), (m.room.getBottom() - q.y) / (m.L * m.s) }; }
    int cornerAt (const Map& m, juce::Point<float> q) const
    {
        const auto o = proc.customOutline();
        for (int i = 0; i < (int) o.pts.size(); ++i) if (toScreen (m, o.pts[(size_t) i]).getDistanceFrom (q) < 10) return i;
        return -1;
    }
    static std::vector<az::P2> curveOf (const az::Outline& o, int i) { const int n = (int) o.pts.size(); return az::wallCurve (o.pts[(size_t) i], o.pts[(size_t) ((i + 1) % n)], o.bend (i)); }
    int wallAt (const Map& m, juce::Point<float> q) const
    {   // (along its curve)
        const auto o = proc.customOutline(); const int n = (int) o.pts.size();
        for (int i = 0; i < n; ++i)
        {
            const auto c = curveOf (o, i);
            for (size_t k = 0; k + 1 < c.size(); ++k)
            {
                const juce::Line<float> ln (toScreen (m, c[k]), toScreen (m, c[k + 1]));
                juce::Point<float> pt; if (ln.getDistanceFromPoint (q, pt) < 7) return i;
            }
        }
        return -1;
    }
    // each wall's bend handle: the middle of its curve
    juce::Point<float> handleOf (const Map& m, const az::Outline& o, int i) const { const auto c = curveOf (o, i); return c.size() > 2 ? toScreen (m, c[c.size() / 2]) : (toScreen (m, c.front()) + toScreen (m, c.back())) * 0.5f; }
    int handleAt (const Map& m, juce::Point<float> q) const
    {
        const auto o = proc.customOutline();
        for (int i = 0; i < (int) o.pts.size(); ++i) if (handleOf (m, o, i).getDistanceFrom (q) < 9) return i;
        return -1;
    }
    bool apply (az::Outline o, const juce::String& = {})
    {   // only a room that can be built is taken; otherwise the reason shows under the plan
        o.bends = o.bendsOr0();
        if (proc.setCustomOutline (o)) { editNote = {}; repaint(); return true; }
        if (auto* why = o.problem()) editNote = why; repaint(); return false;
    }
    void editDown (const juce::MouseEvent& e)
    {
        const auto m = map(); auto o = proc.customOutline();
        dragCorner = cornerAt (m, e.position);
        dragBend = dragCorner < 0 ? handleAt (m, e.position) : -1;
        downWall = dragCorner < 0 && dragBend < 0 ? wallAt (m, e.position) : -1;
        if (e.mods.isPopupMenu() && dragCorner >= 0)
        {   // remove a corner
            if (o.pts.size() <= 3) { editNote = "a room needs at least 3 corners"; repaint(); dragCorner = -1; return; }
            o.bends = o.bendsOr0();
            o.pts.erase (o.pts.begin() + dragCorner); o.mats.erase (o.mats.begin() + dragCorner); o.bends.erase (o.bends.begin() + dragCorner);
            apply (o, "removing that corner would leave the listener outside or the walls crossing");
            dragCorner = -1;
        }
    }
    void editDrag (const juce::MouseEvent& e)
    {
        if (dragBend >= 0)
        {   // the middle handle: how far it is from the wall's straight line, out (+) or in (-), as a share of its length
            const auto m = map(); auto o = proc.customOutline(); o.bends = o.bendsOr0();
            if (dragBend >= (int) o.pts.size()) return;
            const auto a = o.pts[(size_t) dragBend], b = o.pts[(size_t) ((dragBend + 1) % (int) o.pts.size())], p = toPlan (m, e.position);
            const double dx = b.x - a.x, dy = b.y - a.y, len = std::hypot (dx, dy);
            float bend = (float) (((p.x - a.x) * dy - (p.y - a.y) * dx) / (len * len));      // (along the outward normal, over the length)
            bend = juce::jlimit (-0.5f, 0.5f, std::round (bend * 100.0f) / 100.0f); if (std::abs (bend) < 0.02f) bend = 0;
            o.bends[(size_t) dragBend] = bend; apply (o); bendShown = dragBend;
            return;
        }
        if (dragCorner < 0) return;
        const auto m = map(); auto o = proc.customOutline();
        if (dragCorner >= (int) o.pts.size()) return;
        auto p = toPlan (m, e.position);
        p.x = juce::jlimit (0.0, 1.0, std::round (p.x * 100.0) / 100.0); p.y = juce::jlimit (0.0, 1.0, std::round (p.y * 100.0) / 100.0);   // (1 % steps)
        o.pts[(size_t) dragCorner] = p;
        apply (o, "walls can't cross, and the listener stays inside");
    }
    void editUp (const juce::MouseEvent& e)
    {
        if (dragCorner < 0 && downWall >= 0 && e.getDistanceFromDragStart() < 4 && ! e.mods.isPopupMenu())
        {   // a click on a wall: its material
            const int w = downWall;
            juce::PopupMenu menu; const auto o = proc.customOutline();
            const int cur = w < (int) o.mats.size() ? o.mats[(size_t) w] : -1;
            menu.addSectionHeader ("THIS WALL");
            menu.addItem (1, "AS THE ROOM (by the way it faces)", true, cur < 0);
            for (int i = 0; i < az::kMaterials; ++i) menu.addItem (2 + i, az::materials()[i].name, true, cur == i);
            menu.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (juce::Rectangle<int> (e.getScreenX(), e.getScreenY(), 1, 1)), [this, w] (int r)
            {
                if (r <= 0) return;
                auto oo = proc.customOutline(); if (w >= (int) oo.mats.size()) return;
                oo.mats[(size_t) w] = r - 2; apply (oo, {});
            });
        }
        dragCorner = -1; downWall = -1; dragBend = -1;
    }
    void editDouble (const juce::MouseEvent& e)
    {   // a double-click on a wall: a new corner there
        const auto m = map(); auto o = proc.customOutline(); o.bends = o.bendsOr0();
        if (const int h = handleAt (m, e.position); h >= 0) { o.bends[(size_t) h] = 0; apply (o); return; }
        const int w = wallAt (m, e.position);
        if (w < 0) return;
        if ((int) o.pts.size() >= az::kMaxCorners) { editNote = "16 corners at most"; repaint(); return; }
        auto p = toPlan (m, e.position);
        p.x = juce::jlimit (0.0, 1.0, p.x); p.y = juce::jlimit (0.0, 1.0, p.y);
        const float half = o.bends[(size_t) w] * 0.5f;
        o.bends[(size_t) w] = half;
        o.pts.insert (o.pts.begin() + w + 1, p); o.mats.insert (o.mats.begin() + w + 1, o.mats[(size_t) w]); o.bends.insert (o.bends.begin() + w + 1, half);
        apply (o, "too close to the next corner");
    }
    void drawEditor (juce::Graphics& g, const Map& m)
    {
        const auto o = proc.customOutline(); const int n = (int) o.pts.size();
        // the box it's drawn in (the mode's size): a faint grid of metres
        g.setColour (juce::Colour (0xff141824));
        const double step = m.W * m.s > 300 ? 1.0 : 2.0;
        for (double x = 0; x <= m.W + 1e-6; x += step) g.drawVerticalLine ((int) (m.room.getX() + x * m.s), m.room.getY(), m.room.getBottom());
        for (double y = 0; y <= m.L + 1e-6; y += step) g.drawHorizontalLine ((int) (m.room.getBottom() - y * m.s), m.room.getX(), m.room.getRight());
        g.setColour (theme::line2); g.drawRect (m.room, 1);
        // walls (along their curves): plain by side, blue where a wall has its own material, the one under the mouse brighter
        for (int i = 0; i < n; ++i)
        {
            const auto c = curveOf (o, i);
            juce::Path pth; pth.startNewSubPath (toScreen (m, c.front())); for (size_t k = 1; k < c.size(); ++k) pth.lineTo (toScreen (m, c[k]));
            const bool own = o.mats[(size_t) i] >= 0;
            g.setColour (i == hoverWall ? theme::ink : own ? theme::blue : theme::amber.withAlpha (0.8f));
            g.strokePath (pth, juce::PathStrokeType (i == hoverWall ? 3.0f : 2.0f));
            const auto mid = handleOf (m, o, i);
            if (own || i == hoverWall)
                theme::caps (g, own ? az::materials()[o.mats[(size_t) i]].name : "click: material", juce::Rectangle<float> (130, 14).withCentre (mid.translated (0, -16)),
                             juce::Justification::centred, 9.5f, own ? theme::blue : theme::ink, false, 0.1f);
            if (i == bendShown && o.bend (i) != 0)
                theme::caps (g, (o.bend (i) > 0 ? "bows out " : "bows in ") + juce::String (juce::roundToInt (std::abs (o.bend (i)) * 100)) + " %",
                             juce::Rectangle<float> (130, 14).withCentre (mid.translated (0, 16)), juce::Justification::centred, 9.5f, theme::amber, false, 0.1f);
            // the bend handle: a small diamond in the middle
            juce::Path d; const float r = i == hoverHandle || i == dragBend ? 6.0f : 4.5f;
            d.startNewSubPath (mid.x, mid.y - r); d.lineTo (mid.x + r, mid.y); d.lineTo (mid.x, mid.y + r); d.lineTo (mid.x - r, mid.y); d.closeSubPath();
            g.setColour (theme::bg0); g.fillPath (d);
            g.setColour (i == hoverHandle || i == dragBend ? theme::ink : o.bend (i) != 0 ? theme::amber : theme::dim); g.strokePath (d, juce::PathStrokeType (1.5f));
        }
        for (int i = 0; i < n; ++i)
        {
            const auto p = toScreen (m, o.pts[(size_t) i]);
            g.setColour (theme::bg0); g.fillEllipse (juce::Rectangle<float> (14, 14).withCentre (p));
            g.setColour (i == hoverCorner || i == dragCorner ? theme::ink : theme::amber); g.drawEllipse (juce::Rectangle<float> (14, 14).withCentre (p), 2.0f);
        }
        drawListener (g, m.ear, m.yaw, micsShown() ? (int) proc.param ("micSetup") : -1, proc.param ("micSpace"), (float) m.s, micPositions());
        const auto box = getLocalBounds().toFloat();
        auto lg = box.reduced (14, 10).withTrimmedRight (46).removeFromBottom (14);
        theme::caps (g, juce::String (juce::CharPointer_UTF8 ("drag a corner \xc2\xb7 double-click a wall: a corner \xc2\xb7 right-click a corner: remove \xc2\xb7 click a wall: material")),
                     lg.translated (0, -16), juce::Justification::centredLeft, 10, theme::dim, false, 0.1f);
        theme::caps (g, juce::String (juce::CharPointer_UTF8 ("scroll on a wall or drag its diamond: curve it \xc2\xb7 double-click the diamond: straight again")),
                     lg, juce::Justification::centredLeft, 10, theme::dim, false, 0.1f);
        if (editNote.isNotEmpty()) theme::caps (g, editNote, lg.translated (0, -36), juce::Justification::centredLeft, 10.5f, theme::amber, false, 0.1f);
        auto f = [] (double v) { return v < 10 ? juce::String (v, 1) : juce::String (juce::roundToInt (v)); };
        double rw, rl, rh; proc.roomDims (rw, rl, rh);
        theme::caps (g, juce::String ("drawing ") + juce::String (juce::CharPointer_UTF8 ("\xc2\xb7 ")) + juce::String (n) + " corners " + juce::String (juce::CharPointer_UTF8 ("\xc2\xb7 ")) + f (rw) + juce::String (juce::CharPointer_UTF8 (" \xc3\x97 ")) + f (rl) + " m, " + f (rh) + " m high",
                     box.reduced (16, 12).withHeight (14).withWidth (330), juce::Justification::centredLeft, 10.5f, theme::amber, false, 0.1f);
    }
public:
    // ---- the room editor: the floor plan with its corners. Starting from a factory shape copies it into CUSTOM.
    void setEditing (bool on)
    {
        if (on == editing) return;
        editing = on; hoverCorner = hoverWall = hoverHandle = dragCorner = dragBend = bendShown = -1; manualZoom = false;
        if (on && (int) proc.param ("shape") != az::Custom)
        {
            auto o = proc.shapeCorners();
            {   // keep the shape's own box (a DOME's round, high one; a HALLWAY's long, narrow one) against the mode's
                auto r = proc.roomFromParams(); r.shape = az::ShoeBox; double w0, l0, h0; az::roomDims (r, w0, l0, h0);
                r.shape = (int) proc.param ("shape"); double w1, l1, h1; az::roomDims (r, w1, l1, h1);
                o.sw = w1 / w0; o.sl = l1 / l0; o.sh = h1 / h0;
            }
            proc.setCustomOutline (o);
            auto* p = proc.apvts.getParameter ("shape"); p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 ((float) az::Custom)); p->endChangeGesture();
        }
        height.setVisible (! on);
        repaint();
    }
    bool isEditing() const { return editing; }
    std::function<void (int)> onSelectTrack;   // a click on a track: its slot (this track: its own slot)
    int selectedSlot = -1;                     // the track being edited (-1: this track)
private:

    Map map() const
    {
        Map m;
        double H; proc.roomDims (m.W, m.L, H);
        const int mode = (int) proc.param ("mode");
        if (az::roomless (mode)) { m.W = 14; m.L = 14; }
        const auto area = getLocalBounds().toFloat().withTrimmedRight (52).reduced (34, 30).withTrimmedBottom (12);
        m.s = juce::jmin (area.getWidth(), area.getHeight()) / (2.0 * viewR);
        m.lis = { area.getCentreX(), area.getY() + area.getHeight() * 0.54f };
        m.room = { m.lis.x - (float) (m.W * 0.5 * m.s), m.lis.y - (float) (0.58 * m.L * m.s), (float) (m.W * m.s), (float) (m.L * m.s) };
        m.ear = juce::Point<float> (m.room.getX() + (float) (proc.param ("lisX") / 100.0 * m.W * m.s), m.room.getBottom() - (float) (proc.param ("lisY") / 100.0 * m.L * m.s));
        m.yaw = proc.param ("lisTurn");
        return m;
    }
    static juce::Point<float> pos (const Map& m, const Track& t)
    {
        const float h = t.dist * std::cos (juce::degreesToRadians (t.el)) * (float) m.s, a = juce::degreesToRadians (t.az);
        return { m.lis.x + h * std::sin (a), m.lis.y - h * std::cos (a) };
    }
    std::vector<Track> gather() const
    {
        std::vector<Track> v;
        v.push_back ({ proc.slot(), true, "", proc.param ("az"), proc.param ("el"), proc.param ("dist"), theme::amber });
        const int room = (int) proc.param ("link");
        auto& B = az::Board::get();
        if (proc.slot() >= 0) { char nm[24]; B.nameOf (proc.slot(), nm); v[0].name = juce::String::fromUTF8 (nm); }
        if (room < 1) return v;
        const auto now = az::nowMs();
        for (int i = 0; i < az::kSlots; ++i)
        {
            if (i == proc.slot()) continue;
            auto& s = B.slots[(size_t) i];
            if (! az::Board::fresh (s, now) || s.room.load() != room || s.classic.load()) continue;
            char nm[24]; B.nameOf (i, nm);
            Track t { i, false, juce::String::fromUTF8 (nm), s.az.load(), s.el.load(), s.dist.load(), theme::blue };
            if (ghost.slot == i) { t.az = ghost.az; t.dist = ghost.dist; }
            if (t.name.isEmpty() || t.name == "TRACK") t.name = "TRACK " + juce::String (i + 1);
            v.push_back (t);
        }
        return v;
    }
    void drawOther (juce::Graphics& g, const Map& m, const Track& t) { drawOtherAt (g, pos (m, t), t); }
    void drawOtherAt (juce::Graphics& g, juce::Point<float> p, const Track& t)
    {
        const float act = juce::jlimit (0.0f, 1.0f, (az::Board::get().slots[(size_t) t.slot].levelDb.load() + 60.0f) / 45.0f);   // its light glows with its level
        g.setColour (t.colour.withAlpha (0.08f + 0.14f * act)); g.fillEllipse (juce::Rectangle<float> (36 + 14 * act, 36 + 14 * act).withCentre (p));
        g.setColour (t.colour); g.fillEllipse (juce::Rectangle<float> (12, 12).withCentre (p));
        if (t.slot == selectedSlot) { g.setColour (theme::ink); g.drawEllipse (juce::Rectangle<float> (24, 24).withCentre (p), 1.5f); }
        theme::caps (g, t.name, juce::Rectangle<float> (160, 14).withPosition (p.x + 12, p.y - 7), juce::Justification::centredLeft, 11, juce::Colour (0xffb8cff7), false, 0.1f);
    }
    void drawMe (juce::Graphics& g, const Map& m, const Track& t)
    {
        const auto p = pos (m, t);
        // the wedge from the front to this track
        const float r = p.getDistanceFrom (m.lis);
        if (r > 10)
        {
            juce::Path w; const float a = juce::degreesToRadians (t.az);
            w.startNewSubPath (m.lis); w.addCentredArc (m.lis.x, m.lis.y, r, r, 0, 0, a, false); w.closeSubPath();
            g.setColour (theme::amber.withAlpha (0.07f)); g.fillPath (w);
            juce::Path ln; ln.startNewSubPath (m.lis); ln.lineTo (p);
            juce::Path dashed; const float dl[] = { 3, 4 };
            juce::PathStrokeType (1.2f).createDashedStroke (dashed, ln, dl, 2);
            g.setColour (theme::amber.withAlpha (0.7f)); g.fillPath (dashed);
        }
        drawMeAt (g, p, t);
    }
    void drawMeAt (juce::Graphics& g, juce::Point<float> p, const Track& t)
    {   // this track's light and the moth over it
        const float lvl = juce::jlimit (0.0f, 1.0f, (az::Board::get().slots[(size_t) juce::jmax (0, t.slot)].levelDb.load() + 60.0f) / 45.0f);
        g.setColour (theme::amber.withAlpha (0.06f)); g.fillEllipse (juce::Rectangle<float> (88 + 20 * lvl, 88 + 20 * lvl).withCentre (p));
        g.setColour (theme::amber.withAlpha (0.14f)); g.fillEllipse (juce::Rectangle<float> (52, 52).withCentre (p));
        g.setColour (theme::amber); g.fillEllipse (juce::Rectangle<float> (18, 18).withCentre (p));
        juce::Path moth;   // wings over the light
        moth.startNewSubPath (0, -9); moth.cubicTo (-10, -21, -22, -18, -20, -8); moth.cubicTo (-18, -1, -8, 0, 0, -4);
        moth.cubicTo (8, 0, 18, -1, 20, -8); moth.cubicTo (22, -18, 10, -21, 0, -9); moth.closeSubPath();
        g.setColour (juce::Colour (0xfffff3d8).withAlpha (0.9f)); g.fillPath (moth, juce::AffineTransform::translation (p.x, p.y));
        const auto name = (t.name.isEmpty() || t.name == "TRACK" ? juce::String ("THIS TRACK") : t.name + juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 THIS TRACK")));
        theme::caps (g, name, juce::Rectangle<float> (220, 16).withPosition (p.x + 18, p.y - 24), juce::Justification::centredLeft, 12, juce::Colour (0xffffd796), true, 0.13f);
    }
    bool micsShown() const { return proc.param ("render") > 1.5f && proc.outChannels() == 2 && ! proc.isClassic(); }
    int micPositions() const { return (proc.param ("micMain") > -59.9f ? 1 : 0) | (proc.param ("micOut") > -59.9f ? 2 : 0) | (proc.param ("micAmb") > -59.9f ? 4 : 0); }   // bits: MAIN, OUTRIGGERS, AMBIENT
    static void drawListener (juce::Graphics& g, juce::Point<float> c, float yawDeg, int mic = -1, float space = 2, float pxPerM = 10, int positions = 1)
    {   // turned the way the listener faces
        juce::Graphics::ScopedSaveState ss (g);
        g.addTransform (juce::AffineTransform::rotation (juce::degreesToRadians (yawDeg), c.x, c.y));
        if (mic >= 0)
        {   // MICS: each mic as a small pencil condenser seen from above (the grille where it points) on top of its pickup
            // pattern, drawn faintly (cardioid, omni circle, figure-8 with its reversed back lobe dashed); to scale where it's wide
            // enough to see (a coincident pair: drawn a little apart); a DECCA TREE's arms back to the stand
            const auto rig = az::micRig (mic, space, 0, (positions & 2) != 0, (positions & 4) != 0);   // (a position switched off: dimmed)
            const juce::Colour ink (0xffe8e4da);
            juce::Point<float> at[az::kMaxMics];
            for (int i = 0; i < rig.n; ++i)
            {
                const auto& q = rig.m[(size_t) i];
                const float x = (float) q.right * pxPerM, y = -(float) q.fwd * pxPerM;
                at[i] = c + juce::Point<float> (q.right == 0 || q.pos != az::PosMain ? x : std::abs (x) < 10 ? (x < 0 ? -10.0f : 10.0f) : x, y);   // (a pair 20 px apart at least: the bodies never cross; a centre mic stays centred)
            }
            int nMain = 0; for (int i = 0; i < rig.n; ++i) if (rig.m[(size_t) i].pos == az::PosMain) ++nMain;
            g.setColour (ink.withAlpha (0.5f));
            if (nMain > 2) for (int i = 0; i < rig.n; ++i) if (rig.m[(size_t) i].pos == az::PosMain) g.drawLine ({ c, at[i] }, 1.0f);   // a DECCA TREE's arms
            for (int i = 0; i + 1 < rig.n; ++i)                                                    // OUTRIGGERS / AMBIENT: a thin bar between the pair
                if (rig.m[(size_t) i].pos != az::PosMain && rig.m[(size_t) i + 1].pos == rig.m[(size_t) i].pos)
                { g.setColour (ink.withAlpha (0.25f)); g.drawLine ({ at[i], at[i + 1] }, 1.0f); ++i; }
            for (int i = 0; i < rig.n; ++i)
            {
                const auto& q = rig.m[(size_t) i];
                if (q.pos == az::PosMain && (positions & 1) == 0) continue;          // MAIN switched off: not drawn
                drawMicIcon (g, at[i], (float) q.aim, q.a);
            }
            return;
        }
        g.setColour (juce::Colour (0xff090c13)); g.fillEllipse (juce::Rectangle<float> (32, 32).withCentre (c));
        g.setColour (theme::ink); g.drawEllipse (juce::Rectangle<float> (32, 32).withCentre (c), 1.5f);
        juce::Path nose; nose.startNewSubPath (c.x - 7, c.y - 12); nose.lineTo (c.x, c.y - 22); nose.lineTo (c.x + 7, c.y - 12);
        g.strokePath (nose, juce::PathStrokeType (1.5f));
        g.fillEllipse (juce::Rectangle<float> (6, 12).withCentre (c.translated (-17, 0)));
        g.fillEllipse (juce::Rectangle<float> (6, 12).withCentre (c.translated (17, 0)));
    }

    // ================================================================== 3D
    bool view3d = false, showMats = false;
    float camYaw = -18.0f, camPitch = 32.0f, yaw0 = 0, pitch0 = 0, el0 = 0; int grab3d = 0;   // grab3d: 1 orbit, 2 move this track, 3 its height
    struct Cam { double tx, ty, tz, sc, D, cy, sy, cp, sp; float cx, cyS; };
    Cam cam3d (juce::Rectangle<float> box) const
    {
        double W, L, H; roomBox (W, L, H);
        Cam c; c.tx = W * 0.5; c.ty = L * 0.42 + 1.0; c.tz = std::min (1.5, H * 0.5) + 0.3;
        c.sc = juce::jmin (box.getWidth(), box.getHeight()) / (2.0 * viewR) * 0.95; c.D = 2.6 * viewR;
        const double a = juce::degreesToRadians ((double) camYaw), p = juce::degreesToRadians ((double) camPitch);
        c.cy = std::cos (a); c.sy = std::sin (a); c.cp = std::cos (p); c.sp = std::sin (p);
        c.cx = box.getCentreX() - 20; c.cyS = box.getY() + box.getHeight() * 0.56f;
        return c;
    }
    // world (x right, y toward the front, z up; metres) to the screen; depth: how far into the screen (bigger: further)
    static juce::Point<float> proj (const Cam& c, double x, double y, double z, double* depth = nullptr)
    {
        const double X = x - c.tx, Y = y - c.ty, Z = z - c.tz;
        const double x1 = X * c.cy - Y * c.sy, y1 = X * c.sy + Y * c.cy;
        const double y2 = y1 * c.cp - Z * c.sp, z2 = y1 * c.sp + Z * c.cp;
        const double f = c.D / std::max (0.15 * c.D, c.D + y2);
        if (depth != nullptr) *depth = y2;
        return { (float) (c.cx + x1 * c.sc * f), (float) (c.cyS - z2 * c.sc * f) };
    }
    static double persp (const Cam& c, double x, double y, double z) { double d; proj (c, x, y, z, &d); return c.D / std::max (0.15 * c.D, c.D + d); }
    // the screen point back onto the level z (for dragging a track across the room at its height)
    static juce::Point<double> unproj (const Cam& c, juce::Point<float> s, double z)
    {
        const double u = (s.x - c.cx) / c.sc, v = (c.cyS - s.y) / c.sc, Z = z - c.tz;
        const double den = v * c.cp - c.D * c.sp;
        const double y1 = std::abs (den) < 1e-9 ? 0.0 : (c.D * Z * c.cp - v * c.D + v * Z * c.sp) / den;
        const double y2 = y1 * c.cp - Z * c.sp, f = c.D / std::max (0.15 * c.D, c.D + y2), x1 = u / f;
        return { x1 * c.cy + y1 * c.sy + c.tx, -x1 * c.sy + y1 * c.cy + c.ty };
    }
    void roomBox (double& W, double& L, double& H) const
    {   // the room's box; no room (PLATE, SPRING, IR): the 14 m one the 2D stage draws, 4 m high
        proc.roomDims (W, L, H);
        if (az::roomless ((int) proc.param ("mode"))) { W = 14; L = 14; H = 4; }
    }
    struct Seg { double x0, y0, x1, y1; int side, mat; };
    std::vector<Seg> plan3d (double W, double L, int sm[6]) const
    {   // the walls in plan (metres), each with its material
        az::surfaceMaterials (proc.roomFromParams(), sm);
        std::vector<Seg> v;
        if ((int) proc.param ("shape") == az::ShoeBox || az::roomless ((int) proc.param ("mode")))
        {
            v.push_back ({ 0, 0, 0, L, 0, sm[0] }); v.push_back ({ 0, L, W, L, 3, sm[3] }); v.push_back ({ W, L, W, 0, 1, sm[1] }); v.push_back ({ W, 0, 0, 0, 2, sm[2] });
        }
        else for (auto& w : az::planWalls (proc.currentOutline(), W, L)) v.push_back ({ w.a.x, w.a.y, w.b.x, w.b.y, w.side, w.mat >= 0 && w.mat < az::kMaterials ? w.mat : sm[w.side] });
        return v;
    }
    static juce::Colour matTint (int m) { return materialColour (m); }
    // a surface's pattern, in its own (u along it, v across it) metres, drawn through to(u, v) -> screen; clipped by the caller
    template <typename To> void pattern (juce::Graphics& g, int m, double uLen, double vLen, double unit, To to, juce::Random& rnd)
    {
        const auto col = matTint (m); juce::Path p;
        auto seg = [&] (double u0, double v0, double u1, double v1) { p.startNewSubPath (to (u0, v0)); p.lineTo (to (u1, v1)); };
        const double s = unit;                                        // the pattern's step, metres (bigger rooms: coarser)
        float alpha = 0.28f, width = 0.7f;
        switch (m)
        {
            case az::Wood:   for (double u = 0; u <= uLen; u += s * 0.6) { seg (u, 0, u, vLen); for (double v = std::fmod (u * 1.7, s * 3.0); v < vLen; v += s * 3.0) seg (u, v, std::min (uLen, u + s * 0.6), v); } alpha = 0.22f; break;
            case az::Brick:  for (double v = 0, r = 0; v <= vLen; v += s * 0.5, ++r) { seg (0, v, uLen, v); for (double u = std::fmod (r, 2.0) * s * 0.5; u < uLen; u += s) seg (u, v, u, std::min (vLen, v + s * 0.5)); } break;
            case az::Stone:  for (double v = 0, r = 0; v <= vLen; v += s * 0.8, ++r) { seg (0, v, uLen, v); for (double u = rnd.nextDouble() * s; u < uLen; u += s * (0.8 + rnd.nextDouble() * 0.9)) seg (u, v, u, std::min (vLen, v + s * 0.8)); } break;
            case az::Tile:   for (double u = 0; u <= uLen; u += s * 0.6) seg (u, 0, u, vLen); for (double v = 0; v <= vLen; v += s * 0.6) seg (0, v, uLen, v); alpha = 0.3f; break;
            case az::Glass:  for (double u = -vLen; u <= uLen; u += s * 1.2) seg (u, 0, u + vLen, vLen); alpha = 0.3f; width = 1.0f; break;
            case az::Drywall: for (double u = s * 2.4; u < uLen; u += s * 2.4) seg (u, 0, u, vLen); alpha = 0.18f; break;
            case az::Curtains: for (double u = 0; u <= uLen; u += s * 0.35) seg (u, 0, u, vLen); alpha = 0.22f; break;
            case az::Panels: for (double u = s * 0.1; u + s * 1.3 <= uLen; u += s * 1.5) for (double v = s * 0.1; v + s * 1.3 <= vLen; v += s * 1.5)
                             { seg (u, v, u + s * 1.3, v); seg (u + s * 1.3, v, u + s * 1.3, v + s * 1.3); seg (u + s * 1.3, v + s * 1.3, u, v + s * 1.3); seg (u, v + s * 1.3, u, v); } alpha = 0.32f; break;
            case az::Carpet: case az::Concrete: case az::Plaster: default:
            {   // dots: a grid (CARPET) or a scatter (CONCRETE, PLASTER)
                const bool grid = m == az::Carpet; const double st = s * (grid ? 0.35 : 0.5);
                const int n = juce::jmin (900, (int) (uLen * vLen / (st * st)));
                for (int k = 0; k < n; ++k)
                {
                    const double u = grid ? std::fmod (k * st, uLen) : rnd.nextDouble() * uLen, v = grid ? std::floor (k * st / uLen) * st : rnd.nextDouble() * vLen;
                    const auto q = to (u, v); p.addEllipse (q.x - 0.6f, q.y - 0.6f, 1.2f, 1.2f);
                }
                g.setColour (col.withAlpha (m == az::Concrete ? 0.35f : 0.3f)); g.fillPath (p); return;
            }
        }
        g.setColour (col.withAlpha (alpha)); g.strokePath (p, juce::PathStrokeType (width));
    }
    // one mic as on the 2D stage (the pencil over its faint pattern), at a screen point, pointing at a screen angle
    static void drawMicIcon (juce::Graphics& g, juce::Point<float> at, float aimDeg, double a, float scale = 1.0f)
    {
        const juce::Colour ink (0xffe8e4da);
        const auto tr = juce::AffineTransform::scale (scale).rotated (juce::degreesToRadians (aimDeg)).translated (at);
        const float R = 16.0f;
        juce::Path front, back; bool fOpen = false, bOpen = false;
        for (int k = 0; k <= 72; ++k)
        {
            const float t = juce::MathConstants<float>::twoPi * (float) k / 72.0f, v = (float) (a + (1.0 - a) * std::cos (t));
            const juce::Point<float> pt (std::sin (t) * std::abs (v) * R, -std::cos (t) * std::abs (v) * R);
            if (v >= 0) { if (! fOpen) { front.startNewSubPath (pt); fOpen = true; } else front.lineTo (pt); }
            else        { if (! bOpen) { back.startNewSubPath (pt);  bOpen = true; } else back.lineTo (pt); }
        }
        if (a > 0.99) front.closeSubPath();
        front.applyTransform (tr); back.applyTransform (tr);
        g.setColour (ink.withAlpha (0.10f)); g.fillPath (front);
        g.setColour (ink.withAlpha (0.45f)); g.strokePath (front, juce::PathStrokeType (0.8f));
        if (! back.isEmpty())
        {
            juce::Path dashed; const float dl[] = { 2.0f, 2.0f };
            juce::PathStrokeType (0.8f).createDashedStroke (dashed, back, dl, 2);
            g.setColour (ink.withAlpha (0.35f)); g.fillPath (dashed);
        }
        juce::Path body; body.addRoundedRectangle (-2.1f, -0.8f, 4.2f, 9.6f, 1.3f); body.applyTransform (tr);
        juce::Path grille; grille.addRoundedRectangle (-2.6f, -6.0f, 5.2f, 5.6f, 2.1f); grille.applyTransform (tr);
        g.setColour (juce::Colour (0xff1a1f2b)); g.fillPath (body);
        g.setColour (ink); g.strokePath (body, juce::PathStrokeType (0.8f)); g.fillPath (grille);
        g.setColour (juce::Colour (0xff1a1f2b));
        for (float y : { -4.4f, -2.8f }) g.drawLine ({ juce::Point<float> (-1.6f, y).transformedBy (tr), juce::Point<float> (1.6f, y).transformedBy (tr) }, 0.6f);
    }
    // the screen angle of a direction on the floor, seen from the camera (0: up the screen)
    static float screenAngle (const Cam& c, double x, double y, double z, double dx, double dy)
    {
        const auto a = proj (c, x, y, z), b = proj (c, x + dx * 0.5, y + dy * 0.5, z);
        return juce::radiansToDegrees (std::atan2 (b.x - a.x, -(b.y - a.y)));
    }
    juce::Point<double> trackWorld (const Track& t, double& z) const
    {
        double W, L, H; roomBox (W, L, H);
        const double ox = W * 0.5, oy = L * 0.42, oz = std::min (1.5, H * 0.5);
        const double a = juce::degreesToRadians ((double) t.az), e = juce::degreesToRadians ((double) t.el);
        z = juce::jlimit (0.1, H - 0.1, oz + t.dist * std::sin (e));
        return { ox + t.dist * std::cos (e) * std::sin (a), oy + t.dist * std::cos (e) * std::cos (a) };
    }
    void paint3d (juce::Graphics& g, juce::Rectangle<float> box)
    {
        juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (box.reduced (2).toNearestInt());
        const auto c = cam3d (box);
        double W, L, H; roomBox (W, L, H);
        const int mode = (int) proc.param ("mode"); const bool noRoom = az::roomless (mode);
        int sm[6]; const auto plan = plan3d (W, L, sm);
        const juce::Colour ink (0xffe8e4da);
        // the camera's direction on the floor: a wall whose inside faces the same way is between the camera and the room (cut away)
        const double fx = c.sy, fy = c.cy;
        auto facesAway = [&] (const Seg& w) { const double nx = -(w.y1 - w.y0), ny = (w.x1 - w.x0), n = std::sqrt (nx * nx + ny * ny) + 1e-9; return (nx * fx + ny * fy) / n > 0.05; };
        // which way the plan's walls run (so "inside" is to the left)
        double area = 0; for (auto& w : plan) area += w.x0 * w.y1 - w.x1 * w.y0;
        const bool ccw = area > 0;
        auto near = [&] (const Seg& w) { const bool f = facesAway (w); return ccw ? f : ! f; };
        juce::Path floor;
        for (size_t i = 0; i < plan.size(); ++i) { const auto p = proj (c, plan[i].x0, plan[i].y0, 0); if (i == 0) floor.startNewSubPath (p); else floor.lineTo (p); }
        floor.closeSubPath();
        const double unit = juce::jmax (0.4, juce::jmax (W, L) / 28.0);
        juce::Random rnd (7);
        if (showMats && ! noRoom)
        {   // the floor's material, then each far wall's
            { juce::Graphics::ScopedSaveState s2 (g); g.reduceClipRegion (floor); g.setColour (matTint (sm[4]).withAlpha (0.07f)); g.fillPath (floor);
              pattern (g, sm[4], W, L, unit, [&] (double u, double v) { return proj (c, u, v, 0); }, rnd); }
            for (auto& w : plan)
            {
                if (near (w)) continue;
                const double len = std::hypot (w.x1 - w.x0, w.y1 - w.y0); if (len < 0.05) continue;
                const double ux = (w.x1 - w.x0) / len, uy = (w.y1 - w.y0) / len;
                juce::Path q; q.startNewSubPath (proj (c, w.x0, w.y0, 0)); q.lineTo (proj (c, w.x1, w.y1, 0)); q.lineTo (proj (c, w.x1, w.y1, H)); q.lineTo (proj (c, w.x0, w.y0, H)); q.closeSubPath();
                juce::Graphics::ScopedSaveState s2 (g); g.reduceClipRegion (q);
                g.setColour (matTint (w.mat).withAlpha (0.05f)); g.fillPath (q);
                pattern (g, w.mat, len, H, unit, [&] (double u, double v) { return proj (c, w.x0 + ux * u, w.y0 + uy * u, v); }, rnd);
            }
        }
        else if (! noRoom)
        {   // a plain grid on the floor
            juce::Graphics::ScopedSaveState s2 (g); g.reduceClipRegion (floor);
            const double st = juce::jmax (1.0, std::round (juce::jmax (W, L) / 13.0));
            juce::Path gr;
            for (double x = 0; x <= W + 1e-6; x += st) { gr.startNewSubPath (proj (c, x, 0, 0)); gr.lineTo (proj (c, x, L, 0)); }
            for (double y = 0; y <= L + 1e-6; y += st) { gr.startNewSubPath (proj (c, 0, y, 0)); gr.lineTo (proj (c, W, y, 0)); }
            g.setColour (ink.withAlpha (0.08f)); g.strokePath (gr, juce::PathStrokeType (0.6f));
        }
        if (! noRoom)
        {   // the room as lines: the whole floor outline; uprights and ceiling edges of the walls away from the camera
            g.setColour (ink.withAlpha (0.5f)); g.strokePath (floor, juce::PathStrokeType (0.9f));
            juce::Path top;
            for (size_t i = 0; i < plan.size(); ++i)
            {
                const auto& w = plan[i]; const auto& prev = plan[(i + plan.size() - 1) % plan.size()];
                if (! near (w)) { top.startNewSubPath (proj (c, w.x0, w.y0, H)); top.lineTo (proj (c, w.x1, w.y1, H)); }
                if (! near (w) || ! near (prev)) { top.startNewSubPath (proj (c, w.x0, w.y0, 0)); top.lineTo (proj (c, w.x0, w.y0, H)); }
            }
            g.strokePath (top, juce::PathStrokeType (0.9f));
            if (showMats)
                for (auto& w : plan)
                {   // the material's name, faintly, on each far wall (and the floor)
                    if (near (w)) continue;
                    const double len = std::hypot (w.x1 - w.x0, w.y1 - w.y0); if (len < W * 0.2) continue;
                    const auto p = proj (c, 0.5 * (w.x0 + w.x1), 0.5 * (w.y0 + w.y1), H * 0.8);
                    theme::caps (g, az::materials()[w.mat].name, juce::Rectangle<float> (100, 12).withCentre (p), juce::Justification::centred, 9.5f, ink.withAlpha (0.4f), false, 0.15f);
                }
            if (showMats) theme::caps (g, az::materials()[sm[4]].name, juce::Rectangle<float> (100, 12).withCentre (proj (c, W * 0.22, L * 0.15, 0)), juce::Justification::centred, 9.5f, ink.withAlpha (0.4f), false, 0.15f);
        }
        // the stage's centre: a faint ring on the floor, 2 m
        {
            const double ox = W * 0.5, oy = L * 0.42; juce::Path ring;
            for (int k = 0; k <= 48; ++k) { const double t = k / 48.0 * juce::MathConstants<double>::twoPi; const auto p = proj (c, ox + 2 * std::cos (t), oy + 2 * std::sin (t), 0); if (k == 0) ring.startNewSubPath (p); else ring.lineTo (p); }
            g.setColour (ink.withAlpha (0.18f)); g.strokePath (ring, juce::PathStrokeType (0.8f));
        }
        // the listener (head, or the mics at their heights), the tracks: drawn far to near
        struct Item { double depth; std::function<void()> draw; };
        std::vector<Item> items;
        auto stem = [&] (double x, double y, double z, juce::Colour col, float alpha, bool dashed)
        {
            juce::Path s; s.startNewSubPath (proj (c, x, y, 0)); s.lineTo (proj (c, x, y, z));
            if (dashed) { juce::Path d; const float dl[] = { 2, 2 }; juce::PathStrokeType (0.8f).createDashedStroke (d, s, dl, 2); g.setColour (col.withAlpha (alpha)); g.fillPath (d); }
            else { g.setColour (col.withAlpha (alpha)); g.strokePath (s, juce::PathStrokeType (1.0f)); }
        };
        const auto R = proc.roomFromParams();
        const double lx = W * juce::jlimit (0.03, 0.97, R.lisX), ly = L * juce::jlimit (0.03, 0.97, R.lisY), yaw = R.lisTurn;
        const double yr = juce::degreesToRadians (yaw), fwx = std::sin (yr), fwy = std::cos (yr), rx = std::cos (yr), ry = -std::sin (yr);
        juce::Point<float> earScreen;
        if (micsShown())
        {
            const int pos = micPositions();
            const auto rig = az::micRig ((int) proc.param ("micSetup"), proc.param ("micSpace"), 0, (pos & 2) != 0, (pos & 4) != 0);
            const double mh = juce::jlimit (0.4, H - 0.3, (double) proc.param ("micHeight"));
            double px[az::kMaxMics], py[az::kMaxMics], pz[az::kMaxMics];
            for (int i = 0; i < rig.n; ++i)
            {
                const auto& q = rig.m[(size_t) i];
                px[i] = lx + rx * q.right + fwx * q.fwd; py[i] = ly + ry * q.right + fwy * q.fwd; pz[i] = juce::jlimit (0.4, H - 0.3, mh + q.up);
            }
            earScreen = proj (c, lx, ly, mh);
            int nMain = 0; for (int i = 0; i < rig.n; ++i) if (rig.m[(size_t) i].pos == az::PosMain) ++nMain;
            for (int i = 0; i < rig.n; ++i)
            {
                const auto& q = rig.m[(size_t) i];
                if (q.pos == az::PosMain && (pos & 1) == 0) continue;
                double d; proj (c, px[i], py[i], pz[i], &d);
                const double ax = std::sin (yr + juce::degreesToRadians (q.aim)), ay = std::cos (yr + juce::degreesToRadians (q.aim));
                items.push_back ({ d, [&, i, ax, ay, nMain]
                {
                    const auto& qq = rig.m[(size_t) i];
                    stem (px[i], py[i], pz[i], ink, 0.25f, true);
                    if (qq.pos == az::PosMain && nMain > 2) { g.setColour (ink.withAlpha (0.5f)); g.drawLine ({ proj (c, lx, ly, mh), proj (c, px[i], py[i], pz[i]) }, 1.0f); }
                    drawMic3d (g, c, px[i], py[i], pz[i], ax, ay, qq.a);
                } });
            }
            // draw now, inside this scope (the rig's arrays live here)
            std::sort (items.begin(), items.end(), [] (const Item& a, const Item& b) { return a.depth > b.depth; });
            for (auto& it : items) it.draw();
            items.clear();
        }
        else
        {
            const double ez = std::min (1.5, H * 0.5);
            earScreen = proj (c, lx, ly, ez);
            stem (lx, ly, ez, ink, 0.25f, true);
            drawHead3d (g, c, lx, ly, ez, fwx, fwy, rx, ry);
        }
        const auto tracks = gather();
        std::vector<std::pair<double, size_t>> order;
        for (size_t i = 0; i < tracks.size(); ++i) { double z; const auto w = trackWorld (tracks[i], z); double d; proj (c, w.x, w.y, z, &d); order.push_back ({ d, i }); }
        std::sort (order.begin(), order.end(), [] (auto& a, auto& b) { return a.first > b.first; });
        for (auto& [d, i] : order)
        {
            const auto& t = tracks[i]; double z; const auto w = trackWorld (t, z);
            const auto col = t.me ? theme::amber : t.colour;
            stem (w.x, w.y, z, col, 0.55f, false);
            const auto f = proj (c, w.x, w.y, 0);
            g.setColour (col.withAlpha (0.3f)); g.fillEllipse (juce::Rectangle<float> (9, 4).withCentre (f));
            const auto p = proj (c, w.x, w.y, z);
            if (t.me)
            {   // this track: the dashed line from the listener, the light and the moth, as on the 2D stage
                juce::Path ln; ln.startNewSubPath (earScreen); ln.lineTo (p);
                juce::Path dashed; const float dl[] = { 3, 4 }; juce::PathStrokeType (1.2f).createDashedStroke (dashed, ln, dl, 2);
                g.setColour (theme::amber.withAlpha (0.6f)); g.fillPath (dashed);
                drawMeAt (g, p, t);
            }
            else drawOtherAt (g, p, t);
        }
        theme::caps (g, juce::String (az::modeName (mode)) + (noRoom ? juce::String ("  -  no room, only placement") : juce::String ("  -  3D")), box.reduced (16, 12).withHeight (14), juce::Justification::centredLeft, 11.0f, theme::dim2, false, 0.18f);
        auto lg = box.reduced (14, 10).withTrimmedRight (46).removeFromBottom (14);
        theme::caps (g, juce::String (juce::CharPointer_UTF8 ("drag: orbit  \xc2\xb7  drag the moth: move  \xc2\xb7  shift-drag: height  \xc2\xb7  scroll: zoom")), lg, juce::Justification::centredRight, 10.5f, theme::dim2, false, 0.12f);
    }
    void down3d (const juce::MouseEvent& e)
    {
        const auto c = cam3d (getLocalBounds().toFloat());
        grab3d = 1; yaw0 = camYaw; pitch0 = camPitch;
        for (auto& t : gather())
            if (t.me)
            {
                double z; const auto w = trackWorld (t, z);
                if (proj (c, w.x, w.y, z).getDistanceFrom (e.position) < 20)
                {
                    grab3d = e.mods.isShiftDown() ? 3 : 2; el0 = proc.param ("el");
                    for (auto* id : { "az", "dist", "el" }) proc.apvts.getParameter (id)->beginChangeGesture();
                }
            }
    }
    void drag3d (const juce::MouseEvent& e)
    {
        const auto dd = e.getOffsetFromDragStart();
        if (grab3d == 1) { camYaw = yaw0 + dd.x * 0.4f; camPitch = juce::jlimit (8.0f, 85.0f, pitch0 + dd.y * 0.3f); repaint(); return; }
        if (grab3d == 3) { set ("el", juce::jlimit (-90.0f, 90.0f, el0 - dd.y * 0.5f)); repaint(); return; }
        if (grab3d == 2)
        {   // across the room at its height
            double W, L, H; roomBox (W, L, H);
            const double ox = W * 0.5, oy = L * 0.42, oz = std::min (1.5, H * 0.5);
            const float el = proc.param ("el"); const double e2 = juce::degreesToRadians ((double) el);
            const double z = juce::jlimit (0.1, H - 0.1, oz + proc.param ("dist") * std::sin (e2));
            const auto w = unproj (cam3d (getLocalBounds().toFloat()), e.position, z);
            const double dx = w.x - ox, dy = w.y - oy, hd = std::sqrt (dx * dx + dy * dy);
            set ("az", (float) juce::radiansToDegrees (std::atan2 (dx, dy)));
            set ("dist", juce::jlimit (0.5f, 30.0f, (float) (hd / juce::jmax (0.2, std::cos (e2)))));
            repaint();
        }
    }
    void up3d (const juce::MouseEvent&)
    {
        if (grab3d >= 2) for (auto* id : { "az", "dist", "el" }) proc.apvts.getParameter (id)->endChangeGesture();
        grab3d = 0;
    }

    // the listener's head in 3D: a shaded ball (lit from above left), the ears on its sides and the nose where it faces, each
    // placed on the sphere in 3D, so they turn with the camera and with the listener; what's behind the ball is drawn first
    static void drawHead3d (juce::Graphics& g, const Cam& c, double x, double y, double z, double fwx, double fwy, double rx, double ry)
    {
        const double rW = 0.11;                                              // the head's radius, metres
        double dC; const auto ctr = proj (c, x, y, z, &dC);
        const float r = juce::jmax (9.0f, (float) (rW * c.sc * persp (c, x, y, z)));
        const juce::Colour ink (0xffe8e4da), dark (0xff23283a);
        struct Bit { double d; juce::Point<float> p; float w, h, ang; bool nose; };
        std::vector<Bit> bits;
        for (int sd : { -1, 1 })
        {   // the ears: on the sides, a little behind the middle
            const double ex = x + sd * rx * rW * 1.02 - fwx * rW * 0.1, ey = y + sd * ry * rW * 1.02 - fwy * rW * 0.1;
            double d; const auto p = proj (c, ex, ey, z, &d);
            bits.push_back ({ d, p, r * 0.32f, r * 0.62f, screenAngle (c, ex, ey, z, fwx, fwy), false });
        }
        {   // the nose: where the head faces
            const double nx = x + fwx * rW * 1.05, ny = y + fwy * rW * 1.05;
            double d; const auto p = proj (c, nx, ny, z - rW * 0.1, &d);
            bits.push_back ({ d, p, r * 0.28f, r * 0.28f, 0, true });
        }
        auto drawBit = [&] (const Bit& b)
        {
            if (b.nose) { g.setColour (ink.withAlpha (0.95f)); g.fillEllipse (juce::Rectangle<float> (b.w, b.h).withCentre (b.p)); return; }
            juce::Path e; e.addEllipse (-b.w * 0.5f, -b.h * 0.5f, b.w, b.h);
            e.applyTransform (juce::AffineTransform::rotation (juce::degreesToRadians (b.ang)).translated (b.p));
            g.setColour (juce::Colour (0xffbfbab0)); g.fillPath (e);
            g.setColour (dark); g.strokePath (e, juce::PathStrokeType (0.8f));
        };
        for (auto& b : bits) if (b.d > dC) drawBit (b);                    // behind the ball
        juce::ColourGradient grad (ink, ctr.x - r * 0.35f, ctr.y - r * 0.4f, dark, ctr.x + r * 0.6f, ctr.y + r * 0.8f, true);
        grad.addColour (0.55, juce::Colour (0xff9a9fae));
        g.setGradientFill (grad); g.fillEllipse (juce::Rectangle<float> (r * 2, r * 2).withCentre (ctr));
        g.setColour (ink.withAlpha (0.35f)); g.drawEllipse (juce::Rectangle<float> (r * 2, r * 2).withCentre (ctr), 0.8f);
        for (auto& b : bits) if (b.d <= dC) drawBit (b);                   // in front of it
    }

    // a mic in 3D: its pickup pattern lying level at the mic's height (so its shape turns in perspective with the room; a
    // figure-8's reversed back lobe dashed), then the pencil itself pointing along its aim: the body behind, the grille in front
    static void drawMic3d (juce::Graphics& g, const Cam& c, double x, double y, double z, double ax, double ay, double a)
    {
        const juce::Colour ink (0xffe8e4da), dark (0xff1a1f2b);
        const double rxA = ay, ryA = -ax;                                    // the mic's right, level
        const double R = 0.7;                                                // the pattern's size, metres
        juce::Path front, back; bool fOpen = false, bOpen = false;
        for (int k = 0; k <= 72; ++k)
        {
            const double t = juce::MathConstants<double>::twoPi * k / 72.0, v = a + (1.0 - a) * std::cos (t), rr = std::abs (v) * R;
            const auto p = proj (c, x + (ax * std::cos (t) + rxA * std::sin (t)) * rr, y + (ay * std::cos (t) + ryA * std::sin (t)) * rr, z);
            if (v >= 0) { if (! fOpen) { front.startNewSubPath (p); fOpen = true; } else front.lineTo (p); }
            else        { if (! bOpen) { back.startNewSubPath (p);  bOpen = true; } else back.lineTo (p); }
        }
        if (a > 0.99) front.closeSubPath();
        g.setColour (ink.withAlpha (0.09f)); g.fillPath (front);
        g.setColour (ink.withAlpha (0.4f)); g.strokePath (front, juce::PathStrokeType (0.8f));
        if (! back.isEmpty()) { juce::Path d; const float dl[] = { 2, 2 }; juce::PathStrokeType (0.8f).createDashedStroke (d, back, dl, 2); g.setColour (ink.withAlpha (0.3f)); g.fillPath (d); }
        // the pencil: from 16 cm behind the capsule to 8 cm in front, at least 22 px long on screen so the direction always reads
        auto tail = proj (c, x - ax * 0.16, y - ay * 0.16, z), mid = proj (c, x + ax * 0.02, y + ay * 0.02, z), tip = proj (c, x + ax * 0.08, y + ay * 0.08, z);
        const float len = tail.getDistanceFrom (tip);
        if (len < 22.0f)
        {
            const auto ctr = (tail + tip) * 0.5f; const float k = 22.0f / juce::jmax (0.5f, len);
            tail = ctr + (tail - ctr) * k; mid = ctr + (mid - ctr) * k; tip = ctr + (tip - ctr) * k;
        }
        const float w = juce::jlimit (3.5f, 7.0f, (float) (0.045 * c.sc * persp (c, x, y, z)));
        g.setColour (ink); g.drawLine ({ tail, mid }, w + 1.6f);
        g.setColour (dark); g.drawLine ({ tail, mid }, w);
        g.setColour (ink); g.drawLine ({ mid, tip }, w + 1.8f);                // the grille: light, a touch wider
        g.fillEllipse (juce::Rectangle<float> (w + 1.8f, w + 1.8f).withCentre (tip));
        g.setColour (dark); g.fillEllipse (juce::Rectangle<float> (1.6f, 1.6f).withCentre (mid + (tip - mid) * 0.5f));
    }
};
