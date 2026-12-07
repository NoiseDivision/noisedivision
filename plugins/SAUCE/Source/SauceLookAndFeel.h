#pragma once
// SAUCE's look: a light brushed-steel kitchen panel, black glass for what you read, chrome stove knobs, and one
// colour for what's lit: the red of the logo's drop.
#include <juce_gui_basics/juce_gui_basics.h>
#include "BinaryData.h"
#include <map>

namespace sx
{
const juce::Colour red { 0xffe3261f }, sauce { 0xfff64438 }, glow { 0x99ff3b20 }, hi { 0xffffb4a6 }, deep { 0xffa8130c }, ink { 0xffb81c14 },
                   sideLine { 0xffff9a7a }, steelText { 0xffe2e1e0 }, steelSoft { 0xff8c8d90 };
const juce::Colour print { 0xff141518 }, printSoft { 0xff3a3d42 }, edge { 0xff55595f }, keyTop { 0xfff2f3f5 }, keyLow { 0xffc3c6cb },
                   glassTop { 0xff141416 }, glassLow { 0xff0a0a0b }, rim { 0xff4a4e55 }, steelLine { 0xffd9d9d8 };
inline juce::Colour roleColour (int r) { return r == 1 ? juce::Colour (0xffe3261f) : (r == 2 ? juce::Colour (0xfff2a43a) : juce::Colour (0xff5dbb63)); }
inline juce::Colour roleInk (int r) { return r == 1 ? juce::Colours::white : (r == 2 ? juce::Colour (0xff1b1205) : juce::Colour (0xff07170a)); }
inline const char* roleName (int r) { return r == 1 ? "HERO" : (r == 2 ? "BODY" : "BASE"); }
inline juce::Image img (const char* data, int size) { return juce::ImageCache::getFromMemory (data, size); }
}

