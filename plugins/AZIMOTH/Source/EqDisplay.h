#pragma once
// The EQ view: one picture of how the room rings and sounds across the spectrum.
//   blue  : DECAY EQ. The line is the room's decay time at each frequency (left axis, seconds): the materials shape it, the blue
//           dots stretch or shorten it (x0.25 .. x4) around their frequency.
//   amber : REVERB EQ. The line is the EQ on the reverb (right axis, dB): a low cut, the amber dots, a high cut.
//   behind: the analyser. Grey: this track coming in. Amber traces: the reverb going out, with its last frames fading behind it.
// Dots: drag (sideways: frequency, up/down: amount), mouse wheel: a bell's width, double-click: remove, right-click: its type.
// Double-click an empty spot: a new dot on the nearer line (up to 6 blue and 8 amber). BRIGHTNESS tilts both lines.
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_dsp/juce_dsp.h>
#include "PluginProcessor.h"
#include "Theme.h"

class EqDisplay : public juce::Component, private juce::Timer
{
public:
    explicit EqDisplay (AzimothProcessor& p) : proc (p), fft (kOrder), window ((size_t) kFft, juce::dsp::WindowingFunction<float>::hann, false)
    {
        juce::Random rnd (7);
        for (auto& s : stars) s = { rnd.nextFloat(), rnd.nextFloat(), 0.25f + 0.75f * rnd.nextFloat() * rnd.nextFloat() };
        setOpaque (false);
        startTimerHz (30);
    }

    // a dot: kind 0 = decay band, 1 = reverb EQ band, 2 = low cut, 3 = high cut; idx = its band (0-based) in the pool
    struct Ref { int kind = -1, idx = 0; bool operator== (const Ref& o) const { return kind == o.kind && idx == o.idx; } bool valid() const { return kind >= 0; } };

    // the window uses the view twice: small in the REVERB EQ panel (a click opens the big one), and big in its own overlay
    bool mini = false, showLabels = true;
    std::function<void()> onOpen, onSelect;
    Ref selected { 0, 1 };

    void refresh() { timerCallback(); }
    void refreshNow() { timerCallback(); }

