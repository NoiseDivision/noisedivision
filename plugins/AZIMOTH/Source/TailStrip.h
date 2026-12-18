#pragma once
// THE STRIP under the stage, six views of what the room is doing. Hover: arrows on its sides step through them; right-click:
// a drawer with all six.
//   TAIL      the last 4 seconds: the dry sound (white), the reverb under it (blue), where DUCK pulled it down (amber)
//   ECHOGRAM  this track's direct sound and each reflection as they arrive, coloured by the surface they bounced off, the tail
//             building up after them; PRE-DELAY and the 50 / 80 ms clarity marks (from the room model: no audio, no CPU)
//   DECAY     how long the lows, mids and highs ring (each falls 60 dB in its RT60)
//   LOAD      every linked track feeding the room, over time: who fills it
//   MASKING   where the reverb is as loud as the dry sound or louder, band by band over time (red: it covers the dry sound)
//   STEREO    the reverb's width: a goniometer and the left / right correlation (below 0: trouble in mono)
//   DELAY     the delay's echoes as its settings make them: left up, right down, fading with FEEDBACK, on the song's beat
//             grid, with how far DUCK holds them down now (off: says so)
#include "Widgets.h"

class TailStrip : public juce::Component, private juce::Timer
{
public:
    enum View { Tail, Echogram, Decay, Load, Masking, Stereo, DelayV, kViews };
    static const char* viewName (int v) { static const char* n[] = { "Tail over the dry sound", "Echogram", "Decay by band", "Room load", "Masking", "Stereo", "Delay echoes" }; return n[juce::jlimit (0, kViews - 1, v)]; }
    static const char* viewShort (int v) { static const char* n[] = { "TAIL", "ECHOGRAM", "DECAY", "LOAD", "MASKING", "STEREO", "DELAY" }; return n[juce::jlimit (0, kViews - 1, v)]; }
    static const char* viewHint (int v)
    {
        static const char* n[] = { "Dry, reverb, ducking", "Each reflection, in time", "Lows, mids, highs: how long",
                                   "Who fills the room", "Reverb over the dry", "Width, mono safety", "Echoes and ducking" };
        return n[juce::jlimit (0, kViews - 1, v)];
    }