class SauceLookAndFeel : public juce::LookAndFeel_V4
{
public:
    SauceLookAndFeel()
    {
        barlow7 = juce::Typeface::createSystemTypefaceFor (BinaryData::BarlowCondensedBold_ttf, BinaryData::BarlowCondensedBold_ttfSize);
        barlow6 = juce::Typeface::createSystemTypefaceFor (BinaryData::BarlowCondensedSemiBold_ttf, BinaryData::BarlowCondensedSemiBold_ttfSize);
        plex = juce::Typeface::createSystemTypefaceFor (BinaryData::IBMPlexMonoRegular_ttf, BinaryData::IBMPlexMonoRegular_ttfSize);
        plexB = juce::Typeface::createSystemTypefaceFor (BinaryData::IBMPlexMonoSemiBold_ttf, BinaryData::IBMPlexMonoSemiBold_ttfSize);
        setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xfff2f3f5));
        setColour (juce::PopupMenu::textColourId, sx::print);
        setColour (juce::PopupMenu::headerTextColourId, sx::ink);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff2a2c31));
        setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
        setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xf8141416));
        setColour (juce::TooltipWindow::textColourId, sx::steelText);
        setColour (juce::TooltipWindow::outlineColourId, sx::rim);
        setColour (juce::AlertWindow::backgroundColourId, juce::Colour (0xffe6e7e9));
        setColour (juce::AlertWindow::textColourId, sx::print);
        setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff0a0a0b));
        setColour (juce::TextEditor::textColourId, sx::sauce);
        setColour (juce::TextEditor::outlineColourId, sx::edge);
        setColour (juce::TextEditor::focusedOutlineColourId, sx::red);
        setColour (juce::TextButton::buttonColourId, sx::keyLow);
        setColour (juce::TextButton::textColourOffId, sx::print);
    }

    juce::Font label (float h, bool bold = true) const { return juce::Font (juce::FontOptions (bold ? barlow7 : barlow6).withHeight (h)); }
    juce::Font mono (float h, bool bold = false) const { return juce::Font (juce::FontOptions (bold ? plexB : plex).withHeight (h)); }

    // print on steel: near-black with a light edge below, as if stamped
    static void print (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, const juce::Font& f, juce::Colour c,
                       juce::Justification j = juce::Justification::centredLeft, float tracking = 0.16f, bool lightEdge = true)
    {
        g.setFont (f.withExtraKerningFactor (tracking));
        if (lightEdge) { g.setColour (juce::Colour (0x80ffffff)); g.drawText (t, r.translated (0, 1), j, false); }
        g.setColour (c); g.drawText (t, r, j, false);
    }
    // a steel key
    static void key (juce::Graphics& g, juce::Rectangle<float> r, bool over, bool down, float corner = 6)
    {
        g.setColour (juce::Colour (0x73000000)); g.fillRoundedRectangle (r.translated (0, 2), corner);
        const auto q = r.translated (0, down ? 1.0f : 0.0f);
        juce::ColourGradient grad (over ? juce::Colours::white : sx::keyTop, 0, q.getY(), down ? sx::keyLow.darker (0.08f) : sx::keyLow, 0, q.getBottom(), false);
        g.setGradientFill (grad); g.fillRoundedRectangle (q, corner);
        g.setColour (juce::Colours::white); g.drawHorizontalLine ((int) q.getY() + 1, q.getX() + 4, q.getRight() - 4);
        g.setColour (sx::edge); g.drawRoundedRectangle (q.reduced (0.5f), corner, 1.0f);
    }
    // a small light: lit in a colour, or a dark slot
    static void led (juce::Graphics& g, juce::Rectangle<float> r, bool on, bool round, juce::Colour c = sx::red)
    {
        juce::Path p; if (round) p.addEllipse (r); else p.addRoundedRectangle (r, 1.5f);
        if (on)
        {
            juce::DropShadow (c.withAlpha (0.7f), round ? 10 : 8, {}).drawForPath (g, p);
            g.setColour (c); g.fillPath (p);
            if (round) { g.setColour (juce::Colours::white.withAlpha (0.45f)); g.fillEllipse (r.reduced (r.getWidth() * 0.32f).translated (-1, -1)); }
        }
        else { g.setColour (juce::Colour (0x40000000)); g.fillPath (p); }
    }

    // ---- the stove knob. The chrome bezel, its printed scale and the domed face never move; the brushed grip turns,
    // and its red dot points at the value. The still parts are drawn once per size and kept.
    const juce::Image& knobBody (int d)
    {
        auto it = bodies.find (d);
        if (it != bodies.end()) return it->second;
        const float sc = 2.0f, D = (float) d;
        juce::Image im (juce::Image::ARGB, (int) std::ceil (D * sc), (int) std::ceil (D * sc), true);
        juce::Graphics g (im);
        g.addTransform (juce::AffineTransform::scale (sc));
        const auto r = juce::Rectangle<float> (D, D);
        const auto c = r.getCentre();
        // the bezel: polished chrome, a ring of reflections (a conic gradient, drawn as thin wedges)
        const std::pair<float, juce::uint32> stops[] = { { 0, 0xffffffff }, { 40, 0xffb4b5b9 }, { 75, 0xfff1f1f2 }, { 120, 0xff8d8e92 }, { 160, 0xffe2e3e4 },
                                                         { 195, 0xffffffff }, { 240, 0xffbdbec1 }, { 290, 0xfffafafa }, { 330, 0xffa1a2a6 }, { 360, 0xffffffff } };
        const int wedges = 180;
        for (int i = 0; i < wedges; ++i)
        {
            const float deg = 360.0f * ((float) i + 0.5f) / wedges;
            juce::Colour col;
            for (size_t k = 0; k + 1 < std::size (stops); ++k)
                if (deg >= stops[k].first && deg <= stops[k + 1].first)
                { col = juce::Colour (stops[k].second).interpolatedWith (juce::Colour (stops[k + 1].second), (deg - stops[k].first) / (stops[k + 1].first - stops[k].first)); break; }
            const float a0 = juce::degreesToRadians (200.0f + 360.0f * (float) i / wedges), a1 = juce::degreesToRadians (200.0f + 360.0f * (float) (i + 1) / wedges) + 0.01f;
            juce::Path w; w.startNewSubPath (c); w.addCentredArc (c.x, c.y, D * 0.5f, D * 0.5f, 0, a0, a1); w.closeSubPath();
            g.setColour (col); g.fillPath (w);
        }
        // the domed face
        const auto face = r.reduced (D * 0.11f);
        {
            juce::ColourGradient fg (juce::Colours::white, face.getX() + face.getWidth() * 0.38f, face.getY() + face.getHeight() * 0.30f,
                                     juce::Colour (0xffa4a5a8), face.getRight(), face.getBottom(), true);
            fg.addColour (0.35, juce::Colour (0xffe6e7e8)); fg.addColour (0.7, juce::Colour (0xffb9babd));
            g.setGradientFill (fg); g.fillEllipse (face);
            g.setColour (juce::Colours::white.withAlpha (0.6f)); g.drawEllipse (face.expanded (0.5f), 1.0f);
            g.setColour (juce::Colours::black.withAlpha (0.35f)); g.drawEllipse (face.reduced (0.5f), 1.0f);
        }
        // the printed scale: a thin black arc round the top, like the lo..hi line on a gas knob
        {
            juce::Path arc; arc.addCentredArc (c.x, c.y, D * 0.43f, D * 0.43f, 0, -juce::MathConstants<float>::pi * 0.75f, juce::MathConstants<float>::pi * 0.75f, true);
            g.setColour (sx::print); g.strokePath (arc, juce::PathStrokeType (D * (d < 50 ? 0.03f : 0.026f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        return bodies.emplace (d, im).first->second;
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
    {
        const float d = (float) s.getProperties().getWithDefault ("d", 66.0);
        const auto c = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).getCentre();
        const auto kr = juce::Rectangle<float> (d, d).withCentre (c);
        // the shadow on the panel
        {
            juce::Path sh; sh.addEllipse (kr.translated (0, d > 80 ? 8.0f : 5.0f).reduced (2));
            juce::DropShadow (juce::Colour (0x8c000000), d > 80 ? 16 : 11, {}).drawForPath (g, sh);
        }
        g.drawImage (knobBody ((int) d), kr);
        // the grip
        const float ang = a0 + pos * (a1 - a0);
        const auto t = juce::AffineTransform::rotation (ang).translated (c.x, c.y);
        const float gw = d * 0.38f, gh = d * 0.68f, rad = d * 0.08f;
        juce::Path grip; grip.addRoundedRectangle (-gw * 0.5f, -gh * 0.5f, gw, gh, rad);
        juce::Path gp (grip); gp.applyTransform (t);
        juce::DropShadow (juce::Colour (0x73000000), (int) (d * 0.08f), { 0, (int) std::max (2.0f, d * 0.04f) }).drawForPath (g, gp);
        {
            juce::ColourGradient gg (juce::Colour (0xffa9aaad), juce::Point<float> (-gw * 0.5f, 0).transformedBy (t), juce::Colour (0xff85868a), juce::Point<float> (gw * 0.5f, 0).transformedBy (t), false);
            gg.addColour (0.18, juce::Colour (0xfff3f3f4)); gg.addColour (0.40, juce::Colour (0xffc7c8ca)); gg.addColour (0.62, juce::Colour (0xffe6e6e7)); gg.addColour (0.88, juce::Colour (0xff9c9da0));
            g.setGradientFill (gg); g.fillPath (gp);
            // brushed along its length
            juce::Graphics::ScopedSaveState st (g);
            g.reduceClipRegion (gp);
            for (float xx = -gw * 0.5f; xx < gw * 0.5f; xx += 1.6f)
            {
                juce::Path ln; ln.startNewSubPath (xx, -gh * 0.5f); ln.lineTo (xx, gh * 0.5f);
                g.setColour (((int) (xx * 7.3f) & 1) ? juce::Colours::white.withAlpha (0.10f) : juce::Colours::black.withAlpha (0.05f));
                g.strokePath (ln, juce::PathStrokeType (0.7f), t);
            }
        }
        g.setColour (juce::Colours::white.withAlpha (0.8f));
        { juce::Path top; top.startNewSubPath (-gw * 0.5f + rad, -gh * 0.5f + 0.6f); top.lineTo (gw * 0.5f - rad, -gh * 0.5f + 0.6f); g.strokePath (top, juce::PathStrokeType (1.0f), t); }
        g.setColour (juce::Colour (0x40000000)); g.strokePath (gp, juce::PathStrokeType (0.8f));
        // the red dot
        const float dot = d > 80 ? 6.0f : (d < 50 ? 4.0f : 5.0f);
        const auto dp = juce::Point<float> (0, -gh * 0.5f + gh * 0.07f + dot * 0.5f).transformedBy (t);
        juce::Path dd; dd.addEllipse (juce::Rectangle<float> (dot, dot).withCentre (dp));
        juce::DropShadow (sx::glow, 6, {}).drawForPath (g, dd);
        g.setColour (sx::red); g.fillPath (dd);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        const auto kind = b.getProperties()["kind"].toString();
        const auto r = b.getLocalBounds().toFloat();
        if (kind == "seg")
        {
            const bool on = b.getToggleState();
            const bool first = b.getProperties()["first"], last = b.getProperties()["last"];
            juce::Path p; p.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight(), 5, 5, first, last, first, last);
            juce::ColourGradient grad (on ? juce::Colour (0xff2a2c31) : (over ? juce::Colours::white : sx::keyTop), 0, r.getY(),
                                       on ? juce::Colour (0xff141518) : sx::keyLow, 0, r.getBottom(), false);
            g.setGradientFill (grad); g.fillPath (p);
            if (! on) { g.setColour (juce::Colours::white.withAlpha (0.8f)); g.drawHorizontalLine ((int) r.getY() + 1, r.getX() + 2, r.getRight() - 2); }
            if (! last) { g.setColour (juce::Colour (0xff3f4248)); g.drawVerticalLine ((int) r.getRight() - 1, r.getY(), r.getBottom()); }
            const auto lc = b.getProperties().contains ("led") ? juce::Colour ((juce::uint32) (juce::int64) b.getProperties()["led"]) : sx::red;
            led (g, juce::Rectangle<float> (r.getHeight() > 30 ? 14.0f : 12.0f, r.getHeight() > 30 ? 3.0f : 2.0f).withCentre ({ r.getCentreX(), r.getY() + 5.5f }), on, false, lc);
        }
        else if (kind == "in")
        {
            const bool on = b.getToggleState();
            const auto q = r.reduced (10).translated (0, down ? 1.0f : 0.0f);
            if (on) { juce::Path gp; gp.addRoundedRectangle (q, 8); juce::DropShadow (sx::glow, 22, {}).drawForPath (g, gp); }
            g.setColour (juce::Colour (0x80000000)); g.fillRoundedRectangle (q.translated (0, 4), 8);
            juce::ColourGradient grad (on ? sx::hi : juce::Colour (0xffb8a6a2), q.getCentreX(), q.getY() + q.getHeight() * 0.38f,
                                       on ? sx::deep : juce::Colour (0xff4a3532), q.getRight(), q.getBottom(), true);
            grad.addColour (0.45, on ? sx::sauce : juce::Colour (0xff7d5550));
            g.setGradientFill (grad); g.fillRoundedRectangle (q, 8);
            g.setColour (juce::Colour (0xb3000000)); g.drawRoundedRectangle (q.reduced (1), 8, 2);
        }
        else if (kind == "glass")
        {
            const bool on = b.getToggleState();
            juce::ColourGradient grad (on ? juce::Colour (0xffe3261f) : juce::Colour (0xff3d3d42), 0, r.getY(), on ? juce::Colour (0xffa8130c) : juce::Colour (0xff2a2a2e), 0, r.getBottom(), false);
            g.setGradientFill (grad); g.fillRoundedRectangle (r.reduced (0.5f), 3);
            g.setColour (juce::Colour (0xff0c0c0d)); g.drawRoundedRectangle (r.reduced (0.5f), 3, 1);
            juce::ignoreUnused (over, down);
        }
        else key (g, r.reduced (1, 3), over, down);
    }
    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool down) override
    {
        const auto kind = b.getProperties()["kind"].toString();
        auto r = b.getLocalBounds().toFloat();
        if (kind == "seg")
        {
            const bool on = b.getToggleState();
            g.setFont (label (r.getHeight() > 30 ? 13.5f : 12.0f).withExtraKerningFactor (0.1f));
            g.setColour (on ? juce::Colours::white : sx::print);
            g.drawText (b.getButtonText(), r.withTrimmedTop (3), juce::Justification::centred, false);
            return;
        }
        if (kind == "in")
        {
            g.setFont (label (20).withExtraKerningFactor (0.2f));
            g.setColour (juce::Colour (0xff2a0503));
            g.drawText (b.getButtonText(), r.translated (0, down ? 1.0f : 0.0f), juce::Justification::centred, false);
            return;
        }
        if (kind == "glass")
        {
            if ((bool) b.getProperties()["lamp"])
            {
                led (g, juce::Rectangle<float> (8, 8).withCentre ({ r.getX() + 14, r.getCentreY() }), (bool) b.getProperties()["lit"], true);
                r.removeFromLeft (22);
            }
            g.setFont (label (12).withExtraKerningFactor (0.12f)); g.setColour (sx::steelText);
            g.drawText (b.getButtonText(), r, juce::Justification::centred, false);
            return;
        }
        r = r.reduced (1, 3).translated (0, down ? 1.0f : 0.0f);
        if ((bool) b.getProperties()["lamp"])
        {
            led (g, juce::Rectangle<float> (r.getX() + 15, r.getCentreY() - 5, 10, 10), b.getToggleState(), true);
            r.removeFromLeft (33); r.removeFromRight (8);
        }
        if (! b.isEnabled()) g.setOpacity (0.45f);
        g.setFont (label (14.5f).withExtraKerningFactor (0.14f)); g.setColour (sx::print);
        g.drawText (b.getButtonText(), r, (bool) b.getProperties()["lamp"] ? juce::Justification::centredLeft : juce::Justification::centred, false);
    }
    juce::Font getPopupMenuFont() override { return label (18, false); }
    juce::Font getAlertWindowMessageFont() override { return label (18, false); }
    juce::Font getAlertWindowTitleFont() override { return label (21); }
    juce::Rectangle<int> getTooltipBounds (const juce::String& tipText, juce::Point<int> screenPos, juce::Rectangle<int> parentArea) override
    {
        juce::TextLayout tl; tl.createLayoutWithBalancedLineLengths (tip (tipText), 360.0f);
        const int w = (int) (tl.getWidth() + 24.0f), h = (int) (tl.getHeight() + 18.0f);
        return juce::Rectangle<int> (screenPos.x > parentArea.getCentreX() ? screenPos.x - (w + 12) : screenPos.x + 24,
                                     screenPos.y > parentArea.getCentreY() ? screenPos.y - (h + 6) : screenPos.y + 6, w, h).constrainedWithin (parentArea);
    }
    void drawTooltip (juce::Graphics& g, const juce::String& t, int w, int h) override
    {
        const auto r = juce::Rectangle<float> ((float) w, (float) h);
        g.setColour (findColour (juce::TooltipWindow::backgroundColourId)); g.fillRoundedRectangle (r, 6.0f);
        g.setColour (findColour (juce::TooltipWindow::outlineColourId)); g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
        juce::TextLayout tl; tl.createLayoutWithBalancedLineLengths (tip (t), 360.0f);
        tl.draw (g, r.reduced (12, 9));
    }

private:
    juce::AttributedString tip (const juce::String& t) const { juce::AttributedString s; s.append (t, label (17, false), sx::steelText); return s; }
    juce::Typeface::Ptr barlow7, barlow6, plex, plexB;
    std::map<int, juce::Image> bodies;
};