    // the dots there are now, left to right within each kind: decay bands, then the reverb EQ (cuts at its ends)
    std::vector<Ref> dots() const
    {
        std::vector<Ref> v;
        auto sorted = [this] (int kind, int pool)
        {
            std::vector<Ref> r;
            for (int i = 0; i < pool; ++i) if (on ({ kind, i })) r.push_back ({ kind, i });
            std::sort (r.begin(), r.end(), [this] (const Ref& a, const Ref& b) { return freq (a) < freq (b); });
            return r;
        };
        for (auto& r : sorted (0, az::kDecayPool)) v.push_back (r);
        v.push_back ({ 2, 0 });
        for (auto& r : sorted (1, az::kPostPool)) v.push_back (r);
        v.push_back ({ 3, 0 });
        return v;
    }
    bool on (Ref r) const { return r.kind >= 2 || (r.kind >= 0 && param (id (r, "on")) > 0.5f); }
    static bool isDecay (Ref r) { return r.kind == 0; }
    bool hasQ (Ref r) const { return r.kind <= 1 && r.kind >= 0 && (int) param (id (r, "type")) == 1; }
    float q (Ref r) const { return hasQ (r) ? param (id (r, "q")) : 0.0f; }
    int type (Ref r) const { return r.kind <= 1 ? (int) param (id (r, "type")) : -1; }
    double freq (Ref r) const { return r.kind == 2 ? param ("lowcut") : r.kind == 3 ? param ("hicut") : param (id (r, "f")); }
    juce::String chipText (Ref r, bool compact = false) const
    {
        static const char* tn[] = { "LS", "BELL", "HS" };
        if (r.kind == 2) return param ("lowcut") <= 20.5f ? juce::String (compact ? "LC OFF" : "LOW CUT  OFF") : (compact ? "LC " : "LOW CUT  ") + hz (freq (r));
        if (r.kind == 3) return param ("hicut") >= 19900.0f ? juce::String (compact ? "HC OFF" : "HIGH CUT  OFF") : (compact ? "HC " : "HIGH CUT  ") + hz (freq (r));
        const auto t = compact ? juce::String() : juce::String (tn[juce::jlimit (0, 2, type (r))]) + "  ";
        if (r.kind == 0) return t + juce::String (juce::CharPointer_UTF8 ("\xc3\x97")) + juce::String (param (id (r, "m")) / 100.0f, 2);
        const float g = param (id (r, "g"));
        return t + (g > 0 ? "+" : "") + juce::String (g, 1);
    }
    void select (Ref r) { selected = r; repaint(); if (onSelect) onSelect(); }
    void resetDot (Ref r)
    {
        juce::StringArray ids;
        if (r.kind == 2) ids.add ("lowcut"); else if (r.kind == 3) ids.add ("hicut");
        else for (auto* k : { "f", "q", "type" }) ids.add (id (r, k));
        if (r.kind == 0) ids.add (id (r, "m")); if (r.kind == 1) ids.add (id (r, "g"));
        for (auto& i : ids) if (auto* p = proc.apvts.getParameter (i)) { p->beginChangeGesture(); p->setValueNotifyingHost (p->getDefaultValue()); p->endChangeGesture(); }
        repaint();
    }
    void removeDot (Ref r)
    {
        if (r.kind == 2) { setG ("lowcut", 20); return; }
        if (r.kind == 3) { setG ("hicut", 20000); return; }
        if (r.kind < 0) return;
        resetDot (r);
        setG (id (r, "on"), 0);
        if (selected == r) { const auto d = dots(); select (d.empty() ? Ref {} : d.front()); }
        repaint();
    }
    // a new dot: on the decay line (kind 0) or the reverb EQ (kind 1), at f; for the EQ, gain db. false: the pool is full
    bool addDot (int kind, double f, float db = 0.0f)
    {
        const int pool = kind == 0 ? az::kDecayPool : az::kPostPool;
        for (int i = 0; i < pool; ++i)
        {
            const Ref r { kind, i };
            if (on (r)) continue;
            setG (id (r, "type"), f < 70 ? 0.0f : f > 9000 ? 2.0f : 1.0f);
            setG (id (r, "f"), (float) f);
            if (kind == 0) setG (id (r, "m"), 100); else setG (id (r, "g"), db);
            setG (id (r, "q"), kind == 0 ? 0.7f : 0.8f);
            setG (id (r, "on"), 1);
            select (r);
            return true;
        }
        return false;
    }
    void setType (Ref r, int t) { if (r.kind <= 1 && r.kind >= 0) setG (id (r, "type"), (float) t); repaint(); }
    void scaleQ (Ref r, float k) { if (hasQ (r)) setG (id (r, "q"), param (id (r, "q")) * k); repaint(); }
    juce::String decayLabel() const
    {
        return decayActive() ? juce::String::formatted ("DECAY %.2f S AT 1 KHZ", decayAt (1000)) : juce::String ("DECAY  -  NOT IN THIS MODE");
    }

    // colours of the night
    static inline const juce::Colour sky0 { 0xff070a11 }, sky1 { 0xff040509 }, moon { 0xff6f9cff }, amber { 0xffffc56b }, ink { 0xffcfd6ee };