    explicit TailStrip (AzimothProcessor& p) : proc (p), fft (11), window (2048, juce::dsp::WindowingFunction<float>::hann)
    {
        view = juce::jlimit (0, kViews - 1, (int) proc.apvts.state.getProperty ("stripView", 0));
        startTimerHz (30);
    }
    int currentView() const { return view; }
    void setView (int v) { view = (v + kViews) % kViews; proc.apvts.state.setProperty ("stripView", view, nullptr); repaint(); }
    void openDrawerForTest (bool on) { drawer = on; repaint(); }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        theme::panelBox (g, r);
        r = r.reduced (14, 10);
        auto head = r.removeFromTop (16);
        theme::caps (g, viewName (view), head, juce::Justification::centredLeft, 11, theme::ink);
        r.removeFromTop (6);
        switch (view)
        {
            case Echogram: paintEcho (g, r, head); break;
            case Decay:    paintDecay (g, r, head); break;
            case Load:     paintLoad (g, r, head); break;
            case Masking:  paintMask (g, r, head); break;
            case Stereo:   paintStereo (g, r, head); break;
            case DelayV:   paintDelay (g, r, head); break;
            default:       paintTail (g, r, head); break;
        }
        // the view's dots, bottom right
        for (int i = 0; i < kViews; ++i)
        {
            g.setColour (i == view ? theme::ink : theme::dim2.withAlpha (0.6f));
            g.fillEllipse (juce::Rectangle<float> (4, 4).withCentre ({ (float) getWidth() - 14 - (kViews - 1 - i) * 8.0f, (float) getHeight() - 6 }));
        }
        if (hover && ! drawer)
            for (int s : { -1, 1 })
            {   // the arrows, on the sides
                const auto b = arrowBox (s); const bool on = b.contains (mouse);
                g.setColour (juce::Colour (0xff0b0e15).withAlpha (on ? 0.95f : 0.8f)); g.fillEllipse (b);
                g.setColour (on ? theme::ink : theme::dim); g.drawEllipse (b.reduced (0.5f), 1.0f);
                juce::Path a; const auto c = b.getCentre();
                a.startNewSubPath (c.x - s * 2.5f, c.y - 5); a.lineTo (c.x + s * 2.5f, c.y); a.lineTo (c.x - s * 2.5f, c.y + 5);
                g.strokePath (a, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
        if (drawer) paintDrawer (g);
    }

    void mouseEnter (const juce::MouseEvent& e) override { hover = true; mouse = e.position; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hover = false; repaint(); }
    void mouseMove (const juce::MouseEvent& e) override { mouse = e.position; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) { drawer = ! drawer; repaint(); return; }       // right-click: the drawer
        if (drawer)
        {
            for (int i = 0; i < kViews; ++i) if (drawerCard (i).contains (e.position)) setView (i);
            drawer = false; repaint(); return;
        }
        for (int s : { -1, 1 }) if (arrowBox (s).contains (e.position)) { setView (view + s); return; }
    }
    bool keyPressed (const juce::KeyPress& k) override { if (drawer && k == juce::KeyPress::escapeKey) { drawer = false; repaint(); return true; } return false; }

private:
    AzimothProcessor& proc;
    int view = Tail; bool hover = false, drawer = false; juce::Point<float> mouse;
    juce::Rectangle<float> arrowBox (int side) const
    {
        const float d = 24, y = getHeight() * 0.5f + 4;
        return juce::Rectangle<float> (d, d).withCentre ({ side < 0 ? 18.0f : getWidth() - 18.0f, y });
    }
    juce::Rectangle<float> drawerCard (int i) const
    {
        const auto area = getLocalBounds().toFloat().reduced (12, 10);
        const float w = (area.getWidth() - 3 * 8) / 4, h = (area.getHeight() - 8) / 2;
        return { area.getX() + (i % 4) * (w + 8), area.getY() + (i / 4) * (h + 8), w, h };
    }
    void paintDrawer (juce::Graphics& g)
    {
        g.setColour (juce::Colour (0xf20b0e15)); g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (1), 10);
        for (int i = 0; i < kViews; ++i)
        {
            const auto c = drawerCard (i); const bool on = i == view, over = c.contains (mouse);
            g.setColour (on ? theme::amber.withAlpha (0.14f) : juce::Colour (0xff141924).withAlpha (over ? 1.0f : 0.85f)); g.fillRoundedRectangle (c, 7);
            g.setColour (on ? theme::amber : over ? theme::ink.withAlpha (0.5f) : theme::line2); g.drawRoundedRectangle (c.reduced (0.5f), 7, 1);
            auto t = c.reduced (10, 6);
            theme::caps (g, viewShort (i), t.removeFromTop (t.getHeight() * 0.5f), juce::Justification::bottomLeft, 10.5f, on ? theme::amber : theme::ink, true, 0.12f);
            theme::caps (g, viewHint (i), t, juce::Justification::topLeft, 9, theme::dim, false, 0.06f);
        }
    }

    // ---------------------------------------------------------------- TAIL (as it was)
    void paintTail (juce::Graphics& g, juce::Rectangle<float> r, juce::Rectangle<float> head)
    {
        auto lg = head.removeFromRight (230);
        theme::caps (g, juce::String (juce::CharPointer_UTF8 ("\xe2\x97\x8f dry")), lg.removeFromLeft (64), juce::Justification::centredRight, 11, theme::ink);
        theme::caps (g, juce::String (juce::CharPointer_UTF8 ("\xe2\x97\x8f reverb")), lg.removeFromLeft (84), juce::Justification::centredRight, 11, theme::blue);
        theme::caps (g, juce::String (juce::CharPointer_UTF8 ("\xe2\x97\x8f ducked")), lg, juce::Justification::centredRight, 11, theme::amber);
        const auto& h = proc.history;
        const int N = History::N, w0 = h.w.load (std::memory_order_acquire);
        auto amp = [] (float v) { return juce::jlimit (0.0f, 1.0f, (20.0f * std::log10 (v + 1e-6f) + 54.0f) / 54.0f); };   // -54..0 dBFS
        const float cy = r.getCentreY(), hh = r.getHeight() * 0.5f, dx = r.getWidth() / (N - 1);
        juce::Path wet;
        wet.startNewSubPath (r.getX(), cy);
        for (int i = 0; i < N; ++i) wet.lineTo (r.getX() + i * dx, cy - hh * amp (h.wet[(size_t) ((w0 + i) % N)]));
        for (int i = N - 1; i >= 0; --i) wet.lineTo (r.getX() + i * dx, cy + hh * amp (h.wet[(size_t) ((w0 + i) % N)]));
        wet.closeSubPath();
        g.setColour (theme::blue.withAlpha (0.25f)); g.fillPath (wet);
        for (int i = 0; i < N; ++i)
        {   // ducked: amber under the parts where the reverb was pulled down
            const float gr = h.gr[(size_t) ((w0 + i) % N)];
            if (gr < -0.5f)
            {
                const float k = juce::jlimit (0.0f, 1.0f, -gr / 18.0f);
                g.setColour (theme::amber.withAlpha (0.12f + 0.35f * k));
                g.fillRect (r.getX() + i * dx, cy - hh * k * 0.6f, dx + 0.5f, hh * k * 1.2f);
            }
        }
        juce::Path dry;
        dry.startNewSubPath (r.getX(), cy);
        for (int i = 0; i < N; ++i) dry.lineTo (r.getX() + i * dx, cy - hh * amp (h.dry[(size_t) ((w0 + i) % N)]));
        for (int i = N - 1; i >= 0; --i) dry.lineTo (r.getX() + i * dx, cy + hh * amp (h.dry[(size_t) ((w0 + i) % N)]));
        dry.closeSubPath();
        g.setColour (theme::ink.withAlpha (0.10f)); g.fillPath (dry);
        g.setColour (theme::ink.withAlpha (0.85f)); g.strokePath (dry, juce::PathStrokeType (1.1f, juce::PathStrokeType::curved));
        g.setColour (theme::line); g.drawHorizontalLine ((int) cy, r.getX(), r.getRight());
    }

    // ---------------------------------------------------------------- ECHOGRAM
    void paintEcho (juce::Graphics& g, juce::Rectangle<float> r, juce::Rectangle<float> head)
    {
        const auto& e = proc.echogram();
        const int n = juce::jmin (az::EchoSnap::N, e.n.load (std::memory_order_acquire));
        const float d0 = e.dirMs.load(), gd = juce::jmax (1e-6f, e.dirG.load());
        float tMax = 80;
        for (int i = 0; i < n; ++i) tMax = juce::jmax (tMax, e.ms[(size_t) i].load());
        tMax = juce::jlimit (80.0f, 600.0f, (tMax - d0) * 1.15f + d0);
        const float rt = juce::jmax (0.05f, proc.roomDecay());
        auto X = [&] (float ms) { return r.getX() + 4 + (ms / tMax) * (r.getWidth() - 8); };
        auto Y = [&] (float db) { return r.getBottom() - juce::jlimit (0.0f, 1.0f, (db + 48.0f) / 48.0f) * r.getHeight(); };   // -48..0 dB against the direct sound
        g.setColour (theme::line); g.drawHorizontalLine ((int) r.getBottom(), r.getX(), r.getRight());
        // the clarity marks: 50 and 80 ms after the direct sound
        for (float c : { 50.0f, 80.0f })
            if (d0 + c < tMax)
            {
                const float x = X (d0 + c);
                g.setColour (theme::line2); g.drawVerticalLine ((int) x, r.getY(), r.getBottom());
                theme::caps (g, juce::String ((int) c) + " ms", juce::Rectangle<float> (50, 12).withPosition (x + 3, r.getY()), juce::Justification::centredLeft, 9, theme::dim2, false, 0.06f);
            }
        const float pre = proc.param ("predelay");
        if (pre > 0.5f && d0 + pre < tMax)
        {
            juce::Path pl; pl.startNewSubPath (X (d0 + pre), r.getY() + 14); pl.lineTo (X (d0 + pre), r.getBottom());
            juce::Path dsh; const float dl[] = { 3, 3 }; juce::PathStrokeType (1.0f).createDashedStroke (dsh, pl, dl, 2);
            g.setColour (theme::blue.withAlpha (0.6f)); g.fillPath (dsh);
            theme::caps (g, "pre-delay", juce::Rectangle<float> (70, 12).withPosition (X (d0 + pre) + 3, r.getY() + 14), juce::Justification::centredLeft, 9, theme::blue, false, 0.06f);
        }
        // the tail: from the first reflections on, falling 60 dB over the decay
        float t0 = tMax; float eMax = 0;
        for (int i = 0; i < n; ++i) { t0 = juce::jmin (t0, e.ms[(size_t) i].load()); eMax = juce::jmax (eMax, e.g[(size_t) i].load()); }
        if (n > 0)
        {
            const float startDb = 20.0f * std::log10 (eMax / gd + 1e-9f) - 12.0f;
            juce::Path tail; tail.startNewSubPath (X (t0), r.getBottom());
            for (int k = 0; k <= 60; ++k)
            {
                const float t = t0 + (tMax - t0) * k / 60.0f, build = juce::jmin (1.0f, (t - t0) / 40.0f);
                tail.lineTo (X (t), Y (startDb - 60.0f * (t - t0) / (rt * 1000.0f) + 20.0f * std::log10 (juce::jmax (0.05f, build))));
            }
            tail.lineTo (X (tMax), r.getBottom()); tail.closeSubPath();
            g.setColour (theme::blue.withAlpha (0.12f)); g.fillPath (tail);
        }
        // the reflections, then the direct sound on top
        int best = -1; float bestG = 0;
        for (int i = 0; i < n; ++i)
        {
            const float ms = e.ms[(size_t) i].load(), gg = e.g[(size_t) i].load();
            const int side = e.side[(size_t) i].load(), mat = e.mat[(size_t) i].load(), ord = e.order[(size_t) i].load();
            if (ms > tMax) continue;
            const float db = 20.0f * std::log10 (gg / gd + 1e-9f);
            const auto col = side >= 0 && mat >= 0 ? materialColour (mat) : theme::blue.withAlpha (ord == 2 ? 0.55f : 0.35f);
            g.setColour (col.withAlpha (side >= 0 ? 0.9f : col.getFloatAlpha())); g.drawLine (X (ms), r.getBottom(), X (ms), Y (db), side >= 0 ? 1.6f : 1.0f);
            if (side >= 0 && gg > bestG) { bestG = gg; best = i; }
        }
        g.setColour (theme::amber); g.drawLine (X (d0), r.getBottom(), X (d0), Y (0), 2.2f);
        theme::caps (g, "direct", juce::Rectangle<float> (50, 12).withPosition (X (d0) + 4, Y (0) - 2), juce::Justification::centredLeft, 9, theme::amber, false, 0.06f);
        // the strongest first bounce, in words
        if (best >= 0)
        {
            static const char* sides[] = { "left wall", "right wall", "back wall", "front wall", "floor", "ceiling" };
            const int side = e.side[(size_t) best].load(), mat = e.mat[(size_t) best].load();
            const float dt = e.ms[(size_t) best].load() - d0, db = 20.0f * std::log10 (bestG / gd + 1e-9f);
            const auto txt = juce::String ("strongest: ") + sides[juce::jlimit (0, 5, side)] + (mat >= 0 ? juce::String (" (") + juce::String (az::materials()[mat].name).toLowerCase() + ")" : juce::String())
                           + "  +" + juce::String (dt, 1) + " ms  " + juce::String (db, 1) + " dB";
            theme::caps (g, txt, head.removeFromRight (330), juce::Justification::centredRight, 10, theme::dim, false, 0.06f);
        }
        else theme::caps (g, n == 0 ? "no room: the direct sound only" : "", head.removeFromRight (330), juce::Justification::centredRight, 10, theme::dim, false, 0.06f);
    }

    // ---------------------------------------------------------------- DECAY
    void paintDecay (juce::Graphics& g, juce::Rectangle<float> r, juce::Rectangle<float> head)
    {
        auto rtAt = [&] (double f0, double f1)
        {   // the decay curve (20 Hz .. 20 kHz, log) averaged over a band
            double s = 0; int k = 0;
            for (int i = 0; i < az::kCurve; ++i)
            {
                const double f = 20.0 * std::pow (1000.0, i / (double) (az::kCurve - 1));
                if (f >= f0 && f <= f1) { s += proc.decayAt (i); ++k; }
            }
            return k > 0 ? (float) (s / k) : proc.roomDecay();
        };
        const bool flat = az::roomless ((int) proc.param ("mode"));
        const float lo = flat ? proc.roomDecay() : rtAt (60, 250), mid = flat ? proc.roomDecay() : rtAt (500, 2000), hi = flat ? proc.roomDecay() : rtAt (4000, 12000);
        const float tMax = juce::jmax (0.3f, juce::jmax (lo, juce::jmax (mid, hi)) * 1.15f);
        auto X = [&] (float s) { return r.getX() + 4 + s / tMax * (r.getWidth() - 8); };
        auto Y = [&] (float db) { return r.getY() + juce::jlimit (0.0f, 1.0f, -db / 60.0f) * r.getHeight(); };
        for (float db : { -20.0f, -40.0f, -60.0f })
        {
            g.setColour (theme::line); g.drawHorizontalLine ((int) Y (db), r.getX(), r.getRight());
            theme::caps (g, juce::String ((int) db), juce::Rectangle<float> (30, 10).withPosition (r.getX() + 2, Y (db) - 11), juce::Justification::centredLeft, 8.5f, theme::dim2, false, 0.04f);
        }
        struct B { const char* n; float rt; juce::Colour c; } bands[] = { { "low", lo, juce::Colour (0xffd9826a) }, { "mid", mid, theme::ink }, { "high", hi, theme::blue } };
        auto lg = head.removeFromRight (360);
        for (auto& b : bands)
        {
            juce::Path p; p.startNewSubPath (X (0), Y (0));
            for (int k = 1; k <= 40; ++k) { const float t = b.rt * k / 40.0f; p.lineTo (X (t), Y (-60.0f * t / b.rt)); }
            g.setColour (b.c.withAlpha (0.9f)); g.strokePath (p, juce::PathStrokeType (1.6f));
            g.fillEllipse (juce::Rectangle<float> (5, 5).withCentre ({ X (b.rt), Y (-60) }));
            theme::caps (g, juce::String (juce::CharPointer_UTF8 ("\xe2\x97\x8f ")) + b.n + " " + juce::String (b.rt, 2) + " s", lg.removeFromLeft (120), juce::Justification::centredRight, 10.5f, b.c, false, 0.08f);
        }
        theme::caps (g, juce::String (tMax, 1) + " s", juce::Rectangle<float> (50, 10).withPosition (r.getRight() - 52, r.getBottom() - 10), juce::Justification::centredRight, 8.5f, theme::dim2, false, 0.04f);
    }

    // ---------------------------------------------------------------- LOAD
    static constexpr int kLoadN = 240;                               // 8 s at 30 frames a second
    std::array<std::array<float, kLoadN>, az::kSlots> loadHist {}; int loadW = 0;
    void sampleLoad()
    {
        auto& B = az::Board::get(); const auto now = az::nowMs(); const int room = (int) proc.param ("link");
        for (int i = 0; i < az::kSlots; ++i)
        {
            const auto& s = B.slots[(size_t) i];
            const bool in = room > 0 ? (az::Board::fresh (s, now) && s.room.load() == room) : i == proc.slot();
            loadHist[(size_t) i][(size_t) loadW] = in ? s.levelDb.load() + s.send.load() : -120.0f;
        }
        loadW = (loadW + 1) % kLoadN;
    }
    void paintLoad (juce::Graphics& g, juce::Rectangle<float> r, juce::Rectangle<float> head)
    {
        auto& B = az::Board::get();
        struct L { int slot; float recent; };
        std::vector<L> lanes;
        for (int i = 0; i < az::kSlots; ++i)
        {
            float m = -120; for (int k = 0; k < kLoadN; ++k) m = juce::jmax (m, loadHist[(size_t) i][(size_t) k]);
            if (m > -90) { float rc = 0; for (int k = 0; k < 60; ++k) rc += juce::Decibels::decibelsToGain (loadHist[(size_t) i][(size_t) ((loadW - 1 - k + kLoadN) % kLoadN)], -120.0f); lanes.push_back ({ i, rc }); }
        }
        std::sort (lanes.begin(), lanes.end(), [] (const L& a, const L& b) { return a.recent > b.recent; });
        const int shown = juce::jmin ((int) lanes.size(), 6);
        theme::caps (g, juce::String ((int) lanes.size()) + (lanes.size() == 1 ? " track" : " tracks") + " in the room  " + juce::String (juce::CharPointer_UTF8 ("\xc2\xb7")) + "  last 8 s", head.removeFromRight (260), juce::Justification::centredRight, 10, theme::dim, false, 0.06f);
        if (shown == 0) { theme::caps (g, "nothing is feeding the room", r, juce::Justification::centred, 10, theme::dim2); return; }
        const float lh = r.getHeight() / shown, nameW = 84;
        double total = 0; for (auto& l : lanes) total += l.recent;
        for (int li = 0; li < shown; ++li)
        {
            const int s = lanes[(size_t) li].slot;
            auto lane = juce::Rectangle<float> (r.getX(), r.getY() + li * lh, r.getWidth(), lh).reduced (0, 1);
            const bool me = s == proc.slot();
            const auto col = me ? theme::amber : juce::Colour (B.slots[(size_t) s].colour.load());
            char nm[24] = {}; B.nameOf (s, nm); auto name = juce::String::fromUTF8 (nm); if (name.isEmpty()) name = "TRACK";
            auto nameBox = lane.removeFromLeft (nameW);
            theme::caps (g, name, nameBox.withTrimmedRight (34), juce::Justification::centredLeft, 9.5f, col, false, 0.06f);
            theme::caps (g, juce::String (juce::roundToInt (100.0 * lanes[(size_t) li].recent / juce::jmax (1e-9, total))) + "%", nameBox.removeFromRight (34), juce::Justification::centredRight, 9.5f, theme::dim, false, 0.04f);
            juce::Path p; p.startNewSubPath (lane.getX(), lane.getBottom());
            for (int k = 0; k < kLoadN; ++k)
            {
                const float db = loadHist[(size_t) s][(size_t) ((loadW + k) % kLoadN)];
                p.lineTo (lane.getX() + k * lane.getWidth() / (kLoadN - 1), lane.getBottom() - juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f) * lane.getHeight());
            }
            p.lineTo (lane.getRight(), lane.getBottom()); p.closeSubPath();
            g.setColour (col.withAlpha (0.35f)); g.fillPath (p);
            g.setColour (theme::line); g.drawHorizontalLine ((int) lane.getBottom(), lane.getX(), lane.getRight());
        }
    }

    // ---------------------------------------------------------------- MASKING
    static constexpr int kFft = 2048, kBands = 28;
    juce::dsp::FFT fft; juce::dsp::WindowingFunction<float> window;
    std::array<float, kFft * 2> work {};
    juce::Image maskImg; int maskX = 0;
    float bandDb (const Scope& sc, int b)
    {   // (work holds sc's spectrum after spectrumOf)
        juce::ignoreUnused (sc);
        const double sr = juce::jmax (8000.0, proc.sampleRate()), f0 = 60.0 * std::pow (12000.0 / 60.0, b / (double) kBands), f1 = 60.0 * std::pow (12000.0 / 60.0, (b + 1) / (double) kBands);
        const int b0 = juce::jlimit (1, kFft / 2 - 1, (int) (f0 / sr * kFft)), b1 = juce::jlimit (b0 + 1, kFft / 2, (int) std::ceil (f1 / sr * kFft));
        double p = 0; for (int k = b0; k < b1; ++k) p += (double) work[(size_t) k] * work[(size_t) k];
        return (float) (10 * std::log10 (p / (b1 - b0) + 1e-14));
    }
    void spectrumOf (const Scope& sc)
    {
        sc.latest (work.data(), kFft); std::fill (work.begin() + kFft, work.end(), 0.0f);
        window.multiplyWithWindowingTable (work.data(), (size_t) kFft);
        fft.performFrequencyOnlyForwardTransform (work.data(), true);
    }
    void sampleMask()
    {
        const int w = juce::jmax (8, getWidth() - 28), h = kBands;
        if (! maskImg.isValid() || maskImg.getWidth() != w) { maskImg = juce::Image (juce::Image::ARGB, w, h, true); maskX = 0; }
        std::array<float, kBands> dry {}, wet {};
        spectrumOf (proc.inScope); for (int b = 0; b < kBands; ++b) dry[(size_t) b] = bandDb (proc.inScope, b);
        spectrumOf (proc.roomScope); for (int b = 0; b < kBands; ++b) wet[(size_t) b] = bandDb (proc.roomScope, b);
        juce::Image::BitmapData bd (maskImg, juce::Image::BitmapData::readWrite);
        for (int b = 0; b < kBands; ++b)
        {
            const float d = dry[(size_t) b], wv = wet[(size_t) b], m = wv - d;
            juce::Colour c (0x00000000);
            if (wv > -100)
            {
                if (d > -95 && m > -6) c = juce::Colour (0xffe0604f).withAlpha (juce::jlimit (0.15f, 0.95f, (m + 6.0f) / 12.0f));   // the reverb as loud as the dry, or louder
                else c = theme::blue.withAlpha (juce::jlimit (0.0f, 0.35f, (wv + 100.0f) / 120.0f));                                   // reverb, under the dry (or alone)
            }
            bd.setPixelColour (maskX, h - 1 - b, c);
        }
        maskX = (maskX + 1) % w;
    }
    void paintMask (juce::Graphics& g, juce::Rectangle<float> r, juce::Rectangle<float> head)
    {
        auto lg = head.removeFromRight (260);
        theme::caps (g, juce::String (juce::CharPointer_UTF8 ("\xe2\x97\x8f covers the dry")), lg.removeFromLeft (140), juce::Justification::centredRight, 10.5f, juce::Colour (0xffe0604f), false, 0.08f);
        theme::caps (g, juce::String (juce::CharPointer_UTF8 ("\xe2\x97\x8f reverb under it")), lg, juce::Justification::centredRight, 10.5f, theme::blue, false, 0.08f);
        if (! maskImg.isValid()) return;
        const int w = maskImg.getWidth(), split = maskX;                   // oldest on the left
        const float sx = r.getWidth() / w;
        g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
        g.drawImage (maskImg, r.getX(), r.getY(), (w - split) * sx, r.getHeight(), split, 0, w - split, maskImg.getHeight());
        if (split > 0) g.drawImage (maskImg, r.getX() + (w - split) * sx, r.getY(), split * sx, r.getHeight(), 0, 0, split, maskImg.getHeight());
        for (float f : { 100.0f, 1000.0f, 10000.0f })
        {
            const float y = r.getBottom() - (float) (std::log (f / 60.0) / std::log (12000.0 / 60.0)) * r.getHeight();
            g.setColour (theme::line); g.drawHorizontalLine ((int) y, r.getX(), r.getRight());
            theme::caps (g, f >= 1000 ? juce::String ((int) (f / 1000)) + "k" : juce::String ((int) f), juce::Rectangle<float> (30, 10).withPosition (r.getX() + 2, y - 11), juce::Justification::centredLeft, 8.5f, theme::dim2, false, 0.04f);
        }
    }

    // ---------------------------------------------------------------- STEREO
    std::array<float, 1024> sl {}, sr2 {}; float corr = 1, width = 0;
    void sampleStereo()
    {
        std::array<float, 4096> a {}, b {};
        proc.roomL.latest (a.data(), 4096); proc.roomR.latest (b.data(), 4096);
        double lr = 0, ll = 0, rr = 0, m2 = 0, s2 = 0;
        for (int i = 0; i < 4096; ++i) { lr += a[(size_t) i] * b[(size_t) i]; ll += a[(size_t) i] * a[(size_t) i]; rr += b[(size_t) i] * b[(size_t) i]; const double m = a[(size_t) i] + b[(size_t) i], s = a[(size_t) i] - b[(size_t) i]; m2 += m * m; s2 += s * s; }
        const float c = ll + rr > 1e-12 ? (float) (lr / std::sqrt (ll * rr + 1e-30)) : 1.0f;
        corr += (c - corr) * 0.25f; width += ((float) (m2 + s2 > 1e-12 ? s2 / (m2 + s2) : 0.0) - width) * 0.25f;
        std::copy (a.end() - 1024, a.end(), sl.begin()); std::copy (b.end() - 1024, b.end(), sr2.begin());
    }
    void paintStereo (juce::Graphics& g, juce::Rectangle<float> r, juce::Rectangle<float> head)
    {
        theme::caps (g, "the reverb alone", head.removeFromRight (200), juce::Justification::centredRight, 10, theme::dim, false, 0.06f);
        // goniometer: mid up, side across
        const float d = r.getHeight();
        auto gb = juce::Rectangle<float> (r.getX() + 6, r.getY(), d * 1.6f, d);
        g.setColour (theme::line); g.drawLine (gb.getCentreX(), gb.getY(), gb.getCentreX(), gb.getBottom(), 1); g.drawLine (gb.getX(), gb.getBottom(), gb.getRight(), gb.getBottom(), 1);
        float peak = 1e-6f; for (int i = 0; i < 1024; ++i) peak = juce::jmax (peak, std::abs (sl[(size_t) i]), std::abs (sr2[(size_t) i]));
        const float k = 1.0f / peak * 0.7f;
        juce::Path dots;
        for (int i = 0; i < 1024; i += 2)
        {
            const float m = (sl[(size_t) i] + sr2[(size_t) i]) * 0.7071f * k, s = (sl[(size_t) i] - sr2[(size_t) i]) * 0.7071f * k;
            const float x = gb.getCentreX() - s * gb.getWidth() * 0.5f, y = gb.getBottom() - std::abs (m) * gb.getHeight();
            dots.addRectangle (x, y, 1.3f, 1.3f);
        }
        g.setColour (theme::blue.withAlpha (0.55f)); g.fillPath (dots);
        theme::caps (g, "L", juce::Rectangle<float> (12, 10).withPosition (gb.getX(), gb.getY()), juce::Justification::centredLeft, 9, theme::dim2);
        theme::caps (g, "R", juce::Rectangle<float> (12, 10).withPosition (gb.getRight() - 12, gb.getY()), juce::Justification::centredRight, 9, theme::dim2);
        // correlation, -1 .. +1, and the width
        auto m = r.withTrimmedLeft (gb.getWidth() + 30).reduced (0, 6);
        auto row = m.removeFromTop (m.getHeight() * 0.5f);
        theme::caps (g, "Correlation", row.removeFromLeft (90), juce::Justification::centredLeft, 10, theme::ink, false, 0.08f);
        auto bar = row.removeFromLeft (juce::jmax (60.0f, row.getWidth() - 70)).withSizeKeepingCentre (juce::jmax (60.0f, row.getWidth() - 70), 8);
        g.setColour (juce::Colour (0xff141924)); g.fillRoundedRectangle (bar, 4);
        g.setColour (theme::line2); g.drawVerticalLine ((int) bar.getCentreX(), bar.getY() - 3, bar.getBottom() + 3);
        const float cx = bar.getX() + (corr + 1.0f) * 0.5f * bar.getWidth();
        const auto cc = corr < -0.3f ? juce::Colour (0xffe0604f) : corr < 0.2f ? theme::amber : theme::blue;   // (a tail near 0 is normal: wide)
        g.setColour (cc); g.fillRoundedRectangle (juce::Rectangle<float> (juce::jmin (cx, bar.getCentreX()), bar.getY(), std::abs (cx - bar.getCentreX()) + 2, bar.getHeight()), 4);
        theme::caps (g, juce::String (corr, 2), row, juce::Justification::centredRight, 11, cc, true, 0.04f);
        theme::caps (g, "Width " + juce::String (juce::roundToInt (width * 200.0f)) + "%   " + (corr < -0.3f ? juce::String ("out of phase: thins out in mono") : corr < 0.2f ? juce::String ("wide, as a tail should be: fine in mono") : juce::String ("narrow: mono safe")),
                     m, juce::Justification::centredLeft, 10, theme::dim, false, 0.06f);
    }

    // ---------------------------------------------------------------- DELAY
    void paintDelay (juce::Graphics& g, juce::Rectangle<float> r, juce::Rectangle<float> head)
    {
        if (proc.param ("dlyOn") < 0.5f)
        {
            theme::caps (g, "Delay is off", r.withTrimmedBottom (r.getHeight() * 0.5f), juce::Justification::centredBottom, 13, theme::dim, true, 0.12f);
            theme::caps (g, "switch it on with DELAY in the output panel (or load a delay preset there)", r.withTrimmedTop (r.getHeight() * 0.5f + 4),
                         juce::Justification::centredTop, 9.5f, theme::dim2, false, 0.06f);
            return;
        }
        double tL, tR; proc.delayTimes (tL, tR);
        const bool ping = proc.param ("dlyMode") > 0.5f, sync = proc.param ("dlySync") > 0.5f;
        const double fb = juce::jmin (0.98, proc.param ("dlyFb") / 100.0), mix = proc.param ("dlyMix") / 100.0, drive = proc.param ("dlyDrive") / 100.0;
        const double wet = juce::jmin (1.0, 2.0 * mix);
        // the echoes: (time, level, side) until they're 48 dB down or 8 s in
        struct Tap { double t, g; int side; };
        std::vector<Tap> taps;
        if (ping)
        {   // into the left line; the left's echo feeds the right, the right's (x FEEDBACK) the left
            double t = 0, gg = wet;
            for (int k = 0; k < 64 && gg > 0.004 && t < 8; ++k)
            {
                t += tL; taps.push_back ({ t, gg, 0 });
                t += tR; taps.push_back ({ t, gg, 1 });
                gg *= fb;
            }
        }
        else
            for (int side = 0; side < 2; ++side)
            {
                const double d = side == 0 ? tL : tR; double gg = wet;
                for (int k = 1; k <= 64 && gg > 0.004 && k * d < 8; ++k) { taps.push_back ({ k * d, gg, side }); gg *= fb; }
            }
        double tEnd = 0.5; for (auto& t : taps) tEnd = juce::jmax (tEnd, t.t);
        tEnd = juce::jmin (8.0, tEnd * 1.08 + 0.05);
        auto X = [&] (double t) { return r.getX() + 6 + (float) (t / tEnd) * (r.getWidth() - 12); };
        const float cy = r.getCentreY(), hh = r.getHeight() * 0.5f - 2;
        auto H = [&] (double gg) { return juce::jlimit (0.0f, 1.0f, (float) ((20.0 * std::log10 (gg + 1e-9) + 48.0) / 48.0)) * hh; };   // -48..0 dB
        // the song's beats (and bars, brighter) behind
        const double beat = 60.0 / juce::jlimit (30.0, 300.0, (double) proc.bpm());
        for (int b = 1; b * beat < tEnd && b < 64; ++b)
        {
            g.setColour (b % 4 == 0 ? theme::line2 : theme::line);
            g.drawVerticalLine ((int) X (b * beat), r.getY(), r.getBottom());
        }
        g.setColour (theme::line2); g.drawHorizontalLine ((int) cy, r.getX(), r.getRight());
        theme::caps (g, "L", juce::Rectangle<float> (12, 10).withPosition (r.getX(), r.getY()), juce::Justification::centredLeft, 9, theme::amber);
        theme::caps (g, "R", juce::Rectangle<float> (12, 10).withPosition (r.getX(), r.getBottom() - 10), juce::Justification::centredLeft, 9, theme::blue);
        // the dry hit at 0, then each echo; DRIVE darkens and thickens the later ones a little (as it does round the loop)
        g.setColour (theme::ink.withAlpha (0.6f)); g.drawLine (X (0), cy - hh * 0.5f, X (0), cy + hh * 0.5f, 1.6f);
        int n = 0;
        for (auto& t : taps)
        {
            const float x = X (t.t), h = H (t.g);
            if (h <= 0.5f) continue;
            const auto col = (t.side == 0 ? theme::amber : theme::blue).withAlpha (juce::jlimit (0.35f, 1.0f, 0.35f + h / hh));
            g.setColour (col);
            const float w = 2.0f + (float) drive * 2.0f * juce::jmin (1.0f, (float) n / 8.0f);
            if (t.side == 0) g.fillRoundedRectangle (x - w * 0.5f, cy - h, w, h, 1.0f); else g.fillRoundedRectangle (x - w * 0.5f, cy, w, h, 1.0f);
            ++n;
        }
        // DUCK, live: a bar on the right showing how far the echoes are held down now
        const float duck = proc.param ("dlyDuck");
        if (duck > 0.5f)
        {
            const float dd = juce::jlimit (0.0f, 30.0f, -proc.delayDuckDb());
            auto bar = juce::Rectangle<float> (6, r.getHeight()).withPosition (r.getRight() - 6, r.getY());
            g.setColour (juce::Colour (0xff141924)); g.fillRoundedRectangle (bar, 3);
            g.setColour (theme::amber); g.fillRoundedRectangle (bar.withHeight (bar.getHeight() * dd / 30.0f), 3);
            theme::caps (g, "duck -" + juce::String (juce::roundToInt (dd)) + " dB", juce::Rectangle<float> (80, 10).withPosition (bar.getX() - 84, r.getY()), juce::Justification::centredRight, 9, dd > 1 ? theme::amber : theme::dim2, false, 0.04f);
        }
        // the header: mode, times, feedback, tone
        auto tStr = [&] (int noteId, double secs) { return sync ? az::delayNoteNames()[(int) proc.param (noteId == 0 ? "dlyNoteL" : "dlyNoteR")] : juce::String (juce::roundToInt (secs * 1000)) + " ms"; };
        const bool linked = proc.param ("dlyLink") > 0.5f;
        const juce::String times = linked ? tStr (0, tL) : tStr (0, tL) + " / " + tStr (1, tR);
        const auto txt = juce::String (ping ? "ping-pong" : "normal") + "  " + times + "  " + juce::String (juce::CharPointer_UTF8 ("\xc2\xb7")) + "  feedback " + juce::String (juce::roundToInt (fb * 100)) + "%  "
                       + juce::String (juce::CharPointer_UTF8 ("\xc2\xb7")) + "  " + juce::String (juce::roundToInt (proc.param ("dlyFreq"))) + " Hz  " + juce::String (juce::CharPointer_UTF8 ("\xc2\xb7")) + "  "
                       + juce::String ((int) taps.size()) + " echoes over " + juce::String (tEnd, 1) + " s";
        theme::caps (g, txt, head.removeFromRight (520), juce::Justification::centredRight, 10, theme::dim, false, 0.06f);
    }

    void timerCallback() override
    {
        sampleLoad();                                    // (every frame, whatever shows: LOAD opens with its last 8 s)
        if (view == Masking) sampleMask();
        if (view == Stereo) sampleStereo();
        if (azui::frameDue (*this, uiTick)) repaint();
    }
    int uiTick = 0;
};