    void paint (juce::Graphics& g) override
    {
        const auto r = plot();
        {   // the sky, its stars and the grid: they only change with the size, so drawn once into an image (at the screen's density)
            const float sc = juce::jmax (1.0f, (float) g.getInternalContext().getPhysicalPixelScaleFactor());
            const juce::String sig = juce::String (getWidth()) + "x" + juce::String (getHeight()) + "@" + juce::String (sc) + (mini ? "m" : "") + r.toString();
            if (sig != skySig || ! sky.isValid())
            {
                skySig = sig;
                sky = juce::Image (juce::Image::ARGB, juce::jmax (1, juce::roundToInt (getWidth() * sc)), juce::jmax (1, juce::roundToInt (getHeight() * sc)), true);
                juce::Graphics sg (sky); sg.addTransform (juce::AffineTransform::scale (sc));
                sg.setGradientFill (juce::ColourGradient (sky0, 0, 0, sky1, 0, (float) getHeight(), false));
                if (mini) sg.fillRoundedRectangle (getLocalBounds().toFloat(), 6); else sg.fillAll();
                for (auto& st : stars)
                {
                    sg.setColour (juce::Colours::white.withAlpha (0.05f + 0.22f * st[2]));
                    sg.fillEllipse (r.getX() + st[0] * r.getWidth(), r.getY() + st[1] * r.getHeight(), 1.2f, 1.2f);
                }
                drawGrid (sg, r);
            }
            g.drawImageTransformed (sky, juce::AffineTransform::scale (1.0f / sc));
        }
        drawSpectra (g, r);
        drawDecay (g, r);
        drawPost (g, r);
        drawNodes (g, r);
        if (showLabels && ! mini) drawLabels (g, r);
    }

    // ------------------------------------------------------------------ mouse
    void mouseMove (const juce::MouseEvent& e) override
    {
        if (mini) { setMouseCursor (juce::MouseCursor::PointingHandCursor); return; }
        const auto h = hit (e.position); if (! (h == hover)) { hover = h; repaint(); }
        setMouseCursor (h.valid() ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::CrosshairCursor);
    }
    void mouseExit (const juce::MouseEvent&) override { hover = {}; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (mini) { if (onOpen) onOpen(); return; }
        drag = hit (e.position);
        if (! drag.valid()) return;
        select (drag);
        if (e.mods.isPopupMenu()) { const auto r = drag; drag = {}; menu (r); return; }
        startF = (float) freq (drag);
        startV = drag.kind == 0 ? param (id (drag, "m")) : drag.kind == 1 ? param (id (drag, "g")) : 0.0f;
        for (auto& i : dragIds (drag)) if (auto* p = proc.apvts.getParameter (i)) p->beginChangeGesture();
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! drag.valid()) return;
        const auto r = plot();
        const float dx = e.position.x - e.mouseDownPosition.x, dy = e.position.y - e.mouseDownPosition.y;
        const float f = startF * std::pow (1000.0f, dx / r.getWidth());                 // the x axis spans 1000x (20 Hz .. 20 kHz)
        if (drag.kind == 2) set ("lowcut", f); else if (drag.kind == 3) set ("hicut", f); else set (id (drag, "f"), f);
        if (drag.kind == 0) set (id (drag, "m"), startV * std::pow (kSecSpan, -dy / r.getHeight()));   // the dot follows its line
        if (drag.kind == 1) set (id (drag, "g"), startV - dy * 2 * kDb / r.getHeight());
        repaint();
    }
    void mouseUp (const juce::MouseEvent&) override
    {
        if (drag.valid()) for (auto& i : dragIds (drag)) if (auto* p = proc.apvts.getParameter (i)) p->endChangeGesture();
        drag = {};
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (mini) return;
        const auto h = hit (e.position);
        if (h.valid()) { removeDot (h); return; }
        // an empty spot: a new dot on the nearer line
        const auto r = plot();
        if (! r.contains (e.position)) return;
        const double f = fOf (e.position.x, r);
        const float yDec = ySec (decayAt (f), r), yPost = yDb (postDb (f), r);
        const bool decay = decayActive() && std::abs (e.position.y - yDec) < std::abs (e.position.y - yPost);
        if (! addDot (decay ? 0 : 1, f, decay ? 0.0f : (float) juce::jlimit (-18.0, 18.0, (r.getCentreY() - e.position.y) / (r.getHeight() * 0.5) * kDb)))
            tip = decay ? "All 6 decay dots are in use" : "All 8 EQ dots are in use";
        repaint();
    }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        if (mini) return;
        const auto h = hit (e.position);
        if (! hasQ (h)) return;
        auto* p = proc.apvts.getParameter (id (h, "q"));
        p->beginChangeGesture(); set (id (h, "q"), param (id (h, "q")) * std::pow (1.15f, w.deltaY * 4)); p->endChangeGesture();
        repaint();
    }

private:
    static constexpr int kOrder = 12, kFft = 1 << kOrder, kTrails = 7;
    juce::Image sky; juce::String skySig;
    static constexpr float kSecLo = 0.1f, kSecSpan = 200.0f, kDb = 18.0f, kSpecTop = -12.0f, kSpecRange = 78.0f;

    AzimothProcessor& proc;
    juce::dsp::FFT fft;
    juce::dsp::WindowingFunction<float> window;
    std::array<float, 2 * kFft> work {};
    std::array<std::array<float, 3>, 90> stars {};
    std::vector<float> inSpec, roomSpec;
    std::vector<std::vector<float>> trails;
    Ref hover, drag; float startF = 0, startV = 0; juce::String tip; int tipAge = 0;

    static juce::String id (Ref r, const char* key) { return (r.kind == 0 ? "d" : "p") + juce::String (r.idx + 1) + (r.kind == 1 && juce::String (key) == "m" ? "g" : key); }
    juce::StringArray dragIds (Ref r) const
    {
        if (r.kind == 2) return { "lowcut" };
        if (r.kind == 3) return { "hicut" };
        return { id (r, "f"), id (r, r.kind == 0 ? "m" : "g") };
    }
    float param (const juce::String& i) const { return proc.param (i); }
    void set (const juce::String& i, float v) { if (auto* p = proc.apvts.getParameter (i)) p->setValueNotifyingHost (p->convertTo0to1 (p->getNormalisableRange().snapToLegalValue (v))); }
    void setG (const juce::String& i, float v) { if (auto* p = proc.apvts.getParameter (i)) { p->beginChangeGesture(); set (i, v); p->endChangeGesture(); } }
    bool decayActive() const { const int m = (int) param ("mode"); return m != az::PlateM && m != az::SpringM && ! az::convMode (m); }

    void menu (Ref r)
    {
        juce::PopupMenu m;
        if (r.kind <= 1)
        {
            const int t = type (r);
            m.addItem (1, "Low shelf", true, t == 0); m.addItem (2, "Bell", true, t == 1); m.addItem (3, "High shelf", true, t == 2);
            m.addSeparator(); m.addItem (10, "Reset"); m.addItem (11, "Remove");
        }
        else { m.addItem (10, "Reset"); m.addItem (11, "Off"); }
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [this, r] (int res)
        {
            if (res >= 1 && res <= 3) setType (r, res - 1);
            if (res == 10) resetDot (r);
            if (res == 11) removeDot (r);
        });
    }

    juce::Rectangle<float> plot() const
    {
        if (mini) return getLocalBounds().toFloat().reduced (2, 4);
        return getLocalBounds().toFloat().reduced (48, 0).withTrimmedTop (showLabels ? 30.0f : 16.0f).withTrimmedBottom (26);
    }
    static float xOf (double f, juce::Rectangle<float> r) { return r.getX() + r.getWidth() * (float) (std::log (f / 20.0) / std::log (1000.0)); }
    static double fOf (float x, juce::Rectangle<float> r) { return 20.0 * std::pow (1000.0, (x - r.getX()) / r.getWidth()); }
    static float ySec (double s, juce::Rectangle<float> r) { return r.getBottom() - r.getHeight() * (float) (std::log (std::max (1e-3, s) / kSecLo) / std::log (kSecSpan)); }
    static float yDb (double db, juce::Rectangle<float> r) { return r.getCentreY() - r.getHeight() * 0.5f * (float) (db / kDb); }
    static float ySpec (float db, juce::Rectangle<float> r) { return r.getY() + r.getHeight() * (kSpecTop - db) / kSpecRange; }

    double decayAt (double f) const
    {
        const double p = std::log (f / 20.0) / std::log (1000.0) * (az::kCurve - 1);
        const int i = juce::jlimit (0, az::kCurve - 2, (int) p); const double t = juce::jlimit (0.0, 1.0, p - i);
        return proc.decayAt (i) * (1 - t) + proc.decayAt (i + 1) * t;
    }
    // the reverb EQ's response, from the same filters the engine runs (low cut, bands, brightness, high cut)
    double postDb (double f) const
    {
        const double sr = proc.sampleRate();
        az::Biquad b; double db = 0;
        if (param ("lowcut") > 20.5f) { b.hp (param ("lowcut"), 0.707, sr); db += b.magDb (f, sr); }
        for (int i = 0; i < az::kPostPool; ++i)
        {
            const Ref r { 1, i };
            if (! on (r)) continue;
            const float g = param (id (r, "g"));
            if (g == 0) continue;
            const int t = type (r);
            if (t == 0) b.shelfLo (param (id (r, "f")), g, sr); else if (t == 2) b.shelfHi (param (id (r, "f")), g, sr); else b.peak (param (id (r, "f")), param (id (r, "q")), g, sr);
            db += b.magDb (f, sr);
        }
        if (param ("bright") != 0) { b.shelfHi (2500, 6.0 * param ("bright") / 100.0, sr); db += b.magDb (f, sr); }
        if (param ("hicut") < 19900.0f) { b.lp (param ("hicut"), 0.707, sr); db += b.magDb (f, sr); }
        return db;
    }
    juce::Point<float> nodePos (Ref n, juce::Rectangle<float> r) const
    {
        const double f = freq (n);
        const float x = xOf (f, r);
        if (n.kind == 0) return { x, juce::jlimit (r.getY(), r.getBottom(), ySec (decayAt (f), r)) };
        if (n.kind >= 2) return { x, juce::jlimit (r.getY(), r.getBottom(), yDb (postDb (f), r)) };
        return { x, yDb (param (id (n, "g")), r) };
    }
    Ref hit (juce::Point<float> p) const
    {
        const auto r = plot(); Ref best; float bd = 12;
        for (auto& n : dots())
        {
            if (n.kind == 0 && ! decayActive()) continue;
            const float d = nodePos (n, r).getDistanceFrom (p);
            if (d < bd) { bd = d; best = n; }
        }
        return best;
    }

    // ------------------------------------------------------------------ analyser
    void spectrum (const Scope& sc, std::vector<float>& out, int cols, juce::Rectangle<float> r)
    {
        sc.latest (work.data(), kFft);
        std::fill (work.begin() + kFft, work.end(), 0.0f);
        window.multiplyWithWindowingTable (work.data(), (size_t) kFft);
        fft.performFrequencyOnlyForwardTransform (work.data(), true);
        const double sr = proc.sampleRate(), binHz = sr / kFft;
        if ((int) out.size() != cols) out.assign ((size_t) cols, -140.0f);
        for (int c = 0; c < cols; ++c)
        {
            const double f = fOf (r.getX() + (c + 0.5f) * r.getWidth() / cols, r);
            const double lo = f / 1.0595, hi = f * 1.0595;               // a sixth of an octave around it
            double p = 0;
            if ((hi - lo) / binHz < 3.0)
            {   // down low the bins are wider than the band: read between them (a smooth line, not steps)
                const double fb = juce::jlimit (1.0, kFft / 2.0 - 2, f / binHz); const int b = (int) fb; const double t = fb - b;
                const double p0 = (double) work[(size_t) b] * work[(size_t) b], p1 = (double) work[(size_t) b + 1] * work[(size_t) b + 1];
                p = std::exp ((1 - t) * std::log (p0 + 1e-20) + t * std::log (p1 + 1e-20));
            }
            else
            {
                const int b0 = juce::jlimit (1, kFft / 2 - 1, (int) std::floor (lo / binHz)), b1 = juce::jlimit (b0 + 1, kFft / 2, (int) std::ceil (hi / binHz));
                for (int b = b0; b < b1; ++b) p += (double) work[(size_t) b] * work[(size_t) b];
                p /= (b1 - b0);
            }
            const float db = (float) (10 * std::log10 (p / (kFft * kFft / 16.0) + 1e-14) + 3.0 * std::log2 (f / 1000.0));   // +3 dB/oct: music reads level
            out[(size_t) c] = db > out[(size_t) c] ? db : std::max (db, out[(size_t) c] - 2.2f);                              // falls back ~66 dB/s
        }
    }
    int uiTick = 0;
    void timerCallback() override
    {
        if (! azui::frameDue (*this, uiTick)) return;
        const auto r = plot();
        const int cols = juce::jmax (16, (int) r.getWidth() / 3);
        spectrum (proc.inScope, inSpec, cols, r);
        spectrum (proc.roomScope, roomSpec, cols, r);
        trails.insert (trails.begin(), roomSpec);
        if (tip.isNotEmpty() && ++tipAge > 60) { tip.clear(); tipAge = 0; }
        if ((int) trails.size() > kTrails) trails.pop_back();
        repaint();
    }
    juce::Path specPath (const std::vector<float>& s, juce::Rectangle<float> r, bool closed) const
    {
        juce::Path p; const int n = (int) s.size();
        for (int c = 0; c < n; ++c)
        {
            const float x = r.getX() + (c + 0.5f) * r.getWidth() / n, y = juce::jlimit (r.getY(), r.getBottom() + 2, ySpec (s[(size_t) c], r));
            if (c == 0) { if (closed) { p.startNewSubPath (r.getX(), r.getBottom()); p.lineTo (r.getX(), y); } else p.startNewSubPath (r.getX(), y); }
            p.lineTo (x, y);
        }
        if (closed && n > 0) { p.lineTo (r.getRight(), r.getBottom()); p.closeSubPath(); }
        return p;
    }
    void drawSpectra (juce::Graphics& g, juce::Rectangle<float> r)
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (r.toNearestInt());
        if (! inSpec.empty())
        {
            const auto p = specPath (inSpec, r, true);
            g.setGradientFill (juce::ColourGradient (ink.withAlpha (0.16f), 0, r.getY(), ink.withAlpha (0.03f), 0, r.getBottom(), false));
            g.fillPath (p);
            g.setColour (ink.withAlpha (0.35f)); g.strokePath (specPath (inSpec, r, false), juce::PathStrokeType (1.0f));
        }
        for (int i = (int) trails.size() - 1; i >= 0; --i)
        {   // the reverb, its last frames fading behind it like smoke
            const float a = i == 0 ? 0.75f : 0.32f * (1.0f - (float) i / kTrails);
            g.setColour (amber.withAlpha (a));
            g.strokePath (specPath (trails[(size_t) i], r, false), juce::PathStrokeType (i == 0 ? 1.4f : 2.6f, juce::PathStrokeType::curved));
        }
        if (! roomSpec.empty())
        {
            g.setGradientFill (juce::ColourGradient (amber.withAlpha (0.10f), 0, r.getY(), amber.withAlpha (0.0f), 0, r.getBottom(), false));
            g.fillPath (specPath (roomSpec, r, true));
        }
    }

    // ------------------------------------------------------------------ the lines
    void drawGrid (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setFont (theme::label (11.0f));
        static const double fs[] = { 20, 30, 40, 50, 60, 70, 80, 90, 100, 200, 300, 400, 500, 600, 700, 800, 900, 1000, 2000, 3000, 4000, 5000, 6000, 7000, 8000, 9000, 10000, 20000 };
        for (double f : fs)
        {
            const bool major = f == 20 || f == 50 || f == 100 || f == 200 || f == 500 || f == 1000 || f == 2000 || f == 5000 || f == 10000 || f == 20000;
            const float x = xOf (f, r);
            g.setColour (juce::Colours::white.withAlpha (major ? 0.075f : 0.03f));
            g.drawVerticalLine ((int) x, r.getY(), r.getBottom());
            if (major && ! mini)
            {
                g.setColour (ink.withAlpha (0.45f));
                g.drawText (f >= 1000 ? juce::String ((int) (f / 1000)) + "k" : juce::String ((int) f), juce::Rectangle<float> (x - 20, r.getBottom() + 4, 40, 14), juce::Justification::centred);
            }
        }
        for (double db : { -12.0, -6.0, 0.0, 6.0, 12.0 })
        {
            const float y = yDb (db, r);
            g.setColour (db == 0 ? amber.withAlpha (0.22f) : juce::Colours::white.withAlpha (0.045f));
            g.drawHorizontalLine ((int) y, r.getX(), r.getRight());
            if (mini) continue;
            g.setColour (amber.withAlpha (0.6f));
            g.drawText ((db > 0 ? "+" : "") + juce::String ((int) db), juce::Rectangle<float> (r.getRight() + 6, y - 7, 34, 14), juce::Justification::centredLeft);
        }
        for (double s : { 0.2, 0.5, 1.0, 2.0, 5.0, 10.0 })
        {
            if (mini) break;
            const float y = ySec (s, r);
            g.setColour (moon.withAlpha (0.6f));
            g.drawText (juce::String (s, s < 1 ? 1 : 0) + " s", juce::Rectangle<float> (2, y - 7, 38, 14), juce::Justification::centredRight);
        }
    }
    void drawDecay (juce::Graphics& g, juce::Rectangle<float> r)
    {
        juce::Path line, fill;
        const int n = (int) r.getWidth() / 2;
        for (int i = 0; i <= n; ++i)
        {
            const float x = r.getX() + r.getWidth() * i / n;
            const float y = juce::jlimit (r.getY(), r.getBottom(), ySec (decayAt (fOf (x, r)), r));
            if (i == 0) { line.startNewSubPath (x, y); fill.startNewSubPath (x, r.getBottom()); fill.lineTo (x, y); }
            else { line.lineTo (x, y); fill.lineTo (x, y); }
        }
        fill.lineTo (r.getRight(), r.getBottom()); fill.closeSubPath();
        const float a = decayActive() ? 1.0f : 0.45f;
        g.setGradientFill (juce::ColourGradient (moon.withAlpha (0.16f * a), 0, r.getY(), moon.withAlpha (0.01f), 0, r.getBottom(), false));
        g.fillPath (fill);
        g.setColour (moon.withAlpha (0.25f * a)); g.strokePath (line, juce::PathStrokeType (6.0f, juce::PathStrokeType::curved));     // glow
        g.setColour (moon.withAlpha (0.95f * a)); g.strokePath (line, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved));
    }
    void drawPost (juce::Graphics& g, juce::Rectangle<float> r)
    {
        juce::Path line, fill;
        const int n = (int) r.getWidth() / 2;
        const float y0 = yDb (0, r);
        for (int i = 0; i <= n; ++i)
        {
            const float x = r.getX() + r.getWidth() * i / n;
            const float y = juce::jlimit (r.getY(), r.getBottom(), yDb (postDb (fOf (x, r)), r));
            if (i == 0) { line.startNewSubPath (x, y); fill.startNewSubPath (x, y0); fill.lineTo (x, y); }
            else { line.lineTo (x, y); fill.lineTo (x, y); }
        }
        fill.lineTo (r.getRight(), y0); fill.closeSubPath();
        g.setColour (amber.withAlpha (0.09f)); g.fillPath (fill);
        g.setColour (amber.withAlpha (0.22f)); g.strokePath (line, juce::PathStrokeType (6.0f, juce::PathStrokeType::curved));
        g.setColour (amber); g.strokePath (line, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved));
    }
    void drawNodes (juce::Graphics& g, juce::Rectangle<float> r)
    {
        for (auto& n : dots())
        {
            if (n.kind == 0 && ! decayActive()) continue;
            const auto p = nodePos (n, r);
            const auto c = n.kind == 0 ? moon : amber;
            const bool cut = n.kind >= 2;
            const bool hot = ! mini && (n == hover || n == drag || n == selected);
            const float rad = ((cut ? 4.5f : 6.0f) + (hot ? 2.0f : 0.0f)) * (mini ? 0.7f : 1.0f);
            if (hot) { g.setColour (c.withAlpha (0.22f)); g.fillEllipse (juce::Rectangle<float> (rad * 4, rad * 4).withCentre (p)); }
            g.setColour (sky1); g.fillEllipse (juce::Rectangle<float> (rad * 2 + 4, rad * 2 + 4).withCentre (p));
            g.setColour (cut ? sky1 : c); g.fillEllipse (juce::Rectangle<float> (rad * 2, rad * 2).withCentre (p));
            g.setColour (c); g.drawEllipse (juce::Rectangle<float> (rad * 2, rad * 2).withCentre (p), 1.6f);
        }
        if (mini) return;
        const Ref shown = drag.valid() ? drag : hover.valid() ? hover : selected;
        if (shown.valid() && on (shown) && ! (shown.kind == 0 && ! decayActive())) readout (g, r, shown);
        if (tip.isNotEmpty()) { g.setFont (theme::label (12)); g.setColour (amber); g.drawText (tip, r.reduced (8).withHeight (18), juce::Justification::centredRight); }
    }
    static juce::String hz (double f) { return f >= 1000 ? juce::String (f / 1000, f >= 10000 ? 1 : 2) + " kHz" : juce::String ((int) std::round (f)) + " Hz"; }
    void readout (juce::Graphics& g, juce::Rectangle<float> r, Ref n)
    {
        static const char* tn[] = { "LOW SHELF", "BELL", "HIGH SHELF" };
        const double f = freq (n);
        juce::String t;
        if (n.kind == 2) t = param ("lowcut") <= 20.5f ? juce::String ("LOW CUT  OFF") : "LOW CUT  " + hz (f);
        else if (n.kind == 3) t = param ("hicut") >= 19900.0f ? juce::String ("HIGH CUT  OFF") : "HIGH CUT  " + hz (f);
        else
        {
            t = juce::String (n.kind == 0 ? "DECAY " : "EQ ") + tn[juce::jlimit (0, 2, type (n))] + "  " + hz (f);
            if (n.kind == 0) t << juce::String (juce::CharPointer_UTF8 ("  \xc3\x97")) << juce::String (param (id (n, "m")) / 100.0f, 2)
                               << juce::String (juce::CharPointer_UTF8 ("  \xe2\x86\x92  ")) << juce::String (decayAt (f), 2) << " s";
            else t << juce::String::formatted ("  %+.1f dB", param (id (n, "g")));
            if (hasQ (n)) t << juce::String::formatted ("  Q %.2f", q (n));
        }
        const auto p = nodePos (n, r);
        g.setFont (theme::label (12.5f));
        const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), t) + 18;
        auto box = juce::Rectangle<float> (w, 22).withCentre ({ p.x, p.y - 24 });
        box = box.constrainedWithin (r.reduced (2));
        g.setColour (sky1.withAlpha (0.88f)); g.fillRoundedRectangle (box, 5);
        g.setColour ((n.kind == 0 ? moon : amber).withAlpha (0.7f)); g.drawRoundedRectangle (box, 5, 1);
        g.setColour (ink); g.drawText (t, box, juce::Justification::centred);
    }
    void drawLabels (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setFont (theme::title (12.0f));
        g.setColour (moon);
        g.drawText (decayActive() ? juce::String::formatted ("DECAY EQ   %.2f s at 1 kHz", decayAt (1000)) : juce::String ("DECAY EQ   (not in this mode)"),
                    juce::Rectangle<float> (r.getX(), 8, 320, 16), juce::Justification::centredLeft);
        g.setColour (amber);
        g.drawText ("REVERB EQ", juce::Rectangle<float> (r.getRight() - 200, 8, 200, 16), juce::Justification::centredRight);
        g.setFont (theme::label (11.0f));
        const float y = 9, x = r.getCentreX() - 60;
        g.setColour (ink.withAlpha (0.35f)); g.fillRect (x, y + 4, 14.0f, 6.0f);
        g.setColour (ink.withAlpha (0.6f)); g.drawText ("TRACK IN", juce::Rectangle<float> (x + 18, y, 60, 14), juce::Justification::centredLeft);
        g.setColour (amber.withAlpha (0.8f)); g.fillRect (x + 80, y + 6, 14.0f, 2.0f);
        g.setColour (ink.withAlpha (0.6f)); g.drawText ("REVERB OUT", juce::Rectangle<float> (x + 98, y, 70, 14), juce::Justification::centredLeft);
    }
};
